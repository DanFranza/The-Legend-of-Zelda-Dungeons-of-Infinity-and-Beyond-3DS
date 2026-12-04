# V57 — raccords horizontaux et approche des coffres

## Une ligne d'un pixel entre deux portions de salle

La v56 conservait un défaut dans `camera_scissor`. Le bord inférieur d'une
portion était obtenu en ajoutant sa hauteur déjà mise à l'échelle à son bord
supérieur. La portion voisine projetait directement son propre bord supérieur.
Ces deux expressions ne donnent pas toujours le même résultat en flottant
32 bits. Au seuil du demi-pixel, leurs arrondis divergeaient d'un pixel :
trou noir ou chevauchement de l'éclairage.

Le calcul projette désormais directement les quatre extrémités, avec la même
expression que le chemin de dessin des rectangles. Par exemple, à l'échelle
1,5625 et avec une origine verticale de −160,639999, les anciennes limites
différaient d'un pixel. Le même phénomène existait dans l'autre sens, avec
un chevauchement, à −173,440002.

Le test de régression échoue avec le `camera.c` publié en v56 et passe avec
la correction. Il balaye 8,8 millions de positions fines par axe, à quatre
échelles, et les calculs indépendants d'origine des cellules. Le test de
rendu vérifie aussi l'accord entre le rectangle lumineux et le masque, pour
chaque bord partiellement visible et les deux cas fautifs.

La trajectoire, le cadrage et le zoom de la caméra ne changent pas. Le rendu
ne gagne aucun dessin, tampon ou allocation. Les optimisations de visibilité
et d'éclairage de v56 restent en place. Ce défaut de calcul est démontré ;
sa correction ne constitue pas une garantie que toute ligne observée sur
l'écran physique a la même origine.

## Ouvrir un coffre avant de tourner ou de marcher

Dans le script GameMaker `gml_Object_oLink_Step_0`, `Interact()` est appelé
avant `Facing_Check()` puis l'application du mouvement. Le port traitait
l'action après le changement de direction et le déplacement. Une direction
latérale ou diagonale maintenue pouvait donc détourner Link d'un coffre
qui était déjà devant lui au moment d'appuyer sur A.

L'ouverture d'un coffre déjà à portée et devant Link est désormais traitée
avant ce déplacement. Une ouverture réussie garde sa position et sa direction
pendant le démarrage de l'animation. La portée n'est pas élargie. Les règles
d'étage, d'état, d'inventaire et de récompense restent celles du chemin
existant ; la correction ne modifie pas l'assistance générale aux coins.
Si Link n'était pas encore à portée, l'ancien chemin après mouvement reste
disponible lorsqu'il atteint le coffre dans ce pas de simulation.

Le test réel passe par `game_step`, les collisions et les récompenses :
16 896 configurations de coffres en tuile et de coffres fixes, avec 64
positions latérales, quatre distances et six directions maintenues. Il
vérifie aussi les coffres déjà ouverts, le mauvais étage, le port d'objet,
l'épée, l'absence de nouvelle pression et l'arrivée dans la portée.

Les coffres vendus sont des offres de magasin de classe 45, pas des tuiles
ou des coffres fixes. L'offre de coffre déjà sélectionnée devant Link reçoit
la même priorité avant mouvement, en passant par les règles d'achat existantes.
Les autres activités et objets de magasin conservent leur chemin habituel.
576 approches supplémentaires exercent la même pression A avec une direction
maintenue. Les cas négatifs couvrent une offre ordinaire plus proche, le
mauvais étage, le stock épuisé et l'argent insuffisant.
Un contrôle supplémentaire vérifie qu'A ne les offre pas gratuitement, que l'annulation ne débite rien, que l'achat paie le prix
et marque le stock vendu, et qu'un second achat est refusé.

## Vérification et limites

Les tests caméra, rendu et coffres sont exécutés avec le code réel et les
contrôles C ciblés sont aussi exécutés sous AddressSanitizer et
UndefinedBehaviorSanitizer. La suite complète de **68 tests** passe. Après extension de la priorité aux
coffres vendus, les scénarios ciblés et la logique générale du jeu sont
réexécutés sur les sources finales.

Le contrôle visuel de l'émulateur n'était pas disponible pour cette étape.
Les sondes de calcul et la compilation ARM ne remplacent pas un essai du
rendu, de l'ouverture et de la cadence sur une Old 3DS physique. Aucun nouveau
chiffre de FPS sur console n'est revendiqué.

Les fichiers restent `doi3ds.cia` et `doi3ds.3dsx`, avec le même identifiant
`000400000D013E00` et le même format de sauvegarde que v56. Le compteur TMD
du CIA est 9, après le 8 de v56. La pile applicative reste à 64 Kio et la
compilation refuse un cadre de fonction dépassant 8 Kio. Le journal local
borné devient `3ds/doi3ds/memory-v57.log`.

La suite générale a vérifié la navigation sur 73 124 cellules, 6 216
escaliers et 6 063 portes sans échec, avec 477 départs invalides comptés
séparément. La prison est couverte par 200 graines, 1 432 modèles,
3 606 cellules et 4 023 visites, avec reprise de sauvegarde.

Validation des sources finales : la logique générale du jeu repasse en
68,124 secondes. Le fixture coffre final passe en compilation normale et
sous ASan/UBSan, avec 16 896 configurations de donjon et 576 approches
marchandes. Le plus grand cadre de pile compilé reste à 7 872 octets.
