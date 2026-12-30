# Piano di port: NOLF 2 su PS Vita

Stato al 2026-12-20. Questo file è il riferimento per decisioni, convenzioni,
fasi e rischi. Ogni fase aggiunge in fondo le note per chi riprende il lavoro.

## Obiettivo e definizione di "fedele"

- **Gioco:** *No One Lives Forever 2* 1.3 dal sorgente di
  [nolf2src](https://github.com/nolffan/nolf2src), **variante modern
  completa** (`NOLF2SRC_MODERN`: i bug fix e le funzioni di `docs/MODERN.md`
  di upstream). Decisione dell'utente, 2026-12-20.
- **Fedele** vuol dire stessa logica di gioco, stessi contenuti e stesso
  comportamento della build modern su PC. Le differenze ammesse sono quelle
  imposte dalla piattaforma: controlli su pad, 960×544, nessun multiplayer
  via Internet. Non vuol dire risultati in virgola mobile identici al bit:
  x87/SSE contro VFP/NEON. Niente `-ffast-math`, e dove l'ordine delle
  operazioni conta si segue il codice originale.
- **Prestazioni:** 60 fps stabili a 960×544 nativi, clock fissi
  444/222/222/166 MHz (CPU/bus/GPU/xbar), ATTRIBUTE2=12, quattro core con
  CapUnlocker. **Il traguardo dei 60 fps non è ancora verificato:** il primo
  dato reale arriva dalla fase F2 (tempo di simulazione per frame su un
  Cortex-A9). Prima di quel dato non si promette nulla.

## Fonti

| Fonte | Ruolo |
|---|---|
| nolf2src `564936a` (`src/UPSTREAM`) | **Base del codice.** Gioco 1.3 con le ricostruzioni `RETAIL:`, motore Jupiter riportato al 2002, variante modern. Win32/D3D8/VC6. |
| [MatzeLoCal/NOLF2](https://github.com/MatzeLoCal/NOLF2) | **Riferimento, non codice.** Port arm64 di Jupiter EX build 69 (motore più recente, Metal). Utile come elenco dei problemi di porting già trovati: ABI di `_MAX_PATH`, isolamento dei moduli, NaN, i bug #17–#32 del suo tracker. Non dichiara una licenza: come per la regola di upstream sul Modernizer, si reimplementa, non si copia. |
| Il gioco retail dell'utente | Dati (`.rez`, video) copiati su `ux0:data/nolf2/`. Mai nel repository. |

## Struttura del repository

```
src/            sorgente nolf2src importato (tools/import_upstream.sh) + blocchi NOLF2SRC_VITA
vita/           build CMake, flag (vita/flags.txt), header di compatibilità (vita/compat),
                layer di piattaforma Vita (vita/platform: sys/linux, d3d8, ...)
tools/probe/    diagnostico vitaGL/core/frame-time (NOLF20001)
tools/          import da upstream, census, fix meccanici, blocchi NOLF2SRC_VITA
docs/           questo piano, census.md
```

## Convenzioni

1. **Le modifiche a `src/` stanno in blocchi `#ifdef NOLF2SRC_VITA`** con il
   codice originale nel ramo `#else`, come fa upstream per
   `NOLF2SRC_MODERN`. Così ogni modifica del port resta visibile e
   reversibile e la risincronizzazione con upstream resta meccanica.
2. **Import riproducibile.** `tools/import_upstream.sh <checkout>` ricrea
   `src/` dal commit di upstream con due sole trasformazioni meccaniche, che
   danno lo stesso programma con MSVC e con GCC: include con backslash portati
   a slash, e token paste che non formano un token (`kGoal_##label##,`) senza
   `##`. Per aggiornare upstream: reimport in un commit a sé, poi le modifiche
   del port riapplicate sopra.
3. **Compatibilità come header, comportamento nel layer.** `vita/compat/`
   contiene solo tipi e nomi della CRT di MSVC e di Win32. Tutto ciò che ha
   un comportamento proprio (file, tempo, thread, finestra, input, suono,
   rendering) sta nel layer di piattaforma, al posto dei file `sys/win` del
   motore, e non viene emulato in `windows.h`.
4. **Misurare.** `python3 -I tools/census.py` scrive `docs/census.md`: quanti
   file di ogni progetto compilano per Vita. Ogni sessione lo rilancia.
5. **Flag**, in `vita/flags.txt`: un solo file, letto sia da
   `vita/CMakeLists.txt` sia da `tools/census.py`, così il census misura lo
   stesso codice del build. `__LINUX` (lo switch "non Windows" di Monolith),
   `NOLF2SRC_VITA`, `NOLF2SRC_MODERN`, `_FINAL`; `src/nolf2src` su ogni
   percorso di include, come fa `build/env.sh` di upstream
   (`../modern/xinput/clientpad.h` si risolve da lì); `-fsigned-char` (`int8` è
   `char`); **`-fno-short-enums`**, perché arm-vita-eabi di default fa gli
   enum piccoli di un byte, mentre MSVC li fa sempre di 4 e le struct del
   gioco sono disposte così; `-fno-strict-aliasing`; RTTI attivo (il gioco usa
   `dynamic_cast`), eccezioni attive (VC6 `/GX`). **`-std=gnu++11`**: accetta
   due idiomi di VC6 che C++98 rifiuta (`Enum::Valore`, enum dichiarati in
   anticipo con il tipo `: int`). Cosa è stato misurato: sul census,
   l'unico file che C++11 rompe in più è l'header di compatibilità
   `hash_map`. Ma il census vede solo ciò che non compila, e i cambi di
   significato di C++11 compilano in silenzio, quindi sono stati controllati
   a parte. (1) `std::hash<const char*>`: in STLport faceva l'hash della
   stringa, in C++11 fa l'hash del puntatore (vedi R6, corretto). (2)
   `pow(x, int)`: C++11 ha tolto l'overload a potenza intera, ma nel codice
   tutti gli esponenti sono `float`, quindi nessun risultato cambia. (3)
   Distruttori implicitamente `noexcept`: nel codice ci sono due soli `throw`
   (`lithexception.h`, `abstractio.cpp`), nessuno dentro un distruttore.
6. **Maiuscole e minuscole.** Il codice include file con il case sbagliato
   (`"ButeMgr.h"` per `butemgr.h`, `../mfcstub/`). Il build funziona solo su
   un filesystem case-insensitive, come l'APFS di default del Mac. Su Linux
   serve un passo che corregga il case degli include.
7. **Strumenti per i blocchi.** `tools/vitablock.py` avvolge righe di `src/`
   in un blocco `NOLF2SRC_VITA` con l'originale nel `#else` (rifiuta
   intervalli con `#if` sbilanciati, blocchi annidati e più di 300 righe
   senza `--big`). Due forme in più: `--first` mette un ramo
   `#if defined(NOLF2SRC_VITA)` davanti a un `#if` esistente (che diventa
   `#elif`), `--add` aggiunge righe senza `#else`. `tools/unvitablock.py`
   annulla i blocchi di un file scelti dal testo del commento.
   `tools/check_vita_blocks.py` verifica la convenzione 1 su tutto `src/`:
   togliendo i blocchi si deve riottenere il file dell'import. Va lanciato
   prima di ogni commit.

## Architettura su Vita

- **Un solo eboot.** Su Vita non c'è `dlopen`, quindi `CShell`, `Object` e
  `ClientFx` vanno linkati staticamente con il motore. `server.dll` non
  serve: è il modulo del server dedicato, mentre `Lithtech.exe` compila da
  sé il codice del server (`DE_LOCAL_SERVERBIND`). Ogni modulo su Windows
  aveva le sue copie delle librerie statiche (ButeMgr, CryptMgr, lith,
  stdlith, MFCStub, LTGUIMgr, RegMgr), che restano private al modulo. Tutti
  usavano la CRT condivisa (`/MD`), come la newlib unica della Vita. I primi due compilano
  gli stessi `Game/Shared/*`, ognuno con i propri singleton `g_p…`. Ogni
  modulo viene linkato parzialmente (`ld -r`) e poi chiuso con
  `objcopy --localize-hidden`/`--keep-global-symbols`, esportando solo i
  simboli che il motore cerca (`GetClientShellFunctions`, `ObjectDLLSetup`,
  …). `LTLibraryLoader` (`kernel/src/sys/win/ltlibraryloader.cpp`) diventa una
  tabella statica nome→funzione. Con `nm` si verifica che nessun simbolo sia
  definito due volte.
- **Renderer.** `render_a` è il renderer D3D8 originale (~40k righe con
  `render_b`). Per fedeltà resta la logica di `render_a` (render block,
  pezzi dei modelli, lightmap, effetti, ordinamento) e sotto si mette uno
  strato `IDirect3DDevice8` ridotto su vitaGL, limitato a ciò che
  `render_a` chiama davvero: SetRenderState, SetTextureStageState,
  DrawPrimitiveUP, i vertex shader di skinning, le texture. Le texture DXT
  restano compresse, perché la GXM le campiona nativamente. Gli stati dei
  texture stage diventano una cache di shader GXM precompilati, per evitare
  la compilazione a runtime di vitaGL che causa scatti. Il backend GL
  rimosso da MatzeLoCal (commit `7c4c935`) serve solo come mappa di cosa
  serve, perché riscrive il renderer invece di portarlo.
- **Suono.** `snddrv` (ricostruzione di SndDrv.dll, DirectSound 3D) diventa un
  mixer software su `sceAudioOut`, che gira su un core dedicato.
- **Musica.** La musica dinamica di NOLF2 usa **DirectMusic** (segmenti,
  motivi, DLS: `ltdirectmusic_impl.cpp`, 3.7k righe; `Game/.../Music.cpp`).
  Su Vita non esiste: serve un player di segmenti DirectMusic reimplementato.
  È il singolo lavoro più rischioso dopo il renderer (rischio R2).
- **Video.** I filmati Bink si convertono una volta sul computer in H.264
  (`tools/movies.py`) e li riproduce il decoder della Vita, SceAvPlayer.
- **Input.** Il layer XInput della build modern (`src/modern/xinput`,
  `##gamepad`) su `sceCtrl`: `vita/platform/vita_padread.h` dà le stesse tre
  funzioni di `padread.h` sullo stesso stato XInput, così `gamepad_device.h`
  e `clientpad.cpp` non cambiano. Croce/cerchio/quadrato/triangolo sono
  A/B/X/Y, L/R le spalle (anche L1/R1 e L2/R2 di un controller della PS
  TV, che per L2/R2 riporta gli stessi bit di L/R), START/SELECT
  START/BACK, L3/R3 i click degli stick (solo PS TV). I grilletti XInput
  restano sempre rilasciati, anche su PS TV: cosa li sostituisce (touch
  posteriore, combinazioni) è una scelta dello schema di controllo, da fare
  in F4. Touch per i menu solo se serve.
- **Rete.** Il driver UDP ha già i rami `__LINUX` di un build a socket BSD
  (`fcntl`, `close`, `errno`), che la libc di VitaSDK fornisce su SceNet.
  `vita/platform/sys/linux/socket.h` aggiunge solo i nomi Winsock usati
  fuori da quei rami; `sceNetInit`/`sceNetCtlInit` li fa il layer in F2.
- **Layer di sistema del motore.** Sotto `__LINUX` il motore include
  `sys/linux/*.h` (`dsys.h`, `systhread.h`, `syscounter.h`, …). Quei nomi
  sono l'aggancio: i file in `vita/platform/sys/linux/` sono scritti per la
  Vita, non sono codice Linux. Dove l'interfaccia di `sys/win` non ha nulla
  di Win32 (contatori, timer, stream, file, input, video, console),
  l'header Vita include quello di Windows, così le dichiarazioni sono
  identiche per costruzione. Dove ce l'ha (`linuxdsys.h`, `ltthread.h`) è
  riscritto con gli stessi membri nello stesso ordine. Le implementazioni
  (`.cpp`) sono del layer Vita e arrivano in F2.
- **File.** Archivi `.rez` in `ux0:data/nolf2/`. Il codice usa percorsi
  Win32 (`\`, relativi alla cartella del gioco, senza distinzione tra
  maiuscole e minuscole): un solo punto di traduzione nel layer per
  `fopen`/`open`/`stat`/`_findfirst`, non correzioni sparse.
- **Core.** Simulazione e submit del rendering su un core, nello stesso
  ordine dell'originale (il motore è single-thread e ci resta, per fedeltà).
  Mixer audio su un secondo core; streaming e decodifica (Bink, MP3, rez) sul
  terzo; worker opzionali sul quarto (CapUnlocker). Deve sempre restare un
  percorso funzionante a tre core.
- **Memoria.** ATTRIBUTE2=12. Heap newlib (`_newlib_heap_size_user`) e pool di
  vitaGL dimensionati esplicitamente, mai lasciati ai default. Si misura il
  picco di memoria a ogni cambio livello.

## Fasi

| # | Fase | Criterio di uscita | Stato |
|---|---|---|---|
| F0 | Fondamenta | Probe su hardware; sorgente importato e riproducibile; librerie base compilate per ARM; census | **in corso:** fatto tutto tranne il probe su hardware |
| F1 | Compilazione | census 100% sui file portabili; layer Vita (`vita/platform/sys/linux`) al posto di `sys/win` per kernel/client/shared | **fatta:** 930/1027, portabili 914/914 senza `-fpermissive`. I file di piattaforma (`sys/win`, `render_a`, il driver DirectSound) si sostituiscono, non si portano; le implementazioni del layer sono della F2 |
| F2 | Boot headless | Un eboot con motore e 3 moduli linkati staticamente, renderer e suono nulli; carica `c01s01` con `+runworld`; CSV con il tempo di simulazione per frame; lettura di heap newlib e pool vitaGL disponibili. **Gate dei 60 fps:** se la sola simulazione supera ~8–10 ms, il piano di prestazioni va rivisto qui | **quasi fatta:** `c01s01`, `c02s01`, `c07s01` e `c12s01` girano su hardware con renderer nullo; a giocatore fermo la simulazione sta in 1,8–6,5 ms medi per frame, sotto la soglia di 8–10 ms. Da misurare: combattimento, suono, memoria |
| F3 | Renderer | Menu, poi un livello su vitaGL; screenshot confrontati con la build PC (geometria, profondità, trasparenze, lightmap) | in corso |
| F4 | Gioco completo | Audio, musica DirectMusic, video Bink, pad, salvataggi, cambi livello; memoria di picco misurata | da fare |
| F5 | 60 fps | Percorsi di 60 s (esplorazione, combattimento, effetti) ×3, p50/p95/p99, frame persi; build release senza profiler | da fare |
| F6 | QA | Partita completa, tutti i capitoli, confronto con la build modern su PC | da fare |

## Rischi

| # | Rischio | Mitigazione |
|---|---|---|
| R1 | **CPU:** la logica di gioco (IA, fisica, animazioni) su un A9 a 444 MHz potrebbe non stare in 16,7 ms | Misura in F2 prima di scrivere il renderer; profiling con psp2-tooling; ottimizzazioni che non cambiano il comportamento (NEON nei punti caldi della matematica, cache) |
| R2 | **DirectMusic** non esiste su Vita | Player di segmenti reimplementato; formato `.sgt`/DLS documentato dai file del gioco |
| R3 | **Accessi non allineati:** ARMv7 va in fault su LDRD/VFP non allineati, arm64 no (quindi MatzeLoCal non li ha trovati) | Audit dei lettori di formati packed (`.dat`, `.ltb`, `.dtx`) e dei cast `char*`→struct; test su hardware dalla F2 |
| R4 | **Memoria:** il budget utente con ATTRIBUTE2=12 è da misurare (512 MB è il totale della console, non quanto riceve l'app); texture e mesh vivono in RAM e CDRAM | Pool espliciti, DXT compresse, lettura di heap e pool in F2, misura per livello |
| R5 | **ODR tra moduli** linkati nello stesso eboot | Link parziale + localizzazione dei simboli; verifica con `nm` |
| R6 | **Ordine di iterazione di `hash_map`:** STLport contro libstdc++. E `std::hash<const char*>`: stringa in STLport, puntatore in C++11 | Elencare il codice che itera e dipende dall'ordine (ButeMgr); se serve, portare l'hashtable di STLport 4.0. Ogni `std::hash` esplicito va su `__gnu_cxx::hash` (fatto in `butemgr.h`, l'unico) |
| R7 | **Virgola mobile:** x87 a 80 bit contro VFP a 32/64 bit | Niente fast-math; per i casi di divergenza (NaN) seguire la lista di MatzeLoCal (`af0d11f`) e verificarli qui |
| R8 | **Termini d'uso:** codice Monolith, nessuna licenza dichiarata per il motore (`src/LICENSE_NOTES.md`) | Dal 2026-12-30 il repository è pubblico per decisione dell'utente: GPL-3.0 solo per il codice del port (`README.md`), il codice Monolith resta ai suoi termini, non dichiarati per il motore |
| R9 | **Scatti** dalla compilazione degli shader ffp di vitaGL | Shader GXM precompilati per le combinazioni di stati di `render_a` |
| R10 | **Enum di 4 byte contro le librerie VitaSDK**, compilate con enum piccoli | Il port usa `-fno-short-enums` ovunque. Al confine con l'SDK si passano interi, mai struct con campi enum dell'SDK; il linker avverte delle dimensioni diverse (`--no-enum-size-warning` solo dopo averle controllate) |
| R11 | **I rami `__LINUX` sono del server dedicato Linux**, non di un client: alcuni tolgono suono o rendering, altri sono stub | Ogni sito `__LINUX` è classificato (note F1). Mai fidarsi di uno stub Linux: si confronta con il ramo Windows |
| R12 | **Binding di VC6 da `T*` a `const T*&`**: `PolyGridFX.cpp` passa `float*`/`uint8*` a funzioni che li prendono per riferimento e li avanzano; il port assume che VC6 legasse il riferimento direttamente (avanzando il puntatore del chiamante) | Verifica visiva sull'acqua (poligrid) in F3, contro la build PC |
| R13 | **Schermata di caricamento su un thread** (`CreateThread`, eventi) che disegna mentre il thread principale carica: con un solo contesto vitaGL il rendering da due thread non è sicuro | In F2: o il contesto passa al thread di caricamento per la sua durata, o il thread principale disegna tra un passo e l'altro del caricamento; si sceglie misurando |
| R14 | **Font vettoriali** (`cuivectorfont.cpp`): rasterizzano TrueType con GDI | Deciso: stb_truetype 1.26 (`vita/platform/vita_truetype.h`), con le metriche ricavate come GDI (altezza di cella su `usWinAscent + usWinDescent`, riquadri dei glifi, cp1252). Non riproduce l'hinting di GDI. **Verifica:** con la variabile di console `WriteFontBitmap 1` il gioco scrive la texture di ogni font in `Font_<face>.bmp`, sia su PC sia su Vita; si confrontano i dump della build PC con quelli della Vita (riquadri, offset, alpha) prima della F3 |
| R15 | **Filtri EAX 2.0** (`USE_EAX20_HARDWARE_FILTERS`, attivi su x86 e quindi anche sulla Vita) | Il mixer software deve implementare occlusione e riverbero che il gioco chiede, o il suono non sarà fedele |
| R16 | **Nomi esportati dalle DLL** in collisione nel link statico (stessi simboli in CShell, Object, ClientFx) | Vedi R5: link parziale e localizzazione; inventario dei simboli con `nm` in F2 |

## Note di avanzamento

### F0, 2026-12-20

- Il sorgente di nolf2src `564936a` è importato in `src/`: 2203 file,
  26 MB, solo testo. Restano fuori launcher, autorun, la GUI del server e
  STLport.
- Le librerie base compilano per arm-vita-eabi: zlib, stdlith, lith,
  rezmgr, ltmem, ButeMgr, CryptMgr, MFCStub. Le modifiche a `src/`, tutte in
  blocchi `NOLF2SRC_VITA`, sono cinque: `ButeMgr.h` e `butemgr.cpp`
  (iostream pre-standard di VC6), `mfcs_misc.h` (`TRACE`), `mfcs_string.cpp`
  (`va_arg(char)`, con GCC un abort a runtime) e `ltbasedefs.h` (`_MAX_PATH`
  a 256 nel ramo `__LINUX`, mentre l'ABI condiviso con i moduli vuole 260).
- `-fpermissive` è attivo e trasforma in warning alcuni errori nei corpi dei
  template (`lith`, `ltbasetypes`). Vanno corretti uno per uno in F1, e poi
  il flag va tolto.
- Lasciati fuori dal build: `lith/dprintf.cpp` (debug DOS su seriale e
  schermo mono, mai chiamato) e `rezmgr/rezutils.cpp` (comandi del tool di
  archivio).
- Census iniziale: 73/1027 file. Le correzioni di `slist` e dei token paste
  non lo hanno spostato: hanno solo cambiato il primo errore dei file
  coinvolti. I blocchi principali sono
  `sys/linux/linuxdsys.h` (il layer di piattaforma del motore, 211 file),
  `winreg.h` (220), `afxwin.h` (104, lo `stdafx.h` del gioco). Sono il
  lavoro della F1.
- Probe: aggiunti i clock fissi. Il test su hardware va ancora fatto.

### F1, 2026-12-20 (prima parte)

- Census: da 73 a 800/1027 (portabili da 71 a 788/915). Restano: `render_a`
  (piattaforma, F3), suono e musica (`dsound.h`, `dmusici.h`: F4), rete
  (`sys/linux/socket.h`), il pad della build modern (`clientpad.h`), il
  parser delle animazioni (`AnimationLex.o`/`AnimationParse.o`: generati
  da flex/bison nel build Windows) e una coda di correzioni puntuali, quasi
  tutte in un solo file ciascuna: scope del `for` di VC6, temporanei passati
  per riferimento non const, `wsprintf`, `_CRT_REPORT_HOOK`,
  `std::mem_fun1`, macro `ADD_*PROP_FLAG` chiamate con 4 argomenti, `?:` tra
  `LTObjRef` e `HOBJECT`. Ogni file mostra solo il primo errore, quindi la
  coda è più lunga del conteggio. `tools/census.py --show FILE` compila un
  file con i warning attivi.
- Correzioni di questo giro, oltre alle scoperte sotto: `ltproperty.h`
  (`static const` senza tipo), `ObjArray` e `BankedList` (lookup nei template
  a due fasi), 53 enum dichiarati in anticipo (`: int` su dichiarazione e
  definizione) e `kSense_All` (-1 come in VC6), `ToString<>` senza
  `template<>`, `ILTClient::ClearScreen`/`End3D` (argomenti di default su
  puntatori a funzione, ora un wrapper grande quanto un puntatore),
  `IClientWeaponBase` (distruttore puro con corpo nella classe), la guardia
  sbagliata di `RelationChangeObserver.h` (la salvava solo `#pragma once`),
  un `typedef` doppio in `iserverdir.h`, temporanei in `packet.h` e
  `CheatMgr.h`, due template mai usati in `geomroutines.h` che nominano un
  `CNode` inesistente.
- **Scoperte di fedeltà:**
  - Il build Windows sceglie `CNULLError` per `CRITICAL_ERROR`, perché
    testa `__WIN32`, che non è mai definito. La Vita fa lo stesso
    (`stdlterror.cpp`).
  - Gli stub `!_WIN32` di `rezmgr.cpp` (server Linux) erano rotti:
    `_splitpath` con un assert, `_findfirst` che non trovava nulla,
    `_S_IFDIR` 0, cioè ogni percorso preso per una cartella. Sulla Vita sono
    sostituiti dalle funzioni vere (dichiarate in `vita/compat`, da
    implementare nel layer).
  - Il ramo `__LINUX` di `LTVSNPrintF` usava `vsprintf` senza limite. Sulla
    Vita usa `vsnprintf`, come `_vsnprintf` su Windows.
  - `ToString<LTBOOL>` e `ToString<uint32>` sono la stessa specializzazione
    (`LTBOOL` è `unsigned int`). VC6 le accettava entrambe; si tiene quella di
    `uint32`. Serve solo alle tracce di debug dell'IA.
- **Siti `__LINUX` che tolgono parti di client**, da mettere in blocchi
  `NOLF2SRC_VITA` quando quei file entrano nel build: `clientmgr.h` (niente
  `soundmgr.h`), `de_mainworld.cpp` e `impl_common.cpp` (niente
  `renderstruct.h`), `d3d_model_load.cpp` (niente `render.h`), `wave.h`
  (niente `ltdirectsound.h`). Gli altri siti sono solo "non Windows"
  (tipi, `OutputDebugString`, `int3`).
- **Dichiarato ma non ancora implementato** (serve al link, F2): le funzioni
  Win32 di `vita/compat/windows.h` (tempo, `Sleep`, sezioni critiche,
  `Get/WritePrivateProfileString` per `launcher.ini`,
  `GetModuleFileName`), il registro di `winreg.h` (che risponde sempre
  "chiave assente"), `_splitpath`/`_makepath`, `_findfirst`/`_findnext`/
  `_findclose`, e i `.cpp` del layer per gli header di
  `vita/platform/sys/linux` (dsys, thread, contatori, timer, file, input,
  console).
- `-fpermissive` resta attivo. In C++11 GCC 15 trasforma comunque in errore
  ("instantiating erroneous template") i template che `-fpermissive`
  lasciava passare, quindi quei casi emergono dal census e si correggono uno
  per uno (`ObjArray`, `BankedList`).

### F1, 2026-12-21 (seconda parte)

- Census: da 800 a 929/1027 (portabili da 788 a 913/914). Resta
  `cuivectorfont.cpp` (GDI, rischio R14). `snddrv/s_dx8.cpp`, il driver
  DirectSound/ACM, ora conta come piattaforma: lo sostituisce il mixer.
- **`__D3D` e `__D3DREND`** restano definiti come in tutti i `.dsp` del
  motore per Windows: F0 li toglieva, e così spegneva codice del client che
  il renderer `render_a` (tenuto) richiede.
- **Parser delle animazioni**: generato con flex `--never-interactive` (flex
  2.6 ignora `YY_NEVER_INTERACTIVE` e chiamerebbe `isatty`) e bison, in
  `build/gen/ObjectShared`.
- **Comportamenti di MSVC riprodotti** nei blocchi `NOLF2SRC_VITA`: scope
  del `for` di VC6 (~54 variabili portate prima del ciclo, con
  `tools/fix_for_scope.py`, poi a mano dove il `for` dichiara più
  variabili), temporanei legati a riferimenti non const (overload rvalue che
  inoltrano come lvalue, o temporanei con nome), cast di una variabile al
  proprio tipo usati come lvalue, `super` privato accessibile (in
  `AIGoalObstruct.cpp` le chiamate nominano la classe base, così il formato
  dei salvataggi non cambia), argomenti in più nelle macro (ignorati da
  MSVC), `abs` di una differenza senza segno (convertita a `int`: il valore assoluto della differenza con segno, che è ciò che il controllo di tolleranza vuole),
  `hash<string>` di STLport (`__stl_hash_string`), iteratori di `vector`
  usati come puntatori.
- **Codice di Windows senza equivalente sulla Vita**, sostituito da quello
  che succede quando su Windows fallisce: `LauncherServerApp` (niente
  `NOLF2Srv.exe`), dimensione e posizione della finestra
  (`SetWindowSize`: la finestra è lo schermo), `LaunchSierraUp`, le
  finestre di dialogo di `AssertMgr`, `DllMain` di ClientFx, la list box
  degli IP di `IpMgr`. `ModernDesktopSize` è 960×544.
- **Win32 da emulare nel layer** (dichiarato in `vita/compat`, da
  implementare in F2 per il link): eventi e thread (la schermata di
  caricamento, R13); una sola finestra e il suo message pump
  (`WndProc`/`CallWindowProc`/`HANDLE_MSG`), alimentato da pad, touch e IME;
  stringhe e risorse (`LoadString`, `FindResource`) lette dalle risorse PE
  del `CRes.dll` dell'utente; `FormatMessage` con gli inserti `%1` (non
  `printf`); il sottoinsieme di file di kernel32 (`CreateDirectory`,
  `DeleteFile`, `CopyFile`, `OpenFile`, …) attraverso la traduzione dei
  percorsi; `GetAsyncKeyState` sul pad; le funzioni `_mbs*`;
  `CoCreateGuid`; `wsprintf` e `lstr*`.
- Nuovi header: `mmreg.h`/`mmsystem.h` (`WAVEFORMATEX` impacchettato a
  1 byte, dimensioni verificate con `static_assert`), `dsound.h` e
  `dmusici.h` (solo interfacce dichiarate), `windowsx.h`, `dinput.h`,
  `mbstring.h`; `vita/platform/sys/linux/socket.h` e
  `vita/platform/vita_padread.h`.

### F1, 2026-12-21 (`-fpermissive` tolto)

- `-fpermissive` non è più in `vita/flags.txt`. Toglierlo ha fatto
  emergere errori che declassava a warning in 764 file portabili, quasi
  tutti da pochi header. Dopo le correzioni il census è lo stesso di prima,
  file per file (929/1027, portabili 913/914, piattaforma 16/113: il
  confronto dei log non mostra file persi), e le 8 librerie del build CMake
  compilano. Due file `sys/win` che il census conta come piattaforma
  (`de_file.cpp`, `dstreamopenqueuemgr.cpp`) si rompevano per gli stessi
  motivi e sono corretti come gli altri.
- **Cosa VC6 accettava e ora è scritto in C++ standard**, nei blocchi
  `NOLF2SRC_VITA`:
  - lookup a due fasi: membri di una base dipendente chiamati con `this->`
    (`LTCoordinateFrame<T>`), `typename` davanti ai tipi di
    `CMap<...>::FnHash` (`AnimationStd.h`), `ltassert.h` incluso da
    `pixelformat.h` per `SafeArray`;
  - corpi di template mai istanziati, che VC6 non compilava e GCC controlla
    già alla definizione: `CFastList::AddHead`, `CLinkList::InsertBefore`
    (nodo senza argomento di template, `m_pRoot` inesistente),
    `LTCoordinateFrame::Rotate` a tre argomenti (un vettore salvato in una
    matrice). Nessun codice li chiama;
  - indirizzi di temporanei (`&LTVector(0,0,0)`, `&(a * b)`, 37 siti):
    `VitaAddr()` in `vita_compat.h`, il temporaneo vive fino alla fine
    dell'istruzione come prima. In `AnimationMgr.cpp` il cast
    `(CAnimationProps)Props` fa una copia: `VerifyAnimation` la legge
    soltanto;
  - qualificazioni in più sui membri (`SoundBute::SoundBute`,
    `CRezItm::CRezItm`, `CAIGoalSentryChallenge::~...`), un costruttore
    della base chiamato nel corpo (`CBaseListCounter`,
    `CDStreamOpenQueueList`: la base è già costruita e lo stato è lo stesso), argomenti di default su un
    puntatore a funzione (`GetSoundOffset`, l'unico chiamante li passa
    tutti), `extern` poi `static` (`CheckExpression`);
  - `'\0'` come puntatore nullo (`ButeListReader`: era C++98, non è
    C++11), un letterale `const char*` passato a `char*`
    (`SetDebugString`, che copia il testo), gli handle dei suoni del server
    (un id di oggetto in un `HLTSOUND`) convertiti a `uint16` passando per
    `uintptr_t`; `CallWindowProcA` prende un `FARPROC` senza `STRICT`, come
    nell'SDK di Windows.

### F1, 2026-12-21 (font vettoriali: F1 chiusa)

- `cuivectorfont.cpp` compila: census 930/1027, portabili 914/914. Il
  criterio di uscita della F1 è raggiunto.
- I font vettoriali disegnavano ogni glifo con GDI. Restano originali
  l'impaginazione dei glifi nella texture, la tabella dei caratteri
  (larghezza `gmBlackBoxX + 2`), la texture ARGB4444 e il dump di debug;
  nei blocchi `NOLF2SRC_VITA` le chiamate GDI passano a
  `vita/platform/vita_truetype.h`: `CreateFontIndirect` legge la faccia
  nominata dal layout nel file di font del gioco (per nome, senza
  distinguere maiuscole e minuscole; se manca si usa la prima, con un
  messaggio), `GetTextMetrics`/`GetGlyphOutline`/`GetTextExtentPoint32`
  danno le metriche, `TextOut` disegna il glifo bianco su nero nella
  bitmap a 24 bit da cui il codice originale ricava l'alpha. Senza file di
  font la faccia dovrebbe essere un font di sistema, che la Vita non ha: è
  un errore, come quando GDI non trova la faccia.
- stb_truetype 1.26 (dominio pubblico o MIT) è nel repository,
  `vita/platform/third_party/stb_truetype.h`, compilato con `STBTT_STATIC`
  così i suoi simboli restano nel file che lo include (R16). La versione
  installata in VitaSDK (1.19) non si usa, così il build non dipende da un
  pacchetto in più.
- Provato sul Mac con un TTF di sistema: Arial a 24 pixel dà
  `tmHeight` 24 (ascent 19, descent 5), lo spazio ha il riquadro 1×1 come
  in GDI, 0x85 e 0x92 diventano «…» e «’», il glifo esce a (0,0) della
  bitmap. Il confronto vero è con i dump della build PC (R14).
- Nuovo `vita/compat/wingdi.h`: i tipi GDI (`BITMAPINFO`,
  `BITMAPFILEHEADER` a 14 byte, `TEXTMETRIC`, `GLYPHMETRICS`, `MAT2`),
  incluso da `windows.h` come nell'SDK.
- **Per la F2**, oltre all'elenco Win32 sopra: `MulDiv` arrotonda al più
  vicino (metà lontano da zero) e dà -1 per un divisore 0, perché il font
  ne ricava i livelli di alpha; `GetOrCopyClientFile` (motore, `sys/win`)
  dà il percorso del file di font, o una sua copia temporanea, al layer.

### F2, 2026-12-21 (prima parte: tutto compila nel build)

- `tools/gen_cmake.py` scrive `vita/projects.cmake` dai `.dsp` con il
  parser del census, che ora rispetta `Exclude_From_Build` e legge le `.lib`
  di ogni modulo. Il build CMake compila 18 librerie, motore e gioco
  compresi (prima solo le 8 di base); il census aggiunge RegMgr: 931/1028,
  portabili 915/915.
- **Composizione dei moduli** (configurazione Final): CShell = ClientShellDLL
  TO2 + ClientShellShared + MFCStub, CryptMgr, stdlith, lith, LTGUIMgr,
  RegMgr, ButeMgr, ServerDir; Object = Object TO2 + ObjectShared + ButeMgr,
  MFCStub, CryptMgr, stdlith, lith, RegMgr, ServerDir; ClientFx = ClientFxDLL
  + ButeMgr, MFCStub, CryptMgr, stdlith, lith, LTGUIMgr; il motore =
  Lithtech + ltmem, Lib_ILTSound, rezmgr, stdlith, Lib_UI, lith (render_a in
  F3).
- **ServerDir** è il client del servizio online WON/Titan (`wonapi.h`, SDK
  non incluso nei sorgenti, servizio chiuso). Il gioco in singolo non lo
  crea; il multiplayer sì (host e lista server). **Deciso (2026-12-21):
  solo giocatore singolo**, vedi la quarta parte qui sotto.

### F2, 2026-12-21 (seconda parte: primo link dell'eboot)

- **Moduli.** `tools/link_module.py` collega CShell, Object e ClientFx
  ciascuno da sé (`ld -r`, con le sue copie di ButeMgr, CryptMgr, stdlith,
  lith, MFCStub, ltmem e delle altre librerie del suo `.dsp`/`.dsw`), scioglie
  i gruppi COMDAT e lascia globali solo gli export, con il prefisso del modulo
  (`nolf2_cshell_SetMasterDatabase`, `nolf2_object_ObjectDLLSetup`,
  `nolf2_clientfx_fxGetNum`…). Un modulo che userebbe un nome definito
  dalle librerie dell'engine fa fallire il build: su Windows non avrebbe
  linkato. Oggi nessuno lo fa; non ci sono `operator new` globali
  ridefiniti (DebugNew solo in debug).
- **Blocchi Vita per i moduli:** `SetMasterDatabase` e `GetMasterDatabase`
  (ltmodule) anche su Vita, `ObjectDLLSetup` `extern "C"` come su Windows
  (ltserverobj.h). `CHUDItem::SetRenderState` non più `inline`: è la prima
  virtuale fuori classe, e GCC emette vtable e typeinfo dove è definita.
- **Primo link dell'eboot** (`ninja -C build/vita nolf2`, fuori dal build di
  default finché non linka): engine intero, i tre moduli e un `main` vuoto.
  Mancano **181 nomi**, nessuna definizione duplicata. Elenco in
  [link_worklist.md](link_worklist.md), rigenerato da
  `tools/link_worklist.py`: 63 funzioni Win32/CRT, poi i file `sys/win` da
  scrivere per la Vita (dsys_interface 30, winconsole_impl 19, stringmgr 11,
  render 10, de_file 8, de_memory 7, counter 6, e altri con 1-3 nomi), 2 di
  render_a (F3) e `Factory_Create_IServerDirectory_Titan` (ServerDir, da
  decidere).
