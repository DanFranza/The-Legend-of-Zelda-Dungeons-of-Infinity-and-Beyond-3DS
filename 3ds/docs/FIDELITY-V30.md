# Portage 3DS — coffres, marchands et récompenses v30

Référence : scripts GameMaker `__Treasures`, `oItem`, `oCursed`, `oShop`,
`oShopKeeper`, `__Items` et les plafonds `MaxAttackPointsThatExist` et
`MaxDefensePointsThatExist`.

- **Coffres.** Appuyer sur A face au nord ouvre le coffre. Le couvercle
  bascule immédiatement. Le contenu monte de 8 pixels en 32 images, puis
  reste visible 60 images avant d’être remis ou déposé à proximité si
  l’inventaire est plein. Les coffres de progression sont placés après
  les barrières de section, avec un accès vérifié par le sud. Les petits
  coffres et coffres à clé utilisent
  leurs propres images ; les grands reprennent le décor ouvert de
  GameMaker. Les coffres ouverts restent visibles à leur étage quand on
  revient. Les coffres achetés sont facturés au début de l’ouverture.
  L’effet maudit utilise les 28 images et le son d’origine ; la musique
  se coupe pendant l’apparition.
- **Marchands.** Les 23 portraits ordinaires sont tirés sans répétition
  avant épuisement de la liste, par niveau. Les deux portraits animés
  utilisent leurs deux images. Le marchand général des mines et le
  premier comptoir général de la forteresse ont leur portrait dédié.
  Le portrait reste stable entre visites et au rechargement. Un comptoir
  général épuisé affiche le panneau d’origine.
- **Récompenses.** Les objets uniques encore en vente et les objets au
  sol réservent les variantes correspondantes. Les niveaux d’équipement
  déjà en vente ou au sol entrent dans les plafonds d’attaque et de
  défense des prochains tirages, même si Link n’a pas visité le comptoir.
  Une offre vendue cesse de réserver sa variante. Les limites de
  création du magasin général sont séparées de la disponibilité des
  articles spécialisés. Acheter directement un article ne fait plus
  avancer le délai de réapparition des trésors.

Les anciens fichiers de partie ne sont pas chargés. Lorsqu’une sauvegarde
v30 en remplace une ancienne, le port copie l’ancienne avec le suffixe
`.pre-v30.bak`.

La confirmation d’achat reste sur l’écran inférieur. Le choix des
portraits est déterministe à partir du niveau généré ; l’ordre aléatoire
du jeu GameMaker n’est pas reproduit partie par partie. La pose spécifique
du personnage qui brandit un coffre acheté n’est pas encore reprise.

Les 47 tests automatisés passent. Ils vérifient notamment le délai
de 92 images, le blocage des commandes pendant l’ouverture, la
persistance des coffres, la stabilité des marchands, les réservations
d’une boutique éloignée et les plafonds combinant objets au sol et en
vente. Les 207 coffres à clé rencontrés sur 240 donjons générés ont tous
un emplacement où Link peut se placer devant le coffre. Le démarrage
du fichier final a été vérifié dans Azahar 2126.2. Les scènes modifiées
ont été vérifiées par les tests de jeu, sans validation
visuelle en émulateur ni essai sur console. L’installation d’Azahar ne
dispose pas du micrologiciel audio DSP.

SHA-256 de `doi3ds.3dsx` :
`5aa234572f9083036aa1b2f93a60165e0cfacf6b7ad807c56ce2315af6d1db83`.
