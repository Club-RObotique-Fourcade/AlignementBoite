/*
 * alignement.cpp : LES CALCULS, en détail.
 *
 * L'histoire racontée par ce fichier : on a 2 capteurs, et chacun nous donne
 * des distances. On veut savoir où est la boîte, et comment se placer devant.
 *
 * Pour bien lire : commence par la fonction calculer(), tout en bas. Elle
 * déroule les étapes dans l'ordre et appelle les petites fonctions du dessus.
 */
#include "alignement.hpp"

#include <math.h>

namespace alignement {
namespace {  // tout ce qui suit est privé : les autres fichiers ne le voient pas

/* ------------------------- Les réglages du calcul ------------------------- */

// Les fonctions sinf, cosf, tanf veulent des radians, nous on pense en degrés.
// Pour passer de l'un à l'autre, on multiplie par pi / 180.
constexpr float RADIANS_PAR_DEGRE = 0.01745329f;

// Le capteur voit un angle de 45°, découpé en 8 colonnes : 5,6° par colonne.
constexpr float ANGLE_COLONNE_DEG = 45.0f / 8.0f;

// Plus loin que 60 cm, ce n'est sûrement pas la boîte qu'on veut prendre.
constexpr float PORTEE_MAX_MM = 600.0f;

// Entre deux colonnes voisines, la distance change peu si on regarde le même
// objet. Un saut de plus de 5 cm veut dire qu'on est passé à autre chose :
// c'est le bord de la boîte. (Elle fait 11 cm de profondeur, donc même avec un
// mur collé derrière, le saut est bien visible.)
constexpr float SAUT_BORD_MM = 50.0f;

// Un point à plus de 1,5 cm de la face calculée n'est pas sur cette face.
constexpr float ECART_FACE_MAX_MM = 15.0f;

// Au-delà de 30° de travers, on ne croit plus au résultat : le plus souvent,
// c'est qu'un capteur voit la boîte et l'autre le mur.
constexpr float ANGLE_MAX_DEG = 30.0f;

// Si la largeur mesurée est à plus de 6 cm des 32 cm attendus, il se passe
// quelque chose d'anormal (une boîte tombée contre une autre, par exemple).
constexpr float ECART_LARGEUR_MAX_MM = 60.0f;

// Il faut au moins 2 colonnes de boîte par capteur pour s'y fier.
constexpr uint8_t COLONNES_MIN = 2;

/* --------------- Étape 1 : de la grille 8x8 à une ligne de 8 --------------- */

// La boîte est droite : vue de dessus, toutes les rangées racontent la même
// chose. On les résume donc en UNE seule ligne de 8 distances.
struct Ligne {
  float distance_mm[NB_COLONNES];
  bool valide[NB_COLONNES];
};

// Peut-on se fier à cette case ? Par prudence, on vérifie tout : si un nombre
// absurde passait ici, il fausserait tous les calculs qui suivent.
// (isfinite refuse l'infini et "NaN", le résultat d'un calcul impossible.)
bool distanceUtilisable(const Grille &grille, uint8_t cellule) {
  const float distance = grille.distance_mm[cellule];
  return grille.valide[cellule] && isfinite(distance) && distance > 0.0f && distance < 5000.0f;
}

// Résume une colonne en une seule distance.
//
// On fait voter les rangées choisies dans config.h. Exemple avec 4 rangées :
//     150  152  149  400
// Trois rangées sont d'accord (environ 150), la dernière passe au-dessus de la
// boîte et voit le mur. Le groupe des trois gagne, et on fait sa moyenne.
// En cas d'égalité, on garde le groupe le plus proche : c'est la boîte.
//
// Renvoie false si aucune rangée n'a de mesure dans cette colonne.
[[nodiscard]] bool resumerColonne(const Grille &grille, uint8_t colonne, float &distance_mm) {
  uint8_t meilleurNombre = 0;     // combien de voix a le meilleur groupe
  float meilleurRepere = 0.0f;    // la distance de ce groupe

  for (uint8_t rangee = 0; rangee < RANGEES_UTILISEES; rangee++) {
    // La grille est rangée dans un seul tableau de 64 cases, ligne après
    // ligne. La case (rangée 3, colonne 5) est donc la numéro 3 * 8 + 5 = 29.
    const uint8_t cellule =
        static_cast<uint8_t>((PREMIERE_RANGEE + rangee) * NB_COLONNES + colonne);
    if (!distanceUtilisable(grille, cellule)) {
      continue;  // pas de mesure ici : on passe à la rangée suivante
    }

    // Cette rangée propose sa distance. Combien d'autres sont d'accord ?
    // (Elle compte toujours sa propre voix, donc nombre vaut au moins 1.)
    const float repere = grille.distance_mm[cellule];
    uint8_t nombre = 0;
    float somme = 0.0f;
    for (uint8_t votant = 0; votant < RANGEES_UTILISEES; votant++) {
      const uint8_t autre =
          static_cast<uint8_t>((PREMIERE_RANGEE + votant) * NB_COLONNES + colonne);
      if (distanceUtilisable(grille, autre) &&
          fabsf(grille.distance_mm[autre] - repere) < SAUT_BORD_MM) {
        nombre++;
        somme += grille.distance_mm[autre];
      }
    }

    // Ce groupe bat-il le meilleur trouvé jusqu'ici ?
    if (nombre > meilleurNombre || (nombre == meilleurNombre && repere < meilleurRepere)) {
      meilleurNombre = nombre;
      meilleurRepere = repere;
      distance_mm = somme / static_cast<float>(nombre);
    }
  }
  return meilleurNombre > 0;
}

// Fait la même chose pour les 8 colonnes d'un capteur.
Ligne ligneDuMilieu(const Grille &grille) {
  Ligne ligne = {};
  for (uint8_t colonne = 0; colonne < NB_COLONNES; colonne++) {
    ligne.valide[colonne] = resumerColonne(grille, colonne, ligne.distance_mm[colonne]);
  }
  return ligne;
}

/* ---------------- Étape 2 : quelles colonnes voient la boîte ? -------------- */

// L'idée : la boîte est ce qu'il y a de plus proche. On cherche donc le point
// le plus proche, puis on s'étend à gauche et à droite, de voisin en voisin,
// tant que la distance ne fait pas de saut.
//
//   distances :  260  258  255  150  152  149  151  148
//                 mur  mur  mur  [---- la boîte ----]
//                              ^ saut de 105 mm : on s'arrête là
Groupe chercherBoite(const PoseCapteur &pose, const Ligne &ligne) {
  Groupe groupe = {false, 0, 0};

  // 1. Trouver la colonne la plus proche. On compare la vraie distance vers
  //    l'avant du banc (y), et pas la distance brute : un capteur incliné
  //    regarde de travers, ses distances ne sont pas comparables directement.
  float yMin = PORTEE_MAX_MM;
  for (uint8_t colonne = 0; colonne < NB_COLONNES; colonne++) {
    if (!ligne.valide[colonne]) {
      continue;
    }
    const float y = pointVu(pose, colonne, ligne.distance_mm[colonne]).y_mm;
    if (y < yMin) {
      yMin = y;
      groupe = Groupe{true, colonne, colonne};  // un groupe d'une seule colonne
    }
  }
  if (!groupe.existe) {
    return groupe;  // rien à moins de 60 cm : ce capteur ne voit pas de boîte
  }

  // Deux colonnes voient-elles le même objet ? Oui si les deux ont une mesure,
  // et si ces mesures sont proches. (C'est une "lambda" : une petite fonction
  // écrite sur place, parce qu'on ne s'en sert qu'ici.)
  const auto memeObjet = [&ligne](uint8_t a, uint8_t b) {
    return ligne.valide[a] && ligne.valide[b] &&
           fabsf(ligne.distance_mm[a] - ligne.distance_mm[b]) < SAUT_BORD_MM;
  };

  // 2. S'étendre vers la gauche, jusqu'au saut ou jusqu'à la colonne 0.
  while (groupe.debut > 0 &&
         memeObjet(static_cast<uint8_t>(groupe.debut - 1), groupe.debut)) {
    groupe.debut--;
  }
  // 3. Pareil vers la droite, jusqu'au saut ou jusqu'à la colonne 7.
  while (groupe.fin < NB_COLONNES - 1 &&
         memeObjet(static_cast<uint8_t>(groupe.fin + 1), groupe.fin)) {
    groupe.fin++;
  }
  return groupe;
}

// Nombre de colonnes d'un groupe. De 3 à 5, il y a 3 colonnes (3, 4 et 5) :
// c'est pour ça qu'on ajoute 1.
uint8_t taille(const Groupe &groupe) {
  return static_cast<uint8_t>(groupe.fin - groupe.debut + 1);
}

/* ------------------ Étape 3 : tracer la face de la boîte ------------------- */

// Tout ce que les étapes suivantes ont besoin de savoir, réuni au même endroit.
// Dans chaque tableau : [0] = capteur gauche, [1] = capteur droit.
struct Observation {
  const PoseCapteur *pose[NB_CAPTEURS];   // où est le capteur, et son angle
  Ligne ligne[NB_CAPTEURS];               // ce qu'il mesure
  Groupe groupe[NB_CAPTEURS];             // les colonnes qui voient la boîte
};

// Cette colonne est-elle à cheval sur le bord de la boîte ?
//
// Une case du capteur est large. Au bord, elle voit un peu de boîte ET un peu
// de mur, et donne une distance entre les deux, qui ne correspond à rien. On
// sait donc que le bord est par là, mais on ne se fie pas à sa distance.
bool caseDeBord(const Groupe &groupe, uint8_t colonne) {
  if (taille(groupe) <= COLONNES_MIN) {
    return false;  // on a trop peu de points pour se permettre d'en jeter
  }
  // Si le groupe touche la colonne 0 ou 7, la boîte continue hors de la vue du
  // capteur : ce n'est pas un vrai bord.
  const bool bordGauche = colonne == groupe.debut && groupe.debut > 0;
  const bool bordDroit = colonne == groupe.fin && groupe.fin < NB_COLONNES - 1;
  return bordGauche || bordDroit;
}

// Trace la droite qui passe au plus près de tous les points des DEUX capteurs.
//
// Les points ne sont jamais parfaitement alignés, à cause du bruit. On cherche
// donc la droite "du milieu", comme quand on trace une droite à la règle à
// travers un nuage de points. La recette s'appelle "régression linéaire" : il
// suffit de faire cinq sommes, puis deux divisions.
//
// Pourquoi une seule droite pour les deux capteurs ? Parce que leurs points
// sont très écartés : l'angle est bien plus précis qu'avec un seul capteur.
[[nodiscard]] bool tracerDroite(const Observation &vue, Droite &droite) {
  float nombre = 0.0f;     // combien de points
  float sommeX = 0.0f;
  float sommeY = 0.0f;
  float sommeXY = 0.0f;    // somme des x * y
  float sommeXX = 0.0f;    // somme des x * x

  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    for (uint8_t colonne = vue.groupe[cote].debut; colonne <= vue.groupe[cote].fin; colonne++) {
      if (caseDeBord(vue.groupe[cote], colonne)) {
        continue;
      }
      const Point point =
          pointVu(*vue.pose[cote], colonne, vue.ligne[cote].distance_mm[colonne]);
      nombre += 1.0f;
      sommeX += point.x_mm;
      sommeY += point.y_mm;
      sommeXY += point.x_mm * point.y_mm;
      sommeXX += point.x_mm * point.x_mm;
    }
  }

