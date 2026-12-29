# DaHood Macro — Design

Date : 2026-12-28 (révision v1.1 : 2026-12-29)
Statut : approuvé (approche A — C++ natif Win32)
Projet : dossier local `DaHood Macro`

## Révision v1.1 (2026-12-29)

- Attente entre `6` et `3` portée de 200 ms à 300 ms (celle entre `.` et `6` reste à 200 ms).
- Logo **906** : icône de l'application et de la fenêtre (`assets/logo.ico`, `src/app.rc`) + logo dessiné dans l'en-tête ; version affichée `v1.1`.
- Indicateurs actifs : la carte 1 affiche « MACRO 1 EN COURS » pendant la séquence, la carte 2 affiche « MACRO 2 EN COURS » tant que le bouton est maintenu, et le pied affiche « Macro 1 en cours… » / « Macro 2 en cours… (S + X maintenus) ».
- La macro 1 est prévue pour l'emote **Moon Walk** : l'emote doit être possédée et la touche `6` correspond à son numéro (modifiable).
- Le build de smoke test (`-DDH_TEST_ALLOW_INJECTED`) utilise un mutex d'instance unique distinct pour pouvoir tourner à côté de l'application normale.

## Intention

Remplacer TGMacro par notre propre petit logiciel Windows dédié à Da Hood : deux macros prêtes à l'emploi, dont les touches clés sont modifiables directement dans l'interface, sans installation ni dépendance.

## Objectifs

