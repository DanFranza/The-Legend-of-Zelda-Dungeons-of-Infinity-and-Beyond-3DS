# V52 — mémoire Old 3DS et relief stéréoscopique

Le signalement concerne un CIA installé avec FBI, qui plante dans la première
ou la deuxième salle du château. Les registres transmis par l'utilisateur
identifient un **débordement de pile** : Data Abort, PC `001335D0`, LR `FFFFFFFF`,
FAR `07FFE284`.

Le fichier ELF de v51 conservé permet de résoudre le PC vers `trace_outline`.
L'instruction fautive est `str sl, [sp, #4]`, immédiatement après une
réservation locale d'environ 12,5 Kio. L'adresse FAR est sous la région du tas
qui héberge la pile de l'application. La chaîne d'entrée dans une salle peut
additionner le cadre de `start_scroll` (16 240 octets), celui de `build_cell`
(7 872 octets), celui de `trace_outline` (12 808 octets) et leurs appelants :
plus que les 32 Kio réellement utilisés par v51.

L'en-tête du CIA contient effectivement `StackSize=0x40000` (256 Kio). Cela ne
suffit pas : le `initSystem` de libctru présent dans cet ELF charge ensuite
le pointeur SP depuis `fake_heap_start + __stacksize__`. La valeur liée de
`__stacksize__` était `0x8000` (32 Kio), en CIA comme en 3DSX. La v52 impose
`0x10000` (64 Kio) et retire les gros tableaux de la pile. L'analyse initiale
qui distinguait une pile CIA de 256 Kio d'une pile 3DSX de 32 Kio était donc
incomplète ; elle est corrigée ici à partir du programme réellement compilé.

Le défaut identifié est corrigé dans le code. L'absence de nouveau plantage
sur la console physique reste à confirmer après installation du CIA v52.

## Mémoire

- Deux recherches de chemin synchrones utilisent maintenant des espaces de
  travail statiques bornés, remis à zéro entre recherches. Elles ne s'appellent
  pas récursivement. Avec le compilateur ARM et les mêmes options, la pile de
  `trace_outline` passe de 12 808 à 328 octets et celle de `start_scroll`
  (qui intégrait `guide_to_door`) de 16 240 à 1 640 octets.
- Le CIA et le 3DSX utilisent explicitement 64 Kio de pile applicative, contre
  32 Kio auparavant. Le CIA conserve aussi sa pile de démarrage de 256 Kio
  dans son en-tête, avant la bascule opérée par libctru.
- Le cache de caméra conserve huit cellules, sans neuvième copie identique
  de la cellule courante : 89 380 octets retirés. Il continue à couvrir les
  deux grandes salles d'une transition.
- Le fichier de modèles de salles est analysé dans son allocation d'origine,
  sans deuxième copie complète temporaire d'environ 1,6 Mio. L'API chargeant
  depuis un tampon externe conserve une copie possédée par le chargeur.
- Le tampon de commandes GPU passe de 1 Mio à 512 Kio ; la réserve de dessin
  de 16 384 à 12 288 objets. Les quads de décor et d'éclairage hors champ sont
  rejetés avant leur envoi. Les deux yeux partagent cette réserve.
- Une introduction musicale terminée est libérée après le retour du tampon
  par NDSP, même si la même musique continue. Aucune introduction encore
  en lecture n'est libérée par cette nouvelle règle.
- Les initialisations graphiques, les cibles d'écran, la police, les données
  indispensables et les cinq atlas sont vérifiés. Un échec arrête proprement
  le démarrage avec un message, au lieu de poursuivre avec une ressource nulle.
- La compilation produit les rapports de pile `.su` et refuse les fonctions
  dépassant 8 Kio de pile. Un changement du Makefile recompile les sources
  pour appliquer ce contrôle.

## Mode 3D

Le curseur 3D de la console règle l'intensité ; à zéro, un seul œil est dessiné.
Le mode fonctionne avec le cadrage Native et le 16/9 sans étirement. Sur une
2DS le curseur reste à zéro. Les menus, dialogues et l'écran tactile restent
sur un plan fixe.

Le relief est une composition stéréoscopique des sprites 2D : les deux sols,
les ponts, murs, coffres et acteurs ont des profondeurs distinctes. La profondeur
de Link évolue continûment pendant un escalier dans les quatre directions.
Ce mode ne transforme pas les sprites en modèles 3D volumétriques.