  // Si tous les points ont le même x, ce diviseur vaut zéro et la division
  // donnerait n'importe quoi. On préfère dire "je ne sais pas".
  const float diviseur = nombre * sommeXX - sommeX * sommeX;
  if (!(diviseur > 1.0f)) {
    return false;
  }
  droite.b = (nombre * sommeXY - sommeX * sommeY) / diviseur;  // la pente
  droite.a_mm = (sommeY - droite.b * sommeX) / nombre;         // la hauteur en x = 0
  return isfinite(droite.a_mm) && isfinite(droite.b);
}

// À quelle distance de la face se trouve ce point ?
//   résultat positif : le point est DERRIÈRE la face (côté de la boîte, mur)
//   résultat négatif : le point est DEVANT la face
// La division par la racine donne la distance mesurée bien perpendiculairement
// à la face, comme avec une équerre, même si la boîte est de travers.
float ecartALaFace(const Observation &vue, uint8_t cote, uint8_t colonne, const Droite &face) {
  const Point point = pointVu(*vue.pose[cote], colonne, vue.ligne[cote].distance_mm[colonne]);
  return (point.y_mm - face.a_mm - face.b * point.x_mm) / sqrtf(1.0f + face.b * face.b);
}

/* ------------------- Étape 4 : où sont les bords exacts ? ------------------- */

// On sait entre quelles colonnes la boîte s'arrête. On imagine alors un rayon
// qui part du capteur et passe pile entre ces deux colonnes. Là où ce rayon
// touche la face, c'est le bord de la boîte.
//
// "limite" est le numéro de la séparation : 0 est tout à gauche de la colonne
// 0, 1 est entre les colonnes 0 et 1, ... et 8 est tout à droite de la 7.
//
// Précision : on ne sait pas où est le bord À L'INTÉRIEUR d'une case. À 15 cm,
// une case fait presque 2 cm de large. C'est ce qui limite le plus le centrage.
[[nodiscard]] bool bordSurLaFace(const PoseCapteur &pose, uint8_t limite, const Droite &face,
                                 Mm &bord) {
  // L'angle du rayon : 4 est le milieu du capteur, et chaque séparation est à
  // 5,6° de la suivante. On ajoute l'angle auquel le capteur est vissé.
  const float angle = ((static_cast<float>(limite) - 4.0f) * ANGLE_COLONNE_DEG + pose.angle.v) *
                      RADIANS_PAR_DEGRE;

  // Si le rayon est presque parallèle à la face, il la toucherait très loin,
  // ou jamais. On refuse avant de diviser par un nombre proche de zéro.
  const float diviseur = cosf(angle) - face.b * sinf(angle);
  if (!(diviseur > 0.1f)) {
    return false;
  }
  // Longueur du rayon entre le capteur et la face, puis position du bord.
  const float longueur = (face.a_mm + face.b * pose.x.v + pose.recul.v) / diviseur;
  bord = Mm{pose.x.v + longueur * sinf(angle)};
  return isfinite(bord.v);
}

}  // namespace

