// ZOOM L-8 ADVANCED - RecordingEngine.cpp
// Fase 7: registrazione WAV multitraccia.
// Fase 8: lettura dei file audio (WAV/AIFF/FLAC/MP3/OGG), ricampionamento e
//         lettori di basi (stereo e multitraccia) con thread di decodifica.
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
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#ifdef _WIN32
#include <share.h>
#endif

namespace zl8 {

namespace fs = std::filesystem;
using json = nlohmann::json;

const char* sampleFormatName(SampleFormat f)
{
    switch(f){
        case SampleFormat::Pcm16: return "pcm16";
        case SampleFormat::Pcm32: return "pcm32";
        case SampleFormat::Float32: return "float32";
        default: return "pcm24";
    }
}

bool sampleFormatFromName(std::string_view name, SampleFormat& out)
{
    for(auto f : {SampleFormat::Pcm16, SampleFormat::Pcm24, SampleFormat::Pcm32, SampleFormat::Float32}){
        if(name == sampleFormatName(f)){
            out = f;
            return true;
        }
    }
    return false;
}

unsigned sampleFormatBits(SampleFormat f)
{
    return f == SampleFormat::Pcm16 ? 16u : f == SampleFormat::Pcm24 ? 24u
                                                                     : 32u;
}

namespace {

#ifdef _WIN32
/**
 * @brief Scrittura di drwav su un FILE aperto dal programma (vedi Recorder::start).
 * @param f File aperto.
 * @param data Dati da scrivere.
 * @param bytes Numero di byte.
 * @return Numero di byte scritti.
 */
size_t writeToFile(void* f, const void* data, size_t bytes)
{
    return std::fwrite(data, 1, bytes, static_cast<FILE*>(f));
}
/**
 * @brief Sposta la posizione di drwav in un file.
 * @param f File aperto.
 * @param offset Spostamento in byte.
 * @param origin Punto di riferimento dello spostamento.
 * @return Vero se lo spostamento riesce.
 */
drwav_bool32 seekInFile(void* f, int offset, drwav_seek_origin origin)
{
    const int whence = origin == DRWAV_SEEK_CUR ? SEEK_CUR : origin == DRWAV_SEEK_END ? SEEK_END
                                                                                      : SEEK_SET;
    return std::fseek(static_cast<FILE*>(f), offset, whence) == 0;
}
#endif

/**
 * @brief Converte un nome UTF-8 in percorso.
 *
 * Nome UTF-8 -> path (C++20: u8path è deprecato).
 * @param s Testo da elaborare.
 * @return Percorso corrispondente.
 */
fs::path utf8Path(const std::string& s)
{
    return fs::path(std::u8string(s.begin(), s.end()));
}

/**
 * @brief Converte campioni in virgola mobile nel formato PCM scelto.
 *
 * Conversione float -> PCM little endian con saturazione (nessun dither: i campioni registrati
 * restano confrontabili esattamente nei test).
 * @param in Campioni in virgola mobile.
 * @param n Numero di campioni.
 * @param f Formato dei campioni.
 * @param out Memoria per i campioni convertiti.
 */
void convert(const float* in, size_t n, SampleFormat f, uint8_t* out)
{
    switch(f){
        case SampleFormat::Float32:
            std::memcpy(out, in, n * sizeof(float));
            break;
        case SampleFormat::Pcm16:
            for(size_t i = 0; i < n; ++i){
                const auto v = static_cast<int32_t>(std::lrint(std::clamp(in[i], -1.0f, 1.0f) * 32767.0f));
                out[2 * i] = static_cast<uint8_t>(v & 0xFF);
                out[2 * i + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
            }
            break;
        case SampleFormat::Pcm24:
            for(size_t i = 0; i < n; ++i){
                const auto v = static_cast<int32_t>(std::lrint(std::clamp(in[i], -1.0f, 1.0f) * 8388607.0f));
                out[3 * i] = static_cast<uint8_t>(v & 0xFF);
                out[3 * i + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
                out[3 * i + 2] = static_cast<uint8_t>((v >> 16) & 0xFF);
            }
            break;
        case SampleFormat::Pcm32:
            for(size_t i = 0; i < n; ++i){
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

/**
 * @brief Restituisce il testo senza caratteri vietati nei nomi di file.
 * @param s Testo da elaborare.
 * @return Il testo senza caratteri vietati nei nomi di file.
 */
std::string fileSafe(std::string_view s)
{
    std::string out;
    for(char c : s){
        const auto u = static_cast<unsigned char>(c);
        out += (u < 32 || std::strchr("<>:\"/\\|?*", c)) ? '_' : c;
    }
    while(!out.empty() && (out.back() == ' ' || out.back() == '.')){
        out.pop_back();
    }
    while(!out.empty() && out.front() == ' '){
        out.erase(out.begin());
    }
    return out;
}

}  // namespace

// ---------------------------------------------------------------------------
// Recorder
// ---------------------------------------------------------------------------
/**
 * @brief Stato interno del registratore.
 */
struct Recorder::Impl
{
    /**
     * @brief Canale della coda e sua sorgente.
     */
    typedef struct Channel
    {
        TapKind kind;
        unsigned index;
        unsigned side;  // 0 = L/mono, 1 = R
    } Channel;
    /**
     * @brief File WAV di una traccia.
     */
    typedef struct Track
    {
        drwav wav{};
        bool open = false;
        unsigned channels = 1;
        uint64_t dataBytes = 0;
        uint64_t headerBytes = 0;  // intestazione scritta da drwav (dati subito dopo)
        fs::path path;
    } Track;
    // Backup continuo: ogni kSyncSec le intestazioni vengono aggiornate e i dati
    // passati al sistema operativo, così un crash del programma lascia WAV validi.
    static constexpr double kSyncSec = 2.0;
    std::chrono::steady_clock::time_point lastSync{};
    /**
     * @brief Aggiorna le intestazioni dei file in corso di scrittura.
     */
    void syncHeaders();
    // Limite dei WAV classici (dimensioni a 32 bit), con margine per l'intestazione.
    static constexpr uint64_t kWavLimit = 0xFFFFFFFFull - (1u << 20);

    // Stato condiviso con il callback.
    std::atomic<int> state{0};  // 0 idle, 1 recording, 2 paused, 3 error (cattura ferma)
    std::atomic<bool> capturing{false};
    std::atomic<bool> busy{false};
    std::atomic<uint64_t> dropped{0};
    std::atomic<uint64_t> written{0};
    std::atomic<uint64_t> bytes{0};

    // Preparati da start() prima di abilitare la cattura.
    std::vector<Channel> channels;
    std::unique_ptr<SpscRing<float>> ring;
    std::vector<float> interleave;   // kMaxBlock x canali (thread audio)
    std::vector<const float*> ptrs;  // un puntatore per canale (thread audio)
    std::vector<float> zeros;        // sorgente mancante

    // Thread di scrittura.
    bool writeFailed = false;  // thread di scrittura (poi GUI dopo join)
    std::deque<Track> tracks;  // deque: drwav non viene mai spostato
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

    /**
     * @brief Esegue il ciclo del thread di scrittura.
     */
    void writerLoop();
    /**
     * @brief Scrive i campioni in coda.
     * @return true se la scrittura riesce, altrimenti false.
     */
    bool drain();  // false se la scrittura fallisce
    /**
     * @brief Chiude tutti i file.
     */
    void closeAll();
};

Recorder::Recorder()
    : m_impl(std::make_unique<Impl>())
{}

Recorder::~Recorder()
{
    if(m_impl->writer.joinable()){
        stop();
    }
}

bool Recorder::active() const
{
    const int s = m_impl->state.load(std::memory_order_acquire);
    return s == 1 || s == 2;
}

bool Recorder::start(const fs::path& audioDir, const std::vector<RecordSource>& sources, unsigned sampleRate,
                     SampleFormat format, std::string& error)
{
    auto& m = *m_impl;
    if(m.writer.joinable()){
        error = "registrazione già in corso";
        return false;
    }
    if(sources.empty()){
        error = "nessuna traccia da registrare";
        return false;
    }
    if(sampleRate < 8000 || sampleRate > 384000){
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
    m.lastSync = std::chrono::steady_clock::now();
    {
        std::lock_guard<std::mutex> lk(m.errMutex);
        m.error.clear();
    }

    // Un file per sorgente: "NN_Nome.wav".
    unsigned n = 0;
    for(const auto& s : sources){
        const unsigned ch = std::clamp(s.channels, 1u, 2u);
        for(unsigned side = 0; side < ch; ++side){
            m.channels.push_back({s.kind, s.index, side});
        }
        // drwav va inizializzato nella sua posizione finale (niente copie dopo).
        m.tracks.emplace_back();
        Impl::Track& t = m.tracks.back();
        t.channels = ch;
        char num[8];
        std::snprintf(num, sizeof num, "%02u_", ++n);
        std::string base = fileSafe(s.name);
        if(base.empty()){
            base = "Traccia";
        }
        t.path = audioDir / utf8Path(std::string(num) + base + ".wav");
        drwav_data_format df{};
        df.container = drwav_container_riff;
        df.format = format == SampleFormat::Float32 ? DR_WAVE_FORMAT_IEEE_FLOAT : DR_WAVE_FORMAT_PCM;
        df.channels = ch;
        df.sampleRate = sampleRate;
        df.bitsPerSample = sampleFormatBits(format);
#ifdef _WIN32
        // drwav_init_file_write_w usa _wfopen_s, che apre il file in esclusiva:
        // durante la registrazione nessuno potrebbe leggerlo o copiarlo. Qui si
        // lascia la lettura agli altri programmi; il file lo chiude closeAll().
        bool ok = false;
        if(FILE* f = _wfsopen(t.path.wstring().c_str(), L"wb", _SH_DENYWR)){
            ok = drwav_init_write(&t.wav, &df, writeToFile, seekInFile, f, nullptr) != 0;
            if(!ok){
                std::fclose(f);
            }
        }
#else
        const bool ok = drwav_init_file_write(&t.wav, t.path.string().c_str(), &df, nullptr);
#endif
        if(!ok){
            error = "impossibile creare " + t.path.string();
            m.tracks.pop_back();
            m.closeAll();
            for(auto& tr : m.tracks){
                fs::remove(tr.path, ec);
            }
            m.tracks.clear();
            return false;
        }
        t.open = true;
        t.headerBytes = static_cast<uint64_t>(std::max(0L, std::ftell(static_cast<FILE*>(t.wav.pUserData))));
    }

    const size_t nCh = m.channels.size();
    try{
        m.ring = std::make_unique<SpscRing<float>>(
            static_cast<size_t>(kQueueSeconds * sampleRate) * nCh);
        m.interleave.assign(static_cast<size_t>(kMaxBlock) * nCh, 0.0f);
        m.ptrs.assign(nCh, nullptr);
        m.zeros.assign(kMaxBlock, 0.0f);
        m.popBuf.assign(static_cast<size_t>(sampleRate / 10 + 1) * nCh, 0.0f);
        m.trackBuf.assign(static_cast<size_t>(sampleRate / 10 + 1) * 2, 0.0f);
        m.convBuf.assign(m.trackBuf.size() * 4, 0);
    }
    catch(const std::exception& e){
        error = std::string("memoria insufficiente per la coda di registrazione: ") + e.what();
        m.closeAll();
        return false;
    }

    m.stopWriter = false;
    m.writer = std::thread([this] { m_impl->writerLoop(); });
    // Da qui il callback cattura (dal buffer successivo, uguale per tutte le tracce).
    m.state.store(1, std::memory_order_release);
    return true;
}

void Recorder::setPaused(bool paused)
{
    int expected = paused ? 1 : 2;
    m_impl->state.compare_exchange_strong(expected, paused ? 2 : 1);
}

void Recorder::capture(const RecordTaps& taps, unsigned frames) noexcept
{
    auto& m = *m_impl;
    // busy prima del controllo di stato: stop() aspetta che torni false.
    m.busy.store(true, std::memory_order_seq_cst);
    if(m.state.load(std::memory_order_seq_cst) != 1 || !m.ring){
        m.busy.store(false, std::memory_order_release);
        return;
    }
    const size_t nCh = m.channels.size();
    unsigned done = 0;
    while(done < frames){
        const unsigned n = std::min(frames - done, kMaxBlock);
        for(size_t c = 0; c < nCh; ++c){
            const auto& ch = m.channels[c];
            const float* p = nullptr;
            switch(ch.kind){
                case TapKind::Input:
                    if(taps.inputs && ch.index < taps.inputCount){
                        p = taps.inputs[ch.index];
                    }
                    break;
                case TapKind::Master:
                    p = ch.side ? taps.masterR : taps.masterL;
                    break;
                case TapKind::Monitor:
                    if(ch.index < kMonitorBuses){
                        p = ch.side ? taps.monitorR[ch.index] : taps.monitorL[ch.index];
                    }
                    break;
                case TapKind::Virtual:
                    if(taps.virtuals && ch.index + ch.side < taps.virtualCount){
                        p = taps.virtuals[ch.index + ch.side];
                    }
                    break;
            }
            m.ptrs[c] = p ? p + done : m.zeros.data();
        }
        float* dst = m.interleave.data();
        for(unsigned i = 0; i < n; ++i){
            for(size_t c = 0; c < nCh; ++c){
                *dst++ = m.ptrs[c][i];
            }
        }
        const size_t count = static_cast<size_t>(n) * nCh;
        if(m.ring->writeAvailable() >= count){
            m.ring->push(m.interleave.data(), count);
        }
        else{
            m.dropped.fetch_add(n, std::memory_order_relaxed);  // tutte le tracce insieme
        }
        done += n;
    }
    // Nessuna notifica al thread di scrittura (potrebbe entrare nel kernel):
    // il thread svuota la coda da solo ogni 50 ms.
    m.busy.store(false, std::memory_order_release);
}

bool Recorder::Impl::drain()
{
    const size_t nCh = channels.size();
    if(!ring || nCh == 0){
        return true;
    }
    bool ok = !writeFailed;  // dopo un errore la coda viene solo svuotata
    for(;;){
        const size_t avail = ring->readAvailable() / nCh * nCh;
        if(avail == 0){
            break;
        }
        const size_t want = std::min(avail, popBuf.size() / nCh * nCh);
        const size_t got = ring->pop(popBuf.data(), want);
        const size_t frames = got / nCh;
        size_t col = 0;
        for(auto& t : tracks){
            for(size_t i = 0; i < frames; ++i){
                for(unsigned s = 0; s < t.channels; ++s){
                    trackBuf[i * t.channels + s] = popBuf[i * nCh + col + s];
                }
            }
            col += t.channels;
            if(!t.open || !ok){
                continue;
            }
            const size_t samples = frames * t.channels;
            const uint64_t nBytes = static_cast<uint64_t>(samples) * sampleFormatBits(format) / 8;
            if(t.dataBytes + nBytes > kWavLimit){
                ok = false;
                writeFailed = true;
                std::lock_guard<std::mutex> lk(errMutex);
                error = "raggiunto il limite di 4 GB del formato WAV su " + t.path.filename().string();
                continue;
            }
            convert(trackBuf.data(), samples, format, convBuf.data());
            const auto w = drwav_write_pcm_frames(&t.wav, frames, convBuf.data());
            if(w != frames){
                ok = false;
                writeFailed = true;
                std::lock_guard<std::mutex> lk(errMutex);
                error = "errore di scrittura su " + t.path.string() + " (disco pieno?)";
            }
            else{
                t.dataBytes += nBytes;
                bytes.fetch_add(nBytes, std::memory_order_relaxed);
            }
        }
        if(ok){
            written.fetch_add(frames, std::memory_order_relaxed);
        }
    }
    return ok;
}

void Recorder::Impl::writerLoop()
{
    for(;;){
        {
            std::unique_lock<std::mutex> lk(wakeMutex);
            wake.wait_for(lk, std::chrono::milliseconds(50), [this] { return stopWriter; });
        }
        if(!drain()){
            // Errore di scrittura: la cattura si ferma, i file restano validi fin qui.
            state.store(3, std::memory_order_release);
        }
        else if(std::chrono::steady_clock::now() - lastSync >= std::chrono::duration<double>(kSyncSec)){
            syncHeaders();
        }
        std::lock_guard<std::mutex> lk(wakeMutex);
        if(stopWriter){
            break;
        }
    }
}

void Recorder::Impl::syncHeaders()
{
    lastSync = std::chrono::steady_clock::now();
    auto le32 = [](uint64_t v, unsigned char* b) {
        const uint32_t x = static_cast<uint32_t>(std::min<uint64_t>(v, 0xFFFFFFFFull));
        b[0] = static_cast<unsigned char>(x);
        b[1] = static_cast<unsigned char>(x >> 8);
        b[2] = static_cast<unsigned char>(x >> 16);
        b[3] = static_cast<unsigned char>(x >> 24);
    };
    for(auto& t : tracks){
        if(!t.open || t.headerBytes < 44){
            continue;
        }
        auto* f = static_cast<FILE*>(t.wav.pUserData);
        if(!f){
            continue;
        }
        // Dimensioni RIFF e "data" provvisorie; drwav le riscrive alla chiusura.
        unsigned char riff[4], data[4];
        le32(t.headerBytes - 8 + t.dataBytes, riff);
        le32(t.dataBytes, data);
        std::fflush(f);
        if(std::fseek(f, 4, SEEK_SET) == 0){
            std::fwrite(riff, 1, 4, f);
        }
        if(std::fseek(f, static_cast<long>(t.headerBytes - 4), SEEK_SET) == 0){
            std::fwrite(data, 1, 4, f);
        }
        std::fseek(f, 0, SEEK_END);  // drwav continua a scrivere in coda
        std::fflush(f);
    }
}

void Recorder::Impl::closeAll()
{
    for(auto& t : tracks){
        if(t.open){
            [[maybe_unused]] auto* f = static_cast<FILE*>(t.wav.pUserData);
            drwav_uninit(&t.wav);  // aggiorna le dimensioni nell'intestazione
#ifdef _WIN32
            std::fclose(f);  // aperto da start(), non da drwav
#endif
            t.open = false;
        }
    }
}

Recorder::Status Recorder::stop()
{
    auto& m = *m_impl;
    if(!m.writer.joinable()){
        return status();
    }
    // Nessun nuovo blocco dal prossimo buffer; si aspetta un'eventuale cattura in corso.
    m.state.store(0, std::memory_order_seq_cst);
    while(m.busy.load(std::memory_order_seq_cst)){
        std::this_thread::yield();
    }
    {
        std::lock_guard<std::mutex> lk(m.wakeMutex);
        m.stopWriter = true;
    }
    m.wake.notify_all();
    m.writer.join();
    // Il thread può aver fallito anche mentre si fermava: lo dice il messaggio
    // d'errore, non lo stato (appena riportato a zero qui sopra).
    bool failed = false;
    {
        std::lock_guard<std::mutex> lk(m.errMutex);
        failed = !m.error.empty();
    }
    if(failed || !m.drain()){
        m.state.store(3);  // ultimo svuotamento (thread GUI)
    }
    m.closeAll();
    Status st = status();
    if(m.state.load() == 3){
        st.state = State::Error;
    }
    m.state.store(0);
    m.ring.reset();
    return st;
}

Recorder::Status Recorder::status() const
{
    const auto& m = *m_impl;
    Status s;
    switch(m.state.load(std::memory_order_acquire)){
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

std::vector<fs::path> Recorder::files() const
{
    std::vector<fs::path> v;
    for(const auto& t : m_impl->tracks){
        v.push_back(t.path);
    }
    return v;
}

// ---------------------------------------------------------------------------
// Sessioni
// ---------------------------------------------------------------------------
std::string utf8Prefix(std::string_view s, size_t maxBytes)
{
    if(s.size() <= maxBytes){
        return std::string(s);
    }
    size_t cut = maxBytes;
    while(cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80){
        --cut;
    }
    return std::string(s.substr(0, cut));
}

std::string sanitizeSessionName(std::string_view name)
{
    std::string s = fileSafe(name);
    if(s.size() > 100){
        s = fileSafe(utf8Prefix(s, 100));  // il taglio può lasciare uno spazio o un punto in fondo
    }
    // Nomi riservati di Windows (anche seguiti da un punto: "CON.prova").
    std::string up;
    for(char c : s.substr(0, s.find('.'))){
        up += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    while(!up.empty() && up.back() == ' '){
        up.pop_back();
    }
    const bool device = up.size() == 4 && (up.rfind("COM", 0) == 0 || up.rfind("LPT", 0) == 0) && up[3] >= '1' && up[3] <= '9';
    if(device || up == "CON" || up == "PRN" || up == "AUX" || up == "NUL"){
        s.insert(0, "_");
    }
    return s;
}

namespace {
/**
 * @brief Restituisce data e ora locali.
 * @return Data e ora locali.
 */
std::tm localNow()
{
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return tm;
}
}  // namespace

std::string defaultSessionName()
{
    const std::tm tm = localNow();
    char b[64];
    std::strftime(b, sizeof b, "Sessione_%Y-%m-%d_%H-%M-%S", &tm);
    return b;
}

std::string localTimeIso()
{
    const std::tm tm = localNow();
    char b[64];
    std::strftime(b, sizeof b, "%Y-%m-%dT%H:%M:%S", &tm);
    return b;
}

bool createSessionFolders(const fs::path& root, const std::string& name, fs::path& sessionDir, std::string& error)
{
    std::string base = sanitizeSessionName(name);
    if(base.empty()){
        base = defaultSessionName();
    }
    std::error_code ec;
    fs::create_directories(root, ec);
    if(ec){
        error = "impossibile creare " + root.string() + ": " + ec.message();
        return false;
    }
    for(int k = 1; k < 1000; ++k){
        const fs::path dir = root / utf8Path(k == 1 ? base : base + "_" + std::to_string(k));
        // create_directory restituisce false se esiste già: mai riusare una sessione.
        if(!fs::create_directory(dir, ec)){
            if(ec){
                error = "impossibile creare " + dir.string() + ": " + ec.message();
                return false;
            }
            continue;
        }
        for(const char* sub : {"Audio", "Preset", "Configurazione"}){
            fs::create_directory(dir / sub, ec);
            if(ec){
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

// ---------------------------------------------------------------------------
// Recupero delle registrazioni interrotte
// ---------------------------------------------------------------------------
bool repairWav(const fs::path& file, uint64_t& frames, std::string& error)
{
    frames = 0;
    std::fstream f(file, std::ios::in | std::ios::out | std::ios::binary);
    if(!f){
        error = "impossibile aprire " + file.string();
        return false;
    }
    f.seekg(0, std::ios::end);
    const uint64_t size = static_cast<uint64_t>(f.tellg());
    auto rd32 = [&](uint64_t pos) {
        unsigned char b[4] = {};
        f.seekg(static_cast<std::streamoff>(pos));
        f.read(reinterpret_cast<char*>(b), 4);
        return static_cast<uint32_t>(b[0]) | static_cast<uint32_t>(b[1]) << 8 | static_cast<uint32_t>(b[2]) << 16 |
               static_cast<uint32_t>(b[3]) << 24;
    };
    auto wr32 = [&](uint64_t pos, uint64_t v) {
        const uint32_t x = static_cast<uint32_t>(std::min<uint64_t>(v, 0xFFFFFFFFull));
        const unsigned char b[4] = {static_cast<unsigned char>(x), static_cast<unsigned char>(x >> 8),
                                    static_cast<unsigned char>(x >> 16), static_cast<unsigned char>(x >> 24)};
        f.seekp(static_cast<std::streamoff>(pos));
        f.write(reinterpret_cast<const char*>(b), 4);
    };
    char id[4] = {};
    f.seekg(0);
    f.read(id, 4);
    if(size < 44 || std::memcmp(id, "RIFF", 4) != 0){
        error = file.filename().string() + ": non è un WAV RIFF";
        return false;
    }
    // Cerca "fmt " (blocco dei campioni) e "data".
    uint64_t pos = 12, dataPos = 0;
    unsigned blockAlign = 0;
    while(pos + 8 <= size){
        f.seekg(static_cast<std::streamoff>(pos));
        f.read(id, 4);
        const uint32_t len = rd32(pos + 4);
        if(std::memcmp(id, "fmt ", 4) == 0 && pos + 8 + 14 <= size){
            unsigned char b[2] = {};
            f.seekg(static_cast<std::streamoff>(pos + 8 + 12));
            f.read(reinterpret_cast<char*>(b), 2);
            blockAlign = b[0] | (b[1] << 8);
        }
        if(std::memcmp(id, "data", 4) == 0){
            dataPos = pos + 8;
            break;
        }
        pos += uint64_t{8} + len + (len & 1u);  // a 64 bit: una lunghezza assurda non deve far tornare indietro
    }
    if(!dataPos || !blockAlign){
        error = file.filename().string() + ": intestazione WAV incompleta";
        return false;
    }
    uint64_t dataBytes = size - dataPos;
    dataBytes -= dataBytes % blockAlign;  // l'ultimo campione scritto a metà non conta
    wr32(dataPos - 4, dataBytes);
    wr32(4, dataPos - 8 + dataBytes);
    f.flush();
    if(!f){
        error = "impossibile scrivere " + file.string();
        return false;
    }
    frames = dataBytes / blockAlign;
    return true;
}

namespace {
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
}  // namespace

std::vector<fs::path> findInterruptedSessions(const fs::path& root)
{
    std::vector<fs::path> out;
    std::error_code ec;
    for(fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)){
        if(!it->is_directory(ec)){
            continue;
        }
        std::ifstream in(it->path() / "InfoSessione.json", std::ios::binary);
        if(!in){
            continue;
        }
        const auto j = json::parse(in, nullptr, false);
        if(j.is_object() && textField(j, "format") == "ZoomL8Advanced.Session" && textField(j, "stopped").empty() &&
           !(j.contains("recovered") && j["recovered"] == true)){
            out.push_back(it->path());
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

bool recoverSession(const fs::path& dir, uint64_t& frames, std::string& error)
{
    frames = 0;
    const auto infoFile = dir / "InfoSessione.json";
    json j;
    {
        std::ifstream in(infoFile, std::ios::binary);
        j = json::parse(in, nullptr, false);
    }
    if(!j.is_object()){
        error = "InfoSessione.json non leggibile";
        return false;
    }
    bool any = false, first = true;
    std::string errs;
    std::error_code ec;
    for(fs::directory_iterator it(dir / "Audio", ec), end; !ec && it != end; it.increment(ec)){
        if(it->path().extension() != ".wav"){
            continue;
        }
        uint64_t n = 0;
        std::string e;
        if(repairWav(it->path(), n, e)){
            any = true;
            frames = first ? n : std::min(frames, n);  // tracce sincronizzate: la più corta
            first = false;
        }
        else{
            errs += (errs.empty() ? "" : "; ") + e;
        }
    }
    j["stopped"] = "interrotta (recuperata il " + localTimeIso() + ")";
    j["recovered"] = true;
    j["frames"] = frames;
    const unsigned rate = j.contains("sampleRate") && j["sampleRate"].is_number_unsigned() ? j["sampleRate"].get<unsigned>() : 0u;
    j["durationSec"] = rate ? static_cast<double>(frames) / rate : 0.0;
    std::ofstream out(infoFile, std::ios::binary | std::ios::trunc);
    out << j.dump(2, ' ', false, json::error_handler_t::replace) << "\n";
    if(!out){
        error = "impossibile aggiornare InfoSessione.json";
        return false;
    }
    if(!any){
        error = errs.empty() ? "nessun file audio da recuperare" : errs;
        return false;
    }
    if(!errs.empty()){
        error = errs;
    }
    return true;
}

std::string sessionInfoToJson(const SessionInfo& info)
{
    auto kindName = [](TapKind k) {
        switch(k){
            case TapKind::Master: return "master";
            case TapKind::Monitor: return "monitor";
            case TapKind::Virtual: return "virtual";
            default: return "input";
        }
    };
    json tracks = json::array();
    for(size_t i = 0; i < info.sources.size(); ++i){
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

bool writeSessionInfo(const fs::path& sessionDir, const SessionInfo& info, std::string& error)
{
    const auto file = sessionDir / "InfoSessione.json";
    const auto tmp = sessionDir / "InfoSessione.json.tmp";
    const std::string text = sessionInfoToJson(info);
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.flush();
        if(!out){
            error = "impossibile scrivere " + tmp.string();
            return false;
        }
    }
    std::error_code ec;
    fs::rename(tmp, file, ec);
    if(ec && fs::exists(file)){
        std::error_code rm;
        if(fs::remove(file, rm)){
            fs::rename(tmp, file, ec);
        }
    }
    if(ec){
        error = "impossibile scrivere " + file.string() + ": " + ec.message();
        return false;
    }
    return true;
}

}  // namespace zl8

// ===========================================================================
// FASE 8 - Lettura dei file audio e lettore di basi
// ===========================================================================

#include <dr_flac.h>
#include <dr_mp3.h>
#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

namespace zl8 {

/**
 * @brief Stato interno del lettore di file audio.
 */
struct AudioFileReader::Impl
{
    enum class Kind { None, Wav, Flac, Mp3, Ogg } kind = Kind::None;
    drwav wav{};
    drflac* flac = nullptr;
    drmp3 mp3{};
    stb_vorbis* ogg = nullptr;
    unsigned oggChannels = 0;
    bool pastEnd = false;  // spostato oltre la fine: non c'è più niente da leggere

    /**
     * @brief Chiude il decodificatore aperto.
     */
    void close()
    {
        pastEnd = false;
        switch(kind){
            case Kind::Wav: drwav_uninit(&wav); break;
            case Kind::Flac:
                drflac_close(flac);
                flac = nullptr;
                break;
            case Kind::Mp3: drmp3_uninit(&mp3); break;
            case Kind::Ogg:
                stb_vorbis_close(ogg);
                ogg = nullptr;
                break;
            default: break;
        }
        kind = Kind::None;
    }
};

AudioFileReader::AudioFileReader()
    : m_impl(std::make_unique<Impl>())
{}
AudioFileReader::~AudioFileReader()
{
    close();
}
void AudioFileReader::close()
{
    m_impl->close();
    m_info = AudioFileInfo{};
}
bool AudioFileReader::isOpen() const
{
    return m_impl->kind != Impl::Kind::None;
}

bool AudioFileReader::open(const fs::path& file, std::string& error)
{
    close();
    auto& m = *m_impl;
    std::string ext = file.extension().string();
    for(auto& c : ext){
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    std::error_code ec;
    if(!fs::is_regular_file(file, ec)){
        error = "file non trovato: " + file.string();
        return false;
    }

    auto tryWav = [&] {
#ifdef _WIN32
        if(!drwav_init_file_w(&m.wav, file.wstring().c_str(), nullptr)){
            return false;
        }
#else
        if(!drwav_init_file(&m.wav, file.string().c_str(), nullptr)){
            return false;
        }
#endif
        m.kind = Impl::Kind::Wav;
        m_info.format = m.wav.container == drwav_container_aiff ? "AIFF" : "WAV";
        m_info.channels = m.wav.channels;
        m_info.sampleRate = m.wav.sampleRate;
        m_info.frames = m.wav.totalPCMFrameCount;
        return true;
    };
    auto tryFlac = [&] {
#ifdef _WIN32
        m.flac = drflac_open_file_w(file.wstring().c_str(), nullptr);
#else
        m.flac = drflac_open_file(file.string().c_str(), nullptr);
#endif
        if(!m.flac){
            return false;
        }
        m.kind = Impl::Kind::Flac;
        m_info.format = "FLAC";
        m_info.channels = m.flac->channels;
        m_info.sampleRate = m.flac->sampleRate;
        m_info.frames = m.flac->totalPCMFrameCount;
        return true;
    };
    auto tryMp3 = [&] {
#ifdef _WIN32
        if(!drmp3_init_file_w(&m.mp3, file.wstring().c_str(), nullptr)){
            return false;
        }
#else
        if(!drmp3_init_file(&m.mp3, file.string().c_str(), nullptr)){
            return false;
        }
#endif
        m.kind = Impl::Kind::Mp3;
        m_info.format = "MP3";
        m_info.channels = m.mp3.channels;
        m_info.sampleRate = m.mp3.sampleRate;
        // Richiede una scansione del file (decodifica veloce delle sole intestazioni).
        m_info.frames = drmp3_get_pcm_frame_count(&m.mp3);
        drmp3_seek_to_pcm_frame(&m.mp3, 0);
        return true;
    };
    auto tryOgg = [&] {
        int err = 0;
#ifdef _WIN32
        FILE* f = _wfopen(file.wstring().c_str(), L"rb");
        m.ogg = f ? stb_vorbis_open_file(f, 1, &err, nullptr) : nullptr;
        if(f && !m.ogg){
            fclose(f);
        }
#else
        m.ogg = stb_vorbis_open_filename(file.string().c_str(), &err, nullptr);
#endif
        if(!m.ogg){
            return false;
        }
        const auto vi = stb_vorbis_get_info(m.ogg);
        m.kind = Impl::Kind::Ogg;
        m.oggChannels = static_cast<unsigned>(vi.channels);
        m_info.format = "OGG";
        m_info.channels = m.oggChannels;
        m_info.sampleRate = vi.sample_rate;
        m_info.frames = stb_vorbis_stream_length_in_samples(m.ogg);
        return true;
    };

    bool ok = false;
    if(ext == ".wav" || ext == ".wave" || ext == ".aif" || ext == ".aiff" || ext == ".aifc"){
        ok = tryWav();
    }
    else if(ext == ".flac"){
        ok = tryFlac();
    }
    else if(ext == ".mp3"){
        ok = tryMp3();
    }
    else if(ext == ".ogg" || ext == ".oga"){
        ok = tryOgg();
    }
    else{
        ok = tryWav() || tryFlac() || tryOgg() || tryMp3();
    }
    if(!ok){
        m_info = AudioFileInfo{};
        error = "formato non riconosciuto o file danneggiato: " + file.filename().string() +
                " (supportati WAV, AIFF, FLAC, MP3, OGG Vorbis)";
        return false;
    }
    if(m_info.channels == 0 || m_info.sampleRate < 8000 || m_info.sampleRate > 384000){
        close();
        error = "parametri audio non validi in " + file.filename().string();
        return false;
    }
    return true;
}

size_t AudioFileReader::read(float* out, size_t frames)
{
    auto& m = *m_impl;
    if(m.pastEnd){
        return 0;
    }
    switch(m.kind){
        case Impl::Kind::Wav: return static_cast<size_t>(drwav_read_pcm_frames_f32(&m.wav, frames, out));
        case Impl::Kind::Flac: return static_cast<size_t>(drflac_read_pcm_frames_f32(m.flac, frames, out));
        case Impl::Kind::Mp3: return static_cast<size_t>(drmp3_read_pcm_frames_f32(&m.mp3, frames, out));
        case Impl::Kind::Ogg:
        {
            size_t done = 0;
            while(done < frames){
                const int n = stb_vorbis_get_samples_float_interleaved(
                    m.ogg, static_cast<int>(m.oggChannels), out + done * m.oggChannels,
                    static_cast<int>(std::min<size_t>(frames - done, 1u << 20) * m.oggChannels));
                if(n <= 0){
                    break;
                }
                done += static_cast<size_t>(n);
            }
            return done;
        }
        default: return 0;
    }
}

bool AudioFileReader::seek(uint64_t frame)
{
    auto& m = *m_impl;
    // Oltre la fine (traccia più corta delle altre) le librerie si comportano in
    // modi diversi: stb_vorbis resta dov'era e si sentirebbe audio sbagliato.
    m.pastEnd = m_info.frames > 0 && frame >= m_info.frames;
    if(m.pastEnd){
        return true;
    }
    switch(m.kind){
        case Impl::Kind::Wav: return drwav_seek_to_pcm_frame(&m.wav, frame);
        case Impl::Kind::Flac: return drflac_seek_to_pcm_frame(m.flac, frame);
        case Impl::Kind::Mp3: return drmp3_seek_to_pcm_frame(&m.mp3, frame);
        case Impl::Kind::Ogg: return stb_vorbis_seek(m.ogg, static_cast<unsigned>(frame)) != 0;
        default: return false;
    }
}

bool computeWaveform(const fs::path& file, size_t points, std::vector<float>& peaks, std::string& error,
                     const std::atomic<bool>* cancel)
{
    peaks.assign(points, 0.0f);
    AudioFileReader r;
    if(!r.open(file, error)){
        return false;
    }
    const auto& info = r.info();
    if(points == 0 || info.frames == 0){
        return true;
    }
    const size_t ch = info.channels;
    std::vector<float> buf(4096 * ch);
    uint64_t pos = 0;
    for(;;){
        if(cancel && cancel->load(std::memory_order_relaxed)){
            return false;
        }
        const size_t got = r.read(buf.data(), 4096);
        if(got == 0){
            break;
        }
        for(size_t i = 0; i < got; ++i){
            float pk = 0;
            for(size_t c = 0; c < ch; ++c){
                pk = std::max(pk, std::fabs(buf[i * ch + c]));
            }
            const size_t k = std::min<size_t>(points - 1, static_cast<size_t>((pos + i) * points / info.frames));
            peaks[k] = std::max(peaks[k], std::min(pk, 1.0f));
        }
        pos += got;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Ricampionamento cubico (Hermite a 4 punti, Catmull-Rom)
// ---------------------------------------------------------------------------
void CubicResampler::reset(unsigned channels, double ratio, double startFrac)
{
    m_ch = std::max(1u, channels);
    m_ratio = ratio > 0 ? ratio : 1.0;
    m_buf.assign(static_cast<size_t>(m_ch) * 8192, 0.0f);
    m_frames = 1;  // un campione di silenzio come "precedente"
    m_pos = 1.0 + std::clamp(startFrac, 0.0, 0.999999);
    m_eof = false;
}

void CubicResampler::process(AudioFileReader& src, float* out, size_t outFrames)
{
    constexpr size_t kChunk = 2048;
    for(size_t i = 0; i < outFrames; ++i){
        auto ip = static_cast<size_t>(m_pos);
        // Servono i campioni ip-1 .. ip+2.
        while(m_frames < ip + 3){
            // Compatta: tiene solo dal campione ip-1 in poi.
            if(ip > 1 && m_frames + kChunk > m_buf.size() / m_ch){
                // Con rapporti alti (es. 192 kHz su 44,1) si può saltare oltre ciò
                // che è in memoria: si scarta solo quello che c'è.
                const size_t drop = std::min(ip - 1, m_frames);
                std::memmove(m_buf.data(), m_buf.data() + drop * m_ch, (m_frames - drop) * m_ch * sizeof(float));
                m_frames -= drop;
                m_pos -= static_cast<double>(drop);
                ip -= drop;
            }
            if(m_frames + kChunk > m_buf.size() / m_ch){
                m_buf.resize((m_frames + kChunk) * m_ch);
            }
            float* dst = m_buf.data() + m_frames * m_ch;
            size_t got = m_eof ? 0 : src.read(dst, kChunk);
            if(got < kChunk){
                if(got == 0){
                    m_eof = true;
                }
                // Dopo la fine: silenzio (servono comunque i punti successivi).
                std::fill(dst + got * m_ch, dst + kChunk * m_ch, 0.0f);
                got = kChunk;
            }
            m_frames += got;
        }
        const double t = m_pos - static_cast<double>(ip);
        const float* y = m_buf.data() + (ip - 1) * m_ch;
        for(unsigned c = 0; c < m_ch; ++c){
            const double y0 = y[c], y1 = y[m_ch + c], y2 = y[2 * m_ch + c], y3 = y[3 * m_ch + c];
            if(t == 0.0){
                out[i * m_ch + c] = static_cast<float>(y1);
                continue;
            }
            const double c1 = 0.5 * (y2 - y0);
            const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
            const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
            out[i * m_ch + c] = static_cast<float>(((c3 * t + c2) * t + c1) * t + y1);
        }
        m_pos += m_ratio;
    }
}

// ---------------------------------------------------------------------------
// Lettore di basi
// ---------------------------------------------------------------------------
namespace {
// Posizione (frame di uscita) codificata in due float esatti (2^20 per parte).
constexpr int64_t kPosSplit = int64_t{1} << 20;
/**
 * @brief Scrive una posizione in due campioni della coda.
 * @param p Campioni della coda che contengono la posizione.
 * @param pos Posizione in campioni.
 */
inline void putPos(float* p, int64_t pos)
{
    p[0] = static_cast<float>(pos / kPosSplit);
    p[1] = static_cast<float>(pos % kPosSplit);
}
/**
 * @brief Restituisce la posizione letta da due campioni della coda.
 * @param p Campioni della coda che contengono la posizione.
 * @return La posizione letta da due campioni della coda.
 */
inline int64_t getPos(const float* p)
{
    return static_cast<int64_t>(p[0]) * kPosSplit + static_cast<int64_t>(p[1]);
}
}  // namespace

/**
 * @brief Stato interno del lettore di basi.
 */
struct BackingPlayer::Impl
{
    /**
     * @brief Decodificatore di un file e suoi canali.
     */
    typedef struct Dec
    {
        AudioFileReader reader;
        CubicResampler rs;
        unsigned srcCh = 0;
        std::array<int, 2> dest{-1, -1};  // canale di uscita del 1° e 2° canale usato
        bool dupMono = false;             // mono sulla base stereo: L e R
        double ratio = 1.0;
        std::vector<float> tmp;
    } Dec;

    unsigned nOut = 2;
    unsigned stride = 4;  // nOut + 2 (posizione)
    // Thread GUI
    std::vector<Track> tracks;
    std::vector<fs::path> files;
    double startSec = 0, endSec = 0;
    bool loopFlag = false;
    // Thread di decodifica
    std::vector<std::unique_ptr<Dec>> decs;
    std::vector<float> chunk;
    std::thread thread;
    std::mutex wakeMutex;
    std::condition_variable wake;
    bool quit = false;
    // Condivisi
    std::unique_ptr<SpscRing<float>> ring;
    std::vector<float> scratch;  // thread audio
    std::atomic<unsigned> outRate{48000};
    std::atomic<int64_t> totalOut{0};
    std::atomic<int64_t> startPt{0}, endPt{0};  // endPt <= 0: fine del brano
    std::atomic<bool> loopOn{false};
    std::atomic<uint32_t> rangeGen{0};
    std::atomic<uint32_t> reqGen{0}, stoppedGen{0}, flushedGen{0};
    std::atomic<int64_t> reqPos{0};
    std::atomic<uint32_t> endedGen{0xFFFFFFFFu};
    std::atomic<uint32_t> readyGen{0xFFFFFFFFu};  // coda piena (o fine) per questa generazione
    std::atomic<bool> playing{false};
    std::atomic<bool> atEnd{false};
    std::atomic<int64_t> displayPos{0};
    std::atomic<uint64_t> underruns{0};
    std::atomic<bool> loaded{false};
    std::atomic<bool> active{false};
    std::atomic<bool> busy{false};

    /**
     * @brief Restituisce la posizione finale della riproduzione, in campioni.
     * @return La posizione finale della riproduzione, in campioni.
     */
    int64_t limit() const
    {
        const int64_t total = totalOut.load(std::memory_order_relaxed);
        const int64_t e = endPt.load(std::memory_order_relaxed);
        return e > 0 ? std::min(e, total) : total;
    }
    /**
     * @brief Sposta i decodificatori a una posizione di uscita.
     * @param outPos Posizione di uscita in campioni.
     */
    void seekDecoders(int64_t outPos)
    {
        const double rate = outRate.load();
        for(auto& d : decs){
            const double src = static_cast<double>(outPos) * d->ratio;
            const auto base = static_cast<uint64_t>(std::floor(src));
            d->reader.seek(base);
            d->rs.reset(d->srcCh, d->ratio, src - static_cast<double>(base));
        }
        (void)rate;
    }
    /**
     * @brief Esegue il ciclo del thread di decodifica.
     */
    void decoderLoop();
    /**
     * @brief Ferma il thread di decodifica.
     */
    void stopThread()
    {
        {
            std::lock_guard<std::mutex> lk(wakeMutex);
            quit = true;
        }
        wake.notify_all();
        if(thread.joinable()){
            thread.join();
        }
        quit = false;
    }
    /**
     * @brief Disattiva il lettore e attende la fine del callback in corso.
     */
    void deactivate()
    {
        active.store(false, std::memory_order_seq_cst);
        while(busy.load(std::memory_order_seq_cst)){
            std::this_thread::yield();
        }
    }
};

void BackingPlayer::Impl::decoderLoop()
{
    constexpr size_t kChunk = 1024;
    // Si parte sempre dallo stato lasciato da load() (generazione 0, inizio del
    // file), non da quello attuale: uno spostamento chiesto prima che questo
    // thread parta deve passare dal ciclo qui sotto come ogni altro, altrimenti il
    // callback aspetta una conferma che non arriva e la base resta ferma.
    uint32_t myGen = 0;
    uint32_t myRange = rangeGen.load(std::memory_order_acquire);
    int64_t pos = 0;
    seekDecoders(pos);
    bool ended = false;
    auto sleepFor = [&](int ms) {
        std::unique_lock<std::mutex> lk(wakeMutex);
        wake.wait_for(lk, std::chrono::milliseconds(ms), [this] { return quit; });
        return !quit;
    };
    for(;;){
        {
            std::lock_guard<std::mutex> lk(wakeMutex);
            if(quit){
                return;
            }
        }
        const uint32_t g = reqGen.load(std::memory_order_acquire);
        if(g != myGen){
            // Spostamento: si smette di produrre, il callback svuota la coda e
            // conferma, poi si riparte dalla nuova posizione.
            myGen = g;
            stoppedGen.store(g, std::memory_order_release);
            while(flushedGen.load(std::memory_order_acquire) != g && reqGen.load() == g){
                if(!sleepFor(2)){
                    return;
                }
            }
            if(reqGen.load() != g){
                continue;
            }
            pos = reqPos.load(std::memory_order_acquire);
            seekDecoders(pos);
            ended = false;
            continue;
        }
        const uint32_t rg = rangeGen.load(std::memory_order_acquire);
        if(rg != myRange){
            myRange = rg;
            ended = false;  // nuovo punto di fine o loop: si rivaluta
        }
        const int64_t lim = limit();
        if(!ended && loopOn.load() && pos >= lim){
            const int64_t st = std::clamp<int64_t>(startPt.load(), 0, std::max<int64_t>(0, lim - 1));
            if(lim - st >= 1){
                pos = st;
                seekDecoders(pos);
            }
        }
        const int64_t n = std::min<int64_t>(static_cast<int64_t>(kChunk), lim - pos);
        if(ended || n <= 0 || ring->writeAvailable() < static_cast<size_t>(n) * stride){
            if(!ended && n <= 0 && !loopOn.load()){
                ended = true;
                endedGen.store(myGen, std::memory_order_release);
            }
            readyGen.store(myGen, std::memory_order_release);
            if(!sleepFor(5)){
                return;
            }
            continue;
        }
        if(endedGen.load() == myGen){
            endedGen.store(0xFFFFFFFFu);
        }
        std::fill(chunk.begin(), chunk.begin() + n * stride, 0.0f);
        for(auto& d : decs){
            d->rs.process(d->reader, d->tmp.data(), static_cast<size_t>(n));
            const unsigned use = d->dupMono ? 1u : std::min(d->srcCh, 2u);
            for(int64_t i = 0; i < n; ++i){
                float* f = chunk.data() + i * stride;
                const float* s = d->tmp.data() + i * d->srcCh;
                for(unsigned k = 0; k < use; ++k){
                    if(d->dest[k] >= 0){
                        f[d->dest[k]] = s[k];
                    }
                }
                if(d->dupMono){
                    f[1] = s[0];
                }
            }
        }
        for(int64_t i = 0; i < n; ++i){
            putPos(chunk.data() + i * stride + nOut, pos + i);
        }
        ring->push(chunk.data(), static_cast<size_t>(n) * stride);
        pos += n;
    }
}

BackingPlayer::BackingPlayer(Mode mode)
    : m_mode(mode),
      m_impl(std::make_unique<Impl>())
{
    m_impl->nOut = outputChannels();
    m_impl->stride = m_impl->nOut + 2;
    m_impl->scratch.assign(static_cast<size_t>(kMaxBlock) * m_impl->stride, 0.0f);
}

BackingPlayer::~BackingPlayer()
{
    unload();
}

void BackingPlayer::unload()
{
    auto& m = *m_impl;
    m.deactivate();
    m.stopThread();
    m.playing = false;
    m.loaded = false;
    m.decs.clear();
    m.ring.reset();
    m.tracks.clear();
    m.files.clear();
    m.totalOut = 0;
    m.displayPos = 0;
    m.atEnd = false;
}

bool BackingPlayer::load(const std::vector<fs::path>& files, std::string& error, std::string* warning)
{
    auto& m = *m_impl;
    if(files.empty()){
        error = "nessun file scelto";
        return false;
    }
    if(m_mode == Mode::Stereo && files.size() > 1){
        error = "la base stereo usa un solo file (per più tracce usa la multitraccia)";
        return false;
    }
    // Apertura e verifica prima di toccare il lettore attuale.
    std::vector<std::unique_ptr<Impl::Dec>> decs;
    std::vector<Track> tracks;
    std::string warn;
    unsigned nextCh = 0;
    const unsigned rate = m.outRate.load();
    for(const auto& f : files){
        auto d = std::make_unique<Impl::Dec>();
        if(!d->reader.open(f, error)){
            return false;
        }
        const auto& info = d->reader.info();
        Track t;
        t.name = pathText(f.stem());
        t.path = f;
        t.info = info;
        d->srcCh = info.channels;
        d->ratio = static_cast<double>(info.sampleRate) / rate;
        if(m_mode == Mode::Stereo){
            t.firstChannel = 0;
            t.channels = 2;
            d->dest = {0, info.channels >= 2 ? 1 : -1};
            d->dupMono = info.channels == 1;
            if(info.channels > 2){
                warn += t.name + ": usati solo i primi 2 canali. ";
            }
        }
        else{
            const unsigned want = std::min(info.channels, 2u);
            if(nextCh + want > kMultiMaxChannels){
                warn += t.name + ": non caricata (massimo " + std::to_string(kMultiMaxChannels) + " canali). ";
                continue;
            }
            if(info.channels > 2){
                warn += t.name + ": usati solo i primi 2 canali. ";
            }
            t.firstChannel = nextCh;
            t.channels = want;
            d->dest = {static_cast<int>(nextCh), want > 1 ? static_cast<int>(nextCh + 1) : -1};
            nextCh += want;
        }
        d->tmp.assign(1024 * static_cast<size_t>(d->srcCh), 0.0f);
        tracks.push_back(std::move(t));
        decs.push_back(std::move(d));
    }
    if(decs.empty()){
        error = "nessuna traccia caricata. " + warn;
        return false;
    }
    int64_t total = 0;
    for(const auto& d : decs){
        const auto& info = d->reader.info();
        total = std::max<int64_t>(total, static_cast<int64_t>(std::ceil(static_cast<double>(info.frames) / d->ratio)));
    }
    std::unique_ptr<SpscRing<float>> ring;
    try{
        ring = std::make_unique<SpscRing<float>>(static_cast<size_t>(kQueueSeconds * rate) * m.stride);
    }
    catch(const std::exception& e){
        error = std::string("memoria insufficiente: ") + e.what();
        return false;
    }

    m.deactivate();
    m.stopThread();
    m.decs = std::move(decs);
    m.tracks = std::move(tracks);
    m.files = files;
    m.ring = std::move(ring);
    m.chunk.assign(1024 * static_cast<size_t>(m.stride), 0.0f);
    m.totalOut = total;
    m.startSec = 0;
    m.endSec = 0;
    m.loopFlag = false;
    m.startPt = 0;
    m.endPt = 0;
    m.loopOn = false;
    m.playing = false;
    m.atEnd = false;
    m.underruns = 0;
    m.displayPos = 0;
    m.reqPos = 0;
    m.reqGen = 0;
    m.stoppedGen = 0;
    m.flushedGen = 0;
    m.endedGen = 0xFFFFFFFFu;
    m.readyGen = 0xFFFFFFFFu;
    m.loaded = true;
    m.thread = std::thread([this] { m_impl->decoderLoop(); });
    m.active.store(true, std::memory_order_seq_cst);
    if(warning){
        *warning = warn;
    }
    return true;
}

void BackingPlayer::setOutputRate(unsigned sampleRate)
{
    auto& m = *m_impl;
    if(sampleRate == 0 || sampleRate == m.outRate.load()){
        return;
    }
    if(!m.loaded){
        m.outRate = sampleRate;
        return;
    }
    // Nuova frequenza: si ricarica mantenendo posizione e punti (in secondi).
    const auto files = m.files;
    const double pos = position();
    const double s = m.startSec, e = m.endSec;
    const bool lp = m.loopFlag;
    m.outRate = sampleRate;
    std::string err;
    if(!load(files, err)){
        unload();
        return;
    }
    setRange(s, e, lp);
    seek(pos);
}

void BackingPlayer::play()
{
    auto& m = *m_impl;
    if(!m.loaded){
        return;
    }
    if(m.atEnd.load() || m.displayPos.load() >= m.limit()){
        seek(m.startSec);
    }
    m.atEnd = false;
    m.playing = true;
}

void BackingPlayer::pause()
{
    m_impl->playing = false;
}

void BackingPlayer::stop()
{
    auto& m = *m_impl;
    m.playing = false;
    if(m.loaded){
        seek(m.startSec);
    }
}

void BackingPlayer::seek(double seconds)
{
    auto& m = *m_impl;
    if(!m.loaded){
        return;
    }
    const auto rate = m.outRate.load();
    const int64_t lim = std::max<int64_t>(m.limit(), 0);
    const int64_t p = std::clamp<int64_t>(static_cast<int64_t>(std::llround(seconds * rate)), 0, lim);
    m.reqPos.store(p, std::memory_order_release);
    m.displayPos.store(p);
    m.atEnd = false;
    m.reqGen.fetch_add(1, std::memory_order_acq_rel);
    m.wake.notify_all();
}

void BackingPlayer::setRange(double startSec, double endSec, bool loop)
{
    auto& m = *m_impl;
    const auto rate = m.outRate.load();
    const double dur = duration();
    startSec = std::clamp(startSec, 0.0, std::max(0.0, dur));
    endSec = endSec > 0 ? std::clamp(endSec, 0.0, dur) : 0.0;
    if(endSec > 0 && endSec <= startSec){
        endSec = 0;  // fine prima dell'inizio: ignorata
    }
    // Con il loop attivo la coda contiene già i ritorni al vecchio inizio: se il
    // loop cambia o viene tolto si riparte dalla posizione attuale (pochi ms di
    // silenzio). Negli altri casi la coda resta valida e il cambio è immediato.
    const bool requeue = m.loaded && m.loopFlag &&
                         (!loop || startSec != m.startSec || endSec != m.endSec);
    m.startSec = startSec;
    m.endSec = endSec;
    m.loopFlag = loop;
    m.startPt = static_cast<int64_t>(std::llround(startSec * rate));
    m.endPt = endSec > 0 ? static_cast<int64_t>(std::llround(endSec * rate)) : 0;
    m.loopOn = loop;
    m.rangeGen.fetch_add(1, std::memory_order_acq_rel);
    m.wake.notify_all();
    if(requeue){
        seek(position());
    }
}

BackingPlayer::State BackingPlayer::state() const
{
    const auto& m = *m_impl;
    if(!m.loaded){
        return State::Empty;
    }
    if(m.playing){
        return State::Playing;
    }
    const int64_t p = m.displayPos.load();
    return p != m.startPt.load() && !m.atEnd ? State::Paused : State::Stopped;
}

double BackingPlayer::position() const
{
    const auto& m = *m_impl;
    return static_cast<double>(m.displayPos.load()) / m.outRate.load();
}
double BackingPlayer::duration() const
{
    const auto& m = *m_impl;
    return static_cast<double>(m.totalOut.load()) / m.outRate.load();
}
double BackingPlayer::startPoint() const
{
    return m_impl->startSec;
}
double BackingPlayer::endPoint() const
{
    const auto& m = *m_impl;
    return static_cast<double>(m.limit()) / m.outRate.load();
}
bool BackingPlayer::loop() const
{
    return m_impl->loopFlag;
}
std::vector<BackingPlayer::Track> BackingPlayer::tracks() const
{
    return m_impl->tracks;
}
uint64_t BackingPlayer::underruns() const
{
    return m_impl->underruns.load();
}

bool BackingPlayer::waitReady(double timeoutSec) const
{
    const auto& m = *m_impl;
    const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double>(timeoutSec);
    while(std::chrono::steady_clock::now() < until){
        const uint32_t g = m.reqGen.load();
        if(m.loaded && m.readyGen.load() == g && m.flushedGen.load() == g){
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

void BackingPlayer::render(float* const* out, unsigned frames, int64_t* positions) noexcept
{
    auto& m = *m_impl;
    for(unsigned c = 0; c < m.nOut; ++c){
        std::memset(out[c], 0, sizeof(float) * frames);
    }
    if(positions){
        std::fill(positions, positions + frames, int64_t{-1});
    }
    m.busy.store(true, std::memory_order_seq_cst);
    if(!m.active.load(std::memory_order_seq_cst) || !m.ring){
        m.busy.store(false, std::memory_order_release);
        return;
    }
    const unsigned stride = m.stride;
    const uint32_t g = m.reqGen.load(std::memory_order_acquire);
    if(m.flushedGen.load(std::memory_order_relaxed) != g){
        // Spostamento in corso: silenzio; quando il decoder si è fermato si
        // svuota la coda e si conferma.
        if(m.stoppedGen.load(std::memory_order_acquire) == g){
            while(m.ring->pop(m.scratch.data(), m.scratch.size() / stride * stride) > 0){
            }
            m.flushedGen.store(g, std::memory_order_release);
        }
        m.busy.store(false, std::memory_order_release);
        return;
    }
    if(!m.playing.load(std::memory_order_relaxed)){
        m.busy.store(false, std::memory_order_release);
        return;
    }
    const int64_t lim = m.limit();
    const bool loop = m.loopOn.load(std::memory_order_relaxed);
    unsigned i = 0;
    bool stopNow = false;
    while(i < frames && !stopNow){
        const size_t want = std::min<size_t>(frames - i, kMaxBlock);
        const size_t got = m.ring->pop(m.scratch.data(), want * stride) / stride;
        if(got == 0){
            if(m.endedGen.load(std::memory_order_acquire) == g){
                m.playing = false;
                m.atEnd = true;
            }
            else{
                m.underruns.fetch_add(frames - i, std::memory_order_relaxed);
            }
            break;
        }
        for(size_t k = 0; k < got; ++k){
            const float* f = m.scratch.data() + k * stride;
            const int64_t p = getPos(f + m.nOut);
            if(p >= lim){
                if(loop){
                    continue;  // prodotto prima del nuovo punto di fine: scartato
                }
                // Fine (punto di fine spostato indietro): ci si ferma qui.
                m.playing = false;
                m.atEnd = true;
                stopNow = true;
                // Il resto della coda verrà scartato al prossimo spostamento.
                break;
            }
            if(i >= frames){
                break;  // non succede: got <= frames - i
            }
            for(unsigned c = 0; c < m.nOut; ++c){
                out[c][i] = f[c];
            }
            if(positions){
                positions[i] = p;
            }
            m.displayPos.store(p + 1, std::memory_order_relaxed);
            ++i;
        }
    }
    m.busy.store(false, std::memory_order_release);
}

}  // namespace zl8
