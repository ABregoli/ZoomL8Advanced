// ZOOM L-8 ADVANCED - dichiarazioni del nucleo (nessuna dipendenza dalla GUI).
//
// Separazione logica (vedi docs/PIANO_DI_LAVORO.md):
//   Configurazione e modello  -> MixerModel.cpp      (Fase 1, 3, 9)
//   Dispositivi audio         -> ZoomL8Device.cpp    (Fase 2)
//   Modelli di mixer          -> MixerCatalog.cpp
//   Motore audio              -> AudioEngine.cpp     (Fase 2, 3, 5, 8)
//   DSP                       -> DSPProcessor.cpp    (Fase 4, 5, 6)
//   Effetti d'insert          -> EffectsProcessor.cpp
//   Registrazione             -> RecordingEngine.cpp (Fase 7)
//   Spartito che segue        -> ScoreFollower.cpp
//   Accordatore               -> Tuner.cpp
// Le classi delle fasi successive verranno dichiarate qui quando implementate.
#pragma once

#include <nlohmann/json_fwd.hpp>

#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace zl8 {

inline constexpr std::string_view kAppName = "ZOOM L-8 ADVANCED";
inline constexpr std::string_view kConfigFormat = "ZoomL8Advanced.Config";
inline constexpr int kConfigVersion = 1;

// Limiti delle impostazioni audio accettate dalla configurazione.
inline constexpr unsigned kMinBufferFrames = 32;
inline constexpr unsigned kMaxBufferFrames = 4096;
inline constexpr unsigned kSupportedSampleRates[] = {44100, 48000, 88200, 96000};

// ---------------------------------------------------------------------------
// Configurazione generale (config/default.json + config/user.json)
// ---------------------------------------------------------------------------
struct AudioSettings {
    std::string api = "auto";          // auto | wasapi | asio | alsa | pulse | jack
    std::string inputDevice;           // vuoto = predefinito / rilevamento L-8
    std::string outputDevice;
    unsigned sampleRate = 48000;       // L-8 via USB: solo 44100 o 48000
    unsigned bufferFrames = 256;       // potenza di 2, 32..4096
    bool demoMode = true;              // sorgenti virtuali, nessun hardware
    std::string mixerModel = "auto";   // auto | generic | id del catalogo (MixerProfile)
};

struct PathSettings {
    std::string profiles = "Profiles";
    std::string setlists = "Setlists";
    std::string recordings = "Recordings";
};

struct UiSettings {
    int width = 1920;
    int height = 1080;
    std::string startScreen = "MIXER";
};

// Fase 4: impostazioni comuni degli analizzatori FFT.
inline constexpr unsigned kFftSizes[] = {1024, 2048, 4096, 8192};
struct AnalyzerSettings {
    unsigned fftSize = 4096;       // 1024 | 2048 | 4096 | 8192
    float averagingMs = 300.0f;    // media temporale (0 = nessuna), 0..5000
    float peakHoldSec = 2.0f;      // tempo di tenuta dei picchi (0 = infinito), 0..60
};

// Fase 6: sistema anti-Larsen (rilevamento sulle uscite monitor).
enum class AntiLarsenMode { Off, Assist, Auto };
const char* antiLarsenModeName(AntiLarsenMode m);   // "off" | "assist" | "auto"
struct AntiLarsenSettings {
    AntiLarsenMode mode = AntiLarsenMode::Assist; // Assist: solo suggerimenti
    float sensitivity = 0.5f;      // 0 (prudente) .. 1 (sensibile)
    unsigned maxAutoFilters = 4;   // notch che la modalità automatica può creare per uscita, 1..8
    float maxCutDb = -12.0f;       // attenuazione massima dei notch automatici, -30..-3
};

// Fase 7: registrazione.
enum class SampleFormat { Pcm16, Pcm24, Pcm32, Float32 };
const char* sampleFormatName(SampleFormat f);              // "pcm16" | "pcm24" | "pcm32" | "float32"
bool sampleFormatFromName(std::string_view name, SampleFormat& out);
unsigned sampleFormatBits(SampleFormat f);
struct RecordingSettings {
    SampleFormat format = SampleFormat::Pcm24;
    bool inputs = true;     // ogni ingresso fisico (mono)
    bool master = true;     // Master stereo (dopo il fader, prima del limiter)
    bool monitors = false;  // i 4 mix monitor (stereo, dopo EQ e fader)
    bool backing = true;    // basi e singole tracce delle basi (Fase 8)
    bool click = false;     // click (Fase 8)
};

// Click / metronomo (Fase 8).
struct ClickSettings {
    bool enabled = false;
    float bpm = 120.0f;          // 30..300
    unsigned beatsPerBar = 4;    // 1..12
    bool accent = true;          // primo movimento più acuto e più forte
    float levelDb = -6.0f;       // -40..0 dBFS (prima del canale CLICK del mixer)
    bool followPlayer = true;    // battiti agganciati alla posizione della base
    float offsetSec = 0.0f;      // posizione del primo battito nella base (0..10 s)
};

// Profili e scalette (Fase 9): preferenze dal vivo.
struct LiveSettings {
    unsigned transitionMs = 100;    // 50, 100, 250 o 500 ms
    bool autosave = true;           // salva da solo il profilo modificato (se non bloccato)
    unsigned autosaveSec = 60;      // 15..600 s
    std::string lastProfile;        // riaperto all'avvio
    std::string lastSetlist;
};

// Verifica degli aggiornamenti su GitHub.
struct UpdateSettings {
    bool checkAtStartup = true;
    bool autoInstall = true;  // all'avvio: scarica, ricompila e propone il riavvio
    std::string repository;  // "proprietario/nome"; vuoto = quello da cui è stato compilato (git origin)
};

// Controllo remoto da telefono/tablet: web server nel programma.
struct RemoteSettings {
    bool enabled = false;           // avvia il server all'avvio
    unsigned port = 8080;           // 1024..65535
    std::string pin;                // 0 o 4..8 cifre; vuoto = nessun codice
};

// Secondo monitor: finestra fissa sul secondo schermo, accanto alla finestra
// principale, con meter, spettro e spettrogramma del Master e stato del concerto.
inline constexpr int kMaxScreens = 16;
struct SecondScreenSettings {
    bool enabled = false;      // finestra aperta (anche all'avvio)
    int screen = -1;           // schermo 0..kMaxScreens-1; -1 = automatico (uno diverso da quello principale)
    bool fullscreen = true;    // a tutto schermo sullo schermo scelto
    bool status = true;        // orologio, brano, scena, registrazione, base
    bool meters = true;        // meter di Master, monitor e ingressi
    bool spectrum = true;      // spettro del Master
    bool spectrogram = true;   // spettrogramma (cascata) del Master
    bool gpu = true;           // grafica disegnata dalla scheda video (OpenGL), se disponibile
};

struct AppConfig {
    int version = kConfigVersion;
    AudioSettings audio;
    PathSettings paths;
    UiSettings ui;
    AnalyzerSettings analyzer;
    AntiLarsenSettings antiLarsen;
    RecordingSettings recording;
    ClickSettings click;
    LiveSettings live;
    UpdateSettings updates;
    RemoteSettings remote;
    SecondScreenSettings secondScreen;
};

// Esito di un'operazione di caricamento/validazione: gli avvisi non bloccano,
// gli errori sì.
struct ConfigResult {
    bool ok = false;
    std::vector<std::string> warnings;
    std::string error;
};

// Legge un file JSON di configurazione. I campi mancanti prendono il valore
// predefinito, i valori fuori range vengono corretti e segnalati negli avvisi.
// Un file con versione più recente di kConfigVersion viene rifiutato.
ConfigResult loadConfig(const std::filesystem::path& file, AppConfig& out);

// Interpreta una stringa JSON (usato da loadConfig e dai test).
ConfigResult parseConfig(std::string_view jsonText, AppConfig& out);

// Serializza in JSON (con formato e versione) e scrive in modo atomico
// (file temporaneo + rename) per non lasciare file troncati.
bool saveConfig(const std::filesystem::path& file, const AppConfig& cfg, std::string& error);
std::string configToJson(const AppConfig& cfg);

// Corregge i valori non validi; restituisce l'elenco delle correzioni.
std::vector<std::string> sanitizeConfig(AppConfig& cfg);

// ---------------------------------------------------------------------------
// Cartelle dati dell'applicazione
// ---------------------------------------------------------------------------
struct AppPaths {
    std::filesystem::path root;          // cartella che contiene config/
    std::filesystem::path defaultConfig; // config/default.json (modello, sola lettura)
    std::filesystem::path userConfig;    // config/user.json (impostazioni utente)
    std::filesystem::path profiles;
    std::filesystem::path setlists;
    std::filesystem::path recordings;
};

// Cartella globale dei dati dell'utente, indipendente da dove sta il programma:
// Windows %APPDATA%\ZoomL8Advanced, Linux $XDG_DATA_HOME (o ~/.local/share)/
// ZoomL8Advanced, macOS ~/Library/Application Support/ZoomL8Advanced.
// La variabile ZL8_DATA_DIR la sostituisce. Vuota se non determinabile.
std::filesystem::path globalDataDir();

// Radice dei dati (config/, Profiles, Setlists, Recordings). Di norma la
// cartella globale: al primo avvio vi copia le impostazioni trovate accanto
// all'eseguibile (migrateUserData) e a ogni avvio vi aggiorna il modello
// default.json. Con un file "portable" accanto all'eseguibile, o se la cartella
// globale non è disponibile, resta la cartella del programma.
std::filesystem::path findDataRoot(const std::filesystem::path& executablePath);
std::filesystem::path findDataRoot(const std::filesystem::path& executablePath,
                                   const std::filesystem::path& globalDir);

// Copia in "to" le impostazioni di "from" (config/*.json tranne default.json,
// Profiles, Setlists) e vi sposta Recordings. Solo se "to" non ha ancora né
// user.json né mixer.json. Restituisce true se ha portato qualcosa.
bool migrateUserData(const std::filesystem::path& from, const std::filesystem::path& to,
                     std::vector<std::string>* log = nullptr);

// Impostazioni "salvate" e "in uso" (cartella config/). Durante l'uso
// user.json viene scritto subito e il mixer va in mixer.autosave.json; la
// versione salvata è user.salvato.json + mixer.json. Alla chiusura si sceglie:
// commitSettings (le modifiche diventano le salvate) o revertSettings (si torna
// alle ultime salvate). sessione.lock rimasto = chiusura non regolare.
void beginSettingsSession(const std::filesystem::path& cfgDir);
void endSettingsSession(const std::filesystem::path& cfgDir);
bool settingsSessionInterrupted(const std::filesystem::path& cfgDir);
bool interruptedSessionHasChanges(const std::filesystem::path& cfgDir);
bool userSettingsChanged(const std::filesystem::path& cfgDir);   // user.json diverso dal salvato
void commitUserSettings(const std::filesystem::path& cfgDir);    // user.json attuale = salvato
bool commitSettings(const std::filesystem::path& cfgDir, const std::string& mixerJson);  // vuoto = mixer invariato
void revertSettings(const std::filesystem::path& cfgDir);
bool recoverSettings(const std::filesystem::path& cfgDir);       // modifiche di una sessione interrotta -> salvate
bool autosaveMixer(const std::filesystem::path& cfgDir, const std::string& mixerJson);

// Calcola i percorsi (relativi alla radice se non assoluti) e crea le
// cartelle mancanti. Restituisce false se una cartella non può essere creata.
bool prepareAppPaths(const std::filesystem::path& root, const AppConfig& cfg,
                     AppPaths& out, std::string& error);

// Carica user.json se esiste, altrimenti default.json, altrimenti i valori
// predefiniti interni. Non fallisce mai: gli avvisi spiegano cosa è successo.
ConfigResult loadEffectiveConfig(const AppPaths& paths, AppConfig& out);

// ===========================================================================
// FASE 2 - Strutture real-time
// ===========================================================================

// Coda lock-free a singolo produttore / singolo consumatore. La memoria viene
// allocata solo nel costruttore: push/pop sono sicuri nel callback audio.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324) // padding voluto per alignas(64)
#endif
template <typename T>
class SpscRing {
public:
    explicit SpscRing(size_t minCapacity) {
        // Oltre metà dello spazio indirizzabile il raddoppio andrebbe in overflow.
        if (minCapacity >= (std::numeric_limits<size_t>::max() >> 1))
            throw std::length_error("SpscRing: capacità troppo grande");
        size_t cap = 2;
        while (cap < minCapacity + 1) cap <<= 1;
        buf_ = std::make_unique<T[]>(cap);
        mask_ = cap - 1;
    }
    size_t capacity() const { return mask_; }
    size_t readAvailable() const {
        return (head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_relaxed)) & mask_;
    }
    size_t writeAvailable() const { return capacity() - readAvailable(); }

    // Scrive fino a n elementi; restituisce quanti ne ha scritti.
    size_t push(const T* data, size_t n) {
        const size_t h = head_.load(std::memory_order_relaxed);
        const size_t t = tail_.load(std::memory_order_acquire);
        const size_t free = mask_ - ((h - t) & mask_);
        if (n > free) n = free;
        for (size_t i = 0; i < n; ++i) buf_[(h + i) & mask_] = data[i];
        head_.store((h + n) & mask_, std::memory_order_release);
        return n;
    }
    // Legge fino a n elementi; restituisce quanti ne ha letti.
    size_t pop(T* data, size_t n) {
        const size_t t = tail_.load(std::memory_order_relaxed);
        const size_t h = head_.load(std::memory_order_acquire);
        const size_t avail = (h - t) & mask_;
        if (n > avail) n = avail;
        for (size_t i = 0; i < n; ++i) data[i] = buf_[(t + i) & mask_];
        tail_.store((t + n) & mask_, std::memory_order_release);
        return n;
    }