/* -------------- Les fonctions utilisables par les autres fichiers ----------- */

// Transforme "la colonne 5 voit quelque chose à 150 mm" en un point sur la table.
Point pointVu(const PoseCapteur &pose, uint8_t colonne, float distance_mm) {
  // Première partie : le point vu DEPUIS LE CAPTEUR.
  //
  // Piège : le VL53L8 donne la distance tout droit devant lui, même pour les
  // colonnes sur le côté. Face à un mur plat, toutes ses cases affichent donc
  // la même valeur. Il reste à trouver de combien le point est sur le côté :
  // c'est distance * tan(angle de la colonne).
  // Les colonnes vont de 0 à 7, donc le milieu est à 3,5.
  const float angleCase =
      (static_cast<float>(colonne) - 3.5f) * ANGLE_COLONNE_DEG * RADIANS_PAR_DEGRE;
  const float cote = distance_mm * tanf(angleCase);

  // Seconde partie : le même point vu DEPUIS LE BANC. Le capteur est tourné et
  // vissé à un certain endroit : on fait donc tourner le point du même angle,
  // puis on le décale. (C'est la formule d'une rotation, avec sin et cos.)
  const float angle = pose.angle.v * RADIANS_PAR_DEGRE;
  return Point{pose.x.v + cote * cosf(angle) + distance_mm * sinf(angle),
               -pose.recul.v + distance_mm * cosf(angle) - cote * sinf(angle)};
}

