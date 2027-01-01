# Registro delle modifiche

Tutte le versioni di ZOOM L-8 ADVANCED, dalla più recente.

## 1.7.0 – 01/01/2027
**Controllo da telefono**: nuova scheda **REC**. Da compilare e da provare.
- **Registrare dal telefono**: avvio e arresto, tempo e stato. Vale ciò che è scelto sul PC in
  RECORDING: con OVERDUB acceso parte la sovraincisione, con il metronomo acceso c'è il
  conteggio. Se non parte la pagina mostra il motivo.
- **Pallini dei battiti**: uno per movimento, a tempo con il metronomo anche con il ritardo
  del Wi-Fi: la pagina si allinea all'orologio del PC e calcola da sola i battiti.
- **METRONOMO** si accende e si spegne anche dal telefono.

## 1.6.0 – 01/01/2027
Sovraincisione in **RECORDING**. Da compilare e da provare con lo L-8.
- **Metronomo** accanto a OVERDUB: BPM (anche con TAP), metrica, conteggio di 0, 1 o 2
  battute prima di REC, volume, accento e posizione del primo battito. Batte con PLAY e con
  REC sulle uscite del riascolto e non entra nelle tracce registrate. Separato dal click di
  BACKING TRACK. Il tempo resta nella registrazione (`metronome` in `InfoSessione.json`).
- **Registrazione nuova a tempo**: con il metronomo acceso REC conta e poi comincia sul primo
  battito, così le sovraincisioni restano sulla stessa griglia.
- **Eliminare una sola sovraincisione**: **X** nella corsia della traccia. **TOGLI ULTIMA** resta.
- **Campi numerici**: nei BPM il valore tornava a 30 dalla prima cifra. Ora si applica a
  numero completo: con Invio, uscendo dal campo o premendo un pulsante come REC o
  METRONOMO. Corretti anche BPM, volume e offset del click, volume e ritardo del
  riascolto, inizio e fine delle basi, secondi del salvataggio automatico.

## 1.5.0 – 01/01/2027
Riascolto e sovraincisione in **RECORDING**. Da compilare e da provare con lo L-8.
- **Riascolto prima di salvare**: dopo lo STOP la registrazione si apre nella linea del
  tempo e si può ascoltare; **SALVA** la sposta nella cartella di destinazione con il nome
  scritto, **SCARTA** la elimina. Fino ad allora sta in `Recordings/Da salvare/`, già
  completa su disco: se il programma si chiude si riapre da sola all'avvio. Un nuovo REC
  salva da solo la registrazione in esame.
- **Linea del tempo**: una corsia per traccia con forma d'onda, ascolto ON/OFF e volume,
  righello, testina da trascinare e zoom. Si ascolta e si registra da qualsiasi punto.
- **OVERDUB** come sullo L-8: REC riproduce la registrazione e ci registra sopra gli
  ingressi scelti. Ogni sovraincisione è una traccia nuova (le altre non cambiano), parte
  sullo stesso campione del riascolto e il ritardo di andata e ritorno viene tolto.
  **TOGLI ULTIMA** elimina l'ultima.
- **APRI...** riapre una registrazione già salvata.
- `InfoSessione.json`: per ogni traccia anche `offsetFrames`, `frames`, `take`, `listen` e
  `gainDb`. I file precedenti restano leggibili. Nuova sezione `review` in `user.json`.

## 1.4.0 – 01/01/2027
- **Schermate raggruppate**: al posto di 17 schede in fila ci sono 7 gruppi nella
  barra in alto (*Mixer, Suono, Basi e registrazione, Musica, Brani, Live,
  Sistema*) e sotto le sole schermate del gruppo scelto. Ogni gruppo si riapre
  sull'ultima schermata usata; **Ctrl+1 ... Ctrl+7** passano da un gruppo all'altro.
  Nomi delle schermate, impostazione `startScreen` e tasti di LIVE non cambiano.
- **Aspetto in stile Windows 11**: tema scuro più neutro, controlli piatti con angoli
  arrotondati, riquadri chiari sullo sfondo, menu più distanziati; su Windows
  carattere Segoe UI e barra del titolo scura. Resta l'arancio dello L-8.

## 1.3.3 – 24/12/2026
Controllo dell'intero progetto.
- **SCHERMO 2**: il pulsante *Mostra il secondo monitor* poteva ignorare il clic
  e il menu *Schermo* veniva rifatto di continuo, anche mentre era aperto. Con un
  menu a tendina aperto il programma non ricostruisce più elenchi e strisce.
