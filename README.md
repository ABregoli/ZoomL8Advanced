# ZOOM L-8 ADVANCED – Professional Live Audio System

Applicazione desktop C++20 / FLTK (Windows 10/11 e Linux, 64 bit) per usare il
computer come centro di controllo audio dal vivo insieme al mixer
Zoom LiveTrak L-8: mixer virtuale, 4 mix monitor indipendenti, EQ e
anti-Larsen, registrazione multitraccia, basi musicali, profili, scene e scalette.

> **Versione 1.7.0** – Fasi 1-10 del piano completate e provate in DEMO su
> Linux; Fase 11 (test sul sistema reale) svolta in parte. Schermate:
> **MIXER** (Master, MONITOR 1-4, matrice, EQ di uscita, ritorno CH7/CH8),
> **STAGE** (mappa del palco), **SPECTRUM**, **EQUALIZER** (20 bande,
> anti-Larsen), **EFFECTS** (effetti per strumento), **ACCORDATORE**,
> **BACKING TRACK** (basi e click), **SPARTITO** (con direttore),
> **RECORDING**, **SCHEDA SD**, **SONG PROFILES**, **SCENES**, **SETLIST**,
> **LIVE**, **REMOTE** (telefono), **SCHERMO 2** (secondo monitor con grafica
> GPU) e **SETTINGS**. Dalla 1.4.0 sono raccolte in 7 gruppi nella barra in alto
> (le immagini qui sotto mostrano ancora l'aspetto precedente).
>
> - Procedure d'uso passo per passo: [docs/MANUALE_PROCEDURE.md](docs/MANUALE_PROCEDURE.md)
> - Altri mixer Zoom (L6, L6max, L-12, L12next, L-20) e interfacce: [docs/MODELLI_SUPPORTATI.md](docs/MODELLI_SUPPORTATI.md)
> - Novità di ogni versione: [CHANGELOG.md](CHANGELOG.md)
> - Piano, limiti hardware e prove ancora da fare: [docs/PIANO_DI_LAVORO.md](docs/PIANO_DI_LAVORO.md)

![MIXER: canali dello L-8, basi e Master del programma](docs/img/mixer.png)

| | |
|---|---|
| ![STAGE](docs/img/stage.png) **STAGE**: mappa del palco | ![MIXER, vista monitor](docs/img/monitor-ritorno.png) **MIXER** in vista monitor: mix per le spie |
| ![EQUALIZER](docs/img/equalizer.png) **EQUALIZER** e anti-Larsen | ![RECORDING](docs/img/recording.png) **RECORDING** multitraccia |
| ![SETLIST](docs/img/setlist.png) **SETLIST** con precarico | ![LIVE](docs/img/live.png) **LIVE** per il concerto |
| ![SPECTRUM](docs/img/spectrum.png) **SPECTRUM**: un analizzatore per ogni ingresso | ![BACKING TRACK](docs/img/backing.png) **BACKING TRACK**: basi, multitraccia e click |
| ![EFFECTS](docs/img/effects.png) **EFFECTS**: cassa armonica, drive e riverbero per il violino elettrico | ![SPARTITO](docs/img/spartito.png) **SPARTITO**: lo spartito MusicXML segue i musicisti, con il direttore per tablet e secondo schermo |
| ![Secondo monitor](docs/img/secondo-monitor.png) **Secondo monitor**: stato, meter, spettro e spettrogramma del Master, disegnati dalla GPU | ![SCHERMO 2](docs/img/schermo-2.png) **SCHERMO 2**: scelta dello schermo, dei pannelli e della grafica GPU |
| ![ACCORDATORE](docs/img/accordatore.png) **ACCORDATORE**: accordatore cromatico e per corde (violino, viola, violoncello, chitarra, basso...), La regolabile | ![SCHEDA SD](docs/img/scheda-sd.png) **SCHEDA SD**: progetti registrati dallo L-8 sulla scheda, copia sul PC e ascolto nelle basi |

## Requisiti

| | Windows | Linux |
|---|---|---|
| Compilatore | Visual Studio 2022 (MSVC 17.x, workload "Sviluppo di applicazioni desktop C++") | GCC ≥ 11 o Clang ≥ 14 |
| CMake | ≥ 3.24 (incluso in VS 2022) | ≥ 3.24 |
| Altro | Git (per scaricare le dipendenze) | Git, Ninja, pacchetti di sviluppo X11 (vedi sotto) |

Le dipendenze (FLTK 1.4.5, nlohmann/json 3.12, RtAudio 6.0.1, KissFFT, dr_libs,
stb_vorbis, cpp-httplib, QR-Code-generator, pugixml, miniz) vengono
scaricate e compilate automaticamente da CMake al primo avvio (serve connessione
Internet). Su Windows RtAudio viene compilato con **ASIO** e **WASAPI**; su
Linux con **ALSA** e, se i pacchetti di sviluppo sono presenti, **PulseAudio**
e **JACK** (con PipeWire funzionano tramite i suoi livelli di compatibilità).

Su Windows serve il driver "ZOOM L-8 Driver" dal sito Zoom: senza driver lo
L-8 non compare tra i dispositivi ASIO.

Pacchetti Linux (Debian/Ubuntu):

```bash
sudo apt install build-essential cmake ninja-build git \
  libx11-dev libxext-dev libxft-dev libxinerama-dev libxcursor-dev \
  libxfixes-dev libxrender-dev libfontconfig1-dev \
  libasound2-dev libpulse-dev libjack-jackd2-dev \
  libgl-dev libglu1-mesa-dev
```

`libgl-dev` e `libglu1-mesa-dev` servono alla grafica GPU (OpenGL) del secondo
monitor. Se mancano, il programma si compila lo stesso (con un avviso) e il
secondo monitor è disegnato dal processore; `-DZL8_GPU=OFF` la esclude sempre.

## Installazione su Windows (senza compilare)

Avvia `ZoomL8Advanced-<versione>-windows-x64-setup.exe` (Windows 10/11 a 64
bit) e scegli se installare solo per te o per tutti gli utenti. Non servono
altri componenti; se manca il driver ZOOM L-8 l'ultima pagina propone di aprire
il sito Zoom. L'installer non ha una firma digitale: SmartScreen può mostrare
"PC protetto da Windows" (*Ulteriori informazioni > Esegui comunque*).

Per aggiornare si avvia l'installer nuovo sopra quello vecchio. Impostazioni,
profili, scalette e registrazioni stanno in `%APPDATA%\ZoomL8Advanced` e
restano anche dopo la disinstallazione.

Per creare l'installer (Visual Studio 2022, Git e Inno Setup 6.3+):

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\crea-pacchetto.ps1
```

GitHub Actions fa lo stesso, ma solo su richiesta: *Actions → Pacchetto Windows
→ Run workflow*. L'installer resta tra gli *Artifacts*; scegliendo un tag (es.
`v1.2.0`) al posto del ramo viene anche pubblicato nelle Releases. Push e tag da
soli non avviano nulla.

## Compilazione

> Usa sempre i preset: i file generati finiscono in `build/` e non si
> mescolano con il codice. Se hai già compilato nella cartella dei sorgenti,
> puoi cancellare i file generati (`CMakeCache.txt`, `CMakeFiles/`, `_deps/`,
> `*.vcxproj`, `*.sln`, `x64/`, `Debug/`...): sono comunque esclusi da git.

**Visual Studio 2022:** *File → Apri → Cartella* e selezionare `ZoomL8Advanced`.
VS legge `CMakePresets.json`: scegliere la configurazione
"Windows x64 (Visual Studio 2022)", poi *Compila tutto* e avviare
`ZoomL8Advanced.exe`. I test sono in *Esplora test*.

**Versione Linux con uno script (da Windows, con WSL 2):** doppio clic su
`compila-linux.bat`, oppure dal prompt dei comandi:

```bat
compila-linux.bat                         rem Release
compila-linux.bat debug test              rem Debug ed esecuzione dei test
compila-linux.bat distro Ubuntu-24.04     rem distribuzione diversa da quella predefinita
```

Installa i pacchetti Linux mancanti (chiede la password dell'utente Linux), copia
i sorgenti in `~/zoom-l8-linux/ZoomL8Advanced` e compila in
`~/zoom-l8-linux/ZoomL8Advanced-build/vs-linux-release` (o `vs-linux-debug`).
Alla fine mostra il percorso del programma; i messaggi della compilazione
restano in `build\compila-linux.log`.

**Versione Linux da Visual Studio 2022 (con WSL 2):** la compilazione avviene
in una distribuzione Linux dentro Windows; il risultato è un programma Linux.

Da preparare una volta sola:

1. PowerShell come amministratore: `wsl --install -d Ubuntu-24.04`, riavviare se
   richiesto, poi aprire Ubuntu e creare nome utente e password.
2. *Visual Studio Installer → Modifica → Singoli componenti*: aggiungere gli
   strumenti CMake di C++ per Linux e Mac (*C++ CMake tools for Linux and Mac*).
3. Nel terminale di Ubuntu installare i pacchetti:

   ```bash
   sudo apt update
   sudo apt install build-essential gdb cmake ninja-build git rsync zip pkg-config \
     libx11-dev libxext-dev libxft-dev libxinerama-dev libxcursor-dev \
     libxfixes-dev libxrender-dev libfontconfig1-dev fonts-liberation \
     libasound2-dev libpulse-dev libjack-jackd2-dev \
     libgl-dev libglu1-mesa-dev
   ```

A ogni compilazione:

1. *File → Apri → Cartella* e selezionare `ZoomL8Advanced` (non aprire il file
   `.sln`: lì c'è solo la versione Windows).
2. Nella barra in alto scegliere, da sinistra, il sistema di destinazione
   "WSL2: Ubuntu-24.04" e la configurazione "Linux x64 Release (da Visual Studio
   2022)" oppure "Linux x64 Debug (da Visual Studio 2022)".
3. *Progetto → Configura*, poi *Compila → Compila tutto*.

Visual Studio copia i sorgenti in `~/.vs/ZoomL8Advanced` dentro Ubuntu e compila
in `~/.vs/ZoomL8Advanced-build/vs-linux-release` (o `vs-linux-debug`), dove si
trova il programma `ZoomL8Advanced`. I sorgenti si modificano solo su Windows:
la copia in Ubuntu viene sostituita. `ZoomL8Local.cmake` non viene copiato e
FLTK 1.4.5 è scaricata e compilata per Linux, perché una FLTK compilata per
Windows lì non è utilizzabile. La finestra del programma richiede WSLg (Windows
11, o Windows 10 con WSL aggiornato). WSL non vede le periferiche USB: il mixer
si prova su un PC Linux vero, in WSL si usa `--demo`.

**Riga di comando (Windows o Linux):**

```bash
cmake --preset windows-msvc        # oppure: cmake --preset linux-release
cmake --build --preset windows-release   # oppure: linux-release
ctest --preset windows-release           # oppure: linux-release
```

### FLTK esterna (già compilata)

Di norma FLTK 1.4.5 viene scaricata e compilata con il progetto. Per usare una
FLTK propria già compilata basta impostare `ZL8_FLTK_DIR` sulla cartella che
contiene `FLTKConfig.cmake` (albero di build o installazione):

```bash
cmake -S . -B build/mia -DZL8_FLTK_DIR="C:/percorso/fltk"
```

Per non scrivere percorsi personali nel repository, il percorso si può
mettere in `ZoomL8Local.cmake` (ignorato da git; modello in
`ZoomL8Local.cmake.example`):

```cmake
set(ZL8_FLTK_DIR "C:/percorso/della/tua/fltk" CACHE PATH "")
```

oppure nella variabile d'ambiente `ZL8_FLTK_DIR`. Requisiti: FLTK 1.4.x statica, x64, runtime `/MD`
(`FLTK_MSVC_RUNTIME_DLL=ON`), compilata in Debug e Release; RelWithDebInfo e
MinSizeRel usano le librerie Release. Se la FLTK viene ricompilata con header
diversi, ricompilare da zero anche ZoomL8Advanced.

### Interfaccia con FLUID

Le parti statiche dell'interfaccia sono disegnate con FLUID in
`ui/ZoomL8Panels.fl`: colonna sinistra di **SETTINGS** (dispositivo audio,
tono di prova, latenza, stato del motore) e di **RECORDING** (trasporto,
sessione, formato e tracce). Il file contiene solo disposizione e aspetto;
elenchi, valori e callback restano in `src/MainWindow.cpp`, che usa i nomi dei
controlli (es. `api`, `recBtn`). Le schermate dinamiche (MIXER con i monitor,
SPECTRUM, EQUALIZER, LIVE, basi, profili, scene, scalette) creano i controlli
a runtime e restano in C++.

Per modificare: aprire `ui/ZoomL8Panels.fl` con FLUID, cambiare posizioni,
testi o colori senza rinominare i controlli, poi *File > Write Code*
(oppure `fluid -c ZoomL8Panels.fl` nella cartella `ui`) e ricompilare.
`ZoomL8Panels.cxx/.h` sono versionati, quindi FLUID non serve per compilare.
Con `-DZL8_FLUID_REGENERATE=ON` la build li rigenera da sola quando il `.fl`
cambia (usa il `fluid` della FLTK esterna o quello nel PATH).

### Soluzione di Visual Studio

La soluzione generata contiene solo ciò che serve: **ZoomL8Advanced**
(progetto di avvio) e **zl8_core**; in *Dipendenze* le librerie di terze parti
compilate dai sorgenti (`zl8_rtaudio`, `zl8_kissfft`, `zl8_audiofile`,
`zl8_qrcodegen`, `zl8_scorexml` e, solo senza FLTK esterna, i progetti `fltk*`); in *Strumenti* `zl8_tests`,
`zl8_diag` e `zl8_gitinfo`; in *CMakePredefinedTargets* ALL_BUILD,
ZERO_CHECK e RUN_TESTS di CMake. RtAudio non usa più il suo CMake, quindi
spariscono `rtaudio_uninstall`, `Continuous`, `Experimental`, `Nightly`,
`NightlyMemoryCheck` e `INSTALL`.

## Installazione su Linux

Dai sorgenti (Debian/Ubuntu, Fedora, Arch):

```bash
git clone https://github.com/ABregoli/ZoomL8Advanced.git
cd ZoomL8Advanced
./packaging/linux/install.sh --deps     # dipendenze + compilazione + test + installazione in ~/.local
# oppure ./packaging/linux/install.sh --system   (in /usr/local, per tutti gli utenti)
```

Se mancano le librerie OpenGL di sviluppo, l'installazione **chiede se
installarle**: servono solo alla grafica GPU del secondo monitor (rispondendo
no il programma si compila lo stesso e disegna con la CPU). Senza domande:
`--gpu` le installa, `--no-gpu` no. Anche `./installa.sh` del pacchetto
precompilato chiede di installare `libgl1` se manca.

Il programma compare nel menu come **ZOOM L-8 Advanced** ed è in
`~/.local/bin/ZoomL8Advanced`. Impostazioni, profili, scalette e registrazioni
stanno in `~/.local/share/ZoomL8Advanced` e non vengono toccati da
aggiornamenti o disinstallazione. Per aggiornare: `git pull` e di nuovo
`./packaging/linux/install.sh`. Per rimuovere: `./packaging/linux/uninstall.sh`
(con `--system` se installato in /usr/local).

A mano: `cmake --preset linux-release`, `cmake --build --preset linux-release`,
`cmake --install build/linux --prefix ~/.local --component ZoomL8Advanced --strip`.

Pacchetto precompilato (x86_64, compilato su Ubuntu 24.04): estrai
`ZoomL8Advanced-<versione>-linux-x86_64.tar.gz` ed esegui `./installa.sh`
(o `./installa.sh --system`). Per crearlo dai sorgenti:
`./packaging/linux/crea-pacchetto.sh [cartella]` (compila, esegue i test e
mette nel pacchetto programma, `zl8_diag`, manuale e CHANGELOG).

Lo L-8 su Linux è class compliant (ALSA); per la bassa latenza conviene
aggiungere l'utente al gruppo `audio` (`sudo usermod -aG audio $USER`, poi
uscire e rientrare).

## Avvio

```
ZoomL8Advanced                 interfaccia grafica
ZoomL8Advanced --demo          forza la modalità DEMO (nessun mixer collegato)
ZoomL8Advanced --hardware      forza la modalità hardware (Zoom L-8 o altra interfaccia)
ZoomL8Advanced --config FILE   usa un file di configurazione specifico
ZoomL8Advanced --check         verifica configurazione e cartelle, poi esce
ZoomL8Advanced --version
```

Le impostazioni stanno in una **cartella globale dell'utente**, separata dal
programma, così aggiornamenti, ricompilazioni e pulizie della cartella di build
non le toccano:

| Sistema | Cartella dati |
|---|---|
| Windows | `%APPDATA%\ZoomL8Advanced` (es. `C:\Users\<nome>\AppData\Roaming\ZoomL8Advanced`) |
| Linux | `~/.local/share/ZoomL8Advanced` (o `$XDG_DATA_HOME/ZoomL8Advanced`) |
| macOS | `~/Library/Application Support/ZoomL8Advanced` |

Lì si trovano `config/` (user.json, mixer.json, finestra.json, spartito.json,
accordatore.json, log), `Profiles/`, `Setlists/` e `Recordings/`. La cartella in
uso è indicata in SETTINGS e da `ZoomL8Advanced --check`.

- Al primo avvio di una versione dalla 0.23 in poi le impostazioni trovate accanto
  all'eseguibile vengono copiate nella cartella globale e le registrazioni
  spostate (nota in `config/migrazione.log`). Le versioni successive non le
  sovrascrivono più.
- `config/default.json` è il modello e viene rinnovato a ogni avvio con quello
  del programma; le scelte dell'utente stanno in `config/user.json`, che ha la
  precedenza (un file corrotto viene ignorato con un avviso).
- **Salvataggio alla chiusura**: se hai modificato il mixer o la configurazione,
  chiudendo (o riavviando dopo un aggiornamento) il programma chiede
  **Salva / Non salvare / Annulla**. Con *Non salvare* al prossimo avvio si
  riaprono le ultime impostazioni salvate. Senza modifiche resta la semplice
  conferma di chiusura. Il pulsante **Salva** di SETTINGS e di REMOTE salva subito.
- Durante l'uso lo stato del mixer va in `config/mixer.autosave.json` entro
  3 secondi da ogni modifica. Se il programma si chiude male (blocco, chiusura
  forzata, corrente), al riavvio chiede se **recuperare le modifiche** o usare
  le **ultime salvate**. Le ultime salvate sono `config/mixer.json` e
  `config/user.salvato.json`.
- Posizione della finestra, spartito e accordatore si ricordano sempre, senza domanda.
- `ZL8_DATA_DIR=<cartella>` usa un'altra cartella dati; un file vuoto
  `portable` accanto all'eseguibile tiene i dati nella cartella del programma
  (modalità portabile, come nelle versioni fino alla 0.22).

Al primo avvio la configurazione è in modalità DEMO: 12 ingressi virtuali con
la stessa disposizione dello L-8 e un loopback virtuale delle uscite. Per usare
il mixer apri **SETTINGS**, togli la spunta DEMO, scegli l'API (o lascia
`auto`, che cerca lo L-8), premi **Avvia** e poi **Salva**.

### Mixer e Zoom L-8

Con lo L-8 il computer può restituire audio solo sui canali 7 (USB1-2) e
8 (USB3-4) del mixer. Per sentire il Master del software imposta INPUT SEL
del canale 7 su USB. I canali MASTER L/R in ingresso partono in MUTE: se li
riattivi, il Master del software rientra in sé stesso (anello audio).
Lo stato del mixer viene salvato in `config/mixer.json` (cartella dati globale)
quando, chiudendo, scegli **Salva**.

### Etichette e mappa del palco (STAGE)

Ogni canale può avere un'**etichetta** (a cosa è collegato, es. "Voce Marco -
SM58") e un **tipo di sorgente** (microfono voce, cassa, chitarra, DI box...).
Nel MIXER il riquadro sotto il nome mostra icona ed etichetta: cliccalo per
modificarli.

La schermata **STAGE** è la pianta del palco (in alto il fondo, in basso il
pubblico):

- scegli un canale nella lista e clicca un'icona della **LIBRERIA**: il canale
  prende quel tipo e compare sulla mappa;
- **trascina** le sorgenti dove si trovano davvero sul palco;
- ogni sorgente mostra il **livello** d'ingresso e il volume del fader;
- **clic** su una sorgente: mini mixer con fader, meter, pan, SOLO, MUTE ed
  etichetta (le modifiche valgono anche nel MIXER);
- **clic destro**: toglie la sorgente dalla mappa.

Etichette, tipi e posizioni sono salvati in `config/mixer.json` e nei profili;
cambiare scena non li modifica.

### Controllo da telefono (REMOTE)

Il programma può servire una pagina web per telefono o tablet: niente app da
installare, basta il browser.

1. Metti PC e telefono sulla stessa rete: accendi l'**hotspot** del PC
   (Windows: *Impostazioni > Rete e Internet > Hotspot mobile*, indirizzo di
   solito `192.168.137.1`; Linux: hotspot Wi-Fi di NetworkManager,
   `10.42.0.1`) oppure collegali allo stesso Wi-Fi.
2. Nella schermata **REMOTE** scegli un **PIN** (4-8 cifre) e premi **Avvia**.
   Al primo avvio Windows chiede il permesso del firewall: consenti le reti
   private.
3. Inquadra il **QR code** con la fotocamera del telefono, o scrivi
   l'indirizzo mostrato (es. `http://192.168.137.1:8080`), e inserisci il PIN.

<img src="docs/img/remote.png" alt="Schermata REMOTE" width="620"> <img src="docs/img/telefono-monitor.png" alt="Pagina sul telefono" width="180">

Dal telefono: fader, mute, solo e pan dei canali e del Master, le mandate dei
4 MONITOR (ogni musicista può regolarsi il proprio ascolto) e i pulsanti della
schermata LIVE. Lo stato si aggiorna 4 volte al secondo, con i livelli. La
scheda **REC** avvia e ferma la registrazione e mostra i battiti del metronomo di
RECORDING con una fila di pallini. Chi ha il PIN può anche registrare.
Con **Salva** porta, PIN e "Avvia all'apertura" finiscono in `config/user.json`
(sezione `remote`). Al primo uso il programma propone un PIN casuale di 6 cifre.
Dopo 5 PIN errati un dispositivo resta bloccato per 30 s; dopo 30 errori in un
minuto, da qualsiasi dispositivo, i nuovi accessi si fermano per un minuto (chi è
già entrato continua). I dati viaggiano in chiaro (HTTP): usa l'hotspot del PC o
una rete Wi-Fi con password, non quella aperta al pubblico.
La connessione è HTTP semplice (non cifrata): usala su una rete tua.

### Monitor ed EQ

Nella schermata **MIXER** i tasti in alto scelgono quale mix regolano le
strisce, come i tasti MASTER e MIX A/B/C dello L-8:

- **MASTER**: il mix del software (fader post, pan, mute, solo). Finisce nella
  traccia MIX L/R della registrazione e sulle uscite scelte nel pannello
  MASTER a destra; con il ritorno CH7/CH8 attivo non ha uscite USB.
- **MONITOR 1-4**: ogni striscia è la mandata pre-fader di un ingresso verso
  quel monitor (indipendente dai fader del Master).

**MATRICE** mostra tutti gli ingressi verso i 4 monitor insieme. A destra:
nome, uscite L/R, MONO, MUTE, fader generale, meter e preset
(`Profiles/Monitor/`). Con il solo L-8 le uscite disponibili sono USB1-2
(canale 7 del mixer) e USB3-4 (canale 8): quindi al massimo due monitor
stereo, da alzare nei MIX A/B/C del mixer. Se un monitor rimanda allo L-8 un
canale che contiene già la sua uscita (CH7, CH8 o MASTER) compare un avviso di
anello audio.

![Schema del ritorno su CH7 e CH8](docs/img/schema-ritorno.svg)

**RITORNO CH7 / CH8** (pannello a destra quando è scelto un monitor) prepara in un clic l'uso
dei MIX A/B/C come uscite elaborate dal PC: MONITOR 1 esce su USB 1-2 e torna
nel canale 7, MONITOR 2 su USB 3-4 e torna nel canale 8. Da questi due monitor
vengono tolti MASTER, CH7 e CH8 (anello), gli ingressi CH1-CH6 partono a -6 dB
se il monitor non ne mandava ancora nessuno, e il Master del software e gli
altri monitor lasciano le uscite USB 1-4. Sullo L-8 poi alzi CH7 o CH8 nei
MIX A, B o C che vuoi usare, abbassi gli altri canali in quei mix e tieni giù
CH7 e CH8 nel MASTER. Limiti: due mix diversi al massimo, ingressi fisici 7 e
8 non utilizzabili, qualche millisecondo di latenza (buffer piccolo con ASIO
su Windows, JACK/PipeWire su Linux).

**EQUALIZER**: per ogni monitor HPF, low shelf, 8 bande peak, high shelf,
LPF e 8 notch, con BYPASS. Il grafico mostra lo spettro dell'uscita, la curva
dell'EQ (scala blu) e le bande accese. I valori si scrivono nella tabella o
si cambiano sul grafico (trascina un punto = frequenza e guadagno, rotella =
Q, doppio clic = ON/OFF); le variazioni sono graduali, quindi non producono click.

**ANTI-LARSEN** (in alto a destra nell'EQUALIZER): in *Assistito* le
frequenze sospette compaiono in rosso sul grafico e sotto di esso, con un
pulsante che applica il notch; in *Automatico* i notch vengono creati e
approfonditi da soli, entro *Notch auto* e *Att. max*. Il rilevatore esclude
le frequenze che si spostano, che si spengono o che fanno parte di una serie
armonica (note musicali), ma **non garantisce l'assenza di Larsen**.

Il rilevatore guarda sia le 4 uscite monitor sia **gli ingressi** (microfoni,
MASTER L/R dello L-8). I filtri del programma agiscono **solo su ciò che esce
dal PC** (MONITOR 1/2 rimandati sui canali 7/8 dello L-8 con RITORNO CH7/CH8):
se la cassa suona il MASTER o un MIX A/B/C fatto dai fader dello L-8, il
fischio non passa dal PC e nessun notch può fermarlo. In quel caso sotto il
grafico compare "CHx … Hz: fuori dal PC" e la barra di stato dice quale
canale abbassare sullo L-8. "Senza uscita: EQ inattivo" avvisa che l'uscita
scelta non è assegnata a nessuna uscita USB.

### Effetti per strumento (EFFECTS)

Ogni ingresso fisico ha una catena di effetti d'insert, pensata per il
violino elettrico con pickup piezo (es. Yamaha YEV-104) ma valida per
qualsiasi strumento mono. Ordine fisso:

| Blocco | Cosa fa |
|---|---|
| COMPRESSORE | soglia, rapporto, attacco, rilascio, guadagno |
| CORPO ACUSTICO | risonanze della cassa armonica (modelli Violino, Violino scuro, Viola, Brillante: modi A0, B1-, B1+, bridge hill), misura del corpo, durata delle risonanze, correzione del piezo |
| DRIVE | Valvola (asimmetrica: armoniche pari, calda), Overdrive, Fuzz; tono, mix parallelo, livello. Anti-aliasing ADAA |
| TONO | taglio dei bassi, calore (250 Hz), presenza (2,5 kHz), aria (8 kHz) |
| CHORUS | due voci modulate |
| DELAY | fino a 1,5 s, ripetizioni filtrate |
| RIVERBERO | Freeverb mono con pre-delay |

Solo filtri IIR e linee di ritardo: **latenza zero**. Parametri inseguiti in
30 ms e accensioni con dissolvenza di 20 ms (niente click, anche al cambio
di scena). Il segnale elaborato va al Master e ai monitor; meter di
ingresso, SPECTRUM, anti-Larsen e registrazione restano sul segnale diretto.
Otto preset pronti per il violino e preset personalizzati (menu **Miei
preset**: nuovo con nome e descrizione propri, aggiorna, rinomina, elimina)
in `Profiles/Effetti/`; le catene sono salvate in `mixer.json`, nei profili e
nelle scene. Procedura: [manuale, punto 11](docs/MANUALE_PROCEDURE.md#11-dare-al-violino-elettrico-il-suono-di-uno-acustico-effects).

### Registrazione (RECORDING)

**REC** avvia la registrazione delle tracce scelte (ingressi, Mix Master,
mix monitor, basi, click) in WAV 16/24/32 bit o 32 bit float; **PAUSA** e
**STOP** agiscono su tutte le tracce insieme, sullo stesso campione. Ogni
sessione è una cartella `Recordings/Nome/` con `Audio/`, `Preset/`,
`Configurazione/` e `InfoSessione.json`. La schermata mostra MB al minuto,
spazio libero e autonomia stimata; se il disco non tiene il passo i campioni
persi vengono contati e mostrati (le tracce restano allineate).

**Riascolto:** fermata la registrazione, le tracce compaiono nella linea del
tempo e si ascoltano da qualsiasi punto, sulle uscite scelte in **Ascolto su**
(sullo L-8 USB 1-2 rientra in CH7). Di partenza si sentono gli strumenti e non
i mix; ON/OFF e volume di ogni traccia sono a sinistra della corsia. La
registrazione sta in `Recordings/Da salvare/` finché non si preme **SALVA**
(spostata in `Recordings/Nome/`) o **SCARTA** (eliminata).

**Sovraincisione:** con **OVERDUB** acceso e almeno un ingresso in rosso, REC
riproduce la registrazione dal punto della testina e registra gli ingressi
scelti su tracce nuove. Il file nuovo comincia dal punto di partenza, scritto in
`InfoSessione.json` (`offsetFrames`, in campioni): per usarlo in un altro
programma va messo in quella posizione. A differenza del punch-in dello L-8 le
tracce esistenti non vengono mai sovrascritte. Procedura:
[manuale, punto 20](docs/MANUALE_PROCEDURE.md#20-riascoltare-e-suonare-sopra-una-registrazione-overdub).

Accanto a OVERDUB c'è il **METRONOMO** (BPM, TAP, metrica, conteggio prima di
REC, volume, accento, primo battito): batte con il riascolto e con la
registrazione, sulle stesse uscite, e non entra nelle tracce. La **X** nella
corsia elimina una sola sovraincisione, **TOGLI ULTIMA** l'ultima.

**Backup continuo:** ogni 2 secondi le intestazioni dei WAV vengono
aggiornate e i dati passati al sistema operativo, quindi i file restano
leggibili anche durante la registrazione. Se il programma si chiude di colpo
(crash, processo terminato), al riavvio le sessioni rimaste aperte vengono
riparate e un messaggio elenca cosa è stato recuperato (al massimo gli ultimi
2 secondi persi; `InfoSessione.json` riporta `"recovered": true`). Un
blackout del PC può far perdere anche ciò che il sistema operativo non aveva
ancora scritto su disco.

### Chiusura e riduzione a icona

La finestra ha la barra del titolo di sistema e si riduce a icona, si
ingrandisce, si ridimensiona trascinando i bordi (minimo 1024x600) e si
chiude come ogni applicazione. All'avvio viene adattata all'area utile dello
schermo; se `ui.width`/`ui.height` occupano tutto lo schermo parte
ingrandita. Quando si smette di trascinare il bordo (o si ingrandisce e si
ripristina la finestra) le schermate vengono ridisegnate per la nuova misura,
come se il programma fosse partito così: strisce del mixer alte quanto la
finestra, grafici e meter che occupano lo spazio, pulsanti della misura
giusta e testi ridotti quando la finestra è stretta. Valori, selezioni, testi
scritti e stato dei pulsanti restano quelli di prima. Posizione, misura e
finestra ingrandita vengono ricordate alla chiusura in `config/finestra.json`
(cancellalo per tornare alla misura di `ui.width`/`ui.height`).
Ridotta a icona, audio e registrazione continuano. La X (o
Alt+F4) chiede conferma; con una registrazione in corso propone **Salva e
chiudi**, che ferma e completa i file prima di uscire; con un profilo
modificato e il salvataggio automatico spento chiede se salvarlo. Esc non
chiude più il programma.

Se alla chiusura un driver audio o un thread non risponde entro 6 secondi, il
programma termina comunque (non resta in background) e annota in
`config/chiusura.log` la fase in cui si era bloccato.

### Basi e click (BACKING TRACK)

**BASE STEREO**: un file WAV, AIFF, FLAC, MP3 o OGG (mono o stereo).
**MULTITRACCIA**: più file che partono insieme, sincronizzati al campione
(fino a 8 canali in tutto: ogni file mono occupa una TRACCIA, ogni stereo due).
Per entrambi: PLAY/PAUSA, STOP (torna all'inizio), |< , clic sulla forma
d'onda per spostarsi, punti di **Inizio** e **Fine** (pulsanti *qui* = posizione
attuale) e **LOOP**. I file con frequenza diversa da quella del motore vengono
ricampionati (interpolazione cubica).
Le basi e il click sono canali del mixer (BASE L/R, TRACCIA 1-8, CLICK, in
azzurro): volume, pan e invio a ciascun monitor si regolano nel MIXER
(vista MASTER e viste MONITOR 1-4). Il **CLICK** (BPM, TAP, metrica, accento, volume) segue la
posizione della base, quindi resta a tempo anche dopo spostamenti e loop,
oppure gira da solo; parte in MUTE nel Master, così si sente solo in cuffia.
Le basi caricate (file, punti, loop) si salvano nel profilo del brano.

### Profili, scene e scalette (SONG PROFILES, SCENES, SETLIST)

Un **profilo** memorizza tutto il brano: canali e Master, monitor, routing,
EQ e notch, basi (file, inizio, fine, loop), click, FFT, anti-Larsen e
impostazioni di registrazione. In SONG PROFILES: **CARICA** (o doppio clic),
**SALVA**, **NUOVO** (dallo stato attuale), **SALVA CON NOME**, **DUPLICA**,
**RINOMINA**, **ELIMINA** (il file va in `Backup/`, recuperabile),
**ESPORTA** (cartella con profilo e basi copiate in `Audio/`), **IMPORTA** e
**LOCK** (nessun salvataggio, rinomina o eliminazione). Ogni salvataggio
lascia una copia del file precedente in `Profiles/Songs/Backup/` (ultime 20
per brano). Con il **salvataggio automatico** il profilo modificato si salva
da solo dopo l'intervallo scelto, cambiando brano e in chiusura; senza, al
cambio di brano viene chiesto. **Transizione** (50, 100, 250, 500 ms): durata
del passaggio dei volumi al cambio di scena o di brano. **Base in AUTOPLAY**:
la base del brano parte da sola quando il brano viene richiamato (di norma no).

Le **scene** (SCENES) sono parti del brano (intro, strofa, ritornello...):
NUOVA memorizza lo stato attuale, AGGIORNA lo sostituisce, RICHIAMA (o i
pulsanti grandi, o SCENA PRECEDENTE/SUCCESSIVA) lo applica con la transizione.
Una scena ricorda mixer, monitor, routing, EQ, click e punti delle basi; i file
delle basi sono del brano. Le scene si salvano nel profilo.

Le **scalette** (SETLIST) elencano i profili per nome, senza copiarli: la
stessa canzone può stare in più scalette. NEXT/PREV SONG, CARICA e doppio clic
richiamano un brano; il **brano successivo viene precaricato** (basi aperte e
già in coda) mentre suona quello attuale, senza toccare l'audio in corso.
ESPORTA PROGETTO copia scaletta, profili e basi in una cartella.

### LIVE

Schermata per il concerto: brano attuale e successivo (con lo stato del
precarico), scena, stato e tempo della base, click, registrazione, uscite dei
4 monitor, meter del Master e dei monitor. Pulsanti grandi PREV SONG,
NEXT SONG, LOAD, PLAY/PAUSA, STOP, RESTART, PREV/NEXT SCENE, anche da
tastiera: **PagGiù/PagSu** brano, **Invio** LOAD, **Spazio** PLAY/PAUSA,
**Fine** STOP, **Home** RESTART, **frecce giù/su** scena.

Al cambio di brano le basi nuove entrano dallo slot di riserva del motore e
quelle vecchie si dissolvono nella durata della transizione (poi restano in
pausa): niente click né interruzioni; mixer e monitor cambiano con rampe della
stessa durata. Gli EQ passano gradualmente con il loro inseguimento interno
(qualche decina di ms), non con la durata scelta.

### Aggiornamenti

In SETTINGS, riquadro **AGGIORNAMENTI**: **Verifica ora** confronta il commit
con cui è stato compilato il programma con lo stesso branch su GitHub (se il
branch non c'è più, con `main`) e la versione con l'ultima release, e mostra
l'elenco delle novità. Con **Controlla all'avvio** la verifica parte da sola
pochi secondi dopo l'apertura e avvisa nella barra di stato solo se c'è
qualcosa di nuovo.

**Aggiorna** fa tutto da solo, su Windows e su Linux:

1. `git pull --ff-only` nella cartella dei sorgenti (se ci sono modifiche
   locali in conflitto git si ferma e il messaggio lo dice);
2. `cmake --build <cartella di compilazione> --target ZoomL8Advanced`, a
   bassa priorità, così l'audio continua. Su Windows l'eseguibile in uso viene
   rinominato in `ZoomL8Advanced.exe.old` (Windows non lo lascia sovrascrivere)
   e ripristinato se la compilazione fallisce; il `.old` si cancella al
   riavvio successivo. Un programma installato su Linux con `install.sh`
   viene anche reinstallato nella stessa cartella (es. `~/.local`);
3. alla fine chiede **Riavvia ora / Più tardi**. Con una registrazione in
   corso il riavvio è rimandato.

Il programma installato con l'installer per Windows non ha i sorgenti: al posto
di **Aggiorna** c'è **Scarica**, che apre la pagina delle Releases.

Con **e installa da solo** (attivo di serie) la verifica all'avvio, se trova
novità su GitHub, scarica e compila senza chiedere; il riavvio resta sempre
una scelta tua. L'uscita di git e CMake finisce in `config/aggiornamento.log`.
Il programma usa lo stesso CMake e la stessa configurazione (Debug/Release)
con cui è stato compilato: la cartella di compilazione deve esistere ancora.
Servono Internet, `git` e `curl` (incluso in Windows 10/11). Commit e branch
vengono letti a ogni compilazione da `cmake/GitInfo.cmake`.

### Analizzatori (SPECTRUM)

Ogni ingresso ha il suo analizzatore: **ON** attiva o spegne l'analisi del
canale, **FRZ** congela il grafico, **HOLD** mostra la linea gialla dei picchi.
Passando con il **mouse** sul grafico si leggono la frequenza sotto il
puntatore, la nota musicale più vicina (con lo scarto in cent), il livello
medio e quello di picco; un clic lascia un **segnaposto** tratteggiato su quella
frequenza, il clic destro lo toglie. Lo stesso vale nel grafico di EQUALIZER
(fuori dalle bande, che restano trascinabili).
In alto si scelgono la dimensione della FFT (1024–8192 campioni), la media
temporale e il tempo di tenuta dei picchi; **Vista** mostra tutti gli ingressi
o uno solo a tutto schermo. Le FFT vengono calcolate su un thread separato:
il callback audio copia soltanto i campioni.

### Secondo monitor (SCHERMO 2)

Una finestra fissa sul secondo schermo, accanto alla finestra principale:
mostra sempre stato del concerto e orologio, meter di MASTER, MONITOR 1-4 e
ingressi, spettro e spettrogramma del Master, qualunque scheda sia aperta
nella finestra principale. In **SCHERMO 2** si sceglie lo schermo
(*Automatico* = uno diverso da quello della finestra principale), il tutto
schermo e i pannelli; la finestra si riapre da sola all'avvio. Doppio clic =
schermo intero sì/no; la X la chiude (anche per i prossimi avvii).

**Elaborazione GPU**: con la casella attiva spettro e spettrogramma sono
disegnati dalla scheda video (OpenGL): lo spettrogramma è una texture ad anello
in cui si carica solo la riga nuova, e scala, filtro e sfumature li fa la GPU.
Il riquadro STATO mostra la scheda video usata. L'elaborazione audio resta
sulla CPU: mandare ogni buffer alla GPU e ritorno aggiungerebbe latenza.
Con una FLTK esterna compilata senza OpenGL (`FLTK_BUILD_GL=OFF`) il programma
si compila lo stesso e usa il disegno normale.

## Diagnostica dello Zoom L-8 (`zl8_diag`)

Lo strumento verifica sul mixer reale le ipotesi del piano (canali, frequenze,
latenza, driver) e scrive `zl8_diag_report.json`.

```
zl8_diag --list                         elenca API e dispositivi
zl8_diag                                diagnosi completa (10 s di misura livelli)
zl8_diag --api asio --rate 48000 --buffer 128 --latency 1 1
zl8_diag --demo                         prova senza mixer
```

Procedura consigliata con lo L-8 collegato (in modalità Audio I/F "PC/Mac" su
Windows, "iOS" su Linux):
1. `zl8_diag --list` e controlla che il dispositivo sia marcato `<-- Zoom L-8`.
2. Avvia `zl8_diag --seconds 30` e, durante la misura, manda un segnale a un
   ingresso alla volta (CH1, CH2, ...): la tabella finale mostra su quale
   canale USB arriva ciascuno.
3. Sul mixer imposta INPUT SEL del canale 7 su USB, alza i fader di CH7 e
   MASTER, abbassa gli altri canali, poi `zl8_diag --latency 1 1`
   (impulso su USB1, ascolto su MASTER L).
4. Ripeti a 44100 Hz (`--rate 44100`) e con buffer diversi.

## Struttura

```
ZoomL8Advanced/
├── CMakeLists.txt          build, dipendenze, test
├── CMakePresets.json       preset Windows (VS 2022) e Linux (Ninja)
├── README.md
├── CHANGELOG.md            novità di ogni versione
├── packaging/linux/        installazione, disinstallazione, pacchetto precompilato
├── packaging/windows/      installer (Inno Setup), icona, prova automatica
├── docs/PIANO_DI_LAVORO.md piano a fasi, ipotesi da verificare sullo L-8
├── docs/MANUALE_PROCEDURE.md procedure d'uso passo per passo
├── docs/img/  docs/esempi/ immagini della documentazione, spartito di prova
├── cmake/GitInfo.cmake     commit e branch letti a ogni compilazione
├── ui/                     pannelli FLUID (ZoomL8Panels.fl e file generati)
├── web/                    pagine per telefono (remote.html) e direttore (direttore.html)
├── include/
│   ├── AudioApp.h          nucleo: config, modello, motore, DSP (senza GUI)
│   └── GuiApp.h            GUI FLTK
├── src/
│   ├── main.cpp            avvio, argomenti, caricamento configurazione
│   ├── MixerModel.cpp      configurazione JSON, cartelle dati, mixer, profili, scene, scalette
│   ├── AudioEngine.cpp     motore audio, DEMO, meter, limiter, latenza
│   ├── DSPProcessor.cpp    FFT, EQ, anti-Larsen, click
│   ├── EffectsProcessor.cpp effetti d'insert (corpo acustico, drive, riverbero...)
│   ├── ScoreFollower.cpp   spartito MusicXML che segue l'esecuzione
│   ├── Tuner.cpp           accordatore (altezza con il metodo di McLeod)
│   ├── SdCard.cpp          scheda SD dello L-8: progetti, intestazioni WAV, copia
│   ├── RecordingEngine.cpp registrazione, lettura basi
│   ├── RemoteServer.cpp    server web per telefono e direttore (REMOTE)
│   ├── SecondScreen.cpp    finestra del secondo monitor e grafica GPU
│   ├── ZoomL8Device.cpp    dispositivi audio, riconoscimento L-8, nomi canali
│   ├── DiagTool.cpp        strumento diagnostico zl8_diag
│   ├── MainWindow.cpp      finestra e schermate
│   └── CustomWidgets.cpp   tema e controlli stile L-8
├── tests/test_main.cpp     test funzionali (CTest); tests/data: file audio di prova
│   (test_effects.cpp, test_remote.cpp, test_update.cpp, test_score.cpp, test_tuner.cpp,
│   test_sdcard.cpp)
├── config/default.json
├── Profiles/  Setlists/  Recordings/
```

La struttura parte da quella delle specifiche. In più ci sono
`include/GuiApp.h` (tiene il motore audio indipendente dalla GUI),
`src/DiagTool.cpp` (strumento diagnostico separato dall'app), un file sorgente
per ogni funzione aggiunta dopo la Fase 10, `ui/`, `web/`, `packaging/`,
`cmake/`, `tests/`, `docs/` e `CMakePresets.json`.
