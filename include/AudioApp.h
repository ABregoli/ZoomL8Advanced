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
/**
 * @brief Impostazioni del dispositivo audio e del motore.
 */
typedef struct AudioSettings
{
    std::string api = "auto";  // auto | wasapi | asio | alsa | pulse | jack
    std::string inputDevice;   // vuoto = predefinito / rilevamento L-8
    std::string outputDevice;
    unsigned sampleRate = 48000;      // L-8 via USB: solo 44100 o 48000
    unsigned bufferFrames = 256;      // potenza di 2, 32..4096
    bool demoMode = true;             // sorgenti virtuali, nessun hardware
    std::string mixerModel = "auto";  // auto | generic | id del catalogo (MixerProfile)
} AudioSettings;

/**
 * @brief Cartelle di profili, scalette e registrazioni.
 */
typedef struct PathSettings
{
    std::string profiles = "Profiles";
    std::string setlists = "Setlists";
    std::string recordings = "Recordings";
} PathSettings;

/**
 * @brief Dimensioni della finestra e schermata iniziale.
 */
typedef struct UiSettings
{
    int width = 1920;
    int height = 1080;
    std::string startScreen = "MIXER";
} UiSettings;

// Fase 4: impostazioni comuni degli analizzatori FFT.
inline constexpr unsigned kFftSizes[] = {1024, 2048, 4096, 8192};
/**
 * @brief Impostazioni comuni degli analizzatori FFT.
 */
typedef struct AnalyzerSettings
{
    unsigned fftSize = 4096;     // 1024 | 2048 | 4096 | 8192
    float averagingMs = 300.0f;  // media temporale (0 = nessuna), 0..5000
    float peakHoldSec = 2.0f;    // tempo di tenuta dei picchi (0 = infinito), 0..60
} AnalyzerSettings;

// Fase 6: sistema anti-Larsen (rilevamento sulle uscite monitor).
enum class AntiLarsenMode { Off, Assist, Auto };
/**
 * @brief Restituisce il nome della modalità anti-Larsen usato nei file di configurazione.
 * @param m Modalità anti-Larsen.
 * @return Il nome della modalità anti-Larsen usato nei file di configurazione.
 */
const char* antiLarsenModeName(AntiLarsenMode m);  // "off" | "assist" | "auto"
/**
 * @brief Impostazioni del sistema anti-Larsen.
 */
typedef struct AntiLarsenSettings
{
    AntiLarsenMode mode = AntiLarsenMode::Assist;  // Assist: solo suggerimenti
    float sensitivity = 0.5f;                      // 0 (prudente) .. 1 (sensibile)
    unsigned maxAutoFilters = 4;                   // notch che la modalità automatica può creare per uscita, 1..8
    float maxCutDb = -12.0f;                       // attenuazione massima dei notch automatici, -30..-3
} AntiLarsenSettings;

// Fase 7: registrazione.
enum class SampleFormat { Pcm16, Pcm24, Pcm32, Float32 };
/**
 * @brief Restituisce il nome del formato dei campioni usato nei file di configurazione.
 * @param f Formato dei campioni.
 * @return Il nome del formato dei campioni usato nei file di configurazione.
 */
const char* sampleFormatName(SampleFormat f);  // "pcm16" | "pcm24" | "pcm32" | "float32"
/**
 * @brief Converte il nome di un formato dei campioni nel valore corrispondente.
 * @param name Nome del formato.
 * @param out Formato riconosciuto.
 * @return true se il nome è riconosciuto, altrimenti false.
 */
bool sampleFormatFromName(std::string_view name, SampleFormat& out);
/**
 * @brief Restituisce il numero di bit per campione del formato.
 * @param f Formato dei campioni.
 * @return Il numero di bit per campione del formato.
 */
unsigned sampleFormatBits(SampleFormat f);
/**
 * @brief Formato e sorgenti da registrare.
 */
typedef struct RecordingSettings
{
    SampleFormat format = SampleFormat::Pcm24;
    bool inputs = true;     // ogni ingresso fisico (mono)
    bool master = true;     // Master stereo (dopo il fader, prima del limiter)
    bool monitors = false;  // i 4 mix monitor (stereo, dopo EQ e fader)
    bool backing = true;    // basi e singole tracce delle basi (Fase 8)
    bool click = false;     // click (Fase 8)
} RecordingSettings;

inline constexpr unsigned kMaxOutputPairs = 24;  // coppie di uscite (kMixerMaxChannels / 2)
/**
 * @brief Metronomo di RECORDING: segue la linea del tempo della registrazione, non passa dal mixer.
 */
typedef struct MetronomeSettings
{
    float bpm = 120.0f;         // 30..300
    unsigned beatsPerBar = 4;   // 1..12
    bool accent = true;         // primo movimento più acuto e più forte
    float levelDb = -6.0f;      // -40..0 dBFS
    unsigned countInBars = 1;   // battute di conteggio prima della registrazione, 0..2
} MetronomeSettings;

/**
 * @brief Riascolto e sovraincisione: uscita, volume e ritardo. Valgono per il PC, non per il brano.
 */
typedef struct ReviewSettings
{
    unsigned outputPair = 0;  // coppia di uscite: 0 = uscite 1-2, 1 = uscite 3-4...
    float levelDb = 0.0f;     // volume generale del riascolto, -40..6 dB
    float latencyMs = -1.0f;  // ritardo da compensare nella sovraincisione; -1 = automatico
    MetronomeSettings metronome;
} ReviewSettings;

/**
 * @brief Click / metronomo (Fase 8).
 */
typedef struct ClickSettings
{
    bool enabled = false;
    float bpm = 120.0f;        // 30..300
    unsigned beatsPerBar = 4;  // 1..12
    bool accent = true;        // primo movimento più acuto e più forte
    float levelDb = -6.0f;     // -40..0 dBFS (prima del canale CLICK del mixer)
    bool followPlayer = true;  // battiti agganciati alla posizione della base
    float offsetSec = 0.0f;    // posizione del primo battito nella base (0..10 s)
} ClickSettings;

/**
 * @brief Profili e scalette (Fase 9): preferenze dal vivo.
 */
typedef struct LiveSettings
{
    unsigned transitionMs = 100;  // 50, 100, 250 o 500 ms
    bool autosave = true;         // salva da solo il profilo modificato (se non bloccato)
    unsigned autosaveSec = 60;    // 15..600 s
    std::string lastProfile;      // riaperto all'avvio
    std::string lastSetlist;
} LiveSettings;

/**
 * @brief Verifica degli aggiornamenti su GitHub.
 */
typedef struct UpdateSettings
{
    bool checkAtStartup = true;
    bool autoInstall = true;  // all'avvio: scarica, ricompila e propone il riavvio
    std::string repository;   // "proprietario/nome"; vuoto = quello da cui è stato compilato (git origin)
} UpdateSettings;

/**
 * @brief Controllo remoto da telefono/tablet: web server nel programma.
 */
typedef struct RemoteSettings
{
    bool enabled = false;  // avvia il server all'avvio
    unsigned port = 8080;  // 1024..65535
    std::string pin;       // 0 o 4..8 cifre; vuoto = nessun codice
} RemoteSettings;

// Secondo monitor: finestra fissa sul secondo schermo, accanto alla finestra
// principale, con meter, spettro e spettrogramma del Master e stato del concerto.
inline constexpr int kMaxScreens = 16;
/**
 * @brief Impostazioni della finestra sul secondo schermo.
 */
typedef struct SecondScreenSettings
{
    bool enabled = false;     // finestra aperta (anche all'avvio)
    int screen = -1;          // schermo 0..kMaxScreens-1; -1 = automatico (uno diverso da quello principale)
    bool fullscreen = true;   // a tutto schermo sullo schermo scelto
    bool status = true;       // orologio, brano, scena, registrazione, base
    bool meters = true;       // meter di Master, monitor e ingressi
    bool spectrum = true;     // spettro del Master
    bool spectrogram = true;  // spettrogramma (cascata) del Master
    bool gpu = true;          // grafica disegnata dalla scheda video (OpenGL), se disponibile
} SecondScreenSettings;

/**
 * @brief Configurazione completa dell'applicazione.
 */
typedef struct AppConfig
{
    int version = kConfigVersion;
    AudioSettings audio;
    PathSettings paths;
    UiSettings ui;
    AnalyzerSettings analyzer;
    AntiLarsenSettings antiLarsen;
    RecordingSettings recording;
    ReviewSettings review;
    ClickSettings click;
    LiveSettings live;
    UpdateSettings updates;
    RemoteSettings remote;
    SecondScreenSettings secondScreen;
} AppConfig;

/**
 * @brief Esito di un'operazione di caricamento/validazione: gli avvisi non bloccano, gli errori sì.
 */
typedef struct ConfigResult
{
    bool ok = false;
    std::vector<std::string> warnings;
    std::string error;
} ConfigResult;

/**
 * @brief Legge un file JSON di configurazione.
 *
 * I campi mancanti prendono il valore predefinito, i valori fuori range vengono corretti e
 * segnalati negli avvisi. Un file con versione più recente di kConfigVersion viene rifiutato.
 * @param file Percorso del file.
 * @param out Risultato dell'operazione.
 * @return Esito del caricamento, con avvisi ed errore.
 */
ConfigResult loadConfig(const std::filesystem::path& file, AppConfig& out);

/**
 * @brief Interpreta una stringa JSON (usato da loadConfig e dai test).
 * @param jsonText Testo JSON.
 * @param out Risultato dell'operazione.
 * @return Esito dell'interpretazione, con avvisi ed errore.
 */
ConfigResult parseConfig(std::string_view jsonText, AppConfig& out);

/**
 * @brief Serializza in JSON (con formato e versione) e scrive in modo atomico (file temporaneo + rename) per non lasciare file troncati.
 * @param file Percorso del file.
 * @param cfg Configurazione dell'applicazione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool saveConfig(const std::filesystem::path& file, const AppConfig& cfg, std::string& error);
/**
 * @brief Serializza la configurazione in JSON.
 * @param cfg Configurazione dell'applicazione.
 * @return Testo JSON con formato e versione.
 */
std::string configToJson(const AppConfig& cfg);

/**
 * @brief Corregge i valori non validi; restituisce l'elenco delle correzioni.
 * @param cfg Configurazione dell'applicazione.
 * @return Elenco delle correzioni applicate.
 */
std::vector<std::string> sanitizeConfig(AppConfig& cfg);

// ---------------------------------------------------------------------------
// Cartelle dati dell'applicazione
// ---------------------------------------------------------------------------
/**
 * @brief Percorsi delle cartelle e dei file di dati dell'applicazione.
 */
typedef struct AppPaths
{
    std::filesystem::path root;           // cartella che contiene config/
    std::filesystem::path defaultConfig;  // config/default.json (modello, sola lettura)
    std::filesystem::path userConfig;     // config/user.json (impostazioni utente)
    std::filesystem::path profiles;
    std::filesystem::path setlists;
    std::filesystem::path recordings;
} AppPaths;

/**
 * @brief Cartella globale dei dati dell'utente, indipendente da dove sta il programma: Windows %APPDATA%\\ZoomL8Advanced, Linux $XDG_DATA_HOME (o ~/.local/share)/ ZoomL8Advanced, macOS ~/Library/Application Support/ZoomL8Advanced.
 *
 * La variabile ZL8_DATA_DIR la sostituisce. Vuota se non determinabile.
 * @return Cartella dei dati, vuota se non determinabile.
 */
std::filesystem::path globalDataDir();

/**
 * @brief Radice dei dati (config/, Profiles, Setlists, Recordings).
 *
 * Di norma la cartella globale: al primo avvio vi copia le impostazioni trovate accanto
 * all'eseguibile (migrateUserData) e a ogni avvio vi aggiorna il modello default.json. Con un file
 * "portable" accanto all'eseguibile, o se la cartella globale non è disponibile, resta la cartella
 * del programma.
 * @param executablePath Percorso dell'eseguibile.
 * @return Cartella radice dei dati.
 */
std::filesystem::path findDataRoot(const std::filesystem::path& executablePath);
/**
 * @brief Determina la radice dei dati usando la cartella globale indicata.
 * @param executablePath Percorso dell'eseguibile.
 * @param globalDir Cartella globale dei dati.
 * @return Cartella radice dei dati.
 */
std::filesystem::path findDataRoot(const std::filesystem::path& executablePath,
                                   const std::filesystem::path& globalDir);

/**
 * @brief Copia in "to" le impostazioni di "from" (i file .json di config/ tranne default.json, Profiles, Setlists) e vi sposta Recordings.
 *
 * Solo se "to" non ha ancora né user.json né mixer.json. Restituisce true se ha portato qualcosa.
 * @param from Percorso di origine.
 * @param to Percorso di destinazione.
 * @param log Messaggi sulle operazioni eseguite, facoltativo.
 * @return true se ha portato qualcosa, altrimenti false.
 */
bool migrateUserData(const std::filesystem::path& from, const std::filesystem::path& to,
                     std::vector<std::string>* log = nullptr);

/**
 * @brief Apre una sessione di impostazioni e ne crea il file di blocco.
 *
 * Impostazioni "salvate" e "in uso" (cartella config/). Durante l'uso user.json viene scritto
 * subito e il mixer va in mixer.autosave.json; la versione salvata è user.salvato.json +
 * mixer.json. Alla chiusura si sceglie: commitSettings (le modifiche diventano le salvate) o
 * revertSettings (si torna alle ultime salvate). sessione.lock rimasto = chiusura non regolare.
 * @param cfgDir Cartella config/.
 */
void beginSettingsSession(const std::filesystem::path& cfgDir);
/**
 * @brief Chiude regolarmente la sessione di impostazioni.
 * @param cfgDir Cartella config/.
 */
void endSettingsSession(const std::filesystem::path& cfgDir);
/**
 * @brief Indica se la sessione precedente non si è chiusa regolarmente.
 * @param cfgDir Cartella config/.
 * @return true se la sessione precedente non si è chiusa regolarmente, altrimenti false.
 */
bool settingsSessionInterrupted(const std::filesystem::path& cfgDir);
/**
 * @brief Indica se la sessione interrotta ha lasciato modifiche non salvate.
 * @param cfgDir Cartella config/.
 * @return true se la sessione interrotta ha lasciato modifiche non salvate, altrimenti false.
 */
bool interruptedSessionHasChanges(const std::filesystem::path& cfgDir);
/**
 * @brief Indica se le impostazioni dell'utente sono diverse da quelle salvate.
 * @param cfgDir Cartella config/.
 * @return true se le impostazioni dell'utente sono diverse da quelle salvate, altrimenti false.
 */
bool userSettingsChanged(const std::filesystem::path& cfgDir);                           // user.json diverso dal salvato
/**
 * @brief Rende salvate le impostazioni attuali dell'utente.
 * @param cfgDir Cartella config/.
 */
void commitUserSettings(const std::filesystem::path& cfgDir);                            // user.json attuale = salvato
/**
 * @brief Salva le impostazioni dell'utente e lo stato del mixer.
 * @param cfgDir Cartella config/.
 * @param mixerJson Stato del mixer in formato JSON.
 * @return true se il salvataggio riesce, altrimenti false.
 */
bool commitSettings(const std::filesystem::path& cfgDir, const std::string& mixerJson);  // vuoto = mixer invariato
/**
 * @brief Torna alle ultime impostazioni salvate.
 * @param cfgDir Cartella config/.
 */
void revertSettings(const std::filesystem::path& cfgDir);
/**
 * @brief Recupera e salva le modifiche di una sessione interrotta.
 * @param cfgDir Cartella config/.
 * @return true se il recupero riesce, altrimenti false.
 */
bool recoverSettings(const std::filesystem::path& cfgDir);  // modifiche di una sessione interrotta -> salvate
/**
 * @brief Scrive lo stato del mixer nel file di salvataggio automatico.
 * @param cfgDir Cartella config/.
 * @param mixerJson Stato del mixer in formato JSON.
 * @return true se la scrittura riesce, altrimenti false.
 */
bool autosaveMixer(const std::filesystem::path& cfgDir, const std::string& mixerJson);

/**
 * @brief Calcola i percorsi (relativi alla radice se non assoluti) e crea le cartelle mancanti.
 *
 * Restituisce false se una cartella non può essere creata.
 * @param root Cartella radice.
 * @param cfg Configurazione dell'applicazione.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool prepareAppPaths(const std::filesystem::path& root, const AppConfig& cfg,
                     AppPaths& out, std::string& error);

/**
 * @brief Carica user.json se esiste, altrimenti default.json, altrimenti i valori predefiniti interni.
 *
 * Non fallisce mai: gli avvisi spiegano cosa è successo.
 * @param paths Percorsi dell'applicazione.
 * @param out Risultato dell'operazione.
 * @return Esito del caricamento, con gli avvisi.
 */
ConfigResult loadEffectiveConfig(const AppPaths& paths, AppConfig& out);

// ===========================================================================
// FASE 2 - Strutture real-time
// ===========================================================================

// Coda lock-free a singolo produttore / singolo consumatore. La memoria viene
// allocata solo nel costruttore: push/pop sono sicuri nel callback audio.
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)  // padding voluto per alignas(64)
#endif
/**
 * @brief Coda lock-free a singolo produttore e singolo consumatore.
 */
