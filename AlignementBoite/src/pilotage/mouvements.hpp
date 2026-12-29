/*
 * mouvements.hpp : LES ORDRES DONNÉS AU ROBOT, toujours FACE À LA BOÎTE.
 *
 * L'ordre part soit vers le vrai robot (fils Rx/Tx), soit vers la page de debug
 * si elle est connectée : elle joue alors le rôle du robot. Le reste du
 * programme n'a pas à savoir lequel des deux écoute.
 *
 * C'est le robot qui traduit : "à droite" face à la boîte peut être, pour lui,
 * une diagonale.
 */
#pragma once

#include "../calculs/sequence.hpp"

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

// Annonce la fin de la recherche : EnPlace ou Abandon.
void annoncerFin(sequence::Action action, const char *raison);

}  // namespace mouvements
