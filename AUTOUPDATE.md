# qBittorrent con auto-aggiornamento

Questo ramo contiene l'ultima versione stabile di qBittorrent più una patch che la fa aggiornare da sola su Windows.

## Come funziona

1. `.github/workflows/autoupdate_release.yaml` controlla ogni giorno se upstream ha pubblicato una nuova versione stabile. Se c'è, ci applica sopra la patch, compila l'installer, lo collauda, lo salva in `installer/` e lo pubblica come release di questo repository.
2. qBittorrent controlla le release all'avvio e ogni 24 ore (se "Controlla gli aggiornamenti" è attivo), scarica l'installer in background e ne verifica lo SHA-256.
3. Quando è pronto chiede se riavviare. Con "Sì" si chiude, si aggiorna senza altre finestre a parte la richiesta di permessi di Windows, e si riapre.

## Messa in funzione

- Il repository deve essere pubblico: l'app legge le release senza credenziali.
- Questo ramo deve essere quello predefinito, altrimenti GitHub non fa partire il controllo giornaliero.
- In un fork le Actions vanno abilitate a mano una volta, dalla scheda "Actions".
- La prima installazione si fa a mano, con l'installer in `installer/`.

## Manutenzione

- Se la patch non si applica più a una nuova versione, il workflow fallisce e non pubblica nulla: le copie installate restano dove sono.
- Per ripubblicare la stessa versione dopo aver modificato la patch, avvia il workflow a mano con `revision` = 1, 2, ... (diventa x.y.z.1).
- L'installer non è firmato: al primo avvio manuale SmartScreen può mostrare un avviso.
- Il repository da cui arrivano gli aggiornamenti si cambia con l'opzione CMake `QBT_SELF_UPDATE_REPOSITORY`; il workflow la imposta da solo.
