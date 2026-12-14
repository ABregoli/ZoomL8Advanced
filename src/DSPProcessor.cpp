// ZOOM L-8 ADVANCED - DSPProcessor.cpp
//
// Fase 4: FFT (KissFFT) con finestra di Hann, analizzatore di spettro
//         multi-sorgente con thread dedicato, media temporale, peak hold e
//         frequenze dominanti.
// Fase 5: filtri biquad (RBJ), EQ parametrico dei bus monitor.
// Fase 6: rilevamento feedback e notch (non ancora implementato).
//
// Nessuna funzione di questo file viene chiamata dal callback audio, a parte
// SpectrumAnalyzer::push() e i processori EQ, che non allocano e non bloccano.
#include "AudioApp.h"

#include <kiss_fftr.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace zl8 {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr size_t kAnalyzerRing = 65536;   // ~1,3 s a 48 kHz per sorgente
} // namespace

// ---------------------------------------------------------------------------
// SpectrumCore
// ---------------------------------------------------------------------------
struct SpectrumCore::Fft {
    kiss_fftr_cfg cfg = nullptr;
    std::vector<kiss_fft_cpx> out;
    ~Fft() { if (cfg) kiss_fftr_free(cfg); }
};

SpectrumCore::SpectrumCore() = default;
SpectrumCore::~SpectrumCore() = default;

void SpectrumCore::prepare(unsigned fftSize) {
    if (fftSize < 16) fftSize = 16;
    fftSize &= ~1u; // kiss_fftr richiede una lunghezza pari
    if (fftSize == n_ && fft_) return;
    auto f = std::make_unique<Fft>();
    f->cfg = kiss_fftr_alloc(static_cast<int>(fftSize), 0, nullptr, nullptr);
    f->out.resize(fftSize / 2 + 1);
    fft_ = std::move(f);
    n_ = fftSize;
    window_.resize(n_);
    buf_.resize(n_);
    double sum = 0;
    for (unsigned i = 0; i < n_; ++i) {
        // Hann periodica: somma esatta n/2, guadagno coerente 0,5.
        window_[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * kPi * i / n_));
        sum += window_[i];
    }
    // Ampiezza di una sinusoide = 2|X| / somma(finestra); potenza = ampiezza^2.
    const double a = 2.0 / sum;
    norm_ = static_cast<float>(a * a);
}

void SpectrumCore::compute(const float* in, float* outPower) noexcept {
    if (!fft_ || !fft_->cfg) return;
    for (unsigned i = 0; i < n_; ++i) buf_[i] = in[i] * window_[i];
    kiss_fftr(fft_->cfg, buf_.data(), fft_->out.data());
    const unsigned nb = bins();
    for (unsigned k = 0; k < nb; ++k) {
        const float re = fft_->out[k].r, im = fft_->out[k].i;
        outPower[k] = (re * re + im * im) * norm_;
    }
    // DC e Nyquist non hanno la componente speculare.
    outPower[0] *= 0.25f;
    outPower[nb - 1] *= 0.25f;
}

std::vector<SpectrumPeak> findSpectrumPeaks(const float* db, unsigned bins, unsigned fftSize,
                                            unsigned sampleRate, unsigned maxPeaks, float minDb) {
    std::vector<SpectrumPeak> found;
    if (!db || bins < 8 || fftSize == 0 || sampleRate == 0 || maxPeaks == 0) return found;
    const double binHz = static_cast<double>(sampleRate) / fftSize;
    const unsigned kMin = std::max(2u, static_cast<unsigned>(std::ceil(kSpectrumMinHz / binHz)));
    const unsigned kMax = std::min(bins - 3, static_cast<unsigned>(kSpectrumMaxHz / binHz));
    for (unsigned k = kMin; k <= kMax; ++k) {
        const float b = db[k];
        if (b <= minDb) continue;
        if (!(b > db[k - 1] && b >= db[k + 1] && b >= db[k - 2] && b >= db[k + 2])) continue;
        const float a = db[k - 1], c = db[k + 1];
        const float den = a - 2.0f * b + c;
        float p = 0.0f;
        if (den < 0.0f) p = std::clamp(0.5f * (a - c) / den, -0.5f, 0.5f);
        SpectrumPeak pk;
        pk.hz = static_cast<float>((k + p) * binHz);
        pk.db = b - 0.25f * (a - c) * p;
        if (pk.hz < kSpectrumMinHz || pk.hz > kSpectrumMaxHz) continue;
        found.push_back(pk);
    }
    std::sort(found.begin(), found.end(), [](const SpectrumPeak& x, const SpectrumPeak& y) { return x.db > y.db; });
    std::vector<SpectrumPeak> out;
    const float semitone = 1.0f / 12.0f;
    for (const auto& p : found) {
        bool close = false;
        for (const auto& q : out)
            if (std::fabs(std::log2(p.hz / q.hz)) < semitone) { close = true; break; }
        if (close) continue;
        out.push_back(p);
        if (out.size() >= maxPeaks) break;
    }
    return out;
}

