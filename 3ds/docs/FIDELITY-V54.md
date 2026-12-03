# V54 — ralentissements et raccords de l'affichage

## Diagnostic et corrections

Le coût dominant des scènes mesurées est le rendu, et non l'intelligence des
gardes. Dans le même scénario, passer de zéro à huit gardes fait passer la
simulation d'environ 0,03 à 0,60 ms de CPU émulé. Le dessin de la grande salle
prend jusqu'à 26,46 ms en 3D avant correction.

- L'éclairage est calculé une fois par ensemble de lumières et par image,
  puis partagé entre les yeux. Les couleurs des sommets sont préparées une
  fois, au lieu de convertir quatre fois les sommets communs aux carrés
  voisins. Le cache est borné à huit entrées, sans allocation par image ;
  il occupe 44 096 octets statiques supplémentaires. Les valeurs d'éclairage,
  leur interpolation, leur fréquence d'animation et leur résolution restent
  identiques.
- Les tuiles et morceaux de contours hors champ sont rejetés avant les
  recherches de découpe des portes. Les limites sont conservatrices pour
  garder les objets hauts et le décalage stéréoscopique visibles.
- Un changement de profondeur décale les sommets côté CPU. Il ne vide plus
  systématiquement les dessins en attente : l'envoi ne s'interrompt que si
  le rectangle de découpe entier du GPU change. Les masques de deux cellules
  adjacentes continuent à partager exactement la même limite.
- Les comparaisons de limites du rendu évitent les appels génériques min/max
  dans les boucles les plus fréquentes. Aucun mode de calcul flottant moins
  précis n'est activé pour la simulation.
- Les morceaux d'atlas et certains sprites arrondissaient leur position avant
  le zoom, tandis que le masque de cellule et l'éclairage conservaient une
  origine fractionnaire. Pendant le déplacement, cet écart pouvait dépasser
  un pixel physique et laisser une bande à la jonction. Les dessins du monde
  partagent maintenant la même origine fractionnaire. Les menus gardent
  leur alignement d'origine.

Le programme utilisait déjà l'élimination des fonctions inutilisées à l'édition
de liens (`--gc-sections`). Les optimisations portent ici sur le travail réellement
exécuté pendant le dessin. Elles ne réduisent pas le nombre d'ennemis et ne
ralentissent pas leur simulation pour masquer le problème.

## Mesure comparative

Azahar 2126.2 sur le même Mac, configuration Old 3DS, programme ARM optimisé
compilé avec `-O2`, en-tête CIA 64 Mio. Chaque scène du niveau 3, graine 41,
est recréée depuis le même état : petite salle et grande salle verticale 1×2,
zéro ou huit soldats actifs, cadrage 16:9, puis 2D et 3D.
Dans la grande salle, la caméra voit les deux portions à leur jonction.

Trois répétitions de 180 images par scène ; les 30 premières images de chaque
répétition sont exclues. Cela donne **450 mesures par scène**, soit 3 600 avant
et 3 600 après. Les temps ci-dessous sont le **temps CPU émulé du dessin en ms**,
sans l'attente de synchronisation d'écran. Ils ne constituent pas une mesure de
FPS sur console physique. Le temps GPU émulé ne sert pas à certifier le GPU réel.

| Salle / ennemis / vue | Avant moy. (p95) | Après moy. (p95) | Baisse | Interruptions avant → après |
| --- | ---: | ---: | ---: | ---: |
| Petite / 0 / 2D | 8.498 (8.507) | 5.051 (5.059) | 40.6 % | 4 → 4 |
| Petite / 8 / 2D | 8.558 (8.566) | 5.090 (5.098) | 40.5 % | 4 → 4 |
| Grande (1×2) / 0 / 2D | 13.431 (13.434) | 6.296 (6.298) | 53.1 % | 7 → 7 |
| Grande (1×2) / 8 / 2D | 13.476 (13.479) | 6.321 (6.325) | 53.1 % | 7 → 7 |
| Petite / 0 / 3D | 15.963 (15.980) | 7.959 (7.968) | 50.1 % | 142 → 126 |
| Petite / 8 / 3D | 16.082 (16.100) | 8.037 (8.046) | 50.0 % | 142 → 126 |
| Grande (1×2) / 0 / 3D | 26.374 (26.380) | 10.048 (10.052) | 61.9 % | 330 → 190 |
| Grande (1×2) / 8 / 3D | 26.463 (26.471) | 10.100 (10.104) | 61.8 % | 330 → 190 |

Les deux versions réservent 7 058 024 octets de mémoire linéaire pour tenir
compte de l'audio absent de cet émulateur ; il reste 15 298 944 octets linéaires
libres. Le cache ajouté est statique et ne duplique pas les textures. Les
relevés détaillés restent dans le dossier local de compilation.

## Vérification

- **59 tests réussis** : navigation sur 73 124 cellules, 6 216 escaliers,
  6 063 portes, zéro échec ; les 477 départs invalides sont comptés séparément.
- Prison : 200 graines, 1 432 modèles, 3 606 cellules et 4 023 visites,
  sauvegarde/rechargement vérifiés.
- Sept contrôles ciblés du rendu, de la caméra et du relief passent aussi
  sous AddressSanitizer et UndefinedBehaviorSanitizer. Ils vérifient les
  origines fractionnaires, les découpes, les couleurs du cache et sa limite.
- Compilation ARM conservant la pile applicative de 64 Kio et le refus des
  fonctions à cadre de pile supérieur à 8 Kio. Les scénarios de mesure sont
  absents du comportement du CIA distribué.

La fréquence réelle, le confort des deux yeux et l'absence de toute autre
bande doivent encore être confirmés sur une Old 3DS physique. Le journal
mémoire local borné de cette version est `3ds/doi3ds/memory-v54.log`.

## Reproduction du diagnostic

`source/perf_probe.inc` est activé uniquement par `DOI_PERF_PROBE`, qui impose
`DOI_AUTOPLAY` pour isoler les sauvegardes. Ajouter `DOI_PERF_AFTER` choisit le
nom du relevé après correction. Utiliser un dossier de compilation neuf, ou
recompiler tous les objets quand les options de diagnostic changent.
`DOI_SEAM_PROBE` affiche séparément un sol uniforme sur quatre cellules et
fait varier la caméra à des positions fractionnaires ; il sert à distinguer
une ligne de découpe d'un élément de décor.

Le parcours de caméra standard a été observé dans Azahar. L'essai synthétique
supplémentaire de sol uniforme a été compilé, mais n'a pas pu être inspecté :
le contrôle de fenêtre de l'émulateur est devenu indisponible au moment de
sélectionner ce dernier fichier. Il n'est donc pas compté comme une
validation visuelle réussie. Les tests de géométrie des dessins et de leurs
masques ont, eux, été exécutés.

Le CIA garde l'identifiant `000400000D013E00`. Son compteur d'installation
TMD, relu dans le fichier, vaut **6**, supérieur au **5** du CIA v53 publié ;
le numéro de diffusion est **v54**. La génération finale utilise `-ver 6`
et vérifie ce compteur avant livraison. Ces compteurs ne doivent pas être
confondus avec le [codage majeur/mineur/micro de makerom](https://github.com/3DSGuy/Project_CTR/blob/master/makerom/src/cia.c).
