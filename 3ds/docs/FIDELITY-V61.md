# V61 — déplacements, grandes salles et robustesse du portage

Cette version applique les corrections issues de la revue technique : portes
et coffres difficiles à atteindre, simulation des grandes salles, cohérence
de l'inventaire, écritures SD, durée de vie des ressources graphiques et
reconstruction des exécutables. Elle conserve les réglages de caméra, le mode
800 × 240 en 2D et la stéréoscopie introduits précédemment. Ce rapport décrit
les changements vérifiables ; il ne revendique pas une identité complète avec
GameMaker ni l'absence de tout défaut sur une console physique.

## Portes et approche des coffres

Le guidage d'une porte utilise désormais un déplacement progressif. Link se
recentre par pas bornés à 1,5 pixel, avec vérification de son masque de
collision et du terrain sur le segment parcouru. Quand un montant ou un objet
empêche le recentrage direct, une recherche locale peut proposer un court
détour ; chaque segment est à nouveau vérifié au moment de le marcher. Link
n'est pas téléporté au résultat de la recherche.

Les approches fractionnaires et diagonales gardent la direction de la porte
pendant ce guidage. Une petite dérive due à un sol mobile peut être compensée
sans consacrer indéfiniment chaque image au seul recentrage. Les bombes,
ennemis et autres minuteries continuent pendant l'approche : le guidage prend
la main sur le déplacement, sans suspendre toute la simulation.

Les clés, portes à interrupteur et étages conservent leurs conditions réelles.
Le guidage n'ouvre pas une porte verrouillée sans clé, ne court-circuite pas
un mécanisme et ne fait pas entrer par une porte située à l'autre hauteur.
Les requêtes de diagnostic des portes n'altèrent pas la partie.

L'approche du côté utilisable d'un coffre guide Link vers sa face sud lorsque
son déplacement serait bloqué, au lieu de l'éjecter latéralement vers un
angle. La priorité de l'interaction est conservée : un appui sur A devant un
coffre déjà à portée est traité avant que la direction maintenue ne tourne
ou n'éloigne Link. Les coffres fixes, clés, autels, Kinstone et coffres vendus
passent par leurs interactions habituelles. Le coffre marchand conserve son
offre, sa confirmation, son prix et son annulation. Un coffre ouvert, hors de
portée ou situé sur l'autre étage ne capte pas les déplacements ordinaires.

Principaux fichiers : `link_motion.inc`, `game_interactions.inc`,
`door_probe.h`. Les régressions se trouvent dans `door_approach_test.c` et
`chest_approach_test.c`.

## Validation des salles générées

La génération contrôle les parcours après placement des éléments de la salle,
avec les deux hauteurs et le masque réel de Link. Les réparations sont bornées
et le résultat est contrôlé à nouveau. Elles peuvent notamment déplacer des
objets qui bouchent un passage, en préservant leur étage et les objectifs de
progression.

Un échec de réparation reste un échec de génération. Le moteur peut tenter
un autre modèle ordinaire compatible avec la classe, la section, la forme et
la sous-classe requises, avec un nombre limité d'essais. Cette nouvelle
tentative ne remplace pas arbitrairement un modèle fixe, une prison, le village
ou les mines. Elle ne supprime pas les murs, escaliers ou portes d'objectif
pour annoncer artificiellement une salle valide.

Si aucune solution valide n'est trouvée, la transition ne laisse pas Link dans
la salle défectueuse. L'état précédent est préservé et un échec est signalé.
Ces contrôles réduisent les blocages dus au tirage aléatoire ; une couverture
automatisée finie ne prouve pas tous les tirages possibles.

Principaux fichiers : `routes.inc`, `game.c`. La régression de navigation
utilise les véritables modèles exportés et les déplacements du joueur dans
`navigation_test.c`.

## Une simulation commune pour chaque grande salle

