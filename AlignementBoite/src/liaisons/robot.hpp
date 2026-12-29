/*
 * robot.hpp : PARLER AVEC LE ROBOT, par les fils Rx et Tx.
 *
 * Au bout du câble, il y a la Pico du robot junior. On échange des mots en
 * texte simple, un par ligne, à 115200 bauds.
 *
 * CE QUE LE ROBOT PEUT DIRE
 *   CHERCHER GAUCHE      aligne-moi sur la boîte devant mon actionneur gauche
 *   CHERCHER DROITE      pareil, avec l'actionneur droit
 *   FAIT                 le mouvement que tu as demandé est terminé
 *   STOP                 on arrête tout, laisse tomber
 *
 * CE QUE LA CARTE RÉPOND
 *   PRET                 je viens de démarrer, ou la page vient de partir :
 *                        aucune recherche en cours, j'attends CHERCHER
 *   RECHERCHE GAUCHE     bien reçu, je mesure avec cet actionneur (ou DROITE)
 *   DROITE 32.0          va à droite de 32 mm (GAUCHE, AVANCER, RECULER pareil)
 *   TOURNER_DROITE 7.5   tourne à droite de 7,5 degrés (ou TOURNER_GAUCHE)
 *   EN_PLACE             c'est bon, tu peux prendre la boîte
 *   ABANDON raison       je n'y arrive pas, laisse cette boîte
 *   STOPPE               bien reçu STOP
 *   ERREUR raison        je n'ai pas compris, ou ce n'était pas le moment
 *
 * EXEMPLE
 *   robot : CHERCHER DROITE carte : RECHERCHE DROITE
 *                           carte : TOURNER_DROITE 7.5
 *   robot : FAIT            carte : AVANCER 60.0
 *   robot : FAIT            carte : EN_PLACE
 *
 * CHERCHER tout seul est refusé : on ne devine pas de quel côté chercher.
 *
 * Attention, il y a deux gauches ! Dans CHERCHER GAUCHE, c'est l'actionneur gauche
 * du robot. Dans GAUCHE 32.0, c'est un mouvement, donné FACE À LA BOÎTE : au robot
 * de le traduire pour ses roues.
 *
 * Quand la page de debug est connectée, c'est ELLE qui joue le rôle du robot.
 * Elle dit et reçoit exactement les mêmes mots, affichés dans sa case "Trames".
 * Le vrai robot est alors mis de côté : à deux, ils se contrediraient.
 */
#pragma once

#include "../calculs/sequence.hpp"

namespace robot {

// Ce que le robot peut nous demander
enum class Commande : uint8_t {
  Aucune,             // rien reçu
  ChercherGauche,
  ChercherDroite,
  ChercherSansCote,   // CHERCHER tout seul : refusé
  MouvementFait,
  Stop,
  Inconnue,           // un mot qui n'est pas dans la liste
};

// Ce qu'on peut lui répondre, en plus des ordres de mouvement
enum class Reponse : uint8_t {
  Pret,
  Recherche,
  Stoppe,
  Erreur,
};

// À appeler une fois, dans setup().
void demarrer();

// Lit ce que le robot a envoyé. À appeler à chaque tour de loop().
[[nodiscard]] Commande recevoir();

// Les trois fonctions suivantes parlent au robot, ou à la page si elle est là.

// Envoie une réponse. "raison" peut être vide ("").
void repondre(Reponse reponse, const char *raison);

// Envoie un ordre de mouvement. "valeur" est en mm ou en degrés selon l'action.
void donnerOrdre(sequence::Action action, float valeur);

// Annonce la fin de la recherche : EnPlace ou Abandon.
void annoncerFin(sequence::Action action, const char *raison);

// Dit au VRAI robot que la page a pris sa place : inutile qu'il attende.
void mettreDeCote();

}  // namespace robot
