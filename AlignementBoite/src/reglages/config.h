/*
 * config.h : TOUS les réglages sont ici. C'est le seul fichier à modifier
 * pour changer de montage, de capteurs ou de tolérances.
 *
 * Convention du projet : on parle toujours comme si on était FACE À LA BOÎTE.
 * Droite, gauche, avancer, reculer : jamais du point de vue du robot.
 */
#pragma once

#include <stdint.h>

#include "unites.hpp"

// À garder identique à la dernière version du cartouche (fichier .ino)
constexpr const char *VERSION_PROGRAMME = "9.0.0";

/* ------------------------------------------------------------------ */
/* 1. LE MONTAGE TESTÉ : où sont vissés les capteurs, et leur angle    */
/* ------------------------------------------------------------------ */

// Position d'un capteur. L'origine (0, 0) est au milieu du BORD AVANT du banc.
struct PoseCapteur {
  Mm x;           // vers la droite (négatif = à gauche)
  Mm recul;       // distance entre le bord avant du banc et le capteur
  Degres angle;   // vers la droite (négatif = tourné vers la gauche)
};

// La référence, c'est comme la tare d'une balance. Le banc est placé parfaitement
// en face de la boîte : le programme devrait trouver 0° et 0 mm, mais il trouve un
// petit écart, parce qu'une vis ou un capteur est un peu de travers. On note cet
// écart ici, et le programme le retire de chaque mesure.
struct Reference {
  Degres angle;    // positif = à droite, négatif = à gauche
  Mm decalage;
};
constexpr Reference SANS_REFERENCE{Degres{0.0f}, Mm{0.0f}};

struct Montage {
  const char *nom;
  PoseCapteur gauche;
  PoseCapteur droite;
};

// Fabrique un montage où les deux capteurs sont en miroir l'un de l'autre.
// ecartement : valeur gravée à côté du trou. ouverture : angle gravé.
constexpr Montage symetrique(const char *nom, Mm ecartement, Mm recul, Degres ouverture) {
  return Montage{nom,
                 {Mm{-ecartement.v / 2.0f}, recul, Degres{-ouverture.v}},
                 {Mm{ecartement.v / 2.0f}, recul, ouverture}};
}

// La lentille est exactement au-dessus de la vis (mesuré le 28/12/2026) :
// les valeurs gravées sur le banc sont donc directement les bonnes.
// Les trous 210 et 260 sont à 8 mm du bord avant, les trous 235 à 33 mm.
constexpr Mm RECUL_BORD{8.0f};
constexpr Mm RECUL_235{33.0f};

constexpr Montage BANC_210_0  = symetrique("BANC_210_0",  Mm{210.0f}, RECUL_BORD, Degres{0.0f});
constexpr Montage BANC_210_5  = symetrique("BANC_210_5",  Mm{210.0f}, RECUL_BORD, Degres{5.0f});
constexpr Montage BANC_210_10 = symetrique("BANC_210_10", Mm{210.0f}, RECUL_BORD, Degres{10.0f});
constexpr Montage BANC_210_15 = symetrique("BANC_210_15", Mm{210.0f}, RECUL_BORD, Degres{15.0f});
constexpr Montage BANC_235_0  = symetrique("BANC_235_0",  Mm{235.0f}, RECUL_235,  Degres{0.0f});
constexpr Montage BANC_235_5  = symetrique("BANC_235_5",  Mm{235.0f}, RECUL_235,  Degres{5.0f});
constexpr Montage BANC_235_10 = symetrique("BANC_235_10", Mm{235.0f}, RECUL_235,  Degres{10.0f});
constexpr Montage BANC_235_15 = symetrique("BANC_235_15", Mm{235.0f}, RECUL_235,  Degres{15.0f});
constexpr Montage BANC_260_0  = symetrique("BANC_260_0",  Mm{260.0f}, RECUL_BORD, Degres{0.0f});
constexpr Montage BANC_260_5  = symetrique("BANC_260_5",  Mm{260.0f}, RECUL_BORD, Degres{5.0f});
constexpr Montage BANC_260_10 = symetrique("BANC_260_10", Mm{260.0f}, RECUL_BORD, Degres{10.0f});
constexpr Montage BANC_260_15 = symetrique("BANC_260_15", Mm{260.0f}, RECUL_BORD, Degres{15.0f});

