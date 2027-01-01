# Piano di lavoro – ZOOM L-8 ADVANCED

Aggiornato: 1 gennaio 2027 · **Versione 1.7.0** (schermate raggruppate e aspetto Windows 11, riascolto, sovraincisione, metronomo e REC dal telefono: da compilare e provare): Fasi 1-10 completate, Fase 11 svolta in parte (vedi sotto). Storia delle versioni in [CHANGELOG.md](../CHANGELOG.md).

## 1. Cosa sappiamo dello Zoom L-8 via USB

Fonti: manuale operativo Zoom L-8 e recensione Sound On Sound (link in fondo).
Questi punti sono **documentati**; quelli già visti sul mixer reale sono
indicati sotto la tabella delle ipotesi, gli altri vanno confermati con lo
strumento diagnostico della Fase 2.

| Aspetto | Dato documentato |
|---|---|
| Tipo di interfaccia | USB 2.0, **12 ingressi / 4 uscite** verso il computer |
| Formato | 24 bit, **44,1 o 48 kHz** (96 kHz non disponibile via USB) |
| 12 canali verso il PC | MASTER L/R, CH1…CH6, CH7 L/R, CH8 L/R |
| Punto di prelievo canali | prima del low-cut, dell'EQ e del fader (segnale "grezzo" dopo il preamp) |
| Punto di prelievo Master | dopo il fader |
| 4 canali dal PC | **USB 1-2 entrano nel canale 7, USB 3-4 nel canale 8** (selezionando USB con INPUT SEL) |
| Driver | Windows e Mac: driver Zoom "L-8 Driver". Modalità "iOS" = class compliant |
| Uscite cuffia/monitor | 1 cuffia Master + 3 MONITOR OUT (A, B, C), ognuna commutabile su MASTER o MIX A/B/C |
| Mix monitor | Creati **solo con i fader fisici** in modalità MIX A–C; mute, EQ, pan e low-cut sono condivisi con il Master |

### Conseguenza principale

**Le 4 uscite USB non arrivano direttamente alle uscite fisiche**: entrano nei
canali 7 e 8 del mixer hardware e passano dai suoi fader. Quindi lo L-8 da solo
**non può portare quattro mix monitor generati dal software** a quattro uscite
indipendenti. Al massimo:

- **2 mix stereo software**: mix X su USB 1-2 (CH7) e mix Y su USB 3-4 (CH8).
  Nei mix hardware si alza CH7 solo nel MIX A e CH8 solo nel MIX B, e si
  abbassano gli altri canali in quei mix per non raddoppiare i segnali.
  Da verificare in pratica (vedi ipotesi H6).

Le **architetture di uscita** possibili sono tre. Oggi si usa la A; la B richiede
il ricampionatore, non ancora scritto:

| Modalità | Ingressi | Uscite monitor | Note |
|---|---|---|---|
| A. Solo L-8 | 12 dallo L-8 | 2 mix stereo via CH7/CH8 + mix hardware | Nessun hardware extra; limitazioni sopra |
| B. L-8 + interfaccia esterna | 12 dallo L-8 | 4 mix su interfaccia con ≥ 8 uscite (o ≥ 4 mono) | Due dispositivi con clock diversi: serve compensare la deriva (vedi Fase 2) |
| C. Altra interfaccia | quelli dell'interfaccia | quelli dell'interfaccia | Il programma funziona anche senza L-8 |

Nel motore audio i 4 bus monitor esistono sempre; cambia solo a quali uscite
fisiche vengono mandati (mappa uscite in SETTINGS).

## 2. Ipotesi NON verificate (da controllare sul mixer reale)

| # | Ipotesi | Come verificarla | Impatto se falsa |
|---|---|---|---|
| H1 | Lo L-8 **non espone un protocollo di controllo** (MIDI o HID) per fader, mute, EQ, scene: il PC può solo scambiare audio | Linux: `lsusb -v -d <vid>:` e `amidi -l`; Windows: Gestione dispositivi → cercare dispositivi MIDI/HID Zoom | Se esistesse, si potrebbe controllare anche il mixer hardware (fase extra) |
| H2 | Su **Linux** lo L-8 funziona in modalità "iOS" (class compliant, USB Audio Class 2) con ALSA/PipeWire senza driver | `arecord -l`, `aplay -l`, `cat /proc/asound/card*/stream0` con il mixer in modalità iOS | Senza class compliance lo L-8 non sarebbe utilizzabile su Linux |
| H3 | Su **Windows** il driver Zoom offre **ASIO** (oltre a WASAPI/MME) | Pannello ASIO e elenco dispositivi RtAudio (strumento Fase 2) | Senza ASIO latenza più alta con WASAPI |
| H4 | L'**ordine dei 12 canali** USB è quello del manuale (Master L/R per primi) | Segnale di prova su un ingresso alla volta, meter del diagnostico Fase 2 | Basta una tabella di mappatura in config |
| H5 | La frequenza di campionamento si imposta **sul mixer**, non dal computer | Aprire lo stream a 44,1 e 48 kHz e leggere l'esito | Gestire l'errore e avvisare l'utente |
| H6 | In modalità A il canale USB (CH7/CH8) può essere **alzato solo in un mix** A/B/C e abbassato nel Master | Prova manuale sui fader in modalità MIX | Modalità A ridotta a 1 mix software |
| H7 | **Latenza** andata/ritorno accettabile per i monitor (obiettivo < 10 ms a 48 kHz, buffer 64–128) | Misura loopback nel diagnostico Fase 2 | Buffer più grandi o monitor diretti hardware |
| H8 | In modalità B i due dispositivi derivano di poco (ppm) e basta un **ricampionatore adattivo** leggero | Misura della deriva per 30 minuti | Consigliare interfaccia unica (modalità C) o clock sincronizzato |
| H9 | ~~libsndfile per tutti i formati~~ **Chiusa in Fase 7**: si usano dr_libs (WAV/FLAC/MP3) e stb_vorbis (OGG), file singoli senza vcpkg | – | – |
| H10 | **RtAudio** con ASIO su Windows e ALSA/PulseAudio/JACK su Linux copre tutti i casi; PipeWire tramite i suoi strati compatibili PulseAudio/JACK | Strumento diagnostico Fase 2 | Backend aggiuntivo |

