// ZOOM L-8 ADVANCED - motore audio.
//
// Fase 2: stream RtAudio full duplex (o sorgenti DEMO), buffer configurabili,
// meter di ingresso/uscita, tono di prova, misura di latenza, limiter di
// protezione, conteggio underrun/overrun, riconnessione automatica.
// Fase 5: 4 bus monitor (mandate con rampe, EQ biquad, uscite proprie).
// Fase 4: copia degli ingressi verso l'analizzatore di spettro (thread a parte).
// Fase 3: mixing degli ingressi sul bus Master stereo con parametri ricevuti
// dalla GUI tramite TripleBuffer e rampe lineari di 10 ms (niente click).
//
// Regole del callback (process): nessuna allocazione, nessun lock, nessun
// accesso a disco, nessuna chiamata alla GUI. Lo scambio con gli altri thread
// avviene solo tramite variabili atomiche e code lock-free (SpscRing).
#include "AudioApp.h"

#include <RtAudio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#include <type_traits>

namespace zl8 {

namespace {

constexpr double kTwoPi = 6.283185307179586;
constexpr unsigned kMaxFrames = 8192;  // buffer interno massimo per callback
constexpr float kRmsWindowSec = 0.3f;
constexpr float kClipThreshold = 0.999f;    // ~ -0,01 dBFS
constexpr double kLatencyNoiseSec = 0.15;   // misura del rumore prima dell'impulso
constexpr double kLatencyTimeoutSec = 1.5;  // ricerca dell'impulso
constexpr unsigned kImpulseSamples = 4;
constexpr float kImpulseLevel = 0.8f;
constexpr double kMixRampSec = 0.010;  // rampe anti-click dei guadagni (10 ms)

/**
 * @brief Converte un livello in dB in guadagno lineare.
 * @param db Livello in dB.
 * @return Guadagno lineare.
 */
float dbToLin(float db)
{
    return std::pow(10.0f, db / 20.0f);
}

/**
 * @brief Aggiorna un valore atomico con il massimo fra quello attuale e uno nuovo.
 *
 * Massimo atomico lock-free (usato dal callback, mai bloccante).
 * @param a Valore da aggiornare.
 * @param v Valore da elaborare.
 */
void atomicMax(std::atomic<float>& a, float v)
{
    float cur = a.load(std::memory_order_relaxed);
    while(v > cur && !a.compare_exchange_weak(cur, v, std::memory_order_relaxed)){
    }
}

}  // namespace

const char* engineStateName(EngineState s)
{
    switch(s){
        case EngineState::Stopped: return "Fermo";
        case EngineState::Running: return "In funzione";
        case EngineState::Demo: return "DEMO";
        case EngineState::Reconnecting: return "Riconnessione";
        case EngineState::Error: return "Errore";
    }
    return "?";
}

// ---------------------------------------------------------------------------
// DemoSource
// ---------------------------------------------------------------------------
void DemoSource::prepare(unsigned sampleRate, unsigned channels)
{
    m_sampleRate = sampleRate;
    m_channels = std::min<unsigned>(channels, static_cast<unsigned>(m_phase.size()));
    m_frame = 0;
    m_phase.fill(0.0);
    for(auto& p : m_pink){
        p.fill(0.0f);
    }
}

void DemoSource::render(float* out, unsigned channels, unsigned frames) noexcept
{
    const unsigned n = std::min(channels, m_channels);
    for(unsigned c = 0; c < channels; ++c){
        float* dst = out + static_cast<size_t>(c) * frames;
        if(c >= n){
            std::memset(dst, 0, sizeof(float) * frames);
            continue;
        }
        // Tipo di sorgente per canale: sinusoidi a frequenze diverse, rumore
        // rosa, impulsi ritmici (cassa), con un inviluppo lento per far
        // muovere i meter.
        // Ingressi MASTER L/R (0 e 1 sullo L-8): rumore rosa basso, così il
        // loopback DEMO delle uscite resta riconoscibile (misura di latenza).
        const bool master = c == m_master || c == m_master + 1;
        const unsigned kind = master ? 1 : c % 4;
        const float levelScale = master ? 0.03f : 1.0f;
        const double freq = 110.0 * std::pow(2.0, (c % 12) / 4.0);
        const double inc = kTwoPi * freq / m_sampleRate;
        double ph = m_phase[c];
        auto& pk = m_pink[c];
        for(unsigned i = 0; i < frames; ++i){
            const uint64_t f = m_frame + i;
            const double t = static_cast<double>(f) / m_sampleRate;
            const float env = 0.35f + 0.25f * static_cast<float>(std::sin(kTwoPi * (0.2 + 0.05 * c) * t));
            float v = 0.0f;
            switch(kind){
                case 0:
                case 2:
                    v = static_cast<float>(std::sin(ph)) * env;
                    ph += inc;
                    if(ph > kTwoPi){
                        ph -= kTwoPi;
                    }
                    break;
                case 1:
                {
                    // Rumore rosa (filtro di Paul Kellet, versione economica).
                    m_rng ^= m_rng << 13;
                    m_rng ^= m_rng >> 17;
                    m_rng ^= m_rng << 5;
                    const float white = (static_cast<float>(m_rng) / 4294967296.0f) * 2.0f - 1.0f;
                    pk[0] = 0.99765f * pk[0] + white * 0.0990460f;
                    pk[1] = 0.96300f * pk[1] + white * 0.2965164f;
                    pk[2] = 0.57000f * pk[2] + white * 1.0526913f;
                    v = (pk[0] + pk[1] + pk[2] + white * 0.1848f) * 0.12f * env;
                    break;
                }
                default:
                {
                    // Impulso tipo cassa a 120 BPM.
                    const uint64_t beat = m_sampleRate / 2;
                    const double tb = static_cast<double>(f % beat) / m_sampleRate;
                    v = static_cast<float>(std::sin(kTwoPi * 60.0 * tb) * std::exp(-tb * 18.0)) * 0.7f;
                    break;
                }
            }
            dst[i] = v * levelScale;
        }
        m_phase[c] = ph;
    }
    m_frame += frames;
}

// ---------------------------------------------------------------------------
// OutputLimiter
// ---------------------------------------------------------------------------
void OutputLimiter::prepare(unsigned sampleRate, float ceilingDb)
{
    m_ceiling = dbToLin(ceilingDb);
    m_gain = 1.0f;
    m_releaseCoef = static_cast<float>(std::exp(-1.0 / (0.080 * sampleRate)));
    m_lastReductionDb = 0;
}

void OutputLimiter::process(float* const* channels, unsigned nChannels, unsigned frames) noexcept
{
    float minGain = 1.0f;
    for(unsigned i = 0; i < frames; ++i){
        float peak = 0.0f;
        for(unsigned c = 0; c < nChannels; ++c){
            peak = std::max(peak, std::fabs(channels[c][i]));
        }
        const float needed = peak > m_ceiling ? m_ceiling / peak : 1.0f;
        if(needed < m_gain){
            m_gain = needed;  // attacco istantaneo
        }
        else{
            m_gain = needed + (m_gain - needed) * m_releaseCoef;  // rilascio esponenziale
            if(m_gain > 1.0f){
                m_gain = 1.0f;
            }
        }
        minGain = std::min(minGain, m_gain);
        for(unsigned c = 0; c < nChannels; ++c){
            float v = channels[c][i] * m_gain;
            // Clamp finale: garantisce il tetto anche con NaN/Inf a monte.
            if(!(v <= m_ceiling)){
                v = (v != v) ? 0.0f : m_ceiling;
            }
            if(v < -m_ceiling){
                v = -m_ceiling;
            }
            channels[c][i] = v;
        }
    }
    m_lastReductionDb = minGain < 1.0f ? 20.0f * std::log10(minGain) : 0.0f;
}

// ---------------------------------------------------------------------------
// Stato interno del motore
// ---------------------------------------------------------------------------
/**
 * @brief Misuratore di livello condiviso fra i thread.
 */
typedef struct AtomicMeter
{
    std::atomic<float> peak{0};
    std::atomic<float> rms{0};
    std::atomic<bool> clip{false};
    float meanSquare = 0;  // usato solo dal thread audio
} AtomicMeter;

/**
 * @brief Partenza di una registrazione chiesta dalla GUI: conteggio, poi riascolto o tempo nuovo.
 */
typedef struct RecTransport
{
    enum class Mode { None, Take, Fresh };
    Mode mode = Mode::None;
    int64_t from = 0;     // posizione di partenza in campioni
    int64_t countIn = 0;  // durata del conteggio in campioni
} RecTransport;

/**
 * @brief Stato interno del motore audio.
 */
struct AudioEngine::Impl
{
    // --- Controllo (thread GUI / watchdog), protetto da control ------------
    std::mutex control;
    AudioSettings settings;
    std::unique_ptr<RtAudio> rt;
    std::string api;
    std::string inName, outName;
    const MixerProfile* mixer = nullptr;
    bool wantRunning = false;
    bool demo = false;

    std::thread demoThread;
    std::thread watchdog;
    std::mutex wakeMutex;
    std::condition_variable wake;
    bool stopThreads = false;