Les cellules de stockage d'une grande salle ne possèdent plus chacune une
copie indépendante des acteurs vivants. La salle logique conserve un seul
ensemble pouvant contenir jusqu'à **128 acteurs**, soit quatre populations
locales de 32. Les listes de génération et les états de défaite restent
associés à la cellule d'origine ; le format de sauvegarde n'est pas agrandi.

Le franchissement d'une limite interne réexprime les coordonnées dans la
nouvelle cellule sans reconstruire ni ressusciter la population. Les ennemis
des cellules voisines continuent à évoluer. Les objets temporaires et les
projectiles restent dans la même salle logique et interrogent la géométrie
de la cellule effectivement traversée, sur leur propre étage. Les torches et
mécanismes voisins poursuivent également leur évolution.

Un Pikit ne rend donc plus son butin simplement parce que la caméra ou Link
franchit une limite de stockage à l'intérieur de cette salle. Sa case réservée
et son objet volé sont conservés jusqu'à la véritable récupération. Les
prévisualisations de la caméra utilisent des vues de géométrie et ne créent
pas une seconde population active.

Principaux fichiers : `room_state.h`, `room_state.inc`, `projectiles.inc`,
`enemy.c`, `prison.c` et rendu de la caméra. Le parcours de régression est
`room_runtime_test.c`.

## Inventaire : cases réelles et compteurs cohérents

Les récompenses de nourriture, orbes, potions, sodas, coupons et trésors
utilisent une opération commune qui contrôle la capacité, les variantes et
les limites de quantité avant de valider la modification. Un refus ne débite
pas une partie de la récompense et ne laisse pas un compteur modifié sans
sa case correspondante. Chaque potion nouvelle occupe sa propre case ; les
aliments et orbes s'empilent par variante. Le sac à trésor conserve ses six
cases supplémentaires et les emplacements réservés à l'équipement restent
distincts.

La pince d'arcade attribuait encore certains aliments et orbes en modifiant
seulement les anciens compteurs. Elle crée maintenant les cases réelles,
ce qui permet leur sélection, le vol par les Pikit, leur récupération et leur
utilisation. Quand l'aliment gagné ne peut pas être rangé, son traitement de
consommation immédiate reste celui déjà prévu par l'activité.

L'importation des possessions anciennes est commune au chargement, au début
de partie et à l'ouverture de l'inventaire. Elle ne matérialise que les
quantités encore absentes, reste idempotente et conserve les cases désactivées
réservées à un voleur. Une case existante avec un ancien compteur périmé n'est
plus effacée : elle rétablit le compteur correspondant. Si un ancien état
contient trop de possessions pour sa grille, elles ne sont pas jetées ; la
projection de compatibilité reste disponible. Les récompenses nouvelles
doivent, elles, respecter la capacité réelle.

Principaux fichiers : `inventory_cells.inc`, `arcade.c`, `save.c`, `ui.c`.
`inventory_transactions_test.c` vérifie notamment le parcours récompense de
la pince → case → vol de la dernière unité → réservation avec capacité pleine
→ récupération → utilisation, ainsi que les refus atomiques de plusieurs
potions et la migration répétée sans duplication.

## Sauvegardes, profils et préférences sur SD

Les trois types de données utilisent deux générations, `.gen0` et `.gen1`.
Chaque génération possède un numéro, une longueur et des sommes de contrôle.
L'écriture vise la génération inactive ; son contenu est fermé puis relu et
vérifié avant d'être considéré comme engagé. La dernière génération valide
n'est pas tronquée pour écrire la suivante.

Le fichier au nom habituel reste une copie au format brut pour les lecteurs
existants. Son remplacement peut échouer sans perdre la génération vérifiée,
y compris avec le comportement de `rename` de libctru qui supprime d'abord la
destination. La lecture choisit la génération valide la plus récente, puis
les autres copies récupérables lorsque nécessaire. Un message indique une
récupération depuis une copie de secours.

