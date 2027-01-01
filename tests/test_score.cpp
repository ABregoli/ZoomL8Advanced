// Test dello spartito che segue l'esecuzione: lettura MusicXML (note, voci,
// trasposizione, tempi composti, ritornelli e volte, .mxl), mappa dei tempi,
// inseguitore su audio sintetico (rallentando, fermata e ripresa), modalità
// Libero e Base, collegamento con il motore audio.
#include "AudioApp.h"

#include <chrono>
#include <filesystem>
#include <cmath>
#include <iostream>
#include <sstream>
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
constexpr double kPi = 3.14159265358979323846;

const char* const kSteps[] = {"C", "C", "D", "D", "E", "F", "F", "G", "G", "A", "A", "B"};
const int kAlter[] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};

/**
 * @brief Restituisce l'altezza di una nota in MusicXML.
 * @param midi Nota MIDI.
 * @return L'altezza di una nota in MusicXML.
 */
std::string pitchXml(int midi)
{
    const int pc = midi % 12, oct = midi / 12 - 1;
    std::ostringstream s;
    s << "<pitch><step>" << kSteps[pc] << "</step>";
    if(kAlter[pc]){
        s << "<alter>1</alter>";
    }
    s << "<octave>" << oct << "</octave></pitch>";
    return s.str();
}

/**
 * @brief Melodia di semiminime in 4/4 (divisions 1), una nota per movimento.
 * @param midi Note MIDI.
 * @param bpm Quarti al minuto.
 * @return Testo MusicXML.
 */
std::string melodyXml(const std::vector<int>& midi, double bpm)
{
    std::ostringstream x;
    x << R"(<?xml version="1.0" encoding="UTF-8"?><score-partwise version="4.0">)"
      << "<work><work-title>Prova</work-title></work>"
      << R"(<part-list><score-part id="P1"><part-name>Violino</part-name></score-part></part-list><part id="P1">)";
    for(size_t i = 0; i < midi.size(); i += 4){
        x << "<measure number=\"" << (i / 4 + 1) << "\">";
        if(i == 0){
            x << "<attributes><divisions>1</divisions><time><beats>4</beats><beat-type>4</beat-type></time></attributes>"
              << "<direction><direction-type><rehearsal>A</rehearsal></direction-type><sound tempo=\"" << bpm
              << "\"/></direction>";
        }
        if(i == 32){
            x << "<direction><direction-type><rehearsal>B</rehearsal></direction-type></direction>";
        }
        for(size_t k = i; k < i + 4 && k < midi.size(); ++k){
            x << "<note>" << pitchXml(midi[k]) << "<duration>1</duration><type>quarter</type></note>";
        }
        x << "</measure>";
    }
    x << "</part></score-partwise>";
    return x.str();
}

/**
 * @brief Melodia riproducibile e poco ripetitiva nella prima posizione del violino.
 * @param n Numero di note.
 * @return Note MIDI.
 */
std::vector<int> testMelody(size_t n)
{
    std::vector<int> m;
    uint32_t s = 7;
    int cur = 69;
    for(size_t i = 0; i < n; ++i){
        s = s * 1103515245u + 12345u;
        int step = static_cast<int>((s >> 16) % 9) - 4;
        if(step == 0){
            step = 5;
        }
        cur += step;
        if(cur < 62){
            cur += 12;
        }
        if(cur > 86){
            cur -= 12;
        }
        m.push_back(cur);
    }
    return m;
}

/**
 * @brief Esecuzione sintetica: la nota k parte a startSec[k] e dura durSec[k].
 */
typedef struct Performance
{
    std::vector<float> audio;
    unsigned sr = 48000;
} Performance;

/**
 * @brief Aggiunge una nota sintetica al segnale.
 * @param a Segnale audio.
 * @param sr Frequenza di campionamento in Hz.
 * @param midi Nota MIDI.
 * @param t0 Istante iniziale in secondi.
 * @param dur Durata in secondi.
 */
void addTone(std::vector<float>& a, unsigned sr, double midi, double t0, double dur)
{
    const double hz = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
    const size_t i0 = static_cast<size_t>(t0 * sr), n = static_cast<size_t>(dur * sr);
    if(a.size() < i0 + n){
        a.resize(i0 + n, 0.0f);
    }
    for(size_t i = 0; i < n; ++i){
        const double t = static_cast<double>(i) / sr;
        const double env = std::min({1.0, t / 0.01, (dur - t) / 0.02});
        double v = 0;
        for(int h = 1; h <= 5; ++h){
            v += std::sin(2 * kPi * hz * h * t) / (h * 1.3);
        }
        a[i0 + i] += static_cast<float>(0.15 * env * v);
    }
}

