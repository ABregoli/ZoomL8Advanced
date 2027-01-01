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
// Fase 8: lettura WAV/AIFF/FLAC/MP3/OGG, ricampionamento, lettore di basi
//         (posizione, pausa, spostamento, loop, punti, fine), multitraccia
//         sincronizzata, click al campione giusto, canali virtuali nel mixer,
//         basi e click nel motore e nella registrazione.
// Riascolto e sovraincisione: lettore delle registrazioni, allineamento al
//         campione con ritardo compensato, registrazioni da salvare.
// Effetti d'insert: vedi test_effects.cpp.
// Fase 9: profili per brano (JSON, percorsi, archivio, copie, LOCK,
//         esportazione), scalette, transizioni 50-500 ms, cambio di brano
//         con dissolvenza e precarico.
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

/**
 * @brief Alloca memoria allineata contando le richieste.
 *
 * Sostituisce tutte le forme di new/delete (semplici, array, allineate) in modo coerente, così
 * anche gli strumenti come AddressSanitizer non segnalano accoppiamenti errati.
 * @param n Numero di byte.
 * @param align Allineamento richiesto, 0 per quello predefinito.
 * @return Memoria allocata.
 */
static void* countedAlloc(std::size_t n, std::size_t align)
{
    if(g_countAllocs.load(std::memory_order_relaxed)){
        g_allocs.fetch_add(1);
    }
    if(n == 0){
        n = 1;
    }
    void* p = nullptr;
    if(align <= alignof(std::max_align_t)){
        p = std::malloc(n);
    }
    else{
#if defined(_MSC_VER)
        p = _aligned_malloc(n, align);
#else
        n = (n + align - 1) / align * align;
        p = std::aligned_alloc(align, n);
#endif
    }
    if(!p){
        throw std::bad_alloc();
    }
    return p;
}
/**
 * @brief Libera la memoria ottenuta da countedAlloc.
 * @param p Memoria da liberare.
 * @param align Allineamento richiesto, 0 per quello predefinito.
 */
static void countedFree(void* p, std::size_t align) noexcept
{
#if defined(_MSC_VER)
    if(align > alignof(std::max_align_t)){
        _aligned_free(p);
        return;
    }
#else
    (void)align;
#endif
    std::free(p);
}
/**
 * @brief Alloca memoria contando le richieste.
 * @param n Numero di byte.
 * @return Memoria allocata.
 */
void* operator new(std::size_t n)
{
    return countedAlloc(n, 0);
}
/**
 * @brief Alloca memoria per un array contando le richieste.
 * @param n Numero di byte.
 * @return Memoria allocata.
 */
void* operator new[](std::size_t n)
{
    return countedAlloc(n, 0);
}
/**
 * @brief Alloca memoria allineata contando le richieste.
 * @param n Numero di byte.
 * @param a Allineamento richiesto.
 * @return Memoria allocata.
 */
void* operator new(std::size_t n, std::align_val_t a)
{
    return countedAlloc(n, static_cast<std::size_t>(a));
}
/**
 * @brief Alloca memoria allineata per un array contando le richieste.
 * @param n Numero di byte.
 * @param a Allineamento richiesto.
 * @return Memoria allocata.
 */
void* operator new[](std::size_t n, std::align_val_t a)
{
    return countedAlloc(n, static_cast<std::size_t>(a));
}
/**
 * @brief Alloca memoria senza eccezioni contando le richieste.
 * @param n Numero di byte.
 * @return Memoria allocata, nullptr se non disponibile.
 */
void* operator new(std::size_t n, const std::nothrow_t&) noexcept
{
    try{
        return countedAlloc(n, 0);
    }
    catch(...){
        return nullptr;
    }
}
/**
 * @brief Alloca memoria per un array senza eccezioni contando le richieste.
 * @param n Numero di byte.
 * @return Memoria allocata, nullptr se non disponibile.
 */
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept
{
    try{
        return countedAlloc(n, 0);
    }
    catch(...){
        return nullptr;
    }
}
/**
 * @brief Libera la memoria allocata senza eccezioni.
 * @param p Memoria da liberare.
 */
void operator delete(void* p, const std::nothrow_t&) noexcept
{
    countedFree(p, 0);
}
/**
 * @brief Libera la memoria di un array allocata senza eccezioni.
 * @param p Memoria da liberare.
 */
void operator delete[](void* p, const std::nothrow_t&) noexcept
{
    countedFree(p, 0);
}
/**
 * @brief Libera la memoria.
 * @param p Memoria da liberare.
 */
void operator delete(void* p) noexcept
{
    countedFree(p, 0);
}
/**
 * @brief Libera la memoria di un array.
 * @param p Memoria da liberare.
 */
void operator delete[](void* p) noexcept
{
    countedFree(p, 0);
}
/**
 * @brief Libera la memoria di dimensione nota.
 * @param p Memoria da liberare.
 */
void operator delete(void* p, std::size_t) noexcept
{
    countedFree(p, 0);
}
/**
 * @brief Libera la memoria di un array di dimensione nota.
 * @param p Memoria da liberare.
 */
void operator delete[](void* p, std::size_t) noexcept
{
    countedFree(p, 0);
}
/**
 * @brief Libera la memoria allineata.
 * @param p Memoria da liberare.
 * @param a Allineamento richiesto.
 */
void operator delete(void* p, std::align_val_t a) noexcept
{
    countedFree(p, static_cast<std::size_t>(a));
}
/**
 * @brief Libera la memoria allineata di un array.
 * @param p Memoria da liberare.
 * @param a Allineamento richiesto.
 */
void operator delete[](void* p, std::align_val_t a) noexcept
{
    countedFree(p, static_cast<std::size_t>(a));
}
/**
 * @brief Libera la memoria allineata di dimensione nota.
 * @param p Memoria da liberare.
 * @param a Allineamento richiesto.
 */
void operator delete(void* p, std::size_t, std::align_val_t a) noexcept
{
    countedFree(p, static_cast<std::size_t>(a));
}
/**
 * @brief Libera la memoria allineata di un array di dimensione nota.
 * @param p Memoria da liberare.
 * @param a Allineamento richiesto.
 */
void operator delete[](void* p, std::size_t, std::align_val_t a) noexcept
{
    countedFree(p, static_cast<std::size_t>(a));
}

int g_failures = 0;  // usati anche da test_remote.cpp
int g_checks = 0;

#define CHECK(cond)                                                                 \
    do{                                                                            \
        ++g_checks;                                                                 \
        if(!(cond)){                                                               \
            ++g_failures;                                                           \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; \
        }                                                                           \
    } while(0)

/**
 * @brief Verifica i valori predefiniti della configurazione.
 */
static void testDefaults()
{
    zl8::AppConfig cfg;
    CHECK(cfg.version == zl8::kConfigVersion);
    CHECK(cfg.audio.sampleRate == 48000);
    CHECK(cfg.audio.demoMode);
    CHECK(zl8::sanitizeConfig(cfg).empty());
}

/**
 * @brief Verifica che la configurazione si rilegga identica.
 */
static void testRoundTrip()
{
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

/**
 * @brief Verifica le versioni dei file di configurazione.
 */
static void testVersioning()
{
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

/**
 * @brief Verifica la correzione dei valori non validi.
 */
static void testSanitize()
{
    zl8::AppConfig cfg;
    auto r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,
        "audio":{"api":"boh","sampleRate":22050,"bufferFrames":300,"demoMode":"si"},
        "ui":{"width":100,"height":100}})",
                              cfg);
    CHECK(r.ok);
    CHECK(r.warnings.size() == 5);  // tipo demoMode, api, sampleRate, buffer, ui
    CHECK(cfg.audio.api == "auto");
    CHECK(cfg.audio.sampleRate == 48000);
    CHECK(cfg.audio.bufferFrames == 512);
    CHECK(cfg.audio.demoMode);  // tipo errato -> predefinito
    CHECK(cfg.ui.width == 1920);

    zl8::AppConfig big;
    big.audio.bufferFrames = 100000;
    zl8::sanitizeConfig(big);
    CHECK(big.audio.bufferFrames == zl8::kMaxBufferFrames);
}

/**
 * @brief Restituisce il contenuto di un file.
 * @param p Percorso del file.
 * @return Il contenuto di un file.
 */
static std::string readAll(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

/**
 * @brief Verifica le sessioni di impostazioni.
 */
static void testSettingsSession()
{
    const fs::path cfg = fs::temp_directory_path() / "zl8_test_sessione" / "config";
    std::error_code ec;
    fs::remove_all(cfg.parent_path(), ec);
    fs::create_directories(cfg);
    {
        std::ofstream(cfg / "user.json") << "A";
    }
    {
        std::ofstream(cfg / "mixer.json") << "M1";
    }

    // Avvio regolare: nessuna modifica.
    CHECK(!zl8::settingsSessionInterrupted(cfg));
    zl8::beginSettingsSession(cfg);
    CHECK(zl8::settingsSessionInterrupted(cfg));
    CHECK(!zl8::userSettingsChanged(cfg));

    // Modifiche durante l'uso e chiusura con "Non salvare": si torna alle salvate.
    {
        std::ofstream(cfg / "user.json") << "B";
    }
    CHECK(zl8::autosaveMixer(cfg, "M2"));
    CHECK(zl8::userSettingsChanged(cfg));
    zl8::revertSettings(cfg);
    CHECK(readAll(cfg / "user.json") == "A");
    CHECK(readAll(cfg / "mixer.json") == "M1");
    CHECK(!fs::exists(cfg / "mixer.autosave.json"));
    zl8::endSettingsSession(cfg);
    CHECK(!zl8::settingsSessionInterrupted(cfg));

    // "Salva": le modifiche diventano le salvate.
    zl8::beginSettingsSession(cfg);
    {
        std::ofstream(cfg / "user.json") << "C";
    }
    CHECK(zl8::commitSettings(cfg, "M3"));
    CHECK(!zl8::userSettingsChanged(cfg));
    CHECK(readAll(cfg / "mixer.json") == "M3");
    {
        std::ofstream(cfg / "user.json") << "D";
    }
    zl8::revertSettings(cfg);
    CHECK(readAll(cfg / "user.json") == "C");
    zl8::endSettingsSession(cfg);

    // Chiusura forzata: al riavvio le modifiche si possono recuperare...
    zl8::beginSettingsSession(cfg);
    {
        std::ofstream(cfg / "user.json") << "E";
    }
    CHECK(zl8::autosaveMixer(cfg, "M4"));
    CHECK(zl8::settingsSessionInterrupted(cfg));
    CHECK(zl8::interruptedSessionHasChanges(cfg));
    CHECK(zl8::recoverSettings(cfg));
    CHECK(readAll(cfg / "user.json") == "E");
    CHECK(readAll(cfg / "mixer.json") == "M4");
    CHECK(!zl8::interruptedSessionHasChanges(cfg));
    zl8::beginSettingsSession(cfg);
    // ...oppure scartare.
    CHECK(zl8::autosaveMixer(cfg, "M5"));
    CHECK(zl8::interruptedSessionHasChanges(cfg));
    zl8::revertSettings(cfg);
    CHECK(readAll(cfg / "mixer.json") == "M4");
    CHECK(!zl8::interruptedSessionHasChanges(cfg));
    zl8::endSettingsSession(cfg);

    // user.json assente all'inizio: "Non salvare" lo elimina di nuovo.
    fs::remove_all(cfg, ec);
    fs::create_directories(cfg);
    zl8::beginSettingsSession(cfg);
    {
        std::ofstream(cfg / "user.json") << "F";
    }
    CHECK(zl8::userSettingsChanged(cfg));
    zl8::revertSettings(cfg);
    CHECK(!fs::exists(cfg / "user.json"));
    zl8::endSettingsSession(cfg);
    fs::remove_all(cfg.parent_path(), ec);
}

/**
 * @brief Verifica file e cartelle dei dati.
 */
static void testFilesAndPaths()
{
    const fs::path tmp = fs::temp_directory_path() / "zl8_test_paths";
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp / "config");

    zl8::AppConfig def;
    def.audio.bufferFrames = 64;
    std::string err;
    CHECK(zl8::saveConfig(tmp / "config" / "default.json", def, err));
    // Senza cartella globale (o in modalità portabile) la radice è quella del programma.
    CHECK(zl8::findDataRoot(tmp / "ZoomL8Advanced", fs::path()) == tmp);
    {
        // Cartella globale: le impostazioni attuali vengono portate al primo avvio
        // e non vengono più toccate dalle versioni successive.
        const fs::path prog = tmp / "programma";
        const fs::path glob = tmp / "globale";
        fs::create_directories(prog / "config");
        fs::create_directories(prog / "Profiles" / "Effetti");
        fs::create_directories(prog / "Recordings" / "Sessione_1");
        fs::copy_file(tmp / "config" / "default.json", prog / "config" / "default.json");
        {
            std::ofstream(prog / "config" / "user.json") << "{\"vecchio\":1}";
        }
        {
            std::ofstream(prog / "config" / "mixer.json") << "{\"mixer\":1}";
        }
        {
            std::ofstream(prog / "config" / "chiusura.log") << "log";
        }
        {
            std::ofstream(prog / "Profiles" / "Effetti" / "mio.json") << "{}";
        }
        {
            std::ofstream(prog / "Recordings" / "Sessione_1" / "a.wav") << "x";
        }
        CHECK(zl8::findDataRoot(prog / "ZoomL8Advanced", glob) == glob);
        CHECK(fs::exists(glob / "config" / "default.json"));
        CHECK(fs::exists(glob / "config" / "user.json"));
        CHECK(fs::exists(glob / "config" / "mixer.json"));
        CHECK(!fs::exists(glob / "config" / "chiusura.log"));
        CHECK(fs::exists(glob / "Profiles" / "Effetti" / "mio.json"));
        CHECK(fs::exists(glob / "Recordings" / "Sessione_1" / "a.wav"));
        CHECK(!fs::exists(prog / "Recordings" / "Sessione_1"));
        CHECK(fs::exists(glob / "config" / "migrazione.log"));
        // Nuova versione con impostazioni diverse accanto all'eseguibile:
        // quelle globali restano, il modello default.json si aggiorna.
        {
            std::ofstream(glob / "config" / "user.json") << "{\"nuovo\":1}";
        }
        {
            std::ofstream(prog / "config" / "user.json") << "{\"vecchio\":2}";
        }
        {
            std::ofstream(prog / "config" / "default.json") << "{\"modello\":2}";
        }
        CHECK(zl8::findDataRoot(prog / "ZoomL8Advanced", glob) == glob);
        std::ifstream u(glob / "config" / "user.json");
        std::string us((std::istreambuf_iterator<char>(u)), std::istreambuf_iterator<char>());
        CHECK(us == "{\"nuovo\":1}");
        std::ifstream d(glob / "config" / "default.json");
        std::string ds((std::istreambuf_iterator<char>(d)), std::istreambuf_iterator<char>());
        CHECK(ds == "{\"modello\":2}");
        // Modalità portabile: file "portable" accanto all'eseguibile.
        {
            std::ofstream(prog / "portable") << "";
        }
        CHECK(zl8::findDataRoot(prog / "ZoomL8Advanced", glob) == prog);
        fs::remove(prog / "portable");
        CHECK(!zl8::migrateUserData(prog, glob));  // già migrato: nessuna copia
    }
#ifndef _WIN32
    {
        // Programma installato: dati utente in $XDG_DATA_HOME/ZoomL8Advanced.
        const fs::path inst = tmp / "prefisso";
        fs::create_directories(inst / "bin");
        fs::create_directories(inst / "share" / "zoom-l8-advanced" / "config");
        fs::copy_file(tmp / "config" / "default.json", inst / "share" / "zoom-l8-advanced" / "config" / "default.json");
        const char* old = std::getenv("XDG_DATA_HOME");
        const std::string saved = old ? old : "";
        setenv("XDG_DATA_HOME", (tmp / "xdg").c_str(), 1);
        const auto cwd = fs::current_path();
        fs::current_path(inst / "bin");  // la cartella corrente non deve contare
        unsetenv("ZL8_DATA_DIR");
        const auto root = zl8::findDataRoot(inst / "bin" / "ZoomL8Advanced");
        fs::current_path(cwd);
        CHECK(root == tmp / "xdg" / "ZoomL8Advanced");
        CHECK(fs::exists(root / "config" / "default.json"));
        if(old){
            setenv("XDG_DATA_HOME", saved.c_str(), 1);
        }
        else{
            unsetenv("XDG_DATA_HOME");
        }
    }
#endif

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
    {
        std::ofstream(paths.userConfig) << "{ rotto";
    }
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

/**
 * @brief Verifica la coda a singolo produttore e consumatore.
 */
static void testSpscRing()
{
    bool threw = false;
    try{
        zl8::SpscRing<char> huge(static_cast<size_t>(-1));
    }
    catch(const std::length_error&){
        threw = true;
    }
    CHECK(threw);  // capacità impossibile: errore, non un ciclo infinito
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
        while(v < N){
            int chunk[64];
            int k = 0;
            for(; k < 64 && v + k < N; ++k){
                chunk[k] = v + k;
            }
            v += static_cast<int>(q.push(chunk, static_cast<size_t>(k)));
        }
    });
    int expected = 0;
    bool ordered = true;
    while(expected < N){
        int buf[100];
        const size_t n = q.pop(buf, 100);
        for(size_t i = 0; i < n; ++i){
            if(buf[i] != expected){
                ordered = false;  // nessun corto circuito: expected avanza sempre
            }
            ++expected;
        }
    }
    prod.join();
    CHECK(ordered);
}

static const zl8::MixerProfile* const kL8 = &zl8::referenceMixer();

/**
 * @brief Verifica il riconoscimento dei dispositivi.
 */
static void testDeviceRecognition()
{
    using D = zl8::ZoomL8Device;
    auto id = [](const char* name) {
        const auto* p = zl8::detectMixer(name);
        return p ? std::string(p->id) : std::string();
    };
    CHECK(id("ZOOM L-8") == "zoom-l8");
    CHECK(id("ZOOM L-8 ASIO Driver") == "zoom-l8");
    CHECK(id("LiveTrak L-8: USB Audio (hw:2,0)") == "zoom-l8");
    CHECK(id("Zoom L8") == "zoom-l8");
    CHECK(id("Ingresso (L-8)") == "zoom-l8");
    CHECK(id("Focusrite USB ASIO").empty());
    CHECK(id("Realtek High Definition Audio").empty());
    CHECK(id("Vol-8 Mixer").empty());  // "l-8" dentro un'altra parola
    CHECK(id("ZOOM L-80").empty());
    CHECK(id("Model L8").empty());         // "L8" senza Zoom/LiveTrak
    CHECK(id("ZoomAudioDevice").empty());  // l'app di videoconferenza
    // Altri modelli: i nomi simili non si confondono.
    CHECK(id("ZOOM L6 Driver") == "zoom-l6" && id("ZOOM L6max Driver") == "zoom-l6max");
    CHECK(id("ZOOM L-12 ASIO") == "zoom-l12" && id("ZOOM L12next Driver") == "zoom-l12next");
    CHECK(id("ZOOM L-20") == "zoom-l20" && id("ZOOM L-20R") == "zoom-l20r");
    CHECK(id("ZOOM UAC-2") == "zoom-uac2" && id("ZOOM UAC-232") == "zoom-uac232" && id("ZOOM UAC-8") == "zoom-uac8");
    CHECK(id("ZOOM H6 Audio") == "zoom-h6" && id("ZOOM H6essential") == "zoom-h6essential");
    CHECK(id("ZOOM F8n Pro") == "zoom-f8npro" && id("ZOOM F8n") == "zoom-f8n");
    CHECK(id("H6 headset").empty());
    CHECK(id("Soundcraft Signature 12 MTK") == "soundcraft-12mtk" && id("Model 12") == "tascam-model12");

    std::vector<zl8::AudioDeviceInfo> devs(3);
    devs[0].name = "Realtek";
    devs[0].inputs = 2;
    devs[0].outputs = 2;
    devs[0].defaultInput = true;
    devs[0].defaultOutput = true;
    devs[1].name = "ZOOM L-8";
    devs[1].inputs = 12;
    devs[1].outputs = 4;
    devs[1].mixer = kL8;
    devs[2].name = "Solo uscita";
    devs[2].outputs = 8;
    auto l8 = D::findMixer(devs);
    CHECK(l8 && l8->name == "ZOOM L-8");
    auto def = D::findByName(devs, "", true);
    CHECK(def && def->name == "Realtek");
    auto part = D::findByName(devs, "zoom", true);
    CHECK(part && part->name == "ZOOM L-8");
    CHECK(!D::findByName(devs, "Solo uscita", true));  // nessun ingresso
    CHECK(D::findByName(devs, "Solo uscita", false).has_value());
    {
        // Ricerca parziale per parola intera: "L-8" non trova "USB L-80 Interface".
        std::vector<zl8::AudioDeviceInfo> d2(2);
        d2[0].name = "USB L-80 Interface";
        d2[0].inputs = 2;
        d2[0].outputs = 2;
        d2[1].name = "ZOOM L-8 ASIO";
        d2[1].inputs = 12;
        d2[1].outputs = 4;
        auto f = D::findByName(d2, "L-8", true);
        CHECK(f && f->name == "ZOOM L-8 ASIO");
        CHECK(!D::findByName(d2, "L-", true));
    }
    {
        // Un mixer LiveTrak viene prima di un'interfaccia Zoom con più ingressi.
        auto d3 = devs;
        d3[0].mixer = zl8::findMixerProfile("zoom-uac8");
        d3[0].inputs = 18;
        CHECK(D::findMixer(d3)->name == "ZOOM L-8");
        d3[1].mixer = nullptr;
        CHECK(D::findMixer(d3)->name == "Realtek");
    }
    devs[1].mixer = nullptr;
    CHECK(!D::findMixer(devs));

    CHECK(zl8::mixerInputName(kL8, 0) == "MASTER L");
    CHECK(zl8::mixerInputName(kL8, 2) == "CH1");
    CHECK(zl8::mixerInputName(kL8, 11) == "CH8 R");
    CHECK(zl8::mixerInputName(kL8, 12) == "In 13");
    CHECK(zl8::mixerInputName(nullptr, 0) == "In 1");
    CHECK(zl8::mixerOutputName(kL8, 0) == "USB1 > CH7 L");
    CHECK(zl8::mixerOutputName(nullptr, 3) == "Out 4");
    CHECK(zl8::mixerOutputName(zl8::findMixerProfile("zoom-l12"), 3) == "USB4 > CH12");
    CHECK(zl8::returnRoutingLabel(kL8) == "RITORNO CH7 / CH8");
}

