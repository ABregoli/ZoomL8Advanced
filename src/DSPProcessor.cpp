// ZOOM L-8 ADVANCED - DSPProcessor.cpp
//
// Fase 4: FFT (KissFFT) con finestra di Hann, analizzatore di spettro
//         multi-sorgente con thread dedicato, media temporale, peak hold e
//         frequenze dominanti.
// Fase 5: filtri biquad (RBJ), EQ parametrico dei bus monitor.
// Fase 6: rilevamento del Larsen e notch suggeriti/automatici.
// Fase 8: click (ClickGenerator::render, chiamato dal callback: non alloca).
//
// Nessuna funzione di questo file viene chiamata dal callback audio, a parte
// SpectrumAnalyzer::push() e i processori EQ, che non allocano e non bloccano.
#include "AudioApp.h"

#include <kiss_fftr.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <chrono>
#include <cmath>

namespace zl8 {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr size_t kAnalyzerRing = 65536;  // ~1,3 s a 48 kHz per sorgente
}  // namespace

// ---------------------------------------------------------------------------
// SpectrumCore
// ---------------------------------------------------------------------------
/**
 * @brief Configurazione della FFT di KissFFT.
 */
struct SpectrumCore::Fft
{
    kiss_fftr_cfg cfg = nullptr;
    std::vector<kiss_fft_cpx> out;
    /**
     * @brief Libera le risorse dell'oggetto.
     */
    ~Fft()
    {
        if(cfg){
            kiss_fftr_free(cfg);
        }
    }
};

SpectrumCore::SpectrumCore() = default;
SpectrumCore::~SpectrumCore() = default;

void SpectrumCore::prepare(unsigned fftSize)
{
    if(fftSize < 16){
        fftSize = 16;
    }
    fftSize &= ~1u;  // kiss_fftr richiede una lunghezza pari
    if(fftSize == m_n && m_fft){
        return;
    }
    auto f = std::make_unique<Fft>();
    f->cfg = kiss_fftr_alloc(static_cast<int>(fftSize), 0, nullptr, nullptr);
    f->out.resize(fftSize / 2 + 1);
    m_fft = std::move(f);
    m_n = fftSize;
    m_window.resize(m_n);
    m_buf.resize(m_n);
    double sum = 0;
    for(unsigned i = 0; i < m_n; ++i){
        // Hann periodica: somma esatta n/2, guadagno coerente 0,5.
        m_window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * i / m_n));
        sum += m_window[i];
    }
    // Ampiezza di una sinusoide = 2|X| / somma(finestra); potenza = ampiezza^2.
    const double a = 2.0 / sum;
    m_norm = static_cast<float>(a * a);
}

void SpectrumCore::compute(const float* in, float* outPower) noexcept
{
    if(!m_fft || !m_fft->cfg){
        return;
    }
    for(unsigned i = 0; i < m_n; ++i){
        m_buf[i] = in[i] * m_window[i];
    }
    kiss_fftr(m_fft->cfg, m_buf.data(), m_fft->out.data());
    const unsigned nb = bins();
    for(unsigned k = 0; k < nb; ++k){
        const float re = m_fft->out[k].r, im = m_fft->out[k].i;
        outPower[k] = (re * re + im * im) * m_norm;
    }
    // DC e Nyquist non hanno la componente speculare.
    outPower[0] *= 0.25f;
    outPower[nb - 1] *= 0.25f;
}

std::string noteName(float hz)
{
    if(!(hz >= 8.0f && hz <= 30000.0f)){
        return {};
    }
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const double midi = 69.0 + 12.0 * std::log2(static_cast<double>(hz) / 440.0);
    const long n = std::lround(midi);
    const int cents = static_cast<int>(std::lround((midi - static_cast<double>(n)) * 100.0));
    const int pc = static_cast<int>(((n % 12) + 12) % 12);
    const long octave = n / 12 - 1 - (n < 0 && n % 12 ? 1 : 0);
    std::string out = std::string(names[pc]) + std::to_string(octave);
    if(cents != 0){
        out += (cents > 0 ? " +" : " ") + std::to_string(cents) + " cent";
    }
    return out;
}

