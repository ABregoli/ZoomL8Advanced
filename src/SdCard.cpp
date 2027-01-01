// ZOOM L-8 ADVANCED - Lettura della scheda SD dei mixer Zoom LiveTrak.
//
// Riconosce la struttura che lo L-8 scrive sulla scheda (PROJECT/<nome>/
// TRACKnn.WAV, MASTER.WAV, L8PRJDATA.ZDT, SOUND_PAD/), legge solo le
// intestazioni WAV (veloce anche su file di GB attraverso l'USB) e copia i
// progetti sul PC in un thread, a blocchi, con avanzamento e annullamento.
// Niente viene mai scritto o cancellato sulla scheda.
#include "AudioApp.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cstdlib>
#endif

namespace zl8 {

namespace fs = std::filesystem;

// Nome in UTF-8. path::string() su Windows usa la codifica del sistema e lancia
// un'eccezione con i caratteri che non ha (emoji, giapponese): basterebbe una
// cartella con un nome così su una chiavetta per chiudere il programma.
std::string pathText(const fs::path& p)
{
    const auto u = p.u8string();
    return {u.begin(), u.end()};
}

namespace {
/**
 * @brief Restituisce il testo in maiuscolo.
 * @param s Testo da elaborare.
 * @return Il testo in maiuscolo.
 */
std::string upper(std::string s)
{
    for(auto& c : s){
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}
/**
 * @brief Restituisce un intero a 32 bit in formato little endian.
 * @param p Byte da leggere.
 * @return Un intero a 32 bit in formato little endian.
 */
uint32_t le32(const unsigned char* p)
{
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}
/**
 * @brief Restituisce un intero a 16 bit in formato little endian.
 * @param p Byte da leggere.
 * @return Un intero a 16 bit in formato little endian.
 */
uint16_t le16(const unsigned char* p)
{
    return static_cast<uint16_t>(p[0] | p[1] << 8);
}

/**
 * @brief Sottocartella con quel nome, senza distinguere maiuscole (FAT su Linux).
 * @param dir Cartella da usare.
 * @param name Nome della sottocartella.
 * @return Percorso della sottocartella, vuoto se non c'è.
 */
std::optional<fs::path> childDir(const fs::path& dir, const std::string& name)
{
    std::error_code ec;
    const auto direct = dir / name;
    if(fs::is_directory(direct, ec)){
        return direct;
    }
    const std::string want = upper(name);
    for(fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
        it.increment(ec)){
        std::error_code e2;
        if(it->is_directory(e2) && upper(pathText(it->path().filename())) == want){
            return it->path();
        }
    }
    return std::nullopt;
}

/**
 * @brief Indica se il nome in maiuscolo è quello di un file WAV.
 * @param up Nome del file in maiuscolo.
 * @return true se il nome in maiuscolo è quello di un file WAV, altrimenti false.
 */
bool isWavName(const std::string& up)
{
    return up.size() > 4 && (up.ends_with(".WAV") || up.ends_with(".WAVE"));
}

constexpr int kMaxTrack = 20;  // canali dello L-20

/**
 * @brief Ricava ruolo, traccia e parte dal nome del file.
 *
 * L-8:           TRACK01.WAV, TRACK07_ST.WAV, TRACK01_01.WAV (parte), MASTER.WAV L-12, L-20:
 * TRACK09_10.WAV (coppia stereo), TRACK01-01.WAV (parte) L6, L12next:   TRACK03_ST.WAV,
 * TRACK09_10_001.WAV (parte)
 * @param f File della scheda.
 */
void classify(SdAudioFile& f)
{
    const std::string up = upper(f.name);
    const auto dot = up.rfind('.');
    std::string stem = up.substr(0, dot);
    int part = 0;
    // Numero finale della continuazione oltre 2 GB: _NN (L-8), -NN (L-12 e
    // L-20), _NNN (L6 e L12next). TRACK09_10 è invece una coppia di canali.
    const size_t sep = stem.find_last_of("_-");
    if(sep != std::string::npos && (stem.size() - sep == 3 || stem.size() - sep == 4) &&
       std::all_of(stem.begin() + static_cast<std::ptrdiff_t>(sep) + 1, stem.end(),
                   [](unsigned char c) { return std::isdigit(c) != 0; })){
        const std::string head = stem.substr(0, sep);
        const int n = std::stoi(stem.substr(sep + 1));
        const bool pair = stem[sep] == '_' && stem.size() - sep == 3 && head.size() == 7 && head.rfind("TRACK", 0) == 0 &&
                          std::isdigit(static_cast<unsigned char>(head[5])) && std::isdigit(static_cast<unsigned char>(head[6])) &&
                          std::stoi(head.substr(5)) >= 9 && n == std::stoi(head.substr(5)) + 1;
        if(!pair && (head.rfind("TRACK", 0) == 0 || head == "MASTER")){
            part = n;
            stem = head;
        }
    }
    // Coppia stereo TRACKnn_mm (mm = nn + 1): L-12, L12next e L-20.
    int pairEnd = 0;
    const auto num = [&stem](size_t at) {
        return std::isdigit(static_cast<unsigned char>(stem[at])) && std::isdigit(static_cast<unsigned char>(stem[at + 1]))
                   ? std::stoi(stem.substr(at, 2))
                   : -1;
    };
    if(stem.size() == 10 && stem.rfind("TRACK", 0) == 0 && stem[7] == '_' && num(5) >= 9 && num(8) == num(5) + 1){
        pairEnd = num(8);
        stem.resize(7);
    }
    if(stem.ends_with("_ST")){
        stem.resize(stem.size() - 3);
    }
    if(stem == "MASTER"){
        f.role = SdFileRole::Master;
        f.part = part;
        return;
    }
    if(stem.size() == 7 && stem.rfind("TRACK", 0) == 0 && std::isdigit(static_cast<unsigned char>(stem[5])) &&
       std::isdigit(static_cast<unsigned char>(stem[6]))){
        const int n = std::stoi(stem.substr(5));
        if(n >= 1 && n <= kMaxTrack){
            f.role = SdFileRole::Track;
            f.track = n;
            f.trackEnd = pairEnd;
            f.part = part;
        }
    }
}

/**
 * @brief Restituisce l'ordine in cui mostrare il file.
 * @param f File della scheda.
 * @return L'ordine in cui mostrare il file.
 */
int roleOrder(const SdAudioFile& f)
{
    switch(f.role){
        case SdFileRole::Track: return f.track;
        case SdFileRole::Master: return kMaxTrack + 1;
        default: return kMaxTrack + 2;
    }
}

/**
 * @brief Restituisce la dimensione totale dei file di una cartella.
 * @param dir Cartella da usare.
 * @return La dimensione totale dei file di una cartella.
 */
uint64_t folderBytes(const fs::path& dir)
{
    uint64_t total = 0;
    std::error_code ec;
    for(fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
        it.increment(ec)){
        std::error_code e2;
        if(it->is_regular_file(e2)){
            total += it->file_size(e2);
        }
    }
    return total;
}

/**
 * @brief Legge i file di un progetto.
 * @param dir Cartella da usare.
 * @param soundPad true per la cartella SOUND_PAD.
 * @return Progetto letto.
 */
SdProject readProject(const fs::path& dir, bool soundPad)
{
    SdProject p;
    p.dir = dir;
    p.name = soundPad ? "SOUND PAD" : pathText(dir.filename());
    p.soundPad = soundPad;
    if(!soundPad){
        p.dateText = sdProjectDateText(p.name);
    }
    std::error_code ec;
    for(fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
        it.increment(ec)){
        std::error_code e2;
        if(!it->is_regular_file(e2)){
            continue;
        }
        const std::string name = pathText(it->path().filename());
        const std::string up = upper(name);
        if(up.ends_with("PRJDATA.ZDT")){
            p.hasProjectData = true;
        }
        if(!isWavName(up) || name.starts_with("._")){
            continue;  // "._" = metadati di macOS
        }
        SdAudioFile f;
        f.path = it->path();
        f.name = name;
        f.bytes = it->file_size(e2);
        if(soundPad){
            f.role = SdFileRole::Pad;
        }
        else{
            classify(f);
        }
        f.valid = readWavHeader(f.path, f.wav, f.error);
        p.files.push_back(std::move(f));
    }
    std::sort(p.files.begin(), p.files.end(), [](const SdAudioFile& a, const SdAudioFile& b) {
        const int ra = roleOrder(a), rb = roleOrder(b);
        if(ra != rb){
            return ra < rb;
        }
        if(a.part != b.part){
            return a.part < b.part;
        }
        return upper(a.name) < upper(b.name);
    });
    // Durata: parti della stessa traccia sommate, poi la più lunga.
    std::map<std::string, double> lengths;
    for(const auto& f : p.files){
        if(!f.valid){
            continue;
        }
        if(!p.sampleRate){
            p.sampleRate = f.wav.sampleRate;
            p.bits = f.wav.bits;
        }
        const std::string key = f.role == SdFileRole::Track    ? "T" + std::to_string(f.track)
                                : f.role == SdFileRole::Master ? std::string("M")
                                                               : f.name;
        lengths[key] += f.wav.seconds();
    }
    for(const auto& [k, s] : lengths){
        p.seconds = std::max(p.seconds, s);
    }
    p.bytes = folderBytes(dir);
    return p;
}

/**
 * @brief Cartelle che contengono i progetti: PROJECT (L-8), RECORDER (L6), FOLDER01-FOLDER10 (L-20).
 * @param root Cartella radice.
 * @return Cartelle trovate.
 */
std::vector<fs::path> projectRoots(const fs::path& root)
{
    std::vector<fs::path> out;
    for(const char* n : {"PROJECT", "RECORDER", "FOLDER01", "FOLDER02", "FOLDER03", "FOLDER04", "FOLDER05", "FOLDER06",
                         "FOLDER07", "FOLDER08", "FOLDER09", "FOLDER10"}){
        if(auto d = childDir(root, n)){
            out.push_back(*d);
        }
    }
    return out;
}

/**
 * @brief Indica se la cartella contiene un progetto.
 * @param dir Cartella da usare.
 * @return true se la cartella contiene un progetto, altrimenti false.
 */
bool isProjectDir(const fs::path& dir)
{
    std::error_code ec;
    for(fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
        it.increment(ec)){
        std::error_code e2;
        if(!it->is_regular_file(e2)){
            continue;
        }
        const std::string up = upper(pathText(it->path().filename()));
        if(up.ends_with("PRJDATA.ZDT") || ((up.rfind("TRACK", 0) == 0 || up.rfind("MASTER", 0) == 0) && isWavName(up))){
            return true;
        }
    }
    return false;
}

/**
 * @brief Aggiunge al contenuto i progetti di una cartella.
 * @param projectRoot Cartella che contiene i progetti.
 * @param out Contenuto a cui aggiungere i progetti.
 */
void readProjectFolder(const fs::path& projectRoot, SdCardContent& out)
{
    std::error_code ec;
    std::vector<fs::path> dirs;
    for(fs::directory_iterator it(projectRoot, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
        it.increment(ec)){
        std::error_code e2;
        if(it->is_directory(e2) && !pathText(it->path().filename()).starts_with(".")){
            dirs.push_back(it->path());
        }
    }
    for(const auto& d : dirs){
        out.projects.push_back(readProject(d, false));
    }
}
}  // namespace

// ---------------------------------------------------------------------------
// Intestazione WAV
// ---------------------------------------------------------------------------
bool readWavHeader(const fs::path& file, WavHeader& out, std::string& error)
{
    out = WavHeader{};
    std::ifstream in(file, std::ios::binary);
    if(!in){
        error = "file non leggibile";
        return false;
    }
    std::error_code ec;
    const uint64_t fileSize = fs::file_size(file, ec);
    if(ec){
        error = "misura del file non leggibile";
        return false;
    }
    unsigned char h[12];
    if(!in.read(reinterpret_cast<char*>(h), 12) || std::memcmp(h, "RIFF", 4) != 0 || std::memcmp(h + 8, "WAVE", 4) != 0){
        error = "non è un file WAV";
        return false;
    }
    bool haveFmt = false;
    unsigned blockAlign = 0;
    uint64_t pos = 12;
    while(pos + 8 <= fileSize){
        unsigned char c[8];
        in.seekg(static_cast<std::streamoff>(pos));
        if(!in.read(reinterpret_cast<char*>(c), 8)){
            break;
        }
        const uint32_t size = le32(c + 4);
        if(std::memcmp(c, "fmt ", 4) == 0){
            unsigned char f[40] = {};
            const uint32_t n = std::min<uint32_t>(size, 40);
            if(n < 16 || !in.read(reinterpret_cast<char*>(f), n)){
                error = "intestazione fmt rovinata";
                return false;
            }
            unsigned tag = le16(f);
            out.channels = le16(f + 2);
            out.sampleRate = le32(f + 4);
            blockAlign = le16(f + 12);
            out.bits = le16(f + 14);
            if(tag == 0xFFFE && n >= 26){
                tag = le16(f + 24);  // WAVE_FORMAT_EXTENSIBLE: sottoformato
            }
            if(tag != 1 && tag != 3){
                error = "formato WAV non PCM (" + std::to_string(tag) + ")";
                return false;
            }
            out.floatFormat = tag == 3;
            haveFmt = true;
        }
        else if(std::memcmp(c, "data", 4) == 0){
            if(!haveFmt || !blockAlign || !out.channels || !out.sampleRate){
                error = "manca l'intestazione fmt";
                return false;
            }
            const uint64_t avail = fileSize > pos + 8 ? fileSize - pos - 8 : 0;
            uint64_t bytes = size;
            if(size == 0 || size == 0xFFFFFFFFu){
                bytes = avail;  // intestazione mai chiusa: registrazione interrotta
                out.truncated = avail > 0;
            }
            else if(size > avail){
                bytes = avail;  // file più corto di quanto dichiarato
                out.truncated = true;
            }
            out.frames = bytes / blockAlign;
            return true;
        }
        pos += 8 + static_cast<uint64_t>(size) + (size & 1u);  // i chunk sono allineati a 2 byte
    }
    error = haveFmt ? "mancano i dati audio" : "manca l'intestazione fmt";
    return false;
}

std::string SdAudioFile::label() const
{
    std::string s;
    if(role == SdFileRole::Track){
        s = "CH" + std::to_string(track) + (trackEnd ? "/" + std::to_string(trackEnd) : std::string()) +
            (wav.channels == 2 || (track >= 7 && !valid) ? " ST" : "");
    }
    else if(role == SdFileRole::Master){
        s = "MASTER";
    }
    else{
        return name;
    }
    if(part > 0){
        s += " (parte " + std::to_string(part + 1) + ")";
    }
    return s;
}

// ---------------------------------------------------------------------------
// Struttura della scheda
// ---------------------------------------------------------------------------
std::string sdProjectDateText(const std::string& name)
{
    if(name.size() != 13 || name[6] != '_'){
        return {};
    }
    for(size_t i = 0; i < 13; ++i){
        if(i != 6 && !std::isdigit(static_cast<unsigned char>(name[i]))){
            return {};
        }
    }
    const int mo = std::stoi(name.substr(2, 2)), d = std::stoi(name.substr(4, 2));
    const int hh = std::stoi(name.substr(7, 2)), mi = std::stoi(name.substr(9, 2));
    if(mo < 1 || mo > 12 || d < 1 || d > 31 || hh > 23 || mi > 59){
        return {};
    }
    char buf[64];
    std::snprintf(buf, sizeof buf, "%02d/%02d/20%s %02d:%02d", d, mo, name.substr(0, 2).c_str(), hh, mi);
    return buf;
}

bool sdLooksLikeL8(const fs::path& root)
{
    std::error_code ec;
    if(!fs::is_directory(root, ec)){
        return false;
    }
    for(const auto& pr : projectRoots(root)){
        for(fs::directory_iterator it(pr, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
            it.increment(ec)){
            std::error_code e2;
            if(it->is_directory(e2) && isProjectDir(it->path())){
                return true;
            }
        }
    }
    if(auto sp = childDir(root, "SOUND_PAD")){
        std::error_code e3;
        for(fs::directory_iterator it(*sp, e3), end; !e3 && it != end; it.increment(e3)){
            if(upper(pathText(it->path().filename())) == "L8PADSETTING.ZST"){
                return true;
            }
        }
    }
    return false;
}

SdCardContent scanSdCard(const fs::path& root)
{
    SdCardContent out;
    out.root = root;
    std::error_code ec;
    if(!fs::is_directory(root, ec)){
        return out;
    }
    const auto roots = projectRoots(root);
    const auto sp = childDir(root, "SOUND_PAD");
    if(!roots.empty() || sp){
        out.l8 = sdLooksLikeL8(root);
        for(const auto& pr : roots){
            readProjectFolder(pr, out);
        }
    }
    else if(isProjectDir(root)){
        out.l8 = true;  // una sola cartella di progetto
        out.projects.push_back(readProject(root, false));
    }
    else if(upper(pathText(root.filename())) == "PROJECT"){
        readProjectFolder(root, out);
        out.l8 = !out.projects.empty();
    }
    else{
        readProjectFolder(root, out);  // cartella qualsiasi: le sottocartelle con tracce
        std::erase_if(out.projects, [](const SdProject& p) { return p.files.empty() && !p.hasProjectData; });
        out.l8 = !out.projects.empty();
    }
    // Più recenti prima: nome-data decrescente, i progetti rinominati in fondo per nome.
    std::sort(out.projects.begin(), out.projects.end(), [](const SdProject& a, const SdProject& b) {
        const bool da = !a.dateText.empty(), db = !b.dateText.empty();
        if(da != db){
            return da;
        }
        return da ? a.name > b.name : upper(a.name) < upper(b.name);
    });
    if(sp){
        auto pad = readProject(*sp, true);
        if(!pad.files.empty() || pad.bytes){
            out.projects.push_back(std::move(pad));
        }
    }
    for(const auto& p : out.projects){
        out.bytes += p.bytes;
    }
    return out;
}

std::vector<fs::path> findL8Cards()
{
    std::vector<fs::path> roots;
#ifdef _WIN32
    DWORD oldMode = 0;
    // Niente finestre "inserire un disco" sulle unità vuote.
    SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, &oldMode);
    const DWORD mask = GetLogicalDrives();
    for(int i = 3; i < 26; ++i){  // D: - Z:
        if(!(mask & (1u << i))){
            continue;
        }
        const char root[4] = {static_cast<char>('A' + i), ':', '\\', 0};
        const UINT type = GetDriveTypeA(root);
        if(type != DRIVE_REMOVABLE && type != DRIVE_FIXED){
            continue;
        }
        if(sdLooksLikeL8(root)){
            roots.emplace_back(root);
        }
    }
    SetThreadErrorMode(oldMode, nullptr);
#else
    std::vector<fs::path> bases;
    const char* user = std::getenv("USER");
#ifdef __APPLE__
    bases.emplace_back("/Volumes");
#else
    if(user && *user){
        bases.emplace_back(fs::path("/media") / user);
        bases.emplace_back(fs::path("/run/media") / user);
    }
    bases.emplace_back("/media");
    bases.emplace_back("/mnt");
#endif
    for(const auto& b : bases){
        std::error_code ec;
        for(fs::directory_iterator it(b, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
            it.increment(ec)){
            std::error_code e2;
            if(!it->is_directory(e2)){
                continue;
            }
            if(sdLooksLikeL8(it->path()) &&
               std::find(roots.begin(), roots.end(), it->path()) == roots.end()){
                roots.push_back(it->path());
            }
        }
    }
#endif
    return roots;
}

std::string sdFormatBytes(uint64_t bytes)
{
    char buf[32];
    const double b = static_cast<double>(bytes);
    if(b >= 1024.0 * 1024 * 1024){
        std::snprintf(buf, sizeof buf, "%.2f GB", b / (1024.0 * 1024 * 1024));
    }
    else if(b >= 1024.0 * 1024){
        std::snprintf(buf, sizeof buf, "%.1f MB", b / (1024.0 * 1024));
    }
    else if(b >= 1024.0){
        std::snprintf(buf, sizeof buf, "%.0f KB", b / 1024.0);
    }
    else{
        std::snprintf(buf, sizeof buf, "%llu B", static_cast<unsigned long long>(bytes));
    }
    return buf;
}

std::string sdFormatDuration(double seconds)
{
    const long long s = static_cast<long long>(std::max(0.0, seconds) + 0.5);
    char buf[32];
    if(s >= 3600){
        std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", s / 3600, (s / 60) % 60, s % 60);
    }
    else{
        std::snprintf(buf, sizeof buf, "%lld:%02lld", s / 60, s % 60);
    }
    return buf;
}

// ---------------------------------------------------------------------------
// Copia sul PC
// ---------------------------------------------------------------------------
std::vector<SdCopyJob::Item> sdCopyPlan(const SdProject& project, const fs::path& destRoot)
{
    std::vector<SdCopyJob::Item> items;
    // Le cartelle dello L-20 (FOLDER01...) restano separate: due progetti
    // possono avere lo stesso nome.
    const std::string parent = upper(pathText(project.dir.parent_path().filename()));
    const fs::path dest = project.soundPad ? destRoot / "SOUND_PAD"
                                           : destRoot / (parent.rfind("FOLDER", 0) == 0 ? parent : "PROJECT") / project.dir.filename();
    std::error_code ec;
    for(fs::recursive_directory_iterator it(project.dir, fs::directory_options::skip_permission_denied, ec), end;
        !ec && it != end; it.increment(ec)){
        std::error_code e2;
        if(!it->is_regular_file(e2)){
            continue;
        }
        const auto rel = fs::relative(it->path(), project.dir, e2);
        if(e2 || rel.empty()){
            continue;
        }
        items.push_back({it->path(), dest / rel, it->file_size(e2)});
    }
    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.to < b.to; });
    return items;
}

SdCopyJob::~SdCopyJob()
{
    cancel();
    wait();
}

bool SdCopyJob::start(std::vector<Item> items)
{
    std::lock_guard lk(m_mu);
    if(m_prog.running){
        return false;
    }
    if(m_th.joinable()){
        m_th.join();  // thread precedente già finito
    }
    m_prog = Progress{};
    m_prog.running = true;
    m_prog.files = items.size();
    for(const auto& i : items){
        m_prog.total += i.bytes;
    }
    m_cancel = false;
    m_th = std::thread([this, items = std::move(items)]() mutable { run(std::move(items)); });
    return true;
}

void SdCopyJob::cancel()
{
    m_cancel = true;
}

void SdCopyJob::wait()
{
    if(m_th.joinable()){
        m_th.join();
    }
}

bool SdCopyJob::running() const
{
    std::lock_guard lk(m_mu);
    return m_prog.running;
}

SdCopyJob::Progress SdCopyJob::progress() const
{
    std::lock_guard lk(m_mu);
    return m_prog;
}

void SdCopyJob::run(std::vector<Item> items)
{
    std::vector<char> buf(1 << 20);
    std::string error;
    for(size_t i = 0; i < items.size() && error.empty() && !m_cancel; ++i){
        const auto& it = items[i];
        {
            std::lock_guard lk(m_mu);
            m_prog.file = i + 1;
            m_prog.current = pathText(it.from.filename());
        }
        std::error_code ec;
        if(fs::is_regular_file(it.to, ec) && fs::file_size(it.to, ec) == it.bytes && !ec){
            std::lock_guard lk(m_mu);
            m_prog.done += it.bytes;
            ++m_prog.skipped;
            continue;
        }
        fs::create_directories(it.to.parent_path(), ec);
        fs::path tmp = it.to;
        tmp += ".part";
        uint64_t copied = 0;
        {
            std::ifstream in(it.from, std::ios::binary);
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if(!in){
                error = "impossibile leggere " + pathText(it.from);
            }
            else if(!out){
                error = "impossibile scrivere " + pathText(tmp);
            }
            while(error.empty() && !m_cancel){
                in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
                const auto n = in.gcount();
                if(n <= 0){
                    break;
                }
                if(!out.write(buf.data(), n)){
                    error = "scrittura non riuscita (disco pieno?): " + pathText(it.to);
                    break;
                }
                copied += static_cast<uint64_t>(n);
                std::lock_guard lk(m_mu);
                m_prog.done += static_cast<uint64_t>(n);
            }
            if(error.empty() && !m_cancel && in.bad()){
                error = "lettura interrotta: " + pathText(it.from) + " (scheda scollegata?)";
            }
            out.close();
            if(error.empty() && !out){
                error = "scrittura non riuscita: " + pathText(it.to);
            }
        }
        if(!error.empty() || m_cancel){
            fs::remove(tmp, ec);
            break;
        }
        fs::remove(it.to, ec);
        fs::rename(tmp, it.to, ec);
        if(ec){
            error = "impossibile rinominare " + pathText(tmp) + ": " + ec.message();
            fs::remove(tmp, ec);
        }
        // Un file cambiato durante la copia: la misura finale vale per l'avanzamento.
        if(copied != it.bytes){
            std::lock_guard lk(m_mu);
            m_prog.total += copied - std::min(copied, it.bytes);
        }
    }
    std::lock_guard lk(m_mu);
    m_prog.running = false;
    m_prog.finished = error.empty() && !m_cancel;
    m_prog.cancelled = m_cancel && error.empty();
    m_prog.error = error;
}

}  // namespace zl8
