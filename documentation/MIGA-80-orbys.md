# Orbys sur MIGA-80

Le [prototype Lua](../assets/demo/orbys.lua) adapte plusieurs effets
d’[Orbys de POD](https://www.pouet.net/prod.php?which=66974), présenté à la
Tokyo Demo Fest 2016. La [capture de référence](https://www.youtube.com/watch?v=QTvnYkmtleI)
a servi à étudier les mouvements. La disquette contient les effets
recalculés en Lua et le module existant `93_10_12_A_SYNTH_1.mod`.
Les illustrations, les cartes, le plasma et le montage complet de la
production originale restent hors du prototype.

## Lecture

Sur la disquette de référence, ouvrir `orbys.lua` et appuyer sur **F5**.
**Échap** arrête la lecture. Pour lancer la démo dès le démarrage,
`gmake orbys-adf` produit `build/distribution/miga80-orbys.adf`. Sa
Startup-Sequence passe `PLAY` à MIGA-80, qui revient à l’éditeur en fin
de lecture.

Le module donne les changements de scène avec `music_position()`.
Les rotations suivent `time()`, même quand une image prend plusieurs
rafraîchissements PAL.

| Lignes du module | Effet | Dessin |
| --- | --- | --- |
| 0–63 | Carrés tournants et titre | PLANAR |
| 64–191 | Cube de 64 billes chromées sur le paysage | OBJECTS sur PLANAR |
| 192–255 | Billes arc-en-ciel sur noir | OBJECTS |
| 256–415 | Spirale de triangles pleins | PIXEL |
| 416–fin | Tunnel filaire et défilement du générique | PLANAR |

Le double playfield évite de redessiner le décor. À la ligne 64, les
étoiles, le ciel et les montagnes sont tracés une fois sur PF2. Depuis
la 0.4.2, le moteur recopie ce fond dans l’autre tampon juste avant de
publier la deuxième image des billes. Le passage au noir à la ligne 192
demande une seconde copie. Les scènes filaires qui commencent par un
effacement de PLANAR n’en demandent aucune.

Le programme dessine une bille de 15 × 15 pixels dans un carré de 16 × 16
avec `sset()`. Il en recalcule les couleurs à la ligne 192. La boucle
projette ensuite les 64 points d’une grille 4 × 4 × 4. Chaque appel à
`spr(0,x,y,2,2)` utilise les quatre cellules en haut à gauche de la feuille.
Les deux angles restent positifs pour soumettre les billes du fond vers
l’avant. Les masques préservent les billes déjà tracées dans les coins
transparents. Voir [l’API des sprites](MIGA-80-drawing-primitives.md#sprite-sheet-and-object-list).

Le programme utilise 510 des 512 nœuds de syntaxe, 127 des 128 instructions
source et 62 des 64 blocs de contrôle. En 0.4.4, le code 68020 occupe 3 780 des
4 096 octets, avec une pile estimée à 1 184 octets. Les limites du
compilateur sont inchangées.

## Mesures sur A1200 PAL émulé

FS-UAE, Kickstart 3.0, 2 Mio de Chip RAM, sans Fast RAM. Ces mesures
guident le choix des prochains essais. La validation sur machine physique
reste à faire.

| Essai Lua avec le MOD | Images | Durée | Images/s |
| --- | ---: | ---: | ---: |
| 13 carrés, 52 segments par image, PIXEL | 47 | 12,23 s | 3,84 |
| Mêmes carrés, PLANAR | 101 | 12,10 s | 8,35 |
| Mêmes carrés, PLANAR 0.4.1, essai comparatif | 100 | 12,02 s | 8,32 |
| Mêmes carrés, PLANAR 0.4.2, essai comparatif | 110 | 12,03 s | 9,15 |
| Démo complète, avant passage du filaire en PLANAR (`c47877f`) | 208 | 60,82 s | 3,42 |
| Démo complète 0.3.0, 27 billes en PIXEL | 247 | 60,75 s | 4,07 |
| Démo complète 0.4.0, 64 billes en OBJECTS | 479 | 60,71 s | 7,89 |
| Séquence des 64 billes seule en 0.4.0 | 278 | 22,44 s | 12,35 |
| Démo complète 0.4.1, souris suspendue, premier essai | 479 | 60,81 s | 7,88 |
| Démo complète 0.4.1, disquette finale | 478 | 60,78 s | 7,86 |
| Séquence des 64 billes seule en 0.4.1 | 278 | 22,44 s | 12,35 |
| Démo complète 0.4.2, copie de PF2 à la demande | 493 | 60,72 s | 8,12 |
| Séquence des 64 billes seule en 0.4.2 | 277 | 22,38 s | 12,33 |
| Séquence des 64 billes seule en 0.4.3 | 279 | 22,52 s | 12,35 |
| Séquence des 64 billes seule en 0.4.4, premier essai | 279 | 22,54 s | 12,34 |
| Séquence des 64 billes seule en 0.4.4, second essai | 279 | 22,52 s | 12,35 |

Pour la séquence seule, le rapport mesure les intervalles entre le
premier et le dernier affichage, y compris le
passage à la palette arc-en-ciel. En 0.4.0, la séquence atteint 12,33 et
12,35 images/s. Les deux essais en 0.4.1 donnent 12,35 images/s.
L’essai en 0.4.2 compte 17 728 objets et aucune
conversion chunky pendant ces images. Les quatre voies Paula sont actives.
La préparation du premier sprite précède la première image chronométrée.

En 0.4.4, le compilateur prouve que le compteur des billes reste positif ou
nul. Chaque bille utilise quatre `LSR.L` pour les divisions par 4 et 16.
Les 256 divisions ainsi évitées par image ne changent pas la cadence
mesurée. Les deux essais comptent chacun 17 856 billes et aucune conversion
chunky pendant cette séquence.

Sur la minute complète en 0.4.2, `pf2_copies=2` et `pf2_discards=164`.
Chaque effacement qui remplace une copie économise 32 Kio de lecture et
32 Kio d’écriture. Cela représente 10,25 Mio de trafic évité sur cette
exécution. La cadence des billes reste dans la plage mesurée précédemment.

La moyenne sur la démo complète est presque doublée. Le changement de
technique et le passage de 27 à 64 billes ont été mesurés ensemble. La
gestion de PF1 évite aussi des conversions pendant le générique filaire.

Le test des carrés change uniquement `layer()`. Il inclut l’effacement,
les calculs, le tracé, la conversion éventuelle et `flip()`. Le test
PLANAR initial compte 5 252 tracés au blitter et aucune conversion.
Le test PIXEL initial convertit 47 fois le tampon de 256 × 256 pixels, à
environ 50 ms par image. Lors du comparatif, le même code Lua compilé
(`edc40e1f`) produit 5 200 tracés en 0.4.1 et 5 720 en 0.4.2. Les 110
images en 0.4.2 demandent zéro copie de PF2 et zéro conversion.

### AGA, DMA et interruptions en 0.4.1

Au premier affichage confirmé, la liste Copper active programme
`FMODE=$0003`, `DDFSTRT=$0038` et `DDFSTOP=$00B8`. L’AGA lit donc les
bitplanes par groupes de huit octets sur un bus de 32 bits en double CAS.
Le [registre FMODE](https://shanson.com/spencer/Amiga-AA-Chipset.pdf#page=24)
règle les lectures des bitplanes et des sprites matériels. Le blitter
travaille par mots de 16 bits.

Le moteur réserve le blitter avec `OwnBlitter()` et attend sa disponibilité
avec `WaitBlit()`. Il active `BLITHOG` pour donner au blitter la priorité
sur le CPU dans les créneaux libres du bus Chip. Il attend la fin du
dernier blit, restaure les bits modifiés et rend le blitter après chaque
lot de 16 commandes au plus. Les billes utilisent les quatre canaux du
blitter avec le minterme `$CA`. A fournit le masque, B le dessin, C le
contenu de PF1 et D le résultat. Un effacement demande seulement D.

Les deux exécutions de la démo complète donnent les mêmes masques sur
2 107 puis 2 104 entrées de lot. Les mesures indiquent les autorisations au moment du
relevé. Elles ne comptent ni les transferts ni les interruptions reçues.

| Registre | Masque | Interprétation |
| --- | --- | --- |
| `DMACONR`, bits présents à chaque relevé | `$07D0` | DMA maître, bitplanes, Copper, blitter, BLITHOG et autorisation disque |
| `DMACONR`, union des relevés | `$07DF` | Les quatre voies Paula ont aussi été activées. Le DMA des sprites matériels est resté désactivé aux points de mesure. |
| `INTENAR`, bits présents à chaque relevé | `$602C` | Autorisation générale, EXTER, VERTB, PORTS et SOFTINT |

Le programme reste sous AmigaOS. `Forbid()` suspend le changement de tâche
pendant le lot. La musique dépend du timer CIA-B, les échanges de tampons
des messages de graphics.library et Échap du clavier géré par le système.

Chaque programme compilé masque le pointeur et suspend les événements
souris de sa fenêtre. Au démarrage sur la disquette, MIGA-80 est seul à
l’écran et peut aussi couper le DMA des sprites matériels. Les billes
restent visibles puisqu’elles sont dessinées dans PF1. Après une fin
normale, un arrêt par Échap ou une erreur contrôlée, le moteur rétablit
la souris. Cette modification n’apporte pas de gain de cadence mesurable
sur la séquence des billes dans FS-UAE.

### Coût du dessin de 27 billes

Le [banc natif](../tests/benchmark/orbys/main.c) répète douze fois le
dessin de 27 billes bleues de 15 × 15 pixels en Chip RAM. Les positions
couvrent les 16 décalages horizontaux, les bords et les recouvrements.
La comparaison octet par octet inclut les pixels transparents sur fond
non uniforme. Le calcul des positions, Lua, la musique, l’effacement et la
publication de l’image sont exclus du chronométrage.

| Opération isolée | Temps moyen par lot |
| --- | ---: |
| 17 segments par bille avec le tracé CPU actuel, 459 appels | 191,54 ms |
| Écritures 68020 prégénérées dans le tampon chunky | 3,38 ms |
| Blits masqués sur quatre plans, 108 blits | 7,15 ms |
| Conversion Kalms de 256 × 256 pixels | 48,85 ms |
| Conversion Kalms d’une fenêtre de 128 × 128 pixels | 14,83 ms |

La routine 68020 écrit uniquement les pixels opaques. Le coût d’une
conversion complète porte son total à environ 52 ms. Le blitter écrit
directement dans les plans. Les 16 versions prédécalées de la bille et
de son masque occupent ensemble 4 800 octets. La fenêtre de 128 × 128
est un essai indépendant du convertisseur. Son contenu et l’intégrité
des octets autour de la fenêtre sont vérifiés.

## Ce que fait le moteur en 0.4.0

- **Billes.** Le blitter écrit dans les quatre plans de PF1. La première
  utilisation de chaque décalage horizontal génère les données et le masque
  dans un cache partagé. Les 16 variantes de la tuile 16 × 16 occupent
  4 960 octets. Le banc natif ci-dessus conserve sa version de 15 lignes.
- **Effacement.** Chaque tampon conserve le rectangle englobant de ses
  anciens objets, arrondi aux mots de 16 pixels. Quand PIXEL est vide, le
  blitter efface ce seul rectangle avant le nouveau lot. Quand PIXEL sert
  de fond aux objets, le moteur reconvertit les pixels pour les restaurer.
- **Conversion.** Chaque tampon suit séparément les écritures PIXEL.
  Après un effacement à zéro, les deux tampons reçoivent le changement au
  fil des échanges. La démo passe de 185 à 51 conversions complètes, toutes
  pendant le tunnel plein.

Les prochains gains possibles concernent le coût de la projection des 64
points en Lua, les segments horizontaux en chunky et la restauration
partielle de PIXEL lorsque des objets le recouvrent. Le point de comparaison
initial reste disponible dans la [disquette 0.3.0](../release/miga80-0.3.0.adf).

## Reproduire les mesures

Exécuter les cibles FS-UAE l’une après l’autre. Les essais sur disquette
utilisent une copie de travail. Le banc de blits utilise le profil disque
dur du projet.

```sh
gmake orbys-test
gmake orbys-fs-uae
gmake orbys-lines-fs-uae
gmake orbys-blit-fs-uae
```

Les rapports se trouvent dans `build/reports/` sous les noms
`orbys-host.txt`, `orbys-fs-uae.txt`, `lines-pixel-fs-uae.txt`,
`lines-planar-fs-uae.txt` et `orbys-blit.txt`. Le temps moyen en
millisecondes vaut `1000 × ticks / (eclock_hz × repeats)` pour le banc
de blits. Les tests Lua comparent aussi la taille et la somme de contrôle
du code natif produit sur l’hôte et sur l’Amiga.
