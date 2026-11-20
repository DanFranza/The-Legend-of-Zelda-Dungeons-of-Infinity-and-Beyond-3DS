# Portage 3DS — boutiques et trésors v28

Référence : les plans GameMaker locaux (`data_r`, `data_d`) et leurs
scripts de boutique, de trésor et de passage dans les maisons.

| Élément | Changements v28 |
| --- | --- |
| Village rebelle, niveau 6 | Cinq magasins : alimentation, armes, potions, trésors et magie. Les comptoirs reprennent les positions et les largeurs des plans. |
| Ville minière, niveau 10 | Trois magasins : bombes, potions et alimentation. Leurs façades sont reconstruites avec les tuiles d’origine. Les portes relient les bâtiments aux salles isolées du plan ; le retour fonctionne aussi après avoir rechargé une partie dans un magasin. |
| Stock et achats | Le nombre de places découle de la largeur du comptoir, jusqu’à six offres par comptoir. Les magasins spécialisés utilisent leurs tables et règles distinctes. Le prix et l’objet sont présentés avant confirmation ; annuler ne modifie rien. |
| Équipement | La Clé maîtresse se trouve chez le marchand de trésors et ouvre les serrures ordinaires. La Perle de lune bascule les grilles colorées à l’approche et affiche leur couleur active. |
| Coffres | Les cinq coffres royaux donnent des rubis. Les mines conservent cinq coffres de rubis, deux de bombes, deux de gemmes et deux grands coffres. Les coffres imposés sans récompense fixe gardent un tirage. Chaque coffre a son propre état d’ouverture, y compris entre deux visites et dans la sauvegarde. |

Dans un magasin, placez-vous devant une offre, face au comptoir, puis
appuyez sur A. Le prix et la quantité s’affichent sur l’écran inférieur.
Dans les mines, utilisez A devant la façade pour entrer, puis A face
au sud à la sortie. Les anciens fichiers de partie ne sont pas lus. Le
port sauvegarde le fichier d’une génération précédente sous le suffixe
`.pre-v28.bak` avant de l’écraser.

Écarts connus : la 3DS présente la confirmation sur son écran inférieur
et utilise une transition directe pour les magasins des mines. Certains
magasins généraux qui n’ont pas de modèle compatible gardent trois
offres de secours. Les variantes de marchands génériques, le détail
des dialogues commerciaux et les animations d’ouverture des portes et
des grands coffres restent à rapprocher. Les objets refusés par un sac
plein ne sont pas déposés au sol ; le coffre reste disponible. Les écarts
de géométrie, de prisonniers et d’activités du rapport v26 restent ouverts.

Vérification : les 47 tests sur Mac passent, dont l’accès aux huit boutiques
depuis leurs entrées, le retour des trois magasins des mines sur le bon
étage après sauvegarde, l’annulation et la confirmation d’achat, et le
rechargement des cinq coffres royaux. Le test de logique complet passe
aussi avec AddressSanitizer et UndefinedBehaviorSanitizer. La compilation
livrée a affiché l’écran titre dans Azahar 2126.2. Les niveaux 6 et 10
ont été vérifiés par les tests de logique ; ils n’ont pas été rejoués
dans l’émulateur. Le micrologiciel DSP manque dans cette installation.

SHA-256 de `doi3ds.3dsx` :
`23de4dc5ac94701dd25d40bdbb868e0cdb6f43f1d423ce3310285f7f66cbab6e`.
