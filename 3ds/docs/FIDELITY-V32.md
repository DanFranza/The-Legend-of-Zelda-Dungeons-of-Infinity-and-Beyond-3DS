# Rejouer l’ordre des marchands GameMaker sur 3DS

Dans GameMaker, le mélange des 23 portraits des marchands généralistes
dépend des tirages de hasard qui l’ont précédé. Le jeu ne publie pas de
graine par partie. La graine du donjon 3DS ne peut donc pas reconstruire
le mélange d’une ancienne partie GameMaker.

1. Sur une copie du jeu GameMaker, appliquez le script
   [record_merchant_order.csx](../tools/record_merchant_order.csx)
   avec UndertaleModCli. Pour la version PortMaster testée à la compilation,
   l’entrée est `assets/game.droid` dans l’archive `zeldadoi.port`.
   Gardez l’original intact et remplacez l’entrée dans **une copie** de
   l’archive. Exemple de commande pour produire le fichier de remplacement :

   ```sh
   UndertaleModCli load game.droid -s record_merchant_order.csx -o copie/game.droid
   ```

   Pour la version PortMaster examinée ici, le fichier
   `gamemaker-enregistreur.patch` fourni avec la compilation évite
   d’installer UndertaleModCli. Exécutez ces commandes dans un dossier
   contenant **une copie** de `zeldadoi.port` et le correctif :

   ```sh
   unzip zeldadoi.port assets/game.droid
   git apply --check gamemaker-enregistreur.patch
   git apply gamemaker-enregistreur.patch
   zip zeldadoi.port assets/game.droid
   ```

   Pour un jeu qui stocke ses données dans `data.win`, utilisez ce nom en
   entrée et en sortie. Le script vérifie les points d’insertion de la version
   et s’arrête s’ils ne correspondent pas.

2. Lancez une nouvelle partie dans cette copie. GameMaker écrit
   `merchant-order-N.txt` pour le profil N dans le dossier des sauvegardes
   (sur PortMaster, `savedata`). Il enregistre la liste mélangée au
   premier marchand de chaque génération, puis les portraits dans leur
   ordre de création. Si vous reprenez la même partie, la copie GameMaker
   ajoute les nouveaux tirages au fichier. Une nouvelle partie sur le même
   profil écrase ce fichier : conservez une copie avant de recommencer.
3. Copiez le fichier sur la carte SD sous le nom
   `/3ds/doi3ds/merchant-order.txt`, puis lancez une **nouvelle partie** sur
   3DS. Le menu Pause indique si un enregistrement a été importé. La
   sauvegarde 3DS le conserve, ainsi que les portraits déjà placés, même
   si le fichier est retiré ou remplacé ensuite. Les sauvegardes des
   versions précédentes ne sont pas lues.

L’ordre correspond aux boutiques généralistes **par ordre de création
dans le niveau**, pas à l’ordre dans lequel Link les visite. Il inclut
le marchand fixe des mines et Justin lorsqu’ils ont été rencontrés
dans la génération d’origine. Si la 3DS a plus de boutiques
généralistes, les suivantes utilisent le reste de la liste mélangée
par GameMaker. Les boutiques peuvent occuper des salles différentes
et avoir d’autres articles. Les niveaux non enregistrés utilisent
le tirage du portage. Un fichier mal formé est refusé en entier.

Les tests couvrent l’ordre importé, la liste de réserve, les
sauvegardes, un décès, Justin, le rejet des fichiers incohérents et
l’indépendance du stock. Le script a été compilé et les deux événements
modifiés ont été relus dans le fichier produit. Aucune capture d’une
partie complète GameMaker n’a encore été validée à l’exécution.