- **Prossimo passo:** lo strato di piattaforma in `vita/platform`, a
  partire dai file quasi portabili (de_memory, counter, timemgr, dutil,
  stringmgr, streamsim, lthread, bindmgr con la tabella statica dei moduli),
  poi le funzioni Win32 e i file di sistema (dsys_interface, de_file, input,
  console). Nessun upstream Linux da cui partire: `sys/linux` non c'è.

### F2, 2026-12-21 (terza parte: lo strato di piattaforma comincia)

- **Dove va il codice di piattaforma** (perché il controllo dei moduli resti
  vero): i file `sys/win` dell'engine portati con blocchi Vita entrano in
  `lt_engine` (`PORTED_PLATFORM` in `tools/census.py`, letto anche da
  `gen_cmake.py`); le funzioni Win32 e CRT stanno in `nolf2_win32`
  (`vita/platform/win32/`), che fa la parte di kernel32/winmm/msvcrt ed è
  condivisa dai moduli come su Windows; lo stub di ServerDir, quando ci sarà,
  andrà in una libreria per modulo, come `ServerDir.lib`.
- **Verifica fatta:** i moduli chiedono all'esterno solo funzioni Win32/CRT e
  `Factory_Create_IServerDirectory_Titan`, nessun nome dei file `sys/win`
  dell'engine.
