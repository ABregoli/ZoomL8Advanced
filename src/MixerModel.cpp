// ZOOM L-8 ADVANCED - modello dati e persistenza JSON.
// Fase 1: configurazione generale e cartelle dati.
// Fase 3 e 9: modello del mixer, routing, profili, scene e scalette.
#include "AudioApp.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <system_error>

namespace zl8 {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

bool isPowerOfTwo(unsigned v) { return v != 0 && (v & (v - 1)) == 0; }

template <typename T>
void readField(const json& obj, const char* key, T& target, std::vector<std::string>& warnings,
               const std::string& section) {
    auto it = obj.find(key);
    if (it == obj.end()) return; // campo mancante: resta il predefinito
    try {
        target = it->get<T>();
    } catch (const json::exception&) {
        warnings.push_back(section + "." + key + ": tipo non valido, uso il valore predefinito");
    }
}

} // namespace

std::vector<std::string> sanitizeConfig(AppConfig& cfg) {
    std::vector<std::string> fixes;
    auto& a = cfg.audio;

    static const char* apis[] = {"auto", "wasapi", "asio", "alsa", "pulse", "jack", "demo"};
    if (std::find(std::begin(apis), std::end(apis), a.api) == std::end(apis)) {
        fixes.push_back("audio.api '" + a.api + "' sconosciuta, uso 'auto'");
        a.api = "auto";
    }
    if (std::find(std::begin(kSupportedSampleRates), std::end(kSupportedSampleRates), a.sampleRate) ==
        std::end(kSupportedSampleRates)) {
        fixes.push_back("audio.sampleRate " + std::to_string(a.sampleRate) + " non supportata, uso 48000");
        a.sampleRate = 48000;
    }
    if (!isPowerOfTwo(a.bufferFrames) || a.bufferFrames < kMinBufferFrames ||
        a.bufferFrames > kMaxBufferFrames) {
        unsigned fixed = kMinBufferFrames;
        while (fixed < a.bufferFrames && fixed < kMaxBufferFrames) fixed <<= 1;
        fixes.push_back("audio.bufferFrames " + std::to_string(a.bufferFrames) + " non valido, uso " +
                        std::to_string(fixed));
        a.bufferFrames = fixed;
    }
    if (cfg.ui.width < 800 || cfg.ui.height < 600) {
        fixes.push_back("ui: dimensioni troppo piccole, uso 1920x1080");
        cfg.ui.width = 1920;
        cfg.ui.height = 1080;
    }
    for (auto* p : {&cfg.paths.profiles, &cfg.paths.setlists, &cfg.paths.recordings}) {
        if (p->empty()) {
            fixes.push_back("paths: cartella vuota sostituita con il valore predefinito");
        }
    }
    PathSettings def;
    if (cfg.paths.profiles.empty()) cfg.paths.profiles = def.profiles;
    if (cfg.paths.setlists.empty()) cfg.paths.setlists = def.setlists;
    if (cfg.paths.recordings.empty()) cfg.paths.recordings = def.recordings;
    return fixes;
}

ConfigResult parseConfig(std::string_view jsonText, AppConfig& out) {
    ConfigResult r;
    json j;
    try {
        j = json::parse(jsonText.begin(), jsonText.end());
    } catch (const json::parse_error& e) {
        r.error = std::string("JSON non valido: ") + e.what();
        return r;
    }
    if (!j.is_object()) {
        r.error = "la radice del file non è un oggetto JSON";
        return r;
    }
    if (j.value("format", std::string()) != kConfigFormat) {
        r.error = "formato non riconosciuto (atteso \"" + std::string(kConfigFormat) + "\")";
        return r;
    }
    int version = j.value("version", 0);
    if (version < 1) {
        r.error = "numero di versione mancante o non valido";
        return r;
    }
    if (version > kConfigVersion) {
        r.error = "configurazione creata da una versione più recente (v" + std::to_string(version) +
                  "), questa build supporta fino alla v" + std::to_string(kConfigVersion);
        return r;
    }
    // Qui verranno aggiunte le migrazioni v1 -> v2 -> ... quando servono.

    AppConfig cfg;
    if (auto it = j.find("audio"); it != j.end() && it->is_object()) {
        const auto& a = *it;
        readField(a, "api", cfg.audio.api, r.warnings, "audio");
        readField(a, "inputDevice", cfg.audio.inputDevice, r.warnings, "audio");
        readField(a, "outputDevice", cfg.audio.outputDevice, r.warnings, "audio");
        readField(a, "sampleRate", cfg.audio.sampleRate, r.warnings, "audio");
        readField(a, "bufferFrames", cfg.audio.bufferFrames, r.warnings, "audio");
        readField(a, "demoMode", cfg.audio.demoMode, r.warnings, "audio");
    }
    if (auto it = j.find("paths"); it != j.end() && it->is_object()) {
        readField(*it, "profiles", cfg.paths.profiles, r.warnings, "paths");
        readField(*it, "setlists", cfg.paths.setlists, r.warnings, "paths");
        readField(*it, "recordings", cfg.paths.recordings, r.warnings, "paths");
    }
    if (auto it = j.find("ui"); it != j.end() && it->is_object()) {
        readField(*it, "width", cfg.ui.width, r.warnings, "ui");
        readField(*it, "height", cfg.ui.height, r.warnings, "ui");
        readField(*it, "startScreen", cfg.ui.startScreen, r.warnings, "ui");
    }
    cfg.version = kConfigVersion;
    auto fixes = sanitizeConfig(cfg);
    r.warnings.insert(r.warnings.end(), fixes.begin(), fixes.end());
    out = std::move(cfg);
    r.ok = true;
    return r;
}