// >>> LA LIGNE À CHANGER quand on déplace les capteurs sur le banc <<<
// Les deux actionneurs ont le même montage.
constexpr Montage MONTAGE_ACTIF = BANC_235_10;

// Chaque actionneur a SA référence : ses capteurs et ses vis ont leurs propres petits
// défauts. Pour la noter : l'enregistrer avec la page de debug, puis recopier ici les
// deux nombres affichés dans les messages. À refaire (ou à remettre à
// SANS_REFERENCE) si on change de montage ou si on démonte un capteur.
constexpr Reference REFERENCE_GAUCHE = SANS_REFERENCE;           // pas encore mesurée
constexpr Reference REFERENCE_DROITE{Degres{-1.0f}, Mm{-5.0f}};  // banc, 29/12/2026

/* ------------------------------------------------------------------ */
/* 2. LES CAPTEURS                                                     */
/* ------------------------------------------------------------------ */

// Le robot a deux actionneurs : capteurG_... = actionneur gauche du robot,
// capteurD_... = actionneur droit. La fin du nom (_gauche ou _droite) donne
// la place du capteur quand on est face à la boîte.
struct Capteur {
  const char *nom;
  uint8_t voie;             // voie du multiplexeur TCA9548A (0 à 7)
  uint8_t brocheLPn;        // broche qui met le capteur en service
  bool colonne0AGauche;     // false si la main passée à gauche s'affiche à droite
};

constexpr Capteur capteurG_gauche{"capteurG_gauche", 3, 11, true};
constexpr Capteur capteurG_droite{"capteurG_droite", 4, 12, true};
constexpr Capteur capteurD_gauche{"capteurD_gauche", 5, 10, true};
constexpr Capteur capteurD_droite{"capteurD_droite", 6, 9, true};
// Pour plus tard : le Graal n'a qu'un capteur, son calcul sera différent.
// constexpr Capteur capteurGraal{"capteurGraal", 7, 13, true};

// Les actionneurs du robot. On ne lit que les capteurs d'un seul à la fois : c'est
// le robot qui choisit, avec CHERCHER GAUCHE ou CHERCHER DROITE.
enum class Actionneur : uint8_t { Gauche, Droite };
constexpr uint8_t NB_ACTIONNEURS = 2;

// Tout ce qu'il faut savoir sur un actionneur.
struct ReglagesActionneur {
  const char *nom;       // le mot utilisé dans les trames
  Capteur gauche;        // ses deux capteurs, vus face à la boîte
  Capteur droite;
  Montage montage;       // où ils sont vissés
  Reference reference;   // la petite correction à retirer
};

// L'ordre est celui de la liste Actionneur : Gauche d'abord, puis Droite.
constexpr ReglagesActionneur ACTIONNEURS[NB_ACTIONNEURS] = {
    {"GAUCHE", capteurG_gauche, capteurG_droite, MONTAGE_ACTIF, REFERENCE_GAUCHE},
    {"DROITE", capteurD_gauche, capteurD_droite, MONTAGE_ACTIF, REFERENCE_DROITE},
};

/* ------------------------------------------------------------------ */
/* 3. LA BOÎTE ET LA PRISE                                             */
/* ------------------------------------------------------------------ */

constexpr Mm LARGEUR_BOITE{320.0f};     // règlement : 320 mm, à 5 mm près
constexpr Mm DISTANCE_PRISE{100.0f};    // entre le bord avant du banc et la boîte

// En dessous de ces erreurs, on considère que c'est bon. Trop petites, le robot
// hésiterait sans fin ; trop grandes, il prendrait la boîte de travers.
constexpr Degres TOLERANCE_ANGLE{2.0f};
constexpr Mm TOLERANCE_DECALAGE{10.0f};
constexpr Mm TOLERANCE_DISTANCE{8.0f};

/* ------------------------------------------------------------------ */
/* 4. LA RECHERCHE DE LA BOÎTE                                         */
/* ------------------------------------------------------------------ */

constexpr Mm PAS_BOUT_DE_BOITE{50.0f};  // déplacement si on ne voit qu'un bout
constexpr uint8_t MAX_ESSAIS_COTE = 1;  // combien de fois 5 cm avant de reculer
constexpr Mm PAS_RECUL{100.0f};         // recul si ça n'a pas suffi
constexpr uint8_t MAX_RECULS = 2;       // ensuite, on abandonne cette boîte
constexpr uint8_t MAX_MOUVEMENTS = 15;  // pour ne jamais tourner en rond
constexpr uint8_t MAX_MESURES_DOUTEUSES = 3;  // mesures bizarres avant de réagir