template <typename T>
class SpscRing
{
private:
    std::unique_ptr<T[]> m_buf;
    size_t m_mask = 0;
    alignas(64) std::atomic<size_t> m_head{0};
    alignas(64) std::atomic<size_t> m_tail{0};

public:
/**
 * @brief Crea un oggetto SpscRing.
 * @param minCapacity Numero minimo di elementi.
 */
explicit SpscRing(size_t minCapacity)
{
    // Oltre metà dello spazio indirizzabile il raddoppio andrebbe in overflow.
    if(minCapacity >= (std::numeric_limits<size_t>::max() >> 1)){
        throw std::length_error("SpscRing: capacità troppo grande");
    }
    size_t cap = 2;
    while(cap < minCapacity + 1){
        cap <<= 1;
    }
    m_buf = std::make_unique<T[]>(cap);
    m_mask = cap - 1;
}
/**
 * @brief Restituisce il numero massimo di elementi che la coda può contenere.
 * @return Il numero massimo di elementi che la coda può contenere.
 */
size_t capacity() const
{
    return m_mask;
}
/**
 * @brief Restituisce il numero di elementi pronti da leggere.
 * @return Il numero di elementi pronti da leggere.
 */
size_t readAvailable() const
{
    return (m_head.load(std::memory_order_acquire) - m_tail.load(std::memory_order_relaxed)) & m_mask;
}
/**
 * @brief Restituisce il numero di elementi che si possono ancora scrivere.
 * @return Il numero di elementi che si possono ancora scrivere.
 */
size_t writeAvailable() const
{
    return capacity() - readAvailable();
}

/**
 * @brief Scrive fino a n elementi; restituisce quanti ne ha scritti.
 * @param data Elementi da scrivere.
 * @param n Numero di elementi da scrivere.
 * @return Numero di elementi scritti.
 */
size_t push(const T* data, size_t n)
{
    const size_t h = m_head.load(std::memory_order_relaxed);
    const size_t t = m_tail.load(std::memory_order_acquire);
    const size_t free = m_mask - ((h - t) & m_mask);
    if(n > free){
        n = free;
    }
    for(size_t i = 0; i < n; ++i){
        m_buf[(h + i) & m_mask] = data[i];
    }
    m_head.store((h + n) & m_mask, std::memory_order_release);
    return n;
}
/**
 * @brief Legge fino a n elementi; restituisce quanti ne ha letti.
 * @param data Memoria per gli elementi letti.
 * @param n Numero massimo di elementi da leggere.
 * @return Numero di elementi letti.
 */
size_t pop(T* data, size_t n)
{
    const size_t t = m_tail.load(std::memory_order_relaxed);
    const size_t h = m_head.load(std::memory_order_acquire);
    const size_t avail = (h - t) & m_mask;
    if(n > avail){
        n = avail;
    }
    for(size_t i = 0; i < n; ++i){
        data[i] = m_buf[(t + i) & m_mask];
    }
    m_tail.store((t + n) & m_mask, std::memory_order_release);
    return n;
}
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
/**
 * @brief Restituisce il nome leggibile del tipo di dispositivo.
 * @param k Tipo di dispositivo.
 * @return Il nome leggibile del tipo di dispositivo.
 */
const char* deviceKindName(DeviceKind k);

/**
 * @brief Disposizione dei canali USB di un mixer.
 */
typedef struct MixerLayout
{
    /**
     * @brief Canale di ritorno di una coppia di uscite USB.
     */
    typedef struct Return
    {
        const char* channel;  // canale del mixer su cui rientrano due uscite USB ("CH7", "CH9/10")
        int firstInput;       // ingresso USB (sinistro) che porta quel canale; -1 = nessuno
    } Return;
    std::span<const char* const> inputs;  // nomi, nell'ordine in cui arrivano al PC
    unsigned masterLeft;                  // ingresso MASTER L (MASTER R è il successivo)
    unsigned firstStereo;                 // da qui in poi gli ingressi sono coppie L/R
    std::array<Return, 2> returns;        // USB 1-2 e USB 3-4
    bool orderConfirmed;                  // false: ordine dedotto, da verificare sul mixer

    /**
     * @brief Indica se l'ingresso fa parte della coppia MASTER.
     * @param i Indice dell'ingresso.
     * @return true se l'ingresso fa parte della coppia MASTER, altrimenti false.
     */
    bool isMaster(size_t i) const
    {
        return i == masterLeft || i == masterLeft + 1u;
    }
    /**
     * @brief Restituisce il lato stereo di un ingresso.
     *
     * -1 = lato sinistro di una coppia, +1 = destro, 0 = canale mono.
     * @param i Indice dell'ingresso.
     * @return -1 = lato sinistro di una coppia, +1 = destro, 0 = canale mono.
     */
    int side(size_t i) const
    {
        if(i >= inputs.size()){
            return 0;
        }
        if(isMaster(i)){
            return i == masterLeft ? -1 : 1;
        }
        return i < firstStereo ? 0 : (i - firstStereo) % 2 == 0 ? -1
                                                                : 1;
    }
    /**
     * @brief Indica se l'ingresso porta un canale di ritorno USB.
     * @param i Indice dell'ingresso.
     * @return true se l'ingresso porta un canale di ritorno USB, altrimenti false.
     */
    bool isReturn(size_t i) const
    {
        for(const auto& r : returns){
            if(r.firstInput >= 0 && (i == static_cast<size_t>(r.firstInput) || i == static_cast<size_t>(r.firstInput) + 1)){
                return true;
            }
        }
        return false;
    }
} MixerLayout;

/**
 * @brief Modello di mixer o interfaccia del catalogo.
 */
typedef struct MixerProfile
{
    std::string_view id;      // nei file di configurazione: non cambiarlo
    std::string_view family;  // modello base (le varianti di canali hanno la stessa famiglia)
    const char* name;         // per l'utente
    DeviceKind kind;
    std::string_view brand;     // parole della marca nel nome del dispositivo ("a|b")
    std::string_view names;     // nomi del modello ("l-8|l8"); vuoto = variante, solo a mano
    unsigned inputs;            // canali USB verso il PC (0 = non verificato)
    unsigned outputs;           // canali USB dal PC (0 = non verificato)
    const char* rates;          // frequenze via USB (testo; vuoto = non verificate)
    const MixerLayout* layout;  // nullptr = canali generici
    bool stereoMix;             // ha un modo USB a 2 canali con il solo MASTER
    const char* note;
} MixerProfile;

inline constexpr std::string_view kGenericMixerId = "generic";
/**
 * @brief Restituisce il catalogo dei mixer e delle interfacce conosciute.
 * @return Il catalogo dei mixer e delle interfacce conosciute.
 */
std::span<const MixerProfile> mixerCatalog();
/**
 * @brief Cerca un modello del catalogo per identificativo.
 * @param id Identificativo.
 * @return Modello trovato, nullptr se sconosciuto.
 */
const MixerProfile* findMixerProfile(std::string_view id);  // nullptr se sconosciuto
/**
 * @brief Restituisce il modello di riferimento, lo Zoom L-8.
 * @return Il modello di riferimento, lo Zoom L-8.
 */
const MixerProfile& referenceMixer();                       // Zoom L-8 (simulato in DEMO)
/**
 * @brief Riconosce il modello dal nome del dispositivo audio.
 * @param deviceName Nome del dispositivo audio.
 * @return Modello riconosciuto, nullptr se generico.
 */
const MixerProfile* detectMixer(const std::string& deviceName);
/**
 * @brief Modello da usare per un dispositivo: 'setting' è audio.mixerModel ("auto", "generic" o un id), 'detected' il modello riconosciuto dal nome.
 * @param setting Modello impostato nella configurazione.
 * @param detected Modello riconosciuto dal nome del dispositivo.
 * @param inputs Numero di ingressi.
 * @return Modello da usare, nullptr se generico.
 */
const MixerProfile* chooseMixer(const std::string& setting, const MixerProfile* detected, unsigned inputs);
/**
 * @brief Nomi dei canali: quelli del mixer se la disposizione è nota, altrimenti "In N"/"Out N".
 * @param mixer Modello di mixer, nullptr se generico.
 * @param index Indice del canale.
 * @return Nome del canale di ingresso.
 */
std::string mixerInputName(const MixerProfile* mixer, unsigned index);
/**
 * @brief Restituisce il nome di un canale di uscita del mixer.
 * @param mixer Modello di mixer, nullptr se generico.
 * @param index Indice del canale.
 * @return Il nome di un canale di uscita del mixer.
 */
std::string mixerOutputName(const MixerProfile* mixer, unsigned index);
/**
 * @brief Testo del pulsante che manda MONITOR 1 e 2 sui ritorni USB ("RITORNO CH7 / CH8").
 * @param mixer Modello di mixer, nullptr se generico.
 * @return Testo del pulsante.
 */
std::string returnRoutingLabel(const MixerProfile* mixer);
/**
 * @brief Verifica se una parola compare nel testo come parola a sé.
 *
 * true se 'word' compare in 'text' come parola a sé ("l-8" non è in "vol-8" né in "l-80").
 * @param text Testo in cui cercare.
 * @param word Parola da cercare.
 * @return true se la parola compare, altrimenti false.
 */
bool hasWord(std::string_view text, std::string_view word);

/**
 * @brief Caratteristiche di un dispositivo audio rilevato.
 */
typedef struct AudioDeviceInfo
{
    unsigned id = 0;  // id RtAudio (può cambiare dopo una riconnessione)
    std::string name;
    unsigned inputs = 0;
    unsigned outputs = 0;
    std::vector<unsigned> sampleRates;
    unsigned preferredSampleRate = 0;
    bool defaultInput = false;
    bool defaultOutput = false;
    const MixerProfile* mixer = nullptr;  // modello riconosciuto dal nome
} AudioDeviceInfo;

/**
 * @brief Rilevamento e scelta dei dispositivi audio.
 */
class ZoomL8Device
{
public:
    // Frequenze provate da zl8_diag (comuni ai mixer LiveTrak via USB).
    static constexpr unsigned kUsbSampleRates[] = {44100, 48000};

/**
 * @brief API audio compilate in questa build (nomi brevi RtAudio: "asio", "wasapi", "alsa", "pulse", "jack"...).
 * @return Nomi delle API disponibili.
 */
static std::vector<std::string> compiledApis();
/**
 * @brief API scelta con "auto": quella in cui il mixer mostra più ingressi, altrimenti la prima con dispositivi.
 * @param api Nome breve dell'API audio.
 * @return Nome dell'API da usare.
 */
static std::string resolveApi(const std::string& api);
/**
 * @brief Elenca i dispositivi di un'API.
 *
 * Non usare dal callback audio.
 * @param api Nome breve dell'API audio.
 * @param error Messaggio in caso di errore.
 * @return Dispositivi trovati, elenco vuoto in caso di errore.
 */
static std::vector<AudioDeviceInfo> listDevices(const std::string& api, std::string& error);

/**
 * @brief Miglior dispositivo del catalogo: prima i mixer Zoom LiveTrak, poi le interfacce e i registratori Zoom, poi i mixer di altre marche; a parità, quello con più ingressi.
 * @param devices Dispositivi fra cui scegliere.
 * @return Dispositivo scelto, vuoto se nessuno è nel catalogo.
 */
static std::optional<AudioDeviceInfo> findMixer(const std::vector<AudioDeviceInfo>& devices);
/**
 * @brief Cerca per nome esatto, poi per sottostringa.
 *
 * Vuoto = predefinito.
 * @param devices Dispositivi fra cui scegliere.
 * @param name Nome del dispositivo.
 * @param wantInput true per cercare un ingresso, false per un'uscita.
 * @return Dispositivo trovato, vuoto se non c'è.
 */
static std::optional<AudioDeviceInfo> findByName(const std::vector<AudioDeviceInfo>& devices,
                                                 const std::string& name, bool wantInput);
};

// ---------------------------------------------------------------------------
// Aggiornamenti da GitHub (ZoomL8Device.cpp). Il programma si compila dai
// sorgenti: "aggiornare" significa scaricare i nuovi sorgenti (git pull) e
// ricompilare. La verifica confronta il commit compilato con il branch su
// GitHub (API compare) e la versione con l'ultima release pubblicata.
// ---------------------------------------------------------------------------
/**
 * @brief Dati della compilazione usati per cercare gli aggiornamenti.
 */
typedef struct BuildInfo
{
    std::string version;        // ZL8_VERSION_STRING
    std::string commit;         // SHA completo del commit compilato ("" se ignoto)
    std::string branch;         // branch compilato ("" se ignoto)
    bool localChanges = false;  // sorgenti modificati rispetto al commit
    std::string sourceDir;      // cartella dei sorgenti (per git pull)
    std::string binaryDir;      // cartella di compilazione CMake (per ricompilare)
    std::string buildConfig;    // Debug, Release... ("" con i generatori a configurazione singola)
    std::string cmakeCommand;   // cmake usato per configurare
} BuildInfo;

/**
 * @brief Risultato della verifica degli aggiornamenti.
 */
typedef struct UpdateInfo
{
    bool checked = false;              // la verifica è arrivata fino a GitHub
    bool available = false;            // ci sono modifiche o una release più recente
    int aheadBy = 0;                   // commit nuovi sul branch
    bool notPublished = false;         // il commit compilato non è su GitHub
    std::string comparedWith;          // branch usato per il confronto
    std::vector<std::string> commits;  // prime righe dei messaggi (più recenti per primi)
    std::string latestRelease;         // tag dell'ultima release ("" se nessuna)
    bool newerRelease = false;
    std::string pageUrl;  // pagina da aprire nel browser
    std::string error;    // rete assente, curl mancante, limite API...
    std::string summary;  // testo per l'utente
} UpdateInfo;

/**
 * @brief Esegue un programma (senza shell) e ne raccoglie stdout e stderr.
 *
 * Su Windows nessuna finestra di console. false se non può partire. lowPriority: priorità bassa
 * (compilazione mentre l'audio gira).
 * @param args Programma e argomenti.
 * @param output Testo prodotto dal programma.
 * @param exitCode Codice di uscita del programma eseguito.
 * @param error Messaggio in caso di errore.
 * @param lowPriority true per eseguire con priorità bassa.
 * @return true se il programma è partito, altrimenti false.
 */
bool runProgram(const std::vector<std::string>& args, std::string& output, int& exitCode, std::string& error,
                bool lowPriority = false);
/**
 * @brief GET HTTPS con curl (incluso in Windows 10/11 e nelle distribuzioni Linux).
 * @param url Indirizzo web.
 * @param body Contenuto della risposta.
 * @param httpStatus Codice di stato HTTP.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool httpGet(const std::string& url, std::string& body, int& httpStatus, std::string& error);
/**
 * @brief Confronta due versioni nella forma 1.2.3.
 *
 * Confronto di versioni "1.2.3" (prefisso v ammesso): <0, 0, >0.
 * @param a Prima versione.
 * @param b Seconda versione.
 * @return Valore negativo, zero o positivo se a è precedente, uguale o successiva a b.
 */
int compareVersions(const std::string& a, const std::string& b);
/**
 * @brief Interpreta la risposta di GitHub sul confronto fra commit.
 *
 * Analisi delle risposte dell'API di GitHub (separate per i test).
 * @param json Testo JSON.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool parseCompareResponse(std::string_view json, UpdateInfo& out, std::string& error);
/**
 * @brief Estrae versione e indirizzo dell'ultima release dalla risposta di GitHub.
 * @param json Testo JSON.
 * @param tag Nome della release.
 * @param url Indirizzo della pagina della release.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool parseReleaseResponse(std::string_view json, std::string& tag, std::string& url, std::string& error);
/**
 * @brief Verifica se ci sono aggiornamenti. Bloccante.
 *
 * Verifica completa (bloccante: chiamarla da un thread).
 * @param repository Repository nella forma proprietario/nome.
 * @param build Dati della compilazione.
 * @return Risultato della verifica.
 */
UpdateInfo checkForUpdates(const std::string& repository, const BuildInfo& build);

/**
 * @brief Registra la fase di chiusura in corso.
 *
 * Fase di chiusura in corso (testo statico), per capire dove si blocca un'uscita che non termina.
 * Thread-safe.
 * @param stage Nome della fase, come testo statico.
 */
void setShutdownStage(const char* stage);
/**
 * @brief Restituisce la fase di chiusura in corso.
 * @return La fase di chiusura in corso.
 */
const char* shutdownStage();
/**
 * @brief Aggiorna i sorgenti con git pull --ff-only.
 *
 * git pull --ff-only nella cartella dei sorgenti.
 * @param sourceDir Cartella dei sorgenti.
 * @param output Testo prodotto dal programma.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool pullSources(const std::string& sourceDir, std::string& output, std::string& error);

/**
 * @brief Costruisce il comando che ricompila il programma.
 *
 * Aggiornamento completo: dopo git pull si ricompila il programma con "cmake --build <binaryDir>
 * --target ZoomL8Advanced" (priorità bassa). Su Windows l'eseguibile in uso viene rinominato in
 * .old per poterlo sostituire (e ripristinato se la compilazione fallisce). Un programma
 * installato con cmake --install (fuori dalla cartella di compilazione) viene reinstallato nello
 * stesso prefisso. Bloccante: chiamarla da un thread.
 * @param b Dati della compilazione.
 * @return Programma e argomenti da eseguire.
 */
std::vector<std::string> rebuildCommand(const BuildInfo& b);
/**
 * @brief Ricompila il programma e, se serve, lo reinstalla.
 * @param b Dati della compilazione.
 * @param exe Percorso dell'eseguibile.
 * @param output Testo prodotto dal programma.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool rebuildProgram(const BuildInfo& b, const std::filesystem::path& exe, std::string& output, std::string& error);
/**
 * @brief Restituisce il percorso dell'eseguibile in uso.
 * @return Il percorso dell'eseguibile in uso.
 */
std::filesystem::path currentExecutable();
/**
 * @brief Restituisce il percorso con cui viene conservato il vecchio eseguibile.
 * @param exe Percorso dell'eseguibile.
 * @return Il percorso con cui viene conservato il vecchio eseguibile.
 */
std::filesystem::path oldExecutablePath(const std::filesystem::path& exe);
/**
 * @brief Elimina il vecchio eseguibile rimasto da un aggiornamento.
 * @param exe Percorso dell'eseguibile.
 */
void removeOldExecutable(const std::filesystem::path& exe);  // all'avvio
/**
 * @brief Avvia un programma staccato da questo (riavvio dopo l'aggiornamento).
 * @param exe Percorso dell'eseguibile.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool launchDetached(const std::filesystem::path& exe, std::string& error);


// ===========================================================================
// FASE 2 - Motore audio (AudioEngine.cpp)
// ===========================================================================
enum class EngineState { Stopped, Running, Demo, Reconnecting, Error };
/**
 * @brief Restituisce il nome leggibile dello stato del motore.
 * @param s Stato del motore.
 * @return Il nome leggibile dello stato del motore.
 */
const char* engineStateName(EngineState s);

/**
 * @brief Stato del motore audio mostrato all'utente.
 */
typedef struct EngineStatus
{
    EngineState state = EngineState::Stopped;
    std::string api;
    std::string inputDevice;
    std::string outputDevice;
    const MixerProfile* mixer = nullptr;  // modello in uso (nullptr = generico)
    unsigned sampleRate = 0;
    unsigned bufferFrames = 0;
    unsigned inputs = 0;
    unsigned outputs = 0;
    double streamLatencyMs = 0;  // dichiarata dal driver
    uint64_t callbacks = 0;
    uint64_t inputOverflows = 0;
    uint64_t outputUnderflows = 0;
    uint64_t reconnections = 0;
    uint64_t deviceLosses = 0;     // dispositivo perso (spento o scollegato)
    float dspLoad = 0;             // tempo di calcolo / durata del buffer (0..1+)
    float limiterReductionDb = 0;  // riduzione massima recente del limiter
    std::string message;           // ultimo errore o avviso
} EngineStatus;

/**
 * @brief Lettura di un misuratore di livello.
 */
typedef struct MeterReading
{
    float peak = 0;     // lineare, picco dall'ultima lettura (decadimento in GUI)
    float rms = 0;      // lineare, finestra ~300 ms
    bool clip = false;  // memorizzato finché non viene azzerato
} MeterReading;

inline constexpr unsigned kMixerMaxChannels = 48;

/**
 * @brief Generatore delle sorgenti virtuali della modalità DEMO.
 */
class DemoSource
{
private:
    unsigned m_master = 0;
    unsigned m_sampleRate = 48000;
    unsigned m_channels = 0;
    uint64_t m_frame = 0;
    uint32_t m_rng = 0x12345678u;
    std::array<double, kMixerMaxChannels> m_phase{};
    std::array<std::array<float, 7>, kMixerMaxChannels> m_pink{};

public:
/**
 * @brief Prepara il generatore per frequenza e canali.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param channels Numero di canali da generare.
 */
void prepare(unsigned sampleRate, unsigned channels);
/**
 * @brief Riempie 'channels' canali non interleaved (canale c a out + c*frames).
 * @param out Memoria per i campioni prodotti.
 * @param channels Numero di canali.
 * @param frames Numero di campioni per canale.
 */
void render(float* out, unsigned channels, unsigned frames) noexcept;
/**
 * @brief Imposta gli ingressi MASTER simulati.
 *
 * Ingressi MASTER simulati (rumore basso); L-8: 0 e 1.
 * @param left Indice dell'ingresso sinistro della coppia MASTER.
 */
void setMaster(unsigned left)
{
    m_master = left;
}
};

/**
 * @brief Limiter di protezione sull'uscita: attacco istantaneo, rilascio 80 ms, tetto -0,3 dBFS, più un clamp finale che garantisce |x| <= tetto.
 */
class OutputLimiter
{
private:
    float m_ceiling = 0.966f;
    float m_gain = 1.0f;
    float m_releaseCoef = 0.999f;
    float m_lastReductionDb = 0;

public:
/**
 * @brief Prepara il limiter e ne imposta il tetto.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param ceilingDb Livello massimo in uscita, in dBFS.
 */
void prepare(unsigned sampleRate, float ceilingDb = -0.3f);
/**
 * @brief Applica il limiter ai canali, modificandoli sul posto.
 * @param channels Canali da elaborare.
 * @param nChannels Numero di canali.
 * @param frames Numero di campioni per canale.
 */
void process(float* const* channels, unsigned nChannels, unsigned frames) noexcept;
/**
 * @brief Restituisce la riduzione massima dell'ultimo blocco, in dB.
 * @return La riduzione massima dell'ultimo blocco, in dB.
 */
float lastReductionDb() const
{
    return m_lastReductionDb;
}
/**
 * @brief Restituisce il tetto di uscita, come guadagno lineare.
 * @return Il tetto di uscita, come guadagno lineare.
 */
float ceiling() const
{
    return m_ceiling;
}
};

// ===========================================================================
// FASE 3 - Mixer (MixerModel.cpp)
// ===========================================================================

/**
 * @brief Scambio lock-free di un blocco di parametri dal thread GUI al thread audio (triplo buffer): write() e read() non allocano e non bloccano mai; il lettore vede sempre l'ultima versione completa pubblicata.
 */
template <typename T>
class TripleBuffer
{
private:
    static constexpr int kDirty = 4;
    static constexpr int kIndex = 3;
    T m_buf[3]{};
    int m_back = 0;             // scrittore
    std::atomic<int> m_mid{1};  // condiviso
    int m_front = 2;            // lettore

public:
/**
 * @brief Pubblica un nuovo valore.
 *
 * Solo il thread scrittore.
 * @param value Valore da pubblicare.
 */
void write(const T& value)
{
    m_buf[m_back] = value;
    const int prev = m_mid.exchange(m_back | kDirty, std::memory_order_acq_rel);
    m_back = prev & kIndex;
}
/**
 * @brief Legge l'ultimo valore pubblicato.
 *
 * Solo il thread lettore. Restituisce true se c'era un valore nuovo.
 * @param out Risultato dell'operazione.
 * @return true se c'era un valore nuovo, altrimenti false.
 */
bool read(T& out)
{
    if(!(m_mid.load(std::memory_order_relaxed) & kDirty)){
        return false;
    }
    const int prev = m_mid.exchange(m_front, std::memory_order_acq_rel);
    m_front = prev & kIndex;
    out = m_buf[m_front];
    return true;
}
};

// Fase 8: canali virtuali (basi e click) in coda ai canali del mixer, a
// indici fissi del motore: i primi kPhysicalMaxChannels sono ingressi fisici.
inline constexpr unsigned kVirtualChannels = 11;
inline constexpr unsigned kVirtualBase = kMixerMaxChannels - kVirtualChannels;  // 37: L-20 = 22 ingressi, mixer USB fino a 32
inline constexpr unsigned kPhysicalMaxChannels = kVirtualBase;
inline constexpr unsigned kVirtBackingL = 0;    // base stereo L
inline constexpr unsigned kVirtBackingR = 1;    // base stereo R
inline constexpr unsigned kVirtMultiFirst = 2;  // multitraccia: 8 canali mono
inline constexpr unsigned kMultiMaxChannels = 8;
inline constexpr unsigned kVirtClick = kVirtMultiFirst + kMultiMaxChannels;  // 10
/**
 * @brief Restituisce il nome predefinito di un canale virtuale.
 * @param v Indice del canale virtuale.
 * @return Il nome predefinito di un canale virtuale.
 */
std::string virtualChannelDefaultName(unsigned v);
inline constexpr float kFaderMinDb = -90.0f;  // valore usato per "-inf"
inline constexpr float kFaderMaxDb = 10.0f;   // corsa massima del fader (+10 dB come lo L-8)

/**
 * @brief Converte un livello in dB in guadagno lineare.
 * @param db Livello in dB.
 * @return Guadagno lineare.
 */
float dbToGain(float db);  // kFaderMinDb o meno -> 0
/**
 * @brief Converte un guadagno lineare in dB.
 * @param gain Guadagno lineare.
 * @return Livello in dB.
 */
float gainToDb(float gain);
/**
 * @brief Calcola i guadagni sinistro e destro per una posizione di pan.
 *
 * Legge di pan a potenza costante (-3 dB al centro). pan: -1 sinistra .. +1 destra.
 * @param pan Posizione, da -1 a +1.
 * @param left Guadagno del lato sinistro.
 * @param right Guadagno del lato destro.
 */
void panGains(float pan, float& left, float& right);
/**
 * @brief Converte la corsa del fader in dB.
 *
 * Corsa del fader (0..1) <-> dB, scala simile a quella stampata sullo L-8.
 * @param pos Corsa del fader, 0..1.
 * @return Livello in dB.
 */
float faderPosToDb(float pos);
/**
 * @brief Converte un livello in dB nella corsa del fader.
 * @param db Livello in dB.
 * @return Corsa del fader, 0..1.
 */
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
/**
 * @brief Restituisce il nome del modello di corpo acustico.
 * @param m Modello di corpo acustico.
 * @return Il nome del modello di corpo acustico.
 */
const char* bodyModelName(BodyModel m);
/**
 * @brief Restituisce il nome del tipo di saturazione.
 * @param t Tipo di saturazione.
 * @return Il nome del tipo di saturazione.
 */
const char* driveTypeName(DriveType t);

/**
 * @brief Impostazioni della catena di effetti di un canale.
 */
typedef struct FxSettings
{
    bool enabled = false;   // catena accesa (spenta = segnale diretto)
    float inputDb = 0.0f;   // -12..+24
    float outputDb = 0.0f;  // -24..+12
    /**
     * @brief Parametri del compressore.
     */
    typedef struct Comp
    {
        bool on = false;
        float thresholdDb = -24.0f;  // -60..0
        float ratio = 3.0f;          // 1..20
        float attackMs = 10.0f;      // 0,5..100
        float releaseMs = 150.0f;    // 20..1000
        float makeupDb = 0.0f;       // 0..24
    } Comp;
    Comp comp;
    /**
     * @brief Cassa armonica: risonanze del corpo di uno strumento acustico (modi A0, B1-, B1+, "bridge hill"...) sommate al segnale del piezo.
     */
    typedef struct Body
    {
        bool on = false;
        BodyModel model = BodyModel::Violin;
        float mix = 0.7f;        // 0 = solo piezo, 1 = solo corpo
        float size = 1.0f;       // 0,8..1,3: corpo più grande = risonanze più basse
        float resonance = 0.5f;  // 0..1: durata delle risonanze
        float piezo = 0.5f;      // 0..1: correzione del suono nasale e frizzante del piezo
    } Body;
    Body body;
    /**
     * @brief Parametri della saturazione.
     */
    typedef struct Drive
    {
        bool on = false;
        DriveType type = DriveType::Tube;
        float amount = 0.3f;   // 0..1 (fino a +36 dB prima della saturazione)
        float tone = 0.5f;     // 0..1: filtro dopo la saturazione 1,2..12 kHz
        float mix = 1.0f;      // 0..1: parallelo (pulito + saturato)
        float levelDb = 0.0f;  // -24..+12
    } Drive;
    Drive drive;
    /**
     * @brief Parametri dell'equalizzazione finale.
     */
    typedef struct Tone
    {
        bool on = false;
        float lowCutHz = 80.0f;   // 20..300 (passa-alto)
        float warmthDb = 0.0f;    // -12..+12, campana a 250 Hz
        float presenceDb = 0.0f;  // -12..+12, campana a 2,5 kHz
        float airDb = 0.0f;       // -12..+12, shelving da 8 kHz
    } Tone;
    Tone tone;
    /**
     * @brief Parametri del chorus.
     */
    typedef struct Chorus
    {
        bool on = false;
        float rateHz = 0.8f;  // 0,1..5
        float depth = 0.4f;   // 0..1
        float mix = 0.35f;    // 0..1
    } Chorus;
    Chorus chorus;
    /**
     * @brief Parametri del delay.
     */
    typedef struct Delay
    {
        bool on = false;
        float timeMs = 350.0f;  // 20..1500
        float feedback = 0.3f;  // 0..0,9
        float tone = 0.5f;      // 0..1: ripetizioni più scure o più chiare
        float mix = 0.2f;       // 0..1
    } Delay;
    Delay delay;
    /**
     * @brief Parametri del riverbero.
     */
    typedef struct Reverb
    {
        bool on = false;
        float size = 0.6f;         // 0..1
        float damping = 0.5f;      // 0..1
        float preDelayMs = 20.0f;  // 0..200
        float mix = 0.2f;          // 0..1
    } Reverb;
    Reverb reverb;
} FxSettings;
/**
 * @brief Riporta i valori nei limiti (NaN compresi).
 * @param fx Impostazioni da correggere.
 */
void sanitizeFx(FxSettings& fx);
/**
 * @brief Confronta due catene di effetti.
 * @param a Prima catena.
 * @param b Seconda catena.
 * @return true se le impostazioni sono uguali, altrimenti false.
 */
bool operator==(const FxSettings& a, const FxSettings& b);
/**
 * @brief JSON di una catena (in mixer.json, nei profili e nei preset Profiles/Effetti).
 * @param fx Impostazioni della catena di effetti.
 * @return Oggetto JSON della catena.
 */
nlohmann::json fxSettingsToJson(const FxSettings& fx);
/**
 * @brief Legge una catena di effetti da un oggetto JSON.
 *
 * Campi assenti: si conserva il valore attuale.
 * @param j Oggetto JSON.
 * @param fx Impostazioni da aggiornare.
 */
void fxSettingsFromJson(const nlohmann::json& j, FxSettings& fx);
/**
 * @brief Preset di una catena come file a sé.
 * @param fx Impostazioni della catena di effetti.
 * @param name Nome del preset.
 * @param description Descrizione del preset.
 * @return Testo JSON del preset.
 */
std::string fxPresetToJson(const FxSettings& fx, const std::string& name, const std::string& description = {});
/**
 * @brief Legge le impostazioni degli effetti da un preset JSON.
 * @param text Testo da elaborare.
 * @param fx Impostazioni lette.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool fxPresetFromJson(std::string_view text, FxSettings& fx, std::string& error);

/**
 * @brief Preset di effetti personalizzato dell'utente.
 *
 * Preset personalizzati dell'utente (Profiles/Effetti, file .json): nome libero (l'etichetta
 * mostrata nel menu, anche con accenti), descrizione facoltativa. Il nome del file è ricavato dal
 * nome; il nome vero sta nel file.
 */
typedef struct FxUserPreset
{
    std::string name;
    std::string description;
    FxSettings fx;
    std::filesystem::path file;
} FxUserPreset;
/**
 * @brief Archivio dei preset di effetti dell'utente.
 */
class FxPresetStore
{
private:
    std::filesystem::path m_dir;

public:
/**
 * @brief Crea un oggetto FxPresetStore.
 * @param dir Cartella da usare.
 */
explicit FxPresetStore(std::filesystem::path dir)
    : m_dir(std::move(dir))
{}
/**
 * @brief Restituisce la cartella dei preset.
 * @return La cartella dei preset.
 */
const std::filesystem::path& dir() const
{
    return m_dir;
}
/**
 * @brief Preset validi in ordine alfabetico (senza distinzione maiuscole/minuscole).
 * @return Preset trovati.
 */
std::vector<FxUserPreset> list() const;
/**
 * @brief Preset con questo nome (maiuscole/minuscole ignorate), se esiste.
 * @param name Nome del preset.
 * @return Preset trovato, vuoto se non esiste.
 */
std::optional<FxUserPreset> find(const std::string& name) const;
/**
 * @brief Salva un preset.
 *
 * Crea o, con overwrite, sostituisce. Scrittura atomica (file temporaneo + rename).
 * @param name Nome del preset.
 * @param description Descrizione del preset.
 * @param fx Impostazioni della catena di effetti.
 * @param overwrite true per sostituire un preset esistente.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool save(const std::string& name, const std::string& description, const FxSettings& fx, bool overwrite,
          std::string& error) const;
/**
 * @brief Rinomina un preset.
 * @param oldName Nome attuale.
 * @param newName Nuovo nome.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool rename(const std::string& oldName, const std::string& newName, std::string& error) const;
/**
 * @brief Elimina un preset.
 * @param name Nome del preset.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool remove(const std::string& name, std::string& error) const;
/**
 * @brief Nome di file sicuro su Windows e Linux (solo ASCII).
 * @param name Nome del preset.
 * @return Nome del file senza estensione.
 */
static std::string fileStem(const std::string& name);
};

/**
 * @brief Preset di effetti pronto.
 *
 * Preset pronti, pensati per il violino elettrico.
 */
typedef struct FxPreset
{
    const char* name;
    const char* description;
    FxSettings fx;
} FxPreset;
/**
 * @brief Restituisce i preset pronti.
 * @return I preset pronti.
 */
const std::vector<FxPreset>& builtinFxPresets();

/**
 * @brief Catena di effetti mono per il thread audio. prepare() alloca le linee di ritardo; process() non alloca, non blocca e non fa I/O.
 *
 * I parametri vengono inseguiti in ~30 ms; accensione, spegnimento e cambio di modello/tipo di
 * ogni blocco avvengono con una dissolvenza di 20 ms: niente click.
 */
class FxChain
{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

public:
/**
 * @brief Crea un oggetto FxChain.
 */
FxChain();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~FxChain();
/**
 * @brief Trasferisce lo stato da un altro oggetto FxChain.
 */
FxChain(FxChain&&) noexcept;
/**
 * @brief Trasferisce lo stato da un altro oggetto.
 * @return Riferimento a questo oggetto.
 */
FxChain& operator=(FxChain&&) noexcept;
/**
 * @brief Prepara gli effetti e alloca le linee di ritardo.
 * @param sampleRate Frequenza di campionamento in Hz.
 */
void prepare(double sampleRate);
/**
 * @brief Imposta i parametri da raggiungere gradualmente.
 * @param fx Impostazioni della catena di effetti.
 */
void setTarget(const FxSettings& fx) noexcept;
/**
 * @brief Elabora un blocco di campioni mono.
 *
 * in e out possono coincidere.
 * @param in Campioni di ingresso.
 * @param out Memoria per i campioni prodotti.
 * @param frames Numero di campioni per canale.
 */
void process(const float* in, float* out, unsigned frames) noexcept;
/**
 * @brief Indica se la catena sta modificando il segnale.
 *
 * false: catena spenta e dissolvenza finita (out sarebbe uguale a in).
 * @return true se la catena sta modificando il segnale, altrimenti false.
 */
bool active() const noexcept;
/**
 * @brief Riduzione di guadagno del compressore nell'ultimo buffer (dB, <= 0).
 * @return Riduzione di guadagno in dB, minore o uguale a zero.
 */
float gainReductionDb() const noexcept;
};

/**
 * @brief Parametri delle catene degli ingressi fisici per il motore (POD).
 */
typedef struct FxSnapshot
{
    unsigned channels = 0;
    FxSettings ch[kPhysicalMaxChannels]{};
} FxSnapshot;

/**
 * @brief Impostazioni di una striscia del mixer.
 */
typedef struct ChannelStrip
{
    std::string name;
    float faderDb = 0.0f;
    float pan = 0.0f;  // -1 .. +1
    bool mute = false;
    bool solo = false;
    // Cosa è collegato al canale (schermata STAGE e strisce del mixer).
    std::string label;     // descrizione libera, es. "Voce Marco"
    std::string source;    // tipo di sorgente (icona), es. "vox"; vedi sourceTypes()
    float stageX = -1.0f;  // posizione sulla mappa del palco 0..1; < 0 = non posizionato
    float stageY = -1.0f;
    // Effetti d'insert (solo ingressi fisici; ignorati sui canali virtuali).
    FxSettings fx;
} ChannelStrip;

/**
 * @brief Tipo di sorgente, con nome e icona.
 *
 * Libreria dei tipi di sorgente (microfoni e strumenti) per le icone.
 */
typedef struct SourceType
{
    const char* id;
    const char* name;
    const char* shortName;  // per i pulsanti piccoli della libreria
} SourceType;
/**
 * @brief Restituisce l'elenco dei tipi di sorgente.
 * @return L'elenco dei tipi di sorgente.
 */
const std::vector<SourceType>& sourceTypes();
/**
 * @brief Cerca un tipo di sorgente per identificativo.
 * @param id Identificativo.
 * @return Tipo trovato, nullptr se sconosciuto.
 */
const SourceType* findSourceType(const std::string& id);

/**
 * @brief Impostazioni del Master.
 */
typedef struct MasterStrip
{
    float faderDb = 0.0f;
    bool mute = false;
    int outLeft = 0;  // uscita fisica (0 = prima); -1 = nessuna
    int outRight = 1;
} MasterStrip;

/**
 * @brief Parametri effettivi per il motore audio (calcolati dal modello, POD).
 */
typedef struct MixerSnapshot
{
    unsigned channels = 0;
    float gainL[kMixerMaxChannels]{};  // fader x pan x mute/solo
    float gainR[kMixerMaxChannels]{};
    float masterGain = 1.0f;
    int outLeft = -1;
    int outRight = -1;
    float rampSec = 0.01f;  // durata della rampa verso questi valori (Fase 9: 0,05-0,5 s)
} MixerSnapshot;

// ===========================================================================
// FASE 5 - EQ parametrico e bus monitor (DSPProcessor.cpp, MixerModel.cpp)
// ===========================================================================
inline constexpr unsigned kMonitorBuses = 4;

enum class EqType : uint8_t { HighPass, LowShelf, Peak, HighShelf, LowPass, Notch };
/**
 * @brief Restituisce il nome del tipo di filtro.
 * @param t Tipo di filtro.
 * @return Il nome del tipo di filtro.
 */
const char* eqTypeName(EqType t);

/**
 * @brief Banda dell'equalizzatore.
 */
typedef struct EqBand
{
    EqType type = EqType::Peak;
    bool enabled = false;
    float freq = 1000.0f;  // Hz, 20..20000
    float gainDb = 0.0f;   // -24..+24 (Notch: attenuazione, -60..0; HPF/LPF: ignorato)
    float q = 1.0f;        // 0,1..40
} EqBand;

// Disposizione fissa delle bande di ogni uscita monitor.
inline constexpr unsigned kEqPeaks = 8;
inline constexpr unsigned kEqNotches = 8;
inline constexpr unsigned kEqBandHpf = 0;
inline constexpr unsigned kEqBandLowShelf = 1;
inline constexpr unsigned kEqBandFirstPeak = 2;
inline constexpr unsigned kEqBandHighShelf = kEqBandFirstPeak + kEqPeaks;  // 10
inline constexpr unsigned kEqBandLpf = kEqBandHighShelf + 1;               // 11
inline constexpr unsigned kEqBandFirstNotch = kEqBandLpf + 1;              // 12
inline constexpr unsigned kEqBands = kEqBandFirstNotch + kEqNotches;       // 20

/**
 * @brief Impostazioni complete di un equalizzatore.
 */
typedef struct EqSettings
{
    bool bypass = false;
    std::array<EqBand, kEqBands> bands{};
    /**
     * @brief Restituisce l'equalizzatore predefinito, con tutte le bande spente.
     *
     * HPF, low shelf, 8 peak (63 Hz..8 kHz), high shelf, LPF, 8 notch: tutti spenti.
     * @return L'equalizzatore predefinito, con tutte le bande spente.
     */
    static EqSettings defaults();
} EqSettings;
/**
 * @brief Riporta tipo e valori nei limiti (il tipo di ogni posizione è fisso).
 * @param eq Equalizzatore da modificare.
 */
void sanitizeEq(EqSettings& eq);

/**
 * @brief Coefficienti biquad normalizzati (a0 = 1), formule RBJ "Audio EQ Cookbook".
 */
typedef struct BiquadCoeffs
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
} BiquadCoeffs;
/**
 * @brief Calcola i coefficienti di un filtro biquad.
 * @param type Tipo di filtro.
 * @param freq Frequenza in Hz.
 * @param gainDb Guadagno in dB.
 * @param q Fattore Q del filtro.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @return Coefficienti normalizzati.
 */