1. **Macro 1 — « dahood » (Une fois à l'appui)**
   - Déclencheur par défaut : `C` (modifiable, clavier ou bouton souris).
   - À chaque appui physique (une seule fois, même si la touche reste enfoncée ou que la séquence tourne déjà) :
     taper `.` (fixe) → attendre 200 ms → taper la touche 1 (défaut `6`, modifiable, clavier seulement ; numéro de l'emote Moon Walk) → attendre 300 ms → taper la touche 2 (défaut `3`, modifiable, clavier seulement).
   - Le `.` et les deux attentes (200 ms puis 300 ms) ne sont pas modifiables dans cette version.
   - L'emote **Moon Walk** doit être possédée pour que la séquence produise son effet en jeu.
2. **Macro 2 — « run dahood » (Tant que maintenu / Hold)**
   - Activation par défaut : `XButton1` (bouton latéral souris, modifiable, clavier ou bouton souris).
   - Tant que maintenu : `S` puis `X` maintenus ; au relâchement : `X` puis `S` relâchés. `S` et `X` fixes ; seul le bouton d'activation est modifiable.
3. Interface sombre en français, dessinée à la main (GDI), un seul `.exe` portable.
4. Réglages persistants dans `dahood_macro.ini` à côté de l'exe.
5. Filet de sécurité : touche `Fin` = panique (relâche tout, annule la séquence en cours, met les macros en pause) ; clic sur la pastille d'état pour activer/mettre en pause ; à la fermeture, tout est relâché.

## Non-objectifs

- Pas de généraliste façon TGMacro : pas d'édition libre d'actions, pas d'autres boucles que « une fois à l'appui » et « tant que maintenu », pas de profils multiples.
- Pas d'injection dans Roblox, pas de lecture mémoire, pas de contournement d'anti-cheat.
- Pas de restriction à la fenêtre Roblox : les déclencheurs sont globaux tant que les macros sont actives.
- Pas d'interface anglaise, pas de mode clair.

## Anti-objectifs (échecs)

- Une touche `S` ou `X` qui reste coincée après relâchement, pause, changement de réglage ou fermeture.
- Un déclenchement multiple quand on garde la touche appuyée (auto-repeat clavier).
- Une macro qui se déclenche pendant la capture d'une nouvelle touche, ou qui capture ses propres touches injectées.
- Un fichier de config corrompu qui empêche le logiciel de démarrer.

## Contraintes

- Windows 10/11 x64 ; C++17 ; MinGW-w64 g++ 16.2 ; liaison statique ; aucun runtime externe, aucun réseau.
- Les touches de déclenchement ne sont pas bloquées : elles continuent d'atteindre l'application au premier plan.
- `Fin` est réservée : refusée comme déclencheur. `Échap` annule la capture.
- Sortie clavier par `SendInput` (scancode + VK) ; les événements injectés sont ignorés par nos hooks (`LLKHF_INJECTED` / `LLMHF_INJECTED`).
- Une seule instance à la fois.

## Approches envisagées

- **A. C++ natif Win32 (choisie)** : `.exe` unique de petite taille, UI sombre dessinée en GDI, hooks bas niveau + `SendInput`. Aucune installation. Coût : UI à coder à la main.
- **B. C# WinForms (.NET 10)** : UI plus rapide à écrire, mais `.exe` plus lourd et dépendant du runtime .NET.
- **C. AutoHotkey** : très court, mais pas un vrai logiciel maison, AHK non installé, faux positifs antivirus fréquents.

## Conception

### Modules

| Fichier | Rôle |
|---|---|
| `src/macro_core.h/.cpp` | Modèle de touches et de config, valeurs par défaut, validation, noms d'affichage, séquence « once » et actions « hold », texte de config, application d'une touche capturée. Sans Win32. |
| `src/macro_engine.h/.cpp` | Machine à états déterministe : macro « once » (horloge injectée, `tick(nowMs)`) et macro « hold » ; dépend d'un `IInputSink` injecté. Sans Win32. |
| `src/config_io.h/.cpp` | Lecture/écriture de `dahood_macro.ini`. |
| `src/win_input.h/.cpp` | `SendInputSink` (envoi clavier via `SendInput`) et correspondance messages souris → touches. |
| `src/app_win32.cpp` | Fenêtre, hooks clavier/souris bas niveau, capture de touche, timer 10 ms, UI GDI, `wWinMain`. |
| `src/app.rc`, `assets/logo.ico` | Ressources Windows : icône 906 (16 à 256 px) et informations de version (1.1.0). |
| `tests/` | Mini framework de test, tests unitaires core / config_io / win_input / engine, logger clavier et smoke test PowerShell. |

### Modèle de touches

- Code clavier = code virtuel Windows (`0x08`–`0xFE`).
- Boutons souris synthétiques : `kMouseX1=0x100`, `kMouseX2=0x101`, `kMouseLeft=0x102`, `kMouseRight=0x103`, `kMouseMiddle=0x104`.
- Constantes : `.` fixe = `0xBE`, attente avant la 1re touche = 200 ms, attente avant la 2e touche = 300 ms, hold = `S` puis `X`, panique = `Fin` (`0x23`), annulation capture = `Échap` (`0x1B`).
- `Config { triggerOnce='C', onceKey1='6', onceKey2='3', triggerHold=kMouseX1 }`.
- Format INI (nombres décimaux, 4 lignes, saut de ligne final) :
  ```
  trigger_once=67
  once_key1=54
  once_key2=51
  trigger_hold=256
  ```

### Moteur

- `onKeyDown(key, nowMs)` / `onKeyUp(key)` reçoivent les entrées physiques (non injectées), déclencheurs confondus.
- **Once** : un front montant du déclencheur (suit l'état appuyé/relâché pour ignorer l'auto-repeat et les appuis pendant la séquence) démarre la séquence. `tick(now)` exécute les tapes dus ; les attentes (200 ms puis 300 ms) sont planifiées par `onceWakeAt`. La séquence se termine après la tape de la 2e touche (t = 500 ms).
- **Hold** : front montant → `S↓`, `X↓` ; front descendant → `X↑`, `S↑`. Auto-repeat ignoré.
- `setEnabled(false)`, `releaseAll()`, `setConfig(...)` et la fermeture relâchent d'abord la macro 2 si active et annulent la macro 1. Désactivé, le moteur ignore tout (mais continue de suivre les fronts).
- Un timer de 10 ms appelle `tick(GetTickCount64())` et rafraîchit l'état affiché.

### Hooks et capture

- `WH_KEYBOARD_LL` et `WH_MOUSE_LL` installés sur le thread principal, retirés à la fermeture ; événements injectés ignorés (sauf build de test dédié `-DDH_TEST_ALLOW_INJECTED`).
- Souris : gauche/droite/milieu/X1/X2 reconnus (down/up). Pour X1/X2 en hook bas niveau, le bouton est dans `HIWORD(mouseData)`.
- Un clic souris sur notre propre fenêtre n'est pas transmis au moteur (hors capture).
- Mode capture : le prochain appui physique (clavier ou bouton souris pour un déclencheur ; clavier seulement pour `6`/`3`) remplace la touche. `Échap` annule. La capture ne transmet rien au moteur et `releaseAll()` est appelé en entrant. `Fin` et une touche déjà utilisée par l'autre déclencheur sont refusées avec un message.
- Les hooks ne bloquent jamais l'événement (`CallNextHookEx`).
- `Fin` hors capture : met en pause (`setEnabled(false)`), ce qui relâche tout.

### Interface (client 640 × 620 px logiques, mis à l'échelle DPI, double buffer GDI, police Bahnschrift avec repli)

- En-tête : logo **906** (pastille rouge arrondie, texte blanc) + « DAHOOD » (rouge) + « MACRO » (gris) + « v1.1 » ; pastille cliquable à droite « ● MACROS ACTIVES » / « ● MACROS EN PAUSE ». L'icône de la fenêtre et de l'exécutable est le logo 906 (`LoadImageW` sur la ressource `ICON` 101).
- Carte 1 « MACRO 1 · DAHOOD », badge « UNE FOIS À L'APPUI » (devient vert « MACRO 1 EN COURS » pendant la séquence) :
  - Déclencheur : bouton-pastille `[ C ]` cliquable.
  - Séquence : `[ . ]  →  200 ms  →  [ 6 ]  →  300 ms  →  [ 3 ]` ; `6` et `3` cliquables, `.` grisé et non cliquable.
  - Aide : « Touches 6 et 3 modifiables · 6 = n° de l'emote Moon Walk » (les noms suivent les touches configurées).
- Carte 2 « MACRO 2 · RUN DAHOOD », badge « TANT QUE MAINTENU » (devient vert « MACRO 2 EN COURS » tant que le bouton est maintenu) :
  - Activation : `[ Souris X1 ]` cliquable.
  - `[ S ] + [ X ]` maintenus tant que le bouton est enfoncé ; aide « Seul le bouton d'activation est modifiable ».
- Pied : ligne de statut (prêt / capture / « Macro 1 en cours… » / « Macro 2 en cours… (S + X maintenus) » / messages) + rappel « Fin = tout arrêter ».
- États survol (bordure accent, curseur main) ; titre de fenêtre sombre si dispo (`DwmSetWindowAttribute`).
- En cas d'échec d'installation d'un hook : message d'erreur et fermeture.

### Fichier de config

- `dahood_macro.ini` dans le dossier de l'exe, écrit à chaque modification réussie.
- Lecture au démarrage : fichier absent, lignes inconnues ou valeurs invalides → valeurs par défaut pour l'entrée concernée.

## Tests

- Unitaires (exécutables console, sans dépendance) : config par défaut, validation clavier/souris, noms français, capture de touche (validation, refus), construction de la séquence once et des actions hold, sérialisation/parse (aller-retour, valeurs invalides), lecture/écriture fichier, et moteur avec `IInputSink` factice + horloge manuelle : timing exact 0/200/500 ms, ordre des événements, auto-repeat, appuis pendant la séquence, pause/panique/relâche, changement de config pendant un hold, combinaison once + hold, mapping des messages souris.
- Smoke test de bout en bout : build de test `tests\DaHoodMacroTest.exe` (`-DDH_TEST_ALLOW_INJECTED`, mutex d'instance distinct), ressources compilées avec `windres`, `tests\key_logger.exe` (hook clavier qui journalise tout, injecté compris), `tests\smoke_test.ps1` envoie `C` puis `XButton1` maintenu via `SendInput` et vérifie dans le journal l'ordre et les délais `.` → 200 ms → `6` → 300 ms → `3`, puis `S↓ X↓ … X↑ S↑` et la panique `Fin`. Captures d'écran `tests\smoke_ui_hold.png` (pendant le maintien) et `tests\smoke_ui.png` (en pause).
- Build : `build.bat` / `mingw32-make` (compile les ressources avec `windres`) ; tests : `mingw32-make test`.
- Vérification manuelle restante : partie réelle dans Da Hood (touches non injectées).

## Note

Automatiser des entrées dans Roblox peut aller à l'encontre des conditions d'utilisation de Roblox. L'outil reste strictement externe (hooks + `SendInput`), sans injection ni modification du jeu.
