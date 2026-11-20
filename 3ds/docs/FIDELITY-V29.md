# Portage 3DS — coffres et butins v29

Comparaison avec les scripts GameMaker du projet : `oItem_Step_0`, `__Items`,
`__Dungeon_Draw_SpecialObjs`, `__Enemies`, `__Rupees`, `__Coupons` et
les événements de création des orbes et des sodas.

| Élément | Changements |
| --- | --- |
| Coffre ouvert avec le sac plein | Le coffre est marqué ouvert. Le contenu est posé près de Link, sur le même étage, avec sa variante et sa quantité. Il reste récupérable après avoir quitté la salle. Le délai de réapparition du trésor et la tâche de malédiction ne sont comptés qu’à l’ouverture. |
| Coffres concernés | Coffres ordinaires, grands, fixes, d’autel, de fusion de Kinstone et coffres achetés. Un coffre acheté dont le contenu est déposé reste payé. Les autres achats conservent leur refus et leur remboursement habituels. Les coffres de clé d’objectif gardent leur chemin de progression dédié. |
| Butin des ennemis | Ajout des orbes, sodas et coupons avec les poids GameMaker. Le tirage d’une fée est remplacé par un tirage de pot. Les ennemis les plus petits remplacent certains objets par du butin de pot. Un chronomètre invalide au moment de la mort est lui aussi remplacé. Les montants de rubis des deux plus grandes tailles et les variantes de coupons tiennent compte de la source. |
| Récompenses par provenance | Distinction des quantités et couleurs d’orbes selon le type de coffre ou de boutique. Les récompenses alimentaires des fusions vertes et bleues et les rubis de fusion verte suivent leur provenance. |

La sauvegarde v29 conserve les récompenses non ramassées du niveau et
nécessite une nouvelle aventure. Lorsqu’une ancienne sauvegarde est
remplacée, elle est copiée sous le suffixe `.pre-v29.bak`.

Les 47 tests sur Mac passent. Ils couvrent notamment le ramassage après
avoir libéré une case, la séparation des étages, le rechargement du
contenu exact, l’achat d’un coffre avec le sac plein et les catégories
de butin selon la taille de l’ennemi. La vérification des accès mémoire
et du comportement indéfini passe aussi. Le fichier livré correspond à
la compilation avec ses ressources intégrées et a affiché l’écran titre
dans Azahar 2126.2. Les scènes modifiées
n’ont pas été rejouées dans l’émulateur ; le son y est indisponible, car
le micrologiciel DSP n’est pas installé.

Restent notamment les animations d’ouverture des coffres, les variantes
de marchands et certains détails de concurrence entre le stock d’un
marchand et les récompenses. Les écarts de géométrie, de prisonniers et
d’activités du village du rapport v26 restent ouverts.

SHA-256 de `doi3ds.3dsx` :
`a12c012d3b08564ca603221d00129a0c06ce71e6b7616a8ff458e5d92eda486c`.
