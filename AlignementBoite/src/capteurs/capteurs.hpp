/*
 * capteurs.hpp : LIRE LES CAPTEURS VL53L8 à travers le multiplexeur.
 *
 * Il y a deux capteurs par actionneur, donc quatre en tout. Ils restent tous
 * allumés, mais on ne lit que les deux de l'actionneur choisi : lire les quatre
 * prendrait trop de temps. Changer d'actionneur est donc immédiat.
 *
 * Les capteurs ont tous la même adresse I2C. Le multiplexeur TCA9548A est
 * comme un aiguillage : on choisit une voie, puis on parle au capteur qui est
 * au bout.
 *
 * Un capteur en panne, ou pas branché, ne bloque pas le programme : il est
 * signalé une fois, puis on réessaie de le démarrer toutes les 2 secondes.
 */
#pragma once

#include "../calculs/alignement.hpp"

namespace capteurs {

// À appeler une fois, dans setup().
void demarrer();

// À appeler à chaque tour de loop(). Lit les trames qui sont arrivées.
// Démarrer un capteur bloque le programme 2 à 3 secondes. Pendant une recherche
// ("rechercheEnCours"), on ne le fait donc que pour les deux capteurs utiles.
void tour(bool rechercheEnCours);

// À appeler au début de chaque recherche : choisit l'actionneur dont on lit les
// capteurs, et repart d'une mesure toute neuve.
void choisir(Actionneur actionneur);
Actionneur actionneurChoisi();

// Donne une mesure complète (TRAMES_PAR_MESURE trames de chaque capteur,
// triées par filtre.cpp). Renvoie false tant qu'elle n'est pas prête : "mesure" n'est
// alors pas modifiée. Quand elle est prête, la mesure suivante commence.
[[nodiscard]] bool prendreMesure(alignement::Mesure &mesure);

// Oublie les trames déjà reçues. Utile quand le banc vient de bouger.
void recommencerMesure();

// Le capteur de ce côté, pour l'actionneur choisi : 0 = gauche, 1 = droite, face à la boîte.
const Capteur &actif(uint8_t cote);

}  // namespace capteurs
