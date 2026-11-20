# Portage 3DS v33 — Game Over, ennemis vaincus et portes

- **Mort.** Un coup fatal sans pendentif de résurrection met fin à la partie.
  Le jeu s'arrête, Link tourne et s'effondre avec les images reconstruites
  à partir du personnage et de sa tunique, puis le titre Game Over apparaît.
  Le menu propose une nouvelle aventure, le retour au titre et la sortie
  du jeu. Une nouvelle aventure repart avec le matériel de départ. Comme
  dans GameMaker, reprendre en tente consomme la sauvegarde chargée. La
  résurrection par pendentif fonctionne toujours ; sa longue scène
  d'origine n'est pas portée ici.
- **Salles revisitées.** Le jeu conserve la population initiale des écrans
  visités. Les survivants retournent à leur position de départ ; les
  ennemis vaincus, y compris les sentinelles murales, restent absents.
  Les créatures temporaires émises par un autre ennemi ne sont pas des
  entrées de cette population. L'état des ennemis est remis à zéro au
  changement de niveau et suit une sauvegarde de diagnostic en donjon.
- **Murs et portes.** La vérification du contour suit le gabarit de Link
  sur les trajets depuis les portes et les paliers, à quatre pixels près.
  Elle peut conserver le contour source d'un étage si le second a besoin
  d'un contour de secours. Deux portes superposées peuvent avoir chacune
  leur propre état de verrouillage, dans les deux sens du passage.
  Le pont et la voie en dessous restent séparés.

Le même échantillon qu'en v32 couvre **520 configurations et 19 066 écrans**.
Au niveau 1, **281 écrans sur 548** activent le contour haut importé, contre
55 dans la v32. Le contour de secours reste utilisé quand le modèle projeté
ne donne pas un accès fiable. Ce relevé mesure l'activation du contour,
pas une fidélité graphique au pixel près.

La compilation utilise le nouveau format de sauvegarde 32. Les sauvegardes
de la v32 ou antérieures ne se chargent pas ; une sauvegarde ancienne est
copiée avec le suffixe `.pre-v32.bak` avant d'être remplacée.

La suite de tests couvre notamment la fin de partie en donjon et à
l'extérieur, les trois choix du menu, la résurrection, la persistance
d'un garde vaincu au retour et au chargement, les portes empilées et
le passage sous un pont. Aucun essai de cette compilation sur console
physique.
