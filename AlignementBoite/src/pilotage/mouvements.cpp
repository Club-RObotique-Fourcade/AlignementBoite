/*
 * mouvements.cpp : DONNER LES ORDRES, en détail.
 *
 * Toutes les fonctions finissent dans envoyer(), juste en dessous. C'est le seul
 * endroit qui choisit entre le vrai robot et la page.
 */
#include "mouvements.hpp"

#include "../liaisons/messages.hpp"
#include "../liaisons/robot.hpp"

namespace mouvements {
namespace {  // privé à ce fichier

using sequence::Action;

// Les garde-fous. On travaille à moins de 60 cm de la boîte : un ordre plus
// grand que ça est sûrement une erreur de calcul. Mieux vaut le refuser que
// voir le robot traverser la table.
constexpr float DEPLACEMENT_MAX_MM = 600.0f;
constexpr float ROTATION_MAX_DEG = 45.0f;

bool envoyer(Action action, float valeur, float maximum, const char *unite, const char *raison) {
  const char *nom = sequence::nomAction(action);
  // Le test est écrit à l'envers exprès : "si ce n'est PAS entre 0 et le max".
  // Un calcul raté donne NaN ("pas un nombre"), et toute comparaison avec NaN
  // répond non. Écrit comme ça, NaN est donc refusé lui aussi.
  if (!(valeur > 0.0f && valeur <= maximum)) {
    messages::erreur("%s refusé : valeur %.1f %s", nom, static_cast<double>(valeur), unite);
    return false;
  }
  // Pas de page connectée : l'ordre part vers le vrai robot.
  if (!messages::debugActif()) {
    robot::donnerOrdre(action, valeur);
    return true;
  }
  // La page est là, elle joue le robot. On lui envoie l'ordre une fois pour
  // dessiner la flèche, et une fois en texte pour la liste des messages.
  messages::envoyerOrdre(nom, valeur, unite, raison);
  messages::info("%s %.1f %s (%s)", nom, static_cast<double>(valeur), unite, raison);
  return true;
}

// Deux raccourcis, pour ne pas répéter la limite et l'unité à chaque fois.
bool deplacer(Action action, Mm d, const char *raison) {
  return envoyer(action, d.v, DEPLACEMENT_MAX_MM, "mm", raison);
}

bool tourner(Action action, Degres a, const char *raison) {
  return envoyer(action, a.v, ROTATION_MAX_DEG, "deg", raison);
}

}  // namespace

// Les six ordres. Ils se ressemblent beaucoup, et c'est voulu : dans le reste
// du programme, on peut écrire allerADroite(...), qui se lit comme une phrase.
bool allerADroite(Mm distance, const char *raison) {
  return deplacer(Action::AllerADroite, distance, raison);
}
bool allerAGauche(Mm distance, const char *raison) {
  return deplacer(Action::AllerAGauche, distance, raison);
}
bool avancer(Mm distance, const char *raison) {
  return deplacer(Action::Avancer, distance, raison);
}
bool reculer(Mm distance, const char *raison) {
  return deplacer(Action::Reculer, distance, raison);
}
bool tournerADroite(Degres angle, const char *raison) {
  return tourner(Action::TournerADroite, angle, raison);
}
bool tournerAGauche(Degres angle, const char *raison) {
  return tourner(Action::TournerAGauche, angle, raison);
}

// Fait le lien entre la décision (un Ordre) et la bonne fonction ci-dessus.
bool executer(const sequence::Ordre &ordre) {
  switch (ordre.action) {
    case Action::AllerADroite: return allerADroite(ordre.mm, ordre.raison);
    case Action::AllerAGauche: return allerAGauche(ordre.mm, ordre.raison);
    case Action::Avancer: return avancer(ordre.mm, ordre.raison);
    case Action::Reculer: return reculer(ordre.mm, ordre.raison);
    case Action::TournerADroite: return tournerADroite(ordre.degres, ordre.raison);
    case Action::TournerAGauche: return tournerAGauche(ordre.degres, ordre.raison);
    // Ces trois réponses ne font pas bouger le robot : pilote.cpp s'en occupe.
    case Action::Attendre:
    case Action::EnPlace:
    case Action::Abandon: return false;
  }
  return false;
}

void annoncerFin(Action action, const char *raison) {
  if (!messages::debugActif()) {
    robot::annoncerFin(action, raison);
    return;
  }
  messages::envoyerOrdre(sequence::nomAction(action), 0.0f, "", raison);
  if (action == Action::Abandon) {
    messages::attention("ABANDON : %s", raison);
  } else {
    messages::info("EN PLACE : %s", raison);
  }
}

}  // namespace mouvements
