/*
 * pilote.hpp : LE CHEF D'ORCHESTRE. Il relie les autres fichiers entre eux :
 *
 *   capteurs -> alignement -> sequence -> mouvements
 *   (mesurer)   (calculer)    (décider)   (donner l'ordre)
 *
 * Au démarrage, il ne fait rien : il attend que le robot (ou la page de debug qui
 * joue son rôle) dise CHERCHER GAUCHE ou CHERCHER DROITE.
 *
 * Après chaque ordre, il attend "mouvement fait" avant de décider la suite.
 * Sinon il donnerait des ordres sans arrêt pendant que le robot bouge.
 */
#pragma once

namespace pilote {

// À appeler à chaque tour de loop(). Ne bloque pas.
void tour();

}  // namespace pilote
