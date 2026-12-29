/*
 * sequence.hpp : LA DÉCISION. À partir d'une mesure, quel est le prochain
 * mouvement ? Rien de matériel ici non plus : testable sur PC.
 *
 * L'ordre des corrections :
 *   on ne voit qu'un bout ?  -> aller 5 cm de ce côté, sinon reculer
 *   de travers ?             -> tourner
 *   décalé ?                 -> aller à droite ou à gauche
 *   trop loin ?              -> avancer jusqu'à la distance de prise
 *   tout est bon             -> en place !
 */
#pragma once

#include <stdint.h>

#include "alignement.hpp"

namespace sequence {

enum class Action : uint8_t {
  Attendre,         // rien à faire pour l'instant, on remesure
  AllerADroite,
  AllerAGauche,
  TournerADroite,
  TournerAGauche,
  Avancer,
  Reculer,
  EnPlace,          // terminé : la boîte peut être prise
  Abandon,          // terminé : on laisse cette boîte
};

// Un ordre : une action et sa valeur (toujours positive), par exemple
// "AllerADroite, 32 mm, parce que : décalé".
// "mm" sert aux déplacements, "degres" aux rotations.
struct Ordre {
  Action action;
  Mm mm;
  Degres degres;
  const char *raison;
};

// Ce dont il faut se souvenir d'une mesure à l'autre. Sans mémoire, le programme
// ferait 5 cm à droite, puis encore 5 cm, puis encore, sans jamais se dire que
// ça ne marche pas.
struct Memoire {
  uint8_t essaisCote;       // combien de fois on a déjà fait 5 cm de côté
  bool boiteReconnue;       // on a vu un bord : c'est une boîte, pas un mur
  uint8_t reculs;           // combien de fois on a reculé pour mieux voir
  uint8_t mouvements;       // combien de mouvements en tout pour cette boîte
  uint8_t mesuresDouteuses; // combien de mesures bizarres à la suite
};

// Choisit le prochain ordre.
// Attend   : "resultat" n'est lu que si l'état est Ok.
// Garantit : au bout de MAX_MOUVEMENTS mouvements, la réponse est EnPlace,
//            Attendre ou Abandon : le robot ne tourne jamais en rond.
[[nodiscard]] Ordre decider(Memoire &memoire, alignement::Etat etat,
                            const alignement::Resultat &resultat);

const char *nomAction(Action action);

}  // namespace sequence