    // Testi letti dalla GUI: protetti da msgMutex (mai usato dal callback).
    mutable std::mutex msgMutex;
    std::string message;
    std::string lastRtError;
    std::string infoApi, infoIn, infoOut;
    const MixerProfile* infoMixer = nullptr;

    // --- Buffer preallocati per il thread audio ----------------------------
    unsigned sampleRate = 48000;
    unsigned maxFrames = 0;
    std::vector<float> demoIn;   // ingressi DEMO (non interleaved)
    std::vector<float> demoOut;  // uscite DEMO scartate
    std::vector<float> zeros;    // ingresso vuoto se il dispositivo non ha ingressi
    std::array<float*, kMaxChannels> outPtr{};
    DemoSource demoSource;
    OutputLimiter limiter;
    SpectrumAnalyzer analyzer;  // Fase 4
    ScoreFollower follower;     // spartito che segue l'esecuzione
    Tuner tuner;                // accordatore

    std::array<AtomicMeter, kMaxChannels> inMeters;
    std::array<AtomicMeter, kMaxChannels> outMeters;
    std::array<AtomicMeter, 2> masterMeters;

    // Mixer (Fase 3): parametri dalla GUI e stato delle rampe (solo thread audio).
    TripleBuffer<MixerSnapshot> mixerIn;
    MixerSnapshot mixTarget;  // destinazione delle rampe
    std::array<float, kMaxChannels> startL{}, startR{};
    float startMaster = 0.0f;
    unsigned rampLen = 480, rampPos = 480;
    std::vector<float> masterL, masterR;  // bus Master (preallocati)

    // Bus monitor (Fase 5): mandate pre-fader con rampe, EQ, fader del bus.
    TripleBuffer<MonitorSnapshot> monIn;
    MonitorSnapshot monTarget;
    MonitorSnapshot monScratch;  // lettura dal TripleBuffer (niente copie sullo stack)
    std::array<std::array<float, kMaxChannels>, kMonitorBuses> monStartL{}, monStartR{};
    unsigned monRampPos = 480, monRampLen = 480;
    std::array<EqProcessor, kMonitorBuses> monEq;
    std::vector<float> monBuf;  // kMonitorBuses x (L, R) x maxFrames
    std::vector<float> monSum;  // somma mono per l'analizzatore
    std::array<AtomicMeter, kMonitorBuses * 2> monMeters;
    float rmsCoef = 0.999f;

    // Registratore (Fase 7): riceve ingressi, Master e bus monitor.
    Recorder recorder;
    std::array<const float*, kMaxChannels> inPtrs{};

    // Basi e click (Fase 8): canali virtuali agli indici kVirtualBase...
    // Fase 9: due "slot" di lettori (brano attivo e brano precaricato). Il
    // cambio di slot dissolve in uscita il brano precedente.
    BackingPlayer backingA{BackingPlayer::Mode::Stereo}, backingB{BackingPlayer::Mode::Stereo};
    BackingPlayer multiA{BackingPlayer::Mode::Multi}, multiB{BackingPlayer::Mode::Multi};
    BackingPlayer* backingSlot[2] = {&backingA, &backingB};
    BackingPlayer* multiSlot[2] = {&multiA, &multiB};
    std::atomic<int> activeSlot{0};
    std::atomic<float> slotFadeSec{0.1f};
    int audioSlot = 0;  // slot visto dal callback
    int fadeFrom = -1;  // slot in dissolvenza (-1 = nessuno)
    unsigned fadePos = 0, fadeLen = 1;
    std::vector<float> fadeBuf;  // kVirtClick canali x maxFrames (slot uscente)
    std::array<float*, kVirtualChannels> fadePtr{};
    // Riascolto delle registrazioni: direttamente sulle uscite, fuori dal mixer.
    TakePlayer takes;
    std::atomic<int> takeOut{0};  // uscita sinistra, -1 = nessuna
    std::vector<float> takeL, takeR;
    ClickGenerator metro;
    std::vector<float> metroBuf;
    std::vector<int64_t> metroPos;
    TripleBuffer<RecTransport> transportIn;
    RecTransport transport;    // thread audio
    int64_t transportPos = 0;  // thread audio: prossimo campione, prima di from = conteggio
    std::atomic<bool> counting{false};
    TripleBuffer<MetronomeClock> clockOut;  // thread audio -> GUI
    MetronomeClock clock;                   // ultimo valore letto dalla GUI
    ClickGenerator click;
    std::vector<float> virtBuf;                 // kVirtualChannels x maxFrames
    std::vector<int64_t> posBacking, posMulti;  // posizione delle basi per campione
    std::array<float*, kVirtualChannels> virtPtr{};
    std::array<const float*, kMaxChannels> chPtr{};  // sorgente di ogni canale del mixer
    std::array<AtomicMeter, kVirtualChannels> virtMeters;

    // Effetti d'insert degli ingressi fisici.
    TripleBuffer<FxSnapshot> fxIn;
    FxSnapshot fxScratch;  // lettura dal TripleBuffer
    std::array<FxChain, kPhysicalMaxChannels> fx;
    std::vector<float> fxBuf;  // kPhysicalMaxChannels x maxFrames
    std::array<AtomicMeter, kPhysicalMaxChannels> fxMeters;

    // Tono di prova
    std::atomic<float> toneFreq{1000.0f};
    std::atomic<float> toneGain{0.1f};
    double tonePhase = 0;

    // Misura di latenza: 0 idle, 1 rumore, 2 attesa impulso, 3 fatto, 4 timeout,
    // 5 troppo rumore, 6 in preparazione (startLatencyMeasurement)
    std::atomic<int> latState{0};
    std::atomic<unsigned> latOut{0}, latIn{0};
    std::atomic<uint64_t> latFrames{0};
    std::atomic<uint32_t> latGen{0};  // incrementato a ogni nuova misura
    uint32_t latSeenGen = 0;          // solo thread audio
    uint64_t latPhaseStart = 0;
    uint64_t latImpulseFrame = 0;
    float latNoisePeak = 0;
    float latThreshold = 0;

    // Statistiche
    std::atomic<EngineState> state{EngineState::Stopped};
    std::atomic<uint64_t> callbacks{0};
    std::atomic<uint64_t> frameCounter{0};
    std::atomic<uint64_t> overflows{0};
    std::atomic<uint64_t> underflows{0};
    std::atomic<uint64_t> reconnections{0};
    std::atomic<float> dspLoad{0};
    std::atomic<float> limiterDb{0};
    std::atomic<unsigned> bufferFrames{0};
    std::atomic<double> streamLatencyMs{0};
    std::atomic<bool> deviceLost{false};
    std::atomic<uint64_t> lostCount{0};  // perdite del dispositivo (per l'avviso nella GUI)