**Riscontri sul mixer reale (Windows, dal 14/12/2026):**
- H3: senza il driver Zoom lo L-8 non compare tra i dispositivi ASIO; con WASAPI
  si vedono solo MASTER L/R. Con il driver e ASIO arrivano i 12 ingressi.
- H6: il ritorno su CH7, alzato in un mix A/B/C dello L-8, è stato usato per
  sentire gli effetti (20/12). Il ritorno su CH8 non è ancora stato provato.
- Le altre ipotesi restano aperte, comprese latenza (H7) e uso su Linux (H2).

**Decisioni prese (14/12/2026):**
- L'app si userà su **Windows e Linux**: ogni fase va compilata e provata su entrambi.
- **Nessuna interfaccia audio esterna** per ora: la modalità **A (solo L-8)** è
  quella principale. Il software genera 2 mix monitor stereo (USB 1-2 su CH7,
  USB 3-4 su CH8); gli altri mix restano quelli hardware dello L-8. I 4 bus
  monitor restano nel motore, pronti per un'interfaccia futura (modalità B/C).
- Il ricampionatore per due dispositivi (modalità B) è rimandato: non serve finché non c'è un secondo dispositivo.

**Cosa serve ancora:** eseguire `zl8_diag` con lo L-8 collegato, su Windows e su
Linux, e conservare i file di risultato (`zl8_diag_report.json`).

## 3. Fasi

Regola: non si passa alla fase successiva finché quella corrente non compila
su Windows e Linux e i suoi test passano. Ogni fase consegna codice completo,
CMake aggiornato, istruzioni, test e documentazione.

### Fase 1 – Progetto e architettura ✅
- CMake ≥ 3.24, C++20, preset Windows (VS 2022) e Linux (Ninja).
- FLTK 1.4.5 e nlohmann/json 3.12 scaricati automaticamente.
- Configurazione JSON con formato e numero di versione, correzione dei valori
  non validi, scrittura atomica, `user.json` sopra `default.json`.
- Cartelle dati create automaticamente.
- Finestra principale 1920×1080 ridimensionabile con le 11 schermate (vuote,
  con indicazione della fase), barra di stato, tema scuro.
- Test: 45 controlli su configurazione, versioni, file e cartelle + verifica di `default.json`.
- **Verificato:** compilazione e test su Linux (GCC 13). **Da verificare:** compilazione con VS 2022 sul tuo PC.

### Fase 2 – Motore audio e dispositivo L-8 ✅ (da provare sul mixer reale)
- **RtAudio 6.0.1**: ASIO + WASAPI su Windows; ALSA, PulseAudio, JACK su Linux.
- `ZoomL8Device`: elenco API e dispositivi, riconoscimento dello L-8 per nome
  (ipotesi: il nome contiene "L-8" o "LiveTrak"), scelta automatica dell'API
  (prima quella in cui compare lo L-8: ASIO, JACK, ALSA, WASAPI, PulseAudio),
  nomi dei 12 ingressi e delle 4 uscite secondo il manuale.
- `AudioEngine`: stream full duplex float 32 bit non interleaved, buffer
  32–4096, callback senza allocazioni, lock o I/O (verificato da un test che
  conta le allocazioni); meter picco/RMS/clip per ogni canale con atomici;
  `SpscRing` lock-free per le fasi successive; limiter di protezione
  (tetto -0,3 dBFS, protegge anche da NaN/Inf); conteggio overflow/underflow;
  carico DSP.
- Riconnessione: watchdog che riapre il dispositivo per nome se RtAudio
  segnala lo scollegamento, se lo stream si ferma o se il callback non viene
  più chiamato per 1,5 s (driver ASIO che non segnalano nulla).
- Modalità DEMO: 12 sorgenti virtuali (sinusoidi, rumore rosa, cassa a 120 BPM)
  e loopback virtuale delle uscite, a ritmo reale su un thread dedicato.
- Tono di prova (1 kHz, -20 dBFS) su un'uscita a scelta.
- Misura di latenza andata/ritorno con impulso e soglia adattiva al rumore.
- Strumento `zl8_diag`: elenco dispositivi, prova a 44,1/48 kHz, livelli per
  canale, latenza, report JSON (chiude le ipotesi H1–H8).
- Schermata SETTINGS: API, ingresso, uscita, frequenza, buffer, DEMO,
  Avvia/Ferma/Salva, tono di prova, misura di latenza, stato del motore,
  meter a LED di ingressi e uscite con peak hold e clip.
- Test: 124 controlli + diagnostica DEMO in CTest; puliti anche con
  ThreadSanitizer e AddressSanitizer/UBSan su Linux.
- Rimandato: dispositivi separati per ingresso e uscita con ricampionatore
  (modalità B), perché non c'è un'interfaccia esterna.
- **Verificato:** compilazione, test e GUI su Linux (GCC 13, senza scheda audio:
  solo DEMO). **Da verificare:** compilazione con VS 2022, ASIO/WASAPI, ALSA/JACK
  reali e tutto il comportamento con lo L-8 collegato (`zl8_diag`).

