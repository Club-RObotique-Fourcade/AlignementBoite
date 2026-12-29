/*
 * sequence.cpp : LA DÉCISION, en détail.
 *
 * Imagine que tu guides quelqu'un qui a les yeux bandés vers la boîte. Tu ne
 * lui donnes qu'une consigne à la fois, tu regardes le résultat, et tu donnes
 * la suivante. Ce fichier fait exactement ça.
 *
 * Il ne bouge rien lui-même : il répond seulement "voilà ce qu'il faut faire".
 *
 * Pour bien lire : commence par decider(), vers le bas du fichier.
 */
#include "sequence.hpp"

#include <math.h>

namespace sequence {
namespace {  // privé à ce fichier

using alignement::Etat;
using alignement::Resultat;

// Une réponse où le robot ne bouge pas : attendre, en place, ou abandon.
Ordre sansMouvement(Action action, const char *raison) {
  return Ordre{action, Mm{0.0f}, Degres{0.0f}, raison};
}

// Une réponse où le robot bouge.
// TOUS les mouvements passent par ici, exprès : comme ça on est sûr de les
// compter. Si on en a déjà fait trop, on abandonne. Sans cette limite, le robot
// pourrait hésiter devant la même boîte jusqu'à la fin du match.
Ordre mouvement(Memoire &memoire, Action action, Mm mm, Degres degres, const char *raison) {
  if (memoire.mouvements >= MAX_MOUVEMENTS) {
    return sansMouvement(Action::Abandon, "trop de mouvements");
  }
  memoire.mouvements++;
  return Ordre{action, mm, degres, raison};
}

// Reculer donne une vue plus large, comme quand on recule pour prendre une
// photo de groupe. Mais si deux reculs n'ont rien donné, un troisième ne
// servira à rien : on laisse cette boîte.
Ordre reculerPourMieuxVoir(Memoire &memoire, const char *raison) {
  memoire.essaisCote = 0;  // après le recul, on aura de nouveau droit aux 5 cm
  if (memoire.reculs >= MAX_RECULS) {
    return sansMouvement(Action::Abandon, "boîte introuvable malgré les reculs");
  }
  memoire.reculs++;
  return mouvement(memoire, Action::Reculer, PAS_RECUL, Degres{0.0f}, raison);
}

// Un seul capteur voit la boîte : elle dépasse de ce côté-là. On fait 5 cm vers
// ce capteur. Si on l'a déjà fait et que ça n'a pas suffi, on recule.
Ordre chercherLeReste(Memoire &memoire, Action cote) {
  if (memoire.essaisCote >= MAX_ESSAIS_COTE) {
    return reculerPourMieuxVoir(memoire, "toujours un seul bout de boîte");
  }
  memoire.essaisCote++;
  return mouvement(memoire, cote, PAS_BOUT_DE_BOITE, Degres{0.0f}, "un seul bout de boîte vu");
}

// Une mesure bizarre peut être un simple accident : quelqu'un qui passe la
// main, un reflet... On ne réagit qu'à la troisième mesure bizarre À LA SUITE.
// Renvoie true tant qu'il faut juste recommencer la mesure.
bool encoreUneChance(Memoire &memoire) {
  memoire.mesuresDouteuses++;
  if (memoire.mesuresDouteuses < MAX_MESURES_DOUTEUSES) {
    return true;
  }
  memoire.mesuresDouteuses = 0;
  return false;
}

// La face de la boîte est bien mesurée : quelle est la correction suivante ?
//
// L'ordre des tests est important. On corrige l'angle EN PREMIER, car tant
// qu'on est de travers, avancer nous fait partir de travers. La distance vient
// en dernier, car plus on est près, moins on voit les bords.
Ordre corriger(Memoire &memoire, const Resultat &resultat) {
  // Est-ce vraiment une boîte ? Un mur aussi est une face bien plate ! La
  // différence, c'est qu'une boîte a des bords. Dès qu'on en a vu un, on s'en
  // souvient : de tout près, il est normal de ne plus les voir.
  if (resultat.nbBords > 0) {
    memoire.boiteReconnue = true;
  }
  if (!memoire.boiteReconnue) {
    return reculerPourMieuxVoir(memoire, "aucun bord vu, boîte ou mur ?");
  }

  // fabsf donne la valeur sans son signe : -5 devient 5. On regarde d'abord SI
  // l'erreur est trop grande, puis le signe dit de quel côté corriger.

  // 1. Est-on de travers ?
  if (fabsf(resultat.angle.v) > TOLERANCE_ANGLE.v) {
    const Action sens =
        resultat.angle.v > 0.0f ? Action::TournerADroite : Action::TournerAGauche;
    return mouvement(memoire, sens, Mm{0.0f}, Degres{fabsf(resultat.angle.v)}, "de travers");
  }
  // 2. Est-on décalé ? (Sans bord visible, on ne peut pas le savoir.)
  if (resultat.nbBords > 0 && fabsf(resultat.decalage.v) > TOLERANCE_DECALAGE.v) {
    const Action sens =
        resultat.decalage.v > 0.0f ? Action::AllerADroite : Action::AllerAGauche;
    return mouvement(memoire, sens, Mm{fabsf(resultat.decalage.v)}, Degres{0.0f}, "décalé");
  }
  // 3. Est-on à la bonne distance ? "reste" est ce qu'il reste à parcourir.
  //    S'il est négatif, on est trop près : il faut reculer un peu.
  const float reste = resultat.distance.v - DISTANCE_PRISE.v;
  if (fabsf(reste) > TOLERANCE_DISTANCE.v) {
    const Action sens = reste > 0.0f ? Action::Avancer : Action::Reculer;
    return mouvement(memoire, sens, Mm{fabsf(reste)}, Degres{0.0f}, "distance de prise");
  }
  // 4. Rien à corriger : c'est gagné.
  return sansMouvement(Action::EnPlace, "en face, centré, à la bonne distance");
}

}  // namespace

// Le point de départ : selon ce que voient les capteurs, que fait-on ?
Ordre decider(Memoire &memoire, Etat etat, const Resultat &resultat) {
  // Une mesure normale efface le compteur des mesures bizarres : on ne compte
  // que celles qui se suivent.
  const bool douteux = etat == Etat::Incoherent || etat == Etat::BoiteAnormale;
  if (!douteux) {
    memoire.mesuresDouteuses = 0;
  }

  // Il n'y a pas de "default" dans ce switch, et c'est voulu : si un jour on
  // ajoute un état et qu'on l'oublie ici, le compilateur nous préviendra.
  switch (etat) {
    case Etat::RienVu:
      return sansMouvement(Action::Attendre, "pas de boîte à portée");

    // Le capteur gauche voit la boîte, pas le droit : elle est plus à gauche.
    case Etat::BoutGauche:
      return chercherLeReste(memoire, Action::AllerAGauche);
    case Etat::BoutDroite:
      return chercherLeReste(memoire, Action::AllerADroite);

    // Les mesures ne ressemblent pas à une face plate.
    case Etat::Incoherent:
      if (encoreUneChance(memoire)) {
        return sansMouvement(Action::Attendre, "mesure incohérente, on recommence");
      }
      return reculerPourMieuxVoir(memoire, "mesures incohérentes");

    // Sûrement une boîte tombée contre une autre : si ça se confirme, mieux
    // vaut ne pas essayer de la prendre.
    case Etat::BoiteAnormale:
      if (encoreUneChance(memoire)) {
        return sansMouvement(Action::Attendre, "largeur anormale, on recommence");
      }
      return sansMouvement(Action::Abandon, "la largeur ne correspond pas à une boîte");

    // Tout va bien : on corrige la position.
    case Etat::Ok:
      memoire.essaisCote = 0;
      return corriger(memoire, resultat);
  }
  return sansMouvement(Action::Attendre, "état inconnu");
}

// Le nom d'une action en texte, pour l'afficher.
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