/**
 * @brief Invia audio all'inseguitore fino all'istante indicato.
 * @param f Inseguitore da provare.
 * @param a Segnale audio.
 * @param at Posizione nel segnale, aggiornata.
 * @param untilSec Istante finale in secondi.
 * @param sr Frequenza di campionamento in Hz.
 */
void feed(zl8::ScoreFollower& f, const std::vector<float>& a, size_t& at, double untilSec, unsigned sr)
{
    const size_t end = std::min(a.size(), static_cast<size_t>(untilSec * sr));
    while(at < end){
        const auto n = static_cast<unsigned>(std::min<size_t>(256, end - at));
        f.push(a.data() + at, n);
        at += n;
        f.processNow();
    }
}

/**
 * @brief Verifica la lettura dello spartito.
 */
void testScoreParsing()
{
    // Due parti, accordo, seconda voce con backup, clarinetto in Sib, 6/8.
    const std::string xml = R"(<?xml version="1.0"?>
<score-partwise version="3.1">
  <movement-title>Due parti</movement-title>
  <identification><creator type="composer">Autore</creator></identification>
  <part-list>
    <score-part id="P1"><part-name>Violino</part-name></score-part>
    <score-part id="P2"><part-name>Clarinetto in Sib</part-name></score-part>
  </part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>2</divisions><time><beats>6</beats><beat-type>8</beat-type></time></attributes>
      <direction><direction-type><metronome><beat-unit>quarter</beat-unit><beat-unit-dot/><per-minute>60</per-minute></metronome></direction-type></direction>
      <direction><direction-type><dynamics><mf/></dynamics></direction-type></direction>
      <note><pitch><step>A</step><octave>4</octave></pitch><duration>3</duration></note>
      <note><chord/><pitch><step>C</step><alter>1</alter><octave>5</octave></pitch><duration>3</duration></note>
      <backup><duration>3</duration></backup>
      <note><pitch><step>E</step><octave>4</octave></pitch><duration>1</duration></note>
      <forward><duration>2</duration></forward>
      <note><rest/><duration>3</duration></note>
    </measure>
    <measure number="2">
      <note><grace/><pitch><step>B</step><octave>4</octave></pitch></note>
      <note><pitch><step>B</step><octave>4</octave></pitch><duration>6</duration><tie type="start"/></note>
    </measure>
    <measure number="3">
      <note><pitch><step>B</step><octave>4</octave></pitch><duration>6</duration><tie type="stop"/></note>
    </measure>
  </part>
  <part id="P2">
    <measure number="1">
      <attributes><divisions>1</divisions><transpose><diatonic>-1</diatonic><chromatic>-2</chromatic></transpose></attributes>
      <note><pitch><step>D</step><octave>5</octave></pitch><duration>3</duration></note>
    </measure>
    <measure number="2"><note><rest/><duration>3</duration></note></measure>
    <measure number="3"><note><rest/><duration>3</duration></note></measure>
  </part>
</score-partwise>)";
    zl8::Score sc;
    std::string err;
    std::vector<std::string> warn;
    CHECK(zl8::parseMusicXml(xml, sc, err, &warn));
    CHECK(sc.title == "Due parti");
    CHECK(sc.composer == "Autore");
    CHECK(sc.parts.size() == 2);
    CHECK(sc.parts[1].name == "Clarinetto in Sib");
    CHECK(sc.measures.size() == 3);
    CHECK(sc.measures[0].beats == 6 && sc.measures[0].beatType == 8);
    CHECK(sc.measures[0].conductBeats() == 2);
    CHECK(std::fabs(sc.measures[0].beatUnit() - 1.5) < 1e-9);
    CHECK(std::fabs(sc.measures[1].start - 3.0) < 1e-9);
    CHECK(std::fabs(sc.length() - 9.0) < 1e-9);
    // Metronomo: semiminima puntata = 60 -> 90 quarti al minuto.
    CHECK(std::fabs(sc.bpmAt(0) - 90.0) < 1e-6);
    // Note: A4 + C#5 (accordo), E4 (seconda voce), B4 legato (abbellimento saltato), D5 clarinetto -> C5.
    int a4 = 0, cs5 = 0, e4 = 0, b4 = 0, c5 = 0, tied = 0;
    for(const auto& n : sc.notes){
        a4 += n.midi == 69;
        cs5 += n.midi == 73;
        e4 += n.midi == 64 && std::fabs(n.onset) < 1e-9 && std::fabs(n.dur - 0.5) < 1e-9;
        b4 += n.midi == 71;
        c5 += n.midi == 72 && n.part == 1;
        tied += n.tied;
    }
    CHECK(a4 == 1 && cs5 == 1 && e4 == 1);
    CHECK(b4 == 2 && tied == 1);
    CHECK(c5 == 1);
    CHECK(sc.notes.size() == 6);
    bool dyn = false;
    for(const auto& m : sc.marks){
        dyn = dyn || (m.kind == zl8::ScoreMark::Kind::Dynamic && m.text == "mf");
    }
    CHECK(dyn);

    CHECK(!zl8::parseMusicXml("<html/>", sc, err));
    CHECK(!err.empty());
    CHECK(!zl8::parseMusicXml("<score-partwise><part", sc, err));
    CHECK(!zl8::parseMusicXml("<score-timewise/>", sc, err));
    CHECK(err.find("timewise") != std::string::npos);
}