### Fase 3 – Mixer ✅ (da provare sul mixer reale)
- `MixerModel`: canali (nome, fader -∞…+10 dB, pan, mute, solo), Master
  (fader, mute, uscite L/R selezionabili), salvataggio JSON versionato
  (`config/mixer.json`, ricaricato all'avvio; base per i profili della Fase 9).
- Legge di pan a potenza costante (-3 dB al centro); scala del fader simile a
  quella dello L-8 (0 dB a 3/4 della corsa).
- SOLO "in place": se un canale è in solo, gli altri non in solo tacciono.
- Protezione dall'anello con lo L-8: i canali MASTER L/R nascono in MUTE (il
  Master del software esce su USB1-2 → CH7 → MASTER del mixer → di nuovo nel
  software). CH7 e CH8 L/R nascono panoramicati a sinistra/destra.
- Motore: bus Master stereo; parametri dalla GUI tramite `TripleBuffer`
  lock-free; rampe lineari di 10 ms su tutti i guadagni (niente click).
- Controlli personalizzati: `L8Fader` (tappo nero con linea bianca, scala in dB,
  doppio clic = 0 dB, Shift = fine, rotella, frecce), `PanKnob`, `LitButton`
  (MUTE rosso, SOLO giallo), meter compatti per canale e meter del Master.
- Schermata MIXER operativa; i canali seguono il dispositivo attivo.
- Test: 188 controlli (scala fader, pan, modello, solo/mute, JSON,
  TripleBuffer multi-thread, mixing, uscite, rampe senza salti, nessuna
  allocazione nel callback); puliti con TSan e ASan/UBSan.
- Rimandato alla Fase 10: rifinitura grafica definitiva in stile L-8 e
  collegamento stereo dei canali 7/8.

### Fase 4 – Analizzatori ✅ (da provare sul mixer reale)
- Dipendenza: **KissFFT 131.2.0** (BSD-3) via FetchContent; si compilano solo
  `kiss_fft.c` e `kiss_fftr.c`, senza il CMake di KissFFT.
- `SpectrumCore`: FFT reale 1024/2048/4096/8192 con finestra di Hann, spettro
  normalizzato (sinusoide a piena scala = 0 dBFS).
- `SpectrumAnalyzer`: il callback copia i campioni degli ingressi attivi in
  code lock-free (`SpscRing`, nessuna allocazione); un thread dedicato calcola
  le FFT (~30 al secondo per ingresso), la media temporale (0–3 s), il peak
  hold (1–10 s o infinito, poi discesa a 20 dB/s) e le 5 frequenze dominanti
  (interpolazione parabolica, distanti almeno un semitono). Già pronto per
  analizzare i bus monitor (Fasi 5 e 6).
- Schermata SPECTRUM: un analizzatore per ingresso (griglia o vista singola),
  asse logaritmico 20 Hz–20 kHz, -120…0 dB, spettro riempito, linea di peak
  hold, marcatori e valori delle frequenze dominanti; per ogni ingresso
  ON (analisi attiva), FRZ (freeze), HOLD; FFT, media e tenuta comuni,
  salvate in `config/user.json` (sezione `analyzer`).
- Test: livello e frequenza di sinusoidi note per tutte le dimensioni FFT,
  due sinusoidi, silenzio, media, peak hold e reset, attivazione, cambio FFT,
  thread reale, analisi degli ingressi nel motore, nessuna allocazione nel
  callback con l'analisi attiva.

### Fase 5 – Monitor ✅ (da provare sul mixer reale)
- 4 bus monitor stereo nel motore, **indipendenti dal Master e dai fader del
  MIXER** (mandate pre-fader): per ogni ingresso livello, pan, mute e solo
  (solo interno al monitor); per ogni bus nome, fader generale, mute, MONO,
  uscite L/R proprie, meter, EQ. Bus e Master che usano la stessa uscita si
  sommano. Rampe di 10 ms come nel MIXER; parametri tramite `TripleBuffer`.
- Matrice di routing ingressi × 4 monitor (livelli in dB, MUTE con clic
  destro, doppio clic = 0 dB/spento, trascinamento o rotella).
- EQ per uscita, 20 bande a posizione fissa: HPF, low shelf, 8 peak,
  high shelf, LPF, 8 notch (attenuazione regolabile, mai guadagno), più BYPASS.
  Biquad RBJ in doppia precisione (forma trasposta II); i parametri vengono
  inseguiti in ~30 ms con coefficienti ricalcolati ogni 32 campioni e
  l'accensione/spegnimento di una banda è una dissolvenza di 20 ms: niente click.
- Avviso di anello con lo L-8: se un monitor esce su USB 1-2 (CH7) o 3-4 (CH8)
  e riceve CH7, CH8 o MASTER, la schermata lo segnala.
- Preset per singolo monitor in `Profiles/Monitor/*.json`; stato completo in
  `config/mixer.json` (formato v2, i file v1 della Fase 3 restano validi).