- **Basi**: un file a frequenza molto alta (es. 384 kHz) su un motore a 44,1 kHz
  poteva chiudere il programma; una traccia OGG più corta delle altre, spostandosi
  oltre la sua fine, suonava nel punto sbagliato invece di tacere.
- **Registrazione**: un errore di scrittura proprio durante lo STOP ora viene
  segnalato; il recupero di un WAV rovinato non può più bloccare l'avvio.
- **Scalette**: *NUOVA* con un nome già usato non svuota più la scaletta esistente;
  all'avvio si riapre anche una scaletta appena creata, salvata o rinominata.
- **SPARTITO**: volte come "1, 2" seguite da una terza e ritornelli dopo l'ultima
  volta nell'ordine giusto; a tempo fisso AVVIA dopo la fine riparte dall'inizio;
  cambiando modo il direttore resta dov'è.
- **Nomi di file**: su Windows (10 1903 o successivo) basi e spartiti con lettere
  di altri alfabeti o emoji; esportando un profilo `Base.wav` e `base.wav` non si
  sovrascrivono; nomi riservati (`COM5`, `CON.prova`) e lettere accentate al limite
  della lunghezza.
- **Profili e impostazioni** con numeri fuori scala: errore segnalato, il programma
  non si chiude più. Uno stato del mixer illeggibile non rovina tutto il profilo.
- **Telefono**: un fader interrotto da una chiamata o da un gesto di sistema torna
  subito ad aggiornarsi.
- **SETTINGS**: se l'uscita audio scelta non si trova, lo stato del motore lo dice.
- **Etichetta del canale**: nessun rischio se il mixer si ricollega o cambia brano
  mentre la finestra è aperta.

## 1.3.2 – 24/12/2026
- **Base ferma a 00:00 con PLAY acceso**: succedeva aprendo un profilo non
  precaricato (il primo brano, CARICA, AUTOPLAY). Ora parte subito, senza dover
  premere STOP.
- **Tempo di registrazione in LIVE**: avanza anche se la scheda RECORDING non è
  aperta.

## 1.3.1 – 22/12/2026
Controllo di sicurezza del programma.
- **Controllo da telefono**: le richieste che partono da altri siti aperti nel
  browser sono rifiutate; PIN casuale proposto al primo uso; limite ai codici
  errati anche se arrivano da più dispositivi; più posto per le connessioni; la
  pagina non si può inserire in altri siti.
- **File rovinati o costruiti apposta** (spartiti, profili, scalette, preset,
  sessioni, schede SD con nomi in altri alfabeti): non chiudono più il programma
  e non ne esauriscono la memoria.
- **Aggiornamenti e compilazione**: solo connessioni HTTPS; su Windows `git` e
  `curl` si cercano solo nel PATH e nella cartella di sistema; ogni libreria
  scaricata deve essere al commit verificato, altrimenti la build si ferma.
- Linux: le impostazioni (con il PIN) sono leggibili solo dal proprietario.
- **SPARTITO, tolleranza sulle note**: nuovo valore *Tolleranza* (semitoni,
  0-3, predefinito 1). Una nota calante, crescente o sbagliata non ferma più
  il direttore: le note che non somigliano a nessuna di quelle scritte lì
  attorno non spostano la posizione, che va avanti al tempo stimato; se il
  cursore resta indietro, le note giuste che seguono lo riportano avanti
  (fino a 4 quarti). Il tempo stimato cambia a piccoli passi, così una nota
  sbagliata non lo fa crollare. Prova: strumento quasi mezzo semitono
  crescente e una nota sbagliata ogni 4, errore medio 0,3 quarti (prima il
  direttore si bloccava).
- **SPARTITO, tempo fisso**: la modalità *Libero* diventa *Tempo fisso (non
  ascolta)*: l'ascolto è spento e il direttore va ai *BPM fissi* impostati
  (movimenti al minuto; 0 = tempo scritto).
- Tolleranza e BPM fissi si salvano nel profilo del brano.

## 1.3.0 – 21/12/2026
- **Altri mixer Zoom LiveTrak**: oltre allo L-8 il programma conosce i canali
  USB di L6, L6max, L-12, L12next, L-20 e L-20R (nomi, MASTER in MUTE,
  avviso di anello audio, pulsante RITORNO sui canali giusti). Il modello si
  riconosce dal nome del dispositivo oppure si sceglie in **SETTINGS > Mixer**,
  dove ci sono anche L-12 e L-20 con il MASTER spostato su USB 1/2 dal driver.
- Fino a 37 ingressi fisici (prima 21: lo L-20 ne ha 22).
- **Impostazioni separate per modello**: cambiando mixer i canali con lo stesso
  nome portano fader, effetti ed etichette; ricollegando il primo si ritrova
  tutto. Vale anche per profili e scene salvati con un altro mixer.
