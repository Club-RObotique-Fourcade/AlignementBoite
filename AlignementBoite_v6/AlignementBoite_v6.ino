/**************************************************************
AlignementBoite_v6 : dire comment se placer devant la boîte
Robots 2027 LEGEND OF CAMELOT, banc de test junior / senior

Suite de Scan2xVL53L8_TCA9548_5 : mêmes capteurs, même câblage.
Le programme affiche UNE consigne à la fois :
  1. TOURNER de x degrés        (tant que l'on n'est pas en face)
  2. SE DECALER de x mm         (une fois en face)
  3. EN FACE ET CENTRE

Les calculs sont dans alignement.h, ce fichier s'occupe du matériel.

Touches (moniteur série, 115200 bauds) :
  g : affiche la grille 8x8 brute des deux capteurs
  r : enregistre la position actuelle comme REFERENCE
      (banc placé à la main, parfaitement en face et centré)
  z : efface la référence
****************************************************************/
#include <Wire.h>
#include <vl53l8cx.h>
#include "alignement.h"

using alignement::Degres;
using alignement::Mm;
using alignement::NB_CAPT;
using alignement::NB_COL;

//*** 1. A MESURER SUR LE BANC ***********************************
constexpr alignement::Geometrie GEOMETRIE = {
  Mm{260.0f},      // écartement entre les centres des capteurs  <-- A MESURER
  Degres{10.0f},   // ouverture de chacun vers l'extérieur       <-- A MESURER
  Mm{320.0f},      // largeur de la face de la boîte
};

//*** 2. CHOIX DU COTE *******************************************
enum class Cote : uint8_t { Avant, Gauche };
constexpr Cote COTE = Cote::Avant;

struct Capteur {
  const char *nom;
  uint8_t voieMux;         // voie du TCA9548
  uint8_t brocheLPn;
  bool    colonne0AGauche; // mettre false si la grille est en miroir
};
// "gauche" et "droite" : quand on regarde la boîte depuis le robot
constexpr Capteur PAIRE_AVANT[NB_CAPT]  = {{"AVANT Gauche", 5, 10, true},
                                           {"AVANT Droite", 6,  9, true}};
constexpr Capteur PAIRE_GAUCHE[NB_CAPT] = {{"GAUCHE Arriere", 3, 11, true},
                                           {"GAUCHE Avant",   4, 12, true}};
constexpr const Capteur (&CAPTEURS)[NB_CAPT] =
    COTE == Cote::Avant ? PAIRE_AVANT : PAIRE_GAUCHE;

//*** 3. REGLAGES ************************************************
constexpr float    TOLERANCE_ANGLE_DEG   = 1.0f;
constexpr float    TOLERANCE_DECALAGE_MM = 10.0f;
constexpr uint8_t  NB_TRAMES     = 5;       // mesures moyennées par consigne
constexpr uint8_t  NB_MIN_TRAMES = 3;       // sinon la cellule est ignorée
constexpr uint8_t  FREQUENCE_HZ  = 10;
constexpr uint32_t DELAI_MAX_MS  = 2000;    // sans mesure : capteur en panne
constexpr uint32_t VITESSE_I2C   = 400000;  // 100000 si les fils sont longs
constexpr uint8_t  BROCHE_SDA = 4;
constexpr uint8_t  BROCHE_SCL = 5;
constexpr uint8_t  ADRESSE_TCA   = 0x70;
constexpr uint8_t  ADRESSE_VL53  = 0x29;    // 0x52 en notation 8 bits

//*** VARIABLES **************************************************
VL53L8CX vl53[NB_CAPT] = {VL53L8CX(&Wire, -1), VL53L8CX(&Wire, -1)};
static VL53L8CX_ResultsData trame[NB_CAPT];     // dernière trame reçue

struct Cumul {                                  // pour faire la moyenne
  float   somme[NB_COL];
  uint8_t nb[NB_COL];
  uint8_t trames;
};
static Cumul cumul[NB_CAPT];
static bool capteurPret[NB_CAPT] = {false, false};
static uint32_t derniereTrame[NB_CAPT] = {0, 0};

static bool referenceConnue = false;
static alignement::Resultat reference = {};
static bool demandeReference = false;

/************    ACCES AUX CAPTEURS    ***************/

