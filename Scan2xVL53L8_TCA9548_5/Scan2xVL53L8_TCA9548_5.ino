/**************************************************************
i2c_Scan de 2 capteurs VL53L8 à travers un multiplexeur TCA9548

En vue du robot 2027 LEGEND OF CAMELOT, on veut employer plusieurs
capteurs VL53L8 pour détecter les extrémités, les distances de 
deux capteurs "en même temps".
Le multiplexeur sera paramétré pour activer un capteur puiss l'autre
Pour chacun, on lit les distances les 8 cases de la ligne choisie 
comme représentative de la vision horizontale de la cible.

Plus tard, on calculera : 
- les distances moyennes des cellules internes (qu'il faudra 
      équilibrer par rotation sur soi)
- les cellule de ruptures de distances (qu'il faudra équilibrer 
      par avance/recul)
- les distances des cellules internes (qu'uil faudra atteindre 
      pour la prise par glissement perpendiculauire)
****************************************************************/

#include <Wire.h>
#include <vl53l8cx.h>

// drapeaux sélectionnant les affichages contextuels à réaliser
#define DEBUGTCA    false
#define DEBUGCOTE   false
#define DEBUG53L8   false
#define DEBUGMES    true

//*** Aspect CABLAGE
#define SDAPin        4     // broches employées sur le RP2040
#define SCLPin        5     // pour l'I2C de l'ensemble
#define LPnAD         9
#define LPnAG         10
#define LPnGD         11    // sélection du capteur GaucheArriere (Dos)
#define LPnGF         12    // sélection du capteur GaucheAvant (Face)
#define LPnGraal      13

//*** Autres CONSTANTES
#define TCA9548adr    0x70  // adresse I2C du multiplexeur I2C
#define NBCAPTCABLES  5     // on utilise sur ce robot jusqu'à 5 capteurs VL53L8

struct CAPTEUR
{
  String   nom;       // pour les messages
  uint8_t  cote;      // sera avant, gauche ou graal
  uint8_t  voieMux;   // une valeur entre 3 et 7 (seules cablées sur l'interface)
  uint8_t  LPnPin;    // broches GPIO employée pour utiliser ce capteur
  bool     employe;   // indique que l'on emploie ce capteur
};
CAPTEUR Capteurs[NBCAPTCABLES];    // tableau des 5 capteurs employés

enum COTE
{         // liste des domaines que l'on peut employer (0 ou un seul)
  GAUCHE,
  AVANT,
  GRAAL,
};
COTE cote;

uint8_t nbCapteur;  // nombre de capteurs utilisés dans ce domaine d'acquisition
uint8_t captEmploye[2]; // on rangera ici les numéros des capteurs utilisés

// Création des instances de capteurs (broche LPn à -1 si reliée directement au 3.3V)
VL53L8CX capteurs[2] = {VL53L8CX(&Wire, -1), VL53L8CX(&Wire, -1)};

//*** ASPECT ANALYSE
#define SEUIL_RUPTURE       50    // mm
#define TOLERANCE_PENTE    100    // mm autour de la distance minimale
#define NB_MIN_POINTS_PENTE  3
// pour chaque capteur
int8_t PosRupture[2] = {-1, -1};  // cellule de rupture de distance 
float PenteGauche[2] = {0.0, 0.0};  // valeur des pentes estimées 
float PenteDroite[2] = {0.0, 0.0};  // de chaque coté de la rupture
bool PenteGaucheValide[2] = {false, false};   // drapeau disant que plusieurs cellules 
bool PenteDroiteValide[2] = {false, false};   // permettent d'estimer la pente
// Distance moyenne des points retenus pour chaque pente
float DistGauche[2] = {0.0, 0.0};   // de chaque coté de chaque capteur
float DistDroite[2] = {0.0, 0.0};
// Nombre de points utilisés pour chaque calcul
uint8_t NbPointsGauche[2] = {0, 0};
uint8_t NbPointsDroite[2] = {0, 0};

/************      FONCTIONS   D'INITIALISATION      ***************/

