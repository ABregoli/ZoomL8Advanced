// ZOOM L-8 ADVANCED - modello dati e persistenza JSON.
// Fase 1: configurazione generale e cartelle dati.
// Fase 3: modello del mixer (canali, Master, uscite), legge di pan, scala del
//         fader, snapshot per il motore audio, salvataggio JSON.
// Fase 9: profili, scene e scalette.
#include "AudioApp.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

namespace zl8 {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

/**
 * @brief Indica se il valore è una potenza di due.
 * @param v Valore da elaborare.
 * @return true se il valore è una potenza di due, altrimenti false.
 */
bool isPowerOfTwo(unsigned v)
{
    return v != 0 && (v & (v - 1)) == 0;
}

/**
 * @brief Legge un campo di configurazione e segnala i tipi errati.
 * @param obj Oggetto JSON della sezione.
 * @param key Nome del campo.
 * @param target Variabile da aggiornare.
 * @param warnings Avvisi raccolti.
 * @param section Nome della sezione per gli avvisi.
 */
template <typename T>
void readField(const json& obj, const char* key, T& target, std::vector<std::string>& warnings,
               const std::string& section)
{
    auto it = obj.find(key);
    if(it == obj.end()){
        return;  // campo mancante: resta il predefinito
    }
    try{
        target = it->get<T>();
    }
    catch(const json::exception&){
        warnings.push_back(section + "." + key + ": tipo non valido, uso il valore predefinito");
    }
}

}  // namespace

