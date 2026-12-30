# Skylanders: Giants su PS5 (port non ufficiale)

Port per console con homebrew di [GiantsRecomp](https://github.com/tsapZ/GiantsRecomp),
con grafica tramite [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan).

**Qui ci sono solo sorgenti e strumenti: nessun file del gioco.** Serve il tuo disco
Xbox 360 (Nord America/Europa). Il programma che compili contiene codice del gioco:
tienilo per te, non distribuirlo.

## Il modo semplice: dalla ISO alla cartella del gioco
Serve un PC (non la PS5), circa 15 GB liberi, internet e la ISO del tuo disco.

- **Windows**: installa una volta Ubuntu (`wsl --install -d Ubuntu-24.04`), poi
  doppio clic su `Crea gioco.bat` e scegli la ISO.
- **Ubuntu 24.04**: `bash app/crea-gioco.sh`.

La prima volta installa i programmi, estrae il gioco e lo compila (da mezz'ora in
su), poi crea `SGPS00002` in questa stessa cartella: copiala sulla PS5 in
`/data/homebrew/`. Le volte dopo dice che e' gia' pronta. La cartella contiene il
gioco: **non pubblicarla**.

## Cosa funziona (provato su una PS5, firmware 14.42)
- Grafica, audio, controller, salvataggi; primo livello completato
- Portali fisici USB (versioni PS4 e Xbox) e portale virtuale
- Menu delle impostazioni
- 30 e 60 FPS
- Trofei PlayStation: installazione con `relay.elf`, notifica durante il gioco con `watcher.elf`

## Non ancora provato o non completo
- Risoluzione: solo 1x (720p). A 2x e 3x lo schermo si riempie di immagini rotte
- Icona e musica della home: se mancano, il gioco le crea al primo avvio da
  `default.xex` e `level/title.arc` (l'icona e' piccola sul disco, ingrandita
  risulta un po' sfocata; non ancora provato sulla console). Lo sfondo no: nei
  file controllati non ce n'e' uno. Codificatore ATRAC9 da
  [AT9 & AT3 Converter](https://github.com/Brenyd/AT9-AT3_Converter-Linux)
  (`port/boot/at9_NOTICES.md`)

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
   Se mancano, il gioco mostra un messaggio che dice dove metterli.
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