// ---------------------------------------------------------------------------
// SpectrumAnalyzer
// ---------------------------------------------------------------------------
struct SpectrumAnalyzer::Source {
    explicit Source(size_t cap) : ring(cap) {}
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

    void reset(unsigned n) {
        hist.assign(n, 0.0f);
        histPos = 0;
        pending = 0;
        avg.assign(n / 2 + 1, 0.0f);
        hold.assign(n / 2 + 1, kSpectrumFloorDb);
        holdAge.assign(n / 2 + 1, 0.0f);
        haveAvg = false;
    }
    void append(const float* x, unsigned n) {
        const unsigned size = static_cast<unsigned>(hist.size());
        for (unsigned i = 0; i < n; ++i) {
            hist[histPos] = x[i];
            if (++histPos == size) histPos = 0;
        }
    }
};

SpectrumAnalyzer::SpectrumAnalyzer() {
    for (auto& e : enabled_) e.store(false);
    for (auto& r : resetHold_) r.store(false);
    frames_.resize(kAnalyzerSources);
}

SpectrumAnalyzer::~SpectrumAnalyzer() { stopThread(); }

void SpectrumAnalyzer::prepare(unsigned sampleRate, unsigned inputs) {
    std::lock_guard<std::mutex> lk(work_);
    sampleRate_ = sampleRate ? sampleRate : 48000;
    inputs = std::min(inputs, kMonitorSourceBase);
    src_.clear();
    src_.resize(kAnalyzerSources);
    // Code solo per gli ingressi presenti e per i bus monitor.
    for (unsigned i = 0; i < kAnalyzerSources; ++i)
        if (i < inputs || i >= kMonitorSourceBase) src_[i] = std::make_unique<Source>(kAnalyzerRing);
    configureLocked();
}

void SpectrumAnalyzer::configureLocked() {
    active_ = settings_;
    const unsigned n = active_.fftSize;
    core_.prepare(n);
    scratch_.assign(std::max(n, 4096u), 0.0f);
    ordered_.assign(n, 0.0f);
    power_.assign(n / 2 + 1, 0.0f);
    for (auto& s : src_) {
        if (!s) continue;
        s->reset(n);
        s->published = false;
    }
    std::lock_guard<std::mutex> lr(results_);
    for (auto& f : frames_) f.valid = false;
}

void SpectrumAnalyzer::push(unsigned source, const float* data, unsigned frames) noexcept {
    if (!wants(source) || source >= src_.size() || !src_[source]) return;
    src_[source]->ring.push(data, frames); // se la coda è piena i campioni in più si perdono
}

void SpectrumAnalyzer::setEnabled(unsigned source, bool on) {
    if (source < kAnalyzerSources) enabled_[source].store(on, std::memory_order_relaxed);
}

void SpectrumAnalyzer::setSettings(const AnalyzerSettings& s) {
    std::lock_guard<std::mutex> lk(work_);
    AnalyzerSettings v = s;
    if (std::find(std::begin(kFftSizes), std::end(kFftSizes), v.fftSize) == std::end(kFftSizes)) v.fftSize = 4096;
    v.averagingMs = std::clamp(v.averagingMs, 0.0f, 5000.0f);
    v.peakHoldSec = std::clamp(v.peakHoldSec, 0.0f, 60.0f);
    settings_ = v;
    settingsDirty_.store(true);
}

AnalyzerSettings SpectrumAnalyzer::settings() const {
    std::lock_guard<std::mutex> lk(work_);
    return settings_;
}

void SpectrumAnalyzer::resetPeakHold(unsigned source) {
    if (source >= kAnalyzerSources) {
        for (auto& r : resetHold_) r.store(true);
    } else {
        resetHold_[source].store(true);
    }
}

bool SpectrumAnalyzer::read(unsigned source, SpectrumFrame& out) const {
    if (source >= kAnalyzerSources) return false;
    std::lock_guard<std::mutex> lk(results_);
    const auto& f = frames_[source];
    if (!f.valid) return false;
    out = f;
    return true;
}