    /**
     * @brief Memorizza un messaggio per l'utente.
     * @param m Messaggio da memorizzare.
     */
    void setMessage(const std::string& m)
    {
        std::lock_guard<std::mutex> lk(msgMutex);
        message = m;
    }
    /**
     * @brief Copia i dati del dispositivo per la lettura dello stato.
     */
    void publishDeviceInfo()
    {
        std::lock_guard<std::mutex> lk(msgMutex);
        infoApi = api;
        infoIn = inName;
        infoOut = outName;
        infoMixer = mixer;
    }
};

/**
 * @brief Funzioni statiche richiamate da RtAudio.
 */
typedef struct EngineCallbacks
{
    /**
     * @brief Callback di RtAudio che elabora un blocco.
     * @param output Campioni da inviare al dispositivo.
     * @param input Campioni ricevuti dal dispositivo.
     * @param frames Numero di campioni per canale.
     * @param status Segnalazioni di RtAudio sullo stream.
     * @param user Motore audio passato a RtAudio.
     * @return 0 per continuare lo stream.
     */
    static int audio(void* output, void* input, unsigned frames, double, RtAudioStreamStatus status,
                     void* user)
    {
        auto* e = static_cast<AudioEngine*>(user);
        const auto& im = *e->m_impl;
        const float* in = input ? static_cast<const float*>(input) : im.zeros.data();
        e->process(in, static_cast<float*>(output), frames, (status & RTAUDIO_INPUT_OVERFLOW) != 0,
                   (status & RTAUDIO_OUTPUT_UNDERFLOW) != 0);
        return 0;
    }
    /**
     * @brief Apre e avvia lo stream hardware.
     *
     * Chiamare con m_impl->control bloccato. reconnect: solo lo stesso dispositivo con gli stessi
     * canali e la stessa frequenza, senza riallocare i buffer (prepare) mentre GUI e thread girano.
     * @param engine Motore audio.
     * @param error Messaggio in caso di errore.
     * @param reconnect true per riaprire solo lo stesso dispositivo.
     * @return true se l'operazione riesce; altrimenti false e il motivo in error.
     */
    static bool openHardware(AudioEngine& engine, std::string& error, bool reconnect = false);
} EngineCallbacks;

// ---------------------------------------------------------------------------
// AudioEngine
// ---------------------------------------------------------------------------
AudioEngine::AudioEngine()
    : m_impl(std::make_unique<Impl>())
{}

AudioEngine::~AudioEngine()
{
    stop();
}

void AudioEngine::prepare(unsigned sampleRate, unsigned maxFrames, unsigned nIn, unsigned nOut)
{
    auto& m = *m_impl;
    nIn = std::min(nIn, kMaxChannels);
    nOut = std::min(nOut, kMaxChannels);
    m.sampleRate = sampleRate;
    m.maxFrames = std::max(maxFrames, 1u);
    m.demoIn.assign(static_cast<size_t>(kMaxChannels) * m.maxFrames, 0.0f);
    m.demoOut.assign(static_cast<size_t>(kMaxChannels) * m.maxFrames, 0.0f);
    m.zeros.assign(static_cast<size_t>(kMaxChannels) * m.maxFrames, 0.0f);
    m.masterL.assign(m.maxFrames, 0.0f);
    m.masterR.assign(m.maxFrames, 0.0f);
    m.monBuf.assign(static_cast<size_t>(kMonitorBuses) * 2 * m.maxFrames, 0.0f);
    m.monSum.assign(m.maxFrames, 0.0f);
    m.virtBuf.assign(static_cast<size_t>(kVirtualChannels) * m.maxFrames, 0.0f);
    m.posBacking.assign(m.maxFrames, -1);
    m.posMulti.assign(m.maxFrames, -1);
    for(unsigned v = 0; v < kVirtualChannels; ++v){
        m.virtPtr[v] = m.virtBuf.data() + static_cast<size_t>(v) * m.maxFrames;
    }
    for(int k = 0; k < 2; ++k){
        m.backingSlot[k]->setOutputRate(sampleRate);
        m.multiSlot[k]->setOutputRate(sampleRate);
    }
    m.takes.setOutputRate(sampleRate);
    m.takeL.assign(m.maxFrames, 0.0f);
    m.takeR.assign(m.maxFrames, 0.0f);
    m.metro.prepare(sampleRate);
    m.metroBuf.assign(m.maxFrames, 0.0f);
    m.metroPos.assign(m.maxFrames, ClickGenerator::kSilent);
    m.fadeBuf.assign(static_cast<size_t>(kVirtualChannels) * m.maxFrames, 0.0f);
    for(unsigned v = 0; v < kVirtualChannels; ++v){
        m.fadePtr[v] = m.fadeBuf.data() + static_cast<size_t>(v) * m.maxFrames;
    }
    m.audioSlot = m.activeSlot.load();
    m.fadeFrom = -1;
    m.click.prepare(sampleRate);
    m.fxBuf.assign(static_cast<size_t>(kPhysicalMaxChannels) * m.maxFrames, 0.0f);
    {
        FxSnapshot* pending = &m.fxScratch;
        if(!m.fxIn.read(*pending)){
            pending = nullptr;
        }
        for(unsigned c = 0; c < kPhysicalMaxChannels; ++c){
            m.fx[c].prepare(sampleRate);
            if(pending){
                m.fx[c].setTarget(pending->ch[c]);
            }
        }
    }
    for(auto& mt : m.fxMeters){
        mt.peak = 0;
        mt.rms = 0;
        mt.clip = false;
        mt.meanSquare = 0;
    }
    for(auto& mt : m.virtMeters){
        mt.peak = 0;
        mt.rms = 0;
        mt.clip = false;
        mt.meanSquare = 0;
    }
    {
        MonitorSnapshot pending;
        if(m.monIn.read(pending)){
            m.monTarget = pending;
        }
    }
    for(auto& a : m.monStartL){
        a.fill(0.0f);
    }
    for(auto& a : m.monStartR){
        a.fill(0.0f);
    }
    m.monRampPos = 0;
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        m.monEq[b].prepare(sampleRate);
        m.monEq[b].setTarget(m.monTarget.bus[b].eq);
    }
    for(auto& mt : m.monMeters){
        mt.peak = 0;
        mt.rms = 0;
        mt.clip = false;
        mt.meanSquare = 0;
    }
    m.rampLen = std::max(1u, static_cast<unsigned>(kMixRampSec * sampleRate));
    m.monRampLen = m.rampLen;
    // All'avvio il mixer parte dal silenzio e sale in rampa (10 ms) verso
    // l'ultimo snapshot ricevuto: nessun click all'apertura dello stream.
    {
        MixerSnapshot pending;
        if(m.mixerIn.read(pending)){
            m.mixTarget = pending;
        }
    }
    m.startL.fill(0.0f);
    m.startR.fill(0.0f);
    m.startMaster = 0.0f;
    m.rampPos = 0;
    m.demoSource.prepare(sampleRate, nIn);
    m.analyzer.prepare(sampleRate, nIn);
    m.follower.prepare(sampleRate);
    m.tuner.prepare(sampleRate);
    m.limiter.prepare(sampleRate);
    m.rmsCoef = static_cast<float>(std::exp(-1.0 / (kRmsWindowSec * sampleRate)));
    for(auto& mt : m.inMeters){
        mt.peak = 0;
        mt.rms = 0;
        mt.clip = false;
        mt.meanSquare = 0;
    }
    for(auto& mt : m.outMeters){
        mt.peak = 0;
        mt.rms = 0;
        mt.clip = false;
        mt.meanSquare = 0;
    }
    for(auto& mt : m.masterMeters){
        mt.peak = 0;
        mt.rms = 0;
        mt.clip = false;
        mt.meanSquare = 0;
    }
    m.tonePhase = 0;
    m.latState = 0;
    m.frameCounter = 0;
    m.callbacks = 0;
    m.overflows = 0;
    m.underflows = 0;
    m_nIn = nIn;
    m_nOut = nOut;
}

