/*
 * capteurs.cpp : LIRE LES CAPTEURS, en détail.
 *
 * C'est le seul fichier qui touche aux capteurs. Si un jour on change de
 * modèle, c'est lui qu'il faudra modifier, et presque rien d'autre.
 *
 * Pour bien lire : commence par demarrer(), puis tour(), vers le bas.
 * Partout, "cote" vaut 0 pour le capteur gauche et 1 pour le droit, face à la
 * boîte. "numero" va de 0 à 3 : 0 et 1 sont les capteurs de l'actionneur gauche,
 * 2 et 3 ceux de l'actionneur droit.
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

constexpr uint8_t NB_TOTAL = NB_ACTIONNEURS * NB_CAPTEURS;

// Les quatre capteurs. Le -1 dit à la bibliothèque qu'on s'occupe nous-mêmes de la
// broche LPn (voir demarrer()).
VL53L8CX vl53[NB_TOTAL] = {VL53L8CX(&Wire, -1), VL53L8CX(&Wire, -1), VL53L8CX(&Wire, -1),
                           VL53L8CX(&Wire, -1)};

// L'actionneur qu'on lit. Peu importe sa valeur au départ : une recherche commence
// toujours par en choisir un.
Actionneur choisi = Actionneur::Droite;

// Du côté (0 ou 1) au numéro (0 à 3), pour l'actionneur choisi.
uint8_t numeroDe(uint8_t cote) {
  return static_cast<uint8_t>(static_cast<uint8_t>(choisi) * NB_CAPTEURS + cote);
}

// Les réglages d'un capteur : on divise par 2 pour trouver son actionneur, et le
// reste de la division donne son côté.
const Capteur &reglagesDe(uint8_t numero) {
  const ReglagesActionneur &actionneur = ACTIONNEURS[numero / NB_CAPTEURS];
  return numero % NB_CAPTEURS == 0 ? actionneur.gauche : actionneur.droite;
}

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
  bool panneSignalee;          // on l'a déjà dit : inutile de le répéter
  bool jeterProchaine;         // la prochaine trame est trop vieille
  uint32_t derniereTrame_ms;   // à quel moment on a reçu sa dernière photo
  uint32_t dernierEssai_ms;    // à quel moment on a essayé de le démarrer
  Memoire memoire;
};

Suivi suivi[NB_TOTAL] = {};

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
[[nodiscard]] bool brancher(uint8_t numero) {
  const Capteur &capteur = reglagesDe(numero);
  // Parler en I2C, c'est comme envoyer une lettre : on écrit l'adresse, on met
  // le contenu, on poste. endTransmission() renvoie 0 si quelqu'un l'a reçue.
  //
  // Le multiplexeur attend un octet où chaque bit commande une voie. "1 << 5"
  // met à 1 le bit numéro 5, et seulement lui : la voie 5 s'ouvre.
  Wire.beginTransmission(ADRESSE_MULTIPLEXEUR);
  Wire.write(static_cast<uint8_t>(1U << capteur.voie));
  if (Wire.endTransmission() != 0) {
    if (!suivi[numero].panneSignalee) {
      messages::erreur("%s : le multiplexeur ne répond pas", capteur.nom);
    }
    return false;
  }
  // Lettre vide au capteur, juste pour voir s'il est là (un "ping").
  Wire.beginTransmission(ADRESSE_VL53L8);
  if (Wire.endTransmission() != 0) {
    if (!suivi[numero].panneSignalee) {
      messages::erreur("%s ne répond pas (voie %u)", capteur.nom,
                       static_cast<unsigned>(capteur.voie));
    }
    return false;
  }
  return true;
}

// Démarre un capteur.
//
// Le VL53L8 perd son programme interne quand on coupe le courant. À chaque
// démarrage, il faut donc le lui renvoyer en entier : 2 à 3 secondes.
[[nodiscard]] bool lancer(uint8_t numero) {
  if (!brancher(numero)) {
    return false;
  }
  messages::info("démarrage de %s", reglagesDe(numero).nom);
  // Le chien de garde redémarre la carte si on ne lui dit rien pendant 8 s.
  // La suite est longue : on lui fait signe avant et après.
  rp2040.wdt_reset();
  // Cinq étapes à la suite. Avec &&, on s'arrête à la première qui échoue :
  // inutile de régler la fréquence d'un capteur qui n'a pas démarré.
  const bool ok = vl53[numero].begin() == 0 &&
                  vl53[numero].init() == VL53L8CX_STATUS_OK &&
                  vl53[numero].set_resolution(VL53L8CX_RESOLUTION_8X8) == VL53L8CX_STATUS_OK &&
                  vl53[numero].set_ranging_frequency_hz(FREQUENCE_HZ) == VL53L8CX_STATUS_OK &&
                  vl53[numero].start_ranging() == VL53L8CX_STATUS_OK;
  rp2040.wdt_reset();
  if (ok) {
    messages::info("%s mesure", reglagesDe(numero).nom);
  } else if (!suivi[numero].panneSignalee) {
    messages::erreur("%s : échec du démarrage", reglagesDe(numero).nom);
  }
  return ok;
}

// Un capteur arrêté a-t-il attendu assez longtemps pour qu'on réessaie ?
bool peutReessayer(const Suivi &capteur) {
  const bool premierEssai = capteur.dernierEssai_ms == 0;
  return premierEssai || millis() - capteur.dernierEssai_ms >= DELAI_REESSAI_MS;
}

// Essaie de démarrer un capteur, et note le résultat dans son carnet.
void essayerDeLancer(uint8_t numero) {
  Suivi &capteur = suivi[numero];
  capteur.enMarche = lancer(numero);
  // Une panne n'est dite qu'une fois. Si le capteur remarche puis retombe en
  // panne, on le dira de nouveau.
  capteur.panneSignalee = !capteur.enMarche;
  capteur.dernierEssai_ms = millis();
  capteur.derniereTrame_ms = millis();
  capteur.memoire.trames = 0;
}

// Range la trame qu'on vient de recevoir à la suite des autres.
// On garde tout, même les mesures mauvaises : c'est filtre.cpp qui fera le tri.
void ajouterTrame(uint8_t numero) {
  Memoire &memoire = suivi[numero].memoire;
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
    const uint8_t colonne = reglagesDe(numero).colonne0AGauche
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
  messages::envoyerTrame(numero % NB_CAPTEURS, brute);
  memoire.trames++;
}

// Demande à un capteur s'il a une nouvelle trame, et la range si oui.
// Renvoie false si le capteur a un problème : il faudra le redémarrer.
[[nodiscard]] bool lire(uint8_t numero) {
  if (!brancher(numero)) {
    return false;
  }
  // On demande d'abord si une trame est prête. Le capteur en fait 10 par
  // seconde, et loop() tourne bien plus vite : le plus souvent, c'est non.
  uint8_t prete = 0;
  if (vl53[numero].check_data_ready(&prete) != VL53L8CX_STATUS_OK) {
    messages::erreur("%s : erreur de lecture", reglagesDe(numero).nom);
    return false;
  }
  if (prete == 0) {
    // millis() donne le temps depuis l'allumage. La différence dit donc depuis
    // combien de temps on attend. Plus d'une seconde, ce n'est pas normal.
    if (millis() - suivi[numero].derniereTrame_ms < DELAI_SANS_TRAME_MS) {
      return true;  // pas encore de nouvelle trame : c'est normal
    }
    messages::erreur("%s n'envoie plus de mesure", reglagesDe(numero).nom);
    return false;
  }
  if (vl53[numero].get_ranging_data(&trame) != VL53L8CX_STATUS_OK) {
    messages::erreur("%s : trame illisible", reglagesDe(numero).nom);
    return false;
  }
  suivi[numero].derniereTrame_ms = millis();
  if (suivi[numero].jeterProchaine) {
    suivi[numero].jeterProchaine = false;
    return true;
  }
  ajouterTrame(numero);
  return true;
}

}  // namespace

const Capteur &actif(uint8_t cote) { return reglagesDe(numeroDe(cote)); }

Actionneur actionneurChoisi() { return choisi; }

void choisir(Actionneur actionneur) {
  choisi = actionneur;
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    Suivi &capteur = suivi[numeroDe(cote)];
    // Personne n'a lu ce capteur depuis longtemps. Il a donc une vieille trame en
    // attente, prise quand le robot était ailleurs : on la jettera.
    capteur.jeterProchaine = true;
    capteur.panneSignalee = false;  // s'il est en panne, on le redira une fois
    capteur.derniereTrame_ms = millis();
    capteur.memoire.trames = 0;
  }
}

void demarrer() {
  // La broche LPn est l'interrupteur du capteur. On allume les quatre : le
  // multiplexeur suffit à les séparer.
  for (uint8_t numero = 0; numero < NB_TOTAL; numero++) {
    pinMode(reglagesDe(numero).brocheLPn, OUTPUT);
    digitalWrite(reglagesDe(numero).brocheLPn, HIGH);  // niveau haut = en service
  }
  // On leur laisse le temps de se réveiller avant de leur parler.
  delay(20);
  Wire.setSDA(BROCHE_SDA);
  Wire.setSCL(BROCHE_SCL);
  Wire.begin();
  Wire.setClock(VITESSE_I2C_HZ);
}

void tour(bool rechercheEnCours) {
  // D'abord les deux capteurs de l'actionneur choisi.
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    const uint8_t numero = numeroDe(cote);
    // Le & veut dire qu'on travaille sur le vrai carnet, pas sur une copie.
    Suivi &capteur = suivi[numero];
    // Cas 1 : le capteur marche, on le lit. S'il tombe en panne, on oublie ses
    // trames : mélangées à celles d'après la panne, elles ne vaudraient rien.
    if (capteur.enMarche) {
      capteur.enMarche = lire(numero);
      if (!capteur.enMarche) {
        capteur.memoire.trames = 0;
        capteur.panneSignalee = true;
        capteur.dernierEssai_ms = millis();
      }
      continue;
    }
    // Cas 2 : il est arrêté ou en panne. On essaie de le démarrer, mais pas à
    // chaque tour : chaque essai est long, et ralentirait l'autre capteur.
    // Après un essai, on s'arrête là pour ce tour, le temps d'écouter le robot.
    if (peutReessayer(capteur)) {
      essayerDeLancer(numero);
      return;
    }
  }
  // Ensuite les autres, quand on a le temps. On ne les lit pas, on s'assure juste
  // qu'ils sont démarrés, pour être prêts si le robot change d'actionneur.
  if (rechercheEnCours) {
    return;
  }
  for (uint8_t numero = 0; numero < NB_TOTAL; numero++) {
    if (!suivi[numero].enMarche && peutReessayer(suivi[numero])) {
      essayerDeLancer(numero);
      return;
    }
  }
}

bool prendreMesure(alignement::Mesure &mesure) {
  // Il faut que les DEUX capteurs aient fini leurs 10 trames.
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    const Suivi &capteur = suivi[numeroDe(cote)];
    if (!capteur.enMarche || capteur.memoire.trames < TRAMES_PAR_MESURE) {
      return false;
    }
  }
  // Pour chacune des 64 cases, on passe ses 10 mesures au filtre, qui en tire
  // une seule valeur fiable, ou refuse la case.
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    const Memoire &memoire = suivi[numeroDe(cote)].memoire;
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
  for (Suivi &capteur : suivi) {
    capteur.memoire.trames = 0;
  }
}

}  // namespace capteurs
