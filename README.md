# DaHood Macro

Logiciel Windows maison dédié à **Da Hood** (Roblox) : un seul exécutable portable, sans installation, avec une interface sombre en français et deux macros configurables. Il remplace TGMacro pour ces deux macros.

**Téléchargement :** [dernière version — `DaHoodMacro.exe`](https://github.com/906exe/dahood-macro/releases/latest) (Windows 10/11 x64, portable).

## Lancement

Double-clique sur `DaHoodMacro.exe` (Windows 10/11 x64). Une seule instance peut tourner à la fois. Les macros sont actives dès le lancement (pastille verte « MACROS ACTIVES »). L'icône de l'exécutable et de la fenêtre, comme l'en-tête de l'interface, portent le logo **906**.

## Les deux macros

| Macro | Déclencheur par défaut | Comportement |
| --- | --- | --- |
| **Macro 1 · DAHOOD** | `C` (modifiable) | À chaque appui : tape `.`, attend 200 ms, tape `6`, attend 200 ms, tape `3`. Le `.` et les deux attentes de 200 ms sont fixes. `6` et `3` sont modifiables (clavier uniquement). |
| **Macro 2 · RUN DAHOOD** | `Souris X1` (modifiable) | Tant que le bouton est maintenu : maintient `S` puis `X`. Au relâchement : relâche `X` puis `S`. Seul le bouton d'activation est modifiable ; `S` et `X` sont fixes. |

### Emote Moon Walk (macro 1)

La macro 1 est prévue pour l'emote **Moon Walk** : il faut posséder l'emote ([Moon Walk — catalogue Roblox](https://www.roblox.com/fr/catalog/79127989560307/Moon-Walk)) et que la touche `6` corresponde au numéro de l'emote. Si l'emote est placée sur un autre numéro, clique sur la puce `6` et appuie sur la touche correspondante.

### Indicateurs en cours

- Pendant la séquence de la macro 1 : le badge de la carte 1 affiche « MACRO 1 EN COURS » et le pied « Macro 1 en cours… ».
- Tant que le bouton de la macro 2 est maintenu : le badge de la carte 2 affiche « MACRO 2 EN COURS » et le pied « Macro 2 en cours… (S + X maintenus) ».

- Le déclencheur de la macro 1 peut être n'importe quelle touche du clavier ou un bouton de souris (gauche, droit, milieu, X1, X2). Le déclencheur de la macro 2 est lui aussi modifiable (clavier ou souris).
- Les déclencheurs ne sont jamais bloqués : la touche continue d'arriver à l'application au premier plan.
- Un appui de souris sur la fenêtre du programme (hors capture d'une touche) est un clic d'interface : il n'active aucune macro. Le relâchement d'un bouton est toujours transmis, même si le curseur termine sur la fenêtre.
- Les événements synthétiques (envoyés par le programme ou un autre outil) sont ignorés par les hooks.

## Changer une touche

1. Clique sur la puce à modifier (déclencheur, `6` ou `3`).
2. Appuie sur la nouvelle touche ou le bouton de souris. `Échap` annule.
3. Refusés sans rien changer : `Fin` (réservée à la panique), une touche déjà utilisée par l'autre macro, et la souris pour `6`/`3` (touches clavier uniquement).

La configuration est enregistrée immédiatement dans `dahood_macro.ini`, à côté de l'exécutable.

## Pause et panique

- **`Fin`** (touche Fin du clavier) : met les macros en pause et relâche immédiatement `S`/`X`. La pastille passe en orange « MACROS EN PAUSE ».
- **Clic sur la pastille** : bascule entre actif et pause.
- Le relâchement de `S` et `X` (`X↑` puis `S↑`) est toujours émis : relâchement, pause, panique, changement de configuration, entrée en capture ou fermeture du programme.

## Configuration (`dahood_macro.ini`)

Fichier texte créé à côté de l'exécutable, quatre lignes :

```ini
trigger_once=67
once_key1=54
once_key2=51
trigger_hold=256
```

Les valeurs sont des codes de touches : code virtuel Windows pour le clavier (`C` = 67, `6` = 54, `3` = 51, etc.) et `256` = Souris X1, `257` = X2, `258` = gauche, `259` = droit, `260` = milieu. Une ligne absente, inconnue ou invalide est ignorée et remplacée par la valeur par défaut (`C`, `6`, `3`, `Souris X1`).

## Compiler et tester

Prérequis : MinGW-w64 (g++ 16.2, `mingw32-make`, `windres`).

```powershell
.\build.bat              # compile DaHoodMacro.exe (build.bat --no-pause pour la CI)
mingw32-make             # équivalent via Makefile
mingw32-make test        # tests unitaires (tests\run_tests.exe)
mingw32-make smoke       # ou : powershell -NoProfile -ExecutionPolicy Bypass -File tests\smoke_test.ps1
```

Les ressources (`src\app.rc`, `assets\logo.ico`) sont compilées avec `windres` (fourni avec MinGW-w64) pour intégrer l'icône 906 et les informations de version à l'exécutable.

Le smoke test compile un build de test (`-DDH_TEST_ALLOW_INJECTED`) qui ne traite que les entrées injectées (il reste insensible aux frappes et clics réels), journalise les touches injectées avec `tests\key_logger.exe` et vérifie l'ordre, les délais (`. → 200 ms → 6 → 200 ms → 3`) et la panique `Fin` pendant un maintien. Il écrit deux captures : `tests\smoke_ui_hold.png` (pendant le maintien, « Macro 2 en cours ») et `tests\smoke_ui.png` (en pause après la panique). Si la session de bureau n'est pas accessible (poste verrouillé ou bureau sécurisé), le smoke test affiche `SKIP` et s'arrête sans échouer (ni injection ni capture possibles).

## Avertissement

Automatiser des entrées dans Roblox peut aller à l'encontre des conditions d'utilisation de Roblox. Cet outil reste strictement externe (hooks clavier/souris + `SendInput`), sans injection ni modification du jeu. Utilise-le à tes risques.