void AudioEngine::process(const float* in, float* out, unsigned frames, bool inputOverflow,
                          bool outputUnderflow) noexcept
{
    auto& m = *m_impl;
    const auto t0 = std::chrono::steady_clock::now();
    const unsigned nIn = m_nIn.load(std::memory_order_relaxed);
    const unsigned nOut = m_nOut.load(std::memory_order_relaxed);
    if(inputOverflow){
        m.overflows.fetch_add(1, std::memory_order_relaxed);
    }
    if(outputUnderflow){
        m.underflows.fetch_add(1, std::memory_order_relaxed);
    }

    if(frames > m.maxFrames){
        // Buffer più grande del previsto: uscita muta, mai scrivere fuori dai limiti.
        if(out){
            std::memset(out, 0, sizeof(float) * frames * nOut);
        }
        m.overflows.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    const uint64_t frame0 = m.frameCounter.load(std::memory_order_relaxed);

    // 1. Meter di ingresso.
    for(unsigned c = 0; c < nIn; ++c){
        const float* x = in + static_cast<size_t>(c) * frames;
        auto& mt = m.inMeters[c];
        float pk = 0.0f, ms = mt.meanSquare;
        for(unsigned i = 0; i < frames; ++i){
            const float a = std::fabs(x[i]);
            pk = std::max(pk, a);
            ms = x[i] * x[i] + (ms - x[i] * x[i]) * m.rmsCoef;
        }
        mt.meanSquare = ms;
        atomicMax(mt.peak, pk);
        mt.rms.store(std::sqrt(ms), std::memory_order_relaxed);
        if(pk >= kClipThreshold){
            mt.clip.store(true, std::memory_order_relaxed);
        }
        m.analyzer.push(c, x, frames);  // copia in coda lock-free (solo se attivo)
    }
    {
        const int fc = m.follower.inputChannel();
        if(fc >= 0 && static_cast<unsigned>(fc) < nIn){
            m.follower.push(in + static_cast<size_t>(fc) * frames, frames);
        }
        const int tc = m.tuner.inputChannel();
        if(tc >= 0 && static_cast<unsigned>(tc) < nIn){
            m.tuner.push(in + static_cast<size_t>(tc) * frames, frames);
        }
    }

    // 1b. Canali virtuali (Fase 8): base stereo, multitraccia, click.
    {
        const int slot = m.activeSlot.load(std::memory_order_acquire) & 1;
        if(slot != m.audioSlot){
            // Cambio di brano: il vecchio slot si dissolve, il nuovo entra subito
            // (di norma è fermo: la nuova base non parte da sola).
            m.fadeFrom = m.audioSlot;
            m.audioSlot = slot;
            m.fadePos = 0;
            m.fadeLen = std::max(1u, static_cast<unsigned>(m.slotFadeSec.load() * m.sampleRate));
        }
        m.backingSlot[slot]->render(m.virtPtr.data() + kVirtBackingL, frames, m.posBacking.data());
        m.multiSlot[slot]->render(m.virtPtr.data() + kVirtMultiFirst, frames, m.posMulti.data());
        if(m.fadeFrom >= 0){
            auto* ob = m.backingSlot[m.fadeFrom];
            auto* om = m.multiSlot[m.fadeFrom];
            ob->render(m.fadePtr.data() + kVirtBackingL, frames, nullptr);
            om->render(m.fadePtr.data() + kVirtMultiFirst, frames, nullptr);
            for(unsigned v = 0; v < kVirtClick; ++v){
                float* y = m.virtPtr[v];
                const float* x = m.fadePtr[v];
                for(unsigned i = 0; i < frames; ++i){
                    const float g = 1.0f - std::min(1.0f, static_cast<float>(m.fadePos + i) / m.fadeLen);
                    y[i] += x[i] * g;
                }
            }
            m.fadePos += frames;
            if(m.fadePos >= m.fadeLen){
                // Fine della dissolvenza: il brano precedente resta in pausa.
                ob->pause();
                om->pause();
                m.fadeFrom = -1;
            }
        }
    }
    {
        // Il click segue la base stereo se suona, altrimenti la multitraccia.
        const int64_t* pos = m.posBacking[0] >= 0 || m.posBacking[frames ? frames - 1 : 0] >= 0 ? m.posBacking.data()
                                                                                                : m.posMulti.data();
        m.click.render(m.virtPtr[kVirtClick], frames, pos);
    }
    for(unsigned v = 0; v < kVirtualChannels; ++v){
        const float* x = m.virtPtr[v];
        auto& mt = m.virtMeters[v];
        float pk = 0.0f, ms = mt.meanSquare;
        for(unsigned i = 0; i < frames; ++i){
            pk = std::max(pk, std::fabs(x[i]));
            ms = x[i] * x[i] + (ms - x[i] * x[i]) * m.rmsCoef;
        }
        mt.meanSquare = ms;
        atomicMax(mt.peak, pk);
        mt.rms.store(std::sqrt(ms), std::memory_order_relaxed);
        if(pk >= kClipThreshold){
            mt.clip.store(true, std::memory_order_relaxed);
        }
    }
    // Sorgente di ogni canale del mixer: ingressi fisici, poi i virtuali.
    unsigned mixIdx[kMaxChannels];
    unsigned nMixIdx = 0;
    {
        const unsigned nPhys = std::min(nIn, kPhysicalMaxChannels);
        for(unsigned c = 0; c < nPhys; ++c){
            m.chPtr[c] = in + static_cast<size_t>(c) * frames;
            mixIdx[nMixIdx++] = c;
        }
        for(unsigned v = 0; v < kVirtualChannels; ++v){
            m.chPtr[kVirtualBase + v] = m.virtPtr[v];
            mixIdx[nMixIdx++] = kVirtualBase + v;
        }
        // 1c. Effetti d'insert: il canale del mixer (Master e monitor) usa il
        // segnale elaborato; meter di ingresso, analizzatore e registrazione
        // restano sul segnale diretto.
        static_assert(std::is_trivially_copyable_v<FxSnapshot>);
        if(m.fxIn.read(m.fxScratch)){
            for(unsigned c = 0; c < kPhysicalMaxChannels; ++c){
                m.fx[c].setTarget(m.fxScratch.ch[c]);
            }
        }
        for(unsigned c = 0; c < nPhys; ++c){
            if(!m.fx[c].active()){
                continue;
            }
            float* y = m.fxBuf.data() + static_cast<size_t>(c) * m.maxFrames;
            m.fx[c].process(m.chPtr[c], y, frames);
            m.chPtr[c] = y;
            auto& mt = m.fxMeters[c];
            float pk = 0.0f, ms = mt.meanSquare;
            for(unsigned i = 0; i < frames; ++i){
                pk = std::max(pk, std::fabs(y[i]));
                ms = y[i] * y[i] + (ms - y[i] * y[i]) * m.rmsCoef;
            }
            mt.meanSquare = ms;
            atomicMax(mt.peak, pk);
            mt.rms.store(std::sqrt(ms), std::memory_order_relaxed);
            if(pk >= kClipThreshold){
                mt.clip.store(true, std::memory_order_relaxed);
            }
        }
    }

    // 2. Mixer: ingressi -> bus Master stereo, con rampe sui guadagni.
    {
        MixerSnapshot fresh;
        if(m.mixerIn.read(fresh)){
            // La nuova rampa parte dal valore raggiunto finora.
            const float t = static_cast<float>(std::min(m.rampPos, m.rampLen)) / m.rampLen;
            for(unsigned c = 0; c < kMaxChannels; ++c){
                m.startL[c] += (m.mixTarget.gainL[c] - m.startL[c]) * t;
                m.startR[c] += (m.mixTarget.gainR[c] - m.startR[c]) * t;
            }
            m.startMaster += (m.mixTarget.masterGain - m.startMaster) * t;
            m.mixTarget = fresh;
            m.rampPos = 0;
            // Durata della rampa scelta da chi pubblica (10 ms, o la
            // transizione di un cambio di profilo/scena: 50-500 ms).
            m.rampLen = std::max(1u, static_cast<unsigned>(std::clamp(fresh.rampSec, 0.001f, 2.0f) * m.sampleRate));
        }
    }
    float* mL = m.masterL.data();
    float* mR = m.masterR.data();
    std::memset(mL, 0, sizeof(float) * frames);
    std::memset(mR, 0, sizeof(float) * frames);
    const bool ramping = m.rampPos < m.rampLen;
    const float invLen = 1.0f / static_cast<float>(m.rampLen);
    const unsigned nMix = std::min(nIn, m.mixTarget.channels);
    for(unsigned k = 0; k < nMixIdx; ++k){
        const unsigned c = mixIdx[k];
        if(c < kVirtualBase && c >= nMix){
            continue;
        }
        const float* x = m.chPtr[c];
        const float tL = m.mixTarget.gainL[c], tR = m.mixTarget.gainR[c];
        if(!ramping){
            if(tL == 0.0f && tR == 0.0f){
                continue;
            }
            for(unsigned i = 0; i < frames; ++i){
                mL[i] += x[i] * tL;
                mR[i] += x[i] * tR;
            }
        }
        else{
            const float sL = m.startL[c], sR = m.startR[c];
            for(unsigned i = 0; i < frames; ++i){
                const float k = std::min(1.0f, static_cast<float>(m.rampPos + i + 1) * invLen);
                mL[i] += x[i] * (sL + (tL - sL) * k);
                mR[i] += x[i] * (sR + (tR - sR) * k);
            }
        }
    }
    {
        const float sM = m.startMaster, tM = m.mixTarget.masterGain;
        for(unsigned i = 0; i < frames; ++i){
            const float k = ramping ? std::min(1.0f, static_cast<float>(m.rampPos + i + 1) * invLen) : 1.0f;
            const float g = sM + (tM - sM) * k;
            mL[i] *= g;
            mR[i] *= g;
        }
    }
    if(ramping){
        m.rampPos += frames;
        if(m.rampPos >= m.rampLen){
            m.rampPos = m.rampLen;
            for(unsigned c = 0; c < kMaxChannels; ++c){
                m.startL[c] = m.mixTarget.gainL[c];
                m.startR[c] = m.mixTarget.gainR[c];
            }
            m.startMaster = m.mixTarget.masterGain;
        }
    }
    // Meter del Master (dopo il fader, prima del limiter).
    for(unsigned side = 0; side < 2; ++side){
        const float* y = side ? mR : mL;
        auto& mt = m.masterMeters[side];
        float pk = 0.0f, ms = mt.meanSquare;
        for(unsigned i = 0; i < frames; ++i){
            pk = std::max(pk, std::fabs(y[i]));
            ms = y[i] * y[i] + (ms - y[i] * y[i]) * m.rmsCoef;
        }
        mt.meanSquare = ms;
        atomicMax(mt.peak, pk);
        mt.rms.store(std::sqrt(ms), std::memory_order_relaxed);
        if(pk >= kClipThreshold){
            mt.clip.store(true, std::memory_order_relaxed);
        }
    }
    if(m.analyzer.wants(kMasterAnalyzerSource)){
        for(unsigned i = 0; i < frames; ++i){
            m.monSum[i] = 0.5f * (mL[i] + mR[i]);
        }
        m.analyzer.push(kMasterAnalyzerSource, m.monSum.data(), frames);
    }

    // 2b. Bus monitor: indipendenti dal Master e dai fader del MIXER.
    {
        MonitorSnapshot* fresh = nullptr;
        static_assert(std::is_trivially_copyable_v<MonitorSnapshot>);
        if(m.monIn.read(m.monScratch)){
            fresh = &m.monScratch;
        }
        if(fresh){
            const float t = static_cast<float>(std::min(m.monRampPos, m.monRampLen)) / m.monRampLen;
            for(unsigned b = 0; b < kMonitorBuses; ++b){
                for(unsigned c = 0; c < kMaxChannels; ++c){
                    m.monStartL[b][c] += (m.monTarget.bus[b].gainL[c] - m.monStartL[b][c]) * t;
                    m.monStartR[b][c] += (m.monTarget.bus[b].gainR[c] - m.monStartR[b][c]) * t;
                }
                m.monEq[b].setTarget(fresh->bus[b].eq);
            }
            m.monTarget = *fresh;
            m.monRampPos = 0;
            m.monRampLen = std::max(1u, static_cast<unsigned>(std::clamp(fresh->rampSec, 0.001f, 2.0f) * m.sampleRate));
        }
    }
    const bool monRamping = m.monRampPos < m.monRampLen;
    const float monInvLen = 1.0f / static_cast<float>(m.monRampLen);
    const unsigned nMon = std::min(nIn, m.monTarget.channels);
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        const auto& tb = m.monTarget.bus[b];
        float* bL = m.monBuf.data() + (static_cast<size_t>(b) * 2) * m.maxFrames;
        float* bR = bL + m.maxFrames;
        std::memset(bL, 0, sizeof(float) * frames);
        std::memset(bR, 0, sizeof(float) * frames);
        for(unsigned k = 0; k < nMixIdx; ++k){
            const unsigned c = mixIdx[k];
            if(c < kVirtualBase && c >= nMon){
                continue;
            }
            const float* x = m.chPtr[c];
            const float tL = tb.gainL[c], tR = tb.gainR[c];
            if(!monRamping){
                if(tL == 0.0f && tR == 0.0f){
                    continue;
                }
                for(unsigned i = 0; i < frames; ++i){
                    bL[i] += x[i] * tL;
                    bR[i] += x[i] * tR;
                }
            }
            else{
                const float sL = m.monStartL[b][c], sR = m.monStartR[b][c];
                for(unsigned i = 0; i < frames; ++i){
                    const float k = std::min(1.0f, static_cast<float>(m.monRampPos + i + 1) * monInvLen);
                    bL[i] += x[i] * (sL + (tL - sL) * k);
                    bR[i] += x[i] * (sR + (tR - sR) * k);
                }
            }
        }
        // Mono: un solo canale filtrato, copiato su R.
        m.monEq[b].process(bL, tb.mono ? nullptr : bR, frames);
        if(tb.mono){
            std::memcpy(bR, bL, sizeof(float) * frames);
        }
        for(unsigned side = 0; side < 2; ++side){
            const float* y = side ? bR : bL;
            auto& mt = m.monMeters[b * 2 + side];
            float pk = 0.0f, ms = mt.meanSquare;
            for(unsigned i = 0; i < frames; ++i){
                pk = std::max(pk, std::fabs(y[i]));
                ms = y[i] * y[i] + (ms - y[i] * y[i]) * m.rmsCoef;
            }
            mt.meanSquare = ms;
            atomicMax(mt.peak, pk);
            mt.rms.store(std::sqrt(ms), std::memory_order_relaxed);
            if(pk >= kClipThreshold){
                mt.clip.store(true, std::memory_order_relaxed);
            }
        }
        if(m.analyzer.wants(kMonitorSourceBase + b)){
            for(unsigned i = 0; i < frames; ++i){
                m.monSum[i] = 0.5f * (bL[i] + bR[i]);
            }
            m.analyzer.push(kMonitorSourceBase + b, m.monSum.data(), frames);
        }
    }
    if(monRamping){
        m.monRampPos += frames;
        if(m.monRampPos >= m.monRampLen){
            m.monRampPos = m.monRampLen;
            for(unsigned b = 0; b < kMonitorBuses; ++b){
                for(unsigned c = 0; c < kMaxChannels; ++c){
                    m.monStartL[b][c] = m.monTarget.bus[b].gainL[c];
                    m.monStartR[b][c] = m.monTarget.bus[b].gainR[c];
                }
            }
        }
    }

    // 2b'. Spartito che segue il Master del software.
    if(m.follower.inputChannel() == kFollowInputMaster){
        m.follower.push(mL, frames);
    }

    // 2b''. Riascolto: prima della registrazione, che in sovraincisione parte sullo
    // stesso blocco in cui il riascolto comincia ad avanzare.
    // Con il metronomo può esserci prima il conteggio: il riascolto resta fermo fino alla fine.
    // playing() si legge prima della richiesta: la GUI scrive prima la richiesta e poi avvia.
    const bool takeWanted = m.takes.playing();
    {
        RecTransport t;
        if(m.transportIn.read(t)){
            m.transport = t;
            // Il conteggio dura un numero intero di blocchi, così si parte all'inizio di un blocco.
            const int64_t n = std::max(1u, frames);
            m.transportPos = t.from - (t.countIn + n - 1) / n * n;
        }
    }
    const auto& tr = m.transport;
    const bool counting = tr.mode != RecTransport::Mode::None && m.transportPos < tr.from;
    const bool freshRolling = tr.mode == RecTransport::Mode::Fresh && !counting;
    const bool takeRolling = m.takes.render(m.takeL.data(), m.takeR.data(), frames, !takeWanted || counting);
    m.counting.store(counting, std::memory_order_relaxed);
    {
        const bool beats = counting || freshRolling || takeRolling;
        const int64_t at = takeRolling ? m.takes.blockStart() : m.transportPos;
        // Due campioni di margine: la durata del conteggio e i battiti sono arrotondati.
        const int64_t first = counting ? tr.from - tr.countIn - 2 : at;
        for(unsigned i = 0; i < frames; ++i){
            m.metroPos[i] = beats && at + i >= first ? at + i : ClickGenerator::kSilent;
        }
        m.metro.render(m.metroBuf.data(), frames, m.metroPos.data(), true);
        MetronomeClock ck;
        ck.running = beats;
        ck.position = at;
        ck.startAt = counting ? tr.from : at;
        ck.steadyUs = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        m.clockOut.write(ck);
        if(counting || freshRolling){
            m.transportPos += frames;
        }
    }

    // 2c. Registrazione: stessi buffer, nello stesso callback (tracce allineate).
    if(m.recorder.active()){
        RecordTaps taps;
        const unsigned nTap = std::min(nIn, kMaxChannels);
        for(unsigned c = 0; c < nTap; ++c){
            m.inPtrs[c] = in + static_cast<size_t>(c) * frames;
        }
        taps.inputs = m.inPtrs.data();
        taps.inputCount = nTap;
        taps.masterL = mL;
        taps.masterR = mR;
        for(unsigned b = 0; b < kMonitorBuses; ++b){
            taps.monitorL[b] = m.monBuf.data() + (static_cast<size_t>(b) * 2) * m.maxFrames;
            taps.monitorR[b] = taps.monitorL[b] + m.maxFrames;
        }
        taps.virtuals = m.chPtr.data() + kVirtualBase;
        taps.virtualCount = kVirtualChannels;
        m.recorder.capture(taps, frames, takeRolling || freshRolling);
    }

    // 3. Uscite: Master e bus monitor sulle uscite scelte (si sommano se
    //    condividono un'uscita) + tono di prova + impulso di latenza.
    float* outBase = out ? out : m.demoOut.data();
    for(unsigned c = 0; c < nOut; ++c){
        m.outPtr[c] = outBase + static_cast<size_t>(c) * frames;
        std::memset(m.outPtr[c], 0, sizeof(float) * frames);
    }
    const int oL = m.mixTarget.outLeft, oR = m.mixTarget.outRight;
    if(oL >= 0 && static_cast<unsigned>(oL) < nOut){
        for(unsigned i = 0; i < frames; ++i){
            m.outPtr[oL][i] += mL[i];
        }
    }
    if(oR >= 0 && static_cast<unsigned>(oR) < nOut){
        for(unsigned i = 0; i < frames; ++i){
            m.outPtr[oR][i] += mR[i];
        }
    }
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        const float* bL = m.monBuf.data() + (static_cast<size_t>(b) * 2) * m.maxFrames;
        const float* bR = bL + m.maxFrames;
        const int ml = m.monTarget.bus[b].outLeft, mr = m.monTarget.bus[b].outRight;
        if(ml >= 0 && static_cast<unsigned>(ml) < nOut){
            for(unsigned i = 0; i < frames; ++i){
                m.outPtr[ml][i] += bL[i];
            }
        }
        if(mr >= 0 && static_cast<unsigned>(mr) < nOut){
            for(unsigned i = 0; i < frames; ++i){
                m.outPtr[mr][i] += bR[i];
            }
        }
    }
    if(const int tl = m.takeOut.load(std::memory_order_relaxed); tl >= 0){
        for(unsigned side = 0; side < 2; ++side){
            const unsigned o = static_cast<unsigned>(tl) + side;
            if(o >= nOut){
                continue;
            }
            const float* x = side ? m.takeR.data() : m.takeL.data();
            for(unsigned i = 0; i < frames; ++i){
                m.outPtr[o][i] += x[i] + m.metroBuf[i];
            }
        }
    }

    const int tone = m_toneChannel.load(std::memory_order_relaxed);
    if(tone >= 0 && static_cast<unsigned>(tone) < nOut){
        const double inc = kTwoPi * m.toneFreq.load(std::memory_order_relaxed) / m.sampleRate;
        const float g = m.toneGain.load(std::memory_order_relaxed);
        float* y = m.outPtr[tone];
        for(unsigned i = 0; i < frames; ++i){
            y[i] += g * static_cast<float>(std::sin(m.tonePhase));
            m.tonePhase += inc;
            if(m.tonePhase > kTwoPi){
                m.tonePhase -= kTwoPi;
            }
        }
    }

    // 4. Misura di latenza (macchina a stati interamente nel thread audio).
    const int ls = m.latState.load(std::memory_order_acquire);
    if(ls == 1 || ls == 2){
        const unsigned li = m.latIn.load(std::memory_order_relaxed);
        const unsigned lo = m.latOut.load(std::memory_order_relaxed);
        const float* x = li < nIn ? in + static_cast<size_t>(li) * frames : nullptr;
        // Nuova misura avviata subito dopo la precedente: si riparte dalla fase del rumore.
        if(const uint32_t g = m.latGen.load(std::memory_order_acquire); g != m.latSeenGen){
            m.latSeenGen = g;
            m.latPhaseStart = 0;
        }
        if(m.latPhaseStart == 0){
            m.latPhaseStart = frame0 + 1;  // +1: 0 indica "non iniziato"
            m.latNoisePeak = 0;
        }
        if(ls == 1){
            if(x){
                for(unsigned i = 0; i < frames; ++i){
                    m.latNoisePeak = std::max(m.latNoisePeak, std::fabs(x[i]));
                }
            }
            if(frame0 + frames - (m.latPhaseStart - 1) >= kLatencyNoiseSec * m.sampleRate){
                // Impulso all'inizio del prossimo buffer, soglia sopra il rumore.
                m.latThreshold = std::max(0.02f, m.latNoisePeak * 4.0f);
                m.latImpulseFrame = frame0 + frames;
                // Se l'ingresso è troppo rumoroso l'impulso non sarebbe distinguibile.
                m.latState.store(m.latThreshold > 0.5f * kImpulseLevel ? 5 : 2, std::memory_order_release);
            }
        }
        else{
            if(lo < nOut && frame0 <= m.latImpulseFrame && m.latImpulseFrame < frame0 + frames){
                const unsigned start = static_cast<unsigned>(m.latImpulseFrame - frame0);
                for(unsigned i = start; i < std::min(frames, start + kImpulseSamples); ++i){
                    m.outPtr[lo][i] += kImpulseLevel;  // sommato all'audio, poi limitato
                }
            }
            bool found = false;
            if(x && frame0 + frames > m.latImpulseFrame){
                const unsigned from = frame0 >= m.latImpulseFrame ? 0 : static_cast<unsigned>(m.latImpulseFrame - frame0);
                for(unsigned i = from; i < frames; ++i){
                    if(std::fabs(x[i]) > m.latThreshold){
                        m.latFrames.store(frame0 + i - m.latImpulseFrame, std::memory_order_relaxed);
                        m.latState.store(3, std::memory_order_release);
                        found = true;
                        break;
                    }
                }
            }
            if(!found && frame0 + frames > m.latImpulseFrame + static_cast<uint64_t>(kLatencyTimeoutSec * m.sampleRate)){
                m.latState.store(4, std::memory_order_release);
            }
        }
    }
    else{
        m.latPhaseStart = 0;
    }

    // 5. Protezione dai picchi e meter di uscita.
    m.limiter.process(m.outPtr.data(), nOut, frames);
    for(unsigned c = 0; c < nOut; ++c){
        const float* y = m.outPtr[c];
        auto& mt = m.outMeters[c];
        float pk = 0.0f, ms = mt.meanSquare;
        for(unsigned i = 0; i < frames; ++i){
            pk = std::max(pk, std::fabs(y[i]));
            ms = y[i] * y[i] + (ms - y[i] * y[i]) * m.rmsCoef;
        }
        mt.meanSquare = ms;
        atomicMax(mt.peak, pk);
        mt.rms.store(std::sqrt(ms), std::memory_order_relaxed);
        if(pk >= m.limiter.ceiling() * 0.999f){
            mt.clip.store(true, std::memory_order_relaxed);
        }
    }
    m.limiterDb.store(m.limiter.lastReductionDb(), std::memory_order_relaxed);

    // 6. Statistiche.
    m.frameCounter.store(frame0 + frames, std::memory_order_relaxed);
    m.callbacks.fetch_add(1, std::memory_order_relaxed);
    const double used = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const double avail = static_cast<double>(frames) / m.sampleRate;
    const float load = static_cast<float>(used / avail);
    m.dspLoad.store(m.dspLoad.load(std::memory_order_relaxed) * 0.9f + load * 0.1f, std::memory_order_relaxed);
}