- **Portati:** `counter.cpp` e `dutil.cpp` così come sono, `timemgr.cpp` con
  un blocco (niente `timeBeginPeriod`: il clock della Vita conta
  microsecondi). `nolf2_win32` per ora: `QueryPerformanceCounter` a 1 MHz su
  `sceKernelGetProcessTimeWide`, `timeGetTime`/`GetTickCount` in ms dall'avvio
  del processo, `Sleep`, `GetLocalTime`, `GetCurrentThreadId`, sezioni
  critiche ricorsive su `SceKernelLwMutex`, `MulDiv` (provato sull'host,
  arrotondamento a metà lontano da zero anche con divisore negativo).
  `packet.cpp` usa i mutex pthread sotto `__LINUX`: l'eboot linka `pthread`.
- Census 933/1028, portabili 921/921. Il link dell'eboot ora manca di
  **158 nomi** (erano 181).
- **Da decidere:** `stringmgr.cpp` carica i testi del gioco dalle risorse di
  `CRes.dll` (`LoadString`). Sulla Vita servirà leggere la tabella di
  stringhe dal file PE fornito con i dati del gioco, o estrarla prima.

### F2, 2026-12-21 (quarta parte: solo giocatore singolo, engine come modulo)

- **Solo giocatore singolo** (decisione dell'utente). Le due voci Multiplayer
  e Multiplayer LAN del menu principale sono disattivate come nella build
  demo (`_TO2DEMO`, ScreenMain.cpp). `Factory_Create_IServerDirectory_Titan`
  restituisce NULL (`vita/platform/serverdir`, libreria linkata in CShell e
  Object come `ServerDir.lib`). Il server del gioco in singolo non chiede
  mai una directory (`CTO2GameServerShell::OnServerInitialized`), e
  `CreateServerDir` lato client gestisce già NULL. Il codice di rete
  dell'engine resta: il gioco in singolo parla con il suo server locale.
- **L'engine è un modulo anch'esso.** `de_memory.cpp` ridefinisce gli
  `operator new`/`delete` globali (su `dalloc`/`dfree`, cioè ltmem). Su
  Windows valevano solo dentro Lithtech.exe; in un eboot unico varrebbero
  per tutti. Così `tools/link_module.py` collega anche l'engine (`ld -r`,
  con `vita_main.cpp` al posto di WinMain e le librerie dell'exe) e lascia
  globale solo `main`. I moduli del gioco usano gli operatori della libreria
  C++, come usavano quelli di msvcrt (gli unici nomi ammessi tra moduli ed
  engine). MSVC 6 non ha `operator new[]` distinti: la new di un array
  chiamava `operator new`. Un blocco Vita definisce quindi `new[]`/`delete[]`
  su `dalloc`/`dfree`.
- **Portato:** `de_memory.cpp` (`HeapCompact` diventa `malloc_trim`).
- Census 935/1028, portabili 923/923. Il link dell'eboot ora manca di
  **150 nomi**.

### F2, 2026-12-21 (quinta parte: lo strato Win32)

- **`nolf2_win32` completo per quanto chiede il link:**
  - percorsi: `vita_path.cpp` traduce ogni percorso Win32 (backslash,
    relativo alla cartella corrente, lettera di unità, `.`/`..`) sotto
    `ux0:data/nolf2`. Le funzioni di libc che ricevono percorsi (`fopen`,
    `open`, `stat`, `remove`, `rename`, `mkdir`, `rmdir`, `unlink`, `access`,
    `opendir`, `chdir`, `getcwd`) sono avvolte al link (`--wrap`), così il
    codice portabile resta com'è. Provato sull'host;
  - file: `CreateDirectory`, `DeleteFile`, `CopyFile`, `MoveFile`,
    `OpenFile`, `GetModuleFileName`, `GetTempPath`/`GetTempFileName` (come
    Win32), `_findfirst` con i pattern Win32, `_splitpath`/`_makepath`,
    `CreateFile`/`ReadFile`/`WriteFile`/`SetFilePointer`/`GetFileSize`;
  - moduli: `LoadLibrary`/`GetProcAddress`/`FreeLibrary`/`GetModuleHandle`.
    I tre moduli del gioco si trovano per nome nell'eboot, con conteggio dei
    riferimenti; ogni altra DLL dei dati dell'utente (`CRes.dll`,
    `SRes.dll`) si legge come PE solo per le risorse, senza eseguire nulla.
    `LoadString`, `FindResource`/`LoadResource`/`SizeofResource` e la
    tabella dei messaggi per `FormatMessage(FROM_HMODULE)` leggono la
    sezione `.rsrc`, con UTF-16 convertito in cp1252. Così i testi sono
    quelli del gioco PC dell'utente, nella sua lingua: la domanda aperta su
    `stringmgr.cpp` è chiusa;
  - `FormatMessage` con gli inserti Win32 (`%1`, `%1!d!`, `%n`, `%0`...),
    `LocalAlloc`/`LocalFree`, `lstr*`, `wsprintf`, `_mbs*` a un byte;
  - `.ini` (`Get/WritePrivateProfileString` con le regole di Win32), il
    registro che risponde sempre "chiave assente";
  - eventi manual/auto-reset, `PulseEvent`, `WaitForMultipleObjects`,
    thread con handle segnalato alla fine, `CloseHandle`;
  - la finestra unica: procedura, coda dei messaggi, stato dei tasti per
    `GetAsyncKeyState`, cursore, 960×544.
- **Portati nell'engine:** `stringmgr.cpp` (con il ramo Windows anche su
  Vita), `streamsim.cpp`, `lthread.cpp`, `bindmgr.cpp`, `de_file.cpp`,
  `dstreamopenqueuemgr.cpp`, `interface_helpers.cpp`, `load_pcx.cpp`. Nuovo
  `vita/platform/kernel/ltthread_vita.cpp`: `CSysThread` sui thread Vita.
  `Sleep`/`Wakeup` usano i segnali del thread, perché la Vita non sospende
  un altro thread; l'unico utente, il loader del server, dorme solo da sé.
- Census 942/1028, portabili 936/936. Il link dell'eboot ora manca di
  **80 nomi**.
- **Rischio R17 (si vede solo a runtime):** su Windows i costruttori
  statici delle DLL giravano a `LoadLibrary`, a engine avviato. Nell'eboot
  girano prima di `main`. Lo scaricamento e il ricaricamento di
  `object.lto` (a ogni avvio del server) davano variabili globali nuove;
  nell'eboot restano quelle vecchie. È il primo sospetto se il secondo
  avvio di una partita si comporta male.

### F2, 2026-12-21 (sesta parte: il client)

- **Portati:** `dsys_interface.cpp`, `client.cpp` (WinMain, il ciclo e la
  procedura della finestra), `winclientde_impl.cpp`, `winconsole_impl.cpp`,
  `render.cpp`, `musicdriver.cpp`, `videomgr.cpp`, `udpdriver.cpp`,
  `version_resource.cpp`. Le modifiche ai file sono poche (`va_list` nullo,
  che su ARM non esiste; un temporaneo legato a un riferimento non const).
  Il resto lo fa lo strato Win32: classe e creazione della finestra,
  `DispatchMessage`, `TranslateMessage` con `WM_CHAR`, `BeginPaint`, priorità
  del processo, `SetCurrentDirectory`, schermo e modalità video (960×544),
  `GetKeyboardState`/`ToAscii` (layout US), i nomi Winsock sui socket BSD.
- **Nuovo** `vita/platform/kernel/text_mgr_vita.cpp`: l'API di testo GDI
  (`ILTClient::CreateFont`...) serve solo alle etichette dei grafici di
  debug dell'engine; sulla Vita `CreateFont` fallisce come su Windows per un
  font che non si può creare, e i grafici restano senza etichette.
- **Lacune registrate:**
  - G-video, chiusa il 2026-12-23. Il gioco nomina solo quattro filmati, i
    loghi d'apertura (`Movies\sierralogo.bik`, `foxlogo`, `lithLogo`,
    `ltLogo`). `tools/movies.py` li converte sul computer in H.264 e AAC;
    `vita/platform/video/bink_vita.cpp` è il `Binkw32.dll` che il motore cerca,
    sopra SceAvPlayer, e apre `X.mp4` dove il gioco chiede `X.bik`.
    `binkvideomgrimpl.cpp` e `videomgr.cpp` sono quelli originali. Senza i file
    si passa al menu, come su PC. Con i filmati vitaGL lascia al decoder la
    memoria contigua (26 MB, che non usava). La copia usata per il port non ha
    i quattro file: le prove usano i loghi del primo NOLF.
    **Misurato sulla Vita:** 200 fotogrammi su 201, 140 su 141, 271 su 272,
    259 su 260; la conversione NV12→BGRA prende 9-12 ms sul suo thread (a un
    byte alla volta, da memoria non in cache, passava un fotogramma su due o
    meno). I pulsanti saltano. Il suono non è stato ascoltato da nessuno;
  - G-console: la console moderna usa un font installato, e sulla Vita non
    ce ne sono, quindi resta il font bitmap.
- **Il link dell'eboot ora manca di 8 nomi:** il renderer (`rdll_*`, le due
  interfacce di `render_a`, `CreateModelRenderObject`) e l'input
  (`input_GetManager`, `input_SaveBindings`).
- **Prossimo passo:** `main` deve costruire la riga di comando che il
  launcher moderno passa a `Lithtech.exe` (`LauncherDlg.cpp` upstream):
  `-windowtitle`, poi `-rez` per `Resources\*.rez`, `Game.rez`, `sound.rez`,
  `Game2.rez`, `GameDLL.rez`, `Sound.rez`, `GameL.rez`, `custom`,
  `GameP.rez`, `GameP2.rez`, le map pack, `nolf2src.rez`, `custom`, poi
  `+multiplayer 0` e `+ScreenWidth 960 +ScreenHeight 544 +BitDepth 32`.


### F2, 2026-12-21 (settima parte: input e renderer nullo, l'eboot collega)

- **Input.** `vita/platform/win32/win32_dinput.cpp` è un DirectInput 8 per
  tastiera e mouse di sistema (`dinput.h` in `vita/compat` ha le
  dichiarazioni complete), alimentato da `vita_dinput.h`. Ora sono portati
  anche `input.cpp`, `lt_cursor_impl.cpp` e `d3dtexinterface.cpp`. Il pad
  (`vita_padread.h`, sotto il pad XInput della variante modern) mappa:
  - L e R come grilletti (fuoco e zoom nei comandi predefiniti di
    `clientpad.cpp`);
  - il touch posteriore, metà sinistra e metà destra, come dorsali (arma
    precedente e successiva); su PlayStation TV le dorsali sono L1/R1.

  **Scelta di fedeltà:** sul PC i dorsali e i grilletti sono quattro tasti
  distinti; la Vita ha due tasti dorsali, e il touch posteriore ne fa le
  veci. Da verificare su hardware: le zone del touch posteriore vanno forse
  ristrette agli angoli in alto, perché i palmi appoggiati non cambino arma.
- **Renderer nullo** (`vita/platform/render/`), sostituto temporaneo di
  `render_a`/`render_b` finché la F3 non porta il suo:
  - `rdll_*` e una `RenderStruct` di funzioni che non disegnano. L'unica
    modalità è 960×544×32. Superfici e schermo hanno memoria vera. Le texture
    restano nel formato del file, senza conversioni;
  - `LoadWorldData` legge esattamente i byte del mondo di render, nel
    formato di `CD3D_RenderWorld::Load`/`CD3D_RenderBlock::Load`, perché
    nello stesso flusso seguono i light group;
  - i modelli ricevono un drawable che salta i byte del pezzo;
  - `D3DRenderStyles` con stili che non tornano mai NULL (con la stessa
    cache per nome dell'originale);
  - `CD3DDrawPrim` su `CGenDrawPrim`, registrato con entrambe le istanze di
    `d3ddrawprim.cpp` (Default per il gioco, Internal per console, UI e
    debug del motore).

  **I tempi misurati con il renderer nullo sono un limite inferiore, non il
  gate dei 60 fps.** `RenderScene` di D3D fa anche lavoro del motore:
  posiziona gli attachment visibili (`ProcessAttachment`, `tagnodes.cpp`),
  incrementa i frame code degli oggetti e chiama l'hook dei modelli del
  gioco. Il renderer nullo non fa nulla di questo, e la misura lo esclude.
- **Interfacce.** Le interfacce si legano per nome a runtime: un'interfaccia
  senza implementazione lascia un holder NULL, senza errori di link. Ho
  verificato due cose:
  - **abbinamento:** ogni holder dei file compilati ha una registrazione
    (`define_interface`, `instantiate_interface`, `implements_also`, le
    macro `SETUP_*SHELL` dei moduli). Ad esempio `ILTModelClient.Default` e
    `ILTSoundMgr.Client` si legano con `implements_also`. Fanno eccezione
    `ILTDirectMusicMgr`, il cui NULL il gioco controlla (`Music.cpp`;
    lacuna G-music, fino alla reimplementazione di DirectMusic, R2), e le
    interfacce che neanche upstream implementa (`ILTMath`, `ILTCollisionMgr`,
    le tre di `lterror`), NULL anche su Windows;
  - **link:** tutte le 39 registrazioni compilate (`__impl_ptr_*`) sono
    nell'eboot finale. Nessuna è stata scartata dagli archivi dei moduli.
- **Suono (lacuna G-sound).** Il driver DirectSound (`s_dx8`) non è
  compilato e non c'è ancora il mixer software, quindi il sistema audio del
  motore è NULL. Quasi cento punti lo usano senza controllo; su un PC senza
  driver si vedeva "Execution may terminate". Per questo `main` passa
  `+DisableSound 1 +DisableMusic 1`, le caselle "Disabilita" del launcher:
  il gioco salta l'inizializzazione del suono
  (`CGameClientShell::InitSound`), un percorso che esiste anche su PC.
  Dal 2026-12-22 i driver ci sono e valgono entrambi 0 (sezioni "Suono" e
  "Musica").
- **L'eboot collega:** 0 nomi mancanti. Census 954/1028.
- **Dati sulla Vita** (`ux0:data/nolf2`): i `.rez` retail. In più servono o
  il `GameDLL.rez` retail o la cartella `custom/` di una build upstream: il
  `--prepare` upstream azzera le DLL del gioco dentro `GAMEDLL.REZ`, e
  `CRes.dll`/`SRes.dll` (le risorse, lette come file PE) vengono da lì.
- **`main` e il .vpk.** `vita/platform/vita_main.cpp` fa la parte del
  launcher moderno, avviato direttamente: entra in `ux0:data/nolf2`, cerca
  gli archivi come `FindRezFiles` e chiama `WinMain` con la stessa riga di
  comando, nello stesso ordine. La riga contiene:
  - `-windowtitle` e i `-rez` (`Resources\*.rez`, gli archivi retail,
    `custom`, le patch, le map pack e `nolf2src.rez` se ci sono, `custom` in
    fondo);
  - `+multiplayer 0` e le opzioni avanzate di un'installazione nuova, ma
    con suono e musica disattivati (G-sound);
  - il display: 960×544×32 e `+Windowed 0`, così il motore non prende la
    dimensione di un desktop.

  Il log va in `ux0:data/nolf2/log.txt`. Contiene la memoria all'avvio, la
  riga di comando, i messaggi del motore e il codice di uscita di `WinMain`.
  Se `log.txt` manca, il runtime C è fallito prima di `main`: il primo
  sospetto è la dimensione dell'heap.

  `vita/platform/vita_memory.c` fissa heap newlib (256 MB) e stack del
  thread principale (4 MB). Sono prime stime, da misurare (R4).

  `ninja -C build/vita nolf2_vpk` produce `build/vita/vita/vpk/nolf2.vpk`
  (TITLE_ID `NOLF20000`, unsafe, ATTRIBUTE2=12). Non è nel build
  predefinito, come l'eboot. Senza icone per ora.

### F2, 2026-12-21 (ottava parte: il primo avvio su hardware)

Sulla Vita, con i dati retail 1.3 (SHA-256 verificati contro l'elenco
upstream), `log.txt` arriva a "Game initialized in 5.117000 seconds" e il
ciclo principale (`CClientMgr::Update`) gira fino al watchdog, a 45 s. Lo
schermo resta nero (renderer nullo). Non provati: l'input nei menu, il
caricamento di un livello, la velocità.

Ostacoli trovati, nell'ordine:

- **`stricmp` ricorsiva.** Il wrapper inline dell'engine (`ltbasedefs.h`,
  `rezhash.cpp`) chiama `strcasecmp`, e la macro di `vita_compat.h` lo faceva
  diventare una funzione che chiama sé stessa: 883 cicli infiniti
  nell'eboot, senza un avviso. Ora `-Werror=infinite-recursion`.
- **R3, accessi non allineati.** GCC fonde due letture da 32 bit vicine in
  una `ldrd`, che va in fault fuori allineamento (`CRezDir::ReadDirBlock`).
  `-fno-peephole2` lo impedisce ovunque. Restano i cast a `float*`, struct e
  64 bit: corretti `dtxmgr.h`, `KeyData.cpp`, `ScatterFX.cpp` e
  `world_shared_bsp.cpp`; altri possono emergere con i livelli.
- **DLL in file temporanei.** Il motore estrae `cshell.dll` in `csh*.tmp`:
  `LoadLibrary` ora riconosce il modulo dal nome nella tabella di export.
- **Letture dai `.rez`.** Il testo si legge a righe con un `fseek` indietro,
  e ogni lettura andava alla scheda: più di 40 s per i ClientFX. Una finestra
  da 64 KB per archivio (`CRezFile::ReadCached`) la fa in pochi secondi.
- **Font.** Il renderer nullo rifiutava `ConvertTexDataToDD`, che serve alle
  texture create dalla memoria.
- `ltmsg.dll` (retail) serve tra i dati: `vita_deploy.py data` la copia.
- Una modifica a `vita/flags.txt` non riconfigurava la build: ora sì.

