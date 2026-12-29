/*
 * Projet    : Alignement sur une boîte avec deux capteurs VL53L8
 * Auteurs   : Valentin B.
 * But       : Dire au robot comment se placer face à une boîte pour la prendre :
 *             tourner, aller à droite ou à gauche, avancer, reculer.
 *
 * 9.0.0  29/12/2026  Le robot choisit l'actionneur : CHERCHER GAUCHE ou DROITE
 * 8.3.2  29/12/2026  Page de debug : il manquait des images dans les essais
 * 8.3.1  29/12/2026  Fichier sketch.yaml, pour l'extension VS Code Arduino Maker
 *                    Workshop
 * 8.3.0  29/12/2026  La page montre les vraies trames échangées avec le robot
 * 8.2.0  29/12/2026  Référence du montage gardée dans config.h
 * 8.1.0  29/12/2026  Page de debug : un seul bouton pour enregistrer un essai
 * 8.0.1  28/12/2026  Fichiers rangés dans des dossiers, aucun changement de calcul
 * 8.0.0  28/12/2026  Liaison avec la Pico du robot junior (Rx/Tx). La page de
 *                    debug joue le rôle du robot quand elle est connectée
 * 7.2.1  28/12/2026  Commentaires et noms plus clairs, aucun changement de calcul
 * 7.2.0  28/12/2026  Nombre de rangées réglable dans config.h (2, 3 ou 4)
 * 7.1.0  28/12/2026  Tri des mesures (médiane et incertitude), trames brutes dans
 *                    les essais, montage 235 mm à 10° par défaut
 * 7.0.0  28/12/2026  Réécriture en plusieurs fichiers, montages du nouveau banc,
 *                    mur derrière la boîte, suite de mouvements, page de debug
 * 6.0.0  22/12/2026  Calcul de l'angle et du décalage avec les deux capteurs
 *
 * Signature : d486cd19e3d2
 */

/*
 * PAR OÙ COMMENCER ?
 *
 *   AlignementBoite.ino      ce fichier : le démarrage, et la boucle
 *   src/                     tout le code (Arduino impose ce nom de dossier)
 *     reglages/
 *       config.h             TOUS les réglages (le seul à modifier d'habitude)
 *       unites.hpp           les millimètres et les degrés
 *     pilotage/
 *       pilote.cpp           le chef d'orchestre, à lire en premier
 *       mouvements.cpp       donner l'ordre, au robot ou à la page
 *     capteurs/
 *       capteurs.cpp         lire les capteurs
 *     calculs/
 *       filtre.cpp           trier les mesures (enlever les valeurs folles)
 *       alignement.cpp       les calculs (angle, décalage, distance)
 *       sequence.cpp         choisir le prochain mouvement
 *     liaisons/
 *       robot.cpp            parler avec le robot (fils Rx et Tx)
 *       messages.cpp         parler avec la page de debug (câble USB)
 *       ligne.cpp            reconstituer un mot reçu lettre par lettre
 *   page/
 *     page_debug.html        la page de debug, à ouvrir avec Chrome ou Edge
 *
 * Dans les #include, "../" veut dire "remonte d'un dossier". Par exemple
 * "../calculs/filtre.hpp" : je remonte, puis j'entre dans calculs.
 *
 * Chaque partie a deux fichiers : le .hpp dit À QUOI ELLE SERT et comment s'en
 * servir, le .cpp montre COMMENT ELLE FAIT. Lis toujours le .hpp en premier.
 *
 * PETIT LEXIQUE, pour les mots de C++ qu'on croise partout ici
 *   constexpr        une constante : une valeur fixée une fois pour toutes
 *   const            cette variable ne changera plus après cette ligne
 *   uint8_t          un nombre entier de 0 à 255 (tient dans un octet)
 *   uint32_t         un entier jusqu'à 4 milliards (pour le temps en ms)
 *   float, 5.0f      un nombre à virgule. Le f évite un calcul plus lent
 *   struct           une boîte qui regroupe plusieurs valeurs
 *   enum class       une liste de choix possibles (Mesure, Termine...)
 *   namespace        un nom de famille. capteurs::demarrer() est la fonction
 *                    demarrer() de la famille "capteurs"
 *   Grille &grille   le & veut dire : pas une copie, l'original
 *   static_cast<X>   "transforme cette valeur en X, je le fais exprès"
 *   static_assert    vérifie un réglage AVANT même de téléverser
 *   [[nodiscard]]    interdit d'ignorer la réponse de cette fonction : elle
 *                    peut échouer, il faut regarder
 *   x ? a : b        si x est vrai alors a, sinon b
 */
#include "src/capteurs/capteurs.hpp"
#include "src/reglages/config.h"
#include "src/liaisons/messages.hpp"
#include "src/pilotage/pilote.hpp"
#include "src/liaisons/robot.hpp"

// setup() est appelée une seule fois, à l'allumage.
void setup() {
  messages::demarrer();
  robot::demarrer();
  capteurs::demarrer();
  // Le chien de garde : si loop() ne donne plus signe de vie pendant 8 secondes,
  // la carte redémarre toute seule. C'est le dernier recours.
  rp2040.wdt_begin(CHIEN_DE_GARDE_MS);
}

// loop() est appelée en boucle, des centaines de fois par seconde. Il ne faut
// donc jamais y attendre longtemps : on fait un petit bout de travail, on rend la
// main, et on revient au tour suivant.
void loop() {
  rp2040.wdt_reset();  // "je suis vivant"
  pilote::tour();
}
