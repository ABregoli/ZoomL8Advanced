// ZOOM L-8 ADVANCED - strumento diagnostico (Fase 2).
//
// Serve a verificare sul mixer reale le ipotesi H1-H8 di docs/PIANO_DI_LAVORO.md
// e produce un report JSON da allegare quando si segnala un problema.
//
// Uso:
//   zl8_diag --list                      elenca API e dispositivi
//   zl8_diag [opzioni]                   diagnosi completa (default)
//     --api NOME          asio | wasapi | alsa | pulse | jack | auto (default auto)
//     --device NOME       dispositivo (default: il mixer Zoom, se trovato)
//     --rate HZ           44100 | 48000 (default 48000)
//     --buffer N          campioni per buffer (default 256)
//     --seconds S         durata della misura dei livelli (default 10)
//     --latency OUT IN    misura latenza da uscita OUT a ingresso IN (base 1)
//     --demo              usa le sorgenti virtuali (prova senza mixer)
//     --report FILE       percorso del report (default zl8_diag_report.json)
#include "AudioApp.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <thread>

using nlohmann::json;
using namespace std::chrono_literals;

namespace {

/**
 * @brief Converte un livello lineare in dB.
 * @param v Livello lineare.
 * @return Livello in dB.
 */
double toDb(float v)
{
    return v > 1e-9f ? 20.0 * std::log10(v) : -180.0;
}

/**
 * @brief Restituisce i dispositivi di tutte le API in formato JSON.
 * @return I dispositivi di tutte le API in formato JSON.
 */
json listAll()
{
    json apis = json::array();
    for(const auto& api : zl8::ZoomL8Device::compiledApis()){
        std::string err;
        auto devs = zl8::ZoomL8Device::listDevices(api, err);
        std::cout << "\n=== API " << api << " (" << devs.size() << " dispositivi)" << (err.empty() ? "" : "  [" + err + "]") << "\n";
        json ja = {{"api", api}, {"error", err}, {"devices", json::array()}};
        for(const auto& d : devs){
            std::string rates;
            for(unsigned r : d.sampleRates){
                rates += std::to_string(r) + " ";
            }
            std::cout << "  [" << d.id << "] " << d.name << (d.mixer ? std::string("   <-- ") + d.mixer->name : std::string()) << "\n"
                      << "      ingressi " << d.inputs << ", uscite " << d.outputs
                      << (d.defaultInput ? ", predefinito ingresso" : "") << (d.defaultOutput ? ", predefinito uscita" : "")
                      << "\n      frequenze: " << rates << "\n";
            ja["devices"].push_back({{"id", d.id}, {"name", d.name}, {"inputs", d.inputs}, {"outputs", d.outputs},
                                     {"sampleRates", d.sampleRates}, {"preferredRate", d.preferredSampleRate},
                                     {"defaultInput", d.defaultInput}, {"defaultOutput", d.defaultOutput},
                                     {"model", d.mixer ? std::string(d.mixer->id) : std::string()}});
        }
        apis.push_back(ja);
    }
    return apis;
}

/**
 * @brief Mostra il catalogo dei mixer e delle interfacce conosciute.
 *
 * Catalogo dei mixer e delle interfacce conosciute.
 * @return Codice di uscita del programma.
 */
int listModels()
{
    zl8::DeviceKind kind{};
    bool first = true;
    for(const auto& p : zl8::mixerCatalog()){
        if(first || p.kind != kind){
            std::cout << "\n"
                      << zl8::deviceKindName(p.kind) << "\n";
        }
        first = false;
        kind = p.kind;
        std::cout << "  " << std::left << std::setw(20) << p.id << std::setw(44) << p.name << std::right;
        if(p.inputs){
            std::cout << std::setw(2) << p.inputs << " in / " << std::setw(2) << p.outputs << " out";
        }
        else{
            std::cout << "canali USB non verificati";
        }
        std::cout << (*p.rates ? "  " : "") << p.rates << "\n";
    }
    return 0;
}

/**
 * @brief Scrive il rapporto su file.
 * @param path Percorso del file.
 * @param report Contenuto del rapporto.
 * @return true se la scrittura riesce, altrimenti false.
 */
bool writeReport(const std::string& path, const json& report)
{
    // Nomi di dispositivo o errori non UTF-8: sostituiti con U+FFFD invece di
    // un'eccezione. Il testo è pronto prima di aprire (e troncare) il file.
    const std::string text = report.dump(2, ' ', false, json::error_handler_t::replace);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text << "\n";
    out.flush();
    if(!out){
        std::cerr << "\nErrore: impossibile scrivere il report in " << path << "\n";
        return false;
    }
    std::cout << "\nReport scritto in " << path << "\n";
    return true;
}

}  // namespace

