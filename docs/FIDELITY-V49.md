# V49 — passages, vide et étages

La photo montre le type de blocage visé : une entrée peut donner sur une petite île de sol, séparée du reste de la salle par le vide. La photo ne fournit pas la graine de génération ; le test de régression reproduit cette configuration de blocage, sans prétendre reconstruire exactement la partie photographiée.

## Corrections

- Le contrôle des passages intervient sur la salle terminée. Il utilise le masque réel de Link et une recherche à pas de quatre pixels, avec une couche de déplacement par étage et des liaisons correspondant aux escaliers. Il vérifie aussi les accès aux objets et interrupteurs de progression. Les séparations ouvertes des grandes salles utilisent un passage réel, pas systématiquement leur milieu.
- Une traversée coupée par des trous reçoit un chemin de sol limité aux cases nécessaires. Les autres trous sont conservés. Les trous sous un pont restent distincts du tablier.
- Les portes et leurs déplacements automatiques réservent un couloir jusqu’à 80 pixels à l’intérieur de la salle. Les pots, coffres, cristaux et monuments ne doivent pas fermer ce couloir. Un coffre ou un objet de progression déplacé conserve son rôle et son étage ; le nouvel emplacement tient compte des ennemis et des autres passages.
- La découpe d’une porte suit l’épaisseur du contour rencontré à l’entrée. L’ancienne limite fixe pouvait laisser une lèvre de mur invisible derrière son cadre. Les approches décalées utilisent la même marge d’alignement, avec contrôle des collisions sur le déplacement de centrage. Les serrures continuent à demander une clé.
- L’import des murs communs et des barrières conserve la propriété `FloorLevel`, ainsi que l’étage déterminé par l’ancrage quand cette propriété est absente. Les collisions invisibles ne sont plus écrasées dans une seule grille commune aux deux hauteurs.
- La présence de deux étages est déterminée pour l’ensemble du modèle, même lorsqu’un escalier se trouve sur un autre écran de la grande salle. La séparation des sols est maintenue lors des contrôles de chemin.
- Link utilise la couche supérieure pendant toute la volée de marches, comme dans GameMaker. L’étage de départ est mémorisé séparément pour un retour correct si le trajet est interrompu. Les marches et les paliers sont réservés aux déplacements.
- Les parois et barrières supérieures sont redessinées entre les acteurs de l’étage inférieur et ceux de l’étage supérieur. Ce traitement s’applique également pendant le défilement d’écran.
- L’emplacement d’une clé reprend l’étage réel du candidat. Une salle mixte ne force plus toutes les clés sur l’étage supérieur, ce qui pouvait provoquer un placement de secours dans l’escalier.
- Les sites d’assemblage de fragments réservent aussi les positions de leurs deux futurs coffres et de leurs points d’interaction. Un site ne peut plus fermer le couloir d’une porte. Le site, la fusion et les coffres utilisent le même étage ; une interaction depuis l’autre hauteur est refusée. Les récompenses non réclamées et leurs états individuels sont conservés lors de la reprise d’une partie.

Les plans de chemin examinent temporairement les serrures ouvertes, les pots cassés et les blocs colorés abaissés, puis rétablissent ces états. Cela permet de vérifier la géométrie sans ouvrir réellement les mécanismes, dépenser de clé ou effacer les secrets.

## Vérification

`tests/navigation_test.c` vérifie une entrée isolée par des trous, la conservation des autres trous et des serrures, les masques propres à chaque étage, puis les salles générées sur 200 graines par niveau de donjon. Les niveaux fixes du village et des mines gardent leurs contrôles existants. Les escaliers sont parcourus depuis leur palier extérieur dans les deux sens. Les portes ordinaires sont abordées avec cinq décalages, puis le test attend la fin du défilement et du déplacement automatique. Les positions de départ qui correspondent déjà à une collision sont comptées séparément.

Les résultats chiffrés de la dernière exécution figurent dans le journal des tests livré avec la compilation. Les autres tests couvrent notamment les serrures superposées, les objets de quête, les coffres, les prisonniers et la sauvegarde.

Dernière exécution : **50 tests réussis**, dont **73 124 écrans de donjon**, **6 216 traversées d’escaliers** et **6 145 approches de portes**, sans échec. Les 395 positions de départ déjà en collision ont été exclues des parcours de portes et comptées séparément. L’assemblage des fragments est également vérifié avec une interaction depuis le mauvais étage, l’ouverture de chacun des deux coffres et une sauvegarde/reprise entre les récompenses.

La compilation normale `doi3ds.3dsx` contient son RomFS, dont les nouveaux modèles de salles. La présence de ces données et l’absence du pilote de diagnostic ont été vérifiées dans le fichier produit.

## Limites

Le contrôle de générations et les parcours simulés ne constituent pas une preuve sur toutes les graines possibles. La caméra des grandes salles reste celle du portage : des écrans de 224 pixels de hauteur issus de cases GameMaker de 256 pixels. Cette étape ne revendique pas une caméra identique à l’original ni une vérification sur 3DS physique. Le format de sauvegarde reste 36.

Cette version est publiée sur la branche `3DS-port`, avec la compilation complète `doi3ds.3dsx` à la racine du dépôt.