private:
    std::unique_ptr<T[]> buf_;
    size_t mask_ = 0;
    alignas(64) std::atomic<size_t> head_{0};
    alignas(64) std::atomic<size_t> tail_{0};
};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

// ===========================================================================
// FASE 2 - Dispositivi audio e Zoom L-8 (ZoomL8Device.cpp)
// ===========================================================================
// Mixer e interfacce conosciute (MixerCatalog.cpp). Tutto statico: i puntatori
// a MixerProfile restano validi per tutta la vita del programma e si possono
// confrontare. nullptr = dispositivo generico (canali "In N" / "Out N").
enum class DeviceKind { LiveTrak, Interface, Recorder, OtherBrand };
const char* deviceKindName(DeviceKind k);

// Disposizione dei canali USB di un mixer.
struct MixerLayout {
    struct Return {
        const char* channel;   // canale del mixer su cui rientrano due uscite USB ("CH7", "CH9/10")
        int firstInput;        // ingresso USB (sinistro) che porta quel canale; -1 = nessuno
    };
    std::span<const char* const> inputs;   // nomi, nell'ordine in cui arrivano al PC
    unsigned masterLeft;                   // ingresso MASTER L (MASTER R è il successivo)
    unsigned firstStereo;                  // da qui in poi gli ingressi sono coppie L/R
    std::array<Return, 2> returns;         // USB 1-2 e USB 3-4
    bool orderConfirmed;                   // false: ordine dedotto, da verificare sul mixer

    bool isMaster(size_t i) const { return i == masterLeft || i == masterLeft + 1u; }
    // -1 = lato sinistro di una coppia, +1 = destro, 0 = canale mono.
    int side(size_t i) const {
        if (i >= inputs.size()) return 0;
        if (isMaster(i)) return i == masterLeft ? -1 : 1;
        return i < firstStereo ? 0 : (i - firstStereo) % 2 == 0 ? -1 : 1;
    }
    bool isReturn(size_t i) const {
        for (const auto& r : returns)
            if (r.firstInput >= 0 && (i == static_cast<size_t>(r.firstInput) || i == static_cast<size_t>(r.firstInput) + 1))
                return true;
        return false;
    }
};

struct MixerProfile {
    std::string_view id;       // nei file di configurazione: non cambiarlo
    std::string_view family;   // modello base (le varianti di canali hanno la stessa famiglia)
    const char* name;          // per l'utente
    DeviceKind kind;
    std::string_view brand;    // parole della marca nel nome del dispositivo ("a|b")
    std::string_view names;    // nomi del modello ("l-8|l8"); vuoto = variante, solo a mano
    unsigned inputs;           // canali USB verso il PC (0 = non verificato)
    unsigned outputs;          // canali USB dal PC (0 = non verificato)
    const char* rates;         // frequenze via USB (testo; vuoto = non verificate)
    const MixerLayout* layout; // nullptr = canali generici
    bool stereoMix;            // ha un modo USB a 2 canali con il solo MASTER
    const char* note;
};

inline constexpr std::string_view kGenericMixerId = "generic";
std::span<const MixerProfile> mixerCatalog();
const MixerProfile* findMixerProfile(std::string_view id);   // nullptr se sconosciuto
const MixerProfile& referenceMixer();                        // Zoom L-8 (simulato in DEMO)
// Riconosce il modello dal nome del dispositivo audio.
const MixerProfile* detectMixer(const std::string& deviceName);
// Modello da usare per un dispositivo: 'setting' è audio.mixerModel ("auto",
// "generic" o un id), 'detected' il modello riconosciuto dal nome.
const MixerProfile* chooseMixer(const std::string& setting, const MixerProfile* detected, unsigned inputs);
// Nomi dei canali: quelli del mixer se la disposizione è nota, altrimenti "In N"/"Out N".
std::string mixerInputName(const MixerProfile* mixer, unsigned index);
std::string mixerOutputName(const MixerProfile* mixer, unsigned index);
// Testo del pulsante che manda MONITOR 1 e 2 sui ritorni USB ("RITORNO CH7 / CH8").
std::string returnRoutingLabel(const MixerProfile* mixer);
// true se 'word' compare in 'text' come parola a sé ("l-8" non è in "vol-8" né in "l-80").
bool hasWord(std::string_view text, std::string_view word);

struct AudioDeviceInfo {
    unsigned id = 0;               // id RtAudio (può cambiare dopo una riconnessione)
    std::string name;
    unsigned inputs = 0;
    unsigned outputs = 0;
    std::vector<unsigned> sampleRates;
    unsigned preferredSampleRate = 0;
    bool defaultInput = false;
    bool defaultOutput = false;
    const MixerProfile* mixer = nullptr;   // modello riconosciuto dal nome
};

class ZoomL8Device {
public:
    // Frequenze provate da zl8_diag (comuni ai mixer LiveTrak via USB).
    static constexpr unsigned kUsbSampleRates[] = {44100, 48000};

    // API audio compilate in questa build (nomi brevi RtAudio: "asio", "wasapi",
    // "alsa", "pulse", "jack"...).
    static std::vector<std::string> compiledApis();
    // API scelta con "auto": quella in cui il mixer mostra più ingressi,
    // altrimenti la prima con dispositivi.
    static std::string resolveApi(const std::string& api);
    // Elenca i dispositivi di un'API. Non usare dal callback audio.
    static std::vector<AudioDeviceInfo> listDevices(const std::string& api, std::string& error);

    // Miglior dispositivo del catalogo: prima i mixer Zoom LiveTrak, poi le
    // interfacce e i registratori Zoom, poi i mixer di altre marche; a parità,
    // quello con più ingressi.
    static std::optional<AudioDeviceInfo> findMixer(const std::vector<AudioDeviceInfo>& devices);
    // Cerca per nome esatto, poi per sottostringa. Vuoto = predefinito.
    static std::optional<AudioDeviceInfo> findByName(const std::vector<AudioDeviceInfo>& devices,
                                                     const std::string& name, bool wantInput);
};

// ---------------------------------------------------------------------------
// Aggiornamenti da GitHub (ZoomL8Device.cpp). Il programma si compila dai
// sorgenti: "aggiornare" significa scaricare i nuovi sorgenti (git pull) e
// ricompilare. La verifica confronta il commit compilato con il branch su
// GitHub (API compare) e la versione con l'ultima release pubblicata.
// ---------------------------------------------------------------------------
struct BuildInfo {
    std::string version;      // ZL8_VERSION_STRING
    std::string commit;       // SHA completo del commit compilato ("" se ignoto)
    std::string branch;       // branch compilato ("" se ignoto)
    bool localChanges = false; // sorgenti modificati rispetto al commit
    std::string sourceDir;    // cartella dei sorgenti (per git pull)
    std::string binaryDir;    // cartella di compilazione CMake (per ricompilare)
    std::string buildConfig;  // Debug, Release... ("" con i generatori a configurazione singola)
    std::string cmakeCommand; // cmake usato per configurare
};

struct UpdateInfo {
    bool checked = false;     // la verifica è arrivata fino a GitHub
    bool available = false;   // ci sono modifiche o una release più recente
    int aheadBy = 0;          // commit nuovi sul branch
    bool notPublished = false; // il commit compilato non è su GitHub
    std::string comparedWith; // branch usato per il confronto
    std::vector<std::string> commits;  // prime righe dei messaggi (più recenti per primi)
    std::string latestRelease;         // tag dell'ultima release ("" se nessuna)
    bool newerRelease = false;
    std::string pageUrl;      // pagina da aprire nel browser
    std::string error;        // rete assente, curl mancante, limite API...
    std::string summary;      // testo per l'utente
};

// Esegue un programma (senza shell) e ne raccoglie stdout e stderr.
// Su Windows nessuna finestra di console. false se non può partire.
// lowPriority: priorità bassa (compilazione mentre l'audio gira).
bool runProgram(const std::vector<std::string>& args, std::string& output, int& exitCode, std::string& error,
                bool lowPriority = false);
// GET HTTPS con curl (incluso in Windows 10/11 e nelle distribuzioni Linux).
bool httpGet(const std::string& url, std::string& body, int& httpStatus, std::string& error);
// Confronto di versioni "1.2.3" (prefisso v ammesso): <0, 0, >0.
int compareVersions(const std::string& a, const std::string& b);
// Analisi delle risposte dell'API di GitHub (separate per i test).
bool parseCompareResponse(std::string_view json, UpdateInfo& out, std::string& error);
bool parseReleaseResponse(std::string_view json, std::string& tag, std::string& url, std::string& error);
// Verifica completa (bloccante: chiamarla da un thread).
UpdateInfo checkForUpdates(const std::string& repository, const BuildInfo& build);

// Fase di chiusura in corso (testo statico), per capire dove si blocca
// un'uscita che non termina. Thread-safe.
void setShutdownStage(const char* stage);
const char* shutdownStage();
// git pull --ff-only nella cartella dei sorgenti.
bool pullSources(const std::string& sourceDir, std::string& output, std::string& error);

// Aggiornamento completo: dopo git pull si ricompila il programma con
// "cmake --build <binaryDir> --target ZoomL8Advanced" (priorità bassa). Su
// Windows l'eseguibile in uso viene rinominato in .old per poterlo sostituire
// (e ripristinato se la compilazione fallisce). Un programma installato con
// cmake --install (fuori dalla cartella di compilazione) viene reinstallato
// nello stesso prefisso. Bloccante: chiamarla da un thread.
std::vector<std::string> rebuildCommand(const BuildInfo& b);
bool rebuildProgram(const BuildInfo& b, const std::filesystem::path& exe, std::string& output, std::string& error);
std::filesystem::path currentExecutable();
std::filesystem::path oldExecutablePath(const std::filesystem::path& exe);
void removeOldExecutable(const std::filesystem::path& exe);   // all'avvio
// Avvia un programma staccato da questo (riavvio dopo l'aggiornamento).
bool launchDetached(const std::filesystem::path& exe, std::string& error);


// ===========================================================================
// FASE 2 - Motore audio (AudioEngine.cpp)
// ===========================================================================
enum class EngineState { Stopped, Running, Demo, Reconnecting, Error };
const char* engineStateName(EngineState s);

struct EngineStatus {
    EngineState state = EngineState::Stopped;
    std::string api;
    std::string inputDevice;
    std::string outputDevice;
    const MixerProfile* mixer = nullptr;   // modello in uso (nullptr = generico)
    unsigned sampleRate = 0;
    unsigned bufferFrames = 0;
    unsigned inputs = 0;
    unsigned outputs = 0;
    double streamLatencyMs = 0;     // dichiarata dal driver
    uint64_t callbacks = 0;
    uint64_t inputOverflows = 0;
    uint64_t outputUnderflows = 0;
    uint64_t reconnections = 0;
    uint64_t deviceLosses = 0;        // dispositivo perso (spento o scollegato)
    float dspLoad = 0;              // tempo di calcolo / durata del buffer (0..1+)
    float limiterReductionDb = 0;   // riduzione massima recente del limiter
    std::string message;            // ultimo errore o avviso
};

struct MeterReading {
    float peak = 0;    // lineare, picco dall'ultima lettura (decadimento in GUI)
    float rms = 0;     // lineare, finestra ~300 ms
    bool clip = false; // memorizzato finché non viene azzerato
};

inline constexpr unsigned kMixerMaxChannels = 48;

// Generatore delle sorgenti virtuali della modalità DEMO.
class DemoSource {
public:
    void prepare(unsigned sampleRate, unsigned channels);
    // Riempie 'channels' canali non interleaved (canale c a out + c*frames).
    void render(float* out, unsigned channels, unsigned frames) noexcept;
    // Ingressi MASTER simulati (rumore basso); L-8: 0 e 1.
    void setMaster(unsigned left) { master_ = left; }

private:
    unsigned master_ = 0;
    unsigned sampleRate_ = 48000;
    unsigned channels_ = 0;
    uint64_t frame_ = 0;
    uint32_t rng_ = 0x12345678u;
    std::array<double, kMixerMaxChannels> phase_{};
    std::array<std::array<float, 7>, kMixerMaxChannels> pink_{};
};