BiquadCoeffs designBiquad(EqType type, double freq, double gainDb, double q, double sampleRate);
/**
 * @brief Calcola la risposta in ampiezza di un biquad.
 *
 * Risposta in ampiezza (dB) di un biquad e dell'intero EQ (bande attive).
 * @param c Coefficienti del filtro.
 * @param hz Frequenza in Hz.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @return Ampiezza in dB alla frequenza indicata.
 */
double biquadMagnitudeDb(const BiquadCoeffs& c, double hz, double sampleRate);
/**
 * @brief Calcola la risposta in ampiezza dell'intero equalizzatore.
 * @param eq Impostazioni dell'equalizzatore.
 * @param hz Frequenza in Hz.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @return Ampiezza in dB delle bande attive alla frequenza indicata.
 */
double eqResponseDb(const EqSettings& eq, double hz, double sampleRate);

/**
 * @brief EQ stereo per il thread audio: nessuna allocazione.
 *
 * Le variazioni dei parametri vengono inseguite in ~30 ms (frequenza e Q in scala logaritmica,
 * coefficienti ricalcolati ogni 32 campioni); l'accensione, lo spegnimento e il cambio di tipo di
 * una banda avvengono con una dissolvenza: niente click.
 */
class EqProcessor
{
private:
    /**
     * @brief Stato di elaborazione di una banda.
     */
    typedef struct Band
    {
        EqBand target;
        EqType type = EqType::Peak;
        double freq = 1000, gain = 0, q = 1;
        float mix = 0, mixTarget = 0;
        bool converged = true;
        BiquadCoeffs c;
        double z[2][2]{};
    } Band;
    std::array<Band, kEqBands> m_bands{};
    double m_sampleRate = 48000;
    double m_smooth = 0.05;

/**
 * @brief Aggiorna i coefficienti di una banda verso i valori richiesti.
 * @param b Banda da aggiornare.
 */
void update(Band& b) noexcept;

public:
/**
 * @brief Prepara l'equalizzatore per la frequenza di campionamento.
 * @param sampleRate Frequenza di campionamento in Hz.
 */
void prepare(double sampleRate);
/**
 * @brief Imposta l'equalizzazione da raggiungere gradualmente.
 * @param eq Impostazioni dell'equalizzatore.
 */
void setTarget(const EqSettings& eq) noexcept;
/**
 * @brief Applica l'equalizzazione a un blocco stereo o mono, sul posto.
 * @param left Campioni del lato sinistro.
 * @param right Campioni del lato destro, nullptr per il mono.
 * @param frames Numero di campioni per canale.
 */
void process(float* left, float* right, unsigned frames) noexcept;  // right può essere nullptr
/**
 * @brief Indica se nessuna banda è attiva.
 * @return true se nessuna banda è attiva, altrimenti false.
 */
bool idle() const noexcept;                                         // nessuna banda attiva
};

/**
 * @brief Mandata di un ingresso verso un monitor.
 */
typedef struct MonitorSend
{
    float levelDb = kFaderMinDb;  // -inf = ingresso non mandato a questo monitor
    float pan = 0.0f;
    bool mute = false;
    bool solo = false;
} MonitorSend;

/**
 * @brief Impostazioni di un bus monitor.
 */
typedef struct MonitorBus
{
    std::string name;
    float faderDb = 0.0f;
    bool mute = false;
    bool mono = false;  // mono: pan ignorato, stesso segnale su L e R
    int outLeft = -1;   // uscita fisica; -1 = nessuna
    int outRight = -1;
    std::vector<MonitorSend> sends;                            // uno per ingresso
    std::vector<MonitorSend> hiddenSends;                      // mandate di canali non presenti sul dispositivo attuale
    std::array<MonitorSend, kVirtualChannels> virtualSends{};  // Fase 8: basi e click
    EqSettings eq = EqSettings::defaults();
} MonitorBus;

/**
 * @brief Parametri effettivi dei bus monitor per il motore (POD).
 */
typedef struct MonitorSnapshot
{
    /**
     * @brief Parametri effettivi di un bus.
     */
    typedef struct Bus
    {
        float gainL[kMixerMaxChannels]{};  // mandata x pan x fader del bus x mute/solo
        float gainR[kMixerMaxChannels]{};
        int outLeft = -1;
        int outRight = -1;
        bool mono = false;
        EqSettings eq;
    } Bus;
    unsigned channels = 0;
    Bus bus[kMonitorBuses];
    float rampSec = 0.01f;
} MonitorSnapshot;

/**
 * @brief Modello del mixer (thread GUI).
 *
 * Non conosce FLTK né RtAudio.
 */
