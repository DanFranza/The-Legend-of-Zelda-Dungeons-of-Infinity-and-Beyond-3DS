# V58 — choix de la caméra pour comparer les lignes résiduelles

## Pourquoi il peut encore y avoir des lignes

Les corrections précédentes ont traité des défauts distincts : les lignes
artificielles de l'effet rétro, les champs lumineux séparés par portion de
salle, puis un écart d'arrondi d'un pixel entre les masques de deux portions.
Ce dernier défaut est reproduit par un test qui échoue avec la v56 et passe
depuis la v57. Cela démontre la correction de ce calcul, pas l'origine de
toutes les lignes encore observées sur la console. Leur cause résiduelle
n'est pas établie sans une nouvelle comparaison du rendu physique.

## Deux modes disponibles avant et pendant la partie

Dans les réglages de démarrage et dans **Pause → Options**, la ligne
**Camera** propose :

- **Follow** : caméra continue actuelle, avec composition des portions de la
  grande salle et champ lumineux commun.
- **Fixed screens** : dessin direct de la cellule active, sans préparation
  des portions voisines ni masques distincts suivant leur profondeur. Un
  seul masque encadre la vue. L'éclairage utilise le chemin local existant.

Le suivi reste le choix par défaut. Gauche, droite ou A changent le mode.
Le choix est enregistré dans les préférences et peut être inversé sans
relancer une partie. Si une animation de porte en mode fixe est en cours,
elle se termine avant que le retour au suivi soit appliqué à l'affichage.

Ce mode reprend le principe des écrans fixes des v48/v49. Ces versions
projetaient toutefois les cellules de donjon sur 224 pixels de haut ; le
moteur actuel utilise les 256 pixels d'origine, avec de vraies portes et
arrivées d'escaliers dans les 32 derniers pixels. Le nouveau mode fixe
affiche donc les 256 × 256 pixels entiers, uniformément réduits dans une
zone de 224 × 224 pixels en affichage Native, ou 225 × 225 avec le réglage
16:9. Les bandes noires sont volontaires. Il n'y a pas d'étirement horizontal.
À l'extérieur et au village, la cellule reste de 256 × 224 pixels.

Le passage d'une portion interne à la suivante devient un changement
d'écran. Pendant ce changement, le moteur peut brièvement placer Link hors
de la cellule affichée avant son retour dans la vue ; le mode fixe ne déplace
pas le personnage pour masquer cette transition. Il s'agit d'une adaptation
du cadrage ancien à la géométrie actuelle, pas d'un retour complet au moteur
de ces versions.

Le mode ne modifie ni génération, collisions, étages, coordonnées de jeu,
ni aléatoire. La fonction de caméra utilisée par les déplacements et les
transitions du moteur conserve son comportement. Le format de sauvegarde
de partie ne change pas. Le fichier de préférences reçoit un octet ; les
anciens réglages restent lisibles avec le suivi par défaut.

## Comparaison sur la console

Entrer dans une salle où les lignes sont visibles, puis passer de
**Follow** à **Fixed screens** dans Pause → Options. Refaire le même trajet
en gardant le même réglage Display, le même effet Retro frame et la même
position du curseur 3D. Si les lignes disparaissent en mode fixe, cela
orientera l'enquête vers le chemin de composition/suivi contourné. Si elles
restent, cela indiquera que le problème existe aussi dans le dessin direct
de la cellule. Le résultat ne permet pas à lui seul d'isoler une instruction.

## Vérification

Les tests exercent les fonctions réelles de cadrage, préparation et dessin,
avec un enregistreur des commandes GPU côté hôte. Ils vérifient le dessin
unique de la cellule par œil, le masque unique, la barre du boss, la reprise
du suivi et la bascule pendant une transition. Les coordonnées, l'état de
partie et l'aléatoire restent identiques. Les tests de préférences couvrent
les deux menus, les anciennes versions du fichier, la mémorisation et le
rejet d'une valeur invalide sans modification partielle des réglages.

La suite générale de **70 tests** passe en 376,933 secondes. Le scénario de
rendu fixe est aussi réexécuté sur les sources finales, normalement et sous
AddressSanitizer/UndefinedBehaviorSanitizer, notamment pour l'assombrissement
de la barre du boss pendant les fondus. Les tests de cadrage, de rendu et de
réglages passent également avec ces contrôles mémoire.

La compilation ARM et l'emballage CIA réussissent. L'absence de lignes et
la cadence sur une Old 3DS doivent encore
être vérifiées sur la console ; aucun nouveau contrôle visuel par émulateur
n'est revendiqué pour cette étape.

Les fichiers gardent les noms `doi3ds.cia` et `doi3ds.3dsx`, avec l'identifiant
`000400000D013E00`. Le compteur TMD du CIA devient 10. La pile applicative
reste de 64 Kio et la compilation refuse les cadres de fonction de plus
de 8 Kio ; le plus grand cadre reste à 7 872 octets. Aucun tampon ou cache
de salle supplémentaire n'est ajouté : les sections de données statiques
du binaire ARM restent identiques à la v57 (7 664 octets de données et
1 218 360 octets de BSS). Le journal borné devient
`3ds/doi3ds/memory-v58.log`.