/**
 * @brief Restituisce i nomi degli ingressi di un modello.
 * @param p Modello di mixer.
 * @return I nomi degli ingressi di un modello.
 */
static std::vector<std::string> inputNames(const zl8::MixerProfile* p)
{
    std::vector<std::string> v;
    for(unsigned i = 0; i < p->inputs; ++i){
        v.push_back(zl8::mixerInputName(p, i));
    }
    return v;
}

/**
 * @brief Verifica il catalogo dei modelli e le diverse disposizioni di canali.
 *
 * Catalogo dei modelli e mixer con disposizioni di canali diverse.
 */
static void testMixerModels()
{
    using zl8::findMixerProfile;
    std::vector<std::string_view> ids;
    for(const auto& p : zl8::mixerCatalog()){
        CHECK(std::find(ids.begin(), ids.end(), p.id) == ids.end());
        ids.push_back(p.id);
        CHECK(findMixerProfile(p.id) == &p);
        CHECK(p.inputs <= zl8::kPhysicalMaxChannels);
        CHECK((p.kind == zl8::DeviceKind::LiveTrak) == (p.layout != nullptr));
        if(!p.layout){
            continue;
        }
        const auto& l = *p.layout;
        CHECK(l.inputs.size() == p.inputs);
        CHECK(std::string(l.inputs[l.masterLeft]) == "MASTER L" && std::string(l.inputs[l.masterLeft + 1]) == "MASTER R");
        // Nessun nome doppio; i ritorni sono coppie L/R con il nome del loro canale.
        for(size_t i = 0; i < l.inputs.size(); ++i){
            for(size_t k = 0; k < i; ++k){
                CHECK(std::string(l.inputs[i]) != l.inputs[k]);
            }
        }
        for(const auto& r : l.returns){
            const auto first = static_cast<size_t>(r.firstInput);
            CHECK(l.side(first) == -1 && l.side(first + 1) == 1);
            const std::string ch(r.channel);
            CHECK(std::string(l.inputs[first]).rfind(ch.substr(0, ch.find('/')), 0) == 0);
        }
        // Protezione dagli anelli e ritorno, per ogni mixer.
        zl8::MixerModel m;
        m.setChannels(inputNames(&p), &p);
        CHECK(m.size() == p.inputs);
        for(size_t i = 0; i < m.size(); ++i){
            CHECK(m.channel(i).mute == l.isMaster(i));
        }
        CHECK(m.applyReturnRouting(p.outputs) == 2);
        for(unsigned b = 0; b < 2; ++b){
            CHECK(m.monitorLoopWarning(b).empty());
            unsigned open = 0;
            for(size_t i = 0; i < m.size(); ++i){
                const bool on = m.monitor(b).sends[i].levelDb > zl8::kFaderMinDb;
                CHECK(on == !(l.isMaster(i) || l.isReturn(i)));
                open += on;
            }
            CHECK(open == p.inputs - 6);
            m.monitor(b).sends[l.masterLeft].levelDb = 0.0f;
            CHECK(!m.monitorLoopWarning(b).empty());
            m.monitor(b).sends[l.masterLeft].levelDb = zl8::kFaderMinDb;
            m.monitor(b).sends[static_cast<size_t>(l.returns[b].firstInput)].levelDb = 0.0f;
            CHECK(!m.monitorLoopWarning(b).empty());
        }
    }

    // Scelta del modello.
    const auto* l12 = findMixerProfile("zoom-l12");
    const auto* l12mf = findMixerProfile("zoom-l12-master12");
    const auto* l6 = findMixerProfile("zoom-l6");
    CHECK(zl8::chooseMixer("auto", l12, 14) == l12);
    CHECK(zl8::chooseMixer("zoom-l12-master12", l12, 14) == l12mf);
    CHECK(zl8::chooseMixer("zoom-l12", kL8, 12) == kL8);         // collegato un altro mixer
    CHECK(zl8::chooseMixer("zoom-l12", nullptr, 14) == l12);     // nome sconosciuto, canali giusti
    CHECK(zl8::chooseMixer("zoom-l12", nullptr, 2) == nullptr);  // scheda del PC
    CHECK(zl8::chooseMixer("generic", kL8, 12) == nullptr);
    CHECK(zl8::chooseMixer("auto", l6, 2)->id == "zoom-stereo-mix");
    CHECK(zl8::chooseMixer("auto", l12, 2) == l12);  // L-12 su WASAPI: CH1 e CH2
    {
        zl8::MixerModel m;
        const auto* st = zl8::chooseMixer("auto", l6, 2);
        m.setChannels({"MASTER L", "MASTER R"}, st);
        CHECK(m.channel(0).mute && m.channel(1).mute && m.applyReturnRouting(2) == 0);
        CHECK(zl8::mixerOutputName(st, 0) == "Out 1" && zl8::returnRoutingLabel(st) == "RITORNO USB");
    }

    // Cambio di mixer: i canali con lo stesso nome portano le impostazioni, i
    // MASTER restano in MUTE; tornando indietro si ritrova tutto.
    zl8::MixerModel m;
    m.setChannels(inputNames(kL8), kL8);
    m.channel(2).faderDb = -7.0f;  // CH1
    m.channel(2).label = "Voce";
    m.channel(9).faderDb = -9.0f;           // CH7 R: non esiste sullo L-12
    m.channel(0).mute = false;              // scelta dell'utente sullo L-8
    m.monitor(1).sends[3].levelDb = -4.0f;  // CH2
    const std::string l8File = m.toJson();
    m.setChannels(inputNames(l12), l12);
    CHECK(m.size() == 14 && m.channel(0).name == "CH1" && m.channel(0).faderDb == -7.0f && m.channel(0).label == "Voce");
    CHECK(!m.channel(0).mute && !m.channel(1).mute && m.channel(12).mute && m.channel(13).mute);
    CHECK(m.monitor(1).sends[1].levelDb == -4.0f && m.monitor(1).sends[3].levelDb == zl8::kFaderMinDb);
    m.channel(4).faderDb = -11.0f;
    const std::string both = m.toJson();
    m.setChannels({}, nullptr);  // motore fermo: nessun cambio di modello
    CHECK(m.mixer() == l12);
    m.setChannels(inputNames(kL8), kL8);
    CHECK(m.size() == 12 && m.channel(9).faderDb == -9.0f && !m.channel(0).mute && m.channel(6).faderDb == 0.0f);
    m.setChannels(inputNames(l12), l12);
    CHECK(m.channel(4).faderDb == -11.0f);

    // File salvato con un altro mixer: mai i MASTER aperti al posto sbagliato.
    std::string err;
    zl8::MixerModel n;
    n.setChannels(inputNames(l6), l6);  // 12 ingressi come lo L-8, ma MASTER in fondo
    CHECK(n.fromJson(l8File, err));
    CHECK(n.mixer() == l6 && n.size() == 12);
    CHECK(n.channel(0).name == "CH1" && n.channel(0).faderDb == -7.0f && !n.channel(0).mute);
    CHECK(n.channel(10).name == "MASTER L" && n.channel(10).mute && n.channel(11).mute);
    n.setChannels(inputNames(kL8), kL8);  // le impostazioni dello L-8 non sono andate perse
    CHECK(n.channel(9).faderDb == -9.0f);
    // Lo stesso per un file precedente ai modelli (senza "mixerModel").
    auto old = nlohmann::json::parse(l8File);
    old.erase("mixerModel");
    old.erase("otherModels");
    zl8::MixerModel q;
    q.setChannels(inputNames(l6), l6);
    CHECK(q.fromJson(old.dump(), err) && q.channel(0).faderDb == -7.0f && q.channel(10).mute);
    zl8::MixerModel same;
    same.setChannels(inputNames(kL8), kL8);
    CHECK(same.fromJson(old.dump(), err) && same.channel(2).faderDb == -7.0f && same.toJson() == l8File);
    // File con due modelli: ognuno ritrova le sue impostazioni.
    zl8::MixerModel r;
    r.setChannels(inputNames(kL8), kL8);
    CHECK(r.fromJson(both, err));
    CHECK(r.channel(9).faderDb == -9.0f);
    r.setChannels(inputNames(l12), l12);
    CHECK(r.channel(4).faderDb == -11.0f && r.toJson() == both);
    // File rovinato: errore e modello invariato.
    auto bad = nlohmann::json::parse(l8File);
    bad["channels"][0]["faderDb"] = "forte";
    const std::string before = r.toJson();
    CHECK(!r.fromJson(bad.dump(), err) && r.toJson() == before);
    bad = nlohmann::json::parse(l8File);
    bad["otherModels"] = {{"zoom-l20", {{"channels", 3}, {"sends", {1, 2}}}}, {"inventato", 5}};
    CHECK(r.fromJson(bad.dump(), err));

    // I monitor sui ritorni seguono i nomi del mixer collegato; quelli scelti no.
    {
        zl8::MixerModel w;
        w.setChannels(inputNames(kL8), kL8);
        w.applyReturnRouting(4);
        w.monitor(1).name = "Batterista";
        const std::string saved = w.toJson();
        w.setChannels(inputNames(l6), l6);
        CHECK(w.monitor(0).name == "RITORNO CH5" && w.monitor(1).name == "Batterista");
        w.setChannels(inputNames(kL8), kL8);
        CHECK(w.monitor(0).name == "RITORNO CH7");
        zl8::MixerModel f;
        f.setChannels(inputNames(l6), l6);
        CHECK(f.fromJson(saved, err) && f.monitor(0).name == "RITORNO CH5");
    }

    // DEMO con lo L-20: tutti i 22 ingressi, nomi giusti e nessun anello.
    zl8::AudioEngine e;
    zl8::AudioSettings s;
    s.mixerModel = "zoom-l20";
    CHECK(e.start(s, err));
    CHECK(e.inputChannels() == 22 && e.inputChannelName(19) == "CH20" && e.inputChannelName(20) == "MASTER L");
    CHECK(e.status().mixer == findMixerProfile("zoom-l20"));
    e.stop();

    zl8::AppConfig cfg;
    CHECK(zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,"audio":{"mixerModel":"zoom-l12"}})", cfg).ok);
    CHECK(cfg.audio.mixerModel == "zoom-l12");
    CHECK(zl8::configToJson(cfg).find("zoom-l12") != std::string::npos);
    cfg.audio.mixerModel = "inventato";
    CHECK(!zl8::sanitizeConfig(cfg).empty() && cfg.audio.mixerModel == "auto");
}

/**
 * @brief Verifica il limiter di uscita.
 */