ConfigResult loadConfig(const fs::path& file, AppConfig& out) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        ConfigResult r;
        r.error = "impossibile aprire " + file.string();
        return r;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return parseConfig(ss.str(), out);
}

std::string configToJson(const AppConfig& cfg) {
    json j = {
        {"format", kConfigFormat},
        {"version", kConfigVersion},
        {"audio",
         {{"api", cfg.audio.api},
          {"inputDevice", cfg.audio.inputDevice},
          {"outputDevice", cfg.audio.outputDevice},
          {"sampleRate", cfg.audio.sampleRate},
          {"bufferFrames", cfg.audio.bufferFrames},
          {"demoMode", cfg.audio.demoMode}}},
        {"paths",
         {{"profiles", cfg.paths.profiles},
          {"setlists", cfg.paths.setlists},
          {"recordings", cfg.paths.recordings}}},
        {"ui", {{"width", cfg.ui.width}, {"height", cfg.ui.height}, {"startScreen", cfg.ui.startScreen}}},
    };
    return j.dump(2) + "\n";
}

bool saveConfig(const fs::path& file, const AppConfig& cfg, std::string& error) {
    std::error_code ec;
    if (file.has_parent_path()) fs::create_directories(file.parent_path(), ec);
    fs::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "impossibile scrivere " + tmp.string();
            return false;
        }
        out << configToJson(cfg);
        if (!out.flush()) {
            error = "errore di scrittura su " + tmp.string();
            return false;
        }
    }
    fs::rename(tmp, file, ec);
    if (ec) {
        // Su alcuni filesystem rename non sovrascrive: rimuovi e riprova.
        fs::remove(file, ec);
        fs::rename(tmp, file, ec);
        if (ec) {
            error = "impossibile sostituire " + file.string() + ": " + ec.message();
            return false;
        }
    }
    return true;
}

fs::path findDataRoot(const fs::path& executablePath) {
    std::error_code ec;
    std::vector<fs::path> candidates;
    if (!executablePath.empty()) {
        fs::path exeDir = fs::absolute(executablePath, ec).lexically_normal().parent_path();
        candidates.push_back(exeDir);
        candidates.push_back(exeDir.parent_path()); // es. build/Release -> build
    }
    candidates.push_back(fs::current_path(ec));
    for (const auto& c : candidates) {
        if (!c.empty() && fs::exists(c / "config" / "default.json", ec)) return c;
    }
    return candidates.front();
}

bool prepareAppPaths(const fs::path& root, const AppConfig& cfg, AppPaths& out, std::string& error) {
    auto resolve = [&](const std::string& p) {
        fs::path path(p);
        return path.is_absolute() ? path : root / path;
    };
    out.root = root;
    out.defaultConfig = root / "config" / "default.json";
    out.userConfig = root / "config" / "user.json";
    out.profiles = resolve(cfg.paths.profiles);
    out.setlists = resolve(cfg.paths.setlists);
    out.recordings = resolve(cfg.paths.recordings);

    for (const auto& dir : {out.profiles, out.setlists, out.recordings}) {
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (ec || !fs::is_directory(dir)) {
            error = "impossibile creare la cartella " + dir.string() + (ec ? ": " + ec.message() : "");
            return false;
        }
    }
    return true;
}

ConfigResult loadEffectiveConfig(const AppPaths& paths, AppConfig& out) {
    std::error_code ec;
    ConfigResult result;
    if (fs::exists(paths.userConfig, ec)) {
        result = loadConfig(paths.userConfig, out);
        if (result.ok) return result;
        result.warnings.push_back("user.json ignorato (" + result.error + "), uso default.json");
    }
    if (fs::exists(paths.defaultConfig, ec)) {
        auto def = loadConfig(paths.defaultConfig, out);
        def.warnings.insert(def.warnings.begin(), result.warnings.begin(), result.warnings.end());
        if (def.ok) return def;
        def.warnings.push_back("default.json non valido (" + def.error + "), uso i valori interni");
        result = def;
    } else {
        result.warnings.push_back("config/default.json non trovato, uso i valori interni");
    }
    out = AppConfig{};
    result.ok = true;
    result.error.clear();
    return result;
}

} // namespace zl8