Le deuxième œil utilise un tampon d'écran créé à la demande. Les textures,
la génération de salle et la simulation ne sont exécutées qu'une fois par
image de jeu ; le temps des animations n'avance pas deux fois. Une réserve
minimale est vérifiée avant la création du deuxième écran. Si elle manque,
l'affichage reste en 2D pour cette session.

## Vérification

Un journal local `sdmc:/3ds/doi3ds/memory-v52.log` relève la graine, la cellule
et les réserves mémoire. Il est réinitialisé au lancement et cesse d’écrire
à 256 Kio. Les indications `heap_free` concernent seulement l’arène déjà
obtenue par malloc, pas toute la mémoire disponible de la console.

Les scénarios automatiques sont conditionnels et absents du comportement de la
compilation de jeu : `DOI_AUTOPLAY`, `DOI_MEMORY_PROBE`, `DOI_DRAW_PROBE`,
`DOI_STEREO_PROBE`. Ils utilisent leur propre dossier de sauvegarde.

Les **54 tests de la suite** passent, ainsi que deux vérifications supplémentaires
des métadonnées 3D de l’icône. Les calculs de relief vérifient la symétrie des
yeux, le curseur à zéro, le plan fixe des interfaces, l’échelle 16/9 et les
escaliers dans les quatre directions, en montée et en descente.

Le contrôle mémoire initial a parcouru 5 003 aperçus de cellules avec
AddressSanitizer et UndefinedBehaviorSanitizer sans erreur. Les tests de
navigation ont parcouru 73 124 cellules, 6 216 escaliers et 6 063 passages de
portes sans échec, avec 477 positions de départ invalides comptées séparément.

Le test du programme contenu dans le CIA utilise le même en-tête mémoire
64 Mio que le jeu distribué ; un 3DSX seul reçoit une organisation mémoire
différente dans l'émulateur et ne constitue pas un substitut à ce contrôle.
Le firmware DSP est absent de cette installation d’Azahar : ces mesures de
rendu n’incluent donc pas les allocations audio actives d’une console équipée
du DSP. Elles comparent les réserves graphiques à configuration audio identique.
La consommation relevée dans l’émulateur ne prouve pas l’absence de problème
sur une Old 3DS physique. Le confort du relief, la cadence et le plantage
signalé restent à vérifier sur cette machine.

## Mesures du parcours de rendu dans Azahar

Le scénario parcourt successivement des cellules des niveaux 1, 3, 5, 10 et 12,
en alternant Native et 16/9 et en imposant le curseur 3D au maximum. Il neutralise
les ennemis et téléporte Link entre les cellules : c'est un contrôle du rendu
et des allocations, pas une preuve de jouabilité de ces déplacements. Les
passages de portes et d'escaliers sont vérifiés séparément par les tests de jeu.

Avec les réserves graphiques de v51 et la pile déjà corrigée, la mémoire linéaire
libre mesurée est de **21 259 264 octets**. Avec les nouvelles réserves et les
deux yeux actifs, elle est de **22 356 992 octets**, soit **1 097 728 octets**
de réserve supplémentaire. La cible du deuxième œil consomme **576 000 octets**
de VRAM ; les atlas restent partagés. Les 40 fichiers de textures sont identiques
à ceux de v51. La mémoire allouée par malloc reste stable entre cellules.

Le relevé initial de ce scénario atteint 5 145 quads par image, sur une réserve
de 12 288, sans rejet de dessin. Les commandes atteignent 32,6 % de la réserve
réduite. Ces chiffres ne sont pas un maximum certifié de tous les combats.
La cadence et les deux vues doivent encore être examinées sur une vraie 3DS.

L'éclairage stéréoscopique est appliqué après l'assemblage de toutes les cellules,
puis l'objet révélé par un coffre est redessiné au premier plan. Ce passage
évite qu'une portion suivante repeigne une bande non éclairée sur la précédente.
Les limites extérieures de la salle bornent les pixels décalés par le relief.

L'icône déclare aussi `SMDH_USE_3D_EFFECT` (bit 2), absent des valeurs par défaut
[de smdhtool](https://github.com/devkitPro/3dstools/blob/master/src/smdhtool.cpp).
Le réglage est intégré au Makefile et appliqué au CIA comme à l'icône du 3DSX.
