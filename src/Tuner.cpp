// ZOOM L-8 ADVANCED - Accordatore cromatico per gli strumenti.
//
// Altezza con il metodo di McLeod (P. McLeod, G. Wyvill, "A smarter way to
// find pitch", 2005): la funzione di differenza quadratica normalizzata
//   nsdf(t) = 2 r(t) / m(t),  r = autocorrelazione,  m(t) = somma x[j]^2 + x[j+t]^2
// vale 1 per un segnale perfettamente periodico di periodo t. L'autocorrelazione
// si calcola con la FFT (blocco raddoppiato con zeri, niente aliasing
// circolare); il periodo è il primo massimo "chiave" vicino al massimo
// assoluto, rifinito con una parabola. Rispetto al picco dello spettro non
// sbaglia l'ottava quando la fondamentale è debole (pickup piezo, basso).
#include "AudioApp.h"

#include <kiss_fftr.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>

namespace zl8 {

namespace {
using Clock = std::chrono::steady_clock;

constexpr const char* kNamesIt[12] = {"Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"};
constexpr const char* kNamesEn[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
constexpr double kQueueSec = 1.0;
constexpr float kMinClarity = 0.88f;  // sotto: rumore, accordi, attacchi
constexpr double kHoldSec = 1.5;      // ultima lettura tenuta dopo il suono
constexpr float kJumpCents = 60.0f;   // oltre: nota nuova, la media riparte

/**
 * @brief Restituisce la nota MIDI, anche frazionaria, di una frequenza.
 * @param hz Frequenza in Hz.
 * @param ref Frequenza di riferimento in Hz.
 * @return La nota MIDI, anche frazionaria, di una frequenza.
 */
double midiOf(double hz, double ref)
{
    return 69.0 + 12.0 * std::log2(hz / ref);
}
}  // namespace

// ---------------------------------------------------------------------------
// Note, strumenti, trasposizioni
// ---------------------------------------------------------------------------
std::string tunerNoteName(int midi, TunerNotation n, bool withOctave)
{
    const int pc = ((midi % 12) + 12) % 12;
    std::string s = n == TunerNotation::English ? kNamesEn[pc] : kNamesIt[pc];
    if(withOctave){
        s += std::to_string((midi - pc) / 12 - 1);
    }
    return s;
}

const std::vector<TunerInstrument>& tunerInstruments()
{
    static const std::vector<TunerInstrument> list = {
        {"Cromatico (tutte le note)", {}},
        {"Violino (Sol Re La Mi)", {55, 62, 69, 76}},
        {"Viola (Do Sol Re La)", {48, 55, 62, 69}},
        {"Violoncello (Do Sol Re La)", {36, 43, 50, 57}},
        {"Contrabbasso (Mi La Re Sol)", {28, 33, 38, 43}},
        {"Chitarra (Mi La Re Sol Si Mi)", {40, 45, 50, 55, 59, 64}},
        {"Chitarra Drop D (Re La Re Sol Si Mi)", {38, 45, 50, 55, 59, 64}},
        {"Basso 4 corde (Mi La Re Sol)", {28, 33, 38, 43}},
        {"Basso 5 corde (Si Mi La Re Sol)", {23, 28, 33, 38, 43}},
        {"Ukulele (Sol Do Mi La)", {67, 60, 64, 69}},
        {"Mandolino (Sol Re La Mi)", {55, 62, 69, 76}},
    };
    return list;
}

const std::vector<TunerTranspose>& tunerTransposes()
{
    static const std::vector<TunerTranspose> list = {
        {"Do (suoni reali)", 0},
        {"Sib (tromba, clarinetto, sax soprano)", 2},
        {"Sib (sax tenore)", 14},
        {"Mib (sax contralto)", 9},
        {"Mib (sax baritono)", 21},
        {"Fa (corno)", 7},
    };
    return list;
}

double tunerNoteHz(int midi, double referenceHz)
{
    return referenceHz * std::pow(2.0, (midi - 69) / 12.0);
}

TunerReading tunerRead(double hz, const TunerSettings& s)
{
    TunerReading r;
    const double ref = std::clamp(static_cast<double>(s.referenceHz), 400.0, 480.0);
    if(!(hz > 0)){
        return r;
    }
    const double m = midiOf(hz, ref);
    const auto& ins = tunerInstruments();
    const auto& strings = ins[static_cast<size_t>(std::clamp(s.instrument, 0, static_cast<int>(ins.size()) - 1))].strings;
    if(!strings.empty() && s.string >= 0 && s.string < static_cast<int>(strings.size())){
        r.string = s.string;
    }
    else if(!strings.empty()){
        double best = 1e9;
        for(size_t i = 0; i < strings.size(); ++i){
            if(const double d = std::fabs(m - strings[i]); d < best){
                best = d;
                r.string = static_cast<int>(i);
            }
        }
    }
    r.midi = r.string >= 0 ? strings[static_cast<size_t>(r.string)] : static_cast<int>(std::lround(m));
    r.cents = static_cast<float>((m - r.midi) * 100.0);
    const auto& tr = tunerTransposes();
    r.written = r.midi + tr[static_cast<size_t>(std::clamp(s.transpose, 0, static_cast<int>(tr.size()) - 1))].semitones;
    r.targetHz = tunerNoteHz(r.midi, ref);
    return r;
}

std::string tunerSettingsToJson(const TunerSettings& s)
{
    const nlohmann::json j = {{"format", "ZoomL8Advanced.Tuner"},
                              {"version", 1},
                              {"input", s.input},
                              {"referenceHz", s.referenceHz},
                              {"instrument", s.instrument},
                              {"string", s.string},
                              {"transpose", s.transpose},
                              {"notation", s.notation == TunerNotation::English ? "english" : "italian"},
                              {"toleranceCents", s.toleranceCents},
                              {"gateDb", s.gateDb}};
    return j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
}

bool tunerSettingsFromJson(std::string_view text, TunerSettings& out)
{
    const auto j = nlohmann::json::parse(text, nullptr, false);
    if(j.is_discarded() || !j.is_object()){
        return false;
    }
    try{
        if(j.value("format", std::string()) != "ZoomL8Advanced.Tuner"){
            return false;
        }
        TunerSettings s;
        s.input = std::clamp(j.value("input", 0), kFollowInputNone, 63);
        s.referenceHz = std::clamp(j.value("referenceHz", 440.0f), 415.0f, 466.0f);
        s.instrument = std::clamp(j.value("instrument", 0), 0, static_cast<int>(tunerInstruments().size()) - 1);
        const int nStrings = static_cast<int>(tunerInstruments()[static_cast<size_t>(s.instrument)].strings.size());
        s.string = std::clamp(j.value("string", -1), -1, nStrings - 1);
        s.transpose = std::clamp(j.value("transpose", 0), 0, static_cast<int>(tunerTransposes().size()) - 1);
        s.notation = j.value("notation", std::string("italian")) == "english" ? TunerNotation::English : TunerNotation::Italian;
        s.toleranceCents = std::clamp(j.value("toleranceCents", 3.0f), 0.5f, 20.0f);
        s.gateDb = std::clamp(j.value("gateDb", -60.0f), -90.0f, -10.0f);
        out = s;
        return true;
    }
    catch(const std::exception&){
        return false;  // valori del tipo sbagliato
    }
}

// ---------------------------------------------------------------------------
// PitchDetector
// ---------------------------------------------------------------------------
/**
 * @brief Configurazioni KissFFT diretta e inversa.
 */
struct PitchDetector::Fft
{
    kiss_fftr_cfg fwd = nullptr, inv = nullptr;
    std::vector<kiss_fft_cpx> spec;
    unsigned size = 0;
    /**
     * @brief Libera le risorse dell'oggetto.
     */
    ~Fft()
    {
        if(fwd){
            kiss_fftr_free(fwd);
        }
        if(inv){
            kiss_fftr_free(inv);
        }
    }
};

PitchDetector::PitchDetector() = default;
PitchDetector::~PitchDetector() = default;

void PitchDetector::prepare(unsigned sampleRate, unsigned frameSize)
{
    m_sr = std::max(8000u, sampleRate);
    unsigned n = 256;
    while(n < frameSize){
        n <<= 1;
    }
    m_n = n;
    auto f = std::make_unique<Fft>();
    f->size = 2 * n;
    f->fwd = kiss_fftr_alloc(static_cast<int>(f->size), 0, nullptr, nullptr);
    f->inv = kiss_fftr_alloc(static_cast<int>(f->size), 1, nullptr, nullptr);
    f->spec.resize(f->size / 2 + 1);
    m_fft = std::move(f);
    m_buf.assign(2 * n, 0.0f);
    m_acf.assign(2 * n, 0.0f);
    m_nsdf.assign(n / 2 + 2, 0.0f);
}

double PitchDetector::detect(const float* x, float& clarity, float minHz, float maxHz) noexcept
{
    clarity = 0;
    if(!m_fft || m_n == 0){
        return 0;
    }
    const unsigned n = m_n;
    double mean = 0;
    for(unsigned i = 0; i < n; ++i){
        mean += x[i];
    }
    mean /= n;
    double energy = 0;
    for(unsigned i = 0; i < n; ++i){
        m_buf[i] = static_cast<float>(x[i] - mean);
        energy += static_cast<double>(m_buf[i]) * m_buf[i];
    }
    if(energy < 1e-12){
        return 0;
    }
    std::fill(m_buf.begin() + n, m_buf.end(), 0.0f);
    kiss_fftr(m_fft->fwd, m_buf.data(), m_fft->spec.data());
    for(auto& c : m_fft->spec){
        c.r = c.r * c.r + c.i * c.i;
        c.i = 0;
    }
    kiss_fftri(m_fft->inv, m_fft->spec.data(), m_acf.data());
    const float scale = 1.0f / static_cast<float>(m_fft->size);  // kissfft non normalizza

    // Ritardi: periodo minimo e massimo (al massimo metà blocco, perché m(t)
    // abbia abbastanza campioni).
    const unsigned maxLag = std::min(n / 2, static_cast<unsigned>(m_sr / std::max(1.0f, minHz)) + 1);
    const unsigned minLag = std::max(2u, static_cast<unsigned>(m_sr / std::max(minHz + 1, maxHz)));
    double m = 2.0 * energy;
    for(unsigned t = 0; t <= maxLag; ++t){
        if(t > 0){
            const double a = m_buf[t - 1], b = m_buf[n - t];
            m -= a * a + b * b;
        }
        m_nsdf[t] = m > 1e-12 ? static_cast<float>(2.0 * m_acf[t] * scale / m) : 0.0f;
    }

    /**
     * @brief Massimo chiave della funzione di autocorrelazione.
     *
     * Massimi chiave: il più alto di ogni tratto positivo dopo il primo passaggio per lo zero in
     * discesa.
     */
    typedef struct Key
    {
        unsigned t;
        float v;
    } Key;
    Key keys[64];
    int nKeys = 0;
    unsigned t = 1;
    while(t < maxLag && m_nsdf[t] > 0){
        ++t;  // fine del lobo centrale
    }
    float best = 0;
    while(t < maxLag && nKeys < 64){
        while(t < maxLag && m_nsdf[t] <= 0){
            ++t;
        }
        Key k{0, -1.0f};
        while(t < maxLag && m_nsdf[t] > 0){
            if(m_nsdf[t] > k.v){
                k = {t, m_nsdf[t]};
            }
            ++t;
        }
        if(k.t == 0 || k.t < minLag || k.t + 1 > maxLag){
            continue;
        }
        keys[nKeys++] = k;
        best = std::max(best, k.v);
    }
    if(nKeys == 0 || best <= 0){
        return 0;
    }
    const float threshold = 0.9f * best;
    for(int i = 0; i < nKeys; ++i){
        if(keys[i].v < threshold){
            continue;
        }
        const unsigned k = keys[i].t;
        const double a = m_nsdf[k - 1], b = m_nsdf[k], c = m_nsdf[k + 1];
        const double den = a - 2 * b + c;
        double shift = std::fabs(den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
        shift = std::clamp(shift, -0.5, 0.5);
        const double period = k + shift;
        clarity = static_cast<float>(std::min(1.0, b - 0.25 * (a - c) * shift));
        const double hz = m_sr / period;
        return hz >= minHz * 0.97 && hz <= maxHz * 1.03 ? hz : 0.0;
    }
    return 0;
}

// ---------------------------------------------------------------------------
// Tuner
// ---------------------------------------------------------------------------
/**
 * @brief Stato interno dell'accordatore.
 */
struct Tuner::Impl
{
    mutable std::mutex mutex;
    TunerSettings settings;
    TunerState published;
    uint64_t serial = 0;
    bool reset = true;

    std::unique_ptr<SpscRing<float>> ring;
    unsigned sampleRate = 48000;
    unsigned hop = 960;

    // Thread di analisi (solo lui tocca i campi sotto).
    std::mutex work;
    PitchDetector detector;
    std::vector<float> frame, chunk;
    size_t filled = 0;
    std::deque<double> recent;  // ultime stime in semitoni MIDI (mediana)
    double smooth = 0;          // semitoni MIDI smussati
    bool haveSmooth = false;
    Clock::time_point lastGood{};
    TunerState state;

    std::thread thread;
    std::mutex wakeMutex;
    std::condition_variable wake;
    bool stopThread = false;

    /**
     * @brief Prepara finestre e memorie per la frequenza di campionamento.
     */
    void configure()
    {
        const unsigned fs = static_cast<unsigned>(sampleRate * 0.085);
        detector.prepare(sampleRate, fs);
        frame.assign(detector.frameSize(), 0.0f);
        hop = std::max(64u, sampleRate / 50);
        chunk.assign(hop, 0.0f);
        filled = 0;
    }

    /**
     * @brief Analizza la finestra attuale e aggiorna la lettura.
     * @param s Impostazioni dell'accordatore.
     */
    void analyse(const TunerSettings& s)
    {
        double ms = 0;
        for(float v : frame){
            ms += static_cast<double>(v) * v;
        }
        const float levelDb = static_cast<float>(10.0 * std::log10(ms / frame.size() + 1e-14));
        float clarity = 0;
        const double hz = levelDb >= s.gateDb ? detector.detect(frame.data(), clarity) : 0.0;
        const auto now = Clock::now();
        state.levelDb = levelDb;
        if(hz > 0 && clarity >= kMinClarity){
            const double m = midiOf(hz, 440.0);
            if(haveSmooth && std::fabs(m - smooth) * 100.0 > kJumpCents){
                recent.clear();
            }
            recent.push_back(m);
            while(recent.size() > 5){
                recent.pop_front();
            }
            std::vector<double> sorted(recent.begin(), recent.end());
            std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
            const double med = sorted[sorted.size() / 2];
            if(!haveSmooth || recent.size() == 1){
                smooth = med;
            }
            else{
                smooth += 0.35 * (med - smooth);
            }
            haveSmooth = true;
            lastGood = now;
            state.active = true;
            state.held = false;
            state.clarity = clarity;
            state.hz = 440.0 * std::pow(2.0, (smooth - 69.0) / 12.0);
        }
        else if(state.active){
            state.held = true;
            recent.clear();
            if(std::chrono::duration<double>(now - lastGood).count() > kHoldSec){
                state.active = false;
                haveSmooth = false;
            }
        }
        if(state.active){
            state.reading = tunerRead(state.hz, s);
        }
    }
};

Tuner::Tuner()
    : m_impl(std::make_unique<Impl>())
{
    m_impl->configure();
}
Tuner::~Tuner()
{
    stopThread();
}

void Tuner::setSettings(const TunerSettings& s)
{
    std::lock_guard lk(m_impl->mutex);
    m_impl->settings = s;
    m_input.store(s.input, std::memory_order_relaxed);
    m_impl->reset = true;  // altro ingresso o altro strumento: lettura da capo
}

TunerSettings Tuner::settings() const
{
    std::lock_guard lk(m_impl->mutex);
    return m_impl->settings;
}

void Tuner::setEnabled(bool on)
{
    if(on == m_enabled.load()){
        return;
    }
    {
        std::lock_guard lk(m_impl->mutex);
        m_impl->reset = true;
    }
    m_enabled.store(on, std::memory_order_relaxed);
}

TunerState Tuner::state() const
{
    std::lock_guard lk(m_impl->mutex);
    return m_impl->published;
}

void Tuner::prepare(unsigned sampleRate)
{
    std::lock_guard wk(m_impl->work);
    m_impl->sampleRate = std::max(8000u, sampleRate);
    m_impl->ring = std::make_unique<SpscRing<float>>(static_cast<size_t>(kQueueSec * m_impl->sampleRate));
    m_impl->configure();
}

void Tuner::push(const float* data, unsigned frames) noexcept
{
    if(!m_enabled.load(std::memory_order_relaxed)){
        return;
    }
    if(auto* r = m_impl->ring.get()){
        r->push(data, frames);  // coda piena: il blocco si perde
    }
}

unsigned Tuner::processNow()
{
    auto& d = *m_impl;
    std::lock_guard wk(d.work);
    TunerSettings s;
    bool reset;
    {
        std::lock_guard lk(d.mutex);
        s = d.settings;
        reset = d.reset;
        d.reset = false;
    }
    if(!d.ring){
        return 0;
    }
    if(reset){
        std::fill(d.frame.begin(), d.frame.end(), 0.0f);
        d.filled = 0;
        d.recent.clear();
        d.haveSmooth = false;
        d.state = {};
    }
    if(!m_enabled.load(std::memory_order_relaxed)){
        float sink[256];
        while(d.ring->pop(sink, 256) > 0){
        }
        std::lock_guard lk(d.mutex);
        d.published = {};
        return 0;
    }
    // Se l'analisi è rimasta indietro conta solo l'audio più recente.
    const size_t keep = d.frame.size() + d.hop;
    for(float sink[256]; d.ring->readAvailable() > keep;){
        d.ring->pop(sink, std::min<size_t>(256, d.ring->readAvailable() - keep));
    }
    unsigned steps = 0;
    for(;;){
        const size_t got = d.ring->pop(d.chunk.data() + d.filled, d.hop - d.filled);
        d.filled += got;
        if(d.filled < d.hop){
            break;
        }
        d.filled = 0;
        std::memmove(d.frame.data(), d.frame.data() + d.hop, (d.frame.size() - d.hop) * sizeof(float));
        std::memcpy(d.frame.data() + d.frame.size() - d.hop, d.chunk.data(), d.hop * sizeof(float));
        d.analyse(s);
        ++steps;
    }
    if(steps > 0 || reset){
        std::lock_guard lk(d.mutex);
        d.state.serial = ++d.serial;
        d.published = d.state;
    }
    return steps;
}

void Tuner::startThread()
{
    if(m_impl->thread.joinable()){
        return;
    }
    m_impl->stopThread = false;
    m_impl->thread = std::thread([this] {
        auto& d = *m_impl;
        std::unique_lock lk(d.wakeMutex);
        while(!d.stopThread){
            d.wake.wait_for(lk, std::chrono::milliseconds(15));
            if(d.stopThread){
                break;
            }
            lk.unlock();
            processNow();
            lk.lock();
        }
    });
}

void Tuner::stopThread()
{
    {
        std::lock_guard lk(m_impl->wakeMutex);
        m_impl->stopThread = true;
    }
    m_impl->wake.notify_all();
    if(m_impl->thread.joinable()){
        m_impl->thread.join();
    }
}

}  // namespace zl8
