// Test dell'accordatore: nomi delle note, lettura rispetto a nota, corda e
// trasposizione, rilevamento dell'altezza (seni, onde ricche di armonici,
// fondamentale debole, rumore, 44.1 e 96 kHz), smussatura e tenuta, soglia,
// impostazioni JSON, collegamento con il motore audio.
#include "AudioApp.h"

#include <chrono>
#include <cmath>
#include <iostream>
#include <random>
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

/**
 * @brief Restituisce lo scarto fra due frequenze, in cent.
 * @param hz Frequenza in Hz.
 * @param ref Frequenza di riferimento in Hz.
 * @return Lo scarto fra due frequenze, in cent.
 */
double centsOff(double hz, double ref)
{
    return 1200.0 * std::log2(hz / ref);
}

/**
 * @brief Somma di armonici con le ampiezze date (amps[0] = fondamentale).
 * @param hz Frequenza in Hz.
 * @param sr Frequenza di campionamento in Hz.
 * @param n Numero di campioni.
 * @param amps Ampiezze degli armonici, a partire dalla fondamentale.
 * @param level Livello del segnale.
 * @return Campioni generati.
 */
std::vector<float> tone(double hz, unsigned sr, size_t n, const std::vector<double>& amps, double level = 0.3)
{
    std::vector<float> x(n);
    for(size_t i = 0; i < n; ++i){
        double v = 0;
        for(size_t k = 0; k < amps.size(); ++k){
            v += amps[k] * std::sin(2 * kPi * hz * (k + 1) * i / sr + 0.7 * k);
        }
        x[i] = static_cast<float>(level * v);
    }
    return x;
}

/**
 * @brief Verifica i nomi delle note.
 */
void testNoteNames()
{
    using zl8::TunerNotation;
    CHECK(zl8::tunerNoteName(69, TunerNotation::Italian) == "La4");
    CHECK(zl8::tunerNoteName(69, TunerNotation::English) == "A4");
    CHECK(zl8::tunerNoteName(60, TunerNotation::Italian) == "Do4");
    CHECK(zl8::tunerNoteName(55, TunerNotation::Italian) == "Sol3");
    CHECK(zl8::tunerNoteName(61, TunerNotation::English) == "C#4");
    CHECK(zl8::tunerNoteName(23, TunerNotation::Italian) == "Si0");
    CHECK(zl8::tunerNoteName(70, TunerNotation::Italian, false) == "La#");
    CHECK(std::fabs(zl8::tunerNoteHz(69, 440) - 440) < 1e-9);
    CHECK(std::fabs(zl8::tunerNoteHz(57, 442) - 221) < 1e-9);
    CHECK(zl8::tunerInstruments().size() >= 10);
    CHECK(zl8::tunerInstruments()[0].strings.empty());
    CHECK(zl8::tunerTransposes()[0].semitones == 0);
}

/**
 * @brief Verifica le letture dell'accordatore.
 */
void testReading()
{
    zl8::TunerSettings s;
    auto r = zl8::tunerRead(440.0, s);
    CHECK(r.midi == 69 && r.written == 69 && r.string == -1);
    CHECK(std::fabs(r.cents) < 0.01f);
    r = zl8::tunerRead(446.0, s);
    CHECK(r.midi == 69 && std::fabs(r.cents - 23.45f) < 0.1f);
    r = zl8::tunerRead(430.0, s);
    CHECK(r.midi == 69 && r.cents < -39.0f && r.cents > -41.0f);
    // La di riferimento a 442 Hz.
    s.referenceHz = 442;
    r = zl8::tunerRead(442.0, s);
    CHECK(r.midi == 69 && std::fabs(r.cents) < 0.01f && std::fabs(r.targetHz - 442) < 1e-6);
    r = zl8::tunerRead(440.0, s);
    CHECK(r.cents < -7.0f && r.cents > -9.0f);
    // Violino, corda automatica: la più vicina, anche lontana più di mezzo tono.
    s.referenceHz = 440;
    s.instrument = 1;
    r = zl8::tunerRead(196.0, s);
    CHECK(r.string == 0 && r.midi == 55 && std::fabs(r.cents) < 1.0f);
    r = zl8::tunerRead(659.26, s);
    CHECK(r.string == 3 && r.midi == 76);
    r = zl8::tunerRead(415.3, s);  // Sol#4: un semitono sotto il La
    CHECK(r.string == 2 && r.cents < -99.0f && r.cents > -101.0f);
    // Corda scelta a mano: lo scarto è sempre da quella corda.
    s.string = 0;
    r = zl8::tunerRead(220.0, s);
    CHECK(r.string == 0 && r.midi == 55 && r.cents > 199.0f && r.cents < 201.0f);
    // Strumento in Sib: il Sib reale si legge Do.
    s = {};
    s.transpose = 1;
    r = zl8::tunerRead(466.16, s);
    CHECK(r.midi == 70 && r.written == 72);
    // Valori fuori misura non escono dagli elenchi.
    s.instrument = -3;
    s.transpose = -5;
    r = zl8::tunerRead(110.0, s);
    CHECK(r.midi == 45 && r.written == 45);
    CHECK(zl8::tunerRead(0.0, s).cents == 0.0f);
}