// Limiter di protezione sull'uscita: attacco istantaneo, rilascio 80 ms,
// tetto -0,3 dBFS, più un clamp finale che garantisce |x| <= tetto.
class OutputLimiter {
public:
    void prepare(unsigned sampleRate, float ceilingDb = -0.3f);
    void process(float* const* channels, unsigned nChannels, unsigned frames) noexcept;
    float lastReductionDb() const { return lastReductionDb_; }
    float ceiling() const { return ceiling_; }

private:
    float ceiling_ = 0.966f;
    float gain_ = 1.0f;
    float releaseCoef_ = 0.999f;
    float lastReductionDb_ = 0;
};

// ===========================================================================
// FASE 3 - Mixer (MixerModel.cpp)
// ===========================================================================

// Scambio lock-free di un blocco di parametri dal thread GUI al thread audio
// (triplo buffer): write() e read() non allocano e non bloccano mai; il
// lettore vede sempre l'ultima versione completa pubblicata.
template <typename T>
class TripleBuffer {
public:
    // Solo il thread scrittore.
    void write(const T& value) {
        buf_[back_] = value;
        const int prev = mid_.exchange(back_ | kDirty, std::memory_order_acq_rel);
        back_ = prev & kIndex;
    }
    // Solo il thread lettore. Restituisce true se c'era un valore nuovo.
    bool read(T& out) {
        if (!(mid_.load(std::memory_order_relaxed) & kDirty)) return false;
        const int prev = mid_.exchange(front_, std::memory_order_acq_rel);
        front_ = prev & kIndex;
        out = buf_[front_];
        return true;
    }

private:
    static constexpr int kDirty = 4;
    static constexpr int kIndex = 3;
    T buf_[3]{};
    int back_ = 0;              // scrittore
    std::atomic<int> mid_{1};   // condiviso
    int front_ = 2;             // lettore
};

// Fase 8: canali virtuali (basi e click) in coda ai canali del mixer, a
// indici fissi del motore: i primi kPhysicalMaxChannels sono ingressi fisici.
inline constexpr unsigned kVirtualChannels = 11;
inline constexpr unsigned kVirtualBase = kMixerMaxChannels - kVirtualChannels;  // 37: L-20 = 22 ingressi, mixer USB fino a 32
inline constexpr unsigned kPhysicalMaxChannels = kVirtualBase;
inline constexpr unsigned kVirtBackingL = 0;      // base stereo L
inline constexpr unsigned kVirtBackingR = 1;      // base stereo R
inline constexpr unsigned kVirtMultiFirst = 2;    // multitraccia: 8 canali mono
inline constexpr unsigned kMultiMaxChannels = 8;
inline constexpr unsigned kVirtClick = kVirtMultiFirst + kMultiMaxChannels;  // 10
std::string virtualChannelDefaultName(unsigned v);
inline constexpr float kFaderMinDb = -90.0f;  // valore usato per "-inf"
inline constexpr float kFaderMaxDb = 10.0f;   // corsa massima del fader (+10 dB come lo L-8)

float dbToGain(float db);                     // kFaderMinDb o meno -> 0
float gainToDb(float gain);
// Legge di pan a potenza costante (-3 dB al centro). pan: -1 sinistra .. +1 destra.
void panGains(float pan, float& left, float& right);
// Corsa del fader (0..1) <-> dB, scala simile a quella stampata sullo L-8.
float faderPosToDb(float pos);
float faderDbToPos(float db);

// ===========================================================================
// EFFETTI D'INSERT PER CANALE (EffectsProcessor.cpp)
// ===========================================================================
// Pensati per il violino elettrico con pickup piezo (suono "secco", nasale e
// senza cassa), validi per qualsiasi ingresso mono. Ogni ingresso fisico ha
// la sua catena, in ordine fisso:
//   ingresso -> compressore -> corpo acustico -> drive -> tono -> chorus
//   -> delay -> riverbero -> uscita
// Solo filtri IIR e linee di ritardo: latenza zero. Il segnale con gli
// effetti va al Master e ai monitor; registrazione, analizzatori e meter di
// ingresso restano sul segnale diretto dello strumento.
enum class BodyModel : uint8_t { Violin, DarkViolin, Viola, Bright, Count };
enum class DriveType : uint8_t { Tube, Overdrive, Fuzz, Count };
const char* bodyModelName(BodyModel m);
const char* driveTypeName(DriveType t);

struct FxSettings {
    bool enabled = false;    // catena accesa (spenta = segnale diretto)
    float inputDb = 0.0f;    // -12..+24
    float outputDb = 0.0f;   // -24..+12
    struct Comp {
        bool on = false;
        float thresholdDb = -24.0f;  // -60..0
        float ratio = 3.0f;          // 1..20
        float attackMs = 10.0f;      // 0,5..100
        float releaseMs = 150.0f;    // 20..1000
        float makeupDb = 0.0f;       // 0..24
    } comp;
    // Cassa armonica: risonanze del corpo di uno strumento acustico (modi A0,
    // B1-, B1+, "bridge hill"...) sommate al segnale del piezo.
    struct Body {
        bool on = false;
        BodyModel model = BodyModel::Violin;
        float mix = 0.7f;        // 0 = solo piezo, 1 = solo corpo
        float size = 1.0f;       // 0,8..1,3: corpo più grande = risonanze più basse
        float resonance = 0.5f;  // 0..1: durata delle risonanze
        float piezo = 0.5f;      // 0..1: correzione del suono nasale e frizzante del piezo
    } body;
    struct Drive {
        bool on = false;
        DriveType type = DriveType::Tube;
        float amount = 0.3f;     // 0..1 (fino a +36 dB prima della saturazione)
        float tone = 0.5f;       // 0..1: filtro dopo la saturazione 1,2..12 kHz
        float mix = 1.0f;        // 0..1: parallelo (pulito + saturato)
        float levelDb = 0.0f;    // -24..+12
    } drive;
    struct Tone {
        bool on = false;
        float lowCutHz = 80.0f;  // 20..300 (passa-alto)
        float warmthDb = 0.0f;   // -12..+12, campana a 250 Hz
        float presenceDb = 0.0f; // -12..+12, campana a 2,5 kHz
        float airDb = 0.0f;      // -12..+12, shelving da 8 kHz
    } tone;
    struct Chorus {
        bool on = false;
        float rateHz = 0.8f;     // 0,1..5
        float depth = 0.4f;      // 0..1
        float mix = 0.35f;       // 0..1
    } chorus;
    struct Delay {
        bool on = false;
        float timeMs = 350.0f;   // 20..1500
        float feedback = 0.3f;   // 0..0,9
        float tone = 0.5f;       // 0..1: ripetizioni più scure o più chiare
        float mix = 0.2f;        // 0..1
    } delay;
    struct Reverb {
        bool on = false;
        float size = 0.6f;       // 0..1
        float damping = 0.5f;    // 0..1
        float preDelayMs = 20.0f;// 0..200
        float mix = 0.2f;        // 0..1
    } reverb;
};
// Riporta i valori nei limiti (NaN compresi).
void sanitizeFx(FxSettings& fx);
bool operator==(const FxSettings& a, const FxSettings& b);
// JSON di una catena (in mixer.json, nei profili e nei preset Profiles/Effetti).
nlohmann::json fxSettingsToJson(const FxSettings& fx);
// Campi assenti: si conserva il valore attuale.
void fxSettingsFromJson(const nlohmann::json& j, FxSettings& fx);
// Preset di una catena come file a sé.
std::string fxPresetToJson(const FxSettings& fx, const std::string& name, const std::string& description = {});
bool fxPresetFromJson(std::string_view text, FxSettings& fx, std::string& error);

// Preset personalizzati dell'utente (Profiles/Effetti/*.json): nome libero
// (l'etichetta mostrata nel menu, anche con accenti), descrizione facoltativa.
// Il nome del file è ricavato dal nome; il nome vero sta nel file.
struct FxUserPreset {
    std::string name;
    std::string description;
    FxSettings fx;
    std::filesystem::path file;
};
class FxPresetStore {
public:
    explicit FxPresetStore(std::filesystem::path dir) : dir_(std::move(dir)) {}
    const std::filesystem::path& dir() const { return dir_; }
    // Preset validi in ordine alfabetico (senza distinzione maiuscole/minuscole).
    std::vector<FxUserPreset> list() const;
    // Preset con questo nome (maiuscole/minuscole ignorate), se esiste.
    std::optional<FxUserPreset> find(const std::string& name) const;
    // Crea o, con overwrite, sostituisce. Scrittura atomica (file temporaneo + rename).
    bool save(const std::string& name, const std::string& description, const FxSettings& fx, bool overwrite,
              std::string& error) const;
    bool rename(const std::string& oldName, const std::string& newName, std::string& error) const;
    bool remove(const std::string& name, std::string& error) const;
    // Nome di file sicuro su Windows e Linux (solo ASCII).
    static std::string fileStem(const std::string& name);

private:
    std::filesystem::path dir_;
};

// Preset pronti, pensati per il violino elettrico.
struct FxPreset {
    const char* name;
    const char* description;
    FxSettings fx;
};
const std::vector<FxPreset>& builtinFxPresets();

// Catena di effetti mono per il thread audio. prepare() alloca le linee di
// ritardo; process() non alloca, non blocca e non fa I/O. I parametri vengono
// inseguiti in ~30 ms; accensione, spegnimento e cambio di modello/tipo di
// ogni blocco avvengono con una dissolvenza di 20 ms: niente click.
class FxChain {
public:
    FxChain();
    ~FxChain();
    FxChain(FxChain&&) noexcept;
    FxChain& operator=(FxChain&&) noexcept;
    void prepare(double sampleRate);
    void setTarget(const FxSettings& fx) noexcept;
    // in e out possono coincidere.
    void process(const float* in, float* out, unsigned frames) noexcept;
    // false: catena spenta e dissolvenza finita (out sarebbe uguale a in).
    bool active() const noexcept;
    // Riduzione di guadagno del compressore nell'ultimo buffer (dB, <= 0).
    float gainReductionDb() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Parametri delle catene degli ingressi fisici per il motore (POD).
struct FxSnapshot {
    unsigned channels = 0;
    FxSettings ch[kPhysicalMaxChannels]{};
};

struct ChannelStrip {
    std::string name;
    float faderDb = 0.0f;
    float pan = 0.0f;      // -1 .. +1
    bool mute = false;
    bool solo = false;
    // Cosa è collegato al canale (schermata STAGE e strisce del mixer).
    std::string label;     // descrizione libera, es. "Voce Marco"
    std::string source;    // tipo di sorgente (icona), es. "vox"; vedi sourceTypes()
    float stageX = -1.0f;  // posizione sulla mappa del palco 0..1; < 0 = non posizionato
    float stageY = -1.0f;
    // Effetti d'insert (solo ingressi fisici; ignorati sui canali virtuali).
    FxSettings fx;
};

// Libreria dei tipi di sorgente (microfoni e strumenti) per le icone.
struct SourceType {
    const char* id;
    const char* name;
    const char* shortName;  // per i pulsanti piccoli della libreria
};
const std::vector<SourceType>& sourceTypes();
const SourceType* findSourceType(const std::string& id);

struct MasterStrip {
    float faderDb = 0.0f;
    bool mute = false;
    int outLeft = 0;       // uscita fisica (0 = prima); -1 = nessuna
    int outRight = 1;
};

// Parametri effettivi per il motore audio (calcolati dal modello, POD).
struct MixerSnapshot {
    unsigned channels = 0;
    float gainL[kMixerMaxChannels]{};  // fader x pan x mute/solo
    float gainR[kMixerMaxChannels]{};
    float masterGain = 1.0f;
    int outLeft = -1;
    int outRight = -1;
    float rampSec = 0.01f;             // durata della rampa verso questi valori (Fase 9: 0,05-0,5 s)
};

// ===========================================================================
// FASE 5 - EQ parametrico e bus monitor (DSPProcessor.cpp, MixerModel.cpp)
// ===========================================================================
inline constexpr unsigned kMonitorBuses = 4;

enum class EqType : uint8_t { HighPass, LowShelf, Peak, HighShelf, LowPass, Notch };
const char* eqTypeName(EqType t);

struct EqBand {
    EqType type = EqType::Peak;
    bool enabled = false;
    float freq = 1000.0f;   // Hz, 20..20000
    float gainDb = 0.0f;    // -24..+24 (Notch: attenuazione, -60..0; HPF/LPF: ignorato)
    float q = 1.0f;         // 0,1..40
};

// Disposizione fissa delle bande di ogni uscita monitor.
inline constexpr unsigned kEqPeaks = 8;
inline constexpr unsigned kEqNotches = 8;
inline constexpr unsigned kEqBandHpf = 0;
inline constexpr unsigned kEqBandLowShelf = 1;
inline constexpr unsigned kEqBandFirstPeak = 2;
inline constexpr unsigned kEqBandHighShelf = kEqBandFirstPeak + kEqPeaks;   // 10
inline constexpr unsigned kEqBandLpf = kEqBandHighShelf + 1;                 // 11
inline constexpr unsigned kEqBandFirstNotch = kEqBandLpf + 1;                // 12
inline constexpr unsigned kEqBands = kEqBandFirstNotch + kEqNotches;         // 20

struct EqSettings {
    bool bypass = false;
    std::array<EqBand, kEqBands> bands{};
    // HPF, low shelf, 8 peak (63 Hz..8 kHz), high shelf, LPF, 8 notch: tutti spenti.
    static EqSettings defaults();
};
// Riporta tipo e valori nei limiti (il tipo di ogni posizione è fisso).
void sanitizeEq(EqSettings& eq);

// Coefficienti biquad normalizzati (a0 = 1), formule RBJ "Audio EQ Cookbook".
struct BiquadCoeffs {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};
BiquadCoeffs designBiquad(EqType type, double freq, double gainDb, double q, double sampleRate);
// Risposta in ampiezza (dB) di un biquad e dell'intero EQ (bande attive).
double biquadMagnitudeDb(const BiquadCoeffs& c, double hz, double sampleRate);
double eqResponseDb(const EqSettings& eq, double hz, double sampleRate);

// EQ stereo per il thread audio: nessuna allocazione. Le variazioni dei
// parametri vengono inseguite in ~30 ms (frequenza e Q in scala logaritmica,
// coefficienti ricalcolati ogni 32 campioni); l'accensione, lo spegnimento e
// il cambio di tipo di una banda avvengono con una dissolvenza: niente click.
class EqProcessor {
public:
    void prepare(double sampleRate);
    void setTarget(const EqSettings& eq) noexcept;
    void process(float* left, float* right, unsigned frames) noexcept; // right può essere nullptr
    bool idle() const noexcept;   // nessuna banda attiva

private:
    struct Band {
        EqBand target;
        EqType type = EqType::Peak;
        double freq = 1000, gain = 0, q = 1;
        float mix = 0, mixTarget = 0;
        bool converged = true;
        BiquadCoeffs c;
        double z[2][2]{};
    };
    void update(Band& b) noexcept;
    std::array<Band, kEqBands> bands_{};
    double sampleRate_ = 48000;
    double smooth_ = 0.05;
};

struct MonitorSend {
    float levelDb = kFaderMinDb;   // -inf = ingresso non mandato a questo monitor
    float pan = 0.0f;
    bool mute = false;
    bool solo = false;
};

struct MonitorBus {
    std::string name;
    float faderDb = 0.0f;
    bool mute = false;
    bool mono = false;             // mono: pan ignorato, stesso segnale su L e R
    int outLeft = -1;              // uscita fisica; -1 = nessuna
    int outRight = -1;
    std::vector<MonitorSend> sends; // uno per ingresso
    std::vector<MonitorSend> hiddenSends; // mandate di canali non presenti sul dispositivo attuale
    std::array<MonitorSend, kVirtualChannels> virtualSends{};  // Fase 8: basi e click
    EqSettings eq = EqSettings::defaults();
};

// Parametri effettivi dei bus monitor per il motore (POD).
struct MonitorSnapshot {
    struct Bus {
        float gainL[kMixerMaxChannels]{};  // mandata x pan x fader del bus x mute/solo
        float gainR[kMixerMaxChannels]{};
        int outLeft = -1;
        int outRight = -1;
        bool mono = false;
        EqSettings eq;
    };
    unsigned channels = 0;
    Bus bus[kMonitorBuses];
    float rampSec = 0.01f;
};

// Modello del mixer (thread GUI). Non conosce FLTK né RtAudio.
class MixerModel {
public:
    // v2 (Fase 5): aggiunti i bus monitor. I file v1 restano leggibili.
    static constexpr int kFormatVersion = 2;