bool AudioEngine::start(const AudioSettings& settings, std::string& error)
{
    stop();
    auto& m = *m_impl;
    std::lock_guard<std::mutex> lk(m.control);
    m.settings = settings;
    m.deviceLost = false;
    m.reconnections = 0;
    m.lostCount = 0;
    m.setMessage({});
    m.stopThreads = false;

    // Valori impossibili (es. da zl8_diag, che non passa per sanitizeConfig):
    // rifiutati qui, prima di allocare o di far girare la DEMO.
    if(settings.sampleRate < 8000 || settings.sampleRate > 384000 || settings.bufferFrames == 0 ||
       settings.bufferFrames > kMaxFrames){
        error = "frequenza (" + std::to_string(settings.sampleRate) + " Hz) o buffer (" +
                std::to_string(settings.bufferFrames) + ") non validi; buffer massimo " + std::to_string(kMaxFrames);
        m.state = EngineState::Error;
        m.setMessage(error);
        return false;
    }
    m.analyzer.startThread();  // solo dopo la validazione: un avvio rifiutato non lo lascia attivo
    m.follower.startThread();
    m.tuner.startThread();

    if(settings.demoMode || settings.api == "demo"){
        m.demo = true;
        m.api = "demo";
        m.inName = "DEMO (sorgenti virtuali)";
        m.outName = "DEMO (uscite scartate)";
        // La DEMO simula il modello scelto in SETTINGS (con "auto" lo L-8).
        const MixerProfile* sim = findMixerProfile(settings.mixerModel);
        if(!sim || sim->inputs == 0 || sim->outputs == 0){
            sim = &referenceMixer();
        }
        m.mixer = settings.mixerModel == kGenericMixerId ? nullptr : sim;
        const unsigned masterIn = m.mixer && m.mixer->layout ? m.mixer->layout->masterLeft : kMaxChannels;
        m.demoSource.setMaster(masterIn);
        m.publishDeviceInfo();
        prepare(settings.sampleRate, kMaxFrames, sim->inputs, sim->outputs);
        m.bufferFrames = settings.bufferFrames;
        m.streamLatencyMs = 0;
        m.wantRunning = true;
        m.state = EngineState::Demo;
        // Thread che simula il callback hardware al ritmo del buffer scelto.
        m.demoThread = std::thread([this, masterIn] {
            auto& im = *m_impl;
            const unsigned frames = im.settings.bufferFrames;
            const auto period = std::chrono::duration<double>(static_cast<double>(frames) / im.sampleRate);
            auto next = std::chrono::steady_clock::now();
            std::unique_lock<std::mutex> wl(im.wakeMutex);
            while(!im.stopThreads){
                wl.unlock();
                const unsigned n = m_nIn.load();
                const unsigned no = m_nOut.load();
                im.demoSource.render(im.demoIn.data(), n, frames);
                // Loopback virtuale: le uscite 1 e 2 del buffer precedente
                // rientrano nel MASTER, le altre sull'ingresso successivo (come
                // USB1 > CH7 > MASTER L sullo L-8). Mai sui canali degli
                // strumenti dei modelli con il MASTER in fondo, né con canali
                // generici: sarebbe un anello.
                for(unsigned c = 0; c < no && masterIn + c < n; ++c){
                    for(unsigned i = 0; i < frames; ++i){
                        im.demoIn[static_cast<size_t>(masterIn + c) * frames + i] += im.demoOut[static_cast<size_t>(c) * frames + i];
                    }
                }
                process(im.demoIn.data(), im.demoOut.data(), frames, false, false);
                next += std::chrono::duration_cast<std::chrono::steady_clock::duration>(period);
                wl.lock();
                im.wake.wait_until(wl, next, [&] { return im.stopThreads; });
            }
        });
        return true;
    }

    m.demo = false;
    if(!EngineCallbacks::openHardware(*this, error)){
        m.state = EngineState::Error;
        m.setMessage(error);
        m.rt.reset();
        m.analyzer.stopThread();  // nessun thread di analisi se il motore non parte
        m.follower.stopThread();
        m.tuner.stopThread();
        // Nessuno stream: niente canali, così una misura di latenza viene rifiutata.
        m_nIn = 0;
        m_nOut = 0;
        m.latState = 0;
        return false;
    }
    m.wantRunning = true;
    m.state = EngineState::Running;
    // Uscita scelta ma non trovata: il motore parte (gli ingressi servono), ma va detto.
    if(!settings.outputDevice.empty() && m.outName.empty()){
        m.setMessage("Uscita '" + settings.outputDevice + "' non trovata: nessun suono in uscita");
    }

    // Watchdog: rileva la perdita del dispositivo e prova a riaprirlo.
    m.watchdog = std::thread([this] {
        auto& im = *m_impl;
        std::unique_lock<std::mutex> wl(im.wakeMutex);
        auto lastAttempt = std::chrono::steady_clock::time_point{};
        // Rilevamento di stallo: alcuni driver (es. ASIO) non segnalano lo
        // scollegamento ma smettono di chiamare il callback.
        uint64_t lastCallbacks = im.callbacks.load();
        auto lastProgress = std::chrono::steady_clock::now();
        while(!im.stopThreads){
            im.wake.wait_for(wl, std::chrono::milliseconds(250), [&] { return im.stopThreads; });
            if(im.stopThreads){
                break;
            }
            wl.unlock();
            {
                std::lock_guard<std::mutex> ck(im.control);
                const bool running = im.rt && im.rt->isStreamOpen() && im.rt->isStreamRunning();
                const auto now0 = std::chrono::steady_clock::now();
                const uint64_t cb = im.callbacks.load();
                if(cb != lastCallbacks || im.state != EngineState::Running){
                    lastCallbacks = cb;
                    lastProgress = now0;
                }
                const bool stalled = now0 - lastProgress > std::chrono::milliseconds(1500);
                if(im.wantRunning && (im.deviceLost || !running || stalled)){
                    if(im.state != EngineState::Reconnecting){
                        im.state = EngineState::Reconnecting;
                        // Una misura in corso non può finire senza callback: timeout.
                        for(int s : {1, 2}){
                            im.latState.compare_exchange_strong(s, 4);
                        }
                        im.setMessage("Dispositivo perso, tentativo di riconnessione...");
                        im.lostCount.fetch_add(1);
                        if(im.rt && im.rt->isStreamRunning()){
                            im.rt->abortStream();
                        }
                        if(im.rt && im.rt->isStreamOpen()){
                            im.rt->closeStream();
                        }
                        im.rt.reset();
                    }
                    const auto now = std::chrono::steady_clock::now();
                    if(now - lastAttempt > std::chrono::seconds(2)){
                        lastAttempt = now;
                        std::string err;
                        im.deviceLost = false;
                        if(EngineCallbacks::openHardware(*this, err, true)){
                            im.state = EngineState::Running;
                            lastCallbacks = im.callbacks.load();
                            lastProgress = std::chrono::steady_clock::now();
                            im.reconnections.fetch_add(1);
                            im.setMessage("Riconnesso");
                        }
                        else{
                            im.rt.reset();
                            im.setMessage("Riconnessione fallita: " + err);
                        }
                    }
                }
            }
            wl.lock();
        }
    });
    return true;
}