void initCapteurs()
{     // définie les éléments pour les 5 capteurs employés
  Capteurs[0].nom = "GAUCHE Arriere";
  Capteurs[0].cote = GAUCHE;
  Capteurs[0].voieMux = 3;
  Capteurs[0].LPnPin = LPnGD;
  Capteurs[1].nom = "GAUCHE Avant";
  Capteurs[1].cote = GAUCHE;
  Capteurs[1].voieMux = 4;
  Capteurs[1].LPnPin = LPnGF;
  Capteurs[2].nom = "AVANT Gauche";
  Capteurs[2].cote = AVANT;
  Capteurs[2].voieMux = 5;
  Capteurs[2].LPnPin = LPnAG;
  Capteurs[3].nom = "AVANT Droite";
  Capteurs[3].cote = AVANT;
  Capteurs[3].voieMux = 6;
  Capteurs[3].LPnPin = LPnAD;
  Capteurs[4].nom = "GRAAL";
  Capteurs[4].cote = GRAAL;
  Capteurs[4].voieMux = 7;
  Capteurs[4].LPnPin = LPnGraal;

  for (uint8_t i = 0; i < NBCAPTCABLES; i++)
  {
    Capteurs[i].employe = false;      // aucun capteur utilisé pour l'instant
    pinMode(Capteurs[i].LPnPin, OUTPUT);    // les signaux LPn en sorties
    digitalWrite (Capteurs[i].LPnPin, LOW); // nibeau bas pour reset capteur
    delay(20);
    digitalWrite (Capteurs[i].LPnPin, HIGH); // nibeau bas pour mise en service
  }
}

void definiVoiesCapteurs(COTE cote)
{   // on indique quel domaine de manipulation on envisage
  captEmploye[0] = captEmploye[1] = -1;    // pour l'instant aucun capteur n'est associé
  for (uint8_t i = 0; i < NBCAPTCABLES; i++)
    Capteurs[i].employe = false;      // aucun capteur utilisé pour l'instant
  uint8_t trouves = 0;                // nombre de capteurs trouvés dans ce domaine

  switch (cote)                       // selon le coté, le domaine sélectionné
  {
    case AVANT:
      if (DEBUGCOTE)
        Serial.println ("On travaille avec l'AVANT");
      for (uint8_t i = 0; i < NBCAPTCABLES; i++)
      {
        if (Capteurs[i].cote == AVANT)
        {
          Capteurs[i].employe = true; // on note que l'on emplouie celui-ci
          captEmploye[trouves++] = Capteurs[i].voieMux;  // on stoche le rang du tableau pour y accéder
          if (DEBUGCOTE)
            Serial.printf ("Capteur : %s : Voie %d\t", 
                          Capteurs[i].nom.c_str(), Capteurs[i].voieMux);
        }
      }
      Serial.println();
      nbCapteur = trouves;
      break;
    case GAUCHE:
      if (DEBUGCOTE)
        Serial.println ("On travaille avec la GAUCHE");
      for (uint8_t i = 0; i < NBCAPTCABLES; i++)
      {
        if (Capteurs[i].cote == GAUCHE)
        {
          Capteurs[i].employe = true; // on note que l'on emplouie celui-ci
          captEmploye[trouves++] = Capteurs[i].voieMux;  // on stoche le rang du tableau pour y accéder
          if (DEBUGCOTE)
            Serial.printf ("Capteur : %s : Voie %d\t", 
                          Capteurs[i].nom.c_str(), Capteurs[i].voieMux);
        }
      }
      Serial.println();
      nbCapteur = trouves;
      break;
    case GRAAL :
      if (DEBUGCOTE)
        Serial.println ("On travaille avec le GRAAL");
      for (uint8_t i = 0; i < NBCAPTCABLES; i++)
      {
        if (Capteurs[i].cote == GRAAL)
        {
          Capteurs[i].employe = true; // on note que l'on emplouie celui-ci
          captEmploye[trouves++] = Capteurs[i].voieMux;  // on stoche le rang du tableau pour y accéder
          if (DEBUGCOTE)
            Serial.printf ("Capteur : %s : Voie %d\t", 
                          Capteurs[i].nom.c_str(), Capteurs[i].voieMux);
        }
      }
      Serial.println();
      nbCapteur = trouves;
      break;
  }
  if (DEBUGCOTE)
  {
    Serial.printf ("Les %d voies capteurs du domaine %d sont configurées ", nbCapteur, cote);
    Serial.printf(" canal %d\t",captEmploye[0]); 
    if (trouves > 1) Serial.printf (" ; canal %d\n", captEmploye[1]);
  }
}