    // Adatta i canali al dispositivo. Con lo stesso modello mantiene le
    // impostazioni dei canali esistenti e usa 'names' per quelli nuovi. Se il
    // modello cambia, le impostazioni del precedente restano da parte (e nel
    // file) e tornano quando lo si ricollega; per un modello mai usato i canali
    // con lo stesso nome (CH1, CH2...) si portano dietro le loro impostazioni.
    // Gli ingressi MASTER nascono sempre in MUTE: rimandarli al Master creerebbe
    // un anello (uscita USB -> canale -> MASTER -> ingresso USB -> uscita USB...).
    void setChannels(const std::vector<std::string>& names, const MixerProfile* mixer);
    const MixerProfile* mixer() const { return mixer_; }

    size_t size() const { return channels_.size(); }
    ChannelStrip& channel(size_t i) { return channels_.at(i); }
    const ChannelStrip& channel(size_t i) const { return channels_.at(i); }
    MasterStrip& master() { return master_; }
    const MasterStrip& master() const { return master_; }
    bool anySolo() const;
    // true se il canale è udibile (mute e solo considerati).
    bool audible(size_t i) const;

    MixerSnapshot snapshot() const;
    // Effetti d'insert degli ingressi fisici.
    FxSnapshot fxSnapshot() const;

    // Fase 5: bus monitor, indipendenti dal Master e dai fader dei canali
    // (mandate pre-fader: né il Master né i fader/mute del MIXER li cambiano).
    MonitorBus& monitor(size_t b) { return monitors_.at(b); }
    const MonitorBus& monitor(size_t b) const { return monitors_.at(b); }
    bool monitorAnySolo(size_t b) const;
    MonitorSnapshot monitorSnapshot() const;
    // Avviso se il bus rimanda al mixer un ingresso che già contiene la sua
    // uscita (canale di ritorno di USB 1-2 o 3-4, MASTER): anello audio. Vuoto = ok.
    std::string monitorLoopWarning(size_t b) const;
    // Ritorno sui canali USB del mixer (L-8: CH7 e CH8): MONITOR 1 -> USB 1-2,
    // MONITOR 2 -> USB 3-4. Toglie da quei due bus le mandate che creerebbero un
    // anello (MASTER e canali di ritorno), apre gli altri ingressi a -6 dB se il
    // bus non ne mandava ancora nessuno, libera le uscite 1-4 dagli altri monitor
    // e dal Master. Restituisce il numero di ritorni impostati (0 = mixer senza
    // ritorni conosciuti o senza uscite, 1 = solo USB 1-2, 2 = tutti e due).
    unsigned applyReturnRouting(unsigned outputs);
    // Preset di un singolo bus (mandate, fader, EQ, uscite).
    std::string monitorToJson(size_t b) const;
    bool monitorFromJson(size_t b, std::string_view text, std::string& error);

    std::string toJson() const;
    // Applica un JSON salvato ai canali esistenti (abbinati per posizione; i
    // canali in più nel file vengono ignorati). In caso di errore il modello
    // non cambia.
    bool fromJson(std::string_view text, std::string& error);
    // Riporta su uscite valide un Master salvato per un dispositivo con più uscite.
    // L'uscita scelta viene ricordata e ripristinata quando torna disponibile
    // (se nel frattempo l'utente non l'ha cambiata).
    void fitOutputs(unsigned outputs);

    // Fase 8: canali virtuali (basi, multitraccia, click). Indice "globale"
    // di striscia: 0..size()-1 ingressi fisici, poi i kVirtualChannels virtuali.
    ChannelStrip& virtualChannel(unsigned v) { return virtual_.at(v); }
    const ChannelStrip& virtualChannel(unsigned v) const { return virtual_.at(v); }
    size_t stripCount() const { return channels_.size() + kVirtualChannels; }
    ChannelStrip& strip(size_t g) { return g < channels_.size() ? channels_[g] : virtual_.at(g - channels_.size()); }
    const ChannelStrip& strip(size_t g) const {
        return g < channels_.size() ? channels_[g] : virtual_.at(g - channels_.size());
    }
    MonitorSend& monitorSend(size_t b, size_t g) {
        auto& m = monitors_.at(b);
        return g < m.sends.size() ? m.sends[g] : m.virtualSends.at(g - m.sends.size());
    }
    const MonitorSend& monitorSend(size_t b, size_t g) const {
        const auto& m = monitors_.at(b);
        return g < m.sends.size() ? m.sends[g] : m.virtualSends.at(g - m.sends.size());
    }
    // Indice del canale nel motore audio (ingresso fisico o kVirtualBase + v).
    unsigned engineChannel(size_t g) const {
        return g < channels_.size() ? static_cast<unsigned>(g) : kVirtualBase + static_cast<unsigned>(g - channels_.size());
    }
    static std::array<ChannelStrip, kVirtualChannels> defaultVirtual();

private:
    std::vector<ChannelStrip> channels_;
    std::array<ChannelStrip, kVirtualChannels> virtual_ = defaultVirtual();
    // Canali salvati oltre quelli del dispositivo attuale: conservati e
    // riscritti nel file, tornano in uso con un dispositivo più grande.
    std::vector<ChannelStrip> hidden_;
    MasterStrip master_;
    std::array<MonitorBus, kMonitorBuses> monitors_ = defaultMonitors();
    const MixerProfile* mixer_ = nullptr;
    // Impostazioni che dipendono dalla disposizione dei canali, per modello.
    struct ModelState {
        std::vector<ChannelStrip> channels;                          // nascosti compresi
        std::array<std::vector<MonitorSend>, kMonitorBuses> sends;
    };
    std::map<std::string, ModelState, std::less<>> otherModels_;     // id -> modelli non in uso
    static std::string modelKey(const MixerProfile* m) { return m ? std::string(m->id) : std::string(kGenericMixerId); }
    static ChannelStrip defaultStrip(const MixerProfile* m, size_t i, const std::string& name);
    // Stato iniziale di 'to' a partire da quello di un altro modello.
    static ModelState convertState(const ModelState& from, const MixerProfile* fromMixer, const MixerProfile* to, size_t n);
    ModelState currentState() const;
    void useState(const ModelState& st, size_t n);
    static std::array<MonitorBus, kMonitorBuses> defaultMonitors();
    static nlohmann::json busToJson(const MonitorBus& m);
    static void busFromJson(const nlohmann::json& j, MonitorBus& m);
    struct OutFit {
        int parked = -2;  // uscita voluta ma non disponibile (-2 = nessuna)
        int applied = -2; // valore impostato dall'ultimo fitOutputs
    };
    OutFit fitL_, fitR_;
    std::array<OutFit, kMonitorBuses * 2> fitMon_{};
};

// ===========================================================================
// FASE 6 - Anti-Larsen (DSPProcessor.cpp)
// ===========================================================================
// Un picco viene considerato possibile Larsen quando, nello spettro di
// un'uscita, è stretto e molto sopra il livello circostante, resta alla stessa
// frequenza per un certo tempo, non cala e non fa parte di una serie armonica
// (le note musicali hanno armoniche, il Larsen in genere no). È un aiuto:
// nessun rilevamento automatico garantisce l'assenza di Larsen.
struct FeedbackCandidate {
    float hz = 0;
    float db = 0;              // livello del picco (dBFS dello spettro)
    float prominenceDb = 0;    // quanto supera la mediana attorno (±1/3 ottava)
    float ageSec = 0;          // da quanto è presente
    float driftCents = 0;      // variazione massima di frequenza
    float slopeDbPerSec = 0;   // andamento del livello
    float fallDb = 0;          // somma delle discese di livello nell'ultimo secondo
    float harmonicRatio = 0;   // quota recente dei frame in cui sembrava parte di una serie armonica
    float score = 0;           // 0..1 (1 = Larsen molto probabile)
    bool feedback = false;     // supera tutte le soglie
};

class FeedbackDetector {
public:
    void reset();
    void setSensitivity(float s);  // 0..1
    float sensitivity() const { return sensitivity_; }
    // db: spettro in dB (bins valori) calcolato con FFT di fftSize campioni.
    // timeSec: istante dello spettro (crescente).
    // rawDb (facoltativo, stessi bin): ultimo spettro senza media. La media
    // nasconde il vibrato di voci e strumenti; sullo spettro istantaneo il
    // Larsen resta fermo in frequenza, una nota cantata no.
    void update(const float* db, unsigned bins, unsigned fftSize, unsigned sampleRate, double timeSec,
                const float* rawDb = nullptr);
    const std::vector<FeedbackCandidate>& candidates() const { return out_; }
    std::vector<FeedbackCandidate> suspects() const;  // solo feedback == true, dal più probabile

