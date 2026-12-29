/*
 * ligne.hpp : RECONSTITUER UN MOT, lettre par lettre.
 *
 * Sur un câble série, les lettres arrivent une par une : F, puis A, puis I...
 * On les range à la suite, jusqu'au retour à la ligne (\n) qui veut dire "le mot
 * est fini". La page (USB) et le robot (Rx/Tx) s'en servent tous les deux.
 *
 * Rien de matériel ici : on peut tester ce fichier sur PC.
 */
#pragma once

#include <stdint.h>

namespace ligne {

constexpr uint8_t TAILLE = 32;  // 31 lettres, plus le zéro qui termine un texte en C

struct Ligne {
  char texte[TAILLE];
  uint8_t longueur;   // combien de lettres on a déjà
  bool tropLongue;    // ça ne tient pas : on jettera tout
};

// Ajoute une lettre reçue.
// Garantit : renvoie true quand un mot est complet, il est alors dans "texte".
//            Une ligne trop longue donne le mot "?", que personne ne connaît.
//            On n'écrit jamais en dehors de "texte", quoi qu'on reçoive.
[[nodiscard]] bool ajouter(Ligne &ligne, uint8_t lettre);

}  // namespace ligne
