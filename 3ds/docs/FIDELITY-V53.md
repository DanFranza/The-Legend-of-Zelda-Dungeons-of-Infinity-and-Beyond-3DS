# V53 — 16/9 dans le monde du jeu, relief et pile Old 3DS

## Affichage en partie

Le menu utilisait déjà la largeur de l'écran. Dans le monde extérieur et les
petites salles du château, v51/v52 gardait une image de 256 pixels de large,
centrée dans un champ plus large. Cela donnait l'impression que le réglage
16/9 ne s'appliquait qu'au menu.

En mode **Display: 16:9**, la zone de jeu mesure maintenant **400 × 225 pixels**
physiques, y compris à l'extérieur et dans une salle étroite :

- Pour une salle de 256 pixels de large, la caméra affiche **256 × 144 pixels**
  du monde à une échelle uniforme de **1,5625**. Elle suit Link verticalement.
- Dans les grandes salles, le champ reste d'environ **398 × 224 pixels**, à
  l'échelle uniforme **225/224**.
- La caméra conserve les limites de la salle et le biais vertical de 22 pixels.
  Le monde extérieur utilise ses véritables portions de 224 pixels de haut.
- Une transition entre salles de largeurs différentes interpole le centre et
  le zoom en conservant le rapport 16/9 à chaque image.
- Les dialogues, la carte et les autres éléments d'interface gardent leur
  taille physique. L'écran tactile reste indépendant du zoom.

Ce remplissage sans étirement réduit la hauteur du monde visible à un instant
donné dans une petite salle ; la caméra révèle le reste en suivant Link.
**Display: Native** conserve la vue d'origine. Le choix reste accessible avant
la partie et dans **Pause → Options → Display** ; les préférences conservées
ne sont pas remplacées lors d'une mise à jour.

## Relief et correctif du plantage

Le curseur 3D de la console commande les deux vues stéréoscopiques, en Native
comme en 16/9. Textures et états de jeu sont partagés ; le deuxième œil ajoute
uniquement une cible de rendu. L'icône déclare la capacité 3D.

Le correctif du débordement de pile identifié par le PC Luma de v51 est inclus :
la pile applicative réellement utilisée passe de **32 à 64 Kio**, et les gros
tableaux de recherche sortent de la pile. La compilation refuse les fonctions
dépassant 8 Kio de pile. Voir [l'analyse du plantage](FIDELITY-V52.md) pour le
rapprochement avec `PC 001335D0`, l'instruction ARM et la bascule de pile de
libctru, qui s'applique aussi au CIA installé avec FBI.

## Contrôles avant publication

Les tests de caméra vérifient le remplissage réel 400 × 225, l'égalité des deux
échelles, le suivi extérieur, les limites, la continuité des cellules et les
changements de zoom. La navigation et la géométrie restent testées séparément.

Un scénario compilé avec le même en-tête CIA 64 Mio est exécuté dans Azahar
configuré Old 3DS. Il commence dehors, passe au château puis parcourt des
cellules des niveaux 1, 3, 5, 10 et 12, avec les deux yeux actifs et des
alternances Native/16:9. Il réserve **7 058 024 octets** de mémoire linéaire en
remplacement du son absent de l'émulateur : somme des effets, du plus gros
couple musique/introduction, de la plus grosse ambiance et d'une marge de
128 Kio. Ce contrôle ne teste pas le processeur DSP lui-même.

Les déplacements automatiques extérieurs et les reconstructions de cellules
servent à contrôler le rendu et la mémoire. Les téléportations de ce scénario
ne sont pas une preuve de jouabilité de ces positions ; les passages de portes
et d'escaliers sont couverts par les tests de jeu.

Aucun test d'émulateur ne peut garantir l'absence de tout défaut sur une console
physique. Le confort du relief, la cadence et l'audio réel restent à vérifier
sur une Old 3DS. Le jeu écrit un journal local borné de 256 Kio dans
`3ds/doi3ds/memory-v53.log`, utile en cas de nouveau signalement.

### Résultats

- **56 tests** réussis ; le contrôle ciblé de la caméra extérieure, mis à jour
  avec les limites exactes des portions de 224 pixels, réussit aussi.
- Navigation : **73 124 cellules**, **6 216 escaliers**, **6 063 portes**,
  zéro échec. Les 477 positions de départ invalides sont comptées séparément.
- Prison : 200 graines, 1 432 modèles dédiés, 3 606 cellules et 4 023 visites
  visibles ; sauvegarde/rechargement vérifiés.
- **5 003 aperçus de cellules** sous AddressSanitizer et UndefinedBehaviorSanitizer,
  sans accès mémoire invalide détecté.
- Compilation ARM sans avertissement, avec blocage des cadres de pile >8 Kio.
- Les fichiers du CIA et du 3DSX gardent le nom `doi3ds` et le même identifiant
  d'application `000400000D013E00` ; le numéro de diffusion est 53.
  La relecture binaire lors de v54 a établi que le compteur TMD de ce CIA
  est 5, distinct du numéro de diffusion.

Le contrôle visuel d'Azahar a montré Link dans le monde extérieur et le château
avec le nouveau cadrage ; les interfaces conservent leur taille. Les limites
matérielles ci-dessus restent applicables à ces résultats.

Le scénario natif a atteint les niveaux 0, 1, 3, 5, 10 et 12, sans plantage
observé. Avec la réserve audio de 7 058 024 octets et les deux yeux actifs,
la mémoire linéaire libre reste à **15 298 944 octets** et la VRAM libre à
**4 678 656 octets**. Le maximum relevé est de **4 991 quadrilatères**,
aucun dessin abandonné, et **29,68 %** du tampon de commandes GPU. La sonde
de pile a relevé 9 240 octets ; elle mesure ces parcours, pas tous les
chemins possibles du jeu. Le tas utilisé se stabilise à 2 098 768 octets.