    // Soglie derivate dalla sensibilità (pubbliche per test e interfaccia).
    float minProminenceDb() const;
    float minAgeSec() const;

private:
    struct Track {
        struct Sample {
            double t;
            float db;
            double hz;
        };
        double hz = 0, firstSeen = 0, lastSeen = 0;
        float db = 0, prominence = 0;
        unsigned frames = 0;
        float harmonic = 0;  // media recente dei frame in cui era un'armonica
        std::vector<Sample> levels;  // (tempo, dB, frequenza) recenti
        bool matched = false;
        bool confirmed = false;  // riconosciuto come Larsen al frame precedente
    };
    std::vector<Track> tracks_;
    std::vector<FeedbackCandidate> out_;
    std::vector<float> scratch_;
    float sensitivity_ = 0.5f;
    double lastTime_ = -1;
};

// Unisce due liste di sospetti (per esempio quelli di un'uscita e quelli
// degli ingressi che le arrivano): frequenze entro 1/12 di ottava contano una
// volta sola (tiene il punteggio più alto). Risultato dal più probabile.
std::vector<FeedbackCandidate> mergeFeedbackCandidates(std::vector<FeedbackCandidate> a,
                                                       const std::vector<FeedbackCandidate>& b);

// Notch suggerito per una frequenza: Q stretto (circa 1/15 di ottava).
inline constexpr float kSuggestedNotchQ = 20.0f;
inline constexpr float kSuggestedNotchCutDb = -6.0f;

// Applica un notch all'EQ: se esiste già un notch acceso entro 1/12 di ottava lo
// approfondisce di 'stepDb' (fino a maxCutDb), altrimenti usa la prima banda
// notch spenta. Restituisce l'indice della banda o -1 se non ce n'è una libera.
int applyFeedbackNotch(EqSettings& eq, float hz, float cutDb, float q, float stepDb, float maxCutDb);

// Modalità automatica per un'uscita (thread GUI): sui sospetti del rilevatore
// crea notch (al massimo maxAutoFilters, solo nelle bande che ha creato lei) o
// approfondisce quelli già creati di 3 dB al secondo finché il picco resta.
class FeedbackAutoNotcher {
public:
    void reset();
    // true se l'EQ è cambiato.
    bool step(EqSettings& eq, const std::vector<FeedbackCandidate>& suspects, const AntiLarsenSettings& s,
              double timeSec);
    // Bande create dalla modalità automatica (indici assoluti nell'EQ).
    std::vector<unsigned> ownedBands() const;
    // Spegne le bande create automaticamente.
    void clear(EqSettings& eq);

private:
    std::array<bool, kEqNotches> owned_{};
    std::array<double, kEqNotches> lastChange_{};
};

// ===========================================================================
// FASE 4 - Analizzatori di spettro (DSPProcessor.cpp)
// ===========================================================================
// Sorgenti analizzabili: gli ingressi (0..kMixerMaxChannels-1) e, dalla Fase 5, i quattro bus
// monitor (kMonitorSourceBase + n, somma mono L+R).
inline constexpr unsigned kMonitorSourceBase = kMixerMaxChannels;
// Ultima sorgente: il Master del software (L+R), per il secondo monitor.
inline constexpr unsigned kMasterAnalyzerSource = kMixerMaxChannels + kMonitorBuses;
inline constexpr unsigned kAnalyzerSources = kMasterAnalyzerSource + 1;
inline constexpr float kSpectrumFloorDb = -140.0f;
inline constexpr float kSpectrumMinHz = 20.0f;
inline constexpr float kSpectrumMaxHz = 20000.0f;

// FFT reale con finestra di Hann, senza thread (usata dall'analizzatore e dai
// test). Lo spettro è in potenza normalizzata: una sinusoide di ampiezza A
// centrata su un bin vale A^2, quindi una sinusoide a piena scala = 0 dBFS.
class SpectrumCore {
public:
    SpectrumCore();
    ~SpectrumCore();
    SpectrumCore(const SpectrumCore&) = delete;
    SpectrumCore& operator=(const SpectrumCore&) = delete;

    void prepare(unsigned fftSize);            // alloca (non nel callback)
    unsigned size() const { return n_; }
    unsigned bins() const { return n_ / 2 + 1; }
    // in: n campioni, dal più vecchio al più recente. outPower: bins() valori.
    void compute(const float* in, float* outPower) noexcept;

private:
    struct Fft;
    std::unique_ptr<Fft> fft_;
    unsigned n_ = 0;
    std::vector<float> window_;
    std::vector<float> buf_;
    float norm_ = 1.0f;
};

struct SpectrumPeak {
    float hz = 0;
    float db = kSpectrumFloorDb;
};

// Trova fino a maxPeaks massimi locali (20 Hz..20 kHz) sopra minDb, dal più
// forte, distanti almeno un semitono. Frequenza e livello sono raffinati con
// interpolazione parabolica sui dB. db: spettro in dB (bins valori).
// Nota musicale più vicina a una frequenza (La4 = 440 Hz), per la lettura
// dello spettro col mouse: "A4", "C#5 +12 cent". Vuota fuori da 8 Hz - 30 kHz.
std::string noteName(float hz);
std::vector<SpectrumPeak> findSpectrumPeaks(const float* db, unsigned bins, unsigned fftSize,
                                            unsigned sampleRate, unsigned maxPeaks, float minDb);

inline float powerToDb(float p) {
    return p > 1e-14f ? 10.0f * std::log10(p) : kSpectrumFloorDb;
}

// Risultato pubblicato per la GUI.
struct SpectrumFrame {
    bool valid = false;
    unsigned sampleRate = 0;
    unsigned fftSize = 0;
    uint64_t serial = 0;              // cresce a ogni nuova analisi
    std::vector<float> avgDb;         // spettro mediato (bins valori)
    std::vector<float> holdDb;        // peak hold
    std::vector<float> rawDb;         // ultimo spettro senza media (anti-Larsen: stabilità della frequenza)
    std::vector<SpectrumPeak> peaks;  // frequenze dominanti
};

// Secondo monitor: una riga dello spettrogramma. Asse logaritmico
// kSpectrumMinHz..kSpectrumMaxHz diviso in 'columns' colonne; per ogni colonna
// il massimo dei bin che vi cadono (o l'interpolazione alle basse frequenze),
// normalizzato 0..1 fra minDb e maxDb.
void spectrogramRow(const std::vector<float>& db, unsigned sampleRate, unsigned fftSize, unsigned columns,
                    float minDb, float maxDb, std::vector<float>& out);
// Scala di colori dello spettrogramma: 0 = nero, poi blu, viola, rosso,
// arancio, giallo, 1 = bianco.
void heatColor(float v, unsigned char& r, unsigned char& g, unsigned char& b);

// Analizzatore multi-sorgente. Il callback audio copia i campioni in code
// lock-free (push); un thread dedicato calcola le FFT e pubblica i risultati.
class SpectrumAnalyzer {
public:
    SpectrumAnalyzer();
    ~SpectrumAnalyzer();
    SpectrumAnalyzer(const SpectrumAnalyzer&) = delete;
    SpectrumAnalyzer& operator=(const SpectrumAnalyzer&) = delete;

    // Alloca le code per i primi 'inputs' ingressi e per i bus monitor.
    // Da chiamare con lo stream fermo.
    void prepare(unsigned sampleRate, unsigned inputs);
    // Thread audio: accoda un blocco se la sorgente è attiva. Non alloca e non blocca.
    void push(unsigned source, const float* data, unsigned frames) noexcept;
    bool wants(unsigned source) const noexcept {
        return source < kAnalyzerSources && enabled_[source].load(std::memory_order_relaxed);
    }

    // Thread GUI.
    void setEnabled(unsigned source, bool on);
    bool enabled(unsigned source) const { return wants(source); }
    void setSettings(const AnalyzerSettings& s);
    AnalyzerSettings settings() const;
    void resetPeakHold(unsigned source);        // kAnalyzerSources = tutte
    // Copia l'ultimo risultato; false se non c'è ancora nulla.
    bool read(unsigned source, SpectrumFrame& out) const;

    void startThread();
    void stopThread();
    bool threadRunning() const { return thread_.joinable(); }
    // Elabora i campioni in coda (thread di analisi; i test la chiamano
    // direttamente). Restituisce il numero di spettri calcolati.
    unsigned analyzeNow();

private:
    struct Source;
    void configureLocked();
    std::array<std::atomic<bool>, kAnalyzerSources> enabled_{};
    std::array<std::atomic<bool>, kAnalyzerSources> resetHold_{};
    mutable std::mutex work_;      // code, stato di analisi
    mutable std::mutex results_;   // frame pubblicati
    std::vector<std::unique_ptr<Source>> src_;
    std::vector<SpectrumFrame> frames_;
    AnalyzerSettings settings_;
    AnalyzerSettings active_;
    std::atomic<bool> settingsDirty_{false};
    unsigned sampleRate_ = 48000;
    SpectrumCore core_;
    std::vector<float> scratch_, ordered_, power_;
    std::thread thread_;
    std::mutex wakeMutex_;
    std::condition_variable wake_;
    bool stop_ = false;
};

// ===========================================================================
// FASE 7 - Registrazione multitraccia (RecordingEngine.cpp)
// ===========================================================================
// Il callback audio copia i campioni di tutte le tracce, interlacciati, in una
// sola coda lock-free; un thread dedicato li separa, li converte e li scrive
// (dr_wav). Tutte le tracce partono, vanno in pausa e si fermano sullo stesso
// campione; se la coda è piena il blocco viene scartato per tutte le tracce
// (contato in droppedFrames), quindi restano allineate fra loro.
enum class TapKind : uint8_t { Input, Master, Monitor, Virtual };

struct RecordSource {
    TapKind kind = TapKind::Input;
    unsigned index = 0;     // ingresso, bus monitor o primo canale virtuale
    unsigned channels = 1;  // 1 = mono, 2 = stereo
    std::string name;       // nome della traccia (anche nome del file)
};

// Segnali di un buffer, passati dal motore al registratore (thread audio).
struct RecordTaps {
    const float* const* inputs = nullptr;
    unsigned inputCount = 0;
    const float* masterL = nullptr;
    const float* masterR = nullptr;
    const float* monitorL[kMonitorBuses]{};
    const float* monitorR[kMonitorBuses]{};
    const float* const* virtuals = nullptr;  // Fase 8: basi e click, un buffer per canale
    unsigned virtualCount = 0;
};

class Recorder {
public:
    enum class State { Idle, Recording, Paused, Error };
    struct Status {
        State state = State::Idle;
        uint64_t frames = 0;         // campioni registrati per traccia
        uint64_t droppedFrames = 0;  // persi per coda piena (uguali per tutte le tracce)
        uint64_t bytesWritten = 0;
        unsigned sampleRate = 0;
        unsigned tracks = 0;
        std::string error;
    };
    static constexpr unsigned kMaxBlock = 8192;  // campioni per blocco del callback
    static constexpr double kQueueSeconds = 4.0;  // capacità della coda

    Recorder();
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    // Thread GUI. Crea un file WAV per sorgente in audioDir e avvia il thread
    // di scrittura; la registrazione parte dal prossimo buffer del motore.
    bool start(const std::filesystem::path& audioDir, const std::vector<RecordSource>& sources,
               unsigned sampleRate, SampleFormat format, std::string& error);
    void setPaused(bool paused);
    // Ferma dal prossimo buffer, scrive tutto ciò che è in coda e chiude i file.
    Status stop();
    Status status() const;
    std::vector<std::filesystem::path> files() const;
    bool active() const;  // Recording o Paused

    // Thread audio: non alloca, non blocca, non fa I/O.
    void capture(const RecordTaps& taps, unsigned frames) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Nome di sessione: caratteri non validi nei nomi di file sostituiti con "_".
std::string sanitizeSessionName(std::string_view name);
// Primi maxBytes byte del testo, senza spezzare un carattere UTF-8.
std::string utf8Prefix(std::string_view s, size_t maxBytes);
std::string defaultSessionName();  // "Sessione_AAAA-MM-GG_hh-mm-ss"
// Crea root/Nome con Audio/, Preset/, Configurazione/. Se la cartella esiste
// già usa Nome_2, Nome_3... (mai sovrascrivere una registrazione).
bool createSessionFolders(const std::filesystem::path& root, const std::string& name,
                          std::filesystem::path& sessionDir, std::string& error);
// Descrizione della sessione (InfoSessione.json).
struct SessionInfo {
    std::string name;
    std::string started;     // data e ora locali ISO 8601
    std::string stopped;
    unsigned sampleRate = 0;
    SampleFormat format = SampleFormat::Pcm24;
    std::vector<RecordSource> sources;
    std::vector<std::string> files;  // relativi alla cartella della sessione
    uint64_t frames = 0;
    uint64_t droppedFrames = 0;
    std::string device;
};
std::string sessionInfoToJson(const SessionInfo& info);

// Recupero dopo un crash. Durante la registrazione le intestazioni dei WAV
// vengono aggiornate ogni 2 s; se il programma si chiude di colpo, all'avvio
// le sessioni con InfoSessione.json senza "stopped" vengono riparate:
// dimensioni RIFF/data ricalcolate dalla lunghezza reale dei file.
bool repairWav(const std::filesystem::path& file, uint64_t& frames, std::string& error);
std::vector<std::filesystem::path> findInterruptedSessions(const std::filesystem::path& recordingsRoot);
// Ripara i WAV della sessione e completa InfoSessione.json ("recovered": true).
bool recoverSession(const std::filesystem::path& sessionDir, uint64_t& frames, std::string& error);
bool writeSessionInfo(const std::filesystem::path& sessionDir, const SessionInfo& info, std::string& error);
std::string localTimeIso();

// ===========================================================================
// FASE 8 - Basi musicali e click (RecordingEngine.cpp, DSPProcessor.cpp)
// ===========================================================================
// Lettura dei file audio: WAV/AIFF (dr_wav), FLAC (dr_flac), MP3 (dr_mp3),
// OGG Vorbis (stb_vorbis). Solo thread non real-time (decodifica e GUI).
struct AudioFileInfo {
    std::string format;     // "WAV", "AIFF", "FLAC", "MP3", "OGG"
    unsigned channels = 0;
    unsigned sampleRate = 0;
    uint64_t frames = 0;    // 0 se sconosciuto
    double seconds() const { return sampleRate ? static_cast<double>(frames) / sampleRate : 0.0; }
};

class AudioFileReader {
public:
    AudioFileReader();
    ~AudioFileReader();
    AudioFileReader(const AudioFileReader&) = delete;
    AudioFileReader& operator=(const AudioFileReader&) = delete;

