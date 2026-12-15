// ZOOM L-8 ADVANCED - test funzionali del nucleo.
// Nessuna libreria di test esterna: ogni controllo stampa PASS/FAIL e il
// processo esce con codice != 0 se almeno un controllo fallisce (CTest).
//
// Fase 1: configurazione JSON, versioni, correzione valori, cartelle dati.
// Fase 2: ring buffer lock-free, riconoscimento L-8, limiter, meter, tono di
//         prova, misura di latenza, assenza di allocazioni nel callback,
//         motore in modalità DEMO.
// Fase 3: scala del fader, legge di pan, modello del mixer (mute, solo,
//         Master, JSON), TripleBuffer, mixing nel motore, rampe anti-click.
// Fase 4: FFT con finestra di Hann (livello e frequenza di sinusoidi note),
//         frequenze dominanti, analizzatore (media, peak hold, attivazione,
//         cambio FFT, thread), analisi degli ingressi nel motore.
// Fase 5: filtri biquad (risposta in frequenza), EQ con parametri inseguiti
//         senza click, bus monitor (indipendenza dal Master, solo/mute/mono,
//         avviso di anello, JSON v2 e v1, preset), mixing e EQ nel motore.
// Fase 6: rilevamento del Larsen (Larsen simulato trovato, accordi e note che
//         si spengono esclusi), notch suggeriti e automatici con i loro limiti.
// Fase 7: registrazione WAV (16/24/32 bit e float riletti campione per
//         campione), sincronizzazione fra tracce, pausa, coda piena, sessioni,
//         assenza di allocazioni nel callback con il registratore attivo.
#include "AudioApp.h"

#include <dr_wav.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <new>
#include <stdexcept>
#include <thread>
#include <vector>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

// kPi non è standard (MSVC lo definisce solo con _USE_MATH_DEFINES).
constexpr double kPi = 3.14159265358979323846;

// --- Conteggio delle allocazioni (per verificare il callback real-time) ----
static std::atomic<bool> g_countAllocs{false};
static std::atomic<long> g_allocs{0};

