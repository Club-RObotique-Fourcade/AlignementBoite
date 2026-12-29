/*
 * pilote.cpp : LE CHEF D'ORCHESTRE, en détail.
 *
 * Si tu ne dois lire qu'un seul fichier, c'est celui-là. Commence par tour(),
 * tout en bas : elle est appelée sans arrêt par loop(), et chaque passage ne
 * dure qu'un instant.
 */
#include "pilote.hpp"

#include "alignement.hpp"
#include "capteurs.hpp"
#include "messages.hpp"
#include "mouvements.hpp"
#include "sequence.hpp"

namespace pilote {
namespace {  // privé à ce fichier

// Où en est-on ? Le programme est toujours dans UNE de ces trois phases :
//
//   Mesure ---- ordre donné ----> AttendMouvement
//     ^                                  |
//     +------- "mouvement fait" ---------+
//     |
//     +---- en place, ou abandon --> Termine (jusqu'à "recommencer")
enum class Phase : uint8_t {
  Mesure,            // on mesure pour décider le prochain ordre
  AttendMouvement,   // un ordre est donné, on attend qu'il soit fini
  Termine,           // en place, ou boîte abandonnée
};

Phase phase = Phase::Mesure;

// Ce que sequence.cpp doit retenir d'une mesure à l'autre (nombre de reculs...)
sequence::Memoire memoire = {};

// La référence, c'est comme la tare d'une balance. On place le banc à la main,
// parfaitement en face de la boîte. Le programme devrait mesurer 0° et 0 mm,
// mais il trouve peut-être 0,8° et 3 mm, parce qu'une vis est un peu de travers.
// On retient ces petites erreurs, et on les retire ensuite de chaque mesure.
struct Reference {
  Degres angle;
  Mm decalage;
};
Reference reference = {Degres{0.0f}, Mm{0.0f}};
bool referenceDemandee = false;

// Le nom de la phase en texte, pour la page.
const char *nomPhase() {
  switch (phase) {
    case Phase::Mesure: return "Mesure";
    case Phase::AttendMouvement: return "AttendMouvement";
    case Phase::Termine: return "Termine";
  }
  return "Inconnue";
}

// Repart de zéro, comme si on arrivait devant une nouvelle boîte.
void recommencer() {
  phase = Phase::Mesure;
  memoire = sequence::Memoire{};
  capteurs::recommencerMesure();
  messages::info("nouvelle recherche de boîte");
}

// Fait ce que la page demande quand on clique sur un bouton.
void traiterCommande(messages::Commande commande) {
  using messages::Commande;
  switch (commande) {
    case Commande::Aucune:
    case Commande::DebugNon:
      return;
    // La page vient de se connecter : on se présente, et on repart de zéro.
    case Commande::DebugOui:
      messages::envoyerConfig();
      messages::info("debug activé, montage %s", MONTAGE_ACTIF.nom);
      recommencer();
      return;
    // Le bouton "Mouvement fait". On ne l'accepte que si on attendait vraiment
    // un mouvement.
    case Commande::MouvementFait:
      if (phase != Phase::AttendMouvement) {
        messages::attention("aucun mouvement en attente");
        return;
      }
      // Les trames prises pendant que le banc bougeait mélangent plusieurs
      // positions, comme une photo floue : on les jette avant de remesurer.
      capteurs::recommencerMesure();
      phase = Phase::Mesure;
      return;
    case Commande::Recommencer:
      recommencer();
      return;
    // On ne prend pas la référence tout de suite : on attend une mesure toute
    // neuve. Elle sera enregistrée dans tour().
    case Commande::Reference:
      capteurs::recommencerMesure();
      referenceDemandee = true;
      return;
    case Commande::EffacerReference:
      reference = Reference{Degres{0.0f}, Mm{0.0f}};
      messages::info("référence effacée");
      return;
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
  reference = Reference{resultat.angle, resultat.decalage};
  messages::info("référence : angle %.1f deg, décalage %.0f mm",
                 static_cast<double>(resultat.angle.v), static_cast<double>(resultat.decalage.v));
}

// Demande quoi faire à sequence.cpp, puis le fait faire par mouvements.cpp.
void deciderEtAgir(alignement::Etat etat, const alignement::Resultat &resultat) {
  const sequence::Ordre ordre = sequence::decider(memoire, etat, resultat);
  switch (ordre.action) {
    case sequence::Action::Attendre:
      messages::info("%s", ordre.raison);
      return;
    case sequence::Action::EnPlace:
      messages::info("EN PLACE : %s", ordre.raison);
      messages::envoyerOrdre("enPlace", 0.0f, "", ordre.raison);
      phase = Phase::Termine;
      return;
    case sequence::Action::Abandon:
      messages::attention("ABANDON : %s", ordre.raison);
      messages::envoyerOrdre("abandon", 0.0f, "", ordre.raison);
      phase = Phase::Termine;
      return;
    // Tous les vrais mouvements : on donne l'ordre UNE fois, puis on attend.
    case sequence::Action::AllerADroite:
    case sequence::Action::AllerAGauche:
    case sequence::Action::TournerADroite:
    case sequence::Action::TournerAGauche:
    case sequence::Action::Avancer:
    case sequence::Action::Reculer:
      if (mouvements::executer(ordre)) {
        phase = Phase::AttendMouvement;
      }
      return;
  }
}

}  // namespace

void tour() {
  // ÉTAPE 1 : écouter la page, puis les capteurs.
  traiterCommande(messages::recevoir());
  capteurs::tour();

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
  const alignement::Etat etat = alignement::calculer(MONTAGE_ACTIF, mesure, resultat);
  if (referenceDemandee) {
    enregistrerReference(etat, resultat);
  }
  // On retire la référence (0 si on n'en a pas pris).
  if (etat == alignement::Etat::Ok) {
    resultat.angle.v -= reference.angle.v;
    if (resultat.nbBords > 0) {
      resultat.decalage.v -= reference.decalage.v;
    }
  }
  // ÉTAPE 4 : montrer la mesure. On l'envoie même pendant un mouvement : ça
  // permet de voir bouger la boîte en direct dans la page.
  messages::envoyerMesure(mesure, etat, resultat, nomPhase());

  // ÉTAPE 5 : décider et agir, mais seulement si c'est le moment. Pendant un
  // mouvement on ne décide rien, et si la page n'écoute pas non plus :
  // personne ne recevrait l'ordre.
  if (phase == Phase::Mesure && messages::debugActif()) {
    deciderEtAgir(etat, resultat);
  }
}

}  // namespace pilote
