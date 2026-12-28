# Skylanders: Giants su PS5 (port non ufficiale)

Port per console con homebrew di [GiantsRecomp](https://github.com/tsapZ/GiantsRecomp),
con grafica tramite [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan).

**Qui ci sono solo sorgenti e strumenti: nessun file del gioco.** Serve il tuo disco
Xbox 360 (Nord America/Europa). Il programma che compili contiene codice del gioco:
tienilo per te, non distribuirlo.

## Cosa funziona (provato su una PS5, firmware 14.42)
- Grafica, audio, controller, salvataggi; primo livello completato
- Portali fisici USB (versioni PS4 e Xbox) e portale virtuale
- Menu delle impostazioni
- 30 e 60 FPS
- Trofei PlayStation: installazione con `relay.elf`, notifica durante il gioco con `watcher.elf`

## Non ancora provato o non completo
- Risoluzione 2x: sperimentale, può disegnare male. 1,5x non è possibile
- Musica del titolo nella home: non inclusa
- La compilazione da zero a partire da questa cartella non è stata ripetuta

## Comandi nel gioco
- Touchpad + R1: 30/60 FPS
- Touchpad tenuto premuto: portale virtuale
- Touchpad + L1: impostazioni

## Compilare (Linux)
Servono clang 18, lld, libclang-rt-18-dev, zlib1g-dev, python3 con Pillow, git,
wget, curl e il font DejaVu.

1. Clona accanto a `probe/` e `port/`:
   - GiantsRecomp in `game/` (commit `aaad765`, con i submodule), e segui le sue
     istruzioni fino alla generazione del codice dal tuo `default.xex`
   - `mihawk-99/PS5_Vulkan` (provato con `7f492b4`) e `PS5_Mesa` (`2577133`)
   - `mihawk-99/PS5_PayloadSDK` in `PS5_PayloadSDK/`
2. `git -C game/thirdparty/skylanders-portal apply ../../../port/skylanders-portal-ps5.patch`
3. Driver Vulkan: in `mihawk-99/PS5_Vulkan`, con `PS5_Mesa` accanto,
   `tools/build-radv.sh release`
4. `bash probe/build-probe.sh`
5. In `port/`:

       bash setup-rexglue.sh
       bash build-core.sh
       bash build-runtime.sh
       bash build-xma.sh
       bash build-gpu.sh
       bash build-game.sh ../game
       bash build-app.sh ../game
       PS5_RADV=/percorso/libvulkan_radeon.ps5.a bash build-title.sh ../game

## Installare sulla PS5
1. Copia `port/game-title/dist/SGPS00002` in `/data/homebrew/`.
2. Copia tutti i file del disco in `SGPS00002/game/`.
3. Avvia il gioco. Le statuine virtuali sono file `.sky` in `/data/sky`.

`icon0.png` in `probe/sce_sys` è un segnaposto: puoi sostituirlo (512x512).

## Trofei
1. Avvia il gioco una volta, poi copia `SGPS00002/UserData/giants/game/default.xex`
   in `trophies/`.
2. `bash trophies/build.sh /percorso/ps5-payload-sdk /percorso/RecompTrophy`
   (SDK ufficiale [ps5-payload-dev/sdk](https://github.com/ps5-payload-dev/sdk)
   recente; la versione 0.50 non conosce il firmware 14.42).
3. `relay.elf` legge `job.txt`, `trophies.txt`, `unlocked.txt` e `TROPHY.UCP` in
   `/data/trophies360/job/`: li prepara
   [RecompTrophy](https://github.com/cptlamarca/RecompTrophy) quando aggiungi il gioco.
   Se l'app si chiude in quel momento (successo su 14.42), i file restano: invia
   `relay.elf` alla porta 9021, poi riavvia.
4. Invia `watcher.elf` dopo ogni riavvio.

Console scollegata da PSN.

## Licenze
GPL-3.0 (vedi `LICENSE`): contiene parti di PS5_Vulkan e RecompTrophy. Le patch si
applicano a progetti con le loro licenze (GiantsRecomp e skylanders-portal: MIT;
rexglue-sdk: vedi il suo `LICENSE`). Non affiliato a Activision, Sony o Microsoft.