/**
 * @brief Restituisce uno spartito MusicXML con le battute indicate.
 * @param measures Battute in formato XML.
 * @return Uno spartito MusicXML con le battute indicate.
 */
std::string barsXml(const std::string& measures)
{
    return R"(<score-partwise><part-list><score-part id="P1"><part-name>V</part-name></score-part></part-list><part id="P1">)" +
           measures + "</part></score-partwise>";
}

/**
 * @brief Restituisce una battuta in MusicXML.
 * @param n Numero della battuta.
 * @param extra Elementi XML da aggiungere alla battuta.
 * @param first true per la prima battuta, che contiene gli attributi.
 * @return Una battuta in MusicXML.
 */
std::string bar(int n, const std::string& extra = "", bool first = false)
{
    std::ostringstream s;
    s << "<measure number=\"" << n << "\">";
    if(first){
        s << "<attributes><divisions>1</divisions><time><beats>2</beats><beat-type>4</beat-type></time></attributes>";
    }
    s << extra << "<note>" << pitchXml(60 + n) << "<duration>2</duration></note></measure>";
    return s.str();
}

/**
 * @brief Restituisce i numeri delle battute nell'ordine di esecuzione.
 * @param sc Spartito da usare.
 * @return I numeri delle battute nell'ordine di esecuzione.
 */
std::vector<std::string> order(const zl8::Score& sc)
{
    std::vector<std::string> v;
    for(const auto& m : sc.measures){
        v.push_back(m.number);
    }
    return v;
}

/**
 * @brief Verifica i ritornelli.
 */
void testScoreRepeats()
{
    zl8::Score sc;
    std::string err;
    // |: 1 2 :| 3   ->  1 2 1 2 3
    CHECK(zl8::parseMusicXml(barsXml(bar(1, "<barline location=\"left\"><repeat direction=\"forward\"/></barline>", true) +
                                     bar(2, "<barline location=\"right\"><repeat direction=\"backward\"/></barline>") + bar(3)),
                             sc, err));
    CHECK((order(sc) == std::vector<std::string>{"1", "2", "1", "2", "3"}));
    CHECK(sc.sourceMeasures == 3);
    CHECK(std::fabs(sc.measures[3].start - 6.0) < 1e-9);
    CHECK(sc.findMeasure("3") == 4);
    // Note srotolate: la battuta 1 suona due volte.
    int c61 = 0;
    for(const auto& n : sc.notes){
        c61 += n.midi == 61;
    }
    CHECK(c61 == 2);

    // Senza ritornello d'inizio, con volte: 1 2 [1. 3 :| [2. 4 | 5 -> 1 2 3 1 2 4 5
    CHECK(zl8::parseMusicXml(
        barsXml(bar(1, "", true) + bar(2) +
                bar(3, "<barline location=\"left\"><ending number=\"1\" type=\"start\"/></barline>"
                       "<barline location=\"right\"><ending number=\"1\" type=\"stop\"/><repeat direction=\"backward\"/></barline>") +
                bar(4, "<barline location=\"left\"><ending number=\"2\" type=\"start\"/></barline>"
                       "<barline location=\"right\"><ending number=\"2\" type=\"discontinue\"/></barline>") +
                bar(5)),
        sc, err));
    CHECK((order(sc) == std::vector<std::string>{"1", "2", "3", "1", "2", "4", "5"}));

    // "1, 2" senza il numero di ripetizioni, poi 3: 1 [1.2. 2 :| [3. 3 | 4 -> 1 2 1 2 1 3 4
    CHECK(zl8::parseMusicXml(
        barsXml(bar(1, "", true) +
                bar(2, "<barline location=\"left\"><ending number=\"1, 2\" type=\"start\"/></barline>"
                       "<barline location=\"right\"><ending number=\"1, 2\" type=\"stop\"/><repeat direction=\"backward\"/></barline>") +
                bar(3, "<barline location=\"left\"><ending number=\"3\" type=\"start\"/></barline>"
                       "<barline location=\"right\"><ending number=\"3\" type=\"stop\"/></barline>") +
                bar(4)),
        sc, err));
    CHECK((order(sc) == std::vector<std::string>{"1", "2", "1", "2", "1", "3", "4"}));

    // Dopo l'ultima volta, un ritornello senza inizio scritto riparte da lì e non dal principio.
    CHECK(zl8::parseMusicXml(
        barsXml(bar(1, "", true) +
                bar(2, "<barline location=\"left\"><ending number=\"1\" type=\"start\"/></barline>"
                       "<barline location=\"right\"><ending number=\"1\" type=\"stop\"/><repeat direction=\"backward\"/></barline>") +
                bar(3, "<barline location=\"left\"><ending number=\"2\" type=\"start\"/></barline>"
                       "<barline location=\"right\"><ending number=\"2\" type=\"stop\"/></barline>") +
                bar(4) + bar(5, "<barline location=\"right\"><repeat direction=\"backward\"/></barline>")),
        sc, err));
    CHECK((order(sc) == std::vector<std::string>{"1", "2", "1", "3", "4", "5", "4", "5"}));

    // Ritornello ripetuto 3 volte.
    CHECK(zl8::parseMusicXml(barsXml(bar(1, "", true) + bar(2, "<barline><repeat direction=\"backward\" times=\"3\"/></barline>")),
                             sc, err));
    CHECK(sc.measures.size() == 6);
    // Nessun tempo indicato: 120 con avviso.
    std::vector<std::string> w;
    CHECK(zl8::parseMusicXml(barsXml(bar(1, "", true)), sc, err, &w));
    CHECK(std::fabs(sc.bpmAt(0) - 120.0) < 1e-9);
    CHECK(!w.empty());
}