unsigned SpectrumAnalyzer::analyzeNow() {
    std::lock_guard<std::mutex> lk(work_);
    if (settingsDirty_.exchange(false)) {
        // Solo la media e la tenuta possono cambiare senza azzerare lo storico.
        if (settings_.fftSize != active_.fftSize) {
            configureLocked();
        } else {
            active_ = settings_;
        }
    }
    const unsigned n = active_.fftSize;
    if (n == 0 || src_.empty()) return 0;
    const unsigned hop = std::min(n, std::max(256u, sampleRate_ / 30));
    const float hopSec = static_cast<float>(hop) / static_cast<float>(sampleRate_);
    const float tau = active_.averagingMs / 1000.0f;
    const float alpha = tau > 0.0f ? 1.0f - std::exp(-hopSec / tau) : 1.0f;
    const unsigned nb = n / 2 + 1;
    unsigned computed = 0;

    for (unsigned si = 0; si < src_.size(); ++si) {
        if (!src_[si]) continue;
        Source& s = *src_[si];
        if (!enabled_[si].load(std::memory_order_relaxed)) {
            while (s.ring.pop(scratch_.data(), scratch_.size()) > 0) {}
            if (s.published) {
                s.reset(n);
                s.published = false;
                std::lock_guard<std::mutex> lr(results_);
                frames_[si].valid = false;
            }
            continue;
        }
        // Se il thread è rimasto indietro, salta all'ultima finestra utile
        // invece di calcolare decine di spettri vecchi.
        const size_t avail = s.ring.readAvailable();
        if (avail > 2u * n) {
            size_t skip = avail - n;
            while (skip > 0) {
                const size_t got = s.ring.pop(scratch_.data(), std::min(skip, scratch_.size()));
                if (got == 0) break;
                s.append(scratch_.data(), static_cast<unsigned>(got));
                skip -= got;
            }
            s.pending = 0;
        }
        bool updated = false;
        for (;;) {
            const unsigned need = hop - s.pending;
            const size_t got = s.ring.pop(scratch_.data(), std::min<size_t>(need, scratch_.size()));
            if (got == 0) break;
            s.append(scratch_.data(), static_cast<unsigned>(got));
            s.pending += static_cast<unsigned>(got);
            if (s.pending < hop) continue;
            s.pending = 0;

            // Storico in ordine cronologico, poi FFT.
            const unsigned first = n - s.histPos;
            std::copy(s.hist.begin() + s.histPos, s.hist.end(), ordered_.begin());
            std::copy(s.hist.begin(), s.hist.begin() + s.histPos, ordered_.begin() + first);
            core_.compute(ordered_.data(), power_.data());

            const bool reset = resetHold_[si].exchange(false);
            for (unsigned k = 0; k < nb; ++k) {
                const float p = power_[k];
                if (!s.haveAvg) s.avg[k] = p;
                else s.avg[k] += alpha * (p - s.avg[k]);
                const float d = powerToDb(p);
                if (reset || d >= s.hold[k]) {
                    s.hold[k] = d;
                    s.holdAge[k] = 0.0f;
                } else {
                    s.holdAge[k] += hopSec;
                    if (active_.peakHoldSec > 0.0f && s.holdAge[k] > active_.peakHoldSec)
                        s.hold[k] = std::max(d, s.hold[k] - 20.0f * hopSec); // discesa 20 dB/s
                }
            }
            s.haveAvg = true;
            ++s.serial;
            ++computed;
            updated = true;
        }
        if (!updated) continue;

        std::vector<float> avgDb(nb);
        for (unsigned k = 0; k < nb; ++k) avgDb[k] = powerToDb(s.avg[k]);
        auto peaks = findSpectrumPeaks(avgDb.data(), nb, n, sampleRate_, 5, -80.0f);
        std::lock_guard<std::mutex> lr(results_);
        auto& f = frames_[si];
        f.valid = true;
        f.sampleRate = sampleRate_;
        f.fftSize = n;
        f.serial = s.serial;
        f.avgDb.swap(avgDb);
        f.holdDb.assign(s.hold.begin(), s.hold.end());
        f.peaks = std::move(peaks);
        s.published = true;
    }
    return computed;
}

void SpectrumAnalyzer::startThread() {
    if (thread_.joinable()) return;
    {
        std::lock_guard<std::mutex> lk(wakeMutex_);
        stop_ = false;
    }
    thread_ = std::thread([this] {
        std::unique_lock<std::mutex> lk(wakeMutex_);
        while (!stop_) {
            lk.unlock();
            analyzeNow();
            lk.lock();
            wake_.wait_for(lk, std::chrono::milliseconds(15), [this] { return stop_; });
        }
    });
}

void SpectrumAnalyzer::stopThread() {
    {
        std::lock_guard<std::mutex> lk(wakeMutex_);
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) thread_.join();
}

} // namespace zl8
