/**************************************************************
alignement.h : les calculs, sans rien de matériel (testable sur PC)

Repère du banc, vu de dessus, quand on regarde la boîte :
      Y (vers la boîte)
      ^
      |            X = 0 : milieu entre les deux capteurs
      +----> X (vers la droite)

Etapes :
 1. chaque cellule devient un point (X, Y) sur la table
 2. on garde les points qui appartiennent à la boîte (la plus proche)
 3. on fait passer UNE droite par les points des DEUX capteurs
    -> son inclinaison donne l'angle à corriger
 4. les bords de la boîte donnent son milieu
    -> et donc le décalage à corriger
**************************************************************/
#pragma once
#include <math.h>
#include <stdint.h>

namespace alignement {

// Types d'unités : le compilateur refuse de mélanger des mm et des degrés
struct Mm     { float v; };
struct Degres { float v; };

constexpr uint8_t NB_COL = 8;        // cellules par ligne du VL53L8
constexpr uint8_t NB_CAPT = 2;       // 0 = gauche, 1 = droite
constexpr float ANGLE_CELLULE_DEG = 45.0f / 8.0f;
constexpr float RAD_PAR_DEG = 0.01745329f;

// Réglages de l'analyse
constexpr float SEUIL_RUPTURE_MM  = 50.0f;   // saut de distance = bord
constexpr float PORTEE_MAX_MM     = 600.0f;  // au-delà, ce n'est pas la boîte
constexpr float ECART_DROITE_MM   = 15.0f;   // un point plus loin est rejeté
constexpr float ANGLE_MAX_DEG     = 30.0f;   // au-delà, mesure pas crédible
constexpr float TOLERANCE_LARGEUR_MM = 60.0f;
constexpr uint8_t NB_MIN_POINTS   = 2;       // par capteur

struct Geometrie {
  Mm     ecartement;      // entre les centres des deux capteurs
  Degres ouverture;       // de chaque capteur vers l'EXTERIEUR
  Mm     largeurBoite;    // face visée
};

// Distances d'un capteur, colonne 0 = la plus à GAUCHE vue du banc
struct Ligne {
  float distance[NB_COL];
  bool  valide[NB_COL];
};

enum class Etat : uint8_t {
  Ok,
  RienVu,             // aucun des deux capteurs ne voit de boîte
  SeulementGauche,    // boîte vue par le capteur gauche seul
  SeulementDroite,
  Incoherent,         // les points ne forment pas une face plane
};

struct Resultat {
  Degres  angle;          // > 0 : tourner à DROITE, < 0 : à GAUCHE
  Mm      distance;       // de la ligne des capteurs à la face
  bool    decalageConnu;  // faux si aucun bord n'est visible
  uint8_t nbBords;        // 2 = fiable, 1 = estimé avec la largeur
  Mm      decalage;       // > 0 : se décaler à DROITE, < 0 : à GAUCHE
};

struct Point { float x; float y; };

// Direction d'un rayon du capteur (angle compté vers la droite), en radians
inline float angleMontage(const Geometrie &g, uint8_t capt) {
  return (capt == 0 ? -g.ouverture.v : g.ouverture.v) * RAD_PAR_DEG;
}
inline float positionX(const Geometrie &g, uint8_t capt) {
  return (capt == 0 ? -0.5f : 0.5f) * g.ecartement.v;
}

// Le VL53L8 donne la distance PERPENDICULAIRE au capteur, pas la longueur
// du rayon. Le point est donc à (d * tan(angle), d), puis on tourne.
inline Point pointCellule(const Geometrie &g, uint8_t capt, uint8_t col, float d) {
  const float a = (static_cast<float>(col) - 3.5f) * ANGLE_CELLULE_DEG * RAD_PAR_DEG;
  const float m = angleMontage(g, capt);
  const float lateral = d * tanf(a);
  return Point{positionX(g, capt) + lateral * cosf(m) + d * sinf(m),
               d * cosf(m) - lateral * sinf(m)};
}

// Groupe de cellules voisines qui voient la boîte
struct Groupe { bool existe; uint8_t debut; uint8_t fin; };

// On part du point le plus proche et on s'étend tant qu'il n'y a pas de saut
inline Groupe chercherBoite(const Geometrie &g, uint8_t capt, const Ligne &l) {
  bool bon[NB_COL] = {};
  Groupe r{false, 0, 0};
  float yMin = PORTEE_MAX_MM;
  for (uint8_t c = 0; c < NB_COL; c++) {
    bon[c] = l.valide[c] && isfinite(l.distance[c]) && l.distance[c] > 0.0f;
    if (!bon[c]) { continue; }
    const float y = pointCellule(g, capt, c, l.distance[c]).y;
    if (y < yMin) { yMin = y; r = Groupe{true, c, c}; }
  }
  if (!r.existe) { return r; }
  while (r.debut > 0 && bon[r.debut - 1] &&
         fabsf(l.distance[r.debut - 1] - l.distance[r.debut]) < SEUIL_RUPTURE_MM) { r.debut--; }
  while (r.fin < NB_COL - 1 && bon[r.fin + 1] &&
         fabsf(l.distance[r.fin + 1] - l.distance[r.fin]) < SEUIL_RUPTURE_MM) { r.fin++; }
  return r;
}

struct Droite { float a; float b; };   // y = a + b * x

// Régression linéaire sur les points des deux groupes
[[nodiscard]] inline bool ajusterDroite(const Geometrie &g, const Ligne (&l)[NB_CAPT],
                                        const Groupe (&gr)[NB_CAPT], Droite &sortie) {
  float n = 0, sx = 0, sy = 0, sxy = 0, sxx = 0;
  for (uint8_t k = 0; k < NB_CAPT; k++) {
    for (uint8_t c = gr[k].debut; c <= gr[k].fin; c++) {
      const Point p = pointCellule(g, k, c, l[k].distance[c]);
      n += 1.0f; sx += p.x; sy += p.y; sxy += p.x * p.y; sxx += p.x * p.x;
    }
  }
  const float den = n * sxx - sx * sx;
  if (!(den > 1.0f)) { return false; }
  const float b = (n * sxy - sx * sy) / den;
  sortie = Droite{(sy - b * sx) / n, b};
  return true;
}

// Ecart entre une cellule et la droite : > 0 derrière la face, < 0 devant
inline float ecart(const Geometrie &g, const Ligne &l, uint8_t capt, uint8_t c, const Droite &d) {
  const Point p = pointCellule(g, capt, c, l.distance[c]);
  return (p.y - d.a - d.b * p.x) / sqrtf(1.0f + d.b * d.b);
}

// Position X où la limite entre deux cellules coupe la face de la boîte.
// "limite" = 0 : bord gauche de la colonne 0 ... 8 : bord droit de la 7
[[nodiscard]] inline bool bordSurFace(const Geometrie &g, uint8_t capt, uint8_t limite,
                                      const Droite &d, float &x) {
  const float a = (static_cast<float>(limite) - 4.0f) * ANGLE_CELLULE_DEG * RAD_PAR_DEG
                + angleMontage(g, capt);
  const float x0 = positionX(g, capt);
  const float den = cosf(a) - d.b * sinf(a);
  if (!(den > 0.1f)) { return false; }
  x = x0 + (d.a + d.b * x0) / den * sinf(a);
  return true;
}

// Fonction principale. "r" n'est écrit que si le retour est Etat::Ok
[[nodiscard]] inline Etat calculer(const Geometrie &g, const Ligne (&l)[NB_CAPT], Resultat &r) {
  Groupe gr[NB_CAPT] = {chercherBoite(g, 0, l[0]), chercherBoite(g, 1, l[1])};
  if (!gr[0].existe && !gr[1].existe) { return Etat::RienVu; }
  if (!gr[1].existe) { return Etat::SeulementGauche; }
  if (!gr[0].existe) { return Etat::SeulementDroite; }
  const float yG = pointCellule(g, 0, gr[0].debut, l[0].distance[gr[0].debut]).y;
  const float yD = pointCellule(g, 1, gr[1].fin, l[1].distance[gr[1].fin]).y;

  const Etat unSeul = yG < yD ? Etat::SeulementGauche : Etat::SeulementDroite;

  // On retire un par un, du côté extérieur, les points situés DERRIERE la
  // droite : c'est le côté de la boîte, visible quand elle est de travers
  Droite d{0.0f, 0.0f};
  while (true) {
    if (gr[0].fin - gr[0].debut + 1 < NB_MIN_POINTS ||
        gr[1].fin - gr[1].debut + 1 < NB_MIN_POINTS) { return Etat::Incoherent; }
    if (!ajusterDroite(g, l, gr, d)) { return Etat::Incoherent; }
    const float eG = ecart(g, l[0], 0, gr[0].debut, d);
    const float eD = ecart(g, l[1], 1, gr[1].fin, d);
    if (eG <= ECART_DROITE_MM && eD <= ECART_DROITE_MM) { break; }
    if (eG > eD) { gr[0].debut++; } else { gr[1].fin--; }
  }
  // S'il reste des points hors de la droite, les deux capteurs ne voient pas
  // la même face : l'un voit la boîte, l'autre le fond
  for (uint8_t k = 0; k < NB_CAPT; k++) {
    for (uint8_t c = gr[k].debut; c <= gr[k].fin; c++) {
      if (fabsf(ecart(g, l[k], k, c, d)) > ECART_DROITE_MM) { return unSeul; }
    }
  }

  const float pente = atanf(d.b);
  if (fabsf(pente) > ANGLE_MAX_DEG * RAD_PAR_DEG) {
    return unSeul;
  }

  // Bords : visibles seulement s'il reste des cellules au-delà du groupe
  float xG = 0.0f, xD = 0.0f;
  const bool bordG = gr[0].debut > 0 && bordSurFace(g, 0, gr[0].debut, d, xG);
  const bool bordD = gr[1].fin < NB_COL - 1 &&
                     bordSurFace(g, 1, static_cast<uint8_t>(gr[1].fin + 1), d, xD);
  // Position le long de la face = décalage qu'il restera APRES la rotation
  const float demi = 0.5f * g.largeurBoite.v;
  const float sG = xG * cosf(pente) + (d.a + d.b * xG) * sinf(pente);
  const float sD = xD * cosf(pente) + (d.a + d.b * xD) * sinf(pente);

  Resultat s{};
  // côté droit plus loin (pente > 0) : il faut tourner à gauche (négatif)
  s.angle = Degres{-pente / RAD_PAR_DEG};
  s.distance = Mm{d.a * cosf(pente)};
  if (bordG && bordD && fabsf((sD - sG) - g.largeurBoite.v) < TOLERANCE_LARGEUR_MM) {
    s.decalageConnu = true; s.nbBords = 2; s.decalage = Mm{0.5f * (sG + sD)};
  } else if (bordG != bordD) {
    s.decalageConnu = true; s.nbBords = 1;
    s.decalage = Mm{bordG ? sG + demi : sD - demi};
  }
  r = s;
  return Etat::Ok;
}

}  // namespace alignement