/**
 * @brief Verifica la mappa dei tempi.
 */
void testScoreTempoMap()
{
    zl8::Score sc;
    sc.measures.push_back({"1", 0, 0, 4, 4, 4});
    sc.measures.push_back({"2", 1, 4, 4, 4, 4});
    sc.tempos = {{0, 60}, {4, 120}};
    CHECK(std::fabs(sc.secondsAt(4) - 4.0) < 1e-9);
    CHECK(std::fabs(sc.secondsAt(6) - 5.0) < 1e-9);
    CHECK(std::fabs(sc.posAtSeconds(5.0) - 6.0) < 1e-9);
    CHECK(std::fabs(sc.posAtSeconds(2.0) - 2.0) < 1e-9);
    CHECK(sc.measureAt(3.99) == 0);
    CHECK(sc.measureAt(4.0) == 1);
    CHECK(sc.measureAt(100) == 1);
}

/**
 * @brief Verifica gli spartiti compressi.
 */
void testScoreMxl()
{
    zl8::Score sc;
    std::string err;
    CHECK(zl8::loadScore(std::filesystem::path(ZL8_TEST_DATA_DIR) / "scala.mxl", sc, err));
    CHECK(err.empty());
    CHECK(sc.title == "Scala");
    CHECK(sc.measures.size() == 2);
    CHECK(sc.notes.size() == 8);
    CHECK(!zl8::loadScore(std::filesystem::path(ZL8_TEST_DATA_DIR) / "non-esiste.mxl", sc, err));
}

/**
 * @brief Restituisce la posizione vera in un istante, in quarti.
 * @param starts Istanti di attacco delle note, in secondi.
 * @param t Istante in secondi.
 * @param lastBpm Tempo dopo l'ultima nota, in quarti al minuto.
 * @return La posizione vera in un istante, in quarti.
 */
double truthPos(const std::vector<double>& starts, double t, double lastBpm)
{
    // Posizione vera (quarti) al secondo t: interpolazione fra gli attacchi.
    for(size_t k = 0; k + 1 < starts.size(); ++k){
        if(t < starts[k + 1]){
            return static_cast<double>(k) + (t - starts[k]) / (starts[k + 1] - starts[k]);
        }
    }
    return static_cast<double>(starts.size() - 1) + (t - starts.back()) * lastBpm / 60.0;
}

/**
 * @brief Verifica l'inseguitore in ascolto.
 */
