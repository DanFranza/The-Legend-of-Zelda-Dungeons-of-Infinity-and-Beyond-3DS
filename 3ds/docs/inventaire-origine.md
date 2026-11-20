# Inventaire du jeu d’origine : règles relevées

Source principale : `.build/dump/gml_GlobalScript___Inventory.gml`, fonctions `Inventory_InitData`, `Inventory_CalculateSlotIndexes`, `Inventory_Add`, `Inventory_CanAdd`, `Inventory_FindEmptySlot`, `Inventory_TransferGems`, `Inventory_DeleteSlot`, `Inventory_Defrag` et `Inventory_MaxSlots`. Les noms d’énumération ont été perdus à la décompilation ; les valeurs numériques non identifiées ci-dessous ne doivent pas être interprétées sans vérification.

## Dimensions et capacité

| Niveau du sac (`Index`) | Colonnes | Cases principales actives | Cases ordinaires disponibles |
| --- | ---: | ---: | ---: |
| 0, configuration normale | 7 | 14 | 7 |
| 0, `StartingGear == 2` | 8 | 16 | 8 |
| 1 | 6 | 18 | 12 |
| 2 | 6 | 24 | 18 |

La première rangée est réservée : les trois dernières cases reçoivent respectivement le carquois, le sac de bombes et le sac de gemmes. Les objets ordinaires sont placés à partir du début de la deuxième rangée et avant `Inventory_MaxSlots()`. Les quatre rangées principales ont des indices calculés à partir du nombre de colonnes, même lorsque seules deux ou trois rangées sont actives. L’index du sac est borné de 0 à 2 pour le calcul des rangées. Les six cases 32 à 37 forment trois rangées de deux cases dédiées aux gemmes.

À l’amélioration du sac, les cases réservées sont recalculées et leurs contenus replacés ; la sélection est décalée pour rester sur la même rangée logique. `StartingGear == 2` est le bonus de sac de départ : il donne huit colonnes au niveau 0, puis les améliorations utilisent la disposition normale.

## Ajout, empilement et retrait

Chaque case stocke `ItemClass`, `ItemIndex`, `Amount` et `Enabled`. Une case vide a les valeurs -1, -1, 0 et true. La recherche d’une case vide commence à la deuxième rangée et avance dans l’ordre des indices, jusqu’à la limite active. Si aucune case admissible n’existe, l’ajout est refusé.

`Inventory_CanAdd` réutilise la case de même classe et variante pour les types 1, 3 et 4 ; pour le type 2, il réutilise la case de même classe, quelle que soit la variante. Le type 5 utilise une case vide. Il faut conserver ces règles par type, sans supposer que toutes les variantes s’empilent de la même façon. Les quantités des types 3 et 5 sont bornées par `Inventory_MaxAmount` et une quantité devenue nulle libère la case. Les plafonds relevés sont 40 ou 80 flèches selon le carquois, 8 ou 16 bombes selon leur sac, 16 charges pour les baguettes (classe 39), et 99 par défaut.

Supprimer une case efface son contenu et, si elle était équipée, déséquipe l’objet. Déplacer une case équipée déplace également l’indice équipé. La fonction de rangement compacte les cases ordinaires et, séparément, celles des gemmes.

## Gemmes et contenants

Les classes 14 et 23 utilisent en priorité une case libre parmi les six cases de gemmes si le sac de gemmes est possédé ; si aucune n’est libre, la recherche retombe sur les cases ordinaires. Lors de l’acquisition du sac, les gemmes présentes dans les cases ordinaires y sont transférées tant qu’il reste de la place. L’acquisition du carquois ou du sac de bombes conserve le stock de munitions et modifie sa représentation ; le cas des bombes équipées est explicitement réaffecté à la case réservée.

## État du portage 3DS

- La grille utilise les dimensions d’origine. Les achats, coffres et récompenses qui réservent une case distinguent les variantes, les piles et les bouteilles. L’option de défi qui réduit la capacité reste appliquée.
- Le rangement à l’ouverture de la grille et à l’amélioration du sac préserve la case équipée et les références des objets volés. La case équipée est enregistrée dans la sauvegarde. Un repas équipé depuis sa case est utilisé précisément ; une sélection par le raccourci de cycle conserve le choix automatique.
- **Déposer** place une case d’objet physique au sol dans la salle courante. Le ramassage conserve la variante, la quantité et les charges. Si aucune position ne convient ou si le sol n’a plus de place, l’inventaire ne change pas. À l’ouverture du menu, les objets des anciens compteurs déjà affichables sont inscrits dans les cases libres et deviennent déposables. Les objets de quête et les contenants restent protégés.
- L’échange des gemmes 4 et 6 chez Zora donne le sac de gemmes. Sélectionner le sac en première rangée, puis appuyer à droite, ouvre les six cases. Les gemmes identifiées et le stock de fragments de kinstone s’y rangent en priorité. Avant le sac, les gemmes et les fragments occupent des cases ordinaires. Une pile existante peut grandir même à capacité maximale. Après l’acquisition, le surplus peut encore occuper des cases ordinaires. Zora vérifie la place après déduction de la paire, avant de valider l’échange.
- La grille se rouvre sur la dernière case consultée pendant la partie. La touche d’objet équipe directement la case surlignée, avec un repère sur la case équipée. Le panneau de gemmes revient à la rangée correspondante de la grille et saute les cases désactivées.
- Le menu choisit la première action disponible, dans l’ordre Équiper, Utiliser, Déposer, Info. Utiliser une bague laisse son menu ouvert pour une utilisation répétée.
- **Utiliser** permet de prendre une bombe en main depuis la grille, puis de la lancer avec la touche d’action. Le raccourci d’objet conserve la pose directe. Les Pikit tirent maintenant parmi les cases admissibles des objets utilisables, avec un secours pour les objets encore stockés par catégorie.

Les anciens compteurs restent synchronisés pour les systèmes qui s’en servent, et les pièces déposées suivent la durée de vie de la salle. Les nouveaux fragments de kinstone se distinguent par les quatre couleurs d’origine. Le stock ancien sans couleur reste identifié comme tel et n’est pas redistribué arbitrairement. Un ennemi peut aussi lâcher un fragment coloré. Dans certains donjons, approchez-vous d’une moitié flottante et appuyez sur **A**. Choisissez **Yes** pour dépenser exactement un fragment de la même couleur et faire apparaître deux coffres. Chaque coffre s’ouvre et se sauvegarde séparément ; un coffre qui contient un objet sans place dans le sac reste fermé. Le portage reprend les emplacements disponibles dans ses modèles de salle et les familles de récompenses de l’original, avec une animation raccourcie et des substitutions pour les objets indisponibles. Le rendu et la prise en main n’ont pas été comparés sur console ou émulateur.

Le sac à trésors (classe 15) correspond au sac à gemmes du portage, pas à un sac consommable. Il réserve six cases aux gemmes et fragments. Les 27 sodas (classe 35) ont leurs visuels et noms d’origine, s’empilent par parfum et rendent trois cœurs par canette. La machine de la salle d’arcade en vend pour 15 rubis, après confirmation.