// Sostituisce tutte le forme di new/delete (semplici, array, allineate) in
// modo coerente, così anche gli strumenti come AddressSanitizer non segnalano
// accoppiamenti errati.
static void* countedAlloc(std::size_t n, std::size_t align) {
    if (g_countAllocs.load(std::memory_order_relaxed)) g_allocs.fetch_add(1);
    if (n == 0) n = 1;
    void* p = nullptr;
    if (align <= alignof(std::max_align_t)) {
        p = std::malloc(n);
    } else {
#if defined(_MSC_VER)
        p = _aligned_malloc(n, align);
#else
        n = (n + align - 1) / align * align;
        p = std::aligned_alloc(align, n);
#endif
    }
    if (!p) throw std::bad_alloc();
    return p;
}
static void countedFree(void* p, std::size_t align) noexcept {
#if defined(_MSC_VER)
    if (align > alignof(std::max_align_t)) { _aligned_free(p); return; }
#else
    (void)align;
#endif
    std::free(p);
}
void* operator new(std::size_t n) { return countedAlloc(n, 0); }
void* operator new[](std::size_t n) { return countedAlloc(n, 0); }
void* operator new(std::size_t n, std::align_val_t a) { return countedAlloc(n, static_cast<std::size_t>(a)); }
void* operator new[](std::size_t n, std::align_val_t a) { return countedAlloc(n, static_cast<std::size_t>(a)); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    try { return countedAlloc(n, 0); } catch (...) { return nullptr; }
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {
    try { return countedAlloc(n, 0); } catch (...) { return nullptr; }
}
void operator delete(void* p, const std::nothrow_t&) noexcept { countedFree(p, 0); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { countedFree(p, 0); }
void operator delete(void* p) noexcept { countedFree(p, 0); }
void operator delete[](void* p) noexcept { countedFree(p, 0); }
void operator delete(void* p, std::size_t) noexcept { countedFree(p, 0); }
void operator delete[](void* p, std::size_t) noexcept { countedFree(p, 0); }
void operator delete(void* p, std::align_val_t a) noexcept { countedFree(p, static_cast<std::size_t>(a)); }
void operator delete[](void* p, std::align_val_t a) noexcept { countedFree(p, static_cast<std::size_t>(a)); }
void operator delete(void* p, std::size_t, std::align_val_t a) noexcept { countedFree(p, static_cast<std::size_t>(a)); }
void operator delete[](void* p, std::size_t, std::align_val_t a) noexcept { countedFree(p, static_cast<std::size_t>(a)); }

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
    // Secondo salvataggio sopra un file esistente (rename con sostituzione).
    user.audio.bufferFrames = 512;
    CHECK(zl8::saveConfig(paths.userConfig, user, err));
    CHECK(zl8::loadEffectiveConfig(paths, eff).ok);
    CHECK(eff.audio.bufferFrames == 512);
    user.audio.bufferFrames = 1024;
    CHECK(zl8::saveConfig(paths.userConfig, user, err));
    CHECK(zl8::loadEffectiveConfig(paths, eff).ok);
    CHECK(eff.audio.bufferFrames == 1024);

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


// =========================== FASE 2 ======================================

static void testSpscRing() {
    bool threw = false;
    try {
        zl8::SpscRing<char> huge(static_cast<size_t>(-1));
    } catch (const std::length_error&) {
        threw = true;
    }
    CHECK(threw); // capacità impossibile: errore, non un ciclo infinito
    zl8::SpscRing<int> r(5);
    CHECK(r.capacity() >= 5);
    int in[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    CHECK(r.push(in, 3) == 3);
    int out[8] = {};
    CHECK(r.pop(out, 2) == 2);
    CHECK(out[0] == 1 && out[1] == 2);
    // Riempimento oltre il limite e avvolgimento.
    const size_t pushed = r.push(in, 8);
    CHECK(pushed == r.capacity() - 1);
    CHECK(r.writeAvailable() == 0);
    CHECK(r.pop(out, 8) == pushed + 1);
    CHECK(out[0] == 3 && out[1] == 1);

    // Produttore e consumatore su thread diversi: ordine preservato.
    zl8::SpscRing<int> q(1024);
    constexpr int N = 200000;
    std::thread prod([&] {
        int v = 0;
        while (v < N) {
            int chunk[64];
            int k = 0;
            for (; k < 64 && v + k < N; ++k) chunk[k] = v + k;
            v += static_cast<int>(q.push(chunk, static_cast<size_t>(k)));
        }
    });
    int expected = 0;
    bool ordered = true;
    while (expected < N) {
        int buf[100];
        const size_t n = q.pop(buf, 100);
        for (size_t i = 0; i < n; ++i) {
            if (buf[i] != expected) ordered = false; // nessun corto circuito: expected avanza sempre
            ++expected;
        }
    }
    prod.join();
    CHECK(ordered);
}

static void testDeviceRecognition() {
    using D = zl8::ZoomL8Device;
    CHECK(D::looksLikeZoomL8("ZOOM L-8"));
    CHECK(D::looksLikeZoomL8("ZOOM L-8 ASIO Driver"));
    CHECK(D::looksLikeZoomL8("LiveTrak L-8: USB Audio (hw:2,0)"));
    CHECK(D::looksLikeZoomL8("Zoom L8"));
    CHECK(!D::looksLikeZoomL8("Focusrite USB ASIO"));
    CHECK(!D::looksLikeZoomL8("ZOOM H6"));
    CHECK(!D::looksLikeZoomL8("Realtek High Definition Audio"));
    CHECK(!D::looksLikeZoomL8("Vol-8 Mixer"));            // "l-8" dentro un'altra parola
    CHECK(!D::looksLikeZoomL8("ZOOM L-80"));
    CHECK(!D::looksLikeZoomL8("Model L8"));               // "L8" senza Zoom/LiveTrak
    CHECK(D::looksLikeZoomL8("Ingresso (L-8)"));

    std::vector<zl8::AudioDeviceInfo> devs(3);
    devs[0].name = "Realtek"; devs[0].inputs = 2; devs[0].outputs = 2; devs[0].defaultInput = true; devs[0].defaultOutput = true;
    devs[1].name = "ZOOM L-8"; devs[1].inputs = 12; devs[1].outputs = 4; devs[1].isZoomL8 = true;
    devs[2].name = "Solo uscita"; devs[2].outputs = 8;
    auto l8 = D::findZoomL8(devs);
    CHECK(l8 && l8->name == "ZOOM L-8");
    auto def = D::findByName(devs, "", true);
    CHECK(def && def->name == "Realtek");
    auto part = D::findByName(devs, "zoom", true);
    CHECK(part && part->name == "ZOOM L-8");
    CHECK(!D::findByName(devs, "Solo uscita", true));     // nessun ingresso
    CHECK(D::findByName(devs, "Solo uscita", false).has_value());
    {
        // Ricerca parziale per parola intera: "L-8" non trova "USB L-80 Interface".
        std::vector<zl8::AudioDeviceInfo> d2(2);
        d2[0].name = "USB L-80 Interface"; d2[0].inputs = 2; d2[0].outputs = 2;
        d2[1].name = "ZOOM L-8 ASIO"; d2[1].inputs = 12; d2[1].outputs = 4;
        auto f = D::findByName(d2, "L-8", true);
        CHECK(f && f->name == "ZOOM L-8 ASIO");
        CHECK(!D::findByName(d2, "L-", true));
    }
    devs[1].isZoomL8 = false;
    CHECK(!D::findZoomL8(devs));

    CHECK(D::inputChannelName(0, true) == "MASTER L");
    CHECK(D::inputChannelName(2, true) == "CH1");
    CHECK(D::inputChannelName(11, true) == "CH8 R");
    CHECK(D::inputChannelName(12, true) == "In 13");
    CHECK(D::inputChannelName(0, false) == "In 1");
    CHECK(D::outputChannelName(0, true) == "USB1 > CH7 L");
    CHECK(D::outputChannelName(3, false) == "Out 4");
    CHECK(!D::compiledApis().empty());
}

static void testLimiter() {
    zl8::OutputLimiter lim;
    lim.prepare(48000, -0.3f);
    const float ceiling = std::pow(10.0f, -0.3f / 20.0f);
    std::vector<float> a(4800), b(4800);
    for (size_t i = 0; i < a.size(); ++i) {
        a[i] = 4.0f * std::sin(0.05f * static_cast<float>(i));
        b[i] = (i == 100) ? 1e9f : 0.1f;
    }
    b[200] = std::nanf("");
    float* ch[2] = {a.data(), b.data()};
    lim.process(ch, 2, 4800);
    bool within = true;
    for (size_t i = 0; i < a.size(); ++i)
        within = within && std::fabs(a[i]) <= ceiling + 1e-6f && std::fabs(b[i]) <= ceiling + 1e-6f && b[i] == b[i];
    CHECK(within);
    CHECK(lim.lastReductionDb() < -6.0f);

    // Segnale sotto il tetto: invariato (dopo il rilascio completo).
    zl8::OutputLimiter quiet;
    quiet.prepare(48000);
    std::vector<float> q(480, 0.5f);
    float* qp[1] = {q.data()};
    quiet.process(qp, 1, 480);
    CHECK(std::fabs(q[479] - 0.5f) < 1e-6f);
}

// Esegue il motore offline con un loopback a ritardo noto (uscita 0 -> ingresso 0).
struct OfflineRig {
    zl8::AudioEngine e;
    unsigned nIn = 12, nOut = 4, frames = 256;
    std::vector<float> in, out, delayLine;
    size_t delay = 0, pos = 0;
    OfflineRig(size_t loopDelay) : delay(loopDelay) {
        e.prepare(48000, 4096, nIn, nOut);
        in.assign(nIn * frames, 0.0f);
        out.assign(nOut * frames, 0.0f);
        delayLine.assign(loopDelay + 1, 0.0f);
    }
    // sig(ch, frameIndex) genera l'ingresso; l'uscita 0 rientra su in 0 con ritardo.
    template <typename F>
    void run(unsigned blocks, F sig) {
        for (unsigned b = 0; b < blocks; ++b) {
            for (unsigned c = 0; c < nIn; ++c)
                for (unsigned i = 0; i < frames; ++i) in[c * frames + i] = sig(c, pos + i);
            if (delay) {
                // Il ritardo è applicato campione per campione al blocco
                // precedente: inserisce l'uscita già prodotta nella linea.
                for (unsigned i = 0; i < frames; ++i) {
                    const size_t idx = (pos + i) % delayLine.size();
                    in[i] += delayLine[idx];
                }
            }
            e.process(in.data(), out.data(), frames, false, false);
            if (delay) {
                for (unsigned i = 0; i < frames; ++i) {
                    const size_t idx = (pos + i + delay) % delayLine.size();
                    delayLine[idx] = out[i];
                }
            }
            pos += frames;
        }
    }
};

static void testMetersAndTone() {
    OfflineRig rig(0);
    const double w = 6.283185307179586 * 1000.0 / 48000.0;
    rig.run(200, [&](unsigned c, size_t n) { return c == 2 ? 0.5f * static_cast<float>(std::sin(w * n)) : 0.0f; });
    auto m = rig.e.readInputMeter(2);
    CHECK(std::fabs(m.peak - 0.5f) < 0.01f);
    CHECK(std::fabs(m.rms - 0.35355f) < 0.01f);
    CHECK(!m.clip);
    CHECK(rig.e.readInputMeter(3).peak == 0.0f);
    CHECK(rig.e.readInputMeter(2).peak == 0.0f); // il picco si azzera alla lettura

    rig.run(2, [&](unsigned c, size_t) { return c == 5 ? 1.0f : 0.0f; });
    CHECK(rig.e.readInputMeter(5).clip);
    rig.e.resetClips();
    CHECK(!rig.e.readInputMeter(5).clip);

    rig.e.setTestTone(1, 1000.0f, -20.0f);
    rig.run(200, [](unsigned, size_t) { return 0.0f; });
    auto o = rig.e.readOutputMeter(1);
    CHECK(std::fabs(o.peak - 0.1f) < 0.005f);
    CHECK(std::fabs(o.rms - 0.0707f) < 0.004f);
    CHECK(rig.e.readOutputMeter(0).peak == 0.0f);
    rig.e.setTestTone(-1, 1000.0f, -20.0f);
}

static void testLatencyMeasurement() {
    // Loopback offline con ritardo noto: la misura deve restituirlo esatto.
    for (size_t delay : {256u, 300u, 1000u, 4000u}) {
        OfflineRig rig(delay);
        std::string err;
        CHECK(rig.e.startLatencyMeasurement(0, 0, err));
        double ms = 0;
        unsigned frames = 0;
        auto ls = zl8::AudioEngine::LatencyState::Running;
        for (int b = 0; b < 400 && ls == zl8::AudioEngine::LatencyState::Running; ++b) {
            rig.run(1, [](unsigned c, size_t n) { return c == 3 ? 0.3f * static_cast<float>(std::sin(0.02 * n)) : 0.0f; });
            ls = rig.e.pollLatency(ms, frames);
        }
        CHECK(ls == zl8::AudioEngine::LatencyState::Done);
        CHECK(frames == delay);
        CHECK(std::fabs(ms - 1000.0 * delay / 48000.0) < 1e-6);
    }
    // Seconda misura avviata subito dopo la lettura del risultato, senza callback
    // in mezzo: deve rifare la fase del rumore e durare quanto la prima.
    {
        OfflineRig rig(300);
        std::string err;
        int buffers[2] = {0, 0};
        unsigned got[2] = {0, 0};
        for (int k = 0; k < 2; ++k) {
            CHECK(rig.e.startLatencyMeasurement(0, 0, err));
            double ms = 0;
            auto ls = zl8::AudioEngine::LatencyState::Running;
            while (buffers[k] < 400 && ls == zl8::AudioEngine::LatencyState::Running) {
                rig.run(1, [](unsigned, size_t) { return 0.0f; });
                ++buffers[k];
                ls = rig.e.pollLatency(ms, got[k]);
            }
            CHECK(ls == zl8::AudioEngine::LatencyState::Done);
        }
        CHECK(got[0] == 300 && got[1] == 300);
        CHECK(std::abs(buffers[0] - buffers[1]) <= 1);
    }
    // Ingresso rumoroso durante la misura del rumore: TooNoisy, mai un timeout.
    {
        OfflineRig noisy(300);
        std::string e;
        CHECK(noisy.e.startLatencyMeasurement(0, 4, e));
        double lms = 0;
        unsigned lfr = 0;
        auto st = zl8::AudioEngine::LatencyState::Running;
        for (int b = 0; b < 100 && st == zl8::AudioEngine::LatencyState::Running; ++b) {
            noisy.run(1, [](unsigned c, size_t n) { return c == 4 ? 0.9f * static_cast<float>(std::sin(0.05 * n)) : 0.0f; });
            st = noisy.e.pollLatency(lms, lfr);
        }
        CHECK(st == zl8::AudioEngine::LatencyState::TooNoisy);
    }
    // Nessun ritorno: timeout.
    OfflineRig rig(0);
    std::string err;
    CHECK(rig.e.startLatencyMeasurement(0, 0, err));
    CHECK(!rig.e.startLatencyMeasurement(0, 0, err)); // già in corso
    double ms = 0;
    unsigned frames = 0;
    auto ls = zl8::AudioEngine::LatencyState::Running;
    for (int b = 0; b < 600 && ls == zl8::AudioEngine::LatencyState::Running; ++b) {
        rig.run(1, [](unsigned, size_t) { return 0.0f; });
        ls = rig.e.pollLatency(ms, frames);
    }
    CHECK(ls == zl8::AudioEngine::LatencyState::TimedOut);
    CHECK(!rig.e.startLatencyMeasurement(9, 0, err)); // uscita inesistente
    {
        // Avvio hardware fallito (dispositivo inesistente): nessuna misura accettata.
        zl8::AudioEngine hw;
        hw.prepare(48000, 512, 2, 2); // canali rimasti da una preparazione precedente
        zl8::AudioSettings hs;
        hs.demoMode = false;
        hs.api = "auto";
        hs.inputDevice = hs.outputDevice = "ZL8-dispositivo-inesistente-xyz";
        std::string herr;
        CHECK(!hw.start(hs, herr));
        CHECK(!hw.startLatencyMeasurement(0, 0, herr));
    }
}

// Accesso alla misura senza stream: un motore DEMO reale.
static void testDemoEngine() {
    {
        // Frequenza o buffer impossibili: rifiutati senza far partire la DEMO.
        zl8::AudioEngine bad;
        zl8::AudioSettings b;
        std::string berr;
        b.sampleRate = 0;
        CHECK(!bad.start(b, berr) && !berr.empty() && !bad.isActive());
        b.sampleRate = 48000;
        b.bufferFrames = 30000;
        CHECK(!bad.start(b, berr) && !bad.isActive());
        b.bufferFrames = 0;
        CHECK(!bad.start(b, berr));
        CHECK(!bad.analyzer().threadRunning()); // nessun thread lasciato attivo
    }
    zl8::AudioEngine e;
    zl8::AudioSettings s;
    s.demoMode = true;
    s.bufferFrames = 128;
    std::string err;
    CHECK(e.start(s, err));
    CHECK(e.isActive());
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    auto st = e.status();
    CHECK(st.state == zl8::EngineState::Demo);
    CHECK(st.inputs == 12 && st.outputs == 4);
    CHECK(st.callbacks > 20);
    CHECK(e.inputChannelName(0) == "MASTER L");
    CHECK(e.readInputMeter(2).peak > 0.01f);

    // Latenza con il loopback virtuale della DEMO: esattamente 1 buffer.
    CHECK(e.startLatencyMeasurement(0, 0, err));
    double ms = 0;
    unsigned frames = 0;
    auto ls = zl8::AudioEngine::LatencyState::Running;
    for (int i = 0; i < 300 && ls == zl8::AudioEngine::LatencyState::Running; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ls = e.pollLatency(ms, frames);
    }
    CHECK(ls == zl8::AudioEngine::LatencyState::Done);
    CHECK(frames == 128);

    // Ingresso troppo rumoroso (CH1 della DEMO è una sinusoide forte).
    CHECK(e.startLatencyMeasurement(0, 2, err));
    ls = zl8::AudioEngine::LatencyState::Running;
    for (int i = 0; i < 300 && ls == zl8::AudioEngine::LatencyState::Running; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ls = e.pollLatency(ms, frames);
    }
    CHECK(ls == zl8::AudioEngine::LatencyState::TooNoisy);

    e.stop();
    CHECK(e.status().state == zl8::EngineState::Stopped);
    CHECK(!e.isActive());
    // Riavvio dopo stop.
    CHECK(e.start(s, err));
    e.stop();
}


// =========================== FASE 3 ======================================

static void testGainsAndPan() {
    CHECK(zl8::dbToGain(0.0f) == 1.0f);
    CHECK(std::fabs(zl8::dbToGain(-6.0206f) - 0.5f) < 1e-4f);
    CHECK(zl8::dbToGain(zl8::kFaderMinDb) == 0.0f);
    CHECK(std::fabs(zl8::gainToDb(0.5f) + 6.0206f) < 1e-3f);
    CHECK(zl8::gainToDb(0.0f) == zl8::kFaderMinDb);

    float l = 0, r = 0;
    zl8::panGains(0.0f, l, r);
    CHECK(std::fabs(l - 0.70711f) < 1e-4f && std::fabs(r - 0.70711f) < 1e-4f);
    zl8::panGains(-1.0f, l, r);
    CHECK(std::fabs(l - 1.0f) < 1e-6f && std::fabs(r) < 1e-6f);
    zl8::panGains(1.0f, l, r);
    CHECK(std::fabs(l) < 1e-6f && std::fabs(r - 1.0f) < 1e-6f);
    zl8::panGains(5.0f, l, r); // fuori range: limitato
    CHECK(std::fabs(r - 1.0f) < 1e-6f);
    bool constantPower = true;
    for (float p = -1.0f; p <= 1.0f; p += 0.1f) {
        zl8::panGains(p, l, r);
        constantPower = constantPower && std::fabs(l * l + r * r - 1.0f) < 1e-5f;
    }
    CHECK(constantPower);

    // Scala del fader.
    CHECK(zl8::faderPosToDb(0.0f) == zl8::kFaderMinDb);
    CHECK(zl8::faderPosToDb(1.0f) == zl8::kFaderMaxDb);
    CHECK(std::fabs(zl8::faderPosToDb(0.76f)) < 1e-4f);
    CHECK(zl8::faderDbToPos(zl8::kFaderMinDb) == 0.0f);
    CHECK(zl8::faderDbToPos(50.0f) == 1.0f);
    CHECK(std::fabs(zl8::faderDbToPos(zl8::faderPosToDb(1.0f)) - 1.0f) < 1e-6f);
    CHECK(std::fabs(zl8::faderDbToPos(zl8::kFaderMaxDb) - 1.0f) < 1e-6f);
    bool roundTrip = true, monotonic = true;
    float prev = -1000.0f;
    for (float p = 0.01f; p <= 1.0f; p += 0.01f) {
        const float db = zl8::faderPosToDb(p);
        roundTrip = roundTrip && std::fabs(zl8::faderDbToPos(db) - p) < 1e-4f;
        monotonic = monotonic && db > prev;
        prev = db;
    }
    CHECK(roundTrip);
    CHECK(monotonic);
}

static void testMixerModel() {
    std::vector<std::string> names;
    for (unsigned i = 0; i < 12; ++i) names.push_back(zl8::ZoomL8Device::inputChannelName(i, true));
    zl8::MixerModel m;
    m.setChannels(names, true);
    CHECK(m.size() == 12);
    CHECK(m.channel(0).mute && m.channel(1).mute);      // MASTER L/R: protezione dall'anello
    CHECK(!m.channel(2).mute);
    CHECK(m.channel(8).pan == -1.0f && m.channel(9).pan == 1.0f);
    CHECK(m.channel(2).name == "CH1");

    auto s = m.snapshot();
    CHECK(s.channels == 12);
    CHECK(s.gainL[0] == 0.0f && s.gainR[0] == 0.0f);    // in mute
    CHECK(std::fabs(s.gainL[2] - 0.70711f) < 1e-4f);    // 0 dB, centro
    CHECK(s.outLeft == 0 && s.outRight == 1);

    m.channel(3).faderDb = -6.0206f;
    m.channel(3).pan = -1.0f;
    s = m.snapshot();
    CHECK(std::fabs(s.gainL[3] - 0.5f) < 1e-4f && s.gainR[3] < 1e-6f);

    // SOLO: suonano solo i canali in solo (e non in mute).
    m.channel(4).solo = true;
    CHECK(m.anySolo());
    CHECK(m.audible(4) && !m.audible(2));
    s = m.snapshot();
    CHECK(s.gainL[2] == 0.0f && s.gainL[4] > 0.0f);
    m.channel(4).mute = true;
    CHECK(!m.audible(4));
    m.channel(4).mute = false;
    m.channel(4).solo = false;
    CHECK(m.audible(2));

    m.master().faderDb = -6.0206f;
    CHECK(std::fabs(m.snapshot().masterGain - 0.5f) < 1e-4f);
    m.master().mute = true;
    CHECK(m.snapshot().masterGain == 0.0f);
    m.master().mute = false;

    // Cambio dispositivo: le impostazioni dei canali esistenti restano.
    m.setChannels(std::vector<std::string>(16, "x"), false);
    CHECK(m.size() == 16 && m.channel(3).faderDb < -6.0f && m.channel(15).name == "x");
    m.setChannels(names, true);
    CHECK(m.size() == 12);

    // JSON andata e ritorno.
    m.channel(5).name = "Voce";
    m.channel(5).solo = true;
    m.master().outLeft = 2;
    m.master().outRight = -1;
    zl8::MixerModel back;
    back.setChannels(names, false);
    std::string err;
    CHECK(back.fromJson(m.toJson(), err));
    CHECK(back.channel(5).name == "Voce" && back.channel(5).solo);
    CHECK(std::fabs(back.channel(3).faderDb - m.channel(3).faderDb) < 1e-4f);
    CHECK(back.channel(0).mute);
    CHECK(back.master().outLeft == 2 && back.master().outRight == -1);
    CHECK(!back.fromJson("{rotto", err));
    CHECK(!back.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":9})", err));
    CHECK(!back.fromJson(R"({"format":"Altro","version":1})", err));
    CHECK(back.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":1,"channels":[{"faderDb":99,"pan":-7}]})", err));
    CHECK(back.channel(0).faderDb == zl8::kFaderMaxDb && back.channel(0).pan == -1.0f);

    // Intestazioni con il tipo sbagliato: errore, nessuna eccezione.
    CHECK(!back.fromJson(R"({"format":5,"version":1})", err));
    CHECK(!back.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":"1"})", err));
    zl8::AppConfig cfg;
    CHECK(!zl8::parseConfig(R"({"format":7,"version":1})", cfg).ok);
    CHECK(!zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":"1"})", cfg).ok);

    // Un valore errato in un canale: errore e modello invariato.
    const float before = back.channel(1).faderDb;
    CHECK(!back.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":1,
        "channels":[{"faderDb":-3},{"faderDb":"alto"}]})", err));
    CHECK(back.channel(0).faderDb == zl8::kFaderMaxDb && back.channel(1).faderDb == before);

    // Canali in più nel file (altro dispositivo): non usati, ma conservati nel
    // file e ripristinati con un dispositivo più grande.
    zl8::MixerModel small;
    small.setChannels({"a", "b"}, false);
    zl8::MixerModel big;
    big.setChannels(std::vector<std::string>(8, "z"), false);
    big.channel(6).faderDb = -17.0f;
    big.channel(6).name = "Tastiera";
    CHECK(small.fromJson(big.toJson(), err));
    CHECK(small.size() == 2 && small.channel(0).name == "z");
    {
        zl8::MixerModel again;
        again.setChannels(std::vector<std::string>(8, "n"), false);
        CHECK(again.fromJson(small.toJson(), err)); // il file riscritto ha ancora 8 canali
        CHECK(again.channel(6).faderDb == -17.0f && again.channel(6).name == "Tastiera");
        zl8::MixerModel grow = small;
        grow.setChannels(std::vector<std::string>(8, "n"), false);
        CHECK(grow.channel(6).faderDb == -17.0f && grow.channel(7).name == "z");
        grow.setChannels({"a"}, false);               // ridotto e poi di nuovo grande
        grow.setChannels(std::vector<std::string>(8, "n"), false);
        CHECK(grow.channel(6).name == "Tastiera" && grow.channel(1).name == "z");
    }

    // Uscite del Master salvate per un dispositivo con più uscite.
    small.master().outLeft = 5;
    small.master().outRight = 6;
    small.fitOutputs(4);
    CHECK(small.master().outLeft == 0 && small.master().outRight == 1);
    small.master().outLeft = 3;
    small.master().outRight = -1;
    small.fitOutputs(4);
    CHECK(small.master().outLeft == 3 && small.master().outRight == -1);
    small.master().outLeft = 2;
    small.master().outRight = 3;
    small.fitOutputs(0);
    CHECK(small.master().outLeft == -1 && small.master().outRight == -1);
    // Le uscite tornano: il Master si ricollega a quelle scelte.
    small.fitOutputs(4);
    CHECK(small.master().outLeft == 2 && small.master().outRight == 3);
    // Cambio manuale mentre l'uscita voluta manca: vale la scelta manuale.
    small.fitOutputs(2);
    CHECK(small.master().outLeft == 0 && small.master().outRight == 1);
    small.master().outLeft = 1;
    small.fitOutputs(4);
    CHECK(small.master().outLeft == 1 && small.master().outRight == 3);
}

