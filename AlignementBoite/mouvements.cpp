#include "mouvements.hpp"

#include "messages.hpp"

namespace mouvements {
namespace {

// Au-delà, l'ordre est sûrement une erreur de calcul : on le refuse.
constexpr float DEPLACEMENT_MAX_MM = 600.0f;
constexpr float ROTATION_MAX_DEG = 45.0f;

bool envoyer(const char *nom, float valeur, float maximum, const char *unite,
             const char *raison) {
  // Écrit dans ce sens, le test refuse aussi NaN ("pas un nombre").
  if (!(valeur > 0.0f && valeur <= maximum)) {
    messages::erreur("%s refusé : valeur %.1f %s", nom, static_cast<double>(valeur), unite);
    return false;
  }
  // PLUS TARD : envoyer l'ordre au robot ici.
  messages::envoyerOrdre(nom, valeur, unite, raison);
  messages::info("%s %.1f %s (%s)", nom, static_cast<double>(valeur), unite, raison);
  return true;
}

bool deplacer(const char *nom, Mm d, const char *raison) {
  return envoyer(nom, d.v, DEPLACEMENT_MAX_MM, "mm", raison);
}

bool tourner(const char *nom, Degres a, const char *raison) {
  return envoyer(nom, a.v, ROTATION_MAX_DEG, "deg", raison);
}

}  // namespace

bool allerADroite(Mm distance, const char *raison) {
  return deplacer("allerADroite", distance, raison);
}
bool allerAGauche(Mm distance, const char *raison) {
  return deplacer("allerAGauche", distance, raison);
}
bool avancer(Mm distance, const char *raison) { return deplacer("avancer", distance, raison); }
bool reculer(Mm distance, const char *raison) { return deplacer("reculer", distance, raison); }
bool tournerADroite(Degres angle, const char *raison) {
  return tourner("tournerADroite", angle, raison);
}
bool tournerAGauche(Degres angle, const char *raison) {
  return tourner("tournerAGauche", angle, raison);
}

bool executer(const sequence::Ordre &ordre) {
  using sequence::Action;
  switch (ordre.action) {
    case Action::AllerADroite: return allerADroite(ordre.mm, ordre.raison);
    case Action::AllerAGauche: return allerAGauche(ordre.mm, ordre.raison);
    case Action::Avancer: return avancer(ordre.mm, ordre.raison);
    case Action::Reculer: return reculer(ordre.mm, ordre.raison);
    case Action::TournerADroite: return tournerADroite(ordre.degres, ordre.raison);
    case Action::TournerAGauche: return tournerAGauche(ordre.degres, ordre.raison);
    case Action::Attendre:
    case Action::EnPlace:
    case Action::Abandon: return false;
  }
  return false;
}

}  // namespace mouvements
