# Sviluppo e distribuzione da Git

## Struttura

- `components/`: sorgenti dei componenti ESPHome, caricati tramite `external_components`.
- `packages/proxy.yaml`, `packages/tracker.yaml`: configurazioni complete condivise, prive di `!secret` e di riferimenti a checkout locali.
- `proxy.yaml`, `tracker.yaml`: entry point del Device Builder; i segreti sono risolti localmente e passati ai package come substitutions.
- `proxy.local.yaml`, `tracker.local.yaml`: entry point per sviluppo nel checkout Git (sorgenti anche non committati). Non copiarli nel Device Builder insieme ai file remoti.

## Iterazione

Nel checkout locale, se si dispone del toolchain ESPHome, creare un `secrets.yaml` non versionato con le chiavi e compilare:

```bash
esphome config proxy.local.yaml
esphome config tracker.local.yaml
esphome compile proxy.local.yaml
esphome compile tracker.local.yaml
```

Eseguire anche `python tests/run_host_tests.py` (richiede g++) e `python tests/check_distribution.py` (richiede PyYAML: `python -m pip install pyyaml`). Commit e push su `main` dopo le modifiche. Il Device Builder usa `proxy.yaml` e `tracker.yaml` remoti; dopo almeno cinque minuti dall'ultimo controllo delle cache, avviare Validate/Install. Per forzare un controllo remoto durante il debug, impostare temporaneamente `refresh: 0s` in **entrambe** le sezioni `packages` ed `external_components` dei due entry point locali; poi ripristinare `5min`. Evitare push durante una coppia di compilazioni: i due sistemi di fetch hanno cache distinte e `main` può cambiare fra i due. I tag immutabili eliminano questa ambiguità.

## Versioni e distribuzioni

Durante lo sviluppo usare `main`. Dopo il collaudo di entrambi i firmware, creare un tag annotato sul commit validato, ad esempio:

```bash
git tag -a v0.1.1 -m "Release 0.1.1"
git push origin v0.1.1
```

Nel `secrets.yaml` del Device Builder cambiare `lora_proxy_ref` in `"v0.1.1"`. Il tag deve esistere prima di compilare. Non spostare o riutilizzare i tag già pubblicati. Per tornare allo sviluppo, reimpostare `main`. Per i rilasci fissati si può impostare `refresh: never` nella sezione `external_components` (non necessario; lasciare 5min nei template universali). Non modificare la chiave radio a ogni compilazione. Per cancellazione NVS seguire invece la procedura di sicurezza del README.

## Repository privato (opzionale)

Se il server richiede autenticazione HTTPS, aggiungere `username: !secret git_username` e `password: !secret git_token` sia al mapping `packages.firmware`, sia al mapping `external_components[0].source`, in entrambi i file copiati nel Device Builder. Usare un token di sola lettura appropriato al provider. Non inserirlo nell'URL, nei file pubblicati o nei log. ESPHome può memorizzare le credenziali in chiaro nella propria cache; proteggere filesystem e backup. Non configurato automaticamente in questa patch perché non è noto il server Git utilizzato.

## Limiti

I due firmware richiedono ancora compilazione ESPHome/ESP-IDF e prova sul campo. Non c'è pubblicazione automatica né OTA radio. Il tracker si aggiorna via USB; il gateway via USB inizialmente e OTA in seguito. I package Git e i componenti Git sono gestiti dal Device Builder, non dall'ESP32. L'indisponibilità del repository può impedire nuove compilazioni ma non il normale funzionamento del firmware già installato.

Riferimenti: https://esphome.io/components/packages/ e https://esphome.io/components/external_components/.