static void testLimiter()
{
    zl8::OutputLimiter lim;
    lim.prepare(48000, -0.3f);
    const float ceiling = std::pow(10.0f, -0.3f / 20.0f);
    std::vector<float> a(4800), b(4800);
    for(size_t i = 0; i < a.size(); ++i){
        a[i] = 4.0f * std::sin(0.05f * static_cast<float>(i));
        b[i] = (i == 100) ? 1e9f : 0.1f;
    }
    b[200] = std::nanf("");
    float* ch[2] = {a.data(), b.data()};
    lim.process(ch, 2, 4800);
    bool within = true;
    for(size_t i = 0; i < a.size(); ++i){
        within = within && std::fabs(a[i]) <= ceiling + 1e-6f && std::fabs(b[i]) <= ceiling + 1e-6f && b[i] == b[i];
    }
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

/**
 * @brief Motore di prova offline con loopback a ritardo noto.
 *
 * Esegue il motore offline con un loopback a ritardo noto (uscita 0 -> ingresso 0).
 */
typedef struct OfflineRig
{
    zl8::AudioEngine e;
    unsigned nIn = 12, nOut = 4, frames = 256;
    std::vector<float> in, out, delayLine;
    size_t delay = 0, pos = 0;
    /**
     * @brief Crea un oggetto OfflineRig.
     * @param loopDelay Ritardo del loopback in campioni.
     */
    OfflineRig(size_t loopDelay)
        : delay(loopDelay)
    {
        e.prepare(48000, 4096, nIn, nOut);
        in.assign(nIn * frames, 0.0f);
        out.assign(nOut * frames, 0.0f);
        delayLine.assign(loopDelay + 1, 0.0f);
    }
    /**
     * @brief Elabora una serie di blocchi con l'ingresso generato.
     *
     * sig(ch, frameIndex) genera l'ingresso; l'uscita 0 rientra su in 0 con ritardo.
     * @param blocks Numero di blocchi da elaborare.
     * @param sig Funzione che genera l'ingresso.
     */
    template <typename F>
    void run(unsigned blocks, F sig)
    {
        for(unsigned b = 0; b < blocks; ++b){
            for(unsigned c = 0; c < nIn; ++c){
                for(unsigned i = 0; i < frames; ++i){
                    in[c * frames + i] = sig(c, pos + i);
                }
            }
            if(delay){
                // Il ritardo è applicato campione per campione al blocco
                // precedente: inserisce l'uscita già prodotta nella linea.
                for(unsigned i = 0; i < frames; ++i){
                    const size_t idx = (pos + i) % delayLine.size();
                    in[i] += delayLine[idx];
                }
            }
            e.process(in.data(), out.data(), frames, false, false);
            if(delay){
                for(unsigned i = 0; i < frames; ++i){
                    const size_t idx = (pos + i + delay) % delayLine.size();
                    delayLine[idx] = out[i];
                }
            }
            pos += frames;
        }
    }
} OfflineRig;

/**
 * @brief Verifica i misuratori e il tono di prova.
 */
static void testMetersAndTone()
{
    OfflineRig rig(0);
    const double w = 6.283185307179586 * 1000.0 / 48000.0;
    rig.run(200, [&](unsigned c, size_t n) { return c == 2 ? 0.5f * static_cast<float>(std::sin(w * n)) : 0.0f; });
    auto m = rig.e.readInputMeter(2);
    CHECK(std::fabs(m.peak - 0.5f) < 0.01f);
    CHECK(std::fabs(m.rms - 0.35355f) < 0.01f);
    CHECK(!m.clip);
    CHECK(rig.e.readInputMeter(3).peak == 0.0f);
    CHECK(rig.e.readInputMeter(2).peak == 0.0f);  // il picco si azzera alla lettura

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

/**
 * @brief Verifica la misura di latenza.
 */
static void testLatencyMeasurement()
{
    // Loopback offline con ritardo noto: la misura deve restituirlo esatto.
    for(size_t delay : {256u, 300u, 1000u, 4000u}){
        OfflineRig rig(delay);
        std::string err;
        CHECK(rig.e.startLatencyMeasurement(0, 0, err));
        double ms = 0;
        unsigned frames = 0;
        auto ls = zl8::AudioEngine::LatencyState::Running;
        for(int b = 0; b < 400 && ls == zl8::AudioEngine::LatencyState::Running; ++b){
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
        for(int k = 0; k < 2; ++k){
            CHECK(rig.e.startLatencyMeasurement(0, 0, err));
            double ms = 0;
            auto ls = zl8::AudioEngine::LatencyState::Running;
            while(buffers[k] < 400 && ls == zl8::AudioEngine::LatencyState::Running){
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
        for(int b = 0; b < 100 && st == zl8::AudioEngine::LatencyState::Running; ++b){
            noisy.run(1, [](unsigned c, size_t n) { return c == 4 ? 0.9f * static_cast<float>(std::sin(0.05 * n)) : 0.0f; });
            st = noisy.e.pollLatency(lms, lfr);
        }
        CHECK(st == zl8::AudioEngine::LatencyState::TooNoisy);
    }
    // Nessun ritorno: timeout.
    OfflineRig rig(0);
    std::string err;
    CHECK(rig.e.startLatencyMeasurement(0, 0, err));
    CHECK(!rig.e.startLatencyMeasurement(0, 0, err));  // già in corso
    double ms = 0;
    unsigned frames = 0;
    auto ls = zl8::AudioEngine::LatencyState::Running;
    for(int b = 0; b < 600 && ls == zl8::AudioEngine::LatencyState::Running; ++b){
        rig.run(1, [](unsigned, size_t) { return 0.0f; });
        ls = rig.e.pollLatency(ms, frames);
    }
    CHECK(ls == zl8::AudioEngine::LatencyState::TimedOut);
    CHECK(!rig.e.startLatencyMeasurement(9, 0, err));  // uscita inesistente
    {
        // Avvio hardware fallito (dispositivo inesistente): nessuna misura accettata.
        zl8::AudioEngine hw;
        hw.prepare(48000, 512, 2, 2);  // canali rimasti da una preparazione precedente
        zl8::AudioSettings hs;
        hs.demoMode = false;
        hs.api = "auto";
        hs.inputDevice = hs.outputDevice = "ZL8-dispositivo-inesistente-xyz";
        std::string herr;
        CHECK(!hw.start(hs, herr));
        CHECK(!hw.startLatencyMeasurement(0, 0, herr));
    }
}

/**
 * @brief Verifica la misura di latenza con un motore DEMO reale.
 *
 * Accesso alla misura senza stream: un motore DEMO reale.
 */
static void testDemoEngine()
{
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
        CHECK(!bad.analyzer().threadRunning());  // nessun thread lasciato attivo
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
    for(int i = 0; i < 300 && ls == zl8::AudioEngine::LatencyState::Running; ++i){
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ls = e.pollLatency(ms, frames);
    }
    CHECK(ls == zl8::AudioEngine::LatencyState::Done);
    CHECK(frames == 128);

    // Ingresso troppo rumoroso (CH1 della DEMO è una sinusoide forte).
    CHECK(e.startLatencyMeasurement(0, 2, err));
    ls = zl8::AudioEngine::LatencyState::Running;
    for(int i = 0; i < 300 && ls == zl8::AudioEngine::LatencyState::Running; ++i){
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

/**
 * @brief Verifica guadagni, pan e scala dei fader.
 */
static void testGainsAndPan()
{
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
    zl8::panGains(5.0f, l, r);  // fuori range: limitato
    CHECK(std::fabs(r - 1.0f) < 1e-6f);
    bool constantPower = true;
    for(float p = -1.0f; p <= 1.0f; p += 0.1f){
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
    for(float p = 0.01f; p <= 1.0f; p += 0.01f){
        const float db = zl8::faderPosToDb(p);
        roundTrip = roundTrip && std::fabs(zl8::faderDbToPos(db) - p) < 1e-4f;
        monotonic = monotonic && db > prev;
        prev = db;
    }
    CHECK(roundTrip);
    CHECK(monotonic);
}

/**
 * @brief Verifica il modello del mixer.
 */
static void testMixerModel()
{
    std::vector<std::string> names;
    for(unsigned i = 0; i < 12; ++i){
        names.push_back(zl8::mixerInputName(kL8, i));
    }
    zl8::MixerModel m;
    m.setChannels(names, kL8);
    CHECK(m.size() == 12);
    CHECK(m.channel(0).mute && m.channel(1).mute);  // MASTER L/R: protezione dall'anello
    CHECK(!m.channel(2).mute);
    CHECK(m.channel(8).pan == -1.0f && m.channel(9).pan == 1.0f);
    CHECK(m.channel(2).name == "CH1");

    auto s = m.snapshot();
    CHECK(s.channels == 12);
    CHECK(s.gainL[0] == 0.0f && s.gainR[0] == 0.0f);  // in mute
    CHECK(std::fabs(s.gainL[2] - 0.70711f) < 1e-4f);  // 0 dB, centro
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

    // Stesso mixer con più canali: le impostazioni di quelli esistenti restano
    // (il cambio di modello è in testMixerModels).
    m.setChannels(std::vector<std::string>(16, "x"), kL8);
    CHECK(m.size() == 16 && m.channel(3).faderDb < -6.0f && m.channel(15).name == "x");
    m.setChannels(names, kL8);
    CHECK(m.size() == 12);

    // JSON andata e ritorno.
    m.channel(5).name = "Voce";
    m.channel(5).solo = true;
    m.master().outLeft = 2;
    m.master().outRight = -1;
    zl8::MixerModel back;
    back.setChannels(names, kL8);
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
        "channels":[{"faderDb":-3},{"faderDb":"alto"}]})",
                         err));
    CHECK(back.channel(0).faderDb == zl8::kFaderMaxDb && back.channel(1).faderDb == before);

    // Canali in più nel file (altro dispositivo): non usati, ma conservati nel
    // file e ripristinati con un dispositivo più grande.
    zl8::MixerModel small;
    small.setChannels({"a", "b"}, nullptr);
    zl8::MixerModel big;
    big.setChannels(std::vector<std::string>(8, "z"), nullptr);
    big.channel(6).faderDb = -17.0f;
    big.channel(6).name = "Tastiera";
    CHECK(small.fromJson(big.toJson(), err));
    CHECK(small.size() == 2 && small.channel(0).name == "z");
    {
        zl8::MixerModel again;
        again.setChannels(std::vector<std::string>(8, "n"), nullptr);
        CHECK(again.fromJson(small.toJson(), err));  // il file riscritto ha ancora 8 canali
        CHECK(again.channel(6).faderDb == -17.0f && again.channel(6).name == "Tastiera");
        zl8::MixerModel grow = small;
        grow.setChannels(std::vector<std::string>(8, "n"), nullptr);
        CHECK(grow.channel(6).faderDb == -17.0f && grow.channel(7).name == "z");
        grow.setChannels({"a"}, nullptr);  // ridotto e poi di nuovo grande
        grow.setChannels(std::vector<std::string>(8, "n"), nullptr);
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

/**
 * @brief Verifica il triplo buffer.
 */
static void testTripleBuffer()
{
    zl8::TripleBuffer<int> tb;
    int v = -1;
    CHECK(!tb.read(v));
    tb.write(1);
    tb.write(2);
    CHECK(tb.read(v) && v == 2);  // sempre l'ultimo valore
    CHECK(!tb.read(v));
    tb.write(3);
    CHECK(tb.read(v) && v == 3);

    /**
     * @brief Coppia di valori che devono restare uguali.
     */
    typedef struct Pair
    {
        long a = 0, b = 0;
    } Pair;
    zl8::TripleBuffer<Pair> pb;
    std::atomic<bool> done{false};
    std::thread writer([&] {
        for(long i = 1; i <= 200000; ++i){
            pb.write(Pair{i, i * 2});
        }
        done = true;
    });
    bool consistent = true, monotonic = true;
    long last = 0;
    Pair p;
    while(!done){
        if(pb.read(p)){
            consistent = consistent && p.b == p.a * 2;
            monotonic = monotonic && p.a > last;
            last = p.a;
        }
    }
    writer.join();
    if(pb.read(p)){
        last = p.a;
    }
    CHECK(consistent);
    CHECK(monotonic);
    CHECK(last == 200000);
}

/**
 * @brief Verifica il mixaggio del motore.
 */
static void testEngineMixing()
{
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    for(size_t i = 0; i < 12; ++i){
        m.channel(i).mute = (i != 2);
    }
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
    CHECK(std::fabs(rig.out[3 * 256 + 100] - 0.70711f) < 1e-4f);  // L + R sommati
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
    for(int b = 0; b < 4; ++b){
        rig.run(1, [](unsigned c, size_t) { return c == 2 ? 1.0f : 0.0f; });
        for(unsigned i = 0; i < 256; ++i){
            maxStep = std::max(maxStep, std::fabs(rig.out[i] - prev));
            prev = rig.out[i];
        }
    }
    CHECK(maxStep < 0.0025f);        // 0,707 in 480 campioni = 0,0015 per campione
    CHECK(std::fabs(prev) < 1e-6f);  // dopo 10 ms il canale è muto
    // Avvio: il mixer sale in rampa dal silenzio (snapshot pubblicato prima di prepare).
    zl8::AudioEngine e;
    m.channel(2).mute = false;
    e.setMixer(m.snapshot());
    e.prepare(48000, 4096, 12, 4);
    std::vector<float> in(12 * 256, 0.0f), out(4 * 256, 0.0f);
    for(unsigned i = 0; i < 256; ++i){
        in[2 * 256 + i] = 1.0f;
    }
    e.process(in.data(), out.data(), 256, false, false);
    CHECK(out[0] < 0.01f);     // primo campione quasi muto
    CHECK(out[255] > out[0]);  // poi sale
}

// --- Fase 4: analizzatori ----------------------------------------------------
/**
 * @brief Genera un blocco di sinusoide.
 * @param n Numero di campioni.
 * @param hz Frequenza in Hz.
 * @param amp Ampiezza del segnale.
 * @param sr Frequenza di campionamento in Hz.
 * @param phase Fase iniziale in radianti.
 * @return Campioni generati.
 */
static std::vector<float> sineBlock(unsigned n, double hz, double amp, unsigned sr, double phase = 0.3)
{
    std::vector<float> v(n);
    for(unsigned i = 0; i < n; ++i){
        v[i] = static_cast<float>(amp * std::sin(2.0 * 3.14159265358979 * hz * i / sr + phase));
    }
    return v;
}

/**
 * @brief Verifica la FFT.
 */
static void testSpectrumCore()
{
    for(unsigned n : zl8::kFftSizes){
        zl8::SpectrumCore core;
        core.prepare(n);
        CHECK(core.size() == n && core.bins() == n / 2 + 1);
        std::vector<float> p(core.bins()), db(core.bins());
        // Sinusoide centrata su un bin: livello esatto (0 dBFS e -12 dBFS).
        const unsigned sr = 48000, k = n / 16;
        const double binHz = static_cast<double>(sr) / n;
        for(double ampDb : {0.0, -12.0}){
            auto x = sineBlock(n, k * binHz, std::pow(10.0, ampDb / 20.0), sr);
            core.compute(x.data(), p.data());
            CHECK(std::fabs(zl8::powerToDb(p[k]) - ampDb) < 0.01);
            unsigned best = 0;
            for(unsigned i = 1; i < core.bins(); ++i){
                if(p[i] > p[best]){
                    best = i;
                }
            }
            CHECK(best == k);
        }
        // Sinusoide fra due bin (1 kHz): frequenza e livello dall'interpolazione.
        auto x = sineBlock(n, 1000.0, 0.5, sr);
        core.compute(x.data(), p.data());
        for(unsigned i = 0; i < core.bins(); ++i){
            db[i] = zl8::powerToDb(p[i]);
        }
        auto peaks = zl8::findSpectrumPeaks(db.data(), core.bins(), n, sr, 3, -80.0f);
        CHECK(!peaks.empty());
        if(!peaks.empty()){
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
        for(unsigned i = 0; i < n; ++i){
            a[i] += b[i];
        }
        std::vector<float> p(core.bins()), db(core.bins());
        core.compute(a.data(), p.data());
        for(unsigned i = 0; i < core.bins(); ++i){
            db[i] = zl8::powerToDb(p[i]);
        }
        auto peaks = zl8::findSpectrumPeaks(db.data(), core.bins(), n, sr, 5, -60.0f);
        CHECK(peaks.size() >= 2);
        if(peaks.size() >= 2){
            CHECK(std::fabs(peaks[0].hz - 220.0f) < 1.0f);
            CHECK(std::fabs(peaks[1].hz - 3150.0f) < 2.0f);
            CHECK(std::fabs(peaks[1].db - (-20.0f)) < 0.6f);
        }
    }
}

/**
 * @brief Verifica l'analizzatore di spettro.
 */
static void testSpectrumAnalyzer()
{
    const unsigned sr = 48000;
    zl8::SpectrumAnalyzer an;
    zl8::AnalyzerSettings st;
    st.fftSize = 4096;
    st.averagingMs = 0;  // nessuna media: lo spettro segue subito l'ingresso
    st.peakHoldSec = 0;  // tenuta infinita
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
    for(unsigned off = 0; off + 256 <= blk.size(); off += 256){
        an.push(3, blk.data() + off, 256);
    }
    CHECK(an.analyzeNow() > 0);
    CHECK(an.read(3, f));
    CHECK(f.valid && f.fftSize == 4096 && f.sampleRate == sr && f.avgDb.size() == 2049);
    CHECK(!f.peaks.empty() && std::fabs(f.peaks[0].hz - 2000.0f) < 2.0f);
    CHECK(!f.peaks.empty() && std::fabs(f.peaks[0].db - (-6.02f)) < 0.5f);
    const uint64_t serial = f.serial;
    const unsigned k2k = static_cast<unsigned>(2000.0 * 4096 / sr + 0.5);

    // Il segnale cessa: la media scende, il peak hold (infinito) resta.
    std::vector<float> zero(sr / 2, 0.0f);
    for(unsigned off = 0; off + 256 <= zero.size(); off += 256){
        an.push(3, zero.data() + off, 256);
    }
    an.analyzeNow();
    CHECK(an.read(3, f) && f.serial > serial);
    CHECK(f.avgDb[k2k] < -100.0f);
    CHECK(f.holdDb[k2k] > -10.0f);
    // Reset del peak hold.
    an.resetPeakHold(3);
    for(unsigned off = 0; off + 256 <= 8192; off += 256){
        an.push(3, zero.data() + off, 256);
    }
    an.analyzeNow();
    CHECK(an.read(3, f) && f.holdDb[k2k] < -100.0f);

    // Media temporale: con 1 s la media sale gradualmente.
    st.averagingMs = 1000;
    an.setSettings(st);
    an.analyzeNow();
    for(unsigned off = 0; off + 256 <= 4800; off += 256){
        an.push(3, blk.data() + off, 256);
    }
    an.analyzeNow();
    CHECK(an.read(3, f) && f.avgDb[k2k] < -6.5f && f.avgDb[k2k] > -60.0f);

    // Cambio della dimensione FFT: lo stato riparte.
    st.fftSize = 1024;
    an.setSettings(st);
    an.analyzeNow();
    CHECK(!an.read(3, f));
    for(unsigned off = 0; off + 256 <= blk.size(); off += 256){
        an.push(3, blk.data() + off, 256);
    }
    an.analyzeNow();
    CHECK(an.read(3, f) && f.fftSize == 1024 && f.avgDb.size() == 513);

    // Disattivazione: il risultato sparisce.
    an.setEnabled(3, false);
    an.analyzeNow();
    CHECK(!an.read(3, f));

    // Thread di analisi reale.
    an.setEnabled(5, true);
    an.startThread();
    for(unsigned off = 0; off + 256 <= blk.size(); off += 256){
        an.push(5, blk.data() + off, 256);
    }
    bool got = false;
    for(int i = 0; i < 200 && !got; ++i){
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

/**
 * @brief Verifica l'analizzatore nel motore.
 */
static void testEngineAnalyzer()
{
    OfflineRig rig(0);
    rig.e.analyzer().setEnabled(2, true);
    rig.run(40, [](unsigned c, size_t n) { return c == 2 ? 0.25f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 440.0 * n / 48000.0)) : 0.0f; });
    rig.e.analyzer().analyzeNow();
    zl8::SpectrumFrame f;
    CHECK(rig.e.analyzer().read(2, f));
    CHECK(!f.peaks.empty() && std::fabs(f.peaks[0].hz - 440.0f) < 2.0f);
    CHECK(!rig.e.analyzer().read(3, f));  // ingresso non attivo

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


// --- Secondo monitor: spettro del Master, spettrogramma, impostazioni -------
/**
 * @brief Verifica spettro, spettrogramma e impostazioni del secondo monitor.
 */
static void testSecondScreen()
{
    // Impostazioni: predefinite, andata e ritorno, valori fuori range.
    zl8::AppConfig cfg;
    CHECK(!cfg.secondScreen.enabled && cfg.secondScreen.screen == -1 && cfg.secondScreen.gpu);
    cfg.secondScreen.enabled = true;
    cfg.secondScreen.screen = 1;
    cfg.secondScreen.fullscreen = false;
    cfg.secondScreen.meters = false;
    cfg.secondScreen.spectrogram = false;
    cfg.secondScreen.gpu = false;
    zl8::AppConfig back;
    auto r = zl8::parseConfig(zl8::configToJson(cfg), back);
    CHECK(r.ok && r.warnings.empty());
    CHECK(back.secondScreen.enabled && back.secondScreen.screen == 1 && !back.secondScreen.fullscreen);
    CHECK(!back.secondScreen.meters && back.secondScreen.spectrum && !back.secondScreen.spectrogram && !back.secondScreen.gpu);
    r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,"secondScreen":{"screen":99}})", back);
    CHECK(r.ok && back.secondScreen.screen == -1 && !r.warnings.empty());
    // File senza la sezione (versioni precedenti): valori predefiniti.
    r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1})", back);
    CHECK(r.ok && !back.secondScreen.enabled && back.secondScreen.status && back.secondScreen.spectrum);

    // Riga dello spettrogramma: un picco a 1 kHz cade nella colonna giusta.
    const unsigned sr = 48000, n = 4096;
    std::vector<float> db(n / 2 + 1, -120.0f);
    db[static_cast<size_t>(std::lround(1000.0 * n / sr))] = -10.0f;
    std::vector<float> row;
    zl8::spectrogramRow(db, sr, n, 300, -100.0f, 0.0f, row);
    CHECK(row.size() == 300);
    const auto best = static_cast<unsigned>(std::max_element(row.begin(), row.end()) - row.begin());
    const unsigned expect = static_cast<unsigned>(300.0 * std::log10(1000.0 / 20.0) / std::log10(1000.0));
    CHECK(best + 2 >= expect && best <= expect + 2);
    CHECK(std::fabs(row[best] - 0.9f) < 0.02f);
    CHECK(row[0] == 0.0f && row[299] == 0.0f);  // sotto minDb = 0
    zl8::spectrogramRow({}, sr, n, 10, -100.0f, 0.0f, row);
    CHECK(row.size() == 10 && row[5] == 0.0f);  // nessun dato: riga vuota
    unsigned char cr = 1, cg = 1, cb = 1;
    zl8::heatColor(0.0f, cr, cg, cb);
    CHECK(cr == 0 && cg == 0 && cb == 0);
    zl8::heatColor(1.0f, cr, cg, cb);
    CHECK(cr == 255 && cg == 255 && cb == 255);
    zl8::heatColor(std::nanf(""), cr, cg, cb);
    CHECK(cr == 0 && cg == 0 && cb == 0);

    // Spettro del Master: segue il mixer (canale 2 a 440 Hz nel Master).
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    for(size_t i = 0; i < 12; ++i){
        m.channel(i).mute = (i != 2);
    }
    OfflineRig rig(0);
    rig.e.setMixer(m.snapshot());
    zl8::SpectrumFrame f;
    rig.run(40, [](unsigned c, size_t k) { return c == 2 ? 0.25f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 440.0 * k / 48000.0)) : 0.0f; });
    rig.e.analyzer().analyzeNow();
    CHECK(!rig.e.analyzer().read(zl8::kMasterAnalyzerSource, f));  // spento finché il secondo monitor non lo chiede
    rig.e.analyzer().setEnabled(zl8::kMasterAnalyzerSource, true);
    rig.run(40, [](unsigned c, size_t k) { return c == 2 ? 0.25f * static_cast<float>(std::sin(2.0 * 3.14159265358979 * 440.0 * k / 48000.0)) : 0.0f; });
    rig.e.analyzer().analyzeNow();
    CHECK(rig.e.analyzer().read(zl8::kMasterAnalyzerSource, f));
    CHECK(!f.peaks.empty() && std::fabs(f.peaks[0].hz - 440.0f) < 2.0f);
}

// --- Fase 5: EQ e bus monitor --------------------------------------------------
/**
 * @brief Restituisce il valore efficace di un blocco.
 * @param x Campioni da elaborare.
 * @param n Numero di campioni.
 * @return Il valore efficace di un blocco.
 */
static double rmsOf(const float* x, size_t n)
{
    double a = 0;
    for(size_t i = 0; i < n; ++i){
        a += static_cast<double>(x[i]) * x[i];
    }
    return std::sqrt(a / static_cast<double>(n));
}

/**
 * @brief Verifica i coefficienti dei filtri.
 */
static void testBiquadDesign()
{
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
    CHECK(std::fabs(mag(EqType::Notch, 2500, +6, 20, 2500)) < 0.01);  // notch non amplifica mai
    CHECK(std::fabs(mag(EqType::Notch, 2500, -30, 20, 1500)) < 0.5);  // stretto
    CHECK(std::fabs(mag(EqType::HighPass, 100, 0, 0.7071, 100) + 3.01) < 0.05);
    CHECK(mag(EqType::HighPass, 100, 0, 0.7071, 25) < -22.0);  // 12 dB/ottava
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
    CHECK(std::fabs(zl8::eqResponseDb(eq, 1000, sr)) < 1e-9);  // tutto spento = piatto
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

/**
 * @brief Verifica l'equalizzatore.
 */
static void testEqProcessor()
{
    const unsigned sr = 48000, n = sr;  // 1 s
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
    for(unsigned off = 0; off < n; off += 256){
        if(off == 4096){
            b3.enabled = true;
            b3.gainDb = 12.0f;
            b3.freq = 440.0f;
            p3.setTarget(e3);
        }
        if(off == 16384){
            b3.freq = 3000.0f;
            b3.q = 8.0f;
            p3.setTarget(e3);
        }
        if(off == 32768){
            b3.enabled = false;
            p3.setTarget(e3);
        }
        p3.process(sig.data() + off, nullptr, 256);
    }
    for(unsigned i = 1; i < n; ++i){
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

/**
 * @brief Verifica il modello dei monitor.
 */
static void testMonitorModel()
{
    zl8::MixerModel m;
    std::vector<std::string> names = {"MASTER L", "MASTER R", "CH1", "CH2", "CH3", "CH4", "CH5", "CH6",
                                      "CH7 L", "CH7 R", "CH8 L", "CH8 R"};
    m.setChannels(names, kL8);
    CHECK(m.monitor(0).name == "MONITOR 1" && m.monitor(3).name == "MONITOR 4");
    CHECK(m.monitor(2).sends.size() == 12 && m.monitor(2).sends[5].levelDb == zl8::kFaderMinDb);
    CHECK(m.monitor(0).outLeft == -1 && m.monitor(0).outRight == -1);
    auto snap = m.monitorSnapshot();
    CHECK(snap.channels == 12 && snap.bus[0].gainL[2] == 0.0f);

    m.monitor(0).sends[2].levelDb = 0.0f;      // CH1 a 0 dB, centro
    m.monitor(1).sends[2].levelDb = -6.0206f;  // CH1 a -6 dB nel monitor 2, mono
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
    // Campo per campo: memcmp confronterebbe anche i byte di riempimento, indefiniti.
    for(unsigned b = 0; b < zl8::kMonitorBuses; ++b){
        const auto &p = snap.bus[b], &q = snap2.bus[b];
        CHECK(std::equal(std::begin(p.gainL), std::end(p.gainL), std::begin(q.gainL)));
        CHECK(std::equal(std::begin(p.gainR), std::end(p.gainR), std::begin(q.gainR)));
        CHECK(p.outLeft == q.outLeft && p.outRight == q.outRight && p.mono == q.mono);
        CHECK(p.eq.bypass == q.eq.bypass);
        for(size_t k = 0; k < p.eq.bands.size(); ++k){
            const auto &x = p.eq.bands[k], &y = q.eq.bands[k];
            CHECK(x.type == y.type && x.enabled == y.enabled && x.freq == y.freq && x.gainDb == y.gainDb && x.q == y.q);
        }
    }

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
    for(unsigned c = 0; c < 12; ++c){
        CHECK(snap.bus[0].gainL[c] == 0.0f && snap.bus[0].gainR[c] == 0.0f);
    }

    // Avviso di anello (solo con lo L-8).
    zl8::MixerModel w;
    w.setChannels(names, kL8);
    w.monitor(0).outLeft = 0;
    w.monitor(0).outRight = 1;
    w.monitor(0).sends[2].levelDb = 0.0f;
    CHECK(w.monitorLoopWarning(0).empty());
    w.monitor(0).sends[8].levelDb = -10.0f;  // CH7 L contiene USB 1-2
    CHECK(!w.monitorLoopWarning(0).empty());
    w.monitor(0).outLeft = 2;  // USB 3-4 -> CH8: CH7 ok
    w.monitor(0).outRight = 3;
    CHECK(w.monitorLoopWarning(0).empty());
    w.monitor(0).sends[0].levelDb = 0.0f;  // MASTER L: anello su qualunque uscita
    CHECK(!w.monitorLoopWarning(0).empty());
    w.monitor(0).sends[0].mute = true;
    CHECK(w.monitorLoopWarning(0).empty());
    zl8::MixerModel generic;
    generic.setChannels(names, nullptr);
    generic.monitor(0).outLeft = 0;
    generic.monitor(0).sends[8].levelDb = 0.0f;
    CHECK(generic.monitorLoopWarning(0).empty());
    CHECK(generic.applyReturnRouting(4) == 0);  // solo con lo L-8

    // Ritorno su CH7/CH8: MONITOR 1 -> USB 1-2, MONITOR 2 -> USB 3-4.
    {
        zl8::MixerModel r;
        r.setChannels(names, kL8);
        r.master().outLeft = 0;
        r.master().outRight = 1;
        r.monitor(1).sends[4].levelDb = -6.0f;  // mix già impostato: si conserva
        r.monitor(1).sends[10].levelDb = 0.0f;  // CH8 L: anello, va tolto
        r.monitor(2).outLeft = 2;
        r.monitor(3).outLeft = 6;  // fuori dai ritorni: resta
        CHECK(r.applyReturnRouting(4) == 2);
        CHECK(r.monitor(0).outLeft == 0 && r.monitor(0).outRight == 1);
        CHECK(r.monitor(1).outLeft == 2 && r.monitor(1).outRight == 3);
        CHECK(r.monitor(0).name == "RITORNO CH7" && r.monitor(1).name == "RITORNO CH8");
        for(size_t i = 2; i <= 7; ++i){
            CHECK(r.monitor(0).sends[i].levelDb == -6.0f);
        }
        CHECK(r.monitor(1).sends[4].levelDb == -6.0f && r.monitor(1).sends[2].levelDb == zl8::kFaderMinDb);
        CHECK(r.monitor(1).sends[10].levelDb == zl8::kFaderMinDb);
        CHECK(r.monitorLoopWarning(0).empty() && r.monitorLoopWarning(1).empty());
        CHECK(r.monitor(2).outLeft == -1 && r.monitor(3).outLeft == 6);
        CHECK(r.master().outLeft == -1 && r.master().outRight == -1);
        r.fitOutputs(4);  // il Master resta senza uscita
        CHECK(r.master().outLeft == -1 && r.monitor(1).outRight == 3);
        const auto snap = r.monitorSnapshot();
        CHECK(snap.bus[0].gainL[2] > 0.3f && snap.bus[0].gainL[8] == 0.0f);
        zl8::MixerModel two;
        two.setChannels(names, kL8);
        CHECK(two.applyReturnRouting(2) == 1);
        CHECK(two.monitor(0).outRight == 1 && two.monitor(1).outLeft == -1);
    }

    // JSON: monitor ed EQ fanno il giro completo.
    zl8::MixerModel a;
    a.setChannels(names, kL8);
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
    b.setChannels(names, kL8);
    std::string err;
    CHECK(b.fromJson(a.toJson(), err));
    CHECK(b.monitor(2).name == "Batteria" && b.monitor(2).faderDb == -3.0f && b.monitor(2).outRight == 3);
    CHECK(b.monitor(2).sends[6].levelDb == -12.0f && b.monitor(2).sends[6].pan == 0.5f);
    CHECK(b.monitor(2).eq.bands[zl8::kEqBandHpf].enabled && b.monitor(2).eq.bands[zl8::kEqBandHpf].freq == 120.0f);
    CHECK(b.monitor(2).eq.bands[zl8::kEqBandFirstNotch + 1].freq == 2480.0f && b.monitor(2).eq.bypass);
    CHECK(b.monitor(0).name == "MONITOR 1");

    // File della Fase 3 (v1, senza monitor): accettato, monitor invariati.
    zl8::MixerModel c;
    c.setChannels(names, kL8);
    CHECK(c.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":1,"channels":[{"faderDb":-5}]})", err));
    CHECK(c.channel(0).faderDb == -5.0f && c.monitor(1).name == "MONITOR 2");
    // Tipo errato nei monitor: rifiutato, modello invariato.
    CHECK(!c.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":2,"channels":[{"faderDb":-20}],"monitors":[{"faderDb":"forte"}]})", err));
    CHECK(c.channel(0).faderDb == -5.0f);

    // Preset di un singolo bus.
    const std::string preset = a.monitorToJson(2);
    zl8::MixerModel d;
    d.setChannels(names, kL8);
    CHECK(d.monitorFromJson(0, preset, err));
    CHECK(d.monitor(0).name == "Batteria" && d.monitor(0).sends[6].levelDb == -12.0f);
    CHECK(d.monitor(2).name == "MONITOR 3");
    CHECK(!d.monitorFromJson(1, a.toJson(), err));  // file del mixer, non un preset
    CHECK(!d.monitorFromJson(1, R"({"format":"ZoomL8Advanced.MonitorPreset","version":1,"bus":{"name":"X","faderDb":"x"}})", err));
    CHECK(d.monitor(1).name == "MONITOR 2");  // preset rifiutato: bus invariato

    // Mandate di canali che il dispositivo non ha: conservate e ripristinate.
    {
        zl8::MixerModel big;
        big.setChannels(std::vector<std::string>(14, "x"), nullptr);
        big.monitor(3).sends[13].levelDb = -7.0f;
        zl8::MixerModel smallM;
        smallM.setChannels(names, nullptr);
        CHECK(smallM.fromJson(big.toJson(), err) && smallM.monitor(3).sends.size() == 12);
        zl8::MixerModel again;
        again.setChannels(std::vector<std::string>(14, "y"), nullptr);
        CHECK(again.fromJson(smallM.toJson(), err) && again.monitor(3).sends[13].levelDb == -7.0f);
        // Un preset salvato con 13 canali non cancella la mandata nascosta del 14°.
        zl8::MixerModel p13;
        p13.setChannels(std::vector<std::string>(13, "z"), nullptr);
        CHECK(smallM.monitorFromJson(3, p13.monitorToJson(3), err));
        smallM.setChannels(std::vector<std::string>(14, "y"), nullptr);
        CHECK(smallM.monitor(3).sends[13].levelDb == -7.0f);
    }

    // Uscite salvate per un dispositivo con più uscite.
    d.monitor(0).outLeft = 7;
    d.fitOutputs(4);
    CHECK(d.monitor(0).outLeft == -1);
    d.fitOutputs(8);  // dispositivo di nuovo con 8 uscite: torna la scelta
    CHECK(d.monitor(0).outLeft == 7);
}

/**
 * @brief Verifica i monitor nel motore.
 */
static void testEngineMonitors()
{
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    for(size_t i = 0; i < 12; ++i){
        m.channel(i).mute = true;  // Master muto
    }
    m.monitor(0).sends[2].levelDb = 0.0f;  // ch 2 -> monitor 1 su uscite 3-4
    m.monitor(0).outLeft = 2;
    m.monitor(0).outRight = 3;
    m.monitor(1).sends[5].levelDb = 0.0f;  // ch 5 -> monitor 2 mono su uscita 2
    m.monitor(1).mono = true;
    m.monitor(1).outLeft = 1;
    OfflineRig rig(0);
    rig.e.setMixer(m.snapshot());
    rig.e.setMonitors(m.monitorSnapshot());
    rig.e.analyzer().setEnabled(zl8::kMonitorSourceBase, true);
    auto sig = [](unsigned c, size_t) { return c == 2 ? 0.5f : c == 5 ? 0.25f
                                                                      : 0.0f; };
    rig.run(10, sig);
    CHECK(std::fabs(rig.out[0 * 256 + 100]) < 1e-6f);             // Master muto
    CHECK(std::fabs(rig.out[2 * 256 + 100] - 0.35355f) < 1e-4f);  // monitor 1 L
    CHECK(std::fabs(rig.out[3 * 256 + 100] - 0.35355f) < 1e-4f);  // monitor 1 R
    CHECK(std::fabs(rig.out[1 * 256 + 100] - 0.25f) < 1e-4f);     // monitor 2 mono
    auto mm = rig.e.readMonitorMeter(0, 1);
    CHECK(std::fabs(mm.peak - 0.35355f) < 1e-3f);
    CHECK(std::fabs(rig.e.readMonitorMeter(1, 1).peak - 0.25f) < 1e-3f);  // mono: anche R
    CHECK(rig.e.readMonitorMeter(2, 0).peak == 0.0f);

    // Il Master cambia (riattivato, fader e mute): i monitor no.
    for(size_t i = 0; i < 12; ++i){
        m.channel(i).mute = false;
    }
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
    for(unsigned i = 1; i < 256; ++i){
        maxStep = std::max(maxStep, std::fabs(rig.out[2 * 256 + i] - rig.out[2 * 256 + i - 1]));
    }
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
    CHECK(rmsOf(&rig.out[2 * 256], 256) < 0.35355 * 0.0316);  // < -30 dB

    // Analisi del bus monitor.
    rig.e.analyzer().analyzeNow();
    zl8::SpectrumFrame f;
    CHECK(rig.e.analyzer().read(zl8::kMonitorSourceBase, f));
}

/**
 * @brief Verifica che l'elaborazione non allochi memoria.
 */
static void testNoAllocationInProcess()
{
    OfflineRig rig(0);
    rig.e.setTestTone(0, 440.0f, -12.0f);
    for(unsigned c = 0; c < 12; ++c){
        rig.e.analyzer().setEnabled(c, true);  // push nel callback
    }
    {
        zl8::MixerModel mm;
        mm.setChannels(std::vector<std::string>(12, "ch"), nullptr);
        mm.channel(3).faderDb = -6.0f;
        rig.e.setMixer(mm.snapshot());
        for(size_t b = 0; b < zl8::kMonitorBuses; ++b){
            mm.monitor(b).sends[3].levelDb = -3.0f;
            mm.monitor(b).outLeft = static_cast<int>(b % 4);
            for(auto& band : mm.monitor(b).eq.bands){
                band.enabled = true;
            }
        }
        mm.monitor(1).mono = true;
        rig.e.setMonitors(mm.monitorSnapshot());
        // Effetti: tutti i blocchi accesi su due canali.
        for(size_t c : {3u, 5u}){
            auto& fx = mm.channel(c).fx;
            fx = zl8::builtinFxPresets().back().fx;
            fx.comp.on = fx.body.on = fx.drive.on = fx.tone.on = true;
        }
        rig.e.setEffects(mm.fxSnapshot());
        rig.e.analyzer().setEnabled(zl8::kMonitorSourceBase + 1, true);
    }
    rig.run(2, [](unsigned, size_t) { return 0.1f; });  // riscaldamento
    g_allocs = 0;
    g_countAllocs = true;
    rig.run(500, [](unsigned c, size_t n) { return 0.2f * static_cast<float>(std::sin(0.01 * n * (c + 1))); });
    g_countAllocs = false;
    CHECK(g_allocs.load() == 0);
}

// --- Fase 6: anti-Larsen ---------------------------------------------------
namespace {
/**
 * @brief Analizza un segnale generato a blocchi e passa gli spettri (mediati come nell'analizzatore, ~300 ms) al rilevatore. gen(n) restituisce il campione n.
 * @param gen Funzione che genera il segnale.
 * @param seconds Durata in secondi.
 * @param sensitivity Sensibilità del rilevatore, 0..1.
 * @return Rilevatore dopo l'analisi.
 */
template <class Gen>
zl8::FeedbackDetector runDetector(Gen gen, double seconds, float sensitivity = 0.5f)
{
    const unsigned sr = 48000, n = 4096, hop = 1600;
    zl8::SpectrumCore core;
    core.prepare(n);
    zl8::FeedbackDetector det;
    det.setSensitivity(sensitivity);
    std::vector<float> win(n), power(core.bins()), avg(core.bins(), 0.0f), db(core.bins()), raw(core.bins());
    const float a = 1.0f - std::exp(-static_cast<float>(hop) / (0.3f * sr));
    bool first = true;
    for(size_t start = 0; start + n < static_cast<size_t>(seconds * sr); start += hop){
        for(unsigned i = 0; i < n; ++i){
            win[i] = gen(start + i);
        }
        core.compute(win.data(), power.data());
        for(unsigned k = 0; k < core.bins(); ++k){
            avg[k] = first ? power[k] : avg[k] + a * (power[k] - avg[k]);
            db[k] = zl8::powerToDb(avg[k]);
            raw[k] = zl8::powerToDb(power[k]);
        }
        first = false;
        det.update(db.data(), core.bins(), n, sr, static_cast<double>(start + n) / sr, raw.data());
    }
    return det;
}

/**
 * @brief Generatore di rumore riproducibile.
 */
typedef struct Noise
{
    uint32_t s = 12345;
    /**
     * @brief Genera il campione successivo.
     * @return Campione fra -1 e 1.
     */
    float next()
    {
        s = s * 1664525u + 1013904223u;
        return static_cast<float>(s >> 8) / 8388608.0f - 1.0f;
    }
} Noise;

/**
 * @brief Genera un campione di una nota con 5 armoniche decrescenti.
 *
 * Nota "musicale" con 5 armoniche decrescenti.
 * @param f Frequenza in Hz.
 * @param t Istante in secondi.
 * @param amp Ampiezza della fondamentale.
 * @return Campione della nota.
 */
float note(double f, double t, float amp)
{
    float v = 0;
    for(int h = 1; h <= 5; ++h){
        v += amp / static_cast<float>(h) * static_cast<float>(std::sin(2 * kPi * f * h * t));
    }
    return v;
}
}  // namespace

/**
 * @brief Verifica il rilevamento del Larsen e i notch automatici.
 */
static void testAntiLarsen()
{
    constexpr double sr = 48000.0;
    // 1. Musica che cambia ogni 0,4 s + rumore + Larsen a 2637 Hz che cresce.
    {
        static const double notes[] = {110.0, 146.83, 164.81, 196.0, 220.0, 261.63, 293.66, 329.63};
        std::vector<float> sig(static_cast<size_t>(6 * sr));
        Noise nz;
        for(size_t i = 0; i < sig.size(); ++i){
            const double t = i / sr;
            const size_t seg = static_cast<size_t>(t / 0.4);
            float v = 0.002f * nz.next();
            v += note(notes[seg % 8], t, 0.08f) + note(notes[(seg * 3 + 2) % 8] * 2, t, 0.05f);
            if(t > 1.0){
                const float amp = 0.003f * std::pow(10.0f, static_cast<float>(std::min(t - 1.0, 3.0)) / 3.0f * 1.5f);
                v += amp * static_cast<float>(std::sin(2 * kPi * 2637.0 * t));
            }
            sig[i] = v;
        }
        auto det = runDetector([&](size_t i) { return sig[i]; }, 6.0);
        const auto sus = det.suspects();
        CHECK(!sus.empty());
        bool found = false, music = false;
        for(const auto& c : sus){
            if(std::fabs(c.hz - 2637.0f) < 2637.0f * 0.01f){
                found = true;
            }
            else{
                music = true;
            }
        }
        CHECK(found);
        CHECK(!music);  // nessuna nota della musica scambiata per Larsen
    }
    // 2. Accordo d'organo tenuto 5 s (Do-Mi-Sol con armoniche): non è Larsen.
    {
        Noise nz;
        auto det = runDetector([&](size_t i) {
            const double t = i / sr;
            return 0.002f * nz.next() + note(261.63, t, 0.06f) + note(329.63, t, 0.06f) + note(392.0, t, 0.06f);
        },
                               5.0);
        CHECK(det.suspects().empty());
        CHECK(!det.candidates().empty());  // i picchi ci sono, ma esclusi come armoniche
    }
    // 3. Nota senza armoniche che si spegne (10 dB/s): non è Larsen.
    {
        Noise nz;
        auto det = runDetector([&](size_t i) {
            const double t = i / sr;
            return 0.0005f * nz.next() +
                   0.3f * std::pow(10.0f, static_cast<float>(-10.0 * t / 20.0)) * static_cast<float>(std::sin(2 * kPi * 880.0 * t));
        },
                               4.0, 1.0f);
        CHECK(det.suspects().empty());
    }
    // 3b. Larsen reale (microfono davanti alla cassa): cresce in fretta e poi
    // satura, quindi la distorsione aggiunge armoniche dispari (3a, 5a). Prima
    // veniva scambiato per una nota musicale ed escluso.
    for(const double fb : {1250.0, 3150.0}){
        Noise nz;
        auto det = runDetector([&](size_t i) {
            const double t = i / sr;
            float v = 0.003f * nz.next();
            if(t > 0.5){
                const float drive = 0.02f * std::pow(10.0f, static_cast<float>(std::min(t - 0.5, 0.8)) * 2.5f);
                v += 0.9f * std::tanh(drive * static_cast<float>(std::sin(2 * kPi * fb * t)));
            }
            return v;
        },
                               4.0);
        const auto sus = det.suspects();
        CHECK(!sus.empty());
        CHECK(!sus.empty() && std::fabs(sus[0].hz - fb) < fb * 0.01);
        for(const auto& c : sus){
            CHECK(std::fabs(c.hz - fb) < fb * 0.01);  // le armoniche non sono Larsen a sé
        }
    }
    // 3c. Larsen in basso (160 Hz): la mediana attorno al picco va presa su
    // abbastanza bin anche dove 1/3 di ottava è più stretto della finestra FFT.
    {
        Noise nz;
        auto det = runDetector([&](size_t i) {
            const double t = i / sr;
            float v = 0.003f * nz.next();
            if(t > 0.5){
                v += std::min(0.5f, 0.01f * std::pow(10.0f, static_cast<float>(t - 0.5) * 1.5f)) *
                     static_cast<float>(std::sin(2 * kPi * 160.0 * t));
            }
            return v;
        },
                               4.0);
        const auto sus = det.suspects();
        CHECK(!sus.empty() && std::fabs(sus[0].hz - 160.0f) < 3.0f);
    }
    // 3d. Larsen sopra una voce/musica continua: trovato in meno di 1,5 s da
    // quando supera il resto (crescita rapida a frequenza ferma).
    {
        static const double notes[] = {196.0, 220.0, 246.94, 261.63};
        Noise nz;
        double firstAt = -1;
        const unsigned srI = 48000, n = 4096, hop = 1600;
        zl8::SpectrumCore core;
        core.prepare(n);
        zl8::FeedbackDetector d;
        std::vector<float> win(n), power(core.bins()), avg(core.bins(), 0.0f), db(core.bins());
        const float a = 1.0f - std::exp(-static_cast<float>(hop) / (0.3f * srI));
        std::vector<float> sig(static_cast<size_t>(5 * sr));
        for(size_t i = 0; i < sig.size(); ++i){
            const double t = i / sr;
            float v = 0.002f * nz.next() + note(notes[static_cast<size_t>(t / 0.5) % 4], t, 0.05f);
            if(t > 1.0){
                v += std::min(0.6f, 0.002f * std::pow(10.0f, static_cast<float>(t - 1.0) * 2.0f)) *
                     static_cast<float>(std::sin(2 * kPi * 2000.0 * t));
            }
            sig[i] = v;
        }
        for(size_t start = 0; start + n < sig.size(); start += hop){
            for(unsigned i = 0; i < n; ++i){
                win[i] = sig[start + i];
            }
            core.compute(win.data(), power.data());
            for(unsigned k = 0; k < core.bins(); ++k){
                avg[k] = start == 0 ? power[k] : avg[k] + a * (power[k] - avg[k]);
                db[k] = zl8::powerToDb(avg[k]);
            }
            const double t = static_cast<double>(start + n) / sr;
            d.update(db.data(), core.bins(), n, srI, t);
            for(const auto& c : d.suspects()){
                if(firstAt < 0 && std::fabs(c.hz - 2000.0f) < 20.0f){
                    firstAt = t;
                }
            }
        }
        // Il Larsen supera la musica verso 1,6 s.
        CHECK(firstAt > 0 && firstAt < 3.2);
        for(const auto& c : d.suspects()){
            CHECK(std::fabs(c.hz - 2000.0f) < 20.0f);  // nessuna nota scambiata per Larsen
        }
    }
    // 3e. Voce tenuta con vibrato (±30 cent, 5 Hz): non è Larsen.
    {
        Noise nz;
        double ph = 0;
        auto det = runDetector([&](size_t i) {
            const double t = i / sr;
            const double f = 440.0 * std::pow(2.0, 0.3 / 12.0 * std::sin(2 * kPi * 5.0 * t));
            ph += 2 * kPi * f / sr;
            return 0.002f * nz.next() + 0.2f * static_cast<float>(std::sin(ph));
        },
                               4.0, 1.0f);
        CHECK(det.suspects().empty());
    }
    // 3f. Unione dei sospetti di un'uscita e dei suoi ingressi.
    {
        auto mk = [](float hz, float score) { zl8::FeedbackCandidate c; c.hz = hz; c.score = score; c.feedback = true; return c; };
        auto m = zl8::mergeFeedbackCandidates({mk(1000.0f, 0.7f), mk(3000.0f, 0.9f)}, {mk(1020.0f, 0.95f), mk(500.0f, 0.5f)});
        CHECK(m.size() == 3);
        CHECK(m.size() == 3 && m[0].hz == 1020.0f && m[1].hz == 3000.0f && m[2].hz == 500.0f);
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
        CHECK(eq.bands[static_cast<size_t>(i)].gainDb == -10.0f);  // limite
        for(unsigned k = 1; k < zl8::kEqNotches; ++k){
            CHECK(zl8::applyFeedbackNotch(eq, 100.0f * (k + 1) * 1.3f, -6, 20, -3, -12) == static_cast<int>(zl8::kEqBandFirstNotch + k));
        }
        CHECK(zl8::applyFeedbackNotch(eq, 15000.0f, -6, 20, -3, -12) == -1);  // nessuna banda libera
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
            for(float h : hz){
                zl8::FeedbackCandidate c;
                c.hz = h;
                c.feedback = true;
                v.push_back(c);
            }
            return v;
        };
        zl8::FeedbackAutoNotcher an;
        CHECK(an.step(eq, sus({1000.0f, 2500.0f, 3500.0f, 5000.0f}), s, 0.0));
        CHECK(user.gainDb == -4.0f);         // notch dell'utente non toccato
        CHECK(an.ownedBands().size() == 2);  // massimo 2 automatici
        const auto b = an.ownedBands()[0];
        CHECK(eq.bands[b].enabled && eq.bands[b].gainDb == -6.0f && eq.bands[b].q == zl8::kSuggestedNotchQ);
        CHECK(!an.step(eq, sus({2500.0f}), s, 0.5));  // meno di 1 s: non scende
        CHECK(an.step(eq, sus({2500.0f}), s, 1.0));
        CHECK(eq.bands[b].gainDb == -9.0f);
        CHECK(!an.step(eq, sus({2500.0f}), s, 3.0));  // già al massimo
        s.mode = zl8::AntiLarsenMode::Assist;
        CHECK(!an.step(eq, sus({7000.0f}), s, 4.0));  // in modalità assistita non cambia nulla
        an.clear(eq);
        CHECK(!eq.bands[b].enabled && user.enabled && an.ownedBands().empty());
    }
    // 7. Configurazione.
    {
        zl8::AppConfig c;
        auto r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,
            "antiLarsen":{"mode":"auto","sensitivity":0.8,"maxAutoFilters":6,"maxCutDb":-18}})",
                                  c);
        CHECK(r.ok && r.warnings.empty());
        CHECK(c.antiLarsen.mode == zl8::AntiLarsenMode::Auto && c.antiLarsen.maxAutoFilters == 6 &&
              c.antiLarsen.maxCutDb == -18.0f && std::fabs(c.antiLarsen.sensitivity - 0.8f) < 1e-6f);
        zl8::AppConfig back;
        CHECK(zl8::parseConfig(zl8::configToJson(c), back).ok && back.antiLarsen.mode == zl8::AntiLarsenMode::Auto);
        r = zl8::parseConfig(R"({"format":"ZoomL8Advanced.Config","version":1,
            "antiLarsen":{"mode":"boh","sensitivity":3,"maxAutoFilters":0,"maxCutDb":-90}})",
                             c);
        CHECK(r.ok && r.warnings.size() == 4);
        CHECK(c.antiLarsen.mode == zl8::AntiLarsenMode::Assist && c.antiLarsen.sensitivity == 0.5f &&
              c.antiLarsen.maxAutoFilters == 4 && c.antiLarsen.maxCutDb == -12.0f);
    }
}