/**
 * @brief Verifica il rilevatore di altezza.
 */
void testDetector()
{
    for(unsigned sr : {44100u, 48000u, 96000u}){
        zl8::PitchDetector d;
        d.prepare(sr, static_cast<unsigned>(sr * 0.085));
        CHECK(d.frameSize() >= sr * 0.085);
        float clarity = 0;
        for(double hz : {30.87, 41.2, 82.41, 110.0, 196.0, 293.66, 440.0, 659.26, 1318.5, 2637.0, 3951.0}){
            auto x = tone(hz, sr, d.frameSize(), {1.0});
            const double got = d.detect(x.data(), clarity);
            const bool ok = got > 0 && std::fabs(centsOff(got, hz)) < 1.0 && clarity > 0.95f;
            CHECK(ok);
            if(!ok){
                std::cerr << "  seno " << hz << " Hz a " << sr << ": " << got << " Hz, chiarezza " << clarity << "\n";
            }
        }
    }
    zl8::PitchDetector d;
    d.prepare(48000, 4080);
    CHECK(d.frameSize() == 4096);
    float clarity = 0;
    // Dente di sega (violino con l'arco): l'ottava giusta.
    for(double hz : {196.0, 440.0, 55.0}){
        std::vector<double> amps;
        for(int k = 1; k <= 20; ++k){
            amps.push_back(1.0 / k);
        }
        auto x = tone(hz, 48000, d.frameSize(), amps, 0.2);
        const double got = d.detect(x.data(), clarity);
        CHECK(std::fabs(centsOff(got, hz)) < 2.0);
    }
    // Fondamentale quasi assente (piezo, basso su casse piccole): 110 Hz, non 220.
    {
        auto x = tone(110.0, 48000, d.frameSize(), {0.05, 1.0, 0.8, 0.6, 0.4});
        const double got = d.detect(x.data(), clarity);
        CHECK(std::fabs(centsOff(got, 110.0)) < 2.0);
    }
    // Leggermente stonato: si vedono i cent.
    {
        auto x = tone(440.0 * std::pow(2.0, 7.0 / 1200.0), 48000, d.frameSize(), {1.0, 0.5, 0.3});
        const double got = d.detect(x.data(), clarity);
        CHECK(std::fabs(centsOff(got, 440.0) - 7.0) < 0.5);
    }
    // Rumore bianco e silenzio: niente altezza credibile.
    {
        std::mt19937 rng(7);
        std::normal_distribution<float> nd(0.0f, 0.2f);
        std::vector<float> x(d.frameSize());
        for(auto& v : x){
            v = nd(rng);
        }
        const double got = d.detect(x.data(), clarity);
        CHECK(got == 0 || clarity < 0.8f);
        std::fill(x.begin(), x.end(), 0.0f);
        CHECK(d.detect(x.data(), clarity) == 0 && clarity == 0);
    }
    // Fuori dall'intervallo richiesto: nessuna lettura.
    {
        auto x = tone(60.0, 48000, d.frameSize(), {1.0});
        CHECK(d.detect(x.data(), clarity, 100.0f, 2000.0f) == 0);
    }
    zl8::PitchDetector empty;
    CHECK(empty.detect(nullptr, clarity) == 0);
}

/**
 * @brief Invia audio all'accordatore ed esegue l'analisi.
 * @param t Accordatore da provare.
 * @param x Segnale audio.
 * @param block Campioni per blocco.
 */
void feed(zl8::Tuner& t, const std::vector<float>& x, unsigned block = 256)
{
    for(size_t i = 0; i + block <= x.size(); i += block){
        t.push(x.data() + i, block);
        t.processNow();
    }
}

/**
 * @brief Verifica l'accordatore su un segnale continuo.
 */
