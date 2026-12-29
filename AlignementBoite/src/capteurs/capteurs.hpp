/*
 * capteurs.hpp : LIRE LES DEUX CAPTEURS VL53L8 à travers le multiplexeur.
 *
 * Les capteurs ont tous la même adresse I2C. Le multiplexeur TCA9548A est
 * comme un aiguillage : on choisit une voie, puis on parle au capteur qui est
 * au bout.
 *
 * Un capteur en panne ne bloque pas le programme : il est signalé, puis
 * redémarré toutes les 2 secondes.
 */
#pragma once

#include "../calculs/alignement.hpp"

namespace capteurs {

// À appeler une fois, dans setup().
void demarrer();

// À appeler à chaque tour de loop(). Lit les trames qui sont arrivées.
void tour();

// Donne une mesure complète (TRAMES_PAR_MESURE trames de chaque capteur,
// triées par filtre.cpp). Renvoie false tant qu'elle n'est pas prête : "mesure" n'est
// alors pas modifiée. Quand elle est prête, la mesure suivante commence.
[[nodiscard]] bool prendreMesure(alignement::Mesure &mesure);

// Oublie les trames déjà reçues. Utile quand le banc vient de bouger.
void recommencerMesure();

// Le capteur actif de ce côté : 0 = gauche, 1 = droite, face à la boîte.
const Capteur &actif(uint8_t cote);

}  // namespace capteurs