static void testTripleBuffer() {
    zl8::TripleBuffer<int> tb;
    int v = -1;
    CHECK(!tb.read(v));
    tb.write(1);
    tb.write(2);
    CHECK(tb.read(v) && v == 2);   // sempre l'ultimo valore
    CHECK(!tb.read(v));
    tb.write(3);
    CHECK(tb.read(v) && v == 3);

    struct Pair { long a = 0, b = 0; };
    zl8::TripleBuffer<Pair> pb;
    std::atomic<bool> done{false};
    std::thread writer([&] {
        for (long i = 1; i <= 200000; ++i) pb.write(Pair{i, i * 2});
        done = true;
    });
    bool consistent = true, monotonic = true;
    long last = 0;
    Pair p;
    while (!done) {
        if (pb.read(p)) {
            consistent = consistent && p.b == p.a * 2;
            monotonic = monotonic && p.a > last;
            last = p.a;
        }
    }
    writer.join();
    if (pb.read(p)) last = p.a;
    CHECK(consistent);
    CHECK(monotonic);
    CHECK(last == 200000);
}

static void testEngineMixing() {
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), false);
    for (size_t i = 0; i < 12; ++i) m.channel(i).mute = (i != 2);
    OfflineRig rig(0);
    rig.e.setMixer(m.snapshot());
    rig.run(10, [](unsigned c, size_t) { return c == 2 ? 0.5f : 0.0f; });
    // 0 dB, pan al centro: 0,5 x 0,7071 su entrambe le uscite del Master.
    CHECK(std::fabs(rig.out[100] - 0.35355f) < 1e-4f);
    CHECK(std::fabs(rig.out[256 + 100] - 0.35355f) < 1e-4f);
    CHECK(std::fabs(rig.out[2 * 256 + 100]) < 1e-6f);  // uscite 3-4: nulla
    auto mm = rig.e.readMasterMeter(0);
    CHECK(std::fabs(mm.peak - 0.35355f) < 1e-3f);

    // Pan tutto a destra e fader -6 dB.
    m.channel(2).pan = 1.0f;
    m.channel(2).faderDb = -6.0206f;
    rig.e.setMixer(m.snapshot());
    rig.run(10, [](unsigned c, size_t) { return c == 2 ? 0.5f : 0.0f; });
    CHECK(std::fabs(rig.out[100]) < 1e-5f);
    CHECK(std::fabs(rig.out[256 + 100] - 0.25f) < 1e-4f);

    // Master su uscite diverse e Master in mute.
    m.master().outLeft = 3;
    m.master().outRight = 3;
    m.channel(2).pan = 0.0f;
    m.channel(2).faderDb = 0.0f;
    rig.e.setMixer(m.snapshot());
    rig.run(10, [](unsigned c, size_t) { return c == 2 ? 0.5f : 0.0f; });
    CHECK(std::fabs(rig.out[3 * 256 + 100] - 0.70711f) < 1e-4f); // L + R sommati
    CHECK(std::fabs(rig.out[100]) < 1e-6f);
    m.master().mute = true;
    rig.e.setMixer(m.snapshot());
    rig.run(10, [](unsigned c, size_t) { return c == 2 ? 0.5f : 0.0f; });
    CHECK(std::fabs(rig.out[3 * 256 + 100]) < 1e-6f);

    // Rampe: da 0 dB a mute su un segnale costante, nessun salto brusco.
    m.master().mute = false;
    m.master().outLeft = 0;
    m.master().outRight = 1;
    rig.e.setMixer(m.snapshot());
    rig.run(10, [](unsigned c, size_t) { return c == 2 ? 1.0f : 0.0f; });
    m.channel(2).mute = true;
    rig.e.setMixer(m.snapshot());
    float maxStep = 0.0f, prev = rig.out[255];
    std::vector<float> trace;
    for (int b = 0; b < 4; ++b) {
        rig.run(1, [](unsigned c, size_t) { return c == 2 ? 1.0f : 0.0f; });
        for (unsigned i = 0; i < 256; ++i) {
            maxStep = std::max(maxStep, std::fabs(rig.out[i] - prev));
            prev = rig.out[i];
        }
    }
    CHECK(maxStep < 0.0025f);           // 0,707 in 480 campioni = 0,0015 per campione
    CHECK(std::fabs(prev) < 1e-6f);     // dopo 10 ms il canale è muto
    // Avvio: il mixer sale in rampa dal silenzio (snapshot pubblicato prima di prepare).
    zl8::AudioEngine e;
    m.channel(2).mute = false;
    e.setMixer(m.snapshot());
    e.prepare(48000, 4096, 12, 4);
    std::vector<float> in(12 * 256, 0.0f), out(4 * 256, 0.0f);
    for (unsigned i = 0; i < 256; ++i) in[2 * 256 + i] = 1.0f;
    e.process(in.data(), out.data(), 256, false, false);
    CHECK(out[0] < 0.01f);              // primo campione quasi muto
    CHECK(out[255] > out[0]);           // poi sale
}