// Branche une voie du multiplexeur et vérifie que le capteur répond.
// INDISPENSABLE avant chaque accès : la bibliothèque ST attend sans fin
// un capteur débranché.
[[nodiscard]] static bool brancher(uint8_t capt) {
  Wire.beginTransmission(ADRESSE_TCA);
  Wire.write(static_cast<uint8_t>(1U << CAPTEURS[capt].voieMux));
  if (Wire.endTransmission() != 0) {
    Serial.println("ERREUR : le multiplexeur TCA9548 ne repond pas");
    return false;
  }
  Wire.beginTransmission(ADRESSE_VL53);
  if (Wire.endTransmission() != 0) {
    Serial.printf("ERREUR : %s ne repond pas (voie %u)\n", CAPTEURS[capt].nom,
                  static_cast<unsigned>(CAPTEURS[capt].voieMux));
    return false;
  }
  return true;
}

[[nodiscard]] static bool demarrer(uint8_t capt) {
  if (!brancher(capt)) { return false; }
  Serial.printf("Demarrage de %s...\n", CAPTEURS[capt].nom);
  const bool ok = vl53[capt].begin() == 0
      && vl53[capt].init() == VL53L8CX_STATUS_OK
      && vl53[capt].set_resolution(VL53L8CX_RESOLUTION_8X8) == VL53L8CX_STATUS_OK
      && vl53[capt].set_ranging_frequency_hz(FREQUENCE_HZ) == VL53L8CX_STATUS_OK
      && vl53[capt].start_ranging() == VL53L8CX_STATUS_OK;
  Serial.println(ok ? "  OK" : "  ECHEC");
  cumul[capt] = Cumul{};
  derniereTrame[capt] = millis();
  return ok;
}

// Ajoute une trame à la moyenne : lignes 3 et 4, au milieu de la grille
static void cumuler(uint8_t capt) {
  Cumul &m = cumul[capt];
  for (uint8_t col = 0; col < NB_COL; col++) {
    float somme = 0.0f;
    uint8_t nb = 0;
    for (uint8_t ligne = 3; ligne <= 4; ligne++) {
      const uint8_t cellule = static_cast<uint8_t>(ligne * NB_COL + col);
      const uint8_t statut = trame[capt].target_status[cellule];
      if (statut == 5 || statut == 9) {          // mesures fiables selon ST
        somme += static_cast<float>(trame[capt].distance_mm[cellule]);
        nb++;
      }
    }
    if (nb == 0) { continue; }
    // on range toujours la colonne 0 à gauche
    const uint8_t c = CAPTEURS[capt].colonne0AGauche
                          ? col : static_cast<uint8_t>(NB_COL - 1 - col);
    m.somme[c] += somme / static_cast<float>(nb);
    m.nb[c]++;
  }
  m.trames++;
}

[[nodiscard]] static bool lire(uint8_t capt) {
  if (!brancher(capt)) { return false; }
  uint8_t prete = 0;
  if (vl53[capt].check_data_ready(&prete) != VL53L8CX_STATUS_OK) { return false; }
  if (prete == 0) {                              // pas encore : normal
    return millis() - derniereTrame[capt] < DELAI_MAX_MS;
  }
  if (vl53[capt].get_ranging_data(&trame[capt]) != VL53L8CX_STATUS_OK) { return false; }
  derniereTrame[capt] = millis();
  if (cumul[capt].trames < NB_TRAMES) { cumuler(capt); }
  return true;
}

static alignement::Ligne moyenne(const Cumul &m) {
  alignement::Ligne l = {};
  for (uint8_t c = 0; c < NB_COL; c++) {
    l.valide[c] = m.nb[c] >= NB_MIN_TRAMES;
    l.distance[c] = l.valide[c] ? m.somme[c] / static_cast<float>(m.nb[c]) : 0.0f;
  }
  return l;
}

/************    AFFICHAGE    ***************/

static void afficherGrille(uint8_t capt) {
  Serial.printf("\n--- %s (mm, colonne 0 en premier) ---\n", CAPTEURS[capt].nom);
  for (uint8_t cellule = 0; cellule < NB_COL * NB_COL; cellule++) {
    const uint8_t statut = trame[capt].target_status[cellule];
    if (statut == 5 || statut == 9) {
      Serial.printf("%5d", static_cast<int>(trame[capt].distance_mm[cellule]));
    } else {
      Serial.print("    -");
    }
    if (cellule % NB_COL == NB_COL - 1) { Serial.println(); }
  }
}

// Sur le côté gauche du robot, "à droite" veut dire vers l'avant
static const char *sensDecalage(bool aDroite) {
  switch (COTE) {
    case Cote::Avant:  return aDroite ? "A DROITE" : "A GAUCHE";
    case Cote::Gauche: return aDroite ? "VERS L'AVANT" : "VERS L'ARRIERE";
  }
  return "?";
}