void testScoreFollowerAudio()
{
    const unsigned sr = 48000;
    const auto mel = testMelody(96);  // 24 battute
    auto sc = std::make_shared<zl8::Score>();
    std::string err;
    CHECK(zl8::parseMusicXml(melodyXml(mel, 100), *sc, err));
    CHECK(sc->measures.size() == 24);

    // Esecuzione: 1 s di silenzio, battute 1-8 a 100, 9-12 rallentando fino a
    // 70, dalla 13 a 70; fermata di 2 s dopo il 2° movimento della battuta 17,
    // poi ripresa da lì.
    std::vector<double> starts;
    std::vector<float> audio;
    double t = 1.0;
    double stopAt = 0, resumeAt = 0;
    for(size_t k = 0; k < mel.size(); ++k){
        double bpm = 100;
        if(k >= 32 && k < 48){
            bpm = 100 - 30.0 * static_cast<double>(k - 32) / 16.0;
        }
        if(k >= 48){
            bpm = 70;
        }
        if(k == 66){  // battuta 17, 3° movimento: i musicisti si fermano
            stopAt = t;
            t += 2.0;
            resumeAt = t;
        }
        const double dur = 60.0 / bpm;
        starts.push_back(t);
        addTone(audio, sr, mel[k], t, dur * 0.95);
        t += dur;
    }
    audio.resize(static_cast<size_t>((t + 0.5) * sr), 0.0f);

    zl8::ScoreFollower f;
    f.prepare(sr);
    f.setScore(sc);
    zl8::FollowSettings st;
    st.mode = zl8::FollowMode::Audio;
    st.input = 0;
    f.setSettings(st);
    CHECK(f.inputChannel() == 0);
    f.start();
    size_t at = 0;
    feed(f, audio, at, 0.9, sr);
    CHECK(f.state().status == zl8::FollowStatus::Waiting);
    CHECK(f.state().pos < 0.1);

    // Controlli durante l'esecuzione: errore medio e massimo.
    double sumErr = 0, maxErr = 0;
    int n = 0;
    for(double check = 4.0; check < stopAt - 0.1; check += 0.25){
        feed(f, audio, at, check, sr);
        const auto s = f.state();
        const double e = std::fabs(s.pos - truthPos(starts, check, 70));
        sumErr += e;
        maxErr = std::max(maxErr, e);
        ++n;
    }
    std::cout << "  inseguitore: errore medio " << sumErr / n << " quarti, massimo " << maxErr << "\n";
    CHECK(sumErr / n < 0.35);
    CHECK(maxErr < 1.0);

    // Dopo il rallentando il tempo stimato è vicino a 70.
    feed(f, audio, at, stopAt - 0.05, sr);
    auto s = f.state();
    std::cout << "  tempo stimato dopo il rallentando: " << s.bpm << " (vero 70)\n";
    CHECK(s.bpm > 60 && s.bpm < 80);
    CHECK(s.status == zl8::FollowStatus::Following);
    CHECK(s.measureNumber == "17");
    CHECK(s.beatsInMeasure == 4);

    // Fermata: dopo il ritardo di riconoscimento la posizione resta ferma
    // vicino al punto in cui hanno smesso.
    feed(f, audio, at, stopAt + 1.0, sr);
    s = f.state();
    CHECK(s.status == zl8::FollowStatus::Stopped);
    CHECK(std::fabs(s.pos - 66.0) < 1.0);
    const double held = s.pos;
    feed(f, audio, at, resumeAt - 0.05, sr);
    s = f.state();
    CHECK(s.status == zl8::FollowStatus::Stopped);
    CHECK(std::fabs(s.pos - held) < 1e-9);

    // Ripresa: segue di nuovo.
    feed(f, audio, at, resumeAt + 2.5, sr);
    s = f.state();
    const double truth = truthPos(starts, resumeAt + 2.5, 70);
    std::cout << "  dopo la ripresa: " << s.pos << " (vero " << truth << ")\n";
    CHECK(s.status == zl8::FollowStatus::Following);
    CHECK(std::fabs(s.pos - truth) < 0.75);

    // Fino alla fine.
    feed(f, audio, at, t + 0.5, sr);
    s = f.state();
    CHECK(s.pos > 94.0);

    // Vai a una battuta: si riparte da lì in attesa del suono.
    f.locate(sc->measures[static_cast<size_t>(sc->findMeasure("5"))].start);
    f.processNow();
    s = f.state();
    CHECK(s.measureNumber == "5");
    CHECK(s.beat == 1);
}

/**
 * @brief Verifica l'inseguitore con la base e a tempo fisso.
 */
