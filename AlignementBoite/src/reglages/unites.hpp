/*
 * unites.hpp : des types pour ne jamais mélanger les millimètres et les degrés.
 *
 * Un "Mm" et un "Degres" contiennent tous les deux un nombre (.v), mais le
 * compilateur refuse de donner l'un à la place de l'autre.
 *   Mm{50.0f}      -> 50 millimètres
 *   Degres{10.0f}  -> 10 degrés
 *
 * Sans ça, rien n'empêcherait d'écrire tourner(50) en pensant à des
 * millimètres : le robot tournerait de 50 degrés, et l'erreur serait
 * très longue à trouver. Ici, le programme refuse simplement de compiler.
 */
#pragma once

struct Mm {
  float v;
};
struct Degres {
  float v;
};