// --- Fase 4: analizzatori ----------------------------------------------------
static std::vector<float> sineBlock(unsigned n, double hz, double amp, unsigned sr, double phase = 0.3) {
    std::vector<float> v(n);
    for (unsigned i = 0; i < n; ++i) v[i] = static_cast<float>(amp * std::sin(2.0 * 3.14159265358979 * hz * i / sr + phase));
    return v;
}

static void testSpectrumCore() {
    for (unsigned n : zl8::kFftSizes) {
        zl8::SpectrumCore core;
        core.prepare(n);
        CHECK(core.size() == n && core.bins() == n / 2 + 1);
        std::vector<float> p(core.bins()), db(core.bins());
        // Sinusoide centrata su un bin: livello esatto (0 dBFS e -12 dBFS).
        const unsigned sr = 48000, k = n / 16;
        const double binHz = static_cast<double>(sr) / n;
        for (double ampDb : {0.0, -12.0}) {
            auto x = sineBlock(n, k * binHz, std::pow(10.0, ampDb / 20.0), sr);
            core.compute(x.data(), p.data());
            CHECK(std::fabs(zl8::powerToDb(p[k]) - ampDb) < 0.01);
            unsigned best = 0;
            for (unsigned i = 1; i < core.bins(); ++i) if (p[i] > p[best]) best = i;
            CHECK(best == k);
        }
        // Sinusoide fra due bin (1 kHz): frequenza e livello dall'interpolazione.
        auto x = sineBlock(n, 1000.0, 0.5, sr);
        core.compute(x.data(), p.data());
        for (unsigned i = 0; i < core.bins(); ++i) db[i] = zl8::powerToDb(p[i]);
        auto peaks = zl8::findSpectrumPeaks(db.data(), core.bins(), n, sr, 3, -80.0f);
        CHECK(!peaks.empty());
        if (!peaks.empty()) {
            CHECK(std::fabs(peaks[0].hz - 1000.0f) < binHz * 0.1);
            CHECK(std::fabs(peaks[0].db - (-6.02f)) < 0.5f);
        }
        // Silenzio: niente picchi, livello al pavimento.
        std::vector<float> zero(n, 0.0f);
        core.compute(zero.data(), p.data());
        CHECK(zl8::powerToDb(p[10]) == zl8::kSpectrumFloorDb);
    }
    // Due sinusoidi: entrambe trovate, la più forte per prima.
    {
        const unsigned n = 8192, sr = 48000;
        zl8::SpectrumCore core;
        core.prepare(n);
        auto a = sineBlock(n, 220.0, 0.5, sr), b = sineBlock(n, 3150.0, 0.1, sr, 1.1);
        for (unsigned i = 0; i < n; ++i) a[i] += b[i];
        std::vector<float> p(core.bins()), db(core.bins());
        core.compute(a.data(), p.data());
        for (unsigned i = 0; i < core.bins(); ++i) db[i] = zl8::powerToDb(p[i]);
        auto peaks = zl8::findSpectrumPeaks(db.data(), core.bins(), n, sr, 5, -60.0f);
        CHECK(peaks.size() >= 2);
        if (peaks.size() >= 2) {
            CHECK(std::fabs(peaks[0].hz - 220.0f) < 1.0f);
            CHECK(std::fabs(peaks[1].hz - 3150.0f) < 2.0f);
            CHECK(std::fabs(peaks[1].db - (-20.0f)) < 0.6f);
        }
    }
}

static void testSpectrumAnalyzer() {
    const unsigned sr = 48000;
    zl8::SpectrumAnalyzer an;
    zl8::AnalyzerSettings st;
    st.fftSize = 4096;
    st.averagingMs = 0;     // nessuna media: lo spettro segue subito l'ingresso
    st.peakHoldSec = 0;     // tenuta infinita
    an.setSettings(st);
    an.prepare(sr, 12);
    zl8::SpectrumFrame f;
    CHECK(!an.read(0, f));

    // Sorgente non attiva: i campioni vengono ignorati.
    auto blk = sineBlock(sr / 2, 2000.0, 0.5, sr);
    an.push(3, blk.data(), 4096);
    CHECK(an.analyzeNow() == 0);
    CHECK(!an.read(3, f));

    an.setEnabled(3, true);
    for (unsigned off = 0; off + 256 <= blk.size(); off += 256) an.push(3, blk.data() + off, 256);
    CHECK(an.analyzeNow() > 0);
    CHECK(an.read(3, f));
    CHECK(f.valid && f.fftSize == 4096 && f.sampleRate == sr && f.avgDb.size() == 2049);
    CHECK(!f.peaks.empty() && std::fabs(f.peaks[0].hz - 2000.0f) < 2.0f);
    CHECK(!f.peaks.empty() && std::fabs(f.peaks[0].db - (-6.02f)) < 0.5f);
    const uint64_t serial = f.serial;
    const unsigned k2k = static_cast<unsigned>(2000.0 * 4096 / sr + 0.5);

    // Il segnale cessa: la media scende, il peak hold (infinito) resta.
    std::vector<float> zero(sr / 2, 0.0f);
    for (unsigned off = 0; off + 256 <= zero.size(); off += 256) an.push(3, zero.data() + off, 256);
    an.analyzeNow();
    CHECK(an.read(3, f) && f.serial > serial);
    CHECK(f.avgDb[k2k] < -100.0f);
    CHECK(f.holdDb[k2k] > -10.0f);
    // Reset del peak hold.
    an.resetPeakHold(3);
    for (unsigned off = 0; off + 256 <= 8192; off += 256) an.push(3, zero.data() + off, 256);
    an.analyzeNow();
    CHECK(an.read(3, f) && f.holdDb[k2k] < -100.0f);

    // Media temporale: con 1 s la media sale gradualmente.
    st.averagingMs = 1000;
    an.setSettings(st);
    an.analyzeNow();
    for (unsigned off = 0; off + 256 <= 4800; off += 256) an.push(3, blk.data() + off, 256);
    an.analyzeNow();
    CHECK(an.read(3, f) && f.avgDb[k2k] < -6.5f && f.avgDb[k2k] > -60.0f);

    // Cambio della dimensione FFT: lo stato riparte.
    st.fftSize = 1024;
    an.setSettings(st);
    an.analyzeNow();
    CHECK(!an.read(3, f));
    for (unsigned off = 0; off + 256 <= blk.size(); off += 256) an.push(3, blk.data() + off, 256);
    an.analyzeNow();
    CHECK(an.read(3, f) && f.fftSize == 1024 && f.avgDb.size() == 513);

    // Disattivazione: il risultato sparisce.
    an.setEnabled(3, false);
    an.analyzeNow();
    CHECK(!an.read(3, f));

    // Thread di analisi reale.
    an.setEnabled(5, true);
    an.startThread();
    for (unsigned off = 0; off + 256 <= blk.size(); off += 256) an.push(5, blk.data() + off, 256);
    bool got = false;
    for (int i = 0; i < 200 && !got; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        got = an.read(5, f);
    }
    an.stopThread();
    CHECK(got);

    // Configurazione: valori fuori range corretti.
    zl8::AppConfig cfg;
    cfg.analyzer.fftSize = 3000;
    cfg.analyzer.averagingMs = -1;
    cfg.analyzer.peakHoldSec = 1000;
    CHECK(zl8::sanitizeConfig(cfg).size() == 3);
    CHECK(cfg.analyzer.fftSize == 4096 && cfg.analyzer.averagingMs == 300.0f && cfg.analyzer.peakHoldSec == 2.0f);
    cfg.analyzer.fftSize = 8192;
    zl8::AppConfig back;
    CHECK(zl8::parseConfig(zl8::configToJson(cfg), back).ok && back.analyzer.fftSize == 8192);
}

static void testEngineAnalyzer() {
    OfflineRig rig(0);
    rig.e.analyzer().setEnabled(2, true);
    rig.run(40, [](unsigned c, size_t n) { return c == 2 ? 0.25f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 440.0 * n / 48000.0)) : 0.0f; });
    rig.e.analyzer().analyzeNow();
    zl8::SpectrumFrame f;
    CHECK(rig.e.analyzer().read(2, f));
    CHECK(!f.peaks.empty() && std::fabs(f.peaks[0].hz - 440.0f) < 2.0f);
    CHECK(!rig.e.analyzer().read(3, f)); // ingresso non attivo

    // Avvio fallito: il thread di analisi non resta attivo.
    zl8::AudioEngine e;
    zl8::AudioSettings bad;
    bad.demoMode = false;
    bad.api = "api-inesistente";
    std::string err;
    CHECK(!e.start(bad, err));
    CHECK(!e.analyzer().threadRunning());
    // In DEMO invece parte, e si ferma con stop().
    zl8::AudioSettings demo;
    CHECK(e.start(demo, err) && e.analyzer().threadRunning());
    e.stop();
    CHECK(!e.analyzer().threadRunning());
}

// --- Fase 5: EQ e bus monitor --------------------------------------------------
static double rmsOf(const float* x, size_t n) {
    double a = 0;
    for (size_t i = 0; i < n; ++i) a += static_cast<double>(x[i]) * x[i];
    return std::sqrt(a / static_cast<double>(n));
}

