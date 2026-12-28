# Test PS5 per il porting di Skylanders: Giants

Verifica sulla console ciò che il runtime ReXGlue richiede. Non contiene nulla del gioco.
Compilato ma **mai eseguito su una PS5**. Su Linux ne è stata controllata solo la logica.

## Avvio (etaHEN + ShadowMountPlus + ftpsrv)
1. Via FTP (porta 2121) copia la cartella `dist/PPSA99160` in `/data/homebrew/`.
2. Avvia "Giants PS5 Probe". Non mostra grafica: lavora pochi secondi, manda una notifica ed esce.
3. Recupera `/data/homebrew/PPSA99160/giants-probe.log`.
   Se manca o si ferma a metà, salva anche il klog (porta 3232): righe `giants-probe:` e l'eventuale crash.

## Cosa controlla
- setjmp/longjmp, 64 thread con stack da 1 MiB e TLS, cambio di fiber
- 4,5 GiB di memoria diretta con le 9 viste della memoria Xbox 360, più 2 GiB liberi per Vulkan
- gestione degli errori di accesso alle pagine (usata per sincronizzare CPU e GPU) e loro costo

## Ricompilare (Linux)
Servono clang 18, lld, libclang-rt-18-dev, zlib1g-dev, python3, git, wget.
Clona `mihawk-99/PS5_PayloadSDK` accanto a questa cartella, poi `./build-probe.sh`.

Gli strumenti di build in `tools/`, `tooling/`, `vendor/`, `sce_sys/` vengono da PS5_Vulkan (GPL-3.0, vedi LICENSE).