// --- Fase 7: registrazione ---------------------------------------------------
namespace {
/**
 * @brief Cartella temporanea eliminata alla distruzione.
 */
typedef struct TempDir
{
    fs::path path;
    /**
     * @brief Crea un oggetto TempDir.
     * @param tag Testo inserito nel nome della cartella.
     */
    explicit TempDir(const char* tag)
    {
        path = fs::temp_directory_path() /
               (std::string("zl8_") + tag + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(path);
    }
    /**
     * @brief Libera le risorse dell'oggetto.
     */
    ~TempDir()
    {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
} TempDir;

/**
 * @brief Legge un file WAV.
 * @param file Percorso del file.
 * @param channels Numero di canali letti dal file.
 * @param rate Frequenza di campionamento letta dal file.
 * @param bits Bit per campione letti dal file.
 * @return Campioni interlacciati.
 */
std::vector<float> readWav(const fs::path& file, unsigned& channels, unsigned& rate, unsigned& bits)
{
    drwav wav;
    std::vector<float> data;
    if(!drwav_init_file(&wav, file.string().c_str(), nullptr)){
        return data;
    }
    channels = wav.channels;
    rate = wav.sampleRate;
    bits = wav.bitsPerSample;
    data.resize(static_cast<size_t>(wav.totalPCMFrameCount) * wav.channels);
    const auto got = drwav_read_pcm_frames_f32(&wav, wav.totalPCMFrameCount, data.data());
    data.resize(static_cast<size_t>(got) * wav.channels);
    drwav_uninit(&wav);
    return data;
}

/**
 * @brief Segnale di prova: ogni ingresso ha una sinusoide diversa e riconoscibile.
 * @param c Indice del canale.
 * @param n Indice del campione.
 * @return Campione del segnale.
 */
float recSig(unsigned c, size_t n)
{
    return 0.25f * static_cast<float>(std::sin(0.013 * static_cast<double>(n) * (c + 1) + 0.1 * c));
}

/**
 * @brief Restituisce le sorgenti usate nei test di registrazione.
 * @return Le sorgenti usate nei test di registrazione.
 */
std::vector<zl8::RecordSource> recSources()
{
    using K = zl8::TapKind;
    return {{K::Input, 0, 1, "In 1"}, {K::Input, 2, 1, "In/3"}, {K::Master, 0, 2, "Master"}, {K::Monitor, 0, 2, "Monitor 1"}};
}

/**
 * @brief Imposta mixer e monitor per i test di registrazione.
 * @param rig Motore di prova.
 */
void setupRecMixer(OfflineRig& rig)
{
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    for(size_t i = 0; i < 12; ++i){
        m.channel(i).mute = (i != 2);
    }
    m.monitor(0).sends[0].levelDb = 0.0f;  // monitor 1: solo l'ingresso 1, pan centro
    for(size_t i = 1; i < 12; ++i){
        m.monitor(0).sends[i].mute = true;
    }
    rig.e.setMixer(m.snapshot());
    rig.e.setMonitors(m.monitorSnapshot());
    rig.run(4, [](unsigned, size_t) { return 0.0f; });  // rampe completate
    rig.pos = 0;
}
}  // namespace

/**
 * @brief Verifica nomi, cartelle e descrizioni delle sessioni.
 */
static void testSessionHelpers()
{
    CHECK(zl8::sanitizeSessionName("Prova: a/b*c?") == "Prova_ a_b_c_");
    CHECK(zl8::sanitizeSessionName("..").empty());
    CHECK(zl8::sanitizeSessionName("con") == "_con");
    // Riservati su Windows anche con un'estensione: il suffisso non basterebbe.
    CHECK(zl8::sanitizeSessionName("COM5") == "_COM5" && zl8::sanitizeSessionName("lpt9.prova") == "_lpt9.prova");
    CHECK(zl8::sanitizeSessionName("Conte") == "Conte" && zl8::sanitizeSessionName("COM10") == "COM10");
    // Il taglio a 100 byte non spezza una lettera accentata.
    std::string accents;
    for(int i = 0; i < 80; ++i){
        accents += "\xC3\xA8";  // è
    }
    CHECK(zl8::sanitizeSessionName("x" + accents) == "x" + accents.substr(0, 98));
    CHECK(zl8::utf8Prefix("citt\xC3\xA0", 5) == "citt" && zl8::utf8Prefix("citt\xC3\xA0", 6) == "citt\xC3\xA0");
    const auto def = zl8::defaultSessionName();
    CHECK(def.rfind("Sessione_", 0) == 0 && def.size() == std::string("Sessione_2026-01-01_00-00-00").size());
    CHECK(zl8::localTimeIso().size() >= 19);

    TempDir tmp("session");
    fs::path s1, s2;
    std::string err;
    CHECK(zl8::createSessionFolders(tmp.path, "Concerto", s1, err));
    CHECK(zl8::createSessionFolders(tmp.path, "Concerto", s2, err));
    CHECK(s1.filename() == "Concerto" && s2.filename() == "Concerto_2");
    for(const char* sub : {"Audio", "Preset", "Configurazione"}){
        CHECK(fs::is_directory(s2 / sub));
    }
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

/**
 * @brief Verifica i formati di registrazione.
 */
static void testRecordingFormats()
{
    using F = zl8::SampleFormat;
    for(F fmt : {F::Pcm16, F::Pcm24, F::Pcm32, F::Float32}){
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
        if(files.size() != 4){
            continue;
        }
        CHECK(files[0].filename() == "01_In 1.wav");
        CHECK(files[1].filename() == "02_In_3.wav");
        const float tol = fmt == F::Pcm16 ? 1.0f / 32767.0f + 1e-6f : fmt == F::Pcm24 ? 2e-7f
                                                                                      : 1e-7f;
        unsigned ch = 0, rate = 0, bits = 0;
        // Ingressi: identici al segnale (a meno della quantizzazione).
        for(unsigned t = 0; t < 2; ++t){
            const unsigned src = t == 0 ? 0 : 2;
            auto d = readWav(files[t], ch, rate, bits);
            CHECK(ch == 1 && rate == 48000 && bits == zl8::sampleFormatBits(fmt));
            CHECK(d.size() == 40u * 256u);
            float maxErr = 0;
            for(size_t n = 0; n < d.size(); ++n){
                maxErr = std::max(maxErr, std::fabs(d[n] - recSig(src, n)));
            }
            CHECK(maxErr <= tol);
        }
        // Master: ingresso 3 a 0 dB con pan al centro, sullo stesso campione.
        auto mst = readWav(files[2], ch, rate, bits);
        CHECK(ch == 2 && mst.size() == 2u * 40u * 256u);
        float errM = 0;
        for(size_t n = 0; n < mst.size() / 2; ++n){
            const float x = 0.70710678f * recSig(2, n);
            errM = std::max({errM, std::fabs(mst[2 * n] - x), std::fabs(mst[2 * n + 1] - x)});
        }
        CHECK(errM <= tol + 2e-6f);
        // Monitor 1: ingresso 1, stesso allineamento.
        auto mon = readWav(files[3], ch, rate, bits);
        CHECK(ch == 2 && mon.size() == 2u * 40u * 256u);
        float errMon = 0;
        for(size_t n = 0; n < mon.size() / 2; ++n){
            errMon = std::max(errMon, std::fabs(mon[2 * n] - 0.70710678f * recSig(0, n)));
        }
        CHECK(errMon <= tol + 2e-6f);
    }
}

/**
 * @brief Verifica pausa e limiti della registrazione.
 */
static void testRecordingPauseAndLimits()
{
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
    for(size_t n = 0; same && n < d.size(); ++n){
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
    for(unsigned c = 0; c < 12; ++c){
        many.push_back({zl8::TapKind::Input, c, 1, "In" + std::to_string(c + 1)});
    }
    CHECK(rec.start(big.path, many, 48000, zl8::SampleFormat::Pcm24, err));
    rig.run(1500, recSig);  // 8 s di audio
    st = rec.stop();
    CHECK(st.frames + st.droppedFrames == 1500u * 256u);
    CHECK(st.droppedFrames % 256 == 0);
    size_t len0 = 0;
    bool equal = true;
    for(size_t t = 0; t < rec.files().size(); ++t){
        auto x = readWav(rec.files()[t], ch, rate, bits);
        if(t == 0){
            len0 = x.size();
        }
        equal = equal && x.size() == len0;
    }
    CHECK(equal && len0 == st.frames);
}

/**
 * @brief Verifica che la registrazione non allochi memoria nel callback.
 */
static void testRecordingNoAllocation()
{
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
    for(int i = 0; i < 100; ++i){
        rig.e.process(rig.in.data(), rig.out.data(), rig.frames, false, false);
    }
    g_countAllocs = false;
    CHECK(g_allocs.load() == 0);
    rec.stop();
}

/**
 * @brief Verifica la configurazione della registrazione.
 */
static void testRecordingConfig()
{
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
    CHECK(back.review.outputPair == 0 && back.review.levelDb == 0.0f && back.review.latencyMs == -1.0f);
    CHECK(back.review.metronome.bpm == 120.0f && back.review.metronome.countInBars == 1);
    cfg.review = {1, -6.0f, 12.5f, {92.5f, 3, false, -12.0f, 2}};
    CHECK(zl8::saveConfig(tmp.path / "c.json", cfg, err));
    r = zl8::loadConfig(tmp.path / "c.json", back);
    CHECK(r.ok && r.warnings.empty() && back.review.outputPair == 1 && back.review.latencyMs == 12.5f);
    CHECK(back.review.metronome.bpm == 92.5f && back.review.metronome.beatsPerBar == 3 && !back.review.metronome.accent);
    CHECK(back.review.metronome.levelDb == -12.0f && back.review.metronome.countInBars == 2);
    std::ofstream(tmp.path / "bad.json") << R"({"format":"ZoomL8Advanced.Config","version":1,"recording":{"format":"mp3"}})";
    r = zl8::loadConfig(tmp.path / "bad.json", back);
    CHECK(r.ok && !r.warnings.empty() && back.recording.format == zl8::SampleFormat::Pcm24);
}

// --- Fase 8: basi e click -----------------------------------------------------
namespace {
#ifndef ZL8_TEST_DATA_DIR
#define ZL8_TEST_DATA_DIR "tests/data"
#endif
const fs::path kData = ZL8_TEST_DATA_DIR;

/**
 * @brief Scrive un file WAV in virgola mobile.
 * @param file Percorso del file.
 * @param ch Numero di canali.
 * @param sr Frequenza di campionamento in Hz.
 * @param data Campioni interlacciati.
 * @return true se la scrittura riesce, altrimenti false.
 */
bool writeWavFloat(const fs::path& file, unsigned ch, unsigned sr, const std::vector<float>& data)
{
    drwav_data_format df{};
    df.container = drwav_container_riff;
    df.format = DR_WAVE_FORMAT_IEEE_FLOAT;
    df.channels = ch;
    df.sampleRate = sr;
    df.bitsPerSample = 32;
    drwav w;
    if(!drwav_init_file_write(&w, file.string().c_str(), &df, nullptr)){
        return false;
    }
    const auto n = drwav_write_pcm_frames(&w, data.size() / ch, data.data());
    drwav_uninit(&w);
    return n == data.size() / ch;
}

/**
 * @brief Valore riconoscibile per ogni campione (esatto in float).
 * @param n Indice del campione.
 * @return Valore del campione.
 */
float rampVal(int64_t n)
{
    return static_cast<float>((n % 1000) - 500) / 1024.0f;
}

/**
 * @brief Genera campioni con valori riconoscibili.
 * @param ch Numero di canali.
 * @param frames Numero di campioni per canale.
 * @return Campioni interlacciati.
 */
std::vector<float> rampData(unsigned ch, size_t frames)
{
    std::vector<float> v(frames * ch);
    for(size_t i = 0; i < frames; ++i){
        for(unsigned c = 0; c < ch; ++c){
            v[i * ch + c] = c == 0 ? rampVal(static_cast<int64_t>(i)) : -rampVal(static_cast<int64_t>(i));
        }
    }
    return v;
}

/**
 * @brief Esegue il lettore a blocchi, come farebbe il motore.
 *
 * Esegue il lettore come farebbe il motore, a blocchi.
 */
typedef struct PlayerRun
{
    zl8::BackingPlayer& p;
    unsigned nCh;
    std::vector<std::vector<float>> ch;
    std::vector<float*> ptr;
    std::vector<int64_t> pos;
    /**
     * @brief Crea un oggetto PlayerRun.
     * @param pl Lettore da provare.
     */
    explicit PlayerRun(zl8::BackingPlayer& pl)
        : p(pl),
          nCh(pl.outputChannels())
    {
        ch.assign(nCh, std::vector<float>(256));
        for(auto& c : ch){
            ptr.push_back(c.data());
        }
        pos.assign(256, -1);
    }
    /**
     * @brief Elabora un blocco.
     * @param n Numero di campioni.
     */
    void block(unsigned n = 256)
    {
        p.render(ptr.data(), n, pos.data());
    }
    /**
     * @brief Attende che il lettore sia pronto dopo uno spostamento.
     */
    void sync()
    {  // come il callback: conferma lo spostamento, poi coda piena
        for(int k = 0; k < 3000; ++k){
            block(0);
            if(p.waitReady(0.001)){
                break;
            }
        }
    }
} PlayerRun;

/**
 * @brief Frequenza stimata dagli attraversamenti dello zero (canale c di un interlacciato).
 * @param d Campioni interlacciati.
 * @param ch Numero di canali.
 * @param c Indice del canale.
 * @param from Primo campione dell'intervallo.
 * @param to Campione finale escluso.
 * @param sr Frequenza di campionamento in Hz.
 * @return Frequenza stimata in Hz.
 */
double zeroCrossHz(const std::vector<float>& d, unsigned ch, unsigned c, size_t from, size_t to, unsigned sr)
{
    size_t cross = 0;
    for(size_t i = from + 1; i < to; ++i){
        if((d[(i - 1) * ch + c] < 0) != (d[i * ch + c] < 0)){
            ++cross;
        }
    }
    return cross / 2.0 * sr / static_cast<double>(to - from);
}

/**
 * @brief Restituisce il campione atteso della sinusoide a 16 bit.
 * @param hz Frequenza in Hz.
 * @param n Indice del campione.
 * @return Il campione atteso della sinusoide a 16 bit.
 */
float refSine(double hz, size_t n)
{
    return static_cast<float>(std::lround(0.5 * std::sin(2 * kPi * hz * static_cast<double>(n) / 44100.0) * 32767)) / 32768.0f;
}
}  // namespace

/**
 * @brief Verifica la lettura dei file audio.
 */
static void testAudioFiles()
{
    for(const char* name : {"sine_440_660.flac", "sine_440_660.aiff"}){
        zl8::AudioFileReader r;
        std::string err;
        CHECK(r.open(kData / name, err));
        const auto info = r.info();
        CHECK(info.channels == 2 && info.sampleRate == 44100 && info.frames == 22050);
        CHECK(info.format == (std::string(name).find("flac") != std::string::npos ? "FLAC" : "AIFF"));
        std::vector<float> d(22050 * 2);
        CHECK(r.read(d.data(), 22050) == 22050);
        float e = 0;
        for(size_t i = 0; i < 22050; ++i){
            e = std::max({e, std::fabs(d[2 * i] - refSine(440, i)), std::fabs(d[2 * i + 1] - refSine(660, i))});
        }
        CHECK(e < 1.0f / 16384.0f);
        CHECK(r.read(d.data(), 10) == 0);  // fine del file
        CHECK(r.seek(10000));
        float x[4];
        CHECK(r.read(x, 2) == 2);
        CHECK(std::fabs(x[0] - refSine(440, 10000)) < 1.0f / 16384.0f && std::fabs(x[2] - refSine(440, 10001)) < 1.0f / 16384.0f);
    }
    for(const char* name : {"sine_440_660.mp3", "sine_440_660.ogg"}){
        zl8::AudioFileReader r;
        std::string err;
        CHECK(r.open(kData / name, err));
        const auto info = r.info();
        CHECK(info.channels == 2 && info.sampleRate == 44100);
        // Codifiche con perdita: durata quasi uguale (MP3 aggiunge un ritardo
        // di codifica), frequenze e livello conservati.
        CHECK(info.frames >= 22050 && info.frames <= 22050 + 3000);
        std::vector<float> d(info.frames * 2);
        const size_t got = r.read(d.data(), info.frames);
        CHECK(got == info.frames);
        CHECK(std::fabs(zeroCrossHz(d, 2, 0, 4000, 18000, 44100) - 440.0) < 5.0);
        CHECK(std::fabs(zeroCrossHz(d, 2, 1, 4000, 18000, 44100) - 660.0) < 5.0);
        double ms = 0;
        for(size_t i = 4000; i < 18000; ++i){
            ms += d[2 * i] * d[2 * i];
        }
        CHECK(std::fabs(std::sqrt(ms / 14000) - 0.3536) < 0.03);
        CHECK(r.seek(11025));
        CHECK(r.read(d.data(), 100) == 100);
        // Oltre la fine (traccia più corta delle altre): silenzio, non l'audio di prima.
        CHECK(r.seek(info.frames + 1000));
        CHECK(r.read(d.data(), 100) == 0);
        CHECK(r.seek(0) && r.read(d.data(), 100) == 100);
    }
    CHECK(std::string(kData.string()).size() > 0);
    TempDir tmp("files");
    std::ofstream(tmp.path / "falso.wav") << "non sono un wav";
    zl8::AudioFileReader r;
    std::string err;
    CHECK(!r.open(tmp.path / "falso.wav", err) && !err.empty());
    CHECK(!r.open(tmp.path / "manca.flac", err));
    CHECK(!r.isOpen());

    std::vector<float> peaks;
    CHECK(zl8::computeWaveform(kData / "sine_440_660.flac", 50, peaks, err));
    CHECK(peaks.size() == 50);
    CHECK(*std::min_element(peaks.begin(), peaks.end()) > 0.45f && *std::max_element(peaks.begin(), peaks.end()) < 0.55f);
}

/**
 * @brief Verifica il ricampionatore.
 */
static void testResampler()
{
    zl8::AudioFileReader r;
    std::string err;
    CHECK(r.open(kData / "sine_440_660.flac", err));
    zl8::CubicResampler rs;
    rs.reset(2, 1.0);
    std::vector<float> out(1000 * 2);
    rs.process(r, out.data(), 1000);
    bool exact = true;  // rapporto 1: campioni originali
    for(size_t i = 0; i < 1000; ++i){
        exact = exact && out[2 * i] == refSine(440, i);
    }
    CHECK(exact);
    // 44,1 -> 48 kHz: frequenza conservata, ampiezza quasi invariata.
    r.seek(0);
    rs.reset(2, 44100.0 / 48000.0);
    std::vector<float> up(24000 * 2);
    rs.process(r, up.data(), 24000);
    CHECK(std::fabs(zeroCrossHz(up, 2, 0, 1000, 23000, 48000) - 440.0) < 2.0);
    CHECK(std::fabs(zeroCrossHz(up, 2, 1, 1000, 23000, 48000) - 660.0) < 2.0);
    float err1 = 0;
    for(size_t i = 100; i < 23000; ++i){
        const double t = static_cast<double>(i) / 48000.0;
        err1 = std::max(err1, std::fabs(up[2 * i] - static_cast<float>(0.5 * std::sin(2 * kPi * 440 * t))));
    }
    CHECK(err1 < 2e-3f);
    CHECK(!rs.atEnd());
    rs.process(r, up.data(), 2000);  // oltre la fine: silenzio
    CHECK(rs.atEnd() && up[2 * 1999] == 0.0f);
    // Rapporto alto (384 kHz su 44,1): si salta oltre i campioni in memoria.
    TempDir tmp("resampler");
    std::vector<float> fast(384000);
    for(size_t i = 0; i < fast.size(); ++i){
        fast[i] = static_cast<float>(0.5 * std::sin(2 * kPi * 440 * static_cast<double>(i) / 384000.0));
    }
    CHECK(writeWavFloat(tmp.path / "384.wav", 1, 384000, fast));
    zl8::AudioFileReader hr;
    CHECK(hr.open(tmp.path / "384.wav", err));
    rs.reset(1, 384000.0 / 44100.0);
    std::vector<float> down(43000);
    for(size_t i = 0; i < down.size(); i += 250){
        rs.process(hr, down.data() + i, 250);
    }
    float err2 = 0;
    for(size_t i = 10; i < down.size(); ++i){
        err2 = std::max(err2, std::fabs(down[i] - static_cast<float>(0.5 * std::sin(2 * kPi * 440 * static_cast<double>(i) / 44100.0))));
    }
    CHECK(err2 < 1e-3f);
}

/**
 * @brief Verifica lo spostamento subito dopo il caricamento di una base.
 *
 * Apertura di un profilo: load() seguito subito da setRange() e stop() (o seek()), quando il
 * thread di decodifica può non essere ancora partito. La base deve partire lo stesso, dal punto
 * richiesto.
 */
static void testBackingSeekRightAfterLoad()
{
    TempDir tmp("player_seek");
    CHECK(writeWavFloat(tmp.path / "base.wav", 2, 48000, rampData(2, 9600)));
    int stuck = 0, wrongStart = 0;
    for(int k = 0; k < 40; ++k){
        const int64_t start = k % 2 == 0 ? 0 : 4800;
        zl8::BackingPlayer p(zl8::BackingPlayer::Mode::Stereo);
        p.setOutputRate(48000);
        std::string err;
        CHECK(p.load({tmp.path / "base.wav"}, err));
        p.setRange(static_cast<double>(start) / 48000.0, 0.0, false);
        p.stop();
        p.play();
        PlayerRun run(p);
        int64_t first = -1;
        for(int b = 0; b < 500 && first < 0; ++b){
            run.block();
            for(unsigned i = 0; i < 256 && first < 0; ++i){
                first = run.pos[i];
            }
            if(first < 0){
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        if(first < 0){
            ++stuck;
        }
        else if(first != start){
            ++wrongStart;
        }
    }
    CHECK(stuck == 0);
    CHECK(wrongStart == 0);
}

/**
 * @brief Verifica il lettore della base stereo.
 */
static void testBackingPlayer()
{
    TempDir tmp("player");
    CHECK(writeWavFloat(tmp.path / "base.wav", 2, 48000, rampData(2, 96000)));
    CHECK(writeWavFloat(tmp.path / "mono.wav", 1, 48000, rampData(1, 4800)));
    zl8::BackingPlayer p(zl8::BackingPlayer::Mode::Stereo);
    p.setOutputRate(48000);
    std::string err;
    CHECK(p.state() == zl8::BackingPlayer::State::Empty);
    CHECK(!p.load({tmp.path / "base.wav", tmp.path / "mono.wav"}, err));  // un solo file
    CHECK(p.load({tmp.path / "base.wav"}, err));
    CHECK(std::fabs(p.duration() - 2.0) < 1e-9);
    CHECK(p.state() == zl8::BackingPlayer::State::Stopped);
    CHECK(p.waitReady(3.0));
    PlayerRun run(p);
    run.block();
    CHECK(run.pos[0] == -1 && run.ch[0][0] == 0.0f);  // fermo: silenzio

    p.play();
    bool ok = true;
    for(int b = 0; b < 10; ++b){
        run.block();
        for(unsigned i = 0; i < 256; ++i){
            const int64_t n = b * 256 + i;
            ok = ok && run.pos[i] == n && run.ch[0][i] == rampVal(n) && run.ch[1][i] == -rampVal(n);
        }
    }
    CHECK(ok);
    CHECK(p.underruns() == 0);
    p.pause();
    run.block();
    CHECK(run.pos[0] == -1 && run.ch[0][100] == 0.0f);
    CHECK(p.state() == zl8::BackingPlayer::State::Paused);
    CHECK(std::fabs(p.position() - 2560.0 / 48000) < 1e-9);
    p.play();
    run.block();
    CHECK(run.pos[0] == 2560 && run.ch[0][0] == rampVal(2560));

    // Spostamento: silenzio finché la coda è svuotata, poi dal campione giusto.
    p.seek(1.0);
    CHECK(std::fabs(p.position() - 1.0) < 1e-9);
    run.block();
    CHECK(run.pos[0] == -1);
    run.sync();
    run.block();
    CHECK(run.pos[0] == 48000 && run.ch[0][0] == rampVal(48000) && run.pos[255] == 48255);

    // Loop 0,5 - 0,6 s: dopo 28799 si torna a 24000 senza buchi.
    p.setRange(0.5, 0.6, true);
    p.seek(0.59);
    run.sync();
    std::vector<int64_t> seq;
    bool vals = true;
    for(int b = 0; b < 30; ++b){
        run.block();
        for(unsigned i = 0; i < 256; ++i){
            seq.push_back(run.pos[i]);
            vals = vals && run.pos[i] >= 0 && run.ch[0][i] == rampVal(run.pos[i]);
        }
    }
    CHECK(vals);
    CHECK(seq.front() == 28320);
    bool cont = true;
    int wraps = 0;
    for(size_t i = 1; i < seq.size(); ++i){
        if(seq[i] == seq[i - 1] + 1){
            continue;
        }
        if(seq[i - 1] == 28799 && seq[i] == 24000){
            ++wraps;
        }
        else{
            cont = false;
        }
    }
    CHECK(cont && wraps >= 1);
    CHECK(std::fabs(p.startPoint() - 0.5) < 1e-9 && std::fabs(p.endPoint() - 0.6) < 1e-9 && p.loop());

    // Loop tolto mentre suona: prosegue oltre 0,6 s; punto di fine a 0,7 s: si ferma lì.
    p.setRange(0.5, 0.7, false);
    int64_t last = -1;
    for(int b = 0; b < 400 && p.state() == zl8::BackingPlayer::State::Playing; ++b){
        std::this_thread::sleep_for(std::chrono::milliseconds(1));  // ritmo simile al tempo reale
        run.block();
        for(unsigned i = 0; i < 256; ++i){
            if(run.pos[i] >= 0){
                last = run.pos[i];
            }
        }
    }
    CHECK(p.state() == zl8::BackingPlayer::State::Stopped);
    CHECK(last == 33599);
    // PLAY dopo la fine riparte dal punto di inizio.
    p.play();
    run.sync();
    run.block();
    CHECK(run.pos[0] == 24000);
    p.stop();
    CHECK(std::fabs(p.position() - 0.5) < 1e-9);

    // Mono sulla base stereo: stesso segnale su L e R; fine del file.
    CHECK(p.load({tmp.path / "mono.wav"}, err));
    CHECK(p.waitReady(3.0));
    p.play();
    int64_t played = 0;
    bool dup = true;
    for(int b = 0; b < 40; ++b){
        run.block();
        for(unsigned i = 0; i < 256; ++i){
            if(run.pos[i] >= 0){
                ++played;
                dup = dup && run.ch[0][i] == run.ch[1][i] && run.ch[0][i] == rampVal(run.pos[i]);
            }
        }
    }
    CHECK(dup && played == 4800);
    CHECK(p.state() == zl8::BackingPlayer::State::Stopped);
    p.unload();
    CHECK(p.state() == zl8::BackingPlayer::State::Empty);
    CHECK(!p.load({tmp.path / "manca.wav"}, err));
}

/**
 * @brief Verifica il lettore multitraccia.
 */
static void testMultitrack()
{
    TempDir tmp("multi");
    auto impulse = [](unsigned ch, size_t frames, size_t at) {
        std::vector<float> v(frames * ch, 0.0f);
        for(unsigned c = 0; c < ch; ++c){
            v[at * ch + c] = 0.5f + 0.1f * c;
        }
        return v;
    };
    CHECK(writeWavFloat(tmp.path / "a.wav", 1, 48000, impulse(1, 48000, 12000)));
    CHECK(writeWavFloat(tmp.path / "b.wav", 2, 48000, impulse(2, 72000, 12000)));
    CHECK(writeWavFloat(tmp.path / "c.wav", 1, 48000, impulse(1, 24000, 12000)));
    zl8::BackingPlayer p(zl8::BackingPlayer::Mode::Multi);
    p.setOutputRate(48000);
    std::string err, warn;
    CHECK(p.load({tmp.path / "a.wav", tmp.path / "b.wav", tmp.path / "c.wav"}, err, &warn));
    CHECK(warn.empty());
    const auto tr = p.tracks();
    CHECK(tr.size() == 3);
    if(tr.size() == 3){
        CHECK(tr[0].firstChannel == 0 && tr[0].channels == 1);
        CHECK(tr[1].firstChannel == 1 && tr[1].channels == 2);
        CHECK(tr[2].firstChannel == 3 && tr[2].channels == 1);
        CHECK(tr[1].name == "b");
    }
    CHECK(std::fabs(p.duration() - 1.5) < 1e-9);  // la traccia più lunga
    CHECK(p.waitReady(3.0));
    PlayerRun run(p);
    p.play();
    std::array<int64_t, 5> hit;
    hit.fill(-1);
    for(int b = 0; b < 64; ++b){
        run.block();
        for(unsigned c = 0; c < 5; ++c){
            for(unsigned i = 0; i < 256; ++i){
                if(run.ch[c][i] != 0.0f && hit[c] < 0){
                    hit[c] = run.pos[i];
                }
            }
        }
    }
    CHECK(hit[0] == 12000 && hit[1] == 12000 && hit[2] == 12000 && hit[3] == 12000);
    CHECK(hit[4] == -1);  // canale non usato
    // Spostamento: tutte le tracce dallo stesso campione.
    p.seek(0.2);
    run.sync();
    hit.fill(-1);
    for(int b = 0; b < 20; ++b){
        run.block();
        for(unsigned c = 0; c < 4; ++c){
            for(unsigned i = 0; i < 256; ++i){
                if(run.ch[c][i] != 0.0f && hit[c] < 0){
                    hit[c] = run.pos[i];
                }
            }
        }
    }
    CHECK(hit[0] == 12000 && hit[1] == 12000 && hit[3] == 12000);

    // Oltre 8 canali: i file in più vengono segnalati.
    std::vector<fs::path> many;
    for(int k = 0; k < 5; ++k){
        many.push_back(tmp.path / "b.wav");
    }
    CHECK(p.load(many, err, &warn));
    CHECK(p.tracks().size() == 4 && !warn.empty());

    // File a 44,1 kHz ricampionati a 48 kHz: durata in campioni di uscita.
    zl8::BackingPlayer s(zl8::BackingPlayer::Mode::Stereo);
    s.setOutputRate(48000);
    CHECK(s.load({kData / "sine_440_660.flac"}, err));
    CHECK(std::fabs(s.duration() - 0.5) < 1e-6);
    CHECK(s.waitReady(3.0));
    PlayerRun rs(s);
    s.play();
    int64_t played = 0;
    std::vector<float> left;
    for(int b = 0; b < 120 && s.state() == zl8::BackingPlayer::State::Playing; ++b){
        rs.block();
        for(unsigned i = 0; i < 256; ++i){
            if(rs.pos[i] >= 0){
                ++played;
                left.push_back(rs.ch[0][i]);
            }
        }
    }
    CHECK(played == 24000);
    CHECK(std::fabs(zeroCrossHz(left, 1, 0, 1000, 23000, 48000) - 440.0) < 2.0);
    // Cambio di frequenza del motore: la base viene riaperta, posizione mantenuta.
    s.seek(0.25);
    s.setOutputRate(96000);
    CHECK(std::fabs(s.duration() - 0.5) < 1e-6);
    CHECK(std::fabs(s.position() - 0.25) < 1e-4);
}

/**
 * @brief Verifica il click.
 */
static void testClick()
{
    zl8::ClickGenerator ck;
    ck.prepare(48000);
    zl8::ClickSettings cs;
    cs.enabled = true;
    cs.bpm = 120;
    cs.beatsPerBar = 4;
    cs.levelDb = 0;
    ck.setSettings(cs);
    auto onsets = [&](const int64_t* posStart, size_t total, std::vector<float>* peaks = nullptr) {
        std::vector<int64_t> on;
        std::vector<float> buf(256);
        std::vector<int64_t> pos(256);
        bool prevZero = true;
        int64_t n = 0;
        for(size_t b = 0; b < total / 256; ++b){
            for(unsigned i = 0; i < 256; ++i){
                pos[i] = posStart ? posStart[0] + n + i : -1;
            }
            ck.render(buf.data(), 256, posStart ? pos.data() : nullptr);
            for(unsigned i = 0; i < 256; ++i){
                const bool z = buf[i] == 0.0f;
                if(!z && prevZero){
                    on.push_back(n + i);
                    if(peaks){
                        peaks->push_back(std::fabs(buf[i]));
                    }
                }
                prevZero = z;
            }
            n += 256;
        }
        return on;
    };
    const int64_t zero = 0;
    std::vector<float> pk;
    auto on = onsets(&zero, 100096, &pk);
    CHECK(on.size() == 5 && on[0] == 0 && on[1] == 24000 && on[2] == 48000 && on[4] == 96000);
    CHECK(pk.size() == 5 && pk[0] > pk[1] * 1.5f && pk[4] > pk[3] * 1.5f);  // accento sul primo movimento
    CHECK(std::fabs(pk[0] - 1.0f) < 1e-6f);
    // Base partita da 0,75 s: il battito successivo cade a 1,0 s = 12000 campioni dopo.
    const int64_t start = 36000;
    on = onsets(&start, 40192);
    CHECK(on.size() == 2 && on[0] == 12000 && on[1] == 36000);
    // Offset del primo battito.
    cs.offsetSec = 0.1f;
    ck.setSettings(cs);
    on = onsets(&zero, 30208);
    CHECK(on.size() == 2 && on[0] == 4800 && on[1] == 28800);
    // Base ferma: niente click se segue la base (prima si lascia finire l'ultimo).
    onsets(nullptr, 2048);
    on = onsets(nullptr, 30208);
    CHECK(on.empty());
    // Click libero: parte dal primo battito quando viene acceso.
    cs.followPlayer = false;
    cs.bpm = 90;
    ck.setSettings(cs);
    on = onsets(nullptr, 70144);
    CHECK(on.size() == 3 && on[0] == 0 && on[1] == 32000 && on[2] == 64000);
    cs.enabled = false;
    ck.setSettings(cs);
    on = onsets(nullptr, 30208);
    CHECK(on.empty() && ck.currentBeat() == -1);
}

/**
 * @brief Verifica i canali virtuali.
 */
static void testVirtualChannels()
{
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(60, "ch"), nullptr);
    CHECK(m.size() == zl8::kPhysicalMaxChannels);
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    CHECK(m.stripCount() == 12 + zl8::kVirtualChannels);
    CHECK(m.strip(12).name == "BASE L" && m.strip(13).name == "BASE R" && m.strip(14).name == "TRACCIA 1");
    CHECK(m.strip(12 + zl8::kVirtClick).name == "CLICK" && m.virtualChannel(zl8::kVirtClick).mute);
    CHECK(m.engineChannel(3) == 3 && m.engineChannel(12) == zl8::kVirtualBase);
    auto snap = m.snapshot();
    CHECK(snap.gainL[zl8::kVirtualBase] > 0.99f && snap.gainR[zl8::kVirtualBase] < 1e-6f);  // BASE L a sinistra
    CHECK(snap.gainL[zl8::kVirtualBase + zl8::kVirtClick] == 0.0f);                         // CLICK in MUTE nel Master
    // Solo su un canale virtuale: gli ingressi tacciono.
    m.virtualChannel(zl8::kVirtMultiFirst).solo = true;
    snap = m.snapshot();
    CHECK(snap.gainL[0] == 0.0f && snap.gainL[zl8::kVirtualBase + zl8::kVirtMultiFirst] > 0.0f);
    CHECK(m.audible(12 + zl8::kVirtMultiFirst) && !m.audible(0));
    m.virtualChannel(zl8::kVirtMultiFirst).solo = false;
    // Click solo nel monitor 2.
    m.monitorSend(1, 12 + zl8::kVirtClick).levelDb = 0.0f;
    auto ms = m.monitorSnapshot();
    CHECK(ms.bus[1].gainL[zl8::kVirtualBase + zl8::kVirtClick] > 0.7f);
    CHECK(ms.bus[0].gainL[zl8::kVirtualBase + zl8::kVirtClick] == 0.0f);
    // JSON: canali e mandate virtuali conservati; file senza sezione "virtual" ok.
    m.virtualChannel(zl8::kVirtBackingL).faderDb = -6.0f;
    m.virtualChannel(4).name = "Cori";
    zl8::MixerModel back;
    back.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    std::string err;
    CHECK(back.fromJson(m.toJson(), err));
    CHECK(back.virtualChannel(zl8::kVirtBackingL).faderDb == -6.0f && back.virtualChannel(4).name == "Cori");
    CHECK(back.monitor(1).virtualSends[zl8::kVirtClick].levelDb == 0.0f);
    CHECK(back.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":2,"channels":[]})", err));
    // Preset monitor con le mandate virtuali.
    zl8::MixerModel pre;
    pre.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    CHECK(pre.monitorFromJson(0, m.monitorToJson(1), err));
    CHECK(pre.monitor(0).virtualSends[zl8::kVirtClick].levelDb == 0.0f);

    // Configurazione del click.
    zl8::AppConfig cfg;
    cfg.click.bpm = 97.5f;
    cfg.click.beatsPerBar = 7;
    cfg.click.followPlayer = false;
    TempDir tmp("clickcfg");
    CHECK(zl8::saveConfig(tmp.path / "c.json", cfg, err));
    zl8::AppConfig rd;
    auto r = zl8::loadConfig(tmp.path / "c.json", rd);
    CHECK(r.ok && r.warnings.empty() && rd.click.bpm == 97.5f && rd.click.beatsPerBar == 7 && !rd.click.followPlayer);
    rd.click.bpm = 500;
    CHECK(!zl8::sanitizeConfig(rd).empty() && rd.click.bpm == 120.0f);
}

/**
 * @brief Verifica basi e click nel motore.
 */
static void testEngineBacking()
{
    TempDir tmp("engbt");
    CHECK(writeWavFloat(tmp.path / "base.wav", 2, 48000, rampData(2, 48000)));
    OfflineRig rig(0);
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    for(size_t i = 0; i < 12; ++i){
        m.channel(i).mute = true;
    }
    m.monitorSend(0, 12 + zl8::kVirtBackingR).levelDb = 0.0f;  // BASE R nel monitor 1
    m.monitor(0).outLeft = 2;
    rig.e.setMixer(m.snapshot());
    rig.e.setMonitors(m.monitorSnapshot());
    rig.run(4, [](unsigned, size_t) { return 0.0f; });
    auto& bp = rig.e.backing();
    std::string err;
    CHECK(bp.load({tmp.path / "base.wav"}, err));
    CHECK(bp.waitReady(3.0));
    zl8::ClickSettings cs;
    cs.enabled = true;
    rig.e.click().setSettings(cs);
    TempDir rec("engrec");
    const std::vector<zl8::RecordSource> src{{zl8::TapKind::Virtual, zl8::kVirtBackingL, 2, "Base"},
                                             {zl8::TapKind::Virtual, zl8::kVirtClick, 1, "Click"}};
    CHECK(rig.e.recorder().start(rec.path, src, 48000, zl8::SampleFormat::Float32, err));
    bp.play();
    bool master = true, mon = true;
    for(int b = 0; b < 20; ++b){
        rig.run(1, [](unsigned, size_t) { return 0.0f; });
        for(unsigned i = 0; i < 256; ++i){
            const int64_t n = b * 256 + i;
            // Master: BASE L tutta a sinistra (uscita 1), BASE R a destra (uscita 2).
            master = master && std::fabs(rig.out[i] - rampVal(n)) < 1e-6f && std::fabs(rig.out[256 + i] + rampVal(n)) < 1e-6f;
            // Monitor 1 (uscita 3): BASE R con pan al centro.
            mon = mon && std::fabs(rig.out[2 * 256 + i] + 0.70710678f * rampVal(n)) < 1e-5f;
        }
    }
    CHECK(master);
    CHECK(mon);
    CHECK(rig.e.readVirtualMeter(zl8::kVirtBackingL).peak > 0.4f);
    CHECK(rig.e.readVirtualMeter(zl8::kVirtClick).peak > 0.4f);  // click attivo (in MUTE nel Master)
    CHECK(rig.e.click().currentBeat() == 0);
    auto st = rig.e.recorder().stop();
    CHECK(st.frames == 20u * 256u);
    unsigned ch = 0, rate = 0, bits = 0;
    auto d = readWav(rig.e.recorder().files()[0], ch, rate, bits);
    bool same = ch == 2 && d.size() == 2u * 20u * 256u;
    for(size_t n = 0; same && n < d.size() / 2; ++n){
        same = d[2 * n] == rampVal(static_cast<int64_t>(n)) && d[2 * n + 1] == -rampVal(static_cast<int64_t>(n));
    }
    CHECK(same);
    auto c = readWav(rig.e.recorder().files()[1], ch, rate, bits);
    CHECK(c.size() == 20u * 256u && c[0] != 0.0f && c[1] != 0.0f);  // click sul campione 0

    // Nessuna allocazione nel callback con base, multitraccia e click attivi.
    CHECK(rig.e.multitrack().load({tmp.path / "base.wav", tmp.path / "base.wav"}, err));
    CHECK(rig.e.multitrack().waitReady(3.0));
    rig.e.multitrack().play();
    rig.run(4, [](unsigned, size_t) { return 0.0f; });
    g_allocs = 0;
    g_countAllocs = true;
    for(int i = 0; i < 60; ++i){
        rig.e.process(rig.in.data(), rig.out.data(), rig.frames, false, false);
    }
    g_countAllocs = false;
    CHECK(g_allocs.load() == 0);
    CHECK(bp.underruns() == 0);
    bp.unload();
    rig.e.multitrack().unload();
}

// --- Fase 9: profili, scene, scalette, transizioni --------------------------
/**
 * @brief Crea un profilo di prova.
 * @param audio Percorso del file audio della base.
 * @return Profilo creato.
 */
static zl8::SongProfile sampleProfile(const fs::path& audio)
{
    zl8::SongProfile p;
    p.name = "Brano Uno";
    p.autoPlay = true;
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    m.channel(3).faderDb = -7.5f;
    m.master().faderDb = -2.0f;
    p.mixerJson = m.toJson();
    p.click.bpm = 132.0f;
    p.click.beatsPerBar = 3;
    p.backing.files = {audio};
    p.backing.startSec = 0.25;
    p.backing.endSec = 1.5;
    p.backing.loop = true;
    zl8::SceneData sc;
    sc.name = "STROFA";
    m.channel(3).faderDb = -20.0f;
    sc.mixerJson = m.toJson();
    sc.click = p.click;
    sc.click.bpm = 90.0f;
    sc.backing.startSec = 0.5;
    p.scenes.push_back(sc);
    sc.name = "RITORNELLO";
    p.scenes.push_back(sc);
    p.activeScene = 1;
    return p;
}

/**
 * @brief Verifica i profili dei brani.
 */
static void testProfiles()
{
    TempDir tmp("prof");
    const auto songs = tmp.path / "Songs";
    fs::create_directories(songs / "Audio");
    CHECK(writeWavFloat(songs / "Audio" / "base.wav", 2, 48000, rampData(2, 4800)));
    CHECK(writeWavFloat(tmp.path / "fuori.wav", 2, 48000, rampData(2, 4800)));
    auto p = sampleProfile(songs / "Audio" / "base.wav");
    p.multitrack.files = {tmp.path / "fuori.wav"};

    // JSON: percorso dentro la cartella relativo, fuori assoluto; tutto ritorna uguale.
    const std::string text = zl8::profileToJson(p, songs);
    auto j = nlohmann::json::parse(text);
    CHECK(j["format"] == "ZoomL8Advanced.SongProfile" && j["version"] == 1);
    CHECK(j["backing"]["files"][0] == "Audio/base.wav");
    CHECK(fs::path(j["multitrack"]["files"][0].get<std::string>()).is_absolute());
    CHECK(j["mixer"].is_object() && j["scenes"].size() == 2);
    zl8::SongProfile b;
    std::string err;
    std::vector<std::string> warn;
    CHECK(zl8::profileFromJson(text, songs, b, err, &warn));
    CHECK(warn.empty());
    CHECK(b.name == "Brano Uno" && b.autoPlay && b.click.bpm == 132.0f && b.click.beatsPerBar == 3);
    CHECK(fs::equivalent(b.backing.files.at(0), songs / "Audio" / "base.wav"));
    CHECK(b.backing.startSec == 0.25 && b.backing.endSec == 1.5 && b.backing.loop);
    CHECK(b.scenes.size() == 2 && b.scenes[0].name == "STROFA" && b.scenes[1].click.bpm == 90.0f);
    CHECK(b.scenes[0].backing.startSec == 0.5 && b.activeScene == 1);
    zl8::MixerModel mm;
    mm.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    CHECK(mm.fromJson(b.mixerJson, err) && mm.channel(3).faderDb == -7.5f && mm.master().faderDb == -2.0f);
    CHECK(mm.fromJson(b.scenes[0].mixerJson, err) && mm.channel(3).faderDb == -20.0f);

    // Formati estranei, versioni future, valori fuori scala, file mancanti.
    CHECK(!zl8::profileFromJson("{}", songs, b, err));
    CHECK(!zl8::profileFromJson("non json", songs, b, err));
    j["version"] = 99;
    CHECK(!zl8::profileFromJson(j.dump(), songs, b, err));
    j["version"] = 1;
    j["click"]["bpm"] = 1000;
    j["activeScene"] = 40;
    j["backing"]["files"][0] = "Audio/manca.wav";
    warn.clear();
    CHECK(zl8::profileFromJson(j.dump(), songs, b, err, &warn));
    CHECK(b.click.bpm == 300.0f && b.activeScene == 1);
    CHECK(zl8::missingFiles(b).size() == 1 && warn.size() == 1);

    // Archivio: salva, elenca, carica, copie di sicurezza.
    zl8::ProfileStore st(songs);
    CHECK(st.save(p, err));
    CHECK(st.list() == std::vector<std::string>{"Brano Uno"});
    CHECK(st.load("Brano Uno", b, err) && b.backing.files.size() == 1 && !b.modified.empty());
    CHECK(st.backups("Brano Uno").empty());
    for(int i = 0; i < 23; ++i){
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        CHECK(st.save(p, err));
    }
    CHECK(st.backups("Brano Uno").size() == zl8::ProfileStore::kKeepBackups);

    // Salva con nome (mai sovrascrive), duplica, rinomina.
    zl8::SongProfile c = p;
    CHECK(!st.saveAs(c, "Brano Uno", err));
    CHECK(st.saveAs(c, "Brano Due", err) && c.name == "Brano Due");
    CHECK(st.duplicate("Brano Due", "Brano Tre", err));
    CHECK(!st.duplicate("Brano Due", "Brano Tre", err));
    CHECK(st.rename("Brano Tre", "Bis", err) && st.exists("Bis") && !st.exists("Brano Tre"));
    CHECK(st.list().size() == 3);

    // LOCK: niente salvataggi, rinomina o eliminazione finché è bloccato.
    CHECK(st.setLocked("Bis", true, err));
    CHECK(st.load("Bis", b, err) && b.locked);
    b.locked = false;  // anche un profilo in memoria "sbloccato" non può scrivere sopra
    CHECK(!st.save(b, err));
    CHECK(!st.rename("Bis", "Altro", err));
    CHECK(!st.remove("Bis", err));
    CHECK(st.setLocked("Bis", false, err));
    CHECK(st.remove("Bis", err) && !st.exists("Bis"));
    bool trashed = false;
    for(const auto& e : fs::directory_iterator(songs / "Backup")){
        trashed = trashed || e.path().filename().string().rfind("Bis__eliminato-", 0) == 0;
    }
    CHECK(trashed);
    CHECK(st.backups("Bis").size() == 2);  // le copie di LOCK e UNLOCK, non il file eliminato

    // Esporta con le basi e reimporta in un altro archivio.
    fs::path outDir;
    CHECK(st.exportTo("Brano Uno", tmp.path / "Export", outDir, err));
    CHECK(fs::is_regular_file(outDir / "Brano Uno.json"));
    CHECK(fs::is_regular_file(outDir / "Audio" / "base.wav") && fs::is_regular_file(outDir / "Audio" / "fuori.wav"));
    {
        std::ifstream in(outDir / "Brano Uno.json");
        auto ej = nlohmann::json::parse(in);
        CHECK(ej["backing"]["files"][0] == "Audio/base.wav" && ej["multitrack"]["files"][0] == "Audio/fuori.wav");
    }
    zl8::ProfileStore other(tmp.path / "Altro");
    std::string name;
    CHECK(other.importFrom(outDir / "Brano Uno.json", name, err) && name == "Brano Uno");
    CHECK(other.importFrom(outDir / "Brano Uno.json", name, err) && name == "Brano Uno_2");
    CHECK(other.load("Brano Uno_2", b, err) && zl8::missingFiles(b).empty());
    CHECK(b.backing.files.at(0).parent_path().filename() == "Brano Uno_2");
    CHECK(b.scenes.size() == 2);
    fs::remove(outDir / "Audio" / "fuori.wav");
    CHECK(!other.importFrom(outDir / "Brano Uno.json", name, err));
}

/**
 * @brief Verifica i nomi di file con accenti, emoji e maiuscole.
 *
 * Nomi di file con lettere accentate ed emoji, e nomi che differiscono solo per le maiuscole.
 */
static void testProfileFileNames()
{
    TempDir tmp("nomi");
    const auto songs = tmp.path / "Songs";
    const fs::path name(u8"Caff\u00E8 \u043C\u0438\u0440 \U0001F3BB.wav");
    fs::create_directories(songs / "Audio");
    fs::create_directories(tmp.path / "A");
    fs::create_directories(tmp.path / "B");
    CHECK(writeWavFloat(songs / "Audio" / name, 2, 48000, rampData(2, 480)));
    zl8::AudioFileReader r;
    std::string err;
    CHECK(r.open(songs / "Audio" / name, err));
    r.close();
    CHECK(writeWavFloat(tmp.path / "A" / "Base.wav", 1, 48000, rampData(1, 480)));
    CHECK(writeWavFloat(tmp.path / "B" / "base.wav", 1, 48000, rampData(1, 480)));
    zl8::SongProfile p;
    p.name = "Nomi";
    p.backing.files = {songs / "Audio" / name};
    p.multitrack.files = {tmp.path / "A" / "Base.wav", tmp.path / "B" / "base.wav"};
    zl8::ProfileStore st(songs);
    CHECK(st.save(p, err));
    zl8::SongProfile b;
    CHECK(st.load("Nomi", b, err) && zl8::missingFiles(b).empty());
    CHECK(fs::equivalent(b.backing.files.at(0), songs / "Audio" / name));
    fs::path out;
    CHECK(st.exportTo("Nomi", tmp.path / "Export", out, err));
    CHECK(fs::is_regular_file(out / "Audio" / name));
    CHECK(fs::is_regular_file(out / "Audio" / "Base.wav") && fs::is_regular_file(out / "Audio" / "base_2.wav"));

    // Uno stato del mixer illeggibile non deve rendere illeggibile l'intero profilo.
    p.mixerJson = "{rotto";
    CHECK(st.save(p, err) && st.load("Nomi", b, err));

    // Numeri fuori scala: errore, non un'eccezione che chiude il programma.
    zl8::AppConfig cfg;
    CHECK(!zl8::parseConfig(R"({"version":1e999})", cfg).ok);
    zl8::MixerModel m;
    CHECK(!m.fromJson(R"({"version":1e999})", err));
    CHECK(!m.monitorFromJson(0, R"({"version":1e999})", err));
}

/**
 * @brief Verifica le scalette.
 */
static void testSetlists()
{
    TempDir tmp("setl");
    zl8::Setlist s;
    s.name = "Concerto";
    s.songs = {"Apertura", "Lenta", "Apertura"};
    zl8::Setlist b;
    std::string err;
    CHECK(zl8::setlistFromJson(zl8::setlistToJson(s), b, err) && b.songs == s.songs && b.name == "Concerto");
    CHECK(!zl8::setlistFromJson(R"({"format":"altro"})", b, err));
    CHECK(!zl8::setlistFromJson(R"({"format":"ZoomL8Advanced.Setlist","version":7})", b, err));

    CHECK(zl8::setlistNext(s, -1) == 0 && zl8::setlistNext(s, 0) == 1 && zl8::setlistNext(s, 2) == 2);
    CHECK(zl8::setlistPrevious(s, 2) == 1 && zl8::setlistPrevious(s, 0) == 0);
    CHECK(zl8::setlistNext(zl8::Setlist{}, 0) == -1);

    zl8::SetlistStore st(tmp.path / "Setlists");
    CHECK(st.save(s, err) && st.list() == std::vector<std::string>{"Concerto"});
    CHECK(st.exists("Concerto") && !st.exists("Altra"));
    CHECK(st.load("Concerto", b, err) && b.songs.size() == 3);
    CHECK(st.rename("Concerto", "Tour", err) && st.list() == std::vector<std::string>{"Tour"});
    CHECK(st.remove("Tour", err) && st.list().empty());

    // Progetto completo: scaletta + profili (una volta sola) + basi.
    zl8::ProfileStore ps(tmp.path / "Songs");
    CHECK(writeWavFloat(tmp.path / "a.wav", 1, 48000, rampData(1, 480)));
    zl8::SongProfile p;
    p.name = "Apertura";
    p.backing.files = {tmp.path / "a.wav"};
    CHECK(ps.save(p, err));
    p.name = "Lenta";
    p.backing.files.clear();
    CHECK(ps.save(p, err));
    fs::path out;
    CHECK(st.exportProject(s, ps, tmp.path / "Export", out, err));
    CHECK(fs::is_regular_file(out / "Concerto.json"));
    CHECK(fs::is_regular_file(out / "Profiles" / "Apertura" / "Apertura.json"));
    CHECK(fs::is_regular_file(out / "Profiles" / "Apertura" / "Audio" / "a.wav"));
    CHECK(fs::is_regular_file(out / "Profiles" / "Lenta" / "Lenta.json"));
    CHECK(!fs::exists(out / "Profiles" / "Apertura_2"));
    s.songs.push_back("Inesistente");
    CHECK(!st.exportProject(s, ps, tmp.path / "Export", out, err));

    // Configurazione LIVE: valori validi conservati, altri corretti.
    zl8::AppConfig cfg;
    cfg.live.transitionMs = 250;
    cfg.live.autosaveSec = 30;
    cfg.live.lastProfile = "Apertura";
    CHECK(zl8::saveConfig(tmp.path / "c.json", cfg, err));
    zl8::AppConfig back;
    auto r = zl8::loadConfig(tmp.path / "c.json", back);
    CHECK(r.ok && r.warnings.empty() && back.live.transitionMs == 250 && back.live.autosaveSec == 30 &&
          back.live.lastProfile == "Apertura");
    cfg.live.transitionMs = 333;
    cfg.live.autosaveSec = 2;
    CHECK(!zl8::sanitizeConfig(cfg).empty());
    CHECK(cfg.live.transitionMs == 100 && cfg.live.autosaveSec >= 15);
}

/**
 * @brief Verifica le transizioni fra scene e brani.
 *
 * Transizioni fra scene/brani: il fader del Master e la mandata al monitor arrivano al nuovo
 * valore esattamente dopo la durata scelta, senza salti.
 */
static void testSceneTransitions()
{
    for(float ms : {50.0f, 100.0f, 250.0f, 500.0f}){
        zl8::MixerModel m;
        m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
        for(size_t i = 0; i < 12; ++i){
            m.channel(i).mute = (i != 2);
        }
        m.monitorSend(0, 2).levelDb = 0.0f;
        m.monitor(0).outLeft = 2;
        m.monitor(0).outRight = 3;
        OfflineRig rig(0);
        rig.e.setMixer(m.snapshot());
        rig.e.setMonitors(m.monitorSnapshot());
        auto sig = [](unsigned c, size_t) { return c == 2 ? 0.5f : 0.0f; };
        rig.run(4, sig);
        const float a0 = rig.out[255], m0 = rig.out[2 * 256 + 255];
        m.master().faderDb = -120.0f;
        m.master().mute = true;
        m.monitorSend(0, 2).levelDb = -6.0206f;
        auto snap = m.snapshot();
        snap.rampSec = ms / 1000.0f;
        auto mon = m.monitorSnapshot();
        mon.rampSec = ms / 1000.0f;
        rig.e.setMixer(snap);
        rig.e.setMonitors(mon);
        const size_t n = static_cast<size_t>(ms * 48.0f);
        std::vector<float> a, b;
        for(size_t k = 0; k < n / 256 + 3; ++k){
            rig.run(1, sig);
            for(unsigned i = 0; i < 256; ++i){
                a.push_back(rig.out[i]);
                b.push_back(rig.out[2 * 256 + i]);
            }
        }
        float stepA = 0, stepB = 0;
        float prevA = a0, prevB = m0;
        for(size_t i = 0; i < a.size(); ++i){
            stepA = std::max(stepA, std::fabs(a[i] - prevA));
            stepB = std::max(stepB, std::fabs(b[i] - prevB));
            prevA = a[i];
            prevB = b[i];
        }
        // Rampa lineare: passo massimo circa (differenza / campioni).
        CHECK(stepA <= 1.5f * a0 / n + 1e-6f);
        CHECK(stepB <= 1.5f * (m0 * 0.5f) / n + 1e-6f);
        CHECK(std::fabs(a[n / 2] - a0 * 0.5f) < 0.02f);  // a metà strada a metà tempo
        CHECK(std::fabs(a[n]) < 1e-6f && std::fabs(a.back()) < 1e-6f);
        CHECK(std::fabs(b[n] - m0 * 0.5f) < 1e-4f && std::fabs(b.back() - m0 * 0.5f) < 1e-4f);
        CHECK(a[n - 2 * 48] > 0.0f);  // non arriva prima del tempo
    }
}

/**
 * @brief Verifica il cambio di brano fra i due slot.
 *
 * Cambio di brano: il nuovo slot entra fermo, il vecchio si dissolve e poi resta in pausa; nessuna
 * allocazione durante la dissolvenza.
 */
static void testSongSwitch()
{
    TempDir tmp("switch");
    CHECK(writeWavFloat(tmp.path / "base.wav", 2, 48000, rampData(2, 96000)));
    OfflineRig rig(0);
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    for(size_t i = 0; i < 12; ++i){
        m.channel(i).mute = true;
    }
    rig.e.setMixer(m.snapshot());
    rig.e.setMonitors(m.monitorSnapshot());
    auto zero = [](unsigned, size_t) { return 0.0f; };
    rig.run(2, zero);
    std::string err;
    CHECK(rig.e.activeSlot() == 0);
    auto& a = rig.e.backingSlot(0);
    auto& nb = rig.e.backingSlot(1);
    CHECK(&rig.e.backing() == &a);
    CHECK(a.load({tmp.path / "base.wav"}, err) && a.waitReady(3.0));
    CHECK(nb.load({tmp.path / "base.wav"}, err) && nb.waitReady(3.0));  // precarico: silenzio
    a.play();
    int64_t n = 0;
    bool same = true;
    for(int k = 0; k < 8; ++k, n += 256){
        rig.run(1, zero);
        for(unsigned i = 0; i < 256; ++i){
            same = same && std::fabs(rig.out[i] - rampVal(n + i)) < 1e-6f;
        }
    }
    CHECK(same);
    CHECK(nb.state() == zl8::BackingPlayer::State::Stopped);
    rig.e.setActiveSlot(1, 0.1f);
    CHECK(rig.e.activeSlot() == 1 && &rig.e.backing() == &nb);
    const int64_t n0 = n, len = 4800;
    bool fade = true;
    g_allocs = 0;
    g_countAllocs = true;
    for(int k = 0; k < 24; ++k, n += 256){
        rig.e.process(rig.in.data(), rig.out.data(), rig.frames, false, false);
        for(unsigned i = 0; i < 256; ++i){
            const int64_t t = n + i - n0;
            const float g = 1.0f - std::min<float>(1.0f, static_cast<float>(t) / len);
            fade = fade && std::fabs(rig.out[i] - rampVal(n + i) * g) < 1e-5f;
        }
    }
    g_countAllocs = false;
    CHECK(fade);
    CHECK(g_allocs.load() == 0);
    CHECK(a.state() == zl8::BackingPlayer::State::Paused);
    CHECK(nb.state() == zl8::BackingPlayer::State::Stopped);
    rig.run(2, zero);
    CHECK(std::fabs(rig.out[100]) < 1e-9f);
    nb.play();  // il nuovo brano parte dal suo inizio
    rig.run(1, zero);
    CHECK(std::fabs(rig.out[10] - rampVal(10)) < 1e-6f);
    a.unload();
    nb.unload();
}

// --- Aggiornamenti e lettura dello spettro ---------------------------------
/**
 * @brief Verifica il recupero di una registrazione interrotta.
 *
 * Backup continuo: durante la registrazione il WAV è sempre leggibile; dopo un crash le
 * intestazioni vengono riparate e la sessione segnata come recuperata.
 */
static void testRecordingCrashSafety()
{
    TempDir tmp("crash");
    OfflineRig rig(0);
    setupRecMixer(rig);
    auto& rec = rig.e.recorder();
    std::string err;
    const std::vector<zl8::RecordSource> one{{zl8::TapKind::Input, 1, 1, "In2"}};
    CHECK(rec.start(tmp.path / "Audio", one, 48000, zl8::SampleFormat::Pcm24, err));
    rig.run(20, recSig);
    std::this_thread::sleep_for(std::chrono::milliseconds(2300));
    rig.run(1, recSig);  // sveglia lo scrittore: sincronizza le intestazioni
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    const auto live = rec.files()[0];
    unsigned ch = 0, rate = 0, bits = 0;
    // Registrazione ancora in corso: si legge una copia, come farebbe l'utente
    // (su Windows dr_wav apre in lettura solo i file che nessuno sta scrivendo).
    const auto copy = tmp.path / "copia.wav";
    std::error_code copyErr;
    fs::copy_file(live, copy, copyErr);
    CHECK(!copyErr);
    auto d = readWav(copy, ch, rate, bits);
    CHECK(ch == 1 && rate == 48000 && bits == 24);
    CHECK(d.size() >= 20u * 256u);
    float maxErr = 0;
    for(size_t n = 0; n < d.size(); ++n){
        maxErr = std::max(maxErr, std::fabs(d[n] - recSig(1, n)));
    }
    CHECK(maxErr < 1e-6f);
    rec.stop();

    // File "crashato": dimensioni a zero come appena creato.
    const auto broken = tmp.path / "rotto.wav";
    fs::copy_file(live, broken);
    {
        std::fstream f(broken, std::ios::in | std::ios::out | std::ios::binary);
        const char zero[4] = {};
        f.seekp(4);
        f.write(zero, 4);
        f.seekp(40);  // drwav senza chunk extra: "data" a 36
        f.write(zero, 4);
        // Mezzo campione in coda (scrittura interrotta).
        f.seekp(0, std::ios::end);
        f.write("\x01", 1);
    }
    uint64_t frames = 0;
    CHECK(zl8::repairWav(broken, frames, err));
    CHECK(frames == 21u * 256u);
    d = readWav(broken, ch, rate, bits);
    CHECK(d.size() == 21u * 256u);
    CHECK(!d.empty() && std::fabs(d.back() - recSig(1, d.size() - 1)) < 1e-6f);
    std::ofstream(tmp.path / "testo.wav") << "non sono un wav, davvero no, decisamente non lo sono per niente";
    CHECK(!zl8::repairWav(tmp.path / "testo.wav", frames, err) && !err.empty());
    // Blocco con lunghezza assurda: prima la posizione tornava a zero e il ciclo non finiva mai.
    std::ofstream(tmp.path / "assurdo.wav", std::ios::binary)
        << std::string("RIFF\0\0\0\0WAVEjunk\xF8\xFF\xFF\xFF", 20) << std::string(100, '\0');
    CHECK(!zl8::repairWav(tmp.path / "assurdo.wav", frames, err));

    // Sessione interrotta: trovata, recuperata, poi non più proposta.
    const auto root = tmp.path / "Recordings";
    const auto sess = root / "Concerto";
    fs::create_directories(sess / "Audio");
    fs::create_directories(root / "Finita");
    fs::copy_file(broken, sess / "Audio" / "01_In2.wav");
    {
        std::fstream f(sess / "Audio" / "01_In2.wav", std::ios::in | std::ios::out | std::ios::binary);
        const char zero[4] = {};
        f.seekp(40);
        f.write(zero, 4);
    }
    std::ofstream(sess / "InfoSessione.json")
        << R"({"format":"ZoomL8Advanced.Session","stopped":"","sampleRate":48000})";
    std::ofstream(root / "Finita" / "InfoSessione.json")
        << R"({"format":"ZoomL8Advanced.Session","stopped":"2026-01-01T00:00:00","sampleRate":48000})";
    auto found = zl8::findInterruptedSessions(root);
    CHECK(found.size() == 1 && found[0].filename() == "Concerto");
    CHECK(zl8::recoverSession(sess, frames, err));
    CHECK(frames == 21u * 256u);
    {
        std::ifstream in(sess / "InfoSessione.json");
        const auto j = nlohmann::json::parse(in, nullptr, false);
        CHECK(j.value("recovered", false));
        CHECK(j.value("frames", 0u) == 21u * 256u);
        CHECK(j.value("stopped", std::string()).find("interrotta") == 0);
        CHECK(std::fabs(j.value("durationSec", 0.0) - 21.0 * 256.0 / 48000.0) < 1e-9);
    }
    CHECK(zl8::findInterruptedSessions(root).empty());
    CHECK(zl8::findInterruptedSessions(tmp.path / "nessuna").empty());
}

/**
 * @brief Aspetta una condizione facendo girare il motore con ingressi muti.
 * @param rig Motore di prova.
 * @param done Condizione da aspettare.
 * @return true se la condizione si avvera entro 5 secondi.
 */
template <typename F>
static bool runUntil(OfflineRig& rig, F done)
{
    for(int i = 0; i < 2500 && !done(); ++i){
        rig.run(1, [](unsigned, size_t) { return 0.0f; });
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return done();
}

/**
 * @brief Verifica il riascolto: posizione, traccia che parte più avanti, volume, fine e pausa.
 */
static void testTakePlayer()
{
    TempDir tmp("take");
    std::vector<float> a(48000), b(4800);
    for(size_t i = 0; i < a.size(); ++i){
        a[i] = 0.25f + static_cast<float>(i) * 1e-6f;
    }
    std::fill(b.begin(), b.end(), 0.5f);
    CHECK(writeWavFloat(tmp.path / "a.wav", 1, 48000, a));
    CHECK(writeWavFloat(tmp.path / "b.wav", 1, 48000, b));
    zl8::TakePlayer p;
    std::string err, warn;
    CHECK(!p.load({}, err) && !p.loaded());
    CHECK(!p.load({{tmp.path / "manca.wav", 0}}, err) && !err.empty());
    CHECK(p.load({{tmp.path / "a.wav", 0}, {tmp.path / "manca.wav", 0}, {tmp.path / "b.wav", 24000}}, err, &warn));
    CHECK(!warn.empty());
    CHECK(std::fabs(p.duration() - 1.0) < 1e-9);

    std::vector<float> l(256), r(256);
    // Aspetta che la coda sia pronta: il primo blocco utile parte dalla posizione chiesta.
    auto firstBlock = [&] {
        for(int i = 0; i < 2500; ++i){
            if(p.render(l.data(), r.data(), 256)){
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    };
    CHECK(!p.render(l.data(), r.data(), 256));  // fermo
    CHECK(p.seekFrame(23936) == 23936);
    p.play();
    CHECK(firstBlock());
    CHECK(p.positionFrames() == 23936 + 256);
    // Il primo blocco sale in rampa: il secondo è a regime.
    CHECK(p.render(l.data(), r.data(), 256));
    CHECK(std::fabs(l[0] - (a[24192] + 0.5f)) < 1e-5f && l[0] == r[0]);
    // La seconda traccia finisce a 28800.
    CHECK(p.seekFrame(28544) == 28544);
    CHECK(firstBlock());
    CHECK(p.render(l.data(), r.data(), 256));
    CHECK(std::fabs(l[10] - a[28810]) < 1e-5f);
    // Traccia esclusa dall'ascolto: effetto entro un blocco.
    p.setTrackGain(0, 0.0f);
    CHECK(p.render(l.data(), r.data(), 256));
    CHECK(p.render(l.data(), r.data(), 256));
    CHECK(l[0] == 0.0f);
    p.setTrackGain(0, 1.0f);
    // Pausa: un blocco in dissolvenza, che non conta come avanzamento, poi silenzio.
    CHECK(p.render(l.data(), r.data(), 256));
    p.pause();
    CHECK(!p.render(l.data(), r.data(), 256));
    CHECK(std::fabs(l[255]) < 1e-6f && std::fabs(l[0]) > 0.1f);
    CHECK(!p.render(l.data(), r.data(), 256) && l[0] == 0.0f);
    // Fine: si ferma da solo; con pastEnd il tempo prosegue in silenzio.
    p.seekFrame(47900);
    p.play();
    CHECK(firstBlock());
    CHECK(!p.playing() && p.positionFrames() == 48000);
    p.seekFrame(47900);
    p.play(true);
    CHECK(firstBlock());
    CHECK(p.render(l.data(), r.data(), 256));
    CHECK(p.playing() && p.positionFrames() == 47900 + 512);
    CHECK(p.underruns() == 0);
    p.unload();
    CHECK(!p.loaded() && !p.render(l.data(), r.data(), 256));
}

/**
 * @brief Verifica la sovraincisione: la traccia nuova cade sul campione giusto, ritardo compensato.
 */
static void testOverdub()
{
    TempDir tmp("overdub");
    // Registrazione originale: un impulso a 30000.
    std::vector<float> orig(48000, 0.0f);
    orig[30000] = 0.5f;
    CHECK(writeWavFloat(tmp.path / "orig.wav", 1, 48000, orig));
    constexpr size_t kDelay = 700;  // uscita 1 -> ingresso 1
    OfflineRig rig(kDelay);
    auto& p = rig.e.takes();
    std::string err;
    rig.e.setTakeOutput(0);
    CHECK(p.load({{tmp.path / "orig.wav", 0}}, err));
    constexpr int64_t kFrom = 20000;
    CHECK(p.seekFrame(kFrom) == kFrom);
    zl8::RecordOptions opt;
    opt.followTransport = true;
    opt.skipFrames = kDelay;
    opt.firstNumber = 2;
    auto& rec = rig.e.recorder();
    const std::vector<zl8::RecordSource> one{{zl8::TapKind::Input, 0, 1, "In1 sovr. 1"}};
    CHECK(rec.start(tmp.path / "Audio", one, 48000, zl8::SampleFormat::Float32, err, opt));
    rig.run(8, [](unsigned, size_t) { return 0.0f; });
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    CHECK(rec.status().frames == 0);  // riascolto fermo: non registra niente
    p.play(true);
    CHECK(runUntil(rig, [&] { return p.positionFrames() >= 52000; }));  // oltre la fine dell'originale
    auto st = rec.stop();
    const int64_t end = p.positionFrames();
    p.pause();
    CHECK(st.frames == static_cast<uint64_t>(end - kFrom) - kDelay);
    CHECK(rec.files()[0].filename() == "02_In1 sovr. 1.wav");
    unsigned ch = 0, rate = 0, bits = 0;
    const auto d = readWav(rec.files()[0], ch, rate, bits);
    size_t best = 0;
    for(size_t i = 0; i < d.size(); ++i){
        best = std::fabs(d[i]) > std::fabs(d[best]) ? i : best;
    }
    // Se nessun campione è mancato, chi suona sul colpo viene registrato sul colpo.
    CHECK(p.underruns() > 0 || (!d.empty() && best == 30000 - kFrom));
    // Numero già usato: il file esistente non viene sovrascritto.
    CHECK(rec.start(tmp.path / "Audio", one, 48000, zl8::SampleFormat::Float32, err, opt));
    rec.stop();
    CHECK(rec.files()[0].filename() == "02_In1 sovr. 1_2.wav");
}

/**
 * @brief Verifica il metronomo di RECORDING: conteggio, partenza sul campione esatto, griglia del brano.
 */
static void testMetronome()
{
    zl8::ClickSettings cs;
    cs.enabled = true;
    cs.bpm = 300;  // 9600 campioni per battito a 48 kHz
    cs.beatsPerBar = 3;
    // Battiti prima dell'inizio: -9600 è il terzo della battuta, 0 il primo.
    {
        zl8::ClickGenerator ck;
        ck.prepare(48000);
        ck.setSettings(cs);
        std::vector<float> buf(256);
        std::vector<int64_t> pos(256, zl8::ClickGenerator::kSilent);
        ck.render(buf.data(), 256, pos.data(), true);
        CHECK(buf[0] == 0.0f && ck.currentBeat() == -1);
        for(size_t i = 0; i < 256; ++i){
            pos[i] = -9600 - 100 + static_cast<int64_t>(i);
        }
        ck.render(buf.data(), 256, pos.data(), true);
        CHECK(buf[99] == 0.0f && buf[100] > 0.1f && ck.currentBeat() == 2);
        ck.render(buf.data(), 256, pos.data());  // il click delle basi non batte a posizioni negative
        CHECK(ck.currentBeat() == -1);
    }
    // Punto più alto attorno a un campione atteso.
    auto peakNear = [](const std::vector<float>& d, size_t at) {
        size_t best = at >= 100 ? at - 100 : 0;
        for(size_t i = best; i < std::min(d.size(), at + 100); ++i){
            best = std::fabs(d[i]) > std::fabs(d[best]) ? i : best;
        }
        return best < d.size() && std::fabs(d[best]) > 0.1f ? best : d.size();
    };
    TempDir tmp("metronomo");
    constexpr size_t kDelay = 700;  // uscita 1 -> ingresso 1: chi suona esattamente sul battito che sente
    cs.beatsPerBar = 1;
    zl8::RecordOptions opt;
    opt.followTransport = true;
    opt.skipFrames = kDelay;
    const std::vector<zl8::RecordSource> one{{zl8::TapKind::Input, 0, 1, "In1"}};
    auto silence = [](unsigned, size_t) { return 0.0f; };
    std::string err;
    unsigned ch = 0, rate = 0, bits = 0;
    {
        // Registrazione nuova: 38 blocchi di conteggio, poi il file comincia sul primo battito.
        OfflineRig rig(kDelay);
        rig.e.setTakeOutput(0);
        rig.e.metronome().setSettings(cs);
        auto& rec = rig.e.recorder();
        CHECK(rec.start(tmp.path / "Nuova", one, 48000, zl8::SampleFormat::Float32, err, opt));
        rig.run(4, silence);
        CHECK(!rig.e.countingIn() && rec.status().frames == 0);
        rig.e.startTransport(0, 9600, false);
        rig.run(38, silence);
        CHECK(rig.e.countingIn() && rig.e.metronome().currentBeat() == 0);
        // Ultimo blocco del conteggio: comincia 256 campioni prima della partenza.
        auto clock = rig.e.metronomeClock();
        CHECK(clock.running && clock.position == -256 && clock.startAt == 0 && clock.steadyUs > 0);
        rig.run(100, silence);
        CHECK(!rig.e.countingIn());
        clock = rig.e.metronomeClock();
        CHECK(clock.running && clock.position == 99 * 256 && clock.startAt == clock.position);
        const auto st = rec.stop();
        CHECK(st.frames == 100u * 256u - kDelay);
        const auto d = readWav(rec.files()[0], ch, rate, bits);
        CHECK(peakNear(d, 0) == 0 && peakNear(d, 9600) == 9600 && peakNear(d, 19200) == 19200);
        rig.e.stopTransport();
        rig.run(20, silence);
        CHECK(rig.e.metronome().currentBeat() == -1 && !rig.e.metronomeClock().running);
    }
    {
        // Sovraincisione da metà: il riascolto aspetta il conteggio e i battiti seguono il brano.
        CHECK(writeWavFloat(tmp.path / "orig.wav", 1, 48000, std::vector<float>(48000, 0.0f)));
        OfflineRig rig(kDelay);
        rig.e.setTakeOutput(0);
        rig.e.metronome().setSettings(cs);
        auto& p = rig.e.takes();
        CHECK(p.load({{tmp.path / "orig.wav", 0}}, err));
        CHECK(p.seekFrame(20000) == 20000);
        rig.run(2, silence);
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        auto& rec = rig.e.recorder();
        CHECK(rec.start(tmp.path / "Sovr", one, 48000, zl8::SampleFormat::Float32, err, opt));
        rig.e.startTransport(20000, 9600, true);
        p.play(true);
        rig.run(38, silence);
        CHECK(p.playing() && p.positionFrames() == 20000 && rec.status().frames == 0);
        CHECK(runUntil(rig, [&] { return p.positionFrames() >= 40000; }));
        const auto st = rec.stop();
        CHECK(st.frames == static_cast<uint64_t>(p.positionFrames() - 20000) - kDelay);
        const auto d = readWav(rec.files()[0], ch, rate, bits);
        CHECK(peakNear(d, 28800 - 20000) == 28800 - 20000);
        p.pause();
    }
}

/**
 * @brief Verifica le registrazioni da salvare: elenco, salvataggio, scarto, sovraincisioni, recupero.
 */
static void testPendingSessions()
{
    TempDir tmp("pending");
    const auto root = tmp.path / "Recordings";
    const auto pend = root / zl8::kPendingFolder;
    std::string err;
    CHECK(zl8::findPendingSessions(root).empty());
    fs::path dir;
    CHECK(zl8::createSessionFolders(pend, "Prova", dir, err));
    CHECK(writeWavFloat(dir / "Audio" / "01_A.wav", 1, 48000, std::vector<float>(4800, 0.1f)));
    CHECK(writeWavFloat(dir / "Audio" / "02_A.wav", 1, 48000, std::vector<float>(1000, 0.1f)));
    zl8::SessionInfo info;
    info.name = "Prova";
    info.stopped = "2027-01-01T10:00:00";
    info.sampleRate = 48000;
    info.sources = {{zl8::TapKind::Input, 0, 1, "A"}, {zl8::TapKind::Input, 0, 1, "A sovr. 1"}};
    info.files = {"Audio/01_A.wav", "Audio/02_A.wav"};
    info.takes = {{0, 4800, 0, true, 0.0f}, {4500, 1000, 1, false, -6.0f}};
    CHECK(zl8::sessionLength(info) == 5500);
    CHECK(zl8::writeSessionInfo(dir, info, err));
    zl8::SessionInfo back;
    CHECK(zl8::readSessionInfo(dir, back, err));
    CHECK(back.takes.size() == 2 && back.takes[1].offsetFrames == 4500 && back.takes[1].take == 1);
    CHECK(!back.takes[1].listen && back.takes[1].gainDb == -6.0f && back.sources[1].name == "A sovr. 1");
    CHECK(zl8::sessionTrackPath(dir, back, 1) == dir / "Audio" / "02_A.wav");
    CHECK(zl8::findPendingSessions(root).size() == 1);

    // Blocco durante la sovraincisione: la durata resta la fine più lontana.
    info.stopped.clear();
    CHECK(zl8::writeSessionInfo(dir, info, err));
    CHECK(zl8::findInterruptedSessions(pend).size() == 1);
    uint64_t frames = 0;
    CHECK(zl8::recoverSession(dir, frames, err));
    CHECK(frames == 5500);
    CHECK(zl8::readSessionInfo(dir, back, err) && back.recovered && back.takes[1].frames == 1000);

    // Salvataggio: mai sopra una sessione esistente; "Da salvare" vuota viene tolta.
    fs::create_directories(root / "Brano");
    fs::path saved;
    CHECK(zl8::savePendingSession(dir, root, "Brano", saved, err));
    CHECK(saved.filename() == "Brano_2" && fs::exists(saved / "Audio" / "01_A.wav"));
    CHECK(!fs::exists(dir) && !fs::exists(pend));
    CHECK(zl8::readSessionInfo(saved, back, err) && back.name == "Brano_2");

    // Si toglie solo l'ultima sovraincisione, mai l'originale.
    CHECK(zl8::removeLastTake(saved, back, err));
    CHECK(back.takes.size() == 1 && back.frames == 4800);
    CHECK(!fs::exists(saved / "Audio" / "02_A.wav") && fs::exists(saved / "Audio" / "01_A.wav"));
    CHECK(!zl8::removeLastTake(saved, back, err));

    // Una sola traccia a scelta: le altre restano, anche quelle della stessa sovraincisione.
    for(const char* f : {"02_B.wav", "03_C.wav", "04_D.wav"}){
        CHECK(writeWavFloat(saved / "Audio" / f, 1, 48000, std::vector<float>(1000, 0.1f)));
        back.sources.push_back({zl8::TapKind::Input, 1, 1, f});
        back.files.push_back(std::string("Audio/") + f);
        back.takes.push_back({0, 1000, f[1] == '4' ? 2u : 1u, true, 0.0f});
    }
    back.metroBpm = 92.5f;
    back.metroBeats = 3;
    back.metroFirstSec = 1.25;
    CHECK(!zl8::removeTakeTrack(saved, back, 0, err) && !zl8::removeTakeTrack(saved, back, 9, err));
    CHECK(zl8::removeTakeTrack(saved, back, 1, err));
    CHECK(!fs::exists(saved / "Audio" / "02_B.wav") && fs::exists(saved / "Audio" / "03_C.wav"));
    CHECK(zl8::readSessionInfo(saved, back, err) && back.files.size() == 3 && back.files[1] == "Audio/03_C.wav");
    CHECK(back.takes[1].take == 1 && back.takes[2].take == 2);
    CHECK(back.metroBpm == 92.5f && back.metroBeats == 3 && back.metroFirstSec == 1.25);

    // Lo scarto elimina solo dentro "Da salvare".
    CHECK(!zl8::discardPendingSession(saved, err) && fs::exists(saved));
    CHECK(zl8::createSessionFolders(pend, "Via", dir, err));
    CHECK(zl8::discardPendingSession(dir, err) && !fs::exists(dir));

    // Percorsi fuori dalla sessione ignorati; sessioni vecchie: i mix non si ascoltano.
    const auto old = root / "Vecchia";
    fs::create_directories(old);
    std::ofstream(old / "InfoSessione.json")
        << R"({"format":"ZoomL8Advanced.Session","sampleRate":48000,"frames":480,"tracks":[)"
           R"({"name":"CH1","source":"input","index":0,"channels":1,"file":"Audio/01_CH1.wav"},)"
           R"({"name":"Mix Master","source":"master","index":0,"channels":2,"file":"Audio/02_Mix.wav"},)"
           R"({"name":"X","source":"input","index":1,"channels":1,"file":"../fuori.wav"}]})";
    CHECK(zl8::readSessionInfo(old, back, err));
    CHECK(back.files.size() == 2 && back.takes[0].listen && !back.takes[1].listen && back.takes[0].frames == 480);
    std::ofstream(old / "InfoSessione.json") << "rotto";
    CHECK(!zl8::readSessionInfo(old, back, err) && !err.empty());
}

/**
 * @brief Verifica gli aggiornamenti e i nomi delle note.
 */
static void testUpdatesAndNotes()
{
    CHECK(zl8::compareVersions("0.10.0", "0.9.5") > 0);
    CHECK(zl8::compareVersions("v1.2", "1.2.0") == 0);
    CHECK(zl8::compareVersions("1.2.3", "1.10.0") < 0);
    CHECK(zl8::compareVersions("v2.0.0-beta", "1.9.9") > 0);

    zl8::UpdateInfo u;
    std::string err;
    const char* ahead = R"({"status":"ahead","ahead_by":2,"behind_by":0,
        "html_url":"https://github.com/o/r/compare/a...b",
        "commits":[{"commit":{"message":"Prima modifica\n\ndettagli"}},{"commit":{"message":"Seconda"}}]})";
    CHECK(zl8::parseCompareResponse(ahead, u, err));
    CHECK(u.available && u.aheadBy == 2 && u.commits.size() == 2);
    CHECK(u.commits[0] == "Seconda" && u.commits[1] == "Prima modifica");  // più recente per primo
    CHECK(u.pageUrl == "https://github.com/o/r/compare/a...b");
    zl8::UpdateInfo same;
    CHECK(zl8::parseCompareResponse(R"({"status":"identical","ahead_by":0,"commits":[]})", same, err) && !same.available);
    zl8::UpdateInfo behind;
    CHECK(zl8::parseCompareResponse(R"({"status":"behind","ahead_by":0,"behind_by":3})", behind, err) && !behind.available);
    CHECK(!zl8::parseCompareResponse(R"({"message":"Not Found"})", u, err));
    CHECK(!zl8::parseCompareResponse("<html>", u, err));
    std::string tag, url;
    CHECK(zl8::parseReleaseResponse(R"({"tag_name":"v0.11.0","html_url":"https://x/y"})", tag, url, err) && tag == "v0.11.0" &&
          url == "https://x/y");
    CHECK(!zl8::parseReleaseResponse(R"({"message":"Not Found"})", tag, url, err));

    // Programmi esterni senza shell (argomenti con spazi passati intatti).
    std::string out;
    int code = -1;
#if defined(_WIN32)
    CHECK(zl8::runProgram({"cmd", "/c", "echo", "ciao"}, out, code, err) && code == 0 && out.find("ciao") != std::string::npos);
#else
    CHECK(zl8::runProgram({"sh", "-c", "printf '%s|' \"$0\" \"$1\"; exit 3", "a b", "c\"d"}, out, code, err));
    CHECK(code == 3 && out == "a b|c\"d|");
#endif
    CHECK(!zl8::runProgram({"programma-che-non-esiste-zl8"}, out, code, err) && !err.empty());

    // Configurazione: repository valido conservato, non valido corretto.
    zl8::AppConfig cfg;
    cfg.updates.repository = "qualcuno/altro-repo";
    cfg.updates.checkAtStartup = false;
    CHECK(zl8::sanitizeConfig(cfg).empty());
    TempDir tmp("upd");
    CHECK(zl8::saveConfig(tmp.path / "c.json", cfg, err));
    zl8::AppConfig back;
    auto r = zl8::loadConfig(tmp.path / "c.json", back);
    CHECK(r.ok && back.updates.repository == "qualcuno/altro-repo" && !back.updates.checkAtStartup);
    cfg.updates.repository = "https://evil/x y";
    CHECK(!zl8::sanitizeConfig(cfg).empty() && cfg.updates.repository.empty());
    cfg.updates.repository.clear();
    CHECK(zl8::sanitizeConfig(cfg).empty());  // vuoto = automatico

    // Nome della nota per la lettura dello spettro col mouse.
    CHECK(zl8::noteName(440.0f) == "A4");
    CHECK(zl8::noteName(261.6256f) == "C4");
    CHECK(zl8::noteName(27.5f) == "A0");
    CHECK(zl8::noteName(16.3516f) == "C0");
    CHECK(zl8::noteName(10.0f).rfind("D#-1", 0) == 0 || zl8::noteName(10.0f).rfind("E-1", 0) == 0);
    CHECK(zl8::noteName(452.9f) == "A4 +50 cent" || zl8::noteName(452.9f) == "A#4 -50 cent");
    CHECK(zl8::noteName(445.0f) == "A4 +20 cent");
    CHECK(zl8::noteName(0.0f).empty() && zl8::noteName(50000.0f).empty());
}

/**
 * @brief Verifica etichette, sorgenti e posizioni sulla mappa del palco.
 *
 * Etichette, tipo di sorgente e posizione sulla mappa del palco.
 */
static void testChannelLabelsAndStage()
{
    CHECK(zl8::sourceTypes().size() >= 10);
    CHECK(zl8::findSourceType("vox") != nullptr);
    CHECK(zl8::findSourceType("kick") != nullptr);
    CHECK(zl8::findSourceType("inesistente") == nullptr);
    CHECK(zl8::findSourceType("") == nullptr);
    for(const auto& t : zl8::sourceTypes()){
        CHECK(zl8::findSourceType(t.id) == &t);
        CHECK(t.name && *t.name);
    }

    std::vector<std::string> names;
    for(unsigned i = 0; i < 12; ++i){
        names.push_back(zl8::mixerInputName(kL8, i));
    }
    zl8::MixerModel m;
    m.setChannels(names, kL8);
    m.channel(2).label = "Voce Marco - SM58";
    m.channel(2).source = "vox";
    m.channel(2).stageX = 0.5f;
    m.channel(2).stageY = 0.8f;
    m.channel(3).source = "kick";  // tipo senza etichetta e non posizionato
    const size_t vg = m.size();    // primo canale virtuale (BASE L)
    m.strip(vg).label = "Base";
    m.strip(vg).source = "computer";
    m.strip(vg).stageX = 0.1f;
    m.strip(vg).stageY = 0.2f;

    const std::string js = m.toJson();
    zl8::MixerModel back;
    back.setChannels(names, kL8);
    std::string err;
    CHECK(back.fromJson(js, err));
    CHECK(back.channel(2).label == "Voce Marco - SM58" && back.channel(2).source == "vox");
    CHECK(std::fabs(back.channel(2).stageX - 0.5f) < 1e-5f && std::fabs(back.channel(2).stageY - 0.8f) < 1e-5f);
    CHECK(back.channel(3).source == "kick" && back.channel(3).label.empty());
    CHECK(back.channel(3).stageX < 0.0f && back.channel(3).stageY < 0.0f);
    CHECK(back.strip(vg).label == "Base" && back.strip(vg).source == "computer");
    CHECK(std::fabs(back.strip(vg).stageX - 0.1f) < 1e-5f);
    // I campi vuoti non vengono scritti.
    CHECK(js.find("\"label\":\"\"") == std::string::npos);

    // Tipo sconosciuto rifiutato, coordinate fuori 0..1 = non posizionato.
    CHECK(back.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":1,"channels":[)"
                        R"({"source":"astronave","label":"X","stage":{"x":1.5,"y":0.2}},)"
                        R"({"source":"bass","stage":{"x":0.3,"y":-0.1}},)"
                        R"({"stage":"rotto"}]})",
                        err));
    CHECK(back.channel(0).source.empty() && back.channel(0).label == "X");
    CHECK(back.channel(0).stageX < 0.0f && back.channel(0).stageY < 0.0f);
    CHECK(back.channel(1).source == "bass" && back.channel(1).stageX < 0.0f);
    CHECK(back.channel(2).stageX < 0.0f);

    // Un mixer.json precedente (senza i nuovi campi) resta valido.
    zl8::MixerModel old;
    old.setChannels(names, kL8);
    CHECK(old.fromJson(R"({"format":"ZoomL8Advanced.Mixer","version":1,"channels":[{"name":"CH1","faderDb":-3}]})", err));
    CHECK(old.channel(0).label.empty() && old.channel(0).source.empty() && old.channel(0).stageX < 0.0f);
}

/**
 * @brief Verifica i comandi remoti.
 */
void testRemoteCommands();
/**
 * @brief Esegue i test degli effetti.
 */
void testEffects();
/**
 * @brief Verifica il server HTTP remoto.
 */
void testRemoteServerHttp();
/**
 * @brief Verifica la ricompilazione del programma.
 */
void testRebuildProgram();

/**
 * @brief Esegue i test dello spartito.
 */
void testScore();
/**
 * @brief Esegue i test dell'accordatore.
 */
void testTuner();
/**
 * @brief Esegue i test della scheda SD.
 */
void testSdCard();

/**
 * @brief Esegue tutti i test.
 * @param argc Numero di argomenti.
 * @param argv Argomenti della riga di comando.
 * @return 0 se tutti i test riescono, altrimenti 1.
 */
int main(int argc, char** argv)
{
    if(argc == 3 && !std::strcmp(argv[1], "--check-config")){
        zl8::AppConfig cfg;
        auto r = zl8::loadConfig(argv[2], cfg);
        for(const auto& w : r.warnings){
            std::cerr << "avviso: " << w << "\n";
        }
        if(!r.ok){
            std::cerr << "errore: " << r.error << "\n";
        }
        const bool ok = r.ok && r.warnings.empty();
        std::cout << (ok ? "PASS" : "FAIL") << " " << argv[2] << "\n";
        return ok ? 0 : 1;
    }

    testDefaults();
    testRoundTrip();
    testVersioning();
    testSanitize();
    testFilesAndPaths();
    testSettingsSession();
    testSpscRing();
    testDeviceRecognition();
    testMixerModels();
    testLimiter();
    testMetersAndTone();
    testLatencyMeasurement();
    testDemoEngine();
    testGainsAndPan();
    testMixerModel();
    testChannelLabelsAndStage();
    testRemoteCommands();
    testRemoteServerHttp();
    testRebuildProgram();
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
    testAudioFiles();
    testResampler();
    testBackingPlayer();
    testBackingSeekRightAfterLoad();
    testMultitrack();
    testClick();
    testVirtualChannels();
    testEngineBacking();
    testProfiles();
    testProfileFileNames();
    testSetlists();
    testSceneTransitions();
    testSongSwitch();
    testUpdatesAndNotes();
    testRecordingCrashSafety();
    testTakePlayer();
    testOverdub();
    testMetronome();
    testPendingSessions();
    testEffects();
    testScore();
    testTuner();
    testSdCard();
    testSecondScreen();

    std::cout << (g_checks - g_failures) << "/" << g_checks << " controlli superati\n";
    return g_failures == 0 ? 0 : 1;
}
