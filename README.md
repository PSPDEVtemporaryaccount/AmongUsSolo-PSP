# AmongUsSolo-PSP

Homebrew PSP solo, developpe en C avec le PSPSDK.

## Version en developpement

**0.5.1** — adaptation de plusieurs comportements visibles et chaînes de scripts de la demo CSO analysee :
- menu principal a quatre choix avec ecran Credits ;
- ecran Pause, avec START pour suspendre/reprendre (le CSO inspecte associait la pause a P clavier) ;
- SELECT lance la reunion d'urgence en jeu ;
- navigation des PNJ entre des destinations associees aux salles ;
- notes d'analyse du conteneur GameMaker dans `Assets/Reference/CSO_ANALYSIS.md` ;
- dossier `Assets/Previews/` pour tes propres images de reference.

La version ne copie pas les ressources proprietaires du CSO. Les visuels du homebrew sont dessines par notre code, et l'audio original n'est pas importe.

## Compilation

Le workflow GitHub Actions compile `EBOOT.PBP` et tente de produire aussi une image ISO/CSO. Les artefacts sont disponibles dans l'onglet Actions. La validite de demarrage d'une image ISO/CSO doit etre confirmee en test PPSSPP.
