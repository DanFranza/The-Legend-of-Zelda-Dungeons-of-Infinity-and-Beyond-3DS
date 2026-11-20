# V48 — prison rapprochée de GameMaker

La prison a été reprise à partir des scripts décompilés et des données du projet d’origine. Cette étape corrige les cellules et les personnages ; elle ne permet pas encore de qualifier toutes les générations de parfaitement identiques.

## Corrections réalisées

- Chaque cellule possède son propre état. Plusieurs cellules peuvent coexister dans une salle et sur un même écran, sans partager leur personnage, leurs répliques ou leur récompense.
- Les objets imposés par le modèle sont créés avant les cellules optionnelles. Le tirage optionnel de 80 % s’effectue par salle, puis les sites sont mélangés pour l’ensemble de la salle.
- Les sections, orientations, propriétés NoPrisoner et DoorCheckWide sont conservées. Les tests de portes utilisent les masques d’origine : 32 × 24 et 24 × 32 pixels, y compris pour les portes secrètes.
- Les trois variantes existent : cellule occupée, cellule avec passage central, cellule à bloc verrouillé. La variante à clé remplace la serrure de porte correspondante ; une clé est consommée, ou le passe-partout est utilisé. Le bloc disparaît après six images de jeu.
- Les barreaux, les panneaux droits des cellules ouvertes, les bases, les couronnements, les ombres et les origines des sprites proviennent des ressources originales. L’affichage conserve les cellules visibles pendant les transitions.
- Pezo, Justin et la sorcière marchent à 0,25 pixel par image. Les changements de direction utilisent les temporisations 60–160 images. Les autres personnages gardent leurs animations propres. Les vitesses des sprites et leurs limites de collision sont extraites du fichier GameMaker.
- Link doit regarder le personnage et se trouver dans sa zone de conversation. Le dialogue interrompt immédiatement les ennemis.
- La lettre de Pezo, le cadeau unique de Justin et les lectures du devin restent individuels et sont sauvegardés avec les états de cellule.
- Les places réservées aux cellules sont prises en compte pour les ennemis et les objets de progression. Les collisions sont séparées selon l’étage.
- La capacité interne couvre la borne des modèles importés : cinq sites de cellule par case de donjon, soit 320 au maximum.

## Vérifications

Le contrôle sur 240 graines retrouve les 14 identités et les trois types de cellule. Il a rencontré jusqu’à 31 cellules dans une génération et vérifie aussi plusieurs cellules sur un même écran. Les tests ciblés couvrent la lettre, les fortunes, le cadeau unique, les collisions selon l’étage, le bloc à clé, le délai de six images et la sauvegarde.

Le rendu d’une cellule, la marche de Pezo, la collision de Link contre les barreaux et le dialogue de Pezo ont été observés dans Azahar 2126.2. L’ouverture du dialogue a été déclenchée par le pilote de diagnostic utilisant les commandes du moteur ; cela ne valide pas la configuration clavier de l’émulateur. Le diagnostic affichait environ 60 images/s dans cette scène, ce qui ne mesure pas les performances sur une console.

Le résultat de la suite complète figure dans tests.log. La compilation de jeu, sans les commandes de diagnostic, est doi3ds.3dsx ; son RomFS est intégré.

## Ce qui empêche encore d’annoncer une fidélité complète

La caméra originale suit Link à l’intérieur des grandes salles. Le portage gère encore ces salles par écrans et projette leurs cases de 256 pixels sur 224 pixels de hauteur. Les cellules qui traversent une séparation d’écran nécessitent donc encore une validation et une correction avec ce système de caméra ; le contrôle d’une seule scène ne couvre pas ces cas.

Le portage utilise son propre générateur aléatoire. Les règles de sélection de cette étape sont reprises, mais une succession de tirages identique, partie par partie, à celle du moteur GameMaker n’est pas démontrée. Aucun contrôle sur une 3DS physique n’a été effectué.

## Sauvegardes et livraison

Le format de partie passe à 36. Les anciennes parties ne sont pas compatibles, conformément au choix demandé ; les profils sont conservés. Aucune publication GitHub n’est faite pour cette étape.
