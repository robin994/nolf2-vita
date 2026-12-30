# NOLF 2 · LithTech Jupiter — PS Vita

Port per PS Vita di *No One Lives Forever 2* 1.3 dal sorgente di
[nolf2src](https://github.com/nolffan/nolf2src) (variante modern), su vitaGL,
ATTRIBUTE2=12, quattro core con CapUnlocker, 960×544. Decisioni, fasi,
rischi e stato sono in [docs/PORT_PLAN.md](docs/PORT_PLAN.md); le istruzioni per chi
prova il gioco sono in [docs/TESTER.md](docs/TESTER.md). Il punto di
compilazione attuale è in [docs/census.md](docs/census.md).

**Nessun dato di gioco nel repository.** `src/` contiene il codice importato da
nolf2src (`src/UPSTREAM`, `src/LICENSE_NOTES.md`): codice Monolith senza una
licenza dichiarata per il motore. Le beta escono nelle
[release](https://github.com/robin994/nolf2-vita/releases) di questo repository, elencate
su [PSVita-Releases](https://github.com/robin994/PSVita-Releases), come VPK e relink kit,
senza dati di gioco: `tools/release.py`, testi in `docs/release/`.

## Licenza / License

The code written for this port is free software under the **GNU General Public License,
version 3** ([LICENSE](LICENSE)), without any warranty. This covers `vita/`, `tools/`, `docs/`, the
root build files, and the port's own changes in `src/` (the `NOLF2SRC_VITA` blocks), as far as
their author holds the rights.

The GPL does **not** cover, and this project cannot license:

- the rest of `src/`: code by Monolith Productions / LithTech, Inc. and others, and nolf2src's
  own work, imported from [nolf2src](https://github.com/nolffan/nolf2src). It keeps its owners'
  terms, and no licence is declared for the engine: see [src/LICENSE_NOTES.md](src/LICENSE_NOTES.md);
- `vita/platform/third_party/` and `docs/release/LICENSES/`: each has its own licence;
- the game's names, trademarks and artwork, including what the images in `vita/sce_sys/` show of them.

Additional permission under GNU GPL version 3 section 7: you may link or combine the code covered
above with the code in `src/` that it does not cover, and convey the resulting work. This
permission grants no rights to that other code.

This project is not made by or supported by the developers or publishers of the game.

## Struttura

| Percorso | Contenuto |
|---|---|
| `src/` | sorgente nolf2src importato; le modifiche del port stanno in blocchi `#ifdef NOLF2SRC_VITA` |
| `vita/` | build CMake per arm-vita-eabi, flag condivisi (`vita/flags.txt`), header di compatibilità MSVC/Win32 (`vita/compat`), layer di piattaforma (`vita/platform`) |
| `vita/platform/third_party/` | librerie di terzi incluse nel repository: stb_truetype 1.26 (dominio pubblico o MIT, licenza in fondo al file) |
| `tools/movies.py` | converte i filmati del gioco (`Movies/*.bik`) in H.264 per la Vita; poi `tools/vita_deploy.py movies CARTELLA` li copia sulla console |
| `tools/import_upstream.sh` | ricrea `src/` da un checkout di nolf2src (riproducibile) |
| `tools/census.py` | compila ogni file dei progetti di Monolith per Vita e scrive `docs/census.md` |
| `tools/link_module.py` | collega un modulo del gioco (CShell, Object, ClientFx) come oggetto a sé, con solo i suoi export globali, e rifiuta i nomi che prenderebbe dall'engine |
| `tools/link_worklist.py` | prova il link dell'eboot e scrive `docs/link_worklist.md`, i simboli mancanti raggruppati per file Windows di origine |
| `tools/gen_cmake.py` | scrive `vita/projects.cmake` (sorgenti, include, define dei `.dsp`, configurazione Final) con lo stesso parser del census |
| `tools/fix_token_paste.py` | correzione meccanica applicata all'import |
| `tools/vitablock.py` | avvolge righe di `src/` in un blocco `NOLF2SRC_VITA`, con l'originale nel `#else` (`--first`, `--add`; rifiuta più di 300 righe senza `--big`) |
| `tools/unvitablock.py` | annulla i blocchi `NOLF2SRC_VITA` di un file il cui commento contiene un testo (per un blocco messo alle righe sbagliate) |
| `tools/fix_for_scope.py` | dal log del census, porta prima del `for` le variabili usate dopo il ciclo (scope del `for` di VC6) |
| `tools/play_all.py` | mette in fila le prove di `tools/play/` in un solo script: la storia intera, da `c01s01` ai titoli o da un livello scelto (`python3 -I tools/play_all.py USCITA.txt [LIVELLO]`), per `tools/vita3k_run.py --input` |
| `tools/check_vita_blocks.py` | verifica che ogni modifica a `src/` sia in un blocco `NOLF2SRC_VITA` (da lanciare prima di ogni commit) |
| `tools/probe/` | diagnostico vitaGL / core / tempi di frame (NOLF20001) |

## Build

Serve VitaSDK con vitaGL, CMake e Ninja, su un filesystem case-insensitive
(APFS di default sul Mac): il codice di Monolith include file con il case
sbagliato.

```sh
cmake -S . -B build/vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
```

```sh
cmake --build build/vita
```

Produce le librerie del motore e del gioco: le librerie base, il motore
(`Lithtech.exe` senza i file `sys/win`), UI, suono, CShell, Object,
ClientFx, LTGUIMgr e RegMgr, dai progetti di `vita/projects.cmake`. Dopo un
reimport di upstream si rigenera con `python3 -I tools/gen_cmake.py`. Per
misurare lo stato della compilazione:

```sh
python3 -I tools/census.py            # --log FILE: primo errore di ogni file, con la catena di include
```

`--all-errors` scrive nel log tutti gli errori di ogni file; `--show FILE`
compila un solo file con i warning attivi. Il census genera con flex e
bison (dell'host) il parser delle animazioni di `ObjectShared` in
`build/gen/ObjectShared`, come fa il build Windows.

Per aggiornare il codice upstream (su un albero pulito, poi riapplicare le
modifiche del port):

```sh
tools/import_upstream.sh /path/to/nolf2src
```

## Diagnostico di piattaforma (tools/probe)

Eseguire `tools/probe/build.sh release` e `tools/probe/build.sh profile`.
L'output va in `tools/probe/build/release` e `tools/probe/build/profile`.
Prima di ricompilare conservare ogni coppia ELF e VPK con SHA256SUMS.

Installare NOLF20001.vpk su una Vita predisposta per vitaGL con
libshacccg.suprx. Il test gira a 960×544 senza MSAA, con clock fissi
444/222/222/166. Una barra verde indica che un thread ha ottenuto la maschera
del quarto core, una gialla indica il fallback. Il test non installa
CapUnlocker. Dopo 180 frame di riscaldamento registra 3600 iterazioni in RAM,
e START lo termina prima. Il file `ux0:data/NOLF20001/frames.csv` viene
sovrascritto a ogni prova, quindi va copiato prima della successiva. Per
leggerlo:

```sh
python3 tools/probe/report.py frames.csv
```

Il CSV misura il ciclo CPU e l'attesa dello swap, non il tempo GPU né i frame
effettivamente presentati.

### Profilazione

Usare [psp2-tooling](https://github.com/Grarak/psp2-tooling) su Linux con
DECI4P già configurato. Copiare dal Mac la directory
`tools/probe/build/profile` insieme agli script. Installare esattamente il VPK
corrispondente e avviarlo nella sessione attiva. Durante il test eseguire:

```sh
tools/probe/capture.sh /path/to/psp2-tooling /path/to/session build/run-001
```

Serve shasum. Lo script controlla gli hash locali, conserva l'ELF e richiede
30 s di campionamento CPU. Verificare PID e simboli nel report. Per i carichi
GPU usare Razor in una prova separata. La build profile usa DWARF 4 e NOASLR.
Finora nessuna cattura su hardware è stata eseguita.
