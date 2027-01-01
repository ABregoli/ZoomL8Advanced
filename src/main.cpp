// ZOOM L-8 ADVANCED - punto di ingresso.
//
// Uso:
//   ZoomL8Advanced                 avvia l'interfaccia grafica
//   ZoomL8Advanced --demo          forza la modalità DEMO (sorgenti virtuali)
//   ZoomL8Advanced --hardware      forza la modalità hardware (Zoom L-8 o altra interfaccia)
//   ZoomL8Advanced --config FILE   usa un file di configurazione specifico
//   ZoomL8Advanced --check         verifica configurazione e cartelle, poi esce
//   ZoomL8Advanced --version
#include "AudioApp.h"
#include "GuiApp.h"

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_ask.H>
#include <FL/platform.H>

#include <cstring>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <thread>
#include <filesystem>
#include <iostream>
#include <vector>

namespace fs = std::filesystem;

#ifdef _WIN32
#include <windows.h>

namespace {
/**
 * @brief Collega il programma al terminale da cui è stato avviato.
 *
 * Il programma del pacchetto non ha una console propria: se è avviato da un terminale i messaggi
 * (--version, --check, errori) vanno in quel terminale.
 */
void attachTerminal()
{
    const HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    if(h != nullptr && h != INVALID_HANDLE_VALUE){
        return;  // console propria o uscita rediretta
    }
    if(!AttachConsole(ATTACH_PARENT_PROCESS)){
        return;
    }
    std::FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);
    freopen_s(&f, "CONOUT$", "w", stderr);
    std::cout.clear();
    std::cerr.clear();
}

/**
 * @brief Chiede a Windows la barra del titolo scura, come il resto della finestra.
 *
 * Funzione cercata in dwmapi.dll mentre il programma gira: nessuna libreria in più da collegare, e
 * sui Windows che non la conoscono la barra resta chiara.
 * @param win Finestra già visibile.
 */