**Strumenti:** `tools/vita_deploy.py run --watchdog N` installa, avvia,
aspetta e scarica log e core dump; `tools/vita_core.py` mostra dov'era ogni
thread. Il testo della console del motore va in `log.txt`.

**Prossimo passo:** caricare un livello con il renderer nullo e misurare la
simulazione (il gate dei 60 fps), prima di scegliere il renderer della F3.

### F2, 2026-12-21 (nona parte: il primo livello, la prima misura)

`c01s01` si carica (`Loaded world ... in 2.27 seconds`), entra in gioco e
gira. Renderer e suono nulli, CPU a 444 MHz, `MaxFPS 60`, `FrameTimeLog 1`,
552 frame in 16,7 s, giocatore fermo. Lavoro per frame (senza attesa del
limitatore e senza "other", che contiene la scrittura del log):

| | media | p50 | p95 | p99 | max |
|---|---|---|---|---|---|
| ms | 3,41 | 3,1 | 3,6 | 15,6 | 45,4 |

Due frame oltre 16,7 ms. Per parte (media): server 1,57, game 1,43, net
0,21, input e objects 0,10.

**Non è ancora il gate:** un solo livello, nessun combattimento, niente
suono. `c02s01` e `c07s01` si caricano, ma il watchdog li ha fermati durante
il salvataggio iniziale: nessun frame misurato. `c12s01` non provato.

Ostacoli trovati:

- **84 delle 181 classi del server mancavano** (Trigger, Dialogue, porte...).
  `LINKTO_MODULE` le tira dentro con un puntatore statico che nessuno legge:
  GCC lo elimina. Ora è `used`; le 181 classi sono tutte nell'eboot.
- **`CBankedList` allinea a 4 byte**, e GCC scrive gli oggetti con `vst1`
  a 8: data abort in `CCharacterFX`. Ora i banchi sono allineati a 8.
- **CRC di `cshell.dll`** letto un byte alla volta attraverso tutto lo stack
  dei file, a ogni avvio del server: ora a blocchi, stesso risultato.
- **Salvataggio a inizio livello** oltre 30 s in `c02s01` e `c07s01`: una
  `fseek` per oggetto, e newlib scrive sulla scheda a ognuna. `SSFile`
  compone il file in memoria e lo scrive alla chiusura.
  Provato (decima parte).
- `LoadScreenWait 0` salta l'attesa di un tasto dopo il caricamento.

**Strumenti:** `vita_deploy.py run --args "..."` aggiunge argomenti alla
riga di comando (`args.txt`); `tools/frame_stats.py` riassume
`frametime.log`.

### F2, 2026-12-22 (decima parte: quattro livelli misurati)

Stesse condizioni della nona parte, 45 s di esecuzione per livello, esclusi
i primi 2 s dopo il caricamento. Lavoro per frame in ms:

| Livello | frame | media | p50 | p95 | p99 | max | oltre 16,7 ms |
|---|---|---|---|---|---|---|---|
| `c01s01` | 530 | 3,2 | 3,0 | 3,4 | 13,1 | 17,0 | 2 |
| `c02s01` | 576 | 1,8 | 1,8 | 1,9 | 2,0 | 2,1 | 0 |
| `c07s01` | 392 | 5,6 | 5,4 | 7,0 | 18,3 | 19,6 | 5 |
| `c12s01` | 388 | 6,5 | 5,5 | 11,3 | 23,1 | 29,4 | 12 |

- **A regime la simulazione sta nel budget** (sotto 8–10 ms): si può
  passare al renderer. Nel caso peggiore misurato (`c12s01`) al resto
  restano circa 10 ms a frame, 5 al p95.
- **I picchi no.** Vengono quasi tutti dal server; `c12s01` supera i 16,7 ms
  in 12 frame su 388 (3%). Con 60 fps stabili vanno trovati e distribuiti.
- **Limiti.** Giocatore fermo, nessun combattimento, niente suono né
  rendering. Scrivere il log a ogni frame porta il ciclo a circa 30 fps:
  ogni passo simula un intervallo doppio rispetto ai 60 fps.
- Nei primi 2 s i picchi arrivano a 45–230 ms.
- **Il salvataggio iniziale funziona:** in `c01s01` il file (421 KB) si
  scrive entro un frame da circa 1 s. Non ancora provato: ricaricarlo.
- Molti core dump di fila hanno lasciato la Vita senza avviare il gioco
  (causa non accertata) finché non è stata riavviata.

**Prossimo passo:** scegliere il renderer della F3; in parallelo, i picchi
del server.

### F3, 2026-12-22 (prima parte: il renderer originale sulla Vita, senza GPU)

**Scelta.** `render_a`, il renderer Direct3D 8 del gioco, resta com'è. Sotto
c'è un `IDirect3DDevice8` ridotto scritto per il port (interfacce in
`vita/platform/d3d8`, codice in `vita/platform/render/d3d8`): tiene tutto lo
stato, con i default di D3D8, e le risorse in memoria; ogni draw va a un
backend (`d3d8_backend.h`). Niente `glTexEnv`: il backend vitaGL genererà
gli shader dallo stato.

`-DNOLF2_RENDERER=null` (default) è il renderer nullo della F2; `count` è il
renderer originale con un backend che conta i draw e non disegna: scrive
`d3d8.log`. Un metodo non implementato lo dice nel log e fallisce.

**Misure con `count`**, giocatore fermo, 444 MHz, lavoro per frame in ms:

| Livello | frame | media | p50 | p95 | p99 | max | oltre 16,7 ms | draw |
|---|---|---|---|---|---|---|---|---|
| `c01s01` | 348 | 9,4 | 9,6 | 10,6 | 23,5 | 35,1 | 7 | 360–420 |
| `c12s01` | 187 | 11,9 | 9,6 | 22,0 | 36,8 | 41,4 | 19 | 250 |

- Il codice di `render_a` costa circa 2,5 ms (`c12s01`) e 4 ms (`c01s01`)
  di CPU, di cui 0,5–1,2 del contatore. Il costo di vitaGL e della GPU si
  aggiunge e **non è ancora misurato**.
- 46–59 shader distinti per livello (dipende da quanto dura la prova), fino
  a 3 stadi di texture; nessun pixel shader visto finora.
- Picco di 649 draw a inizio livello (749 in una prova più lunga).
  Texture 16–18 MB, vertici 4–5 MB.
- La prima versione del contatore componeva stringhe a ogni draw e portava
  la media a 21 ms: quei numeri non valgono.
- Da capire: `Error loading texture 72x96x2446` in `c12s01`.

`vita_deploy.py run --watchdog N --clean` chiude il gioco dopo N secondi
senza core dump.

**Prossimo passo:** il backend vitaGL, nell'ordine Clear/Present, font e
menu, texture, mondo, modelli.

### F3, 2026-12-22 (seconda parte: il backend vitaGL)

`-DNOLF2_RENDERER=gl` disegna con una copia propria di vitaGL
(`tools/build_vitagl.sh`: commit e opzioni fissati, in `build/vitagl`; quella
dell'SDK non è usata). Gli shader Cg sono generati dallo stato D3D8
(`d3d8_shader.cpp`) e tenuti in `ux0:data/nolf2/shader_cache`; uno nuovo
costa 0,3–0,7 s la prima volta, 4–7 ms poi.

**Texture.** I livelli sono scritti dalla CPU nella memoria di vitaGL. La sua
`glCompressedTexImage2D` copia ogni livello DXT con la GPU mentre il livello
dopo può spostare il blocco: caricando `c01s01` l'heap si corrompeva (core
dump in `malloc`); con la scrittura diretta il livello si carica.

**Requisiti.** 960×544 nativi. L'interfaccia resta 4:3 e centrata (M-G2);
anche l'immagine del titolo, prima stirata, ora ha i margini neri. I film
non sono ancora riprodotti. `ATTRIBUTE2=12` verificato nel `param.sfo`. Il
quarto core è disponibile con CapUnlocker (`main: fourth core` in `log.txt`),
ma **nessun lavoro del gioco è ancora distribuito sui core**: simulazione e
disegno stanno sullo stesso thread.

**Misure con `gl`** su `c01s01`, 444 MHz, senza input, suono nullo, shader
in cache, durante la **scena introduttiva** (non il gioco giocato): 764 frame dopo il caricamento, 7 oltre 17,7 ms, tutti ai cambi di
scena (texture e shader: fino a 272 ms). Tratto più pesante: 420 draw, circa
16 ms di CPU per frame, cioè **meno di 1 ms di margine**. I 60 fps qui
reggono, ma non sono dimostrati per il gioco giocato, il suono e gli altri livelli.

Attenzione alle misure: `frametime.log` e `d3d8.log` scrivevano sulla scheda
durante il gioco (28–31 ms a frame il primo). Ora restano in memoria fino
alla chiusura del watchdog; con un crash le ultime righe si perdono.

`vita_deploy.py run` accende lo schermo e lo spegne sempre alla fine.

### F3, terza parte: thread di disegno ed effetti

**Thread di disegno.** Tutte le chiamate a vitaGL stanno nel thread
`nolf2_draw` (core 1); il gioco (core 0) scrive i comandi in un anello da
4 MB e può stare avanti al massimo di un frame. Il collector di vitaGL è sul
core 2. Il quarto core è disponibile ma non ha ancora lavoro.

- Menu, frame 200 e 700: identici pixel per pixel alla versione a un thread.
- `c01s01`, scena introduttiva, ~420 draw, ultimi 200 frame della prova:

| ms a frame | un thread | thread di disegno | con gli effetti |
|---|---|---|---|
| render sul thread del gioco | 10,2–10,4 | 8,1–8,2 | 8,1–8,2 |
| di cui registrare i comandi | – | 4,2 | 4,2 |
| disegno sul core 1 | – | 3,9 | 3,9 |
| margine medio (`limit`) | 0,2–0,4 | 1,7 | 0,7–1,0 |

Il guadagno è piccolo: il gioco spende ancora 4,2 ms a registrare (stato,
hash, costanti). Restano frame oltre 17,7 ms (1–6 negli ultimi 200): i 60 fps
fissi non sono raggiunti. **Prossimo passo:** spostare hash e costanti sul
thread di disegno.

**Effetti (ClientFX).** Il gioco non ne caricava nessuno: `LoadFxDll` sta in
`#ifdef WIN32`, che il port non definisce, e senza rispondeva "riuscito". Era
la causa dello sfondo nero del menu (`MainBackFX`). Tutte le misure dei
livelli prima di questa sono senza effetti. Ora il modulo si carica, `c01s01`
mostra cascata e aloni, il menu passa da 14 a 92 draw; lo sfondo del menu non
è ancora stato fotografato.

**Crash alla chiusura.** 2 prove su 9, dopo il messaggio finale del watchdog:
`sceKernelExitProcess` mentre il thread era dentro sceGxm (un terzo dump,
troncato, non è leggibile). Ora il watchdog ferma prima il thread di disegno:
compila, da provare sulla Vita.

**Mancava** (vedi in fondo): render target, bump, pixel shader, gamma. Resta il
confronto con la build PC. Da `c12s01`: `GL error 501:
cube upload`, `Error loading texture 72x96x2446`; da `c01s01`:
`fx/waterfall2.ltb` con intestazione non valida. Gioco giocato mai misurato.

### F3, quarta parte: un core per ogni stadio

CPU a 444 MHz, bus e GPU a 222: impostati all'avvio e confermati dai log.

| Core | Lavoro |
|---|---|
| 0 | gioco e `render_a`; per ogni draw registra solo lo stato cambiato |
| 1 | `nolf2_draw`: tutte le chiamate a vitaGL |
| 2 | `nolf2_prepare`: hash, programma, costanti, chiavi dei sampler |
| 3 (CapUnlocker) | collector di vitaGL; senza CapUnlocker torna sul core 2 |

`nolf2_prepare` tiene una copia dello stato del device, aggiornata dai draw, e
completa ogni comando sul posto: il thread di disegno lo segue sullo stesso
anello. Il gioco resta al massimo un frame avanti. A ogni frame lo stato va
intero (matrici di palette e luci escluse).

Il core 3 è quasi scarico: ci andranno suono e
decodifica. Simulazione e `render_a` restano sul core 0, nell'ordine
dell'originale; per dividerli serve prima un profilo delle loro parti.

**Strumenti per la prova.**

- `vita_deploy.py run --check-state`: a ogni draw confronta la copia dello
  stato con il device; `d3d8.log` conta le differenze (attese: 0). Rallenta:
  non vale per i tempi. Le immagini di riferimento sono di prima degli
  effetti e non si possono più confrontare.
- `d3d8.log`, ogni 120 frame: tempi del thread del gioco per parte
  (`vita/platform/nolf2_prof.h`), per scegliere cosa portare sul core 3.
- All'avvio un thread di prova gira sul core 3; se non parte, il collector va
  sul core 2. vitaGL non controlla la creazione del suo thread e senza si
  bloccherebbe dopo pochi frame.

**Provata sulla Vita, 2026-12-22** (7 prove, tutte chiuse senza core dump; prima
del fermo ordinato erano 2 crash su 9). Copia dello stato: 0 differenze in
`c01s01`, `c12s01` e menu. Il thread di prova gira sul core 3. Con gli
effetti, ultimi 200 frame di ogni prova, ms a frame:

| | `c01s01` prima | `c01s01` ora (2 prove) | `c12s01` ora |
|---|---|---|---|
| render sul thread del gioco | 8,1-8,2 | 6,4-6,7 | 4,7 |
| di cui registrare i comandi | 4,2 | 2,3-2,5 | 1,4 |
| preparare, core 2 | - | 3,2 | 2,3 |
| disegno, core 1 | 3,9 | 3,8-3,9 | 2,3 |
| margine medio (`limit`) | 0,7-1,0 | 2,2-2,3 | 4,6 |
| frame oltre 17,7 ms | 1-6 | 1 | 3 (prima 22) |

Una terza prova di `c01s01`, su un tratto più leggero, dà 3,2 ms di margine e
1 frame oltre. Scena introduttiva o giocatore fermo, senza suono: non è il
gioco giocato.

Dove va il resto del core 0 (`c01s01`): special fx 3,2-3,6, mondo 2,1-2,3,
modelli 2,1-2,3, server 2,0, traslucidi 1,4, clientfx 0,8, giocatore 0,7. La
voce più pesante è `CSFXMgr::UpdateDynamicSpecialFX`: **prossimo passo**,
misurarla per tipo di effetto e vedere se il calcolo si separa dalle chiamate
al motore, per darlo al core 3. In `c12s01` pesa il server (4,2).

Lo sfondo animato del menu si vede (`capture_550`). Resta `GL error 501: cube
upload` in `c12s01`.

### F3, quinta parte: le onde dell'acqua sul core 3

`c01s01` ha una superficie d'acqua di 150x70 punti (letta dal file del
livello), ricalcolata a ogni frame da `CPolyGridFX::UpdateWaveProp`: calcolo
puro sui buffer dell'effetto. Ora lo fa il core 3, con lo stesso codice e la
stessa modalità in virgola mobile, mentre il gioco prosegue; `rand()` e le
onde dei modelli restano sul thread del gioco, nello stesso ordine.

`nolf2_job.h`: `Nolf2JobStart` affida un lavoro, `nolf2_job_wait` aspetta
prima che qualcuno legga o liberi i dati (disegno della griglia,
`GetPolyGridInfo`, distruttori). Se il core 3 non ha ancora preso il lavoro,
lo fa chi aspetta: senza CapUnlocker il gioco funziona come prima.

`d3d8.log` riporta ora anche i tempi degli effetti per tipo, l'attesa del
core 3 e il lavoro che ha fatto. Provato sulla Vita il 2026-12-22: gli effetti
speciali passano da 3,6 a 1,1 ms a frame in `c01s01`; il core 3 prende tutti i
lavori (120 su 120).

### Suono: il driver originale su un DirectSound scritto per la Vita

`s_dx8.cpp`, il driver del gioco, si compila così com'è (blocchi Vita minimi)
ed è un quinto modulo dell'eboot, `snddrv`. Sotto ha tre pezzi in
`vita/platform/sound/`:

- `dsound_mixer.cpp`: DirectSound 8 in software. 48 kHz stereo, blocchi di 512
  campioni, un thread sul core 3 (core 2 senza CapUnlocker). Distanze, volume e
  pan come DirectSound; l'ascolto 3D (ritardo, attenuazione e filtro
  dell'orecchio lontano) **approssima** l'HRTF di Microsoft, non lo copia.
- `msacm_vita.cpp`: MP3 con minimp3 (CC0) e IMA ADPCM. Confronto con
  `afconvert` su 100 MP3 e 30 IMA presi a caso dal gioco: 94 MP3 e 30 IMA
  coincidono (correlazione > 0,98); gli altri 6 MP3 macOS non li apre.
- `mmio_vita.cpp`: la lettura dei file RIFF di winmm.

I flussi decodificano solo i primi 3/8 di secondo sul thread del gioco, il
resto sul thread dei flussi: il picco scende da 60 a 15 ms.

Un file `soundlog.txt` nella cartella dei dati fa scrivere `sounddump.wav`.