- Interfacce e registratori Zoom e alcuni mixer di altre marche riconosciuti
  per nome (canali In 1, In 2...). Elenco in SETTINGS > **Modelli...**, in
  `zl8_diag --models` e in [docs/MODELLI_SUPPORTATI.md](docs/MODELLI_SUPPORTATI.md).
- La DEMO simula il mixer scelto.
- SCHEDA SD: tracce fino a 20, coppie `TRACK09_10`, cartelle `RECORDER` e
  `FOLDER01-10`.
- Provato solo in DEMO e con i test: di questi mixer solo lo L-8 è stato usato
  dal vero (con le versioni precedenti).

## 1.2.0 – 21/12/2026
- **Installer per Windows** (`ZoomL8Advanced-<versione>-windows-x64-setup.exe`):
  in italiano, per il solo utente o per tutti, con voci nel menu Start e
  disinstallazione. Non servono Visual Studio, CMake né il Visual C++
  Redistributable. Se manca il driver ZOOM L-8 propone di aprire la pagina per
  scaricarlo. Impostazioni, profili e registrazioni restano in
  `%APPDATA%\ZoomL8Advanced` anche dopo un aggiornamento o la disinstallazione.
- `packaging/windows/crea-pacchetto.ps1` crea l'installer; GitHub Actions
  compila con Visual Studio 2022, esegue i test, prova l'installer e, con un tag
  `v*`, lo pubblica nelle Releases.
- Programma installato: niente finestra di console; in SETTINGS >
  AGGIORNAMENTI il pulsante **Scarica** apre la pagina con gli installer al
  posto della ricompilazione.
- Windows: icona e versione nell'eseguibile e nelle finestre.
- Windows: corretti due errori di compilazione con Visual Studio in
  `SdCard.cpp` (dalla 0.22.0) e `SecondScreen.cpp` (dalla 1.1.0), che
  bloccavano anche l'aggiornamento automatico.
- Windows: durante la registrazione i WAV si possono copiare o ascoltare da un
  altro programma (prima il file era bloccato fino allo STOP).

## 1.1.1 – 21/12/2026
- Linux: la compilazione (e quindi l'aggiornamento automatico) falliva se
  mancavano le intestazioni OpenGL (`libgl-dev`): FLTK si fermava con
  `OPENGL_INCLUDE_DIR-NOTFOUND`. Ora OpenGL si cerca prima: se manca il
  programma si compila lo stesso, con un avviso, e il secondo monitor usa la
  grafica CPU. Per la grafica GPU: `sudo apt install libgl-dev libglu1-mesa-dev`
  e ricompila.

## 1.1.0 – 21/12/2026
- **Secondo monitor** (nuova schermata **SCHERMO 2**): finestra fissa sul
  secondo schermo, parallela alla finestra principale, che mostra sempre lo
  stato del concerto (orologio, brano, scena, base, click, registrazione), i
  meter di MASTER, MONITOR 1-4 e ingressi, lo spettro e lo spettrogramma del
  Master del software. Si sceglie lo schermo (o automatico), il tutto schermo
  e i pannelli; si riapre da sola all'avvio. Doppio clic = schermo intero
  sì/no. Con un solo schermo si apre in una finestra.
- **Elaborazione GPU**: spettro e spettrogramma del secondo monitor disegnati
  dalla scheda video con OpenGL 1.1 (texture ad anello: si carica solo la riga
  nuova, scala e filtro sulla GPU). Se OpenGL manca o è spento si usa il
  disegno normale. La schermata indica la scheda video in uso e avvisa se il
  driver OpenGL è solo software. L'audio resta sul processore (la GPU
  aggiungerebbe latenza).
- Nuova sorgente dell'analizzatore: il Master del software (attiva solo quando
  il secondo monitor la mostra).
- CMake: opzione `ZL8_GPU` (predefinita ON), FLTK scaricata con OpenGL; una
  FLTK esterna senza `fltk::gl` compila lo stesso, senza GPU. Su Linux servono
  `libgl-dev` e `libglu1-mesa-dev`.
- Configurazione: sezione `secondScreen` in `user.json`.

## 1.0.0 – 20/12/2026

Prima versione completa. Nessuna funzione nuova rispetto alla 0.24.0:
- numero di versione 1.0.0;
- README con lo stato finale, l'elenco completo delle schermate e i limiti noti;
- questo registro delle modifiche;
- piano di lavoro aggiornato con lo stato di tutte le fasi, compresa la Fase 11;
- controllo dei test con AddressSanitizer e UndefinedBehaviorSanitizer su Linux.