static void testBiquadDesign() {
    using zl8::EqType;
    const double sr = 48000;
    auto mag = [&](EqType t, double f, double g, double q, double hz) {
        return zl8::biquadMagnitudeDb(zl8::designBiquad(t, f, g, q, sr), hz, sr);
    };
    CHECK(std::fabs(mag(EqType::Peak, 1000, 6, 1, 1000) - 6.0) < 0.01);
    CHECK(std::fabs(mag(EqType::Peak, 1000, 6, 1, 30)) < 0.1);
    CHECK(std::fabs(mag(EqType::Peak, 1000, 6, 1, 18000)) < 0.2);
    CHECK(std::fabs(mag(EqType::Peak, 1000, -9, 2, 1000) + 9.0) < 0.01);
    CHECK(std::fabs(mag(EqType::Notch, 2500, -30, 20, 2500) + 30.0) < 0.01);
    CHECK(std::fabs(mag(EqType::Notch, 2500, +6, 20, 2500)) < 0.01);       // notch non amplifica mai
    CHECK(std::fabs(mag(EqType::Notch, 2500, -30, 20, 1500)) < 0.5);       // stretto
    CHECK(std::fabs(mag(EqType::HighPass, 100, 0, 0.7071, 100) + 3.01) < 0.05);
    CHECK(mag(EqType::HighPass, 100, 0, 0.7071, 25) < -22.0);              // 12 dB/ottava
    CHECK(std::fabs(mag(EqType::HighPass, 100, 0, 0.7071, 2000)) < 0.05);
    CHECK(std::fabs(mag(EqType::LowPass, 5000, 0, 0.7071, 5000) + 3.01) < 0.05);
    CHECK(mag(EqType::LowPass, 5000, 0, 0.7071, 20000) < -20.0);
    CHECK(std::fabs(mag(EqType::LowPass, 5000, 0, 0.7071, 200)) < 0.05);
    CHECK(std::fabs(mag(EqType::LowShelf, 200, 6, 0.7071, 20) - 6.0) < 0.3);
    CHECK(std::fabs(mag(EqType::LowShelf, 200, 6, 0.7071, 8000)) < 0.1);
    CHECK(std::fabs(mag(EqType::HighShelf, 4000, -8, 0.7071, 19000) + 8.0) < 0.5);
    CHECK(std::fabs(mag(EqType::HighShelf, 4000, -8, 0.7071, 100)) < 0.1);

    // Impostazioni predefinite e correzione dei valori.
    auto eq = zl8::EqSettings::defaults();
    CHECK(eq.bands[zl8::kEqBandHpf].type == EqType::HighPass);
    CHECK(eq.bands[zl8::kEqBandLpf].type == EqType::LowPass);
    CHECK(eq.bands[zl8::kEqBandFirstNotch].type == EqType::Notch);
    CHECK(eq.bands[zl8::kEqBandFirstPeak + 4].freq == 1000.0f);
    CHECK(std::fabs(zl8::eqResponseDb(eq, 1000, sr)) < 1e-9); // tutto spento = piatto
    eq.bands[3].type = EqType::LowPass;
    eq.bands[3].freq = 1e9f;
    eq.bands[3].q = 0.0f;
    eq.bands[12].gainDb = 10.0f;
    eq.bands[4].gainDb = std::nanf("");
    zl8::sanitizeEq(eq);
    CHECK(eq.bands[3].type == EqType::Peak && eq.bands[3].freq == 20000.0f && eq.bands[3].q == 0.1f);
    CHECK(eq.bands[12].gainDb == 0.0f && eq.bands[4].gainDb == 0.0f);
    // Risposta complessiva = somma delle bande attive; bypass = piatto.
    eq = zl8::EqSettings::defaults();
    eq.bands[zl8::kEqBandFirstPeak + 4].enabled = true;
    eq.bands[zl8::kEqBandFirstPeak + 4].gainDb = 6.0f;
    eq.bands[zl8::kEqBandFirstNotch].enabled = true;
    eq.bands[zl8::kEqBandFirstNotch].freq = 1000.0f;
    eq.bands[zl8::kEqBandFirstNotch].gainDb = -10.0f;
    CHECK(std::fabs(zl8::eqResponseDb(eq, 1000, sr) + 4.0) < 0.01);
    eq.bypass = true;
    CHECK(zl8::eqResponseDb(eq, 1000, sr) == 0.0);
}

static void testEqProcessor() {
    const unsigned sr = 48000, n = sr; // 1 s
    auto eq = zl8::EqSettings::defaults();
    auto& pk = eq.bands[zl8::kEqBandFirstPeak + 4];
    pk.enabled = true;
    pk.gainDb = 6.0f;
    pk.q = 1.0f;
    zl8::EqProcessor p;
    p.prepare(sr);
    CHECK(p.idle());
    p.setTarget(eq);
    CHECK(!p.idle());
    auto x = sineBlock(n, 1000.0, 0.25, sr);
    auto l = x, r = x;
    p.process(l.data(), r.data(), n);
    // Dopo la dissolvenza: +6 dB su L e R.
    const double g = 20.0 * std::log10(rmsOf(l.data() + sr / 2, sr / 2) / rmsOf(x.data() + sr / 2, sr / 2));
    CHECK(std::fabs(g - 6.0) < 0.05);
    CHECK(std::fabs(rmsOf(r.data() + sr / 2, sr / 2) - rmsOf(l.data() + sr / 2, sr / 2)) < 1e-6);

    // HPF a 1 kHz su una sinusoide a 100 Hz: forte attenuazione (mono, right = nullptr).
    auto hp = zl8::EqSettings::defaults();
    hp.bands[zl8::kEqBandHpf].enabled = true;
    hp.bands[zl8::kEqBandHpf].freq = 1000.0f;
    zl8::EqProcessor p2;
    p2.prepare(sr);
    p2.setTarget(hp);
    auto lo = sineBlock(n, 100.0, 0.5, sr);
    const double before = rmsOf(lo.data() + sr / 2, sr / 2);
    p2.process(lo.data(), nullptr, n);
    CHECK(20.0 * std::log10(rmsOf(lo.data() + sr / 2, sr / 2) / before) < -35.0);

    // Niente click: accensione di +12 dB, salto di frequenza e spegnimento
    // durante una sinusoide. La variazione fra due campioni resta piccola.
    zl8::EqProcessor p3;
    p3.prepare(sr);
    auto sig = sineBlock(n, 440.0, 0.25, sr);
    auto e3 = zl8::EqSettings::defaults();
    auto& b3 = e3.bands[zl8::kEqBandFirstPeak + 2];
    float maxStep = 0, maxAbs = 0;
    bool finite = true;
    for (unsigned off = 0; off < n; off += 256) {
        if (off == 4096) { b3.enabled = true; b3.gainDb = 12.0f; b3.freq = 440.0f; p3.setTarget(e3); }
        if (off == 16384) { b3.freq = 3000.0f; b3.q = 8.0f; p3.setTarget(e3); }
        if (off == 32768) { b3.enabled = false; p3.setTarget(e3); }
        p3.process(sig.data() + off, nullptr, 256);
    }
    for (unsigned i = 1; i < n; ++i) {
        finite = finite && std::isfinite(sig[i]);
        maxStep = std::max(maxStep, std::fabs(sig[i] - sig[i - 1]));
        maxAbs = std::max(maxAbs, std::fabs(sig[i]));
    }
    CHECK(finite);
    // Sinusoide a 440 Hz, ampiezza fino a 1 (+12 dB): passo massimo ~0,058.
    CHECK(maxStep < 0.09f);
    CHECK(maxAbs < 1.1f);
    CHECK(p3.idle());
}

