# 📦 AlignementBoite

**Aider un robot à se placer pile en face d'une boîte en carton, avec deux capteurs de distance.**

Projet du club de robotique **CROF** (lycée Marie-Madeleine Fourcade, Gardanne) pour la Coupe de France de Robotique 2027.

![Le banc vu de dessus : deux capteurs tournés vers l'extérieur, face à la boîte](docs/banc.svg)

> [!WARNING]
> **Version 9.0.0, en préversion.** L'alignement a réussi sur le banc avec les vrais capteurs (version 8.3.2). Le choix de l'actionneur et la liaison avec le vrai robot n'ont été essayés qu'en simulation.

## 💡 L'idée

Pour attraper une boîte, le robot doit être bien en face, centré et à la bonne distance. Deux capteurs VL53L8 regardent la boîte. Chacun mesure **64 distances d'un coup**, dans une grille de 8 × 8.

Le programme en déduit où est la boîte, puis donne **un seul mouvement à la fois** :

```mermaid
flowchart LR
    A["📏 Mesurer<br/>10 images, 1 seconde"] --> B["🧹 Trier<br/>jeter les valeurs folles"]
    B --> C["📐 Calculer<br/>angle, décalage, distance"]
    C --> D{"Bien placé ?"}
    D -- non --> E["🤖 Un mouvement"]
    E -- FAIT --> A
    D -- oui --> F["✅ EN PLACE"]
```

Droite et gauche sont toujours données **face à la boîte**. C'est le robot qui traduit pour ses roues.

## 🚀 Démarrer

**1. Installer** dans l'IDE Arduino :

- les cartes **Raspberry Pi Pico/RP2040/RP2350** d'Earle Philhower, en ajoutant cette adresse dans les préférences (« URL de gestionnaire de cartes supplémentaires ») :
  `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
- la bibliothèque **STM32duino VL53L8CX**, avec le gestionnaire de bibliothèques.

**2. Ouvrir** `AlignementBoite/AlignementBoite.ino`, choisir la carte **Waveshare RP2040 Zero**, puis téléverser.

*Avec VS Code :* l'extension **Arduino Maker Workshop** fait la même chose. Le fichier `sketch.yaml` lui donne la bonne carte et les bonnes versions. Pense à choisir le port de ta carte, `COM3` est celui du PC de Valentin.

**3. Regarder** : ouvrir `AlignementBoite/page/page_debug.html` avec **Chrome ou Edge** sur un ordinateur, cliquer sur « Connecter la carte », et poser une boîte devant le banc.

> [!TIP]
> Tant que la page est connectée, c'est **elle** qui joue le rôle du robot. Elle affiche le mouvement à faire, tu déplaces le banc à la main, puis tu cliques sur « Mouvement fait ». La case « Trames » montre les vrais mots échangés, les mêmes qu'avec le robot.

## 🔌 Câblage

| Broche RP2040-Zero | Va vers |
|:---:|---|
| 0 (Tx) | Rx de la Pico du robot |
| 1 (Rx) | Tx de la Pico du robot |
| 4 (SDA), 5 (SCL) | multiplexeur TCA9548A, adresse `0x70` |
| GND | masse de la Pico : **obligatoire** |

Tous les capteurs ont la même adresse (`0x29`). Le multiplexeur sert d'aiguillage :

| Capteur | Voie du multiplexeur | Broche LPn |
|---|:---:|:---:|
| `capteurG_gauche` | 3 | 11 |
| `capteurG_droite` | 4 | 12 |
| `capteurD_gauche` | 5 | 10 |
| `capteurD_droite` | 6 | 9 |

`G` et `D` désignent l'actionneur gauche ou droit du robot. Le programme n'en lit qu'un à la fois : c'est le robot qui choisit. On peut n'en brancher qu'un, l'autre est simplement signalé absent.

## 💬 Parler avec le robot

Des mots simples, un par ligne, à **115200 bauds**.

```mermaid
sequenceDiagram
    participant R as 🤖 Robot (Pico)
    participant C as 📏 Carte capteurs
    R->>C: CHERCHER DROITE
    C->>R: RECHERCHE DROITE
    C->>R: TOURNER_DROITE 8.0
    R->>C: FAIT
    C->>R: AVANCER 80.8
    R->>C: FAIT
    C->>R: EN_PLACE
```

| Le robot dit | Pour |
|---|---|
| `CHERCHER GAUCHE` | lancer la recherche avec l'actionneur gauche |
| `CHERCHER DROITE` | lancer la recherche avec l'actionneur droit |
| `FAIT` | dire que le mouvement est terminé |
| `STOP` | tout arrêter |

| La carte répond | Ce que ça veut dire |
|---|---|
| `PRET` | je suis disponible, j'attends `CHERCHER` |
| `RECHERCHE GAUCHE` ou `RECHERCHE DROITE` | bien reçu, je mesure avec cet actionneur |
| `DROITE` `GAUCHE` `AVANCER` `RECULER` + nombre | déplacement en **millimètres** |
| `TOURNER_DROITE` `TOURNER_GAUCHE` + nombre | rotation en **degrés** |
| `EN_PLACE` | tu peux prendre la boîte |
| `ABANDON` + raison | je n'y arrive pas, laisse cette boîte |
| `STOPPE` | bien reçu `STOP` |
| `ERREUR` + raison | je n'ai pas compris, ou ce n'était pas le moment |

> [!NOTE]
> **Il y a deux gauches !** Dans `CHERCHER GAUCHE`, c'est l'actionneur gauche du robot. Dans `GAUCHE 32.0`, c'est un mouvement, donné face à la boîte.

Si `FAIT` n'arrive pas, si aucune boîte n'est visible ou si un capteur tombe en panne, la carte répond `ABANDON` au bout de 10 secondes. Le robot n'attend jamais pour rien.

## ⚙️ Les réglages utiles

Ils sont tous dans `src/reglages/config.h`.

| Réglage | Valeur | À quoi il sert |
|---|:---:|---|
| `MONTAGE_ACTIF` | `BANC_235_10` | **à changer quand on déplace les capteurs** : écartement et angle |
| `REFERENCE_GAUCHE`, `REFERENCE_DROITE` | 0° et 0 mm, -1° et -5 mm | la petite correction de chaque actionneur |
| `DISTANCE_PRISE` | 100 mm | distance finale entre le banc et la boîte |
| `TOLERANCE_ANGLE` | 2° | en dessous, on ne corrige plus |
| `TOLERANCE_DECALAGE` | 10 mm | pareil, pour le centrage |
| `RANGEES_UTILISEES` | 2 | 2, 3 ou 4 rangées de la grille |

> [!NOTE]
> L'IDE Arduino n'affiche pas les fichiers du dossier `src` en onglets. Ouvre `config.h` avec un autre éditeur (VS Code, Notepad++), enregistre, puis téléverse.

## 🗂️ Où trouver quoi

```
AlignementBoite/
├── AlignementBoite.ino     le démarrage, et un petit lexique du C++
├── sketch.yaml             la carte et les versions, pour VS Code
├── src/
│   ├── reglages/           les réglages, les unités
│   ├── pilotage/           le chef d'orchestre et les mouvements
│   ├── capteurs/           lire les deux VL53L8
│   ├── calculs/            trier, calculer, décider
│   └── liaisons/           parler avec le robot et avec la page
└── page/                   la page de debug
```

**Tu découvres le code ?** Commence par `AlignementBoite.ino`, puis `src/pilotage/pilote.cpp`. Le code est commenté pour être lu.

## 🧪 Faire un essai

1. Pose la boîte devant le banc, puis clique sur **Démarrer le test**.
2. Fais le mouvement affiché, clique sur **Mouvement fait**, et recommence.
3. Quand la page dit « En place », clique sur **Finir l'essai**.

Un seul fichier `.json` est enregistré, avec toute l'approche : les mesures et les mouvements. Il permettra d'améliorer le programme.

> [!NOTE]
> **La référence** corrige les petits défauts de montage, comme la tare d'une balance. Chaque actionneur a la sienne dans `config.h`. Pour un nouvel actionneur, un autre montage, ou si tu démontes un capteur : place le banc parfaitement en face de la boîte, à la règle, clique sur « Enregistrer la référence », puis recopie les deux nombres dans `config.h`.

## 📋 Où en est-on ?

- [x] Calcul de l'angle, du décalage et de la distance
- [x] Tri des mesures aberrantes
- [x] Page de debug et enregistrement des essais
- [x] Dialogue avec le robot, testé avec un faux robot sur PC
- [x] Deux approches réussies sur le banc, avec les vrais capteurs
- [ ] Plus d'essais : mur derrière la boîte, boîte vue en partie, autres montages
- [ ] Essai de la liaison avec la vraie Pico
- [ ] Programme côté Pico
- [x] Choix de l'actionneur par le robot, testé avec 4 faux capteurs sur PC
- [ ] Essai avec les 4 vrais capteurs branchés
- [ ] Capteur du Graal

<details>
<summary><b>Mesures et valeurs provisoires</b></summary>

**Mesuré le 28/12/2026 sur le banc**

- La lentille est exactement au-dessus de la vis, à 51 mm du dessus du socle.
- Les trous 210 et 260 sont à 8 mm du bord avant, les trous 235 à 33 mm.

**Mesuré le 29/12/2026, montage 235 mm à 10°, sans bouger pendant 5 secondes**

- La mesure varie d'environ 0,2° en angle, 0,5 mm en décalage et 0,5 mm en distance.
- Distance trouvée : 102 mm, pour 102 mm mesurés à la règle.
- Départ de travers de 17° : en place après 4 mouvements.
- Départ très difficile (un seul bout de boîte visible, trop près, de travers), banc déplacé à l'œil : en place après 13 mouvements, à 0,3° et 1 mm.

**En simulation (version 8.0.1)**

- 3 000 approches entre 10 et 20 cm : toutes réussies. C'est un calcul sur PC, pas une preuve que le vrai robot fera pareil.

**À régler avec les vrais essais**

- `INCERTITUDE_MAX_MM` (20 mm) : au-delà, une mesure est jetée.
- `DELAI_MOUVEMENT_MS` et `DELAI_MESURE_MS` (10 s) : l'attente avant `ABANDON`.
- `colonne0AGauche` : le sens de l'image de chaque capteur.

</details>

## 🔭 Pistes d'amélioration

**1. Profiter du robot holonome pour aller plus vite**

Un robot holonome peut avancer, se décaler et tourner **en même temps**. Pour l'instant, on lui donne un seul mouvement à la fois, comme à un robot différentiel (deux roues motrices, comme un char) :

```
Aujourd'hui :  tourner -> mesurer -> se décaler -> mesurer -> avancer -> mesurer
Idée 1 :       tourner -> mesurer -> se décaler et avancer en diagonale -> mesurer
Idée 2 :       tout en un seul mouvement -> mesurer
```

Chaque étape en moins fait gagner un arrêt et une mesure d'une seconde. La dernière mesure reste obligatoire : c'est elle qui dit si le robot est vraiment en place.

Attention pour l'idée 2 : quand le robot tourne, « à droite » et « devant » changent aussi de direction. Il faut en tenir compte dans le calcul.

**2. Refaire la référence sur le vrai robot**

Le robot est encore en construction. Une fois les capteurs montés dessus, chaque actionneur aura sa propre référence, à mesurer et à noter dans `config.h`.

**Déjà essayé, et abandonné : mesurer moins longtemps**

Avec 5 images par mesure au lieu de 10, on gagne une demi-seconde. Mais sur nos vrais essais, le décalage pouvait changer de 7 mm d'une mesure à l'autre. On garde donc 10 images.

## 🛠️ Ça ne marche pas ?

| Problème | À regarder |
|---|---|
| « Impossible d'ouvrir la carte » | ferme le moniteur série d'Arduino : un seul programme peut utiliser le câble USB |
| La page ne propose pas de se connecter | utilise Chrome ou Edge, sur un ordinateur |
| « le multiplexeur ne répond pas » | les fils SDA et SCL, l'alimentation du TCA9548A |
| « capteur… ne répond pas » | le câble de ce capteur, et sa voie dans `config.h` |
| La main passée à gauche s'affiche à droite | change `colonne0AGauche` pour ce capteur |
| Un seul actionneur branché : l'autre « ne répond pas » | normal, c'est dit une fois et ça ne gêne pas |
| `ERREUR il faut dire GAUCHE ou DROITE` | envoyer `CHERCHER GAUCHE` ou `CHERCHER DROITE`, pas `CHERCHER` tout seul |
| Le robot ne reçoit rien | Tx et Rx croisés ? GND relié ? page de debug fermée ? |
| `ABANDON page de debug connectée` | normal : ferme la page pour rendre la main au robot |
| Rien pendant plusieurs secondes au démarrage | normal : chaque capteur met 2 à 3 secondes à démarrer |

## 🌿 Branches et versions

- **`junior`** : ce programme. La carte ne fait que l'alignement et parle à une Pico par Rx/Tx.
- **`senior`** : à venir. La carte fera aussi autre chose et parlera à un Raspberry Pi 5 en I2C.

Chaque version a son étiquette (`v9.0.0`), et la liste des changements est en haut du fichier `.ino`. La ligne « Signature » à cet endroit ne se modifie pas à la main.

## 👥 Auteurs

Valentin B.
