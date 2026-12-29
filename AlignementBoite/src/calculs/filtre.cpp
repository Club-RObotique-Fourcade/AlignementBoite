/*
 * filtre.cpp : LE TRI DES MESURES, en détail.
 *
 * L'exemple complet, avec des vrais nombres, est au début de filtre.hpp.
 * Pour bien lire : commence par filtrer(), tout en bas.
 */
#include "filtre.hpp"

namespace filtre {
namespace {  // privé à ce fichier

// Le capteur donne une note à chaque mesure. ST appelle ça le "statut" :
constexpr uint8_t STATUT_SUR = 5;     // mesure sûre à 100 %
constexpr uint8_t STATUT_MOYEN = 9;   // 50 % : peut-être deux objets mélangés
// Tous les autres (255 = rien vu, par exemple) sont refusés.

// Cette mesure mérite-t-elle d'être gardée ? Il faut une bonne note, une
// distance possible, et un bruit pas trop grand.
bool utilisable(const Echantillon &mesure, bool accepterMoyen) {
  const bool statutOk =
      mesure.statut == STATUT_SUR || (accepterMoyen && mesure.statut == STATUT_MOYEN);
  return statutOk && mesure.distance_mm > 0 && mesure.incertitude_mm <= INCERTITUDE_MAX_MM;
}

// Copie les mesures utilisables, les unes à la suite des autres, dans
// "gardes". Renvoie combien il y en a.
uint8_t choisir(const Echantillon *echantillons, uint8_t nombre, bool accepterMoyen,
                Echantillon *gardes) {
  uint8_t nbGardes = 0;
  for (uint8_t i = 0; i < nombre; i++) {
    if (utilisable(echantillons[i], accepterMoyen)) {
      gardes[nbGardes] = echantillons[i];
      nbGardes++;
    }
  }
  return nbGardes;
}

// Range les mesures de la plus petite distance à la plus grande.
//
// C'est la méthode que tu utilises pour ranger des cartes dans ta main : tu
// prends la carte suivante, et tu la glisses vers la gauche jusqu'à ce que sa
// voisine soit plus petite. (Son vrai nom : le "tri par insertion".)
void ranger(Echantillon *mesures, uint8_t nombre) {
  for (uint8_t i = 1; i < nombre; i++) {
    // La carte à placer, et l'endroit où elle est pour l'instant
    const Echantillon carte = mesures[i];
    uint8_t place = i;
    // Tant que la voisine de gauche est plus grande, on la pousse à droite
    while (place > 0 && mesures[place - 1].distance_mm > carte.distance_mm) {
      mesures[place] = mesures[place - 1];
      place--;
    }
    mesures[place] = carte;
  }
}

}  // namespace

bool filtrer(const Echantillon *echantillons, uint8_t nombre, Valeur &valeur) {
  // Sécurité : on refuse un appel qui n'a pas de sens, plutôt que d'aller lire
  // n'importe où dans la mémoire.
  if (echantillons == nullptr || nombre > TRAMES_PAR_MESURE) {
    return false;
  }
  // 1. GARDER LES BONNES. On essaie d'abord avec les mesures sûres. S'il n'y en
  //    a pas assez, on accepte aussi les moyennes : mieux que rien.
  Echantillon gardes[TRAMES_PAR_MESURE] = {};
  uint8_t nbGardes = choisir(echantillons, nombre, false, gardes);
  if (nbGardes < TRAMES_VALIDES_MIN) {
    nbGardes = choisir(echantillons, nombre, true, gardes);
  }
  if (nbGardes < TRAMES_VALIDES_MIN) {
    return false;
  }

  // 2. TROUVER LA MÉDIANE. Une fois les mesures rangées, c'est celle du milieu.
  //    Son grand avantage : une valeur folle finit tout au bout de la rangée, et
  //    ne change donc pas celle du milieu.
  ranger(gardes, nbGardes);
  const int32_t mediane = gardes[nbGardes / 2].distance_mm;

  // 3. FAIRE LA MOYENNE de celles qui sont proches de la médiane (à 2 cm près).
  //    Les valeurs folles sont loin : elles ne comptent pas.
  int32_t sommeDistances = 0;
  int32_t sommeIncertitudes = 0;
  uint8_t accord = 0;
  for (uint8_t i = 0; i < nbGardes; i++) {
    const int32_t ecart = gardes[i].distance_mm - mediane;
    if (ecart >= -ECART_MEDIANE_MAX_MM && ecart <= ECART_MEDIANE_MAX_MM) {
      sommeDistances += gardes[i].distance_mm;
      sommeIncertitudes += gardes[i].incertitude_mm;
      accord++;
    }
  }
  // Trop peu de mesures d'accord ? La case hésite entre deux distances. C'est
  // typique du bord de la boîte : un coup la boîte, un coup le mur. On préfère
  // dire "je ne sais pas" plutôt que donner une valeur au hasard.
  if (accord < TRAMES_VALIDES_MIN) {
    return false;
  }
  valeur.distance_mm = static_cast<float>(sommeDistances) / static_cast<float>(accord);
  valeur.incertitude_mm = static_cast<float>(sommeIncertitudes) / static_cast<float>(accord);
  return true;
}

}  // namespace filtre