/* ------------------------------------------------------------------ */
/* 5. LES MESURES ET LE CÂBLAGE                                        */
/* ------------------------------------------------------------------ */

// Combien de rangées de la grille 8x8 servent au calcul. On prend celles du
// milieu, qui regardent à l'horizontale :
//   2 : rangées 3 et 4       (boîte de 11 cm vue en entier jusqu'à 50 cm)
//   3 : rangées 2, 3 et 4    (jusqu'à 23 cm)
//   4 : rangées 2, 3, 4 et 5 (jusqu'à 23 cm)
// Plus de rangées = plus de mesures, donc moins de bruit. Mais trop loin,
// les rangées du haut et du bas passent au-dessus de la boîte ou voient le sol.
constexpr uint8_t RANGEES_UTILISEES = 2;
static_assert(RANGEES_UTILISEES >= 2 && RANGEES_UTILISEES <= 4, "Choisir 2, 3 ou 4 rangées");
constexpr uint8_t PREMIERE_RANGEE = (8 - RANGEES_UTILISEES) / 2;

// Le tri des mesures est expliqué dans filtre.hpp.
constexpr uint8_t TRAMES_PAR_MESURE = 10;   // 10 trames à 10 Hz = 1 seconde
constexpr uint8_t TRAMES_VALIDES_MIN = 6;   // sinon la case est ignorée
constexpr int32_t ECART_MEDIANE_MAX_MM = 20;  // plus loin : valeur folle, jetée
// PROVISOIRE : ST ne donne pas de limite. À régler avec les vrais essais.
constexpr uint16_t INCERTITUDE_MAX_MM = 20;
static_assert(TRAMES_VALIDES_MIN > TRAMES_PAR_MESURE / 2 &&
                  TRAMES_VALIDES_MIN <= TRAMES_PAR_MESURE,
              "Il faut l'accord de plus de la moitié des trames");
constexpr uint8_t FREQUENCE_HZ = 10;        // maximum 15 avec 64 cellules
constexpr uint32_t DELAI_SANS_TRAME_MS = 1000; // sans trame : capteur en panne
constexpr uint32_t DELAI_REESSAI_MS = 2000;    // attente avant de le redémarrer

constexpr uint8_t BROCHE_SDA = 4;
constexpr uint8_t BROCHE_SCL = 5;
constexpr uint32_t VITESSE_I2C_HZ = 400000; // descendre à 200000 si ça décroche
constexpr uint8_t ADRESSE_MULTIPLEXEUR = 0x70;
constexpr uint8_t ADRESSE_VL53L8 = 0x29;

// Dernier recours : si la carte est figée 8 s, elle seule redémarre.
constexpr uint32_t CHIEN_DE_GARDE_MS = 8000;
static_assert(VITESSE_I2C_HZ >= 200000,
              "Trop lent : charger un capteur dépasserait le délai du chien de garde");

/* ------------------------------------------------------------------ */
/* 6. LES LIAISONS                                                     */
/* ------------------------------------------------------------------ */

// Le câble USB, pour la page de debug
constexpr uint32_t VITESSE_SERIE = 115200;
constexpr uint32_t DELAI_DEBUG_MS = 3000;   // sans nouvelle de la page, debug coupé

// La liaison avec la Pico du robot junior. Ce sont les broches Tx et Rx de base
// de la RP2040-Zero. Les fils se croisent : le Tx d'une carte va sur le Rx de
// l'autre. Il faut aussi relier les deux masses (GND).
constexpr uint8_t BROCHE_ROBOT_TX = 0;
constexpr uint8_t BROCHE_ROBOT_RX = 1;
constexpr uint32_t VITESSE_ROBOT = 115200;

// Les délais avec le robot. Sans eux, un câble débranché ferait attendre la
// carte (et le robot !) pour toujours. Au bout du délai, on répond ABANDON.
// Avec la page, ils ne servent pas : on déplace le banc à la main, sans se presser.
// PROVISOIRE : à régler avec le vrai robot.
constexpr uint32_t DELAI_MOUVEMENT_MS = 10000;  // attente du mot FAIT
constexpr uint32_t DELAI_MESURE_MS = 10000;     // pas de boîte, capteur en panne ou absent