- Schermate **MONITOR 1-4** (strisce o matrice + pannello del bus; dalla
  v0.16.0 sono le viste MONITOR 1-4 della schermata MIXER) ed
  **EQUALIZER** (grafico con spettro dell'uscita, curva di risposta e bande;
  tabella delle 20 bande). Le uscite monitor sono sempre analizzate (base per
  l'anti-Larsen della Fase 6).
- Mappa uscite fisiche: in modalità A (solo L-8) le 4 uscite USB sono
  USB1-2 → CH7 e USB3-4 → CH8, quindi al massimo 2 monitor stereo (o 4 mono)
  arrivano allo L-8 e vanno alzati nei MIX A/B/C hardware. Le modalità B/C
  useranno le uscite di un'interfaccia esterna con lo stesso menu.
- Test: risposta in frequenza di tutti i filtri, somma delle bande, bypass,
  correzione dei valori, EQ nel tempo (+6 dB misurati, HPF), assenza di click
  durante accensione/salti/spegnimento, modello (indipendenza dal Master,
  mono, solo, mute, avviso di anello, JSON v1/v2, preset), mixing ed EQ nel
  motore, nessuna allocazione nel callback con 4 bus e tutte le bande accese.
- Modifica delle bande trascinandole sul grafico: fatta nella Fase 6.

### Fase 6 – Anti-Larsen ✅ (da provare con il sistema reale)
- Analisi continua dello spettro delle 4 uscite monitor (thread di analisi
  della Fase 4, spettro dopo l'EQ). Il rilevatore (`FeedbackDetector`) segue
  nel tempo i 12 picchi più forti di ogni uscita e li considera possibile
  Larsen quando, tutti insieme:
  - superano la mediana dello spettro circostante (±1/3 di ottava) di
    22/17/12 dB (sensibilità bassa/media/alta);
  - restano presenti per 2,0/1,4/0,8 s;
  - non si spostano più di 25 cent;
  - non calano più di 3 dB/s (una nota che si spegne non è Larsen);
  - non fanno parte di una serie armonica: armonica superiore di un picco più
    basso non molto più debole, o fondamentale con almeno due armoniche.
    Un Larsen che cade per caso su un multiplo di una nota è molto più forte
    dell'armonica attesa e non viene escluso.
- Modalità **Spento / Assistito / Automatico** (salvata in `user.json`,
  sezione `antiLarsen`). Assistito: frequenze sospette in rosso sul grafico,
  nella barra di stato e sul selettore dell'uscita, con pulsanti che
  applicano un notch (Q 20, -6 dB; ripetuto sulla stessa frequenza scende di
  3 dB). Automatico: crea notch nelle bande Notch libere, al massimo
  *Notch auto* per uscita, e li approfondisce di 3 dB al secondo finché il
  picco resta, fino ad *Att. max*. I notch dell'utente non vengono toccati;
  quelli automatici sono marcati "A" sul grafico e si tolgono con *Togli auto*.
- Grafico EQ modificabile: trascina un punto (frequenza e guadagno), rotella
  sul punto (Q), doppio clic (ON/OFF).
- I notch fanno parte dell'EQ dell'uscita: salvati in `mixer.json` e nei
  preset monitor (nei profili dalla Fase 9).
- Test: Larsen simulato (2637 Hz che cresce, in mezzo a musica che cambia e
  rumore) trovato e nessuna nota scambiata; accordo d'organo tenuto 5 s e nota
  senza armoniche che si spegne non segnalati; notch suggeriti (stessa banda,
  approfondimento, limite, nessuna banda libera); modalità automatica (limite
  di numero e attenuazione, notch dell'utente intatti, nessuna azione in
  assistito, rimozione); configurazione.
- **Limite dichiarato**: nessun sistema automatico garantisce l'assenza di
  Larsen. Una nota pura senza armoniche tenuta a lungo (es. un synth sinusoidale)
  può essere segnalata; un Larsen che nasce e cresce in meno del tempo di
  persistenza viene visto solo dopo. La modalità automatica va usata con limiti
  prudenti e il controllo dei volumi resta al fonico.
- **v0.17.0 – rilevamento migliorato** (prova reale: microfono davanti alla
  cassa, fischio non riconosciuto e notch manuale senza effetto). Cause e
  correzioni:
  - si analizzavano solo le uscite monitor: se il microfono non era mandato a
    un MONITOR lo spettro era vuoto. Ora si analizzano anche gli ingressi
    fisici (analizzatore acceso per loro quando l'anti-Larsen non è spento);
    i sospetti di un ingresso valgono anche per le uscite che lo ricevono
    (`mergeFeedbackCandidates`), la modalità automatica mette lì i notch;
  - se l'ingresso non arriva a nessuna uscita con destinazione, il Larsen
    passa solo dallo L-8 (MASTER, MIX A/B/C): avviso esplicito invece di
    silenzio, perché nessun filtro del PC può agire;
  - un Larsen forte satura e si riempie di armoniche dispari: veniva escluso
    come "nota musicale". Il picco più forte dello spettro (sopra -30 dBFS)
    con armoniche solo dispari, o tutte 15 dB più deboli, è distorsione;
    le armoniche fino alla 12a sono riconosciute come tali;
  - sotto ~250 Hz la mediana attorno al picco (±1/3 di ottava) aveva meno di
    4 bin e la prominenza restava 0: finestra minima ±12 bin;
  - via rapida: un picco che cresce ≥ 6 dB/s a frequenza ferma ed è quasi
    alla prominenza richiesta viene segnalato dopo 0,6 s;
  - un Larsen riconosciuto resta tale finché è fermo e forte (isteresi);
  - meno falsi allarmi: deriva misurata sull'ultimo secondo e sullo spettro
    senza media (`SpectrumFrame::rawDb`, il vibrato di una voce si vede),
    somma delle discese di livello ≤ 8 dB/s (la musica va su e giù), picco
    entro 30 dB dal più forte.

### Fase 7 – Registrazione ✅ (da provare con il sistema reale)
- Dipendenza: **dr_libs** (dr_wav, file singoli in C, FetchContent) al posto
  di libsndfile: nessun vcpkg su Windows e nessun pacchetto di sistema su
  Linux (H9 risolta così; la decodifica delle basi usa dr_flac/dr_mp3 e
  stb_vorbis nella Fase 8).
- WAV 16/24/32 bit PCM e 32 bit float (saturazione, senza dither). Sorgenti:
  ogni ingresso (mono), Mix Master del programma (stereo, dopo il fader e
  prima del limiter), i 4 mix monitor (stereo, dopo EQ e fader). Basi e click
  si aggiungono nella Fase 8 (stesso meccanismo, `TapKind::Virtual`).
- Sincronizzazione per costruzione: il callback copia i campioni di tutte le
  tracce, interlacciati, in **una sola** coda lock-free (4 s). Se il disco
  rallenta e la coda è piena, il blocco viene scartato per tutte le tracce
  insieme (contato e mostrato come "campioni persi"): le tracce restano
  allineate fra loro. Il thread di scrittura svuota la coda ogni 50 ms,
  separa le tracce, converte e scrive. Nel callback nessuna allocazione,
  nessun lock, nessun I/O e nessuna notifica.
- Schermata **RECORDING**: REC / PAUSA / STOP, contatore, nome della
  sessione, cartella (salvata in `user.json`), formato, tracce, MB al minuto,
  spazio libero e autonomia stimata, campioni persi, meter.
- Sessione: `Nome/Audio/NN_Traccia.wav`, `Preset/Monitor/*.json`,
  `Configurazione/user.json` e `mixer.json` (copie al momento del REC),
  `InfoSessione.json` (inizio, fine, formato, dispositivo, durata, tracce e
  file). Una cartella esistente non viene mai sovrascritta (`Nome_2`...).
  Un riavvio del motore o la chiusura del programma chiudono i file in modo
  corretto; un errore di scrittura (disco pieno) ferma la registrazione e
  lascia validi i file fino a quel punto.
- Test: registrazione di segnali noti nei 4 formati riletti e confrontati
  campione per campione; tracce allineate (stesso campione su ingresso,
  Master e monitor); pausa; sorgente mancante; argomenti non validi; coda
  piena (registrati + persi = catturati, tracce di uguale lunghezza);
  nessuna allocazione nel callback con il registratore attivo; sessioni,
  nomi e InfoSessione.json; configurazione.
- **Limiti**: i WAV classici sono limitati a 4 GB per file (circa 8 ore per
  una traccia mono a 48 kHz/24 bit, 4 ore per una stereo): raggiunto il
  limite la registrazione si ferma con un avviso e i file restano validi.
  La coda copre 4 s di blocco del disco; oltre, i campioni persi sono
  segnalati. Lo spazio libero è una stima del sistema operativo.

### Fase 8 – Backing Track ✅ (da provare con il sistema reale)
- Decodifica WAV/AIFF (dr_wav), FLAC (dr_flac), MP3 (dr_mp3), OGG Vorbis
  (stb_vorbis): file singoli via FetchContent, nessuna libreria di sistema.
- **Base stereo** e **multitraccia** (più file, fino a 8 canali): un thread
  per lettore decodifica, ricampiona (Hermite cubico; esatto a parità di
  frequenza) e mette in **una sola coda** i campioni di tutte le tracce con la
  loro posizione: sincronizzazione per costruzione. Coda di 1 s.
- PLAY/PAUSA/STOP/ritorno all'inizio, spostamento (clic sulla forma d'onda),
  punti di inizio e fine, LOOP senza buchi (il ritorno all'inizio è nella
  coda), durata, tempo trascorso e mancante, forma d'onda calcolata in un
  thread. Spostamento: il callback tace finché la coda vecchia è svuotata
  (protocollo a generazioni: richiesta → decoder fermo → coda svuotata dal
  callback → ripartenza), pochi ms di silenzio.
- **Canali virtuali** del mixer a indici fissi del motore (21-31): BASE L/R,
  TRACCIA 1-8, CLICK. Fader, pan, mute, solo, mandate ai 4 monitor, meter,
  salvati in `mixer.json` (`virtual`, `virtualSends`) e nei preset monitor.
  Gli ingressi fisici del mixer sono quindi al massimo 21 (lo L-8 ne ha 12).
- **Click** generato nel callback al campione esatto: BPM (30-300, TAP),
  metrica 1-12, accento, volume, offset. Segue la posizione della base (resta
  a tempo dopo spostamenti e loop) o gira da solo. Parte in MUTE nel Master.
  Impostazioni in `user.json` (sezione `click`).
- Registrazione (Fase 7) delle basi (ogni traccia) e del click.
- Test: lettura dei 5 formati (file di prova in `tests/data`), ricampionamento,
  posizione/pausa/spostamento/loop/fine al campione, tracce sincronizzate dopo
  spostamenti, durata con ricampionamento, cambio di frequenza del motore,
  click al campione giusto (anche con offset e base partita a metà), canali
  virtuali nel mixer e nei monitor, basi e click nel motore e nella
  registrazione, nessuna allocazione nel callback.
- **Limiti**: cambiare il loop mentre suona causa pochi ms di silenzio (si
  svuota la coda). Gli MP3 vengono scansionati all'apertura per conoscerne la
  durata (qualche decimo di secondo per file lunghi). Ricampionamento cubico:
  buono per l'ascolto, non di qualità mastering. I file caricati non vengono
  ricordati alla riapertura: arrivano con i profili (Fase 9).

### Fase 9 – Profili, scene, scalette ✅ (da provare con il sistema reale)
- **Song Profile** JSON versionati (`ZoomL8Advanced.SongProfile` v1) in
  `Profiles/Songs/<Nome>.json`: mixer completo (canali, Master, monitor,
  routing, EQ e notch, canali virtuali), FFT, anti-Larsen, registrazione,
  click, basi e multitraccia (file, inizio, fine, loop), scene, AUTOPLAY, LOCK.
  Percorsi delle basi relativi se dentro la cartella dei profili, assoluti
  altrimenti; file mancanti segnalati (il profilo si apre lo stesso e un
  salvataggio non li perde).
- CARICA, SALVA, NUOVO, SALVA CON NOME (mai sovrascrive), DUPLICA, RINOMINA,
  ELIMINA (spostato in `Backup/`), ESPORTA (profilo + basi in `Audio/`),
  IMPORTA (basi copiate in `Audio/<Nome>/`, nome reso unico), LOCK.
  Scrittura su file temporaneo + rinomina; copia di sicurezza a ogni
  salvataggio (ultime 20). Salvataggio automatico configurabile (15-600 s),
  modifiche riconosciute confrontando lo stato catturato con quello salvato.
- **Scene** nel profilo: NUOVA, AGGIORNA, RICHIAMA, RINOMINA, ELIMINA,
  SU/GIÙ, 8 pulsanti grandi, scena precedente/successiva.
- **Scalette** (`Setlists/<Nome>.json`, `ZoomL8Advanced.Setlist` v1) che
  puntano ai profili per nome; NUOVA, APRI, SALVA, RINOMINA, ELIMINA,
  AGGIUNGI/TOGLI/SU/GIÙ, NEXT/PREV SONG, ESPORTA PROGETTO (scaletta + profili
  + basi). Ultimo profilo e ultima scaletta riaperti all'avvio (`live`).
- **Motore**: due slot di lettori (base e multitraccia). Il brano successivo
  si precarica nello slot non attivo (nessun effetto sull'audio); al cambio
  lo slot diventa attivo con un solo scambio atomico e il vecchio si dissolve
  in 50/100/250/500 ms, poi va in pausa. Mixer e monitor arrivano come
  snapshot (TripleBuffer, già dalla Fase 3) con la durata della rampa
  (`rampSec`). La nuova base non parte da sola salvo AUTOPLAY.
- Test: JSON con percorsi relativi/assoluti e scene, formati e versioni
  sbagliate, valori corretti, file mancanti; archivio (copie, potatura a 20,
  salva con nome, duplica, rinomina, LOCK che blocca salvataggio/rinomina/
  eliminazione, eliminazione recuperabile, export/import con le basi);
  scalette (JSON, navigazione, archivio, export progetto); configurazione
  `live`; rampe a 50/100/250/500 ms di Master e monitor (valore esatto alla
  fine, passo massimo da rampa lineare); cambio di brano con dissolvenza
  campione per campione, slot nuovo fermo, vecchio in pausa, nessuna
  allocazione nel callback.
- **Limiti**: il precarico apre i file e riempie la coda della base (1 s);
  il profilo stesso si legge al momento del cambio (pochi ms). Il precarico
  parte 1,5 s dopo un cambio (lo slot di riserva deve aver finito la
  dissolvenza). Gli EQ seguono i nuovi valori con il loro inseguimento
  (decine di ms), non con la durata della transizione. Richiamare una scena
  ricostruisce le strisce del mixer (un attimo di ridisegno). I dialoghi
  (nomi, conferme, cartelle) sono finestre modali.

### Fase 10 – Interfaccia stile L-8 ✅ (da provare con il sistema reale)
- Controlli personalizzati derivati da FLTK già introdotti dalle fasi 3-8:
  fader `L8Fader` con scala in dB e cappuccio, manopole `PanKnob`, pulsanti
  illuminati `LitButton`, meter a LED con picco e clip, pannello scuro.
- **Schermata LIVE**: brano attuale e successivo (con stato del precarico),
  scena attiva, stato e tempo della base, click (BPM, metrica, battito),
  registrazione, uscite e mute dei 4 monitor, meter di Master e monitor.
  Pulsanti grandi PREV SONG, NEXT SONG, LOAD, PLAY/PAUSA, STOP, RESTART,
  PREV/NEXT SCENE e scorciatoie da tastiera (solo in LIVE).
- **Limiti**: i meter sono a LED (picco + RMS), non VU analogici ad ago.
  Layout pensato per 1600×900 e oltre; con finestre più piccole alcune etichette
  si accorciano.

### Aggiunte richieste dopo la Fase 10
- **Verifica degli aggiornamenti** (SETTINGS): commit e branch compilati
  (`cmake/GitInfo.cmake` → `zl8_gitinfo.h`, rigenerato a ogni compilazione)
  confrontati con GitHub tramite l'API `compare` (branch compilato, poi
  `main`) e con l'ultima release (`releases/latest`); richieste con `curl`
  lanciato senza shell (Windows: `CreateProcessW` senza finestra di console).
  Verifica all'avvio opzionale (`updates.checkAtStartup`), elenco delle
  novità, **git pull --ff-only** nella cartella dei sorgenti, apertura della
  pagina GitHub. Limiti: l'aggiornamento riguarda i sorgenti (dalla v0.13.0 il
  programma si ricompila da solo, vedi sotto); l'API senza autenticazione permette 60 richieste
  l'ora; senza `git` (sorgenti scaricati come ZIP) si confronta solo la release.
- **Mixer spento o scollegato durante l'uso**: avviso a comparsa (non
  bloccante) con lo stato dell'attesa, registrazione in corso chiusa con i file
  validi, riconnessione automatica **solo allo stesso dispositivo** con gli
  stessi canali (prima poteva ripiegare sulla scheda del PC e riallocare i
  buffer mentre GUI, lettori e analizzatore li usavano), audio che riparte dal
  silenzio con la rampa; secondo avviso quando torna. Un errore imprevisto
  nella GUI diventa un messaggio invece di chiudere il programma.