## 0.24.0 – 20/12/2026
- Alla chiusura, se il mixer o la configurazione sono cambiati, il programma
  chiede **Salva / Non salvare / Annulla**. Con *Non salvare* al prossimo avvio
  si riaprono le ultime impostazioni salvate.
- Dopo una chiusura forzata, all'avvio si sceglie tra **Recupera le modifiche**
  e **Ultime salvate**.

## 0.23.0 – 20/12/2026
- Impostazioni, profili, scalette e registrazioni nella cartella dati globale
  dell'utente (`%APPDATA%\ZoomL8Advanced`, `~/.local/share/ZoomL8Advanced`):
  aggiornamenti e ricompilazioni non le azzerano più. Migrazione automatica dai
  dati accanto all'eseguibile; modalità portabile con il file `portable`.
- Autosalvataggio dello stato del mixer ogni 3 secondi.

## 0.22.0 – 20/12/2026
- Schermata **SCHEDA SD**: elenco dei progetti registrati dallo L-8, copia sul
  PC con ripresa, caricamento del MASTER come base o delle tracce come
  multitraccia.

## 0.21.1 – 20/12/2026
- Corretto il clic perso sui pulsanti REC e PLAY (il timer della GUI lo annullava).

## 0.21.0 – 20/12/2026
- Schermata **ACCORDATORE**: cromatico e per strumenti a corde e traspositori,
  La di riferimento da 415 a 466 Hz.

## 0.20.0 – 20/12/2026
- Schermata **SPARTITO**: lo spartito MusicXML segue i musicisti, si ferma e
  rallenta con loro; direttore a schermo intero e pagina web per tablet e telefoni.

## 0.19.0 – 20/12/2026
- Preset di effetti personalizzati con nome e descrizione ("Miei preset").

## 0.18.0 – 20/12/2026
- Schermata **EFFECTS**: catena d'insert per ogni ingresso (compressore, corpo
  acustico per violino elettrico, drive, tono, chorus, delay, riverbero) con
  8 preset per violino.

## 0.17.0 – 16/12/2026
- Anti-Larsen: rilevamento anche sugli ingressi, avviso quando il fischio passa
  solo dal mixer, nessuna confusione con le note tenute, bassi sotto 250 Hz.

## 0.16.0 – 16/12/2026
- MONITOR 1-4, matrice ed EQ di uscita riuniti nella schermata **MIXER**.

## 0.15.0 – 16/12/2026
- Pulsante **RITORNO CH7 / CH8**: le spie elaborate dal PC tornano sui canali 7 e 8 dello L-8.
- Manuale delle procedure d'uso (`docs/MANUALE_PROCEDURE.md`) con immagini.

## 0.14.0 – 16/12/2026
- Grafica ridimensionabile: le schermate si ricostruiscono alla nuova misura
  conservando lo stato; posizione e misura della finestra ricordate.

## 0.13.0 – 15/12/2026
- Aggiornamento automatico: scarica, ricompila e riavvia dal pulsante **Aggiorna**.
- Linux: schermate costruite alla misura reale dello schermo, font Liberation.

## 0.12.0 – 15/12/2026
- Schermata **REMOTE**: controllo del mixer e delle spie dal telefono, con PIN e codice QR.

## 0.11.0 – 15/12/2026
- Etichette dei canali e schermata **STAGE** con la mappa del palco e il mini mixer.
- Installazione su Linux (`packaging/linux/install.sh`).
- Pannelli di SETTINGS e RECORDING disegnati con FLUID.
- Il processo non resta più in background dopo la chiusura.

## 0.10.x – 15/12/2026
- Verifica degli aggiornamenti da GitHub, lettura dello spettro col mouse.
- Chiusura con conferma, backup continuo delle registrazioni e recupero delle
  sessioni interrotte; finestra con barra del titolo e ridimensionabile.

## 0.1 – 0.10 – 14-15/12/2026 (Fasi 1-10 del piano)
1. Struttura del progetto, CMake, FLTK, configurazione JSON, finestra principale.
2. Motore audio (RtAudio), riconoscimento dello L-8, SETTINGS, `zl8_diag`.
3. Mixer: fader, pan, mute, solo, Master; schermata MIXER.
4. Analizzatori FFT e schermata SPECTRUM.
5. Bus monitor, matrice di routing, EQ a 20 bande per uscita.
6. Anti-Larsen assistito e automatico.
7. Registrazione multitraccia WAV.
8. Basi stereo e multitraccia, click.
9. Profili per brano, scene, scalette.
10. Schermata LIVE per il concerto.