    bool open(const std::filesystem::path& file, std::string& error);
    void close();
    bool isOpen() const;
    const AudioFileInfo& info() const { return info_; }
    // Legge fino a 'frames' campioni interlacciati (float -1..1); 0 = fine.
    size_t read(float* interleaved, size_t frames);
    bool seek(uint64_t frame);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    AudioFileInfo info_;
};

// Forma d'onda riassunta: per ogni punto il picco assoluto (0..1) di tutti i canali.
bool computeWaveform(const std::filesystem::path& file, size_t points, std::vector<float>& peaks,
                     std::string& error, const std::atomic<bool>* cancel = nullptr);

// Ricampionatore a flusso con interpolazione cubica (Hermite a 4 punti).
// Con rapporto 1 restituisce i campioni originali esatti.
class CubicResampler {
public:
    // ratio = frequenza sorgente / frequenza di uscita; startFrac = parte
    // frazionaria della posizione di partenza nella sorgente (0..1).
    void reset(unsigned channels, double ratio, double startFrac = 0.0);
    // Produce outFrames campioni interlacciati leggendo da src; finito il
    // file continua con silenzio (atEnd() diventa vero).
    void process(AudioFileReader& src, float* out, size_t outFrames);
    bool atEnd() const { return eof_; }

private:
    unsigned ch_ = 2;
    double ratio_ = 1.0;
    double pos_ = 1.0;            // posizione in buf_ (frame); buf_[0] = campione precedente
    std::vector<float> buf_;
    size_t frames_ = 0;           // frame validi in buf_
    bool eof_ = false;
};

// Lettore di basi: un file stereo (BASE) o più file sincronizzati
// (MULTITRACCIA, fino a kMultiMaxChannels canali in tutto). Un thread decodifica,
// ricampiona alla frequenza del motore e mette i campioni di TUTTE le tracce,
// interlacciati e con la loro posizione, in una sola coda: le tracce sono
// sincronizzate per costruzione. Il callback legge senza allocare né bloccare.
class BackingPlayer {
public:
    enum class Mode { Stereo, Multi };
    enum class State { Empty, Stopped, Playing, Paused };
    struct Track {
        std::string name;        // nome del file senza estensione
        std::filesystem::path path;
        AudioFileInfo info;
        unsigned firstChannel = 0;  // primo canale di uscita del lettore
        unsigned channels = 0;      // canali usati (1 o 2)
    };
    static constexpr unsigned kMaxBlock = 8192;
    static constexpr double kQueueSeconds = 1.0;

    explicit BackingPlayer(Mode mode);
    ~BackingPlayer();
    BackingPlayer(const BackingPlayer&) = delete;
    BackingPlayer& operator=(const BackingPlayer&) = delete;

    Mode mode() const { return mode_; }
    unsigned outputChannels() const { return mode_ == Mode::Stereo ? 2u : kMultiMaxChannels; }

    // --- Thread GUI ---------------------------------------------------------
    // Apre i file (Stereo: uno solo) e prepara la riproduzione dall'inizio.
    // I file in più rispetto ai canali disponibili vengono segnalati in 'warning'.
    bool load(const std::vector<std::filesystem::path>& files, std::string& error, std::string* warning = nullptr);
    void unload();
    // Frequenza del motore: chiamata da AudioEngine::prepare (motore fermo).
    void setOutputRate(unsigned sampleRate);
    void play();
    void pause();
    void stop();                       // pausa e ritorno al punto di inizio
    void seek(double seconds);
    // Punti di inizio e fine (secondi; fine <= 0 = fine del file) e loop.
    void setRange(double startSec, double endSec, bool loop);
    State state() const;
    double position() const;           // secondi (frequenza di uscita)
    double duration() const;           // del brano (la traccia più lunga)
    double startPoint() const;
    double endPoint() const;           // effettivo (fine del file se non impostato)
    bool loop() const;
    std::vector<Track> tracks() const;
    // Vero quando la coda è pronta per partire senza buchi (per i test).
    bool waitReady(double timeoutSec) const;
    uint64_t underruns() const;        // campioni mancanti (decodifica troppo lenta)

    // --- Thread audio -------------------------------------------------------
    // Scrive outputChannels() buffer da 'frames' campioni (silenzio se fermo) e,
    // se positions != nullptr, la posizione di ogni campione (-1 = silenzio).
    void render(float* const* out, unsigned frames, int64_t* positions) noexcept;

private:
    struct Impl;
    Mode mode_;
    std::unique_ptr<Impl> impl_;
};

// Click: battiti generati nel callback, al campione esatto. Se segue la base,
// il battito k cade a offset + k * 60/BPM secondi della posizione della base.
class ClickGenerator {
public:
    void prepare(unsigned sampleRate);
    void setSettings(const ClickSettings& s);   // thread GUI
    // Thread audio. positions: posizione della base per ogni campione (-1 =
    // base ferma) o nullptr. Senza "segui la base" il click gira da solo.
    void render(float* out, unsigned frames, const int64_t* positions) noexcept;
    int currentBeat() const { return beat_.load(std::memory_order_relaxed); }  // 0.. (-1 = fermo)

private:
    TripleBuffer<ClickSettings> in_;
    ClickSettings cur_;
    unsigned sampleRate_ = 48000;
    int64_t freePos_ = 0;         // contatore del click libero
    bool wasEnabled_ = false;
    int64_t lastFollowPos_ = -2;
    int burst_ = -1;              // campione dentro il suono del click (-1 = nessuno)
    bool burstAccent_ = false;
    double phase_ = 0;
    std::atomic<int> beat_{-1};
};

// ===========================================================================
// SPARTITO - Spartito che segue l'esecuzione (ScoreFollower.cpp)
// ===========================================================================
// Lo spartito arriva da un file MusicXML (.musicxml, .xml o compresso .mxl,
// esportato da MuseScore, Finale, Sibelius, Dorico...). Le posizioni sono in
// semiminime ("quarti") dall'inizio del brano, con ritornelli e volte già
// srotolati nell'ordine in cui si suona.
struct ScorePart {
    std::string id;
    std::string name;
};

struct ScoreNote {
    double onset = 0;   // quarti
    double dur = 0;     // quarti
    int midi = 60;      // altezza reale (trasposizione già applicata)
    int part = 0;       // indice in Score::parts
    bool tied = false;  // continuazione legata: nessun nuovo attacco
};

struct ScoreMeasure {
    std::string number;   // numero stampato ("12", "12a"...)
    int sourceIndex = 0;  // indice della battuta nel file (prima dei ritornelli)
    double start = 0;     // quarti
    double length = 4;    // quarti
    int beats = 4;        // indicazione di tempo, es. 6/8: beats 6, beatType 8
    int beatType = 4;
    // Come la dirige un direttore: 6/8, 9/8 e 12/8 in 2, 3 e 4 movimenti.
    int conductBeats() const;
    double beatUnit() const;  // quarti per movimento diretto
};

struct ScoreTempo {
    double pos = 0;    // quarti
    double bpm = 120;  // quarti al minuto
};

struct ScoreMark {
    enum class Kind : uint8_t { Rehearsal, Words, Dynamic, Tempo };
    double pos = 0;
    Kind kind = Kind::Words;
    std::string text;
};

struct Score {
    std::string title;
    std::string composer;
    std::vector<ScorePart> parts;
    std::vector<ScoreMeasure> measures;  // nell'ordine di esecuzione
    std::vector<ScoreNote> notes;        // ordinate per attacco
    std::vector<ScoreTempo> tempos;      // ordinati; almeno uno se ci sono battute
    std::vector<ScoreMark> marks;        // ordinati
    int sourceMeasures = 0;              // battute nel file (senza ritornelli)

    double length() const;               // quarti
    double bpmAt(double pos) const;
    double secondsAt(double pos) const;  // alle indicazioni di tempo dello spartito
    double posAtSeconds(double sec) const;
    int measureAt(double pos) const;     // -1 se non ci sono battute
    // Prima battuta suonata con quel numero stampato (-1 se non c'è).
    int findMeasure(const std::string& number) const;
};

// Ritornelli (barre di ripetizione con times) e volte (1., 2.). D.C., D.S. e
// Coda non vengono seguiti: segnalati negli avvisi.
bool parseMusicXml(std::string_view xml, Score& out, std::string& error,
                   std::vector<std::string>* warnings = nullptr);
// .mxl: archivio zip con META-INF/container.xml.
bool loadScore(const std::filesystem::path& file, Score& out, std::string& error,
               std::vector<std::string>* warnings = nullptr);

// Da dove arriva la posizione:
//  Audio = ascolto dei musicisti (rallenta con loro, si ferma quando si fermano);
//  Base  = posizione della base musicale (BACKING TRACK);
//  Free  = tempo fisso: non ascolta, va ai BPM impostati (o al tempo scritto).
enum class FollowMode : uint8_t { Audio, Backing, Free };
enum class FollowStatus : uint8_t { NoScore, Waiting, Following, Stopped, Lost, Ended };
const char* followStatusName(FollowStatus s);

inline constexpr int kFollowInputMaster = -2;  // somma del Master del software
inline constexpr int kFollowInputNone = -1;

struct FollowSettings {
    FollowMode mode = FollowMode::Audio;
    int input = 0;                 // ingresso fisico 0.., kFollowInputMaster
    uint64_t partMask = 0;         // parti da seguire (bit i = parte i); 0 = tutte
    float gateDb = -48.0f;         // sotto questo livello i musicisti "tacciono"
    float stopSec = 0.6f;          // silenzio dove lo spartito ha note -> fermo
    double backingOffsetSec = 0;   // Base: secondo della base dove inizia la battuta 1
    float freeTempo = 1.0f;        // Tempo fisso con fixedBpm 0: rapporto sul tempo dello spartito
    // Ascolto: quanto una nota suonata può essere lontana da quella scritta
    // (semitoni, 0..3) e contare ancora come "quella nota". Lo scopo è far
    // andare avanti il direttore, non controllare l'intonazione: più è alta,
    // più conta il tempo e meno le singole note (stonature, note sbagliate).
    float toleranceSemi = 1.0f;
    // Tempo fisso (ascolto spento): movimenti al minuto del direttore
    // (20..400); 0 = tempo scritto nello spartito per freeTempo.
    float fixedBpm = 0.0f;
};

struct FollowState {
    FollowStatus status = FollowStatus::NoScore;
    FollowMode mode = FollowMode::Audio;
    double pos = 0;            // quarti (già proiettata al momento della lettura)
    double bpm = 0;            // quarti al minuto, tempo attuale stimato
    double scoreBpm = 0;       // quarti al minuto scritti nello spartito
    double tempoRatio = 1;     // attuale / scritto
    float confidence = 0;      // 0..1
    float levelDb = -120;      // livello ascoltato
    int measure = -1;          // indice in Score::measures
    std::string measureNumber;
    int beat = 0;              // movimento diretto 1..beatsInMeasure (0 = nessuno)
    double beatPhase = 0;      // 0..1 dentro il movimento
    int beatsInMeasure = 0;
    double beatUnit = 1;       // quarti per movimento
    double beatSec = 0.5;      // durata attuale di un movimento
    std::string rehearsal;     // ultimo segno di chiamata (A, B, ...) passato
    std::string nextMark;      // prossima indicazione (lettera, dinamica, parole)
    double nextMarkBeats = 0;  // movimenti mancanti alla prossima indicazione
    uint64_t serial = 0;
};

// Spartito di un profilo di brano: file e impostazioni dell'inseguitore.
struct ScoreSetup {
    std::filesystem::path file;  // vuoto = nessuno spartito
    FollowSettings follow;
};
// Lo stesso oggetto JSON del profilo (config/spartito.json senza profilo).
std::string scoreSetupToJson(const ScoreSetup& sc, const std::filesystem::path& baseDir);
bool scoreSetupFromJson(std::string_view text, const std::filesystem::path& baseDir, ScoreSetup& out);

// Il callback audio copia l'ingresso scelto in una coda lock-free; un thread
// calcola un cromagramma ogni ~20 ms e aggiorna la posizione con un modello
// probabilistico (posizione + tempo): le note ascoltate vengono confrontate con
// quelle scritte attorno alla posizione attesa. Silenzio dove lo spartito ha
// note per più di stopSec = i musicisti si sono fermati: la posizione torna al
// punto in cui hanno smesso e aspetta. Le pause scritte vengono contate.
class ScoreFollower {
public:
    ScoreFollower();
    ~ScoreFollower();
    ScoreFollower(const ScoreFollower&) = delete;
    ScoreFollower& operator=(const ScoreFollower&) = delete;