/**
 * @brief Punto di ingresso dello strumento di diagnosi.
 * @param argc Numero di argomenti.
 * @param argv Argomenti della riga di comando.
 * @return Codice di uscita del programma.
 */
int main(int argc, char** argv)
{
    zl8::AudioSettings s;
    s.demoMode = false;
    s.api = "auto";
    int seconds = 10;
    int latOut = -1, latIn = -1;
    bool listOnly = false;
    std::string reportPath = "zl8_diag_report.json";

    for(int i = 1; i < argc; ++i){
        auto arg = [&](const char* n) { return !std::strcmp(argv[i], n) && i + 1 < argc; };
        if(!std::strcmp(argv[i], "--list")){
            listOnly = true;
        }
        else if(!std::strcmp(argv[i], "--models")){
            return listModels();
        }
        else if(arg("--model")){
            s.mixerModel = argv[++i];
        }
        else if(!std::strcmp(argv[i], "--demo")){
            s.demoMode = true;
        }
        else if(arg("--api")){
            s.api = argv[++i];
        }
        else if(arg("--device")){
            s.inputDevice = argv[++i];
        }
        else if(arg("--rate")){
            s.sampleRate = static_cast<unsigned>(std::atoi(argv[++i]));
        }
        else if(arg("--buffer")){
            s.bufferFrames = static_cast<unsigned>(std::atoi(argv[++i]));
        }
        else if(arg("--seconds")){
            seconds = std::max(1, std::atoi(argv[++i]));
        }
        else if(arg("--report")){
            reportPath = argv[++i];
        }
        else if(!std::strcmp(argv[i], "--latency") && i + 2 < argc){
            latOut = std::atoi(argv[++i]) - 1;
            latIn = std::atoi(argv[++i]) - 1;
            if(latOut < 0 || latIn < 0){
                std::cerr << "--latency vuole due numeri di canale >= 1 (uscita e ingresso)\n";
                return 2;
            }
        }
        else{
            std::cout << "Uso: zl8_diag [--list] [--models] [--model ID] [--demo] [--api NOME] [--device NOME] [--rate HZ] [--buffer N]\n"
                         "                [--seconds S] [--latency OUT IN] [--report FILE]\n";
            return std::strcmp(argv[i], "--help") ? 2 : 0;
        }
    }

    std::cout << zl8::kAppName << " - diagnostica " << ZL8_VERSION_STRING << "\n";
    json report;
    report["tool"] = "zl8_diag";
    report["version"] = ZL8_VERSION_STRING;
#if defined(_WIN32)
    report["os"] = "windows";
#elif defined(__linux__)
    report["os"] = "linux";
#else
    report["os"] = "altro";
#endif
    report["apis"] = listAll();
    if(listOnly){
        return 0;
    }

    // Prova di apertura alle due frequenze dei mixer LiveTrak via USB (H5).
    json rates = json::object();
    if(!s.demoMode){
        for(unsigned r : zl8::ZoomL8Device::kUsbSampleRates){
            zl8::AudioEngine probe;
            zl8::AudioSettings t = s;
            t.sampleRate = r;
            std::string err;
            const bool ok = probe.start(t, err);
            std::this_thread::sleep_for(300ms);
            const auto st = probe.status();
            rates[std::to_string(r)] = {{"ok", ok}, {"error", err}, {"callbacks", st.callbacks}};
            std::cout << "\nApertura a " << r << " Hz: " << (ok ? "OK" : "FALLITA: " + err) << "\n";
            probe.stop();
        }
    }
    report["sampleRateProbe"] = rates;

    zl8::AudioEngine engine;
    std::string err;
    if(!engine.start(s, err)){
        std::cout << "\nImpossibile avviare il motore audio: " << err << "\n";
        report["error"] = err;
        writeReport(reportPath, report);
        return 1;
    }
    auto st = engine.status();
    std::cout << "\nMotore: " << zl8::engineStateName(st.state) << ", API " << st.api << "\n"
              << "Ingresso: " << st.inputDevice << (st.mixer ? std::string(" (") + st.mixer->name + ")" : std::string(" (modello generico)")) << "\n"
              << "Uscita  : " << st.outputDevice << "\n"
              << st.inputs << " ingressi, " << st.outputs << " uscite, " << st.sampleRate << " Hz, buffer "
              << st.bufferFrames << ", latenza dichiarata " << std::fixed << std::setprecision(2)
              << st.streamLatencyMs << " ms\n";

    // Livelli per canale (H4: suonare/parlare in un ingresso alla volta).
    std::cout << "\nMisura dei livelli per " << seconds
              << " s: manda un segnale a un ingresso alla volta per verificare l'ordine dei canali.\n";
    const unsigned nIn = engine.inputChannels();
    std::vector<float> maxPeak(nIn, 0.0f), lastRms(nIn, 0.0f);
    std::vector<bool> clip(nIn, false);
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while(std::chrono::steady_clock::now() < end){
        std::this_thread::sleep_for(100ms);
        for(unsigned c = 0; c < nIn; ++c){
            auto m = engine.readInputMeter(c);
            maxPeak[c] = std::max(maxPeak[c], m.peak);
            lastRms[c] = m.rms;
            clip[c] = clip[c] || m.clip;
        }
    }
    json chans = json::array();
    std::cout << "\n  #  canale         picco max   RMS finale\n";
    for(unsigned c = 0; c < nIn; ++c){
        const std::string name = engine.inputChannelName(c);
        std::cout << std::setw(3) << c + 1 << "  " << std::left << std::setw(14) << name << std::right
                  << std::setw(8) << std::setprecision(1) << toDb(maxPeak[c]) << " dBFS"
                  << std::setw(8) << toDb(lastRms[c]) << " dBFS" << (clip[c] ? "  CLIP" : "") << "\n";
        chans.push_back({{"index", c + 1}, {"name", name}, {"peakDb", toDb(maxPeak[c])},
                         {"rmsDb", toDb(lastRms[c])}, {"clip", static_cast<bool>(clip[c])}});
    }
    report["inputLevels"] = chans;

    // Latenza andata/ritorno (H7). Con lo L-8: uscita 1 (USB1 > CH7) e
    // ingresso 1 (MASTER L), con CH7 su USB e il suo fader alzato.
    if(latOut >= 0 && latIn >= 0 &&
       (static_cast<unsigned>(latOut) >= engine.outputChannels() || static_cast<unsigned>(latIn) >= nIn)){
        std::cout << "\nMisura di latenza saltata: il dispositivo ha " << engine.outputChannels() << " uscite e "
                  << nIn << " ingressi\n";
        report["latency"] = {{"error", "canale inesistente"}};
    }
    else if(latOut >= 0 && latIn >= 0){
        std::cout << "\nMisura di latenza: uscita " << latOut + 1 << " -> ingresso " << latIn + 1 << "\n";
        json lat;
        for(int k = 0; k < 3; ++k){
            std::string e;
            if(!engine.startLatencyMeasurement(static_cast<unsigned>(latOut), static_cast<unsigned>(latIn), e)){
                std::cout << "  errore: " << e << "\n";
                lat["error"] = e;
                break;
            }
            double ms = 0;
            unsigned frames = 0;
            zl8::AudioEngine::LatencyState ls;
            while((ls = engine.pollLatency(ms, frames)) == zl8::AudioEngine::LatencyState::Running){
                std::this_thread::sleep_for(20ms);
            }
            if(ls == zl8::AudioEngine::LatencyState::Done){
                std::cout << "  prova " << k + 1 << ": " << frames << " campioni = " << ms << " ms\n";
                lat["measurements"].push_back({{"frames", frames}, {"ms", ms}});
            }
            else if(ls == zl8::AudioEngine::LatencyState::TooNoisy){
                std::cout << "  prova " << k + 1 << ": ingresso troppo rumoroso, abbassa le altre sorgenti\n";
                lat["measurements"].push_back({{"tooNoisy", true}});
            }
            else{
                std::cout << "  prova " << k + 1 << ": impulso non rilevato (controlla routing e fader)\n";
                lat["measurements"].push_back({{"timeout", true}});
            }
            std::this_thread::sleep_for(300ms);
        }
        report["latency"] = lat;
    }

    st = engine.status();
    std::cout << "\nCallback: " << st.callbacks << ", overflow ingresso: " << st.inputOverflows
              << ", underflow uscita: " << st.outputUnderflows << ", carico DSP: " << std::setprecision(1)
              << st.dspLoad * 100.0f << " %\n";
    report["engine"] = {{"state", zl8::engineStateName(st.state)}, {"api", st.api}, {"inputDevice", st.inputDevice},
                        {"outputDevice", st.outputDevice}, {"model", st.mixer ? std::string(st.mixer->id) : std::string()}, {"sampleRate", st.sampleRate},
                        {"bufferFrames", st.bufferFrames}, {"inputs", st.inputs}, {"outputs", st.outputs},
                        {"streamLatencyMs", st.streamLatencyMs}, {"callbacks", st.callbacks},
                        {"inputOverflows", st.inputOverflows}, {"outputUnderflows", st.outputUnderflows},
                        {"dspLoad", st.dspLoad}, {"message", st.message}};
    engine.stop();

    return writeReport(reportPath, report) ? 0 : 1;
}
