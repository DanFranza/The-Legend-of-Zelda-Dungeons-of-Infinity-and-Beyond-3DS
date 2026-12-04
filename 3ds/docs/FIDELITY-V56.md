# V56 — coût de la caméra et raccords de pixels

Le signalement concerne des ralentissements apparus avec la caméra continue
et des lignes horizontales/verticales encore visibles, avec ou sans le cadre
rétro. La caméra et ses limites GameMaker sont conservées : `camera.c` ne
change pas dans cette version.

## Travail de dessin réduit

Le champ lumineux d'une grande salle reste commun à ses cellules de stockage,
comme en v55. Le rendu ne calcule désormais que les sommets de la grille qui
peuvent atteindre l'écran, avec un sommet supplémentaire de sécurité. Les
lumières hors champ continuent à contribuer aux sommets visibles : ce sont
les calculs de pixels cachés qui sont retirés.

Les zones de couleur strictement uniforme sont regroupées en rectangles.
Une zone entièrement sombre peut ainsi demander un seul rectangle au lieu
de 1 024. Les gradients conservent leurs sommets et leurs couleurs ; aucune
résolution de lumière, cadence d'animation ou intelligence d'ennemi n'est
réduite. Les boucles des sols et des contours parcourent seulement les lignes
susceptibles d'être visibles, avec une marge pour les objets hauts et le relief.

En 2D, les changements de plan n'effectuent plus les calculs stéréoscopiques.
Les limites du champ visible sont réutilisées entre les requêtes des tuiles.

## Raccord avec les découpes entières du GPU

Les masques de cellule sont en pixels entiers, alors que le suivi de caméra
et le zoom produisent des positions fractionnaires. Les bords de sprites
situés à moins d'un pixel du masque utilisent maintenant les mêmes limites
arrondies, après le zoom. Les sprites à l'intérieur de la cellule conservent
leurs coordonnées et leurs interpolations. Les rectangles de la lumière
partagent aussi leurs bords après le zoom, évitant une mosaïque dont les
limites peuvent être traitées différemment par la rastérisation.

L'alignement s'applique au monde composé, aux deux yeux et aux transitions.
Les rotations et les menus conservent leur chemin de dessin. Les préférences
et le cadre rétro optionnel restent utilisables. Il ne faut pas assimiler ce
correctif à une confirmation que tout artefact d'écran physique est résolu.

## Validation

La suite complète de 65 tests passe ; un contrôle supplémentaire du parcours
des lignes visibles a ensuite été ajouté et réussi. Les tests de rendu,
éclairage et relief ont été réexécutés avec AddressSanitizer et
UndefinedBehaviorSanitizer. Ils couvrent notamment :

- Les limites communes des tuiles et des masques à plusieurs zooms et
  positions fractionnaires, les miroirs et les sprites intérieurs.
- La couverture unique et les couleurs inchangées des rectangles lumineux
  regroupés, y compris les zones entièrement noires ou blanches.
- L'égalité bit à bit entre grille complète et grille partielle sur 1 000
  positions de lampe, et l'absence d'écriture dans les sommets cachés.
- Les marges de visibilité, les escaliers, le partage entre les yeux et les
  frontières de salles distinctes.

La navigation couvre 73 124 cellules, 6 216 escaliers et 6 063 portes sans
échec ; 477 départs invalides sont comptés séparément. La prison est couverte
par 200 graines, 1 432 modèles, 3 606 cellules et 4 023 visites, avec reprise
de sauvegarde.

## Méthode de mesure

Azahar 2126.2 sur le même Mac, configuration Old 3DS, programme ARM optimisé
avec `-O2`. La référence est le code publié v55, avec exactement les mêmes
scénarios de diagnostic et la même graine 41. Le niveau 3 utilise une grande
salle verticale 1×2 ; le niveau 1 une grande salle horizontale 2×1, éclairée.
Chaque scène est recréée avec zéro ou huit gardes, en 16:9, puis en 2D/3D.

Trois répétitions de 180 images, dont les 30 premières sont exclues : 450
mesures par scène et 7 200 mesures par version. Les valeurs sont le temps CPU
émulé du dessin, sans l'attente de synchronisation d'écran. Elles ne sont
pas une mesure de FPS ou de temps GPU sur une Old 3DS physique.

