/*
 * capteurs.cpp : LIRE LES CAPTEURS, en détail.
 *
 * C'est le seul fichier qui touche aux capteurs. Si un jour on change de
 * modèle, c'est lui qu'il faudra modifier, et presque rien d'autre.
 *
 * Pour bien lire : commence par demarrer(), puis tour(), vers le bas.
 * Partout, "cote" vaut 0 pour le capteur gauche et 1 pour le droit.
 */
#include "capteurs.hpp"

#include <Arduino.h>
#include <Wire.h>
#include <vl53l8cx.h>

#include "../calculs/filtre.hpp"
#include "../liaisons/messages.hpp"

namespace capteurs {
namespace {  // privé à ce fichier

using alignement::NB_CAPTEURS;
using alignement::NB_CELLULES;
using alignement::NB_COLONNES;

// Les deux capteurs : vl53[0] est à gauche, vl53[1] à droite. Le -1 dit à la
// bibliothèque qu'on s'occupe nous-mêmes de la broche LPn (voir demarrer()).
VL53L8CX vl53[NB_CAPTEURS] = {VL53L8CX(&Wire, -1), VL53L8CX(&Wire, -1)};

// Une "trame", c'est une photo complète du capteur : 64 distances d'un coup.
// On en garde 10 de suite, pour pouvoir les trier ensuite. Imagine un tableau
// avec 64 lignes (les cases) et 10 colonnes (les photos).
struct Memoire {
  filtre::Echantillon cases[NB_CELLULES][TRAMES_PAR_MESURE];
  uint8_t trames;
};

// Le carnet de santé d'un capteur. Il y en a un par capteur.
struct Suivi {
  bool enMarche;               // true s'il est démarré et qu'il répond
  uint32_t derniereTrame_ms;   // à quel moment on a reçu sa dernière photo
  uint32_t dernierEssai_ms;    // à quel moment on a essayé de le démarrer
  Memoire memoire;
};

Suivi suivi[NB_CAPTEURS] = {};

// La dernière trame reçue, telle que la bibliothèque de ST nous la donne.
// Elle est très grosse. Si on la déclarait dans une fonction, elle irait dans
// une petite mémoire (la "pile") et risquerait de la faire déborder.
VL53L8CX_ResultsData trame;

// Règle l'aiguillage sur ce capteur, et vérifie qu'il est bien là.
//
// À faire avant CHAQUE discussion avec un capteur, pour deux raisons :
//   - les deux capteurs ont la même adresse : sans l'aiguillage, on ne sait pas
//     auquel on parle ;
//   - la bibliothèque de ST attend pour toujours la réponse d'un capteur
//     débranché, et tout le programme se figerait.
[[nodiscard]] bool brancher(uint8_t cote) {
  // Parler en I2C, c'est comme envoyer une lettre : on écrit l'adresse, on met
  // le contenu, on poste. endTransmission() renvoie 0 si quelqu'un l'a reçue.
  //
  // Le multiplexeur attend un octet où chaque bit commande une voie. "1 << 5"
  // met à 1 le bit numéro 5, et seulement lui : la voie 5 s'ouvre.
  Wire.beginTransmission(ADRESSE_MULTIPLEXEUR);
  Wire.write(static_cast<uint8_t>(1U << actif(cote).voie));
  if (Wire.endTransmission() != 0) {
    messages::erreur("le multiplexeur ne répond pas");
    return false;
  }
  // Lettre vide au capteur, juste pour voir s'il est là (un "ping").
  Wire.beginTransmission(ADRESSE_VL53L8);
  if (Wire.endTransmission() != 0) {
    messages::erreur("%s ne répond pas (voie %u)", actif(cote).nom,
                     static_cast<unsigned>(actif(cote).voie));
    return false;
  }
  return true;
}

// Démarre un capteur.
//
// Le VL53L8 perd son programme interne quand on coupe le courant. À chaque
// démarrage, il faut donc le lui renvoyer en entier : 2 à 3 secondes.
[[nodiscard]] bool lancer(uint8_t cote) {
  if (!brancher(cote)) {
    return false;
  }
  messages::info("démarrage de %s", actif(cote).nom);
  // Le chien de garde redémarre la carte si on ne lui dit rien pendant 8 s.
  // La suite est longue : on lui fait signe avant et après.
  rp2040.wdt_reset();
  // Cinq étapes à la suite. Avec &&, on s'arrête à la première qui échoue :
  // inutile de régler la fréquence d'un capteur qui n'a pas démarré.
  const bool ok = vl53[cote].begin() == 0 &&
                  vl53[cote].init() == VL53L8CX_STATUS_OK &&
                  vl53[cote].set_resolution(VL53L8CX_RESOLUTION_8X8) == VL53L8CX_STATUS_OK &&
                  vl53[cote].set_ranging_frequency_hz(FREQUENCE_HZ) == VL53L8CX_STATUS_OK &&
                  vl53[cote].start_ranging() == VL53L8CX_STATUS_OK;
  rp2040.wdt_reset();
  if (ok) {
    messages::info("%s mesure", actif(cote).nom);
  } else {
    messages::erreur("%s : échec du démarrage", actif(cote).nom);
  }
  return ok;
}

// Range la trame qu'on vient de recevoir à la suite des autres.
// On garde tout, même les mesures mauvaises : c'est filtre.cpp qui fera le tri.
void ajouterTrame(uint8_t cote) {
  Memoire &memoire = suivi[cote].memoire;
  if (memoire.trames >= TRAMES_PAR_MESURE) {
    return;  // ce capteur a fini, on attend l'autre
  }
  for (uint8_t cellule = 0; cellule < NB_CELLULES; cellule++) {
    // Les 64 cases arrivent à la file. Pour retrouver la ligne et la colonne,
    // on divise par 8 : la case 29 est en ligne 3 (29 / 8) et en colonne 5
    // (le reste de la division, que donne le signe %).
    const uint8_t ligne = cellule / NB_COLONNES;
    const uint8_t colonneLue = cellule % NB_COLONNES;
    // Selon comment le capteur est vissé, l'image peut être en miroir. Dans ce
    // cas on retourne les colonnes : 0 devient 7, 1 devient 6, etc. Après
    // cette ligne, la colonne 0 est toujours à gauche.
    const uint8_t colonne = actif(cote).colonne0AGauche
                                ? colonneLue
                                : static_cast<uint8_t>(NB_COLONNES - 1 - colonneLue);
    const uint8_t caseRangee = static_cast<uint8_t>(ligne * NB_COLONNES + colonne);
    memoire.cases[caseRangee][memoire.trames] = filtre::Echantillon{
        trame.distance_mm[cellule], trame.range_sigma_mm[cellule], trame.target_status[cellule]};
  }
  // La trame brute part aussi vers la page, pour les fichiers d'essai.
  filtre::Echantillon brute[NB_CELLULES];
  for (uint8_t i = 0; i < NB_CELLULES; i++) {
    brute[i] = memoire.cases[i][memoire.trames];
  }
  messages::envoyerTrame(cote, brute);
  memoire.trames++;
}

// Demande à un capteur s'il a une nouvelle trame, et la range si oui.
// Renvoie false si le capteur a un problème : il faudra le redémarrer.
[[nodiscard]] bool lire(uint8_t cote) {
  if (!brancher(cote)) {
    return false;
  }
  // On demande d'abord si une trame est prête. Le capteur en fait 10 par
  // seconde, et loop() tourne bien plus vite : le plus souvent, c'est non.
  uint8_t prete = 0;
  if (vl53[cote].check_data_ready(&prete) != VL53L8CX_STATUS_OK) {
    messages::erreur("%s : erreur de lecture", actif(cote).nom);
    return false;
  }
  if (prete == 0) {
    // millis() donne le temps depuis l'allumage. La différence dit donc depuis
    // combien de temps on attend. Plus d'une seconde, ce n'est pas normal.
    if (millis() - suivi[cote].derniereTrame_ms < DELAI_SANS_TRAME_MS) {
      return true;  // pas encore de nouvelle trame : c'est normal
    }
    messages::erreur("%s n'envoie plus de mesure", actif(cote).nom);
    return false;
  }
  if (vl53[cote].get_ranging_data(&trame) != VL53L8CX_STATUS_OK) {
    messages::erreur("%s : trame illisible", actif(cote).nom);
    return false;
  }
  suivi[cote].derniereTrame_ms = millis();
  ajouterTrame(cote);
  return true;
}

}  // namespace

// L'actionneur choisi dans config.h décide des deux capteurs qu'on lit.
const Capteur &actif(uint8_t cote) {
  switch (ACTIONNEUR_ACTIF) {
    case Actionneur::Gauche: return cote == 0 ? capteurG_gauche : capteurG_droite;
    case Actionneur::Droite: return cote == 0 ? capteurD_gauche : capteurD_droite;
  }
  return capteurD_gauche;
}

void demarrer() {
  // La broche LPn est l'interrupteur du capteur. On allume les quatre, même si
  // on n'en lit que deux : le multiplexeur suffit à les séparer.
  const Capteur *tous[] = {&capteurG_gauche, &capteurG_droite, &capteurD_gauche,
                           &capteurD_droite};
  for (const Capteur *capteur : tous) {
    pinMode(capteur->brocheLPn, OUTPUT);
    digitalWrite(capteur->brocheLPn, HIGH);  // niveau haut = capteur en service
  }
  // On leur laisse le temps de se réveiller avant de leur parler.
  delay(20);
  Wire.setSDA(BROCHE_SDA);
  Wire.setSCL(BROCHE_SCL);
  Wire.begin();
  Wire.setClock(VITESSE_I2C_HZ);
}

void tour() {
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    // Le & veut dire qu'on travaille sur le vrai carnet, pas sur une copie.
    Suivi &suiviCapteur = suivi[cote];
    // Cas 1 : le capteur marche, on le lit. S'il tombe en panne, on oublie ses
    // trames : mélangées à celles d'après la panne, elles ne vaudraient rien.
    if (suiviCapteur.enMarche) {
      suiviCapteur.enMarche = lire(cote);
      if (!suiviCapteur.enMarche) {
        suiviCapteur.memoire.trames = 0;
        suiviCapteur.dernierEssai_ms = millis();
      }
      continue;
    }
    // Cas 2 : il est arrêté ou en panne. On essaie de le démarrer, mais pas à
    // chaque tour : chaque essai est long, et ralentirait l'autre capteur.
    const bool premierEssai = suiviCapteur.dernierEssai_ms == 0;
    if (premierEssai || millis() - suiviCapteur.dernierEssai_ms >= DELAI_REESSAI_MS) {
      suiviCapteur.enMarche = lancer(cote);
      suiviCapteur.dernierEssai_ms = millis();
      suiviCapteur.derniereTrame_ms = millis();
      suiviCapteur.memoire.trames = 0;
    }
  }
}