- **Lettura dello spettro col mouse** (SPECTRUM ed EQUALIZER): frequenza,
  nota musicale con scarto in cent, livello medio e di picco sotto il
  puntatore; segnaposto con clic, rimosso con clic destro.
- Test: confronto di versioni, risposte dell'API (avanti, identico, indietro,
  errori), esecuzione di programmi con argomenti con spazi e virgolette,
  programma inesistente, configurazione `updates`, nomi delle note.
- **Chiusura come un'app normale**: riduzione a icona e ridimensionamento del
  sistema operativo; la X chiede conferma, con registrazione in corso
  "Salva e chiudi" (file e `InfoSessione.json` completati), con profilo
  modificato senza autosalvataggio "Salva / Chiudi senza salvare"; Esc ignorato.
- **Backup continuo della registrazione**: ogni 2 s il thread di scrittura
  aggiorna le dimensioni RIFF/data dei WAV e svuota i buffer (`fflush`).
  All'avvio `findInterruptedSessions` cerca le sessioni con `stopped` vuoto,
  `recoverSession` ripara i WAV (`repairWav`: dimensione dai byte presenti,
  arrotondata al campione intero) e segna la sessione come recuperata.
  Limite: `fflush` protegge da crash del programma, non da un blackout.
- Test: WAV leggibile a registrazione in corso, riparazione di un file con
  dimensioni azzerate e mezzo campione in coda, ricerca e recupero di una
  sessione interrotta, file non WAV rifiutato.