void useDarkTitleBar(const Fl_Window* win)
{
    const HMODULE dwm = LoadLibraryExW(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(dwm == nullptr){
        return;
    }
    using SetAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    const auto setAttribute =
        reinterpret_cast<SetAttribute>(reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")));
    if(setAttribute != nullptr){
        constexpr DWORD kUseImmersiveDarkMode = 20;
        const BOOL dark = TRUE;
        setAttribute(fl_win32_xid(win), kUseImmersiveDarkMode, &dark, sizeof dark);
    }
    FreeLibrary(dwm);
}
}  // namespace
#endif

/**
 * @brief Punto di ingresso dell'applicazione.
 * @param argc Numero di argomenti.
 * @param argv Argomenti della riga di comando.
 * @return Codice di uscita del programma.
 */
int main(int argc, char** argv)
{
#ifdef _WIN32
    attachTerminal();
#endif
    bool checkOnly = false;
    bool forceDemo = false;
    bool forceHardware = false;
    fs::path configFile;
    // Argomenti da passare a FLTK (-display, -geometry, -name, -scheme...).
    std::vector<char*> fltkArgs{argv[0]};

    for(int i = 1; i < argc; ++i){
        if(!std::strcmp(argv[i], "--version")){
            std::cout << zl8::kAppName << " " << ZL8_VERSION_STRING << "\n";
            return 0;
        }
        else if(!std::strcmp(argv[i], "--check")){
            checkOnly = true;
        }
        else if(!std::strcmp(argv[i], "--demo")){
            forceDemo = true;
        }
        else if(!std::strcmp(argv[i], "--hardware")){
            forceHardware = true;
        }
        else if(!std::strcmp(argv[i], "--config") && i + 1 < argc){
            configFile = argv[++i];
        }
        else if(!std::strcmp(argv[i], "--help") || !std::strcmp(argv[i], "-h")){
            std::cout << "Uso: ZoomL8Advanced [--demo | --hardware] [--config FILE] [--check] [--version]\n";
            return 0;
        }
        else if(!std::strcmp(argv[i], "-demo") || !std::strcmp(argv[i], "-hardware") ||
                !std::strcmp(argv[i], "-config") || !std::strcmp(argv[i], "-check") ||
                !std::strcmp(argv[i], "-version") || !std::strcmp(argv[i], "-help")){
            // Opzione del programma scritta con un solo trattino: non la si passa a FLTK.
            std::cerr << "Avviso: " << argv[i] << " ignorato, usa -" << argv[i] << "\n";
            if(!std::strcmp(argv[i], "-config") && i + 1 < argc){
                ++i;
            }
        }
        else if(int j = i; argv[i][0] == '-' && argv[i][1] != '-' && Fl::arg(argc, argv, j) > 0){
            // Opzione FLTK/X11 riconosciuta da FLTK stesso: si passano solo gli
            // argomenti che consuma (il valore solo per le opzioni che ne hanno uno).
            for(; i < j; ++i){
                fltkArgs.push_back(argv[i]);
            }
            --i;
        }
        else{
            std::cerr << "Avviso: argomento sconosciuto ignorato: " << argv[i] << "\n";
        }
    }
    if(forceDemo && forceHardware){
        std::cerr << "Errore: --demo e --hardware sono alternativi, usane uno solo\n";
        return 2;
    }

    // 1. Cartella dati e configurazione.
    zl8::AppPaths paths;
    std::string err;
    const fs::path root = zl8::findDataRoot(argc > 0 ? fs::path(argv[0]) : fs::path());
    zl8::AppConfig cfg;
    if(!zl8::prepareAppPaths(root, cfg, paths, err)){
        std::cerr << "Errore: " << err << "\n";
        return 1;
    }
    // Impostazioni salvate / in uso: chiusura non regolare all'ultimo avvio?
    const fs::path cfgDir = root / "config";
    const bool settingsSession = configFile.empty() && !checkOnly;
    if(settingsSession){
        if(zl8::settingsSessionInterrupted(cfgDir) && zl8::interruptedSessionHasChanges(cfgDir)){
            fl_message_title("ZOOM L-8 ADVANCED");
            const int c = fl_choice("Il programma non è stato chiuso correttamente e ci sono impostazioni "
                                    "modificate ma non salvate.\n\nQuali impostazioni vuoi usare?",
                                    "Recupera le modifiche", "Ultime salvate", nullptr);
            if(c == 1){
                zl8::revertSettings(cfgDir);
            }
            else{
                zl8::recoverSettings(cfgDir);
            }
        }
        zl8::beginSettingsSession(cfgDir);
    }
    zl8::ConfigResult res;
    if(!configFile.empty()){
        res = zl8::loadConfig(configFile, cfg);
        if(!res.ok){
            std::cerr << "Errore configurazione: " << res.error << "\n";
            return 1;
        }
    }
    else{
        res = zl8::loadEffectiveConfig(paths, cfg);
    }
    for(const auto& w : res.warnings){
        std::cerr << "Avviso: " << w << "\n";
    }
    if(forceDemo){
        cfg.audio.demoMode = true;
    }
    if(forceHardware){
        cfg.audio.demoMode = false;
    }

    // Le cartelle possono essere state personalizzate nella configurazione.
    if(!zl8::prepareAppPaths(root, cfg, paths, err)){
        std::cerr << "Errore: " << err << "\n";
        return 1;
    }

    if(checkOnly){
        std::cout << "Radice dati : " << paths.root.string() << "\n"
                  << "Profili     : " << paths.profiles.string() << "\n"
                  << "Scalette    : " << paths.setlists.string() << "\n"
                  << "Registraz.  : " << paths.recordings.string() << "\n"
                  << "Audio       : api=" << cfg.audio.api << " " << cfg.audio.sampleRate << " Hz buffer "
                  << cfg.audio.bufferFrames << (cfg.audio.demoMode ? " (DEMO)" : "") << "\n"
                  << "Configurazione OK\n";
        return 0;
    }

    // Eseguibile della versione precedente lasciato da un aggiornamento (Windows).
    const fs::path exePath = zl8::currentExecutable();
    zl8::removeOldExecutable(exePath);

    // 2. Motore audio (indipendente dalla GUI) e interfaccia grafica.
    zl8::AudioEngine engine;
    zl8::gui::applyL8Theme();
    fl_close = "OK";  // pulsante dei messaggi informativi (default inglese "Close")
    Fl::visual(FL_DOUBLE | FL_INDEX);
#ifdef _WIN32
    // Icona 101 dell'eseguibile (packaging/windows/risorse.rc.in) per tutte le finestre.
    auto icon = [](int metric) {
        const int px = GetSystemMetrics(metric);
        return static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(101), IMAGE_ICON, px, px, LR_DEFAULTCOLOR));
    };
    Fl_Window::default_icons(icon(SM_CXICON), icon(SM_CXSMICON));
