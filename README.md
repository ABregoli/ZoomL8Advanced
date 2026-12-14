# ZOOM L-8 ADVANCED – Professional Live Audio System

Applicazione desktop C++20 / FLTK (Windows 10/11 e Linux, 64 bit) per usare il
computer come centro di controllo audio dal vivo insieme al mixer
Zoom LiveTrak L-8: mixer virtuale, 4 mix monitor indipendenti, EQ e
anti-Larsen, registrazione multitraccia, basi musicali, profili, scene e scalette.

> **Stato attuale: Fase 1 completata** (struttura, build multipiattaforma,
> configurazione JSON versionata, finestra principale con le 11 schermate).
> Nessuna funzione audio è ancora attiva: ogni schermata indica in quale fase
> diventerà operativa. Piano completo e limiti hardware in
> [docs/PIANO_DI_LAVORO.md](docs/PIANO_DI_LAVORO.md).

## Requisiti

| | Windows | Linux |
|---|---|---|
| Compilatore | Visual Studio 2022 (MSVC 17.x, workload "Sviluppo di applicazioni desktop C++") | GCC ≥ 11 o Clang ≥ 14 |
| CMake | ≥ 3.24 (incluso in VS 2022) | ≥ 3.24 |
| Altro | Git (per scaricare le dipendenze) | Git, Ninja, pacchetti di sviluppo X11 (vedi sotto) |

Le dipendenze della Fase 1 (FLTK 1.4.5 e nlohmann/json 3.12) vengono scaricate
e compilate automaticamente da CMake al primo avvio (serve connessione Internet).

Pacchetti Linux (Debian/Ubuntu):

```bash
sudo apt install build-essential cmake ninja-build git \
  libx11-dev libxext-dev libxft-dev libxinerama-dev libxcursor-dev \
  libxfixes-dev libxrender-dev libfontconfig1-dev
```

## Compilazione

**Visual Studio 2022:** *File → Apri → Cartella* e selezionare `ZoomL8Advanced`.
VS legge `CMakePresets.json`: scegliere la configurazione
"Windows x64 (Visual Studio 2022)", poi *Compila tutto* e avviare
`ZoomL8Advanced.exe`. I test sono in *Esplora test*.

**Riga di comando (Windows o Linux):**

```bash
cmake --preset windows-msvc        # oppure: cmake --preset linux-release
cmake --build --preset windows-release   # oppure: linux-release
ctest --preset windows-release           # oppure: linux-release
```

## Avvio

```
ZoomL8Advanced                 interfaccia grafica
ZoomL8Advanced --demo          forza la modalità DEMO (nessun mixer collegato)
ZoomL8Advanced --config FILE   usa un file di configurazione specifico
ZoomL8Advanced --check         verifica configurazione e cartelle, poi esce
ZoomL8Advanced --version
```

All'avvio il programma cerca `config/default.json` accanto all'eseguibile
(la build lo copia automaticamente). Le impostazioni dell'utente andranno in
`config/user.json`, che ha la precedenza; un file corrotto viene ignorato con
un avviso e si ripiega su `default.json`. Le cartelle `Profiles/`, `Setlists/`
e `Recordings/` vengono create se mancano.

## Struttura

```
ZoomL8Advanced/
├── CMakeLists.txt          build, dipendenze, test
├── CMakePresets.json       preset Windows (VS 2022) e Linux (Ninja)
├── README.md
├── docs/PIANO_DI_LAVORO.md piano a fasi, ipotesi da verificare sullo L-8
├── include/
│   ├── AudioApp.h          nucleo: config, modello, motore, DSP (senza GUI)
│   └── GuiApp.h            GUI FLTK
├── src/
│   ├── main.cpp            avvio, argomenti, caricamento configurazione
│   ├── MixerModel.cpp      configurazione JSON, cartelle; poi mixer/profili/scene
│   ├── AudioEngine.cpp     (Fase 2) motore audio
│   ├── DSPProcessor.cpp    (Fase 4-6) FFT, EQ, anti-Larsen
│   ├── RecordingEngine.cpp (Fase 7) registrazione
│   ├── ZoomL8Device.cpp    (Fase 2) rilevamento e gestione L-8
│   ├── MainWindow.cpp      finestra e schermate
│   └── CustomWidgets.cpp   tema e controlli stile L-8
├── tests/test_main.cpp     test funzionali (CTest)
├── config/default.json
├── Profiles/  Setlists/  Recordings/
```

Rispetto alla struttura indicata nelle specifiche sono stati aggiunti solo
`include/GuiApp.h` (per tenere il motore audio indipendente dalla GUI),
`tests/`, `docs/` e `CMakePresets.json`.
