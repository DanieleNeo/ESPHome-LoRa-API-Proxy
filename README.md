# ESPHome LoRa API Proxy — 0.1.1 (prototipo)

Progetto autonomo. Due firmware ESPHome, distribuiti tramite Git: `proxy.yaml` e `tracker.yaml` sono gli entry point da copiare una sola volta nel Device Builder. Nessuna dipendenza da vecchi YAML, packet_transport, MQTT, LoRaWAN, server esterni o integrazioni custom Home Assistant.

## Architettura

```
Home Assistant ── TCP 6053 / Noise ── loragw866 (API diagnostica nativa)
               └─ TCP 6054 / Noise ── API virtuale loratracker866
                                          │ registro dinamico / cache
                                          │ LoRa P2P / AES-256-GCM
                                     loratracker866 (GNSS + ADC)
```

Il tracker non ha Wi-Fi, API TCP, OTA, né deep sleep. Il gateway espone un endpoint per il solo nodo autorizzato dalla chiave radio. L'identità API virtuale usa il MAC STA reale inviato dal tracker. Il gateway non ha una lista configurata dei sensori del tracker. La lista dei sensori esportati, con ID stabili e metadati, è dichiarata **solo nel tracker**; la rilevazione di tutte le entità ESPHome senza dichiarazione esplicita non è ancora implementata. Supportati in questa versione solo sensori numerici, in sola lettura. Non è un tunnel TCP, ma un proxy che termina l'API.

## 1. Repository e preparazione

Target ESPHome **2026.11.0** / ESP-IDF, `esp32-s3-devkitc-1` su entrambi. Altre versioni non qualificate.

### Prima pubblicazione (una sola volta)

Creare un repository Git vuoto (ad esempio GitHub, nome `esphome-lora-api-proxy`). Estrarre il progetto nella directory che sarà la root del repository; non aggiungere una directory contenitore fra la root e `components/`. In quella directory:

```bash
git init -b main
git add .
git commit -m "Initial ESPHome LoRa API Proxy 0.1.1"
git remote add origin https://github.com/OWNER/esphome-lora-api-proxy.git
git push -u origin main
```

Sostituire OWNER e URL con i dati reali. Se esiste già un repository, applicare la patch, committare e fare push senza ripetere `git init` o `remote add`. Non pubblicare credenziali o `secrets.yaml`. Gli esempi non includono credenziali Git: il repository deve essere accessibile dal Device Builder. Per un repository privato si veda [Distribuzione](docs/distribution.md).

### Installazione nel Device Builder

Copiare **soltanto** `proxy.yaml` e `tracker.yaml` nella directory ESPHome. Non copiare `components/`, `packages/` o i file `*.local.yaml`: ESPHome recupera configurazione e sorgenti dal repository. Integrare queste voci in `secrets.yaml`:

```yaml
lora_proxy_repository: "https://github.com/OWNER/esphome-lora-api-proxy.git"
lora_proxy_ref: "main"
wifi_ssid: "YOUR_WIFI_SSID"
wifi_password: "YOUR_WIFI_PASSWORD"
```

Generare le chiavi sul PC dalla root del repository:

```powershell
py -3 tools/generate_secrets.py
```

Su Linux usare `python3`. Copiare le quattro righe generate in `secrets.yaml`. Usare lo stesso `lora_radio_key` per i due firmware, diverso dalle due chiavi Noise. Non pubblicare il file secrets. Non condividere la chiave radio con altri tracker.

```text
/config/esphome/
  proxy.yaml
  tracker.yaml
  secrets.yaml
```

Entrambi gli entry point usano lo stesso URL/ref per `packages` ed `external_components`; la struttura hardware e i componenti custom sono versionati insieme. Cache e controllo aggiornamenti sono gestiti da ESPHome (`refresh: 5min`). Un push non aggiorna i firmware già installati: occorre ricompilare e installare. Per un rilascio riproducibile usare un tag immutabile oppure un riferimento supportato a un commit, anziché un branch mobile; aggiornare i due firmware con la stessa versione. Vedere [Distribuzione](docs/distribution.md).

## 2. Hardware

Pin ricavati dalle configurazioni già usate con Heltec HTIT e SX1262. Non è stata verificata la revisione della PCB. Non abilitare PSRAM senza verificarne la compatibilità con GPIO33–35. GPIO3 è di strapping: non modificarne il circuito.

| Funzione | GPIO |
|---|---|
| SX1262 SPI SCK/MOSI/MISO | 9/10/11 |
| NSS / RST / BUSY / DIO1 | 8/12/13/14 |
| GNSS UART TX/RX (ESP) | 34/33, 115200 baud |
| GNSS e display Vext_Ctrl | 3, HIGH |
| ADC_Ctrl | 2, HIGH |
| GNSS_RST | 35, HIGH (reset rilasciato) |
| ADC batteria | 1, 12 dB, fattore 4.8837 |

Il display non viene gestito. Verificare misura batteria con multimetro. Collegare sempre le antenne adatte prima di alimentare la radio.

## 3. Compilazione e flash

Nel Device Builder di ESPHome eseguire Validate e poi Install per ciascuno dei due YAML. Da CLI:

```bash
esphome config proxy.yaml
esphome config tracker.yaml
esphome compile proxy.yaml
esphome compile tracker.yaml
esphome run proxy.yaml --device /dev/ttyUSB0
esphome run tracker.yaml --device /dev/ttyUSB1
```