Vita, 2026-12-22: `c01s01` mediana 12,3 ms, p95 14,5 (senza suono e con
l'acqua sul core 0: 13,5 e 14,9), fino a 8 voci, mixer 1,0 ms ogni 10,7 del
core 3, nessun ritardo; `c12s01` mediana 11,5, p95 17,9.

**Lacune:** riverbero EAX (non c'è, come su un PC senza EAX).
Nessuno ha ancora ascoltato il risultato sulla console.

### Crash negli script di texture

`va_arg(vl, ETextureScriptChannel)`: GCC ne fa un'istruzione che interrompe il
programma, MSVC legge un `int`. Cinque livelli su 53 si fermavano lì; corretto
e riprovato su Vita3K (`c05s03`, `c06s01`, `c10s01`, `c13s01`, `c15s01`).

### Musica: il gestore originale su un DirectMusic scritto per la Vita

I tre file originali (`ltdirectmusic_impl.cpp`, `ltdirectmusicloader.cpp`,
`ltdirectmusiccontrolfile.cpp`) sono compilati: scelta dei segmenti,
intensità e transizioni sono quelle del gioco. Sotto, in `vita/platform/sound`:

- `music_core.cpp`, senza dipendenze dalla Vita: legge i `.SGT` (tempo,
  battute, onde, curve di volume CC7/CC11), mette in fila i segmenti con i
  confini di DirectMusic e legge le onde a pezzi, in anticipo.
- `dmusic_vita.cpp`: le interfacce COM che il gestore usa. Un thread sul core 3
  legge e decodifica; il mixer del suono aggiunge il risultato.

Il caricatore dà a un'onda il posto del suo file nel `.REZ` invece di leggerla
tutta. `HandleSegmentNotification` ora restituisce il riferimento di
`GetSegment`: prima ogni segmento restava in memoria.

**Prove sul Mac:** 1542 segmenti letti senza errori; catena
esplorazione, transizione, combattimento, silenzio con inizi e fini esatti;
un'onda coincide con `afconvert` (correlazione 0,9987, volume atteso).

**Prove di gioco:** su Vita3K `c01s01`, `c05s03` e `c13s01` suonano e cambiano
intensità. Sulla Vita `c01s01`: fino a 3 onde insieme, 0 ritardi, 0 vuoti,
lettura e decodifica fino al 5,7% del core 3; mediana 12,2 ms, p95 13,4.

**Ipotesi:** le code delle onde suonano oltre la fine del segmento anche senza
`NOINVALIDATE`; la documentazione parla solo di note e curve.

**Lacune:** nessuno ha ascoltato la musica sulla console; nel gioco mancano già
in origine due onde (`IndiaEndTb.wav`, `IndiaEndNTb.wav`).

**Blocco all'avvio, corretto.** Con la musica il gioco a volte si fermava
durante il caricamento, con tutti i thread addormentati sulla variabile di
condizione dei pthread usata da `win32_sync.cpp`. Una prova con tre thread che
si passano eventi, sulla Vita: con il codice vecchio fermi entro il primo
secondo, con quello nuovo (un semaforo del kernel per ogni thread in attesa)
6100 scambi al secondo per 20 secondi. Il difetto c'era già senza musica.
Avvii di `c01s01` sulla Vita: prima 3 bloccati su 6, dopo 5 riusciti su 5.

### Comandi, salvataggi, cambio di livello (Vita3K)

Lo script dei comandi (`vita_padscript.h`) accetta anche `key=N` (un tasto di
Windows) e `con COMANDO` (la console del gioco). Risultati, 2026-12-22:

- levette: il personaggio si sposta e gira (`GetPos` prima e dopo);
- F6 e il menu di pausa, solo con i tasti della Vita, scrivono `Quick.sav`;
- F9 e conferma: si torna alla posizione salvata. La finestra di conferma
  risponde solo alla tastiera, ma sulla Vita F9 non c'è: si carica dal menu;
- nuova partita dal menu, poi `ExitLevel` due volte: `c01`, `c01s01`,
  `c01s02`, `c02s01`, con il file che conserva lo stato (`Kpalv.sav`).

Da provare: salvataggi con nome, caricamento dal menu, uscite vere dei
livelli, fuoco e oggetti, tutto questo sulla console.

### Ombre, bagliori, acqua increspata, gamma (Vita3K)

- **Disegno su texture.** Una texture `D3DUSAGE_RENDERTARGET` ha un framebuffer
  di vitaGL. La profondità dello schermo si conserva fra una scena e l'altra
  solo con le ombre accese (`nolf2_r_keep_depth`): costa traffico di memoria.
- **Pixel shader.** I tre del gioco (`screenglow`, `blurshadow`, `envbumpmap`)
  sono riscritti in Cg e riconosciuti dal checksum dei loro token.
- **Bump a pipeline fissa** (`BUMPENVMAP`, anche con luminanza). Le mappe si
  convertono come nell'eseguibile originale (`0x56d83f`: rosso in u, verde in
  v). Compila nella prova all'avvio; in un livello non è ancora comparso.
- **Gamma.** Solo se diversa da 1 il fotogramma va su una texture e un ultimo
  passaggio la porta sullo schermo. Il compilatore non accetta le forme provate
  di `FRAGCOLOR`, che avrebbe evitato la copia.
- **Corretto:** `GL error 501: cube upload`. vitaGL non accetta cubi BGRA a 32
  bit: gli ambienti riflessi con quel formato non si caricavano.

Risultati, 2026-12-23, nessun errore GL: `c01s01` con bagliore (3 cambi di
bersaglio a fotogramma), con ombre e gamma 1,5 (10 cambi); acqua in `c12s01` e
`c15s01`. Con le impostazioni di partenza `ModelShadow_Proj_Enable` e
`BumpMapPolyGrids` sono 0.

**Ombre e bagliori più leggeri** (`vita/platform/d3d8/nolf2_gather.h`). Le ombre
e il bagliore ridisegnano il mondo una sezione alla volta con gli stessi stati:
ora gli indici delle sezioni si copiano in un solo disegno per vertex buffer (le
ombre per blocco e shader, il nero del bagliore per tutto il mondo; una sezione
che brilla fa prima disegnare il nero in attesa). Una sezione il cui riquadro sta
tutto fuori dalla texture dell'ombra, o tutto a un'estremità della dissolvenza,
verrebbe moltiplicata per uno e si salta (circa l'80%). Vale solo con
`BackFaceCull 0`, come nel menu, per l'unione; lo scarto vale sempre.
Sulla Vita, stessa inquadratura con e senza: pavimento, muri e auto identici al
pixel. Scena iniziale di `c01s01`, 10 s: ombre medie da 880 a 607 disegni,
mediana da 17,3 a 16,3 ms, fotogrammi oltre 17,5 ms da 184 su 483 a 50 su 558
(in 28 su 50 la parte cresciuta è `present`, un'attesa probabilmente della GPU). Ombre e bagliori insieme: da 1330 a 840 disegni,
ma ancora 28 ms, perché il limite è la GPU (7 destinazioni a fotogramma, attesa
in `present` di 13-14 ms). Il profilo di partenza resta quindi quello originale,
con entrambi spenti. Il livello parte e gira anche con i filmati installati (la
memoria contigua ceduta a SceAvPlayer).
Mai eseguiti finora: una sezione di mondo che brilla (in `c01s01` e `c12s01` sono
tutte nere) e un'ombra ortografica. Da provare anche un livello avviato dopo aver
visto i loghi nella stessa sessione.

**Qualità massima in partenza.** `CPerformanceMgr::Init` sceglieva il preset 0,
«alte prestazioni»: texture dimezzate o ridotte a un quarto, niente trilineare,
ombre, luci dinamiche, neve, vegetazione. Tutte le misure di questo documento
precedenti a questa nota sono a quel dettaglio. Ora si parte dal preset 2, il
migliore dell'originale; un profilo salvato senza `VitaDefaults` lo prende una
volta. I preset non cambiano più la risoluzione (il migliore avrebbe chiesto
1024x768). Su Vita3K, 8 livelli: heap fino a 164 MB su 256, texture caricate fino
a 28 MB, fino a 1629 disegni a fotogramma (`c08s01`). Tempi sulla Vita: da
misurare. Il livello di ombre più alto del menu (3: texture da 512) non è nel
preset e non è provato.

Il bagliore (`ScreenGlowEnable`) nel gioco pubblicato non si accende mai: chi lo
comandava, `BeginSpyVision`, è commentato dal 22/6/2002 e il menu non lo offre.

Antialiasing: `AntiAliasFSOverSample` 2 o 4 (menu dello schermo) arriva a
vitaGL, che lo prende solo all'avvio. Spento finché non è misurato. Anisotropico:
non disponibile in vitaGL.

**Ombre e bagliori prima dello schermo** (`d3d_PrepareTextures` in
`drawobjects.cpp`). L'originale lascia la scena dello schermo a metà per ogni
gruppo di ombre (una sola ombra sfumata per volta, con due texture) e poi per il
bagliore: ogni volta la GPU salva e ricarica l'immagine, e con le ombre anche la
profondità. Ora, messi in coda gli oggetti e prima di disegnare il mondo, si
fanno tutte le texture; lo schermo è una scena sola. Venti posti per le texture
delle ombre, creati al primo uso (un filmato di gioco chiede fino a 10 ombre);
oltre quelli, o senza limite di ombre, si torna al vecchio ordine. La
cancellazione dello schermo aspetta il suo primo disegno (`FlushClears`).
Nella stessa inquadratura, con e senza, ciò che è fermo è uguale, a meno di una
riga sottile su un muro lontano (al massimo 6 livelli su 255). Eseguiti sulla
Vita anche con cinque ombre insieme; la gamma con il nuovo ordine solo su Vita3K,
senza errori.

Sulla Vita, dal momento in cui le ombre si accendono alla fine della prova. I
confronti con prima riguardano tutta la modifica (venti posti, cancellazione
rimandata, ordine); `fin1` aveva in più i filmati installati.

| Scena | Mediana | 95% | Oltre 17,5 ms | Prima |
|---|---|---|---|---|
| `c01s01`, ombre medie | 15,1 | 16,1 | 29 su 1269 | 16,6 / 32,8 / 104 su 1165 |
| `c01s01`, ombre e bagliori | 21,2 | 29,0 | 863 su 885 | 28,3 / 33,4 / 691 su 701 |
| `c12s01`, ombre medie | 14,3 | 20,5 | 127 su 1341 | non misurato |
| `c12s01`, ombre e bagliori | 18,9 | 33,3 | 371 su 507 | non misurato |

Il solo ordine, alternato nella stessa corsa con il resto già presente, conta
poco: ombre medie, 95% da 17,2 a 16,3 ms; con i bagliori, mediana da 22,5 a 21,6.
Senza effetti `c01s01` sta a 12,3 ms di mediana. Nella prima inquadratura di
gioco (2 s per voce): niente 11,5, sole ombre 12,2, soli bagliori 14,5, entrambi
16,6 ms, cioè senza margine; con `ScreenGlowFilterSize` 4 invece di 28, 15,8.

**Sulla Vita**, 2026-12-23. Forme di prova giuste (verso, facce nascoste,
sfocatura, spostamento del bump); viste nel gioco l'ombra di un personaggio in
`c01s01` (e la stessa inquadratura senza), il bagliore della cascata con gamma
1,5, il mare di `c15s01`. Il bump a pipeline fissa compare in `c01` (Vita3K):
41 texture su 71 citano una mappa che nei dati di vendita non c'è, e il motore
ripiega sul riflesso semplice.

Tempo di lavoro per fotogramma, `c01s01`, scena introduttiva, ms:

| Impostazioni | p50 | p95 |
|---|---|---|
| di partenza (tutto spento) | 12,3 | 13,6 |
| ombre medie del menu (sfocate, 256, due) | 16,9 | 30,9 |
| ombre, bagliore e gamma (con `BackFaceCull` 1) | 28,8 | 33,4 |

**Corretto:** ombre e luci mobili aggiungono pochi indici a un buffer dinamico
prima di ogni disegno, e il backend lo rimandava intero: 2,5 MB a fotogramma,
circa 50 ms e la memoria principale di vitaGL quasi finita. Ora il disegno
porta con sé solo gli indici che legge.

**Da fare:** ridurre il costo (con le ombre i disegni raddoppiano), poi
scegliere il profilo iniziale. Il confronto con la build PC non è stato fatto.

### Renderer in due metà: frontend e backend

Il thread del gioco (frontend) non disegna più: registra in un pacchetto ciò
che il motore chiede al renderer, con una copia di tutto quello che serve. Un
thread a parte (backend, `nolf2_scene`) esegue il pacchetto con il renderer
originale mentre il gioco calcola il fotogramma successivo. I pacchetti sono
due: il gioco sta avanti al massimo di un fotogramma. Una volta consegnato, un
pacchetto non lo scrive più nessuno. L'idea del buffer con un solo proprietario
alla volta viene dal port di Resident Evil 4 di Rinnegatamante (CC0).

| File (`vita/platform/render/frame/`) | Contenuto |
|---|---|
| `nolf2_frame` | pacchetti, thread, attese |
| `nolf2_front` | le funzioni del renderer viste dal motore: registrate o sincrone |
| `nolf2_scene` | la scena: cattura nel frontend, disegno nel backend |

**La scena.** Il frontend trova ciò che è visibile e mette in posa i modelli
con le funzioni del motore, poi copia gli oggetti trovati (matrici dei nodi,
particelle, altezze dell'acqua, linee, luci, vertici degli effetti). Il backend
disegna dalle copie. Le variabili globali usate da entrambi sono doppie, scelte
da `nolf2_side()`. Texture e pixel shader li carica solo il thread del gioco,
con il backend fermo; così anche la liberazione di modelli, sprite, texture,
mondo e stili. Una scena con strumenti di debug accesi, `Canvas` o una lista di
oggetti propria viene disegnata come prima, in modo sincrono.

| Core | Lavoro |
|---|---|
| 0 | gioco, visibilità, pose, copia della scena |
| 1 | `nolf2_draw` (vitaGL) e `nolf2_prepare` |
| 2 | `nolf2_scene`: il renderer del motore |
| 3 (CapUnlocker) | collector di vitaGL, onde, suono, musica |

**Verifica.** Con `-DNOLF2_SCENE_CHECK=ON`, ogni 40 fotogrammi la stessa scena
viene disegnata dal pacchetto e direttamente, e si confrontano i checksum di
ogni draw: chiamata, vertici passati, stati, texture, camera, matrici, luci,
costanti. Il backend però è fermo durante il confronto: questa prova non cerca
corse tra i due thread. Dei buffer dinamici si confronta il contenuto; quelli
statici si danno per buoni.

Vita3K, 2026-12-23: tutti i 53 livelli, circa 50 s l'uno (da 22 a 59 confronti a
livello), nessuna differenza. In `c04s03` e `c05s02` un disegno in più o in
meno compare anche tra due scene dirette di seguito: è un draw spezzato dove un
buffer dinamico ricomincia da capo. Con la verifica spenta, livelli giocati da
script per 90 s (un'uscita di livello e un caricamento compresi): nessun crash.

**Sulla Vita**, 2026-12-23, qualità massima, `c01s01`, gioco dopo la scena
introduttiva, giocatore fermo; stessa prova, finestre di 4 s:

| | prima | due metà |
|---|---|---|
| fotogramma, mediana | 19,9-20,3 ms | 16,7 ms |
| fotogramma, 95% | 20,8-21,6 ms | 32,5-32,9 ms |
| oltre 17,5 ms | tutti (596 su 596) | 84 su 639 |
| lavoro del thread del gioco | circa 19,5 ms | circa 13 ms |

**I 60 fps non sono ancora fissi:** circa un fotogramma su otto salta un
aggiornamento dello schermo. `nolf2_draw` passa in media 7,5 ms a fotogramma
dentro `vglSwapBuffers`, e il backend 6 ms ad aspettarlo: resta da capire quanto
è la GPU e quanto l'attesa dello schermo.

`c12s01`, una sola prova e senza confronto con prima: 10-12 ms di mediana
all'inizio, poi un tratto di circa 16 s a 19-23 ms (con blocchi di 0,4 e 0,9 s),
quindi 14,3 ms. Quel tratto è da capire.

`nolf2_prepare` sul core 3 non conviene: 136 fotogrammi oltre su 654, contro 84
su 639, perché toglie tempo ai lavori del gioco.

### Verso i 60 fps fissi alla qualità massima (2026-12-23)

Misure sulla Vita. `NOLF2_GPU_PROF=ON` (`vita/platform/gpu_prof.c`) dà il tempo
della GPU scena per scena.

**GPU.** `c01s01`, stessa vista, giocatore fermo: da 18,3 ms a 14,0-14,6.

- Colori degli shader in `half4`, coordinate in `float`: 16,7 ms.
- Ombre disegnate solo dove possono scurire: triangoli filtrati e rettangolo di
  ritaglio esatto. Su Vita3K circa 7,9 milioni di punti controllati, nessuno
  perso.

**Log.** `log.txt` veniva scritto sulla scheda riga per riga dal thread del
gioco. Ora va in memoria e lo scrive `nolf2_log` ogni 100 ms. In `c01s01` i
fotogrammi oltre 17,5 ms passano da 96 su 1610 a 30 su 1856 (altra prova, stesso
livello: 18 su 1770).

**Particelle.** Una draw che usa pochi vertici di un buffer dinamico spediva
tutto il buffer: in `c12s01` 2-3 MB a fotogramma, ora 0-4 KB.

**Neve.** In `c03s01` sono circa 19000 triangoli a fotogramma, copiati quattro
volte. Ora (`SnowFX.cpp`, `drawvolumeeffects.cpp`):

- si saltano quelli fuori dall'inquadratura e quelli con alpha 0, che l'alpha
  test scarta: ne resta circa il 44%. Confronto con la lista completa su Vita3K:
  21 milioni di triangoli con il primo filtro e 13,5 con la versione NEON,
  nessuno perso, gli altri identici byte per byte;
- li genera il core 3, a zone, mentre il gioco prosegue; chi ne ha bisogno (il
  renderer per disegnarli, il gioco per liberarli) finisce le zone rimaste;
- vanno direttamente nella memoria della GPU (`nolf2_r_verts`, blocchi che
  cambiano proprietario), scritti una volta sola. Senza un blocco libero si usa
  il pacchetto.

| `c03s01`, mediane di 4 s | prima | dopo |
|---|---|---|
| fotogramma | 27,7-30,5 ms | 15,0-17,9 ms |
| copia della scena | 10,9 ms | 1,2-1,3 ms |
| caricamenti | 7,4-7,5 ms | 0 |
| backend | 28,0-28,7 ms | 16,7 ms |

Nel giro "dopo" le scene d'ombra erano 2 invece di 4. A parità di ombre (2),
l'ultimo passo da solo porta il backend da 18,4 a 16,7 ms.

**Restano sopra 16,7 ms:** `c03s01` in parte (71 fotogrammi su 147 in una
finestra) e i tratti con circa 860 draw di `c12s01` (18-19 ms). Lì il limite è
il backend insieme al thread del gioco, non la GPU (10-13 ms).

Due ipotesi scartate dalle misure, non inserite: i modelli ad animazione di
vertici e le luci che lampeggiano non c'entravano con i caricamenti.

### Il thread del gioco in `c03s01` (2026-12-23)

Dopo la neve, a limitare `c03s01` è il thread del gioco (circa 18 ms), non il
backend: quasi non lo aspetta (0-0,4 ms nella maggior parte delle finestre).
Misure sulla Vita, per fotogramma:

| Voce | ms | Nota |
|---|---|---|
| visibilità degli oggetti | 2,9 | 350 oggetti, 210 con il test di occlusione completo (1,8 ms) |
| aggiornamento server -> client | 2,0 | quasi tutti oggetti che non sono cambiati |
| luci dei modelli | 0,8-2,3 | di cui raggi verso il sole 0-1,5 (solo per chi si muove) |
| animazioni dei modelli, lato server | 0,7-1,2 | |
| ricerca degli occlusori | 0,2 | da non toccare |

Una porta girevole costa circa 3 ms per aggiornamento: un picco, non una media.

**Fatto e misurato sulla Vita** (`c03s01`, giocatore fermo, dal secondo 52 al
70, fotogrammi oltre 17,5 ms). I giri variano molto tra loro: un primo giro di
9 secondi dava il 10% di ritardi, il successivo, con in più i raggi del sole,
il 31% nello stesso tratto. Il primo valore era fortuna, non vale.

| | prima (`rb`) | dopo (`s3`) |
|---|---|---|
| fotogrammi in ritardo, 52-61 s | 45% | 31% |
| fotogrammi in ritardo, 61-70 s | 57% | 19% |
| p95, 61-70 s | 22,4 ms | 19,1 ms |
| parte del gioco che prepara la scena, 61-70 s | 7,0 ms | 5,3 ms |
| preparazione dei draw | 6,1-7,0 ms | 4,2-4,6 ms |

Dove cadono i ritardi rimasti: 185 su 232 in quattro secondi (56, 59, 60 e 64),
quelli in cui il server sale da 4,4 a 6-7 ms perché una porta girevole si apre
o si chiude. Negli altri secondi sono circa il 6%.

`c12s01`, 62-72 s: ritardi dal 21% al 13%.

Le modifiche:

- occlusione: una risposta rapida dagli otto angoli proiettati, uguale a quella
  del test completo in tutti i circa 300.000 casi confrontati; il 2-4% passa
  ancora dal test completo;
- server: nessun pacchetto per gli oggetti immutati, una passata sola;
- preparazione dei draw (core 1, 6-7 ms più 8-9 di disegno): chiave dello
  shader, costanti e campionatori ricalcolati solo se cambia uno stato da cui
  dipendono; 0 differenze in 2.400 fotogrammi di `c01s01`, `c03s01`, `c12s01`.

Il flag "livello cambiato" delle texture, misurato sulla Vita, toglie 0,6-0,7 ms
alla registrazione. Un anello dei comandi da 1 MB invece di 4 non cambia nulla.

Misurati anche i raggi verso il sole (diritti al modello principale del mondo,
stesso punto e poligono in circa 8.400 raggi) e la lettura anticipata dei dati
di rete: sono compresi nella colonna "dopo".

**Porte e altri pezzi di mondo in movimento, misurato sulla Vita.** La porta di
`c03s01` ha 353 punti, 264 piani e 296 poligoni, e a ogni passo la sua
trasformazione era chiesta circa 13 volte. Ora si salta se il risultato c'è già
(circa il 44% delle chiamate) e il resto è in NEON; uguale bit per bit in 10.000
chiamate. Fotogrammi oltre 17,5 ms, due giri con la stessa build:

| | prima di tutto | senza la correzione | giro 1 | giro 2 |
|---|---|---|---|---|
| 52-61 s | 45% | 31% | 14% | 10% |
| 61-70 s | 57% | 19% | 7% | 9% |

Restano: nel secondo peggiore la porta costa ancora circa 2,5 ms (server da 4,5
a 7,0 ms), da scomporre; il backend tra 15,3 e 16,0 ms, vicino al limite; la
parte dei raggi dentro il BSP (0,7 ms).

**Porte, secondo passo** (misurato sulla Vita, vedi sotto)

- Prima di muoversi la porta prova la nuova posizione e chiede chi tocca; il
  chiamante guarda solo i giocatori. Se nella sfera non ce n'è nessuno il
  risultato è già noto: niente prova. Da circa 25.000 a 500 µs ogni 40 passi.
- Punti e piani trasformati quattro alla volta, uguali bit per bit.
- Scartato: escludere gli oggetti fuori dal riquadro della porta. Un caso su 800
  dava un risultato diverso: `WorldPolyIntersectsAABB` ha due spigoli con gli
  indici scambiati e può dire "tocca" anche fuori. L'originale fa così e il port
  deve restare uguale.
- Resta: quando un personaggio attraversa la porta, i confronti con i poligoni
  durante la rotazione (circa 0,5 ms a passo su Vita3K).

Misurato sulla Vita, `c03s01`, giocatore fermo, fotogrammi oltre 17,5 ms (il
secondo giro ha i contatori della porta accesi):

| | primo passo | secondo passo |
|---|---|---|
| 52-61 s | 14% e 10% | 5% e 3% |
| 61-70 s | 7% e 9% | 10% e 13% |

Nel tratto finale il secondo passo non migliora nulla. I ritardi stanno al
secondo 64-65, dove la porta incide poco e la somma del thread del gioco è al
limite: server 4,6-5,2 ms, gioco 4,4-4,8, scena 5,8-6,0. Serve circa 1 ms in
meno su tutto il thread, non un'altra correzione mirata.

Costo della porta ora, per passo: circa 1 ms (6 trasformazioni da 0,1 ms più i
contatti); da 1,3 a 1,8 ms quando un personaggio la attraversa, quasi tutto in
confronti con i poligoni. Restano anche fotogrammi isolati lenti: 46-48 ms a
circa 54 s (gioco 32 ms) e scena a 9-14 ms, cause non ancora cercate.

### Lista degli oggetti da mandare, voci decodificate mentre suonano (2026-12-23)

**Server.** In `c03s01` il server visitava 1.113 oggetti a fotogramma per
mandarne 416, di cui 5 cambiati. `s_client.cpp` tiene ora la lista già
filtrata, nell'ordine del giro, e la rifà solo quando cambia
`ObjectMgr::m_nSendAge`: creazione e distruzione, flag che contano
(`FORCECLIENTUPDATE`, `VISIBLE`, `SOLID`, `RAYHIT`), `m_NetFlags`, messaggio
dell'effetto speciale, modello, attacchi, ingresso e uscita dal mondo.
`CF_FLAGS` è chiesto ogni volta. Vale solo per il client locale.
Chi scrive uno di quei dati per una strada nuova deve cambiare l'età.
Confronto con il giro originale a ogni fotogramma, su Vita3K: 0 differenze in
`c01s01`, `c03s01`, `c12s01`, con spari, F6 e F9, cambio di livello. La lista è
rifatta in circa l'1% dei fotogrammi, fino al 6% subito dopo il caricamento.

**Voci.** Gli scatti da 46-55 ms verso il secondo 54 di `c03s01` hanno 32 ms
nel gioco: è la decodifica MP3 di una frase intera, che il motore fa quando
le labbra chiedono i campioni (`ci_GetSoundData`). Ora
(`nolf2_late.h`) si decodifica subito solo il primo decimo di secondo; il resto lo
fa un thread sul quarto core, sotto la priorità dei lavori del fotogramma. Il
mixer aspetta ciò che non c'è ancora, e le labbra si fanno decodificare il
tratto che leggono. Campioni identici alla decodifica intera: 5 suoni, 0
differenze; nessuna attesa delle labbra.

Misurato sulla Vita, `c03s01`, giocatore fermo (v1 pulita, v2 con cronometri):

| | prima (w3, w3d) | v1 | v2 |
|---|---|---|---|
| 52-61 s, oltre 17,5 ms | 5,1% e 3,0% | 2,4% | 0,9% |
| 61-70 s, oltre 17,5 ms | 9,6% e 12,8% | 1,1% | 1,3% |
| 95% entro (61-70 s) | 17,9 ms | 16,7 | 16,7 |
| server, mediana | 4,6-4,8 ms | 3,1-3,2 | 3,0 |

Lo scatto delle voci non c'è più: nessun fotogramma con 32 ms nel gioco.
Restano fotogrammi isolati, 17 su 881 in v1 e 9 su 855 in v2:

- rete a 7-30 ms: almeno in un caso è la lettura di un suono dalla scheda quando
  parte (`CSoundBuffer::LoadData`, 22 ms). È il prossimo da togliere;
- scena a 7-14 ms insieme a 1-2 ms di presentazione: il gioco sembra
  aspettare il backend, da confermare;
- server a 7-11 ms per un fotogramma, e un'attesa di 37 ms in presentazione
  (v1, 59,8 s): cause non cercate.

### Suoni letti mentre il gioco va avanti (2026-12-23)

Un suono non ancora in memoria (quasi solo le voci: il resto è precaricato con
il livello) fermava il gioco per la lettura: 22 ms misurati in `c03s01`. La
finestra di 64 KB dell'archivio (`CRezFile::ReadCached`) si riempiva due volte
per l'intestazione, perché 3.085 dei 4.868 MP3 hanno un blocco dopo i
campioni, e il server interno rileggeva la stessa intestazione per la durata.

- `GetWaveInfo` per nome (`wave.cpp`): 4 KB in testa e la coda, ricordati; il
  server e il client usano lo stesso risultato.
- `nolf2_read` (`nolf2_read.cpp`, core 3): legge il file intero con un
  descrittore suo. Finché non c'è, le istanze del suono aspettano come quelle
  senza canale (`CSoundBuffer::CanPlay`) e il loro tempo non scorre: la voce
  parte qualche fotogramma dopo, intera. Le labbra aspettano con lei.
- Vale solo per `PlaySound`; il precaricamento legge sul posto, in una volta.

Verificato su Vita3K: intestazioni uguali all'originale su 6.392 suoni dei
6.398 (gli altri 6 stanno in un archivio non esaminato); 145 suoni letti dal
thread uguali alla lettura originale, col precaricamento tolto e il lettore
ritardato di 50 ms, con F6/F9 e cambio di livello. Non provati: l'annullamento
di una lettura in corso (mai capitato) e l'ascolto. Sulla Vita le due voci di
`c03s01` fermano il gioco 6,0 e 4,5 ms (l'intestazione) invece di 22.

`NOLF2_GPU_PROF` conta ora anche quanti refresh resta ogni fotogramma sullo
schermo (`screen:` in log.txt): il tempo del gioco non dice se un ritardo si
vede.
Prima misura sulla Vita, con contatori per ogni disegno che rallentano il
disegno stesso (i 10,7 ms letti lì e gli 8,0 di prima vengono da due cronometri diversi: non si confrontano): non è una misura delle prestazioni.

- `c12s01`, primi secondi: 22-23 fotogrammi del gioco in ritardo su circa 300,
  ma sullo schermo solo 2 e 0 restano per due refresh. La coda assorbe gli
  scatti del gioco: il numero che conta è quello dello schermo.
- `c03s01`: qui i ritardi si vedono, e vengono dal disegno (il backend aspetta
  il thread di disegno), non dal gioco.
- Un terzo pacchetto tra gioco e backend non migliora (in `c03s01` 173 ritardi
  su 489 contro 79 su 461, un giro ciascuno): non adottato.
- Nel server di `c12s01` una `RotatingDoor` costa 2-3 ms per aggiornamento e
  un'animazione di `CAIHuman` ogni tanto 4,3 ms.

### Meno lavoro per ogni disegno (2026-12-23)

In `c03s01` il core 1 fa circa 12,5 ms su 16,7 (disegno 8,4, preparazione 4,2)
e il backend lo aspetta. Tre tagli, l'immagine deve restare identica:

- l'orologio non si legge più due volte a disegno, solo quando il thread
  comincia e finisce il lavoro (`d3d8.log`: "draws" ora comprende anche clear
  e cambi di destinazione, quindi non si confronta con i log precedenti);
- gli attributi dei vertici si ridanno a vitaGL solo se cambiano buffer, passo o
  formato: su 870 disegni di `c03s01` ne restano fuori circa 2 su 3;
- un disegno identico al precedente, salvo gli indici, diventa un comando di 32
  byte e una sola `sceGxmDraw`: 127 su 871 in `c03s01`, 121 su 758 in `c12s01`,
  94 su 616 in `c01s01`.

Vita3K, tre livelli con il controllo dello stato: 0 differenze, 2,8 milioni di
attributi non ridati e nessuno sbagliato. L'immagine non è ancora stata
confrontata (Vita3K non la cattura, e sulla Vita i fotogrammi chiesti erano
oltre la fine del giro).

`HAVE_VERTEX_LAYOUT_CACHE` di vitaGL non serve: ha già una cache dei programmi
dei vertici, e quella in più si svuota a ogni cambio di buffer.

**Sulla Vita**, `c03s01`, giri alternati con lo stesso cronometro:

| `nolf2_draw`, ms a fotogramma | prima | dopo |
|---|---|---|
| primo confronto | 9,3-9,7 | 7,6 |
| secondo confronto | 9,6-9,9 | 7,3-8,0 |

Una lettura dell'orologio costa 0,68 µs: da sola valeva circa 1,1 ms.

**Gli scatti che si vedono sono tre, sempre gli stessi.** Contando quanto resta
sullo schermo ogni fotogramma, dall'inizio del gioco alla fine del giro (13-15
s, quattro giri), i doppioni cadono negli stessi punti: subito dopo l'inizio, a
"Attach Torso Wee", al cancello (4 aggiornamenti, circa 67 ms). Le quattro o
cinque al secondo del giro `x1` erano dovute ai contatori.

- Cancello: due texture d'ombra create al primo uso, con il loro render target
  (`d3d8.log`: "target 256x256" a quel fotogramma; prima 3 scene, dopo 5). Ora
  tutti i 20 posti nascono con il livello (`CRenderShadowList::MakeTextures`,
  `nolf2_r_warm_target`), circa 10 MB. Su Vita3K, tre livelli: 20 al
  caricamento, nessuna dopo. Sulla
  Vita, quattro giri: da 4 aggiornamenti a 2 nel primo, un doppione in quel
  tratto anche in uno degli altri.
- Gli altri due: uno shader preparato al primo uso, lettura dalla scheda e
  programma. `c03s01`: 18, 42 e 33 ms (su Vita3K 0,3). Ora lo stato da cui
  nasce ogni shader si salva in `shaders.txt` con il livello, e quelli noti di
  un livello si preparano mentre si carica (`nolf2_r_level`). Con il gioco va
  un elenco (`d3d8_known.inc`, fatto da `tools/shaders.py`). Su Vita3K, seconda
  partita in `c03s01` e `c12s01`: 53 e 121 programmi al caricamento, nessuno
  dopo. Sulla Vita non ancora provato.
- L'immagine sulla Vita (`c03s01`, fotogramma 600) è la stessa con il disegno
  di prima e con quello nuovo: cambiano neve e icone animate.

I ritardi da 18-25 ms a gruppi ogni 3,3 s in `c03s01` venivano dalla neve, non
dalla musica (con la decodifica diluita restano, e cadono in fotogrammi in cui
la musica non lavora). `FillShown` sul core 3 costava 10-13 ms di media: quando
superava il fotogramma, la copia della scena e il disegno la aspettavano. Il
ciclo scalare aveva otto confronti con salto a fiocco; ora fa tutto quattro
alla volta in NEON. Confronto fuori dal gioco, 4000 nevicate casuali: 1,27
milioni di triangoli identici bit per bit.

**Sulla Vita, `c03s01`, dall'inizio del gioco (13-15 s):**

| | fotogrammi doppi sullo schermo | in ritardo nel registro |
|---|---|---|
| ombre con il livello (`sh1`, `sh3`) | 2 e 4 | 9 (458) e 17 (666) |
| e shader noti, 53 in 0,2 s al caricamento (`mu3`, `mu4`) | 3 e 3 | 18 (653) e 21 (654) |
| e neve in NEON (`sn1`, `sn2`) | 1 e 1 | 8 (662) e 7 (670) |

`mu3` e `mu4` avevano la diagnostica accesa. L'elenco degli shader di serie: 948
stati, 53 livelli e i menu, al massimo 226 in un livello, da giri di 44 s su
Vita3K; quelli che mancano si aggiungono giocando. Su Vita3K, prima partita con
l'elenco: nessuno shader nuovo nel gioco in `c01s01`, `c03s01`, `c12s01`. Sulla
Vita l'elenco di serie, e gli altri livelli con queste modifiche, sono da
provare.

### Le voci, l'acqua, i lucchetti (2026-12-23)

Regola: niente thread nuovi per lavori piccoli. Un lavoro passa a un altro core
solo se una misura sulla Vita mostra un guadagno, e il gioco non aspetta mai
nello stesso fotogramma un thread del core 3, che può restare fermo oltre 10 ms
dietro a quelli più urgenti.

- **Elenco di serie degli shader**: funziona sulla Vita (`c12s01` 122, `c01s01`
  103, `c07s01` 97-109, `c04s03` 87-95 programmi). La prima visita a un livello
  aggiunge 4-7 s al caricamento, le successive circa 0,5 s.
- **Voci**: suono e movimento delle labbra decodificavano ognuno per sé, e il
  gioco faceva il primo decimo di secondo da solo. Ora la decodifica è una
  (`nolf2_late_share`), senza attese.
- **Acqua** (`PolyGridFX`): il passo della griglia era sul core 3 e il gioco lo
  aspettava fino a 13 ms. In NEON sul thread del gioco costa 1,45-1,73 ms per
  150x70 (prima 4-5,5 sul core 3). Confronto sul Mac: 13,7 milioni di valori,
  nessuno diverso.
- **All'inizio di una battuta** restavano: la ricerca di file che non ci sono
  (`custom\voice`, `.lip`), 2-12 ms; l'intestazione letta dalla scheda, 3-8 ms;
  il lucchetto della decodifica, 2-5 ms. Ora le cartelle mancanti si ricordano
  (`nolf2_dir_missing`); le intestazioni stanno in un indice (`CWaveIndex`,
  5638 suoni in SOUND.REZ e 754 in GAME.REZ) fatto una volta da un thread che
  lascia libera la scheda metà del tempo, salvato ogni 500 e ripreso all'avvio
  dopo; la condivisione non prende il lucchetto. Su Vita3K 1600 confronti con la
  lettura diretta, nessuno diverso; l'indice ripreso da un file tagliato è
  uguale a quello intero.

**Sulla Vita**, aggiornamenti in cui un fotogramma resta fermo nel gioco giocato
(esclusa la transizione che segue la scena iniziale):

| | prima | voci e acqua | e indice, cartelle, lucchetto |
|---|---|---|---|
| `c04s03` | uno da 9 | uno da 2 (`mb4`) | uno da 2 (`mc4`) |
| `c07s01` | 6-8, fino a 5 | 3, uno da 3 (`mb3`) | 4 e 5, tutti da 2 (`mc3`, `md1`) |
| `c01s01` | non confrontato | uno da 2 (`mb2`) | uno da 2 (`md2`) |

Primo avvio, con l'indice da fare (`md3`, `c04s03`): un fotogramma da 3
aggiornamenti subito dopo la transizione, poi nessuno fino a 110 s. L'indice di
SOUND.REZ non era ancora finito.

Restavano in `c07s01`, con la diagnostica (`md1`):

- a 72,4 s, girando l'angolo: una ventina di texture mai viste, fino a 7,7 ms
  l'una, attribuiti dal codice al riordino dei blocchi (`Swizzle`), non cronometrato a parte. Ora si scrivono in
  sequenza con una tabella: sul Mac stessi byte in 200 dimensioni, 21,7 ms -> 5,6.
- a 84,7 s: 25,7 ms per la prima domanda su `custom\chars\snd\player`. Ora una
  cartella dentro una che manca manca anche lei.

Sulla Vita (`me2`, `mf2`, `mh3`) il gruppo dell'angolo non c'è più: in `c07s01`
resta un solo fotogramma da 2 aggiornamenti per giro, verso 76 s.

### Texture e lightmap mandate alla GPU al caricamento

`c12s01`, gioco giocato: un fotogramma fermo da 3 a 7 aggiornamenti verso 81-83 s.
Causa: le lightmap nascono al primo disegno del mondo, dopo il precaricamento, e
ogni texture andava alla GPU quando si vedeva la prima volta.

Ora, a fine precaricamento, `nolf2_level_ready` lega il mondo e
`nolf2_r_textures` manda tutte le texture in attesa, lasciando liberi 16 MB. La
superficie delle dissolvenze si crea una volta sola.

| | scatti più lunghi prima | ora (`mh1`-`mh4`) |
|---|---|---|
| `c12s01` | 7, 3, 4, 5, 3 aggiornamenti (cinque giri) | nessuno oltre 2 (8 e 3 da 2 nei due giri) |
| `c07s01` | uno da 2 | uno da 2 |
| `c01s01` | nessuno | nessuno |

Texture spedite durante il gioco: 0 KB (2,8 KB per fotogramma in un tratto di
`c07s01`). Costo: circa 1 s in più al caricamento di `c12s01`; restano 42,6 MB di
memoria della GPU in `c12s01`, 60 in `c07s01`, 55 in `c01s01`. La VRAM in `c12s01`
finisce: se questo rallenti la GPU non è misurato.

### Animazioni cercate per nome

`c12s01`: 4,2 ms sul server ogni volta che un personaggio arriva a un oggetto da
usare. `ResetAnimationContext` cerca per nome tutte le animazioni, anche quelle
che il modello non ha, confrontando le stringhe una a una. Ora `Model::FindAnim`
usa una tabella. Confronto con la ricerca di prima su Vita3K: 35.000 ricerche,
nessuna diversa. Sulla Vita i fotogrammi con il server oltre 8 ms passano da 9 a 0
(`mi4`, `mi5`; massimo 7,1 ms).

Attenzione nei confronti: il livello si carica prima e la scena si sposta di circa
0,6 s, quindi alla stessa ora si vedono personaggi diversi. Confrontare le
posizioni nelle righe `state:`, non solo i tempi.

Provata e scartata una coda diversa per la ricerca dei percorsi: stessi risultati,
nessun guadagno (costa al massimo 0,3 ms).

### Ombre proiettate

Nella scena affollata di `c12s01` il thread del backend superava 16,7 ms. Nei
fotogrammi in ritardo (`ml2`): 17,4 ms, di cui mondo 5,7, ombre 4,1, modelli 3,3,
trasparenze 2,6. Le ombre tagliavano ogni triangolo solo per sapere su quanto
schermo disegnare. Ora, se la scatola dei 16 triangoli è piccola sullo schermo,
basta la scatola; fuori dai lati dell'ombra la GPU moltiplica per uno. In più i
vertici vengono chiesti in anticipo alla memoria.

- Tempo della raccolta sulla Vita, prova isolata: da 231 a 169 ms ogni 20.000
  sezioni in `c12s01`, da 288 a 220 ogni 60.000 in `c01s01`. L'area data alla GPU
  cresce del 17% e del 33%.
- Vita3K, 520.000 sezioni: nessun triangolo perso, il rettangolo contiene sempre
  quello di prima.
- Provata e scartata una versione NEON: stessi risultati, più lenta sulla Vita.

`c12s01`, 62-72 s, scene uguali, un giro per riga:

| | fotogrammi in ritardo | attese del backend oltre 1 ms |
|---|---|---|
| prima (`mi4`) | 38 | 25 |
| ora (`mo2`) | 4 | 0 |
| prima, con diagnostica (`ml2`) | 46 | 25 |
| ora, con diagnostica (`mo1`) | 15 | 1 |

`c01s01` (`mo3`) non cambia. Le immagini non sono state confrontate: Vita3K non le
cattura.

### Suoni e stili grafici fuori dal thread del gioco

Nessun thread nuovo: si usano quelli degli stream e della decodifica, già esistenti.

- **Avvio di un suono**: ogni avvio allocava, azzerava e copiava tutti i campioni
  (6-17 ms con cinque suoni insieme). Ora il buffer suona direttamente dalla memoria
  del motore (`nolf2_sound_lend`).
- **Stream**: apertura e primo riempimento fermavano il gioco 16-20 ms. Li fa il
  thread degli stream, che decodifica senza tenere il blocco usato dal gioco; gli
  archivi restano aperti. Su Vita3K 12 punti di controllo su 12 uguali a prima.
- **IMA ADPCM**: 5,7 ms per 33 KB, sul thread del gioco. Ora si decodifica mentre
  suona, come gli MP3. Sui 120 file del gioco i byte sono identici.
- **Stili grafici** (`RS\*.ltb`): due letture dalla scheda quando ricompariva l'arma,
  10 ms (`c12s01`, all'obiettivo 5151). Ora i 36 file si caricano con il livello.

Fotogrammi fermi per 2 aggiornamenti nel gioco giocato, esclusi i primi 3 s circa
(`mu1`, `mu2`, `mw1`-`mw5`, senza diagnostica del codice):

| livello | per giro |
|---|---|
| `c01s01` | 0 e 0 in circa 10 s |
| `c04s03` | 0 in circa 15 s (un giro) |
| `c07s01` | 0 e 1 (a 80,1 s, alla fine della prova) |
| `c12s01` | 2 e 3 in circa 15 s |

In `c12s01` nessun fotogramma del gioco giocato supera più 20 ms. I 13 e 16 ritardi
letti tra 62 e 72 s non erano un peggioramento: l'inizio del gioco si era spostato di
qualche secondo. Con i giri allineati sulla forma del tempo di lavoro, il tratto
pesante (4 s) ha 5-9 ritardi in `mp3`, `mq1`, `mq2`, `mr1`, `mt1`, `mu1` e `mu2`.

Aperti: in `c12s01` i fotogrammi in ritardo non hanno un picco unico (server 6-7 ms,
gioco 5, disegno 6: 17-19 ms), va ridotto il costo di base; porte girevoli (2,5 ms
mentre si muovono, nessuno scatto visto in `c01s01`); suono mai ascoltato.

### Compilazione guidata da un profilo

Nel tratto pesante di `c12s01` il fotogramma costa 16,1 ms, divisi tra server 4, gioco 5
e disegno 6, senza un colpevole. Il compilatore riceve quindi i conteggi di come gira il
gioco: stessa logica, nessun thread in più.

- `-DNOLF2_PROFILE=generate`: la build che conta (`vita/platform/profile_dump.c`, scrive
  `profile.bin` alla fine di un giro col watchdog). Sono conteggi, non tempi: vanno bene
  quelli di Vita3K. La libgcov di VitaSDK non ha i contatori dei valori: sono lì.
- `tools/profile.py BUILD profile.bin...` li unisce in `vita/profile/`. Ora vengono da
  `c01s01`, `c03s01`, `c04s03`, `c07s01` e `c12s01`.
- `-DNOLF2_PROFILE=use` è il valore di partenza. Il codice mai visto girare si compila
  come senza profilo, non per occupare poco. Una funzione cambiata dopo la raccolta perde
  solo i suoi conteggi: conviene rifarla ogni tanto, non a ogni modifica.

Sulla Vita, `c12s01`, giri alternati e allineati, tratto pesante di 4 s:

| | media | 95% entro | in ritardo su circa 240 |
|---|---|---|---|
| prima (`na1`, `na3`) | 16,10 e 15,97 ms | 17,3 ms | 6 e 6 |
| ora (`na2`, `na4`) | 15,49 e 15,24 ms | 16,7 e 16,4 ms | 3 e 2 |

`c03s01`, due giri alternati per parte: mediane 12,4-13,4 ms (prima 12,1-14,1). Gira
senza crash anche in `c01s01`, `c04s03` e `c07s01`: Vita3K non segnala gli accessi non
allineati, quindi una build nuova va provata sulla console in più livelli.

Aperto: in `c03s01`, 2 s dopo l'inizio, quando finisce la scena introduttiva, un
fotogramma resta 10-11 aggiornamenti (0,18 s), con e senza profilo (`nb1`-`nb4`). Non è
nuovo: in `mu3` e `mu4` lì c'erano 474 e 150 ms. Il contatore dello schermo scartava le
attese da 20 aggiornamenti in su, quindi quello scatto non compariva; ora le segna.

Il log ora dice di che cosa è fatto un fotogramma lungo del thread di disegno: in quello
(`nc1`, `nc2`: 167-169 ms) partono 5,5 MB verso la GPU, 40 ms. Due cause, corrette:

- i vertici del mondo e dei modelli partivano al primo disegno, tutti insieme al cambio
  di inquadratura. Ora partono durante il caricamento, come le texture;
- quando cambia una luce del livello il gioco riscrive i vertici di pochi blocchi, ma
  bloccava tutto il buffer e ripartivano 2,2 MB. Ora partono solo i pezzi scritti
  (`D3DLOCK_NOOVERWRITE`). Vale per ogni luce che si accende, si spegne o lampeggia.

La copia della GPU è identica a quella del gioco in 103 controlli su 103 (Vita3K,
`c03s01`, `c04s03`, `c07s01`). Sulla Vita (`nd1`, `nd2`) quel fotogramma passa da 167-169 a
140 ms e gli invii da 40 a 15 ms. Gli altri 112 ms il thread di disegno aspetta quello
della scena: è il primo disegno del mondo, che ricalcola i blocchi le cui luci sono
cambiate all'inizio del livello. Ora i blocchi con le luci ferme da 10 fotogrammi si
aggiornano prima, alla fine del fotogramma: uno alla volta, o fino a 4 ms se il mondo non
è disegnato (`CD3D_RenderWorld::Nolf2FrameEnd`). Sulla Vita (`ne1`,
`ne2`) il fotogramma passa da 140 a 116 e 113 ms: 84 e 79 di attesa della scena, 18 di
invii (2 MB). Il log scrive quanti blocchi e quanti ms, se in un fotogramma superano 5 ms.

Attenzione: `glMapNamedBuffer` di vitaGL scambia `GL_WRITE_ONLY` per la richiesta di
memoria nuova; si usa `glMapNamedBufferRange`.

Limiti: il margine resta minimo, e vitaGL si compila a parte, senza profilo.

### Il capitolo 1 dalle uscite vere (Vita3K)

- `c01`, lasciato scorrere senza toccare nulla, passa da solo a `c01s01`.
- `c01s01`: toccare l'uscita porta a `c01s02` (`tools/play/c01s01_exit.txt`). Il giocatore
  ci arriva con un comando: il percorso a piedi non è provato.
- `c01s02` per intero (`tools/play/c01s02.txt`): cassette rossa e blu, Hatori, la
  conversazione dei ninja, ritorno, lettera, `c02s01`; tre obiettivi completati. Giocatore
  invulnerabile e invisibile, spostato con `SetPos`: prova la catena, non la difficoltà.
- Se i ninja vedono il giocatore interrompono la conversazione e possono uccidere Hatori:
  missione fallita, come da script del livello.
- `tools/play/c01s02_save.txt`: un documento raccolto; salvataggio rapido tra una cassetta
  e l'altra, caricamento, e la seconda fa ancora scattare Hatori. Colpire un ninja lo
  uccide, i ninja uccidono il giocatore.
- `c02s01` per intero (`tools/play/c02s01.txt`): ingresso nella tenuta, fotografia
  dell'incontro, filmato, fuga, `c02s02` con i titoli di testa. Stessi aiuti di `c01s02`.
  Il tasto azione va tenuto premuto: il gioco impugna la fotocamera e scatta.
- `c02s02` (`tools/play/c02s02.txt`): il filmato dei titoli dura 160 s, poi il riepilogo di
  missione aspetta un tasto; il filmato di `c03` (circa 5 minuti, si salta) porta a
  `c03s01`. La storia è quindi continua da `c01` all'inizio di `c03s01`.
- `c03s01` completo (`tools/play/c03s01.txt`): generatore e radio, nel capanno la busta
  (che attiva da sola nota e chiavi) e il saldatore, le tre bombe del ponte, uscita verso
  `c03s04`. Le bombe che non rispondevano non erano un difetto del port: stanno sotto una
  trave che finisce a quota 640 e il punto di vista era sopra. Lo strumento di prova ora
  scrive gli oggetti da gadget vicini (`gadget:`) e che cosa incontra lo sguardo (`eye:`).
- **Capitolo 3 completo in una sola partita** (`tools/play/c03.txt`, 485 s), fino al
  caricamento di `c04s01`. `c03s04` fa da snodo: `c03s01` → `c03s04` → `c03s02` (bomba ai
  generatori, 5030) → `c03s04` → `c03s03` (bomba, uccello, scorta del pilota, 5029 e 5031) →
  `c03s04`, dove quattro condizioni raccolte in tre livelli diversi (`obj_5032VAR`) sbloccano
  la radio della baita (5032). Le variabili dei comandi passano quindi bene i cambi di
  livello, anche tornando in un livello già visto.
- La bomba di `c03s02` è in uno a caso di cinque armadietti: all'avvio `BombRemover`
  (un `ObjectRemover` del livello) ne toglie quattro. Raccolta da `Bomb02`; gli altri
  quattro posti, tre dei quali sotto lucchetto, non sono provati, e la catena usa il
  comando di prova per le munizioni.
- La scorta del pilota (`tools/play/c03s03.txt`) riesce circa una volta su due: se muore la
  missione fallisce, come vuole il livello. Il giocatore di prova spara a chi è in vista e
  si sposta se il pilota è sulla linea di tiro (`escort`, `@who`, `@gone`).
- Il comando `god` si inverte: al cambio di livello passa il suo interruttore ma non
  l'invulnerabilità, quindi uno script deve contare quante volte lo dà.
- **Capitolo 4 completo in una sola partita** (`tools/play/c04.txt`, 262 s, tre giri su tre),
  fino al caricamento di `c05s01`: pacco nella baracca (scopre il secondo bersaglio, prima
  nascosto), bombe (5036, 5037, 5038), base (5053), calcolatore di `c04s05` con la scelta a
  menu fatta dal pad (freccia e croce, `clientpad.cpp`), stampa, allarme (5039) e fuga nello
  scivolo della lavanderia, saltandoci dentro. Il numero del nastro è in uno a caso di tre
  posti. È partito da `c04s01`, non dalla catena del capitolo 3.
- **Obiettivi facoltativi del capitolo 4** (`tools/play/c04_extra.txt`, 125 s, e
  `c04s05_extra.txt`, 115 s): le tre carte dell'agente doppio (5033; il conto arriva a tre,
  l'obiettivo si chiude già con le prime), la combinazione trovata in `c04s03` e la
  cassaforte di `c04s02` con il suo documento (5051), Zhukov ucciso nella sua stanza (5041),
  i quattro fascicoli nei cassetti delle scrivanie di `c04s05` (5055: aprire, poi
  perquisire). I documenti si raccolgono solo mirandoli.
- **Capitolo 5 completo in una sola partita** (`tools/play/c05.txt`, 365 s, tre giri: nel primo
  la bomba 5037 non c'era ancora, gli altri due con tutto), fino al caricamento di `c06` e
  `c06s01`: bomba di `c05s02` (5038; lo scoppio apre l'uscita), in `c05s03` il pacco che
  scopre il secondo bersaglio e le due bombe (5037, 5036), `c05s04`, e in `c05s05` le quattro
  guardie della dacia (la loro morte apre l'armadio), il pilota liberato (5054), la caffettiera
  portata alla tazza (5049), la bomba dell'aereo disinnescata (5048) e il decollo. Con le bombe
  al massimo il pacco non si raccoglie: è la regola del gioco, lo script dà le munizioni dopo.
  Non provati: guidare le motoslitte (lo script salta il tragitto), la tessera e i lettori di
  `c05s01`; la scena del decollo parte ma non è stata guardata.
- **Capitolo 6 completo in una sola partita** (`tools/play/c06.txt`, 640 s, un giro intero; ogni
  livello era già riuscito da solo), fino al filmato di `c07` e a `c07s01`: in `c06s01` la pila
  nel cassetto (una a caso di cinque: nelle prove è capitata sempre la stessa, le altre quattro
  non sono provate), il garage, i due fascicoli (5061) e l'uscita (5062); `c06s02`; in `c06s03`
  i tre minuti di ninja (5064), Isako colpita finché scappa, il portone; in `c06s04` il duello
  con la sola katana (5063). Facoltativi di `c06s01` (`c06s01_extra.txt`, 125 s): sei nastri
  (5065) e sei lettere (5066). Di `c06s02` lo script raccoglie una lettera delle otto e salta
  il tragitto. Aiuti: invulnerabilità, munizioni, SetPos. Le scene filmate partono e finiscono
  ma non sono state guardate; niente provato sulla Vita.
- **Capitolo 7 fino al riepilogo della missione e a `c08s01`** (`tools/play/c07.txt`), in tre
  partite che si sovrappongono e non ancora in una sola: da `c07s01` a `c07s04` caricato
  (5082, 5083, 5086, 5107, 5087); `c07s03` e `c07s04` insieme fino al riepilogo «CHAPTER 7»
  (5088, 5089, 5090, 5091, 5093: cassaforte e bombe); `c07s04` da solo fino al
  caricamento di `c08s01`. Il primo giro si era rotto per un errore dello script (uno
  spostamento rimasto dopo il cambio di livello), non del port.
- **Mani nere in prima persona: corretto.** `RS\pv_envmap.ltb` mescola allo stadio 1 un riflesso
  che il pezzo delle mani non ha; in Direct3D uno stadio che legge TEXTURE senza texture si
  spegne con tutti i successivi, qui dava nero (`LacksTexture` in `d3d8_shader.cpp`). Visto su
  Vita3K in `c07s03`, `c10s01` e `c11s01`; non ancora sulla Vita.
- **Capitoli 12, 13 e 14, ognuno in una sola partita su Vita3K** (`tools/play/c12.txt`, `c13.txt`,
  `c14.txt`; aiuti: invulnerabilità, nemici che ignorano il giocatore, SetPos, munizioni):
  - 12: da `c12s01` a `c13s01` (5159, 5158, 5160, 5151). Il terminale `ComTerminal0200.CT` di
    `c12s02` è coperto da una lastra di metallo del mondo principale nei dati del livello: non
    serve per uscire, non è un difetto del port;
  - 13: `c13s01` (Pierre, 5152 e 5157), `c13s02`, `c13s04` (5153) e il filmato di
    `c13s04Finale` fino al suo `exit trigger`. Da `c13s01` si esce anche verso `c13s03`, l'altra
    strada (5161), che porta a `c13s04`;
  - 14: `c14s01` (5171, 5178, 5177), `c14s02` (Volkov: 5172, 5173), `c14s03` (Isako: 5174) e
    arrivo in `c15s01`.
- **Comandi nuovi degli script di prova** (`vita_padbot.h`): `hunt=N,MODELLO[,VICINO_A]` va da solo
  accanto al nemico e gli spara, mai attraverso altri personaggi e solo dove c'è un pavimento;
  `weapon=ARMA,MUNIZIONI` sceglie l'arma. Le righe possibili sono ora 1024. Dopo un filmato il
  codice originale riaccende i danni al giocatore: l'invulnerabilità va ridata due volte.
- **La storia arriva ai titoli di coda su Vita3K.** Capitolo 8 (`c08.txt`; `c08s03`: Armstrong
  va difeso, con i nemici che vedono il giocatore: da solo il livello è passato due volte
  con Armstrong vulnerabile, dopo molte prove fallite (muore entro 5-60 s da quando si apre la
  porta); nella partita unica è invulnerabile anche lui; `c08s04`: dal triciclo si spara al lucchetto
  in (754, -239, -1362), altrimenti l'inseguimento gira in tondo, come vuole il livello), capitoli
  9, 10 e 11 in una sola partita (`c09.txt`: 5121, 5131, 5141, 5142, 5146, 5143), capitolo 15
  (`c15.txt`: otto super soldati 5181, bomba 5184, boss 5183, filmato finale e titoli). Ogni
  capitolo parte dal suo primo livello: resta da fare la partita unica dall'inizio alla fine, e
  senza aiuti. Premere un tasto durante l'ultimo filmato salta anche i titoli.
- `tools/play/c01s02_named.txt`: dal menu di pausa, solo con i tasti della Vita, salvataggio
  con nome (la casella propone quello del livello: basta confermare) e suo caricamento;
  tornano la posizione del giocatore e quella del ninja di ronda. «Ricomincia livello»
  riporta all'inizio.
- **Sulla Vita** (`sb1`, `sb2`, 24/12), `c01s02`: F6 ferma il gioco 0,8 s; F9 e la conferma
  con il pad riportano a posizione, documento e ninja salvati in 21-23 s, anche in un
  avvio nuovo del gioco. Il caricamento toglie `god`: il ninja uccide il giocatore fermo e
  si apre il menu di caricamento, disegnato bene. Una foto (`shot`) ferma il gioco 3-4 s e
  mangia i tasti che cadono lì.
- `tools/play/c01s02_weapons.txt`: arma successiva e precedente, rinfodero.
  `tools/play/c01s02_body.txt`: un corpo perquisito (dà una munizione), sollevato,
  portato altrove e posato.
- **Corretto:** una domanda sopra il gioco (quella del caricamento rapido) non riceveva i
  tasti, che andavano al personaggio: non si poteva chiudere.

### Fps nei livelli più pesanti (2026-12-25)

**Scelta dei livelli.** `tools/play/tour/LIVELLO.txt` visita 12 punti lontani tra loro
ruotando la vista. Vita3K con il renderer che conta (`-DNOLF2_RENDERER=count`) dà gli
oggetti disegnati per fotogramma in 45 livelli: 90% dei tratti entro 1592 in `c05s02`,
1469 in `c02s01`, 1456 in `c12s02`, 1365 in `c10s01`, 1360 in `c07s03`.

**Sulla Vita**, stessi giri, 66 s, un giro per livello, build con la diagnostica della GPU
e il log dei tempi (`tools/tour_fps.py`; i blocchi oltre 100 ms sono contati a parte):

| livello | fps | 2 s peggiori | oltre 20 ms | blocchi oltre 0,1 s |
|---|---|---|---|---|
| `c05s02` | 52,3 | 40 | 27,5% | 0,78 0,39 0,63 s |
| `c02s01` | 55,1 | 35 | 15,3% | 0,40 2,49 s |
| `c04s03` | 56,4 | 45 | 11,3% | 1,35 0,40 s |
| `c08s04` | 58,5 | 53 | 2,0% | nessuno |
| `c12s02` | 58,5 | 51 | 4,0% | nessuno |
| `c10s01` | 59,4 | 56 | 0,6% | 7, il più lungo 3,46 s |
| `c04s05` | 59,6 | 57 | 0,3% | 0,40 s |
| `c01s01` | 59,6 | 54 | 0,5% | 0,58 s |
| `c12s01` | 59,7 | 57 | 0,4% | 0,40 s |

- **Il limite è il backend**, non la GPU: 13,7 ms tra 1000 e 1200 oggetti, 16,7 tra 1200 e
  1400, 25,8 tra 1400 e 1600 (mediane). In `c05s02` la voce più grande è il mondo.
- **I blocchi più lunghi sono shader compilati al primo uso** (2,5 s in `c02s01`, 3,5 s in
  `c10s01`). Capitano anche giocando, la prima volta; poi restano sulla scheda. L'elenco di
  serie viene da pochi livelli: va raccolto da tutti.
- Il giro mostra viste che giocando durano meno, e senza combattimenti: non è una partita.
- Stima per gli altri, tratti oltre 1200 oggetti: `c07s03` 21%, `c01s02` 20%, `c07s01` 15%,
  `c07s02` 9%; dagli altri in giù 5% o meno. Il conteggio da solo non basta: `c10s01` ne ha
  il 23% e va quasi sempre a 60.

`c06s03` si è fermato una volta su 11 su Vita3K, pochi secondi dopo il caricamento.

Attenzione: `SIZE` del server FTP in modalità testo conta i fine riga convertiti e legge
tutto il file. `vita_deploy.py` ora la chiede in binario, e copia l'eboot solo se è diverso.

### Shader compilati in anticipo (2026-12-25)

- `d3d8_ready.bin` (`.incbin` nell'eboot, 434 KB): 666 file della cache di vitaGL, cercati
  per l'hash del testo dello shader e passati a `glShaderBinary`. Vita3K usa lo stesso
  compilatore: 375 file fatti dalla Vita sono identici byte per byte. `tools/shaders.py`
  lo rifà da una cartella `shader_cache`. Se cambia il testo di uno shader va rifatto,
  altrimenti si compila come prima.
- `d3d8_known.inc`: 1714 stati (prima 1006), raccolti dalle partite dei capitoli e da un giro
  di 45 livelli; al massimo 559 in uno (`c15s01`).
- vitaGL tiene 2048 shader e 1024 programmi: ora un oggetto per ogni testo, e oltre 800
  programmi si liberano quelli dei livelli prima. Provato con il limite a 150 sul capitolo 12.

Sulla Vita, stessi giri della sezione prima (un giro per livello):

| livello | fps prima | ora | 2 s peggiori | oltre 20 ms | blocchi oltre 0,1 s |
|---|---|---|---|---|---|
| `c05s02` | 52,3 | 53,2 | 40 -> 45 | 27,5 -> 22,4% | 3 -> 0 |
| `c02s01` | 55,1 | 55,8 | 35 -> 42 | 15,3 -> 15,4% | 2 -> 0 |
| `c04s03` | 56,4 | 55,5 | 45 -> 45 | 11,3 -> 14,7% | 2 -> 0 |
| `c15s01` | - | 57,0 | 50 | 8,0% | 0 |
| `c12s02` | 58,5 | 58,6 | 51 -> 52 | 4,0 -> 3,9% | 0 -> 0 |
| `c08s04` | 58,5 | 58,7 | 53 -> 55 | 2,0 -> 1,0% | 0 -> 0 |
| `c10s01` | 59,4 | 59,7 | 56 -> 59 | 0,6 -> 0,2% | 7 -> 0 |
| `c04s05` | 59,6 | 59,8 | 57 -> 58 | 0,3 -> 0,2% | 1 -> 0 |
| `c01s01` | 59,6 | 59,7 | 54 -> 56 | 0,5 -> 0,2% | 1 -> 0 |
| `c12s01` | 59,7 | 59,7 | 57 -> 57 | 0,4 -> 0,2% | 1 -> 0 |

Preparare gli shader al caricamento: 64-201 ms (prima 0,3-16,8 s, secondo quanti erano da
compilare). Le differenze di fps di circa 1 possono essere variazioni tra i giri.
Resta in `c10s01` uno scatto di 0,4 s prima del giro, senza invii né compilazioni.

LiveArea in `vita/sce_sys`, nel VPK. I PNG a 8 bit con tavolozza (`frame1.png` convertito).

### Partita continua e difetti trovati provandola (2026-12-25)

- **Fatta su Vita3K (2026-12-25): da `c01` ai titoli di coda in una sola sessione**, 53
  caricamenti (51 tra livelli e filmati, `c03s04` tre volte), circa 100 minuti, nessuna missione
  fallita. Con gli aiuti: invulnerabilità, invisibilità, `SetPos`, munizioni. Heap: al massimo
  131 MB in uso e 218 presi su 256 (`c13s04`). Dopo i titoli il gioco torna al menu e una
  partita nuova riparte (provato a parte, da `c15s01`).
- `tools/play_all.py` unisce gli script dei capitoli in una partita sola (55 sezioni); con un
  capitolo o un livello come secondo argomento parte da lì. `cheat god` e `cheat poltergeist`
  si invertono (`ToggleGodMode` ignora il valore): lo script usa `con god` e `con ghost 1/0`,
  che dicono lo stato. Il limite di `vita_padscript.h` è 8192 righe.
- Livelli che falliscono se giocati a caso, come vuole l'originale: in `c01s02` un allarme
  manda i ninja da Hatori, che deve vivere; in `c05s05` la porta del pilota aspetta la quarta
  guardia della dacia; in `c07s02` non bisogna farsi vedere; il pilota di `c03s03` e i
  ricercatori di `c11s01` non si possono ferire.
- **Motoslitta: non è mai stata guidabile.** Da ferma `UpdateVehicleMotion` normalizza
  un'accelerazione nulla: 0/0 = NaN. Anche sul PC, ma i confronti x87 di VC6 danno `NaN < 10`
  vero, e `if (vAccel.Mag() < 10.0f) vAccel.Init()` lo toglieva. `Normalize` ora lascia nullo
  un vettore nullo (`ltvector.h`, `physics/vector.h`). È il rischio R7.
- **File temporanei.** Il motore estrae i suoi moduli in `temp` (circa 6 MB a sessione) e li
  toglie uscendo; chiuso con il tasto PS non lo fa mai. Ora l'avvio toglie quelli rimasti.
- `NOLF2_MEASURE` (spenta di suo): `d3d8.log` si scrive solo nelle build di misura. Lo scatto
  di 0,4 s in `c10s01` cade sul fotogramma dopo una sua scrittura: probabile, non provato.
- `docs/TESTER.md`: guida per chi prova il gioco. `build/release` è la build senza strumenti.
- **Una missione fallita chiudeva il gioco** ("Couldn't initialize DebrisMgr", poi "Out of
  memory"): è il rischio R17. Il motore scarica `object.lto` con ogni server e su Windows le sue
  variabili rinascono; qui restavano quelle vecchie. Ora il modulo ha sezioni sue nell'eboot
  (`link_module.py --reload`): `LoadLibrary` rimette i dati iniziali e chiama i costruttori,
  `FreeLibrary` i distruttori (`__cxa_finalize` sul suo `__dso_handle`). Provato: missione
  fallita in `c01s02`, "Ricarica", di nuovo in `c01s02`.
- La schermata dei caricamenti, alla prima apertura, sceglie "Indietro": è l'originale.
- **Programmi grafici oltre il limite di vitaGL (1024):** la partita continua cadeva al 29º
  livello (`c06s04`). `MakeKnown` liberava i programmi dei livelli vecchi e poi li ricreava
  tutti. Ora ricrea solo quelli del livello. Verificato fino a `c15s01` (352 liberati).
- **Livello finito a giocatore morto** (`c06s03`, trucco `maphole`): il livello dopo cadeva in
  `FindContainingVolume`. Alla morte gli `Attachments` passano al corpo, il salvataggio non li
  scrive ma chi carica li crea e li legge: tutto il resto è spostato. È un difetto
  dell'originale. Ora `CCharacter` li ricrea prima di salvare il giocatore.
- **Aperto: la memoria sale di sessione in sessione.** In un giro rapido di tutti i livelli
  (`maphole`) il secondo giro finisce l'heap in `c11s01`: 252 MB presi con 114 in uso, quindi
  soprattutto frammentazione, più circa 12 MB in uso in più a giro. Una storia intera ci sta.
- `build/release` provata su Vita3K: menu, partita nuova, `c01s01`. Mai sulla Vita.
- `c08s03` passa nella partita unica dal capitolo 8, con la caccia ai mimi allungata.
- Sei riprove di fila in `c01s02`: memoria in uso ferma a 87,3-87,5 MB (quattro lette).

### La build per i tester sulla Vita (2026-12-25)

Dal menu, partita nuova e storia con `tools/play_all.py` (con aiuti di prova):
in una sola sessione da c01 a c05s05, con le uscite vere. Memoria a c05s03: 187 MB
presi su 256, 114 in uso. Prove a parte, tutte riuscite: cinque missioni fallite
con «Ricarica» in c01s02, salvataggio con nome e suo caricamento dopo aver
riavviato il gioco, motoslitta in c05s03.

**Il gioco che si fermava.** Tre prove si sono fermate senza core dump, in punti
diversi (c03s03, uscita da c05s05, c05s05), tutte 30 minuti dopo l'accensione dello
schermo. Nell'ultima ha smesso di rispondere anche il thread di rete della
diagnostica: era fermo l'intero processo. La spiegazione è il risparmio energetico:
la console sospende un programma che nessuno tocca, e i tasti degli script non
contano. `PadRead_Awake` (vita_padread.h) chiama `sceKernelPowerTick` mentre uno
script gioca e nelle scene con la camera esterna, `bink_vita.cpp` durante i
filmati; in pausa la console può ancora andare a riposo. **Da confermare** con una
prova che superi i 30 minuti.

Diagnostica nata da questa ricerca: `watchdog.txt` con `N hang` lascia un core dump
se il gioco non chiede messaggi per 90 s; `-DNOLF2_REMOTE=ON` (platform/remote.cpp,
`tools/vita_remote.py`) manda registro e stato dei thread via rete, senza la scheda.

Mai provati: riposo con il tasto di accensione a gioco aperto, e ripresa.

**Confermato** poco oltre i 30 minuti: la prova da c05s05 rispondeva ancora a 1844 s.

**Partita nuova senza fine.** In quella prova, dopo una missione fallita in c07s02 e il
ritorno al menu, la partita nuova restava sulla schermata di caricamento. Il thread del
gioco girava in `ObjectDLLSetup`: l'elenco delle classi era un anello. `RenewObject`
(win32_module.cpp) azzera le variabili del modulo degli oggetti fino a
`__stop_nolf2_object_bss`, che era la fine esatta del programma: un indirizzo fuori da ogni
segmento, che `vita-elf-create` lascia senza rilocazione. Il core dump lo mostra: l'inizio
spostato di 0x160000, la fine no. Su Vita3K lo spostamento è di 0x1000. Ora la fine è un
simbolo in una sezione propria (`nolf2_tail`), dopo quella del modulo. Regola: mai
usare `_end` o uno `__stop_` che cada in fondo al programma.

## I comandi della Vita (2026-12-25)

**I comandi veri.** Finora li aveva simulati lo script, che si sovrappone alla lettura e
quindi non la prova. Chi ha giocato con le mani ha trovato gli analogici fermi.
`sceCtrlPeekBufferPositiveExt2` ha una modalità sua (`sceCtrlSetSamplingModeExt`), che era 0,
solo pulsanti, e dà L e R della console come L1 e R1 (0x400, 0x800): cambiavano arma. Ora
sulla Vita si legge con `sceCtrlPeekBufferPositive` (0x100, 0x200); il lettore esteso resta
per la PlayStation TV, mai provata.

**Lo schema** (scelta dell'utente: moderno, L mira, R spara, armi sulla croce, niente touch
posteriore):

| Tasto | Azione |
|---|---|
| L (tenuto) | mirare: mirino se l'arma ne ha uno, altrimenti vista 1,3 volte più vicina e visuale più lenta |
| R | sparare |
| Croce destra, sinistra | arma successiva, precedente |
| Croce su, giù | munizioni, torcia |
| Quadrato | usare; ricarica se non c'è nulla da usare |
| Triangolo | prendere e posare un corpo; altrimenti riporre l'arma |
| Cerchio | tocco: accovacciarsi e rialzarsi; tenuto: finché è premuto |
| Croce (X) | saltare |
| SELECT, START | obiettivi, menu |

Differenze volute dall'originale: lo zoom era un interruttore; il selettore aspettava il
fuoco per confermare e si chiudeva dopo 15 s, ora l'arma entra in mano dopo 0,5 s; la
ripetizione parte dopo 0,4 s invece di 0,175. La precisione dei colpi non cambia. I profili
salvati passano al nuovo schema una volta (`VitaPadLayout` 2); la schermata Controlli mostra i
nomi dei tasti della console. Prove: `c01s02_weapons.txt`, `c01s02_body.txt`.

Le opzioni della schermata Controller (velocità, inversione su e giù, zone morte) stanno solo in
`autoexec.cfg`, che il motore scrive all'uscita con Exit: chi chiudeva il gioco in altro modo le
perdeva. Dal 2026-12-30 il file si scrive anche quando si lascia la schermata. Provato su Vita3K
dal menu principale e in partita: chiusura brusca, riavvio, inversione ancora attiva.

Un tester della beta 2 non vedeva la voce Controller: c'era, ma senza scritta. I testi vengono dal
`CRes.dll` originale del giocatore, che non ha le stringhe aggiunte dalla variante moderna (31000 e
oltre). Dal 2026-12-30 `LoadStringA` le prende da una tabella nel programma quando nel file mancano,
e il log le elenca (`LoadString: ... is not in the game's files`). Le prove di prima contavano le
pressioni dei tasti e non potevano accorgersene. In Display sono nascoste "Window mode" e "Run in
background", che sulla Vita non hanno senso. Una stringa nuova nel `.rc` va aggiunta anche lì.

## Release pubbliche (2026-12-26)

`cmake -DNOLF2_REMOTE=OFF build/release`, build, poi `python3 tools/release.py VERSIONE`: scrive in
`build/public/VERSIONE` VPK, relink kit, strumento per i loghi, guida, note e somme. Il programma
pubblico si collega dagli oggetti del kit, senza sezioni di debug: con quelle il linker ordina
diversamente 31 raccordi thumb e `--verify-stock` non torna. Stessi indirizzi e simboli della build
di `build/release`. Il controllo rifiuta percorsi e nomi di questo computer. Dal 2026-12-30 si
pubblica nelle release di questo repository con il tag `VERSIONE`, prima come bozza; poi su
PSVita-Releases si aggiornano la guida e l'indice (`python3 update.py`). Le beta 1-3 restano anche là,
con il tag `ports/no-one-lives-forever-2/VERSIONE`.
