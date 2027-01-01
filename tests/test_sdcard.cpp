// Test della lettura della scheda SD dello L-8: intestazioni WAV (anche
// estese, con chunk extra, interrotte o troncate), riconoscimento della
// struttura PROJECT/SOUND_PAD, nomi e parti delle tracce, durate, ordine dei
// progetti, copia sul PC (ripresa, niente .part rimasti) e rilettura della copia.
#include "AudioApp.h"

#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

extern int g_failures;
extern int g_checks;

#define CHECK(cond)                                                                 \
    do{                                                                            \
        ++g_checks;                                                                 \
        if(!(cond)){                                                               \
            ++g_failures;                                                           \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; \
        }                                                                           \
    } while(0)

namespace {
namespace fs = std::filesystem;
using namespace zl8;

/**
 * @brief Aggiunge un intero a 16 bit in formato little endian.
 * @param s Testo binario a cui aggiungere il valore.
 * @param v Valore da aggiungere.
 */
void put16(std::string& s, unsigned v)
{
    s += static_cast<char>(v & 0xFF);
    s += static_cast<char>((v >> 8) & 0xFF);
}
/**
 * @brief Aggiunge un intero a 32 bit in formato little endian.
 * @param s Testo binario a cui aggiungere il valore.
 * @param v Valore da aggiungere.
 */
void put32(std::string& s, uint32_t v)
{
    for(int i = 0; i < 4; ++i){
        s += static_cast<char>((v >> (8 * i)) & 0xFF);
    }
}

/**
 * @brief Caratteristiche di un file WAV di prova.
 */
typedef struct WavSpec
{
    unsigned channels = 1, rate = 48000, bits = 24;
    uint64_t frames = 4800;
    bool extensible = false, floatFmt = false;
    std::string extraChunk;      // chunk prima di fmt (es. "bext" con misura dispari)
    bool zeroDataSize = false;   // registrazione mai chiusa
    uint64_t declaredExtra = 0;  // dati dichiarati in più di quelli scritti
    /**
     * @brief Crea un oggetto WavSpec.
     * @param c Indice del canale.
     * @param r Frequenza di campionamento in Hz.
     * @param b Bit per campione.
     * @param f Numero di campioni.
     */
    WavSpec(unsigned c, unsigned r, unsigned b, uint64_t f)
        : channels(c),
          rate(r),
          bits(b),
          frames(f)
    {}
} WavSpec;

/**
 * @brief Restituisce il contenuto di un file WAV di prova.
 * @param w Caratteristiche del file.
 * @return Il contenuto di un file WAV di prova.
 */
std::string makeWav(const WavSpec& w)
{
    const unsigned ba = w.channels * w.bits / 8;
    const uint64_t dataBytes = w.frames * ba;
    std::string s = "RIFF";
    put32(s, 0);
    s += "WAVE";
    if(!w.extraChunk.empty()){
        s += "bext";
        put32(s, static_cast<uint32_t>(w.extraChunk.size()));
        s += w.extraChunk;
        if(w.extraChunk.size() & 1){
            s += '\0';
        }
    }
    s += "fmt ";
    put32(s, w.extensible ? 40 : 16);
    put16(s, w.extensible ? 0xFFFE : (w.floatFmt ? 3 : 1));
    put16(s, w.channels);
    put32(s, w.rate);
    put32(s, w.rate * ba);
    put16(s, ba);
    put16(s, w.bits);
    if(w.extensible){
        put16(s, 22);
        put16(s, w.bits);
        put32(s, 0);
        put16(s, w.floatFmt ? 3 : 1);
        s += std::string(14, '\x01');
    }
    s += "data";
    put32(s, w.zeroDataSize ? 0u : static_cast<uint32_t>(dataBytes + w.declaredExtra));
    s += std::string(static_cast<size_t>(dataBytes), '\0');
    return s;
}

/**
 * @brief Scrive un file.
 * @param p Percorso del file.
 * @param data Contenuto del file.
 */
void writeFile(const fs::path& p, const std::string& data)
{
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary | std::ios::trunc) << data;
}

/**
 * @brief Restituisce il contenuto di un file.
 * @param p Percorso del file.
 * @return Il contenuto di un file.
 */
