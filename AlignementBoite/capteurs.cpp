#include "capteurs.hpp"

#include <Arduino.h>
#include <Wire.h>
#include <vl53l8cx.h>

#include "filtre.hpp"
#include "messages.hpp"

namespace capteurs {
namespace {

using alignement::NB_CAPTEURS;
using alignement::NB_CELLULES;
using alignement::NB_COLONNES;

VL53L8CX vl53[NB_CAPTEURS] = {VL53L8CX(&Wire, -1), VL53L8CX(&Wire, -1)};

// Les dernières trames reçues, gardées pour le tri
struct Memoire {
  filtre::Echantillon cases[NB_CELLULES][TRAMES_PAR_MESURE];
  uint8_t trames;
};

struct Suivi {
  bool enMarche;
  uint32_t derniereTrame_ms;
  uint32_t dernierEssai_ms;
  Memoire memoire;
};

Suivi suivi[NB_CAPTEURS] = {};
VL53L8CX_ResultsData trame;  // grosse structure : rangée ici, pas sur la pile

// Règle l'aiguillage sur ce capteur et vérifie qu'il répond.
// INDISPENSABLE avant chaque accès : la bibliothèque de ST attend sans fin un
// capteur débranché.
[[nodiscard]] bool brancher(uint8_t cote) {
  Wire.beginTransmission(ADRESSE_MULTIPLEXEUR);
  Wire.write(static_cast<uint8_t>(1U << actif(cote).voie));
  if (Wire.endTransmission() != 0) {
    messages::erreur("le multiplexeur ne répond pas");
    return false;
  }
  Wire.beginTransmission(ADRESSE_VL53L8);
  if (Wire.endTransmission() != 0) {
    messages::erreur("%s ne répond pas (voie %u)", actif(cote).nom,
                     static_cast<unsigned>(actif(cote).voie));
    return false;
  }
  return true;
}

// Charge le programme interne du capteur (2 à 3 secondes) et lance les mesures.
[[nodiscard]] bool lancer(uint8_t cote) {
  if (!brancher(cote)) {
    return false;
  }
  messages::info("démarrage de %s", actif(cote).nom);
  rp2040.wdt_reset();  // cette étape est longue : on prévient le chien de garde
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

// Garde une trame en mémoire, avec la colonne 0 toujours à gauche.
// Tout est gardé, même les mesures mauvaises : c'est filtre.cpp qui trie.
void ajouterTrame(uint8_t cote) {
  Memoire &memoire = suivi[cote].memoire;
  if (memoire.trames >= TRAMES_PAR_MESURE) {
    return;  // ce capteur a fini, on attend l'autre
  }
  for (uint8_t cellule = 0; cellule < NB_CELLULES; cellule++) {
    const uint8_t ligne = cellule / NB_COLONNES;
    const uint8_t colonneLue = cellule % NB_COLONNES;
    const uint8_t colonne = actif(cote).colonne0AGauche
                                ? colonneLue
                                : static_cast<uint8_t>(NB_COLONNES - 1 - colonneLue);
    const uint8_t rangee = static_cast<uint8_t>(ligne * NB_COLONNES + colonne);
    memoire.cases[rangee][memoire.trames] = filtre::Echantillon{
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

// Renvoie false si le capteur a un problème et doit être redémarré.
[[nodiscard]] bool lire(uint8_t cote) {
  if (!brancher(cote)) {
    return false;
  }
  uint8_t prete = 0;
  if (vl53[cote].check_data_ready(&prete) != VL53L8CX_STATUS_OK) {
    messages::erreur("%s : erreur de lecture", actif(cote).nom);
    return false;
  }
  if (prete == 0) {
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

const Capteur &actif(uint8_t cote) {
  switch (ACTIONNEUR_ACTIF) {
    case Actionneur::Gauche: return cote == 0 ? capteurG_gauche : capteurG_droite;
    case Actionneur::Droite: return cote == 0 ? capteurD_gauche : capteurD_droite;
  }
  return capteurD_gauche;
}

void demarrer() {
  const Capteur *tous[] = {&capteurG_gauche, &capteurG_droite, &capteurD_gauche,
                           &capteurD_droite};
  for (const Capteur *c : tous) {
    pinMode(c->brocheLPn, OUTPUT);
    digitalWrite(c->brocheLPn, HIGH);  // niveau haut = capteur en service
  }
  delay(20);
  Wire.setSDA(BROCHE_SDA);
  Wire.setSCL(BROCHE_SCL);
  Wire.begin();
  Wire.setClock(VITESSE_I2C_HZ);
}

void tour() {
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    Suivi &s = suivi[cote];
    if (s.enMarche) {
      s.enMarche = lire(cote);
      if (!s.enMarche) {
        s.memoire.trames = 0;
        s.dernierEssai_ms = millis();
      }
      continue;
    }
    const bool premierEssai = s.dernierEssai_ms == 0;
    if (premierEssai || millis() - s.dernierEssai_ms >= DELAI_REESSAI_MS) {
      s.enMarche = lancer(cote);
      s.dernierEssai_ms = millis();
      s.derniereTrame_ms = millis();
      s.memoire.trames = 0;
    }
  }
}

bool prendreMesure(alignement::Mesure &mesure) {
  for (const Suivi &s : suivi) {
    if (!s.enMarche || s.memoire.trames < TRAMES_PAR_MESURE) {
      return false;
    }
  }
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
  recommencerMesure();
  return true;
}

void recommencerMesure() {
  for (Suivi &s : suivi) {
    s.memoire.trames = 0;
  }
}

}  // namespace capteurs
