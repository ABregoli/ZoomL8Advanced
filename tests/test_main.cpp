// ZOOM L-8 ADVANCED - test funzionali del nucleo.
// Nessuna libreria di test esterna: ogni controllo stampa PASS/FAIL e il
// processo esce con codice != 0 se almeno un controllo fallisce (CTest).
//
// Fase 1: configurazione JSON, versioni, correzione valori, cartelle dati.
#include "AudioApp.h"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++g_checks;                                                                 \
        if (!(cond)) {                                                              \
            ++g_failures;                                                           \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; \
        }                                                                           \
    } while (0)

static void testDefaults() {
    zl8::AppConfig cfg;
    CHECK(cfg.version == zl8::kConfigVersion);
    CHECK(cfg.audio.sampleRate == 48000);
    CHECK(cfg.audio.demoMode);
    CHECK(zl8::sanitizeConfig(cfg).empty());
}

static void testRoundTrip() {
    zl8::AppConfig cfg;
    cfg.audio.api = "asio";
    cfg.audio.inputDevice = "ZOOM L-8";
    cfg.audio.sampleRate = 44100;
    cfg.audio.bufferFrames = 128;
    cfg.audio.demoMode = false;
    cfg.paths.profiles = "MieiProfili";
    cfg.ui.startScreen = "LIVE";

    zl8::AppConfig back;
    auto r = zl8::parseConfig(zl8::configToJson(cfg), back);
    CHECK(r.ok);
    CHECK(r.warnings.empty());
    CHECK(back.audio.api == "asio");
    CHECK(back.audio.inputDevice == "ZOOM L-8");
    CHECK(back.audio.sampleRate == 44100);
    CHECK(back.audio.bufferFrames == 128);
    CHECK(!back.audio.demoMode);
    CHECK(back.paths.profiles == "MieiProfili");
    CHECK(back.ui.startScreen == "LIVE");
}

static void testVersioning() {
    zl8::AppConfig cfg;
    CHECK(!zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":99})", cfg).ok);
    CHECK(!zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config"})", cfg).ok);
    CHECK(!zl8::parseConfig(R"({"format":"Altro","version":1})", cfg).ok);
    CHECK(!zl8::parseConfig("{ non json", cfg).ok);
    CHECK(!zl8::parseConfig("[1,2,3]", cfg).ok);
    // Campi mancanti: valori predefiniti, nessun errore.
    auto r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1})", cfg);
    CHECK(r.ok);
    CHECK(cfg.audio.bufferFrames == 256);
}

static void testSanitize() {
    zl8::AppConfig cfg;
    auto r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,
        "audio":{"api":"boh","sampleRate":22050,"bufferFrames":300,"demoMode":"si"},
        "ui":{"width":100,"height":100}})", cfg);
    CHECK(r.ok);
    CHECK(r.warnings.size() == 5); // tipo demoMode, api, sampleRate, buffer, ui
    CHECK(cfg.audio.api == "auto");
    CHECK(cfg.audio.sampleRate == 48000);
    CHECK(cfg.audio.bufferFrames == 512);
    CHECK(cfg.audio.demoMode); // tipo errato -> predefinito
    CHECK(cfg.ui.width == 1920);

    zl8::AppConfig big;
    big.audio.bufferFrames = 100000;
    zl8::sanitizeConfig(big);
    CHECK(big.audio.bufferFrames == zl8::kMaxBufferFrames);
}

static void testFilesAndPaths() {
    const fs::path tmp = fs::temp_directory_path() / "zl8_test_paths";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp / "config");

    zl8::AppConfig def;
    def.audio.bufferFrames = 64;
    std::string err;
    CHECK(zl8::saveConfig(tmp / "config" / "default.json", def, err));
    CHECK(zl8::findDataRoot(tmp / "ZoomL8Advanced") == tmp);

    zl8::AppPaths paths;
    CHECK(zl8::prepareAppPaths(tmp, def, paths, err));
    CHECK(fs::is_directory(tmp / "Profiles"));
    CHECK(fs::is_directory(tmp / "Setlists"));
    CHECK(fs::is_directory(tmp / "Recordings"));

    // Senza user.json si usa default.json.
    zl8::AppConfig eff;
    CHECK(zl8::loadEffectiveConfig(paths, eff).ok);
    CHECK(eff.audio.bufferFrames == 64);

    // user.json valido ha la precedenza.
    zl8::AppConfig user;
    user.audio.bufferFrames = 1024;
    CHECK(zl8::saveConfig(paths.userConfig, user, err));
    CHECK(zl8::loadEffectiveConfig(paths, eff).ok);
    CHECK(eff.audio.bufferFrames == 1024);
    CHECK(!fs::exists(fs::path(paths.userConfig).concat(".tmp")));

    // user.json corrotto: ripiego su default.json con avviso.
    { std::ofstream(paths.userConfig) << "{ rotto"; }
    auto r = zl8::loadEffectiveConfig(paths, eff);
    CHECK(r.ok);
    CHECK(!r.warnings.empty());
    CHECK(eff.audio.bufferFrames == 64);

    // Nessun file: valori interni.
    fs::remove(paths.userConfig, ec);
    fs::remove(paths.defaultConfig, ec);
    r = zl8::loadEffectiveConfig(paths, eff);
    CHECK(r.ok);
    CHECK(eff.audio.bufferFrames == 256);

    fs::remove_all(tmp, ec);
}

int main(int argc, char** argv) {
    if (argc == 3 && !std::strcmp(argv[1], "--check-config")) {
        zl8::AppConfig cfg;
        auto r = zl8::loadConfig(argv[2], cfg);
        for (const auto& w : r.warnings) std::cerr << "avviso: " << w << "\n";
        if (!r.ok) std::cerr << "errore: " << r.error << "\n";
        const bool ok = r.ok && r.warnings.empty();
        std::cout << (ok ? "PASS" : "FAIL") << " " << argv[2] << "\n";
        return ok ? 0 : 1;
    }

    testDefaults();
    testRoundTrip();
    testVersioning();
    testSanitize();
    testFilesAndPaths();

    std::cout << (g_checks - g_failures) << "/" << g_checks << " controlli superati\n";
    return g_failures == 0 ? 0 : 1;
}