- **Etichette dei canali e mappa del palco (STAGE)** (v0.11.0): ogni
  striscia ha `label` ("collegato a", es. "Voce Marco - SM58"), `source`
  (tipo dalla libreria `sourceTypes()`, 17 voci) e `stage` (x/y 0..1), salvati
  in `mixer.json`, nei profili e nelle scene (le scene conservano etichette e
  posizioni correnti: sono dati del palco, non del brano). Nel MIXER un
  riquadro sotto il nome mostra icona ed etichetta (clic = modifica). La
  schermata STAGE ha lista dei canali, libreria di icone vettoriali disegnate
  con FLTK (nessuna immagine esterna) e mappa: trascina per spostare, clic =
  mini mixer non modale (fader, meter, pan, solo, mute, etichetta), clic
  destro = togli. Ogni sorgente mostra il livello d'ingresso (-60..0 dBFS)
  e il volume del fader. Test: andata e ritorno JSON, tipo sconosciuto
  rifiutato, coordinate fuori 0..1, file vecchi senza i nuovi campi.

- **Controllo remoto via web (REMOTE)** (v0.12.0): cpp-httplib 0.70 (MIT,
  solo header) in thread propri; la GUI pubblica lo stato JSON 5 volte al
  secondo e applica nel suo timer i comandi messi in coda dal server (il
  callback audio non è coinvolto). API: `GET /` pagina (web/remote.html,
  incorporata dalla build come array di byte), `GET /api/info`,
  `GET /api/state`, `POST /api/cmd` (oggetto o elenco fino a 64 comandi).
  PIN nell'intestazione `X-ZL8-PIN`, blocco di 30 s dopo 5 errori. Indirizzi
  locali con GetAdaptersAddresses/getifaddrs, hotspot riconosciuto
  (192.168.137.1, 10.42.0.1), QR code con la libreria di Nayuki (MIT).
  Test: comandi validi e rifiutati, configurazione, server HTTP reale su
  127.0.0.1 (PIN, coda, richieste non valide, blocco, riavvio).

