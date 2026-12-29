/*
 * pilote.cpp : LE CHEF D'ORCHESTRE, en détail.
 *
 * Si tu ne dois lire qu'un seul fichier, c'est celui-là. Commence par tour(),
 * tout en bas : elle est appelée sans arrêt par loop(), et chaque passage ne
 * dure qu'un instant.
 */
#include "pilote.hpp"

#include <Arduino.h>

#include "../calculs/alignement.hpp"
#include "../capteurs/capteurs.hpp"
#include "../liaisons/messages.hpp"
#include "mouvements.hpp"
#include "../liaisons/robot.hpp"
#include "../calculs/sequence.hpp"

namespace pilote {
namespace {  // privé à ce fichier

// Où en est-on ? Le programme est toujours dans UNE de ces quatre phases :
//
//   Repos ------ CHERCHER ------> Mesure
//
//   Mesure ---- ordre donné ----> AttendMouvement
//     ^                                  |
//     +------- "mouvement fait" ---------+
//     |
//     +---- en place, ou abandon --> Termine (jusqu'au prochain CHERCHER)
//
// STOP ramène toujours au Repos.
enum class Phase : uint8_t {
  Repos,             // personne n'a rien demandé, on ne donne AUCUN ordre
  Mesure,            // on mesure pour décider le prochain ordre
  AttendMouvement,   // un ordre est donné, on attend qu'il soit fini
  Termine,           // en place, ou boîte abandonnée
};

Phase phase = Phase::Repos;
uint32_t debutAttente_ms = 0;  // depuis quand on est dans cette phase

// Pourquoi on n'a encore rien pu décider. Vaut SANS_MESURE tant qu'aucune mesure
// n'est arrivée.
constexpr const char *SANS_MESURE = "pas de mesure des capteurs";
const char *raisonAttente = SANS_MESURE;

// Ce que sequence.cpp doit retenir d'une mesure à l'autre (nombre de reculs...)
sequence::Memoire memoire = {};

// La référence de chaque actionneur (expliquée dans config.h). Au démarrage, ce sont
// celles de config.h. La page peut les remplacer, mais seulement jusqu'à la
// prochaine coupure.
Reference references[NB_ACTIONNEURS] = {REFERENCE_GAUCHE, REFERENCE_DROITE};
bool referenceDemandee = false;

// Le nom de la phase en texte, pour la page.
const char *nomPhase() {
  switch (phase) {
    case Phase::Repos: return "Repos";
    case Phase::Mesure: return "Mesure";
    case Phase::AttendMouvement: return "AttendMouvement";
    case Phase::Termine: return "Termine";
  }
  return "Inconnue";
}

// Change de phase, et relance le chronomètre des délais.
void passerA(Phase nouvelle) {
  phase = nouvelle;
  debutAttente_ms = millis();
  raisonAttente = SANS_MESURE;
}

// Le numéro de l'actionneur choisi, pour trouver sa case dans les tableaux.
uint8_t numeroActionneur() { return static_cast<uint8_t>(capteurs::actionneurChoisi()); }

// Affiche la référence utilisée dans la page.
void direReference() {
  const Reference &reference = references[numeroActionneur()];
  messages::info("actionneur %s, référence : angle %.1f deg, décalage %.1f mm",
                 ACTIONNEURS[numeroActionneur()].nom, static_cast<double>(reference.angle.v),
                 static_cast<double>(reference.decalage.v));
}

// true si une recherche est en cours.
bool rechercheEnCours() { return phase == Phase::Mesure || phase == Phase::AttendMouvement; }

// Repart de zéro avec cet actionneur, comme si on arrivait devant une nouvelle boîte.
void chercher(Actionneur actionneur) {
  const bool change = capteurs::actionneurChoisi() != actionneur;
  capteurs::choisir(actionneur);
  if (change) {
    referenceDemandee = false;  // elle était demandée pour l'autre
    // La page doit connaître les nouveaux capteurs pour les dessiner.
    messages::envoyerConfig();
    direReference();
  }
  robot::repondre(robot::Reponse::Recherche, ACTIONNEURS[numeroActionneur()].nom);
  memoire = sequence::Memoire{};
  passerA(Phase::Mesure);
  messages::info("nouvelle recherche de boîte");
}

// Le mouvement demandé est terminé : on peut remesurer.
// Renvoie false si on n'attendait aucun mouvement.
[[nodiscard]] bool mouvementFait() {
  if (phase != Phase::AttendMouvement) {
    return false;
  }
  // Les trames prises pendant que le banc bougeait mélangent plusieurs
  // positions, comme une photo floue : on les jette avant de remesurer.
  capteurs::recommencerMesure();
  passerA(Phase::Mesure);
  return true;
}

// Fait ce que la page demande quand on clique sur un bouton.
void traiterPage(messages::Commande commande) {
  using messages::Commande;
  switch (commande) {
    case Commande::Aucune:
      return;
    // La page vient de se connecter : elle prend la place du robot. S'il était en
    // pleine recherche, on le prévient, sinon il attendrait pour rien.
    case Commande::DebugOui:
      if (rechercheEnCours()) {
        robot::mettreDeCote();
      }
      messages::envoyerConfig();
      messages::info("debug activé, montage %s, la page joue le robot",
                     ACTIONNEURS[numeroActionneur()].montage.nom);
      direReference();
      passerA(Phase::Repos);  // comme le robot, la page doit dire CHERCHER
      return;
    // La page est partie : on rend la place au vrai robot.
    case Commande::DebugNon:
      referenceDemandee = false;
      passerA(Phase::Repos);
      robot::repondre(robot::Reponse::Pret, "");
      return;
    case Commande::MouvementFait:
      if (!mouvementFait()) {
        robot::repondre(robot::Reponse::Erreur, "aucun mouvement en attente");
      }
      return;
    case Commande::ChercherGauche:
      chercher(Actionneur::Gauche);
      return;
    case Commande::ChercherDroite:
      chercher(Actionneur::Droite);
      return;
    // On ne prend pas la référence tout de suite : on attend une mesure toute
    // neuve. Elle sera enregistrée dans tour().
    case Commande::Reference:
      capteurs::recommencerMesure();
      referenceDemandee = true;
      return;
    case Commande::EffacerReference:
      references[numeroActionneur()] = SANS_REFERENCE;
      messages::info("référence effacée : on voit les mesures sans correction");
      return;
  }
}

// Fait ce que le robot demande par les fils Rx et Tx.
void traiterRobot(robot::Commande commande) {
  using robot::Commande;
  using robot::Reponse;
  if (commande == Commande::Aucune) {
    return;
  }
  // La page a pris sa place. On le lui dit, pour qu'il n'attende pas un ordre
  // qui ne viendra jamais.
  if (messages::debugActif()) {
    messages::attention("le robot a parlé, mais c'est la page qui joue son rôle");
    robot::mettreDeCote();
    return;
  }
  switch (commande) {
    case Commande::Aucune:
      return;
    case Commande::ChercherGauche:
      chercher(Actionneur::Gauche);
      return;
    case Commande::ChercherDroite:
      chercher(Actionneur::Droite);
      return;
    case Commande::ChercherSansCote:
      robot::repondre(Reponse::Erreur, "il faut dire GAUCHE ou DROITE");
      return;
    case Commande::MouvementFait:
      if (!mouvementFait()) {
        robot::repondre(Reponse::Erreur, "aucun mouvement en attente");
      }
      return;
    case Commande::Stop:
      passerA(Phase::Repos);
      robot::repondre(Reponse::Stoppe, "");
      return;
    case Commande::Inconnue:
      robot::repondre(Reponse::Erreur, "mot inconnu");
      return;
  }
}

// Termine la recherche, et le dit au robot (ou à la page).
void finir(sequence::Action action, const char *raison) {
  mouvements::annoncerFin(action, raison);
  passerA(Phase::Termine);
}

// Abandonne si le robot ne répond plus, si les capteurs ne mesurent plus, ou
// s'il n'y a pas de boîte.
void surveillerDelais() {
  // Avec la page, c'est un humain qui pousse le banc : il a tout son temps.
  if (messages::debugActif()) {
    return;
  }
  const uint32_t attente_ms = millis() - debutAttente_ms;
  if (phase == Phase::AttendMouvement && attente_ms > DELAI_MOUVEMENT_MS) {
    finir(sequence::Action::Abandon, "pas de FAIT reçu");
  } else if (phase == Phase::Mesure && attente_ms > DELAI_MESURE_MS) {
    finir(sequence::Action::Abandon, raisonAttente);
  }
}

// Retient la mesure actuelle comme "position parfaite".
void enregistrerReference(alignement::Etat etat, const alignement::Resultat &resultat) {
  referenceDemandee = false;
  // On exige les deux bords : une référence fausse décalerait toutes les
  // mesures suivantes, ce serait pire que pas de référence.
  if (etat != alignement::Etat::Ok || resultat.nbBords != 2) {
    messages::attention("référence refusée : il faut voir les deux bords de la boîte");
    return;
  }
  references[numeroActionneur()] = Reference{resultat.angle, resultat.decalage};
  direReference();
  messages::info("pour la garder, recopie ces deux nombres dans REFERENCE_%s (config.h)",
                 ACTIONNEURS[numeroActionneur()].nom);
}

// Demande quoi faire à sequence.cpp, puis le fait faire par mouvements.cpp.
void deciderEtAgir(alignement::Etat etat, const alignement::Resultat &resultat) {
  const sequence::Ordre ordre = sequence::decider(memoire, etat, resultat);
  switch (ordre.action) {
    // Rien de clair : on refait une mesure. Le chronomètre, lui, continue : si ça
    // dure, surveillerDelais() abandonnera en donnant cette raison.
    case sequence::Action::Attendre:
      messages::info("%s", ordre.raison);
      raisonAttente = ordre.raison;
      return;
    case sequence::Action::EnPlace:
    case sequence::Action::Abandon:
      finir(ordre.action, ordre.raison);
      return;
    // Tous les vrais mouvements : on donne l'ordre UNE fois, puis on attend.
    case sequence::Action::AllerADroite:
    case sequence::Action::AllerAGauche:
    case sequence::Action::TournerADroite:
    case sequence::Action::TournerAGauche:
    case sequence::Action::Avancer:
    case sequence::Action::Reculer:
      if (mouvements::executer(ordre)) {
        passerA(Phase::AttendMouvement);
      } else {
        // Ordre refusé par les garde-fous : le calcul a donné n'importe quoi.
        finir(sequence::Action::Abandon, "ordre impossible");
      }
      return;
  }
}

}  // namespace

void tour() {
  // ÉTAPE 1 : écouter la page, le robot, puis les capteurs.
  traiterPage(messages::recevoir());
  traiterRobot(robot::recevoir());
  capteurs::tour(rechercheEnCours());
  surveillerDelais();

  // ÉTAPE 2 : a-t-on une mesure complète ? Il faut 1 seconde pour en faire une,
  // donc presque toujours la réponse est non, et on s'arrête là pour ce tour.
  // ("static" : la variable est gardée d'un tour à l'autre au lieu d'être
  // recréée. Elle est trop grosse pour la petite mémoire des fonctions.)
  static alignement::Mesure mesure;
  if (!capteurs::prendreMesure(mesure)) {
    return;
  }
  // ÉTAPE 3 : calculer où est la boîte.
  alignement::Resultat resultat = {};
  const alignement::Etat etat =
      alignement::calculer(ACTIONNEURS[numeroActionneur()].montage, mesure, resultat);
  if (referenceDemandee) {
    enregistrerReference(etat, resultat);
  }
  // On retire la référence de cet actionneur (0 si on n'en a pas pris).
  const Reference &reference = references[numeroActionneur()];
  if (etat == alignement::Etat::Ok) {
    resultat.angle.v -= reference.angle.v;
    if (resultat.nbBords > 0) {
      resultat.decalage.v -= reference.decalage.v;
    }
  }
  // ÉTAPE 4 : montrer la mesure. On l'envoie même pendant un mouvement : ça
  // permet de voir bouger la boîte en direct dans la page.
  messages::envoyerMesure(mesure, etat, resultat, nomPhase());

  // ÉTAPE 5 : décider et agir, mais seulement si c'est le moment. Au repos ou
  // pendant un mouvement, on ne décide rien.
  if (phase == Phase::Mesure) {
    deciderEtAgir(etat, resultat);
  }
}

}  // namespace pilote