bool prendreMesure(alignement::Mesure &mesure) {
  // Il faut que les DEUX capteurs aient fini leurs 10 trames.
  for (const Suivi &suiviCapteur : suivi) {
    if (!suiviCapteur.enMarche || suiviCapteur.memoire.trames < TRAMES_PAR_MESURE) {
      return false;
    }
  }
  // Pour chacune des 64 cases, on passe ses 10 mesures au filtre, qui en tire
  // une seule valeur fiable, ou refuse la case.
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    const Memoire &memoire = suivi[cote].memoire;
    alignement::Grille &grille = mesure.capteur[cote];
    for (uint8_t i = 0; i < NB_CELLULES; i++) {
      filtre::Valeur valeur = {0.0f, 0.0f};
      grille.valide[i] = filtre::filtrer(memoire.cases[i], memoire.trames, valeur);
      grille.distance_mm[i] = valeur.distance_mm;
      grille.incertitude_mm[i] = valeur.incertitude_mm;
    }
  }
  // La mesure est donnée : on repart de zéro pour la suivante.
  recommencerMesure();
  return true;
}

void recommencerMesure() {
  // Pas besoin d'effacer les trames : en remettant le compteur à zéro, les
  // nouvelles s'écriront par-dessus les anciennes.
  for (Suivi &suiviCapteur : suivi) {
    suiviCapteur.memoire.trames = 0;
  }
}

}  // namespace capteurs