Continuer une partie de tente ou effacer un profil doit aussi empêcher le
retour d'une ancienne génération. L'effacement engage d'abord un marqueur
`.deleted`, préparé et vérifié sous un nom temporaire. Une fois cet engagement
réussi, les anciennes copies ne peuvent plus ressusciter une partie consommée
ou supprimée. Un échec avant cet engagement laisse la sauvegarde précédente
lisible.

Les profils et options modifiés restent en mémoire tant que l'écriture n'a
pas réussi. Un message SD visible propose de réessayer et les tentatives
automatiques sont espacées de deux secondes. Les opérations associées à la
suppression d'un profil sont ordonnées pour qu'un ancien effacement en attente
ne supprime pas une nouvelle partie écrite dans le même emplacement. Une
tentative ratée n'est pas présentée comme une sauvegarde réussie.

Le format de partie reste **38** ; les formats de profils et préférences
précédemment acceptés restent lisibles. Il ne faut pas isoler le seul fichier
brut lorsque l'on copie les données de sauvegarde : conserver le répertoire
avec ses fichiers de génération permet de préserver la récupération.

Principaux fichiers : `durable_file.c`, `save.c`, `users.c`, `ui.c`,
`persist_ui.inc`. Les tests injectent les erreurs d'ouverture et d'écriture,
les contenus partiels, les corruptions et l'échec du remplacement FAT après
suppression de la destination.

## Ressources graphiques et audio

Avant de libérer une planche de personnage encore référencée par l'image
précédente, le gestionnaire attend la barrière GPU. La texture n'est pas
libérée si cette attente échoue. Le cache de texture de citro2d est ensuite
invalidé avant d'utiliser la planche de remplacement. Un chargement échoué
ne recommence pas à chaque image.

Les demandes de musique et d'ambiance mémorisent également leurs échecs
d'allocation ou de lecture. La même piste n'est retentée qu'après deux
secondes ; une demande de piste différente peut être traitée immédiatement.
Un succès ou un arrêt explicite réinitialise cet état. Cette modification
réduit les allocations et lectures répétées en situation d'erreur ; elle
n'introduit pas un nouveau système de streaming audio.

Principaux fichiers : `character_resources.inc`, `audio.c`. Les contrôles
ciblés couvrent la file GPU et les échecs mémoire/lecture audio avec des
services simulés.

## Construction et vérification des paquets

La compilation native repart des sources, PNG et données RomFS présents dans
le dépôt. Les descriptions d'atlas utilisent des chemins relatifs contrôlés,
sans dépendre du chemin local du développeur ni d'une exportation GameMaker
privée. Les profils de production et de diagnostic possèdent des objets et
exécutables distincts. L'empreinte du compilateur, des options et des
bibliothèques invalide les objets devenus obsolètes.

La commande de publication construit et inspecte les paquets CIA et 3DSX,
leurs métadonnées, le RomFS embarqué, la pile, l'absence d'instrumentation
connue et la destination décodée du QR FBI. La CI native utilise une image
devkitPro fixée par son empreinte et exécute ces mêmes vérifications. Cette
commande prépare les fichiers ; elle ne publie pas elle-même sur GitHub.

Voir [NATIVE-BUILD.md](NATIVE-BUILD.md) et
`.github/workflows/native-3ds.yml`. Les téléchargements conservent les noms
`doi3ds.cia` et `doi3ds.3dsx`. Les métadonnées de publication annoncent la
version 61 et le compteur TMD 13 ; l'identifiant du titre reste
`000400000D013E00`.

## Mémoire et validation

Mesures de la compilation ARM de cette étape :

| Mesure | Octets |
| --- | ---: |
| Code (`text`) | 742 296 |
| Données initialisées (`data`) | 7 728 |
| Données statiques non initialisées (`bss`) | 2 581 048 |
| Plus grand cadre de pile individuel compilé | 7 880 |

