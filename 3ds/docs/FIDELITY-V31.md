# Portage 3DS — pose du coffre acheté v31

Le personnage brandit le coffre acheté pendant que la récompense en sort.
La pose `LinkSpr_HoldingItem` est reconstruite à partir des deux découpes
de `LinkSprites_Construct` pour chacun des neuf personnages et chacune
des quatre couleurs de tunique. Le coffre est placé au même point par
rapport au personnage que dans `HoldUpItem`. La pose n’est pas utilisée
pour un coffre du donjon ni pendant l’apparition de la malédiction.

Les portraits des marchands restent attribués d’après la génération du
donjon : avec la même disposition et le même tirage de départ, on
retrouve les mêmes portraits sur 3DS. Un autre tirage peut les répartir
autrement. GameMaker et le portage ne mélangent pas leur liste au même
moment ni avec le même générateur, et les deux listes ne se
correspondent donc pas boutique par boutique entre les versions.

Les 47 tests passent. Le déroulement d’un achat a été testé, de
l’annulation au retour à la pose normale à la fin de l’ouverture. Les
36 images sont présentes dans le fichier 3DS et le rendu de Link en
tunique bleue a été contrôlé dans une scène de test dans Azahar.
Le format de sauvegarde reste celui de la v30.

SHA-256 de `doi3ds.3dsx` :
`0bea964a25bc6fc6e043821127e580cdc41fc8d10e353cb67af589b1a2587b88`.