static void testMonitorModel() {
    zl8::MixerModel m;
    std::vector<std::string> names = {"MASTER L", "MASTER R", "CH1", "CH2", "CH3", "CH4", "CH5", "CH6",
                                      "CH7 L", "CH7 R", "CH8 L", "CH8 R"};
    m.setChannels(names, true);
    CHECK(m.monitor(0).name == "MONITOR 1" && m.monitor(3).name == "MONITOR 4");
    CHECK(m.monitor(2).sends.size() == 12 && m.monitor(2).sends[5].levelDb == zl8::kFaderMinDb);
    CHECK(m.monitor(0).outLeft == -1 && m.monitor(0).outRight == -1);
    auto snap = m.monitorSnapshot();
    CHECK(snap.channels == 12 && snap.bus[0].gainL[2] == 0.0f);

    m.monitor(0).sends[2].levelDb = 0.0f;           // CH1 a 0 dB, centro
    m.monitor(1).sends[2].levelDb = -6.0206f;       // CH1 a -6 dB nel monitor 2, mono
    m.monitor(1).mono = true;
    snap = m.monitorSnapshot();
    CHECK(std::fabs(snap.bus[0].gainL[2] - 0.70711f) < 1e-4f && std::fabs(snap.bus[0].gainR[2] - 0.70711f) < 1e-4f);
    CHECK(std::fabs(snap.bus[1].gainL[2] - 0.5f) < 1e-4f && snap.bus[1].gainR[2] == 0.0f && snap.bus[1].mono);

    // Indipendenza dal Master e dal MIXER (mandate pre-fader).
    m.master().faderDb = -40.0f;
    m.master().mute = true;
    m.channel(2).faderDb = zl8::kFaderMinDb;
    m.channel(2).mute = true;
    m.channel(3).solo = true;
    auto snap2 = m.monitorSnapshot();
    CHECK(std::memcmp(snap.bus, snap2.bus, sizeof snap.bus) == 0);

    // Fader del bus, mute, solo nel bus.
    m.monitor(0).faderDb = -6.0206f;
    snap = m.monitorSnapshot();
    CHECK(std::fabs(snap.bus[0].gainL[2] - 0.35355f) < 1e-4f);
    m.monitor(0).sends[4].levelDb = 0.0f;
    m.monitor(0).sends[4].solo = true;
    CHECK(m.monitorAnySolo(0) && !m.monitorAnySolo(1));
    snap = m.monitorSnapshot();
    CHECK(snap.bus[0].gainL[2] == 0.0f && snap.bus[0].gainL[4] > 0.3f);
    m.monitor(0).sends[4].mute = true;
    snap = m.monitorSnapshot();
    CHECK(snap.bus[0].gainL[4] == 0.0f);
    m.monitor(0).mute = true;
    snap = m.monitorSnapshot();
    for (unsigned c = 0; c < 12; ++c) CHECK(snap.bus[0].gainL[c] == 0.0f && snap.bus[0].gainR[c] == 0.0f);

    // Avviso di anello (solo con lo L-8).
    zl8::MixerModel w;
    w.setChannels(names, true);
    w.monitor(0).outLeft = 0;
    w.monitor(0).outRight = 1;
    w.monitor(0).sends[2].levelDb = 0.0f;
    CHECK(w.monitorLoopWarning(0).empty());
    w.monitor(0).sends[8].levelDb = -10.0f;       // CH7 L contiene USB 1-2
    CHECK(!w.monitorLoopWarning(0).empty());
    w.monitor(0).outLeft = 2;                      // USB 3-4 -> CH8: CH7 ok
    w.monitor(0).outRight = 3;
    CHECK(w.monitorLoopWarning(0).empty());
    w.monitor(0).sends[0].levelDb = 0.0f;          // MASTER L: anello su qualunque uscita
    CHECK(!w.monitorLoopWarning(0).empty());
    w.monitor(0).sends[0].mute = true;
    CHECK(w.monitorLoopWarning(0).empty());
    zl8::MixerModel generic;
    generic.setChannels(names, false);
    generic.monitor(0).outLeft = 0;
    generic.monitor(0).sends[8].levelDb = 0.0f;
    CHECK(generic.monitorLoopWarning(0).empty());

    // JSON: monitor ed EQ fanno il giro completo.
    zl8::MixerModel a;
    a.setChannels(names, true);
    a.monitor(2).name = "Batteria";
    a.monitor(2).faderDb = -3.0f;
    a.monitor(2).outLeft = 2;
    a.monitor(2).outRight = 3;
    a.monitor(2).sends[6].levelDb = -12.0f;
    a.monitor(2).sends[6].pan = 0.5f;
    a.monitor(2).eq.bands[zl8::kEqBandHpf].enabled = true;
    a.monitor(2).eq.bands[zl8::kEqBandHpf].freq = 120.0f;
    a.monitor(2).eq.bands[zl8::kEqBandFirstNotch + 1].enabled = true;
    a.monitor(2).eq.bands[zl8::kEqBandFirstNotch + 1].freq = 2480.0f;
    a.monitor(2).eq.bypass = true;
    zl8::MixerModel b;
    b.setChannels(names, true);
    std::string err;
    CHECK(b.fromJson(a.toJson(), err));
    CHECK(b.monitor(2).name == "Batteria" && b.monitor(2).faderDb == -3.0f && b.monitor(2).outRight == 3);
    CHECK(b.monitor(2).sends[6].levelDb == -12.0f && b.monitor(2).sends[6].pan == 0.5f);
    CHECK(b.monitor(2).eq.bands[zl8::kEqBandHpf].enabled && b.monitor(2).eq.bands[zl8::kEqBandHpf].freq == 120.0f);
    CHECK(b.monitor(2).eq.bands[zl8::kEqBandFirstNotch + 1].freq == 2480.0f && b.monitor(2).eq.bypass);
    CHECK(b.monitor(0).name == "MONITOR 1");

    // File della Fase 3 (v1, senza monitor): accettato, monitor invariati.
    zl8::MixerModel c;
    c.setChannels(names, true);
    CHECK(c.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":1,"channels":[{"faderDb":-5}]})", err));
    CHECK(c.channel(0).faderDb == -5.0f && c.monitor(1).name == "MONITOR 2");
    // Tipo errato nei monitor: rifiutato, modello invariato.
    CHECK(!c.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":2,"channels":[{"faderDb":-20}],"monitors":[{"faderDb":"forte"}]})", err));
    CHECK(c.channel(0).faderDb == -5.0f);

    // Preset di un singolo bus.
    const std::string preset = a.monitorToJson(2);
    zl8::MixerModel d;
    d.setChannels(names, true);
    CHECK(d.monitorFromJson(0, preset, err));
    CHECK(d.monitor(0).name == "Batteria" && d.monitor(0).sends[6].levelDb == -12.0f);
    CHECK(d.monitor(2).name == "MONITOR 3");
    CHECK(!d.monitorFromJson(1, a.toJson(), err)); // file del mixer, non un preset
    CHECK(!d.monitorFromJson(1, R"({"format":"ZoomL8Advanced.MonitorPreset","version":1,"bus":{"name":"X","faderDb":"x"}})", err));
    CHECK(d.monitor(1).name == "MONITOR 2"); // preset rifiutato: bus invariato

    // Mandate di canali che il dispositivo non ha: conservate e ripristinate.
    {
        zl8::MixerModel big;
        big.setChannels(std::vector<std::string>(14, "x"), false);
        big.monitor(3).sends[13].levelDb = -7.0f;
        zl8::MixerModel smallM;
        smallM.setChannels(names, false);
        CHECK(smallM.fromJson(big.toJson(), err) && smallM.monitor(3).sends.size() == 12);
        zl8::MixerModel again;
        again.setChannels(std::vector<std::string>(14, "y"), false);
        CHECK(again.fromJson(smallM.toJson(), err) && again.monitor(3).sends[13].levelDb == -7.0f);
        // Un preset salvato con 13 canali non cancella la mandata nascosta del 14°.
        zl8::MixerModel p13;
        p13.setChannels(std::vector<std::string>(13, "z"), false);
        CHECK(smallM.monitorFromJson(3, p13.monitorToJson(3), err));
        smallM.setChannels(std::vector<std::string>(14, "y"), false);
        CHECK(smallM.monitor(3).sends[13].levelDb == -7.0f);
    }

    // Uscite salvate per un dispositivo con più uscite.
    d.monitor(0).outLeft = 7;
    d.fitOutputs(4);
    CHECK(d.monitor(0).outLeft == -1);
    d.fitOutputs(8); // dispositivo di nuovo con 8 uscite: torna la scelta
    CHECK(d.monitor(0).outLeft == 7);
}

static void testEngineMonitors() {
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), false);
    for (size_t i = 0; i < 12; ++i) m.channel(i).mute = true; // Master muto
    m.monitor(0).sends[2].levelDb = 0.0f;   // ch 2 -> monitor 1 su uscite 3-4
    m.monitor(0).outLeft = 2;
    m.monitor(0).outRight = 3;
    m.monitor(1).sends[5].levelDb = 0.0f;   // ch 5 -> monitor 2 mono su uscita 2
    m.monitor(1).mono = true;
    m.monitor(1).outLeft = 1;
    OfflineRig rig(0);
    rig.e.setMixer(m.snapshot());
    rig.e.setMonitors(m.monitorSnapshot());
    rig.e.analyzer().setEnabled(zl8::kMonitorSourceBase, true);
    auto sig = [](unsigned c, size_t) { return c == 2 ? 0.5f : c == 5 ? 0.25f : 0.0f; };
    rig.run(10, sig);
    CHECK(std::fabs(rig.out[0 * 256 + 100]) < 1e-6f);                 // Master muto
    CHECK(std::fabs(rig.out[2 * 256 + 100] - 0.35355f) < 1e-4f);      // monitor 1 L
    CHECK(std::fabs(rig.out[3 * 256 + 100] - 0.35355f) < 1e-4f);      // monitor 1 R
    CHECK(std::fabs(rig.out[1 * 256 + 100] - 0.25f) < 1e-4f);         // monitor 2 mono
    auto mm = rig.e.readMonitorMeter(0, 1);
    CHECK(std::fabs(mm.peak - 0.35355f) < 1e-3f);
    CHECK(std::fabs(rig.e.readMonitorMeter(1, 1).peak - 0.25f) < 1e-3f); // mono: anche R
    CHECK(rig.e.readMonitorMeter(2, 0).peak == 0.0f);

    // Il Master cambia (riattivato, fader e mute): i monitor no.
    for (size_t i = 0; i < 12; ++i) m.channel(i).mute = false;
    m.master().faderDb = -20.0f;
    rig.e.setMixer(m.snapshot());
    rig.run(10, sig);
    CHECK(std::fabs(rig.out[2 * 256 + 100] - 0.35355f) < 1e-4f);
    CHECK(std::fabs(rig.out[0 * 256 + 100]) > 1e-3f);

    // Fader del bus con rampa: nessun salto.
    m.monitor(0).faderDb = zl8::kFaderMinDb;
    rig.e.setMonitors(m.monitorSnapshot());
    rig.run(1, sig);
    float maxStep = 0;
    for (unsigned i = 1; i < 256; ++i) maxStep = std::max(maxStep, std::fabs(rig.out[2 * 256 + i] - rig.out[2 * 256 + i - 1]));
    CHECK(maxStep < 0.01f);
    rig.run(4, sig);
    CHECK(std::fabs(rig.out[2 * 256 + 200]) < 1e-6f);

    // EQ del bus attivo nel motore: notch profondo su una sinusoide.
    m.monitor(0).faderDb = 0.0f;
    auto& nb = m.monitor(0).eq.bands[zl8::kEqBandFirstNotch];
    nb.enabled = true;
    nb.freq = 1000.0f;
    nb.gainDb = -40.0f;
    nb.q = 4.0f;
    rig.e.setMonitors(m.monitorSnapshot());
    const double w = 6.283185307179586 * 1000.0 / 48000.0;
    rig.run(100, [&](unsigned c, size_t n) { return c == 2 ? 0.5f * static_cast<float>(std::sin(w * n)) : 0.0f; });
    CHECK(rmsOf(&rig.out[2 * 256], 256) < 0.35355 * 0.0316); // < -30 dB

    // Analisi del bus monitor.
    rig.e.analyzer().analyzeNow();
    zl8::SpectrumFrame f;
    CHECK(rig.e.analyzer().read(zl8::kMonitorSourceBase, f));
}

static void testNoAllocationInProcess() {
    OfflineRig rig(0);
    rig.e.setTestTone(0, 440.0f, -12.0f);
    for (unsigned c = 0; c < 12; ++c) rig.e.analyzer().setEnabled(c, true); // push nel callback
    {
        zl8::MixerModel mm;
        mm.setChannels(std::vector<std::string>(12, "ch"), false);
        mm.channel(3).faderDb = -6.0f;
        rig.e.setMixer(mm.snapshot());
        for (size_t b = 0; b < zl8::kMonitorBuses; ++b) {
            mm.monitor(b).sends[3].levelDb = -3.0f;
            mm.monitor(b).outLeft = static_cast<int>(b % 4);
            for (auto& band : mm.monitor(b).eq.bands) band.enabled = true;
        }
        mm.monitor(1).mono = true;
        rig.e.setMonitors(mm.monitorSnapshot());
        rig.e.analyzer().setEnabled(zl8::kMonitorSourceBase + 1, true);
    }
    rig.run(2, [](unsigned, size_t) { return 0.1f; }); // riscaldamento
    g_allocs = 0;
    g_countAllocs = true;
    rig.run(500, [](unsigned c, size_t n) { return 0.2f * static_cast<float>(std::sin(0.01 * n * (c + 1))); });
    g_countAllocs = false;
    CHECK(g_allocs.load() == 0);
}

