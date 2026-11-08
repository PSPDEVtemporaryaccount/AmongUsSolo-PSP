# Analyse de la demo CSO — notes de developpement

Cette fiche documente l'inspection locale du fichier `Among Us.cso` fourni pour analyse. Elle ne contient ni les ressources graphiques/audio extraites, ni le code compile du jeu tiers.

## Conteneur inspecte

- Format : CSO v1 (image disque PSP compressee)
- Taille du fichier fourni : environ 7,2 Mio
- Taille de l'image decompressee : 119 650 304 octets
- SHA-256 du CSO inspecte : `dbf25a6b4ddcb21636ba88ec36282749cb204b9ca649ed0665e647b442938179`

## Fichiers remarquables reperes dans l'image

- `PSP_GAME/USRDIR/games/game.psp` — 5 307 564 octets
- `PSP_GAME/SYSDIR/EBOOT.BIN` — 1 856 752 octets
- `PSP_GAME/USRDIR/games/game.ini` — configuration du jeu
- Deux fichiers audio `.at3`
- Images de presentation PSP (`ICON1.PNG`, `PIC1.PNG`)

Le fichier `game.psp` commence par une signature de conteneur GameMaker `FORM...GEN8`. Des etiquettes de sections et noms de ressources sont visibles, notamment `SPRT`, `BSCPT`, `OBJTX`, `ROOM`, `FONT` et `TPAG`. Les scripts sont compiles : cette inspection ne reconstitue pas le projet GameMaker original.

## Ce que nous reutilisons dans notre homebrew

Nous utilisons ces observations comme **references techniques**, pas comme extraction/copier-coller du contenu du jeu tiers :

- organisation du jeu autour de salles, objets, sprites et scripts ;
- idee d'une navigation de PNJ par destinations de salles ;
- separation entre ressources, logique de jeu et interfaces ;
- inventaire des salles et points d'interet a reconstruire avec nos propres graphismes.

La version 0.5.0 commence cette adaptation avec des destinations de salles pour les PNJ dans `main.c`.

## Limites et provenance

Le CSO est un binaire distribue par un autre createur. Nous ne publions pas ici ses sprites, sons, scripts compiles, executable ou autres ressources extraites. Les elements graphiques et audio de notre projet doivent etre crees pour ce depot ou ajoutes avec une autorisation/licence compatible.

Pour ajouter tes propres captures de reference, utilise `Assets/Previews/`.