std::vector<std::string> sanitizeConfig(AppConfig& cfg)
{
    std::vector<std::string> fixes;
    auto& a = cfg.audio;

    static const char* apis[] = {"auto", "wasapi", "asio", "alsa", "pulse", "jack", "demo"};
    if(std::find(std::begin(apis), std::end(apis), a.api) == std::end(apis)){
        fixes.push_back("audio.api '" + a.api + "' sconosciuta, uso 'auto'");
        a.api = "auto";
    }
    if(a.mixerModel != "auto" && a.mixerModel != kGenericMixerId && !findMixerProfile(a.mixerModel)){
        fixes.push_back("audio.mixerModel '" + a.mixerModel + "' sconosciuto, uso 'auto'");
        a.mixerModel = "auto";
    }
    if(std::find(std::begin(kSupportedSampleRates), std::end(kSupportedSampleRates), a.sampleRate) ==
       std::end(kSupportedSampleRates)){
        fixes.push_back("audio.sampleRate " + std::to_string(a.sampleRate) + " non supportata, uso 48000");
        a.sampleRate = 48000;
    }
    if(!isPowerOfTwo(a.bufferFrames) || a.bufferFrames < kMinBufferFrames ||
       a.bufferFrames > kMaxBufferFrames){
        unsigned fixed = kMinBufferFrames;
        while(fixed < a.bufferFrames && fixed < kMaxBufferFrames){
            fixed <<= 1;
        }
        fixes.push_back("audio.bufferFrames " + std::to_string(a.bufferFrames) + " non valido, uso " +
                        std::to_string(fixed));
        a.bufferFrames = fixed;
    }
    if(cfg.ui.width < 800 || cfg.ui.height < 600){
        fixes.push_back("ui: dimensioni troppo piccole, uso 1920x1080");
        cfg.ui.width = 1920;
        cfg.ui.height = 1080;
    }
    for(auto* p : {&cfg.paths.profiles, &cfg.paths.setlists, &cfg.paths.recordings}){
        if(p->empty()){
            fixes.push_back("paths: cartella vuota sostituita con il valore predefinito");
        }
    }
    auto& an = cfg.analyzer;
    if(std::find(std::begin(kFftSizes), std::end(kFftSizes), an.fftSize) == std::end(kFftSizes)){
        fixes.push_back("analyzer.fftSize " + std::to_string(an.fftSize) + " non valido, uso 4096");
        an.fftSize = 4096;
    }
    if(!(an.averagingMs >= 0.0f && an.averagingMs <= 5000.0f)){
        fixes.push_back("analyzer.averagingMs fuori range (0..5000), uso 300");
        an.averagingMs = 300.0f;
    }
    if(!(an.peakHoldSec >= 0.0f && an.peakHoldSec <= 60.0f)){
        fixes.push_back("analyzer.peakHoldSec fuori range (0..60), uso 2");
        an.peakHoldSec = 2.0f;
    }
    auto& al = cfg.antiLarsen;
    if(!(al.sensitivity >= 0.0f && al.sensitivity <= 1.0f)){
        fixes.push_back("antiLarsen.sensitivity fuori range (0..1), uso 0.5");
        al.sensitivity = 0.5f;
    }
    if(al.maxAutoFilters < 1 || al.maxAutoFilters > kEqNotches){
        fixes.push_back("antiLarsen.maxAutoFilters fuori range (1..8), uso 4");
        al.maxAutoFilters = 4;
    }
    if(!(al.maxCutDb >= -30.0f && al.maxCutDb <= -3.0f)){
        fixes.push_back("antiLarsen.maxCutDb fuori range (-30..-3), uso -12");
        al.maxCutDb = -12.0f;
    }
    auto& rv = cfg.review;
    if(rv.outputPair >= kMaxOutputPairs){
        fixes.push_back("review.outputPair fuori range (0..23), uso 0");
        rv.outputPair = 0;
    }
    if(!(rv.levelDb >= -40.0f && rv.levelDb <= 6.0f)){
        fixes.push_back("review.levelDb fuori range (-40..6), uso 0");
        rv.levelDb = 0.0f;
    }
    if(rv.latencyMs != -1.0f && !(rv.latencyMs >= 0.0f && rv.latencyMs <= 1000.0f)){
        fixes.push_back("review.latencyMs fuori range (-1, 0..1000), uso -1 (automatico)");
        rv.latencyMs = -1.0f;
    }
    auto& mt = rv.metronome;
    if(!(mt.bpm >= 30.0f && mt.bpm <= 300.0f)){
        fixes.push_back("review.metronome.bpm fuori range (30..300), uso 120");
        mt.bpm = 120.0f;
    }
    if(mt.beatsPerBar < 1 || mt.beatsPerBar > 12){
        fixes.push_back("review.metronome.beatsPerBar fuori range (1..12), uso 4");
        mt.beatsPerBar = 4;
    }
    if(!(mt.levelDb >= -40.0f && mt.levelDb <= 0.0f)){
        fixes.push_back("review.metronome.levelDb fuori range (-40..0), uso -6");
        mt.levelDb = -6.0f;
    }
    if(mt.countInBars > 2){
        fixes.push_back("review.metronome.countInBars fuori range (0..2), uso 1");
        mt.countInBars = 1;
    }
    auto& ck = cfg.click;
    if(!(ck.bpm >= 30.0f && ck.bpm <= 300.0f)){
        fixes.push_back("click.bpm fuori range (30..300), uso 120");
        ck.bpm = 120.0f;
    }
    if(ck.beatsPerBar < 1 || ck.beatsPerBar > 12){
        fixes.push_back("click.beatsPerBar fuori range (1..12), uso 4");
        ck.beatsPerBar = 4;
    }
    if(!(ck.levelDb >= -40.0f && ck.levelDb <= 0.0f)){
        fixes.push_back("click.levelDb fuori range (-40..0), uso -6");
        ck.levelDb = -6.0f;
    }
    if(!(ck.offsetSec >= 0.0f && ck.offsetSec <= 10.0f)){
        fixes.push_back("click.offsetSec fuori range (0..10), uso 0");
        ck.offsetSec = 0.0f;
    }
    {
        // "proprietario/nome": lettere, cifre, '-', '_', '.' e una sola '/'.
        // Vuoto = automatico (repository da cui è stato compilato).
        const auto& r = cfg.updates.repository;
        const auto slash = r.find('/');
        bool ok = slash != std::string::npos && slash > 0 && slash + 1 < r.size() && r.find('/', slash + 1) == std::string::npos;
        for(char c : r){
            ok = ok && (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' || c == '.' || c == '/');
        }
        if(!r.empty() && !ok){
            fixes.push_back("updates.repository non valido, uso quello da cui è stato compilato");
            cfg.updates.repository.clear();
        }
    }
    {
        auto& rm = cfg.remote;
        if(rm.port < 1024 || rm.port > 65535){
            fixes.push_back("remote.port fuori range (1024..65535), uso 8080");
            rm.port = 8080;
        }
        const bool digits = std::all_of(rm.pin.begin(), rm.pin.end(), [](char c) { return c >= '0' && c <= '9'; });
        if(!rm.pin.empty() && (!digits || rm.pin.size() < 4 || rm.pin.size() > 8)){
            fixes.push_back("remote.pin deve avere da 4 a 8 cifre: codice tolto, server non avviato");
            rm.pin.clear();
            rm.enabled = false;  // mai un server aperto a tutti per un PIN scritto male
        }
    }
    if(cfg.secondScreen.screen < -1 || cfg.secondScreen.screen >= kMaxScreens){
        fixes.push_back("secondScreen.screen fuori range (-1..15), uso -1 (automatico)");
        cfg.secondScreen.screen = -1;
    }
    auto& lv = cfg.live;
    if(lv.transitionMs != 50 && lv.transitionMs != 100 && lv.transitionMs != 250 && lv.transitionMs != 500){
        fixes.push_back("live.transitionMs deve essere 50, 100, 250 o 500: uso 100");
        lv.transitionMs = 100;
    }
    if(lv.autosaveSec < 15 || lv.autosaveSec > 600){
        fixes.push_back("live.autosaveSec fuori range (15..600), uso 60");
        lv.autosaveSec = 60;
    }
    PathSettings def;
    if(cfg.paths.profiles.empty()){
        cfg.paths.profiles = def.profiles;
    }
    if(cfg.paths.setlists.empty()){
        cfg.paths.setlists = def.setlists;
    }
    if(cfg.paths.recordings.empty()){
        cfg.paths.recordings = def.recordings;
    }
    return fixes;
}

ConfigResult parseConfig(std::string_view jsonText, AppConfig& out)
{
    ConfigResult r;
    json j;
    try{
        j = json::parse(jsonText.begin(), jsonText.end());
    }
    catch(const json::exception& e){
        r.error = std::string("JSON non valido: ") + e.what();
        return r;
    }
    if(!j.is_object()){
        r.error = "la radice del file non è un oggetto JSON";
        return r;
    }
    // Campi di intestazione letti senza eccezioni anche se hanno il tipo sbagliato.
    const auto fmt = j.find("format");
    if(fmt == j.end() || !fmt->is_string() || fmt->get<std::string>() != kConfigFormat){
        r.error = "formato non riconosciuto (atteso \"" + std::string(kConfigFormat) + "\")";
        return r;
    }
    const auto ver = j.find("version");
    const int version = (ver != j.end() && ver->is_number_integer()) ? ver->get<int>() : 0;
    if(version < 1){
        r.error = "numero di versione mancante o non valido";
        return r;
    }
    if(version > kConfigVersion){
        r.error = "configurazione creata da una versione più recente (v" + std::to_string(version) +
                  "), questa build supporta fino alla v" + std::to_string(kConfigVersion);
        return r;
    }
    // Qui verranno aggiunte le migrazioni v1 -> v2 -> ... quando servono.

    AppConfig cfg;
    if(auto it = j.find("audio"); it != j.end() && it->is_object()){
        const auto& a = *it;
        readField(a, "api", cfg.audio.api, r.warnings, "audio");
        readField(a, "inputDevice", cfg.audio.inputDevice, r.warnings, "audio");
        readField(a, "mixerModel", cfg.audio.mixerModel, r.warnings, "audio");
        readField(a, "outputDevice", cfg.audio.outputDevice, r.warnings, "audio");
        readField(a, "sampleRate", cfg.audio.sampleRate, r.warnings, "audio");
        readField(a, "bufferFrames", cfg.audio.bufferFrames, r.warnings, "audio");
        readField(a, "demoMode", cfg.audio.demoMode, r.warnings, "audio");
    }
    if(auto it = j.find("paths"); it != j.end() && it->is_object()){
        readField(*it, "profiles", cfg.paths.profiles, r.warnings, "paths");
        readField(*it, "setlists", cfg.paths.setlists, r.warnings, "paths");
        readField(*it, "recordings", cfg.paths.recordings, r.warnings, "paths");
    }
    if(auto it = j.find("ui"); it != j.end() && it->is_object()){
        readField(*it, "width", cfg.ui.width, r.warnings, "ui");
        readField(*it, "height", cfg.ui.height, r.warnings, "ui");
        readField(*it, "startScreen", cfg.ui.startScreen, r.warnings, "ui");
    }
    if(auto it = j.find("analyzer"); it != j.end() && it->is_object()){
        readField(*it, "fftSize", cfg.analyzer.fftSize, r.warnings, "analyzer");
        readField(*it, "averagingMs", cfg.analyzer.averagingMs, r.warnings, "analyzer");
        readField(*it, "peakHoldSec", cfg.analyzer.peakHoldSec, r.warnings, "analyzer");
    }
    if(auto it = j.find("antiLarsen"); it != j.end() && it->is_object()){
        std::string mode = antiLarsenModeName(cfg.antiLarsen.mode);
        readField(*it, "mode", mode, r.warnings, "antiLarsen");
        if(mode == "off"){
            cfg.antiLarsen.mode = AntiLarsenMode::Off;
        }
        else if(mode == "auto"){
            cfg.antiLarsen.mode = AntiLarsenMode::Auto;
        }
        else if(mode == "assist"){
            cfg.antiLarsen.mode = AntiLarsenMode::Assist;
        }
        else{
            r.warnings.push_back("antiLarsen.mode '" + mode + "' non valido, uso assist");
        }
        readField(*it, "sensitivity", cfg.antiLarsen.sensitivity, r.warnings, "antiLarsen");
        readField(*it, "maxAutoFilters", cfg.antiLarsen.maxAutoFilters, r.warnings, "antiLarsen");
        readField(*it, "maxCutDb", cfg.antiLarsen.maxCutDb, r.warnings, "antiLarsen");
    }
    if(auto it = j.find("recording"); it != j.end() && it->is_object()){
        std::string fmt = sampleFormatName(cfg.recording.format);
        readField(*it, "format", fmt, r.warnings, "recording");
        if(!sampleFormatFromName(fmt, cfg.recording.format)){
            r.warnings.push_back("recording.format '" + fmt + "' non valido, uso pcm24");
        }
        readField(*it, "inputs", cfg.recording.inputs, r.warnings, "recording");
        readField(*it, "master", cfg.recording.master, r.warnings, "recording");
        readField(*it, "monitors", cfg.recording.monitors, r.warnings, "recording");
        readField(*it, "backing", cfg.recording.backing, r.warnings, "recording");
        readField(*it, "click", cfg.recording.click, r.warnings, "recording");
    }
    if(auto it = j.find("review"); it != j.end() && it->is_object()){
        readField(*it, "outputPair", cfg.review.outputPair, r.warnings, "review");
        readField(*it, "levelDb", cfg.review.levelDb, r.warnings, "review");
        readField(*it, "latencyMs", cfg.review.latencyMs, r.warnings, "review");
        if(auto mt = it->find("metronome"); mt != it->end() && mt->is_object()){
            auto& m = cfg.review.metronome;
            readField(*mt, "bpm", m.bpm, r.warnings, "review.metronome");
            readField(*mt, "beatsPerBar", m.beatsPerBar, r.warnings, "review.metronome");
            readField(*mt, "accent", m.accent, r.warnings, "review.metronome");
            readField(*mt, "levelDb", m.levelDb, r.warnings, "review.metronome");
            readField(*mt, "countInBars", m.countInBars, r.warnings, "review.metronome");
        }
    }
    if(auto it = j.find("click"); it != j.end() && it->is_object()){
        readField(*it, "enabled", cfg.click.enabled, r.warnings, "click");
        readField(*it, "bpm", cfg.click.bpm, r.warnings, "click");
        readField(*it, "beatsPerBar", cfg.click.beatsPerBar, r.warnings, "click");
        readField(*it, "accent", cfg.click.accent, r.warnings, "click");
        readField(*it, "levelDb", cfg.click.levelDb, r.warnings, "click");
        readField(*it, "followPlayer", cfg.click.followPlayer, r.warnings, "click");
        readField(*it, "offsetSec", cfg.click.offsetSec, r.warnings, "click");
    }
    if(auto it = j.find("updates"); it != j.end() && it->is_object()){
        readField(*it, "checkAtStartup", cfg.updates.checkAtStartup, r.warnings, "updates");
        readField(*it, "autoInstall", cfg.updates.autoInstall, r.warnings, "updates");
        readField(*it, "repository", cfg.updates.repository, r.warnings, "updates");
    }
    if(auto it = j.find("remote"); it != j.end() && it->is_object()){
        readField(*it, "enabled", cfg.remote.enabled, r.warnings, "remote");
        readField(*it, "port", cfg.remote.port, r.warnings, "remote");
        readField(*it, "pin", cfg.remote.pin, r.warnings, "remote");
    }
    if(auto it = j.find("secondScreen"); it != j.end() && it->is_object()){
        auto& ss = cfg.secondScreen;
        readField(*it, "enabled", ss.enabled, r.warnings, "secondScreen");
        readField(*it, "screen", ss.screen, r.warnings, "secondScreen");
        readField(*it, "fullscreen", ss.fullscreen, r.warnings, "secondScreen");
        readField(*it, "status", ss.status, r.warnings, "secondScreen");
        readField(*it, "meters", ss.meters, r.warnings, "secondScreen");
        readField(*it, "spectrum", ss.spectrum, r.warnings, "secondScreen");
        readField(*it, "spectrogram", ss.spectrogram, r.warnings, "secondScreen");
        readField(*it, "gpu", ss.gpu, r.warnings, "secondScreen");
    }
    if(auto it = j.find("live"); it != j.end() && it->is_object()){
        readField(*it, "transitionMs", cfg.live.transitionMs, r.warnings, "live");
        readField(*it, "autosave", cfg.live.autosave, r.warnings, "live");
        readField(*it, "autosaveSec", cfg.live.autosaveSec, r.warnings, "live");
        readField(*it, "lastProfile", cfg.live.lastProfile, r.warnings, "live");
        readField(*it, "lastSetlist", cfg.live.lastSetlist, r.warnings, "live");
    }
    cfg.version = kConfigVersion;
    auto fixes = sanitizeConfig(cfg);
    r.warnings.insert(r.warnings.end(), fixes.begin(), fixes.end());
    out = std::move(cfg);
    r.ok = true;
    return r;
}

ConfigResult loadConfig(const fs::path& file, AppConfig& out)
{
    std::ifstream in(file, std::ios::binary);
    if(!in){
        ConfigResult r;
        r.error = "impossibile aprire " + file.string();
        return r;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return parseConfig(ss.str(), out);
}

std::string configToJson(const AppConfig& cfg)
{
    json j = {
        {"format", kConfigFormat},
        {"version", kConfigVersion},
        {"audio",
         {{"api", cfg.audio.api},
          {"inputDevice", cfg.audio.inputDevice},
          {"mixerModel", cfg.audio.mixerModel},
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
        {"review",
         {{"outputPair", cfg.review.outputPair},
          {"levelDb", cfg.review.levelDb},
          {"latencyMs", cfg.review.latencyMs},
          {"metronome",
           {{"bpm", cfg.review.metronome.bpm},
            {"beatsPerBar", cfg.review.metronome.beatsPerBar},
            {"accent", cfg.review.metronome.accent},
            {"levelDb", cfg.review.metronome.levelDb},
            {"countInBars", cfg.review.metronome.countInBars}}}}},
        {"click",
         {{"enabled", cfg.click.enabled},
          {"bpm", cfg.click.bpm},
          {"beatsPerBar", cfg.click.beatsPerBar},
          {"accent", cfg.click.accent},
          {"levelDb", cfg.click.levelDb},
          {"followPlayer", cfg.click.followPlayer},
          {"offsetSec", cfg.click.offsetSec}}},
        {"updates",
         {{"checkAtStartup", cfg.updates.checkAtStartup},
          {"autoInstall", cfg.updates.autoInstall},
          {"repository", cfg.updates.repository}}},
        {"remote", {{"enabled", cfg.remote.enabled}, {"port", cfg.remote.port}, {"pin", cfg.remote.pin}}},
        {"secondScreen",
         {{"enabled", cfg.secondScreen.enabled},
          {"screen", cfg.secondScreen.screen},
          {"fullscreen", cfg.secondScreen.fullscreen},
          {"status", cfg.secondScreen.status},
          {"meters", cfg.secondScreen.meters},
          {"spectrum", cfg.secondScreen.spectrum},
          {"spectrogram", cfg.secondScreen.spectrogram},
          {"gpu", cfg.secondScreen.gpu}}},
        {"live",
         {{"transitionMs", cfg.live.transitionMs},
          {"autosave", cfg.live.autosave},
          {"autosaveSec", cfg.live.autosaveSec},
          {"lastProfile", cfg.live.lastProfile},
          {"lastSetlist", cfg.live.lastSetlist}}},
    };
    return j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
}

namespace {
/**
 * @brief Riserva un file al solo proprietario.
 *
 * Le impostazioni contengono il PIN del telefono: su Linux le legge solo il proprietario (su
 * Windows %APPDATA% è già riservata all'utente).
 * @param file File da proteggere.
 */
void ownerOnly([[maybe_unused]] const fs::path& file)
{
#ifndef _WIN32
    std::error_code ec;
    fs::permissions(file, fs::perms::owner_read | fs::perms::owner_write, ec);
#endif
}
}  // namespace

bool saveConfig(const fs::path& file, const AppConfig& cfg, std::string& error)
{
    std::error_code ec;
    if(file.has_parent_path()){
        fs::create_directories(file.parent_path(), ec);
    }
    fs::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if(!out){
            error = "impossibile scrivere " + tmp.string();
            return false;
        }
        out << configToJson(cfg);
        if(!out.flush()){
            error = "errore di scrittura su " + tmp.string();
            return false;
        }
    }
    ownerOnly(tmp);
    // std::filesystem::rename sostituisce il file esistente sia su Windows sia
    // su Linux. Se fallisce, il file precedente resta intatto.
    fs::rename(tmp, file, ec);
    if(ec && fs::exists(file)){
        // File system che non sostituiscono con rename: si rimuove e si riprova
        // (non atomico, ma il nuovo contenuto è già completo nel temporaneo).
        std::error_code rmEc;
        if(fs::remove(file, rmEc)){
            fs::rename(tmp, file, ec);
        }
    }
    if(ec){
        error = "impossibile sostituire " + file.string() + ": " + ec.message();
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

namespace {
/**
 * @brief Cartella dei file del programma: quella che contiene config/default.json (modello in sola lettura).
 *
 * Vuota se non trovata.
 * @param exeDir Cartella dell'eseguibile.
 * @return Cartella del programma.
 */
fs::path findProgramRoot(const fs::path& exeDir)
{
    std::error_code ec;
    auto hasConfig = [&](const fs::path& c) { return !c.empty() && fs::exists(c / "config" / "default.json", ec); };
    if(hasConfig(exeDir)){
        return exeDir;
    }
    if(!exeDir.empty() && hasConfig(exeDir.parent_path())){
        return exeDir.parent_path();  // es. build/Release -> build
    }
    const fs::path cwd = fs::current_path(ec);
    if(hasConfig(cwd)){
        return cwd;
    }
    return {};
}

/**
 * @brief Copia ricorsiva che non sovrascrive i file già presenti nella destinazione.
 * @param from Percorso di origine.
 * @param to Percorso di destinazione.
 */
void copyMissing(const fs::path& from, const fs::path& to)
{
    std::error_code ec;
    if(!fs::is_directory(from, ec)){
        return;
    }
    fs::create_directories(to, ec);
    fs::copy(from, to, fs::copy_options::recursive | fs::copy_options::skip_existing, ec);
}

/**
 * @brief Indica se la cartella esiste e non è vuota.
 * @param d Cartella da esaminare.
 * @return true se la cartella esiste e non è vuota, altrimenti false.
 */
bool dirHasEntries(const fs::path& d)
{
    std::error_code ec;
    return fs::is_directory(d, ec) && fs::directory_iterator(d, ec) != fs::directory_iterator();
}
}  // namespace

fs::path globalDataDir()
{
    auto env = [](const char* name) -> fs::path {
#ifdef _WIN32
        // Variabili lette in UTF-16: i nomi utente con lettere accentate restano corretti.
        std::wstring w(name, name + std::strlen(name));
        if(const wchar_t* v = _wgetenv(w.c_str()); v && *v){
            return fs::path(v);
        }
#else
        if(const char* v = std::getenv(name); v && *v){
            return fs::path(v);
        }
#endif
        return {};
    };
    if(auto forced = env("ZL8_DATA_DIR"); !forced.empty()){
        return forced;
    }
#ifdef _WIN32
    if(auto a = env("APPDATA"); !a.empty()){
        return a / "ZoomL8Advanced";
    }
    if(auto h = env("USERPROFILE"); !h.empty()){
        return h / "AppData" / "Roaming" / "ZoomL8Advanced";
    }
#elif defined(__APPLE__)
    if(auto h = env("HOME"); !h.empty()){
        return h / "Library" / "Application Support" / "ZoomL8Advanced";
    }
#else
    if(auto x = env("XDG_DATA_HOME"); !x.empty()){
        return x / "ZoomL8Advanced";
    }
    if(auto h = env("HOME"); !h.empty()){
        return h / ".local" / "share" / "ZoomL8Advanced";
    }
#endif
    return {};
}

bool migrateUserData(const fs::path& from, const fs::path& to, std::vector<std::string>* log)
{
    std::error_code ec;
    if(from.empty() || to.empty()){
        return false;
    }
    if(fs::equivalent(from, to, ec)){
        return false;
    }
    if(fs::exists(to / "config" / "user.json", ec) || fs::exists(to / "config" / "mixer.json", ec)){
        return false;
    }
    bool any = false;
    fs::create_directories(to / "config", ec);
    // Impostazioni: tutti i .json di config/ tranne il modello default.json.
    if(fs::is_directory(from / "config", ec)){
        for(const auto& e : fs::directory_iterator(from / "config", ec)){
            const auto name = e.path().filename();
            if(!e.is_regular_file(ec) || e.path().extension() != ".json" || name == "default.json"){
                continue;
            }
            if(fs::copy_file(e.path(), to / "config" / name, fs::copy_options::skip_existing, ec)){
                any = true;
                if(log){
                    log->push_back("config/" + name.string());
                }
            }
        }
    }
    for(const char* d : {"Profiles", "Setlists"}){
        if(!dirHasEntries(from / d)){
            continue;
        }
        copyMissing(from / d, to / d);
        any = true;
        if(log){
            log->push_back(d);
        }
    }
    // Registrazioni: spostate (istantaneo sullo stesso disco), non copiate.
    if(dirHasEntries(from / "Recordings") && !dirHasEntries(to / "Recordings")){
        fs::remove(to / "Recordings", ec);  // eventuale cartella vuota
        fs::rename(from / "Recordings", to / "Recordings", ec);
        if(!ec){
            fs::create_directories(from / "Recordings", ec);
            std::ofstream note(from / "Recordings" / "LEGGIMI - registrazioni spostate.txt");
            note << "Le registrazioni sono state spostate in:\n"
                 << (to / "Recordings").string() << "\n";
            any = true;
            if(log){
                log->push_back("Recordings (spostate)");
            }
        }
        else if(log){
            log->push_back("Recordings non spostate (" + ec.message() + "): restano in " +
                           (from / "Recordings").string());
        }
    }
    return any;
}

fs::path findDataRoot(const fs::path& executablePath)
{
    return findDataRoot(executablePath, globalDataDir());
}

fs::path findDataRoot(const fs::path& executablePath, const fs::path& globalDir)
{
    std::error_code ec;
    fs::path exeDir;
    if(!executablePath.empty()){
        exeDir = fs::absolute(executablePath, ec).lexically_normal().parent_path();
    }

    // Modello default.json: accanto all'eseguibile (build) oppure, se il
    // programma è installato (cmake --install), in <prefisso>/share/zoom-l8-advanced.
    fs::path program = findProgramRoot(exeDir);
    fs::path model = program.empty() ? fs::path() : program / "config" / "default.json";
    if(model.empty() && !exeDir.empty()){
        const fs::path shared = exeDir.parent_path() / "share" / "zoom-l8-advanced" / "config" / "default.json";
        if(fs::exists(shared, ec)){
            model = shared;
        }
    }

    // Modalità portabile: un file "portable" accanto all'eseguibile tiene i
    // dati nella cartella del programma, come nelle versioni precedenti.
    const bool portable = !exeDir.empty() && (fs::exists(exeDir / "portable", ec) || fs::exists(exeDir / "portable.txt", ec));
    if(portable || globalDir.empty()){
        if(!program.empty()){
            return program;
        }
        return exeDir.empty() ? fs::current_path(ec) : exeDir;
    }

    // Impostazioni globali dell'utente (es. %APPDATA%\ZoomL8Advanced o
    // ~/.local/share/ZoomL8Advanced): sopravvivono a ricompilazioni,
    // aggiornamenti e pulizie della cartella del programma.
    fs::create_directories(globalDir / "config", ec);
    if(ec && !fs::is_directory(globalDir / "config")){
        if(!program.empty()){
            return program;  // cartella globale non scrivibile
        }
        return exeDir.empty() ? fs::current_path(ec) : exeDir;
    }
    // Primo avvio con la cartella globale: si portano le impostazioni attuali.
    if(!program.empty()){
        std::vector<std::string> moved;
        if(migrateUserData(program, globalDir, &moved)){
            std::ofstream logf(globalDir / "config" / "migrazione.log", std::ios::app);
            logf << localTimeIso() << " impostazioni copiate da " << program.string() << ":";
            for(const auto& m : moved){
                logf << " " << m << ";";
            }
            logf << "\n";
        }
    }
    // Sempre il modello della versione in uso: le scelte dell'utente stanno in user.json.
    if(!model.empty()){
        fs::copy_file(model, globalDir / "config" / "default.json", fs::copy_options::overwrite_existing, ec);
    }
    return globalDir;
}

// ---------------------------------------------------------------------------
// Impostazioni salvate / in uso
// ---------------------------------------------------------------------------
namespace {
const char* kLock = "sessione.lock";
const char* kUserSaved = "user.salvato.json";
const char* kMixerAuto = "mixer.autosave.json";

/**
 * @brief Legge un file di testo.
 * @param p Percorso del file.
 * @param out Testo letto.
 * @return true se la lettura riesce, altrimenti false.
 */
bool readText(const fs::path& p, std::string& out)
{
    std::ifstream in(p, std::ios::binary);
    if(!in){
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

/**
 * @brief Scrive un file di testo.
 * @param p Percorso del file.
 * @param text Contenuto da scrivere.
 * @return true se la scrittura riesce, altrimenti false.
 */
bool writeText(const fs::path& p, const std::string& text)
{
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.flush();
        if(!out){
            fs::remove(tmp, ec);
            return false;
        }
    }
    ownerOnly(tmp);
    fs::rename(tmp, p, ec);
    if(ec && fs::exists(p)){
        std::error_code rmEc;
        if(fs::remove(p, rmEc)){
            fs::rename(tmp, p, ec);
        }
    }
    if(ec){
        fs::remove(tmp, ec);
    }
    return !ec;
}

/**
 * @brief Copia di user.json come "ultima versione salvata" (file vuoto = user.json assente).
 * @param cfgDir Cartella config/.
 */
void snapshotUser(const fs::path& cfgDir)
{
    std::string cur;
    if(!readText(cfgDir / "user.json", cur)){
        cur.clear();
    }
    writeText(cfgDir / kUserSaved, cur);
}
}  // namespace

void beginSettingsSession(const fs::path& cfgDir)
{
    std::error_code ec;
    if(!fs::exists(cfgDir / kUserSaved, ec)){
        snapshotUser(cfgDir);
    }
    fs::remove(cfgDir / kMixerAuto, ec);
    writeText(cfgDir / kLock, localTimeIso() + "\n");
}

bool settingsSessionInterrupted(const fs::path& cfgDir)
{
    std::error_code ec;
    return fs::exists(cfgDir / kLock, ec);
}

bool userSettingsChanged(const fs::path& cfgDir)
{
    std::string saved, cur;
    if(!readText(cfgDir / kUserSaved, saved)){
        return false;  // nessuna copia: niente da confrontare
    }
    if(!readText(cfgDir / "user.json", cur)){
        cur.clear();
    }
    return saved != cur;
}

bool interruptedSessionHasChanges(const fs::path& cfgDir)
{
    std::error_code ec;
    if(userSettingsChanged(cfgDir)){
        return true;
    }
    std::string autoMix, mix;
    if(!readText(cfgDir / kMixerAuto, autoMix)){
        return false;
    }
    if(!readText(cfgDir / "mixer.json", mix)){
        return true;
    }
    return autoMix != mix;
}

void commitUserSettings(const fs::path& cfgDir)
{
    snapshotUser(cfgDir);
}

bool commitSettings(const fs::path& cfgDir, const std::string& mixerJson)
{
    bool ok = true;
    if(!mixerJson.empty()){
        ok = writeText(cfgDir / "mixer.json", mixerJson);
    }
    snapshotUser(cfgDir);
    std::error_code ec;
    fs::remove(cfgDir / kMixerAuto, ec);
    return ok;
}

void revertSettings(const fs::path& cfgDir)
{
    std::error_code ec;
    std::string saved;
    if(readText(cfgDir / kUserSaved, saved)){
        if(saved.empty()){
            fs::remove(cfgDir / "user.json", ec);
        }
        else{
            writeText(cfgDir / "user.json", saved);
        }
    }
    fs::remove(cfgDir / kMixerAuto, ec);
}

bool recoverSettings(const fs::path& cfgDir)
{
    std::string autoMix;
    bool ok = true;
    if(readText(cfgDir / kMixerAuto, autoMix) && !autoMix.empty()){
        ok = writeText(cfgDir / "mixer.json", autoMix);
    }
    return commitSettings(cfgDir, {}) && ok;
}

bool autosaveMixer(const fs::path& cfgDir, const std::string& mixerJson)
{
    return writeText(cfgDir / kMixerAuto, mixerJson);
}

void endSettingsSession(const fs::path& cfgDir)
{
    std::error_code ec;
    fs::remove(cfgDir / kLock, ec);
}

bool prepareAppPaths(const fs::path& root, const AppConfig& cfg, AppPaths& out, std::string& error)
{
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

    for(const auto& dir : {out.profiles, out.setlists, out.recordings}){
        std::error_code ec;
        fs::create_directories(dir, ec);
        if(ec || !fs::is_directory(dir)){
            error = "impossibile creare la cartella " + dir.string() + (ec ? ": " + ec.message() : "");
            return false;
        }
    }
    return true;
}

ConfigResult loadEffectiveConfig(const AppPaths& paths, AppConfig& out)
{
    std::error_code ec;
    ConfigResult result;
    if(fs::exists(paths.userConfig, ec)){
        result = loadConfig(paths.userConfig, out);
        if(result.ok){
            return result;
        }
        result.warnings.push_back("user.json ignorato (" + result.error + "), uso default.json");
    }
    if(fs::exists(paths.defaultConfig, ec)){
        auto def = loadConfig(paths.defaultConfig, out);
        def.warnings.insert(def.warnings.begin(), result.warnings.begin(), result.warnings.end());
        if(def.ok){
            return def;
        }
        def.warnings.push_back("default.json non valido (" + def.error + "), uso i valori interni");
        result = def;
    }
    else{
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

float dbToGain(float db)
{
    if(db <= kFaderMinDb){
        return 0.0f;
    }
    return std::pow(10.0f, db / 20.0f);
}

float gainToDb(float gain)
{
    if(gain <= 0.0f){
        return kFaderMinDb;
    }
    return std::max(kFaderMinDb, 20.0f * std::log10(gain));
}

void panGains(float pan, float& left, float& right)
{
    const float p = std::clamp(pan, -1.0f, 1.0f);
    const float angle = (p + 1.0f) * 0.25f * 3.14159265358979f;  // 0 .. pi/2
    left = std::cos(angle);
    right = std::sin(angle);
}

namespace {
/**
 * @brief Punto della scala del fader.
 *
 * Punti della scala del fader: corsa (0..1) -> dB. Tra due punti si interpola linearmente in dB. 0
 * dB a circa 3/4 della corsa, come sui mixer reali.
 */
typedef struct FaderPoint
{
    float pos, db;
} FaderPoint;
constexpr FaderPoint kFaderScale[] = {
    {0.00f, kFaderMinDb},
    {0.04f, -60.0f},
    {0.10f, -50.0f},
    {0.18f, -40.0f},
    {0.28f, -30.0f},
    {0.40f, -20.0f},
    {0.53f, -10.0f},
    {0.64f, -5.0f},
    {0.76f, 0.0f},
    {0.88f, 5.0f},
    {1.00f, kFaderMaxDb},
};
}  // namespace

float faderPosToDb(float pos)
{
    pos = std::clamp(pos, 0.0f, 1.0f);
    for(size_t i = 1; i < std::size(kFaderScale); ++i){
        const auto& a = kFaderScale[i - 1];
        const auto& b = kFaderScale[i];
        if(pos <= b.pos){
            return a.db + (b.db - a.db) * (pos - a.pos) / (b.pos - a.pos);
        }
    }
    return kFaderMaxDb;
}

float faderDbToPos(float db)
{
    if(db <= kFaderMinDb){
        return 0.0f;
    }
    db = std::min(db, kFaderMaxDb);
    for(size_t i = 1; i < std::size(kFaderScale); ++i){
        const auto& a = kFaderScale[i - 1];
        const auto& b = kFaderScale[i];
        if(db <= b.db){
            return a.pos + (b.pos - a.pos) * (db - a.db) / (b.db - a.db);
        }
    }
    return 1.0f;
}

std::string virtualChannelDefaultName(unsigned v)
{
    if(v == kVirtBackingL){
        return "BASE L";
    }
    if(v == kVirtBackingR){
        return "BASE R";
    }
    if(v == kVirtClick){
        return "CLICK";
    }
    return "TRACCIA " + std::to_string(v - kVirtMultiFirst + 1);
}

std::array<ChannelStrip, kVirtualChannels> MixerModel::defaultVirtual()
{
    static_assert(kVirtClick + 1 == kVirtualChannels);
    std::array<ChannelStrip, kVirtualChannels> a;
    for(unsigned v = 0; v < kVirtualChannels; ++v){
        a[v].name = virtualChannelDefaultName(v);
    }
    a[kVirtBackingL].pan = -1.0f;
    a[kVirtBackingR].pan = 1.0f;
    // Il click di norma va solo in cuffia: nel Master parte in MUTE.
    a[kVirtClick].mute = true;
    return a;
}

ChannelStrip MixerModel::defaultStrip(const MixerProfile* m, size_t i, const std::string& name)
{
    ChannelStrip c;
    c.name = name;
    if(m && m->layout){
        // MASTER L/R: rischio di anello, partono in MUTE. Coppie stereo: L a
        // sinistra, R a destra.
        c.mute = m->layout->isMaster(i);
        c.pan = static_cast<float>(m->layout->side(i));
    }
    return c;
}

MixerModel::ModelState MixerModel::currentState() const
{
    ModelState st;
    st.channels = m_channels;
    st.channels.insert(st.channels.end(), m_hidden.begin(), m_hidden.end());
    for(size_t b = 0; b < kMonitorBuses; ++b){
        st.sends[b] = m_monitors[b].sends;
        st.sends[b].insert(st.sends[b].end(), m_monitors[b].hiddenSends.begin(), m_monitors[b].hiddenSends.end());
    }
    return st;
}

void MixerModel::useState(const ModelState& st, size_t n)
{
    m_channels = st.channels;
    m_hidden.clear();
    for(size_t b = 0; b < kMonitorBuses; ++b){
        m_monitors[b].sends = st.sends[b];
        m_monitors[b].hiddenSends.clear();
    }
    // Oltre gli ingressi del dispositivo: da parte.
    if(m_channels.size() > n){
        m_hidden.assign(m_channels.begin() + static_cast<std::ptrdiff_t>(n), m_channels.end());
        m_channels.resize(n);
    }
    for(size_t i = m_channels.size(); i < n; ++i){
        m_channels.push_back(defaultStrip(m_mixer, i, mixerInputName(m_mixer, static_cast<unsigned>(i))));
    }
    for(auto& m : m_monitors){
        if(m.sends.size() > n){
            m.hiddenSends.assign(m.sends.begin() + static_cast<std::ptrdiff_t>(n), m.sends.end());
        }
        m.sends.resize(n);
    }
}

MixerModel::ModelState MixerModel::convertState(const ModelState& from, const MixerProfile* fromMixer,
                                                const MixerProfile* to, size_t n)
{
    ModelState st;
    for(auto& s : st.sends){
        s.resize(n);
    }
    const bool both = fromMixer && fromMixer->layout && to && to->layout;
    for(size_t i = 0; i < n; ++i){
        const std::string name = mixerInputName(to, static_cast<unsigned>(i));
        st.channels.push_back(defaultStrip(to, i, name));
        // I MASTER restano ai valori iniziali (MUTE). Fra dispositivi generici o
        // di marche diverse "In 3" non è lo stesso strumento: niente da portare.
        if(!both || to->layout->isMaster(i)){
            continue;
        }
        for(size_t k = 0; k < from.channels.size(); ++k){
            if(mixerInputName(fromMixer, static_cast<unsigned>(k)) != name){
                continue;
            }
            st.channels[i] = from.channels[k];
            for(size_t b = 0; b < kMonitorBuses; ++b){
                if(k < from.sends[b].size()){
                    st.sends[b][i] = from.sends[b][k];
                }
            }
            break;
        }
    }
    return st;
}

void MixerModel::setChannels(const std::vector<std::string>& names, const MixerProfile* mixer)
{
    // Gli indici dal kPhysicalMaxChannels in su sono dei canali virtuali (Fase 8).
    const size_t n = std::min<size_t>(names.size(), kPhysicalMaxChannels);
    // Senza canali (motore fermo) il modello non si sa: resta l'ultimo.
    if(n == 0){
        mixer = m_mixer;
    }
    if(mixer != m_mixer){
        const ModelState old = currentState();
        const MixerProfile* oldMixer = m_mixer;
        m_mixer = mixer;
        if(!old.channels.empty()){
            const auto it = m_otherModels.find(modelKey(mixer));
            const ModelState next = it != m_otherModels.end() ? it->second : convertState(old, oldMixer, mixer, n);
            if(it != m_otherModels.end()){
                m_otherModels.erase(it);
            }
            m_otherModels[modelKey(oldMixer)] = old;
            useState(next, n);
            // I monitor sui ritorni prendono il nome dei canali del nuovo mixer.
            for(size_t r = 0; mixer && mixer->layout && r < 2; ++r){
                if(mixer->layout->returns[r].firstInput >= 0 && m_monitors[r].name.rfind("RITORNO CH", 0) == 0){
                    m_monitors[r].name = std::string("RITORNO ") + mixer->layout->returns[r].channel;
                }
            }
            return;
        }
    }
    for(auto& m : m_monitors){
        // Come per i canali: le mandate in più restano da parte, quelle nuove
        // riprendono i valori conservati oppure partono spente (-inf).
        if(n < m.sends.size()){
            m.hiddenSends.insert(m.hiddenSends.begin(), m.sends.begin() + static_cast<std::ptrdiff_t>(n), m.sends.end());
            m.sends.resize(n);
        }
        else{
            const size_t take = std::min(n - m.sends.size(), m.hiddenSends.size());
            m.sends.insert(m.sends.end(), m.hiddenSends.begin(), m.hiddenSends.begin() + static_cast<std::ptrdiff_t>(take));
            m.hiddenSends.erase(m.hiddenSends.begin(), m.hiddenSends.begin() + static_cast<std::ptrdiff_t>(take));
            m.sends.resize(n);
        }
    }
    const size_t old = m_channels.size();
    if(n < old){
        // I canali che spariscono restano da parte (prima di quelli già nascosti).
        m_hidden.insert(m_hidden.begin(), m_channels.begin() + static_cast<std::ptrdiff_t>(n), m_channels.end());
        m_channels.resize(n);
        return;
    }
    m_channels.resize(n);
    size_t reused = 0;
    for(size_t i = old; i < n; ++i){
        // Prima le impostazioni salvate per questo canale.
        m_channels[i] = reused < m_hidden.size() ? m_hidden[reused++] : defaultStrip(m_mixer, i, names[i]);
    }
    m_hidden.erase(m_hidden.begin(), m_hidden.begin() + static_cast<std::ptrdiff_t>(reused));
}

bool MixerModel::anySolo() const
{
    auto solo = [](const ChannelStrip& c) { return c.solo; };
    return std::any_of(m_channels.begin(), m_channels.end(), solo) || std::any_of(m_virtual.begin(), m_virtual.end(), solo);
}

bool MixerModel::audible(size_t i) const
{
    const auto& c = strip(i);
    if(c.mute){
        return false;
    }
    return !anySolo() || c.solo;
}

MixerSnapshot MixerModel::snapshot() const
{
    MixerSnapshot s;
    s.channels = static_cast<unsigned>(m_channels.size());
    const bool solo = anySolo();
    for(size_t i = 0; i < m_channels.size(); ++i){
        const auto& c = m_channels[i];
        const bool on = !c.mute && (!solo || c.solo);
        float l = 0, r = 0;
        panGains(c.pan, l, r);
        const float g = on ? dbToGain(c.faderDb) : 0.0f;
        s.gainL[i] = g * l;
        s.gainR[i] = g * r;
    }
    for(unsigned v = 0; v < kVirtualChannels; ++v){
        const auto& c = m_virtual[v];
        const bool on = !c.mute && (!solo || c.solo);
        float l = 0, r = 0;
        panGains(c.pan, l, r);
        const float g = on ? dbToGain(c.faderDb) : 0.0f;
        s.gainL[kVirtualBase + v] = g * l;
        s.gainR[kVirtualBase + v] = g * r;
    }
    s.masterGain = m_master.mute ? 0.0f : dbToGain(m_master.faderDb);
    s.outLeft = m_master.outLeft;
    s.outRight = m_master.outRight;
    return s;
}

FxSnapshot MixerModel::fxSnapshot() const
{
    FxSnapshot s;
    s.channels = static_cast<unsigned>(std::min<size_t>(m_channels.size(), kPhysicalMaxChannels));
    for(unsigned i = 0; i < s.channels; ++i){
        s.ch[i] = m_channels[i].fx;
    }
    return s;
}

// ---------------------------------------------------------------------------
// Fase 5 - Bus monitor
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Serializza un equalizzatore.
 * @param eq Impostazioni dell'equalizzatore.
 * @return Oggetto JSON dell'equalizzatore.
 */
json eqToJson(const EqSettings& eq)
{
    json bands = json::array();
    for(const auto& b : eq.bands){
        bands.push_back({{"type", eqTypeName(b.type)}, {"enabled", b.enabled}, {"freq", b.freq},
                         {"gainDb", b.gainDb}, {"q", b.q}});
    }
    return {{"bypass", eq.bypass}, {"bands", bands}};
}

/**
 * @brief Legge un equalizzatore da un oggetto JSON.
 *
 * Il tipo di ogni banda dipende dalla posizione: il campo "type" è solo descrittivo.
 * @param j Oggetto JSON.
 * @param eq Equalizzatore da aggiornare.
 */
void eqFromJson(const json& j, EqSettings& eq)
{
    eq.bypass = j.value("bypass", eq.bypass);
    if(auto it = j.find("bands"); it != j.end() && it->is_array()){
        for(size_t i = 0; i < std::min<size_t>(it->size(), kEqBands); ++i){
            const auto& b = (*it)[i];
            if(!b.is_object()){
                continue;
            }
            auto& d = eq.bands[i];
            d.enabled = b.value("enabled", d.enabled);
            d.freq = b.value("freq", d.freq);
            d.gainDb = b.value("gainDb", d.gainDb);
            d.q = b.value("q", d.q);
        }
    }
    sanitizeEq(eq);
}

/**
 * @brief Serializza una mandata.
 * @param x Mandata da serializzare.
 * @return Oggetto JSON della mandata.
 */
json sendToJson(const MonitorSend& x)
{
    return {{"levelDb", x.levelDb}, {"pan", x.pan}, {"mute", x.mute}, {"solo", x.solo}};
}
/**
 * @brief Legge una mandata da un oggetto JSON.
 * @param x Oggetto JSON della mandata.
 * @param d Mandata da aggiornare.
 */
void sendFromJson(const json& x, MonitorSend& d)
{
    d.levelDb = std::clamp(x.value("levelDb", d.levelDb), kFaderMinDb, kFaderMaxDb);
    d.pan = std::clamp(x.value("pan", d.pan), -1.0f, 1.0f);
    d.mute = x.value("mute", d.mute);
    d.solo = x.value("solo", d.solo);
}

/**
 * @brief Restituisce l'uscita riportata nei limiti.
 * @param o Uscita da controllare.
 * @return L'uscita riportata nei limiti.
 */
int clampOut(int o)
{
    return std::clamp(o, -1, static_cast<int>(kMixerMaxChannels) - 1);
}
}  // namespace

json MixerModel::busToJson(const MonitorBus& m)
{
    json sends = json::array();
    for(const auto* list : {&m.sends, &m.hiddenSends}){
        for(const auto& x : *list){
            sends.push_back(sendToJson(x));
        }
    }
    json vsends = json::array();
    for(const auto& x : m.virtualSends){
        vsends.push_back(sendToJson(x));
    }
    return {{"name", m.name},     {"faderDb", m.faderDb},   {"mute", m.mute},   {"mono", m.mono},
            {"outLeft", m.outLeft}, {"outRight", m.outRight}, {"sends", sends}, {"virtualSends", vsends},
            {"eq", eqToJson(m.eq)}};
}

void MixerModel::busFromJson(const json& j, MonitorBus& m)
{
    m.name = j.value("name", m.name);
    m.faderDb = std::clamp(j.value("faderDb", m.faderDb), kFaderMinDb, kFaderMaxDb);
    m.mute = j.value("mute", m.mute);
    m.mono = j.value("mono", m.mono);
    m.outLeft = clampOut(j.value("outLeft", m.outLeft));
    m.outRight = clampOut(j.value("outRight", m.outRight));
    if(auto it = j.find("sends"); it != j.end() && it->is_array()){
        // Abbinate per posizione ai canali esistenti; quelle in più conservate.
        const size_t total = std::min<size_t>(it->size(), kPhysicalMaxChannels);
        if(total > m.sends.size() && total - m.sends.size() > m.hiddenSends.size()){
            m.hiddenSends.resize(total - m.sends.size());  // conserva le mandate nascoste oltre il file
        }
        for(size_t i = 0; i < total; ++i){
            const auto& x = (*it)[i];
            if(!x.is_object()){
                continue;
            }
            auto& d = i < m.sends.size() ? m.sends[i] : m.hiddenSends[i - m.sends.size()];
            sendFromJson(x, d);
        }
    }
    if(auto it = j.find("virtualSends"); it != j.end() && it->is_array()){
        for(size_t i = 0; i < std::min<size_t>(it->size(), kVirtualChannels); ++i){
            const auto& x = (*it)[i];
            if(!x.is_object()){
                continue;
            }
            auto& d = m.virtualSends[i];
            sendFromJson(x, d);
        }
    }
    if(auto it = j.find("eq"); it != j.end() && it->is_object()){
        eqFromJson(*it, m.eq);
    }
}

std::array<MonitorBus, kMonitorBuses> MixerModel::defaultMonitors()
{
    std::array<MonitorBus, kMonitorBuses> a;
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        a[b].name = "MONITOR " + std::to_string(b + 1);
    }
    return a;
}

bool MixerModel::monitorAnySolo(size_t b) const
{
    const auto& m = m_monitors.at(b);
    auto solo = [](const MonitorSend& x) { return x.solo; };
    return std::any_of(m.sends.begin(), m.sends.end(), solo) ||
           std::any_of(m.virtualSends.begin(), m.virtualSends.end(), solo);
}

MonitorSnapshot MixerModel::monitorSnapshot() const
{
    MonitorSnapshot snap;
    snap.channels = static_cast<unsigned>(m_channels.size());
    for(size_t b = 0; b < kMonitorBuses; ++b){
        const auto& m = m_monitors[b];
        auto& o = snap.bus[b];
        const bool solo = monitorAnySolo(b);
        const float busGain = m.mute ? 0.0f : dbToGain(m.faderDb);
        auto put = [&](size_t i, const MonitorSend& x) {
            const bool on = !x.mute && (!solo || x.solo);
            const float g = on ? dbToGain(x.levelDb) * busGain : 0.0f;
            if(m.mono){
                o.gainL[i] = g;
                o.gainR[i] = 0.0f;
            }
            else{
                float l = 0, r = 0;
                panGains(x.pan, l, r);
                o.gainL[i] = g * l;
                o.gainR[i] = g * r;
            }
        };
        for(size_t i = 0; i < m.sends.size() && i < kPhysicalMaxChannels; ++i){
            put(i, m.sends[i]);
        }
        for(unsigned v = 0; v < kVirtualChannels; ++v){
            put(kVirtualBase + v, m.virtualSends[v]);
        }
        o.outLeft = m.outLeft;
        o.outRight = m.outRight;
        o.mono = m.mono;
        o.eq = m.eq;
    }
    return snap;
}

std::string MixerModel::monitorLoopWarning(size_t b) const
{
    if(!m_mixer || !m_mixer->layout){
        return {};
    }
    const auto& lay = *m_mixer->layout;
    const auto& m = m_monitors.at(b);
    const bool solo = monitorAnySolo(b);
    auto audible = [&](size_t i) {
        if(i >= m.sends.size()){
            return false;
        }
        const auto& x = m.sends[i];
        return x.levelDb > kFaderMinDb && !x.mute && (!solo || x.solo);
    };
    // Ogni coppia di uscite USB rientra in un canale del mixer (L-8: USB 1-2 in
    // CH7, 3-4 in CH8); il MASTER contiene entrambi.
    for(int out : {m.outLeft, m.outRight}){
        if(out < 0 || out > 3){
            continue;
        }
        const int back = lay.returns[static_cast<size_t>(out / 2)].firstInput;
        std::vector<size_t> loop = {lay.masterLeft, lay.masterLeft + 1u};
        if(back >= 0){
            loop.insert(loop.end(), {static_cast<size_t>(back), static_cast<size_t>(back) + 1});
        }
        for(size_t i : loop){
            if(!audible(i)){
                continue;
            }
            const std::string name = i < m_channels.size() ? m_channels[i].name : std::to_string(i + 1);
            return "Possibile anello audio: " + name + " contiene già l'uscita USB " + std::to_string(out + 1) +
                   " di questo monitor";
        }
    }
    return {};
}

unsigned MixerModel::applyReturnRouting(unsigned outputs)
{
    if(!m_mixer || !m_mixer->layout || m_mixer->layout->returns[0].firstInput < 0 || outputs < 2){
        return 0;
    }
    const auto& lay = *m_mixer->layout;
    const unsigned returns = outputs >= 4 ? 2u : 1u;
    const int lastUsb = static_cast<int>(returns * 2) - 1;  // uscite 0..lastUsb usate dai ritorni
    const auto onReturn = [&](int o) { return o >= 0 && o <= lastUsb; };
    // MASTER e canali di ritorno contengono già ciò che il PC manda al mixer.
    const auto looped = [&](size_t i) { return i >= lay.inputs.size() || lay.isMaster(i) || lay.isReturn(i); };
    for(unsigned r = 0; r < returns; ++r){
        auto& m = m_monitors[r];
        m.outLeft = static_cast<int>(r * 2);
        m.outRight = static_cast<int>(r * 2 + 1);
        m.mute = false;
        // Nome automatico (o del ritorno di un altro modello); quello scelto dall'utente resta.
        if(m.name == "MONITOR " + std::to_string(r + 1) || m.name.rfind("RITORNO CH", 0) == 0){
            m.name = std::string("RITORNO ") + lay.returns[r].channel;
        }
        bool anyInput = false;
        for(size_t i = 0; i < m.sends.size(); ++i){
            auto& s = m.sends[i];
            if(looped(i)){
                s.levelDb = kFaderMinDb;
                s.solo = false;
            }
            else if(s.levelDb > kFaderMinDb){
                anyInput = true;
            }
        }
        if(!anyInput){
            for(size_t i = 0; i < m.sends.size(); ++i){
                if(looped(i)){
                    continue;
                }
                m.sends[i].levelDb = -6.0f;
                m.sends[i].pan = static_cast<float>(lay.side(i));  // coppie stereo aperte ai lati
                m.sends[i].mute = false;
            }
        }
        m_fitMon[r * 2] = OutFit{};
        m_fitMon[r * 2 + 1] = OutFit{};
    }
    // Gli altri monitor e il Master non devono sommarsi sui ritorni.
    for(unsigned b = returns; b < kMonitorBuses; ++b){
        if(onReturn(m_monitors[b].outLeft)){
            m_monitors[b].outLeft = -1;
        }
        if(onReturn(m_monitors[b].outRight)){
            m_monitors[b].outRight = -1;
        }
        m_fitMon[b * 2] = OutFit{};
        m_fitMon[b * 2 + 1] = OutFit{};
    }
    if(onReturn(m_master.outLeft)){
        m_master.outLeft = -1;
    }
    if(onReturn(m_master.outRight)){
        m_master.outRight = -1;
    }
    m_fitL = OutFit{};
    m_fitR = OutFit{};
    return returns;
}

std::string MixerModel::monitorToJson(size_t b) const
{
    json j = {{"format", "ZoomL8Advanced.MonitorPreset"}, {"version", 1}, {"bus", busToJson(m_monitors.at(b))}};
    return j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
}

bool MixerModel::monitorFromJson(size_t b, std::string_view text, std::string& error)
{
    json j;
    try{
        j = json::parse(text.begin(), text.end());
    }
    catch(const json::exception& e){
        error = std::string("JSON non valido: ") + e.what();
        return false;
    }
    const auto fmt = j.is_object() ? j.find("format") : j.end();
    if(!j.is_object() || fmt == j.end() || !fmt->is_string() ||
       fmt->get<std::string>() != "ZoomL8Advanced.MonitorPreset"){
        error = "non è un preset monitor";
        return false;
    }
    const auto ver = j.find("version");
    if(ver == j.end() || !ver->is_number_integer() || ver->get<int>() != 1){
        error = "versione del preset non supportata";
        return false;
    }
    const auto bus = j.find("bus");
    if(bus == j.end() || !bus->is_object()){
        error = "preset senza dati del monitor";
        return false;
    }
    MonitorBus copy = m_monitors.at(b);
    try{
        busFromJson(*bus, copy);
    }
    catch(const json::exception& e){
        error = std::string("valore non valido: ") + e.what();
        return false;
    }
    m_monitors[b] = std::move(copy);
    return true;
}

namespace {
/**
 * @brief Serializza una striscia.
 * @param c Striscia da serializzare.
 * @return Oggetto JSON della striscia.
 */
json stripToJson(const ChannelStrip& c)
{
    json j = {{"name", c.name}, {"faderDb", c.faderDb}, {"pan", c.pan}, {"mute", c.mute}, {"solo", c.solo}};
    if(!c.label.empty()){
        j["label"] = c.label;
    }
    if(!c.source.empty()){
        j["source"] = c.source;
    }
    if(c.stageX >= 0.0f && c.stageY >= 0.0f){
        j["stage"] = {{"x", c.stageX}, {"y", c.stageY}};
    }
    j["effects"] = fxSettingsToJson(c.fx);
    return j;
}

/**
 * @brief Legge una striscia da un oggetto JSON.
 *
 * Campi assenti: si conserva il valore attuale (file di versioni precedenti).
 * @param c Oggetto JSON della striscia.
 * @param d Striscia da aggiornare.
 */
void stripFromJson(const json& c, ChannelStrip& d)
{
    d.name = c.value("name", d.name);
    d.faderDb = std::clamp(c.value("faderDb", d.faderDb), kFaderMinDb, kFaderMaxDb);
    d.pan = std::clamp(c.value("pan", d.pan), -1.0f, 1.0f);
    d.mute = c.value("mute", d.mute);
    d.solo = c.value("solo", d.solo);
    d.label = c.value("label", d.label);
    if(auto s = c.value("source", d.source); s.empty() || findSourceType(s)){
        d.source = s;
    }
    if(auto st = c.find("stage"); st != c.end()){
        if(st->is_object()){
            const float x = st->value("x", -1.0f), y = st->value("y", -1.0f);
            const bool ok = x >= 0.0f && x <= 1.0f && y >= 0.0f && y <= 1.0f;
            d.stageX = ok ? x : -1.0f;
            d.stageY = ok ? y : -1.0f;
        }
        else{
            d.stageX = d.stageY = -1.0f;
        }
    }
    // Sempre scritti: un file senza "effects" è precedente agli effetti e
    // lascia la catena com'è (un profilo vecchio non spegne gli effetti).
    if(auto e = c.find("effects"); e != c.end() && e->is_object()){
        FxSettings fx;  // campi mancanti = valori predefiniti
        fxSettingsFromJson(*e, fx);
        d.fx = fx;
    }
}
}  // namespace

const std::vector<SourceType>& sourceTypes()
{
    static const std::vector<SourceType> types = {
        {"vox", "Microfono voce", "Voce"},
        {"vox_wireless", "Radiomicrofono", "Radiomic"},
        {"inst_mic", "Microfono strumento", "Mic strum."},
        {"condenser", "Microfono a condensatore", "Condens."},
        {"kick", "Cassa", "Cassa"},
        {"snare", "Rullante", "Rullante"},
        {"tom", "Tom", "Tom"},
        {"hihat", "Hi-hat / piatti", "Hi-hat"},
        {"overhead", "Overhead", "Overhead"},
        {"guitar_el", "Chitarra elettrica", "Chit. el."},
        {"guitar_ac", "Chitarra acustica", "Chit. ac."},
        {"bass", "Basso", "Basso"},
        {"keys", "Tastiera", "Tastiera"},
        {"di", "DI box", "DI box"},
        {"computer", "Computer / basi", "Computer"},
        {"wind", "Fiati", "Fiati"},
        {"other", "Altro", "Altro"},
    };
    return types;
}

const SourceType* findSourceType(const std::string& id)
{
    for(const auto& t : sourceTypes()){
        if(id == t.id){
            return &t;
        }
    }
    return nullptr;
}

std::string MixerModel::toJson() const
{
    json chans = json::array();
    for(const auto* list : {&m_channels, &m_hidden}){
        for(const auto& c : *list){
            chans.push_back(stripToJson(c));
        }
    }
    json virt = json::array();
    for(const auto& c : m_virtual){
        virt.push_back(stripToJson(c));
    }
    json mons = json::array();
    for(const auto& m : m_monitors){
        mons.push_back(busToJson(m));
    }
    json others = json::object();
    for(const auto& [id, st] : m_otherModels){
        json c = json::array(), s = json::array();
        for(const auto& x : st.channels){
            c.push_back(stripToJson(x));
        }
        for(const auto& bus : st.sends){
            json list = json::array();
            for(const auto& x : bus){
                list.push_back(sendToJson(x));
            }
            s.push_back(std::move(list));
        }
        others[id] = {{"channels", std::move(c)}, {"sends", std::move(s)}};
    }
    json j = {{"format", "ZoomL8Advanced.Mixer"},
              {"version", kFormatVersion},
              {"mixerModel", modelKey(m_mixer)},
              {"otherModels", others},
              {"channels", chans},
              {"virtual", virt},
              {"monitors", mons},
              {"master",
               {{"faderDb", m_master.faderDb},
                {"mute", m_master.mute},
                {"outLeft", m_master.outLeft},
                {"outRight", m_master.outRight}}}};
    return j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
}

bool MixerModel::fromJson(std::string_view text, std::string& error)
{
    json j;
    try{
        j = json::parse(text.begin(), text.end());
    }
    catch(const json::exception& e){
        error = std::string("JSON non valido: ") + e.what();
        return false;
    }
    const auto fmt = j.is_object() ? j.find("format") : j.end();
    if(!j.is_object() || fmt == j.end() || !fmt->is_string() || fmt->get<std::string>() != "ZoomL8Advanced.Mixer"){
        error = "formato del mixer non riconosciuto";
        return false;
    }
    const auto ver = j.find("version");
    const int v = (ver != j.end() && ver->is_number_integer()) ? ver->get<int>() : 0;
    if(v < 1 || v > kFormatVersion){
        error = "versione del mixer non supportata: " + std::to_string(v);
        return false;
    }
    // File di un altro modello di mixer: si carica come se fosse collegato
    // quello, poi si passa al modello attuale (impostazioni abbinate per nome
    // del canale). I file precedenti ai modelli vengono dallo L-8.
    std::string fileModel;
    if(auto it = j.find("mixerModel"); it != j.end() && it->is_string()){
        fileModel = it->get<std::string>();
    }
    if(fileModel.empty()){
        fileModel = m_mixer ? std::string(referenceMixer().id) : std::string(kGenericMixerId);
    }
    if(const auto* fm = findMixerProfile(fileModel);
       fileModel != modelKey(m_mixer) && !m_channels.empty() && (fm || fileModel == kGenericMixerId)){
        size_t count = 0;
        if(auto it = j.find("channels"); it != j.end() && it->is_array()){
            count = std::min<size_t>(it->size(), kPhysicalMaxChannels);
        }
        std::vector<std::string> fileNames, names;
        for(size_t i = 0; i < std::max<size_t>(count, 1); ++i){
            fileNames.push_back(mixerInputName(fm, static_cast<unsigned>(i)));
        }
        for(size_t i = 0; i < m_channels.size(); ++i){
            names.push_back(mixerInputName(m_mixer, static_cast<unsigned>(i)));
        }
        MixerModel tmp = *this;
        tmp.setChannels(fileNames, fm);
        // Le impostazioni per il modello attuale vengono dal file, se le ha;
        // altrimenti da quelle del modello del file.
        tmp.m_otherModels.erase(modelKey(m_mixer));
        if(!tmp.fromJson(text, error)){
            return false;
        }
        tmp.setChannels(names, m_mixer);
        *this = std::move(tmp);
        return true;
    }
    // Si lavora su una copia: in caso di errore il mixer resta com'era.
    auto others = m_otherModels;
    std::vector<ChannelStrip> chans = m_channels;
    std::vector<ChannelStrip> hidden = m_hidden;
    auto virt = m_virtual;
    MasterStrip master = m_master;
    auto monitors = m_monitors;
    try{
        if(auto it = j.find("monitors"); it != j.end() && it->is_array()){
            for(size_t b = 0; b < std::min<size_t>(it->size(), kMonitorBuses); ++b){
                if((*it)[b].is_object()){
                    busFromJson((*it)[b], monitors[b]);
                }
            }
        }
        if(auto it = j.find("channels"); it != j.end() && it->is_array()){
            // I canali oltre quelli del dispositivo attuale vengono conservati a parte.
            const size_t total = std::min<size_t>(it->size(), kPhysicalMaxChannels);
            if(total > chans.size() && total - chans.size() > hidden.size()){
                hidden.resize(total - chans.size());  // conserva i nascosti oltre il file
            }
            for(size_t i = 0; i < total; ++i){
                const auto& c = (*it)[i];
                if(!c.is_object()){
                    continue;
                }
                auto& d = i < chans.size() ? chans[i] : hidden[i - chans.size()];
                stripFromJson(c, d);
            }
        }
        if(auto it = j.find("otherModels"); it != j.end() && it->is_object()){
            for(const auto& [id, o] : it->items()){
                if(id == modelKey(m_mixer) || !o.is_object() || (id != kGenericMixerId && !findMixerProfile(id))){
                    continue;
                }
                ModelState st;
                if(auto c = o.find("channels"); c != o.end() && c->is_array()){
                    for(size_t i = 0; i < std::min<size_t>(c->size(), kPhysicalMaxChannels); ++i){
                        st.channels.push_back(defaultStrip(findMixerProfile(id), i,
                                                           mixerInputName(findMixerProfile(id), static_cast<unsigned>(i))));
                        if((*c)[i].is_object()){
                            stripFromJson((*c)[i], st.channels.back());
                        }
                    }
                }
                if(auto s = o.find("sends"); s != o.end() && s->is_array()){
                    for(size_t b = 0; b < std::min<size_t>(s->size(), kMonitorBuses); ++b){
                        for(size_t i = 0; i < std::min(st.channels.size(), (*s)[b].size()); ++i){
                            st.sends[b].emplace_back();
                            if((*s)[b].is_array() && (*s)[b][i].is_object()){
                                sendFromJson((*s)[b][i], st.sends[b].back());
                            }
                        }
                    }
                }
                if(!st.channels.empty()){
                    others[id] = std::move(st);
                }
            }
        }
        if(auto it = j.find("virtual"); it != j.end() && it->is_array()){
            for(size_t i = 0; i < std::min<size_t>(it->size(), kVirtualChannels); ++i){
                const auto& c = (*it)[i];
                if(!c.is_object()){
                    continue;
                }
                auto& d = virt[i];
                stripFromJson(c, d);
            }
        }
        if(auto it = j.find("master"); it != j.end() && it->is_object()){
            master.faderDb = std::clamp(it->value("faderDb", master.faderDb), kFaderMinDb, kFaderMaxDb);
            master.mute = it->value("mute", master.mute);
            master.outLeft = std::clamp(it->value("outLeft", master.outLeft), -1, static_cast<int>(kMixerMaxChannels) - 1);
            master.outRight = std::clamp(it->value("outRight", master.outRight), -1, static_cast<int>(kMixerMaxChannels) - 1);
        }
    }
    catch(const json::exception& e){
        error = std::string("valore non valido: ") + e.what();
        return false;
    }
    m_channels = std::move(chans);
    m_hidden = std::move(hidden);
    m_otherModels = std::move(others);
    m_virtual = std::move(virt);
    m_master = master;
    m_monitors = std::move(monitors);
    return true;
}

void MixerModel::fitOutputs(unsigned outputs)
{
    // Uscite salvate per un altro dispositivo: si torna alle prime due.
    const int n = static_cast<int>(outputs);
    auto fit = [n](int& o, int def, OutFit& st) {
        if(st.parked != -2 && o != st.applied){
            st.parked = -2;  // cambiata a mano: si dimentica
        }
        if(st.parked != -2 && st.parked < n){
            o = st.parked;  // l'uscita voluta è di nuovo disponibile
            st.parked = -2;
        }
        else if(o >= n){
            if(st.parked == -2){
                st.parked = o;
            }
            o = def < n ? def : -1;
        }
        st.applied = o;
    };
    // Monitor: senza ripiego (un monitor non deve finire sulle uscite del Master),
    // ma l'uscita scelta torna quando il dispositivo la offre di nuovo.
    for(size_t b = 0; b < kMonitorBuses; ++b){
        fit(m_monitors[b].outLeft, -1, m_fitMon[b * 2]);
        fit(m_monitors[b].outRight, -1, m_fitMon[b * 2 + 1]);
    }
    fit(m_master.outLeft, 0, m_fitL);
    fit(m_master.outRight, outputs > 1 ? 1 : 0, m_fitR);
}

// ===========================================================================
// FASE 9 - Profili, scene, scalette
// ===========================================================================
namespace {
/**
 * @brief Serializza le impostazioni del click.
 * @param c Impostazioni del click.
 * @return Oggetto JSON del click.
 */
json clickJson(const ClickSettings& c)
{
    return {{"enabled", c.enabled}, {"bpm", c.bpm}, {"beatsPerBar", c.beatsPerBar}, {"accent", c.accent},
            {"levelDb", c.levelDb}, {"followPlayer", c.followPlayer}, {"offsetSec", c.offsetSec}};
}
/**
 * @brief Legge le impostazioni del click da un oggetto JSON.
 * @param j Oggetto JSON.
 * @param c Impostazioni del click da aggiornare.
 */
void clickFrom(const json& j, ClickSettings& c)
{
    if(!j.is_object()){
        return;
    }
    c.enabled = j.value("enabled", c.enabled);
    c.bpm = std::clamp(j.value("bpm", c.bpm), 30.0f, 300.0f);
    c.beatsPerBar = std::clamp(j.value("beatsPerBar", c.beatsPerBar), 1u, 12u);
    c.accent = j.value("accent", c.accent);
    c.levelDb = std::clamp(j.value("levelDb", c.levelDb), -40.0f, 0.0f);
    c.followPlayer = j.value("followPlayer", c.followPlayer);
    c.offsetSec = std::clamp(j.value("offsetSec", c.offsetSec), 0.0f, 10.0f);
}

/**
 * @brief Percorso in UTF-8 con le barre "/": generic_string() su Windows userebbe la codifica del sistema, mentre pathFromJson legge UTF-8.
 * @param p Percorso da elaborare.
 * @return Percorso in UTF-8.
 */
std::string utf8Generic(const fs::path& p)
{
    const auto u = p.generic_u8string();
    return {u.begin(), u.end()};
}

/**
 * @brief Restituisce il percorso da salvare, relativo se sta nella cartella base.
 * @param p Percorso da elaborare.
 * @param baseDir Cartella base dei percorsi relativi.
 * @return Il percorso da salvare, relativo se sta nella cartella base.
 */
std::string pathForJson(const fs::path& p, const fs::path& baseDir)
{
    if(!baseDir.empty()){
        std::error_code ec;
        const auto a = fs::weakly_canonical(p, ec);
        const auto b = fs::weakly_canonical(baseDir, ec);
        if(!ec){
            const auto rel = a.lexically_relative(b);
            if(!rel.empty() && *rel.begin() != ".."){
                return utf8Generic(rel);
            }
        }
    }
    return utf8Generic(p);
}

/**
 * @brief Restituisce il percorso completo letto dal JSON.
 * @param s Percorso salvato.
 * @param baseDir Cartella base dei percorsi relativi.
 * @return Il percorso completo letto dal JSON.
 */
fs::path pathFromJson(const std::string& s, const fs::path& baseDir)
{
    fs::path p(std::u8string(s.begin(), s.end()));
    if(p.is_relative() && !baseDir.empty()){
        p = baseDir / p;
    }
    return p.lexically_normal();
}

/**
 * @brief Serializza un lettore di basi.
 * @param ps File e punti di riproduzione del lettore.
 * @param baseDir Cartella base dei percorsi relativi.
 * @param withFiles true per includere i percorsi dei file.
 * @return Oggetto JSON del lettore.
 */
json playerJson(const PlayerSetup& ps, const fs::path& baseDir, bool withFiles)
{
    json j = {{"startSec", ps.startSec}, {"endSec", ps.endSec}, {"loop", ps.loop}};
    if(withFiles){
        json f = json::array();
        for(const auto& x : ps.files){
            f.push_back(pathForJson(x, baseDir));
        }
        j["files"] = f;
    }
    return j;
}
/**
 * @brief Legge un lettore di basi da un oggetto JSON.
 * @param j Oggetto JSON.
 * @param baseDir Cartella base dei percorsi relativi.
 * @param ps Lettore da aggiornare.
 */
void playerFrom(const json& j, const fs::path& baseDir, PlayerSetup& ps)
{
    if(!j.is_object()){
        return;
    }
    ps.startSec = std::max(0.0, j.value("startSec", ps.startSec));
    ps.endSec = std::max(0.0, j.value("endSec", ps.endSec));
    ps.loop = j.value("loop", ps.loop);
    if(auto it = j.find("files"); it != j.end() && it->is_array()){
        ps.files.clear();
        for(const auto& f : *it){
            if(f.is_string()){
                ps.files.push_back(pathFromJson(f.get<std::string>(), baseDir));
            }
        }
    }
}

/**
 * @brief Restituisce il nome della modalità dell'inseguitore usato nei file.
 * @param m Modalità dell'inseguitore.
 * @return Il nome della modalità dell'inseguitore usato nei file.
 */
const char* followModeName(FollowMode m)
{
    return m == FollowMode::Backing ? "backing" : m == FollowMode::Free ? "free"
                                                                        : "audio";
}

/**
 * @brief Serializza lo spartito e le sue impostazioni.
 * @param sc Spartito e sue impostazioni.
 * @param baseDir Cartella base dei percorsi relativi.
 * @return Oggetto JSON dello spartito.
 */
json scoreJson(const ScoreSetup& sc, const fs::path& baseDir)
{
    json parts = json::array();
    for(unsigned i = 0; i < 64; ++i){
        if((sc.follow.partMask >> i) & 1u){
            parts.push_back(i);
        }
    }
    return {{"file", sc.file.empty() ? std::string() : pathForJson(sc.file, baseDir)},
            {"mode", followModeName(sc.follow.mode)},
            {"input", sc.follow.input},
            {"parts", parts},
            {"gateDb", sc.follow.gateDb},
            {"stopSec", sc.follow.stopSec},
            {"backingOffsetSec", sc.follow.backingOffsetSec},
            {"freeTempo", sc.follow.freeTempo},
            {"toleranceSemi", sc.follow.toleranceSemi},
            {"fixedBpm", sc.follow.fixedBpm}};
}

/**
 * @brief Legge lo spartito e le sue impostazioni da un oggetto JSON.
 * @param j Oggetto JSON.
 * @param baseDir Cartella base dei percorsi relativi.
 * @param sc Spartito e impostazioni da aggiornare.
 */
void scoreFrom(const json& j, const fs::path& baseDir, ScoreSetup& sc)
{
    if(!j.is_object()){
        return;
    }
    const std::string file = j.value("file", std::string());
    sc.file = file.empty() ? fs::path() : pathFromJson(file, baseDir);
    const std::string mode = j.value("mode", std::string("audio"));
    sc.follow.mode = mode == "backing" ? FollowMode::Backing : mode == "free" ? FollowMode::Free
                                                                              : FollowMode::Audio;
    sc.follow.input = std::clamp(j.value("input", 0), kFollowInputMaster, static_cast<int>(kMixerMaxChannels) - 1);
    if(sc.follow.input == kFollowInputNone){
        sc.follow.input = 0;
    }
    sc.follow.partMask = 0;
    if(auto it = j.find("parts"); it != j.end() && it->is_array()){
        for(const auto& v : *it){
            if(v.is_number_integer() && v.get<int>() >= 0 && v.get<int>() < 64){
                sc.follow.partMask |= uint64_t{1} << v.get<int>();
            }
        }
    }
    sc.follow.gateDb = std::clamp(j.value("gateDb", sc.follow.gateDb), -90.0f, -10.0f);
    sc.follow.stopSec = std::clamp(j.value("stopSec", sc.follow.stopSec), 0.2f, 5.0f);
    sc.follow.backingOffsetSec = std::clamp(j.value("backingOffsetSec", sc.follow.backingOffsetSec), 0.0, 600.0);
    sc.follow.freeTempo = std::clamp(j.value("freeTempo", sc.follow.freeTempo), 0.25f, 3.0f);
    sc.follow.toleranceSemi = std::clamp(j.value("toleranceSemi", sc.follow.toleranceSemi), 0.0f, 3.0f);
    const float fixed = j.value("fixedBpm", sc.follow.fixedBpm);
    sc.follow.fixedBpm = fixed <= 0 ? 0.0f : std::clamp(fixed, 20.0f, 400.0f);
}

/**
 * @brief Testo di un campo JSON; vuoto se manca o non è un testo (json::value lancerebbe un'eccezione: un file rovinato non deve chiudere il programma).
 * @param j Oggetto JSON.
 * @param key Nome del campo.
 * @return Testo del campo, vuoto se non valido.
 */
std::string textField(const nlohmann::json& j, const char* key)
{
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}
/**
 * @brief Restituisce un campo intero, 0 se manca o non è valido.
 * @param j Oggetto JSON.
 * @param key Nome del campo.
 * @return Un campo intero, 0 se manca o non è valido.
 */
int intField(const nlohmann::json& j, const char* key)
{
    const auto it = j.find(key);
    return it != j.end() && it->is_number_integer() ? it->get<int>() : 0;
}

/**
 * @brief Interpreta lo stato salvato del mixer.
 * @param text Testo da elaborare.
 * @return Oggetto JSON, nullo se il testo è vuoto o non valido.
 */
json parseMixer(const std::string& text)
{
    if(text.empty()){
        return nullptr;
    }
    json j = json::parse(text, nullptr, false);
    return j.is_discarded() ? json(nullptr) : j;  // scritto com'è diventerebbe "<discarded>": file illeggibile
}

/**
 * @brief Scrive un file con sostituzione atomica.
 * @param file Percorso del file.
 * @param text Contenuto da scrivere.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool writeText(const fs::path& file, const std::string& text, std::string& error)
{
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    fs::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        if(!out.flush()){
            error = "impossibile scrivere " + tmp.string();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, file, ec);
    if(ec && fs::exists(file)){
        std::error_code rm;
        if(fs::remove(file, rm)){
            fs::rename(tmp, file, ec);
        }
    }
    if(ec){
        error = "impossibile sostituire " + file.string() + ": " + ec.message();
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

/**
 * @brief Legge un file di testo.
 * @param file Percorso del file.
 * @param text Contenuto letto.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool readText(const fs::path& file, std::string& text, std::string& error)
{
    std::ifstream in(file, std::ios::binary);
    if(!in){
        error = "file non trovato: " + file.string();
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    text = ss.str();
    return true;
}

/**
 * @brief Restituisce data e ora in un testo univoco per i nomi di file.
 * @return Data e ora in un testo univoco per i nomi di file.
 */
std::string stamp()
{
    // 2026-12-15T10:20:30 -> 20261215-102030, più millisecondi per l'unicità.
    std::string t = localTimeIso();
    std::string out;
    for(char c : t){
        if(std::isdigit(static_cast<unsigned char>(c))){
            out += c;
        }
    }
    if(out.size() >= 8){
        out.insert(8, "-");
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch())
                        .count() %
                    1000;
    char buf[8];
    std::snprintf(buf, sizeof buf, "%03lld", static_cast<long long>(ms));
    return out + "-" + buf;
}

/**
 * @brief Restituisce il testo in minuscolo, solo per i caratteri ASCII.
 * @param s Testo da elaborare.
 * @return Il testo in minuscolo, solo per i caratteri ASCII.
 */
std::string lowerAscii(std::string s)
{
    for(auto& c : s){
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

/**
 * @brief Copia i file delle basi in audioDir (nomi resi unici) e aggiorna i percorsi.
 * @param ps Lettore di cui copiare i file.
 * @param audioDir Cartella dei file audio.
 * @param used Nomi già usati nella cartella.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool copyPlayerFiles(PlayerSetup& ps, const fs::path& audioDir, std::vector<std::string>& used, std::string& error)
{
    std::error_code ec;
    fs::create_directories(audioDir, ec);
    for(auto& f : ps.files){
        std::string name = pathText(f.filename());
        // "Base.mp3" e "base.mp3" su Windows sono lo stesso file.
        for(int k = 2; std::find(used.begin(), used.end(), lowerAscii(name)) != used.end(); ++k){
            name = pathText(f.stem()) + "_" + std::to_string(k) + pathText(f.extension());
        }
        used.push_back(lowerAscii(name));
        const auto dst = audioDir / fs::path(std::u8string(name.begin(), name.end()));
        fs::copy_file(f, dst, fs::copy_options::overwrite_existing, ec);
        if(ec){
            error = "impossibile copiare " + f.string() + ": " + ec.message();
            return false;
        }
        f = dst;
    }
    return true;
}
}  // namespace

std::string scoreSetupToJson(const ScoreSetup& sc, const fs::path& baseDir)
{
    return scoreJson(sc, baseDir).dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
}

bool scoreSetupFromJson(std::string_view text, const fs::path& baseDir, ScoreSetup& out)
{
    const json j = json::parse(text.begin(), text.end(), nullptr, false);
    if(j.is_discarded() || !j.is_object()){
        return false;
    }
    ScoreSetup sc;
    try{
        scoreFrom(j, baseDir, sc);
    }
    catch(const json::exception&){
        return false;
    }
    out = sc;
    return true;
}

/**
 * @brief Copia il file dello spartito e aggiorna il percorso.
 *
 * Lo spartito viaggia con le basi (stessa cartella Audio/ dell'esportazione).
 * @param sc Spartito da copiare.
 * @param dir Cartella da usare.
 * @param used Nomi già usati nella cartella.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
static bool copyScoreFile(ScoreSetup& sc, const fs::path& dir, std::vector<std::string>& used, std::string& error)
{
    if(sc.file.empty()){
        return true;
    }
    PlayerSetup tmp;
    tmp.files = {sc.file};
    if(!copyPlayerFiles(tmp, dir, used, error)){
        return false;
    }
    sc.file = tmp.files.front();
    return true;
}

std::string profileToJson(const SongProfile& p, const fs::path& baseDir)
{
    json scenes = json::array();
    for(const auto& sc : p.scenes){
        scenes.push_back({{"name", sc.name},
                          {"mixer", parseMixer(sc.mixerJson)},
                          {"click", clickJson(sc.click)},
                          {"backing", playerJson(sc.backing, baseDir, false)},
                          {"multitrack", playerJson(sc.multitrack, baseDir, false)}});
    }
    json j = {{"format", "ZoomL8Advanced.SongProfile"},
              {"version", SongProfile::kVersion},
              {"name", p.name},
              {"locked", p.locked},
              {"autoPlay", p.autoPlay},
              {"modified", p.modified},
              {"mixer", parseMixer(p.mixerJson)},
              {"analyzer", {{"fftSize", p.analyzer.fftSize}, {"averagingMs", p.analyzer.averagingMs},
                            {"peakHoldSec", p.analyzer.peakHoldSec}}},
              {"antiLarsen", {{"mode", antiLarsenModeName(p.antiLarsen.mode)}, {"sensitivity", p.antiLarsen.sensitivity},
                              {"maxAutoFilters", p.antiLarsen.maxAutoFilters}, {"maxCutDb", p.antiLarsen.maxCutDb}}},
              {"recording", {{"format", sampleFormatName(p.recording.format)}, {"inputs", p.recording.inputs},
                             {"master", p.recording.master}, {"monitors", p.recording.monitors},
                             {"backing", p.recording.backing}, {"click", p.recording.click}}},
              {"click", clickJson(p.click)},
              {"backing", playerJson(p.backing, baseDir, true)},
              {"multitrack", playerJson(p.multitrack, baseDir, true)},
              {"score", scoreJson(p.score, baseDir)},
              {"scenes", scenes},
              {"activeScene", p.activeScene}};
    return j.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool profileFromJson(std::string_view text, const fs::path& baseDir, SongProfile& out, std::string& error,
                     std::vector<std::string>* warnings)
{
    json j = json::parse(text.begin(), text.end(), nullptr, false);
    if(j.is_discarded() || !j.is_object()){
        error = "JSON non valido";
        return false;
    }
    if(textField(j, "format") != "ZoomL8Advanced.SongProfile"){
        error = "non è un profilo di brano";
        return false;
    }
    const int v = intField(j, "version");
    if(v < 1 || v > SongProfile::kVersion){
        error = "versione del profilo non supportata: " + std::to_string(v);
        return false;
    }
    SongProfile p;
    try{
        p.name = j.value("name", std::string());
        p.locked = j.value("locked", false);
        p.autoPlay = j.value("autoPlay", false);
        p.modified = j.value("modified", std::string());
        if(auto it = j.find("mixer"); it != j.end() && it->is_object()){
            p.mixerJson = it->dump();
        }
        if(auto it = j.find("analyzer"); it != j.end() && it->is_object()){
            p.analyzer.fftSize = it->value("fftSize", p.analyzer.fftSize);
            p.analyzer.averagingMs = it->value("averagingMs", p.analyzer.averagingMs);
            p.analyzer.peakHoldSec = it->value("peakHoldSec", p.analyzer.peakHoldSec);
        }
        if(auto it = j.find("antiLarsen"); it != j.end() && it->is_object()){
            const std::string mode = it->value("mode", std::string("assist"));
            p.antiLarsen.mode = mode == "off" ? AntiLarsenMode::Off : mode == "auto" ? AntiLarsenMode::Auto
                                                                                     : AntiLarsenMode::Assist;
            p.antiLarsen.sensitivity = it->value("sensitivity", p.antiLarsen.sensitivity);
            p.antiLarsen.maxAutoFilters = it->value("maxAutoFilters", p.antiLarsen.maxAutoFilters);
            p.antiLarsen.maxCutDb = it->value("maxCutDb", p.antiLarsen.maxCutDb);
        }
        if(auto it = j.find("recording"); it != j.end() && it->is_object()){
            sampleFormatFromName(it->value("format", std::string("pcm24")), p.recording.format);
            p.recording.inputs = it->value("inputs", p.recording.inputs);
            p.recording.master = it->value("master", p.recording.master);
            p.recording.monitors = it->value("monitors", p.recording.monitors);
            p.recording.backing = it->value("backing", p.recording.backing);
            p.recording.click = it->value("click", p.recording.click);
        }
        if(auto it = j.find("click"); it != j.end()){
            clickFrom(*it, p.click);
        }
        if(auto it = j.find("backing"); it != j.end()){
            playerFrom(*it, baseDir, p.backing);
        }
        if(auto it = j.find("multitrack"); it != j.end()){
            playerFrom(*it, baseDir, p.multitrack);
        }
        if(auto it = j.find("score"); it != j.end()){
            scoreFrom(*it, baseDir, p.score);
        }
        if(auto it = j.find("scenes"); it != j.end() && it->is_array()){
            for(const auto& sj : *it){
                if(!sj.is_object()){
                    continue;
                }
                SceneData sc;
                sc.name = sj.value("name", std::string("SCENA"));
                if(auto m = sj.find("mixer"); m != sj.end() && m->is_object()){
                    sc.mixerJson = m->dump();
                }
                sc.click = p.click;
                if(auto c = sj.find("click"); c != sj.end()){
                    clickFrom(*c, sc.click);
                }
                if(auto b = sj.find("backing"); b != sj.end()){
                    playerFrom(*b, baseDir, sc.backing);
                }
                if(auto b = sj.find("multitrack"); b != sj.end()){
                    playerFrom(*b, baseDir, sc.multitrack);
                }
                p.scenes.push_back(std::move(sc));
            }
        }
        p.activeScene = std::clamp(j.value("activeScene", -1), -1, static_cast<int>(p.scenes.size()) - 1);
    }
    catch(const json::exception& e){
        error = std::string("valore non valido: ") + e.what();
        return false;
    }
    // Le impostazioni passano dagli stessi controlli della configurazione.
    AppConfig tmp;
    tmp.analyzer = p.analyzer;
    tmp.antiLarsen = p.antiLarsen;
    tmp.click = p.click;
    for(const auto& f : sanitizeConfig(tmp)){
        if(warnings){
            warnings->push_back(f);
        }
    }
    p.analyzer = tmp.analyzer;
    p.antiLarsen = tmp.antiLarsen;
    p.click = tmp.click;
    if(warnings){
        for(const auto& f : missingFiles(p)){
            warnings->push_back("file mancante: " + f.string());
        }
    }
    out = std::move(p);
    return true;
}

std::vector<fs::path> missingFiles(const SongProfile& p)
{
    std::vector<fs::path> v;
    std::error_code ec;
    for(const auto* ps : {&p.backing, &p.multitrack}){
        for(const auto& f : ps->files){
            if(!fs::is_regular_file(f, ec)){
                v.push_back(f);
            }
        }
    }
    if(!p.score.file.empty() && !fs::is_regular_file(p.score.file, ec)){
        v.push_back(p.score.file);
    }
    return v;
}

// --- ProfileStore -------------------------------------------------------------
ProfileStore::ProfileStore(fs::path dir)
    : m_dir(std::move(dir))
{}

fs::path ProfileStore::fileOf(const std::string& name) const
{
    const std::string n = sanitizeSessionName(name) + ".json";
    return m_dir / fs::path(std::u8string(n.begin(), n.end()));
}

std::vector<std::string> ProfileStore::list() const
{
    std::vector<std::string> v;
    std::error_code ec;
    for(fs::directory_iterator it(m_dir, ec), end; !ec && it != end; it.increment(ec)){
        if(it->is_regular_file(ec) && it->path().extension() == ".json"){
            const auto u = it->path().stem().u8string();
            v.emplace_back(u.begin(), u.end());
        }
    }
    std::sort(v.begin(), v.end());
    return v;
}

bool ProfileStore::exists(const std::string& name) const
{
    std::error_code ec;
    return !sanitizeSessionName(name).empty() && fs::is_regular_file(fileOf(name), ec);
}

bool ProfileStore::load(const std::string& name, SongProfile& out, std::string& error,
                        std::vector<std::string>* warnings) const
{
    std::string text;
    if(!readText(fileOf(name), text, error)){
        return false;
    }
    if(!profileFromJson(text, m_dir, out, error, warnings)){
        error = name + ": " + error;
        return false;
    }
    const auto u = fileOf(name).stem().u8string();
    out.name = std::string(u.begin(), u.end());  // il nome è quello del file
    return true;
}

bool ProfileStore::writeFile(const SongProfile& p, const fs::path& file, std::string& error) const
{
    return writeText(file, profileToJson(p, file.parent_path()), error);
}

void ProfileStore::backup(const std::string& name) const
{
    std::error_code ec;
    const auto src = fileOf(name);
    if(!fs::is_regular_file(src, ec)){
        return;
    }
    const auto bdir = m_dir / "Backup";
    fs::create_directories(bdir, ec);
    const std::string base = sanitizeSessionName(name) + "__";
    const std::string fn = base + stamp() + ".json";
    fs::copy_file(src, bdir / fs::path(std::u8string(fn.begin(), fn.end())), fs::copy_options::overwrite_existing, ec);
    auto all = backups(name);
    while(all.size() > kKeepBackups){
        fs::remove(all.front(), ec);
        all.erase(all.begin());
    }
}

std::vector<fs::path> ProfileStore::backups(const std::string& name) const
{
    std::vector<fs::path> v;
    const std::string base = sanitizeSessionName(name) + "__";
    std::error_code ec;
    for(fs::directory_iterator it(m_dir / "Backup", ec), end; !ec && it != end; it.increment(ec)){
        const auto u = it->path().filename().u8string();
        const std::string fn(u.begin(), u.end());
        if(fn.rfind(base, 0) == 0 && fn.size() > base.size() && std::isdigit(static_cast<unsigned char>(fn[base.size()]))){
            v.push_back(it->path());
        }
    }
    std::sort(v.begin(), v.end());  // il nome contiene data e ora: ordine cronologico
    return v;
}

std::string ProfileStore::uniqueName(const std::string& base) const
{
    std::string b = sanitizeSessionName(base);
    if(b.empty()){
        b = "Brano";
    }
    if(!exists(b)){
        return b;
    }
    for(int k = 2;; ++k){
        if(!exists(b + "_" + std::to_string(k))){
            return b + "_" + std::to_string(k);
        }
    }
}

bool ProfileStore::save(const SongProfile& p, std::string& error, bool force)
{
    const std::string name = sanitizeSessionName(p.name);
    if(name.empty()){
        error = "nome del profilo non valido";
        return false;
    }
    if(!force){
        SongProfile disk;
        std::string e;
        if((exists(name) && load(name, disk, e) && disk.locked) || p.locked){
            error = "il profilo " + name + " è bloccato (LOCK): sbloccalo per salvare";
            return false;
        }
    }
    backup(name);
    SongProfile copy = p;
    copy.name = name;
    copy.modified = localTimeIso();
    return writeFile(copy, fileOf(name), error);
}

bool ProfileStore::saveAs(SongProfile& p, const std::string& newName, std::string& error)
{
    const std::string n = sanitizeSessionName(newName);
    if(n.empty()){
        error = "nome del profilo non valido";
        return false;
    }
    if(exists(n)){
        error = "esiste già un profilo chiamato " + n;
        return false;
    }
    SongProfile copy = p;
    copy.name = n;
    copy.locked = false;
    copy.modified = localTimeIso();
    if(!writeFile(copy, fileOf(n), error)){
        return false;
    }
    p = copy;
    return true;
}

bool ProfileStore::duplicate(const std::string& name, const std::string& newName, std::string& error)
{
    SongProfile p;
    if(!load(name, p, error)){
        return false;
    }
    return saveAs(p, newName, error);
}

bool ProfileStore::rename(const std::string& name, const std::string& newName, std::string& error)
{
    SongProfile p;
    if(!load(name, p, error)){
        return false;
    }
    if(p.locked){
        error = "il profilo " + name + " è bloccato (LOCK)";
        return false;
    }
    const std::string n = sanitizeSessionName(newName);
    if(n.empty() || n == sanitizeSessionName(name)){
        error = "nome non valido o uguale al precedente";
        return false;
    }
    if(exists(n)){
        error = "esiste già un profilo chiamato " + n;
        return false;
    }
    p.name = n;
    if(!writeFile(p, fileOf(n), error)){
        return false;
    }
    std::error_code ec;
    fs::remove(fileOf(name), ec);
    return true;
}

bool ProfileStore::remove(const std::string& name, std::string& error)
{
    SongProfile p;
    if(!load(name, p, error)){
        return false;
    }
    if(p.locked){
        error = "il profilo " + name + " è bloccato (LOCK)";
        return false;
    }
    std::error_code ec;
    const auto bdir = m_dir / "Backup";
    fs::create_directories(bdir, ec);
    const std::string fn = sanitizeSessionName(name) + "__eliminato-" + stamp() + ".json";
    fs::rename(fileOf(name), bdir / fs::path(std::u8string(fn.begin(), fn.end())), ec);
    if(ec){
        error = "impossibile eliminare " + name + ": " + ec.message();
        return false;
    }
    return true;
}

bool ProfileStore::setLocked(const std::string& name, bool locked, std::string& error)
{
    SongProfile p;
    if(!load(name, p, error)){
        return false;
    }
    p.locked = locked;
    return save(p, error, true);
}

bool ProfileStore::exportTo(const std::string& name, const fs::path& destDir, fs::path& outDir,
                            std::string& error) const
{
    SongProfile p;
    if(!load(name, p, error)){
        return false;
    }
    const auto miss = missingFiles(p);
    if(!miss.empty()){
        error = "file delle basi mancanti: " + miss.front().string();
        return false;
    }
    std::error_code ec;
    std::string base = sanitizeSessionName(name);
    outDir = destDir / fs::path(std::u8string(base.begin(), base.end()));
    for(int k = 2; fs::exists(outDir, ec); ++k){
        const std::string b = base + "_" + std::to_string(k);
        outDir = destDir / fs::path(std::u8string(b.begin(), b.end()));
    }
    fs::create_directories(outDir, ec);
    if(ec){
        error = "impossibile creare " + outDir.string() + ": " + ec.message();
        return false;
    }
    std::vector<std::string> used;
    if(!copyPlayerFiles(p.backing, outDir / "Audio", used, error)){
        return false;
    }
    if(!copyPlayerFiles(p.multitrack, outDir / "Audio", used, error)){
        return false;
    }
    if(!copyScoreFile(p.score, outDir / "Audio", used, error)){
        return false;
    }
    const std::string fn = base + ".json";
    return writeText(outDir / fs::path(std::u8string(fn.begin(), fn.end())), profileToJson(p, outDir), error);
}

bool ProfileStore::importFrom(const fs::path& file, std::string& nameOut, std::string& error)
{
    std::string text;
    if(!readText(file, text, error)){
        return false;
    }
    SongProfile p;
    if(!profileFromJson(text, file.parent_path(), p, error)){
        return false;
    }
    const auto u = file.stem().u8string();
    nameOut = uniqueName(p.name.empty() ? std::string(u.begin(), u.end()) : p.name);
    const auto miss = missingFiles(p);
    if(!miss.empty()){
        error = "file delle basi mancanti accanto al profilo: " + miss.front().string();
        return false;
    }
    std::vector<std::string> used;
    const auto audio = m_dir / "Audio" / fs::path(std::u8string(nameOut.begin(), nameOut.end()));
    if(!copyPlayerFiles(p.backing, audio, used, error)){
        return false;
    }
    if(!copyPlayerFiles(p.multitrack, audio, used, error)){
        return false;
    }
    if(!copyScoreFile(p.score, audio, used, error)){
        return false;
    }
    p.name = nameOut;
    return writeFile(p, fileOf(nameOut), error);
}

// --- Scalette -----------------------------------------------------------------
std::string setlistToJson(const Setlist& s)
{
    json songs = json::array();
    for(const auto& x : s.songs){
        songs.push_back({{"profile", x}});
    }
    json j = {{"format", "ZoomL8Advanced.Setlist"}, {"version", Setlist::kVersion}, {"name", s.name}, {"songs", songs}};
    return j.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool setlistFromJson(std::string_view text, Setlist& out, std::string& error)
{
    json j = json::parse(text.begin(), text.end(), nullptr, false);
    if(j.is_discarded() || !j.is_object() || textField(j, "format") != "ZoomL8Advanced.Setlist"){
        error = "non è una scaletta";
        return false;
    }
    const int v = intField(j, "version");
    if(v < 1 || v > Setlist::kVersion){
        error = "versione della scaletta non supportata: " + std::to_string(v);
        return false;
    }
    Setlist s;
    s.name = textField(j, "name");
    if(auto it = j.find("songs"); it != j.end() && it->is_array()){
        for(const auto& x : *it){
            if(x.is_object() && x.contains("profile") && x["profile"].is_string()){
                s.songs.push_back(x["profile"].get<std::string>());
            }
            else if(x.is_string()){
                s.songs.push_back(x.get<std::string>());
            }
        }
    }
    out = std::move(s);
    return true;
}

SetlistStore::SetlistStore(fs::path dir)
    : m_dir(std::move(dir))
{}

std::vector<std::string> SetlistStore::list() const
{
    std::vector<std::string> v;
    std::error_code ec;
    for(fs::directory_iterator it(m_dir, ec), end; !ec && it != end; it.increment(ec)){
        if(it->is_regular_file(ec) && it->path().extension() == ".json"){
            const auto u = it->path().stem().u8string();
            v.emplace_back(u.begin(), u.end());
        }
    }
    std::sort(v.begin(), v.end());
    return v;
}

bool SetlistStore::load(const std::string& name, Setlist& out, std::string& error) const
{
    const std::string fn = sanitizeSessionName(name) + ".json";
    std::string text;
    if(!readText(m_dir / fs::path(std::u8string(fn.begin(), fn.end())), text, error)){
        return false;
    }
    if(!setlistFromJson(text, out, error)){
        return false;
    }
    out.name = sanitizeSessionName(name);
    return true;
}

bool SetlistStore::exists(const std::string& name) const
{
    const std::string fn = sanitizeSessionName(name) + ".json";
    std::error_code ec;
    return fs::exists(m_dir / fs::path(std::u8string(fn.begin(), fn.end())), ec);
}

bool SetlistStore::save(const Setlist& s, std::string& error)
{
    const std::string n = sanitizeSessionName(s.name);
    if(n.empty()){
        error = "nome della scaletta non valido";
        return false;
    }
    Setlist copy = s;
    copy.name = n;
    const std::string fn = n + ".json";
    return writeText(m_dir / fs::path(std::u8string(fn.begin(), fn.end())), setlistToJson(copy), error);
}

bool SetlistStore::rename(const std::string& name, const std::string& newName, std::string& error)
{
    Setlist s;
    if(!load(name, s, error)){
        return false;
    }
    const std::string n = sanitizeSessionName(newName);
    std::error_code ec;
    const std::string fn = n + ".json";
    if(n.empty() || fs::exists(m_dir / fs::path(std::u8string(fn.begin(), fn.end())), ec)){
        error = "nome non valido o già usato";
        return false;
    }
    s.name = n;
    if(!save(s, error)){
        return false;
    }
    return remove(name, error);
}

bool SetlistStore::remove(const std::string& name, std::string& error)
{
    const std::string fn = sanitizeSessionName(name) + ".json";
    std::error_code ec;
    if(!fs::remove(m_dir / fs::path(std::u8string(fn.begin(), fn.end())), ec)){
        error = "impossibile eliminare la scaletta " + name;
        return false;
    }
    return true;
}

bool SetlistStore::exportProject(const Setlist& s, const ProfileStore& profiles, const fs::path& destDir,
                                 fs::path& outDir, std::string& error) const
{
    std::error_code ec;
    std::string base = sanitizeSessionName(s.name.empty() ? "Progetto" : s.name);
    outDir = destDir / fs::path(std::u8string(base.begin(), base.end()));
    for(int k = 2; fs::exists(outDir, ec); ++k){
        const std::string b = base + "_" + std::to_string(k);
        outDir = destDir / fs::path(std::u8string(b.begin(), b.end()));
    }
    fs::create_directories(outDir / "Profiles", ec);
    std::vector<std::string> done;
    for(const auto& song : s.songs){
        if(std::find(done.begin(), done.end(), song) != done.end()){
            continue;  // stesso brano due volte
        }
        done.push_back(song);
        fs::path pdir;
        if(!profiles.exportTo(song, outDir / "Profiles", pdir, error)){
            error = song + ": " + error;
            return false;
        }
    }
    const std::string fn = base + ".json";
    return writeText(outDir / fs::path(std::u8string(fn.begin(), fn.end())), setlistToJson(s), error);
}

int setlistNext(const Setlist& s, int current)
{
    if(s.songs.empty()){
        return -1;
    }
    return std::clamp(current + 1, 0, static_cast<int>(s.songs.size()) - 1);
}

int setlistPrevious(const Setlist& s, int current)
{
    if(s.songs.empty()){
        return -1;
    }
    return std::clamp(current - 1, 0, static_cast<int>(s.songs.size()) - 1);
}

}  // namespace zl8