// --- Fase 6: anti-Larsen ---------------------------------------------------
namespace {
// Analizza un segnale generato a blocchi e passa gli spettri (mediati come
// nell'analizzatore, ~300 ms) al rilevatore. gen(n) restituisce il campione n.
template <class Gen>
zl8::FeedbackDetector runDetector(Gen gen, double seconds, float sensitivity = 0.5f) {
    const unsigned sr = 48000, n = 4096, hop = 1600;
    zl8::SpectrumCore core;
    core.prepare(n);
    zl8::FeedbackDetector det;
    det.setSensitivity(sensitivity);
    std::vector<float> win(n), power(core.bins()), avg(core.bins(), 0.0f), db(core.bins());
    const float a = 1.0f - std::exp(-static_cast<float>(hop) / (0.3f * sr));
    bool first = true;
    for (size_t start = 0; start + n < static_cast<size_t>(seconds * sr); start += hop) {
        for (unsigned i = 0; i < n; ++i) win[i] = gen(start + i);
        core.compute(win.data(), power.data());
        for (unsigned k = 0; k < core.bins(); ++k) {
            avg[k] = first ? power[k] : avg[k] + a * (power[k] - avg[k]);
            db[k] = zl8::powerToDb(avg[k]);
        }
        first = false;
        det.update(db.data(), core.bins(), n, sr, static_cast<double>(start + n) / sr);
    }
    return det;
}

struct Noise {
    uint32_t s = 12345;
    float next() {
        s = s * 1664525u + 1013904223u;
        return static_cast<float>(s >> 8) / 8388608.0f - 1.0f;
    }
};

// Nota "musicale" con 5 armoniche decrescenti.
float note(double f, double t, float amp) {
    float v = 0;
    for (int h = 1; h <= 5; ++h) v += amp / static_cast<float>(h) * static_cast<float>(std::sin(2 * kPi * f * h * t));
    return v;
}
} // namespace

static void testAntiLarsen() {
    constexpr double sr = 48000.0;
    // 1. Musica che cambia ogni 0,4 s + rumore + Larsen a 2637 Hz che cresce.
    {
        static const double notes[] = {110.0, 146.83, 164.81, 196.0, 220.0, 261.63, 293.66, 329.63};
        std::vector<float> sig(static_cast<size_t>(6 * sr));
        Noise nz;
        for (size_t i = 0; i < sig.size(); ++i) {
            const double t = i / sr;
            const size_t seg = static_cast<size_t>(t / 0.4);
            float v = 0.002f * nz.next();
            v += note(notes[seg % 8], t, 0.08f) + note(notes[(seg * 3 + 2) % 8] * 2, t, 0.05f);
            if (t > 1.0) {
                const float amp = 0.003f * std::pow(10.0f, static_cast<float>(std::min(t - 1.0, 3.0)) / 3.0f * 1.5f);
                v += amp * static_cast<float>(std::sin(2 * kPi * 2637.0 * t));
            }
            sig[i] = v;
        }
        auto det = runDetector([&](size_t i) { return sig[i]; }, 6.0);
        const auto sus = det.suspects();
        CHECK(!sus.empty());
        bool found = false, music = false;
        for (const auto& c : sus) {
            if (std::fabs(c.hz - 2637.0f) < 2637.0f * 0.01f) found = true;
            else music = true;
        }
        CHECK(found);
        CHECK(!music); // nessuna nota della musica scambiata per Larsen
    }
    // 2. Accordo d'organo tenuto 5 s (Do-Mi-Sol con armoniche): non è Larsen.
    {
        Noise nz;
        auto det = runDetector([&](size_t i) {
            const double t = i / sr;
            return 0.002f * nz.next() + note(261.63, t, 0.06f) + note(329.63, t, 0.06f) + note(392.0, t, 0.06f);
        }, 5.0);
        CHECK(det.suspects().empty());
        CHECK(!det.candidates().empty()); // i picchi ci sono, ma esclusi come armoniche
    }
    // 3. Nota senza armoniche che si spegne (10 dB/s): non è Larsen.
    {
        Noise nz;
        auto det = runDetector([&](size_t i) {
            const double t = i / sr;
            return 0.0005f * nz.next() +
                   0.3f * std::pow(10.0f, static_cast<float>(-10.0 * t / 20.0)) * static_cast<float>(std::sin(2 * kPi * 880.0 * t));
        }, 4.0, 1.0f);
        CHECK(det.suspects().empty());
    }
    // 4. Sensibilità: soglie più basse con sensibilità alta.
    {
        zl8::FeedbackDetector d;
        d.setSensitivity(0.0f);
        const float p0 = d.minProminenceDb(), a0 = d.minAgeSec();
        d.setSensitivity(1.0f);
        CHECK(d.minProminenceDb() < p0 && d.minAgeSec() < a0);
        d.setSensitivity(std::nanf(""));
        CHECK(d.sensitivity() == 0.5f);
    }
    // 5. Applicazione dei notch.
    {
        auto eq = zl8::EqSettings::defaults();
        const int i = zl8::applyFeedbackNotch(eq, 2637.0f, -6.0f, 20.0f, -3.0f, -12.0f);
        CHECK(i == static_cast<int>(zl8::kEqBandFirstNotch));
        CHECK(eq.bands[static_cast<size_t>(i)].enabled && eq.bands[static_cast<size_t>(i)].gainDb == -6.0f);
        // Stessa frequenza (entro 1/12 di ottava): stessa banda, più profonda.
        CHECK(zl8::applyFeedbackNotch(eq, 2650.0f, -6.0f, 20.0f, -3.0f, -12.0f) == i);
        CHECK(eq.bands[static_cast<size_t>(i)].gainDb == -9.0f);
        zl8::applyFeedbackNotch(eq, 2650.0f, -6.0f, 20.0f, -3.0f, -10.0f);
        CHECK(eq.bands[static_cast<size_t>(i)].gainDb == -10.0f); // limite
        for (unsigned k = 1; k < zl8::kEqNotches; ++k)
            CHECK(zl8::applyFeedbackNotch(eq, 100.0f * (k + 1) * 1.3f, -6, 20, -3, -12) == static_cast<int>(zl8::kEqBandFirstNotch + k));
        CHECK(zl8::applyFeedbackNotch(eq, 15000.0f, -6, 20, -3, -12) == -1); // nessuna banda libera
    }
    // 6. Modalità automatica: limiti di numero e attenuazione, notch dell'utente intatti.
    {
        auto eq = zl8::EqSettings::defaults();
        auto& user = eq.bands[zl8::kEqBandFirstNotch];
        user.enabled = true;
        user.freq = 1000.0f;
        user.gainDb = -4.0f;
        zl8::AntiLarsenSettings s;
        s.mode = zl8::AntiLarsenMode::Auto;
        s.maxAutoFilters = 2;
        s.maxCutDb = -9.0f;
        auto sus = [](std::initializer_list<float> hz) {
            std::vector<zl8::FeedbackCandidate> v;
            for (float h : hz) { zl8::FeedbackCandidate c; c.hz = h; c.feedback = true; v.push_back(c); }
            return v;
        };
        zl8::FeedbackAutoNotcher an;
        CHECK(an.step(eq, sus({1000.0f, 2500.0f, 3500.0f, 5000.0f}), s, 0.0));
        CHECK(user.gainDb == -4.0f);                 // notch dell'utente non toccato
        CHECK(an.ownedBands().size() == 2);          // massimo 2 automatici
        const auto b = an.ownedBands()[0];
        CHECK(eq.bands[b].enabled && eq.bands[b].gainDb == -6.0f && eq.bands[b].q == zl8::kSuggestedNotchQ);
        CHECK(!an.step(eq, sus({2500.0f}), s, 0.5)); // meno di 1 s: non scende
        CHECK(an.step(eq, sus({2500.0f}), s, 1.0));
        CHECK(eq.bands[b].gainDb == -9.0f);
        CHECK(!an.step(eq, sus({2500.0f}), s, 3.0)); // già al massimo
        s.mode = zl8::AntiLarsenMode::Assist;
        CHECK(!an.step(eq, sus({7000.0f}), s, 4.0));  // in modalità assistita non cambia nulla
        an.clear(eq);
        CHECK(!eq.bands[b].enabled && user.enabled && an.ownedBands().empty());
    }
    // 7. Configurazione.
    {
        zl8::AppConfig c;
        auto r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,
            "antiLarsen":{"mode":"auto","sensitivity":0.8,"maxAutoFilters":6,"maxCutDb":-18}})", c);
        CHECK(r.ok && r.warnings.empty());
        CHECK(c.antiLarsen.mode == zl8::AntiLarsenMode::Auto && c.antiLarsen.maxAutoFilters == 6 &&
              c.antiLarsen.maxCutDb == -18.0f && std::fabs(c.antiLarsen.sensitivity - 0.8f) < 1e-6f);
        zl8::AppConfig back;
        CHECK(zl8::parseConfig(zl8::configToJson(c), back).ok && back.antiLarsen.mode == zl8::AntiLarsenMode::Auto);
        r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,
            "antiLarsen":{"mode":"boh","sensitivity":3,"maxAutoFilters":0,"maxCutDb":-90}})", c);
        CHECK(r.ok && r.warnings.size() == 4);
        CHECK(c.antiLarsen.mode == zl8::AntiLarsenMode::Assist && c.antiLarsen.sensitivity == 0.5f &&
              c.antiLarsen.maxAutoFilters == 4 && c.antiLarsen.maxCutDb == -12.0f);
    }
}