void ecritNomCapt(uint8_t voie)
{
  for (uint8_t i = 0; i < NBCAPTCABLES; i++)
  {
    if (Capteurs[i].voieMux == voie)
      Serial.println (Capteurs[i].nom);
  }
}

/************    FONCTIONS  MULTIPLEXEUR    ***************/

// Fonction de sélection de la voie choisie du multiplexeur TCA9548A
bool selectionTCA(uint8_t canal) 
{
  if (canal > 7) 
  {
    if (DEBUGTCA)
      Serial.println ("Acces à une voie hors des choix posibles !!!");
    return false;
  }
  Wire.beginTransmission(TCA9548adr);
  Wire.write(1 << canal);
  uint8_t erreur = Wire.endTransmission();
  if (erreur == 0)
    if (DEBUGTCA)
      Serial.printf("Multiplexeur OK : voie %d selectionnee\n", canal);
  else
  {
    if (DEBUGTCA)
    {
      Serial.printf("ERREUR I2C multiplexeur : code %d, voie %d \t", erreur, canal);
      ecritNomCapt(canal);
    }
    return false;
  }
  if (DEBUGTCA)
  {
    Serial.printf ("On a sélectionné la voie %d du multiplexeur : ", canal);
    ecritNomCapt(canal);
  }
  delay(5);
  return true;
}

/************     FONCTIONS   CAPTEURS     ***************/

// Fonction d'initialisation de tous les capteurs VL53L8CX
bool initCapteurVL53L8CX(uint8_t capt) 
{
  delay(5);
  if (DEBUG53L8)
    Serial.printf("Initialisation du VL53L8CX sur la voie %d\n", captEmploye[capt]);
  // 1. Démarrage de la communication I2C avec le capteur
  if (capteurs[capt].begin() != VL53L8CX_STATUS_OK) 
  {
    if (DEBUG53L8)
      Serial.printf("Erreur : capteur %d introuvable.\n", captEmploye[capt]);
    return false;
  }
  // 2. Chargement du firmware interne (prend ~1 à 2 secondes par capteur)
  if (capteurs[capt].init() != VL53L8CX_STATUS_OK) 
  {
    if (DEBUG53L8)
      Serial.printf("Erreur : echec du chargement du firmware sur %d.\n", captEmploye[capt]);
    return false;
  }
  // 3. Configuration de la matrice 8x8 (64 cellules) et de la fréquence (ex: 5 Hz)
  capteurs[capt].set_resolution(VL53L8CX_RESOLUTION_8X8);
  capteurs[capt].set_ranging_frequency_hz(5);
  // 4. Lancement des mesures en continu
  capteurs[capt].start_ranging();
  if (DEBUG53L8)
    Serial.printf("Le capteur de la voie %d est lancé !\n", captEmploye[capt]);
  return true;  // si on est arrivé jusque là, c'est bon !
}

void initCapteursEmployes()
{
  for (byte capteur = 0; capteur < nbCapteur; capteur++)  // on initialise chaque capteur utile
  {
    bool echec;
    uint8_t voieEchec;
    if (DEBUG53L8)
      Serial.printf("On accède au capteur numéro %d de la voie %d\n", 
                     capteur, captEmploye[capteur]);
    selectionTCA(captEmploye[capteur]); // envoi de la voie choisie sur le TCA9548 
    // maintenant, l'I2C du capteur est connecté
    for (uint8_t essai = 0; essai < 10; essai++)
    {
      echec = true;
      if (!initCapteurVL53L8CX(capteur)) // on essaie d'initialiser le ou les capteurs choisis
      {       // si l'un d'entre-eux ne répond pas.
      if (DEBUG53L8)
        {
          Serial.printf("Essai %d : erreur d'initialisation. ", essai+1);
          Serial.printf("Capteur de la voie %d ne répond pas : ", 
                        captEmploye[capteur]);
          ecritNomCapt(captEmploye[capteur]);
        }
        voieEchec = capteur;
      }
      else 
      {
        echec = false;
        break;
      }
    }
    if (echec)
    {
      if (DEBUG53L8)
      {
        Serial.printf("Capteur de la voie %d NE REPOND PAS DU TOUT : ", 
                        captEmploye[voieEchec]);
        ecritNomCapt(captEmploye[voieEchec]);
      }
    }
    else
      if (DEBUG53L8)
        Serial.println("Tous les capteurs sont prets !");
  }
}

