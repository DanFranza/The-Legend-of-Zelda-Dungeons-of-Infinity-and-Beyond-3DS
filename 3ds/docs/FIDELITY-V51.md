# V51 — 16/9 sans déformation et caméra continue

## Changement visible

Le mode **Display: 16:9** utilise la même échelle sur les deux axes. La vue
montre environ **398 × 224 pixels du monde** dans une zone physique de
**400 × 225 pixels** sur l'écran supérieur. Les grandes salles révèlent ainsi
plus de terrain, au lieu d'élargir Link, les ennemis et les décors. Une salle
plus étroite que la vue reste centrée, avec des marges latérales. La 3DS possède
un écran 400 × 240 : les petites bandes horizontales sont conservées.
L'écran tactile garde sa propre échelle.

## Comparaison avec GameMaker

Les règles sont établies à partir des événements Create et End Step de
`oCamera`, en particulier `Cam_UpdatePos` et `Cam_InitTransitionRoom`, déjà
décompilés dans le projet. Aucun comportement n'a été déduit d'une simple
ressemblance d'image ; REA n'était pas nécessaire pour récupérer ces règles.

- La caméra suit la position mondiale de Link dans la salle complète.
- Sa cible verticale est la position des pieds moins la moitié de la hauteur
  de vue, puis moins **22 pixels**.
- Le déplacement reste borné par le rectangle de la salle ; la borne basse
  conserve la marge source de **16 pixels**.
- Les portes conservent leurs transitions ; une frontière interne entre les
  portions d'une même salle ne provoque plus de défilement automatique ni de
  marche forcée.

Le port stockait auparavant une case source de 256 pixels de haut dans une
portion de 224 pixels. Ce raccourcissement produisait des décalages entre les
étages, les raccords verticaux, les escaliers et le cadrage. La géométrie des
donjons reste désormais en **256 × 256 pixels source**. La fenêtre de vue est
indépendante de ce stockage et conserve une hauteur de 224 pixels.

Le rendu assemble les portions visibles. Les masques tiennent compte de
l'orientation physique du tampon graphique 3DS, et leurs limites partagent
exactement la même frontière de pixels pour éviter de multiplier deux fois
l'éclairage sur une ligne de raccord. Link et sa lumière gardent leurs
coordonnées mondiales ; chaque portion dessine sa partie du sprite, avec les
couches de hauteur correspondantes. Les effets de résurrection et les flashs
utilisent le cadrage courant. Le tremblement est appliqué à la vue complète.
Les réserves de dessin et de commandes GPU ont été agrandies pour cette
composition de plusieurs portions.

## Corrections associées

Le contrôle des chemins déplace aussi un objet solide qui laisse son propre
point d'interaction accessible mais bouche le seul chemin vers un escalier.
Les candidats déplacés gardent leur étage. Les quatre cas isolés pendant le
passage à la hauteur source sont de nouveau accessibles.

`Dungeon_Draw_SpecialObjs` interdit le trésor ordinaire supplémentaire quand
une salle sans section possède déjà son coffre de clé. Le port conservait
certains candidats du modèle comme de vrais coffres supplémentaires. La
règle est corrigée, y compris au retour après ouverture du coffre de clé.

Les corrections de sélection des modèles de Castle Prison de la v50 sont
incluses ; voir le rapport historique voisin. Les sauvegardes de partie
utilisent le format **38**. Une nouvelle aventure est nécessaire ; un fichier
ancien est copié avec le suffixe `pre-v38` avant remplacement. Les profils et
les réglages restent indépendants.

## Publication et intégration

La branche distante avait reçu un autre ensemble v50 après le point de départ
local. La fusion conserve ses tapis de marchands praticables, les jambages et
linteaux dessinés devant Link, leurs tests et la configuration du CIA. Les deux
formats publiés, `doi3ds.3dsx` et `doi3ds.cia`, sont reconstruits avec les mêmes
sources et ressources. Le CIA conserve son identifiant et porte la version 51.

## Validation

La suite complète a réussi : **53 tests**, dont **73 124 portions générées**,
**6 216 traversées d'escaliers**, **6 063 approches de porte** et aucune erreur.
Les 477 points de départ déjà en collision sont comptés séparément. La prison
est contrôlée sur 200 graines : 1 432 modèles spéciaux, 3 606 cellules et
4 023 visites visibles, avec sauvegarde/reprise.

Des contrôles ciblés complémentaires couvrent les coordonnées de caméra,
les bornes horizontales et verticales, la continuité après changement de
coordonnées locales, l'échelle uniforme, l'orientation des masques GPU et leur
absence de chevauchement. Le cas du coffre de clé est rejoué avant et après
ouverture.

Azahar 2126.2 a exécuté un parcours automatique isolé sur le pont horizontal
à cheval sur les portions d'une grande salle de la mine, dans les deux sens.
Le suivi, la continuité du décor, l'éclairage et les proportions de Link ont
été observés, en mode natif et en 16/9. La compilation livrée est la version normale, sans ce parcours
ni son texte de diagnostic.

## Limites de ce constat

Le suivi de caméra reprend les règles récupérées. Le champ horizontal élargi
et le centrage des petites salles sont les adaptations explicites du mode
16/9. Cela ne certifie pas tous les comportements du moteur GameMaker : les
tirages aléatoires complets et la simulation des acteurs dans les portions
voisines restent des sujets distincts. Les scènes voisines sont actuellement
des vues mises en cache ; leur simulation de combat reste liée à la portion
active. Cette étape ne prétend donc pas porter tous les acteurs d'une grande
salle dans une unique simulation mondiale. La validation visuelle sur une
3DS physique reste à effectuer.
