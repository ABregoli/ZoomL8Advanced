// Test degli effetti d'insert (violino elettrico): catena spenta e neutra,
// compressore, corpo acustico, drive (armoniche pari/dispari), delay,
// riverbero, chorus, dissolvenze senza click, JSON, preset, mixer e motore.
#include "AudioApp.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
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
constexpr double kFs = 48000;

/**
 * @brief Elabora un segnale a blocchi di 256 campioni.
 * @param fx Impostazioni della catena di effetti.
 * @param in Segnale di ingresso.
 * @return Segnale elaborato.
 */
std::vector<float> run(zl8::FxChain& fx, const std::vector<float>& in)
{
    std::vector<float> out(in.size());
    for(size_t i = 0; i < in.size(); i += 256){
        const auto n = static_cast<unsigned>(std::min<size_t>(256, in.size() - i));
        fx.process(in.data() + i, out.data() + i, n);
    }
    return out;
}

/**
 * @brief Genera una sinusoide.
 * @param hz Frequenza in Hz.
 * @param amp Ampiezza del segnale.
 * @param n Numero di campioni.
 * @return Campioni generati.
 */
std::vector<float> sine(double hz, float amp, size_t n)
{
    std::vector<float> v(n);
    for(size_t i = 0; i < n; ++i){
        v[i] = amp * static_cast<float>(std::sin(2 * kPi * hz * static_cast<double>(i) / kFs));
    }
    return v;
}

/**
 * @brief Rumore pseudo-casuale riproducibile in [-a, a].
 * @param amp Ampiezza del segnale.
 * @param n Numero di campioni.
 * @return Campioni generati.
 */
std::vector<float> noise(float amp, size_t n)
{
    std::vector<float> v(n);
    uint32_t s = 12345;
    for(auto& x : v){
        s = s * 1664525u + 1013904223u;
        x = amp * (static_cast<float>(s >> 8) / 8388608.0f - 1.0f);
    }
    return v;
}

/**
 * @brief Restituisce il valore efficace di un tratto del segnale.
 * @param v Campioni da esaminare.
 * @param from Primo campione dell'intervallo.
 * @param to Campione finale escluso.
 * @return Il valore efficace di un tratto del segnale.
 */
double rms(const std::vector<float>& v, size_t from, size_t to)
{
    double s = 0;
    for(size_t i = from; i < to; ++i){
        s += double(v[i]) * v[i];
    }
    return std::sqrt(s / double(std::max<size_t>(1, to - from)));
}

/**
 * @brief Ampiezza di una frequenza (Goertzel) nel tratto [from, to).
 * @param v Campioni da esaminare.
 * @param from Primo campione dell'intervallo.
 * @param to Campione finale escluso.
 * @param hz Frequenza in Hz.
 * @return Ampiezza della frequenza.
 */
double toneAmp(const std::vector<float>& v, size_t from, size_t to, double hz)
{
    const double w = 2 * kPi * hz / kFs, c = 2 * std::cos(w);
    double s1 = 0, s2 = 0;
    for(size_t i = from; i < to; ++i){
        const double s0 = v[i] + c * s1 - s2;
        s2 = s1;
        s1 = s0;
    }
    const double re = s1 - s2 * std::cos(w), im = s2 * std::sin(w);
    return 2 * std::sqrt(re * re + im * im) / double(to - from);
}

/**
 * @brief Indica se tutti i campioni sono finiti.
 * @param v Campioni da esaminare.
 * @return true se tutti i campioni sono finiti, altrimenti false.
 */
bool allFinite(const std::vector<float>& v)
{
    return std::all_of(v.begin(), v.end(), [](float x) { return std::isfinite(x); });
}

/**
 * @brief Restituisce la differenza massima fra campioni vicini.
 * @param v Campioni da esaminare.
 * @return La differenza massima fra campioni vicini.
 */
float maxStep(const std::vector<float>& v)
{
    float m = 0;
    for(size_t i = 1; i < v.size(); ++i){
        m = std::max(m, std::fabs(v[i] - v[i - 1]));
    }
    return m;
}

/**
 * @brief Crea una catena di effetti già preparata.
 * @param s Impostazioni della catena di effetti.
 * @return Catena pronta.
 */
zl8::FxChain makeChain(const zl8::FxSettings& s)
{
    zl8::FxChain fx;
    fx.prepare(kFs);
    fx.setTarget(s);
    return fx;
}
}  // namespace

/**
 * @brief Verifica che la catena spenta non cambi il segnale.
 */
