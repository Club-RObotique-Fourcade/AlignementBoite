#include "sequence.hpp"

#include <math.h>

namespace sequence {
namespace {

using alignement::Etat;
using alignement::Resultat;

Ordre sansMouvement(Action action, const char *raison) {
  return Ordre{action, Mm{0.0f}, Degres{0.0f}, raison};
}

// Tous les mouvements passent par ici : c'est là qu'on les compte.
Ordre mouvement(Memoire &m, Action action, Mm mm, Degres degres, const char *raison) {
  if (m.mouvements >= MAX_MOUVEMENTS) {
    return sansMouvement(Action::Abandon, "trop de mouvements");
  }
  m.mouvements++;
  return Ordre{action, mm, degres, raison};
}

Ordre reculerPourMieuxVoir(Memoire &m, const char *raison) {
  m.essaisCote = 0;
  if (m.reculs >= MAX_RECULS) {
    return sansMouvement(Action::Abandon, "boîte introuvable malgré les reculs");
  }
  m.reculs++;
  return mouvement(m, Action::Reculer, PAS_RECUL, Degres{0.0f}, raison);
}

Ordre chercherLeReste(Memoire &m, Action cote) {
  if (m.essaisCote >= MAX_ESSAIS_COTE) {
    return reculerPourMieuxVoir(m, "toujours un seul bout de boîte");
  }
  m.essaisCote++;
  return mouvement(m, cote, PAS_BOUT_DE_BOITE, Degres{0.0f}, "un seul bout de boîte vu");
}

// Une mesure bizarre peut être un accident : on remesure avant de réagir.
bool encoreUneChance(Memoire &m) {
  m.mesuresDouteuses++;
  if (m.mesuresDouteuses < MAX_MESURES_DOUTEUSES) {
    return true;
  }
  m.mesuresDouteuses = 0;
  return false;
}

Ordre corriger(Memoire &m, const Resultat &r) {
  if (r.nbBords > 0) {
    m.boiteReconnue = true;
  }
  if (!m.boiteReconnue) {
    // Une face plate sans bord : c'est peut-être un mur, ou on est trop près.
    return reculerPourMieuxVoir(m, "aucun bord vu, boîte ou mur ?");
  }
  if (fabsf(r.angle.v) > TOLERANCE_ANGLE.v) {
    const Action a = r.angle.v > 0.0f ? Action::TournerADroite : Action::TournerAGauche;
    return mouvement(m, a, Mm{0.0f}, Degres{fabsf(r.angle.v)}, "de travers");
  }
  if (r.nbBords > 0 && fabsf(r.decalage.v) > TOLERANCE_DECALAGE.v) {
    const Action a = r.decalage.v > 0.0f ? Action::AllerADroite : Action::AllerAGauche;
    return mouvement(m, a, Mm{fabsf(r.decalage.v)}, Degres{0.0f}, "décalé");
  }
  const float reste = r.distance.v - DISTANCE_PRISE.v;
  if (fabsf(reste) > TOLERANCE_DISTANCE.v) {
    const Action a = reste > 0.0f ? Action::Avancer : Action::Reculer;
    return mouvement(m, a, Mm{fabsf(reste)}, Degres{0.0f}, "distance de prise");
  }
  return sansMouvement(Action::EnPlace, "en face, centré, à la bonne distance");
}

}  // namespace

Ordre decider(Memoire &m, Etat etat, const Resultat &r) {
  const bool douteux = etat == Etat::Incoherent || etat == Etat::BoiteAnormale;
  if (!douteux) {
    m.mesuresDouteuses = 0;
  }
  switch (etat) {
    case Etat::RienVu:
      return sansMouvement(Action::Attendre, "pas de boîte à portée");
    case Etat::BoutGauche:
      return chercherLeReste(m, Action::AllerAGauche);
    case Etat::BoutDroite:
      return chercherLeReste(m, Action::AllerADroite);
    case Etat::Incoherent:
      if (encoreUneChance(m)) {
        return sansMouvement(Action::Attendre, "mesure incohérente, on recommence");
      }
      return reculerPourMieuxVoir(m, "mesures incohérentes");
    case Etat::BoiteAnormale:
      if (encoreUneChance(m)) {
        return sansMouvement(Action::Attendre, "largeur anormale, on recommence");
      }
      return sansMouvement(Action::Abandon, "la largeur ne correspond pas à une boîte");
    case Etat::Ok:
      m.essaisCote = 0;
      return corriger(m, r);
  }
  return sansMouvement(Action::Attendre, "état inconnu");
}

const char *nomAction(Action action) {
  switch (action) {
    case Action::Attendre: return "attendre";
    case Action::AllerADroite: return "allerADroite";
    case Action::AllerAGauche: return "allerAGauche";
    case Action::TournerADroite: return "tournerADroite";
    case Action::TournerAGauche: return "tournerAGauche";
    case Action::Avancer: return "avancer";
    case Action::Reculer: return "reculer";
    case Action::EnPlace: return "enPlace";
    case Action::Abandon: return "abandon";
  }
  return "inconnu";
}

}  // namespace sequence