void testScoreFollowerClocks()
{
    auto sc = std::make_shared<zl8::Score>();
    std::string err;
    CHECK(zl8::parseMusicXml(melodyXml(testMelody(16), 120), *sc, err));
    zl8::ScoreFollower f;
    CHECK(f.state().status == zl8::FollowStatus::NoScore);
    f.setScore(sc);
    zl8::FollowSettings st;
    st.mode = zl8::FollowMode::Backing;
    st.backingOffsetSec = 1.0;
    f.setSettings(st);
    CHECK(f.inputChannel() == zl8::kFollowInputNone);
    f.setBackingClock(0.5, true);
    CHECK(f.state().status == zl8::FollowStatus::Waiting);
    f.setBackingClock(3.25, true);  // 2,25 s dopo l'inizio a 120 = 4,5 quarti
    auto s = f.state();
    CHECK(s.status == zl8::FollowStatus::Following);
    CHECK(std::fabs(s.pos - 4.5) < 1e-6);
    CHECK(s.measureNumber == "2");
    CHECK(s.beat == 1);
    CHECK(std::fabs(s.beatPhase - 0.5) < 1e-6);
    CHECK(std::fabs(s.beatSec - 0.5) < 1e-6);
    CHECK(s.rehearsal == "A");
    f.setBackingClock(3.25, false);
    CHECK(f.state().status == zl8::FollowStatus::Stopped);

    // Libero al doppio del tempo: in 0,25 s circa un quarto.
    st.mode = zl8::FollowMode::Free;
    st.freeTempo = 2.0f;
    f.setSettings(st);
    f.locate(0);
    f.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    s = f.state();
    CHECK(s.status == zl8::FollowStatus::Following);
    CHECK(s.pos > 0.8 && s.pos < 1.6);
    CHECK(std::fabs(s.bpm - 240) < 1e-6);
    f.stop();
    const double p = f.state().pos;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(std::fabs(f.state().pos - p) < 1e-9);
    CHECK(f.state().status == zl8::FollowStatus::Stopped);
}

/**
 * @brief Verifica l'inseguitore nel motore.
 */
void testEngineFollower()
{
    zl8::AudioEngine eng;
    const unsigned nIn = 4, nOut = 2, frames = 256;
    eng.prepare(48000, frames, nIn, nOut);
    auto sc = std::make_shared<zl8::Score>();
    std::string err;
    CHECK(zl8::parseMusicXml(melodyXml(testMelody(8), 100), *sc, err));
    auto& f = eng.follower();
    f.setScore(sc);
    zl8::FollowSettings st;
    st.input = 2;
    f.setSettings(st);
    f.start();
    std::vector<float> in(static_cast<size_t>(nIn) * frames, 0.0f), out(static_cast<size_t>(nOut) * frames);
    for(unsigned i = 0; i < frames; ++i){
        in[2 * frames + i] = 0.3f * static_cast<float>(std::sin(2 * kPi * 440.0 * i / 48000.0));
    }
    unsigned steps = 0;
    for(int b = 0; b < 40; ++b){
        eng.process(in.data(), out.data(), frames, false, false);
        steps += f.processNow();
    }
    CHECK(steps >= 9);
    CHECK(f.state().levelDb > -20.0f);
    CHECK(f.state().status == zl8::FollowStatus::Following);
    // Ingresso inesistente: nessun campione.
    st.input = 30;
    f.setSettings(st);
    for(int b = 0; b < 10; ++b){
        eng.process(in.data(), out.data(), frames, false, false);
    }
    CHECK(f.processNow() == 0);
}


/**
 * @brief Misura l'inseguimento di un'esecuzione stonata.
 *
 * Esecuzione stonata (tutto 'detune' semitoni crescente) con una nota sbagliata (+2 semitoni) ogni
 * 'wrongEvery' e un rallentando da 100 a 80.
 * @param tolerance Tolleranza sulle note in semitoni.
 * @param tempoOut Tempo finale stimato.
 * @param detune Scarto dell'intonazione in semitoni.
 * @param wrongEvery Intervallo fra le note sbagliate, 0 per nessuna.
 * @return Scarto medio della posizione, in quarti.
 */