La pile applicative reste de 64 Kio et la limite de contrôle d'un cadre est
de 8 Kio. Un cadre individuel ne mesure pas toute une chaîne d'appels ; les
tailles `text`, `data` et `bss` ne représentent pas non plus les textures,
tampons graphiques et données audio alloués pendant le jeu. Ces mesures ne
constituent pas une garantie de mémoire libre ou de cadence sur Old 3DS.

Les contrôles ciblés déjà terminés couvrent les transactions d'inventaire et
le parcours avec Pikit, la récupération après erreurs SD et le délai audio.
Les tests ciblés d'inventaire, de persistance et d'audio ont également été
exécutés avec AddressSanitizer et UndefinedBehaviorSanitizer. Ils utilisent
le code réel et des services hôtes simulés pour les opérations matérielles.

La suite générale a réussi ses **83 tests** en 887,658 secondes. Elle a
contrôlé **73 124 cellules**, **6 216 escaliers** et **6 540 passages** sans
échec. Les approches des coffres comprennent 17 952 cas de donjon et 576 cas
de marchand ; le contrôleur des portes comprend 2 739 cas ciblés.

Après les derniers ajustements du passage continu entre cellules, la
navigation a été rejouée sur 780 cellules, 88 escaliers et 6 540 passages,
sans échec. Les 475 départs de test initialement dans un obstacle ont été
ramenés vers un accès physique valide ; aucun passage n'a été écarté pour
faire réussir le test.

Le test supplémentaire des grandes salles utilise les salles réellement
générées des niveaux 1 et 5, graine 41. Il vérifie les passages aller-retour,
21 aperçus sans mutation du jeu ou du générateur aléatoire, les directions
de recul, le vol et la récupération des Pikit, les projectiles, le grappin,
les clés de progression, les torches et interrupteurs distants, les chaînes
Guru et le rafraîchissement des effets visuels. Quatre parcours d'escalier
traversent aussi une limite interne horizontalement et verticalement dans
les deux sens : arrivée exacte, pas de 0,5 pixel et changement d'étage
unique. Ce test complète les 83 tests de la suite initiale. Il passe normalement et
sous AddressSanitizer et UndefinedBehaviorSanitizer, avec les quatre
parcours d'escalier et les 21 aperçus.

Le parcours de contrôle de la compilation finale a terminé **720 images**
dans Azahar 2126.2 avec un profil portable séparé réglé en Old 3DS. Les
**600 mesures** après échauffement couvrent 24 phases, soit trois passages
sur petites et grandes salles, avec jusqu'à huit gardes. Tous les modes
attendus ont été observés : 400 × 240, 800 × 240, puis 400 × 240 par œil.
À scénario et mode identiques, les trois passages conservent les mêmes
quantités de mémoire libre ; aucun repli d'allocation n'a été observé.

La sonde réserve 7 058 024 octets pour couvrir les allocations audio absentes
de l'émulateur. Le minimum observé est de **15 298 944 octets de mémoire
linéaire** et **4 678 656 octets de VRAM** libres. Le maximum de pile observé
est de **14 648 octets** sur les 65 536 réservés ; cela ne couvre pas tous
les chemins du jeu. La mémoire statique a augmenté pour conserver les
acteurs et les vues des grandes salles ; elle n'est pas réallouée à chaque
image. Le programme publié est compilé sans ce parcours automatique et
sans les sondes d'affichage/performance.

La compilation ARM et les paquets finaux sont contrôlés séparément :
identifiant du titre, version TMD 13, pile de démarrage, icône Triforce,
contenu RomFS, absence des définitions et marqueurs de diagnostic, et
fraîcheur de l'exécutable par rapport aux sources. Le QR code pointe vers
le CIA du tag immuable `3ds-v61` et son contenu est relu après génération.

Aucun résultat de cadence sur console physique n'est annoncé. Un essai
Old 3DS reste nécessaire pour juger les lignes résiduelles à l'écran,
le relief réel et la fluidité des salles les plus chargées.
