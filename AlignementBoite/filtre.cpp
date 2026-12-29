#include "filtre.hpp"

namespace filtre {
namespace {

constexpr uint8_t STATUT_SUR = 5;
constexpr uint8_t STATUT_MOYEN = 9;

bool utilisable(const Echantillon &e, bool accepterMoyen) {
  const bool statutOk = e.statut == STATUT_SUR || (accepterMoyen && e.statut == STATUT_MOYEN);
  return statutOk && e.distance_mm > 0 && e.incertitude_mm <= INCERTITUDE_MAX_MM;
}

// Copie les mesures utilisables dans "gardes", et renvoie leur nombre.
uint8_t choisir(const Echantillon *echantillons, uint8_t nombre, bool accepterMoyen,
                Echantillon *gardes) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < nombre; i++) {
    if (utilisable(echantillons[i], accepterMoyen)) {
      gardes[n] = echantillons[i];
      n++;
    }
  }
  return n;
}

// Range de la plus petite distance à la plus grande (tri par insertion : on
// place chaque mesure à sa place parmi les précédentes, comme des cartes).
void ranger(Echantillon *e, uint8_t nombre) {
  for (uint8_t i = 1; i < nombre; i++) {
    const Echantillon carte = e[i];
    uint8_t place = i;
    while (place > 0 && e[place - 1].distance_mm > carte.distance_mm) {
      e[place] = e[place - 1];
      place--;
    }
    e[place] = carte;
  }
}

}  // namespace

bool filtrer(const Echantillon *echantillons, uint8_t nombre, Valeur &valeur) {
  if (echantillons == nullptr || nombre > TRAMES_PAR_MESURE) {
    return false;
  }
  // D'abord avec les mesures sûres seulement. S'il n'y en a pas assez, on
  // accepte aussi les moyennes.
  Echantillon gardes[TRAMES_PAR_MESURE] = {};
  uint8_t n = choisir(echantillons, nombre, false, gardes);
  if (n < TRAMES_VALIDES_MIN) {
    n = choisir(echantillons, nombre, true, gardes);
  }
  if (n < TRAMES_VALIDES_MIN) {
    return false;
  }

  ranger(gardes, n);
  const int32_t mediane = gardes[n / 2].distance_mm;

  int32_t sommeDistances = 0;
  int32_t sommeIncertitudes = 0;
  uint8_t accord = 0;
  for (uint8_t i = 0; i < n; i++) {
    const int32_t ecart = gardes[i].distance_mm - mediane;
    if (ecart >= -ECART_MEDIANE_MAX_MM && ecart <= ECART_MEDIANE_MAX_MM) {
      sommeDistances += gardes[i].distance_mm;
      sommeIncertitudes += gardes[i].incertitude_mm;
      accord++;
    }
  }
  // Les mesures hésitent entre deux distances (un bord, par exemple) : cette
  // case n'est pas fiable, on préfère ne rien dire.
  if (accord < TRAMES_VALIDES_MIN) {
    return false;
  }
  valeur.distance_mm = static_cast<float>(sommeDistances) / static_cast<float>(accord);
  valeur.incertitude_mm = static_cast<float>(sommeIncertitudes) / static_cast<float>(accord);
  return true;
}

}  // namespace filtre
