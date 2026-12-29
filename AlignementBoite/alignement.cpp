#include "alignement.hpp"

#include <math.h>

namespace alignement {
namespace {  // tout ce qui suit est privé à ce fichier

constexpr float RADIANS_PAR_DEGRE = 0.01745329f;
constexpr float ANGLE_COLONNE_DEG = 45.0f / 8.0f;  // le capteur voit 45° en 8 colonnes

constexpr float PORTEE_MAX_MM = 600.0f;       // plus loin, ce n'est pas notre boîte
constexpr float SAUT_BORD_MM = 50.0f;         // saut de distance entre 2 cases = bord
constexpr float ECART_FACE_MAX_MM = 15.0f;    // plus loin de la droite : point rejeté
constexpr float ANGLE_MAX_DEG = 30.0f;        // au-delà, la mesure n'est pas crédible
constexpr float ECART_LARGEUR_MAX_MM = 60.0f; // boîte anormale au-delà
constexpr uint8_t COLONNES_MIN = 2;           // par capteur

// Une ligne de 8 distances, celle qui regarde à l'horizontale
struct Ligne {
  float distance_mm[NB_COLONNES];
  bool valide[NB_COLONNES];
};

bool distanceUtilisable(const Grille &g, uint8_t cellule) {
  const float d = g.distance_mm[cellule];
  return g.valide[cellule] && isfinite(d) && d > 0.0f && d < 5000.0f;
}

// Résume une colonne en une seule distance, avec les rangées choisies dans
// config.h. Si elles ne sont pas d'accord (l'une passe au-dessus de la boîte,
// par exemple), on garde le plus grand groupe d'accord. En cas d'égalité, on
// garde le plus proche. Renvoie false si aucune rangée n'a de mesure.
[[nodiscard]] bool resumerColonne(const Grille &g, uint8_t colonne, float &distance_mm) {
  uint8_t meilleurNombre = 0;
  float meilleurRepere = 0.0f;
  for (uint8_t i = 0; i < RANGEES_UTILISEES; i++) {
    const uint8_t cellule =
        static_cast<uint8_t>((PREMIERE_RANGEE + i) * NB_COLONNES + colonne);
    if (!distanceUtilisable(g, cellule)) {
      continue;
    }
    // Cette rangée sert de repère : combien d'autres sont d'accord avec elle ?
    const float repere = g.distance_mm[cellule];
    uint8_t nombre = 0;
    float somme = 0.0f;
    for (uint8_t k = 0; k < RANGEES_UTILISEES; k++) {
      const uint8_t autre =
          static_cast<uint8_t>((PREMIERE_RANGEE + k) * NB_COLONNES + colonne);
      if (distanceUtilisable(g, autre) &&
          fabsf(g.distance_mm[autre] - repere) < SAUT_BORD_MM) {
        nombre++;
        somme += g.distance_mm[autre];
      }
    }
    if (nombre > meilleurNombre || (nombre == meilleurNombre && repere < meilleurRepere)) {
      meilleurNombre = nombre;
      meilleurRepere = repere;
      distance_mm = somme / static_cast<float>(nombre);  // nombre >= 1 : elle-même
    }
  }
  return meilleurNombre > 0;
}

// Résume la grille 8x8 en une ligne de 8 distances.
Ligne ligneDuMilieu(const Grille &g) {
  Ligne ligne = {};
  for (uint8_t c = 0; c < NB_COLONNES; c++) {
    ligne.valide[c] = resumerColonne(g, c, ligne.distance_mm[c]);
  }
  return ligne;
}

// Étape 2 : on part du point le plus proche, puis on ajoute les colonnes
// voisines tant que la distance ne fait pas de saut.
Groupe chercherBoite(const PoseCapteur &pose, const Ligne &ligne) {
  Groupe g = {false, 0, 0};
  float yMin = PORTEE_MAX_MM;
  for (uint8_t c = 0; c < NB_COLONNES; c++) {
    if (!ligne.valide[c]) {
      continue;
    }
    const float y = pointVu(pose, c, ligne.distance_mm[c]).y_mm;
    if (y < yMin) {
      yMin = y;
      g = Groupe{true, c, c};
    }
  }
  if (!g.existe) {
    return g;
  }
  const auto memeObjet = [&ligne](uint8_t a, uint8_t b) {
    return ligne.valide[a] && ligne.valide[b] &&
           fabsf(ligne.distance_mm[a] - ligne.distance_mm[b]) < SAUT_BORD_MM;
  };
  while (g.debut > 0 && memeObjet(static_cast<uint8_t>(g.debut - 1), g.debut)) {
    g.debut--;
  }
  while (g.fin < NB_COLONNES - 1 && memeObjet(static_cast<uint8_t>(g.fin + 1), g.fin)) {
    g.fin++;
  }
  return g;
}

uint8_t taille(const Groupe &g) {
  return static_cast<uint8_t>(g.fin - g.debut + 1);
}

// Ce qui est regroupé pour les étapes 3 et 4
struct Contexte {
  const PoseCapteur *pose[NB_CAPTEURS];
  Ligne ligne[NB_CAPTEURS];
  Groupe groupe[NB_CAPTEURS];
};

// La case au bord de la boîte voit souvent un peu de boîte et un peu de mur :
// sa distance est fausse. On ne s'en sert pas pour tracer la droite.
bool caseDeBord(const Groupe &g, uint8_t colonne) {
  if (taille(g) <= COLONNES_MIN) {
    return false;  // trop peu de points, on les garde tous
  }
  const bool bordGauche = colonne == g.debut && g.debut > 0;
  const bool bordDroit = colonne == g.fin && g.fin < NB_COLONNES - 1;
  return bordGauche || bordDroit;
}

// Étape 3 : la droite qui passe au plus près de tous les points des DEUX
// capteurs (méthode des moindres carrés, ou "régression linéaire").
[[nodiscard]] bool tracerDroite(const Contexte &ctx, Droite &droite) {
  float n = 0.0f, sx = 0.0f, sy = 0.0f, sxy = 0.0f, sxx = 0.0f;
  for (uint8_t k = 0; k < NB_CAPTEURS; k++) {
    for (uint8_t c = ctx.groupe[k].debut; c <= ctx.groupe[k].fin; c++) {
      if (caseDeBord(ctx.groupe[k], c)) {
        continue;
      }
      const Point p = pointVu(*ctx.pose[k], c, ctx.ligne[k].distance_mm[c]);
      n += 1.0f;
      sx += p.x_mm;
      sy += p.y_mm;
      sxy += p.x_mm * p.y_mm;
      sxx += p.x_mm * p.x_mm;
    }
  }
  const float diviseur = n * sxx - sx * sx;
  if (!(diviseur > 1.0f)) {  // points tous alignés sur X : pas de droite possible
    return false;
  }
  droite.b = (n * sxy - sx * sy) / diviseur;
  droite.a_mm = (sy - droite.b * sx) / n;
  return isfinite(droite.a_mm) && isfinite(droite.b);
}

// Écart entre un point et la droite. > 0 : derrière la face. < 0 : devant.
float ecartALaFace(const Contexte &ctx, uint8_t k, uint8_t colonne, const Droite &d) {
  const Point p = pointVu(*ctx.pose[k], colonne, ctx.ligne[k].distance_mm[colonne]);
  return (p.y_mm - d.a_mm - d.b * p.x_mm) / sqrtf(1.0f + d.b * d.b);
}

// Étape 4 : le bord est entre la dernière case qui voit la boîte et la
// suivante. On prend le rayon qui passe entre les deux, et on regarde où il
// coupe la face. "limite" : 0 = bord gauche de la colonne 0, 8 = bord droit de la 7.
[[nodiscard]] bool bordSurLaFace(const PoseCapteur &pose, uint8_t limite, const Droite &d,
                                 Mm &bord) {
  const float angle = ((static_cast<float>(limite) - 4.0f) * ANGLE_COLONNE_DEG + pose.angle.v) *
                      RADIANS_PAR_DEGRE;
  const float diviseur = cosf(angle) - d.b * sinf(angle);
  if (!(diviseur > 0.1f)) {  // rayon presque parallèle à la face
    return false;
  }
  const float longueur = (d.a_mm + d.b * pose.x.v + pose.recul.v) / diviseur;
  bord = Mm{pose.x.v + longueur * sinf(angle)};
  return isfinite(bord.v);
}

}  // namespace

Point pointVu(const PoseCapteur &pose, uint8_t colonne, float distance_mm) {
  // Le VL53L8 donne la distance tout droit devant lui, même pour les cases
  // sur le côté. Le point est donc à distance * tan(angle) sur le côté.
  const float angleCase =
      (static_cast<float>(colonne) - 3.5f) * ANGLE_COLONNE_DEG * RADIANS_PAR_DEGRE;
  const float cote = distance_mm * tanf(angleCase);
  // On tourne ensuite ce point de l'angle du capteur, et on le déplace.
  const float angle = pose.angle.v * RADIANS_PAR_DEGRE;
  return Point{pose.x.v + cote * cosf(angle) + distance_mm * sinf(angle),
               -pose.recul.v + distance_mm * cosf(angle) - cote * sinf(angle)};
}

Etat calculer(const Montage &montage, const Mesure &mesure, Resultat &resultat) {
  Contexte ctx = {{&montage.gauche, &montage.droite}, {}, {}};
  for (uint8_t k = 0; k < NB_CAPTEURS; k++) {
    ctx.ligne[k] = ligneDuMilieu(mesure.capteur[k]);
    ctx.groupe[k] = chercherBoite(*ctx.pose[k], ctx.ligne[k]);
  }
  Groupe &gG = ctx.groupe[0];
  Groupe &gD = ctx.groupe[1];
  if (!gG.existe && !gD.existe) {
    return Etat::RienVu;
  }
  if (!gD.existe) {
    return Etat::BoutGauche;
  }
  if (!gG.existe) {
    return Etat::BoutDroite;
  }

  // Si les deux capteurs ne voient pas le même objet, la boîte est du côté
  // du plus proche, et l'autre voit le mur derrière.
  const float yG = pointVu(*ctx.pose[0], gG.debut, ctx.ligne[0].distance_mm[gG.debut]).y_mm;
  const float yD = pointVu(*ctx.pose[1], gD.fin, ctx.ligne[1].distance_mm[gD.fin]).y_mm;
  const Etat unSeulVoitLaBoite = yG < yD ? Etat::BoutGauche : Etat::BoutDroite;

  // On trace la droite, puis on enlève un par un, à l'extérieur, les points
  // qui sont DERRIÈRE : c'est le côté de la boîte ou un peu de mur.
  // La boucle finit toujours : chaque tour enlève un point, ou s'arrête.
  Droite face = {0.0f, 0.0f};
  while (true) {
    const bool gaucheTropPeu = taille(gG) < COLONNES_MIN;
    const bool droiteTropPeu = taille(gD) < COLONNES_MIN;
    if (gaucheTropPeu && droiteTropPeu) {
      return Etat::Incoherent;
    }
    // Une seule colonne ne suffit pas : c'est comme si ce capteur ne voyait rien.
    if (gaucheTropPeu) {
      return Etat::BoutDroite;
    }
    if (droiteTropPeu) {
      return Etat::BoutGauche;
    }
    if (!tracerDroite(ctx, face)) {
      return Etat::Incoherent;
    }
    const float eG = ecartALaFace(ctx, 0, gG.debut, face);
    const float eD = ecartALaFace(ctx, 1, gD.fin, face);
    if (eG <= ECART_FACE_MAX_MM && eD <= ECART_FACE_MAX_MM) {
      break;
    }
    if (eG > eD) {
      gG.debut++;
    } else {
      gD.fin--;
    }
  }

  // Il ne doit plus rester de point hors de la droite.
  for (uint8_t k = 0; k < NB_CAPTEURS; k++) {
    for (uint8_t c = ctx.groupe[k].debut; c <= ctx.groupe[k].fin; c++) {
      if (fabsf(ecartALaFace(ctx, k, c, face)) > ECART_FACE_MAX_MM) {
        return unSeulVoitLaBoite;
      }
    }
  }
  const float pente = atanf(face.b);
  if (fabsf(pente) > ANGLE_MAX_DEG * RADIANS_PAR_DEGRE) {
    return unSeulVoitLaBoite;
  }

  Resultat r = {};
  r.face = face;
  r.groupe[0] = gG;
  r.groupe[1] = gD;
  // Côté droit plus loin (pente > 0) : il faut tourner à gauche (négatif).
  r.angle = Degres{-pente / RADIANS_PAR_DEGRE};
  r.distance = Mm{face.a_mm * cosf(pente)};

  // Un bord est vu seulement s'il reste des cases au-delà de la boîte.
  r.bordVu[0] = gG.debut > 0 && bordSurLaFace(montage.gauche, gG.debut, face, r.bord[0]);
  r.bordVu[1] = gD.fin < NB_COLONNES - 1 &&
                bordSurLaFace(montage.droite, static_cast<uint8_t>(gD.fin + 1), face, r.bord[1]);

  // Place des bords le long de la face : c'est le décalage qu'il restera
  // une fois que le robot aura tourné.
  const auto leLongDeLaFace = [&face, pente](Mm x) {
    return x.v * cosf(pente) + (face.a_mm + face.b * x.v) * sinf(pente);
  };
  const float demiLargeur = LARGEUR_BOITE.v / 2.0f;
  if (r.bordVu[0] && r.bordVu[1]) {
    const float sG = leLongDeLaFace(r.bord[0]);
    const float sD = leLongDeLaFace(r.bord[1]);
    if (fabsf((sD - sG) - LARGEUR_BOITE.v) > ECART_LARGEUR_MAX_MM) {
      return Etat::BoiteAnormale;
    }
    r.nbBords = 2;
    r.decalage = Mm{(sG + sD) / 2.0f};
  } else if (r.bordVu[0]) {
    r.nbBords = 1;
    r.decalage = Mm{leLongDeLaFace(r.bord[0]) + demiLargeur};
  } else if (r.bordVu[1]) {
    r.nbBords = 1;
    r.decalage = Mm{leLongDeLaFace(r.bord[1]) - demiLargeur};
  }
  if (!isfinite(r.angle.v) || !isfinite(r.distance.v) || !isfinite(r.decalage.v)) {
    return Etat::Incoherent;
  }
  resultat = r;
  return Etat::Ok;
}

const char *nomEtat(Etat etat) {
  switch (etat) {
    case Etat::Ok: return "Ok";
    case Etat::RienVu: return "RienVu";
    case Etat::BoutGauche: return "BoutGauche";
    case Etat::BoutDroite: return "BoutDroite";
    case Etat::Incoherent: return "Incoherent";
    case Etat::BoiteAnormale: return "BoiteAnormale";
  }
  return "Inconnu";
}

}  // namespace alignement