static void testFxNeutral()
{
    // Catena spenta: uscita identica all'ingresso, nessun lavoro.
    zl8::FxSettings s;
    auto fx = makeChain(s);
    CHECK(!fx.active());
    const auto in = noise(0.5f, 4800);
    CHECK(run(fx, in) == in);

    // Catena accesa senza blocchi e a 0 dB: identica (dopo la dissolvenza è esatta).
    s.enabled = true;
    fx.setTarget(s);
    CHECK(fx.active());
    const auto out = run(fx, in);
    CHECK(out == in);

    // Guadagno d'ingresso +6 dB.
    s.inputDb = 6.0206f;
    fx.setTarget(s);
    const auto big = run(fx, std::vector<float>(48000, 0.1f));
    CHECK(std::fabs(big.back() - 0.2f) < 1e-3f);

    // Spenta di nuovo: torna diretta dopo la dissolvenza e smette di lavorare.
    s.enabled = false;
    fx.setTarget(s);
    run(fx, in);
    CHECK(!fx.active());
}

/**
 * @brief Verifica il compressore.
 */
static void testFxCompressor()
{
    zl8::FxSettings s;
    s.enabled = true;
    s.comp.on = true;
    s.comp.thresholdDb = -30;
    s.comp.ratio = 10;
    s.comp.attackMs = 2;
    s.comp.makeupDb = 0;
    auto fx = makeChain(s);
    const auto in = sine(440, 0.5f, 48000);
    const auto out = run(fx, in);
    // -6 dBFS con soglia -30 e rapporto 10:1: circa 24 dB in meno.
    CHECK(rms(out, 24000, 48000) < 0.25 * rms(in, 24000, 48000));
    CHECK(fx.gainReductionDb() < -15.0f);
    // Sotto la soglia: nessuna riduzione.
    const auto quiet = run(fx, sine(440, 0.01f, 48000));
    CHECK(std::fabs(rms(quiet, 24000, 48000) - 0.01 / std::sqrt(2.0)) < 0.001);
}

/**
 * @brief Verifica il corpo acustico.
 */
static void testFxBody()
{
    zl8::FxSettings s;
    s.enabled = true;
    s.body.on = true;
    s.body.mix = 1.0f;
    s.body.piezo = 1.0f;
    auto at = [&](double hz) {
        auto fx = makeChain(s);
        return toneAmp(run(fx, sine(hz, 0.1f, 48000)), 24000, 48000, hz);
    };
    // Un modo del corpo (B1+ ~540 Hz) suona più forte di una zona fra i modi
    // dove il piezo è anche corretto (1300 Hz nasale).
    CHECK(at(540) > 2.0 * at(1300));
    // Viola (corpo più grande): risonanza principale più bassa.
    s.body.model = zl8::BodyModel::Viola;
    CHECK(at(460) > at(540));
    // Livello complessivo simile al diretto (normalizzazione): entro +/- 8 dB.
    s.body.model = zl8::BodyModel::Violin;
    auto fx = makeChain(s);
    const auto in = noise(0.2f, 96000);
    const auto out = run(fx, in);
    const double ratio = rms(out, 48000, 96000) / rms(in, 48000, 96000);
    CHECK(ratio > 0.4 && ratio < 2.5);
    CHECK(allFinite(out));
    // Mix 0 e piezo 0: corpo neutro.
    s.body.mix = 0;
    s.body.piezo = 0;
    auto flat = makeChain(s);
    const auto o2 = run(flat, in);
    CHECK(std::fabs(rms(o2, 48000, 96000) - rms(in, 48000, 96000)) < 1e-3);
}

/**
 * @brief Verifica la saturazione.
 */
static void testFxDrive()
{
    zl8::FxSettings s;
    s.enabled = true;
    s.drive.on = true;
    s.drive.amount = 0.7f;
    s.drive.tone = 1.0f;
    const auto in = sine(1000, 0.3f, 48000);
    auto harmonics = [&](zl8::DriveType t, double& h2, double& h3) {
        s.drive.type = t;
        auto fx = makeChain(s);
        const auto out = run(fx, in);
        CHECK(allFinite(out));
        CHECK(*std::max_element(out.begin(), out.end()) < 4.0f);
        const double f = toneAmp(out, 24000, 48000, 1000);
        h2 = toneAmp(out, 24000, 48000, 2000) / f;
        h3 = toneAmp(out, 24000, 48000, 3000) / f;
    };
    double t2, t3, o2, o3, f2, f3;
    harmonics(zl8::DriveType::Tube, t2, t3);
    harmonics(zl8::DriveType::Overdrive, o2, o3);
    harmonics(zl8::DriveType::Fuzz, f2, f3);
    // Valvola: armoniche pari (calda); overdrive e fuzz simmetrici: dispari.
    CHECK(t2 > 0.05);
    CHECK(o2 < 0.01);
    CHECK(o3 > 0.05);
    CHECK(f3 > o3);  // il fuzz taglia più netto
    // Saturazione al minimo: quasi pulito.
    s.drive.type = zl8::DriveType::Overdrive;
    s.drive.amount = 0;
    auto clean = makeChain(s);
    const auto out = run(clean, sine(1000, 0.05f, 48000));
    CHECK(toneAmp(out, 24000, 48000, 3000) < 0.01 * toneAmp(out, 24000, 48000, 1000));
}

