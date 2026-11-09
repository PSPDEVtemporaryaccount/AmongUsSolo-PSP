# Analyse de la demo CSO — notes de developpement

Cette fiche documente l'inspection technique du fichier `Among Us.cso` fourni pour analyse. Le contenu executable et les ressources graphiques/audio tiers ne sont pas inclus dans le depot.

## Conteneur inspecte

- Format : CSO v1 (image disque PSP compressee)
- Taille du CSO : 7 509 509 octets
- Taille de l'image decompressee : 119 650 304 octets
- SHA-256 : `dbf25a6b4ddcb21636ba88ec36282749cb204b9ca649ed0665e647b442938179`

## Structure de l'image

Fichiers identifies dans l'ISO :
- `PSP_GAME/USRDIR/games/game.psp` — 5 307 564 octets, conteneur de donnees GameMaker (`FORM...GEN8`)
- `PSP_GAME/SYSDIR/EBOOT.BIN` — 1 856 752 octets
- `PSP_GAME/USRDIR/games/game.ini` — 421 octets, configuration clavier et sauvegarde
- `PSP_GAME/USRDIR/1E73D1745B.at3` — 2 844 412 octets
- `PSP_GAME/USRDIR/51D5E2A84D.at3` — 1 392 124 octets
- `ICON0.PNG`, `ICON1.PNG`, `PIC1.PNG` — visuels d'interface PSP

Le conteneur GameMaker comprend des sections comme `SPRT`, `BSCPT`, `OBJTX`, `ROOM`, `FONT` et `TPAG`. L'extraction des chaines de caracteres revele notamment des scripts de navigation de salles, des collisions avec objets/murs, une interaction X a proximite d'objets, une pause, une navigation du menu et une option Credits. Le jeu de reference utilise des touches clavier W/A/S/D pour bouger, X pour interagir et P pour pause dans sa configuration documentee.

## Adaptations faites dans notre 0.5.1

- **Menu principal** : quatre choix — Jouer, Parametres, Credits, Quitter — avec ecran Credits homebrew.
- **Pause** : START ouvre un ecran pause; START ou X reprend, O retourne au menu.
- **Reunion d'urgence** : SELECT lance la reunion en jeu, afin de ne plus confondre pause et reunion.
- **Navigation PNJ** : les equipiers ont des destinations de salle, de maniere economique pour la PSP.
- **Interactions** : le systeme de proximite des terminaux de taches est conserve et relie au mini-jeu.

Ces changements sont des recreations de comportement, pas une reconstitution de code source GameMaker. Le systeme complet de transition entre les nombreuses rooms et l'audio du CSO n'a pas encore ete implemente; les pistes audio tierces ne sont pas copiees dans le depot.

## Limites et provenance

Le CSO est un binaire distribue par un autre createur. Le depot ne redistribue pas ses sprites, sons, scripts compiles, executable ni autres ressources extraites. Les graphismes et sons pour le homebrew doivent etre crees pour le projet ou ajoutes avec une licence/autorisation compatible.

Les captures de reference que tu fournis peuvent etre ajoutees dans `Assets/Previews/`.
