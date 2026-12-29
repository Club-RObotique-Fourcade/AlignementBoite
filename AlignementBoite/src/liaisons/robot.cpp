/*
 * robot.cpp : PARLER AVEC LE ROBOT, en détail.
 *
 * "Serial"  est le câble USB, pour la page de debug.
 * "Serial1" est la liaison sur les broches Tx et Rx, pour le robot.
 * Ce sont deux conversations séparées : elles ne se mélangent jamais.
 */
#include "robot.hpp"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "ligne.hpp"
#include "messages.hpp"

namespace robot {
namespace {  // privé à ce fichier

// On lit au plus 64 lettres par tour, pour laisser vivre le reste du programme.
constexpr uint8_t OCTETS_MAX_PAR_TOUR = 64;
// Pendant qu'on démarre un capteur (2 à 3 s), on n'écoute pas. Les lettres
// attendent alors dans une file : on la prend assez grande.
constexpr size_t FILE_ATTENTE = 128;

// Place pour une trame envoyée. La plus longue fait une cinquantaine de lettres.
constexpr size_t LONGUEUR_TRAME = 96;

ligne::Ligne recu = {};

// Transforme un mot reçu en Commande.
Commande comprendre(const char *texte) {
  if (strcmp(texte, "CHERCHER GAUCHE") == 0) {
    return Commande::ChercherGauche;
  }
  if (strcmp(texte, "CHERCHER DROITE") == 0) {
    return Commande::ChercherDroite;
  }
  if (strcmp(texte, "CHERCHER") == 0) {
    return Commande::ChercherSansCote;
  }
  if (strcmp(texte, "FAIT") == 0) {
    return Commande::MouvementFait;
  }
  if (strcmp(texte, "STOP") == 0) {
    return Commande::Stop;
  }
  return Commande::Inconnue;
}

const char *motReponse(Reponse reponse) {
  switch (reponse) {
    case Reponse::Pret: return "PRET";
    case Reponse::Recherche: return "RECHERCHE";
    case Reponse::Stoppe: return "STOPPE";
    case Reponse::Erreur: return "ERREUR";
  }
  return "ERREUR";
}

// Le mot envoyé pour chaque action. Ce sont les mots décrits dans robot.hpp.
const char *motAction(sequence::Action action) {
  using sequence::Action;
  switch (action) {
    case Action::AllerADroite: return "DROITE";
    case Action::AllerAGauche: return "GAUCHE";
    case Action::TournerADroite: return "TOURNER_DROITE";
    case Action::TournerAGauche: return "TOURNER_GAUCHE";
    case Action::Avancer: return "AVANCER";
    case Action::Reculer: return "RECULER";
    case Action::EnPlace: return "EN_PLACE";
    case Action::Abandon: return "ABANDON";
    case Action::Attendre: return "ERREUR";  // n'est jamais envoyé au robot
  }
  return "ERREUR";
}

// Toutes les trames passent par ici. C'est le même texte dans les deux cas :
// seul le câble change (Tx pour le robot, USB pour la page).
void envoyerTrame(const char *trame) {
  if (messages::debugActif()) {
    messages::envoyerTrameRobot(trame);
  } else {
    Serial1.printf("%s\n", trame);
  }
}

// Un mot, puis la raison s'il y en a une.
void envoyer(const char *mot, const char *raison) {
  char trame[LONGUEUR_TRAME];
  snprintf(trame, sizeof(trame), "%s%s%s", mot, raison[0] == '\0' ? "" : " ", raison);
  envoyerTrame(trame);
}

}  // namespace

void demarrer() {
  Serial1.setTX(BROCHE_ROBOT_TX);
  Serial1.setRX(BROCHE_ROBOT_RX);
  Serial1.setFIFOSize(FILE_ATTENTE);
  Serial1.begin(VITESSE_ROBOT);
  // Si aucun robot n'est branché, le fil Rx est "en l'air" : il capte des
  // parasites, et on croirait recevoir des lettres. Cette résistance interne le
  // tient au niveau haut, qui veut dire "personne ne parle".
  gpio_pull_up(BROCHE_ROBOT_RX);
  // Si la carte redémarre en pleine recherche, ce mot prévient le robot.
  repondre(Reponse::Pret, "");
}

Commande recevoir() {
  for (uint8_t i = 0; i < OCTETS_MAX_PAR_TOUR && Serial1.available() > 0; i++) {
    const int octet = Serial1.read();
    if (octet < 0) {
      break;
    }
    // Une ligne vide ne veut rien dire : on passe à la suite.
    if (ligne::ajouter(recu, static_cast<uint8_t>(octet)) && recu.texte[0] != '\0') {
      return comprendre(recu.texte);
    }
  }
  return Commande::Aucune;
}

void repondre(Reponse reponse, const char *raison) { envoyer(motReponse(reponse), raison); }

void donnerOrdre(sequence::Action action, float valeur) {
  char trame[LONGUEUR_TRAME];
  snprintf(trame, sizeof(trame), "%s %.1f", motAction(action), static_cast<double>(valeur));
  envoyerTrame(trame);
}

void annoncerFin(sequence::Action action, const char *raison) {
  // EN_PLACE se suffit à lui-même. Pour un abandon, on dit pourquoi.
  envoyer(motAction(action), action == sequence::Action::Abandon ? raison : "");
}

void mettreDeCote() { Serial1.print("ABANDON page de debug connectée\n"); }

}  // namespace robot
