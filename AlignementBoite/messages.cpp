#include "messages.hpp"

#include <Arduino.h>
#include <stdarg.h>
#include <string.h>

#include "capteurs.hpp"

namespace messages {
namespace {

constexpr uint8_t LONGUEUR_COMMANDE = 32;
constexpr uint8_t LONGUEUR_TEXTE = 160;
constexpr uint8_t OCTETS_MAX_PAR_TOUR = 64;  // pour ne jamais rester bloqué à lire

bool actif = false;
uint32_t dernierSigne_ms = 0;   // dernière nouvelle de la page
char ligne[LONGUEUR_COMMANDE];  // commande en cours de réception
uint8_t longueur = 0;
bool tropLongue = false;
uint32_t numeroMesure = 0;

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

void log(const char *niveau, const char *format, va_list arguments) {
  if (!actif) {
    return;
  }
  char texte[LONGUEUR_TEXTE];
  vsnprintf(texte, sizeof(texte), format, arguments);  // coupe si trop long
  // Un guillemet ou une barre oblique inverse casserait le JSON.
  for (char *c = texte; *c != '\0'; c++) {
    if (*c == '"' || *c == '\\' || *c == '\n' || *c == '\r' || *c == '\t') {
      *c = ' ';
    }
  }
  Serial.printf("{\"t\":\"log\",\"n\":\"%s\",\"ms\":%lu,\"m\":\"%s\"}\n", niveau,
                static_cast<unsigned long>(millis()), texte);
}

void envoyerPose(const char *nom, const PoseCapteur &pose) {
  Serial.printf("{\"nom\":\"%s\",\"x\":%.1f,\"recul\":%.1f,\"angle\":%.1f}", nom,
                static_cast<double>(pose.x.v), static_cast<double>(pose.recul.v),
                static_cast<double>(pose.angle.v));
}

}  // namespace

void demarrer() { Serial.begin(VITESSE_SERIE); }

bool debugActif() { return actif; }

Commande recevoir() {
  // On lit d'abord ce qui est déjà arrivé : le démarrage des capteurs dure
  // plusieurs secondes, et la page a pu parler pendant ce temps.
  if (actif && Serial.available() == 0 && millis() - dernierSigne_ms > DELAI_DEBUG_MS) {
    actif = false;
    return Commande::DebugNon;
  }
  for (uint8_t i = 0; i < OCTETS_MAX_PAR_TOUR && Serial.available() > 0; i++) {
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
    ligne[longueur] = '\0';
    const Commande commande = tropLongue ? Commande::Aucune : comprendre(ligne);
    longueur = 0;
    tropLongue = false;
    if (commande == Commande::Aucune) {
      continue;
    }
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
                   const alignement::Resultat &r, const char *phase) {
  if (!actif) {
    return;
  }
  numeroMesure++;
  Serial.printf("{\"t\":\"mesure\",\"n\":%lu,\"ms\":%lu,\"phase\":\"%s\",\"etat\":\"%s\",\"g\":[",
                static_cast<unsigned long>(numeroMesure), static_cast<unsigned long>(millis()),
                phase, alignement::nomEtat(etat));
  // Les deux grilles brutes. Une case non valide vaut -1.
  for (uint8_t k = 0; k < alignement::NB_CAPTEURS; k++) {
    Serial.print(k == 0 ? "[" : ",[");
    for (uint8_t i = 0; i < alignement::NB_CELLULES; i++) {
      const alignement::Grille &g = mesure.capteur[k];
      Serial.printf("%s%.1f", i == 0 ? "" : ",",
                    g.valide[i] ? static_cast<double>(g.distance_mm[i]) : -1.0);
    }
    Serial.print("]");
  }
  Serial.print("],\"s\":[");
  // L'incertitude de chaque case, en mm
  for (uint8_t k = 0; k < alignement::NB_CAPTEURS; k++) {
    Serial.print(k == 0 ? "[" : ",[");
    for (uint8_t i = 0; i < alignement::NB_CELLULES; i++) {
      Serial.printf("%s%.1f", i == 0 ? "" : ",",
                    static_cast<double>(mesure.capteur[k].incertitude_mm[i]));
    }
    Serial.print("]");
  }
  Serial.print("]");
  if (etat == alignement::Etat::Ok) {
    Serial.printf(",\"r\":{\"angle\":%.2f,\"decalage\":%.1f,\"distance\":%.1f,\"nbBords\":%u,"
                  "\"a\":%.2f,\"b\":%.5f,\"groupes\":[[%u,%u],[%u,%u]],\"bords\":[",
                  static_cast<double>(r.angle.v), static_cast<double>(r.decalage.v),
                  static_cast<double>(r.distance.v), static_cast<unsigned>(r.nbBords),
                  static_cast<double>(r.face.a_mm), static_cast<double>(r.face.b),
                  static_cast<unsigned>(r.groupe[0].debut), static_cast<unsigned>(r.groupe[0].fin),
                  static_cast<unsigned>(r.groupe[1].debut), static_cast<unsigned>(r.groupe[1].fin));
    for (uint8_t k = 0; k < alignement::NB_CAPTEURS; k++) {
      Serial.print(k == 0 ? "" : ",");
      if (r.bordVu[k]) {
        Serial.printf("%.1f", static_cast<double>(r.bord[k].v));
      } else {
        Serial.print("null");
      }
    }
    Serial.print("]}");
  }
  Serial.print("}\n");
}

void envoyerTrame(uint8_t cote, const filtre::Echantillon *cases) {
  if (!actif) {
    return;
  }
  Serial.printf("{\"t\":\"trame\",\"ms\":%lu,\"c\":%u,\"d\":[",
                static_cast<unsigned long>(millis()), static_cast<unsigned>(cote));
  for (uint8_t i = 0; i < alignement::NB_CELLULES; i++) {
    Serial.printf("%s%d", i == 0 ? "" : ",", static_cast<int>(cases[i].distance_mm));
  }
  Serial.print("],\"s\":[");
  for (uint8_t i = 0; i < alignement::NB_CELLULES; i++) {
    Serial.printf("%s%u", i == 0 ? "" : ",", static_cast<unsigned>(cases[i].incertitude_mm));
  }
  Serial.print("],\"k\":[");
  for (uint8_t i = 0; i < alignement::NB_CELLULES; i++) {
    Serial.printf("%s%u", i == 0 ? "" : ",", static_cast<unsigned>(cases[i].statut));
  }
  Serial.print("]}\n");
}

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