bool EngineCallbacks::openHardware(AudioEngine& engine, std::string& error, bool reconnect)
{
    auto& m = *engine.m_impl;
    const AudioSettings& s = m.settings;
    m.api = ZoomL8Device::resolveApi(s.api);
    if(m.api.empty()){
        error = s.api == "auto" ? "nessun dispositivo audio trovato" : "API audio '" + s.api + "' non disponibile";
        return false;
    }
    std::string listErr;
    const auto devices = ZoomL8Device::listDevices(m.api, listErr);
    if(devices.empty()){
        error = "nessun dispositivo per l'API " + m.api + (listErr.empty() ? "" : " (" + listErr + ")");
        return false;
    }

    std::optional<AudioDeviceInfo> inDev, outDev;
    if(s.inputDevice.empty()){
        inDev = ZoomL8Device::findMixer(devices);
    }
    if(!inDev){
        inDev = ZoomL8Device::findByName(devices, s.inputDevice, true);
    }
    if(s.outputDevice.empty() && inDev && inDev->outputs > 0){
        outDev = inDev;
    }
    if(!outDev){
        outDev = ZoomL8Device::findByName(devices, s.outputDevice, false);
    }
    if(!inDev && !outDev){
        error = "dispositivo non trovato: '" + s.inputDevice + "'";
        return false;
    }
    if(!s.inputDevice.empty() && !inDev){
        error = "dispositivo di ingresso non trovato: '" + s.inputDevice + "'";
        return false;
    }
    const AudioDeviceInfo& ref = inDev ? *inDev : *outDev;
    if(!ref.sampleRates.empty() &&
       std::find(ref.sampleRates.begin(), ref.sampleRates.end(), s.sampleRate) == ref.sampleRates.end()){
        std::string list;
        for(unsigned r : ref.sampleRates){
            list += (list.empty() ? "" : ", ") + std::to_string(r);
        }
        error = "il dispositivo '" + ref.name + "' non supporta " + std::to_string(s.sampleRate) +
                " Hz (supportate: " + list + ")";
        return false;
    }

    const unsigned nIn = inDev ? std::min(inDev->inputs, AudioEngine::kMaxChannels) : 0;
    const unsigned nOut = outDev ? std::min(outDev->outputs, AudioEngine::kMaxChannels) : 0;
    if(reconnect){
        // Mai su un altro dispositivo (es. la scheda del PC quando il mixer è
        // spento) né con un'altra disposizione dei canali: si aspetta quello perso.
        const std::string inName = inDev ? inDev->name : "", outName = outDev ? outDev->name : "";
        if(inName != m.inName || outName != m.outName){
            error = "in attesa di " + (m.inName.empty() ? m.outName : m.inName);
            return false;
        }
        if(nIn != engine.m_nIn.load() || nOut != engine.m_nOut.load()){
            error = "il dispositivo è tornato con un numero di canali diverso: riavvia il motore da SETTINGS";
            return false;
        }
    }
    m.inName = inDev ? inDev->name : "";
    m.outName = outDev ? outDev->name : "";
    m.mixer = inDev ? chooseMixer(s.mixerModel, inDev->mixer, nIn) : nullptr;
    m.publishDeviceInfo();

    // Il callback di errore può essere chiamato da thread interni di RtAudio:
    // usa solo l'atomico deviceLost e il mutex dei messaggi (mai il callback audio).
    {
        std::lock_guard<std::mutex> lk(m.msgMutex);
        m.lastRtError.clear();
    }
    auto* mp = &m;
    m.rt = std::make_unique<RtAudio>(RtAudio::getCompiledApiByName(m.api),
                                     [mp](RtAudioErrorType type, const std::string& text) {
                                         if(type == RTAUDIO_WARNING){
                                             return;
                                         }
                                         if(type == RTAUDIO_DEVICE_DISCONNECT){
                                             mp->deviceLost = true;
                                         }
                                         std::lock_guard<std::mutex> lk(mp->msgMutex);
                                         mp->lastRtError = text;
                                         mp->message = text;
                                     });
    auto rtError = [&m] {
        std::lock_guard<std::mutex> lk(m.msgMutex);
        return m.lastRtError.empty() ? std::string("errore RtAudio") : m.lastRtError;
    };
    m.rt->showWarnings(false);

    // Prepara i buffer prima di aprire lo stream: il callback può partire subito.
    // In riconnessione restano quelli di prima (stessi canali e frequenza).
    if(!reconnect){
        engine.prepare(s.sampleRate, kMaxFrames, nIn, nOut);
    }
    else{
        // Callback fermo: l'audio riparte dal silenzio con la rampa di 10 ms.
        m.startL.fill(0.0f);
        m.startR.fill(0.0f);
        m.startMaster = 0.0f;
        m.rampPos = 0;
        for(auto& a : m.monStartL){
            a.fill(0.0f);
        }
        for(auto& a : m.monStartR){
            a.fill(0.0f);
        }
        m.monRampPos = 0;
        m.limiter.prepare(s.sampleRate);
    }

    RtAudio::StreamParameters inP, outP;
    if(nIn){
        inP.deviceId = inDev->id;
        inP.nChannels = nIn;
        inP.firstChannel = 0;
    }
    if(nOut){
        outP.deviceId = outDev->id;
        outP.nChannels = nOut;
        outP.firstChannel = 0;
    }
    RtAudio::StreamOptions opt;
    opt.flags = RTAUDIO_NONINTERLEAVED | RTAUDIO_SCHEDULE_REALTIME;
    opt.streamName = "ZoomL8Advanced";
    unsigned frames = s.bufferFrames;
    const auto rc = m.rt->openStream(nOut ? &outP : nullptr, nIn ? &inP : nullptr, RTAUDIO_FLOAT32, s.sampleRate,
                                     &frames, &EngineCallbacks::audio, &engine, &opt);
    if(rc != RTAUDIO_NO_ERROR){
        error = "apertura dello stream fallita: " + rtError();
        m.rt.reset();
        return false;
    }
    if(frames > kMaxFrames){
        m.rt->closeStream();
        error = "il driver ha imposto un buffer di " + std::to_string(frames) + " campioni, troppo grande";
        m.rt.reset();
        return false;
    }
    m.bufferFrames = frames;
    if(m.rt->startStream() != RTAUDIO_NO_ERROR){
        error = "avvio dello stream fallito: " + rtError();
        m.rt->closeStream();
        m.rt.reset();
        return false;
    }
    const long lat = m.rt->getStreamLatency();
    m.streamLatencyMs = lat > 0 ? 1000.0 * lat / s.sampleRate : 0.0;
    return true;
}

