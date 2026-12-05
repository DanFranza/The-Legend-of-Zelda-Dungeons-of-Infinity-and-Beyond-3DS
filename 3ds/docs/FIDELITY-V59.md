# V59 — icône Triforce

L'icône HOME utilisait encore l'image générique de devkitPro. Le Makefile
sélectionne désormais explicitement `icon.png`. Le script
`tools/build_home_icon.py` adapte le sprite original
`gfx/generated_dungeon/sTriforce_0.png` sur un fond noir, en conservant ses
proportions et son dessin en pixels. Aucune illustration générée n'est utilisée.

Le SMDH contient les deux tailles attendues : 48 × 48 et 24 × 24. Le même
SMDH est intégré au CIA et au 3DSX, avec les indicateurs précédents dont la
prise en charge de la 3D stéréoscopique. Les textures décodées du SMDH sont
contrôlées après compilation, ainsi que leur présence dans les deux fichiers.

L'identifiant de titre reste `000400000D013E00` ; le compteur TMD passe à 11
pour permettre la mise à jour par FBI. Le jeu, ses sauvegardes, sa caméra et
sa mémoire de travail restent ceux de v58. Cette étape porte sur l'icône
du titre, pas sur une bannière animée de l'écran supérieur du menu HOME.
Le binaire ELF recompilé a exactement le même SHA-256 que celui de v58 :
`19fc3fd3af5b655746c247cde5ddfda0ddd68fec74427dc67dc72063b09ec44c`.
Les 70 tests de v58 couvrent donc le même code de jeu ; les vérifications
supplémentaires de cette étape concernent les icônes et les paquets.

Le QR code vise le CIA du tag immuable `3ds-v59`. Les fichiers publiés sont
retéléchargés et comparés par SHA-256 aux fichiers préparés localement.
Le contrôle physique de l'affichage du menu HOME reste à effectuer après
installation sur la console.