std::string readAll(const fs::path& p)
{
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

/**
 * @brief Crea una cartella temporanea vuota.
 * @param name Nome da usare.
 * @return Percorso della cartella.
 */
fs::path tempDir(const char* name)
{
    auto d = fs::temp_directory_path() / (std::string("zl8_sd_") + name + "_" +
                                          std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}

/**
 * @brief Crea un progetto come lo scrive lo L-8.
 *
 * Progetto come lo scrive lo L-8: 6 tracce mono, 2 stereo, MASTER, ZDT.
 * @param dir Cartella da creare.
 * @param frames Campioni per traccia.
 * @param withPart true per aggiungere un file di continuazione.
 */
void makeProject(const fs::path& dir, uint64_t frames, bool withPart = false)
{
    for(int t = 1; t <= 8; ++t){
        char name[32];
        std::snprintf(name, sizeof name, t <= 6 ? "TRACK%02d.WAV" : "TRACK%02d_ST.WAV", t);
        writeFile(dir / name, makeWav(WavSpec(t <= 6 ? 1u : 2u, 48000, 24, frames)));
    }
    writeFile(dir / "MASTER.WAV", makeWav(WavSpec(2, 48000, 24, frames)));
    writeFile(dir / "L8PRJDATA.ZDT", std::string(64, 'z'));
    if(withPart){
        writeFile(dir / "TRACK01_01.WAV", makeWav(WavSpec(1, 48000, 24, frames)));
    }
}

/**
 * @brief Verifica la lettura delle intestazioni WAV.
 */
void testWavHeaders()
{
    const auto d = tempDir("wav");
    WavHeader h;
    std::string err;

    writeFile(d / "a.wav", makeWav(WavSpec(1, 48000, 24, 48000)));
    CHECK(readWavHeader(d / "a.wav", h, err));
    CHECK(h.channels == 1 && h.sampleRate == 48000 && h.bits == 24 && h.frames == 48000 && !h.truncated);
    CHECK(std::abs(h.seconds() - 1.0) < 1e-9);

    // Estesa, stereo 16 bit, con un chunk "bext" di misura dispari prima di fmt.
    WavSpec e(2, 44100, 16, 441);
    e.extensible = true;
    e.extraChunk = std::string(603, 'b');
    writeFile(d / "b.wav", makeWav(e));
    CHECK(readWavHeader(d / "b.wav", h, err));
    CHECK(h.channels == 2 && h.sampleRate == 44100 && h.bits == 16 && h.frames == 441 && !h.floatFormat);

    WavSpec f(1, 96000, 32, 960);
    f.floatFmt = true;
    writeFile(d / "c.wav", makeWav(f));
    CHECK(readWavHeader(d / "c.wav", h, err) && h.floatFormat && h.sampleRate == 96000);

    // Registrazione interrotta: misura dei dati a 0, si usa la misura del file.
    WavSpec z(2, 48000, 24, 1000);
    z.zeroDataSize = true;
    writeFile(d / "d.wav", makeWav(z));
    CHECK(readWavHeader(d / "d.wav", h, err) && h.frames == 1000 && h.truncated);

    // Dichiarati più dati di quelli presenti: file troncato.
    WavSpec t(1, 48000, 24, 500);
    t.declaredExtra = 3000;
    writeFile(d / "e.wav", makeWav(t));
    CHECK(readWavHeader(d / "e.wav", h, err) && h.frames == 500 && h.truncated);

    writeFile(d / "x.wav", "non sono un wav");
    CHECK(!readWavHeader(d / "x.wav", h, err) && !err.empty());
    CHECK(!readWavHeader(d / "manca.wav", h, err));
    std::string adpcm = makeWav(WavSpec(1, 48000, 16, 10));
    adpcm[20] = 2;  // formato 2 = ADPCM
    writeFile(d / "y.wav", adpcm);
    CHECK(!readWavHeader(d / "y.wav", h, err));
    fs::remove_all(d);
}

/**
 * @brief Verifica i nomi dei file e la lettura della scheda.
 */
void testNamesAndScan()
{
    CHECK(sdProjectDateText("190314_184820") == "14/03/2019 18:48");
    CHECK(sdProjectDateText("261220_090501") == "20/12/2026 09:05");
    CHECK(sdProjectDateText("CONCERTO").empty());
    CHECK(sdProjectDateText("191314_184820").empty());  // mese 13
    CHECK(sdProjectDateText("190314-184820").empty());
    CHECK(sdFormatDuration(65) == "1:05" && sdFormatDuration(3725) == "1:02:05");
    CHECK(sdFormatBytes(1536) == "2 KB" && sdFormatBytes(5u * 1024 * 1024) == "5.0 MB");

    const auto card = tempDir("card");
    CHECK(!sdLooksLikeL8(card));
    makeProject(card / "PROJECT" / "190314_184820", 4800, true);  // 0,1 s (+ parte)
    makeProject(card / "PROJECT" / "261220_210000", 96000);       // 2 s, il più recente
    makeProject(card / "PROJECT" / "PROVE", 48000);               // rinominato
    fs::create_directories(card / "PROJECT" / "vuota");
    writeFile(card / "PROJECT" / "PROVE" / "._TRACK01.WAV", "metadati macOS");
    writeFile(card / "SOUND_PAD" / "P1_1220_001.WAV", makeWav(WavSpec(2, 48000, 16, 24000)));
    writeFile(card / "SOUND_PAD" / "L8PADSETTING.ZST", "pad");
    CHECK(sdLooksLikeL8(card));
    CHECK(!sdLooksLikeL8(card / "PROJECT"));

    auto c = scanSdCard(card);
    CHECK(c.l8);
    CHECK(c.projects.size() == 5);  // 3 progetti + cartella vuota + SOUND PAD
    if(c.projects.size() == 5){
        CHECK(c.projects[0].name == "261220_210000");
        CHECK(c.projects[1].name == "190314_184820");
        CHECK(c.projects[4].soundPad && c.projects[4].name == "SOUND PAD");
        CHECK(c.projects[2].name == "PROVE" && c.projects[2].dateText.empty());
        const auto& p = c.projects[0];
        CHECK(p.hasProjectData && p.dateText == "20/12/2026 21:00");
        CHECK(p.files.size() == 9);
        CHECK(std::abs(p.seconds - 2.0) < 1e-9 && p.sampleRate == 48000 && p.bits == 24);
        if(p.files.size() == 9){
            CHECK(p.files[0].label() == "CH1" && p.files[0].track == 1 && p.files[0].wav.channels == 1);
            CHECK(p.files[6].label() == "CH7 ST" && p.files[6].wav.channels == 2);
            CHECK(p.files[7].label() == "CH8 ST");
            CHECK(p.files[8].role == SdFileRole::Master && p.files[8].label() == "MASTER");
        }
        // Parte _01: subito dopo la traccia 1, durate sommate.
        const auto& q = c.projects[1];
        CHECK(q.files.size() == 10);
        if(q.files.size() == 10){
            CHECK(q.files[1].track == 1 && q.files[1].part == 1 && q.files[1].label() == "CH1 (parte 2)");
            CHECK(std::abs(q.seconds - 0.2) < 1e-9);
        }
        CHECK(c.projects[2].files.size() == 9);  // "._" ignorato
        CHECK(c.projects[4].files.size() == 1 && c.projects[4].files[0].role == SdFileRole::Pad);
        CHECK(c.bytes > 0 && c.projects[0].bytes > 64);
    }

    // Una sola cartella di progetto, la cartella PROJECT, nomi minuscoli.
    auto one = scanSdCard(card / "PROJECT" / "PROVE");
    CHECK(one.l8 && one.projects.size() == 1 && one.projects[0].files.size() == 9);
    auto pr = scanSdCard(card / "PROJECT");
    CHECK(pr.l8 && pr.projects.size() == 4);
    const auto low = tempDir("low");
    makeProject(low / "project" / "abc", 480);
    CHECK(sdLooksLikeL8(low) && scanSdCard(low).projects.size() == 1);
    CHECK(!scanSdCard(card / "non_esiste").l8);
    // Schede di altri LiveTrak: coppie TRACK09_10, continuazioni con "-NN" e
    // "_NNN", cartelle RECORDER (L6) e FOLDER01... (L-20).
    const auto other = tempDir("altri");
    const auto l20 = other / "FOLDER02" / "PROVA";
    const auto mono = makeWav(WavSpec(1, 48000, 24, 480)), stereo = makeWav(WavSpec(2, 48000, 24, 480));
    writeFile(l20 / "TRACK16.WAV", mono);
    writeFile(l20 / "TRACK09.WAV", mono);
    writeFile(l20 / "TRACK09-01.WAV", mono);
    writeFile(l20 / "TRACK17_18.WAV", stereo);
    writeFile(l20 / "TRACK17_18-02.WAV", stereo);
    writeFile(l20 / "MASTER.WAV", stereo);
    const auto l6 = other / "RECORDER" / "250314_184820";
    writeFile(l6 / "TRACK03_ST.WAV", stereo);
    writeFile(l6 / "TRACK01_001.WAV", mono);
    writeFile(l6 / "TRACK01.WAV", mono);
    CHECK(sdLooksLikeL8(other));
    const auto oc = scanSdCard(other);
    CHECK(oc.l8 && oc.projects.size() == 2);
    auto labels = [](const SdProject& p) {
        std::string t;
        for(const auto& f : p.files){
            t += f.label() + ";";
        }
        return t;
    };
    CHECK(labels(oc.projects[0]) == "CH1;CH1 (parte 2);CH3 ST;");
    CHECK(labels(oc.projects[1]) == "CH9;CH9 (parte 2);CH16;CH17/18 ST;CH17/18 ST (parte 3);MASTER;");
    CHECK(sdCopyPlan(oc.projects[1], "dest")[0].to.parent_path() == fs::path("dest") / "FOLDER02" / "PROVA");
    CHECK(sdCopyPlan(oc.projects[0], "dest")[0].to.parent_path() == fs::path("dest") / "PROJECT" / "250314_184820");
    fs::remove_all(other);
    (void)findL8Cards();  // non deve bloccarsi né lanciare eccezioni
    fs::remove_all(low);
    fs::remove_all(card);
}

/**
 * @brief Verifica la copia dei progetti.
 */
void testCopy()
{
    const auto card = tempDir("copy_src");
    const auto pc = tempDir("copy_dst");
    makeProject(card / "PROJECT" / "261220_210000", 48000);
    writeFile(card / "PROJECT" / "261220_210000" / "SUB" / "nota.txt", "x");
    writeFile(card / "SOUND_PAD" / "P1.WAV", makeWav(WavSpec(1, 48000, 16, 100)));
    writeFile(card / "SOUND_PAD" / "L8PADSETTING.ZST", "pad");
    auto c = scanSdCard(card);
    CHECK(c.projects.size() == 2);
    if(c.projects.size() != 2){
        return;
    }

    auto plan = sdCopyPlan(c.projects[0], pc);
    CHECK(plan.size() == 11);  // 9 WAV + ZDT + SUB/nota.txt
    CHECK(!plan.empty() && plan[0].to.parent_path().parent_path() == pc / "PROJECT");
    auto padPlan = sdCopyPlan(c.projects[1], pc);
    CHECK(padPlan.size() == 2 && padPlan[0].to.parent_path() == pc / "SOUND_PAD");
    plan.insert(plan.end(), padPlan.begin(), padPlan.end());

    SdCopyJob job;
    CHECK(job.start(plan));
    CHECK(!job.start(plan) || !job.running());  // una sola copia alla volta
    job.wait();
    auto pg = job.progress();
    CHECK(pg.finished && !pg.running && pg.error.empty() && pg.done == pg.total && pg.files == 13 && pg.skipped == 0);
    bool same = true;
    for(const auto& it : plan){
        same = same && readAll(it.from) == readAll(it.to);
    }
    CHECK(same);
    bool parts = false;
    for(const auto& e : fs::recursive_directory_iterator(pc)){
        parts = parts || e.path().extension() == ".part";
    }
    CHECK(!parts);

    // La copia si rilegge come una scheda.
    auto copy = scanSdCard(pc);
    CHECK(copy.l8 && copy.projects.size() == 2 && copy.projects[0].files.size() == 9);
    CHECK(copy.projects.size() == 2 && std::abs(copy.projects[0].seconds - 1.0) < 1e-9);

    // Seconda copia: file già presenti con la stessa misura saltati.
    CHECK(job.start(plan));
    job.wait();
    pg = job.progress();
    CHECK(pg.finished && pg.skipped == 13);

    // File di destinazione incompleto: si ricopia.
    writeFile(plan[0].to, "corto");
    CHECK(job.start(plan));
    job.wait();
    pg = job.progress();
    CHECK(pg.finished && pg.skipped == 12 && readAll(plan[0].to) == readAll(plan[0].from));

    // Annullamento: niente .part lasciati.
    const auto big = tempDir("copy_big");
    writeFile(big / "PROJECT" / "P" / "TRACK01.WAV", makeWav(WavSpec(1, 48000, 24, 48000 * 120)));  // ~17 MB
    auto bc = scanSdCard(big);
    CHECK(bc.projects.size() == 1);
    if(bc.projects.size() == 1){
        CHECK(job.start(sdCopyPlan(bc.projects[0], pc)));
        job.cancel();
        job.wait();
        pg = job.progress();
        CHECK(!pg.running && (pg.cancelled || pg.finished) && pg.error.empty());
        parts = false;
        for(const auto& e : fs::recursive_directory_iterator(pc)){
            parts = parts || e.path().extension() == ".part";
        }
        CHECK(!parts);
    }
    // Sorgente sparita: errore leggibile.
    std::vector<SdCopyJob::Item> missing{{big / "manca.wav", pc / "manca.wav", 10}};
    CHECK(job.start(missing));
    job.wait();
    pg = job.progress();
    CHECK(!pg.finished && !pg.error.empty());

    fs::remove_all(big);
    fs::remove_all(card);
    fs::remove_all(pc);
}
}  // namespace

/**
 * @brief Esegue tutti i test della scheda SD.
 */
void testSdCard()
{
    testWavHeaders();
    testNamesAndScan();
    testCopy();
}