void testTunerStream()
{
    zl8::Tuner t;
    t.prepare(48000);
    zl8::TunerSettings s;
    s.input = 1;
    t.setSettings(s);
    auto sig = tone(445.0, 48000, 48000 / 2, {1.0, 0.4, 0.2});
    // Spento: il callback non copia nulla.
    CHECK(t.inputChannel() == zl8::kFollowInputNone);
    feed(t, sig);
    CHECK(!t.state().active);
    t.setEnabled(true);
    CHECK(t.inputChannel() == 1);
    feed(t, sig);
    auto st = t.state();
    CHECK(st.active && !st.held);
    CHECK(st.reading.midi == 69);
    CHECK(std::fabs(st.reading.cents - 19.56f) < 0.5f);
    CHECK(st.levelDb > -20.0f && st.clarity > 0.9f);
    CHECK(st.serial > 0);
    // Cambio di nota: la media riparte subito (niente scivolata lenta).
    feed(t, tone(196.0, 48000, 48000 / 4, {1.0, 0.5}));
    st = t.state();
    CHECK(st.reading.midi == 55 && std::fabs(st.reading.cents) < 1.0f);
    // Silenzio: la lettura resta (tenuta) poi sparisce.
    feed(t, std::vector<float>(48000 / 4, 0.0f));
    st = t.state();
    CHECK(st.active && st.held && st.reading.midi == 55);
    std::this_thread::sleep_for(std::chrono::milliseconds(1600));
    feed(t, std::vector<float>(48000 / 10, 0.0f));
    CHECK(!t.state().active);
    // Sotto la soglia: nessuna lettura.
    s.gateDb = -30;
    t.setSettings(s);
    feed(t, tone(440.0, 48000, 48000 / 4, {1.0}, 0.005));
    CHECK(!t.state().active && t.state().levelDb < -30.0f);
    // Impostazioni nuove: la lettura usa strumento e riferimento nuovi.
    s.gateDb = -60;
    s.instrument = 5;  // chitarra
    t.setSettings(s);
    feed(t, tone(82.0, 48000, 48000 / 2, {0.6, 1.0, 0.5, 0.3}));
    st = t.state();
    CHECK(st.active && st.reading.string == 0 && st.reading.midi == 40 && st.reading.cents < -5.0f);
    t.setEnabled(false);
    t.processNow();
    CHECK(!t.state().active);
}

/**
 * @brief Verifica il salvataggio delle impostazioni dell'accordatore.
 */
void testTunerJson()
{
    zl8::TunerSettings s;
    s.input = 5;
    s.referenceHz = 442;
    s.instrument = 3;
    s.string = 2;
    s.transpose = 3;
    s.notation = zl8::TunerNotation::English;
    s.toleranceCents = 5;
    s.gateDb = -50;
    zl8::TunerSettings r;
    CHECK(zl8::tunerSettingsFromJson(zl8::tunerSettingsToJson(s), r));
    CHECK(r.input == 5 && r.referenceHz == 442.0f && r.instrument == 3 && r.string == 2 && r.transpose == 3);
    CHECK(r.notation == zl8::TunerNotation::English && r.toleranceCents == 5.0f && r.gateDb == -50.0f);
    CHECK(!zl8::tunerSettingsFromJson("{}", r));
    CHECK(!zl8::tunerSettingsFromJson("non json", r));
    CHECK(!zl8::tunerSettingsFromJson(R"({"format":"ZoomL8Advanced.Tuner","input":"x"})", r));
    CHECK(zl8::tunerSettingsFromJson(R"({"format":"ZoomL8Advanced.Tuner","referenceHz":1000,"instrument":1,"string":9})", r));
    CHECK(r.referenceHz == 466.0f && r.instrument == 1 && r.string == 3);
}

/**
 * @brief Verifica l'accordatore nel motore.
 */
void testEngineTuner()
{
    zl8::AudioEngine eng;
    const unsigned nIn = 4, nOut = 2, frames = 256;
    eng.prepare(48000, frames, nIn, nOut);
    auto& t = eng.tuner();
    zl8::TunerSettings s;
    s.input = 3;
    t.setSettings(s);
    t.setEnabled(true);
    std::vector<float> in(static_cast<size_t>(nIn) * frames, 0.0f), out(static_cast<size_t>(nOut) * frames);
    unsigned steps = 0;
    for(int b = 0; b < 100; ++b){
        for(unsigned i = 0; i < frames; ++i){
            in[3 * frames + i] = 0.3f * static_cast<float>(std::sin(2 * kPi * 329.63 * (b * frames + i) / 48000.0));
        }
        eng.process(in.data(), out.data(), frames, false, false);
        steps += t.processNow();
    }
    CHECK(steps >= 20);
    CHECK(t.state().active && t.state().reading.midi == 64);
    // Ingresso inesistente: nessun campione.
    s.input = 30;
    t.setSettings(s);
    for(int b = 0; b < 10; ++b){
        eng.process(in.data(), out.data(), frames, false, false);
    }
    CHECK(t.processNow() == 0);
    t.setEnabled(false);
}

}  // namespace

/**
 * @brief Esegue tutti i test dell'accordatore.
 */
void testTuner()
{
    testNoteNames();
    testReading();
    testDetector();
    testTunerStream();
    testTunerJson();
    testEngineTuner();
}
