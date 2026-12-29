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
- Risoluzione: solo 1x (720p). A 2x e 3x lo schermo si riempie di immagini rotte
- Musica del titolo nella home: non inclusa

## Comandi nel gioco
- Touchpad + R1: 30/60 FPS
- Touchpad tenuto premuto: portale virtuale
- Touchpad + L1: impostazioni

## Compilare (Ubuntu 24.04)
Serve il tuo `default.xex` (dal disco, Nord America/Europa). Un comando fa tutto:

    bash build-all.sh /percorso/default.xex

Se mancano dei pacchetti, lo script si ferma e stampa il comando per installarli.
Scarica da solo sorgenti e SDK, quindi servono Internet e parecchio spazio libero
(tieni almeno 15 GB). Con 2 processori ci ha messo circa 40 minuti.
Il risultato è `port/game-title/dist/SGPS00002`. Se si interrompe, rilancialo:
il registro è `build-all.log`. Il `default.xex` di un'altra versione viene rifiutato.

La compilazione è stata provata su un Ubuntu pulito; il programma così ottenuto
non è ancora stato avviato sulla console. Su Windows con WSL non è provata.

## Installare sulla PS5
1. Copia `port/game-title/dist/SGPS00002` in `/data/homebrew/`.
2. Copia tutti i file del disco in `SGPS00002/game/`.
3. Avvia il gioco. Le statuine virtuali sono file `.sky` in `/data/sky`.

`icon0.png` in `probe/sce_sys` è un segnaposto: puoi sostituirlo (512x512).

## Installatore da ISO
`installer/giants-installer.elf` si invia alla porta 9021, come gli altri payload.
Cerca la ISO del disco sulle chiavette (exFAT) e in `/data`, controlla che sia la
versione giusta ed estrae i file in `/data/homebrew/SGPS00002/game/`. Se accanto
alla ISO c'è la tua cartella `SGPS00002` (quella compilata), copia anche il
programma. L'installatore non contiene file del gioco; la cartella compilata sì,
quindi **non pubblicarla**. Per compilarlo: `bash installer/build.sh /percorso/ps5-payload-sdk`
(SDK ufficiale ps5-payload-dev recente).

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
