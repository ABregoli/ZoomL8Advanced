# Manuale delle procedure – ZOOM L-8 Advanced

Procedure passo per passo per le situazioni più comuni dal vivo. Ogni
procedura dice cosa fare **nel programma** e cosa fare **sul mixer L-8**.
Per la descrizione completa delle schermate vedi il [README](../README.md);
per i limiti hardware dello L-8 vedi [PIANO_DI_LAVORO.md](PIANO_DI_LAVORO.md).

> Il ritorno su CH7 (procedura 3) è stato usato con lo L-8 reale per sentire gli
> effetti; il ritorno su CH8 e le tre spie insieme (procedura 4) non ancora:
> alla prima prova controlla i livelli con volumi bassi.

## Indice

1. [Collegare lo L-8 al programma](#1-collegare-lo-l-8-al-programma)
2. [Sentire sullo L-8 il Master del programma](#2-sentire-sullo-l-8-il-master-del-programma)
3. [Una spia elaborata dal PC (RITORNO CH7)](#3-una-spia-elaborata-dal-pc-ritorno-ch7)
4. [Tre spie: due elaborate dal PC e una dai fader](#4-tre-spie-due-elaborate-dal-pc-e-una-dai-fader)
5. [Togliere un fischio (anti-Larsen)](#5-togliere-un-fischio-anti-larsen)
6. [Registrare il concerto](#6-registrare-il-concerto)
7. [Preparare una serata: profili, scene e scaletta](#7-preparare-una-serata-profili-scene-e-scaletta)
8. [Far regolare la spia ai musicisti dal telefono](#8-far-regolare-la-spia-ai-musicisti-dal-telefono)
9. [Recuperare una registrazione dopo un blocco](#9-recuperare-una-registrazione-dopo-un-blocco)
10. [Aggiornare il programma](#10-aggiornare-il-programma)
11. [Dare al violino elettrico il suono di uno acustico (EFFECTS)](#11-dare-al-violino-elettrico-il-suono-di-uno-acustico-effects)
12. [Far seguire lo spartito e dare il direttore ai musicisti (SPARTITO)](#12-far-seguire-lo-spartito-e-dare-il-direttore-ai-musicisti-spartito)
13. [Accordare uno strumento (ACCORDATORE)](#13-accordare-uno-strumento-accordatore)
14. [Leggere la scheda SD dello L-8 (SCHEDA SD)](#14-leggere-la-scheda-sd-dello-l-8-scheda-sd)
15. [Usare un secondo monitor (SCHERMO 2)](#15-usare-un-secondo-monitor-schermo-2)
16. [Dare un nome ai canali e disegnare il palco (STAGE)](#16-dare-un-nome-ai-canali-e-disegnare-il-palco-stage)
17. [Suonare con le basi e il click (BACKING TRACK)](#17-suonare-con-le-basi-e-il-click-backing-track)
18. [Leggere lo spettro di un canale (SPECTRUM)](#18-leggere-lo-spettro-di-un-canale-spectrum)
19. [Chiudere il programma e salvare le impostazioni](#19-chiudere-il-programma-e-salvare-le-impostazioni)
20. [Riascoltare e suonare sopra una registrazione (OVERDUB)](#20-riascoltare-e-suonare-sopra-una-registrazione-overdub)

## Dove sono le schermate

La barra in alto sceglie il gruppo, la riga sotto la schermata. Ogni gruppo si
riapre sull'ultima schermata usata.

| Gruppo | Tasti | Schermate |
|---|---|---|
| **Mixer** | Ctrl+1 | MIXER, STAGE |
| **Suono** | Ctrl+2 | SPECTRUM, EQUALIZER, EFFECTS |
| **Basi e registrazione** | Ctrl+3 | BACKING TRACK, RECORDING, SCHEDA SD |
| **Musica** | Ctrl+4 | SPARTITO, ACCORDATORE |
| **Brani** | Ctrl+5 | SONG PROFILES, SCENES, SETLIST |
| **Live** | Ctrl+6 | LIVE |
| **Sistema** | Ctrl+7 | REMOTE, SCHERMO 2, SETTINGS |

Le immagini di questo manuale mostrano ancora l'aspetto precedente alla 1.4.0.

## Come viaggia l'audio

```
  Microfoni/strumenti ─► L-8 CH1-CH6 ──USB (12 canali)──► PC: mix, EQ, anti-Larsen
                                                            │
   L-8 CH7 ◄── USB 1-2 ◄────────────────────────────────────┤
   L-8 CH8 ◄── USB 3-4 ◄────────────────────────────────────┘
       │
       └─► fader dello L-8 (MASTER, MIX A, MIX B, MIX C) ─► uscite fisiche
```

Tre regole da ricordare:

- Il PC riceve i canali **prima** di EQ, low-cut e fader dello L-8: quello che
  regoli sullo L-8 non cambia ciò che arriva al programma.
- Il PC può rimandare audio allo L-8 **solo** sui canali 7 (USB 1-2) e
  8 (USB 3-4). Le uscite fisiche (MASTER, MONITOR OUT A/B/C, cuffie) le
  decide sempre lo L-8 con i suoi fader.
- Quindi i mix diversi elaborati dal PC sono **al massimo due**. Per averne
  di più serve una scheda audio esterna.

---

## 1. Collegare lo L-8 al programma

**Sullo L-8**
1. Collega il cavo USB e accendi il mixer.
2. Modalità Audio I/F: **PC/Mac** su Windows, **iOS** (class compliant) su Linux.

**Sul PC**
1. Windows: installa il driver **ZOOM L-8 Driver** dal sito Zoom (senza
   driver lo L-8 non compare tra i dispositivi ASIO; con WASAPI si vedono solo
   MASTER L/R). Linux: aggiungi l'utente al gruppo `audio` e rientra.
2. Avvia il programma e apri **SETTINGS**.
3. Togli la spunta **DEMO**, scegli l'API (**ASIO** su Windows; su Linux
   **JACK/PipeWire** o ALSA) oppure lascia `auto`, che cerca lo L-8.
4. Buffer piccolo (64-128 campioni) per avere poca latenza; alzalo solo se
   senti scatti.
5. Premi **Avvia**, poi **Salva**.
6. Controllo: in **MIXER** i meter di CH1-CH6 si muovono quando suoni.

![SETTINGS: dispositivo audio, tono di prova, misura di latenza e stato del motore](img/settings-audio.png)

Se qualcosa non torna, `zl8_diag --list` mostra se il dispositivo è
riconosciuto (riga marcata `<-- Zoom L-8`).

## 2. Sentire sullo L-8 il Master del programma

Serve per ascoltare in sala o in cuffia il mix fatto nel programma.

1. Programma: in **MIXER**, con il tasto **MASTER** acceso, nel pannello a
   destra scegli come uscite **USB 1-2** (canale 7 dello L-8).
2. L-8: **INPUT SEL** del canale 7 su **USB**.
3. L-8: alza il fader di **CH7** nel MASTER e abbassa CH1-CH6 (altrimenti
   li senti due volte: una diretta e una dal PC).
4. Lascia in **MUTE** i canali MASTER L/R in ingresso nel programma: se li
   riattivi il Master rientra in sé stesso e si crea un anello audio.

![MIXER in vista MASTER: a destra il Master del programma esce su USB1 > CH7 L e USB2 > CH7 R](img/mixer.png)

Non si può usare insieme alla procedura 3: il pulsante RITORNO CH7 / CH8
toglie il Master del programma da USB 1-4.

## 3. Una spia elaborata dal PC (RITORNO CH7)

Esempio: il cantante vuole in spia solo voce e chitarra, filtrate
dall'EQ e dall'anti-Larsen del programma, sull'uscita **MONITOR OUT A**.

![Schema: il PC rimanda due mix filtrati su CH7 e CH8, lo L-8 li porta su MIX A e MIX B](img/schema-ritorno.svg)

**Nel programma**
1. Apri **MIXER**, premi il tasto **MONITOR 1** in alto e poi
   **RITORNO CH7 / CH8** nel pannello a destra.
   Il programma:
   - manda MONITOR 1 (rinominato *RITORNO CH7*) su USB 1-2, cioè sul canale 7;
   - manda MONITOR 2 (*RITORNO CH8*) su USB 3-4, cioè sul canale 8;
   - toglie da questi due mix MASTER, CH7 e CH8, che creerebbero un anello;
   - se il mix era vuoto porta CH1-CH6 a -6 dB come punto di partenza;
   - toglie il Master del programma e i monitor 3-4 dalle uscite USB 1-4.
   ![Conferma del pulsante RITORNO CH7 / CH8](img/ritorno-conferma.png)

2. Con il tasto **RITORNO CH7** (il vecchio MONITOR 1) acceso regola le mandate: alza voce e chitarra,
   abbassa il resto.
   ![MIXER in vista RITORNO CH7 dopo il pulsante: CH1-CH6 a -6 dB, uscita USB1 > CH7 L / USB2 > CH7 R](img/monitor-ritorno.png)

3. In **EQUALIZER** scegli RITORNO CH7 e imposta EQ e anti-Larsen
   (procedura 5).

**Sullo L-8**
1. **INPUT SEL** del canale 7 su **USB**.
2. Passa in modalità **MIX A** con i tasti di selezione del mix.
3. In MIX A alza **CH7** e abbassa CH1-CH6 e CH8: su A arriva solo il mix
   elaborato dal PC.
4. Torna in **MASTER** e tieni **giù CH7 e CH8**: il MASTER resta il mix di
   sala fatto con i fader di CH1-CH6, senza segnali doppi.
5. Collega la spia a **MONITOR OUT A** (commutata su MIX A).

**Limiti**
- I canali 7 e 8 non sono più utilizzabili come ingressi fisici.
- Qualche millisecondo di latenza in più sulla spia (poca con ASIO o
  JACK/PipeWire e buffer piccolo).
- Lo stesso mix può andare su più uscite: alza CH7 anche in MIX B o C.

## 4. Tre spie: due elaborate dal PC e una dai fader

| Spia | Uscita L-8 | Da dove arriva | Filtrata dal PC |
|---|---|---|---|
| 1 | MONITOR OUT A | CH7 = RITORNO CH7 (MONITOR 1) | sì |
| 2 | MONITOR OUT B | CH8 = RITORNO CH8 (MONITOR 2) | sì |
| 3 | MONITOR OUT C | fader di CH1-CH6 in MIX C | no |
| Sala | MASTER OUT | fader di CH1-CH6 in MASTER | no |

1. Esegui la procedura 3 per la spia 1 (MONITOR 1, CH7, MIX A).
2. Ripeti per la spia 2: nel programma regola **RITORNO CH8** (il vecchio MONITOR 2) e il suo EQ;
   sullo L-8 INPUT SEL del canale 8 su **USB**, in **MIX B** alza solo
   **CH8**.
3. Spia 3: sullo L-8 in **MIX C** alza i canali CH1-CH6 che servono e tieni
   **giù CH7 e CH8**.
4. In **MASTER** tieni giù CH7 e CH8.

![Schema delle tre spie: A e B filtrate dal PC, C dai fader dello L-8](img/schema-ritorno.svg)

Per avere tre o quattro spie tutte filtrate serve una scheda audio esterna.

## 5. Togliere un fischio (anti-Larsen)

1. Apri **EQUALIZER** e scegli il monitor della spia che fischia.
2. Riquadro **ANTI-LARSEN** in alto a destra:
   - **Assistito** (consigliato): le frequenze sospette compaiono in rosso;
     premi il pulsante sotto il grafico per applicare il notch.
   - **Automatico**: i notch si creano da soli entro *Notch auto* e *Att. max*.
   ![ANTI-LARSEN in modalità Assistito: frequenza sospetta a 220 Hz e pulsante per il notch](img/antilarsen.png)

3. Per un taglio a mano: trascina un punto sul grafico (frequenza e
   guadagno), rotella per la Q, doppio clic per accendere o spegnere la banda.
4. Prima del concerto: alza piano la spia con i microfoni aperti finché
   compare il primo fischio, applica il notch, ripeti 2-3 volte.

![EQUALIZER di RITORNO CH8: spettro dell'uscita e tabella delle 20 bande](img/equalizer.png)

L'anti-Larsen aiuta ma non garantisce l'assenza di fischi: posizione di
microfoni e spie resta la prima difesa.

## 6. Registrare il concerto

1. Apri **RECORDING**, dai un nome alla sessione e scegli le tracce
   (ingressi, Mix Master, mix monitor, basi, click) e il formato.
2. Controlla **spazio libero** e **autonomia stimata**.
3. **REC** per partire, **PAUSA** e **STOP** valgono per tutte le tracce.
4. Dopo lo **STOP** riascolta (procedura 20) e premi **SALVA**: i file vanno in
   `Recordings/<nome sessione>/Audio/`. **SCARTA** li elimina.
5. Se hai fretta premi di nuovo **REC**: la registrazione precedente viene
   salvata da sola e ne comincia una nuova.

![RECORDING durante una registrazione](img/recording.png)

Se chiudi il programma durante una registrazione, scegli **Salva e chiudi**.

## 7. Preparare una serata: profili, scene e scaletta

1. Per ogni brano: regola mixer, monitor, EQ, basi e click (procedura 17), poi in
   **SONG PROFILES** premi **NUOVO** (o **SALVA**).
2. In **SCENES** crea le parti del brano (intro, strofa, ritornello) con
   **NUOVA**; **AGGIORNA** per correggerle.
   ![SCENES: le parti del brano come pulsanti grandi](img/scenes.png)

3. In **SETLIST** crea la scaletta e con **AGGIUNGI** inserisci i brani
   nell'ordine della serata.
4. Dal vivo usa la schermata **LIVE**: **PagGiù/PagSu** brano, **Invio**
   carica, **Spazio** PLAY/PAUSA, **frecce giù/su** scena. Il brano
   successivo è già precaricato.
   ![SETLIST con tre brani; il successivo è già precaricato](img/setlist.png)

   ![LIVE: brano, scena, registrazione in corso e pulsanti grandi](img/live.png)

5. A fine preparazione attiva **LOCK** sui profili per non modificarli per
   sbaglio.

## 8. Far regolare la spia ai musicisti dal telefono

1. Metti PC e telefoni sulla stessa rete (hotspot del PC o stesso Wi-Fi).
2. Schermata **REMOTE**: tieni il **PIN** proposto (o scegline uno) e premi **Avvia** (su Windows
   consenti il firewall per le reti private).
3. Ogni musicista inquadra il **QR code**, inserisce il PIN e regola le
   mandate del proprio monitor (MONITOR 1 = spia su CH7, MONITOR 2 = spia
   su CH8 se usi la procedura 3).

![REMOTE: indirizzo e QR code da inquadrare](img/remote.png)

<img src="img/telefono-monitor.png" alt="Pagina sul telefono: mandate del monitor" width="280">

**Registrare dal telefono**

1. Sul PC, in **RECORDING**, scegli le tracce e, se lo vuoi, BPM, metrica e
   conteggio del metronomo (procedura 20).
2. Sul telefono apri la scheda **REC**. **METRONOMO** lo accende o lo spegne.
3. Premi **REGISTRA** (o **SOVRAINCIDI**, se sul PC è acceso OVERDUB): parte il
   conteggio e i pallini scorrono a tempo, il primo in arancio. **STOP** per finire.
4. Riascolta e salva sul PC. Se non parte, il motivo compare sotto i pallini.

I pallini si muovono durante registrazione e riascolto, a metronomo acceso. Chi ha il
PIN può anche registrare.

## 9. Recuperare una registrazione dopo un blocco

Non serve fare nulla: al riavvio il programma ripara le sessioni rimaste
aperte e mostra cosa ha recuperato (si perdono al massimo gli ultimi
2 secondi). Una registrazione non ancora salvata si riapre in **RECORDING**. In `InfoSessione.json` compare `"recovered": true`.

![Messaggio di recupero di una registrazione interrotta](img/recupero-registrazione.png)

## 10. Aggiornare il programma

1. **SETTINGS**, riquadro **AGGIORNAMENTI**: **Verifica ora**.
2. Se ci sono novità premi **Aggiorna**: scarica, ricompila e chiede
   **Riavvia ora / Più tardi**. Con una registrazione in corso il riavvio
   viene rimandato.
3. In caso di errore leggi `config/aggiornamento.log`.
4. Le impostazioni non si perdono: stanno nella cartella dati globale
   (Windows `%APPDATA%\ZoomL8Advanced`, Linux `~/.local/share/ZoomL8Advanced`),
   fuori dalla cartella del programma. I file `config/...` citati in questo
   manuale sono lì.
5. Se hai cambiato mixer o configurazione, prima del riavvio (e a ogni
   chiusura) il programma chiede **Salva / Non salvare** (procedura 19).

![Riquadro AGGIORNAMENTI in SETTINGS](img/aggiornamenti.png)

## 11. Dare al violino elettrico il suono di uno acustico (EFFECTS)

Un violino elettrico con pickup piezo (es. Yamaha YEV) ha un suono diretto,
nasale e senza la "cassa": il piezo sente il ponticello, non il legno che
risuona. La schermata **EFFECTS** aggiunge una catena di effetti a un
ingresso, prima del mixer: il suono elaborato va al Master e ai monitor.

**Sullo L-8**
1. Collega il violino a un canale (es. CH1), con il PAD/guadagno come per
   una chitarra: il LED non deve diventare rosso nei forte.
2. Se senti il violino anche dal MASTER dello L-8, quello è il suono
   **diretto** (senza effetti): abbassa quel canale nel MASTER e nei MIX
   A/B/C e ascolta il violino dal Master del programma o da un
   **RITORNO CH7/CH8** (procedure 2-4).

**Nel programma**
1. Apri **EFFECTS**, scegli l'**Ingresso** del violino.
2. Scegli un **Preset** di partenza: si sente subito.
   - *Violino acustico*: cassa armonica e una piccola stanza.
   - *Violino caldo*: corpo scuro, un filo di valvola, acuti morbidi.
   - *Viola*, *Solista brillante*, *Sala da concerto*.
   - *Graffiante* (overdrive), *Distorto (fuzz)*, *Ambient* (eco e riverbero lunghi).
3. Regola i blocchi (ognuno si accende con il suo tasto colorato):
   - **CORPO ACUSTICO**: *Corpo* = quanto suono della cassa; *Anti-piezo*
     toglie il nasale e il frizzante del pickup; *Misura* > 1 = corpo più
     grande (viola); il menu sceglie il modello.
   - **TONO**: *Calore* (250 Hz), *Presenza* (2,5 kHz), *Aria* (acuti).
   - **DRIVE**: *Valvola* = caldo, *Overdrive* = graffiante, *Fuzz* = distorto;
     *Mix* sotto il 100% mescola pulito e saturato.
   - **COMPRESSORE**, **CHORUS**, **DELAY**, **RIVERBERO** come su una pedaliera.
4. **EFFETTI ON** esclude o riaccende tutta la catena: utile per confrontare
   con il suono diretto. I meter **IN** e **FX** mostrano il livello prima
   e dopo gli effetti: tienili simili con *Ingresso* e *Uscita*.
5. **Miei preset** → **Salva come nuovo preset...**: scegli un nome (la tua
   etichetta, es. *Violino - ballad*, *Assolo rock*) e una descrizione
   facoltativa. Il preset compare in fondo al menu **Preset** con il segno
   **»**; sceglierlo mostra la descrizione sopra i pannelli. Dallo stesso menu,
   con un tuo preset scelto: **Aggiorna** (salva le regolazioni attuali),
   **Rinomina** (nome e descrizione), **Elimina**. I preset pronti non si
   modificano: parti da uno di quelli e salvalo come nuovo. I file sono in
   `Profiles/Effetti/`. Gli effetti si salvano anche nei profili dei brani e
   nelle scene (es. drive solo nell'assolo).

![EFFECTS: preset "Violino caldo" sul canale 1](img/effects.png)

La registrazione, lo SPECTRUM e l'anti-Larsen usano il segnale diretto
dello strumento: nelle registrazioni il violino è senza effetti e può
essere rielaborato dopo. Gli effetti non aggiungono latenza.

## 12. Far seguire lo spartito e dare il direttore ai musicisti (SPARTITO)

La schermata **SPARTITO** legge uno spartito **MusicXML** e segue dove sono
arrivati i musicisti: ascolta le note da un ingresso, **rallenta e accelera
con loro** e **si ferma quando si fermano**. Un "direttore" mostra la
battuta, il movimento (grande) e il gesto della bacchetta che si muove al
tempo attuale, più la prossima indicazione (lettera, dinamica, *rit.*).

**Preparare lo spartito**
1. Da MuseScore: *File > Esporta > MusicXML* (`.musicxml` o compresso
   `.mxl`). Vanno bene anche Finale, Sibelius e Dorico.
2. Ritornelli e volte (1., 2.) vengono seguiti nell'ordine in cui si
   suonano. **D.C., D.S. e Coda no**: per ora scrivi le ripetizioni per
   esteso. Per provare c'è `docs/esempi/Esempio_violino_pianoforte.musicxml`.

**Nel programma**
1. **SPARTITO > Apri...** e scegli il file.
2. **Parte**: quella di chi viene ascoltato (es. *Violino*), oppure *Tutte
   le parti* se ascolti l'insieme dal Master.
3. **Segue**:
   - *Ascolto dei musicisti*: scegli **Ascolta** = l'ingresso del violino
     (o il MASTER per l'insieme). Guarda "ascolto ... dB" mentre suoni e
     mentre taci: **Silenzio dB** va fra i due valori (es. -48).
     **Fermo dopo** = quanto silenzio, dove lo spartito ha note, vuol dire
     "si sono fermati" (0,6 s).
     **Tolleranza** (semitoni, 0-3, predefinita 1): quanto una nota suonata
     può essere lontana da quella scritta e contare ancora. Il direttore
     serve a far andare avanti, non a controllare l'intonazione: con una
     tolleranza alta conta di più il tempo e meno le singole note, quindi
     stonature e note sbagliate non lo fermano. Abbassala solo se il
     direttore "salta" fra passaggi simili.
   - *Base (BACKING TRACK)*: segue la base che sta suonando; **Base:
     inizio** = secondo della base in cui cade la battuta 1.
   - *Tempo fisso (non ascolta)*: l'ascolto è spento e il direttore va ai
     **BPM fissi** impostati (movimenti al minuto, come li mostra il
     direttore: in 6/8 il movimento è la semiminima puntata), senza seguire
     il suonato. **BPM fissi** = 0 usa il tempo scritto nello spartito.
     Serve anche per provare il display senza suonare.
4. **AVVIA**: in Ascolto aspetta il primo suono e parte con i musicisti.
   **Dall'inizio**, **Battuta** + **Vai**, o un clic sul rullo in basso
   fanno ripartire da un punto (es. una prova dalla lettera B).
5. Le pause scritte vengono contate al tempo attuale. Se i musicisti
   smettono dove lo spartito ha note, il cursore torna dove si sono fermati
   e aspetta: quando ripartono, riparte.

![SPARTITO: direttore e rullo dello spartito](img/spartito.png)

**Lo schermo per chi suona**
- **Secondo monitor** (HDMI) collegato al PC: **Direttore a schermo intero**
  apre una finestra con solo il direttore; trascinala sul secondo monitor e
  fai **doppio clic** per lo schermo intero.
- **Tablet o telefono** sul leggio: accendi il server in **REMOTE**
  (procedura 8) e apri sul tablet lo stesso indirizzo con **/direttore** in
  fondo, es. `http://192.168.137.1:8080/direttore`. Tocca lo schermo per il
  tutto schermo. La pagina è in sola lettura e non chiede il PIN.

<img src="img/direttore-tablet.png" alt="Direttore sul tablet" width="520"> <img src="img/direttore-telefono.png" alt="Direttore sul telefono" width="160">

Lo spartito e le sue impostazioni si salvano nel **profilo del brano**: con
la scaletta, al cambio di brano si apre anche lo spartito giusto.

> Provato solo con audio sintetico (rallentando e fermata): alla prima prova
> con gli strumenti veri controlla soprattutto **Silenzio dB**.

## 13. Accordare uno strumento (ACCORDATORE)

La schermata **ACCORDATORE** ascolta un ingresso dello L-8 e mostra la nota
suonata, quanto è calante o crescente (in cent, 100 cent = un semitono) e,
per gli strumenti a corde, quale corda stai accordando.

**Sullo L-8**
1. Collega lo strumento al suo canale come per il concerto (es. il violino
   elettrico su CH2) e regola il **GAIN** come al solito.
2. L'accordatore **non cambia il suono**: se il pubblico non deve sentire
   l'accordatura abbassa il fader del canale (o premi il suo MUTE) sullo L-8.

**Nel programma**
1. Apri **ACCORDATORE**. Ascolta solo mentre la schermata è aperta.
2. **Ingresso**: il canale dello strumento. Il "livello" accanto a
   **Soglia dB** deve diventare verde quando suoni; se il rumore del palco dà
   letture false alza la soglia (es. -45).
3. **Strumento**: *Violino*, *Viola*, *Violoncello*, *Contrabbasso*,
   *Chitarra*, *Basso 4/5 corde*, *Ukulele*, *Mandolino* oppure *Cromatico*
   (voce, fiati, pianoforte: tutte le note). Con uno strumento a corde in
   basso compaiono le corde a vuoto e si illumina quella più vicina alla nota.
   Se una corda è molto scordata scegli la **Corda** a mano: lo scarto si
   legge sempre da quella.
4. **La4 Hz**: 440 è lo standard; i tasti **442** e **443** per suonare con
   orchestre o pianoforti accordati più alti.
5. Suona **una corda alla volta** e lasciala suonare: lancetta al centro e
   nota **verde** = intonata (entro la **Tolleranza**, 3 cent). Lancetta a
   sinistra (CALANTE) = tendi la corda; a destra (CRESCENTE) = allentala.
6. **Tonalità**: per gli strumenti traspositori (tromba e clarinetto in Sib,
   sax contralto in Mib, corno in Fa) la nota mostrata è quella scritta
   sulla parte. **Nomi note**: Do Re Mi oppure C D E.

![ACCORDATORE: violino, corda La intonata](img/accordatore.png)

Con il La a 442 Hz lo stesso La a 440 Hz risulta calante di circa 8 cent:

![ACCORDATORE: La calante con riferimento 442 Hz](img/accordatore-calante.png)

Le impostazioni restano salvate in `config/accordatore.json`.

> Provato con segnali sintetici e nella modalità DEMO: alla prima prova con
> il violino vero controlla la lettura con un accordatore di riferimento.

## 14. Leggere la scheda SD dello L-8 (SCHEDA SD)

Lo L-8 registra sulla sua scheda SD un **progetto** per ogni registrazione:
una cartella `PROJECT/<nome>` con `TRACK01.WAV` ... `TRACK06.WAV` (CH1-CH6,
mono), `TRACK07_ST.WAV` e `TRACK08_ST.WAV` (CH7 e CH8, stereo),
`MASTER.WAV` e il file delle impostazioni `L8PRJDATA.ZDT`. Il nome
predefinito è la data e l'ora (`261219_213012` = 19/12/2026 21:30).
La schermata **SCHEDA SD** li elenca, li copia sul PC e li carica nelle basi.

**Sullo L-8: far vedere la scheda al PC**
1. Lascia lo L-8 collegato al PC con il cavo USB.
2. Premi **RECORDER**, poi **SETTING** > **SD CARD** > **CARD READER** e
   conferma con **YES**. Il PC vede la scheda come un disco (su Windows una
   nuova lettera, su Linux sotto `/media`).
3. In questo modo lo L-8 **non fa da scheda audio** e non funzionano gli
   altri tasti: il programma perde il suono finché non esci da CARD READER.
   In alternativa togli la scheda e mettila in un lettore di schede del PC.

**Nel programma**
1. Apri **SCHEDA SD**. La scheda viene trovata da sola entro pochi secondi
   (**Sorgente**: *Scheda L-8*). Se non compare premi **Rileggi**, oppure
   **Scegli cartella...** e indica la scheda, la cartella `PROJECT` o quella
   di un progetto.
2. A sinistra i progetti, dal più recente: data, durata, tracce e misura.
   *SOUND PAD* in fondo sono i suoni dei pad. A destra le tracce del
   progetto scelto con canale, formato (mono/stereo, kHz, bit) e durata;
   *interrotto* indica un file rimasto aperto (es. lo L-8 spento durante la
   registrazione): si legge lo stesso fino al punto registrato.
3. **Copia il progetto sul PC** o **Copia tutta la scheda**: i file vanno in
   `Recordings/SD L-8` con la stessa struttura della scheda. La barra mostra
   l'avanzamento; **Annulla copia** si ferma senza lasciare file a metà e la
   copia successiva riparte saltando i file già copiati. La scheda viene
   solo letta, mai modificata o cancellata.
4. Esci dal modo CARD READER sullo L-8 (il suono torna) e scegli
   **Sorgente**: *Copie sul PC*.
5. **MASTER nella BASE** carica il mix stereo come base; **Tracce nella
   MULTITRACCIA** carica le tracce scelte (Ctrl + clic per sceglierne più
   d'una; nessuna scelta = CH1-CH7, cioè gli 8 canali della multitraccia).
   Si apre **BACKING TRACK**, dove le suoni, le metti in loop e le mandi
   alle spie come le altre basi.

![SCHEDA SD: progetti dello L-8 e tracce del progetto scelto](img/scheda-sd.png)

> Le registrazioni oltre 2 GB lo L-8 le continua in file `_01`, `_02`:
> compaiono come "parte 2", "parte 3" e vengono copiate, ma nelle basi si
> carica solo la prima parte. Il file `L8PRJDATA.ZDT` (mixer del progetto)
> viene copiato ma non letto: il suo formato non è pubblico.
>
> Provato con una scheda simulata (stessa struttura e file WAV): alla prima
> prova con lo L-8 vero controlla che la scheda venga trovata da sola.

## 15. Usare un secondo monitor (SCHERMO 2)

1. Collega il secondo monitor (o un televisore) e impostalo come schermo
   **esteso** (Windows: Win+P > *Estendi*).
2. Apri **SCHERMO 2** e premi **Mostra il secondo monitor**. Con *Schermo*:
   *Automatico* la finestra va sullo schermo dove non c'è la finestra
   principale; se l'elenco non mostra il monitor appena collegato premi
   **Aggiorna schermi**.
3. Scegli cosa mostrare: stato e orologio, meter, spettro e spettrogramma del
   Master. La finestra resta fissa mentre nella finestra principale cambi
   scheda, e si riapre da sola al prossimo avvio.
4. **Elaborazione GPU**: lascia attiva la casella; in STATO compare il nome
   della scheda video. Se compare *driver OpenGL software* installa il driver
   della scheda video (funziona lo stesso, ma lo disegna il processore).
5. Doppio clic sul secondo monitor = schermo intero sì/no; per chiuderlo
   spegni il pulsante o usa la X della finestra.

![Secondo monitor: stato, meter, spettro e spettrogramma del Master](img/secondo-monitor.png)

> Lo spettrogramma mostra gli ultimi ~17 secondi: una riga verticale chiara
> che non se ne va è una risonanza o l'inizio di un Larsen.


## 16. Dare un nome ai canali e disegnare il palco (STAGE)

Serve per sapere a colpo d'occhio cosa è collegato a ogni canale.

1. In **MIXER**, vista **MASTER**, clicca il riquadro **+ etichetta** sotto il
   nome di un canale: scrivi a cosa è collegato (es. *Voce Marco - SM58*) e
   scegli il tipo di sorgente.
2. Apri **STAGE**: in alto c'è il fondo del palco, in basso il pubblico.
   Scegli un canale nella lista e clicca un'icona della **LIBRERIA**, oppure
   **Sul palco** se il tipo è già scelto: il canale compare sulla mappa.
3. **Trascina** ogni sorgente dove si trova davvero.
4. **Clic** su una sorgente: si apre un mini mixer con fader, pan, SOLO, MUTE
   ed etichetta. **Clic destro**: la toglie dalla mappa (il canale resta nel
   MIXER).

![STAGE: sei sorgenti con etichetta, livello e volume](img/stage.png)

Ogni riquadro mostra il volume del fader e il livello d'ingresso. Etichette e
posizioni si salvano con il mixer e nei profili; cambiare scena non le tocca.

## 17. Suonare con le basi e il click (BACKING TRACK)

1. Apri **BACKING TRACK**. **Carica base...** per un file stereo,
   **Carica tracce...** per più file che partono insieme (fino a 8 canali).
   Formati: WAV, AIFF, FLAC, MP3, OGG.
2. **PLAY** parte e mette in pausa, **STOP** torna all'inizio; un clic sulla
   forma d'onda sposta la posizione. **Inizio** e **Fine** delimitano la parte
   da suonare (*qui* = posizione attuale), **LOOP** la ripete.
3. **CLICK**: scrivi i **BPM** o batti il tempo su **TAP**, scegli la
   **Metrica**, poi accendi **CLICK**. Con **SEGUE LA BASE** resta a tempo anche
   dopo spostamenti e loop; se il primo battito non cade all'inizio del file
   correggi con **Offset**.
4. Decidi chi sente cosa in **MIXER**: i canali azzurri BASE L/R, TRACCIA 1-8 e
   CLICK hanno volume e pan nella vista **MASTER** e una mandata per ogni
   **MONITOR**. Il click parte in **MUTE** nel Master: alzalo solo nei monitor
   dei musicisti che lo vogliono.
5. Salva il profilo del brano (procedura 7): basi, punti, loop e click tornano
   da soli quando lo richiami.

![BACKING TRACK: base in riproduzione, forma d'onda e click](img/backing.png)

## 18. Leggere lo spettro di un canale (SPECTRUM)

1. Apri **SPECTRUM**: ogni ingresso ha il suo grafico. **ON** accende
   l'analisi, **FRZ** congela il grafico, **HOLD** mostra i picchi (linea gialla).
2. In **Vista** scegli un solo ingresso per vederlo grande.
3. Passa il **mouse** sul grafico: leggi frequenza, nota più vicina e livello.
   Un clic lascia un segnaposto, il clic destro lo toglie.
4. **FFT** alta (8192) distingue meglio i bassi, bassa (1024) è più rapida;
   **Media** alta rende il grafico più stabile.

![SPECTRUM: gli analizzatori dei 12 ingressi](img/spectrum.png)

Per correggere ciò che vedi usa l'EQ dell'uscita (procedura 5): SPECTRUM mostra
il segnale diretto degli ingressi, prima degli effetti.

## 19. Chiudere il programma e salvare le impostazioni

1. Chiudi con la **X** o Alt+F4 (Esc non chiude).
2. Con una registrazione in corso scegli **Salva e chiudi**: i file vengono
   completati prima di uscire.
   Con una registrazione fermata ma non salvata scegli **Salva** o **Decido
   dopo** (si riapre al prossimo avvio).
3. Se hai cambiato il mixer o la configurazione il programma chiede:
   - **Salva**: al prossimo avvio ritrovi tutto com'è adesso;
   - **Non salvare**: al prossimo avvio tornano le ultime impostazioni salvate;
   - **Annulla**: resti nel programma.

![Domanda alla chiusura: Non salvare, Salva, Annulla](img/salva-impostazioni.png)

Se il programma si è chiuso male, all'avvio scegli tra **Recupera le modifiche**
e **Ultime salvate**. Per una copia di sicurezza di tutto copia la cartella dati
(`%APPDATA%\ZoomL8Advanced` su Windows, `~/.local/share/ZoomL8Advanced` su Linux).

## 20. Riascoltare e suonare sopra una registrazione (OVERDUB)

**Una volta sola: senti il PC sullo L-8.** In **RECORDING** scegli **Ascolto su**
USB 1-2. Sullo L-8 metti **INPUT SEL** del canale 7 su **USB** e alza CH7,
partendo dal volume basso. Il riascolto non passa dal MIXER del programma.

**Riascoltare**

1. Dopo lo STOP, o con **APRI...** su una registrazione salvata, premi **PLAY**.
2. Clicca o trascina sulla linea del tempo per spostarti. **+**, **-** e
   **TUTTO** (o Ctrl+rotella) cambiano lo zoom; con molte tracce usa la rotella.
3. A sinistra di ogni traccia: **ON/OFF** per ascoltarla o no, barra arancio per
   il volume (doppio clic = 0 dB). I file non cambiano.

**Suonarci sopra**

1. Porta la testina dove vuoi cominciare: all'inizio, a metà o alla fine.
2. Accendi **OVERDUB** e, lì accanto, in rosso gli ingressi da registrare.
3. Premi **REC**: parte il riascolto e insieme la registrazione. **STOP** per
   finire; puoi andare oltre la fine del pezzo. Non c'è la pausa.
4. La testina torna al punto di partenza: **PLAY** per sentire il risultato.
   Non va bene? **TOGLI ULTIMA** e riprova. Va bene? Puoi aggiungerne un'altra.
   Per eliminare una sola traccia a scelta premi la **X** rossa nella sua corsia:
   c'è solo sulle sovraincisioni e non mentre registri.
5. **SALVA** quando hai finito. Spegni **OVERDUB** per fare una registrazione nuova.

**Con il metronomo**

1. Accendi **METRONOMO** e scrivi i **BPM** (Invio per confermare), o batti
   il tempo su **TAP**.
2. Il pulsante a destra (per esempio *4/4 conta 1*) apre metrica, conteggio prima
   di REC (0, 1 o 2 battute), volume, accento e primo battito.
3. Premi **REC**: senti il conteggio, poi parte la registrazione. Funziona anche per
   una registrazione nuova: il file comincia sul primo battito e non c'è la pausa.
   Con **PLAY** il metronomo batte insieme al riascolto, senza conteggio.
4. Se la registrazione era senza metronomo, ferma la testina sul primo battito e
   scegli **Primo battito alla testina** nello stesso menu.

Il metronomo esce dalle uscite di **Ascolto su** e non viene registrato. Attenzione:
se il PC rientra in CH7, non registrare l'ingresso 7 né il MASTER dello L-8, perché
contengono anche ciò che manda il PC.

Sullo L-8 una registrazione con OVERDUB sostituisce la traccia del canale; qui
ogni sovraincisione è una traccia in più e le altre non vengono toccate.

**Se la traccia nuova è in anticipo o in ritardo:** misura la latenza in
**SETTINGS** (con CH7 collegato come sopra); con **Ritardo ms** a -1 il programma
usa quella misura, fino al riavvio del motore audio. Altrimenti scrivi tu i
millisecondi: se la traccia nuova suona in ritardo aumenta il valore, se è in
anticipo diminuiscilo. Vale per le sovraincisioni successive.

La registrazione e il motore devono avere la stessa frequenza (44,1 o 48 kHz).