// Fonction de lecture et d'affichage des 64 cellules d'un capteur
void lireGrandeursCapteur(uint8_t indexCapteur) 
{
  uint8_t voie = captEmploye[indexCapteur];
  selectionTCA(voie);
  uint8_t nouvelleDonnee = 0;
  VL53L8CX_ResultsData resultats;
  // Vérifie si une nouvelle trame 8x8 est prête
  capteurs[indexCapteur].check_data_ready(&nouvelleDonnee);
  if (nouvelleDonnee) 
  {
    // Récupère toutes les grandeurs des 64 zones
    if (capteurs[indexCapteur].get_ranging_data(&resultats) == VL53L8CX_STATUS_OK) {
      Serial.print("\n--- Capteur Voie ");
      Serial.print(voie);
      /*
      Serial.println(" (Distances en mm) ---");
      // Parcours de la grille 8 lignes x 8 colonnes (64 cellules : index 0 à 63)
      for (int ligne = 0; ligne < 8; ligne++) 
      {
        for (int col = 0; col < 8; col++) 
        {
          int cellule = ligne * 8 + col;
          // Extraction de la distance (en mm) et du statut de validité
          int16_t distance = resultats.distance_mm[cellule];
          uint8_t statut = resultats.target_status[cellule];
          // Statut 5 ou 9 indique une mesure fiable selon la documentation ST
          if (statut == 5 || statut == 9) 
          {
            Serial.print(distance);
          } else {
            Serial.print("XXXX"); // Cible hors portée ou mesure invalide
          }
          Serial.print("\t");
        }
        Serial.println();
      }
      */
      analyserRuptureEtPente(resultats, indexCapteur);
    }
  }
}

void analyserRuptureEtPente(VL53L8CX_ResultsData &resultats, uint8_t indexCapteur)
{
  int16_t distance[8];
  bool valide[8];
  // Réinitialisation des résultats
  PosRupture[indexCapteur] = -1;
  PenteGauche[indexCapteur] = 0.0;
  PenteDroite[indexCapteur] = 0.0;
  PenteGaucheValide[indexCapteur] = false;
  PenteDroiteValide[indexCapteur] = false;
  DistGauche[indexCapteur] = 0.0;
  DistDroite[indexCapteur] = 0.0;
  NbPointsGauche[indexCapteur] = 0;
  NbPointsDroite[indexCapteur] = 0;

  // 1. Calcul de la distance moyenne des lignes 3 et 4
  for (uint8_t col = 0; col < 8; col++)
  {
    uint8_t cellule3 = 3 * 8 + col;
    uint8_t cellule4 = 4 * 8 + col;
    int32_t somme = 0;
    uint8_t nbMesures = 0;
    // Ligne 3
    if (resultats.target_status[cellule3] == 5 || resultats.target_status[cellule3] == 9)
    {
      somme += resultats.distance_mm[cellule3];
      nbMesures++;
    }
    // Ligne 4
    if (resultats.target_status[cellule4] == 5 || resultats.target_status[cellule4] == 9)
    {
      somme += resultats.distance_mm[cellule4];
      nbMesures++;
    }
    if (nbMesures > 0)    // si au moins une paire d'écho valide
    {
      distance[col] = somme / nbMesures;
      valide[col] = true;
    }
    else
    {
      distance[col] = 0;
      valide[col] = false;
    }
  }

  // 2. Recherche de la rupture entre cellules voisines
  for (uint8_t n = 1; n < 8; n++)
  {
    if (!valide[n] || !valide[n - 1])
      continue;
    int16_t ecart = abs(distance[n] - distance[n - 1]);
    if (ecart > SEUIL_RUPTURE)
    {
      PosRupture[indexCapteur] = n;
      break;
    }
  }
  // Pas de rupture détectée : on arrête l'analyse
  if (PosRupture[indexCapteur] < 0)
    return;
  uint8_t rupture = PosRupture[indexCapteur];

  // 3. Calcul de la pente à gauche de la rupture
  if (rupture >= NB_MIN_POINTS_PENTE)
  {
    PenteGaucheValide[indexCapteur] = calculerPenteZone(
            distance, valide, 0, rupture - 1, PenteGauche[indexCapteur],
            DistGauche[indexCapteur], NbPointsGauche[indexCapteur]);
  }

  // 4. Calcul de la pente à droite de la rupture
  if ((8 - rupture) >= NB_MIN_POINTS_PENTE)
  {
    PenteDroiteValide[indexCapteur] = calculerPenteZone(
            distance, valide, rupture, 7, PenteDroite[indexCapteur],
            DistDroite[indexCapteur], NbPointsDroite[indexCapteur]);
  }
  // 5. Affichage des résultat de ce capteur
  if (DEBUGMES)
  {
    Serial.printf("  Rupture : %d", PosRupture[indexCapteur]);
    if (PenteGaucheValide[indexCapteur])
        Serial.printf("  Pente gauche : %f",PenteGauche[indexCapteur]);
    else
        Serial.print("Invalide");
    if (PenteDroiteValide[indexCapteur])
        Serial.printf("  Pente droite : %f", PenteDroite[indexCapteur]);
    else
        Serial.print("Invalide");
    Serial.println();
  }
}