double followDetuned(float tolerance, double& tempoOut, double detune, int wrongEvery)
{
    const unsigned sr = 48000;
    const auto mel = testMelody(64);
    auto sc = std::make_shared<zl8::Score>();
    std::string err;
    zl8::parseMusicXml(melodyXml(mel, 100), *sc, err);
    std::vector<double> starts;
    std::vector<float> audio;
    double t = 1.0;
    for(size_t k = 0; k < mel.size(); ++k){
        const double bpm = k < 24 ? 100.0 : std::max(80.0, 100.0 - 20.0 * static_cast<double>(k - 24) / 16.0);
        const double dur = 60.0 / bpm;
        starts.push_back(t);
        const double pitch = mel[k] + detune + (wrongEvery > 0 && static_cast<int>(k % static_cast<size_t>(wrongEvery)) == 3 ? 2.0 : 0.0);
        addTone(audio, sr, pitch, t, dur * 0.95);
        t += dur;
    }
    zl8::ScoreFollower f;
    f.prepare(sr);
    f.setScore(sc);
    zl8::FollowSettings st;
    st.toleranceSemi = tolerance;
    f.setSettings(st);
    f.start();
    size_t at = 0;
    double sum = 0;
    int n = 0;
    for(double check = 3.0; check < t - 0.3; check += 0.25){
        feed(f, audio, at, check, sr);
        sum += std::fabs(f.state().pos - truthPos(starts, check, 80));
        ++n;
    }
    tempoOut = f.state().bpm;
    return sum / n;
}

/**
 * @brief Verifica la tolleranza sulle note.
 */
void testScoreTolerance()
{
    double tempo0 = 0, tempo2 = 0;
    // Quasi mezzo semitono crescente (strumento accordato a La 452 Hz) e una
    // nota sbagliata ogni 4: il direttore non si blocca e segue il rallentando.
    const double e0 = followDetuned(0.0f, tempo0, 0.45, 4);
    const double e2 = followDetuned(2.0f, tempo2, 0.45, 4);
    std::cout << "  stonato + note sbagliate: errore medio " << e0 << " quarti (tolleranza 0), " << e2
              << " (tolleranza 2); tempo " << tempo2 << " (vero 80)\n";
    CHECK(e0 < 0.8);
    CHECK(e2 < 0.5);
    CHECK(tempo2 > 72 && tempo2 < 90);
    // Intonato, una nota sbagliata ogni 7.
    double tp = 0;
    CHECK(followDetuned(1.0f, tp, 0.0, 7) < 0.35);
    CHECK(tp > 72 && tp < 88);

    // Impostazioni: limiti e cambio di tolleranza senza perdere la posizione.
    zl8::ScoreFollower f;
    zl8::FollowSettings st;
    st.toleranceSemi = 9.0f;
    st.fixedBpm = 1000.0f;
    f.setSettings(st);
    CHECK(f.settings().toleranceSemi == 3.0f);
    CHECK(f.settings().fixedBpm == 400.0f);
    st.fixedBpm = -5.0f;
    f.setSettings(st);
    CHECK(f.settings().fixedBpm == 0.0f);
    auto sc = std::make_shared<zl8::Score>();
    std::string err;
    CHECK(zl8::parseMusicXml(melodyXml(testMelody(16), 100), *sc, err));
    f.setScore(sc);
    f.processNow();
    f.locate(6.0);
    f.processNow();
    st.toleranceSemi = 0.5f;
    f.setSettings(st);
    f.processNow();
    CHECK(std::fabs(f.state().pos - 6.0) < 0.1);
}

/**
 * @brief Verifica il tempo fisso.
 */
void testScoreFixedTempo()
{
    // Ascolto spento: il direttore va ai BPM impostati, non a quelli scritti.
    auto sc = std::make_shared<zl8::Score>();
    std::string err;
    CHECK(zl8::parseMusicXml(melodyXml(testMelody(16), 120), *sc, err));
    zl8::ScoreFollower f;
    f.setScore(sc);
    zl8::FollowSettings st;
    st.mode = zl8::FollowMode::Free;
    st.fixedBpm = 60.0f;
    f.setSettings(st);
    CHECK(f.inputChannel() == zl8::kFollowInputNone);  // nessun ascolto
    f.locate(0);
    f.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    auto s = f.state();
    CHECK(s.status == zl8::FollowStatus::Following);
    CHECK(s.pos > 0.4 && s.pos < 0.75);  // 60 BPM: mezzo movimento in 0,5 s
    CHECK(std::fabs(s.bpm / s.beatUnit - 60.0) < 1e-6);
    CHECK(std::fabs(s.scoreBpm - 120.0) < 1e-6);
    CHECK(std::fabs(s.beatSec - 1.0) < 1e-6);
    // Passando all'ascolto la posizione resta quella raggiunta.
    st.mode = zl8::FollowMode::Audio;
    f.setSettings(st);
    CHECK(f.state().pos > 0.4);
    st.mode = zl8::FollowMode::Free;
    f.setSettings(st);
    f.stop();
    // Arrivati in fondo, AVVIA riparte dall'inizio.
    f.locate(sc->length());
    f.start();
    s = f.state();
    CHECK(s.status == zl8::FollowStatus::Following && s.pos < 1.0);
    f.stop();

    // 6/8: il movimento diretto è la semiminima puntata (1,5 quarti).
    auto six = std::make_shared<zl8::Score>();
    CHECK(zl8::parseMusicXml(barsXml("<measure number=\"1\"><attributes><divisions>2</divisions><time><beats>6</beats>"
                                     "<beat-type>8</beat-type></time></attributes><note>" +
                                     pitchXml(69) +
                                     "<duration>6</duration></note></measure><measure number=\"2\"><note>" + pitchXml(71) +
                                     "<duration>6</duration></note></measure>"),
                             *six, err));
    f.setScore(six);
    st.fixedBpm = 120.0f;  // 2 movimenti al secondo = 3 quarti al secondo
    f.setSettings(st);
    f.locate(0);
    f.start();
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    s = f.state();
    CHECK(s.pos > 1.1 && s.pos < 1.6);
    CHECK(s.beatsInMeasure == 2);
    CHECK(std::fabs(s.beatSec - 0.5) < 1e-6);
    f.stop();
}

}  // namespace

