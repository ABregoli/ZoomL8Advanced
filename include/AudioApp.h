// ZOOM L-8 ADVANCED - dichiarazioni del nucleo (nessuna dipendenza dalla GUI).
//
// Separazione logica (vedi docs/PIANO_DI_LAVORO.md):
//   Configurazione e modello  -> MixerModel.cpp      (Fase 1, 3, 9)
//   Hardware Zoom L-8         -> ZoomL8Device.cpp    (Fase 2)
//   Motore audio              -> AudioEngine.cpp     (Fase 2, 3, 5, 8)
//   DSP                       -> DSPProcessor.cpp    (Fase 4, 5, 6)
//   Registrazione             -> RecordingEngine.cpp (Fase 7)
// Le classi delle fasi successive verranno dichiarate qui quando implementate.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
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

struct AppConfig {
    int version = kConfigVersion;
    AudioSettings audio;
    PathSettings paths;
    UiSettings ui;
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

// Cerca config/default.json accanto all'eseguibile, poi nella cartella
// corrente. Se non lo trova usa la cartella dell'eseguibile come radice.
std::filesystem::path findDataRoot(const std::filesystem::path& executablePath);

// Calcola i percorsi (relativi alla radice se non assoluti) e crea le
// cartelle mancanti. Restituisce false se una cartella non può essere creata.
bool prepareAppPaths(const std::filesystem::path& root, const AppConfig& cfg,
                     AppPaths& out, std::string& error);

// Carica user.json se esiste, altrimenti default.json, altrimenti i valori
// predefiniti interni. Non fallisce mai: gli avvisi spiegano cosa è successo.
ConfigResult loadEffectiveConfig(const AppPaths& paths, AppConfig& out);

} // namespace zl8
