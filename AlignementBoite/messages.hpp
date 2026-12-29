/*
 * messages.hpp : PARLER AVEC LA PAGE DE DEBUG, par le câble USB.
 *
 * Le debug est coupé par défaut : la carte n'envoie alors rien du tout.
 * La page envoie "debug_true" chaque seconde. Si elle se tait 3 secondes
 * (page fermée, câble débranché), le debug se coupe tout seul.
 *
 * Chaque message est une ligne de texte au format JSON, facile à lire pour
 * la page. Exemple : {"t":"log","n":"INFO","ms":1200,"m":"bonjour"}
 */
#pragma once

#include "alignement.hpp"
#include "filtre.hpp"

namespace messages {

// Ce que la page peut demander
enum class Commande : uint8_t {
  Aucune,
  DebugOui,
  DebugNon,
  MouvementFait,
  Recommencer,
  Reference,
  EffacerReference,
};

void demarrer();

// Lit ce que la page a envoyé. À appeler à chaque tour de loop().
[[nodiscard]] Commande recevoir();

bool debugActif();

// Les trois niveaux de message. S'utilisent comme printf :
//   info("distance %d mm", 120);
void info(const char *format, ...) __attribute__((format(printf, 1, 2)));
void attention(const char *format, ...) __attribute__((format(printf, 1, 2)));
void erreur(const char *format, ...) __attribute__((format(printf, 1, 2)));

// Les données pour le visuel de la page. "resultat" est lu si l'état est Ok.
void envoyerConfig();
void envoyerMesure(const alignement::Mesure &mesure, alignement::Etat etat,
                   const alignement::Resultat &resultat, const char *phase);
// Une trame brute (64 cases), avant le tri. Sert aux fichiers d'essai.
void envoyerTrame(uint8_t cote, const filtre::Echantillon *cases);
void envoyerOrdre(const char *nom, float valeur, const char *unite, const char *raison);

}  // namespace messages