- **Aggiornamento automatico con compilazione** (v0.13.0): dopo il git pull
  `rebuildProgram` esegue `cmake --build ZL8_BINARY_DIR --target
  ZoomL8Advanced [--config ZL8_BUILD_CONFIG]` con lo stesso `cmake`
  (ZL8_CMAKE_COMMAND) a bassa priorità (BELOW_NORMAL / nice 10). Windows:
  l'exe in uso viene rinominato in .old prima del link (ripristinato se la
  build fallisce, cancellato all'avvio). Exe installato fuori dalla build:
  `cmake --install --prefix <prefisso dell'exe> --component ZoomL8Advanced`.
  Riavvio con `launchDetached` alla fine di main (audio e server già chiusi).
  `updates.autoInstall`: dopo la verifica d'avvio con commit nuovi. Test:
  progetto CMake di prova (stesso generatore) compilato, ricompilato, errore
  di compilazione con exe conservato, reinstallazione in un prefisso.

- **Grafica ridimensionabile** (v0.14.0): le schermate non si deformano più
  in proporzione (`resizable(nullptr)`); 0,12 s dopo l'ultimo cambio di misura
  `MainWindow::relayout` le ricostruisce con gli stessi costruttori alla
  misura nuova. Lo stato passa dai vecchi widget ai nuovi abbinati per ordine
  di costruzione (`captureState`/`restoreState`: valori, voci di menu e liste,
  etichette, colori, attivo/visibile, `adoptState` dei widget personalizzati),
  in due passaggi attorno a strisce e pannelli ricostruiti dal modello.
  Effetti da primo avvio protetti da `m_rebuilding` (server remoto, archivi,
  cartelle). Altezza delle schede fissa, testo delle schede adattato alla
  larghezza, SETTINGS/BACKING TRACK/SCENES/LIVE sistemate sotto 1100 px,
  posizione e misura in `config/finestra.json`. Verificate le 13 schermate a
  1024x640, 1366x740 e 1900x1000 (openbox in Xvfb).

- **Ritorno su CH7/CH8** (v0.15.0): `MixerModel::applyReturnRouting` e il
  pulsante RITORNO CH7 / CH8 (viste MONITOR 1-4 di MIXER). MONITOR 1 -> USB 1-2 (CH7), MONITOR 2
  -> USB 3-4 (CH8; solo CH7 se il dispositivo offre 2 uscite). Mandate di
  MASTER/CH7/CH8 azzerate, CH1-CH6 a -6 dB se il bus era vuoto, Master del
  software e monitor 3-4 tolti dalle uscite 1-4. I MIX A/B/C restano da
  regolare sui fader dello L-8.