void AudioEngine::stop()
{
    auto& m = *m_impl;
    {
        std::lock_guard<std::mutex> wl(m.wakeMutex);
        m.stopThreads = true;
    }
    m.wake.notify_all();
    setShutdownStage("motore: attesa del controllo dispositivo (watchdog)");
    if(m.watchdog.joinable()){
        m.watchdog.join();
    }
    setShutdownStage("motore: attesa del generatore DEMO");
    if(m.demoThread.joinable()){
        m.demoThread.join();
    }
    setShutdownStage("motore: arresto degli analizzatori");
    m.analyzer.stopThread();
    m.follower.stopThread();
    m.tuner.stopThread();
    setShutdownStage("motore: chiusura della registrazione");
    if(m.recorder.active()){
        m.recorder.stop();
    }

    std::lock_guard<std::mutex> lk(m.control);
    m.wantRunning = false;
    if(m.rt){
        setShutdownStage("motore: stopStream del driver audio");
        if(m.rt->isStreamRunning()){
            m.rt->stopStream();
        }
        setShutdownStage("motore: closeStream del driver audio");
        if(m.rt->isStreamOpen()){
            m.rt->closeStream();
        }
        setShutdownStage("motore: rilascio del driver audio");
        m.rt.reset();
    }
    setShutdownStage("motore fermo");
    m_toneChannel = -1;
    m.latState = 0;
    m_nIn = 0;
    m_nOut = 0;
    m.state = EngineState::Stopped;
}