#endif
    // La finestra deve stare nell'area di lavoro dello schermo (esclusa la barra
    // delle applicazioni) con la sua barra del titolo: con 1920x1080 su uno
    // schermo 1920x1080 la barra del titolo finiva fuori dallo schermo e non si
    // poteva più spostare, ridurre a icona o ridimensionare la finestra.
    // La dimensione si calcola PRIMA di costruire la finestra: le schermate
    // vengono disegnate direttamente a quella misura (costruite a 1920x1080 e poi
    // ridotte, su schermi piccoli o con scala del desktop i testi si sovrapponevano).
    bool startMaximized = false;
    bool userGeometry = false;
    for(char* a : fltkArgs){
        if(a && (std::string(a) == "-geometry" || std::string(a) == "-g")){
            userGeometry = true;
        }
    }
    int sx = 0, sy = 0, sw = 0, sh = 0;
    int ww = cfg.ui.width, wh = cfg.ui.height;
    // Posizione e misura dell'ultima chiusura (config/finestra.json).
    zl8::gui::WindowGeometry last;
    const bool haveLast = !userGeometry && zl8::gui::loadWindowGeometry(paths.root / "config" / "finestra.json", last);
    if(!userGeometry){
        fl_open_display();
        if(haveLast){
            // Lo schermo su cui era la finestra (se c'è ancora), altrimenti il principale.
            const int n = Fl::screen_num(last.x + last.w / 2, last.y + 20);
            Fl::screen_work_area(sx, sy, sw, sh, n);
            ww = last.w;
            wh = last.h;
        }
        else{
            Fl::screen_work_area(sx, sy, sw, sh);
        }
        constexpr int kFrameW = 16, kFrameH = 48;  // bordi e barra del titolo (stima)
        if(sw > 0 && sh > 0){
            const int maxW = std::max(640, sw - kFrameW), maxH = std::max(480, sh - kFrameH);
            startMaximized = (haveLast && last.maximized) || ww >= maxW || wh >= maxH;
            ww = std::min(ww, maxW);
            wh = std::min(wh, maxH);
        }
    }
    auto* win = new zl8::gui::MainWindow(cfg, paths, engine, ww, wh);
    if(!userGeometry && sw > 0 && sh > 0){
        constexpr int kFrameH = 48;
        win->size_range(std::min(1024, ww), std::min(600, wh));
        const bool lastFits = haveLast && last.x >= sx && last.y >= sy && last.x + ww <= sx + sw && last.y + wh <= sy + sh;
        if(lastFits){
            win->position(last.x, last.y);
        }
        else{
            win->position(sx + (sw - ww) / 2, sy + std::max(kFrameH - 8, (sh - wh) / 2));
        }
    }
    // FLTK interpreta le sue opzioni standard (es. -display, -geometry).
    win->show(static_cast<int>(fltkArgs.size()), fltkArgs.data());
#ifdef _WIN32
    useDarkTitleBar(win);
#endif
    // Dimensione di partenza pari allo schermo: finestra ingrandita (con barra
    // del titolo, pulsanti riduci/ripristina/chiudi e bordi ridimensionabili).
    if(startMaximized){
        win->maximize();
    }
    win->startEngine();  // DEMO o hardware secondo la configurazione
    // Ultima difesa: un errore imprevisto diventa un avviso invece di chiudere
    // il programma di colpo (il motore viene fermato in ogni caso).
    int rc = 0;
    for(;;){
        try{
            rc = Fl::run();
            break;
        }
        catch(const std::exception& e){
            fl_alert("Errore imprevisto: %s\n\nIl programma continua; se il problema si ripete, "
                     "salva il profilo e riavvia.",
                     e.what());
        }
    }
    // Chiusura sorvegliata: se un driver audio o un thread non risponde, il
    // processo non deve restare vivo in background senza finestra. Registrazione
    // e file sono già chiusi dalla conferma di uscita; dopo kExitGuardSec si
    // annota la fase bloccata in config/chiusura.log e si termina comunque.
    static std::atomic<bool> cleanupDone{false};
    const auto logFile = paths.root / "config" / "chiusura.log";
    std::thread([logFile] {
        constexpr int kExitGuardSec = 6;
        for(int i = 0; i < kExitGuardSec * 10 && !cleanupDone.load(); ++i){
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if(cleanupDone.load()){
            return;
        }
        if(std::FILE* f = std::fopen(logFile.string().c_str(), "a")){
            std::fprintf(f, "%s chiusura forzata dopo %d s, bloccata in: %s\n", zl8::localTimeIso().c_str(),
                         kExitGuardSec, zl8::shutdownStage());
            std::fclose(f);
        }
        std::_Exit(0);
    }).detach();
    const bool restart = win->restartRequested();
    const bool decided = win->settingsDecided();
    delete win;  // ferma il timer della GUI prima del motore
    engine.stop();
    // Chiusura regolare con la scelta fatta: nessun recupero al prossimo avvio.
    if(settingsSession && decided){
        zl8::endSettingsSession(cfgDir);
    }
    cleanupDone = true;
    // Aggiornamento compilato e riavvio chiesto: parte la nuova versione
    // (audio e server già chiusi, quindi dispositivo e porta sono liberi).
    if(restart){
        std::string why;
        if(!zl8::launchDetached(exePath, why)){
            std::cerr << "Riavvio non riuscito: " << why << "\n";
        }
    }
    return rc;
}
