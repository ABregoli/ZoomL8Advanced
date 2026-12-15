// ZOOM L-8 ADVANCED - RecordingEngine.cpp
// Fase 7: registrazione WAV multitraccia.
//
// Il callback audio (capture) copia i campioni di tutte le tracce in una sola
// coda lock-free, interlacciati campione per campione: così un blocco entra o
// viene scartato per tutte le tracce insieme e la sincronizzazione è garantita
// per costruzione. Il thread di scrittura separa le tracce, converte nel
// formato scelto e scrive con dr_wav. Il callback non alloca, non blocca e non
// tocca il disco.
#include "AudioApp.h"

#include <dr_wav.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>

namespace zl8 {

namespace fs = std::filesystem;
using json = nlohmann::json;

const char* sampleFormatName(SampleFormat f) {
    switch (f) {
    case SampleFormat::Pcm16: return "pcm16";
    case SampleFormat::Pcm32: return "pcm32";
    case SampleFormat::Float32: return "float32";
    default: return "pcm24";
    }
}

bool sampleFormatFromName(std::string_view name, SampleFormat& out) {
    for (auto f : {SampleFormat::Pcm16, SampleFormat::Pcm24, SampleFormat::Pcm32, SampleFormat::Float32})
        if (name == sampleFormatName(f)) {
            out = f;
            return true;
        }
    return false;
}

unsigned sampleFormatBits(SampleFormat f) {
    return f == SampleFormat::Pcm16 ? 16u : f == SampleFormat::Pcm24 ? 24u : 32u;
}

namespace {

// Nome UTF-8 -> path (C++20: u8path è deprecato).
fs::path utf8Path(const std::string& s) {
    return fs::path(std::u8string(s.begin(), s.end()));
}

// Conversione float -> PCM little endian con saturazione (nessun dither:
// i campioni registrati restano confrontabili esattamente nei test).
void convert(const float* in, size_t n, SampleFormat f, uint8_t* out) {
    switch (f) {
    case SampleFormat::Float32:
        std::memcpy(out, in, n * sizeof(float));
        break;
    case SampleFormat::Pcm16:
        for (size_t i = 0; i < n; ++i) {
            const auto v = static_cast<int32_t>(std::lrint(std::clamp(in[i], -1.0f, 1.0f) * 32767.0f));
            out[2 * i] = static_cast<uint8_t>(v & 0xFF);
            out[2 * i + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
        }
        break;
    case SampleFormat::Pcm24:
        for (size_t i = 0; i < n; ++i) {
            const auto v = static_cast<int32_t>(std::lrint(std::clamp(in[i], -1.0f, 1.0f) * 8388607.0f));
            out[3 * i] = static_cast<uint8_t>(v & 0xFF);
            out[3 * i + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
            out[3 * i + 2] = static_cast<uint8_t>((v >> 16) & 0xFF);
        }
        break;
    case SampleFormat::Pcm32:
        for (size_t i = 0; i < n; ++i) {
            const double d = std::clamp(static_cast<double>(in[i]), -1.0, 1.0) * 2147483647.0;
            const auto v = static_cast<int32_t>(std::llrint(d));
            const auto u = static_cast<uint32_t>(v);
            out[4 * i] = static_cast<uint8_t>(u & 0xFF);
            out[4 * i + 1] = static_cast<uint8_t>((u >> 8) & 0xFF);
            out[4 * i + 2] = static_cast<uint8_t>((u >> 16) & 0xFF);
            out[4 * i + 3] = static_cast<uint8_t>((u >> 24) & 0xFF);
        }
        break;
    }
}

std::string fileSafe(std::string_view s) {
    std::string out;
    for (char c : s) {
        const auto u = static_cast<unsigned char>(c);
        out += (u < 32 || std::strchr("<>:\"/\\|?*", c)) ? '_' : c;
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// Recorder
// ---------------------------------------------------------------------------
struct Recorder::Impl {
    struct Channel {
        TapKind kind;
        unsigned index;
        unsigned side;  // 0 = L/mono, 1 = R
    };
    struct Track {
        drwav wav{};
        bool open = false;
        unsigned channels = 1;
        uint64_t dataBytes = 0;
        fs::path path;
    };
    // Limite dei WAV classici (dimensioni a 32 bit), con margine per l'intestazione.
    static constexpr uint64_t kWavLimit = 0xFFFFFFFFull - (1u << 20);

    // Stato condiviso con il callback.
    std::atomic<int> state{0};       // 0 idle, 1 recording, 2 paused, 3 error (cattura ferma)
    std::atomic<bool> capturing{false};
    std::atomic<bool> busy{false};
    std::atomic<uint64_t> dropped{0};
    std::atomic<uint64_t> written{0};
    std::atomic<uint64_t> bytes{0};

    // Preparati da start() prima di abilitare la cattura.
    std::vector<Channel> channels;
    std::unique_ptr<SpscRing<float>> ring;
    std::vector<float> interleave;  // kMaxBlock x canali (thread audio)
    std::vector<const float*> ptrs; // un puntatore per canale (thread audio)
    std::vector<float> zeros;       // sorgente mancante

    // Thread di scrittura.
    bool writeFailed = false;        // thread di scrittura (poi GUI dopo join)
    std::deque<Track> tracks;        // deque: drwav non viene mai spostato
    std::vector<float> popBuf, trackBuf;
    std::vector<uint8_t> convBuf;
    SampleFormat format = SampleFormat::Pcm24;
    unsigned sampleRate = 0;
    std::thread writer;
    std::mutex wakeMutex;
    std::condition_variable wake;
    bool stopWriter = false;
    mutable std::mutex errMutex;
    std::string error;

    void writerLoop();
    bool drain();  // false se la scrittura fallisce
    void closeAll();
};

Recorder::Recorder() : impl_(std::make_unique<Impl>()) {}

Recorder::~Recorder() {
    if (impl_->writer.joinable()) stop();
}

bool Recorder::active() const {
    const int s = impl_->state.load(std::memory_order_acquire);
    return s == 1 || s == 2;
}

bool Recorder::start(const fs::path& audioDir, const std::vector<RecordSource>& sources, unsigned sampleRate,
                     SampleFormat format, std::string& error) {
    auto& m = *impl_;
    if (m.writer.joinable()) {
        error = "registrazione già in corso";
        return false;
    }
    if (sources.empty()) {
        error = "nessuna traccia da registrare";
        return false;
    }
    if (sampleRate < 8000 || sampleRate > 384000) {
        error = "frequenza di campionamento non valida";
        return false;
    }
    std::error_code ec;
    fs::create_directories(audioDir, ec);
    m.channels.clear();
    m.tracks.clear();
    m.format = format;
    m.sampleRate = sampleRate;
    m.dropped = 0;
    m.written = 0;
    m.writeFailed = false;
    m.bytes = 0;
    {
        std::lock_guard<std::mutex> lk(m.errMutex);
        m.error.clear();
    }

    // Un file per sorgente: "NN_Nome.wav".
    unsigned n = 0;
    for (const auto& s : sources) {
        const unsigned ch = std::clamp(s.channels, 1u, 2u);
        for (unsigned side = 0; side < ch; ++side) m.channels.push_back({s.kind, s.index, side});
        // drwav va inizializzato nella sua posizione finale (niente copie dopo).
        m.tracks.emplace_back();
        Impl::Track& t = m.tracks.back();
        t.channels = ch;
        char num[8];
        std::snprintf(num, sizeof num, "%02u_", ++n);
        std::string base = fileSafe(s.name);
        if (base.empty()) base = "Traccia";
        t.path = audioDir / utf8Path(std::string(num) + base + ".wav");
        drwav_data_format df{};
        df.container = drwav_container_riff;
        df.format = format == SampleFormat::Float32 ? DR_WAVE_FORMAT_IEEE_FLOAT : DR_WAVE_FORMAT_PCM;
        df.channels = ch;
        df.sampleRate = sampleRate;
        df.bitsPerSample = sampleFormatBits(format);
#ifdef _WIN32
        const bool ok = drwav_init_file_write_w(&t.wav, t.path.wstring().c_str(), &df, nullptr);
#else
        const bool ok = drwav_init_file_write(&t.wav, t.path.string().c_str(), &df, nullptr);
#endif
        if (!ok) {
            error = "impossibile creare " + t.path.string();
            m.tracks.pop_back();
            m.closeAll();
            for (auto& tr : m.tracks) fs::remove(tr.path, ec);
            m.tracks.clear();
            return false;
        }
        t.open = true;
    }

    const size_t nCh = m.channels.size();
    try {
        m.ring = std::make_unique<SpscRing<float>>(
            static_cast<size_t>(kQueueSeconds * sampleRate) * nCh);
        m.interleave.assign(static_cast<size_t>(kMaxBlock) * nCh, 0.0f);
        m.ptrs.assign(nCh, nullptr);
        m.zeros.assign(kMaxBlock, 0.0f);
        m.popBuf.assign(static_cast<size_t>(sampleRate / 10 + 1) * nCh, 0.0f);
        m.trackBuf.assign(static_cast<size_t>(sampleRate / 10 + 1) * 2, 0.0f);
        m.convBuf.assign(m.trackBuf.size() * 4, 0);
    } catch (const std::exception& e) {
        error = std::string("memoria insufficiente per la coda di registrazione: ") + e.what();
        m.closeAll();
        return false;
    }

    m.stopWriter = false;
    m.writer = std::thread([this] { impl_->writerLoop(); });
    // Da qui il callback cattura (dal buffer successivo, uguale per tutte le tracce).
    m.state.store(1, std::memory_order_release);
    return true;
}

void Recorder::setPaused(bool paused) {
    int expected = paused ? 1 : 2;
    impl_->state.compare_exchange_strong(expected, paused ? 2 : 1);
}

void Recorder::capture(const RecordTaps& taps, unsigned frames) noexcept {
    auto& m = *impl_;
    // busy prima del controllo di stato: stop() aspetta che torni false.
    m.busy.store(true, std::memory_order_seq_cst);
    if (m.state.load(std::memory_order_seq_cst) != 1 || !m.ring) {
        m.busy.store(false, std::memory_order_release);
        return;
    }
    const size_t nCh = m.channels.size();
    unsigned done = 0;
    while (done < frames) {
        const unsigned n = std::min(frames - done, kMaxBlock);
        for (size_t c = 0; c < nCh; ++c) {
            const auto& ch = m.channels[c];
            const float* p = nullptr;
            switch (ch.kind) {
            case TapKind::Input:
                if (taps.inputs && ch.index < taps.inputCount) p = taps.inputs[ch.index];
                break;
            case TapKind::Master:
                p = ch.side ? taps.masterR : taps.masterL;
                break;
            case TapKind::Monitor:
                if (ch.index < kMonitorBuses) p = ch.side ? taps.monitorR[ch.index] : taps.monitorL[ch.index];
                break;
            case TapKind::Virtual:
                if (taps.virtuals && ch.index + ch.side < taps.virtualCount) p = taps.virtuals[ch.index + ch.side];
                break;
            }
            m.ptrs[c] = p ? p + done : m.zeros.data();
        }
        float* dst = m.interleave.data();
        for (unsigned i = 0; i < n; ++i)
            for (size_t c = 0; c < nCh; ++c) *dst++ = m.ptrs[c][i];
        const size_t count = static_cast<size_t>(n) * nCh;
        if (m.ring->writeAvailable() >= count) m.ring->push(m.interleave.data(), count);
        else m.dropped.fetch_add(n, std::memory_order_relaxed);  // tutte le tracce insieme
        done += n;
    }
    // Nessuna notifica al thread di scrittura (potrebbe entrare nel kernel):
    // il thread svuota la coda da solo ogni 50 ms.
    m.busy.store(false, std::memory_order_release);
}

bool Recorder::Impl::drain() {
    const size_t nCh = channels.size();
    if (!ring || nCh == 0) return true;
    bool ok = !writeFailed;  // dopo un errore la coda viene solo svuotata
    for (;;) {
        const size_t avail = ring->readAvailable() / nCh * nCh;
        if (avail == 0) break;
        const size_t want = std::min(avail, popBuf.size() / nCh * nCh);
        const size_t got = ring->pop(popBuf.data(), want);
        const size_t frames = got / nCh;
        size_t col = 0;
        for (auto& t : tracks) {
            for (size_t i = 0; i < frames; ++i)
                for (unsigned s = 0; s < t.channels; ++s) trackBuf[i * t.channels + s] = popBuf[i * nCh + col + s];
            col += t.channels;
            if (!t.open || !ok) continue;
            const size_t samples = frames * t.channels;
            const uint64_t nBytes = static_cast<uint64_t>(samples) * sampleFormatBits(format) / 8;
            if (t.dataBytes + nBytes > kWavLimit) {
                ok = false;
                writeFailed = true;
                std::lock_guard<std::mutex> lk(errMutex);
                error = "raggiunto il limite di 4 GB del formato WAV su " + t.path.filename().string();
                continue;
            }
            convert(trackBuf.data(), samples, format, convBuf.data());
            const auto w = drwav_write_pcm_frames(&t.wav, frames, convBuf.data());
            if (w != frames) {
                ok = false;
                writeFailed = true;
                std::lock_guard<std::mutex> lk(errMutex);
                error = "errore di scrittura su " + t.path.string() + " (disco pieno?)";
            } else {
                t.dataBytes += nBytes;
                bytes.fetch_add(nBytes, std::memory_order_relaxed);
            }
        }
        if (ok) written.fetch_add(frames, std::memory_order_relaxed);
    }
    return ok;
}

void Recorder::Impl::writerLoop() {
    for (;;) {
        {
            std::unique_lock<std::mutex> lk(wakeMutex);
            wake.wait_for(lk, std::chrono::milliseconds(50), [this] { return stopWriter; });
        }
        if (!drain()) {
            // Errore di scrittura: la cattura si ferma, i file restano validi fin qui.
            state.store(3, std::memory_order_release);
        }
        std::lock_guard<std::mutex> lk(wakeMutex);
        if (stopWriter) break;
    }
}

void Recorder::Impl::closeAll() {
    for (auto& t : tracks)
        if (t.open) {
            drwav_uninit(&t.wav);  // aggiorna le dimensioni nell'intestazione
            t.open = false;
        }
}

Recorder::Status Recorder::stop() {
    auto& m = *impl_;
    if (!m.writer.joinable()) return status();
    const bool failed = m.state.load() == 3;
    // Nessun nuovo blocco dal prossimo buffer; si aspetta un'eventuale cattura in corso.
    m.state.store(0, std::memory_order_seq_cst);
    while (m.busy.load(std::memory_order_seq_cst)) std::this_thread::yield();
    {
        std::lock_guard<std::mutex> lk(m.wakeMutex);
        m.stopWriter = true;
    }
    m.wake.notify_all();
    m.writer.join();
    if (!failed && !m.drain()) m.state.store(3);  // ultimo svuotamento (thread GUI)
    m.closeAll();
    Status st = status();
    if (m.state.load() == 3) st.state = State::Error;
    m.state.store(0);
    m.ring.reset();
    return st;
}

Recorder::Status Recorder::status() const {
    const auto& m = *impl_;
    Status s;
    switch (m.state.load(std::memory_order_acquire)) {
    case 1: s.state = State::Recording; break;
    case 2: s.state = State::Paused; break;
    case 3: s.state = State::Error; break;
    default: s.state = State::Idle; break;
    }
    s.frames = m.written.load(std::memory_order_relaxed);
    s.droppedFrames = m.dropped.load(std::memory_order_relaxed);
    s.bytesWritten = m.bytes.load(std::memory_order_relaxed);
    s.sampleRate = m.sampleRate;
    s.tracks = static_cast<unsigned>(m.tracks.size());
    std::lock_guard<std::mutex> lk(m.errMutex);
    s.error = m.error;
    return s;
}

std::vector<fs::path> Recorder::files() const {
    std::vector<fs::path> v;
    for (const auto& t : impl_->tracks) v.push_back(t.path);
    return v;
}

// ---------------------------------------------------------------------------
// Sessioni
// ---------------------------------------------------------------------------
std::string sanitizeSessionName(std::string_view name) {
    std::string s = fileSafe(name);
    if (s == "." || s == "..") s.clear();
    // Nomi riservati di Windows.
    std::string up;
    for (char c : s) up += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (const char* r : {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "LPT1", "LPT2"})
        if (up == r) s += "_";
    if (s.size() > 100) s.resize(100);
    return s;
}

namespace {
std::tm localNow() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tm;
}
} // namespace

std::string defaultSessionName() {
    const std::tm tm = localNow();
    char b[64];
    std::strftime(b, sizeof b, "Sessione_%Y-%m-%d_%H-%M-%S", &tm);
    return b;
}

std::string localTimeIso() {
    const std::tm tm = localNow();
    char b[64];
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", &tm);
    return b;
}

bool createSessionFolders(const fs::path& root, const std::string& name, fs::path& sessionDir, std::string& error) {
    std::string base = sanitizeSessionName(name);
    if (base.empty()) base = defaultSessionName();
    std::error_code ec;
    fs::create_directories(root, ec);
    if (ec) {
        error = "impossibile creare " + root.string() + ": " + ec.message();
        return false;
    }
    for (int k = 1; k < 1000; ++k) {
        const fs::path dir = root / utf8Path(k == 1 ? base : base + "_" + std::to_string(k));
        // create_directory restituisce false se esiste già: mai riusare una sessione.
        if (!fs::create_directory(dir, ec)) {
            if (ec) {
                error = "impossibile creare " + dir.string() + ": " + ec.message();
                return false;
            }
            continue;
        }
        for (const char* sub : {"Audio", "Preset", "Configurazione"}) {
            fs::create_directory(dir / sub, ec);
            if (ec) {
                error = "impossibile creare " + (dir / sub).string() + ": " + ec.message();
                return false;
            }
        }
        sessionDir = dir;
        return true;
    }
    error = "troppe sessioni con il nome " + base;
    return false;
}

std::string sessionInfoToJson(const SessionInfo& info) {
    auto kindName = [](TapKind k) {
        switch (k) {
        case TapKind::Master: return "master";
        case TapKind::Monitor: return "monitor";
        case TapKind::Virtual: return "virtual";
        default: return "input";
        }
    };
    json tracks = json::array();
    for (size_t i = 0; i < info.sources.size(); ++i) {
        const auto& s = info.sources[i];
        tracks.push_back({{"name", s.name},
                          {"source", kindName(s.kind)},
                          {"index", s.index},
                          {"channels", s.channels},
                          {"file", i < info.files.size() ? info.files[i] : ""}});
    }
    json j = {{"format", "ZoomL8Advanced.Session"},
              {"version", 1},
              {"name", info.name},
              {"started", info.started},
              {"stopped", info.stopped},
              {"sampleRate", info.sampleRate},
              {"sampleFormat", sampleFormatName(info.format)},
              {"device", info.device},
              {"frames", info.frames},
              {"durationSec", info.sampleRate ? static_cast<double>(info.frames) / info.sampleRate : 0.0},
              {"droppedFrames", info.droppedFrames},
              {"tracks", tracks}};
    return j.dump(2, ' ', false, json::error_handler_t::replace) + "\n";
}

bool writeSessionInfo(const fs::path& sessionDir, const SessionInfo& info, std::string& error) {
    const auto file = sessionDir / "InfoSessione.json";
    const auto tmp = sessionDir / "InfoSessione.json.tmp";
    const std::string text = sessionInfoToJson(info);
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.flush();
        if (!out) {
            error = "impossibile scrivere " + tmp.string();
            return false;
        }
    }
    std::error_code ec;
    fs::rename(tmp, file, ec);
    if (ec && fs::exists(file)) {
        std::error_code rm;
        if (fs::remove(file, rm)) fs::rename(tmp, file, ec);
    }
    if (ec) {
        error = "impossibile scrivere " + file.string() + ": " + ec.message();
        return false;
    }
    return true;
}

} // namespace zl8