- **Versioni 0.16-0.24** (16-20/12): MONITOR dentro MIXER, anti-Larsen più
  robusto, EFFECTS per il violino elettrico, SPARTITO con direttore,
  ACCORDATORE, SCHEDA SD, cartella dati globale e domanda di salvataggio alla
  chiusura. Dettagli in [CHANGELOG.md](../CHANGELOG.md) e nel manuale delle procedure.

- **Secondo monitor e grafica GPU** (v1.1.0, 1.1.1): schermata SCHERMO 2 e
  `src/SecondScreen.cpp`. Finestra fissa con stato, meter, spettro e
  spettrogramma del Master (`kMasterAnalyzerSource`, attiva solo quando serve),
  disegnati con OpenGL 1.1; senza OpenGL si usa il disegno normale. L'audio
  resta sulla CPU per non aggiungere latenza. Regola emersa con la 1.1.1: ogni
  nuova dipendenza di sistema deve essere facoltativa, perché l'aggiornamento
  automatico ricompila senza installare pacchetti.

### Fase 11 – Test e ottimizzazione (in parte, v1.0.0)
Fatto:
- Build Release su Linux (GCC 13, Ninja) senza avvisi; 6/6 test CTest,
  1513 controlli funzionali (v1.1.1), 3788 alla v1.3.3.
- Test funzionali ripetuti con AddressSanitizer e UndefinedBehaviorSanitizer
  (errori di memoria e comportamento indefinito).
- Build con Visual Studio 2022 confermata dall'utente nelle prime versioni
  (poi interrotta dalla 0.22.0 alla 1.1.1, vedi sotto); L-8 reale su Windows
  (ASIO, 12 ingressi), controllo da telefono ed EFFECTS provati dall'utente.
- Documentazione finale: README, manuale delle procedure, CHANGELOG.

Da fare con il sistema reale (non si può fare senza lo L-8 e i musicisti):
- misura della latenza andata/ritorno (SETTINGS > MISURA DI LATENZA) con il
  buffer usato dal vivo, ASIO su Windows e ALSA/PipeWire su Linux;
- sessione lunga (2-3 ore) con registrazione e basi, controllando cali audio
  (xrun) e memoria;
- anti-Larsen (la versione 0.17.0, dopo la prova non riuscita del 16/12),
  ritorno CH8, spartito, accordatore, scheda SD e secondo monitor con
  strumenti, mixer e schermi veri.
- riascolto e sovraincisione (v1.5.0): compilazione, test nuovi
  (`testTakePlayer`, `testOverdub`, `testPendingSessions`), schermata a 1024x600,
  allineamento reale con lo L-8 (ritardo dichiarato dal driver ASIO confrontato
  con la misura in SETTINGS);
- metronomo di RECORDING ed eliminazione di una sola traccia (v1.6.0): compilazione,
  test nuovo (`testMetronome`), conteggio e allineamento con lo L-8 reale;
- REC e battiti dal telefono (v1.7.0): compilazione, pallini a tempo con il suono
  (ogni risposta di `GET /api/state` porta l'ora del PC in `X-ZL8-Time`).

Corretti:
- compilazione con Visual Studio, non riuscita dalla 0.22.0 alla 1.1.1 per un
  tipo sbagliato in `SdCard.cpp`: corretta con l'installer
  ([PR 28](https://github.com/ABregoli/ZoomL8Advanced/pull/28)), che
  compila ed esegue i test con Visual Studio su GitHub Actions (dal 01/01/2027
  solo con avvio manuale);
- `BackingPlayer` (v1.3.2): uno spostamento (`seek`/`stop`) subito dopo `load`
  poteva precedere l'avvio del thread di decodifica e la base restava ferma. Il
  thread ora parte sempre dalla generazione 0; test `testBackingSeekRightAfterLoad`;
- tempo di registrazione in LIVE (v1.3.2), prima fermo senza la scheda
  RECORDING aperta;
- controllo dell'intero progetto (v1.3.3, elenco nel CHANGELOG), anche con
  ThreadSanitizer, cppcheck e clang-tidy. Regola emersa: dal timer mai rifare un
  menu o chiamare `value()` su un pulsante (con un menu aperto `Fl::grab()` non è
  nullo).

## 4. Dipendenze (per fase)

| Libreria | Fase | Uso | Come viene integrata |
|---|---|---|---|
| FLTK 1.4.5 | 1 | GUI | FetchContent (compilata col progetto) |
| nlohmann/json 3.12 | 1 | JSON | FetchContent (header-only) |
| RtAudio 6 | 2 | Audio I/O | FetchContent |
| KissFFT 131.2.0 | 4 | FFT | FetchContent (solo i sorgenti C) |
| dr_libs (dr_wav, dr_flac, dr_mp3) | 7-8 | Registrazione WAV, lettura basi | FetchContent (file singoli, commit fissato) |
| stb_vorbis | 8 | Basi OGG Vorbis | FetchContent (file singolo, commit fissato) |
| cpp-httplib 0.70.0 | v0.12.0 | Server web di REMOTE | FetchContent (solo header) |
| QR-Code-generator 1.8.0 (Nayuki) | v0.12.0 | QR code dell'indirizzo | FetchContent (solo i sorgenti C++) |
| pugixml 1.15 | v0.20.0 | Spartiti MusicXML | FetchContent (solo i sorgenti) |
| miniz 3.0.2 | v0.20.0 | Spartiti compressi `.mxl` | FetchContent (archivio della release) |
| OpenGL | v1.1.0 | Grafica GPU del secondo monitor | Sistema, facoltativa (`ZL8_GPU`) |

## Fonti
- [Manuale operativo Zoom L-8 (PDF)](https://www.adorama.com/col/productManuals/ZOZL8D.pdf)
- [Recensione Sound On Sound – Zoom LiveTrak L-8](https://www.soundonsound.com/reviews/zoom-livetrak-l-8)
