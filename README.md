# NOLF 2 · LithTech Jupiter — PS Vita

Riferimento [upstream](https://github.com/nolffan/nolf2src). Questo repository contiene solo un diagnostico di piattaforma autonomo. Nessun codice o dato di gioco incluso.

## Piano e criteri di verifica

1. **Build ARM completata.** VitaSDK, vitaGL, CMake e Ninja. Eseguire -- Configuring done (0.0s)
-- Generating done (0.0s)
-- Build files have been written to: /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/release
[1/6] Converting to Sony ELF probe.velf
[2/6] Creating SELF eboot.bin
[3/6] cd /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/release && /opt/homebrew/bin/cmake -E copy /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/release/eboot.bin.out eboot.bin
[4/6] Generating param.sfo for NOLF20001.vpk
[5/6] Building vpk NOLF20001.vpk
[6/6] cd /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/release && /opt/homebrew/bin/cmake -E copy /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/release/NOLF20001.vpk.out NOLF20001.vpk
Archive:  NOLF20001.vpk
    testing: sce_sys/param.sfo        OK
    testing: eboot.bin                OK
No errors detected in compressed data of NOLF20001.vpk. e -- Configuring done (0.0s)
-- Generating done (0.0s)
-- Build files have been written to: /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/profile
[1/6] Converting to Sony ELF probe.velf
[2/6] Creating SELF eboot.bin
[3/6] cd /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/profile && /opt/homebrew/bin/cmake -E copy /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/profile/eboot.bin.out eboot.bin
[4/6] Generating param.sfo for NOLF20001.vpk
[5/6] Building vpk NOLF20001.vpk
[6/6] cd /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/profile && /opt/homebrew/bin/cmake -E copy /Users/robin994/Documents/Code/PSVita/nolf2-vita/build/profile/NOLF20001.vpk.out NOLF20001.vpk
Archive:  NOLF20001.vpk
    testing: sce_sys/param.sfo        OK
    testing: eboot.bin                OK
No errors detected in compressed data of NOLF20001.vpk.
  [46] .debug_info       PROGBITS        00000000 09e090 0d3326 00      0   0  1
  [47] .rel.debug_info   REL             00000000 2c9340 07e890 08   I 64  46  4
  [32] .eh_frame         PROGBITS        81098700 099700 000004 00   A  0   0  4
  [51] .debug_frame      PROGBITS        00000000 1e145c 008340 00      0   0  4
  [52] .rel.debug_frame  REL             00000000 349c48 0040d0 08   I 64  51  4. Output in build/release e build/profile. Conservare ogni coppia ELF e VPK con SHA256SUMS prima di ricompilare.
2. **Test hardware da eseguire.** Installare NOLF20001.vpk su una Vita predisposta per vitaGL con libshacccg.suprx. Risoluzione iniziale 960×544, senza MSAA. La barra verde indica che un thread ha ottenuto la maschera del quarto core, gialla indica fallback. Il test non installa CapUnlocker. Dopo 180 frame di riscaldamento registra 3600 iterazioni in RAM. START termina prima. Copiare ux0:data/NOLF20001/frames.csv prima della prova successiva e usare . Il file viene sovrascritto.
3. **Baseline del motore in attesa dei sorgenti forniti dall'utente.** Fissare la baseline 1.3. Verificare separatamente il costo di animazioni, materiali multipass e decodifica video. Non assumere compatibilità con LithTech 2.2. Documentare revisione e dati locali di test. Verificare accessi non allineati, tipi serializzati e dipendenze Win32 su ARM.
4. **Primo avvio.** Integrare file, tempo, input e audio. Verificare caricamento, menu e ritorno al sistema. Portare una scena su vitaGL e confrontare geometria, profondità e trasparenze con la baseline PC.
5. **Sessione giocabile.** Verificare controlli analogici, collisioni, IA, audio, salvataggio e ripresa. Misurare memoria di picco ai cambi di livello. Valutare worker sul quarto core solo dopo profiling e conservare un percorso a tre core.
6. **Obiettivo 60 FPS.** Ripetere tre volte percorsi di 60 secondi in esplorazione, combattimento e scene con effetti a clock fissi documentati. Misurare p50/p95/p99, frame nuovi e refresh persi, con caricamenti separati. Puntare a un frame nuovo per refresh senza frameskip (circa 16,7 ms). Confermare in release senza profiler. Il CSV del diagnostico misura il ciclo CPU e l'attesa di swap, non il tempo GPU né i frame effettivamente presentati.

## Profilazione

Usare [psp2-tooling](https://github.com/Grarak/psp2-tooling) su Linux con DECI4P già configurato. Copiare la directory build/profile dal Mac insieme agli script. Installare esattamente il VPK corrispondente e avviarlo nella sessione attiva. Durante il test eseguire



Serve shasum. Lo script controlla gli hash locali, conserva l'ELF e richiede 30 s di campionamento CPU. Verificare PID e simboli nel report. Usare Razor in una prova separata per i carichi GPU. La build profile usa DWARF 4 e NOASLR. Nessuna cattura hardware eseguita finora.
