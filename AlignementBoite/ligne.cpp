/*
 * ligne.cpp : RECONSTITUER UN MOT, en détail.
 */
#include "ligne.hpp"

namespace ligne {

bool ajouter(Ligne &ligne, uint8_t lettre) {
  // Windows termine ses lignes par deux signes : \r puis \n. On ignore le \r.
  if (lettre == '\r') {
    return false;
  }
  if (lettre != '\n') {
    // On garde toujours une place libre pour le zéro de fin.
    if (ligne.longueur < TAILLE - 1) {
      ligne.texte[ligne.longueur] = static_cast<char>(lettre);
      ligne.longueur++;
    } else {
      ligne.tropLongue = true;
    }
    return false;
  }
  // Le mot est fini. En C, un texte se termine toujours par un zéro.
  if (ligne.tropLongue) {
    ligne.texte[0] = '?';
    ligne.longueur = 1;
  }
  ligne.texte[ligne.longueur] = '\0';
  // On est prêt pour le mot suivant. "texte" n'est pas effacé : celui qui a
  // appelé cette fonction doit encore le lire.
  ligne.longueur = 0;
  ligne.tropLongue = false;
  return true;
}

}  // namespace ligne