std::vector<SpectrumPeak> findSpectrumPeaks(const float* db, unsigned bins, unsigned fftSize,
                                            unsigned sampleRate, unsigned maxPeaks, float minDb)
{
    std::vector<SpectrumPeak> found;
    if(!db || bins < 8 || fftSize == 0 || sampleRate == 0 || maxPeaks == 0){
        return found;
    }
    const double binHz = static_cast<double>(sampleRate) / fftSize;
    const unsigned kMin = std::max(2u, static_cast<unsigned>(std::ceil(kSpectrumMinHz / binHz)));
    const unsigned kMax = std::min(bins - 3, static_cast<unsigned>(kSpectrumMaxHz / binHz));
    for(unsigned k = kMin; k <= kMax; ++k){
        const float b = db[k];
        if(b <= minDb){
            continue;
        }
        if(!(b > db[k - 1] && b >= db[k + 1] && b >= db[k - 2] && b >= db[k + 2])){
            continue;
        }
        const float a = db[k - 1], c = db[k + 1];
        const float den = a - 2.0f * b + c;
        float p = 0.0f;
        if(den < 0.0f){
            p = std::clamp(0.5f * (a - c) / den, -0.5f, 0.5f);
        }
        SpectrumPeak pk;
        pk.hz = static_cast<float>((k + p) * binHz);
        pk.db = b - 0.25f * (a - c) * p;
        if(pk.hz < kSpectrumMinHz || pk.hz > kSpectrumMaxHz){
            continue;
        }
        found.push_back(pk);
    }
    std::sort(found.begin(), found.end(), [](const SpectrumPeak& x, const SpectrumPeak& y) { return x.db > y.db; });
    std::vector<SpectrumPeak> out;
    const float semitone = 1.0f / 12.0f;
    for(const auto& p : found){
        bool close = false;
        for(const auto& q : out){
            if(std::fabs(std::log2(p.hz / q.hz)) < semitone){
                close = true;
                break;
            }
        }
        if(close){
            continue;
        }
        out.push_back(p);
        if(out.size() >= maxPeaks){
            break;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// SpectrumAnalyzer
// ---------------------------------------------------------------------------
/**
 * @brief Coda e stato di analisi di una sorgente.
 */
struct SpectrumAnalyzer::Source
{
    /**
     * @brief Crea un oggetto Source.
     * @param cap Capacità minima della coda.
     */
    explicit Source(size_t cap)
        : ring(cap)
    {}
    SpscRing<float> ring;
    std::vector<float> hist;     // storico circolare di fftSize campioni
    unsigned histPos = 0;        // prossima posizione di scrittura (= più vecchio)
    unsigned pending = 0;        // campioni arrivati dall'ultima FFT
    std::vector<float> avg;      // potenza mediata
    std::vector<float> hold;     // peak hold in dB
    std::vector<float> holdAge;  // secondi da quando il picco è stato fissato
    bool haveAvg = false;
    bool published = false;
    uint64_t serial = 0;

    /**
     * @brief Azzera lo stato per una nuova dimensione della FFT.
     * @param n Dimensione della FFT in campioni.
     */
    void reset(unsigned n)
    {
        hist.assign(n, 0.0f);
        histPos = 0;
        pending = 0;
        avg.assign(n / 2 + 1, 0.0f);
        hold.assign(n / 2 + 1, kSpectrumFloorDb);
        holdAge.assign(n / 2 + 1, 0.0f);
        haveAvg = false;
    }
    /**
     * @brief Aggiunge campioni allo storico circolare.
     * @param x Campioni da elaborare.
     * @param n Numero di campioni.
     */
    void append(const float* x, unsigned n)
    {
        const unsigned size = static_cast<unsigned>(hist.size());
        for(unsigned i = 0; i < n; ++i){
            hist[histPos] = x[i];
            if(++histPos == size){
                histPos = 0;
            }
        }
    }
};

SpectrumAnalyzer::SpectrumAnalyzer()
{
    for(auto& e : m_enabled){
        e.store(false);
    }
    for(auto& r : m_resetHold){
        r.store(false);
    }
    m_frames.resize(kAnalyzerSources);
}

SpectrumAnalyzer::~SpectrumAnalyzer()
{
    stopThread();
}

void SpectrumAnalyzer::prepare(unsigned sampleRate, unsigned inputs)
{
    std::lock_guard<std::mutex> lk(m_work);
    m_sampleRate = sampleRate ? sampleRate : 48000;
    inputs = std::min(inputs, kMonitorSourceBase);
    m_src.clear();
    m_src.resize(kAnalyzerSources);
    // Code solo per gli ingressi presenti e per i bus monitor.
    for(unsigned i = 0; i < kAnalyzerSources; ++i){
        if(i < inputs || i >= kMonitorSourceBase){
            m_src[i] = std::make_unique<Source>(kAnalyzerRing);
        }
    }
    configureLocked();
}

void SpectrumAnalyzer::configureLocked()
{
    m_active = m_settings;
    const unsigned n = m_active.fftSize;
    m_core.prepare(n);
    m_scratch.assign(std::max(n, 4096u), 0.0f);
    m_ordered.assign(n, 0.0f);
    m_power.assign(n / 2 + 1, 0.0f);
    for(auto& s : m_src){
        if(!s){
            continue;
        }
        s->reset(n);
        s->published = false;
    }
    std::lock_guard<std::mutex> lr(m_results);
    for(auto& f : m_frames){
        f.valid = false;
    }
}

void SpectrumAnalyzer::push(unsigned source, const float* data, unsigned frames) noexcept
{
    if(!wants(source) || source >= m_src.size() || !m_src[source]){
        return;
    }
    m_src[source]->ring.push(data, frames);  // se la coda è piena i campioni in più si perdono
}

void SpectrumAnalyzer::setEnabled(unsigned source, bool on)
{
    if(source < kAnalyzerSources){
        m_enabled[source].store(on, std::memory_order_relaxed);
    }
}

void SpectrumAnalyzer::setSettings(const AnalyzerSettings& s)
{
    std::lock_guard<std::mutex> lk(m_work);
    AnalyzerSettings v = s;
    if(std::find(std::begin(kFftSizes), std::end(kFftSizes), v.fftSize) == std::end(kFftSizes)){
        v.fftSize = 4096;
    }
    v.averagingMs = std::clamp(v.averagingMs, 0.0f, 5000.0f);
    v.peakHoldSec = std::clamp(v.peakHoldSec, 0.0f, 60.0f);
    m_settings = v;
    m_settingsDirty.store(true);
}

AnalyzerSettings SpectrumAnalyzer::settings() const
{
    std::lock_guard<std::mutex> lk(m_work);
    return m_settings;
}

void SpectrumAnalyzer::resetPeakHold(unsigned source)
{
    if(source >= kAnalyzerSources){
        for(auto& r : m_resetHold){
            r.store(true);
        }
    }
    else{
        m_resetHold[source].store(true);
    }
}

bool SpectrumAnalyzer::read(unsigned source, SpectrumFrame& out) const
{
    if(source >= kAnalyzerSources){
        return false;
    }
    std::lock_guard<std::mutex> lk(m_results);
    const auto& f = m_frames[source];
    if(!f.valid){
        return false;
    }
    out = f;
    return true;
}

unsigned SpectrumAnalyzer::analyzeNow()
{
    std::lock_guard<std::mutex> lk(m_work);
    if(m_settingsDirty.exchange(false)){
        // Solo la media e la tenuta possono cambiare senza azzerare lo storico.
        if(m_settings.fftSize != m_active.fftSize){
            configureLocked();
        }
        else{
            m_active = m_settings;
        }
    }
    const unsigned n = m_active.fftSize;
    if(n == 0 || m_src.empty()){
        return 0;
    }
    const unsigned hop = std::min(n, std::max(256u, m_sampleRate / 30));
    const float hopSec = static_cast<float>(hop) / static_cast<float>(m_sampleRate);
    const float tau = m_active.averagingMs / 1000.0f;
    const float alpha = tau > 0.0f ? 1.0f - std::exp(-hopSec / tau) : 1.0f;
    const unsigned nb = n / 2 + 1;
    unsigned computed = 0;

    for(unsigned si = 0; si < m_src.size(); ++si){
        if(!m_src[si]){
            continue;
        }
        Source& s = *m_src[si];
        if(!m_enabled[si].load(std::memory_order_relaxed)){
            while(s.ring.pop(m_scratch.data(), m_scratch.size()) > 0){
            }
            if(s.published){
                s.reset(n);
                s.published = false;
                std::lock_guard<std::mutex> lr(m_results);
                m_frames[si].valid = false;
            }
            continue;
        }
        // Se il thread è rimasto indietro, salta all'ultima finestra utile
        // invece di calcolare decine di spettri vecchi.
        const size_t avail = s.ring.readAvailable();
        if(avail > 2u * n){
            size_t skip = avail - n;
            while(skip > 0){
                const size_t got = s.ring.pop(m_scratch.data(), std::min(skip, m_scratch.size()));
                if(got == 0){
                    break;
                }
                s.append(m_scratch.data(), static_cast<unsigned>(got));
                skip -= got;
            }
            s.pending = 0;
        }
        bool updated = false;
        for(;;){
            const unsigned need = hop - s.pending;
            const size_t got = s.ring.pop(m_scratch.data(), std::min<size_t>(need, m_scratch.size()));
            if(got == 0){
                break;
            }
            s.append(m_scratch.data(), static_cast<unsigned>(got));
            s.pending += static_cast<unsigned>(got);
            if(s.pending < hop){
                continue;
            }
            s.pending = 0;

            // Storico in ordine cronologico, poi FFT.
            const unsigned first = n - s.histPos;
            std::copy(s.hist.begin() + s.histPos, s.hist.end(), m_ordered.begin());
            std::copy(s.hist.begin(), s.hist.begin() + s.histPos, m_ordered.begin() + first);
            m_core.compute(m_ordered.data(), m_power.data());

            const bool reset = m_resetHold[si].exchange(false);
            for(unsigned k = 0; k < nb; ++k){
                const float p = m_power[k];
                if(!s.haveAvg){
                    s.avg[k] = p;
                }
                else{
                    s.avg[k] += alpha * (p - s.avg[k]);
                }
                const float d = powerToDb(p);
                if(reset || d >= s.hold[k]){
                    s.hold[k] = d;
                    s.holdAge[k] = 0.0f;
                }
                else{
                    s.holdAge[k] += hopSec;
                    if(m_active.peakHoldSec > 0.0f && s.holdAge[k] > m_active.peakHoldSec){
                        s.hold[k] = std::max(d, s.hold[k] - 20.0f * hopSec);  // discesa 20 dB/s
                    }
                }
            }
            s.haveAvg = true;
            ++s.serial;
            ++computed;
            updated = true;
        }
        if(!updated){
            continue;
        }

        std::vector<float> avgDb(nb);
        for(unsigned k = 0; k < nb; ++k){
            avgDb[k] = powerToDb(s.avg[k]);
        }
        std::vector<float> rawDb(nb);
        for(unsigned k = 0; k < nb; ++k){
            rawDb[k] = powerToDb(m_power[k]);
        }
        auto peaks = findSpectrumPeaks(avgDb.data(), nb, n, m_sampleRate, 5, -80.0f);
        std::lock_guard<std::mutex> lr(m_results);
        auto& f = m_frames[si];
        f.valid = true;
        f.sampleRate = m_sampleRate;
        f.fftSize = n;
        f.serial = s.serial;
        f.avgDb.swap(avgDb);
        f.holdDb.assign(s.hold.begin(), s.hold.end());
        f.rawDb.swap(rawDb);
        f.peaks = std::move(peaks);
        s.published = true;
    }
    return computed;
}

void SpectrumAnalyzer::startThread()
{
    if(m_thread.joinable()){
        return;
    }
    {
        std::lock_guard<std::mutex> lk(m_wakeMutex);
        m_stop = false;
    }
    m_thread = std::thread([this] {
        std::unique_lock<std::mutex> lk(m_wakeMutex);
        while(!m_stop){
            lk.unlock();
            analyzeNow();
            lk.lock();
            m_wake.wait_for(lk, std::chrono::milliseconds(15), [this] { return m_stop; });
        }
    });
}

void SpectrumAnalyzer::stopThread()
{
    {
        std::lock_guard<std::mutex> lk(m_wakeMutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if(m_thread.joinable()){
        m_thread.join();
    }
}

// ---------------------------------------------------------------------------
// Fase 5 - EQ parametrico
// ---------------------------------------------------------------------------
const char* eqTypeName(EqType t)
{
    switch(t){
        case EqType::HighPass: return "HPF";
        case EqType::LowShelf: return "Low shelf";
        case EqType::Peak: return "Peak";
        case EqType::HighShelf: return "High shelf";
        case EqType::LowPass: return "LPF";
        case EqType::Notch: return "Notch";
    }
    return "?";
}

namespace {
/**
 * @brief Restituisce il tipo di filtro previsto per una banda.
 * @param i Indice della banda.
 * @return Il tipo di filtro previsto per una banda.
 */
EqType bandType(unsigned i)
{
    if(i == kEqBandHpf){
        return EqType::HighPass;
    }
    if(i == kEqBandLowShelf){
        return EqType::LowShelf;
    }
    if(i == kEqBandHighShelf){
        return EqType::HighShelf;
    }
    if(i == kEqBandLpf){
        return EqType::LowPass;
    }
    if(i >= kEqBandFirstNotch){
        return EqType::Notch;
    }
    return EqType::Peak;
}
}  // namespace

EqSettings EqSettings::defaults()
{
    EqSettings e;
    static const float peakHz[kEqPeaks] = {63, 125, 250, 500, 1000, 2000, 4000, 8000};
    for(unsigned i = 0; i < kEqBands; ++i){
        auto& b = e.bands[i];
        b.type = bandType(i);
        b.enabled = false;
        b.gainDb = 0.0f;
        b.q = 1.0f;
        switch(b.type){
            case EqType::HighPass:
                b.freq = 80.0f;
                b.q = 0.707f;
                break;
            case EqType::LowShelf:
                b.freq = 120.0f;
                b.q = 0.707f;
                break;
            case EqType::HighShelf:
                b.freq = 8000.0f;
                b.q = 0.707f;
                break;
            case EqType::LowPass:
                b.freq = 16000.0f;
                b.q = 0.707f;
                break;
            case EqType::Notch:
                b.freq = 1000.0f;
                b.gainDb = -12.0f;
                b.q = 10.0f;
                break;
            case EqType::Peak: b.freq = peakHz[i - kEqBandFirstPeak]; break;
        }
    }
    return e;
}

void sanitizeEq(EqSettings& eq)
{
    for(unsigned i = 0; i < kEqBands; ++i){
        auto& b = eq.bands[i];
        b.type = bandType(i);
        auto fix = [](float v, float lo, float hi, float def) { return (v >= lo && v <= hi) ? v : (v != v ? def : std::clamp(v, lo, hi)); };
        b.freq = fix(b.freq, 20.0f, 20000.0f, 1000.0f);
        b.q = fix(b.q, 0.1f, 40.0f, 1.0f);
        if(b.type == EqType::Notch){
            b.gainDb = fix(b.gainDb, -60.0f, 0.0f, -12.0f);
        }
        else if(b.type == EqType::HighPass || b.type == EqType::LowPass){
            b.gainDb = 0.0f;
        }
        else{
            b.gainDb = fix(b.gainDb, -24.0f, 24.0f, 0.0f);
        }
    }
}

BiquadCoeffs designBiquad(EqType type, double freq, double gainDb, double q, double sampleRate)
{
    BiquadCoeffs c;
    if(sampleRate <= 0){
        return c;
    }
    freq = std::clamp(freq, 5.0, 0.49 * sampleRate);
    q = std::clamp(q, 0.05, 100.0);
    if(type == EqType::Notch){
        gainDb = std::min(gainDb, 0.0);
        type = EqType::Peak;
    }
    const double w0 = 2.0 * kPi * freq / sampleRate;
    const double cw = std::cos(w0), sw = std::sin(w0);
    const double alpha = sw / (2.0 * q);
    const double A = std::pow(10.0, gainDb / 40.0);
    const double sA = std::sqrt(A);
    double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
    switch(type){
        case EqType::LowPass:
            b0 = (1 - cw) / 2;
            b1 = 1 - cw;
            b2 = (1 - cw) / 2;
            a0 = 1 + alpha;
            a1 = -2 * cw;
            a2 = 1 - alpha;
            break;
        case EqType::HighPass:
            b0 = (1 + cw) / 2;
            b1 = -(1 + cw);
            b2 = (1 + cw) / 2;
            a0 = 1 + alpha;
            a1 = -2 * cw;
            a2 = 1 - alpha;
            break;
        case EqType::LowShelf:
            b0 = A * ((A + 1) - (A - 1) * cw + 2 * sA * alpha);
            b1 = 2 * A * ((A - 1) - (A + 1) * cw);
            b2 = A * ((A + 1) - (A - 1) * cw - 2 * sA * alpha);
            a0 = (A + 1) + (A - 1) * cw + 2 * sA * alpha;
            a1 = -2 * ((A - 1) + (A + 1) * cw);
            a2 = (A + 1) + (A - 1) * cw - 2 * sA * alpha;
            break;
        case EqType::HighShelf:
            b0 = A * ((A + 1) + (A - 1) * cw + 2 * sA * alpha);
            b1 = -2 * A * ((A - 1) + (A + 1) * cw);
            b2 = A * ((A + 1) + (A - 1) * cw - 2 * sA * alpha);
            a0 = (A + 1) - (A - 1) * cw + 2 * sA * alpha;
            a1 = 2 * ((A - 1) - (A + 1) * cw);
            a2 = (A + 1) - (A - 1) * cw - 2 * sA * alpha;
            break;
        case EqType::Peak:
        case EqType::Notch:
            b0 = 1 + alpha * A;
            b1 = -2 * cw;
            b2 = 1 - alpha * A;
            a0 = 1 + alpha / A;
            a1 = -2 * cw;
            a2 = 1 - alpha / A;
            break;
    }
    c.b0 = b0 / a0;
    c.b1 = b1 / a0;
    c.b2 = b2 / a0;
    c.a1 = a1 / a0;
    c.a2 = a2 / a0;
    return c;
}

double biquadMagnitudeDb(const BiquadCoeffs& c, double hz, double sampleRate)
{
    const double w = 2.0 * kPi * hz / sampleRate;
    // H(e^jw) con z^-1 = cos w - j sin w.
    const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
    const double nr = c.b0 + c.b1 * c1 + c.b2 * c2, ni = -(c.b1 * s1 + c.b2 * s2);
    const double dr = 1.0 + c.a1 * c1 + c.a2 * c2, di = -(c.a1 * s1 + c.a2 * s2);
    const double num = nr * nr + ni * ni, den = dr * dr + di * di;
    if(num <= 1e-30){
        return -300.0;
    }
    return 10.0 * std::log10(num / den);
}

double eqResponseDb(const EqSettings& eq, double hz, double sampleRate)
{
    if(eq.bypass){
        return 0.0;
    }
    double db = 0;
    for(const auto& b : eq.bands){
        if(b.enabled){
            db += biquadMagnitudeDb(designBiquad(b.type, b.freq, b.gainDb, b.q, sampleRate), hz, sampleRate);
        }
    }
    return db;
}

namespace {
constexpr unsigned kEqBlock = 32;      // campioni fra due aggiornamenti dei coefficienti
constexpr double kEqSmoothSec = 0.03;  // inseguimento dei parametri
constexpr double kEqFadeSec = 0.02;    // dissolvenza accensione/spegnimento
}  // namespace

void EqProcessor::prepare(double sampleRate)
{
    m_sampleRate = sampleRate > 0 ? sampleRate : 48000;
    m_smooth = 1.0 - std::exp(-static_cast<double>(kEqBlock) / (kEqSmoothSec * m_sampleRate));
    for(auto& b : m_bands){
        b.mix = 0.0f;
        b.z[0][0] = b.z[0][1] = b.z[1][0] = b.z[1][1] = 0.0;
        b.converged = true;
    }
}

void EqProcessor::setTarget(const EqSettings& eq) noexcept
{
    for(unsigned i = 0; i < kEqBands; ++i){
        auto& b = m_bands[i];
        b.target = eq.bands[i];
        b.mixTarget = (eq.bands[i].enabled && !eq.bypass) ? 1.0f : 0.0f;
        b.converged = false;
    }
}

bool EqProcessor::idle() const noexcept
{
    for(const auto& b : m_bands){
        if(b.mix > 0.0f || b.mixTarget > 0.0f){
            return false;
        }
    }
    return true;
}

void EqProcessor::update(Band& b) noexcept
{
    if(b.mix <= 0.0f){
        if(b.mixTarget <= 0.0f){
            b.type = b.target.type;
            return;  // banda spenta: nessun calcolo
        }
        // Banda che si accende: parametri subito al valore finale, stato azzerato.
        b.type = b.target.type;
        b.freq = b.target.freq;
        b.gain = b.target.gainDb;
        b.q = b.target.q;
        b.z[0][0] = b.z[0][1] = b.z[1][0] = b.z[1][1] = 0.0;
        b.c = designBiquad(b.type, b.freq, b.gain, b.q, m_sampleRate);
        b.converged = true;
    }
    // Cambio di tipo: prima si spegne la banda, poi si riaccende col nuovo tipo.
    const bool sameType = b.target.type == b.type;
    const float step = static_cast<float>(kEqBlock / (kEqFadeSec * m_sampleRate));
    const float g = sameType ? b.mixTarget : 0.0f;
    b.mix = g > b.mix ? std::min(g, b.mix + step) : std::max(g, b.mix - step);
    if(b.converged || !sameType){
        return;
    }
    const double lf = std::log(b.freq), tf = std::log(static_cast<double>(b.target.freq));
    const double lq = std::log(b.q), tq = std::log(static_cast<double>(b.target.q));
    const double tg = b.target.gainDb;
    if(std::fabs(lf - tf) < 1e-4 && std::fabs(lq - tq) < 1e-4 && std::fabs(b.gain - tg) < 0.005){
        b.freq = b.target.freq;
        b.q = b.target.q;
        b.gain = tg;
        b.converged = true;
    }
    else{
        b.freq = std::exp(lf + (tf - lf) * m_smooth);
        b.q = std::exp(lq + (tq - lq) * m_smooth);
        b.gain += (tg - b.gain) * m_smooth;
    }
    b.c = designBiquad(b.type, b.freq, b.gain, b.q, m_sampleRate);
}

void EqProcessor::process(float* left, float* right, unsigned frames) noexcept
{
    for(unsigned off = 0; off < frames; off += kEqBlock){
        const unsigned n = std::min(kEqBlock, frames - off);
        for(auto& b : m_bands){
            const float m0 = b.mix;
            update(b);
            const float m1 = b.mix;
            if(m0 <= 0.0f && m1 <= 0.0f){
                continue;
            }
            const auto& c = b.c;
            for(int ch = 0; ch < 2; ++ch){
                float* x = ch == 0 ? left : right;
                if(!x){
                    continue;
                }
                x += off;
                double z1 = b.z[ch][0], z2 = b.z[ch][1];
                for(unsigned i = 0; i < n; ++i){
                    const double in = x[i];
                    const double y = c.b0 * in + z1;
                    z1 = c.b1 * in - c.a1 * y + z2;
                    z2 = c.b2 * in - c.a2 * y;
                    // Dissolvenza fra segnale diretto e filtrato.
                    const double m = m0 + (m1 - m0) * static_cast<double>(i + 1) / n;
                    x[i] = static_cast<float>(in + m * (y - in));
                }
                // Protezione da denormali e valori non finiti.
                if(!(std::fabs(z1) < 1e10)){
                    z1 = 0.0;
                }
                if(!(std::fabs(z2) < 1e10)){
                    z2 = 0.0;
                }
                if(std::fabs(z1) < 1e-25){
                    z1 = 0.0;
                }
                if(std::fabs(z2) < 1e-25){
                    z2 = 0.0;
                }
                b.z[ch][0] = z1;
                b.z[ch][1] = z2;
            }
            if(m1 <= 0.0f){
                b.z[0][0] = b.z[0][1] = b.z[1][0] = b.z[1][1] = 0.0;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Fase 6 - Anti-Larsen
// ---------------------------------------------------------------------------
const char* antiLarsenModeName(AntiLarsenMode m)
{
    switch(m){
        case AntiLarsenMode::Off: return "off";
        case AntiLarsenMode::Auto: return "auto";
        default: return "assist";
    }
}

void FeedbackDetector::reset()
{
    m_tracks.clear();
    m_out.clear();
    m_lastTime = -1;
}

void FeedbackDetector::setSensitivity(float s)
{
    m_sensitivity = std::isfinite(s) ? std::clamp(s, 0.0f, 1.0f) : 0.5f;
}

float FeedbackDetector::minProminenceDb() const
{
    return 22.0f - 10.0f * m_sensitivity;
}  // 22..12 dB
float FeedbackDetector::minAgeSec() const
{
    return 2.0f - 1.2f * m_sensitivity;
}  // 2,0..0,8 s

namespace {
constexpr float kMaxDriftCents = 25.0f;     // il Larsen resta fermo in frequenza
constexpr float kMinSlopeDbPerSec = -3.0f;  // una nota che si spegne non è Larsen
constexpr float kMaxHarmonicRatio = 0.3f;   // parte di una serie armonica = musica
constexpr float kRiseDbPerSec = 6.0f;       // crescita tipica di un Larsen che si innesca
constexpr double kTrackWindowOct = 1.0 / 24.0;
constexpr double kLevelHistorySec = 2.0;
constexpr double kDriftWindowSec = 1.0;  // la deriva si misura solo sul comportamento recente
constexpr float kMaxFallDb = 8.0f;
constexpr float kMaxBelowLoudestDb = 30.0f;  // un picco molto sotto il più forte non è un Larsen in corso          // somma delle discese nell'ultimo secondo: la musica va su e giù

/**
 * @brief Rapporto intero 2..12 fra a e b (uno è armonica dell'altro), altrimenti 0.
 * @param a Prima frequenza in Hz.
 * @param b Seconda frequenza in Hz.
 * @return Ordine dell'armonica, 0 se il rapporto non è intero.
 */
int harmonicOrder(double a, double b)
{
    const double r = a > b ? a / b : b / a;
    const double n = std::round(r);
    return n >= 2.0 && n <= 12.0 && std::fabs(r - n) / n < 0.006 ? static_cast<int>(n) : 0;
}
}  // namespace

void FeedbackDetector::update(const float* db, unsigned bins, unsigned fftSize, unsigned sampleRate,
                              double timeSec, const float* rawDb)
{
    if(!db || bins < 16 || fftSize == 0 || sampleRate == 0 || !std::isfinite(timeSec)){
        return;
    }
    if(m_lastTime >= 0 && timeSec <= m_lastTime){
        return;
    }
    const double dt = m_lastTime < 0 ? 0.0 : timeSec - m_lastTime;
    m_lastTime = timeSec;
    const double binHz = static_cast<double>(sampleRate) / fftSize;

    float maxDb = kSpectrumFloorDb;
    for(unsigned k = 1; k < bins; ++k){
        maxDb = std::max(maxDb, db[k]);
    }
    const auto peaks = findSpectrumPeaks(db, bins, fftSize, sampleRate, 16, std::max(maxDb - 50.0f, -90.0f));
    const float loudest = peaks.empty() ? kSpectrumFloorDb : peaks.front().db;

    // Prominenza: picco meno la mediana dello spettro entro ±1/3 di ottava
    // (escluso il lobo del picco stesso). In basso 1/3 di ottava copre pochi
    // bin: la finestra non scende sotto ±12 bin, altrimenti sotto ~250 Hz non
    // resterebbe nulla con cui confrontare il picco.
    std::vector<float> prom(peaks.size(), 0.0f);
    std::vector<bool> harm(peaks.size(), false);
    for(size_t i = 0; i < peaks.size(); ++i){
        const double k0 = peaks[i].hz / binHz;
        const auto lo = static_cast<long>(std::floor(std::min(k0 / std::pow(2.0, 1.0 / 3.0), k0 - 12.0)));
        const auto hi = static_cast<long>(std::ceil(std::max(k0 * std::pow(2.0, 1.0 / 3.0), k0 + 12.0)));
        m_scratch.clear();
        for(long k = std::max(1L, lo); k <= std::min<long>(bins - 1, hi); ++k){
            if(std::fabs(static_cast<double>(k) - k0) > 3.0){
                m_scratch.push_back(db[k]);
            }
        }
        if(m_scratch.size() < 4){
            continue;
        }
        auto mid = m_scratch.begin() + static_cast<long>(m_scratch.size() / 2);
        std::nth_element(m_scratch.begin(), mid, m_scratch.end());
        prom[i] = peaks[i].db - *mid;
        // Parte di una serie armonica: armonica superiore di un picco più basso
        // non molto più debole, oppure fondamentale con almeno due armoniche.
        // Un Larsen che cade per caso su un multiplo di una nota è molto più
        // forte dell'armonica attesa e non viene escluso.
        unsigned uppers = 0, evenUppers = 0;
        float strongestUpper = kSpectrumFloorDb;
        for(size_t j = 0; j < peaks.size(); ++j){
            const int order = j == i ? 0 : harmonicOrder(peaks[i].hz, peaks[j].hz);
            if(order == 0){
                continue;
            }
            // Armonica di un picco più basso: fino alla 6a basta che non sia molto
            // più forte; oltre (7a-12a) deve essere ben più debole, altrimenti
            // quasi ogni frequenza risulterebbe multiplo di qualche nota.
            if(peaks[j].hz < peaks[i].hz && peaks[i].db <= peaks[j].db + (order <= 6 ? 6.0f : -10.0f)){
                harm[i] = true;
            }
            if(peaks[j].hz > peaks[i].hz && order <= 6 && peaks[j].db <= peaks[i].db + 6.0f &&
               peaks[j].db > peaks[i].db - 30.0f){
                ++uppers;
                if(order % 2 == 0){
                    ++evenUppers;
                }
                strongestUpper = std::max(strongestUpper, peaks[j].db);
            }
        }
        // Un Larsen forte satura cassa e preamplificatori: la sinusoide si
        // squadra e compaiono armoniche, soprattutto dispari. Se il picco è il
        // più forte dello spettro e le sue "armoniche" sono solo dispari, o
        // tutte molto più deboli, è distorsione del Larsen, non una nota.
        const bool dominant = peaks[i].db >= loudest - 1.0f;
        const bool distortion = dominant && peaks[i].db >= -30.0f && (evenUppers == 0 || strongestUpper <= peaks[i].db - 15.0f);
        if(uppers >= 2 && !distortion){
            harm[i] = true;
        }
    }

    // Frequenza istantanea di ogni picco: massimo dello spettro senza media
    // entro ±2 bin, con interpolazione parabolica.
    auto instantHz = [&](double hz) {
        if(!rawDb){
            return hz;
        }
        const long k0 = std::lround(hz / binHz);
        long best = -1;
        for(long k = std::max(1L, k0 - 2); k <= std::min<long>(bins - 2, k0 + 2); ++k){
            if(best < 0 || rawDb[k] > rawDb[best]){
                best = k;
            }
        }
        if(best < 1){
            return hz;
        }
        const float a = rawDb[best - 1], b = rawDb[best], c = rawDb[best + 1];
        const float den = a - 2.0f * b + c;
        const double p = den < 0.0f ? std::clamp(0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f;
        return (static_cast<double>(best) + p) * binHz;
    };

    for(auto& t : m_tracks){
        t.matched = false;
    }
    for(size_t i = 0; i < peaks.size(); ++i){
        const double hz = peaks[i].hz;
        Track* best = nullptr;
        double bestDist = kTrackWindowOct;
        for(auto& t : m_tracks){
            const double d = std::fabs(std::log2(hz / t.hz));
            if(!t.matched && d < bestDist){
                best = &t;
                bestDist = d;
            }
        }
        if(!best){
            m_tracks.push_back(Track{});
            best = &m_tracks.back();
            best->hz = hz;
            best->firstSeen = timeSec;
            best->prominence = prom[i];
        }
        Track& t = *best;
        t.hz = 0.7 * t.hz + 0.3 * hz;
        t.db = peaks[i].db;
        t.prominence = 0.5f * t.prominence + 0.5f * prom[i];
        ++t.frames;
        // Media mobile (~0,3 s): conta il comportamento recente del picco.
        t.harmonic = t.frames == 1 ? (harm[i] ? 1.0f : 0.0f) : t.harmonic + 0.15f * ((harm[i] ? 1.0f : 0.0f) - t.harmonic);
        t.levels.push_back(Track::Sample{timeSec, peaks[i].db, instantHz(hz)});
        while(!t.levels.empty() && t.levels.front().t < timeSec - kLevelHistorySec){
            t.levels.erase(t.levels.begin());
        }
        t.lastSeen = timeSec;
        t.matched = true;
    }
    // Un picco che sparisce per più di ~0,3 s (o 3 frame) non è un Larsen in corso.
    const double gone = std::max(0.3, 3.0 * dt);
    m_tracks.erase(std::remove_if(m_tracks.begin(), m_tracks.end(),
                                  [&](const Track& t) { return timeSec - t.lastSeen > gone; }),
                   m_tracks.end());

    m_out.clear();
    const float minProm = minProminenceDb(), minAge = minAgeSec();
    for(auto& t : m_tracks){
        if(!t.matched){
            continue;
        }
        FeedbackCandidate c;
        c.hz = static_cast<float>(t.hz);
        c.db = t.db;
        c.prominenceDb = t.prominence;
        c.ageSec = static_cast<float>(timeSec - t.firstSeen);
        c.harmonicRatio = t.harmonic;
        // Deriva sull'ultimo secondo: mentre il Larsen si innesca la media
        // dello spettro sposta un po' il picco, poi resta fermo. La tolleranza
        // non scende sotto 1/3 di bin (la stima del picco in basso è più grossolana).
        // Nello stesso intervallo si sommano le discese di livello: il Larsen
        // cresce o resta fermo, le note musicali ripartono e si spengono.
        double minHz = t.hz, maxHz = t.hz;
        float fall = 0.0f, prevDb = 0.0f;
        bool havePrev = false;
        for(const auto& s : t.levels){
            if(s.t < timeSec - kDriftWindowSec){
                continue;
            }
            minHz = std::min(minHz, s.hz);
            maxHz = std::max(maxHz, s.hz);
            if(havePrev && s.db < prevDb){
                fall += prevDb - s.db;
            }
            prevDb = s.db;
            havePrev = true;
        }
        c.driftCents = static_cast<float>(1200.0 * std::log2(maxHz / minHz));
        c.fallDb = fall;
        const float driftTol = std::max(kMaxDriftCents, static_cast<float>(1200.0 * std::log2(1.0 + binHz / 3.0 / t.hz)));
        if(t.levels.size() >= 3 && t.levels.back().t - t.levels.front().t >= 0.3){
            double st = 0, sl = 0, stt = 0, stl = 0;
            const double n = static_cast<double>(t.levels.size()), t0 = t.levels.front().t;
            for(const auto& s : t.levels){
                const double x = s.t - t0;
                st += x;
                sl += s.db;
                stt += x * x;
                stl += x * s.db;
            }
            const double den = n * stt - st * st;
            if(den > 1e-12){
                c.slopeDbPerSec = static_cast<float>((n * stl - st * sl) / den);
            }
        }
        const bool promOk = c.prominenceDb >= minProm;
        const bool ageOk = c.ageSec >= minAge;
        const bool driftOk = c.driftCents <= driftTol;
        const bool slopeOk = c.slopeDbPerSec >= kMinSlopeDbPerSec;
        const bool harmOk = c.harmonicRatio < kMaxHarmonicRatio;
        const bool steadyOk = fall <= kMaxFallDb;
        // Via rapida: un picco che cresce di almeno 6 dB/s a frequenza ferma ed
        // è già ben sopra il resto è un Larsen che si sta innescando: si
        // segnala prima, senza aspettare tutto il tempo minimo.
        const bool rising = c.slopeDbPerSec >= kRiseDbPerSec && c.ageSec >= std::min(minAge, 0.6f) &&
                            c.prominenceDb >= minProm - 4.0f;
        const bool loudOk = c.db >= loudest - kMaxBelowLoudestDb && c.db > -90.0f;
        c.feedback = ((promOk && ageOk) || rising) && driftOk && slopeOk && harmOk && steadyOk && loudOk;
        // Un Larsen già riconosciuto resta tale finché c'è, fermo e forte,
        // anche se saturando si riempie di armoniche o il notch lo abbassa un po'.
        if(t.confirmed && driftOk && steadyOk && loudOk && c.slopeDbPerSec >= -6.0f && c.prominenceDb >= minProm - 6.0f){
            c.feedback = true;
        }
        // Punteggio indicativo per l'interfaccia: media dei criteri (0..1).
        const float sProm = std::clamp(c.prominenceDb / minProm, 0.0f, 1.0f);
        const float sAge = rising ? 1.0f : std::clamp(c.ageSec / minAge, 0.0f, 1.0f);
        const float sDrift = driftOk ? 1.0f : 0.0f;
        const float sSlope = slopeOk && steadyOk ? 1.0f : 0.0f;
        const float sHarm = std::clamp(1.0f - c.harmonicRatio / kMaxHarmonicRatio, 0.0f, 1.0f);
        c.score = (sProm + sAge + sDrift + sSlope + sHarm) / 5.0f;
        if(!c.feedback){
            c.score = std::min(c.score, 0.8f);
        }
        t.confirmed = c.feedback;
        m_out.push_back(c);
    }
    std::sort(m_out.begin(), m_out.end(), [](const auto& a, const auto& b) {
        if(a.score != b.score){
            return a.score > b.score;
        }
        return a.db > b.db;  // a parità, prima il più forte
    });
}

std::vector<FeedbackCandidate> FeedbackDetector::suspects() const
{
    std::vector<FeedbackCandidate> s;
    for(const auto& c : m_out){
        if(c.feedback){
            s.push_back(c);
        }
    }
    return s;
}

std::vector<FeedbackCandidate> mergeFeedbackCandidates(std::vector<FeedbackCandidate> a,
                                                       const std::vector<FeedbackCandidate>& b)
{
    for(const auto& c : b){
        if(!(c.hz > 0.0f)){
            continue;
        }
        auto same = std::find_if(a.begin(), a.end(), [&](const FeedbackCandidate& x) {
            return x.hz > 0.0f && std::fabs(std::log2(x.hz / c.hz)) < 1.0 / 12.0;
        });
        if(same == a.end()){
            a.push_back(c);
        }
        else if(c.score > same->score){
            *same = c;
        }
    }
    std::stable_sort(a.begin(), a.end(), [](const auto& x, const auto& y) { return x.score > y.score; });
    return a;
}

int applyFeedbackNotch(EqSettings& eq, float hz, float cutDb, float q, float stepDb, float maxCutDb)
{
    if(!(hz >= kSpectrumMinHz && hz <= kSpectrumMaxHz)){
        return -1;
    }
    maxCutDb = std::clamp(maxCutDb, -60.0f, 0.0f);
    for(unsigned i = kEqBandFirstNotch; i < kEqBands; ++i){
        auto& b = eq.bands[i];
        if(b.enabled && std::fabs(std::log2(b.freq / hz)) < 1.0 / 12.0){
            b.gainDb = std::max(maxCutDb, b.gainDb + std::min(0.0f, stepDb));
            return static_cast<int>(i);
        }
    }
    for(unsigned i = kEqBandFirstNotch; i < kEqBands; ++i){
        auto& b = eq.bands[i];
        if(b.enabled){
            continue;
        }
        b.freq = hz;
        b.gainDb = std::clamp(cutDb, maxCutDb, 0.0f);
        b.q = std::clamp(q, 0.1f, 40.0f);
        b.enabled = true;
        return static_cast<int>(i);
    }
    return -1;
}

void FeedbackAutoNotcher::reset()
{
    m_owned.fill(false);
    m_lastChange.fill(0.0);
}

std::vector<unsigned> FeedbackAutoNotcher::ownedBands() const
{
    std::vector<unsigned> v;
    for(unsigned i = 0; i < kEqNotches; ++i){
        if(m_owned[i]){
            v.push_back(kEqBandFirstNotch + i);
        }
    }
    return v;
}

void FeedbackAutoNotcher::clear(EqSettings& eq)
{
    for(unsigned i = 0; i < kEqNotches; ++i){
        if(m_owned[i]){
            eq.bands[kEqBandFirstNotch + i].enabled = false;
        }
    }
    reset();
}

bool FeedbackAutoNotcher::step(EqSettings& eq, const std::vector<FeedbackCandidate>& suspects,
                               const AntiLarsenSettings& s, double timeSec)
{
    // Una banda spenta o spostata a mano non è più della modalità automatica.
    for(unsigned i = 0; i < kEqNotches; ++i){
        if(m_owned[i] && !eq.bands[kEqBandFirstNotch + i].enabled){
            m_owned[i] = false;
        }
    }
    if(s.mode != AntiLarsenMode::Auto){
        return false;
    }
    const float maxCut = std::clamp(s.maxCutDb, -30.0f, -3.0f);
    bool changed = false;
    for(const auto& c : suspects){
        int near = -1;
        for(unsigned i = 0; i < kEqNotches; ++i){
            const auto& b = eq.bands[kEqBandFirstNotch + i];
            if(b.enabled && std::fabs(std::log2(b.freq / c.hz)) < 1.0 / 12.0){
                near = static_cast<int>(i);
                break;
            }
        }
        if(near >= 0){
            // Picco ancora presente sopra un notch automatico: si scende di 3 dB al secondo.
            auto& b = eq.bands[kEqBandFirstNotch + static_cast<unsigned>(near)];
            if(m_owned[static_cast<size_t>(near)] && timeSec - m_lastChange[static_cast<size_t>(near)] >= 1.0 &&
               b.gainDb > maxCut){
                b.gainDb = std::max(maxCut, b.gainDb - 3.0f);
                m_lastChange[static_cast<size_t>(near)] = timeSec;
                changed = true;
            }
            continue;  // un notch dell'utente non viene toccato
        }
        unsigned ownedCount = 0;
        for(bool o : m_owned){
            ownedCount += o ? 1u : 0u;
        }
        if(ownedCount >= std::clamp(s.maxAutoFilters, 1u, kEqNotches)){
            continue;
        }
        const int idx = applyFeedbackNotch(eq, c.hz, std::max(maxCut, kSuggestedNotchCutDb), kSuggestedNotchQ, 0.0f, maxCut);
        if(idx < 0){
            continue;
        }
        m_owned[static_cast<size_t>(idx) - kEqBandFirstNotch] = true;
        m_lastChange[static_cast<size_t>(idx) - kEqBandFirstNotch] = timeSec;
        changed = true;
    }
    return changed;
}

}  // namespace zl8

// ===========================================================================
// FASE 8 - Click
// ===========================================================================
namespace zl8 {

void ClickGenerator::prepare(unsigned sampleRate)
{
    m_sampleRate = std::max(8000u, sampleRate);
    m_freePos = 0;
    m_wasEnabled = false;
    m_burst = -1;
    m_phase = 0;
    ClickSettings s;
    if(m_in.read(s)){
        m_cur = s;
    }
}

void ClickGenerator::setSettings(const ClickSettings& s)
{
    m_in.write(s);
}

void ClickGenerator::render(float* out, unsigned frames, const int64_t* positions, bool beforeStart) noexcept
{
    ClickSettings fresh;
    if(m_in.read(fresh)){
        m_cur = fresh;
    }
    std::memset(out, 0, sizeof(float) * frames);
    if(!m_cur.enabled){
        m_wasEnabled = false;
        m_burst = -1;
        m_beat.store(-1, std::memory_order_relaxed);
        return;
    }
    if(!m_wasEnabled){
        m_freePos = 0;  // il click libero riparte dal primo battito
    }
    m_wasEnabled = true;
    const double sr = m_sampleRate;
    const double spb = 60.0 * sr / std::clamp(m_cur.bpm, 30.0f, 300.0f);  // campioni per battito
    const double offset = m_cur.followPlayer ? static_cast<double>(m_cur.offsetSec) * sr : 0.0;
    const unsigned bpb = std::clamp(m_cur.beatsPerBar, 1u, 12u);
    const float level = dbToGain(m_cur.levelDb);
    const int burstLen = static_cast<int>(0.04 * sr);
    const double decay = 1.0 / (0.008 * sr);
    const int64_t stopped = beforeStart ? kSilent : -1;
    auto running = [&](int64_t p) { return beforeStart ? p != kSilent : p >= 0; };
    for(unsigned i = 0; i < frames; ++i){
        int64_t p = stopped;
        if(m_cur.followPlayer){
            p = positions ? positions[i] : stopped;
        }
        else{
            p = m_freePos++;
        }
        if(running(p)){
            const double kf = (static_cast<double>(p) - offset) / spb;
            const auto k = static_cast<int64_t>(std::llround(kf));
            if((beforeStart || k >= 0) && static_cast<int64_t>(std::llround(offset + static_cast<double>(k) * spb)) == p){
                const int64_t n = bpb;
                const auto beat = static_cast<int>((k % n + n) % n);  // anche per i battiti prima dell'inizio
                m_burst = 0;
                m_burstAccent = m_cur.accent && beat == 0;
                m_beat.store(beat, std::memory_order_relaxed);
            }
        }
        if(m_burst >= 0){
            const double f = m_burstAccent ? 1600.0 : 1000.0;
            const double a = (m_burstAccent ? 1.0 : 0.6) * level * std::exp(-m_burst * decay);
            // Coseno: il click è già pieno sul campione del battito.
            out[i] = static_cast<float>(a * std::cos(2.0 * 3.14159265358979323846 * f * m_burst / sr));
            if(++m_burst >= burstLen){
                m_burst = -1;
            }
        }
    }
    if(m_cur.followPlayer && positions && frames && !running(positions[frames - 1]) && !running(positions[0])){
        m_beat.store(-1, std::memory_order_relaxed);
    }
}

// ---------------------------------------------------------------------------
// Spettrogramma del secondo monitor
// ---------------------------------------------------------------------------
void spectrogramRow(const std::vector<float>& db, unsigned sampleRate, unsigned fftSize, unsigned columns,
                    float minDb, float maxDb, std::vector<float>& out)
{
    out.assign(columns, 0.0f);
    if(columns == 0 || db.size() < 2 || sampleRate == 0 || fftSize == 0 || !(maxDb > minDb)){
        return;
    }
    const float binHz = static_cast<float>(sampleRate) / static_cast<float>(fftSize);
    const float span = std::log10(kSpectrumMaxHz / kSpectrumMinHz);
    const int last = static_cast<int>(db.size()) - 1;
    const float range = maxDb - minDb;
    for(unsigned c = 0; c < columns; ++c){
        const float f0 = kSpectrumMinHz * std::pow(10.0f, span * static_cast<float>(c) / static_cast<float>(columns));
        const float f1 = kSpectrumMinHz * std::pow(10.0f, span * static_cast<float>(c + 1) / static_cast<float>(columns));
        const float b0 = f0 / binHz, b1 = f1 / binHz;
        float v;
        if(b1 - b0 < 1.0f){
            const float b = 0.5f * (b0 + b1);
            const int k = std::clamp(static_cast<int>(b), 0, last - 1);
            const float t = std::clamp(b - static_cast<float>(k), 0.0f, 1.0f);
            v = db[static_cast<size_t>(k)] + (db[static_cast<size_t>(k + 1)] - db[static_cast<size_t>(k)]) * t;
        }
        else{
            const int k0 = std::clamp(static_cast<int>(std::ceil(b0)), 0, last);
            const int k1 = std::clamp(static_cast<int>(b1), k0, last);
            v = db[static_cast<size_t>(k0)];
            for(int k = k0 + 1; k <= k1; ++k){
                v = std::max(v, db[static_cast<size_t>(k)]);
            }
        }
        out[c] = std::isfinite(v) ? std::clamp((v - minDb) / range, 0.0f, 1.0f) : 0.0f;
    }
}

void heatColor(float v, unsigned char& r, unsigned char& g, unsigned char& b)
{
    /**
     * @brief Punto della scala di colori.
     */
    typedef struct Stop
    {
        float t, r, g, b;
    } Stop;
    static constexpr Stop stops[] = {
        {0.00f, 0, 0, 0},
        {0.18f, 10, 20, 90},
        {0.38f, 110, 30, 140},
        {0.58f, 210, 40, 50},
        {0.76f, 245, 130, 20},
        {0.90f, 250, 220, 60},
        {1.00f, 255, 255, 255},
    };
    if(!std::isfinite(v)){
        v = 0.0f;
    }
    v = std::clamp(v, 0.0f, 1.0f);
    size_t i = 1;
    while(i + 1 < std::size(stops) && v > stops[i].t){
        ++i;
    }
    const Stop& a = stops[i - 1];
    const Stop& z = stops[i];
    const float t = (v - a.t) / (z.t - a.t);
    r = static_cast<unsigned char>(std::lround(a.r + (z.r - a.r) * t));
    g = static_cast<unsigned char>(std::lround(a.g + (z.g - a.g) * t));
    b = static_cast<unsigned char>(std::lround(a.b + (z.b - a.b) * t));
}

}  // namespace zl8
