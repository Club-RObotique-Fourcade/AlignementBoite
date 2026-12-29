#include "pilote.hpp"

#include "alignement.hpp"
#include "capteurs.hpp"
#include "messages.hpp"
#include "mouvements.hpp"
#include "sequence.hpp"

namespace pilote {
namespace {

enum class Phase : uint8_t {
  Mesure,            // on mesure pour décider le prochain ordre
  AttendMouvement,   // un ordre est donné, on attend qu'il soit fini
  Termine,           // en place, ou boîte abandonnée
};

Phase phase = Phase::Mesure;
sequence::Memoire memoire = {};

// La référence : ce que le programme mesure quand le banc est placé à la main
// parfaitement en face. On la retire ensuite de chaque mesure, ce qui corrige
// les petits défauts de montage.
struct Reference {
  Degres angle;
  Mm decalage;
};
Reference reference = {Degres{0.0f}, Mm{0.0f}};
bool referenceDemandee = false;

const char *nomPhase() {
  switch (phase) {
    case Phase::Mesure: return "Mesure";
    case Phase::AttendMouvement: return "AttendMouvement";
    case Phase::Termine: return "Termine";
  }
  return "Inconnue";
}

void recommencer() {
  phase = Phase::Mesure;
  memoire = sequence::Memoire{};
  capteurs::recommencerMesure();
  messages::info("nouvelle recherche de boîte");
}

void traiterCommande(messages::Commande commande) {
  using messages::Commande;
  switch (commande) {
    case Commande::Aucune:
    case Commande::DebugNon:
      return;
    case Commande::DebugOui:
      messages::envoyerConfig();
      messages::info("debug activé, montage %s", MONTAGE_ACTIF.nom);
      recommencer();
      return;
    case Commande::MouvementFait:
      if (phase != Phase::AttendMouvement) {
        messages::attention("aucun mouvement en attente");
        return;
      }
      // On jette les trames prises pendant le mouvement : elles sont floues.
      capteurs::recommencerMesure();
      phase = Phase::Mesure;
      return;
    case Commande::Recommencer:
      recommencer();
      return;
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

void enregistrerReference(alignement::Etat etat, const alignement::Resultat &r) {
  referenceDemandee = false;
  if (etat != alignement::Etat::Ok || r.nbBords != 2) {
    messages::attention("référence refusée : il faut voir les deux bords de la boîte");
    return;
  }
  reference = Reference{r.angle, r.decalage};
  messages::info("référence : angle %.1f deg, décalage %.0f mm", static_cast<double>(r.angle.v),
                 static_cast<double>(r.decalage.v));
}

void deciderEtAgir(alignement::Etat etat, const alignement::Resultat &r) {
  const sequence::Ordre ordre = sequence::decider(memoire, etat, r);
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
  traiterCommande(messages::recevoir());
  capteurs::tour();

  static alignement::Mesure mesure;  // grosse structure : pas sur la pile
  if (!capteurs::prendreMesure(mesure)) {
    return;
  }
  alignement::Resultat resultat = {};
  const alignement::Etat etat = alignement::calculer(MONTAGE_ACTIF, mesure, resultat);
  if (referenceDemandee) {
    enregistrerReference(etat, resultat);
  }
  if (etat == alignement::Etat::Ok) {
    resultat.angle.v -= reference.angle.v;
    if (resultat.nbBords > 0) {
      resultat.decalage.v -= reference.decalage.v;
    }
  }
  messages::envoyerMesure(mesure, etat, resultat, nomPhase());

  // Tant que personne ne reçoit les ordres, on ne donne pas d'ordre.
  if (phase == Phase::Mesure && messages::debugActif()) {
    deciderEtAgir(etat, resultat);
  }
}

}  // namespace pilote
