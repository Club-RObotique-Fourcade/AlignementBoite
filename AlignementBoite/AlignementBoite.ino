/*
 * Projet    : Alignement sur une boîte avec deux capteurs VL53L8
 * Auteurs   : Valentin B.
 * But       : Dire au robot comment se placer face à une boîte pour la prendre :
 *             tourner, aller à droite ou à gauche, avancer, reculer.
 *
 * 7.2.0  28/12/2026  Nombre de rangées réglable dans config.h (2, 3 ou 4)
 * 7.1.0  28/12/2026  Tri des mesures (médiane et incertitude), trames brutes dans
 *                    les essais, montage 235 mm à 10° par défaut
 * 7.0.0  28/12/2026  Réécriture en plusieurs fichiers, montages du nouveau banc,
 *                    mur derrière la boîte, suite de mouvements, page de debug
 * 6.0.0  22/12/2026  Calcul de l'angle et du décalage avec les deux capteurs
 *
 * Signature : 3028363f307f
 */

/*
 * PAR OÙ COMMENCER ?
 *   config.h       tous les réglages (le seul fichier à modifier d'habitude)
 *   pilote.cpp     le chef d'orchestre, à lire en premier
 *   capteurs.cpp   lire les capteurs
 *   filtre.cpp     trier les mesures (enlever les valeurs folles)
 *   alignement.cpp les calculs (angle, décalage, distance)
 *   sequence.cpp   choisir le prochain mouvement
 *   mouvements.cpp donner l'ordre (en debug pour l'instant)
 *   messages.cpp   parler avec la page page_debug.html
 */
#include "capteurs.hpp"
#include "config.h"
#include "messages.hpp"
#include "pilote.hpp"

void setup() {
  messages::demarrer();
  capteurs::demarrer();
  rp2040.wdt_begin(CHIEN_DE_GARDE_MS);
}

void loop() {
  rp2040.wdt_reset();  // "je suis vivant"
  pilote::tour();
}
