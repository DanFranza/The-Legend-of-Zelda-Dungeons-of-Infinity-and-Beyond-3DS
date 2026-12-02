# V50 — affichage 16/9 et règles de construction de la prison

> Rapport historique. Le rendu étiré et la caméra décrits ici sont remplacés
> par la v51, qui inclut également ces corrections de prison.

## Affichage

Le choix **Native / 16:9** se trouve dans **Options > Settings > Display** avant
la partie, et dans **Pause > Options > Display** pendant la partie. Il prend
effet immédiatement et est conservé dans les réglages de la console.

L'écran supérieur physique fait 400 × 240 pixels (5/3). Le mode 16/9 présente
la salle complète dans 400 × 225 pixels, centrés avec des bandes de 7,5 pixels.
C'est un étirement de l'image : il ne révèle pas davantage de terrain. Le mode
Native conserve le rendu existant de 256 × 224 pixels carrés. Le choix ne
modifie ni les collisions ni les coordonnées de jeu. Le monde, ses effets et
ses dialogues utilisent la même transformation ; l'écran tactile garde son
échelle habituelle. Les écrans titre et les jeux d'arcade gardent leur propre
présentation.

## Pourquoi la prison différait

La comparaison porte sur les scripts GameMaker déjà décompilés dans le projet,
notamment `Dungeon`, `RoomTemplates`, `Dungeon_Draw_SpecialObjs` et
`Dungeon_Draw_Jails`, ainsi que les modèles `data_r`. Les écarts suivants sont
établis par ces sources, sans supposer un comportement non observé :

- Les objets spéciaux 8/9 imposent la famille 3 avant la sélection des modèles
  de section. Le port pouvait encore donner priorité à un modèle de section.
- L'import aplatissait les sous-familles. Or les salles spéciales verticales et
  horizontales de la famille 3 ont chacune leur propre ensemble. Correspondre
  à la taille après rotation ne suffit pas à respecter ce choix. Le niveau 3
  limite aussi les obstacles de famille 6 à la sous-famille 0.
- GameMaker identifie une salle précise précédant le boss. Le port déduisait
  cette identité des liens de portes : une porte d'entrée extérieure peut
  conserver un indice qui ressemble à un lien interne. Cette déduction pouvait
  donc concerner une mauvaise salle. L'identité est désormais mémorisée lors
  du raccordement de l'arène.
- La salle précédant le boss exclut les modèles avec `Holes` ou la propriété
  `NoBossAdjacent`, et n'autorise que la transformation d'identité. Le port ne
  conservait pas cette propriété et ne reproduisait pas ces restrictions.
- Le passage optionnel de création des cellules est sauté dans cette salle.
  Les cellules imposées par le modèle restent créées lors de leur passe propre.
- L'étage d'une cellule doit provenir du point GameMaker `(x + largeur/2,
  y + 32)` dans le modèle complet. Le port pouvait le remplacer par une valeur
  recalculée sur un écran local. Visiter un autre fragment d'une grande salle
  pouvait donc modifier les collisions et la visibilité de la cellule.

Ces règles sont corrigées. Le format des modèles passe à 5 et conserve la
sous-famille et `NoBossAdjacent`. Le format de partie passe à 37 car le plan et
l'ordre des cellules peuvent changer. Les anciennes parties ne sont pas
chargées ; elles sont copiées avant remplacement. Les profils et les réglages
d'affichage restent indépendants.

## Vérification et limites

Le test `prison_fidelity_test.c` génère 200 prisons. Il vérifie la famille et
la sous-famille des modèles spéciaux, les restrictions près du boss, l'absence
de cellules optionnelles à cet endroit, l'étage de chaque cellule dans le
modèle complet, sa stabilité lors des visites des écrans d'une grande salle,
et la sauvegarde/reprise. Les tests de données utilisent aussi des modèles
synthétiques qui doivent être exclus par propriété, présence de trous ou
sous-famille. Les tests d'interface couvrent le changement du format dans les
deux menus, sa persistance et le refus d'une valeur de réglage invalide.

**Cela ne rend pas encore toute la prison identique à GameMaker.** La caméra
des grandes salles reste découpée en écrans de 224 pixels issus de cases de
256 pixels. Les raccords verticaux et le cadrage peuvent donc différer de la
caméra continue d'origine. Le générateur aléatoire du port ne reproduit pas
non plus tous les tirages internes GameMaker partie par partie. Le mode 16/9
ne corrige pas ces différences de géométrie ou de caméra. Une vérification
sur 3DS physique reste nécessaire.

Les résultats effectifs des tests et de la compilation sont livrés avec cette
version locale. Aucune publication GitHub n'est effectuée pour cette étape.

Dernière exécution : **52 tests réussis**, dont **73 124 écrans**, **6 216
traversées d'escaliers** et **6 148 approches de porte**, sans échec. Les 392
positions de départ déjà en collision sont comptées séparément. Le contrôle
propre à la prison couvre **1 432 modèles spéciaux**, **3 606 cellules** et
**4 023 visites où une cellule est visible**, sur 200 graines.

La scène de prison en 16/9, Pezo, son dialogue et le maintien de l'échelle de
l'écran inférieur ont été observés dans Azahar 2126.2 avec un programme de
diagnostic isolé. Ce programme commande automatiquement Link et déclenche
sa conversation : ce constat ne valide pas les commandes physiques d'une
console, ni toutes les dispositions de salle. La livraison utilise la
compilation normale, sans ce diagnostic, et contient ses données RomFS.
