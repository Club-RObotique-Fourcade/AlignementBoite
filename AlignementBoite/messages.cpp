/*
 * messages.cpp : PARLER AVEC LA PAGE, en détail.
 *
 * Dans un sens, la page envoie des mots simples, comme "mouvement_fait".
 * Dans l'autre, la carte répond par des lignes JSON. Le JSON est une façon
 * d'écrire des données que tous les langages savent lire :
 *     {"nom":"avancer","valeur":60.0}
 * Dans le code, les guillemets s'écrivent \" pour ne pas fermer le texte. C'est
 * moche à lire, mais c'est la même chose.
 */
#include "messages.hpp"

#include <Arduino.h>
#include <stdarg.h>
#include <string.h>

#include "capteurs.hpp"

namespace messages {
namespace {  // privé à ce fichier

constexpr uint8_t LONGUEUR_COMMANDE = 32;    // place pour un mot reçu
constexpr uint8_t LONGUEUR_TEXTE = 160;      // place pour un message envoyé
// On lit au plus 64 lettres par tour : même si la page en envoyait sans arrêt,
// le reste du programme continuerait à tourner.
constexpr uint8_t OCTETS_MAX_PAR_TOUR = 64;

bool actif = false;             // le debug, coupé par défaut
uint32_t dernierSigne_ms = 0;   // dernière nouvelle de la page
char ligne[LONGUEUR_COMMANDE];  // commande en cours de réception
uint8_t longueur = 0;           // combien de lettres on a déjà reçues
bool tropLongue = false;        // le mot reçu ne tient pas dans "ligne"
uint32_t numeroMesure = 0;      // 1, 2, 3... pour repérer une mesure perdue

// Transforme un mot reçu ("mouvement_fait") en Commande.
// Pour ajouter un bouton à la page : une ligne de plus dans ce tableau, une
// Commande de plus dans messages.hpp, et un cas de plus dans pilote.cpp.
Commande comprendre(const char *texte) {
  struct Mot {
    const char *texte;
    Commande commande;
  };
  static constexpr Mot MOTS[] = {
      {"debug_true", Commande::DebugOui},
      {"debug_false", Commande::DebugNon},
      {"mouvement_fait", Commande::MouvementFait},
      {"recommencer", Commande::Recommencer},
      {"reference", Commande::Reference},
      {"effacer_reference", Commande::EffacerReference},
  };
  for (const Mot &mot : MOTS) {
    if (strcmp(texte, mot.texte) == 0) {
      return mot.commande;
    }
  }
  return Commande::Aucune;  // mot inconnu : on l'ignore
}

// La vraie fonction derrière info(), attention() et erreur().
// "va_list" est la façon du C de recevoir un nombre de valeurs variable, comme
// le fait printf : info("bonjour") ou info("%d et %d", 1, 2).
void log(const char *niveau, const char *format, va_list arguments) {
  if (!actif) {
    return;
  }
  char texte[LONGUEUR_TEXTE];
  vsnprintf(texte, sizeof(texte), format, arguments);  // coupe si trop long
  // Dans du JSON, un guillemet veut dire "fin du texte". S'il y en a un dans le
  // message, la page ne comprendrait plus rien : on remplace par un espace.
  for (char *c = texte; *c != '\0'; c++) {
    if (*c == '"' || *c == '\\' || *c == '\n' || *c == '\r' || *c == '\t') {
      *c = ' ';
    }
  }
  Serial.printf("{\"t\":\"log\",\"n\":\"%s\",\"ms\":%lu,\"m\":\"%s\"}\n", niveau,
                static_cast<unsigned long>(millis()), texte);
}

// La position d'un capteur, pour que la page sache où le dessiner.
void envoyerPose(const char *nom, const PoseCapteur &pose) {
  Serial.printf("{\"nom\":\"%s\",\"x\":%.1f,\"recul\":%.1f,\"angle\":%.1f}", nom,
                static_cast<double>(pose.x.v), static_cast<double>(pose.recul.v),
                static_cast<double>(pose.angle.v));
}

}  // namespace

void demarrer() { Serial.begin(VITESSE_SERIE); }

bool debugActif() { return actif; }

Commande recevoir() {
  // La page ne donne plus signe de vie depuis 3 secondes : on coupe le debug.
  // Mais seulement si rien n'attend d'être lu. Le démarrage des capteurs dure
  // plusieurs secondes : la page a pu parler sans qu'on l'écoute.
  if (actif && Serial.available() == 0 && millis() - dernierSigne_ms > DELAI_DEBUG_MS) {
    actif = false;
    return Commande::DebugNon;
  }
  for (uint8_t i = 0; i < OCTETS_MAX_PAR_TOUR && Serial.available() > 0; i++) {
    // Les lettres arrivent une par une. On les range dans "ligne" jusqu'au
    // retour à la ligne (\n), qui veut dire "le mot est fini".
    const int octet = Serial.read();
    if (octet < 0) {
      break;
    }
    if (octet != '\n') {
      if (octet == '\r') {
        continue;
      }
      if (longueur < LONGUEUR_COMMANDE - 1) {
        ligne[longueur] = static_cast<char>(octet);
        longueur++;
      } else {
        tropLongue = true;  // ligne trop longue : elle sera jetée en entier
      }
      continue;
    }
    // Le mot est complet. En C, un texte se termine toujours par un zéro.
    ligne[longueur] = '\0';
    const Commande commande = tropLongue ? Commande::Aucune : comprendre(ligne);
    longueur = 0;
    tropLongue = false;
    if (commande == Commande::Aucune) {
      continue;
    }
    // N'importe quel mot connu prouve que la page est toujours là.
    dernierSigne_ms = millis();
    if (commande == Commande::DebugOui) {
      if (actif) {
        continue;  // simple rappel de la page, rien de nouveau
      }
      actif = true;
    } else if (commande == Commande::DebugNon) {
      actif = false;
    }
    return commande;
  }
  return Commande::Aucune;
}

// Trois petites fonctions identiques : seul le niveau change.
void info(const char *format, ...) {
  va_list arguments;
  va_start(arguments, format);
  log("INFO", format, arguments);
  va_end(arguments);
}

void attention(const char *format, ...) {
  va_list arguments;
  va_start(arguments, format);
  log("WARN", format, arguments);
  va_end(arguments);
}

void erreur(const char *format, ...) {
  va_list arguments;
  va_start(arguments, format);
  log("ERROR", format, arguments);
  va_end(arguments);
}

// La carte d'identité du programme, envoyée quand la page se connecte.
void envoyerConfig() {
  if (!actif) {
    return;
  }
  Serial.printf("{\"t\":\"config\",\"version\":\"%s\",\"montage\":\"%s\",\"capteurs\":[",
                VERSION_PROGRAMME, MONTAGE_ACTIF.nom);
  envoyerPose(capteurs::actif(0).nom, MONTAGE_ACTIF.gauche);
  Serial.print(",");
  envoyerPose(capteurs::actif(1).nom, MONTAGE_ACTIF.droite);
  Serial.printf("],\"largeur\":%.1f,\"prise\":%.1f,\"rangees\":[%u,%u]}\n",
                static_cast<double>(LARGEUR_BOITE.v), static_cast<double>(DISTANCE_PRISE.v),
                static_cast<unsigned>(PREMIERE_RANGEE), static_cast<unsigned>(RANGEES_UTILISEES));
}

void envoyerMesure(const alignement::Mesure &mesure, alignement::Etat etat,
                   const alignement::Resultat &resultat, const char *phase) {
  if (!actif) {
    return;
  }
  numeroMesure++;
  Serial.printf("{\"t\":\"mesure\",\"n\":%lu,\"ms\":%lu,\"phase\":\"%s\",\"etat\":\"%s\",\"g\":[",
                static_cast<unsigned long>(numeroMesure), static_cast<unsigned long>(millis()),
                phase, alignement::nomEtat(etat));
  // Les deux grilles, après le tri. Une case refusée vaut -1.
  // (La virgule se met avant chaque valeur, sauf la première : 1,2,3)
  for (uint8_t cote = 0; cote < alignement::NB_CAPTEURS; cote++) {
    Serial.print(cote == 0 ? "[" : ",[");
    for (uint8_t cellule = 0; cellule < alignement::NB_CELLULES; cellule++) {
      const alignement::Grille &grille = mesure.capteur[cote];
      Serial.printf("%s%.1f", cellule == 0 ? "" : ",",
                    grille.valide[cellule] ? static_cast<double>(grille.distance_mm[cellule]) : -1.0);
    }
    Serial.print("]");
  }
  Serial.print("],\"s\":[");
  // L'incertitude de chaque case, en mm : plus c'est petit, mieux c'est.
  for (uint8_t cote = 0; cote < alignement::NB_CAPTEURS; cote++) {
    Serial.print(cote == 0 ? "[" : ",[");
    for (uint8_t cellule = 0; cellule < alignement::NB_CELLULES; cellule++) {
      Serial.printf("%s%.1f", cellule == 0 ? "" : ",",
                    static_cast<double>(mesure.capteur[cote].incertitude_mm[cellule]));
    }
    Serial.print("]");
  }
  Serial.print("]");
  // Le résultat du calcul, seulement s'il y en a un. "null" veut dire "pas de
  // valeur" en JSON : ici, un bord qu'on ne voit pas.
  if (etat == alignement::Etat::Ok) {
    Serial.printf(",\"r\":{\"angle\":%.2f,\"decalage\":%.1f,\"distance\":%.1f,\"nbBords\":%u,"
                  "\"a\":%.2f,\"b\":%.5f,\"groupes\":[[%u,%u],[%u,%u]],\"bords\":[",
                  static_cast<double>(resultat.angle.v), static_cast<double>(resultat.decalage.v),
                  static_cast<double>(resultat.distance.v), static_cast<unsigned>(resultat.nbBords),
                  static_cast<double>(resultat.face.a_mm), static_cast<double>(resultat.face.b),
                  static_cast<unsigned>(resultat.groupe[0].debut),
                  static_cast<unsigned>(resultat.groupe[0].fin),
                  static_cast<unsigned>(resultat.groupe[1].debut),
                  static_cast<unsigned>(resultat.groupe[1].fin));
    for (uint8_t cote = 0; cote < alignement::NB_CAPTEURS; cote++) {
      Serial.print(cote == 0 ? "" : ",");
      if (resultat.bordVu[cote]) {
        Serial.printf("%.1f", static_cast<double>(resultat.bord[cote].v));
      } else {
        Serial.print("null");
      }
    }
    Serial.print("]}");
  }
  Serial.print("}\n");
}

// Une trame brute : d = distances, s = incertitudes, cote = notes du capteur.
// Elle permet de rejouer un essai plus tard, même avec un autre tri.
void envoyerTrame(uint8_t cote, const filtre::Echantillon *cases) {
  if (!actif) {
    return;
  }
  Serial.printf("{\"t\":\"trame\",\"ms\":%lu,\"c\":%u,\"d\":[",
                static_cast<unsigned long>(millis()), static_cast<unsigned>(cote));
  for (uint8_t cellule = 0; cellule < alignement::NB_CELLULES; cellule++) {
    Serial.printf("%s%d", cellule == 0 ? "" : ",", static_cast<int>(cases[cellule].distance_mm));
  }
  Serial.print("],\"s\":[");
  for (uint8_t cellule = 0; cellule < alignement::NB_CELLULES; cellule++) {
    Serial.printf("%s%u", cellule == 0 ? "" : ",", static_cast<unsigned>(cases[cellule].incertitude_mm));
  }
  Serial.print("],\"k\":[");
  for (uint8_t cellule = 0; cellule < alignement::NB_CELLULES; cellule++) {
    Serial.printf("%s%u", cellule == 0 ? "" : ",", static_cast<unsigned>(cases[cellule].statut));
  }
  Serial.print("]}\n");
}

// Un ordre, pour l'écrire en grand dans la page et dessiner la flèche.
void envoyerOrdre(const char *nom, float valeur, const char *unite, const char *raison) {
  if (!actif) {
    return;
  }
  Serial.printf("{\"t\":\"ordre\",\"ms\":%lu,\"nom\":\"%s\",\"valeur\":%.1f,\"unite\":\"%s\","
                "\"raison\":\"%s\"}\n",
                static_cast<unsigned long>(millis()), nom, static_cast<double>(valeur), unite,
                raison);
}

}  // namespace messages
