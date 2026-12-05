# V60 — affichage 800 × 240 optionnel et relief renforcé

## Réglages

Les menus de démarrage et **Pause → Options** proposent désormais :

- **800px 2D → On/Off** : une vraie cible supérieure de 800 × 240 pixels en
  2D, ou le rendu précédent de 400 × 240. Désactivé par défaut.
- **3D depth → Strong/Normal** : relief renforcé ou séparation précédente.
  Strong est activé par défaut, y compris au chargement des anciens réglages.

Dans les scènes de jeu qui utilisent la stéréoscopie, le curseur 3D prend
priorité sur le mode 800 : deux images distinctes de 400 × 240 sont rendues.
Le retour du curseur au minimum restaure le choix 2D. Les menus supérieurs
sans relief peuvent continuer à utiliser le mode 800. L'écran inférieur
reste de 320 × 240 pixels.

Le cadrage, le zoom, le choix Follow/Fixed screens et les proportions restent
identiques. Les 800 échantillons horizontaux occupent la même largeur physique
que les 400 précédents. Ils ne constituent pas une vue deux fois plus large,
et ne créent pas de nouveaux détails dans les sprites d'origine. Le mode
16:9 conserve ses bandes et sa projection uniforme.

La détection de la console désactive le mode 800 sur Old 2DS, où il n'est pas
pris en charge. New 2DS XL accepte ce mode mais ne rend pas de stéréoscopie.
Si le modèle ne peut pas être interrogé, le mode 800 reste indisponible.

## Projection et raccords

`gfxSetWide(true)` est associé à une cible citro2d de 240 × 800 dans
l'orientation matérielle. La bibliothèque installée conserve une projection
de 400 × 240 coordonnées logiques pour cette cible : aucune mise à l'échelle
horizontale supplémentaire n'est appliquée à la scène.

Les limites des masques sont calculées directement sur la grille de 800
échantillons, après projection de chaque extrémité. Doubler un résultat déjà
arrondi à 400 pixels aurait perdu cette précision. Les rectangles lumineux
et les sprites de bord utilisent aussi la grille horizontale du demi-pixel
logique ; la grille verticale reste inchangée. Le retour au 400 retrouve la
grille précédente. Les essais couvrent les caméras fixes et continues et
six échelles, dont celles du réglage 16:9.

Références : [exemple devkitPro 800px](https://github.com/devkitPro/3ds-examples/blob/master/graphics/gpu/wide_mode_3d/source/main.c),
[projection citro2d](https://github.com/devkitPro/citro2d/blob/master/source/base.c),
[contrôle des modes libctru](https://github.com/devkitPro/libctru/blob/master/libctru/include/3ds/gfx.h).
Le comportement de création et de projection a aussi été vérifié dans le
désassemblage des bibliothèques réellement utilisées pour compiler.

## Relief

Strong multiplie la séparation par 1,7, avec un plafond de cinq pixels
logiques écran par œil, avant compensation du zoom. Normal conserve le
calcul précédent à l'identique. Les plans d'étage, l'ordre de dessin et
l'interpolation du relief dans les escaliers restent inchangés. Le curseur
à zéro annule tout décalage. Les interfaces restent au plan de l'écran.

La marge de visibilité des fragments de salle suit également le profil
sélectionné, afin qu'un décalage renforcé ne soit pas coupé prématurément.
La modification ne crée aucune seconde simulation du jeu.

## Mémoire et bascules

Le gestionnaire remplace les anciennes cibles avant de créer les nouvelles.
Il est appelé en dehors des frames citro3d : la suppression d'une cible
liée attend la fin de la queue GPU précédente avant tout changement matériel.
La même attente précède désormais la libération des textures à la fermeture.

Avec RGBA8 et DEPTH16, les cibles supérieures occupent 576 000 octets en
400px, ou **1 152 000 octets** en 800px comme en stéréo. Les trois cibles
800/gauche/droite ne sont jamais conservées simultanément. Les tampons de
présentation libctru sont déjà réservés pour 800 colonnes dès l'initialisation.
Les scènes, textures et caches de salles ne sont pas dupliqués par le mode 800.

Une montée de mode exige quatre Mio libres de mémoire linéaire et une
réserve de 256 Kio en VRAM après allocation des cibles. Un échec revient
au 400px ; il n'est pas réessayé à chaque frame. Désactiver puis réactiver
le réglage autorise un nouvel essai. Les préférences et la partie ne sont
pas modifiées par ce repli. Un message est affiché dans les options en cas
de repli mémoire du mode 800.

Les tests du gestionnaire injectent les échecs de la première et de la
seconde allocation, puis celui du secours, et parcourent 1 000 cycles de
toutes les transitions. Les allocations sont comptabilisées et la queue
précédente est simulée comme occupée pour vérifier l'ordre des opérations.

## Validation et limites

Les tests ciblés de réglages, de bascules, de relief, de masques et de
précision des bords passent normalement et sous AddressSanitizer et
UndefinedBehaviorSanitizer. Ils exécutent les fonctions réelles du portage
avec un enregistreur des commandes GPU côté hôte. Ces tests vérifient les
calculs et les chemins d'erreur, mais pas la qualité du relief sur la dalle.

La suite générale de **74 tests** passe en 375,640 secondes. La compilation
ARM et l'emballage CIA réussissent. Le plus grand cadre de pile compilé
reste de 7 872 octets.

Un programme de contrôle a été exécuté dans Azahar 2126.2 avec un profil
portable séparé, configuré en Old 3DS. Il termine **720 frames**, soit
24 phases et trois passages sur les mêmes scénarios. Les 600 mesures après
échauffement confirment tous les modes demandés : 400px, 800px, deux yeux
de 400px, puis retour au 800px. Les scénarios comprennent petites et grandes
salles, avec jusqu'à huit gardes. Aucun repli mémoire n'a été observé.
À phase identique, la mémoire libre reste identique entre passages.

Ce contrôle réserve 7 058 024 octets pour les données audio absentes de
l'émulateur. Il conserve au minimum 15 298 944 octets de mémoire linéaire et
4 678 656 octets de VRAM libres. Le maximum de pile observé par la sonde
est de 9 200 octets sur les 65 536 réservés ; ce chiffre ne couvre pas tous
les chemins possibles du jeu. Ces mesures concernent l'émulation et ne sont
pas une mesure de cadence sur la console. Le programme publié est recompilé
sans cette instrumentation ni son parcours automatique.

Les grandes salles conservent le même nombre de dessins en 2D. Le mode
800 double toutefois le nombre de pixels à remplir ; aucune garantie de
cadence identique sur Old 3DS n'est revendiquée sans mesure sur console.
L'option reste réversible. L'émulateur Azahar disponible possède une limite
connue d'affichage du framebuffer 800 ; son rendu ne remplace pas un essai
physique. [Problème Azahar](https://github.com/azahar-emu/azahar/issues/2082).

Le format de sauvegarde de partie et l'identifiant `000400000D013E00` restent
inchangés. Les préférences passent à 27 octets ; les anciens formats sont
acceptés. Les valeurs invalides sont rejetées sans modification partielle.
Le compteur TMD du CIA passe à 12. L'icône Triforce, le nom des exécutables,
la pile applicative de 64 Kio et la limite de cadre de pile de 8 Kio sont
conservés. Le journal borné devient `3ds/doi3ds/memory-v60.log`.