// --- Fase 7: registrazione ---------------------------------------------------
namespace {
struct TempDir {
    fs::path path;
    explicit TempDir(const char* tag) {
        path = fs::temp_directory_path() /
               (std::string("zl8_") + tag + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

std::vector<float> readWav(const fs::path& file, unsigned& channels, unsigned& rate, unsigned& bits) {
    drwav wav;
    std::vector<float> data;
    if (!drwav_init_file(&wav, file.string().c_str(), nullptr)) return data;
    channels = wav.channels;
    rate = wav.sampleRate;
    bits = wav.bitsPerSample;
    data.resize(static_cast<size_t>(wav.totalPCMFrameCount) * wav.channels);
    const auto got = drwav_read_pcm_frames_f32(&wav, wav.totalPCMFrameCount, data.data());
    data.resize(static_cast<size_t>(got) * wav.channels);
    drwav_uninit(&wav);
    return data;
}

// Segnale di prova: ogni ingresso ha una sinusoide diversa e riconoscibile.
float recSig(unsigned c, size_t n) {
    return 0.25f * static_cast<float>(std::sin(0.013 * static_cast<double>(n) * (c + 1) + 0.1 * c));
}

std::vector<zl8::RecordSource> recSources() {
    using K = zl8::TapKind;
    return {{K::Input, 0, 1, "In 1"}, {K::Input, 2, 1, "In/3"}, {K::Master, 0, 2, "Master"}, {K::Monitor, 0, 2, "Monitor 1"}};
}

void setupRecMixer(OfflineRig& rig) {
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), false);
    for (size_t i = 0; i < 12; ++i) m.channel(i).mute = (i != 2);
    m.monitor(0).sends[0].levelDb = 0.0f;  // monitor 1: solo l'ingresso 1, pan centro
    for (size_t i = 1; i < 12; ++i) m.monitor(0).sends[i].mute = true;
    rig.e.setMixer(m.snapshot());
    rig.e.setMonitors(m.monitorSnapshot());
    rig.run(4, [](unsigned, size_t) { return 0.0f; });  // rampe completate
    rig.pos = 0;
}
} // namespace

static void testSessionHelpers() {
    CHECK(zl8::sanitizeSessionName("Prova: a/b*c?") == "Prova_ a_b_c_");
    CHECK(zl8::sanitizeSessionName("..").empty());
    CHECK(zl8::sanitizeSessionName("con") == "con_");
    const auto def = zl8::defaultSessionName();
    CHECK(def.rfind("Sessione_", 0) == 0 && def.size() == std::string("Sessione_2026-01-01_00-00-00").size());
    CHECK(zl8::localTimeIso().size() >= 19);

    TempDir tmp("session");
    fs::path s1, s2;
    std::string err;
    CHECK(zl8::createSessionFolders(tmp.path, "Concerto", s1, err));
    CHECK(zl8::createSessionFolders(tmp.path, "Concerto", s2, err));
    CHECK(s1.filename() == "Concerto" && s2.filename() == "Concerto_2");
    for (const char* sub : {"Audio", "Preset", "Configurazione"}) CHECK(fs::is_directory(s2 / sub));
    CHECK(!zl8::createSessionFolders(tmp.path, "///", s2, err) || !s2.empty());

    zl8::SessionInfo info;
    info.name = "Concerto";
    info.sampleRate = 48000;
    info.format = zl8::SampleFormat::Pcm16;
    info.sources = recSources();
    info.files = {"Audio/01_In 1.wav"};
    info.frames = 96000;
    CHECK(zl8::writeSessionInfo(s1, info, err));
    std::ifstream f(s1 / "InfoSessione.json");
    const auto j = nlohmann::json::parse(f, nullptr, false);
    CHECK(!j.is_discarded());
    CHECK(j.value("format", "") == "ZoomL8Advanced.Session");
    CHECK(j.value("sampleFormat", "") == "pcm16");
    CHECK(std::fabs(j.value("durationSec", 0.0) - 2.0) < 1e-9);
    CHECK(j["tracks"].size() == 4 && j["tracks"][2].value("source", "") == "master");
    CHECK(j["tracks"][0].value("file", "") == "Audio/01_In 1.wav");
}

static void testRecordingFormats() {
    using F = zl8::SampleFormat;
    for (F fmt : {F::Pcm16, F::Pcm24, F::Pcm32, F::Float32}) {
        TempDir tmp("rec");
        OfflineRig rig(0);
        setupRecMixer(rig);
        std::string err;
        auto& rec = rig.e.recorder();
        CHECK(rec.start(tmp.path, recSources(), 48000, fmt, err));
        CHECK(rec.active());
        rig.run(40, recSig);
        const auto st = rec.stop();
        CHECK(!rec.active());
        CHECK(st.state == zl8::Recorder::State::Idle);
        CHECK(st.frames == 40u * 256u);
        CHECK(st.droppedFrames == 0);
        CHECK(st.tracks == 4);
        const auto files = rec.files();
        CHECK(files.size() == 4);
        if (files.size() != 4) continue;
        CHECK(files[0].filename() == "01_In 1.wav");
        CHECK(files[1].filename() == "02_In_3.wav");
        const float tol = fmt == F::Pcm16 ? 1.0f / 32767.0f + 1e-6f : fmt == F::Pcm24 ? 2e-7f : 1e-7f;
        unsigned ch = 0, rate = 0, bits = 0;
        // Ingressi: identici al segnale (a meno della quantizzazione).
        for (unsigned t = 0; t < 2; ++t) {
            const unsigned src = t == 0 ? 0 : 2;
            auto d = readWav(files[t], ch, rate, bits);
            CHECK(ch == 1 && rate == 48000 && bits == zl8::sampleFormatBits(fmt));
            CHECK(d.size() == 40u * 256u);
            float maxErr = 0;
            for (size_t n = 0; n < d.size(); ++n) maxErr = std::max(maxErr, std::fabs(d[n] - recSig(src, n)));
            CHECK(maxErr <= tol);
        }
        // Master: ingresso 3 a 0 dB con pan al centro, sullo stesso campione.
        auto mst = readWav(files[2], ch, rate, bits);
        CHECK(ch == 2 && mst.size() == 2u * 40u * 256u);
        float errM = 0;
        for (size_t n = 0; n < mst.size() / 2; ++n) {
            const float x = 0.70710678f * recSig(2, n);
            errM = std::max({errM, std::fabs(mst[2 * n] - x), std::fabs(mst[2 * n + 1] - x)});
        }
        CHECK(errM <= tol + 2e-6f);
        // Monitor 1: ingresso 1, stesso allineamento.
        auto mon = readWav(files[3], ch, rate, bits);
        CHECK(ch == 2 && mon.size() == 2u * 40u * 256u);
        float errMon = 0;
        for (size_t n = 0; n < mon.size() / 2; ++n)
            errMon = std::max(errMon, std::fabs(mon[2 * n] - 0.70710678f * recSig(0, n)));
        CHECK(errMon <= tol + 2e-6f);
    }
}

static void testRecordingPauseAndLimits() {
    TempDir tmp("pause");
    OfflineRig rig(0);
    setupRecMixer(rig);
    auto& rec = rig.e.recorder();
    std::string err;
    const std::vector<zl8::RecordSource> one{{zl8::TapKind::Input, 1, 1, "In2"}};
    CHECK(rec.start(tmp.path, one, 48000, zl8::SampleFormat::Float32, err));
    CHECK(!rec.start(tmp.path, one, 48000, zl8::SampleFormat::Float32, err));  // già in corso
    rig.run(10, recSig);
    rec.setPaused(true);
    CHECK(rec.status().state == zl8::Recorder::State::Paused);
    CHECK(rec.active());
    rig.run(10, recSig);  // non registrato
    rec.setPaused(false);
    rig.run(10, recSig);
    auto st = rec.stop();
    CHECK(st.frames == 20u * 256u);
    unsigned ch = 0, rate = 0, bits = 0;
    auto d = readWav(rec.files()[0], ch, rate, bits);
    CHECK(d.size() == 20u * 256u);
    bool same = d.size() == 20u * 256u;
    for (size_t n = 0; same && n < d.size(); ++n) {
        const size_t src = n < 2560 ? n : n + 2560;  // salta il tratto in pausa
        same = d[n] == recSig(1, src);
    }
    CHECK(same);

    // Argomenti non validi.
    CHECK(!rec.start(tmp.path, {}, 48000, zl8::SampleFormat::Pcm24, err));
    CHECK(!rec.start(tmp.path, one, 1000, zl8::SampleFormat::Pcm24, err));
    std::ofstream(tmp.path / "file").put('x');
    CHECK(!rec.start(tmp.path / "file", one, 48000, zl8::SampleFormat::Pcm24, err));
    CHECK(!err.empty());
    CHECK(!rec.active());

    // Sorgente mancante (ingresso oltre quelli del dispositivo): silenzio, non errore.
    const std::vector<zl8::RecordSource> missing{{zl8::TapKind::Input, 20, 1, "X"}, {zl8::TapKind::Input, 3, 1, "In4"}};
    CHECK(rec.start(tmp.path / "m", missing, 48000, zl8::SampleFormat::Pcm24, err));
    rig.run(4, recSig);
    rec.stop();
    d = readWav(rec.files()[0], ch, rate, bits);
    CHECK(d.size() == 1024 && *std::max_element(d.begin(), d.end()) == 0.0f);

    // Coda: frames registrati + scartati = frames catturati, tracce sempre lunghe uguali.
    // (Qui il motore gira molto più veloce del tempo reale.)
    TempDir big("burst");
    std::vector<zl8::RecordSource> many;
    for (unsigned c = 0; c < 12; ++c) many.push_back({zl8::TapKind::Input, c, 1, "In" + std::to_string(c + 1)});
    CHECK(rec.start(big.path, many, 48000, zl8::SampleFormat::Pcm24, err));
    rig.run(1500, recSig);  // 8 s di audio
    st = rec.stop();
    CHECK(st.frames + st.droppedFrames == 1500u * 256u);
    CHECK(st.droppedFrames % 256 == 0);
    size_t len0 = 0;
    bool equal = true;
    for (size_t t = 0; t < rec.files().size(); ++t) {
        auto x = readWav(rec.files()[t], ch, rate, bits);
        if (t == 0) len0 = x.size();
        equal = equal && x.size() == len0;
    }
    CHECK(equal && len0 == st.frames);
}

static void testRecordingNoAllocation() {
    TempDir tmp("alloc");
    OfflineRig rig(0);
    setupRecMixer(rig);
    auto& rec = rig.e.recorder();
    std::string err;
    CHECK(rec.start(tmp.path, recSources(), 48000, zl8::SampleFormat::Pcm24, err));
    rig.run(2, recSig);
    g_allocs = 0;
    g_countAllocs = true;
    // Solo il thread audio deve non allocare: il thread di scrittura (che
    // converte e scrive) è escluso perché lavora su buffer preallocati.
    for (int i = 0; i < 100; ++i) {
        rig.e.process(rig.in.data(), rig.out.data(), rig.frames, false, false);
    }
    g_countAllocs = false;
    CHECK(g_allocs.load() == 0);
    rec.stop();
}

static void testRecordingConfig() {
    zl8::AppConfig cfg;
    cfg.recording.format = zl8::SampleFormat::Float32;
    cfg.recording.monitors = true;
    cfg.recording.inputs = false;
    TempDir tmp("reccfg");
    std::string err;
    CHECK(zl8::saveConfig(tmp.path / "c.json", cfg, err));
    zl8::AppConfig back;
    auto r = zl8::loadConfig(tmp.path / "c.json", back);
    CHECK(r.ok && r.warnings.empty());
    CHECK(back.recording.format == zl8::SampleFormat::Float32);
    CHECK(back.recording.monitors && !back.recording.inputs && back.recording.master);
    std::ofstream(tmp.path / "bad.json") << R"({"format":"ZoomL8Advanced.Config","version":1,"recording":{"format":"mp3"}})";
    r = zl8::loadConfig(tmp.path / "bad.json", back);
    CHECK(r.ok && !r.warnings.empty() && back.recording.format == zl8::SampleFormat::Pcm24);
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
    testSpscRing();
    testDeviceRecognition();
    testLimiter();
    testMetersAndTone();
    testLatencyMeasurement();
    testDemoEngine();
    testGainsAndPan();
    testMixerModel();
    testTripleBuffer();
    testEngineMixing();
    testSpectrumCore();
    testSpectrumAnalyzer();
    testEngineAnalyzer();
    testBiquadDesign();
    testEqProcessor();
    testMonitorModel();
    testEngineMonitors();
    testAntiLarsen();
    testNoAllocationInProcess();
    testSessionHelpers();
    testRecordingFormats();
    testRecordingPauseAndLimits();
    testRecordingNoAllocation();
    testRecordingConfig();

    std::cout << (g_checks - g_failures) << "/" << g_checks << " controlli superati\n";
    return g_failures == 0 ? 0 : 1;
}