Etat calculer(const Montage &montage, const Mesure &mesure, Resultat &resultat) {
  /* --- Étapes 1 et 2 : pour chaque capteur, trouver ce qui est la boîte --- */
  Observation vue = {{&montage.gauche, &montage.droite}, {}, {}};
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    vue.ligne[cote] = ligneDuMilieu(mesure.capteur[cote]);
    vue.groupe[cote] = chercherBoite(*vue.pose[cote], vue.ligne[cote]);
  }
  // Deux raccourcis pour la suite. Le & veut dire que ce ne sont pas des
  // copies : modifier groupeGauche modifie bien vue.groupe[0].
  Groupe &groupeGauche = vue.groupe[0];
  Groupe &groupeDroite = vue.groupe[1];

  // Les cas simples : si un capteur ne voit rien, inutile d'aller plus loin.
  if (!groupeGauche.existe && !groupeDroite.existe) {
    return Etat::RienVu;
  }
  if (!groupeDroite.existe) {
    return Etat::BoutGauche;
  }
  if (!groupeGauche.existe) {
    return Etat::BoutDroite;
  }

  // Les deux voient quelque chose. Mais est-ce le même objet ? Il arrive que
  // l'un voie la boîte et l'autre le mur derrière. On prépare la réponse à
  // donner dans ce cas : la boîte est du côté de ce qui est le plus proche.
  const float yGauche =
      pointVu(*vue.pose[0], groupeGauche.debut, vue.ligne[0].distance_mm[groupeGauche.debut]).y_mm;
  const float yDroite =
      pointVu(*vue.pose[1], groupeDroite.fin, vue.ligne[1].distance_mm[groupeDroite.fin]).y_mm;
  const Etat unSeulVoitLaBoite = yGauche < yDroite ? Etat::BoutGauche : Etat::BoutDroite;

  /* --- Étape 3 : tracer la face, en enlevant les points qui gênent --- */

  // Quand la boîte est de travers, un capteur peut voir aussi son CÔTÉ. Ces
  // points-là ne sont pas sur la face avant, et ils tordraient la droite.
  // Alors on trace, on regarde le point le plus à l'extérieur de chaque côté,
  // et s'il est trop loin derrière la droite, on l'enlève et on recommence.
  // La boucle finit toujours : chaque tour enlève un point, ou s'arrête.
  Droite face = {0.0f, 0.0f};
  while (true) {
    // Reste-t-il assez de colonnes ? Avec une seule, on ne peut rien affirmer :
    // c'est comme si ce capteur ne voyait pas la boîte.
    const bool gaucheTropPeu = taille(groupeGauche) < COLONNES_MIN;
    const bool droiteTropPeu = taille(groupeDroite) < COLONNES_MIN;
    if (gaucheTropPeu && droiteTropPeu) {
      return Etat::Incoherent;
    }
    if (gaucheTropPeu) {
      return Etat::BoutDroite;
    }
    if (droiteTropPeu) {
      return Etat::BoutGauche;
    }

    if (!tracerDroite(vue, face)) {
      return Etat::Incoherent;
    }

    // Les points gênants sont toujours à l'extérieur : à gauche pour le
    // capteur gauche, à droite pour le capteur droit.
    const float ecartGauche = ecartALaFace(vue, 0, groupeGauche.debut, face);
    const float ecartDroite = ecartALaFace(vue, 1, groupeDroite.fin, face);
    if (ecartGauche <= ECART_FACE_MAX_MM && ecartDroite <= ECART_FACE_MAX_MM) {
      break;  // plus rien ne dépasse : la droite est bonne
    }
    // On enlève seulement le pire des deux, puis on retrace.
    if (ecartGauche > ecartDroite) {
      groupeGauche.debut++;
    } else {
      groupeDroite.fin--;
    }
  }

  // Vérification : TOUS les points restants doivent être sur la droite. Sinon,
  // les deux capteurs ne regardent pas la même face.
  for (uint8_t cote = 0; cote < NB_CAPTEURS; cote++) {
    for (uint8_t colonne = vue.groupe[cote].debut; colonne <= vue.groupe[cote].fin; colonne++) {
      if (fabsf(ecartALaFace(vue, cote, colonne, face)) > ECART_FACE_MAX_MM) {
        return unSeulVoitLaBoite;
      }
    }
  }
  // Une droite très penchée relie sûrement la boîte (près) au mur (loin).
  const float pente = atanf(face.b);
  if (fabsf(pente) > ANGLE_MAX_DEG * RADIANS_PAR_DEGRE) {
    return unSeulVoitLaBoite;
  }

  /* --- On a la face : on en déduit l'angle et la distance --- */

  // On remplit d'abord un brouillon. "resultat" ne sera écrit qu'à la fin, si
  // tout s'est bien passé : comme ça, personne ne lit un calcul à moitié fait.
  Resultat brouillon = {};
  brouillon.face = face;
  brouillon.groupe[0] = groupeGauche;
  brouillon.groupe[1] = groupeDroite;

  // Pourquoi le signe moins ? Si la pente est positive, la boîte est plus loin
  // à droite qu'à gauche : on est trop tourné vers la droite. Il faut donc
  // tourner à GAUCHE, et chez nous "à gauche" s'écrit avec un nombre négatif.
  brouillon.angle = Degres{-pente / RADIANS_PAR_DEGRE};
  brouillon.distance = Mm{face.a_mm * cosf(pente)};

  /* --- Étape 4 : les bords, puis le milieu de la boîte --- */

  // On voit un bord seulement s'il reste des colonnes APRÈS la boîte. Si le
  // groupe va jusqu'au bout du capteur, la boîte continue hors de sa vue.
  brouillon.bordVu[0] = groupeGauche.debut > 0 &&
                        bordSurLaFace(montage.gauche, groupeGauche.debut, face, brouillon.bord[0]);
  brouillon.bordVu[1] = groupeDroite.fin < NB_COLONNES - 1 &&
                        bordSurLaFace(montage.droite, static_cast<uint8_t>(groupeDroite.fin + 1),
                                      face, brouillon.bord[1]);

  // On mesure la position des bords LE LONG de la face, et pas le long du banc.
  // Pourquoi ? Parce que le robot va d'abord tourner pour être bien en face :
  // on calcule tout de suite le décalage qu'il restera après cette rotation.
  const auto leLongDeLaFace = [&face, pente](Mm x) {
    return x.v * cosf(pente) + (face.a_mm + face.b * x.v) * sinf(pente);
  };
  const float demiLargeur = LARGEUR_BOITE.v / 2.0f;

  if (brouillon.bordVu[0] && brouillon.bordVu[1]) {
    // Le cas idéal : on voit les deux bords. Le centre est pile au milieu, et
    // on n'a même pas besoin de connaître la largeur de la boîte.
    const float bordGauche = leLongDeLaFace(brouillon.bord[0]);
    const float bordDroit = leLongDeLaFace(brouillon.bord[1]);
    // La largeur sert quand même à vérifier que c'est bien une boîte.
    if (fabsf((bordDroit - bordGauche) - LARGEUR_BOITE.v) > ECART_LARGEUR_MAX_MM) {
      return Etat::BoiteAnormale;
    }
    brouillon.nbBords = 2;
    brouillon.decalage = Mm{(bordGauche + bordDroit) / 2.0f};
  } else if (brouillon.bordVu[0]) {
    // Seulement le bord gauche : le centre est une demi-boîte plus à droite.
    // Un peu moins précis, car la largeur réelle varie de 5 mm.
    brouillon.nbBords = 1;
    brouillon.decalage = Mm{leLongDeLaFace(brouillon.bord[0]) + demiLargeur};
  } else if (brouillon.bordVu[1]) {
    // Seulement le bord droit : le centre est une demi-boîte plus à gauche.
    brouillon.nbBords = 1;
    brouillon.decalage = Mm{leLongDeLaFace(brouillon.bord[1]) - demiLargeur};
  }
  // Aucun bord : nbBords reste à 0, et le décalage est inconnu.

  // Dernière sécurité avant de donner le résultat au reste du programme.
  if (!isfinite(brouillon.angle.v) || !isfinite(brouillon.distance.v) ||
      !isfinite(brouillon.decalage.v)) {
    return Etat::Incoherent;
  }
  resultat = brouillon;
  return Etat::Ok;
}

// Le nom d'un état en texte, pour l'afficher dans la page de debug.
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
