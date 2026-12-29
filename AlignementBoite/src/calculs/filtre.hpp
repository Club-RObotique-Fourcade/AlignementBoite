/*
 * filtre.hpp : TRIER LES MESURES. Rien de matériel ici, testable sur PC.
 *
 * Le capteur mesure très vite, et de temps en temps une case ne répond pas
 * ou donne une valeur folle. On garde donc 10 mesures de la même case, et on
 * en tire une seule valeur fiable :
 *
 *   10 mesures :  201  199  ---  203  640  200  198  202  201  200
 *   1. on enlève les mesures refusées (---) ou trop incertaines
 *   2. on les range, et on prend celle du milieu : la MÉDIANE (201)
 *   3. on jette ce qui est trop loin d'elle (640)
 *   4. on fait la moyenne du reste : 200,5
 *
 * Pourquoi pas une simple moyenne ? Parce que le 640 la ferait monter à 249.
 */
#pragma once

#include <stdint.h>

#include "../reglages/config.h"

namespace filtre {

// Une mesure d'une case, telle que le capteur la donne
struct Echantillon {
  int16_t distance_mm;
  uint16_t incertitude_mm;  // "sigma" chez ST : le bruit estimé
  uint8_t statut;           // 5 = sûr, 9 = moyen (deux objets mélangés ?)
};

struct Valeur {
  float distance_mm;
  float incertitude_mm;     // moyenne des mesures gardées
};

// Tire une valeur fiable de plusieurs mesures d'une même case.
// Attend   : au plus TRAMES_PAR_MESURE échantillons, au contenu quelconque.
// Garantit : renvoie true et écrit "valeur" seulement si au moins
//            TRAMES_VALIDES_MIN mesures sont d'accord entre elles.
[[nodiscard]] bool filtrer(const Echantillon *echantillons, uint8_t nombre, Valeur &valeur);

}  // namespace filtre
