// ZOOM L-8 ADVANCED - modello dati e persistenza JSON.
// Fase 1: configurazione generale e cartelle dati.
// Fase 3: modello del mixer (canali, Master, uscite), legge di pan, scala del
//         fader, snapshot per il motore audio, salvataggio JSON.
// Fase 9: profili, scene e scalette.
#include "AudioApp.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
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
    auto& an = cfg.analyzer;
    if (std::find(std::begin(kFftSizes), std::end(kFftSizes), an.fftSize) == std::end(kFftSizes)) {
        fixes.push_back("analyzer.fftSize " + std::to_string(an.fftSize) + " non valido, uso 4096");
        an.fftSize = 4096;
    }
    if (!(an.averagingMs >= 0.0f && an.averagingMs <= 5000.0f)) {
        fixes.push_back("analyzer.averagingMs fuori range (0..5000), uso 300");
        an.averagingMs = 300.0f;
    }
    if (!(an.peakHoldSec >= 0.0f && an.peakHoldSec <= 60.0f)) {
        fixes.push_back("analyzer.peakHoldSec fuori range (0..60), uso 2");
        an.peakHoldSec = 2.0f;
    }
    auto& al = cfg.antiLarsen;
    if (!(al.sensitivity >= 0.0f && al.sensitivity <= 1.0f)) {
        fixes.push_back("antiLarsen.sensitivity fuori range (0..1), uso 0.5");
        al.sensitivity = 0.5f;
    }
    if (al.maxAutoFilters < 1 || al.maxAutoFilters > kEqNotches) {
        fixes.push_back("antiLarsen.maxAutoFilters fuori range (1..8), uso 4");
        al.maxAutoFilters = 4;
    }
    if (!(al.maxCutDb >= -30.0f && al.maxCutDb <= -3.0f)) {
        fixes.push_back("antiLarsen.maxCutDb fuori range (-30..-3), uso -12");
        al.maxCutDb = -12.0f;
    }
    auto& ck = cfg.click;
    if (!(ck.bpm >= 30.0f && ck.bpm <= 300.0f)) {
        fixes.push_back("click.bpm fuori range (30..300), uso 120");
        ck.bpm = 120.0f;
    }
    if (ck.beatsPerBar < 1 || ck.beatsPerBar > 12) {
        fixes.push_back("click.beatsPerBar fuori range (1..12), uso 4");
        ck.beatsPerBar = 4;
    }
    if (!(ck.levelDb >= -40.0f && ck.levelDb <= 0.0f)) {
        fixes.push_back("click.levelDb fuori range (-40..0), uso -6");
        ck.levelDb = -6.0f;
    }
    if (!(ck.offsetSec >= 0.0f && ck.offsetSec <= 10.0f)) {
        fixes.push_back("click.offsetSec fuori range (0..10), uso 0");
        ck.offsetSec = 0.0f;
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
    // Campi di intestazione letti senza eccezioni anche se hanno il tipo sbagliato.
    const auto fmt = j.find("format");
    if (fmt == j.end() || !fmt->is_string() || fmt->get<std::string>() != kConfigFormat) {
        r.error = "formato non riconosciuto (atteso \"" + std::string(kConfigFormat) + "\")";
        return r;
    }
    const auto ver = j.find("version");
    const int version = (ver != j.end() && ver->is_number_integer()) ? ver->get<int>() : 0;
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
    if (auto it = j.find("analyzer"); it != j.end() && it->is_object()) {
        readField(*it, "fftSize", cfg.analyzer.fftSize, r.warnings, "analyzer");
        readField(*it, "averagingMs", cfg.analyzer.averagingMs, r.warnings, "analyzer");
        readField(*it, "peakHoldSec", cfg.analyzer.peakHoldSec, r.warnings, "analyzer");
    }
    if (auto it = j.find("antiLarsen"); it != j.end() && it->is_object()) {
        std::string mode = antiLarsenModeName(cfg.antiLarsen.mode);
        readField(*it, "mode", mode, r.warnings, "antiLarsen");
        if (mode == "off") cfg.antiLarsen.mode = AntiLarsenMode::Off;
        else if (mode == "auto") cfg.antiLarsen.mode = AntiLarsenMode::Auto;
        else if (mode == "assist") cfg.antiLarsen.mode = AntiLarsenMode::Assist;
        else r.warnings.push_back("antiLarsen.mode '" + mode + "' non valido, uso assist");
        readField(*it, "sensitivity", cfg.antiLarsen.sensitivity, r.warnings, "antiLarsen");
        readField(*it, "maxAutoFilters", cfg.antiLarsen.maxAutoFilters, r.warnings, "antiLarsen");
        readField(*it, "maxCutDb", cfg.antiLarsen.maxCutDb, r.warnings, "antiLarsen");
    }
    if (auto it = j.find("recording"); it != j.end() && it->is_object()) {
        std::string fmt = sampleFormatName(cfg.recording.format);
        readField(*it, "format", fmt, r.warnings, "recording");
        if (!sampleFormatFromName(fmt, cfg.recording.format))
            r.warnings.push_back("recording.format '" + fmt + "' non valido, uso pcm24");
        readField(*it, "inputs", cfg.recording.inputs, r.warnings, "recording");
        readField(*it, "master", cfg.recording.master, r.warnings, "recording");
        readField(*it, "monitors", cfg.recording.monitors, r.warnings, "recording");
        readField(*it, "backing", cfg.recording.backing, r.warnings, "recording");
        readField(*it, "click", cfg.recording.click, r.warnings, "recording");
    }
    if (auto it = j.find("click"); it != j.end() && it->is_object()) {
        readField(*it, "enabled", cfg.click.enabled, r.warnings, "click");
        readField(*it, "bpm", cfg.click.bpm, r.warnings, "click");
        readField(*it, "beatsPerBar", cfg.click.beatsPerBar, r.warnings, "click");
        readField(*it, "accent", cfg.click.accent, r.warnings, "click");
        readField(*it, "levelDb", cfg.click.levelDb, r.warnings, "click");
        readField(*it, "followPlayer", cfg.click.followPlayer, r.warnings, "click");
        readField(*it, "offsetSec", cfg.click.offsetSec, r.warnings, "click");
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
        {"analyzer",
         {{"fftSize", cfg.analyzer.fftSize},
          {"averagingMs", cfg.analyzer.averagingMs},
          {"peakHoldSec", cfg.analyzer.peakHoldSec}}},
        {"antiLarsen",
         {{"mode", antiLarsenModeName(cfg.antiLarsen.mode)},
          {"sensitivity", cfg.antiLarsen.sensitivity},
          {"maxAutoFilters", cfg.antiLarsen.maxAutoFilters},
          {"maxCutDb", cfg.antiLarsen.maxCutDb}}},
        {"recording",
         {{"format", sampleFormatName(cfg.recording.format)},
          {"inputs", cfg.recording.inputs},
          {"master", cfg.recording.master},
          {"monitors", cfg.recording.monitors},
          {"backing", cfg.recording.backing},
          {"click", cfg.recording.click}}},
        {"click",
         {{"enabled", cfg.click.enabled},
          {"bpm", cfg.click.bpm},
          {"beatsPerBar", cfg.click.beatsPerBar},
          {"accent", cfg.click.accent},
          {"levelDb", cfg.click.levelDb},
          {"followPlayer", cfg.click.followPlayer},
          {"offsetSec", cfg.click.offsetSec}}},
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
    // std::filesystem::rename sostituisce il file esistente sia su Windows sia
    // su Linux. Se fallisce, il file precedente resta intatto.
    fs::rename(tmp, file, ec);
    if (ec && fs::exists(file)) {
        // File system che non sostituiscono con rename: si rimuove e si riprova
        // (non atomico, ma il nuovo contenuto è già completo nel temporaneo).
        std::error_code rmEc;
        if (fs::remove(file, rmEc)) fs::rename(tmp, file, ec);
    }
    if (ec) {
        error = "impossibile sostituire " + file.string() + ": " + ec.message();
        fs::remove(tmp, ec);
        return false;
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

// ===========================================================================
// FASE 3 - Mixer
// ===========================================================================

float dbToGain(float db) {
    if (db <= kFaderMinDb) return 0.0f;
    return std::pow(10.0f, db / 20.0f);
}

float gainToDb(float gain) {
    if (gain <= 0.0f) return kFaderMinDb;
    return std::max(kFaderMinDb, 20.0f * std::log10(gain));
}

void panGains(float pan, float& left, float& right) {
    const float p = std::clamp(pan, -1.0f, 1.0f);
    const float angle = (p + 1.0f) * 0.25f * 3.14159265358979f; // 0 .. pi/2
    left = std::cos(angle);
    right = std::sin(angle);
}

namespace {
// Punti della scala del fader: corsa (0..1) -> dB. Tra due punti si interpola
// linearmente in dB. 0 dB a circa 3/4 della corsa, come sui mixer reali.
struct FaderPoint {
    float pos, db;
};
constexpr FaderPoint kFaderScale[] = {
    {0.00f, kFaderMinDb}, {0.04f, -60.0f}, {0.10f, -50.0f}, {0.18f, -40.0f}, {0.28f, -30.0f},
    {0.40f, -20.0f},      {0.53f, -10.0f}, {0.64f, -5.0f},  {0.76f, 0.0f},   {0.88f, 5.0f},
    {1.00f, kFaderMaxDb},
};
} // namespace

float faderPosToDb(float pos) {
    pos = std::clamp(pos, 0.0f, 1.0f);
    for (size_t i = 1; i < std::size(kFaderScale); ++i) {
        const auto& a = kFaderScale[i - 1];
        const auto& b = kFaderScale[i];
        if (pos <= b.pos) {
            return a.db + (b.db - a.db) * (pos - a.pos) / (b.pos - a.pos);
        }
    }
    return kFaderMaxDb;
}

float faderDbToPos(float db) {
    if (db <= kFaderMinDb) return 0.0f;
    db = std::min(db, kFaderMaxDb);
    for (size_t i = 1; i < std::size(kFaderScale); ++i) {
        const auto& a = kFaderScale[i - 1];
        const auto& b = kFaderScale[i];
        if (db <= b.db) {
            return a.pos + (b.pos - a.pos) * (db - a.db) / (b.db - a.db);
        }
    }
    return 1.0f;
}

std::string virtualChannelDefaultName(unsigned v) {
    if (v == kVirtBackingL) return "BASE L";
    if (v == kVirtBackingR) return "BASE R";
    if (v == kVirtClick) return "CLICK";
    return "TRACCIA " + std::to_string(v - kVirtMultiFirst + 1);
}

std::array<ChannelStrip, kVirtualChannels> MixerModel::defaultVirtual() {
    static_assert(kVirtClick + 1 == kVirtualChannels);
    std::array<ChannelStrip, kVirtualChannels> a;
    for (unsigned v = 0; v < kVirtualChannels; ++v) a[v].name = virtualChannelDefaultName(v);
    a[kVirtBackingL].pan = -1.0f;
    a[kVirtBackingR].pan = 1.0f;
    // Il click di norma va solo in cuffia: nel Master parte in MUTE.
    a[kVirtClick].mute = true;
    return a;
}

void MixerModel::setChannels(const std::vector<std::string>& names, bool zoomL8) {
    // Gli indici dal kPhysicalMaxChannels in su sono dei canali virtuali (Fase 8).
    const size_t n = std::min<size_t>(names.size(), kPhysicalMaxChannels);
    zoomL8_ = zoomL8;
    for (auto& m : monitors_) {
        // Come per i canali: le mandate in più restano da parte, quelle nuove
        // riprendono i valori conservati oppure partono spente (-inf).
        if (n < m.sends.size()) {
            m.hiddenSends.insert(m.hiddenSends.begin(), m.sends.begin() + static_cast<std::ptrdiff_t>(n), m.sends.end());
            m.sends.resize(n);
        } else {
            const size_t take = std::min(n - m.sends.size(), m.hiddenSends.size());
            m.sends.insert(m.sends.end(), m.hiddenSends.begin(), m.hiddenSends.begin() + static_cast<std::ptrdiff_t>(take));
            m.hiddenSends.erase(m.hiddenSends.begin(), m.hiddenSends.begin() + static_cast<std::ptrdiff_t>(take));
            m.sends.resize(n);
        }
    }
    const size_t old = channels_.size();
    if (n < old) {
        // I canali che spariscono restano da parte (prima di quelli già nascosti).
        hidden_.insert(hidden_.begin(), channels_.begin() + static_cast<std::ptrdiff_t>(n), channels_.end());
        channels_.resize(n);
        return;
    }
    channels_.resize(n);
    size_t reused = 0;
    for (size_t i = old; i < n; ++i) {
        if (reused < hidden_.size()) { // impostazioni salvate per questo canale
            channels_[i] = hidden_[reused++];
            continue;
        }
        ChannelStrip c;
        c.name = names[i];
        if (zoomL8) {
            // MASTER L/R: rischio di anello, partono in MUTE e panoramicati.
            if (i == 0 || i == 1) c.mute = true;
            // Canali stereo 7 e 8: L a sinistra, R a destra.
            if (i == 0 || i == 8 || i == 10) c.pan = -1.0f;
            if (i == 1 || i == 9 || i == 11) c.pan = 1.0f;
        }
        channels_[i] = c;
    }
    hidden_.erase(hidden_.begin(), hidden_.begin() + static_cast<std::ptrdiff_t>(reused));
}

bool MixerModel::anySolo() const {
    auto solo = [](const ChannelStrip& c) { return c.solo; };
    return std::any_of(channels_.begin(), channels_.end(), solo) || std::any_of(virtual_.begin(), virtual_.end(), solo);
}

bool MixerModel::audible(size_t i) const {
    const auto& c = strip(i);
    if (c.mute) return false;
    return !anySolo() || c.solo;
}

MixerSnapshot MixerModel::snapshot() const {
    MixerSnapshot s;
    s.channels = static_cast<unsigned>(channels_.size());
    const bool solo = anySolo();
    for (size_t i = 0; i < channels_.size(); ++i) {
        const auto& c = channels_[i];
        const bool on = !c.mute && (!solo || c.solo);
        float l = 0, r = 0;
        panGains(c.pan, l, r);
        const float g = on ? dbToGain(c.faderDb) : 0.0f;
        s.gainL[i] = g * l;
        s.gainR[i] = g * r;
    }
    for (unsigned v = 0; v < kVirtualChannels; ++v) {
        const auto& c = virtual_[v];
        const bool on = !c.mute && (!solo || c.solo);
        float l = 0, r = 0;
        panGains(c.pan, l, r);
        const float g = on ? dbToGain(c.faderDb) : 0.0f;
        s.gainL[kVirtualBase + v] = g * l;
        s.gainR[kVirtualBase + v] = g * r;
    }
    s.masterGain = master_.mute ? 0.0f : dbToGain(master_.faderDb);
    s.outLeft = master_.outLeft;
    s.outRight = master_.outRight;
    return s;
}

// ---------------------------------------------------------------------------
// Fase 5 - Bus monitor
// ---------------------------------------------------------------------------
namespace {
json eqToJson(const EqSettings& eq) {
    json bands = json::array();
    for (const auto& b : eq.bands)
        bands.push_back({{"type", eqTypeName(b.type)}, {"enabled", b.enabled}, {"freq", b.freq},
                         {"gainDb", b.gainDb}, {"q", b.q}});
    return {{"bypass", eq.bypass}, {"bands", bands}};
}

// Il tipo di ogni banda dipende dalla posizione: il campo "type" è solo descrittivo.
void eqFromJson(const json& j, EqSettings& eq) {
    eq.bypass = j.value("bypass", eq.bypass);
    if (auto it = j.find("bands"); it != j.end() && it->is_array()) {
        for (size_t i = 0; i < std::min<size_t>(it->size(), kEqBands); ++i) {
            const auto& b = (*it)[i];
            if (!b.is_object()) continue;
            auto& d = eq.bands[i];
            d.enabled = b.value("enabled", d.enabled);
            d.freq = b.value("freq", d.freq);
            d.gainDb = b.value("gainDb", d.gainDb);
            d.q = b.value("q", d.q);
        }
    }
    sanitizeEq(eq);
}

int clampOut(int o) { return std::clamp(o, -1, static_cast<int>(kMixerMaxChannels) - 1); }
} // namespace

json MixerModel::busToJson(const MonitorBus& m) {
    json sends = json::array();
    for (const auto* list : {&m.sends, &m.hiddenSends})
        for (const auto& x : *list)
            sends.push_back({{"levelDb", x.levelDb}, {"pan", x.pan}, {"mute", x.mute}, {"solo", x.solo}});
    json vsends = json::array();
    for (const auto& x : m.virtualSends)
        vsends.push_back({{"levelDb", x.levelDb}, {"pan", x.pan}, {"mute", x.mute}, {"solo", x.solo}});
    return {{"name", m.name},     {"faderDb", m.faderDb},   {"mute", m.mute},   {"mono", m.mono},
            {"outLeft", m.outLeft}, {"outRight", m.outRight}, {"sends", sends}, {"virtualSends", vsends},
            {"eq", eqToJson(m.eq)}};
}

void MixerModel::busFromJson(const json& j, MonitorBus& m) {
    m.name = j.value("name", m.name);
    m.faderDb = std::clamp(j.value("faderDb", m.faderDb), kFaderMinDb, kFaderMaxDb);
    m.mute = j.value("mute", m.mute);
    m.mono = j.value("mono", m.mono);
    m.outLeft = clampOut(j.value("outLeft", m.outLeft));
    m.outRight = clampOut(j.value("outRight", m.outRight));
    if (auto it = j.find("sends"); it != j.end() && it->is_array()) {
        // Abbinate per posizione ai canali esistenti; quelle in più conservate.
        const size_t total = std::min<size_t>(it->size(), kPhysicalMaxChannels);
        if (total > m.sends.size() && total - m.sends.size() > m.hiddenSends.size())
            m.hiddenSends.resize(total - m.sends.size()); // conserva le mandate nascoste oltre il file
        for (size_t i = 0; i < total; ++i) {
            const auto& x = (*it)[i];
            if (!x.is_object()) continue;
            auto& d = i < m.sends.size() ? m.sends[i] : m.hiddenSends[i - m.sends.size()];
            d.levelDb = std::clamp(x.value("levelDb", d.levelDb), kFaderMinDb, kFaderMaxDb);
            d.pan = std::clamp(x.value("pan", d.pan), -1.0f, 1.0f);
            d.mute = x.value("mute", d.mute);
            d.solo = x.value("solo", d.solo);
        }
    }
    if (auto it = j.find("virtualSends"); it != j.end() && it->is_array()) {
        for (size_t i = 0; i < std::min<size_t>(it->size(), kVirtualChannels); ++i) {
            const auto& x = (*it)[i];
            if (!x.is_object()) continue;
            auto& d = m.virtualSends[i];
            d.levelDb = std::clamp(x.value("levelDb", d.levelDb), kFaderMinDb, kFaderMaxDb);
            d.pan = std::clamp(x.value("pan", d.pan), -1.0f, 1.0f);
            d.mute = x.value("mute", d.mute);
            d.solo = x.value("solo", d.solo);
        }
    }
    if (auto it = j.find("eq"); it != j.end() && it->is_object()) eqFromJson(*it, m.eq);
}

std::array<MonitorBus, kMonitorBuses> MixerModel::defaultMonitors() {
    std::array<MonitorBus, kMonitorBuses> a;
    for (unsigned b = 0; b < kMonitorBuses; ++b) a[b].name = "MONITOR " + std::to_string(b + 1);
    return a;
}

bool MixerModel::monitorAnySolo(size_t b) const {
    const auto& m = monitors_.at(b);
    auto solo = [](const MonitorSend& x) { return x.solo; };
    return std::any_of(m.sends.begin(), m.sends.end(), solo) ||
           std::any_of(m.virtualSends.begin(), m.virtualSends.end(), solo);
}

MonitorSnapshot MixerModel::monitorSnapshot() const {
    MonitorSnapshot snap;
    snap.channels = static_cast<unsigned>(channels_.size());
    for (size_t b = 0; b < kMonitorBuses; ++b) {
        const auto& m = monitors_[b];
        auto& o = snap.bus[b];
        const bool solo = monitorAnySolo(b);
        const float busGain = m.mute ? 0.0f : dbToGain(m.faderDb);
        auto put = [&](size_t i, const MonitorSend& x) {
            const bool on = !x.mute && (!solo || x.solo);
            const float g = on ? dbToGain(x.levelDb) * busGain : 0.0f;
            if (m.mono) {
                o.gainL[i] = g;
                o.gainR[i] = 0.0f;
            } else {
                float l = 0, r = 0;
                panGains(x.pan, l, r);
                o.gainL[i] = g * l;
                o.gainR[i] = g * r;
            }
        };
        for (size_t i = 0; i < m.sends.size() && i < kPhysicalMaxChannels; ++i) put(i, m.sends[i]);
        for (unsigned v = 0; v < kVirtualChannels; ++v) put(kVirtualBase + v, m.virtualSends[v]);
        o.outLeft = m.outLeft;
        o.outRight = m.outRight;
        o.mono = m.mono;
        o.eq = m.eq;
    }
    return snap;
}

std::string MixerModel::monitorLoopWarning(size_t b) const {
    if (!zoomL8_) return {};
    const auto& m = monitors_.at(b);
    const bool solo = monitorAnySolo(b);
    auto audible = [&](size_t i) {
        if (i >= m.sends.size()) return false;
        const auto& x = m.sends[i];
        return x.levelDb > kFaderMinDb && !x.mute && (!solo || x.solo);
    };
    // Uscite USB 1-2 -> CH7 (ingressi 8, 9); USB 3-4 -> CH8 (10, 11).
    // Il MASTER (0, 1) contiene entrambi i canali.
    for (int out : {m.outLeft, m.outRight}) {
        if (out < 0 || out > 3) continue;
        const size_t a = out < 2 ? 8 : 10;
        for (size_t i : {size_t{0}, size_t{1}, a, a + 1}) {
            if (!audible(i)) continue;
            const std::string name = i < channels_.size() ? channels_[i].name : std::to_string(i + 1);
            return "Possibile anello audio: " + name + " contiene già l'uscita USB " + std::to_string(out + 1) +
                   " di questo monitor";
        }
    }
    return {};
}

std::string MixerModel::monitorToJson(size_t b) const {
    json j = {{"format", "ZoomL8Advanced.MonitorPreset"}, {"version", 1}, {"bus", busToJson(monitors_.at(b))}};
    return j.dump(2) + "\n";
}

bool MixerModel::monitorFromJson(size_t b, std::string_view text, std::string& error) {
    json j;
    try {
        j = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& e) {
        error = std::string("JSON non valido: ") + e.what();
        return false;
    }
    const auto fmt = j.is_object() ? j.find("format") : j.end();
    if (!j.is_object() || fmt == j.end() || !fmt->is_string() ||
        fmt->get<std::string>() != "ZoomL8Advanced.MonitorPreset") {
        error = "non è un preset monitor";
        return false;
    }
    const auto ver = j.find("version");
    if (ver == j.end() || !ver->is_number_integer() || ver->get<int>() != 1) {
        error = "versione del preset non supportata";
        return false;
    }
    const auto bus = j.find("bus");
    if (bus == j.end() || !bus->is_object()) {
        error = "preset senza dati del monitor";
        return false;
    }
    MonitorBus copy = monitors_.at(b);
    try {
        busFromJson(*bus, copy);
    } catch (const json::exception& e) {
        error = std::string("valore non valido: ") + e.what();
        return false;
    }
    monitors_[b] = std::move(copy);
    return true;
}

std::string MixerModel::toJson() const {
    json chans = json::array();
    for (const auto* list : {&channels_, &hidden_})
        for (const auto& c : *list)
            chans.push_back({{"name", c.name}, {"faderDb", c.faderDb}, {"pan", c.pan}, {"mute", c.mute}, {"solo", c.solo}});
    json virt = json::array();
    for (const auto& c : virtual_)
        virt.push_back({{"name", c.name}, {"faderDb", c.faderDb}, {"pan", c.pan}, {"mute", c.mute}, {"solo", c.solo}});
    json mons = json::array();
    for (const auto& m : monitors_) mons.push_back(busToJson(m));
    json j = {{"format", "ZoomL8Advanced.Mixer"},
              {"version", kFormatVersion},
              {"channels", chans},
              {"virtual", virt},
              {"monitors", mons},
              {"master",
               {{"faderDb", master_.faderDb},
                {"mute", master_.mute},
                {"outLeft", master_.outLeft},
                {"outRight", master_.outRight}}}};
    return j.dump(2) + "\n";
}

bool MixerModel::fromJson(std::string_view text, std::string& error) {
    json j;
    try {
        j = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& e) {
        error = std::string("JSON non valido: ") + e.what();
        return false;
    }
    const auto fmt = j.is_object() ? j.find("format") : j.end();
    if (!j.is_object() || fmt == j.end() || !fmt->is_string() || fmt->get<std::string>() != "ZoomL8Advanced.Mixer") {
        error = "formato del mixer non riconosciuto";
        return false;
    }
    const auto ver = j.find("version");
    const int v = (ver != j.end() && ver->is_number_integer()) ? ver->get<int>() : 0;
    if (v < 1 || v > kFormatVersion) {
        error = "versione del mixer non supportata: " + std::to_string(v);
        return false;
    }
    // Si lavora su una copia: in caso di errore il mixer resta com'era.
    std::vector<ChannelStrip> chans = channels_;
    std::vector<ChannelStrip> hidden = hidden_;
    auto virt = virtual_;
    MasterStrip master = master_;
    auto monitors = monitors_;
    try {
        if (auto it = j.find("monitors"); it != j.end() && it->is_array()) {
            for (size_t b = 0; b < std::min<size_t>(it->size(), kMonitorBuses); ++b)
                if ((*it)[b].is_object()) busFromJson((*it)[b], monitors[b]);
        }
        if (auto it = j.find("channels"); it != j.end() && it->is_array()) {
            // I canali oltre quelli del dispositivo attuale vengono conservati a parte.
            const size_t total = std::min<size_t>(it->size(), kPhysicalMaxChannels);
            if (total > chans.size() && total - chans.size() > hidden.size())
                hidden.resize(total - chans.size()); // conserva i nascosti oltre il file
            for (size_t i = 0; i < total; ++i) {
                const auto& c = (*it)[i];
                if (!c.is_object()) continue;
                auto& d = i < chans.size() ? chans[i] : hidden[i - chans.size()];
                d.name = c.value("name", d.name);
                d.faderDb = std::clamp(c.value("faderDb", d.faderDb), kFaderMinDb, kFaderMaxDb);
                d.pan = std::clamp(c.value("pan", d.pan), -1.0f, 1.0f);
                d.mute = c.value("mute", d.mute);
                d.solo = c.value("solo", d.solo);
            }
        }
        if (auto it = j.find("virtual"); it != j.end() && it->is_array()) {
            for (size_t i = 0; i < std::min<size_t>(it->size(), kVirtualChannels); ++i) {
                const auto& c = (*it)[i];
                if (!c.is_object()) continue;
                auto& d = virt[i];
                d.name = c.value("name", d.name);
                d.faderDb = std::clamp(c.value("faderDb", d.faderDb), kFaderMinDb, kFaderMaxDb);
                d.pan = std::clamp(c.value("pan", d.pan), -1.0f, 1.0f);
                d.mute = c.value("mute", d.mute);
                d.solo = c.value("solo", d.solo);
            }
        }
        if (auto it = j.find("master"); it != j.end() && it->is_object()) {
            master.faderDb = std::clamp(it->value("faderDb", master.faderDb), kFaderMinDb, kFaderMaxDb);
            master.mute = it->value("mute", master.mute);
            master.outLeft = std::clamp(it->value("outLeft", master.outLeft), -1, static_cast<int>(kMixerMaxChannels) - 1);
            master.outRight = std::clamp(it->value("outRight", master.outRight), -1, static_cast<int>(kMixerMaxChannels) - 1);
        }
    } catch (const json::exception& e) {
        error = std::string("valore non valido: ") + e.what();
        return false;
    }
    channels_ = std::move(chans);
    hidden_ = std::move(hidden);
    virtual_ = std::move(virt);
    master_ = master;
    monitors_ = std::move(monitors);
    return true;
}

void MixerModel::fitOutputs(unsigned outputs) {
    // Uscite salvate per un altro dispositivo: si torna alle prime due.
    const int n = static_cast<int>(outputs);
    auto fit = [n](int& o, int def, OutFit& st) {
        if (st.parked != -2 && o != st.applied) st.parked = -2; // cambiata a mano: si dimentica
        if (st.parked != -2 && st.parked < n) {
            o = st.parked; // l'uscita voluta è di nuovo disponibile
            st.parked = -2;
        } else if (o >= n) {
            if (st.parked == -2) st.parked = o;
            o = def < n ? def : -1;
        }
        st.applied = o;
    };
    // Monitor: senza ripiego (un monitor non deve finire sulle uscite del Master),
    // ma l'uscita scelta torna quando il dispositivo la offre di nuovo.
    for (size_t b = 0; b < kMonitorBuses; ++b) {
        fit(monitors_[b].outLeft, -1, fitMon_[b * 2]);
        fit(monitors_[b].outRight, -1, fitMon_[b * 2 + 1]);
    }
    fit(master_.outLeft, 0, fitL_);
    fit(master_.outRight, outputs > 1 ? 1 : 0, fitR_);
}

} // namespace zl8
