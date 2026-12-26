# No One Lives Forever 2 su PS Vita: guida per chi prova il gioco

Versione di prova: solo giocatore singolo. I dati del gioco non sono inclusi, servono i
file della propria copia per PC.

## Che cosa serve

- PS Vita o PlayStation TV con HENkaku/h-encore e VitaShell.
- Il plugin **CapUnlocker** attivo in `config.txt`: dà al gioco il quarto core. Senza, il
  gioco parte ma è più lento.
- `libshacccg.suprx` in `ur0:data/` o `ur0:data/external/` (la installa, per esempio, ShaRKBR33D).
- *No One Lives Forever 2* per PC aggiornato alla versione **1.3** (c'è il file
  `Update_v1x3.rez`).
- Circa 1,9 GB liberi sulla scheda di memoria.

## Installazione

1. Copiare `nolf2.vpk` sulla Vita e installarlo con VitaShell.
2. Creare la cartella `ux0:data/nolf2` e copiarci dalla cartella del gioco per PC:

   | File | Dimensione |
   |---|---|
   | `GAME.REZ` | 214 MB |
   | `GAME2.REZ` | 1086 MB |
   | `SOUND.REZ` | 344 MB |
   | `Update_v1x3.rez` | 70 MB |
   | `GAMEDLL.REZ` | 6 MB |
   | `Engine.REZ`, `ltmsg.dll`, `autoexec.cfg` | meno di 1 MB |

3. Dentro `ux0:data/nolf2` creare le cartelle `Profiles`, `Save` e `custom`, e copiare
   `Profiles/Default.prf` del gioco per PC in `ux0:data/nolf2/Profiles/`.
4. Facoltativo, i loghi iniziali: vanno convertiti sul computer (serve FFmpeg) e copiati
   in `ux0:data/nolf2/Movies`. Senza, il gioco li salta.

   ```sh
   python3 -I tools/movies.py CARTELLA_MOVIES_DEL_PC CARTELLA_DI_USCITA
   ```

   Le scene della storia non sono filmati: si vedono comunque.

Se la copia si interrompe, ricontrollare le dimensioni dei file: un archivio incompleto fa
chiudere il gioco all'avvio.

## Comandi predefiniti

| Tasto | Azione |
|---|---|
| Stick sinistro / destro | muoversi / guardare |
| R / L tenuto | sparare / mirare (o mirino, se l'arma lo ha) |
| Croce | saltare; nei menu conferma; salta una scena |
| Cerchio | tocco: resta abbassato; tenuto: finché si tiene; nei menu indietro |
| Quadrato | azione: aprire, parlare, perquisire, raccogliere |
| Triangolo | sollevare o posare un corpo; altrimenti rinfoderare |
| Freccia su / giù | munizione successiva / torcia |
| Freccia sinistra / destra | arma precedente / successiva |
| SELECT / START | missione / menu di pausa, con salvataggio e caricamento |

Si cambiano dal menu dei comandi. Per fotografare o usare un oggetto tenere premuto Quadrato.

## Problemi noti

- Alcune zone affollate scendono sotto i 60 fps: nei livelli misurati la media più bassa è
  53, con momenti attorno a 45.
- La schermata di morte dice di premere F9, che sulla Vita non esiste: qualunque tasto porta
  ai caricamenti. Lì la voce già scelta è «Indietro»: premere Giù e poi Croce per ricaricare.
- L'antialiasing si può scegliere dal menu ma non è ancora provato sulla console.
- Conviene salvare spesso, su più caselle.

## Come segnalare un problema

Uscire o, se il gioco è bloccato, chiuderlo con il tasto PS; **prima di riavviarlo** copiare
`ux0:data/nolf2/log.txt` (al riavvio si riscrive). Se il gioco si è chiuso da solo, copiare
anche l'ultimo file `ux0:data/psp2core-*.psp2dmp`. Indicare:

- livello e obiettivo, e che cosa si stava facendo;
- modello della console e plugin attivi;
- da quanto tempo il gioco era aperto e se si era caricato un salvataggio;
- una foto dello schermo, se il problema si vede.