    // --- Thread GUI ---------------------------------------------------------
    void setScore(std::shared_ptr<const Score> score);
    std::shared_ptr<const Score> score() const;
    void setSettings(const FollowSettings& s);
    FollowSettings settings() const;
    void start();               // Audio: in attesa del primo suono; Libero: parte
    void stop();                // ferma il cursore dov'è
    void locate(double pos);    // vai a una posizione (quarti) e riparti da lì
    bool running() const;
    // Base: posizione della base in secondi (chiamata dal timer della GUI).
    void setBackingClock(double seconds, bool playing);
    FollowState state() const;

    // --- Motore audio -------------------------------------------------------
    void prepare(unsigned sampleRate);       // motore fermo (alloca)
    int inputChannel() const noexcept { return input_.load(std::memory_order_relaxed); }
    void push(const float* data, unsigned frames) noexcept;  // thread audio

    void startThread();
    void stopThread();
    // Elabora l'audio in coda (thread di analisi; i test la chiamano
    // direttamente). Restituisce i passi di analisi eseguiti.
    unsigned processNow();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::atomic<int> input_{kFollowInputNone};
};

// ===========================================================================
// ACCORDATORE - Accordatore cromatico per gli strumenti (Tuner.cpp)
// ===========================================================================
// Rilevamento dell'altezza con il metodo di McLeod (funzione di differenza
// quadratica normalizzata, NSDF) calcolata con la FFT: funziona con violino,
// viola, violoncello, chitarra, basso, voce e fiati, dai 25 Hz ai 4,2 kHz.
inline constexpr float kTunerMinHz = 25.0f;
inline constexpr float kTunerMaxHz = 4200.0f;

enum class TunerNotation : uint8_t { Italian, English };  // Do Re Mi / C D E

// Nome della nota MIDI con l'ottava scientifica (La4 = A4 = 440 Hz):
// "La4", "Do#3" (Italian) o "A4", "C#3" (English). withOctave=false: solo "La".
std::string tunerNoteName(int midi, TunerNotation n, bool withOctave = true);

struct TunerInstrument {
    const char* name;
    std::vector<int> strings;  // note MIDI delle corde a vuoto, dalla più grave; vuoto = cromatico
};
// Cromatico, Violino, Viola, Violoncello, Contrabbasso, Chitarra, Basso 4 e 5
// corde, Ukulele, Mandolino. L'indice 0 è sempre il cromatico.
const std::vector<TunerInstrument>& tunerInstruments();

// Strumenti traspositori: la nota mostrata è quella scritta sulla parte.
struct TunerTranspose {
    const char* name;
    int semitones;  // da aggiungere alla nota reale per avere quella scritta
};
const std::vector<TunerTranspose>& tunerTransposes();

struct TunerSettings {
    int input = 0;                 // ingresso fisico 0.. (kFollowInputNone = spento)
    float referenceHz = 440.0f;    // La4 (415..466)
    int instrument = 0;            // indice in tunerInstruments()
    int string = -1;               // corda scelta; -1 = automatica (la più vicina)
    int transpose = 0;             // indice in tunerTransposes()
    TunerNotation notation = TunerNotation::Italian;
    float toleranceCents = 3.0f;   // dentro questo scarto = intonato (verde)
    float gateDb = -60.0f;         // sotto questo livello nessuna lettura
};
std::string tunerSettingsToJson(const TunerSettings& s);
bool tunerSettingsFromJson(std::string_view text, TunerSettings& out);

// Lettura di una frequenza rispetto alle impostazioni (nota o corda più vicina).
struct TunerReading {
    int midi = 69;        // nota reale di riferimento (la corda, se c'è)
    int written = 69;     // nota mostrata (trasposizione applicata)
    float cents = 0;      // scarto dalla nota di riferimento (+ = crescente)
    int string = -1;      // corda di riferimento, -1 = cromatico
    double targetHz = 440;
};
TunerReading tunerRead(double hz, const TunerSettings& s);
double tunerNoteHz(int midi, double referenceHz);

// Rilevatore di altezza su un blocco di campioni (alloca solo in prepare).
class PitchDetector {
public:
    PitchDetector();
    ~PitchDetector();
    PitchDetector(const PitchDetector&) = delete;
    PitchDetector& operator=(const PitchDetector&) = delete;
    // frameSize campioni per analisi (consigliati ~85 ms: 4096 a 48 kHz).
    void prepare(unsigned sampleRate, unsigned frameSize);
    unsigned frameSize() const { return n_; }
    // Restituisce i Hz (0 = nessuna altezza riconoscibile) e la chiarezza
    // 0..1 (quanto il segnale è periodico).
    double detect(const float* x, float& clarity, float minHz = kTunerMinHz, float maxHz = kTunerMaxHz) noexcept;

private:
    struct Fft;
    std::unique_ptr<Fft> fft_;
    unsigned sr_ = 48000, n_ = 0;
    std::vector<float> buf_, acf_, nsdf_;
};

struct TunerState {
    bool active = false;       // c'è una lettura da mostrare
    bool held = false;         // ultima lettura tenuta dopo che il suono è finito
    double hz = 0;
    TunerReading reading;
    float clarity = 0;
    float levelDb = -120;
    uint64_t serial = 0;
};

// Il callback audio copia l'ingresso scelto in una coda lock-free (solo
// mentre l'accordatore è acceso: schermata visibile); un thread analizza un
// blocco ogni ~20 ms e smussa la lettura (mediana + media mobile in cent).
class Tuner {
public:
    Tuner();
    ~Tuner();
    Tuner(const Tuner&) = delete;
    Tuner& operator=(const Tuner&) = delete;

    // --- Thread GUI ---------------------------------------------------------
    void setSettings(const TunerSettings& s);
    TunerSettings settings() const;
    void setEnabled(bool on);    // spento: nessuna copia dal callback, nessuna analisi
    bool enabled() const { return enabled_.load(std::memory_order_relaxed); }
    TunerState state() const;

    // --- Motore audio -------------------------------------------------------
    void prepare(unsigned sampleRate);  // motore fermo (alloca)
    int inputChannel() const noexcept {
        return enabled_.load(std::memory_order_relaxed) ? input_.load(std::memory_order_relaxed) : kFollowInputNone;
    }
    void push(const float* data, unsigned frames) noexcept;  // thread audio

    void startThread();
    void stopThread();
    // Elabora l'audio in coda (thread di analisi; i test la chiamano
    // direttamente). Restituisce le analisi eseguite.
    unsigned processNow();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::atomic<int> input_{0};
    std::atomic<bool> enabled_{false};
};

// ===========================================================================
// FASE 9 - Profili per brano, scene e scalette (MixerModel.cpp)
// ===========================================================================
// File JSON versionati. I percorsi delle basi dentro la cartella del profilo
// (o sotto di essa) vengono salvati relativi, gli altri assoluti: un profilo
// esportato con le sue basi resta valido ovunque venga copiato.
struct PlayerSetup {
    std::vector<std::filesystem::path> files;  // assoluti dopo il caricamento
    double startSec = 0, endSec = 0;           // fine 0 = fine del brano
    bool loop = false;
};

// Una scena memorizza lo stato completo di mixer e monitor (volumi, pan,
// mute, solo, routing, EQ e notch, basi e click) più click e punti di
// riproduzione: richiamarla applica tutto con la transizione scelta.
struct SceneData {
    std::string name;
    std::string mixerJson;          // MixerModel::toJson()
    ClickSettings click;
    PlayerSetup backing;            // solo punti e loop (i file sono del profilo)
    PlayerSetup multitrack;
};

struct SongProfile {
    static constexpr int kVersion = 1;
    std::string name;
    bool locked = false;
    bool autoPlay = false;          // la base parte da sola al cambio di brano
    std::string modified;           // data e ora dell'ultimo salvataggio
    std::string mixerJson;          // canali, Master, monitor, routing, EQ, notch, basi, click
    AnalyzerSettings analyzer;
    AntiLarsenSettings antiLarsen;
    RecordingSettings recording;
    ClickSettings click;
    PlayerSetup backing;
    PlayerSetup multitrack;
    ScoreSetup score;               // spartito che segue l'esecuzione
    std::vector<SceneData> scenes;
    int activeScene = -1;
};

// baseDir: cartella del file del profilo (per i percorsi relativi).
std::string profileToJson(const SongProfile& p, const std::filesystem::path& baseDir);
bool profileFromJson(std::string_view text, const std::filesystem::path& baseDir, SongProfile& out,
                     std::string& error, std::vector<std::string>* warnings = nullptr);
// File delle basi mancanti (da segnalare, il profilo si carica lo stesso).
std::vector<std::filesystem::path> missingFiles(const SongProfile& p);

// Profili in una cartella (Profiles/Songs): un file "Nome.json" per brano,
// copie di sicurezza in Backup/ (ultime kKeepBackups per profilo).
class ProfileStore {
public:
    static constexpr size_t kKeepBackups = 20;
    explicit ProfileStore(std::filesystem::path dir);
    const std::filesystem::path& dir() const { return dir_; }
    std::vector<std::string> list() const;                 // nomi in ordine alfabetico
    bool exists(const std::string& name) const;
    std::filesystem::path fileOf(const std::string& name) const;
    bool load(const std::string& name, SongProfile& out, std::string& error,
              std::vector<std::string>* warnings = nullptr) const;
    // Salva (backup del file precedente). Rifiuta se il profilo su disco è
    // bloccato, salvo force (usato da LOCK/UNLOCK).
    bool save(const SongProfile& p, std::string& error, bool force = false);
    bool saveAs(SongProfile& p, const std::string& newName, std::string& error);  // non sovrascrive
    bool duplicate(const std::string& name, const std::string& newName, std::string& error);
    bool rename(const std::string& name, const std::string& newName, std::string& error);
    // Elimina spostando il file in Backup/ (recuperabile); rifiuta se bloccato.
    bool remove(const std::string& name, std::string& error);
    bool setLocked(const std::string& name, bool locked, std::string& error);
    // Esporta in destDir/Nome/: profilo + basi copiate in Audio/ (percorsi relativi).
    bool exportTo(const std::string& name, const std::filesystem::path& destDir, std::filesystem::path& outDir,
                  std::string& error) const;
    // Importa un profilo esportato: copia JSON e basi (in Audio/Nome/), nome
    // reso unico se esiste già. Restituisce il nome usato.
    bool importFrom(const std::filesystem::path& file, std::string& nameOut, std::string& error);
    std::vector<std::filesystem::path> backups(const std::string& name) const;

private:
    bool writeFile(const SongProfile& p, const std::filesystem::path& file, std::string& error) const;
    void backup(const std::string& name) const;
    std::string uniqueName(const std::string& base) const;
    std::filesystem::path dir_;
};

// Scaletta: riferimenti ai profili per nome (nessuna copia).
struct Setlist {
    static constexpr int kVersion = 1;
    std::string name;
    std::vector<std::string> songs;
};
std::string setlistToJson(const Setlist& s);
bool setlistFromJson(std::string_view text, Setlist& out, std::string& error);

class SetlistStore {
public:
    explicit SetlistStore(std::filesystem::path dir);
    std::vector<std::string> list() const;
    bool exists(const std::string& name) const;
    bool load(const std::string& name, Setlist& out, std::string& error) const;
    bool save(const Setlist& s, std::string& error);
    bool rename(const std::string& name, const std::string& newName, std::string& error);
    bool remove(const std::string& name, std::string& error);
    // Esporta un progetto completo: scaletta + profili + basi in destDir/Nome/.
    bool exportProject(const Setlist& s, const ProfileStore& profiles, const std::filesystem::path& destDir,
                       std::filesystem::path& outDir, std::string& error) const;

private:
    std::filesystem::path dir_;
};

// Navigazione nella scaletta (indice -1 = nessun brano). Non esce dai limiti.
int setlistNext(const Setlist& s, int current);
int setlistPrevious(const Setlist& s, int current);

class AudioEngine {
public:
    static constexpr unsigned kMaxChannels = kMixerMaxChannels;

    AudioEngine();
    ~AudioEngine();
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // Avvia in modalità DEMO o hardware secondo 'settings'. In hardware, se
    // inputDevice è vuoto cerca lo L-8, poi il dispositivo predefinito.
    bool start(const AudioSettings& settings, std::string& error);
    void stop();
    EngineStatus status() const;
    bool isActive() const;

    unsigned inputChannels() const { return nIn_.load(); }
    unsigned outputChannels() const { return nOut_.load(); }
    std::string inputChannelName(unsigned ch) const;
    std::string outputChannelName(unsigned ch) const;

