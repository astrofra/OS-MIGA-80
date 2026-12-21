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
| 64–191 | Cube de 27 billes chromées sur le paysage | PIXEL sur PLANAR |
| 192–255 | Billes arc-en-ciel sur noir | PIXEL |
| 256–415 | Spirale de triangles pleins | PIXEL |
| 416–fin | Tunnel filaire et défilement du générique | PLANAR |

Le double playfield évite de redessiner le décor. À la ligne 64, les
étoiles, le ciel et les montagnes sont tracés une fois sur PF2. Le moteur
recopie ce fond dans l’autre tampon après sa première publication. Les
images suivantes effacent seulement PF1 avec `cls(0)`. L’indice zéro de
PF1 est transparent. PF2 reste intact jusqu’au passage sur fond noir.

Le programme utilise 509 des 512 nœuds de syntaxe et les 64 blocs de
contrôle disponibles. Le code 68020 occupe 3 772 des 4 096 octets, avec
une pile estimée à 1 188 octets. L’API Lua et les limites sont inchangées.

## Mesures sur A1200 PAL émulé

FS-UAE, Kickstart 3.0, 2 Mio de Chip RAM, sans Fast RAM. Ces mesures
guident le choix des prochains essais. La validation sur machine physique
reste à faire.

| Essai Lua avec le MOD | Images | Durée | Images/s |
| --- | ---: | ---: | ---: |
| 13 carrés, 52 segments par image, PIXEL | 47 | 12,23 s | 3,84 |
| Mêmes carrés, PLANAR | 101 | 12,10 s | 8,35 |
| Démo complète, avant passage du filaire en PLANAR (`c47877f`) | 208 | 60,82 s | 3,42 |
| Démo complète, version mixte | 247 | 60,75 s | 4,07 |

Le test des carrés change uniquement `layer()`. Il inclut l’effacement,
les calculs, le tracé, la conversion éventuelle et `flip()`. Le test
PLANAR compte 5 252 tracés au blitter et aucune conversion. Le test PIXEL
convertit 47 fois le tampon de 256 × 256 pixels, à environ 50 ms par image.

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

## Priorités bas niveau

1. **Billes.** Tester les blits masqués directement dans les quatre plans
   de PF1 en gardant le paysage sur PF2. Conserver les anciennes positions
   propres à chaque tampon. Effacer leurs emprises avant de tracer toutes
   les nouvelles billes du fond vers l’avant. Mesurer aussi le coût de
   préparation des commandes, du clipping et des changements de couleur.
2. **Lignes.** Remplir les segments horizontaux par blocs en mémoire
   chunky. Aujourd’hui le tracé repasse par la fonction de dessin d’un
   pixel pour chaque point, même après le clipping.
3. **Conversion.** Suivre les modifications de PF1 par tampon. Dans la
   version mixte, les 62 premières images évitent la conversion. Après la
   première écriture PIXEL, le drapeau `pixel_written` reste actif et les
   185 images suivantes déclenchent une conversion, y compris le générique
   filaire. Les deux tampons doivent recevoir le dernier effacement de PF1
   avant de pouvoir ignorer les conversions suivantes.

Les deux routines de copie restent dans le banc de mesure. Le prototype
sur disquette garde le dessin des billes en Lua pour permettre de comparer
les prochaines optimisations sur une base commune.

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