class MixerModel
{
private:
    std::vector<ChannelStrip> m_channels;
    std::array<ChannelStrip, kVirtualChannels> m_virtual = defaultVirtual();
    // Canali salvati oltre quelli del dispositivo attuale: conservati e
    // riscritti nel file, tornano in uso con un dispositivo più grande.
    std::vector<ChannelStrip> m_hidden;
    MasterStrip m_master;
    std::array<MonitorBus, kMonitorBuses> m_monitors = defaultMonitors();
    const MixerProfile* m_mixer = nullptr;
    /**
     * @brief Impostazioni che dipendono dalla disposizione dei canali, per modello.
     */
    typedef struct ModelState
    {
        std::vector<ChannelStrip> channels;  // nascosti compresi
        std::array<std::vector<MonitorSend>, kMonitorBuses> sends;
    } ModelState;
    std::map<std::string, ModelState, std::less<>> m_otherModels;  // id -> modelli non in uso
    /**
     * @brief Uscita richiesta ma non disponibile sul dispositivo attuale.
     */
    typedef struct OutFit
    {
        int parked = -2;   // uscita voluta ma non disponibile (-2 = nessuna)
        int applied = -2;  // valore impostato dall'ultimo fitOutputs
    } OutFit;
    OutFit m_fitL, m_fitR;
    std::array<OutFit, kMonitorBuses * 2> m_fitMon{};

/**
 * @brief Restituisce la chiave con cui salvare le impostazioni di un modello.
 * @param m Modello di mixer, nullptr se generico.
 * @return La chiave con cui salvare le impostazioni di un modello.
 */
static std::string modelKey(const MixerProfile* m)
{
    return m ? std::string(m->id) : std::string(kGenericMixerId);
}
/**
 * @brief Crea una striscia con i valori predefiniti del modello.
 * @param m Modello di mixer, nullptr se generico.
 * @param i Indice dell'ingresso.
 * @param name Nome da usare.
 * @return Striscia predefinita.
 */
static ChannelStrip defaultStrip(const MixerProfile* m, size_t i, const std::string& name);
/**
 * @brief Stato iniziale di 'to' a partire da quello di un altro modello.
 * @param from Stato di partenza.
 * @param fromMixer Modello di origine.
 * @param to Modello di destinazione.
 * @param n Numero di canali del dispositivo.
 * @return Stato adattato al nuovo modello.
 */
static ModelState convertState(const ModelState& from, const MixerProfile* fromMixer, const MixerProfile* to, size_t n);
/**
 * @brief Restituisce lo stato dei canali e delle mandate del modello in uso.
 * @return Lo stato dei canali e delle mandate del modello in uso.
 */
ModelState currentState() const;
/**
 * @brief Applica uno stato salvato ai canali e alle mandate.
 * @param st Stato da applicare.
 * @param n Numero di canali del dispositivo.
 */
void useState(const ModelState& st, size_t n);
/**
 * @brief Restituisce i bus monitor predefiniti.
 * @return I bus monitor predefiniti.
 */
static std::array<MonitorBus, kMonitorBuses> defaultMonitors();
/**
 * @brief Serializza un bus monitor.
 * @param m Bus monitor.
 * @return Oggetto JSON del bus.
 */
static nlohmann::json busToJson(const MonitorBus& m);
/**
 * @brief Legge un bus monitor da un oggetto JSON.
 * @param j Oggetto JSON.
 * @param m Bus monitor da aggiornare.
 */
static void busFromJson(const nlohmann::json& j, MonitorBus& m);

public:
    // v2 (Fase 5): aggiunti i bus monitor. I file v1 restano leggibili.
    static constexpr int kFormatVersion = 2;

/**
 * @brief Adatta i canali al dispositivo.
 *
 * Con lo stesso modello mantiene le impostazioni dei canali esistenti e usa 'names' per quelli
 * nuovi. Se il modello cambia, le impostazioni del precedente restano da parte (e nel file) e
 * tornano quando lo si ricollega; per un modello mai usato i canali con lo stesso nome (CH1,
 * CH2...) si portano dietro le loro impostazioni. Gli ingressi MASTER nascono sempre in MUTE:
 * rimandarli al Master creerebbe un anello (uscita USB -> canale -> MASTER -> ingresso USB ->
 * uscita USB...).
 * @param names Nomi dei canali.
 * @param mixer Modello di mixer, nullptr se generico.
 */
void setChannels(const std::vector<std::string>& names, const MixerProfile* mixer);
/**
 * @brief Restituisce il modello di mixer in uso, nullptr se generico.
 * @return Il modello di mixer in uso, nullptr se generico.
 */
const MixerProfile* mixer() const
{
    return m_mixer;
}

/**
 * @brief Restituisce il numero di ingressi fisici.
 * @return Il numero di ingressi fisici.
 */
size_t size() const
{
    return m_channels.size();
}
/**
 * @brief Restituisce la striscia modificabile di un ingresso fisico.
 * @param i Indice dell'ingresso.
 * @return La striscia modificabile di un ingresso fisico.
 */
ChannelStrip& channel(size_t i)
{
    return m_channels.at(i);
}
/**
 * @brief Restituisce la striscia di un ingresso fisico.
 * @param i Indice dell'ingresso.
 * @return La striscia di un ingresso fisico.
 */
const ChannelStrip& channel(size_t i) const
{
    return m_channels.at(i);
}
/**
 * @brief Restituisce il Master modificabile.
 * @return Il Master modificabile.
 */
MasterStrip& master()
{
    return m_master;
}
/**
 * @brief Restituisce il Master.
 * @return Il Master.
 */
const MasterStrip& master() const
{
    return m_master;
}
/**
 * @brief Indica se almeno una striscia è in solo.
 * @return true se almeno una striscia è in solo, altrimenti false.
 */
bool anySolo() const;
/**
 * @brief Indica se un canale è udibile, considerati mute e solo.
 *
 * true se il canale è udibile (mute e solo considerati).
 * @param i Indice dell'ingresso.
 * @return true se un canale è udibile, considerati mute e solo, altrimenti false.
 */
bool audible(size_t i) const;

/**
 * @brief Calcola i parametri del mixer per il motore audio.
 * @return Parametri effettivi dei canali e del Master.
 */
MixerSnapshot snapshot() const;
/**
 * @brief Calcola i parametri degli effetti per il motore audio.
 *
 * Effetti d'insert degli ingressi fisici.
 * @return Parametri degli effetti degli ingressi fisici.
 */
FxSnapshot fxSnapshot() const;

/**
 * @brief Restituisce un bus monitor modificabile.
 *
 * Fase 5: bus monitor, indipendenti dal Master e dai fader dei canali (mandate pre-fader: né il
 * Master né i fader/mute del MIXER li cambiano).
 * @param b Indice del monitor.
 * @return Un bus monitor modificabile.
 */
MonitorBus& monitor(size_t b)
{
    return m_monitors.at(b);
}
/**
 * @brief Restituisce un bus monitor.
 * @param b Indice del monitor.
 * @return Un bus monitor.
 */
const MonitorBus& monitor(size_t b) const
{
    return m_monitors.at(b);
}
/**
 * @brief Indica se almeno una mandata del monitor è in solo.
 * @param b Indice del monitor.
 * @return true se almeno una mandata del monitor è in solo, altrimenti false.
 */
bool monitorAnySolo(size_t b) const;
/**
 * @brief Calcola i parametri dei monitor per il motore audio.
 * @return Parametri effettivi dei bus monitor.
 */
MonitorSnapshot monitorSnapshot() const;
/**
 * @brief Avviso se il bus rimanda al mixer un ingresso che già contiene la sua uscita (canale di ritorno di USB 1-2 o 3-4, MASTER): anello audio.
 *
 * Vuoto = ok.
 * @param b Indice del monitor.
 * @return Testo dell'avviso, vuoto se non c'è un anello.
 */
std::string monitorLoopWarning(size_t b) const;
/**
 * @brief Imposta il ritorno dei monitor sui canali USB del mixer.
 *
 * Ritorno sui canali USB del mixer (L-8: CH7 e CH8): MONITOR 1 -> USB 1-2, MONITOR 2 -> USB 3-4.
 * Toglie da quei due bus le mandate che creerebbero un anello (MASTER e canali di ritorno), apre
 * gli altri ingressi a -6 dB se il bus non ne mandava ancora nessuno, libera le uscite 1-4 dagli
 * altri monitor e dal Master. Restituisce il numero di ritorni impostati (0 = mixer senza ritorni
 * conosciuti o senza uscite, 1 = solo USB 1-2, 2 = tutti e due).
 * @param outputs Numero di uscite disponibili.
 * @return Numero di ritorni impostati, da 0 a 2.
 */
unsigned applyReturnRouting(unsigned outputs);
/**
 * @brief Preset di un singolo bus (mandate, fader, EQ, uscite).
 * @param b Indice del monitor.
 * @return Testo JSON del preset.
 */
std::string monitorToJson(size_t b) const;
/**
 * @brief Applica a un monitor un preset JSON.
 * @param b Indice del monitor.
 * @param text Testo da elaborare.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool monitorFromJson(size_t b, std::string_view text, std::string& error);

/**
 * @brief Serializza lo stato completo del mixer.
 * @return Testo JSON del mixer.
 */
std::string toJson() const;
/**
 * @brief Applica un JSON salvato ai canali esistenti (abbinati per posizione; i canali in più nel file vengono ignorati).
 *
 * In caso di errore il modello non cambia.
 * @param text Testo da elaborare.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool fromJson(std::string_view text, std::string& error);
/**
 * @brief Riporta su uscite valide un Master salvato per un dispositivo con più uscite.
 *
 * L'uscita scelta viene ricordata e ripristinata quando torna disponibile (se nel frattempo
 * l'utente non l'ha cambiata).
 * @param outputs Numero di uscite disponibili.
 */
void fitOutputs(unsigned outputs);

/**
 * @brief Restituisce la striscia modificabile di un canale virtuale.
 *
 * Fase 8: canali virtuali (basi, multitraccia, click). Indice "globale" di striscia: 0..size()-1
 * ingressi fisici, poi i kVirtualChannels virtuali.
 * @param v Indice del canale virtuale.
 * @return La striscia modificabile di un canale virtuale.
 */
ChannelStrip& virtualChannel(unsigned v)
{
    return m_virtual.at(v);
}
/**
 * @brief Restituisce la striscia di un canale virtuale.
 * @param v Indice del canale virtuale.
 * @return La striscia di un canale virtuale.
 */
const ChannelStrip& virtualChannel(unsigned v) const
{
    return m_virtual.at(v);
}
/**
 * @brief Restituisce il numero totale di strisce, fisiche e virtuali.
 * @return Il numero totale di strisce, fisiche e virtuali.
 */
size_t stripCount() const
{
    return m_channels.size() + kVirtualChannels;
}
/**
 * @brief Restituisce la striscia modificabile con l'indice globale indicato.
 * @param g Indice globale della striscia.
 * @return La striscia modificabile con l'indice globale indicato.
 */
ChannelStrip& strip(size_t g)
{
    return g < m_channels.size() ? m_channels[g] : m_virtual.at(g - m_channels.size());
}
/**
 * @brief Restituisce la striscia con l'indice globale indicato.
 * @param g Indice globale della striscia.
 * @return La striscia con l'indice globale indicato.
 */
const ChannelStrip& strip(size_t g) const
{
    return g < m_channels.size() ? m_channels[g] : m_virtual.at(g - m_channels.size());
}
/**
 * @brief Restituisce la mandata modificabile di una striscia verso un monitor.
 * @param b Indice del monitor.
 * @param g Indice globale della striscia.
 * @return La mandata modificabile di una striscia verso un monitor.
 */
MonitorSend& monitorSend(size_t b, size_t g)
{
    auto& m = m_monitors.at(b);
    return g < m.sends.size() ? m.sends[g] : m.virtualSends.at(g - m.sends.size());
}
/**
 * @brief Restituisce la mandata di una striscia verso un monitor.
 * @param b Indice del monitor.
 * @param g Indice globale della striscia.
 * @return La mandata di una striscia verso un monitor.
 */
const MonitorSend& monitorSend(size_t b, size_t g) const
{
    const auto& m = m_monitors.at(b);
    return g < m.sends.size() ? m.sends[g] : m.virtualSends.at(g - m.sends.size());
}
/**
 * @brief Indice del canale nel motore audio (ingresso fisico o kVirtualBase + v).
 * @param g Indice globale della striscia.
 * @return Indice del canale nel motore.
 */
unsigned engineChannel(size_t g) const
{
    return g < m_channels.size() ? static_cast<unsigned>(g) : kVirtualBase + static_cast<unsigned>(g - m_channels.size());
}
/**
 * @brief Restituisce le strisce predefinite dei canali virtuali.
 * @return Le strisce predefinite dei canali virtuali.
 */
static std::array<ChannelStrip, kVirtualChannels> defaultVirtual();
};

// ===========================================================================
// FASE 6 - Anti-Larsen (DSPProcessor.cpp)
// ===========================================================================
/**
 * @brief Picco che può essere l'inizio di un Larsen.
 *
 * Un picco viene considerato possibile Larsen quando, nello spettro di un'uscita, è stretto e
 * molto sopra il livello circostante, resta alla stessa frequenza per un certo tempo, non cala e
 * non fa parte di una serie armonica (le note musicali hanno armoniche, il Larsen in genere no). È
 * un aiuto: nessun rilevamento automatico garantisce l'assenza di Larsen.
 */
typedef struct FeedbackCandidate
{
    float hz = 0;
    float db = 0;             // livello del picco (dBFS dello spettro)
    float prominenceDb = 0;   // quanto supera la mediana attorno (±1/3 ottava)
    float ageSec = 0;         // da quanto è presente
    float driftCents = 0;     // variazione massima di frequenza
    float slopeDbPerSec = 0;  // andamento del livello
    float fallDb = 0;         // somma delle discese di livello nell'ultimo secondo
    float harmonicRatio = 0;  // quota recente dei frame in cui sembrava parte di una serie armonica
    float score = 0;          // 0..1 (1 = Larsen molto probabile)
    bool feedback = false;    // supera tutte le soglie
} FeedbackCandidate;

/**
 * @brief Rilevatore di picchi che possono essere Larsen.
 */
class FeedbackDetector
{
private:
    /**
     * @brief Picco seguito nel tempo.
     */
    typedef struct Track
    {
        /**
         * @brief Lettura di un picco in un istante.
         */
        typedef struct Sample
        {
            double t;
            float db;
            double hz;
        } Sample;
        double hz = 0, firstSeen = 0, lastSeen = 0;
        float db = 0, prominence = 0;
        unsigned frames = 0;
        float harmonic = 0;          // media recente dei frame in cui era un'armonica
        std::vector<Sample> levels;  // (tempo, dB, frequenza) recenti
        bool matched = false;
        bool confirmed = false;  // riconosciuto come Larsen al frame precedente
    } Track;
    std::vector<Track> m_tracks;
    std::vector<FeedbackCandidate> m_out;
    std::vector<float> m_scratch;
    float m_sensitivity = 0.5f;
    double m_lastTime = -1;

public:
/**
 * @brief Azzera lo storico dei picchi.
 */
void reset();
/**
 * @brief Imposta la sensibilità del rilevatore.
 * @param s Sensibilità, 0..1.
 */
void setSensitivity(float s);  // 0..1
/**
 * @brief Restituisce la sensibilità del rilevatore.
 * @return La sensibilità del rilevatore.
 */
float sensitivity() const
{
    return m_sensitivity;
}
/**
 * @brief Analizza un nuovo spettro.
 *
 * db: spettro in dB (bins valori) calcolato con FFT di fftSize campioni. timeSec: istante dello
 * spettro (crescente). rawDb (facoltativo, stessi bin): ultimo spettro senza media. La media
 * nasconde il vibrato di voci e strumenti; sullo spettro istantaneo il Larsen resta fermo in
 * frequenza, una nota cantata no.
 * @param db Spettro in dB.
 * @param bins Numero di valori dello spettro.
 * @param fftSize Dimensione della FFT in campioni.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param timeSec Istante dell'analisi in secondi.
 * @param rawDb Ultimo spettro senza media, facoltativo.
 */
void update(const float* db, unsigned bins, unsigned fftSize, unsigned sampleRate, double timeSec,
            const float* rawDb = nullptr);
/**
 * @brief Restituisce tutti i picchi seguiti.
 * @return Tutti i picchi seguiti.
 */
const std::vector<FeedbackCandidate>& candidates() const
{
    return m_out;
}
/**
 * @brief Restituisce i picchi riconosciuti come Larsen, dal più probabile.
 * @return I picchi riconosciuti come Larsen, dal più probabile.
 */
std::vector<FeedbackCandidate> suspects() const;  // solo feedback == true, dal più probabile

/**
 * @brief Restituisce la prominenza minima richiesta, in dB.
 *
 * Soglie derivate dalla sensibilità (pubbliche per test e interfaccia).
 * @return La prominenza minima richiesta, in dB.
 */
float minProminenceDb() const;
/**
 * @brief Restituisce la durata minima richiesta, in secondi.
 * @return La durata minima richiesta, in secondi.
 */
float minAgeSec() const;
};

/**
 * @brief Unisce due liste di sospetti (per esempio quelli di un'uscita e quelli degli ingressi che le arrivano): frequenze entro 1/12 di ottava contano una volta sola (tiene il punteggio più alto).
 *
 * Risultato dal più probabile.
 * @param a Primo elenco.
 * @param b Secondo elenco.
 * @return Elenco unito, dal sospetto più probabile.
 */
std::vector<FeedbackCandidate> mergeFeedbackCandidates(std::vector<FeedbackCandidate> a,
                                                       const std::vector<FeedbackCandidate>& b);

// Notch suggerito per una frequenza: Q stretto (circa 1/15 di ottava).
inline constexpr float kSuggestedNotchQ = 20.0f;
inline constexpr float kSuggestedNotchCutDb = -6.0f;

/**
 * @brief Applica un notch all'EQ: se esiste già un notch acceso entro 1/12 di ottava lo approfondisce di 'stepDb' (fino a maxCutDb), altrimenti usa la prima banda notch spenta.
 *
 * Restituisce l'indice della banda o -1 se non ce n'è una libera.
 * @param eq Equalizzatore da modificare.
 * @param hz Frequenza in Hz.
 * @param cutDb Attenuazione iniziale in dB.
 * @param q Fattore Q del notch.
 * @param stepDb Attenuazione aggiunta a un notch esistente, in dB.
 * @param maxCutDb Attenuazione massima in dB.
 * @return Indice della banda usata, -1 se non ce n'è una libera.
 */
int applyFeedbackNotch(EqSettings& eq, float hz, float cutDb, float q, float stepDb, float maxCutDb);

/**
 * @brief Modalità automatica per un'uscita (thread GUI): sui sospetti del rilevatore crea notch (al massimo maxAutoFilters, solo nelle bande che ha creato lei) o approfondisce quelli già creati di 3 dB al secondo finché il picco resta.
 */