    MeterReading readInputMeter(unsigned ch);   // azzera il picco letto
    MeterReading readOutputMeter(unsigned ch);
    MeterReading readMasterMeter(unsigned side); // 0 = L, 1 = R (dopo il fader Master)
    void resetClips();

    // Fase 3: pubblica nuovi parametri del mixer (thread GUI). Il motore li
    // applica all'inizio del buffer successivo con rampe di 10 ms.
    void setMixer(const MixerSnapshot& snapshot);

    // Fase 5: parametri dei 4 bus monitor (stesso meccanismo di setMixer).
    void setMonitors(const MonitorSnapshot& snapshot);

    // Effetti d'insert degli ingressi fisici (stesso meccanismo di setMixer).
    void setEffects(const FxSnapshot& snapshot);
    MeterReading readFxMeter(unsigned ch);       // uscita della catena
    float fxGainReduction(unsigned ch) const;    // compressore, dB <= 0
    MeterReading readMonitorMeter(unsigned bus, unsigned side);  // dopo EQ e fader

    // Fase 4: analizzatore di spettro (ingressi e bus monitor). Il thread di
    // analisi parte con start() e si ferma con stop().
    SpectrumAnalyzer& analyzer();

    // Fase 7: registratore (ingressi, Master, monitor). stop() del motore
    // ferma anche una registrazione in corso.
    Recorder& recorder();

    // Fase 8: lettori di basi e click, sui canali virtuali del mixer.
    BackingPlayer& backing();       // BASE L/R (slot attivo)
    BackingPlayer& multitrack();    // TRACCIA 1-8 (slot attivo)
    // Fase 9: due slot di lettori. Il brano successivo si precarica nello slot
    // non attivo (nessun effetto sull'audio); setActiveSlot lo rende attivo e
    // dissolve il precedente in fadeSec, poi lo mette in pausa.
    BackingPlayer& backingSlot(int slot);
    BackingPlayer& multitrackSlot(int slot);
    int activeSlot() const;
    void setActiveSlot(int slot, float fadeSec);
    ClickGenerator& click();        // CLICK
    // Spartito che segue l'esecuzione (riceve l'ingresso scelto).
    ScoreFollower& follower();
    // Accordatore (riceve l'ingresso scelto mentre è acceso).
    Tuner& tuner();
    MeterReading readVirtualMeter(unsigned v);

    // Tono di prova su un'uscita (-1 = spento). Livello in dBFS.
    void setTestTone(int outputChannel, float frequencyHz, float levelDb);
    int testToneChannel() const { return toneChannel_.load(); }

    // Misura di latenza andata/ritorno: invia un impulso sull'uscita e lo cerca
    // sull'ingresso. Non bloccante: chiamare pollLatency() finché non è finita.
    bool startLatencyMeasurement(unsigned outputChannel, unsigned inputChannel, std::string& error);
    enum class LatencyState { Idle, Running, Done, TimedOut, TooNoisy };
    LatencyState pollLatency(double& latencyMs, unsigned& latencyFrames);

    // --- Nucleo di elaborazione (usato dal callback e dai test) -------------
    // prepare() alloca; process() non alloca, non blocca e non fa I/O.
    void prepare(unsigned sampleRate, unsigned maxFrames, unsigned nIn, unsigned nOut);
    void process(const float* in, float* out, unsigned frames, bool inputOverflow,
                 bool outputUnderflow) noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::atomic<unsigned> nIn_{0};
    std::atomic<unsigned> nOut_{0};
    std::atomic<int> toneChannel_{-1};

    friend struct EngineCallbacks;
};

// Percorso in UTF-8 da mostrare (path::string() su Windows può lanciare eccezioni).
std::string pathText(const std::filesystem::path& p);

// ---------------------------------------------------------------------------
// SCHEDA SD dello L-8 (lettura)
// ---------------------------------------------------------------------------
// Lo L-8 registra sulla scheda SD un progetto per cartella:
//   PROJECT/<nome>/TRACK01.WAV ... TRACK06.WAV   (mono, CH1-CH6)
//   PROJECT/<nome>/TRACK07_ST.WAV, TRACK08_ST.WAV (stereo, CH7-CH8)
//   PROJECT/<nome>/MASTER.WAV                     (stereo)
//   PROJECT/<nome>/L8PRJDATA.ZDT                  (impostazioni del progetto)
//   SOUND_PAD/...WAV, L8PADSETTING.ZST            (suoni dei pad)
// Nome predefinito del progetto: AAMMGG_HHMMSS. Oltre 2 GB lo L-8 continua in
// file _01, _02... Il PC vede la scheda come un disco quando lo L-8 è in
// RECORDER > SETTING > SD CARD > CARD READER (in quel modo non fa da scheda
// audio), oppure con un lettore di schede.
struct WavHeader {
    unsigned channels = 0;
    unsigned sampleRate = 0;
    unsigned bits = 0;
    bool floatFormat = false;
    uint64_t frames = 0;
    bool truncated = false;   // dati più corti di quanto dichiarato (registrazione interrotta)
    double seconds() const { return sampleRate ? static_cast<double>(frames) / sampleRate : 0.0; }
};
// Legge solo l'intestazione (RIFF/WAVE, anche WAVE_FORMAT_EXTENSIBLE): veloce anche su file di GB.
bool readWavHeader(const std::filesystem::path& file, WavHeader& out, std::string& error);

enum class SdFileRole { Track, Master, Pad, Other };

struct SdAudioFile {
    std::filesystem::path path;
    std::string name;            // nome del file
    SdFileRole role = SdFileRole::Other;
    int track = 0;               // numero di TRACKnn (primo della coppia per TRACK09_10), 0 altrimenti
    int trackEnd = 0;            // secondo canale della coppia (10 per TRACK09_10), 0 altrimenti
    int part = 0;                // 0 = primo file, 1 = _01 ... (continuazioni oltre 2 GB)
    uint64_t bytes = 0;
    bool valid = false;          // intestazione WAV letta
    std::string error;
    WavHeader wav;
    std::string label() const;   // "CH1", "CH7 ST", "MASTER", altrimenti il nome del file
};

struct SdProject {
    std::string name;
    std::filesystem::path dir;
    bool soundPad = false;       // la cartella SOUND_PAD (non un progetto)
    bool hasProjectData = false; // L8PRJDATA.ZDT presente
    std::vector<SdAudioFile> files;  // tracce 1-8 (con le parti), MASTER, altri
    uint64_t bytes = 0;          // tutti i file della cartella
    double seconds = 0;          // traccia più lunga (parti sommate)
    unsigned sampleRate = 0;     // del primo file valido
    unsigned bits = 0;
    std::string dateText;        // da AAMMGG_HHMMSS ("14/03/2019 18:48"), vuoto se rinominato
};

struct SdCardContent {
    std::filesystem::path root;  // cartella letta
    bool l8 = false;             // struttura dello L-8 riconosciuta
    std::vector<SdProject> projects;  // più recenti prima, SOUND PAD in fondo
    uint64_t bytes = 0;
};

// "190314_184820" -> "14/03/2019 18:48"; vuoto se il nome non è una data.
std::string sdProjectDateText(const std::string& name);
// Vero se la cartella contiene PROJECT/ o SOUND_PAD/ come li scrive lo L-8.
bool sdLooksLikeL8(const std::filesystem::path& root);
// root può essere la radice della scheda, la cartella PROJECT o una cartella di progetto.
SdCardContent scanSdCard(const std::filesystem::path& root);
// Dischi e punti di montaggio con la struttura dello L-8 (Windows: unità D:-Z:;
// Linux: /media, /run/media, /mnt; macOS: /Volumes).
std::vector<std::filesystem::path> findL8Cards();
std::string sdFormatBytes(uint64_t bytes);
std::string sdFormatDuration(double seconds);

// Copia in un thread, a blocchi (avanzamento e annullamento). Ogni file si
// scrive prima come .part e si rinomina solo a copia finita; un file già
// presente con la stessa misura si salta (copia ripresa dopo un'interruzione).
class SdCopyJob {
public:
    struct Item {
        std::filesystem::path from, to;
        uint64_t bytes = 0;
    };
    struct Progress {
        uint64_t done = 0, total = 0;
        size_t file = 0, files = 0, skipped = 0;
        std::string current;
        bool running = false, finished = false, cancelled = false;
        std::string error;
    };
    SdCopyJob() = default;
    ~SdCopyJob();
    SdCopyJob(const SdCopyJob&) = delete;
    SdCopyJob& operator=(const SdCopyJob&) = delete;

    bool start(std::vector<Item> items);  // false se una copia è già in corso
    void cancel();
    void wait();                          // attende la fine del thread
    bool running() const;
    Progress progress() const;

private:
    void run(std::vector<Item> items);
    mutable std::mutex mu_;
    Progress prog_;
    std::atomic<bool> cancel_{false};
    std::thread th_;
};
// File da copiare per un progetto (tutta la cartella, sottocartelle comprese)
// in destRoot/PROJECT/<nome>/ (SOUND_PAD in destRoot/SOUND_PAD/): la copia ha
// la stessa struttura della scheda e si rilegge con scanSdCard(destRoot).
std::vector<SdCopyJob::Item> sdCopyPlan(const SdProject& project, const std::filesystem::path& destRoot);

// ---------------------------------------------------------------------------
// Controllo remoto via web (telefono sullo stesso Wi-Fi o hotspot del PC)
// ---------------------------------------------------------------------------
// Il server HTTP gira in thread propri e non tocca mai il mixer né la GUI:
// - la GUI pubblica lo stato (JSON) con publishState();
// - i comandi ricevuti finiscono in una coda letta dalla GUI con takeCommands().
// Il callback audio non è coinvolto.

// Azioni della schermata LIVE, nello stesso ordine di MainWindow::LiveAction.
inline constexpr std::array<const char*, 8> kRemoteLiveActions = {
    "prevSong", "nextSong", "load", "play", "stop", "restart", "prevScene", "nextScene"};

struct RemoteCommand {
    enum class Type { Fader, Pan, Mute, Solo, MasterFader, MasterMute, SendLevel, SendMute, MonitorFader, MonitorMute, Live };
    Type type = Type::Fader;
    int strip = -1;    // indice globale della striscia (MixerModel::strip)
    int bus = -1;      // monitor 0..kMonitorBuses-1
    float value = 0;   // dB per fader e mandate, -1..1 per il pan
    bool on = false;   // mute / solo
    int action = -1;   // indice in kRemoteLiveActions
};

// Interpreta un comando JSON, per esempio {"t":"fader","s":3,"pos":0.76}
// ("pos" = corsa 0..1 del fader, oppure "v" = dB), {"t":"mute","s":2,"on":true},
// {"t":"send","m":0,"s":4,"pos":0.5}, {"t":"live","a":"nextSong"}.
// Controlla tipi e intervalli; l'esistenza della striscia la verifica la GUI.
bool parseRemoteCommand(const nlohmann::json& j, RemoteCommand& out, std::string& error);

// Indirizzo IPv4 di una scheda di rete attiva (loopback esclusa).
struct LocalAddress {
    std::string address;      // es. 192.168.137.1
    std::string interfaceName;
    bool hotspot = false;     // indirizzo tipico dell'hotspot di Windows o di NetworkManager
};
std::vector<LocalAddress> localIPv4Addresses();

// Pagina web per il telefono (web/remote.html, incorporata dalla build).
std::string_view remotePageHtml();
// Pagina del direttore per i musicisti (web/direttore.html).
std::string_view conductorPageHtml();

// Controlli sulle richieste dei browser (vedi RemoteServer.cpp).
bool sameOriginRequest(const std::string& origin, const std::string& host);
bool isLocalHostName(const std::string& hostHeader);
// PIN casuale di 6 cifre, proposto a chi non ne ha ancora scelto uno.
std::string randomRemotePin();

class RemoteServer {
public:
    RemoteServer();
    ~RemoteServer();
    RemoteServer(const RemoteServer&) = delete;
    RemoteServer& operator=(const RemoteServer&) = delete;

    // host "0.0.0.0" = tutte le schede di rete. port 0 = porta libera qualsiasi (test).
    bool start(const std::string& host, unsigned port, const std::string& pin, std::string& error);
    void stop();
    bool running() const;
    unsigned port() const;

    void publishState(std::string json);              // thread GUI
    // Spartito che segue: stato del direttore per /direttore (senza PIN, sola lettura).
    void publishScore(std::string json);              // thread GUI
    std::vector<RemoteCommand> takeCommands();        // thread GUI

    struct Client {
        std::string address;
        std::string agent;
        double secondsAgo = 0;
    };
    // Dispositivi che hanno fatto richieste autorizzate negli ultimi 'seconds' secondi.
    std::vector<Client> recentClients(double seconds) const;

    static constexpr size_t kMaxQueue = 1024;
    static constexpr int kMaxPinFailures = 5;    // poi 30 s di blocco per quell'indirizzo
    static constexpr int kMaxTotalPinFailures = 30;  // in un minuto, da tutti: 1 minuto di blocco per i nuovi

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace zl8