/**
 * @brief Verifica chorus, delay e riverbero.
 */
static void testFxTimeEffects()
{
    // Delay: eco al tempo impostato.
    zl8::FxSettings s;
    s.enabled = true;
    s.delay.on = true;
    s.delay.timeMs = 100;
    s.delay.feedback = 0;
    s.delay.mix = 1.0f;
    auto fx = makeChain(s);
    std::vector<float> in(48000, 0.0f);
    in[4800] = 1.0f;  // dopo la dissolvenza di accensione
    auto out = run(fx, in);
    CHECK(std::fabs(out[4800] - 1.0f) < 1e-4f);
    CHECK(std::fabs(out[9600] - 1.0f) < 0.02f);
    CHECK(std::fabs(out[9000]) < 1e-6f);
    // Con ritorno: seconda eco più bassa ma presente.
    s.delay.feedback = 0.5f;
    auto fb = makeChain(s);
    out = run(fb, in);
    CHECK(std::fabs(out[14400]) > 0.2f && std::fabs(out[14400]) < 0.6f);

    // Riverbero: coda che decade.
    zl8::FxSettings r;
    r.enabled = true;
    r.reverb.on = true;
    r.reverb.mix = 0.5f;
    r.reverb.size = 0.7f;
    auto rv = makeChain(r);
    std::vector<float> imp(96000, 0.0f);
    imp[4800] = 1.0f;
    out = run(rv, imp);
    CHECK(allFinite(out));
    const double early = rms(out, 4800 + 2400, 4800 + 14400);
    const double late = rms(out, 4800 + 48000, 4800 + 57600);
    CHECK(early > 1e-3);
    CHECK(late < 0.5 * early);

    // Chorus: segnale modificato ma stesso livello circa.
    zl8::FxSettings c;
    c.enabled = true;
    c.chorus.on = true;
    c.chorus.mix = 0.5f;
    auto ch = makeChain(c);
    const auto tone = sine(440, 0.3f, 48000);
    out = run(ch, tone);
    CHECK(allFinite(out));
    double diff = 0;
    for(size_t i = 24000; i < 48000; ++i){
        diff = std::max(diff, double(std::fabs(out[i] - tone[i])));
    }
    CHECK(diff > 0.01);
    CHECK(rms(out, 24000, 48000) > 0.5 * rms(tone, 24000, 48000));
}

/**
 * @brief Verifica che i cambi di impostazione non producano click.
 */
static void testFxNoClicks()
{
    // Accensioni, spegnimenti e cambi di modello/tipo durante un suono: nessun salto.
    zl8::FxSettings s;
    s.enabled = true;
    auto fx = makeChain(s);
    const auto tone = sine(220, 0.3f, 2400);
    const float sineStep = maxStep(tone);
    float worst = 0;
    std::vector<float> prev = run(fx, tone);
    auto step = [&] {
        auto out = run(fx, tone);
        std::vector<float> joined{prev.back()};
        joined.insert(joined.end(), out.begin(), out.end());
        worst = std::max(worst, maxStep(joined));
        prev = out;
    };
    s.body.on = true;
    fx.setTarget(s);
    step();
    s.drive.on = true;
    fx.setTarget(s);
    step();
    s.body.model = zl8::BodyModel::Viola;
    fx.setTarget(s);
    step();
    step();
    s.drive.type = zl8::DriveType::Fuzz;
    fx.setTarget(s);
    step();
    step();
    s.comp.on = true;
    s.tone.on = true;
    s.chorus.on = true;
    s.delay.on = true;
    s.reverb.on = true;
    fx.setTarget(s);
    step();
    step();
    s.tone.warmthDb = 12;
    s.delay.timeMs = 900;
    s.body.size = 1.3f;
    fx.setTarget(s);
    step();
    step();
    s.drive.on = false;
    s.body.on = false;
    fx.setTarget(s);
    step();
    step();
    s.enabled = false;
    fx.setTarget(s);
    step();
    step();
    // Il fuzz alza il livello: soglia larga, ma un click arriverebbe a ~0,5-1.
    CHECK(worst < sineStep * 8);
    CHECK(!fx.active());
}