Les scénarios et les journaux détaillés sont conservés localement. Les options
`DOI_PERF_PROBE`, `DOI_PERF_LIT_PROBE`, `DOI_SEAM_PROBE` et `DOI_DRAW_PROBE`
sont absentes du comportement de la compilation jouable ; les diagnostics
emploient le dossier de sauvegarde isolé `DOI_AUTOPLAY`.

## Mémoire et distribution

Aucune texture, scène ou allocation par image n'est ajoutée. Les caches
restent bornés ; le regroupement utilise 128 octets temporaires. La pile
applicative reste à 64 Kio et la compilation refuse les fonctions dépassant
8 Kio de cadre de pile. Le journal local devient `3ds/doi3ds/memory-v56.log`.

Les noms restent `doi3ds.cia` et `doi3ds.3dsx`, avec l'identifiant
`000400000D013E00` et le même format de sauvegarde que v55. Le compteur TMD
du CIA v56 vaut 8, supérieur au 7 du CIA v55.

La cadence réelle et la disparition des bandes signalées restent à confirmer
sur la console physique du joueur.

## Résultats des mesures

| Salle / ennemis / vue | V55 moy. (p95), ms | V56 moy. (p95), ms | Baisse |
| --- | ---: | ---: | ---: |
| Prison sombre / petite / 0 / 2D | 4.994 (5.002) | 4.623 (4.642) | 7.4 % |
| Prison sombre / petite / 8 / 2D | 5.032 (5.041) | 4.661 (4.681) | 7.4 % |
| Prison sombre / grande / 0 / 2D | 6.248 (6.257) | 4.347 (4.396) | 30.4 % |
| Prison sombre / grande / 8 / 2D | 6.274 (6.283) | 4.370 (4.419) | 30.3 % |
| Prison sombre / petite / 0 / 3D | 7.826 (7.834) | 7.626 (7.659) | 2.6 % |
| Prison sombre / petite / 8 / 3D | 7.903 (7.912) | 7.708 (7.742) | 2.5 % |
| Prison sombre / grande / 0 / 3D | 9.911 (9.920) | 7.446 (7.538) | 24.9 % |
| Prison sombre / grande / 8 / 3D | 9.963 (9.972) | 7.496 (7.588) | 24.8 % |
| Château éclairé / petite / 0 / 2D | 4.071 (4.071) | 3.860 (3.860) | 5.2 % |
| Château éclairé / petite / 8 / 2D | 4.110 (4.111) | 3.900 (3.901) | 5.1 % |
| Château éclairé / grande / 0 / 2D | 5.736 (5.736) | 5.368 (5.368) | 6.4 % |
| Château éclairé / grande / 8 / 2D | 5.777 (5.777) | 5.408 (5.408) | 6.4 % |
| Château éclairé / petite / 0 / 3D | 7.079 (7.079) | 6.900 (6.900) | 2.5 % |
| Château éclairé / petite / 8 / 3D | 7.159 (7.160) | 6.984 (6.986) | 2.4 % |
| Château éclairé / grande / 0 / 3D | 10.530 (10.530) | 10.322 (10.322) | 2.0 % |
| Château éclairé / grande / 8 / 3D | 10.611 (10.611) | 10.407 (10.408) | 1.9 % |

## Observation du parcours graphique

Le sol uni composé de quatre cellules a été observé pendant le mouvement de
la caméra, avec alternance des cadrages Native/16:9, de la 2D/3D et du cadre
rétro activé/désactivé. Les vues inspectées n'affichent pas de bande au raccord
des portions. Ce scénario graphique isolé ne constitue pas un parcours de
jouabilité complet ni une validation d'écran physique.

Avec une réserve audio simulée de 7 058 024 octets, il reste 15 298 944 octets
de mémoire linéaire et 4 678 656 octets de VRAM après allocation de l'œil droit.
Le pic de pile mesuré est de 6,728 octets et le compteur de dessins
abandonnés reste à zéro. Le scénario atteint 3,200 quads, contre 4 886
pour le relevé v55 ; le pic de tampon de commandes reste à 73.90 %.
Ces chiffres portent sur ce diagnostic dans l'émulateur.
