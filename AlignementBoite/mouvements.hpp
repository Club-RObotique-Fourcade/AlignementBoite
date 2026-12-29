/*
 * mouvements.hpp : LES ORDRES DONNÉS AU ROBOT, toujours FACE À LA BOÎTE.
 *
 * Pour l'instant le robot n'est pas branché : chaque fonction envoie juste un
 * message à la page de debug. Le jour où il le sera, seul l'intérieur de ces
 * fonctions changera, le reste du programme ne bougera pas.
 *
 * C'est le robot qui traduit : "à droite" face à la boîte peut être, pour lui,
 * une diagonale.
 */
#pragma once

#include "sequence.hpp"

namespace mouvements {

// Les valeurs sont toujours positives : c'est le nom qui donne le sens.
// Renvoie false si la valeur est refusée (négative, nulle, trop grande, NaN).
[[nodiscard]] bool allerADroite(Mm distance, const char *raison);
[[nodiscard]] bool allerAGauche(Mm distance, const char *raison);
[[nodiscard]] bool avancer(Mm distance, const char *raison);
[[nodiscard]] bool reculer(Mm distance, const char *raison);
[[nodiscard]] bool tournerADroite(Degres angle, const char *raison);
[[nodiscard]] bool tournerAGauche(Degres angle, const char *raison);

// Appelle la bonne fonction pour cet ordre. Renvoie true seulement si un
// mouvement a vraiment été demandé.
[[nodiscard]] bool executer(const sequence::Ordre &ordre);

}  // namespace mouvements