/**
 * @brief Verifica JSON e preset pronti degli effetti.
 */
static void testFxJsonAndPresets()
{
    zl8::FxSettings s;
    s.enabled = true;
    s.inputDb = 3;
    s.body = {true, zl8::BodyModel::DarkViolin, 0.6f, 1.1f, 0.3f, 0.8f};
    s.drive = {true, zl8::DriveType::Fuzz, 0.9f, 0.2f, 0.7f, -6};
    s.reverb.on = true;
    s.reverb.mix = 0.4f;
    zl8::FxSettings back;
    zl8::fxSettingsFromJson(zl8::fxSettingsToJson(s), back);
    CHECK(back == s);
    CHECK(back.body.model == zl8::BodyModel::DarkViolin);
    CHECK(back.drive.type == zl8::DriveType::Fuzz);

    // Valori fuori dai limiti o del tipo sbagliato.
    auto j = zl8::fxSettingsToJson(s);
    j["inputDb"] = 99;
    j["body"]["model"] = 42;
    j["drive"]["amount"] = "tanto";
    j["delay"]["feedback"] = 5;
    zl8::FxSettings bad = s;
    zl8::fxSettingsFromJson(j, bad);
    CHECK(bad.inputDb == 24.0f);
    CHECK(bad.body.model == zl8::BodyModel::DarkViolin);
    CHECK(bad.drive.amount == s.drive.amount);
    CHECK(bad.delay.feedback <= 0.9f);
    zl8::FxSettings nan;
    nan.reverb.mix = std::nanf("");
    zl8::sanitizeFx(nan);
    CHECK(nan.reverb.mix == zl8::FxSettings{}.reverb.mix);

    // Preset come file.
    const auto text = zl8::fxPresetToJson(s, "Mio violino");
    zl8::FxSettings p;
    std::string err;
    CHECK(zl8::fxPresetFromJson(text, p, err));
    CHECK(p == s);
    CHECK(!zl8::fxPresetFromJson("{\"format\":\"altro\"}", p, err) && !err.empty());
    CHECK(!zl8::fxPresetFromJson("non json", p, err));

    // Preset pronti: validi e con livelli ragionevoli sul rumore e su un tono.
    const auto& presets = zl8::builtinFxPresets();
    CHECK(presets.size() >= 6);
    const auto in = noise(0.1f, 96000);
    for(const auto& pr : presets){
        zl8::FxSettings copy = pr.fx;
        zl8::sanitizeFx(copy);
        CHECK(copy == pr.fx);
        CHECK(pr.fx.enabled);
        auto fx = makeChain(pr.fx);
        const auto out = run(fx, in);
        CHECK(allFinite(out));
        const double db = 20 * std::log10(rms(out, 48000, 96000) / rms(in, 48000, 96000));
        if(!(db > -12 && db < 12)){
            std::cerr << "  preset " << pr.name << ": " << db << " dB\n";
        }
        CHECK(db > -12 && db < 12);
    }
}

/**
 * @brief Verifica gli effetti nel mixer e nel motore.
 */
static void testFxMixerAndEngine()
{
    zl8::MixerModel m;
    m.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    m.channel(3).fx = zl8::builtinFxPresets()[0].fx;
    const auto json = m.toJson();
    zl8::MixerModel m2;
    m2.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    std::string err;
    CHECK(m2.fromJson(json, err));
    CHECK(m2.channel(3).fx == m.channel(3).fx);
    CHECK(!m2.channel(2).fx.enabled);
    const auto snap = m2.fxSnapshot();
    CHECK(snap.channels == 12);
    CHECK(snap.ch[3].enabled && snap.ch[3].body.on);

    // File precedente agli effetti: la catena attuale resta.
    auto j = nlohmann::json::parse(json);
    for(auto& c : j["channels"]){
        c.erase("effects");
    }
    CHECK(m2.fromJson(j.dump(), err));
    CHECK(m2.channel(3).fx.enabled);

    // Motore: il canale 2 con +6 dB d'ingresso arriva al Master raddoppiato;
    // il meter di ingresso resta sul segnale diretto.
    zl8::AudioEngine e;
    e.prepare(48000, 4096, 12, 4);
    zl8::MixerModel mm;
    mm.setChannels(std::vector<std::string>(12, "ch"), nullptr);
    for(size_t i = 0; i < 12; ++i){
        mm.channel(i).mute = (i != 2);
    }
    mm.channel(2).fx.enabled = true;
    mm.channel(2).fx.inputDb = 6.0206f;
    e.setMixer(mm.snapshot());
    e.setEffects(mm.fxSnapshot());
    std::vector<float> in(12 * 256, 0.0f), out(4 * 256, 0.0f);
    for(unsigned i = 0; i < 256; ++i){
        in[2 * 256 + i] = 0.25f;
    }
    for(int b = 0; b < 20; ++b){
        e.process(in.data(), out.data(), 256, false, false);
    }
    CHECK(std::fabs(out[100] - 0.35355f) < 1e-3f);
    CHECK(std::fabs(e.readInputMeter(2).peak - 0.25f) < 1e-3f);
    CHECK(std::fabs(e.readFxMeter(2).peak - 0.5f) < 1e-3f);
    CHECK(e.readFxMeter(3).peak == 0.0f);
}