bool calculerPenteZone(int16_t distance[], bool valide[], uint8_t debut,
    uint8_t fin, float &pente, float &distanceMoyenne, uint8_t &nbPoints)
{
  int16_t distanceMin = 32767;
  nbPoints = 0;
  pente = 0.0;
  distanceMoyenne = 0.0;

  // Recherche de la distance minimale
  for (uint8_t n = debut; n <= fin; n++)
  {
    if (valide[n] && distance[n] < distanceMin)
      distanceMin = distance[n];
  }
  if (distanceMin == 32767)   // si on n'a pas trouver d'écho valide
    return false;

  // Calcul des sommes pour la régression linéaire
  float sommeX = 0.0;
  float sommeY = 0.0;
  float sommeXY = 0.0;
  float sommeX2 = 0.0;

  for (uint8_t n = debut; n <= fin; n++)
  {
    if (!valide[n])
      continue;
    // On ne conserve que les distances proches du minimum
    if (distance[n] > distanceMin + TOLERANCE_PENTE)
      continue;
    float x = n;
    float y = distance[n];
    sommeX  += x;
    sommeY  += y;
    sommeXY += x * y;
    sommeX2 += x * x;
    distanceMoyenne += y;
    nbPoints++;
  }
  if (nbPoints < NB_MIN_POINTS_PENTE)
    return false;
  // Calcul de la pente par régression linéaire
  float denominateur = nbPoints * sommeX2 - sommeX * sommeX;
  if (denominateur == 0.0)
    return false;
  pente = (nbPoints * sommeXY - sommeX * sommeY) / denominateur;
  distanceMoyenne /= nbPoints;
  return true;
}

/************    PROGRAMME PROPREMENT DIT     ***************/

void setup() 
{
  Serial.begin(9600);
  delay (1500);
  initCapteurs();
  Serial.println ("Création du tableau des capteurs");
  Serial.println("\t Init des voies et du bus I2C");
  cote = AVANT;
  definiVoiesCapteurs(cote);   // pour l'instant ce sont les capteurs testés
  Wire.begin();
  Wire.setClock(100000); // Fast Mode I2C (400 kHz) recommandé pour accélérer les transferts
  initCapteursEmployes();
}

void loop() 
{
  for (byte capteur = 0; capteur < 2; capteur++) 
  {
    lireGrandeursCapteur(capteur);
  }   // voie suivante
  delay(105);           // 5s entre deux scans de toutes les voies
}