bool AudioEngine::isActive() const
{
    const auto s = m_impl->state.load();
    return s == EngineState::Running || s == EngineState::Demo;
}

EngineStatus AudioEngine::status() const
{
    auto& m = *m_impl;
    EngineStatus st;
    st.state = m.state.load();
    st.sampleRate = st.state == EngineState::Stopped ? 0 : m.sampleRate;
    st.bufferFrames = m.bufferFrames.load();
    st.inputs = m_nIn.load();
    st.outputs = m_nOut.load();
    st.streamLatencyMs = m.streamLatencyMs.load();
    st.callbacks = m.callbacks.load();
    st.inputOverflows = m.overflows.load();
    st.outputUnderflows = m.underflows.load();
    st.reconnections = m.reconnections.load();
    st.deviceLosses = m.lostCount.load();
    st.dspLoad = m.dspLoad.load();
    st.limiterReductionDb = m.limiterDb.load();
    {
        std::lock_guard<std::mutex> lk(m.msgMutex);
        st.message = m.message;
        st.api = m.infoApi;
        st.inputDevice = m.infoIn;
        st.outputDevice = m.infoOut;
        st.mixer = m.infoMixer;
    }
    return st;
}

std::string AudioEngine::inputChannelName(unsigned ch) const
{
    std::lock_guard<std::mutex> lk(m_impl->msgMutex);
    return mixerInputName(m_impl->infoMixer, ch);
}

std::string AudioEngine::outputChannelName(unsigned ch) const
{
    std::lock_guard<std::mutex> lk(m_impl->msgMutex);
    return mixerOutputName(m_impl->infoMixer, ch);
}

/**
 * @brief Legge un misuratore e ne azzera il picco.
 * @param mt Misuratore da leggere.
 * @return Livello misurato.
 */
static MeterReading readMeter(AtomicMeter& mt)
{
    MeterReading r;
    r.peak = mt.peak.exchange(0.0f, std::memory_order_relaxed);
    r.rms = mt.rms.load(std::memory_order_relaxed);
    r.clip = mt.clip.load(std::memory_order_relaxed);
    return r;
}

MeterReading AudioEngine::readInputMeter(unsigned ch)
{
    return ch < kMaxChannels ? readMeter(m_impl->inMeters[ch]) : MeterReading{};
}

MeterReading AudioEngine::readOutputMeter(unsigned ch)
{
    return ch < kMaxChannels ? readMeter(m_impl->outMeters[ch]) : MeterReading{};
}

MeterReading AudioEngine::readMasterMeter(unsigned side)
{
    return side < 2 ? readMeter(m_impl->masterMeters[side]) : MeterReading{};
}

MeterReading AudioEngine::readMonitorMeter(unsigned bus, unsigned side)
{
    return (bus < kMonitorBuses && side < 2) ? readMeter(m_impl->monMeters[bus * 2 + side]) : MeterReading{};
}

MeterReading AudioEngine::readVirtualMeter(unsigned v)
{
    return v < kVirtualChannels ? readMeter(m_impl->virtMeters[v]) : MeterReading{};
}

void AudioEngine::setMonitors(const MonitorSnapshot& snapshot)
{
    m_impl->monIn.write(snapshot);
}

void AudioEngine::setEffects(const FxSnapshot& snapshot)
{
    m_impl->fxIn.write(snapshot);
}

MeterReading AudioEngine::readFxMeter(unsigned ch)
{
    return ch < kPhysicalMaxChannels ? readMeter(m_impl->fxMeters[ch]) : MeterReading{};
}

float AudioEngine::fxGainReduction(unsigned ch) const
{
    return ch < kPhysicalMaxChannels ? m_impl->fx[ch].gainReductionDb() : 0.0f;
}

void AudioEngine::resetClips()
{
    for(auto& mt : m_impl->inMeters){
        mt.clip = false;
    }
    for(auto& mt : m_impl->outMeters){
        mt.clip = false;
    }
    for(auto& mt : m_impl->masterMeters){
        mt.clip = false;
    }
    for(auto& mt : m_impl->monMeters){
        mt.clip = false;
    }
    for(auto& mt : m_impl->virtMeters){
        mt.clip = false;
    }
    for(auto& mt : m_impl->fxMeters){
        mt.clip = false;
    }
}

void AudioEngine::setMixer(const MixerSnapshot& snapshot)
{
    m_impl->mixerIn.write(snapshot);
}

Recorder& AudioEngine::recorder()
{
    return m_impl->recorder;
}
TakePlayer& AudioEngine::takes()
{
    return m_impl->takes;
}
void AudioEngine::setTakeOutput(int left)
{
    m_impl->takeOut.store(left);
}
MetronomeClock AudioEngine::metronomeClock()
{
    m_impl->clockOut.read(m_impl->clock);
    return m_impl->clock;
}
ClickGenerator& AudioEngine::metronome()
{
    return m_impl->metro;
}
void AudioEngine::startTransport(int64_t from, int64_t countIn, bool withTake)
{
    RecTransport t;
    t.mode = withTake ? RecTransport::Mode::Take : RecTransport::Mode::Fresh;
    t.from = from;
    t.countIn = std::max<int64_t>(0, countIn);
    m_impl->transportIn.write(t);
}
void AudioEngine::stopTransport()
{
    m_impl->transportIn.write(RecTransport{});
}
bool AudioEngine::countingIn() const
{
    return m_impl->counting.load(std::memory_order_relaxed);
}
BackingPlayer& AudioEngine::backing()
{
    return *m_impl->backingSlot[m_impl->activeSlot.load() & 1];
}
BackingPlayer& AudioEngine::multitrack()
{
    return *m_impl->multiSlot[m_impl->activeSlot.load() & 1];
}
BackingPlayer& AudioEngine::backingSlot(int slot)
{
    return *m_impl->backingSlot[slot & 1];
}
BackingPlayer& AudioEngine::multitrackSlot(int slot)
{
    return *m_impl->multiSlot[slot & 1];
}
int AudioEngine::activeSlot() const
{
    return m_impl->activeSlot.load() & 1;
}
void AudioEngine::setActiveSlot(int slot, float fadeSec)
{
    m_impl->slotFadeSec.store(std::clamp(fadeSec, 0.001f, 2.0f));
    m_impl->activeSlot.store(slot & 1, std::memory_order_release);
}
ClickGenerator& AudioEngine::click()
{
    return m_impl->click;
}
ScoreFollower& AudioEngine::follower()
{
    return m_impl->follower;
}
Tuner& AudioEngine::tuner()
{
    return m_impl->tuner;
}

SpectrumAnalyzer& AudioEngine::analyzer()
{
    return m_impl->analyzer;
}

void AudioEngine::setTestTone(int outputChannel, float frequencyHz, float levelDb)
{
    m_impl->toneFreq = std::clamp(frequencyHz, 20.0f, 20000.0f);
    m_impl->toneGain = dbToLin(std::clamp(levelDb, -60.0f, -6.0f));
    m_toneChannel = outputChannel;
}

bool AudioEngine::startLatencyMeasurement(unsigned outputChannel, unsigned inputChannel, std::string& error)
{
    auto& m = *m_impl;
    if(m_nIn.load() == 0 || m_nOut.load() == 0){
        error = "motore audio non attivo o senza ingressi/uscite";
        return false;
    }
    if(outputChannel >= m_nOut.load() || inputChannel >= m_nIn.load()){
        error = "canale di ingresso o uscita non valido";
        return false;
    }
    // Passaggio atomico a 6 (in preparazione): con chiamate simultanee ne vince una sola.
    int s = m.latState.load();
    do{
        if(s == 1 || s == 2 || s == 6){
            error = "misura già in corso";
            return false;
        }
    } while(!m.latState.compare_exchange_weak(s, 6));
    m.latOut = outputChannel;
    m.latIn = inputChannel;
    m.latFrames = 0;
    m.latGen.fetch_add(1, std::memory_order_relaxed);
    m.latState.store(1, std::memory_order_release);
    return true;
}

AudioEngine::LatencyState AudioEngine::pollLatency(double& latencyMs, unsigned& latencyFrames)
{
    auto& m = *m_impl;
    switch(m.latState.load(std::memory_order_acquire)){
        case 1:
        case 2:
        case 6: return LatencyState::Running;
        case 3:
            latencyFrames = static_cast<unsigned>(m.latFrames.load());
            latencyMs = 1000.0 * latencyFrames / m.sampleRate;
            m.latState = 0;
            return LatencyState::Done;
        case 4: m.latState = 0; return LatencyState::TimedOut;
        case 5: m.latState = 0; return LatencyState::TooNoisy;
        default: return LatencyState::Idle;
    }
}

}  // namespace zl8
