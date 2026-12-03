# V55 — lignes horizontales et raccords lumineux

Deux phénomènes distincts ont été signalés : des lignes fines répétées et
une bande isolée pendant la marche.

## Balayage artificiel retiré

L'ancien `crt_overlay` dessinait une ligne noire d'un pixel toutes les deux
lignes de l'écran. Ce balayage était activé par défaut et restait superposé
au monde pendant les déplacements. La v55 retire ces lignes. Le réglage
conservé s'appelle **Retro frame** dans les options en partie et **Frame**
dans les réglages de démarrage : il garde seulement le bord ombré et les
coins arrondis. Les anciennes préférences restent lisibles ; même un ancien
réglage activé ne réintroduit plus le balayage.

## Une lumière commune par grande salle

Le port évaluait chaque portion de 256×256 indépendamment : une torche d'une
portion ne contribuait pas à l'éclairage de la suivante. Le halo s'arrêtait
net à la frontière, formant un raccord horizontal ou vertical qui se déplaçait
avec la caméra. Le script GameMaker `___PixelRender`, notamment
`Lighting_CreateLight`, stocke au contraire les lumières dans les tableaux
`global.Level.Rooms[RoomIndex]`.

La composition reconstruit désormais une liste commune pour chaque salle
logique, en coordonnées relatives à cette salle. Les deux salles d'une
transition par une porte gardent des listes séparées. La lampe de Link et
son scintillement sont partagés ; les copies de la lampe ne s'additionnent
pas à chaque portion. La limite existante de 48 lumières est conservée.

Les grilles sont évaluées en coordonnées de salle, afin que les deux portions
calculent exactement le même sommet à leur frontière. Le cache de couleurs
de v54 reste partagé entre les yeux et tient compte de l'origine de la grille.
Aucun état de jeu ni générateur aléatoire n'est avancé par le dessin.

## Vérification visuelle

Azahar 2126.2, configuration Old 3DS, programme ARM optimisé :

- Un sol uni sans éclairage a servi à vérifier le raccord à une position
  de caméra sur un demi-pixel, sans confondre le décor avec une ligne.
- Le scénario sombre de quatre portions, avec une seule torche près de la
  jonction, a reproduit une coupure horizontale et verticale avec l'ancienne
  méthode. Avec le champ commun, le halo traverse ces deux limites sans
  coupure dans le même scénario.
- Un parcours fait varier la caméra et alterne Native/16:9 et les vues 2D/3D,
  avec le cadre rétro activé. Ce scénario est un contrôle graphique isolé,
  et ne constitue pas un parcours de jouabilité ou de collision.

`DOI_SEAM_PROBE` et `DOI_LIGHT_LOCAL_PROBE` sont des options de diagnostic,
absentes du comportement de la compilation distribuée. Elles utilisent le
dossier de sauvegarde isolé `DOI_AUTOPLAY`.

## Contrôles automatisés et compilation

Les nouveaux tests vérifient les sommets communs sur 1 000 positions de lampe,
les raccords horizontaux et verticaux, la non-duplication des lumières,
la séparation des salles, le plafond de la liste et l'absence de lignes de
balayage dans le cadre. Les tests de v54 couvrant la caméra, le relief et le
cache de couleurs sont conservés.

Dix contrôles ciblés passent sous AddressSanitizer et UndefinedBehaviorSanitizer.
La compilation ARM conserve 64 Kio de pile applicative et refuse un cadre de
fonction dépassant 8 Kio. Les nouveaux champs lumineux utilisent des tableaux
statiques bornés, sans copie de texture ni allocation par image. Le journal
local borné devient `3ds/doi3ds/memory-v55.log`.

La validation sur une Old 3DS physique reste nécessaire pour confirmer le
rendu et la cadence de cette console ; les observations d'émulateur ne sont
pas une mesure du matériel réel.

## Distribution

Les fichiers restent `doi3ds.cia` et `doi3ds.3dsx`, avec le même identifiant
`000400000D013E00`. Le numéro de diffusion est v55 ; le compteur TMD du CIA
est 7, supérieur au 6 du CIA v54. Le QR FBI utilise la référence Git
`3ds-v55` pour télécharger précisément le CIA de cette version.

Résultats de la suite complète : **62 tests réussis** ; navigation de
73 124 cellules, 6 216 escaliers et 6 063 portes sans échec, avec 477 départs
invalides comptés séparément. La prison est couverte par 200 graines,
1 432 modèles, 3 606 cellules et 4 023 visites, avec reprise de sauvegarde.

Dans le scénario graphique mobile, avec une réserve simulée de 7 058 024
octets pour l’audio, le compteur de dessins abandonnés reste à zéro.
Le pic de tampon de commandes observé est de 73,90 %, avec 4 886 quads
et 6 728 octets de pile mesurée. Ces chiffres concernent ce scénario
isolé dans l’émulateur, pas l’ensemble des combats sur console.
