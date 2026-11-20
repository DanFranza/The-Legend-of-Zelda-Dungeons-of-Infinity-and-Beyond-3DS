# Portage 3DS — fidélité v27

Cette version reprend le volet récompenses de l’audit v26. Référence :
les scripts GameMaker locaux `__Items`, `__Treasures`, `__Shop`,
`__Coupons` et le script de la pince du projet.

| Élément | Changements v27 |
| --- | --- |
| Coffres ordinaires et grands coffres | Les classes et leurs poids suivent les deux tables d’origine. Les classes déjà possédées ou inéligibles sont écartées selon le contexte. Les plafonds de munitions, la probabilité de malédiction des petits coffres et les délais de réapparition par classe entrent dans le calcul. |
| Fusion de Kinstone | Les quatre couleurs utilisent chacune leur propre table de récompenses. Les variantes et les quantités sont transmises aux cases d’inventaire. |
| Boutiques générales de donjon | Chaque offre est créée avec une variante, une quantité, un prix et un prix sous malédiction. Les offres uniques sont réservées entre comptoirs du même donjon. Le défi de prix s’applique avant l’arrondi à cinq rubis. La sauvegarde conserve les offres et les achats. |
| Achats | Un achat refusé laisse le prix, le stock et le coupon intacts. Le prix d’un coffre est retiré avant que ses éventuels rubis soient crédités. Le Spread Bow ne donne plus de flèches gratuites. |
| Coupons | Les six sprites d’origine, les trois remises et les trois coupons spécialisés sont utilisés. Les coupons se rangent, s’équipent et se dépensent dans leur case. Ils sont disponibles dans les petits coffres et à la pince, et un Pikit peut en voler un. |

Pour utiliser un coupon, sélectionnez sa case dans l’inventaire et
équipez-le. Le prix affiché sur une offre admissible reflète la remise.
Un coupon est débité lorsqu’un achat admissible aboutit.

La v27 exige une nouvelle aventure. Lorsqu’un ancien fichier de partie
est remplacé, le port le copie avec le suffixe `.pre-v27.bak`. Les
temporisations des récompenses et les offres des comptoirs sont sauvegardées
dans le nouveau fichier.

Les sept tables ont été comparées à leur liste GameMaker, classe par classe
et poids par poids. La suite de 47 tests sur Mac couvre notamment le
rechargement des offres, les coupons, les refus de vente, la récupération
après un vol et la génération de 480 donjons. Le test complet de logique
passe également avec les vérifications de mémoire et de comportement indéfini
activées. La compilation 3DS a été vérifiée, ainsi que l’inclusion des
ressources dans le fichier livré. Cette version n’a pas été essayée dans
Azahar ou sur console : la session graphique était verrouillée.

Écarts encore identifiés :

- Les comptoirs généraux restent limités à trois emplacements. Les types
  de boutique spécialisés, leurs emplacements, le dialogue de confirmation
  et certaines règles de concurrence entre récompenses restent à porter.
  La Clé maîtresse reste accessible par un grand coffre du portage en attendant
  le comptoir de trésors de l’original.
- Les coffres à contenu imposé et les butins d’ennemis ne relèvent pas tous
  des nouvelles tables. Les coupons ne tombent pas encore des ennemis.
- Quand une récompense n’entre pas dans le sac, le coffre du port reste
  disponible ; l’original peut déposer l’objet à terre. Il reste à faire
  survivre ces objets aux changements d’écran et à la sauvegarde.
- Les écarts de géométrie, les autres prisonniers et les activités du
  village signalés dans le rapport v26 restent à traiter.

SHA-256 de `doi3ds.3dsx` :
`3fda8014e664aa202b98e3a395f6520fa21e9cc9aa8188994cf74243191eff60`.