/**
 * @brief Verifica lo spartito nei profili.
 */
void testScoreProfile();
/**
 * @brief Esegue tutti i test dello spartito.
 */
void testScore()
{
    testScoreParsing();
    testScoreRepeats();
    testScoreTempoMap();
    testScoreMxl();
    testScoreFollowerAudio();
    testScoreFollowerClocks();
    testEngineFollower();
    testScoreTolerance();
    testScoreFixedTempo();
    testScoreProfile();
}

void testScoreProfile()
{
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "zl8_score_profile";
    fs::remove_all(dir);
    fs::create_directories(dir / "Spartiti");
    fs::copy_file(fs::path(ZL8_TEST_DATA_DIR) / "scala.mxl", dir / "Spartiti" / "scala.mxl");
    zl8::SongProfile p;
    p.name = "Brano";
    p.score.file = dir / "Spartiti" / "scala.mxl";
    p.score.follow.mode = zl8::FollowMode::Backing;
    p.score.follow.input = zl8::kFollowInputMaster;
    p.score.follow.partMask = 0b101;
    p.score.follow.gateDb = -40;
    p.score.follow.stopSec = 1.5f;
    p.score.follow.backingOffsetSec = 2.5;
    p.score.follow.freeTempo = 0.8f;
    p.score.follow.toleranceSemi = 2.5f;
    p.score.follow.fixedBpm = 72.0f;
    const std::string text = zl8::profileToJson(p, dir);
    CHECK(text.find("Spartiti/scala.mxl") != std::string::npos);  // relativo alla cartella del profilo
    zl8::SongProfile q;
    std::string err;
    CHECK(zl8::profileFromJson(text, dir, q, err));
    CHECK(q.score.file == p.score.file);
    CHECK(q.score.follow.mode == zl8::FollowMode::Backing);
    CHECK(q.score.follow.input == zl8::kFollowInputMaster);
    CHECK(q.score.follow.partMask == 0b101);
    CHECK(std::fabs(q.score.follow.gateDb + 40) < 1e-6);
    CHECK(std::fabs(q.score.follow.stopSec - 1.5f) < 1e-6);
    CHECK(std::fabs(q.score.follow.backingOffsetSec - 2.5) < 1e-9);
    CHECK(std::fabs(q.score.follow.freeTempo - 0.8f) < 1e-6);
    CHECK(std::fabs(q.score.follow.toleranceSemi - 2.5f) < 1e-6);
    CHECK(std::fabs(q.score.follow.fixedBpm - 72.0f) < 1e-6);
    CHECK(zl8::missingFiles(q).empty());
    // Profili vecchi senza spartito: nessun file, impostazioni predefinite.
    zl8::SongProfile old;
    CHECK(zl8::profileFromJson(R"({"format":"ZoomL8Advanced.SongProfile","version":1,"name":"X"})", dir, old, err));
    CHECK(old.score.file.empty());
    CHECK(old.score.follow.mode == zl8::FollowMode::Audio);
    // Esportazione: lo spartito viene copiato accanto al profilo.
    zl8::ProfileStore store(dir / "Songs");
    CHECK(store.save(p, err));
    fs::path outDir;
    CHECK(store.exportTo("Brano", dir / "Export", outDir, err));
    CHECK(fs::exists(outDir / "Audio" / "scala.mxl"));
    fs::remove_all(dir);
}