class FeedbackAutoNotcher
{
private:
    std::array<bool, kEqNotches> m_owned{};
    std::array<double, kEqNotches> m_lastChange{};

public:
/**
 * @brief Dimentica le bande create automaticamente.
 */
void reset();
/**
 * @brief Aggiorna i notch automatici in base ai sospetti.
 *
 * true se l'EQ è cambiato.
 * @param eq Equalizzatore da modificare.
 * @param suspects Frequenze sospette.
 * @param s Impostazioni anti-Larsen.
 * @param timeSec Istante dell'analisi in secondi.
 * @return true se l'equalizzatore è cambiato, altrimenti false.
 */
bool step(EqSettings& eq, const std::vector<FeedbackCandidate>& suspects, const AntiLarsenSettings& s,
          double timeSec);
/**
 * @brief Bande create dalla modalità automatica (indici assoluti nell'EQ).
 * @return Indici delle bande.
 */
std::vector<unsigned> ownedBands() const;
/**
 * @brief Spegne le bande create automaticamente.
 * @param eq Equalizzatore da modificare.
 */
void clear(EqSettings& eq);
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

/**
 * @brief FFT reale con finestra di Hann, senza thread (usata dall'analizzatore e dai test).
 *
 * Lo spettro è in potenza normalizzata: una sinusoide di ampiezza A centrata su un bin vale A^2,
 * quindi una sinusoide a piena scala = 0 dBFS.
 */
class SpectrumCore
{
private:
    struct Fft;
    std::unique_ptr<Fft> m_fft;
    unsigned m_n = 0;
    std::vector<float> m_window;
    std::vector<float> m_buf;
    float m_norm = 1.0f;

public:
/**
 * @brief Crea un oggetto SpectrumCore.
 */
SpectrumCore();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~SpectrumCore();
/**
 * @brief Copia non consentita.
 */
SpectrumCore(const SpectrumCore&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
SpectrumCore& operator=(const SpectrumCore&) = delete;

/**
 * @brief Prepara la FFT e alloca la memoria.
 * @param fftSize Dimensione della FFT in campioni.
 */
void prepare(unsigned fftSize);  // alloca (non nel callback)
/**
 * @brief Restituisce il numero di campioni della FFT.
 * @return Il numero di campioni della FFT.
 */
unsigned size() const
{
    return m_n;
}
/**
 * @brief Restituisce il numero di valori dello spettro.
 * @return Il numero di valori dello spettro.
 */
unsigned bins() const
{
    return m_n / 2 + 1;
}
/**
 * @brief Calcola lo spettro di potenza di un blocco.
 *
 * in: n campioni, dal più vecchio al più recente. outPower: bins() valori.
 * @param in Campioni di ingresso.
 * @param outPower Memoria per lo spettro di potenza.
 */
void compute(const float* in, float* outPower) noexcept;
};

/**
 * @brief Picco dello spettro.
 */
typedef struct SpectrumPeak
{
    float hz = 0;
    float db = kSpectrumFloorDb;
} SpectrumPeak;

/**
 * @brief Restituisce il nome della nota più vicina a una frequenza.
 *
 * Nota musicale più vicina a una frequenza (La4 = 440 Hz), per la lettura dello spettro col mouse:
 * "A4", "C#5 +12 cent". Vuota fuori da 8 Hz - 30 kHz.
 * @param hz Frequenza in Hz.
 * @return Il nome della nota più vicina a una frequenza.
 */
std::string noteName(float hz);
/**
 * @brief Trova i picchi più forti di uno spettro.
 *
 * Trova fino a maxPeaks massimi locali (20 Hz..20 kHz) sopra minDb, dal più forte, distanti almeno
 * un semitono. Frequenza e livello sono raffinati con interpolazione parabolica sui dB. db:
 * spettro in dB (bins valori).
 * @param db Spettro in dB.
 * @param bins Numero di valori dello spettro.
 * @param fftSize Dimensione della FFT in campioni.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param maxPeaks Numero massimo di picchi.
 * @param minDb Livello minimo in dB.
 * @return Picchi trovati, dal più forte.
 */
std::vector<SpectrumPeak> findSpectrumPeaks(const float* db, unsigned bins, unsigned fftSize,
                                            unsigned sampleRate, unsigned maxPeaks, float minDb);

/**
 * @brief Converte una potenza in dB.
 * @param p Potenza lineare.
 * @return Livello in dB, non inferiore a kSpectrumFloorDb.
 */
inline float powerToDb(float p)
{
    return p > 1e-14f ? 10.0f * std::log10(p) : kSpectrumFloorDb;
}

/**
 * @brief Risultato pubblicato per la GUI.
 */
typedef struct SpectrumFrame
{
    bool valid = false;
    unsigned sampleRate = 0;
    unsigned fftSize = 0;
    uint64_t serial = 0;              // cresce a ogni nuova analisi
    std::vector<float> avgDb;         // spettro mediato (bins valori)
    std::vector<float> holdDb;        // peak hold
    std::vector<float> rawDb;         // ultimo spettro senza media (anti-Larsen: stabilità della frequenza)
    std::vector<SpectrumPeak> peaks;  // frequenze dominanti
} SpectrumFrame;

/**
 * @brief Calcola una riga dello spettrogramma.
 *
 * Secondo monitor: una riga dello spettrogramma. Asse logaritmico kSpectrumMinHz..kSpectrumMaxHz
 * diviso in 'columns' colonne; per ogni colonna il massimo dei bin che vi cadono (o
 * l'interpolazione alle basse frequenze), normalizzato 0..1 fra minDb e maxDb.
 * @param db Spettro in dB.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param fftSize Dimensione della FFT in campioni.
 * @param columns Numero di colonne.
 * @param minDb Livello minimo in dB.
 * @param maxDb Livello massimo in dB.
 * @param out Risultato dell'operazione.
 */
void spectrogramRow(const std::vector<float>& db, unsigned sampleRate, unsigned fftSize, unsigned columns,
                    float minDb, float maxDb, std::vector<float>& out);
/**
 * @brief Calcola il colore dello spettrogramma per un'intensità.
 *
 * Scala di colori dello spettrogramma: 0 = nero, poi blu, viola, rosso, arancio, giallo, 1 =
 * bianco.
 * @param v Intensità, 0..1.
 * @param r Componente rossa.
 * @param g Componente verde.
 * @param b Componente blu.
 */
void heatColor(float v, unsigned char& r, unsigned char& g, unsigned char& b);

/**
 * @brief Analizzatore multi-sorgente.
 *
 * Il callback audio copia i campioni in code lock-free (push); un thread dedicato calcola le FFT e
 * pubblica i risultati.
 */
class SpectrumAnalyzer
{
private:
    struct Source;
    std::array<std::atomic<bool>, kAnalyzerSources> m_enabled{};
    std::array<std::atomic<bool>, kAnalyzerSources> m_resetHold{};
    mutable std::mutex m_work;     // code, stato di analisi
    mutable std::mutex m_results;  // frame pubblicati
    std::vector<std::unique_ptr<Source>> m_src;
    std::vector<SpectrumFrame> m_frames;
    AnalyzerSettings m_settings;
    AnalyzerSettings m_active;
    std::atomic<bool> m_settingsDirty{false};
    unsigned m_sampleRate = 48000;
    SpectrumCore m_core;
    std::vector<float> m_scratch, m_ordered, m_power;
    std::thread m_thread;
    std::mutex m_wakeMutex;
    std::condition_variable m_wake;
    bool m_stop = false;

/**
 * @brief Riconfigura FFT e memorie di analisi. Il chiamante tiene già il blocco.
 */
void configureLocked();

public:
/**
 * @brief Crea un oggetto SpectrumAnalyzer.
 */
SpectrumAnalyzer();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~SpectrumAnalyzer();
/**
 * @brief Copia non consentita.
 */
SpectrumAnalyzer(const SpectrumAnalyzer&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
SpectrumAnalyzer& operator=(const SpectrumAnalyzer&) = delete;

/**
 * @brief Alloca le code per i primi 'inputs' ingressi e per i bus monitor.
 *
 * Da chiamare con lo stream fermo.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param inputs Numero di ingressi.
 */
void prepare(unsigned sampleRate, unsigned inputs);
/**
 * @brief Thread audio: accoda un blocco se la sorgente è attiva.
 *
 * Non alloca e non blocca.
 * @param source Indice della sorgente.
 * @param data Campioni da elaborare.
 * @param frames Numero di campioni per canale.
 */
void push(unsigned source, const float* data, unsigned frames) noexcept;
/**
 * @brief Indica se la sorgente è attiva.
 * @param source Indice della sorgente.
 * @return true se la sorgente è attiva, altrimenti false.
 */
bool wants(unsigned source) const noexcept
{
    return source < kAnalyzerSources && m_enabled[source].load(std::memory_order_relaxed);
}

/**
 * @brief Accende o spegne l'analisi di una sorgente.
 *
 * Thread GUI.
 * @param source Indice della sorgente.
 * @param on true per attivare.
 */
void setEnabled(unsigned source, bool on);
/**
 * @brief Indica se l'analisi della sorgente è accesa.
 * @param source Indice della sorgente.
 * @return true se l'analisi della sorgente è accesa, altrimenti false.
 */
bool enabled(unsigned source) const
{
    return wants(source);
}
/**
 * @brief Imposta dimensione FFT, media e tenuta dei picchi.
 * @param s Impostazioni degli analizzatori.
 */
void setSettings(const AnalyzerSettings& s);
/**
 * @brief Restituisce le impostazioni degli analizzatori.
 * @return Le impostazioni degli analizzatori.
 */
AnalyzerSettings settings() const;
/**
 * @brief Azzera la tenuta dei picchi di una sorgente.
 * @param source Indice della sorgente, kAnalyzerSources per tutte.
 */
void resetPeakHold(unsigned source);  // kAnalyzerSources = tutte
/**
 * @brief Copia l'ultimo risultato; false se non c'è ancora nulla.
 * @param source Indice della sorgente.
 * @param out Risultato dell'operazione.
 * @return true se c'è un risultato, altrimenti false.
 */
bool read(unsigned source, SpectrumFrame& out) const;

/**
 * @brief Avvia il thread di analisi.
 */
void startThread();
/**
 * @brief Ferma il thread di analisi.
 */
void stopThread();
/**
 * @brief Indica se il thread di analisi è avviato.
 * @return true se il thread di analisi è avviato, altrimenti false.
 */
bool threadRunning() const
{
    return m_thread.joinable();
}
/**
 * @brief Elabora i campioni in coda (thread di analisi; i test la chiamano direttamente).
 *
 * Restituisce il numero di spettri calcolati.
 * @return Numero di spettri calcolati.
 */
unsigned analyzeNow();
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

/**
 * @brief Sorgente da registrare su una traccia.
 */
typedef struct RecordSource
{
    TapKind kind = TapKind::Input;
    unsigned index = 0;     // ingresso, bus monitor o primo canale virtuale
    unsigned channels = 1;  // 1 = mono, 2 = stereo
    std::string name;       // nome della traccia (anche nome del file)
} RecordSource;

/**
 * @brief Segnali di un buffer, passati dal motore al registratore (thread audio).
 */
typedef struct RecordTaps
{
    const float* const* inputs = nullptr;
    unsigned inputCount = 0;
    const float* masterL = nullptr;
    const float* masterR = nullptr;
    const float* monitorL[kMonitorBuses]{};
    const float* monitorR[kMonitorBuses]{};
    const float* const* virtuals = nullptr;  // Fase 8: basi e click, un buffer per canale
    unsigned virtualCount = 0;
} RecordTaps;

/**
 * @brief Opzioni di avvio del registratore, usate dalla sovraincisione.
 */
typedef struct RecordOptions
{
    bool followTransport = false;  // registra solo mentre il riascolto avanza (stesso campione di partenza)
    uint64_t skipFrames = 0;       // campioni iniziali da scartare: ritardo di andata e ritorno
    unsigned firstNumber = 1;      // numero del primo file; oltre 1 non sovrascrive mai un file esistente
} RecordOptions;

/**
 * @brief Registratore multitraccia.
 */
class Recorder
{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

public:
    enum class State { Idle, Recording, Paused, Error };
    /**
     * @brief Stato della registrazione.
     */
    typedef struct Status
    {
        State state = State::Idle;
        uint64_t frames = 0;         // campioni registrati per traccia
        uint64_t droppedFrames = 0;  // persi per coda piena (uguali per tutte le tracce)
        uint64_t bytesWritten = 0;
        unsigned sampleRate = 0;
        unsigned tracks = 0;
        std::string error;
    } Status;
    static constexpr unsigned kMaxBlock = 8192;   // campioni per blocco del callback
    static constexpr double kQueueSeconds = 4.0;  // capacità della coda

/**
 * @brief Crea un oggetto Recorder.
 */
Recorder();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~Recorder();
/**
 * @brief Copia non consentita.
 */
Recorder(const Recorder&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
Recorder& operator=(const Recorder&) = delete;

/**
 * @brief Avvia la registrazione e crea un file WAV per sorgente.
 *
 * Thread GUI. Crea un file WAV per sorgente in audioDir e avvia il thread di scrittura; la
 * registrazione parte dal prossimo buffer del motore.
 * @param audioDir Cartella dei file audio.
 * @param sources Sorgenti da registrare.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param format Formato dei campioni.
 * @param error Messaggio in caso di errore.
 * @param options Opzioni della sovraincisione, facoltative.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool start(const std::filesystem::path& audioDir, const std::vector<RecordSource>& sources,
           unsigned sampleRate, SampleFormat format, std::string& error, const RecordOptions& options = {});
/**
 * @brief Mette in pausa o riprende la registrazione.
 * @param paused true per mettere in pausa.
 */
void setPaused(bool paused);
/**
 * @brief Ferma dal prossimo buffer, scrive tutto ciò che è in coda e chiude i file.
 * @return Stato finale della registrazione.
 */
Status stop();
/**
 * @brief Restituisce lo stato della registrazione.
 * @return Lo stato della registrazione.
 */
Status status() const;
/**
 * @brief Restituisce i file della registrazione.
 * @return I file della registrazione.
 */
std::vector<std::filesystem::path> files() const;
/**
 * @brief Indica se una registrazione è in corso o in pausa.
 * @return true se una registrazione è in corso o in pausa, altrimenti false.
 */
bool active() const;  // Recording o Paused

/**
 * @brief Accoda un blocco di tutte le tracce.
 *
 * Thread audio: non alloca, non blocca, non fa I/O.
 * @param taps Segnali del blocco.
 * @param frames Numero di campioni per canale.
 * @param transport true se in questo blocco il riascolto sta avanzando.
 */
void capture(const RecordTaps& taps, unsigned frames, bool transport = true) noexcept;
};

/**
 * @brief Nome di sessione: caratteri non validi nei nomi di file sostituiti con "_".
 * @param name Nome da usare.
 * @return Nome utilizzabile per la sessione.
 */
std::string sanitizeSessionName(std::string_view name);
/**
 * @brief Primi maxBytes byte del testo, senza spezzare un carattere UTF-8.
 * @param s Testo da elaborare.
 * @param maxBytes Numero massimo di byte.
 * @return Parte iniziale del testo.
 */
std::string utf8Prefix(std::string_view s, size_t maxBytes);
/**
 * @brief Restituisce il nome di sessione predefinito, con data e ora.
 * @return Il nome di sessione predefinito, con data e ora.
 */
std::string defaultSessionName();  // "Sessione_AAAA-MM-GG_hh-mm-ss"
/**
 * @brief Crea root/Nome con Audio/, Preset/, Configurazione/.
 *
 * Se la cartella esiste già usa Nome_2, Nome_3... (mai sovrascrivere una registrazione).
 * @param root Cartella radice.
 * @param name Nome da usare.
 * @param sessionDir Cartella della sessione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool createSessionFolders(const std::filesystem::path& root, const std::string& name,
                          std::filesystem::path& sessionDir, std::string& error);
// Le registrazioni appena fermate restano in <registrazioni>/Da salvare finché l'utente
// non le salva (spostamento della cartella) o non le scarta.
inline constexpr const char* kPendingFolder = "Da salvare";

/**
 * @brief Posto di una traccia nella linea del tempo della sessione e suo ascolto.
 */
typedef struct TrackTake
{
    uint64_t offsetFrames = 0;  // inizio del file nella linea del tempo
    uint64_t frames = 0;        // durata del file
    unsigned take = 0;          // 0 = registrazione originale, 1, 2... = sovraincisioni
    bool listen = true;         // si sente nel riascolto
    float gainDb = 0.0f;        // volume nel riascolto, -40..6 dB
} TrackTake;

/**
 * @brief Descrizione della sessione (InfoSessione.json).
 */
typedef struct SessionInfo
{
    std::string name;
    std::string started;  // data e ora locali ISO 8601
    std::string stopped;
    unsigned sampleRate = 0;
    SampleFormat format = SampleFormat::Pcm24;
    std::vector<RecordSource> sources;
    std::vector<std::string> files;  // relativi alla cartella della sessione
    std::vector<TrackTake> takes;    // uno per sorgente; vuoto = tutte le tracce dall'inizio
    uint64_t frames = 0;
    uint64_t droppedFrames = 0;
    std::string device;
    bool recovered = false;  // riparata dopo una chiusura improvvisa
    // Metronomo della registrazione: riaprendola si ritrova lo stesso tempo.
    float metroBpm = 0.0f;  // 0 = registrata senza metronomo
    unsigned metroBeats = 4;
    double metroFirstSec = 0.0;  // posizione del primo battito della battuta 1
} SessionInfo;
/**
 * @brief Serializza la descrizione di una sessione.
 * @param info Descrizione della sessione.
 * @return Testo JSON della sessione.
 */
std::string sessionInfoToJson(const SessionInfo& info);
/**
 * @brief Legge la descrizione di una sessione.
 *
 * Le tracce con un percorso fuori dalla cartella della sessione vengono ignorate.
 * @param sessionDir Cartella della sessione.
 * @param info Descrizione letta; sources, files e takes hanno la stessa lunghezza.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool readSessionInfo(const std::filesystem::path& sessionDir, SessionInfo& info, std::string& error);
/**
 * @brief Percorso del file di una traccia.
 * @param sessionDir Cartella della sessione.
 * @param info Descrizione della sessione.
 * @param track Indice della traccia.
 * @return Percorso completo, vuoto se l'indice non esiste.
 */
std::filesystem::path sessionTrackPath(const std::filesystem::path& sessionDir, const SessionInfo& info, size_t track);
/**
 * @brief Durata della sessione: fine della traccia che arriva più lontano.
 * @param info Descrizione della sessione.
 * @return Durata in campioni.
 */
uint64_t sessionLength(const SessionInfo& info);
/**
 * @brief Cerca le registrazioni non ancora salvate né scartate.
 * @param recordingsRoot Cartella delle registrazioni.
 * @return Cartelle trovate, la più recente in fondo.
 */
std::vector<std::filesystem::path> findPendingSessions(const std::filesystem::path& recordingsRoot);
/**
 * @brief Salva una registrazione in esame: la sposta nella cartella di destinazione.
 *
 * Nessun file della sessione deve essere aperto. Non sovrascrive mai: se il nome esiste usa Nome_2,
 * Nome_3... In caso di errore la registrazione resta dov'era.
 * @param pendingDir Cartella della registrazione in esame.
 * @param recordingsRoot Cartella di destinazione.
 * @param name Nome da dare alla sessione.
 * @param savedDir Cartella salvata.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool savePendingSession(const std::filesystem::path& pendingDir, const std::filesystem::path& recordingsRoot,
                        const std::string& name, std::filesystem::path& savedDir, std::string& error);
/**
 * @brief Elimina una registrazione in esame. Rifiuta le cartelle fuori da "Da salvare".
 * @param pendingDir Cartella della registrazione in esame.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool discardPendingSession(const std::filesystem::path& pendingDir, std::string& error);
/**
 * @brief Elimina i file dell'ultima sovraincisione e aggiorna InfoSessione.json.
 * @param sessionDir Cartella della sessione.
 * @param info Descrizione della sessione, aggiornata.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool removeLastTake(const std::filesystem::path& sessionDir, SessionInfo& info, std::string& error);
/**
 * @brief Elimina una sola traccia sovraincisa, con il suo file, e aggiorna InfoSessione.json.
 *
 * Le altre tracce restano, anche quelle della stessa sovraincisione. Rifiuta le tracce originali.
 * @param sessionDir Cartella della sessione.
 * @param info Descrizione della sessione, aggiornata.
 * @param track Indice della traccia.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool removeTakeTrack(const std::filesystem::path& sessionDir, SessionInfo& info, size_t track, std::string& error);

/**
 * @brief Ripara l'intestazione di un file WAV interrotto.
 *
 * Recupero dopo un crash. Durante la registrazione le intestazioni dei WAV vengono aggiornate ogni
 * 2 s; se il programma si chiude di colpo, all'avvio le sessioni con InfoSessione.json senza
 * "stopped" vengono riparate: dimensioni RIFF/data ricalcolate dalla lunghezza reale dei file.
 * @param file Percorso del file.
 * @param frames Campioni recuperati per canale.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool repairWav(const std::filesystem::path& file, uint64_t& frames, std::string& error);
/**
 * @brief Cerca le sessioni di registrazione interrotte.
 * @param recordingsRoot Cartella delle registrazioni.
 * @return Cartelle delle sessioni da recuperare.
 */
std::vector<std::filesystem::path> findInterruptedSessions(const std::filesystem::path& recordingsRoot);
/**
 * @brief Ripara i WAV della sessione e completa InfoSessione.json ("recovered": true).
 * @param sessionDir Cartella della sessione.
 * @param frames Campioni recuperati per canale.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool recoverSession(const std::filesystem::path& sessionDir, uint64_t& frames, std::string& error);
/**
 * @brief Scrive la descrizione nella cartella della sessione.
 * @param sessionDir Cartella della sessione.
 * @param info Descrizione della sessione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool writeSessionInfo(const std::filesystem::path& sessionDir, const SessionInfo& info, std::string& error);
/**
 * @brief Restituisce data e ora locali in formato ISO 8601.
 * @return Data e ora locali in formato ISO 8601.
 */
std::string localTimeIso();

// ===========================================================================
// FASE 8 - Basi musicali e click (RecordingEngine.cpp, DSPProcessor.cpp)
// ===========================================================================
/**
 * @brief Caratteristiche di un file audio.
 *
 * Lettura dei file audio: WAV/AIFF (dr_wav), FLAC (dr_flac), MP3 (dr_mp3), OGG Vorbis
 * (stb_vorbis). Solo thread non real-time (decodifica e GUI).
 */
typedef struct AudioFileInfo
{
    std::string format;  // "WAV", "AIFF", "FLAC", "MP3", "OGG"
    unsigned channels = 0;
    unsigned sampleRate = 0;
    uint64_t frames = 0;  // 0 se sconosciuto
    /**
     * @brief Restituisce la durata in secondi.
     * @return La durata in secondi.
     */
    double seconds() const
    {
        return sampleRate ? static_cast<double>(frames) / sampleRate : 0.0;
    }
} AudioFileInfo;

/**
 * @brief Lettore di file audio compressi e non compressi.
 */
class AudioFileReader
{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    AudioFileInfo m_info;

public:
/**
 * @brief Crea un oggetto AudioFileReader.
 */
AudioFileReader();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~AudioFileReader();
/**
 * @brief Copia non consentita.
 */
AudioFileReader(const AudioFileReader&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
AudioFileReader& operator=(const AudioFileReader&) = delete;

/**
 * @brief Apre un file audio.
 * @param file Percorso del file.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool open(const std::filesystem::path& file, std::string& error);
/**
 * @brief Chiude il file.
 */
void close();
/**
 * @brief Indica se un file è aperto.
 * @return true se un file è aperto, altrimenti false.
 */
bool isOpen() const;
/**
 * @brief Restituisce le caratteristiche del file aperto.
 * @return Le caratteristiche del file aperto.
 */
const AudioFileInfo& info() const
{
    return m_info;
}
/**
 * @brief Legge fino a 'frames' campioni interlacciati (float -1..1); 0 = fine.
 * @param interleaved Memoria per i campioni interlacciati.
 * @param frames Numero di campioni per canale.
 * @return Numero di campioni letti per canale, 0 alla fine.
 */
size_t read(float* interleaved, size_t frames);
/**
 * @brief Sposta la lettura alla posizione indicata.
 * @param frame Posizione in campioni.
 * @return true se lo spostamento riesce, altrimenti false.
 */
bool seek(uint64_t frame);
};

/**
 * @brief Calcola la forma d'onda riassunta di un file audio.
 *
 * Forma d'onda riassunta: per ogni punto il picco assoluto (0..1) di tutti i canali.
 * @param file Percorso del file.
 * @param points Numero di punti da calcolare.
 * @param peaks Picchi della forma d'onda, 0..1.
 * @param error Messaggio in caso di errore.
 * @param cancel Segnale che interrompe il calcolo, facoltativo.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool computeWaveform(const std::filesystem::path& file, size_t points, std::vector<float>& peaks,
                     std::string& error, const std::atomic<bool>* cancel = nullptr);

/**
 * @brief Ricampionatore a flusso con interpolazione cubica (Hermite a 4 punti).
 *
 * Con rapporto 1 restituisce i campioni originali esatti.
 */
class CubicResampler
{
private:
    unsigned m_ch = 2;
    double m_ratio = 1.0;
    double m_pos = 1.0;  // posizione in m_buf (frame); m_buf[0] = campione precedente
    std::vector<float> m_buf;
    size_t m_frames = 0;  // frame validi in m_buf
    bool m_eof = false;

public:
/**
 * @brief Prepara il ricampionatore a partire da una nuova posizione.
 *
 * ratio = frequenza sorgente / frequenza di uscita; startFrac = parte frazionaria della posizione
 * di partenza nella sorgente (0..1).
 * @param channels Numero di canali.
 * @param ratio Frequenza della sorgente divisa per quella di uscita.
 * @param startFrac Parte frazionaria della posizione iniziale.
 */
void reset(unsigned channels, double ratio, double startFrac = 0.0);
/**
 * @brief Produce outFrames campioni interlacciati leggendo da src; finito il file continua con silenzio (atEnd() diventa vero).
 * @param src File da cui leggere.
 * @param out Memoria per i campioni prodotti.
 * @param outFrames Campioni da produrre per canale.
 */
void process(AudioFileReader& src, float* out, size_t outFrames);
/**
 * @brief Indica se la sorgente è finita.
 * @return true se la sorgente è finita, altrimenti false.
 */
bool atEnd() const
{
    return m_eof;
}
};

/**
 * @brief Lettore di basi: un file stereo (BASE) o più file sincronizzati (MULTITRACCIA, fino a kMultiMaxChannels canali in tutto).
 *
 * Un thread decodifica, ricampiona alla frequenza del motore e mette i campioni di TUTTE le
 * tracce, interlacciati e con la loro posizione, in una sola coda: le tracce sono sincronizzate
 * per costruzione. Il callback legge senza allocare né bloccare.
 */
class BackingPlayer
{
public:
    enum class Mode { Stereo, Multi };

private:
    struct Impl;
    Mode m_mode;
    std::unique_ptr<Impl> m_impl;

public:
    enum class State { Empty, Stopped, Playing, Paused };
    /**
     * @brief Traccia caricata nel lettore.
     */
    typedef struct Track
    {
        std::string name;  // nome del file senza estensione
        std::filesystem::path path;
        AudioFileInfo info;
        unsigned firstChannel = 0;  // primo canale di uscita del lettore
        unsigned channels = 0;      // canali usati (1 o 2)
    } Track;
    static constexpr unsigned kMaxBlock = 8192;
    static constexpr double kQueueSeconds = 1.0;

/**
 * @brief Crea un oggetto BackingPlayer.
 * @param mode Modalità di funzionamento.
 */
explicit BackingPlayer(Mode mode);
/**
 * @brief Libera le risorse dell'oggetto.
 */
~BackingPlayer();
/**
 * @brief Copia non consentita.
 */
BackingPlayer(const BackingPlayer&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
BackingPlayer& operator=(const BackingPlayer&) = delete;

/**
 * @brief Restituisce la modalità del lettore.
 * @return La modalità del lettore.
 */
Mode mode() const
{
    return m_mode;
}
/**
 * @brief Restituisce il numero di canali di uscita del lettore.
 * @return Il numero di canali di uscita del lettore.
 */
unsigned outputChannels() const
{
    return m_mode == Mode::Stereo ? 2u : kMultiMaxChannels;
}

// --- Thread GUI ---------------------------------------------------------
/**
 * @brief Apre i file (Stereo: uno solo) e prepara la riproduzione dall'inizio.
 *
 * I file in più rispetto ai canali disponibili vengono segnalati in 'warning'.
 * @param files Percorsi dei file.
 * @param error Messaggio in caso di errore.
 * @param warning Avviso da mostrare, facoltativo.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool load(const std::vector<std::filesystem::path>& files, std::string& error, std::string* warning = nullptr);
/**
 * @brief Chiude i file e svuota il lettore.
 */
void unload();
/**
 * @brief Imposta la frequenza di uscita del lettore.
 *
 * Frequenza del motore: chiamata da AudioEngine::prepare (motore fermo).
 * @param sampleRate Frequenza di campionamento in Hz.
 */
void setOutputRate(unsigned sampleRate);
/**
 * @brief Avvia la riproduzione.
 */
void play();
/**
 * @brief Mette in pausa la riproduzione.
 */
void pause();
/**
 * @brief Ferma la riproduzione e torna al punto di inizio.
 */
void stop();  // pausa e ritorno al punto di inizio
/**
 * @brief Sposta la riproduzione alla posizione indicata.
 * @param seconds Tempo in secondi.
 */
void seek(double seconds);
/**
 * @brief Imposta i punti di inizio e fine e la ripetizione.
 *
 * Punti di inizio e fine (secondi; fine <= 0 = fine del file) e loop.
 * @param startSec Punto di inizio in secondi.
 * @param endSec Punto di fine in secondi.
 * @param loop true per ripetere.
 */
void setRange(double startSec, double endSec, bool loop);
/**
 * @brief Restituisce lo stato della riproduzione.
 * @return Lo stato della riproduzione.
 */
State state() const;
/**
 * @brief Restituisce la posizione attuale in secondi.
 * @return La posizione attuale in secondi.
 */
double position() const;  // secondi (frequenza di uscita)
/**
 * @brief Restituisce la durata del brano in secondi.
 * @return La durata del brano in secondi.
 */
double duration() const;  // del brano (la traccia più lunga)
/**
 * @brief Restituisce il punto di inizio in secondi.
 * @return Il punto di inizio in secondi.
 */
double startPoint() const;
/**
 * @brief Restituisce il punto di fine effettivo in secondi.
 * @return Il punto di fine effettivo in secondi.
 */
double endPoint() const;  // effettivo (fine del file se non impostato)
/**
 * @brief Indica se la ripetizione è attiva.
 * @return true se la ripetizione è attiva, altrimenti false.
 */
bool loop() const;
/**
 * @brief Restituisce le tracce caricate.
 * @return Le tracce caricate.
 */
std::vector<Track> tracks() const;
/**
 * @brief Vero quando la coda è pronta per partire senza buchi (per i test).
 * @param timeoutSec Attesa massima in secondi.
 * @return true se la coda è pronta entro il tempo indicato, altrimenti false.
 */
bool waitReady(double timeoutSec) const;
/**
 * @brief Restituisce il numero di campioni mancati per decodifica lenta.
 * @return Il numero di campioni mancati per decodifica lenta.
 */
uint64_t underruns() const;  // campioni mancanti (decodifica troppo lenta)

// --- Thread audio -------------------------------------------------------
/**
 * @brief Produce il prossimo blocco di tutti i canali.
 *
 * Scrive outputChannels() buffer da 'frames' campioni (silenzio se fermo) e, se positions !=
 * nullptr, la posizione di ogni campione (-1 = silenzio).
 * @param out Memoria per i campioni prodotti.
 * @param frames Numero di campioni per canale.
 * @param positions Posizione della base per ogni campione, facoltativa.
 */
void render(float* const* out, unsigned frames, int64_t* positions) noexcept;
};

/**
 * @brief Riascolto di una sessione: tutte le tracce insieme, ognuna dal suo punto della linea del tempo.
 *
 * Un thread legge i file e mette i campioni di tutte le tracce, interlacciati, in una sola coda;
 * il callback li somma in stereo con il volume di ogni traccia. Non passa dal mixer. Se il disco
 * resta indietro i campioni mancanti diventano silenzio e la posizione avanza lo stesso: una
 * sovraincisione in corso resta allineata.
 */
class TakePlayer
{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

public:
    /**
     * @brief Traccia da riascoltare.
     */
    typedef struct Track
    {
        std::filesystem::path path;
        uint64_t offsetFrames = 0;  // inizio nella linea del tempo, alla frequenza del file
    } Track;
    static constexpr unsigned kMaxTracks = 128;
    static constexpr unsigned kMaxBlock = 4096;
    static constexpr double kQueueSeconds = 1.0;

/**
 * @brief Crea un oggetto TakePlayer.
 */
TakePlayer();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~TakePlayer();
/**
 * @brief Copia non consentita.
 */
TakePlayer(const TakePlayer&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
TakePlayer& operator=(const TakePlayer&) = delete;

// --- Thread GUI ---------------------------------------------------------
/**
 * @brief Apre le tracce e si prepara dall'inizio. Quelle illeggibili restano mute.
 * @param tracks Tracce da riascoltare.
 * @param error Messaggio in caso di errore.
 * @param warning Tracce non lette, facoltativo.
 * @return true se almeno una traccia è leggibile; altrimenti false e il motivo in error.
 */
bool load(const std::vector<Track>& tracks, std::string& error, std::string* warning = nullptr);
/**
 * @brief Chiude i file e svuota il lettore.
 */
void unload();
/**
 * @brief Indica se ci sono tracce aperte.
 * @return true se ci sono tracce aperte, altrimenti false.
 */
bool loaded() const;
/**
 * @brief Imposta la frequenza di uscita. Chiamata da AudioEngine::prepare (motore fermo).
 * @param sampleRate Frequenza di campionamento in Hz.
 */
void setOutputRate(unsigned sampleRate);
/**
 * @brief Avvia il riascolto dal punto attuale, o dall'inizio se è alla fine.
 * @param pastEnd true per proseguire in silenzio oltre la fine (sovraincisione).
 */
void play(bool pastEnd = false);
/**
 * @brief Ferma il riascolto nel punto attuale.
 */
void pause();
/**
 * @brief Indica se il riascolto è in corso.
 * @return true se il riascolto è in corso, altrimenti false.
 */
bool playing() const;
/**
 * @brief Sposta il riascolto.
 * @param frame Posizione in campioni, alla frequenza di uscita.
 * @return Posizione effettiva, entro la durata.
 */
int64_t seekFrame(int64_t frame);
/**
 * @brief Sposta il riascolto.
 * @param seconds Posizione in secondi.
 */
void seek(double seconds);
/**
 * @brief Restituisce la posizione in campioni, alla frequenza di uscita.
 * @return La posizione in campioni.
 */
int64_t positionFrames() const;
/**
 * @brief Restituisce la posizione in secondi.
 * @return La posizione in secondi.
 */
double position() const;
/**
 * @brief Restituisce la durata in secondi.
 * @return La durata in secondi.
 */
double duration() const;
/**
 * @brief Imposta il volume di una traccia, con effetto immediato.
 * @param track Indice della traccia.
 * @param gain Guadagno lineare, 0 = muta.
 */
void setTrackGain(size_t track, float gain);
/**
 * @brief Imposta il volume generale.
 * @param gain Guadagno lineare.
 */
void setLevel(float gain);
/**
 * @brief Restituisce i campioni mancati per lettura lenta.
 * @return I campioni mancati per lettura lenta.
 */
uint64_t underruns() const;

// --- Thread audio -------------------------------------------------------
/**
 * @brief Produce il prossimo blocco stereo (silenzio se fermo).
 * @param outL Canale sinistro.
 * @param outR Canale destro.
 * @param frames Numero di campioni per canale.
 * @param hold true per restare fermo anche dopo play() (conteggio del metronomo).
 * @return true se in questo blocco il riascolto è avanzato.
 */
bool render(float* outL, float* outR, unsigned frames, bool hold = false) noexcept;
/**
 * @brief Restituisce la posizione del primo campione dell'ultimo blocco in cui il riascolto è avanzato.
 * @return La posizione in campioni, alla frequenza di uscita.
 */
int64_t blockStart() const noexcept;
};

/**
 * @brief Click: battiti generati nel callback, al campione esatto.
 *
 * Se segue la base, il battito k cade a offset + k * 60/BPM secondi della posizione della base.
 */
class ClickGenerator
{
private:
    TripleBuffer<ClickSettings> m_in;
    ClickSettings m_cur;
    unsigned m_sampleRate = 48000;
    int64_t m_freePos = 0;  // contatore del click libero
    bool m_wasEnabled = false;
    int64_t m_lastFollowPos = -2;
    int m_burst = -1;  // campione dentro il suono del click (-1 = nessuno)
    bool m_burstAccent = false;
    double m_phase = 0;
    std::atomic<int> m_beat{-1};

public:
    static constexpr int64_t kSilent = INT64_MIN;  // posizione "fermo" quando anche le negative sono valide

/**
 * @brief Prepara il click per la frequenza di campionamento.
 * @param sampleRate Frequenza di campionamento in Hz.
 */
void prepare(unsigned sampleRate);
/**
 * @brief Imposta tempo, accento e livello del click.
 * @param s Impostazioni del click.
 */
void setSettings(const ClickSettings& s);  // thread GUI
/**
 * @brief Genera il prossimo blocco del click.
 *
 * Thread audio. positions: posizione della base per ogni campione (-1 = base ferma) o nullptr.
 * Senza "segui la base" il click gira da solo.
 * @param out Memoria per i campioni prodotti.
 * @param frames Numero di campioni per canale.
 * @param positions Posizione della base per ogni campione, facoltativa.
 * @param beforeStart true per battere anche prima del primo battito e a posizioni negative
 *        (metronomo di RECORDING): fermo = kSilent.
 */
void render(float* out, unsigned frames, const int64_t* positions, bool beforeStart = false) noexcept;
/**
 * @brief Restituisce il battito attuale, -1 se il click è fermo.
 * @return Il battito attuale, -1 se il click è fermo.
 */
int currentBeat() const
{
    return m_beat.load(std::memory_order_relaxed);
}  // 0.. (-1 = fermo)
};

// ===========================================================================
// SPARTITO - Spartito che segue l'esecuzione (ScoreFollower.cpp)
// ===========================================================================
/**
 * @brief Parte dello spartito.
 *
 * Lo spartito arriva da un file MusicXML (.musicxml, .xml o compresso .mxl, esportato da
 * MuseScore, Finale, Sibelius, Dorico...). Le posizioni sono in semiminime ("quarti") dall'inizio
 * del brano, con ritornelli e volte già srotolati nell'ordine in cui si suona.
 */
typedef struct ScorePart
{
    std::string id;
    std::string name;
} ScorePart;

/**
 * @brief Nota dello spartito.
 */
typedef struct ScoreNote
{
    double onset = 0;   // quarti
    double dur = 0;     // quarti
    int midi = 60;      // altezza reale (trasposizione già applicata)
    int part = 0;       // indice in Score::parts
    bool tied = false;  // continuazione legata: nessun nuovo attacco
} ScoreNote;

/**
 * @brief Battuta dello spartito, nell'ordine di esecuzione.
 */
typedef struct ScoreMeasure
{
    std::string number;   // numero stampato ("12", "12a"...)
    int sourceIndex = 0;  // indice della battuta nel file (prima dei ritornelli)
    double start = 0;     // quarti
    double length = 4;    // quarti
    int beats = 4;        // indicazione di tempo, es. 6/8: beats 6, beatType 8
    int beatType = 4;
    /**
     * @brief Restituisce il numero di movimenti diretti nella battuta.
     *
     * Come la dirige un direttore: 6/8, 9/8 e 12/8 in 2, 3 e 4 movimenti.
     * @return Il numero di movimenti diretti nella battuta.
     */
    int conductBeats() const;
    /**
     * @brief Restituisce la durata di un movimento diretto, in quarti.
     * @return La durata di un movimento diretto, in quarti.
     */
    double beatUnit() const;  // quarti per movimento diretto
} ScoreMeasure;

/**
 * @brief Indicazione di tempo metronomico.
 */
typedef struct ScoreTempo
{
    double pos = 0;    // quarti
    double bpm = 120;  // quarti al minuto
} ScoreTempo;

/**
 * @brief Indicazione scritta sullo spartito.
 */
typedef struct ScoreMark
{
    enum class Kind : uint8_t { Rehearsal, Words, Dynamic, Tempo };
    double pos = 0;
    Kind kind = Kind::Words;
    std::string text;
} ScoreMark;

/**
 * @brief Spartito completo, con i ritornelli già srotolati.
 */
typedef struct Score
{
    std::string title;
    std::string composer;
    std::vector<ScorePart> parts;
    std::vector<ScoreMeasure> measures;  // nell'ordine di esecuzione
    std::vector<ScoreNote> notes;        // ordinate per attacco
    std::vector<ScoreTempo> tempos;      // ordinati; almeno uno se ci sono battute
    std::vector<ScoreMark> marks;        // ordinati
    int sourceMeasures = 0;              // battute nel file (senza ritornelli)

    /**
     * @brief Restituisce la durata dello spartito in quarti.
     * @return La durata dello spartito in quarti.
     */
    double length() const;  // quarti
    /**
     * @brief Restituisce il tempo scritto in una posizione, in quarti al minuto.
     * @param pos Posizione nello spartito, in quarti.
     * @return Il tempo scritto in una posizione, in quarti al minuto.
     */
    double bpmAt(double pos) const;
    /**
     * @brief Converte una posizione nello spartito in secondi.
     * @param pos Posizione nello spartito, in quarti.
     * @return Secondi dall'inizio.
     */
    double secondsAt(double pos) const;  // alle indicazioni di tempo dello spartito
    /**
     * @brief Converte un tempo in secondi in una posizione nello spartito.
     * @param sec Tempo in secondi.
     * @return Posizione in quarti.
     */
    double posAtSeconds(double sec) const;
    /**
     * @brief Restituisce l'indice della battuta che contiene una posizione.
     * @param pos Posizione nello spartito, in quarti.
     * @return L'indice della battuta che contiene una posizione.
     */
    int measureAt(double pos) const;  // -1 se non ci sono battute
    /**
     * @brief Prima battuta suonata con quel numero stampato (-1 se non c'è).
     * @param number Numero stampato della battuta.
     * @return Indice della battuta, -1 se non c'è.
     */
    int findMeasure(const std::string& number) const;
} Score;

/**
 * @brief Interpreta uno spartito MusicXML.
 *
 * Ritornelli (barre di ripetizione con times) e volte (1., 2.). D.C., D.S. e Coda non vengono
 * seguiti: segnalati negli avvisi.
 * @param xml Testo MusicXML.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @param warnings Avvisi raccolti.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool parseMusicXml(std::string_view xml, Score& out, std::string& error,
                   std::vector<std::string>* warnings = nullptr);
/**
 * @brief Carica uno spartito da file MusicXML, anche compresso.
 *
 * .mxl: archivio zip con META-INF/container.xml.
 * @param file Percorso del file.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @param warnings Avvisi raccolti.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool loadScore(const std::filesystem::path& file, Score& out, std::string& error,
               std::vector<std::string>* warnings = nullptr);

// Da dove arriva la posizione:
//  Audio = ascolto dei musicisti (rallenta con loro, si ferma quando si fermano);
//  Base  = posizione della base musicale (BACKING TRACK);
//  Free  = tempo fisso: non ascolta, va ai BPM impostati (o al tempo scritto).
enum class FollowMode : uint8_t { Audio, Backing, Free };
enum class FollowStatus : uint8_t { NoScore, Waiting, Following, Stopped, Lost, Ended };
/**
 * @brief Restituisce il nome leggibile dello stato dell'inseguitore.
 * @param s Stato dell'inseguitore.
 * @return Il nome leggibile dello stato dell'inseguitore.
 */
const char* followStatusName(FollowStatus s);

inline constexpr int kFollowInputMaster = -2;  // somma del Master del software
inline constexpr int kFollowInputNone = -1;

/**
 * @brief Impostazioni dell'inseguitore dello spartito.
 */
typedef struct FollowSettings
{
    FollowMode mode = FollowMode::Audio;
    int input = 0;                // ingresso fisico 0.., kFollowInputMaster
    uint64_t partMask = 0;        // parti da seguire (bit i = parte i); 0 = tutte
    float gateDb = -48.0f;        // sotto questo livello i musicisti "tacciono"
    float stopSec = 0.6f;         // silenzio dove lo spartito ha note -> fermo
    double backingOffsetSec = 0;  // Base: secondo della base dove inizia la battuta 1
    float freeTempo = 1.0f;       // Tempo fisso con fixedBpm 0: rapporto sul tempo dello spartito
    // Ascolto: quanto una nota suonata può essere lontana da quella scritta
    // (semitoni, 0..3) e contare ancora come "quella nota". Lo scopo è far
    // andare avanti il direttore, non controllare l'intonazione: più è alta,
    // più conta il tempo e meno le singole note (stonature, note sbagliate).
    float toleranceSemi = 1.0f;
    // Tempo fisso (ascolto spento): movimenti al minuto del direttore
    // (20..400); 0 = tempo scritto nello spartito per freeTempo.
    float fixedBpm = 0.0f;
} FollowSettings;

/**
 * @brief Posizione e tempo calcolati dall'inseguitore.
 */
typedef struct FollowState
{
    FollowStatus status = FollowStatus::NoScore;
    FollowMode mode = FollowMode::Audio;
    double pos = 0;         // quarti (già proiettata al momento della lettura)
    double bpm = 0;         // quarti al minuto, tempo attuale stimato
    double scoreBpm = 0;    // quarti al minuto scritti nello spartito
    double tempoRatio = 1;  // attuale / scritto
    float confidence = 0;   // 0..1
    float levelDb = -120;   // livello ascoltato
    int measure = -1;       // indice in Score::measures
    std::string measureNumber;
    int beat = 0;          // movimento diretto 1..beatsInMeasure (0 = nessuno)
    double beatPhase = 0;  // 0..1 dentro il movimento
    int beatsInMeasure = 0;
    double beatUnit = 1;       // quarti per movimento
    double beatSec = 0.5;      // durata attuale di un movimento
    std::string rehearsal;     // ultimo segno di chiamata (A, B, ...) passato
    std::string nextMark;      // prossima indicazione (lettera, dinamica, parole)
    double nextMarkBeats = 0;  // movimenti mancanti alla prossima indicazione
    uint64_t serial = 0;
} FollowState;

/**
 * @brief Spartito di un profilo di brano: file e impostazioni dell'inseguitore.
 */
typedef struct ScoreSetup
{
    std::filesystem::path file;  // vuoto = nessuno spartito
    FollowSettings follow;
} ScoreSetup;
/**
 * @brief Serializza lo spartito e le sue impostazioni.
 *
 * Lo stesso oggetto JSON del profilo (config/spartito.json senza profilo).
 * @param sc Spartito e sue impostazioni.
 * @param baseDir Cartella base dei percorsi relativi.
 * @return Testo JSON delle impostazioni.
 */
std::string scoreSetupToJson(const ScoreSetup& sc, const std::filesystem::path& baseDir);
/**
 * @brief Legge spartito e impostazioni dal testo JSON.
 * @param text Testo da elaborare.
 * @param baseDir Cartella base dei percorsi relativi.
 * @param out Risultato dell'operazione.
 * @return true se il testo è valido, altrimenti false.
 */
bool scoreSetupFromJson(std::string_view text, const std::filesystem::path& baseDir, ScoreSetup& out);

/**
 * @brief Inseguitore dello spartito.
 *
 * Il callback audio copia l'ingresso scelto in una coda lock-free; un thread calcola un
 * cromagramma ogni ~20 ms e aggiorna la posizione con un modello probabilistico (posizione +
 * tempo): le note ascoltate vengono confrontate con quelle scritte attorno alla posizione attesa.
 * Silenzio dove lo spartito ha note per più di stopSec = i musicisti si sono fermati: la posizione
 * torna al punto in cui hanno smesso e aspetta. Le pause scritte vengono contate.
 */
class ScoreFollower
{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::atomic<int> m_input{kFollowInputNone};

public:
/**
 * @brief Crea un oggetto ScoreFollower.
 */
ScoreFollower();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~ScoreFollower();
/**
 * @brief Copia non consentita.
 */
ScoreFollower(const ScoreFollower&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
ScoreFollower& operator=(const ScoreFollower&) = delete;

// --- Thread GUI ---------------------------------------------------------
/**
 * @brief Imposta lo spartito da seguire.
 * @param score Spartito da usare.
 */
void setScore(std::shared_ptr<const Score> score);
/**
 * @brief Restituisce lo spartito in uso.
 * @return Lo spartito in uso.
 */
std::shared_ptr<const Score> score() const;
/**
 * @brief Imposta modalità e parametri dell'inseguitore.
 * @param s Impostazioni dell'inseguitore.
 */
void setSettings(const FollowSettings& s);
/**
 * @brief Restituisce le impostazioni dell'inseguitore.
 * @return Le impostazioni dell'inseguitore.
 */
FollowSettings settings() const;
/**
 * @brief Avvia l'inseguimento.
 */
void start();             // Audio: in attesa del primo suono; Libero: parte
/**
 * @brief Ferma il cursore nella posizione attuale.
 */
void stop();              // ferma il cursore dov'è
/**
 * @brief Sposta il cursore a una posizione e riparte da lì.
 * @param pos Posizione nello spartito, in quarti.
 */
void locate(double pos);  // vai a una posizione (quarti) e riparti da lì
/**
 * @brief Indica se l'inseguitore è avviato.
 * @return true se l'inseguitore è avviato, altrimenti false.
 */
bool running() const;
/**
 * @brief Comunica la posizione della base all'inseguitore.
 *
 * Base: posizione della base in secondi (chiamata dal timer della GUI).
 * @param seconds Tempo in secondi.
 * @param playing true se la base è in riproduzione.
 */
void setBackingClock(double seconds, bool playing);
/**
 * @brief Restituisce lo stato attuale dell'inseguitore.
 * @return Lo stato attuale dell'inseguitore.
 */
FollowState state() const;

// --- Motore audio -------------------------------------------------------
/**
 * @brief Prepara l'analisi per la frequenza di campionamento.
 * @param sampleRate Frequenza di campionamento in Hz.
 */
void prepare(unsigned sampleRate);  // motore fermo (alloca)
/**
 * @brief Restituisce l'ingresso da ascoltare.
 * @return L'ingresso da ascoltare.
 */
int inputChannel() const noexcept
{
    return m_input.load(std::memory_order_relaxed);
}
/**
 * @brief Accoda un blocco di audio dell'ingresso scelto.
 * @param data Campioni da elaborare.
 * @param frames Numero di campioni per canale.
 */
void push(const float* data, unsigned frames) noexcept;  // thread audio

/**
 * @brief Avvia il thread di analisi.
 */
void startThread();
/**
 * @brief Ferma il thread di analisi.
 */
void stopThread();
/**
 * @brief Elabora l'audio in coda (thread di analisi; i test la chiamano direttamente).
 *
 * Restituisce i passi di analisi eseguiti.
 * @return Passi di analisi eseguiti.
 */
unsigned processNow();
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

/**
 * @brief Nome della nota MIDI con l'ottava scientifica (La4 = A4 = 440 Hz): "La4", "Do#3" (Italian) o "A4", "C#3" (English). withOctave=false: solo "La".
 * @param midi Nota MIDI.
 * @param n Notazione da usare.
 * @param withOctave true per aggiungere il numero dell'ottava.
 * @return Nome della nota.
 */
std::string tunerNoteName(int midi, TunerNotation n, bool withOctave = true);

/**
 * @brief Strumento dell'accordatore, con le sue corde.
 */
typedef struct TunerInstrument
{
    const char* name;
    std::vector<int> strings;  // note MIDI delle corde a vuoto, dalla più grave; vuoto = cromatico
} TunerInstrument;
/**
 * @brief Restituisce gli strumenti disponibili.
 *
 * Cromatico, Violino, Viola, Violoncello, Contrabbasso, Chitarra, Basso 4 e 5 corde, Ukulele,
 * Mandolino. L'indice 0 è sempre il cromatico.
 * @return Gli strumenti disponibili.
 */
const std::vector<TunerInstrument>& tunerInstruments();

/**
 * @brief Strumenti traspositori: la nota mostrata è quella scritta sulla parte.
 */
typedef struct TunerTranspose
{
    const char* name;
    int semitones;  // da aggiungere alla nota reale per avere quella scritta
} TunerTranspose;
/**
 * @brief Restituisce le trasposizioni disponibili.
 * @return Le trasposizioni disponibili.
 */
const std::vector<TunerTranspose>& tunerTransposes();

/**
 * @brief Impostazioni dell'accordatore.
 */
typedef struct TunerSettings
{
    int input = 0;               // ingresso fisico 0.. (kFollowInputNone = spento)
    float referenceHz = 440.0f;  // La4 (415..466)
    int instrument = 0;          // indice in tunerInstruments()
    int string = -1;             // corda scelta; -1 = automatica (la più vicina)
    int transpose = 0;           // indice in tunerTransposes()
    TunerNotation notation = TunerNotation::Italian;
    float toleranceCents = 3.0f;  // dentro questo scarto = intonato (verde)
    float gateDb = -60.0f;        // sotto questo livello nessuna lettura
} TunerSettings;
/**
 * @brief Serializza le impostazioni dell'accordatore.
 * @param s Impostazioni dell'accordatore.
 * @return Testo JSON delle impostazioni.
 */
std::string tunerSettingsToJson(const TunerSettings& s);
/**
 * @brief Legge le impostazioni dell'accordatore dal testo JSON.
 * @param text Testo da elaborare.
 * @param out Risultato dell'operazione.
 * @return true se il testo è valido, altrimenti false.
 */
bool tunerSettingsFromJson(std::string_view text, TunerSettings& out);

/**
 * @brief Lettura di una frequenza rispetto alle impostazioni (nota o corda più vicina).
 */
typedef struct TunerReading
{
    int midi = 69;     // nota reale di riferimento (la corda, se c'è)
    int written = 69;  // nota mostrata (trasposizione applicata)
    float cents = 0;   // scarto dalla nota di riferimento (+ = crescente)
    int string = -1;   // corda di riferimento, -1 = cromatico
    double targetHz = 440;
} TunerReading;
/**
 * @brief Confronta una frequenza con la nota o la corda più vicina.
 * @param hz Frequenza in Hz.
 * @param s Impostazioni dell'accordatore.
 * @return Lettura rispetto alle impostazioni.
 */
TunerReading tunerRead(double hz, const TunerSettings& s);
/**
 * @brief Restituisce la frequenza di una nota MIDI in Hz.
 * @param midi Nota MIDI.
 * @param referenceHz Frequenza del La4 in Hz.
 * @return La frequenza di una nota MIDI in Hz.
 */
double tunerNoteHz(int midi, double referenceHz);

/**
 * @brief Rilevatore di altezza su un blocco di campioni (alloca solo in prepare).
 */
class PitchDetector
{
private:
    struct Fft;
    std::unique_ptr<Fft> m_fft;
    unsigned m_sr = 48000, m_n = 0;
    std::vector<float> m_buf, m_acf, m_nsdf;

public:
/**
 * @brief Crea un oggetto PitchDetector.
 */
PitchDetector();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~PitchDetector();
/**
 * @brief Copia non consentita.
 */
PitchDetector(const PitchDetector&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
PitchDetector& operator=(const PitchDetector&) = delete;
/**
 * @brief Prepara il rilevatore e alloca la memoria.
 *
 * frameSize campioni per analisi (consigliati ~85 ms: 4096 a 48 kHz).
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param frameSize Campioni per analisi.
 */
void prepare(unsigned sampleRate, unsigned frameSize);
/**
 * @brief Restituisce il numero di campioni per analisi.
 * @return Il numero di campioni per analisi.
 */
unsigned frameSize() const
{
    return m_n;
}
/**
 * @brief Rileva l'altezza di un blocco di campioni.
 *
 * Restituisce i Hz (0 = nessuna altezza riconoscibile) e la chiarezza 0..1 (quanto il segnale è
 * periodico).
 * @param x Campioni da elaborare.
 * @param clarity Periodicità del segnale, 0..1.
 * @param minHz Frequenza minima in Hz.
 * @param maxHz Frequenza massima in Hz.
 * @return Frequenza in Hz, 0 se nessuna altezza è riconoscibile.
 */
double detect(const float* x, float& clarity, float minHz = kTunerMinHz, float maxHz = kTunerMaxHz) noexcept;
};

/**
 * @brief Stato dell'accordatore da mostrare.
 */
typedef struct TunerState
{
    bool active = false;  // c'è una lettura da mostrare
    bool held = false;    // ultima lettura tenuta dopo che il suono è finito
    double hz = 0;
    TunerReading reading;
    float clarity = 0;
    float levelDb = -120;
    uint64_t serial = 0;
} TunerState;

/**
 * @brief Accordatore cromatico in tempo reale.
 *
 * Il callback audio copia l'ingresso scelto in una coda lock-free (solo mentre l'accordatore è
 * acceso: schermata visibile); un thread analizza un blocco ogni ~20 ms e smussa la lettura
 * (mediana + media mobile in cent).
 */
class Tuner
{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::atomic<int> m_input{0};
    std::atomic<bool> m_enabled{false};

public:
/**
 * @brief Crea un oggetto Tuner.
 */
Tuner();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~Tuner();
/**
 * @brief Copia non consentita.
 */
Tuner(const Tuner&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
Tuner& operator=(const Tuner&) = delete;

// --- Thread GUI ---------------------------------------------------------
/**
 * @brief Imposta ingresso, strumento e tolleranza.
 * @param s Impostazioni dell'accordatore.
 */
void setSettings(const TunerSettings& s);
/**
 * @brief Restituisce le impostazioni dell'accordatore.
 * @return Le impostazioni dell'accordatore.
 */
TunerSettings settings() const;
/**
 * @brief Accende o spegne l'accordatore.
 * @param on true per attivare.
 */
void setEnabled(bool on);  // spento: nessuna copia dal callback, nessuna analisi
/**
 * @brief Indica se l'accordatore è acceso.
 * @return true se l'accordatore è acceso, altrimenti false.
 */
bool enabled() const
{
    return m_enabled.load(std::memory_order_relaxed);
}
/**
 * @brief Restituisce l'ultima lettura.
 * @return L'ultima lettura.
 */
TunerState state() const;

// --- Motore audio -------------------------------------------------------
/**
 * @brief Prepara l'analisi per la frequenza di campionamento.
 * @param sampleRate Frequenza di campionamento in Hz.
 */
void prepare(unsigned sampleRate);  // motore fermo (alloca)
/**
 * @brief Restituisce l'ingresso da ascoltare, kFollowInputNone se spento.
 * @return L'ingresso da ascoltare, kFollowInputNone se spento.
 */
int inputChannel() const noexcept
{
    return m_enabled.load(std::memory_order_relaxed) ? m_input.load(std::memory_order_relaxed) : kFollowInputNone;
}
/**
 * @brief Accoda un blocco di audio dell'ingresso scelto.
 * @param data Campioni da elaborare.
 * @param frames Numero di campioni per canale.
 */
void push(const float* data, unsigned frames) noexcept;  // thread audio

/**
 * @brief Avvia il thread di analisi.
 */
void startThread();
/**
 * @brief Ferma il thread di analisi.
 */
void stopThread();
/**
 * @brief Elabora l'audio in coda (thread di analisi; i test la chiamano direttamente).
 *
 * Restituisce le analisi eseguite.
 * @return Analisi eseguite.
 */
unsigned processNow();
};

// ===========================================================================
// FASE 9 - Profili per brano, scene e scalette (MixerModel.cpp)
// ===========================================================================
/**
 * @brief File e punti di riproduzione di un lettore di basi.
 *
 * File JSON versionati. I percorsi delle basi dentro la cartella del profilo (o sotto di essa)
 * vengono salvati relativi, gli altri assoluti: un profilo esportato con le sue basi resta valido
 * ovunque venga copiato.
 */
typedef struct PlayerSetup
{
    std::vector<std::filesystem::path> files;  // assoluti dopo il caricamento
    double startSec = 0, endSec = 0;           // fine 0 = fine del brano
    bool loop = false;
} PlayerSetup;

/**
 * @brief Scena di un brano.
 *
 * Una scena memorizza lo stato completo di mixer e monitor (volumi, pan, mute, solo, routing, EQ e
 * notch, basi e click) più click e punti di riproduzione: richiamarla applica tutto con la
 * transizione scelta.
 */
typedef struct SceneData
{
    std::string name;
    std::string mixerJson;  // MixerModel::toJson()
    ClickSettings click;
    PlayerSetup backing;  // solo punti e loop (i file sono del profilo)
    PlayerSetup multitrack;
} SceneData;

/**
 * @brief Profilo completo di un brano.
 */
typedef struct SongProfile
{
    static constexpr int kVersion = 1;
    std::string name;
    bool locked = false;
    bool autoPlay = false;  // la base parte da sola al cambio di brano
    std::string modified;   // data e ora dell'ultimo salvataggio
    std::string mixerJson;  // canali, Master, monitor, routing, EQ, notch, basi, click
    AnalyzerSettings analyzer;
    AntiLarsenSettings antiLarsen;
    RecordingSettings recording;
    ClickSettings click;
    PlayerSetup backing;
    PlayerSetup multitrack;
    ScoreSetup score;  // spartito che segue l'esecuzione
    std::vector<SceneData> scenes;
    int activeScene = -1;
} SongProfile;

/**
 * @brief Serializza un profilo.
 *
 * baseDir: cartella del file del profilo (per i percorsi relativi).
 * @param p Profilo del brano.
 * @param baseDir Cartella base dei percorsi relativi.
 * @return Testo JSON del profilo.
 */
std::string profileToJson(const SongProfile& p, const std::filesystem::path& baseDir);
/**
 * @brief Legge un profilo dal testo JSON.
 * @param text Testo da elaborare.
 * @param baseDir Cartella base dei percorsi relativi.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @param warnings Avvisi raccolti.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool profileFromJson(std::string_view text, const std::filesystem::path& baseDir, SongProfile& out,
                     std::string& error, std::vector<std::string>* warnings = nullptr);
/**
 * @brief File delle basi mancanti (da segnalare, il profilo si carica lo stesso).
 * @param p Profilo del brano.
 * @return Percorsi dei file mancanti.
 */
std::vector<std::filesystem::path> missingFiles(const SongProfile& p);

/**
 * @brief Profili in una cartella (Profiles/Songs): un file "Nome.json" per brano, copie di sicurezza in Backup/ (ultime kKeepBackups per profilo).
 */
class ProfileStore
{
private:
    std::filesystem::path m_dir;

/**
 * @brief Scrive un profilo su file.
 * @param p Profilo del brano.
 * @param file Percorso del file.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool writeFile(const SongProfile& p, const std::filesystem::path& file, std::string& error) const;
/**
 * @brief Copia il file attuale del profilo fra le copie di sicurezza.
 * @param name Nome da usare.
 */
void backup(const std::string& name) const;
/**
 * @brief Restituisce un nome di profilo non ancora usato.
 * @param base Nome di partenza.
 * @return Un nome di profilo non ancora usato.
 */
std::string uniqueName(const std::string& base) const;

public:
    static constexpr size_t kKeepBackups = 20;

/**
 * @brief Crea un oggetto ProfileStore.
 * @param dir Cartella da usare.
 */
explicit ProfileStore(std::filesystem::path dir);
/**
 * @brief Restituisce la cartella dei profili.
 * @return La cartella dei profili.
 */
const std::filesystem::path& dir() const
{
    return m_dir;
}
/**
 * @brief Restituisce i nomi dei profili in ordine alfabetico.
 * @return I nomi dei profili in ordine alfabetico.
 */
std::vector<std::string> list() const;  // nomi in ordine alfabetico
/**
 * @brief Indica se il profilo esiste.
 * @param name Nome da usare.
 * @return true se il profilo esiste, altrimenti false.
 */
bool exists(const std::string& name) const;
/**
 * @brief Restituisce il percorso del file di un profilo.
 * @param name Nome da usare.
 * @return Il percorso del file di un profilo.
 */
std::filesystem::path fileOf(const std::string& name) const;
/**
 * @brief Carica un profilo.
 * @param name Nome da usare.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @param warnings Avvisi raccolti.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool load(const std::string& name, SongProfile& out, std::string& error,
          std::vector<std::string>* warnings = nullptr) const;
/**
 * @brief Salva un profilo.
 *
 * Salva (backup del file precedente). Rifiuta se il profilo su disco è bloccato, salvo force
 * (usato da LOCK/UNLOCK).
 * @param p Profilo del brano.
 * @param error Messaggio in caso di errore.
 * @param force true per salvare anche un profilo bloccato.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool save(const SongProfile& p, std::string& error, bool force = false);
/**
 * @brief Salva il profilo con un nuovo nome, senza sovrascrivere.
 * @param p Profilo del brano.
 * @param newName Nuovo nome.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool saveAs(SongProfile& p, const std::string& newName, std::string& error);  // non sovrascrive
/**
 * @brief Duplica un profilo.
 * @param name Nome da usare.
 * @param newName Nuovo nome.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool duplicate(const std::string& name, const std::string& newName, std::string& error);
/**
 * @brief Rinomina un profilo.
 * @param name Nome da usare.
 * @param newName Nuovo nome.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool rename(const std::string& name, const std::string& newName, std::string& error);
/**
 * @brief Elimina spostando il file in Backup/ (recuperabile); rifiuta se bloccato.
 * @param name Nome da usare.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool remove(const std::string& name, std::string& error);
/**
 * @brief Blocca o sblocca un profilo.
 * @param name Nome da usare.
 * @param locked true per bloccare il profilo.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool setLocked(const std::string& name, bool locked, std::string& error);
/**
 * @brief Esporta in destDir/Nome/: profilo + basi copiate in Audio/ (percorsi relativi).
 * @param name Nome da usare.
 * @param destDir Cartella di destinazione.
 * @param outDir Cartella creata.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool exportTo(const std::string& name, const std::filesystem::path& destDir, std::filesystem::path& outDir,
              std::string& error) const;
/**
 * @brief Importa un profilo esportato: copia JSON e basi (in Audio/Nome/), nome reso unico se esiste già.
 *
 * Restituisce il nome usato.
 * @param file Percorso del file.
 * @param nameOut Nome assegnato al profilo.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool importFrom(const std::filesystem::path& file, std::string& nameOut, std::string& error);
/**
 * @brief Restituisce le copie di sicurezza di un profilo.
 * @param name Nome da usare.
 * @return Le copie di sicurezza di un profilo.
 */
std::vector<std::filesystem::path> backups(const std::string& name) const;
};

/**
 * @brief Scaletta: riferimenti ai profili per nome (nessuna copia).
 */
typedef struct Setlist
{
    static constexpr int kVersion = 1;
    std::string name;
    std::vector<std::string> songs;
} Setlist;
/**
 * @brief Serializza una scaletta.
 * @param s Scaletta.
 * @return Testo JSON della scaletta.
 */
std::string setlistToJson(const Setlist& s);
/**
 * @brief Legge una scaletta dal testo JSON.
 * @param text Testo da elaborare.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool setlistFromJson(std::string_view text, Setlist& out, std::string& error);

/**
 * @brief Archivio delle scalette.
 */
class SetlistStore
{
private:
    std::filesystem::path m_dir;

public:
/**
 * @brief Crea un oggetto SetlistStore.
 * @param dir Cartella da usare.
 */
explicit SetlistStore(std::filesystem::path dir);
/**
 * @brief Restituisce i nomi delle scalette.
 * @return I nomi delle scalette.
 */
std::vector<std::string> list() const;
/**
 * @brief Indica se la scaletta esiste.
 * @param name Nome da usare.
 * @return true se la scaletta esiste, altrimenti false.
 */
bool exists(const std::string& name) const;
/**
 * @brief Carica una scaletta.
 * @param name Nome da usare.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool load(const std::string& name, Setlist& out, std::string& error) const;
/**
 * @brief Salva una scaletta.
 * @param s Scaletta.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool save(const Setlist& s, std::string& error);
/**
 * @brief Rinomina una scaletta.
 * @param name Nome da usare.
 * @param newName Nuovo nome.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool rename(const std::string& name, const std::string& newName, std::string& error);
/**
 * @brief Elimina una scaletta.
 * @param name Nome da usare.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool remove(const std::string& name, std::string& error);
/**
 * @brief Esporta un progetto completo: scaletta + profili + basi in destDir/Nome/.
 * @param s Scaletta.
 * @param profiles Archivio dei profili.
 * @param destDir Cartella di destinazione.
 * @param outDir Cartella creata.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool exportProject(const Setlist& s, const ProfileStore& profiles, const std::filesystem::path& destDir,
                   std::filesystem::path& outDir, std::string& error) const;
};

/**
 * @brief Trova il brano successivo della scaletta.
 *
 * Navigazione nella scaletta (indice -1 = nessun brano). Non esce dai limiti.
 * @param s Scaletta.
 * @param current Indice del brano attuale.
 * @return Indice del brano, -1 se nessuno.
 */
int setlistNext(const Setlist& s, int current);
/**
 * @brief Trova il brano precedente della scaletta.
 * @param s Scaletta.
 * @param current Indice del brano attuale.
 * @return Indice del brano, -1 se nessuno.
 */
int setlistPrevious(const Setlist& s, int current);

/**
 * @brief Posizione del metronomo di RECORDING in un istante preciso.
 */
typedef struct MetronomeClock
{
    bool running = false;    // conteggio, registrazione o riascolto in corso
    int64_t position = 0;    // campione della linea del tempo, negativo durante il conteggio iniziale
    int64_t startAt = 0;     // fine del conteggio: fino a qui si conta soltanto
    int64_t steadyUs = 0;    // istante di position, microsecondi di std::chrono::steady_clock
} MetronomeClock;

/**
 * @brief Motore audio: ingressi, mixer, monitor, effetti e uscite.
 */
class AudioEngine
{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
    std::atomic<unsigned> m_nIn{0};
    std::atomic<unsigned> m_nOut{0};
    std::atomic<int> m_toneChannel{-1};

friend struct EngineCallbacks;

public:
    static constexpr unsigned kMaxChannels = kMixerMaxChannels;
    enum class LatencyState { Idle, Running, Done, TimedOut, TooNoisy };

/**
 * @brief Crea un oggetto AudioEngine.
 */
AudioEngine();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~AudioEngine();
/**
 * @brief Copia non consentita.
 */
AudioEngine(const AudioEngine&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
AudioEngine& operator=(const AudioEngine&) = delete;

/**
 * @brief Avvia in modalità DEMO o hardware secondo 'settings'.
 *
 * In hardware, se inputDevice è vuoto cerca lo L-8, poi il dispositivo predefinito.
 * @param settings Impostazioni da usare.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool start(const AudioSettings& settings, std::string& error);
/**
 * @brief Ferma il motore audio.
 */
void stop();
/**
 * @brief Restituisce lo stato del motore.
 * @return Lo stato del motore.
 */
EngineStatus status() const;
/**
 * @brief Indica se il motore è attivo.
 * @return true se il motore è attivo, altrimenti false.
 */
bool isActive() const;

/**
 * @brief Restituisce il numero di ingressi attivi.
 * @return Il numero di ingressi attivi.
 */
unsigned inputChannels() const
{
    return m_nIn.load();
}
/**
 * @brief Restituisce il numero di uscite attive.
 * @return Il numero di uscite attive.
 */
unsigned outputChannels() const
{
    return m_nOut.load();
}
/**
 * @brief Restituisce il nome di un ingresso.
 * @param ch Indice del canale.
 * @return Il nome di un ingresso.
 */
std::string inputChannelName(unsigned ch) const;
/**
 * @brief Restituisce il nome di un'uscita.
 * @param ch Indice del canale.
 * @return Il nome di un'uscita.
 */
std::string outputChannelName(unsigned ch) const;

/**
 * @brief Legge il livello di un ingresso.
 * @param ch Indice del canale.
 * @return Livello misurato.
 */
MeterReading readInputMeter(unsigned ch);  // azzera il picco letto
/**
 * @brief Legge il livello di un'uscita.
 * @param ch Indice del canale.
 * @return Livello misurato.
 */
MeterReading readOutputMeter(unsigned ch);
/**
 * @brief Legge il livello di un lato del Master.
 * @param side Lato: 0 sinistro, 1 destro.
 * @return Livello misurato.
 */
MeterReading readMasterMeter(unsigned side);  // 0 = L, 1 = R (dopo il fader Master)
/**
 * @brief Azzera gli indicatori di saturazione.
 */
void resetClips();

/**
 * @brief Pubblica nuovi parametri del mixer.
 *
 * Fase 3: pubblica nuovi parametri del mixer (thread GUI). Il motore li applica all'inizio del
 * buffer successivo con rampe di 10 ms.
 * @param snapshot Parametri da applicare.
 */
void setMixer(const MixerSnapshot& snapshot);

/**
 * @brief Pubblica nuovi parametri dei bus monitor.
 *
 * Fase 5: parametri dei 4 bus monitor (stesso meccanismo di setMixer).
 * @param snapshot Parametri da applicare.
 */
void setMonitors(const MonitorSnapshot& snapshot);

/**
 * @brief Pubblica nuovi parametri degli effetti d'insert.
 *
 * Effetti d'insert degli ingressi fisici (stesso meccanismo di setMixer).
 * @param snapshot Parametri da applicare.
 */
void setEffects(const FxSnapshot& snapshot);
/**
 * @brief Legge il livello all'uscita della catena di effetti.
 * @param ch Indice del canale.
 * @return Livello misurato.
 */
MeterReading readFxMeter(unsigned ch);                       // uscita della catena
/**
 * @brief Restituisce la riduzione di guadagno del compressore, in dB.
 * @param ch Indice del canale.
 * @return La riduzione di guadagno del compressore, in dB.
 */
float fxGainReduction(unsigned ch) const;                    // compressore, dB <= 0
/**
 * @brief Legge il livello di un lato di un monitor.
 * @param bus Indice del monitor.
 * @param side Lato: 0 sinistro, 1 destro.
 * @return Livello misurato.
 */
MeterReading readMonitorMeter(unsigned bus, unsigned side);  // dopo EQ e fader

/**
 * @brief Restituisce l'analizzatore di spettro del motore.
 *
 * Fase 4: analizzatore di spettro (ingressi e bus monitor). Il thread di analisi parte con start()
 * e si ferma con stop().
 * @return L'analizzatore di spettro del motore.
 */
SpectrumAnalyzer& analyzer();

/**
 * @brief Restituisce il registratore del motore.
 *
 * Fase 7: registratore (ingressi, Master, monitor). stop() del motore ferma anche una
 * registrazione in corso.
 * @return Il registratore del motore.
 */
Recorder& recorder();

/**
 * @brief Restituisce il lettore della base stereo nello slot attivo.
 *
 * Fase 8: lettori di basi e click, sui canali virtuali del mixer.
 * @return Il lettore della base stereo nello slot attivo.
 */
BackingPlayer& backing();     // BASE L/R (slot attivo)
/**
 * @brief Restituisce il lettore multitraccia nello slot attivo.
 * @return Il lettore multitraccia nello slot attivo.
 */
BackingPlayer& multitrack();  // TRACCIA 1-8 (slot attivo)
/**
 * @brief Restituisce il lettore della base stereo di uno slot.
 *
 * Fase 9: due slot di lettori. Il brano successivo si precarica nello slot non attivo (nessun
 * effetto sull'audio); setActiveSlot lo rende attivo e dissolve il precedente in fadeSec, poi lo
 * mette in pausa.
 * @param slot Indice dello slot.
 * @return Il lettore della base stereo di uno slot.
 */
BackingPlayer& backingSlot(int slot);
/**
 * @brief Restituisce il lettore multitraccia di uno slot.
 * @param slot Indice dello slot.
 * @return Il lettore multitraccia di uno slot.
 */
BackingPlayer& multitrackSlot(int slot);
/**
 * @brief Restituisce lo slot di lettori attivo.
 * @return Lo slot di lettori attivo.
 */
int activeSlot() const;
/**
 * @brief Rende attivo uno slot e dissolve il precedente.
 * @param slot Indice dello slot.
 * @param fadeSec Durata della dissolvenza in secondi.
 */
void setActiveSlot(int slot, float fadeSec);
/**
 * @brief Restituisce il lettore per riascoltare e sovraincidere le registrazioni.
 * @return Il lettore delle registrazioni.
 */
TakePlayer& takes();
/**
 * @brief Sceglie le uscite del riascolto.
 * @param left Indice dell'uscita sinistra (la destra è la successiva), -1 = nessuna.
 */
void setTakeOutput(int left);
/**
 * @brief Restituisce il tempo della registrazione o del riascolto, per mostrare i battiti altrove.
 *
 * Solo thread GUI.
 * @return Posizione e istante dell'ultimo blocco elaborato.
 */
MetronomeClock metronomeClock();
/**
 * @brief Restituisce il metronomo di RECORDING, sulle stesse uscite del riascolto e mai registrato.
 *
 * Batte con il riascolto e durante startTransport(). Serve ClickSettings::followPlayer acceso.
 * @return Il metronomo di RECORDING.
 */
ClickGenerator& metronome();
/**
 * @brief Prepara la partenza di una registrazione con il metronomo.
 *
 * Il metronomo batte per countIn campioni prima di from; poi, sul campione esatto, parte il
 * riascolto (se takes() è in play) o il tempo di una registrazione nuova. Un Recorder avviato con
 * followTransport comincia in quel punto. Per il riascolto va chiamata prima di TakePlayer::play.
 * @param from Posizione di partenza in campioni.
 * @param countIn Durata del conteggio in campioni, 0 = nessuno.
 * @param withTake true se dopo il conteggio parte il riascolto, false per una registrazione nuova.
 */
void startTransport(int64_t from, int64_t countIn, bool withTake);
/**
 * @brief Annulla il conteggio e ferma il tempo della registrazione nuova.
 */
void stopTransport();
/**
 * @brief Indica se è in corso il conteggio.
 * @return true durante il conteggio, altrimenti false.
 */
bool countingIn() const;
/**
 * @brief Restituisce il generatore del click.
 * @return Il generatore del click.
 */
ClickGenerator& click();  // CLICK
/**
 * @brief Restituisce l'inseguitore dello spartito del motore.
 *
 * Spartito che segue l'esecuzione (riceve l'ingresso scelto).
 * @return L'inseguitore dello spartito del motore.
 */
ScoreFollower& follower();
/**
 * @brief Restituisce l'accordatore del motore.
 *
 * Accordatore (riceve l'ingresso scelto mentre è acceso).
 * @return L'accordatore del motore.
 */
Tuner& tuner();
/**
 * @brief Legge il livello di un canale virtuale.
 * @param v Indice del canale virtuale.
 * @return Livello misurato.
 */
MeterReading readVirtualMeter(unsigned v);

/**
 * @brief Imposta il tono di prova su un'uscita.
 *
 * Tono di prova su un'uscita (-1 = spento). Livello in dBFS.
 * @param outputChannel Indice dell'uscita, -1 per spegnere il tono.
 * @param frequencyHz Frequenza in Hz.
 * @param levelDb Livello in dB.
 */
void setTestTone(int outputChannel, float frequencyHz, float levelDb);
/**
 * @brief Restituisce l'uscita del tono di prova, -1 se spento.
 * @return L'uscita del tono di prova, -1 se spento.
 */
int testToneChannel() const
{
    return m_toneChannel.load();
}

/**
 * @brief Avvia la misura di latenza andata e ritorno.
 *
 * Misura di latenza andata/ritorno: invia un impulso sull'uscita e lo cerca sull'ingresso. Non
 * bloccante: chiamare pollLatency() finché non è finita.
 * @param outputChannel Indice dell'uscita.
 * @param inputChannel Indice dell'ingresso.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool startLatencyMeasurement(unsigned outputChannel, unsigned inputChannel, std::string& error);
/**
 * @brief Controlla l'avanzamento della misura di latenza.
 * @param latencyMs Latenza misurata in millisecondi.
 * @param latencyFrames Latenza misurata in campioni.
 * @return Stato della misura.
 */
LatencyState pollLatency(double& latencyMs, unsigned& latencyFrames);

// --- Nucleo di elaborazione (usato dal callback e dai test) -------------
/**
 * @brief Prepara il nucleo di elaborazione e alloca la memoria.
 *
 * prepare() alloca; process() non alloca, non blocca e non fa I/O.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @param maxFrames Numero massimo di campioni per blocco.
 * @param nIn Numero di ingressi.
 * @param nOut Numero di uscite.
 */
void prepare(unsigned sampleRate, unsigned maxFrames, unsigned nIn, unsigned nOut);
/**
 * @brief Elabora un blocco di ingressi e produce le uscite.
 * @param in Ingressi interlacciati.
 * @param out Memoria per le uscite interlacciate.
 * @param frames Numero di campioni per canale.
 * @param inputOverflow true se il driver ha perso campioni in ingresso.
 * @param outputUnderflow true se il driver non ha ricevuto campioni in tempo.
 */
void process(const float* in, float* out, unsigned frames, bool inputOverflow,
             bool outputUnderflow) noexcept;
};

/**
 * @brief Percorso in UTF-8 da mostrare (path::string() su Windows può lanciare eccezioni).
 * @param p Percorso da elaborare.
 * @return Testo del percorso in UTF-8.
 */
std::string pathText(const std::filesystem::path& p);

// ---------------------------------------------------------------------------
// SCHEDA SD dello L-8 (lettura)
// ---------------------------------------------------------------------------
/**
 * @brief Dati dell'intestazione di un file WAV.
 *
 * Lo L-8 registra sulla scheda SD un progetto per cartella:
 *   PROJECT/<nome>/TRACK01.WAV ... TRACK06.WAV   (mono, CH1-CH6)
 *   PROJECT/<nome>/TRACK07_ST.WAV, TRACK08_ST.WAV (stereo, CH7-CH8)
 *   PROJECT/<nome>/MASTER.WAV                     (stereo)
 *   PROJECT/<nome>/L8PRJDATA.ZDT                  (impostazioni del progetto)
 *   SOUND_PAD/...WAV, L8PADSETTING.ZST            (suoni dei pad)
 * Nome predefinito del progetto: AAMMGG_HHMMSS. Oltre 2 GB lo L-8 continua in
 * file _01, _02... Il PC vede la scheda come un disco quando lo L-8 è in
 * RECORDER > SETTING > SD CARD > CARD READER (in quel modo non fa da scheda
 * audio), oppure con un lettore di schede.
 */
typedef struct WavHeader
{
    unsigned channels = 0;
    unsigned sampleRate = 0;
    unsigned bits = 0;
    bool floatFormat = false;
    uint64_t frames = 0;
    bool truncated = false;  // dati più corti di quanto dichiarato (registrazione interrotta)
    /**
     * @brief Restituisce la durata in secondi.
     * @return La durata in secondi.
     */
    double seconds() const
    {
        return sampleRate ? static_cast<double>(frames) / sampleRate : 0.0;
    }
} WavHeader;
/**
 * @brief Legge solo l'intestazione (RIFF/WAVE, anche WAVE_FORMAT_EXTENSIBLE): veloce anche su file di GB.
 * @param file Percorso del file.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool readWavHeader(const std::filesystem::path& file, WavHeader& out, std::string& error);

enum class SdFileRole { Track, Master, Pad, Other };

/**
 * @brief File audio della scheda SD.
 */
typedef struct SdAudioFile
{
    std::filesystem::path path;
    std::string name;  // nome del file
    SdFileRole role = SdFileRole::Other;
    int track = 0;     // numero di TRACKnn (primo della coppia per TRACK09_10), 0 altrimenti
    int trackEnd = 0;  // secondo canale della coppia (10 per TRACK09_10), 0 altrimenti
    int part = 0;      // 0 = primo file, 1 = _01 ... (continuazioni oltre 2 GB)
    uint64_t bytes = 0;
    bool valid = false;  // intestazione WAV letta
    std::string error;
    WavHeader wav;
    /**
     * @brief Restituisce l'etichetta del file da mostrare.
     * @return L'etichetta del file da mostrare.
     */
    std::string label() const;  // "CH1", "CH7 ST", "MASTER", altrimenti il nome del file
} SdAudioFile;

/**
 * @brief Progetto registrato sulla scheda SD.
 */
typedef struct SdProject
{
    std::string name;
    std::filesystem::path dir;
    bool soundPad = false;           // la cartella SOUND_PAD (non un progetto)
    bool hasProjectData = false;     // L8PRJDATA.ZDT presente
    std::vector<SdAudioFile> files;  // tracce 1-8 (con le parti), MASTER, altri
    uint64_t bytes = 0;              // tutti i file della cartella
    double seconds = 0;              // traccia più lunga (parti sommate)
    unsigned sampleRate = 0;         // del primo file valido
    unsigned bits = 0;
    std::string dateText;  // da AAMMGG_HHMMSS ("14/03/2019 18:48"), vuoto se rinominato
} SdProject;

/**
 * @brief Contenuto di una scheda SD.
 */
typedef struct SdCardContent
{
    std::filesystem::path root;       // cartella letta
    bool l8 = false;                  // struttura dello L-8 riconosciuta
    std::vector<SdProject> projects;  // più recenti prima, SOUND PAD in fondo
    uint64_t bytes = 0;
} SdCardContent;

/**
 * @brief Ricava data e ora dal nome di un progetto.
 *
 * "190314_184820" -> "14/03/2019 18:48"; vuoto se il nome non è una data.
 * @param name Nome da usare.
 * @return Data e ora leggibili, testo vuoto se il nome non è una data.
 */
std::string sdProjectDateText(const std::string& name);
/**
 * @brief Indica se la cartella ha la struttura di una scheda dello L-8.
 *
 * Vero se la cartella contiene PROJECT/ o SOUND_PAD/ come li scrive lo L-8.
 * @param root Cartella radice.
 * @return true se la cartella ha la struttura di una scheda dello L-8, altrimenti false.
 */
bool sdLooksLikeL8(const std::filesystem::path& root);
/**
 * @brief Legge i progetti di una scheda SD.
 *
 * root può essere la radice della scheda, la cartella PROJECT o una cartella di progetto.
 * @param root Cartella radice.
 * @return Contenuto trovato.
 */
SdCardContent scanSdCard(const std::filesystem::path& root);
/**
 * @brief Dischi e punti di montaggio con la struttura dello L-8 (Windows: unità D:-Z:; Linux: /media, /run/media, /mnt; macOS: /Volumes).
 * @return Cartelle radice delle schede trovate.
 */
std::vector<std::filesystem::path> findL8Cards();
/**
 * @brief Converte una dimensione in un testo leggibile.
 * @param bytes Dimensione in byte.
 * @return Testo con l'unità di misura.
 */
std::string sdFormatBytes(uint64_t bytes);
/**
 * @brief Converte una durata in un testo leggibile.
 * @param seconds Durata in secondi.
 * @return Testo della durata.
 */
std::string sdFormatDuration(double seconds);

/**
 * @brief Copia in un thread, a blocchi (avanzamento e annullamento).
 *
 * Ogni file si scrive prima come .part e si rinomina solo a copia finita; un file già presente con
 * la stessa misura si salta (copia ripresa dopo un'interruzione).
 */
class SdCopyJob
{
public:
    /**
     * @brief File da copiare.
     */
    typedef struct Item
    {
        std::filesystem::path from, to;
        uint64_t bytes = 0;
    } Item;
    /**
     * @brief Avanzamento della copia.
     */
    typedef struct Progress
    {
        uint64_t done = 0, total = 0;
        size_t file = 0, files = 0, skipped = 0;
        std::string current;
        bool running = false, finished = false, cancelled = false;
        std::string error;
    } Progress;

private:
    mutable std::mutex m_mu;
    Progress m_prog;
    std::atomic<bool> m_cancel{false};
    std::thread m_th;

/**
 * @brief Esegue la copia nel thread dedicato.
 * @param items File da copiare.
 */
void run(std::vector<Item> items);

public:
/**
 * @brief Crea un oggetto SdCopyJob.
 */
SdCopyJob() = default;
/**
 * @brief Libera le risorse dell'oggetto.
 */
~SdCopyJob();
/**
 * @brief Copia non consentita.
 */
SdCopyJob(const SdCopyJob&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
SdCopyJob& operator=(const SdCopyJob&) = delete;

/**
 * @brief Avvia la copia.
 * @param items File da copiare.
 * @return true se la copia è partita, false se una è già in corso.
 */
bool start(std::vector<Item> items);  // false se una copia è già in corso
/**
 * @brief Chiede l'annullamento della copia.
 */
void cancel();
/**
 * @brief Attende la fine del thread di copia.
 */
void wait();  // attende la fine del thread
/**
 * @brief Indica se la copia è in corso.
 * @return true se la copia è in corso, altrimenti false.
 */
bool running() const;
/**
 * @brief Restituisce l'avanzamento della copia.
 * @return L'avanzamento della copia.
 */
Progress progress() const;
};
/**
 * @brief File da copiare per un progetto (tutta la cartella, sottocartelle comprese) in destRoot/PROJECT/<nome>/ (SOUND_PAD in destRoot/SOUND_PAD/): la copia ha la stessa struttura della scheda e si rilegge con scanSdCard(destRoot).
 * @param project Progetto da copiare.
 * @param destRoot Cartella di destinazione della copia.
 * @return File da copiare con la loro destinazione.
 */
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

/**
 * @brief Comando ricevuto dal telefono.
 */
typedef struct RemoteCommand
{
    enum class Type { Fader, Pan, Mute, Solo, MasterFader, MasterMute, SendLevel, SendMute, MonitorFader, MonitorMute, Live, Record, Metronome };
    Type type = Type::Fader;
    int strip = -1;   // indice globale della striscia (MixerModel::strip)
    int bus = -1;     // monitor 0..kMonitorBuses-1
    float value = 0;  // dB per fader e mandate, -1..1 per il pan
    bool on = false;  // mute / solo, registrazione avviata, metronomo acceso
    int action = -1;  // indice in kRemoteLiveActions
} RemoteCommand;

/**
 * @brief Interpreta un comando JSON, per esempio {"t":"fader","s":3,"pos":0.76} ("pos" = corsa 0..1 del fader, oppure "v" = dB), {"t":"mute","s":2,"on":true}, {"t":"send","m":0,"s":4,"pos":0.5}, {"t":"live","a":"nextSong"}, {"t":"rec","a":"start"} o "stop", {"t":"metro","on":true}.
 *
 * Controlla tipi e intervalli; l'esistenza della striscia la verifica la GUI.
 * @param j Oggetto JSON.
 * @param out Risultato dell'operazione.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool parseRemoteCommand(const nlohmann::json& j, RemoteCommand& out, std::string& error);

/**
 * @brief Indirizzo IPv4 di una scheda di rete attiva (loopback esclusa).
 */
typedef struct LocalAddress
{
    std::string address;  // es. 192.168.137.1
    std::string interfaceName;
    bool hotspot = false;  // indirizzo tipico dell'hotspot di Windows o di NetworkManager
} LocalAddress;
/**
 * @brief Restituisce gli indirizzi IPv4 delle schede di rete attive.
 * @return Gli indirizzi IPv4 delle schede di rete attive.
 */
std::vector<LocalAddress> localIPv4Addresses();

/**
 * @brief Pagina web per il telefono (web/remote.html, incorporata dalla build).
 * @return Testo HTML della pagina.
 */
std::string_view remotePageHtml();
/**
 * @brief Pagina del direttore per i musicisti (web/direttore.html).
 * @return Testo HTML della pagina.
 */
std::string_view conductorPageHtml();

/**
 * @brief Controlla che la richiesta arrivi dalla pagina del programma.
 *
 * Controlli sulle richieste dei browser (vedi RemoteServer.cpp).
 * @param origin Intestazione Origin della richiesta.
 * @param host Intestazione Host della richiesta.
 * @return true se origine e host coincidono, altrimenti false.
 */
bool sameOriginRequest(const std::string& origin, const std::string& host);
/**
 * @brief Controlla che l'intestazione Host indichi un nome locale.
 * @param hostHeader Intestazione Host della richiesta.
 * @return true se il nome è ammesso, altrimenti false.
 */
bool isLocalHostName(const std::string& hostHeader);
/**
 * @brief PIN casuale di 6 cifre, proposto a chi non ne ha ancora scelto uno.
 * @return PIN generato.
 */
std::string randomRemotePin();

/**
 * @brief Server web per il controllo remoto.
 */
class RemoteServer
{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;

public:
    /**
     * @brief Dispositivo collegato di recente.
     */
    typedef struct Client
    {
        std::string address;
        std::string agent;
        double secondsAgo = 0;
    } Client;

    static constexpr size_t kMaxQueue = 1024;
    static constexpr int kMaxPinFailures = 5;        // poi 30 s di blocco per quell'indirizzo
    static constexpr int kMaxTotalPinFailures = 30;  // in un minuto, da tutti: 1 minuto di blocco per i nuovi

/**
 * @brief Crea un oggetto RemoteServer.
 */
RemoteServer();
/**
 * @brief Libera le risorse dell'oggetto.
 */
~RemoteServer();
/**
 * @brief Copia non consentita.
 */
RemoteServer(const RemoteServer&) = delete;
/**
 * @brief Assegnazione non consentita.
 * @return Riferimento a questo oggetto.
 */
RemoteServer& operator=(const RemoteServer&) = delete;

/**
 * @brief Avvia il server.
 *
 * host "0.0.0.0" = tutte le schede di rete. port 0 = porta libera qualsiasi (test).
 * @param host Indirizzo su cui ascoltare.
 * @param port Porta TCP.
 * @param pin Codice di accesso, vuoto se non richiesto.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool start(const std::string& host, unsigned port, const std::string& pin, std::string& error);
/**
 * @brief Ferma il server.
 */
void stop();
/**
 * @brief Indica se il server è avviato.
 * @return true se il server è avviato, altrimenti false.
 */
bool running() const;
/**
 * @brief Restituisce la porta in uso.
 * @return La porta in uso.
 */
unsigned port() const;

/**
 * @brief Pubblica lo stato del mixer per i telefoni.
 * @param json Testo JSON.
 */
void publishState(std::string json);  // thread GUI
/**
 * @brief Pubblica lo stato del direttore per la pagina dei musicisti.
 *
 * Spartito che segue: stato del direttore per /direttore (senza PIN, sola lettura).
 * @param json Testo JSON.
 */
void publishScore(std::string json);        // thread GUI
/**
 * @brief Preleva i comandi ricevuti.
 * @return Comandi in attesa, nell'ordine di arrivo.
 */
std::vector<RemoteCommand> takeCommands();  // thread GUI
/**
 * @brief Dispositivi che hanno fatto richieste autorizzate negli ultimi 'seconds' secondi.
 * @param seconds Intervallo di tempo in secondi.
 * @return Dispositivi trovati.
 */
std::vector<Client> recentClients(double seconds) const;
};

}  // namespace zl8
