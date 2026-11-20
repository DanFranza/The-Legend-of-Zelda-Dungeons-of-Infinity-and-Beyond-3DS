# Portage 3DS — fidélité v26

Référence : version GameMaker extraite du paquet épinglé dans le projet. Le
rapport d’audit du 13 novembre 2026 conserve les références GML et les preuves
REA du point de départ. Cette passe utilise les scripts et les données
GameMaker locaux pour les changements de logique et d’assets.

| Audit | Mise en œuvre v26 | Différence encore connue |
| --- | --- | --- |
| D01 | Plan stable par donjon et modèle partagé entre les écrans d’une même salle. Préférence aux modèles compatibles inutilisés. | La liste GameMaker est consommée par classe et sous-classe entre les niveaux, y compris lors des essais rejetés. Le port reconstitue son plan local à partir de la graine. |
| D02–D03 | Les salles de section peuvent conserver le contour importé après vérification. En secours, le port choisit un chemin qui modifie le moins de cases possible. Les décors ne dépendent plus des coordonnées arbitraires de Link à l’arrivée. | Les corrections d’accès et la projection de certains éléments sur 16 pixels restent nécessaires dans des salles. Les tests ne certifient pas une reproduction pixel par pixel. |
| D04–D05 | Les blocs de pics utilisent les pistes et orientations des modèles. Les rouleaux occupent un couloir vérifié, rebondissent dans ses limites et respectent un plafond par niveau. | Les pistes sont limitées à l’écran courant ; les conflits et l’ordre des placements ne reproduisent pas tous les cas de `UsedSpaceConflict`. |
| E01 | Barres Guru, quatre flammes, couleurs et faiblesses élémentaires, disparition des flammes sauvegardée. | Le rendu lumineux et certaines positions de génération restent adaptés. |
| E02–E06 | Facteurs de taille pour les Poe, esquive des squelettes selon la distance à la lame, effets Kyameron, eau sous les ponts et secousse aux impacts d’Armos. | Les masques et le rendu de plusieurs animations restent à comparer en jeu. |
| I01–I03 | Spread Bow : une munition pour trois flèches ; transaction de boutique atomique. Bombos : coût, spirales et explosions. 52 aliments et source jouable des œufs dorés. | Certaines animations, la pose de Link et les réactions particulières aux explosions ne sont pas à l’identique. |
| I04 | Poudre directionnelle, coût de trois points de magie, son et sprites d’origine, réveil de l’arbre et transformation des ennemis admissibles sur le bon étage. | Le masque et la cadence de contact sont approchés. L’animation de transformation de l’arbre n’est pas complète. |
| I05–I06 | Prix des aliments par groupe et bon sens d’utilisation des chargeurs de baguette. | Il reste à reproduire les tables pondérées de récompenses et leurs limites, ainsi que la distribution de certains chargeurs. |
| V01–V03 | Lettre de Pezo, remise et lecture à Doris, récompense unique ; poules à leurs emplacements d’origine ; pauses variables des villageois mobiles. | Les autres prisonniers, variantes de cellule et étapes animées de la scène de Doris ne sont pas toutes présentes. Échecs, Zerberk et Pitfall restent à porter. |
| U01–U03 | Les ennemis ne peuvent plus marcher au-delà de la limite du sol supérieur ; les décors solides de l’autre étage ne bloquent plus le passage. | Le relief extérieur du village conserve ses connexions adaptées. L’inventaire mêle encore cases individuelles et compteurs pour certains objets. |

La version 26 exige une nouvelle aventure. Une sauvegarde antérieure est
copiée dans un fichier `.pre-v26.bak` avant son remplacement.

Vérifications : 47 tests réussis sur Mac, génération de 480 donjons sur les
niveaux 1 à 12 avec rechargement de leurs salles, et cas de progression,
de collision, de combat, de sauvegarde et de village. Le test de logique
complet passe aussi avec les vérifications de mémoire et de comportement
indéfini activées (AddressSanitizer et UndefinedBehaviorSanitizer).

La compilation ARM standard démarre dans Azahar 2126.2. Une compilation de
diagnostic du même moteur y rejoue la graine 49 jusqu’au niveau 2 en
1 258 images de jeu : six changements d’écran, un coup d’épée, deux coups
reçus et aucun décès. Ce scénario commence dans le château et ne couvre
qu’un trajet du premier niveau. Le son n’a pas pu y être écouté faute de
micrologiciel DSP. Aucun parcours complet sur console physique.

SHA-256 de la version jouable `doi3ds.3dsx` :
`1fd231a6da9aadcabae9377709faa1acf3abe8b21a16b6bda2149e968219fe62`.
