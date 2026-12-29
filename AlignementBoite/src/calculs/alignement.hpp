/*
 * alignement.hpp : LES CALCULS. Rien de matériel ici, donc on peut tester ce
 * fichier sur un PC, sans carte ni capteur.
 *
 * Vu de dessus, quand on est face à la boîte :
 *
 *            _________________
 *           |      boîte      |
 *           |_________________|
 *                   ^ Y (vers la boîte)
 *                   |
 *       capteur ____|____ capteur      X (vers la droite) ---->
 *
 * L'idée, en 4 étapes :
 *   1. chaque case mesurée devient un point (X, Y) sur la table ;
 *   2. on garde les points qui sont sur la boîte, pas ceux du mur derrière ;
 *   3. on trace la droite qui passe au mieux par ces points : c'est la face
 *      de la boîte, et son inclinaison donne l'angle à corriger ;
 *   4. là où la boîte s'arrête, on a ses bords, donc son milieu.
 */
#pragma once

#include <stdint.h>

#include "../reglages/config.h"

namespace alignement {

constexpr uint8_t NB_CAPTEURS = 2;      // 0 = gauche, 1 = droite
constexpr uint8_t NB_COLONNES = 8;
constexpr uint8_t NB_CELLULES = 64;     // 8 lignes de 8 colonnes

// Mesure d'un capteur, déjà triée (voir filtre.hpp). Colonne 0 = la plus à GAUCHE.
struct Grille {
  float distance_mm[NB_CELLULES];
  bool valide[NB_CELLULES];
  float incertitude_mm[NB_CELLULES];  // pour la page et les essais
};

// Ce que voient les deux capteurs au même moment.
struct Mesure {
  Grille capteur[NB_CAPTEURS];
};

// Un point sur la table, vu de dessus. L'origine est au milieu du bord avant
// du banc : x vers la droite, y vers la boîte.
struct Point {
  float x_mm;
  float y_mm;
};

// Une droite : y = a + b * x, comme en cours de maths.
//   a : à quelle distance elle passe devant le milieu du banc
//   b : sa pente. 0 = bien en face. Positif = plus loin à droite qu'à gauche
struct Droite {
  float a_mm;
  float b;
};

// Les colonnes voisines qui voient la boîte, de "debut" à "fin".
// Si les colonnes 3, 4, 5, 6 et 7 la voient : debut = 3 et fin = 7.
struct Groupe {
  bool existe;
  uint8_t debut;
  uint8_t fin;
};

// La réponse du calcul. Il ne suffit pas de donner des nombres : il faut aussi
// savoir dire "je ne vois rien" ou "c'est bizarre".
enum class Etat : uint8_t {
  Ok,               // la face de la boîte est mesurée
  RienVu,           // pas de boîte à portée
  BoutGauche,       // seul le capteur gauche voit la boîte
  BoutDroite,       // seul le capteur droit voit la boîte
  Incoherent,       // les points ne forment pas une face plane
  BoiteAnormale,    // les deux bords sont vus, mais pas à la bonne largeur
};

// Tout ce qu'on a compris de la position de la boîte.
// Les nombres disent ce qu'il FAUT FAIRE, et non où on est : angle = 5 veut
// dire "tourne de 5° à droite".
struct Resultat {
  Degres angle;         // > 0 : il faut tourner à droite. < 0 : à gauche
  Mm decalage;          // > 0 : il faut aller à droite.   < 0 : à gauche
  Mm distance;          // entre le bord avant du banc et la boîte
  uint8_t nbBords;      // 2 : décalage sûr. 1 : estimé. 0 : décalage inconnu
  // Détails, pour l'affichage de la page de debug :
  Droite face;
  Groupe groupe[NB_CAPTEURS];
  bool bordVu[NB_CAPTEURS];
  Mm bord[NB_CAPTEURS]; // position X des bords
};

// Point de la table vu par une colonne d'un capteur, à la distance donnée.
Point pointVu(const PoseCapteur &pose, uint8_t colonne, float distance_mm);

// Calcule l'alignement.
// Attend   : une mesure quelconque, même fausse ou vide.
// Garantit : "resultat" est écrit seulement si le retour est Etat::Ok, et tous
//            ses nombres sont alors finis (jamais NaN ni infini).
[[nodiscard]] Etat calculer(const Montage &montage, const Mesure &mesure, Resultat &resultat);

// Nom d'un état, pour les messages.
const char *nomEtat(Etat etat);

}  // namespace alignement