static void afficherConsigne(const alignement::Resultat &r) {
  // La référence retire les petits défauts de montage
  const float angle = r.angle.v - (referenceConnue ? reference.angle.v : 0.0f);
  const float decalage = r.decalage.v - (referenceConnue ? reference.decalage.v : 0.0f);

  if (fabsf(angle) > TOLERANCE_ANGLE_DEG) {
    Serial.printf("TOURNER A %s de %.1f deg", angle > 0.0f ? "DROITE" : "GAUCHE",
                  static_cast<double>(fabsf(angle)));
  } else if (!r.decalageConnu) {
    Serial.print("EN FACE, mais aucun bord visible : decalage inconnu");
  } else if (fabsf(decalage) > TOLERANCE_DECALAGE_MM) {
    Serial.printf("EN FACE -> SE DECALER %s de %.0f mm", sensDecalage(decalage > 0.0f),
                  static_cast<double>(fabsf(decalage)));
  } else {
    Serial.print("EN FACE ET CENTRE");
  }
  Serial.printf("   [distance %.0f mm, bords vus : %u]\n",
                static_cast<double>(r.distance.v), static_cast<unsigned>(r.nbBords));
}

static void enregistrerReference(const alignement::Resultat &r) {
  if (r.nbBords != 2) {
    Serial.println("REFERENCE REFUSEE : il faut voir les deux bords, recule un peu");
    return;
  }
  reference = r;
  referenceConnue = true;
  Serial.printf("REFERENCE : angle %.1f deg, decalage %.0f mm (perdue si on coupe)\n",
                static_cast<double>(r.angle.v), static_cast<double>(r.decalage.v));
}

static void calculerEtAfficher() {
  const alignement::Ligne lignes[NB_CAPT] = {moyenne(cumul[0]), moyenne(cumul[1])};
  alignement::Resultat r = {};
  const alignement::Etat etat = alignement::calculer(GEOMETRIE, lignes, r);
  const bool veutReference = demandeReference;
  demandeReference = false;
  if (veutReference && etat != alignement::Etat::Ok) {
    Serial.println("REFERENCE REFUSEE : boite mal vue");
  }
  switch (etat) {
    case alignement::Etat::Ok:
      if (veutReference) { enregistrerReference(r); }
      afficherConsigne(r);
      return;
    case alignement::Etat::RienVu:
      Serial.println("Pas de boite a moins de 60 cm");
      return;
    case alignement::Etat::SeulementGauche:
      Serial.printf("Boite vue par %s seul : aller %s\n", CAPTEURS[0].nom, sensDecalage(false));
      return;
    case alignement::Etat::SeulementDroite:
      Serial.printf("Boite vue par %s seul : aller %s\n", CAPTEURS[1].nom, sensDecalage(true));
      return;
    case alignement::Etat::Incoherent:
      Serial.println("Mesures incoherentes : trop de travers ou trop decale ?");
      return;
  }
  Serial.println("ERREUR INTERNE : etat inconnu");
}

static void lireClavier() {
  while (Serial.available() > 0) {
    const int touche = Serial.read();
    if (touche == 'g') {
      for (uint8_t k = 0; k < NB_CAPT; k++) { afficherGrille(k); }
    } else if (touche == 'r') {
      demandeReference = true;
      // on repart de zéro : seules les mesures d'après la touche comptent
      for (uint8_t k = 0; k < NB_CAPT; k++) { cumul[k] = Cumul{}; }
    } else if (touche == 'z') {
      referenceConnue = false;
      Serial.println("Reference effacee");
    }
  }
}

/************    PROGRAMME PRINCIPAL    ***************/

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("AlignementBoite v6");
  for (uint8_t k = 0; k < NB_CAPT; k++) {
    pinMode(CAPTEURS[k].brocheLPn, OUTPUT);
    digitalWrite(CAPTEURS[k].brocheLPn, HIGH);   // capteur en service
  }
  delay(20);
  Wire.setSDA(BROCHE_SDA);
  Wire.setSCL(BROCHE_SCL);
  Wire.begin();
  Wire.setClock(VITESSE_I2C);
}

void loop() {
  lireClavier();
  for (uint8_t k = 0; k < NB_CAPT; k++) {
    // un capteur en panne est redémarré, jamais ignoré en silence
    capteurPret[k] = capteurPret[k] ? lire(k) : demarrer(k);
    if (!capteurPret[k]) {
      cumul[k] = Cumul{};
      delay(1000);
    }
  }
  if (cumul[0].trames >= NB_TRAMES && cumul[1].trames >= NB_TRAMES) {
    calculerEtAfficher();
    for (uint8_t k = 0; k < NB_CAPT; k++) { cumul[k] = Cumul{}; }
  }
  delay(5);
}