Sostituire le porte USB con quelle reali (COMx su Windows). Primo flash USB per entrambi, poi OTA solo per il proxy. Il tracker si aggiorna e si osserva via USB. Se le vecchie definizioni ESPHome con lo stesso `esphome.name` sono ancora presenti nel Device Builder, non lasciare contemporaneamente due definizioni per lo stesso dispositivo; usare soltanto i due nuovi YAML. Se si effettua erase flash / NVS sul tracker o si ripristina una vecchia immagine NVS, **generare una nuova chiave radio su entrambi prima del successivo invio** per evitare riutilizzo nonce AES-GCM.

## 4. Collaudo

Accendere prima il proxy, poi il tracker. Entro circa 20 secondi dall'avvio tracker (se la radio funziona) dovrebbe arrivare il primo snapshot, anche senza fix GPS. Nei log del tracker: `Radio node ready`, `Snapshot 1 part ... radio result 0`; nel proxy: `Discovered loratracker866 MAC=... 8 entities`, `Accepted snapshot ...`. La ricezione del primo snapshot completo è necessaria prima che l'endpoint virtuale accetti connessioni.

In HA: Impostazioni > Dispositivi e servizi > Aggiungi integrazione > ESPHome. Aggiungere il gateway normalmente (IP proxy, TCP 6053, `gateway_api_key`), poi il tracker con **lo stesso IP**, porta **6054**, `tracker_api_key`. Non usare il nome host del tracker perché non ha IP. L'inserimento manuale è necessario: mDNS virtuale non implementato. Se il vecchio tracker è già registrato con il medesimo MAC, il nuovo endpoint può entrare in conflitto con quell'istanza. In questo progetto clean start rimuovere o riconfigurare la vecchia integrazione, se presente, prima di aggiungere quella nuova.

Il gateway mostra online, RSSI, SNR, numero di client API. Il tracker mostra latitude, longitude, altitude, speed, course, satellites, HDOP, battery voltage. Attendere il fix all'aperto. Le coordinate sono sensori numerici e non creano automaticamente un `device_tracker` di HA. Il guard RMC (checksum e stato A/V, validità 5 s) invalida posizione, altitudine, velocità e direzione quando manca il fix; è da qualificare con le frasi NMEA reali del dispositivo. HDOP e satelliti sono invalidati se non arrivano RMC recenti. Il GPS nativo conserva internamente l'ultimo valore per singolo campo, quindi non è garantita la freschezza di ciascun campo quando il GNSS continua a inviare frasi incomplete.

Ogni 180 s viene inviato uno snapshot completo. Dopo 420 s senza snapshot completo il tracker virtuale viene disconnesso; il gateway rimane disponibile. Una variazione della lista sensori forza la riconnessione per rieseguire l'enumerazione; la gestione di entità rimosse sul registro HA va collaudata.

Test opzionale da PC con Python 3.11+:

```bash
python -m pip install aioesphomeapi
python tools/probe.py IP_DEL_PROXY
```

Inserire `tracker_api_key` quando richiesto. Lo script prova la connessione Noise, l'identità, l'elenco e la sottoscrizione degli stati senza pubblicare credenziali.

## 5. Radio e sicurezza

Impostazioni iniziali comuni: 868.3 MHz, SF7, 125 kHz, CR 4/5, preambolo 8, CRC, sync privato, potenza condotta 10 dBm. Scelte per un collaudo a breve distanza e per evitare un canale centrato sul limite inferiore 863 MHz. Verificare antenna/guadagno/ERP e normativa nazionale prima dell'uso. Non aumentare SF, potenza o frequenza dei pacchetti senza ricalcolare airtime e verificare la conformità. Il profilo predefinito con otto entità produce circa 2 frame e 0.53 s di airtime per ciclo, ~0.3% su 180 s (stima SF7, senza riavvii o altri trasmettitori). Limite massimo 4 frammenti da 194 byte su questo profilo, ~0.7% in regime. Il firmware non implementa un contabilizzatore normativo dell'airtime; riavvii ripetuti possono aumentarlo.

Il protocollo applicativo è documentato in `docs/protocol.md`. AES-256-GCM con chiave dedicata, AAD che comprende il MAC e la sequenza, contatore boot persistito in NVS sul tracker. Protezione replay durante il funzionamento del gateway, non persistita attraverso il suo riavvio (limite del prototipo). Non usare per attuatori o localizzazione di sicurezza. Noise nativo della libreria ESPHome lato TCP, con codec e sessione implementati dal proxy. Le primitive GCM sono quelle mbedTLS di ESP-IDF, non implementate a mano.

## 6. Stato reale e prossimi passi

La patch 0.1.1 modifica esclusivamente configurazione e distribuzione; non modifica C++ o protocollo radio. Test host eseguiti: codifica e decodifica snapshot, validazione input, reassembly, duplicati e sequenze, guard GNSS, timeout, dispatch API e framing. Controllo sintattico dei Python, parsing YAML e verifica strutturale della distribuzione Git (vedere `tests/check_distribution.py`). Non sono stati eseguiti `esphome config`, la compilazione ESP-IDF, test reali AES-GCM/Noise o integrazione HA nell'ambiente di preparazione (toolchain non installato, rete di installazione non disponibile). Il primo collaudo dell'utente serve anche a verificare la compatibilità delle API C++ e delle opzioni ESPHome.

Prossime iterazioni: supporto delta e heartbeat separati dai manifest, ACK e ritrasmissioni selettive, rilevamento automatico delle entità sul nodo, mDNS per dispositivi virtuali, comandi bidirezionali, registro persistente, replay resistente al riavvio del gateway, sleep e più nodi. Non ancora implementati.

## Riferimenti

- https://developers.esphome.io/architecture/api/protocol_details/
- https://esphome.io/components/sx126x/
- https://esphome.io/components/gps/
- https://esphome.io/components/uart/
- https://eur-lex.europa.eu/eli/dec_impl/2025/105/oj