/**
 * @brief Verifica i preset dell'utente.
 */
static void testFxUserPresets()
{
    namespace fs = std::filesystem;
    const auto dir = fs::temp_directory_path() / "zl8_fx_presets_test";
    std::error_code ec;
    fs::remove_all(dir, ec);
    zl8::FxPresetStore store(dir);
    CHECK(store.list().empty());  // cartella che non esiste ancora
    std::string err;
    zl8::FxSettings a = zl8::builtinFxPresets()[1].fx;
    a.drive.amount = 0.42f;
    CHECK(store.save("  Violino - ballad  ", "Caldo, per i lenti", a, false, err));
    CHECK(store.save("Assolo rock", "", zl8::builtinFxPresets()[4].fx, false, err));
    // Nome con accenti e caratteri vietati nei file: il nome vero resta nel file.
    CHECK(store.save("Città/sera: «dolce»?", "", a, false, err));
    auto l = store.list();
    CHECK(l.size() == 3);
    CHECK(l[0].name == "Assolo rock");
    CHECK(l[2].name == "Violino - ballad");
    CHECK(l[2].description == "Caldo, per i lenti");
    CHECK(l[2].fx == a);
    CHECK(store.find("Città/sera: «dolce»?").has_value());
    CHECK(store.find("VIOLINO - BALLAD").has_value());  // maiuscole ignorate
    // Duplicato: rifiutato senza overwrite, sostituito con overwrite (stesso file).
    CHECK(!store.save("violino - ballad", "", zl8::FxSettings{}, false, err) && !err.empty());
    zl8::FxSettings b = a;
    b.reverb.mix = 0.9f;
    CHECK(store.save("Violino - ballad", "Nuova", b, true, err));
    CHECK(store.list().size() == 3);
    CHECK(store.find("Violino - ballad")->fx.reverb.mix == 0.9f);
    CHECK(store.find("Violino - ballad")->description == "Nuova");
    // Rinomina: nuovo nome, vecchio sparito, impostazioni conservate; niente collisioni.
    CHECK(store.rename("Violino - ballad", "Ballad 2027", err));
    CHECK(!store.find("Violino - ballad"));
    CHECK(store.find("Ballad 2027") && store.find("Ballad 2027")->fx == b);
    CHECK(!store.rename("Ballad 2027", "assolo ROCK", err));
    CHECK(store.rename("Ballad 2027", "ballad 2027", err));  // solo maiuscole
    CHECK(store.find("ballad 2027")->name == "ballad 2027");
    CHECK(!store.save("   ", "", a, false, err));
    // Elimina; un file non valido nella cartella viene ignorato.
    CHECK(store.remove("Assolo rock", err));
    CHECK(!store.remove("Assolo rock", err));
    {
        std::ofstream(dir / "rotto.json") << "{non json";
    }
    CHECK(store.list().size() == 2);
    // File di un preset salvato dalla versione precedente (senza descrizione).
    {
        std::ofstream(dir / "vecchio.json") << zl8::fxPresetToJson(a, "Vecchio");
    }
    CHECK(store.find("Vecchio") && store.find("Vecchio")->description.empty());
    fs::remove_all(dir, ec);
}

/**
 * @brief Esegue tutti i test degli effetti.
 */
void testEffects()
{
    testFxNeutral();
    testFxCompressor();
    testFxBody();
    testFxDrive();
    testFxTimeEffects();
    testFxNoClicks();
    testFxJsonAndPresets();
    testFxMixerAndEngine();
    testFxUserPresets();
}
