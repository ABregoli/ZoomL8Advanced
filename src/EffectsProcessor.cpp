// ZOOM L-8 ADVANCED - effetti d'insert per canale.
//
// Pensati per il violino elettrico (es. Yamaha YEV): il pickup piezo sotto il
// ponticello dà un suono diretto, nasale e frizzante, senza le risonanze della
// cassa armonica. La catena:
//   compressore -> corpo acustico -> drive -> tono -> chorus -> delay -> riverbero
//
// - Corpo acustico: sintesi modale. Il corpo di un violino si comporta come un
//   insieme di risonatori (modi A0 ~275 Hz, CBR, B1- ~460 Hz, B1+ ~540 Hz e la
//   "bridge hill" fra 2 e 3 kHz); ogni modo è un passa-banda a due poli e la
//   loro somma è la risposta all'impulso del corpo. Prima, due filtri
//   correggono il piezo (nasale ~1,3 kHz, frizzante sopra ~7 kHz).
// - Drive: saturazione con anti-aliasing ADAA del primo ordine (differenza
//   delle primitive), tre curve: valvola (asimmetrica, armoniche pari, calda),
//   overdrive (tanh), fuzz (taglio netto).
// - Riverbero: Freeverb mono (8 comb con smorzamento + 4 all-pass).
//
// Regole del thread audio come nel resto del motore: nessuna allocazione,
// nessun lock in process(); i buffer si allocano in prepare().
#include "AudioApp.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <fstream>
#include <sstream>
#include <type_traits>

namespace zl8 {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr unsigned kFxBlock = 32;      // campioni fra due aggiornamenti dei parametri
constexpr double kFxSmoothSec = 0.03;  // inseguimento dei parametri
constexpr double kFxFadeSec = 0.02;    // dissolvenza di accensione/spegnimento
constexpr double kMaxDelaySec = 1.6;   // delay: 1500 ms + margine
constexpr double kMaxPreDelaySec = 0.25;
constexpr double kChorusBufSec = 0.06;

/**
 * @brief Restituisce il valore se è finito, altrimenti quello di riserva.
 * @param v Valore da elaborare.
 * @param fallback Valore di riserva.
 * @return Il valore se è finito, altrimenti quello di riserva.
 */
float finiteOr(float v, float fallback)
{
    return std::isfinite(v) ? v : fallback;
}
/**
 * @brief Restituisce il valore riportato nei limiti, o quello di riserva se non è finito.
 * @param v Valore da elaborare.
 * @param lo Valore minimo.
 * @param hi Valore massimo.
 * @param fallback Valore di riserva.
 * @return Il valore riportato nei limiti, o quello di riserva se non è finito.
 */
float clampf(float v, float lo, float hi, float fallback)
{
    return std::clamp(finiteOr(v, fallback), lo, hi);
}

// --- Modi del corpo ---------------------------------------------------------
/**
 * @brief Modo di risonanza del corpo acustico.
 */
typedef struct Mode
{
    float hz;
    float gain;  // ampiezza al picco
    float q;
} Mode;
constexpr unsigned kModes = 14;
// Frequenze tipiche dei modi di un violino (A0, CBR, B1-, B1+, modi superiori,
// bridge hill). I valori sono un modello d'ascolto, non la misura di uno strumento.
constexpr Mode kBodyModes[static_cast<size_t>(BodyModel::Count)][kModes] = {
    // Violino: equilibrato.
    {{275, 0.60f, 18}, {405, 0.35f, 20}, {460, 0.75f, 24}, {540, 0.85f, 24}, {700, 0.40f, 18},
     {850, 0.30f, 16}, {1050, 0.30f, 14}, {1350, 0.22f, 12}, {1750, 0.28f, 10}, {2300, 0.45f, 8},
     {2800, 0.50f, 8}, {3500, 0.30f, 7}, {4500, 0.18f, 6}, {6000, 0.10f, 5}},
    // Violino scuro (antico): bassi più pieni, acuti più morbidi.
    {{265, 0.85f, 20}, {395, 0.50f, 20}, {450, 0.90f, 26}, {525, 0.95f, 26}, {680, 0.50f, 18},
     {830, 0.35f, 16}, {1020, 0.28f, 14}, {1300, 0.18f, 12}, {1700, 0.18f, 10}, {2200, 0.28f, 8},
     {2700, 0.30f, 8}, {3400, 0.16f, 7}, {4300, 0.09f, 6}, {5600, 0.05f, 5}},
    // Viola: corpo più grande (modi ~15% più bassi) e voce più scura.
    {{235, 0.80f, 18}, {345, 0.45f, 20}, {395, 0.80f, 24}, {460, 0.85f, 24}, {600, 0.45f, 18},
     {730, 0.32f, 16}, {900, 0.30f, 14}, {1150, 0.22f, 12}, {1500, 0.24f, 10}, {1950, 0.35f, 8},
     {2400, 0.38f, 8}, {3000, 0.22f, 7}, {3900, 0.12f, 6}, {5200, 0.07f, 5}},
    // Brillante (solista): bridge hill marcata, voce che passa nel mix.
    {{280, 0.50f, 18}, {410, 0.30f, 20}, {470, 0.65f, 24}, {550, 0.75f, 24}, {720, 0.35f, 18},
     {880, 0.30f, 16}, {1100, 0.30f, 14}, {1400, 0.26f, 12}, {1850, 0.38f, 10}, {2400, 0.65f, 8},
     {2950, 0.70f, 8}, {3700, 0.45f, 7}, {4700, 0.25f, 6}, {6200, 0.14f, 5}},
};
constexpr float kBodyDirect = 0.3f;  // parte del segnale del piezo che attraversa il "corpo"

/**
 * @brief Biquad (forma diretta trasposta II) con coefficienti già normalizzati.
 */
typedef struct Bq
{
    BiquadCoeffs c;
    double z1 = 0, z2 = 0;
    /**
     * @brief Filtra un campione.
     * @param x Campione di ingresso.
     * @return Campione filtrato.
     */
    float run(float x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return static_cast<float>(y);
    }
    /**
     * @brief Azzera lo stato del filtro.
     */
    void clear() noexcept
    {
        z1 = z2 = 0;
    }
} Bq;

/**
 * @brief Passa-banda RBJ con guadagno 1 al picco.
 * @param hz Frequenza in Hz.
 * @param q Fattore Q del filtro.
 * @param fs Frequenza di campionamento in Hz.
 * @return Coefficienti del filtro.
 */
BiquadCoeffs bandPass(double hz, double q, double fs)
{
    hz = std::clamp(hz, 10.0, 0.45 * fs);
    const double w0 = 2.0 * kPi * hz / fs;
    const double alpha = std::sin(w0) / (2.0 * q);
    const double a0 = 1 + alpha;
    BiquadCoeffs c;
    c.b0 = alpha / a0;
    c.b1 = 0;
    c.b2 = -alpha / a0;
    c.a1 = -2 * std::cos(w0) / a0;
    c.a2 = (1 - alpha) / a0;
    return c;
}

/**
 * @brief Normalizzazione del corpo: stessa energia (su scala logaritmica delle frequenze, come un segnale musicale) del segnale diretto.
 *
 * L'energia di un passa-banda su ln(f) vale circa pi/(2Q) per guadagno al picco 1.
 * @param m Modello di corpo acustico.
 * @param qScale Fattore applicato al Q dei modi.
 * @return Fattore di normalizzazione.
 */
float bodyNormalization(BodyModel m, float qScale)
{
    const double directSpan = std::log(20000.0 / 20.0);
    double p = kBodyDirect * kBodyDirect * directSpan;
    for(const auto& md : kBodyModes[static_cast<size_t>(m)]){
        p += md.gain * md.gain * kPi / (2.0 * md.q * qScale);
    }
    return static_cast<float>(std::sqrt(directSpan / p));
}

// --- Saturazioni (funzione e primitiva per l'ADAA) ---------------------------
constexpr double kTubeBias = 0.3;
/**
 * @brief Restituisce il logaritmo del coseno iperbolico.
 * @param x Valore di ingresso.
 * @return Il logaritmo del coseno iperbolico.
 */
double logCosh(double x)
{
    const double a = std::fabs(x);
    return a + std::log1p(std::exp(-2.0 * a)) - std::log(2.0);
}
/**
 * @brief Applica la curva di saturazione.
 * @param t Tipo di saturazione.
 * @param x Valore di ingresso.
 * @return Valore saturato.
 */
double shape(DriveType t, double x)
{
    switch(t){
        case DriveType::Tube: return std::tanh(x + kTubeBias) - std::tanh(kTubeBias);
        case DriveType::Overdrive: return std::tanh(x);
        default: return std::clamp(x, -1.0, 1.0);
    }
}
/**
 * @brief Calcola l'integrale della curva di saturazione.
 * @param t Tipo di saturazione.
 * @param x Valore di ingresso.
 * @return Valore dell'integrale.
 */
double shapeIntegral(DriveType t, double x)
{
    switch(t){
        case DriveType::Tube: return logCosh(x + kTubeBias) - std::tanh(kTubeBias) * x;
        case DriveType::Overdrive: return logCosh(x);
        default:
        {
            const double a = std::fabs(x);
            return a <= 1.0 ? 0.5 * x * x : a - 0.5;
        }
    }
}

/**
 * @brief Linea di ritardo circolare con lettura frazionaria (interpolazione lineare).
 */
typedef struct DelayLine
{
    std::vector<float> buf;
    size_t pos = 0;
    /**
     * @brief Alloca la linea di ritardo.
     * @param n Numero di campioni.
     */
    void allocate(size_t n)
    {
        buf.assign(std::max<size_t>(n, 4), 0.0f);
        pos = 0;
    }
    /**
     * @brief Azzera la linea di ritardo.
     */
    void clear() noexcept
    {
        std::fill(buf.begin(), buf.end(), 0.0f);
    }
    /**
     * @brief Aggiunge un campione.
     * @param x Campione di ingresso.
     */
    void push(float x) noexcept
    {
        buf[pos] = x;
        if(++pos == buf.size()){
            pos = 0;
        }
    }
    /**
     * @brief Legge un campione ritardato.
     *
     * d in campioni (>= 1): campione scritto d push fa.
     * @param d Ritardo in campioni.
     * @return Campione ritardato.
     */
    float read(double d) const noexcept
    {
        const size_t n = buf.size();
        d = std::clamp(d, 1.0, static_cast<double>(n - 2));
        const auto i = static_cast<size_t>(d);
        const float f = static_cast<float>(d - static_cast<double>(i));
        const size_t a = (pos + n - i) % n, b = (pos + n - i - 1) % n;
        return buf[a] + (buf[b] - buf[a]) * f;
    }
} DelayLine;

/**
 * @brief Freeverb: comb con smorzamento e all-pass.
 */
typedef struct Comb
{
    std::vector<float> buf;
    size_t pos = 0;
    float store = 0;
    /**
     * @brief Elabora un campione con il filtro a pettine.
     * @param x Campione di ingresso.
     * @param fb Quantità di segnale riportata in ingresso.
     * @param damp Smorzamento delle alte frequenze.
     * @return Campione elaborato.
     */
    float run(float x, float fb, float damp) noexcept
    {
        const float y = buf[pos];
        store = y * (1.0f - damp) + store * damp;
        buf[pos] = x + store * fb;
        if(++pos == buf.size()){
            pos = 0;
        }
        return y;
    }
} Comb;
/**
 * @brief Filtro passa-tutto del riverbero.
 */
typedef struct AllPass
{
    std::vector<float> buf;
    size_t pos = 0;
    /**
     * @brief Elabora un campione con il filtro passa-tutto.
     * @param x Campione di ingresso.
     * @return Campione elaborato.
     */
    float run(float x) noexcept
    {
        const float b = buf[pos];
        buf[pos] = x + b * 0.5f;
        if(++pos == buf.size()){
            pos = 0;
        }
        return b - x;
    }
} AllPass;
constexpr unsigned kCombTune[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
constexpr unsigned kAllPassTune[4] = {556, 441, 341, 225};

/**
 * @brief Accensione di un blocco: rampa lineare verso 0 o 1.
 */
typedef struct Fade
{
    float v = 0;
    float target = 0;
    /**
     * @brief Indica se il blocco è spento e la dissolvenza è finita.
     * @return true se il blocco è spento e la dissolvenza è finita, altrimenti false.
     */
    bool idle() const noexcept
    {
        return v == 0.0f && target == 0.0f;
    }
} Fade;
}  // namespace

const char* bodyModelName(BodyModel m)
{
    switch(m){
        case BodyModel::Violin: return "Violino";
        case BodyModel::DarkViolin: return "Violino scuro";
        case BodyModel::Viola: return "Viola";
        case BodyModel::Bright: return "Brillante";
        default: return "?";
    }
}

const char* driveTypeName(DriveType t)
{
    switch(t){
        case DriveType::Tube: return "Valvola";
        case DriveType::Overdrive: return "Overdrive";
        case DriveType::Fuzz: return "Fuzz";
        default: return "?";
    }
}

void sanitizeFx(FxSettings& fx)
{
    const FxSettings d;
    fx.inputDb = clampf(fx.inputDb, -12, 24, d.inputDb);
    fx.outputDb = clampf(fx.outputDb, -24, 12, d.outputDb);
    auto& c = fx.comp;
    c.thresholdDb = clampf(c.thresholdDb, -60, 0, d.comp.thresholdDb);
    c.ratio = clampf(c.ratio, 1, 20, d.comp.ratio);
    c.attackMs = clampf(c.attackMs, 0.5f, 100, d.comp.attackMs);
    c.releaseMs = clampf(c.releaseMs, 20, 1000, d.comp.releaseMs);
    c.makeupDb = clampf(c.makeupDb, 0, 24, d.comp.makeupDb);
    auto& b = fx.body;
    if(static_cast<unsigned>(b.model) >= static_cast<unsigned>(BodyModel::Count)){
        b.model = d.body.model;
    }
    b.mix = clampf(b.mix, 0, 1, d.body.mix);
    b.size = clampf(b.size, 0.8f, 1.3f, d.body.size);
    b.resonance = clampf(b.resonance, 0, 1, d.body.resonance);
    b.piezo = clampf(b.piezo, 0, 1, d.body.piezo);
    auto& dr = fx.drive;
    if(static_cast<unsigned>(dr.type) >= static_cast<unsigned>(DriveType::Count)){
        dr.type = d.drive.type;
    }
    dr.amount = clampf(dr.amount, 0, 1, d.drive.amount);
    dr.tone = clampf(dr.tone, 0, 1, d.drive.tone);
    dr.mix = clampf(dr.mix, 0, 1, d.drive.mix);
    dr.levelDb = clampf(dr.levelDb, -24, 12, d.drive.levelDb);
    auto& t = fx.tone;
    t.lowCutHz = clampf(t.lowCutHz, 20, 300, d.tone.lowCutHz);
    t.warmthDb = clampf(t.warmthDb, -12, 12, 0);
    t.presenceDb = clampf(t.presenceDb, -12, 12, 0);
    t.airDb = clampf(t.airDb, -12, 12, 0);
    auto& ch = fx.chorus;
    ch.rateHz = clampf(ch.rateHz, 0.1f, 5, d.chorus.rateHz);
    ch.depth = clampf(ch.depth, 0, 1, d.chorus.depth);
    ch.mix = clampf(ch.mix, 0, 1, d.chorus.mix);
    auto& dl = fx.delay;
    dl.timeMs = clampf(dl.timeMs, 20, 1500, d.delay.timeMs);
    dl.feedback = clampf(dl.feedback, 0, 0.9f, d.delay.feedback);
    dl.tone = clampf(dl.tone, 0, 1, d.delay.tone);
    dl.mix = clampf(dl.mix, 0, 1, d.delay.mix);
    auto& r = fx.reverb;
    r.size = clampf(r.size, 0, 1, d.reverb.size);
    r.damping = clampf(r.damping, 0, 1, d.reverb.damping);
    r.preDelayMs = clampf(r.preDelayMs, 0, 200, d.reverb.preDelayMs);
    r.mix = clampf(r.mix, 0, 1, d.reverb.mix);
}

bool operator==(const FxSettings& a, const FxSettings& b)
{
    return fxSettingsToJson(a) == fxSettingsToJson(b);
}

// --- JSON -----------------------------------------------------------------------
nlohmann::json fxSettingsToJson(const FxSettings& fx)
{
    using nlohmann::json;
    return json{
        {"enabled", fx.enabled},
        {"inputDb", fx.inputDb},
        {"outputDb", fx.outputDb},
        {"compressor",
         {{"on", fx.comp.on}, {"thresholdDb", fx.comp.thresholdDb}, {"ratio", fx.comp.ratio},
          {"attackMs", fx.comp.attackMs}, {"releaseMs", fx.comp.releaseMs}, {"makeupDb", fx.comp.makeupDb}}},
        {"body",
         {{"on", fx.body.on}, {"model", static_cast<int>(fx.body.model)}, {"mix", fx.body.mix},
          {"size", fx.body.size}, {"resonance", fx.body.resonance}, {"piezo", fx.body.piezo}}},
        {"drive",
         {{"on", fx.drive.on}, {"type", static_cast<int>(fx.drive.type)}, {"amount", fx.drive.amount},
          {"tone", fx.drive.tone}, {"mix", fx.drive.mix}, {"levelDb", fx.drive.levelDb}}},
        {"tone",
         {{"on", fx.tone.on}, {"lowCutHz", fx.tone.lowCutHz}, {"warmthDb", fx.tone.warmthDb},
          {"presenceDb", fx.tone.presenceDb}, {"airDb", fx.tone.airDb}}},
        {"chorus", {{"on", fx.chorus.on}, {"rateHz", fx.chorus.rateHz}, {"depth", fx.chorus.depth}, {"mix", fx.chorus.mix}}},
        {"delay",
         {{"on", fx.delay.on}, {"timeMs", fx.delay.timeMs}, {"feedback", fx.delay.feedback},
          {"tone", fx.delay.tone}, {"mix", fx.delay.mix}}},
        {"reverb",
         {{"on", fx.reverb.on}, {"size", fx.reverb.size}, {"damping", fx.reverb.damping},
          {"preDelayMs", fx.reverb.preDelayMs}, {"mix", fx.reverb.mix}}},
    };
}

namespace {
/**
 * @brief Legge un campo se ha il tipo giusto; altrimenti lascia il valore attuale.
 * @param j Oggetto JSON.
 * @param key Nome del campo.
 * @param v Variabile da aggiornare.
 */
template <class T>
void field(const nlohmann::json& j, const char* key, T& v)
{
    const auto it = j.find(key);
    if(it == j.end()){
        return;
    }
    if constexpr(std::is_same_v<T, bool>){
        if(it->is_boolean()){
            v = it->template get<bool>();
        }
    }
    else{
        if(it->is_number()){
            v = it->template get<T>();
        }
    }
}
/**
 * @brief Restituisce l'oggetto JSON annidato, vuoto se manca.
 * @param j Oggetto JSON.
 * @param key Nome dell'oggetto annidato.
 * @return L'oggetto JSON annidato, vuoto se manca.
 */
const nlohmann::json& sub(const nlohmann::json& j, const char* key)
{
    static const nlohmann::json empty = nlohmann::json::object();
    const auto it = j.find(key);
    return it != j.end() && it->is_object() ? *it : empty;
}
}  // namespace

void fxSettingsFromJson(const nlohmann::json& j, FxSettings& fx)
{
    if(!j.is_object()){
        return;
    }
    field(j, "enabled", fx.enabled);
    field(j, "inputDb", fx.inputDb);
    field(j, "outputDb", fx.outputDb);
    const auto& c = sub(j, "compressor");
    field(c, "on", fx.comp.on);
    field(c, "thresholdDb", fx.comp.thresholdDb);
    field(c, "ratio", fx.comp.ratio);
    field(c, "attackMs", fx.comp.attackMs);
    field(c, "releaseMs", fx.comp.releaseMs);
    field(c, "makeupDb", fx.comp.makeupDb);
    const auto& b = sub(j, "body");
    field(b, "on", fx.body.on);
    int model = static_cast<int>(fx.body.model);
    field(b, "model", model);
    if(model >= 0 && model < static_cast<int>(BodyModel::Count)){
        fx.body.model = static_cast<BodyModel>(model);
    }
    field(b, "mix", fx.body.mix);
    field(b, "size", fx.body.size);
    field(b, "resonance", fx.body.resonance);
    field(b, "piezo", fx.body.piezo);
    const auto& d = sub(j, "drive");
    field(d, "on", fx.drive.on);
    int type = static_cast<int>(fx.drive.type);
    field(d, "type", type);
    if(type >= 0 && type < static_cast<int>(DriveType::Count)){
        fx.drive.type = static_cast<DriveType>(type);
    }
    field(d, "amount", fx.drive.amount);
    field(d, "tone", fx.drive.tone);
    field(d, "mix", fx.drive.mix);
    field(d, "levelDb", fx.drive.levelDb);
    const auto& t = sub(j, "tone");
    field(t, "on", fx.tone.on);
    field(t, "lowCutHz", fx.tone.lowCutHz);
    field(t, "warmthDb", fx.tone.warmthDb);
    field(t, "presenceDb", fx.tone.presenceDb);
    field(t, "airDb", fx.tone.airDb);
    const auto& ch = sub(j, "chorus");
    field(ch, "on", fx.chorus.on);
    field(ch, "rateHz", fx.chorus.rateHz);
    field(ch, "depth", fx.chorus.depth);
    field(ch, "mix", fx.chorus.mix);
    const auto& dl = sub(j, "delay");
    field(dl, "on", fx.delay.on);
    field(dl, "timeMs", fx.delay.timeMs);
    field(dl, "feedback", fx.delay.feedback);
    field(dl, "tone", fx.delay.tone);
    field(dl, "mix", fx.delay.mix);
    const auto& r = sub(j, "reverb");
    field(r, "on", fx.reverb.on);
    field(r, "size", fx.reverb.size);
    field(r, "damping", fx.reverb.damping);
    field(r, "preDelayMs", fx.reverb.preDelayMs);
    field(r, "mix", fx.reverb.mix);
    sanitizeFx(fx);
}

std::string fxPresetToJson(const FxSettings& fx, const std::string& name, const std::string& description)
{
    nlohmann::json j = {{"format", "ZoomL8Advanced.Effects"}, {"version", 1}, {"name", name},
                        {"effects", fxSettingsToJson(fx)}};
    if(!description.empty()){
        j["description"] = description;
    }
    return j.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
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

bool fxPresetFromJson(std::string_view text, FxSettings& fx, std::string& error)
{
    nlohmann::json j = nlohmann::json::parse(text.begin(), text.end(), nullptr, false);
    if(j.is_discarded() || !j.is_object()){
        error = "JSON non valido";
        return false;
    }
    if(textField(j, "format") != "ZoomL8Advanced.Effects"){
        error = "non è un preset di effetti";
        return false;
    }
    const auto it = j.find("effects");
    if(it == j.end() || !it->is_object()){
        error = "manca la sezione \"effects\"";
        return false;
    }
    FxSettings out;  // i campi assenti tornano ai valori predefiniti
    fxSettingsFromJson(*it, out);
    fx = out;
    return true;
}


// --- Preset dell'utente ----------------------------------------------------------
namespace {
/**
 * @brief Restituisce il testo senza spazi iniziali e finali.
 * @param s Testo da elaborare.
 * @return Il testo senza spazi iniziali e finali.
 */
std::string trimmed(const std::string& s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if(a == std::string::npos){
        return {};
    }
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
/**
 * @brief Restituisce il testo in minuscolo.
 * @param s Testo da elaborare.
 * @return Il testo in minuscolo.
 */
std::string lower(std::string s)
{
    for(auto& c : s){
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}
/**
 * @brief Legge un file di testo.
 * @param f Percorso del file.
 * @param out Testo letto.
 * @return true se la lettura riesce, altrimenti false.
 */
bool readText(const std::filesystem::path& f, std::string& out)
{
    std::ifstream in(f, std::ios::binary);
    if(!in){
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}
/**
 * @brief Scrive un file con sostituzione atomica.
 * @param file Percorso del file.
 * @param text Contenuto da scrivere.
 * @param error Messaggio in caso di errore.
 * @return true se l'operazione riesce; altrimenti false e il motivo in error.
 */
bool writeAtomic(const std::filesystem::path& file, const std::string& text, std::string& error)
{
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    auto tmp = file;
    tmp += ".tmp";
    bool ok = false;
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << text;
        out.flush();
        ok = static_cast<bool>(out);
    }
    if(ok){
        std::filesystem::rename(tmp, file, ec);
        if(ec){  // Windows: destinazione esistente bloccata o non sostituibile
            std::filesystem::remove(file, ec);
            ec.clear();
            std::filesystem::rename(tmp, file, ec);
        }
    }
    if(!ok || ec){
        std::filesystem::remove(tmp, ec);
        error = "impossibile scrivere " + file.string();
        return false;
    }
    return true;
}
}  // namespace

std::string FxPresetStore::fileStem(const std::string& name)
{
    std::string out;
    for(char c : trimmed(name)){
        const unsigned char u = static_cast<unsigned char>(c);
        out += (u < 0x80 && (std::isalnum(u) || c == '-' || c == '_' || c == ' ')) ? c : '_';
    }
    return out.empty() ? std::string("preset") : out;
}

std::vector<FxUserPreset> FxPresetStore::list() const
{
    std::vector<FxUserPreset> v;
    std::error_code ec;
    for(std::filesystem::directory_iterator it(m_dir, ec), end; !ec && it != end; it.increment(ec)){
        if(it->path().extension() != ".json"){
            continue;
        }
        std::string text, err;
        FxUserPreset p;
        if(!readText(it->path(), text) || !fxPresetFromJson(text, p.fx, err)){
            continue;
        }
        const auto j = nlohmann::json::parse(text, nullptr, false);
        p.name = trimmed(textField(j, "name"));
        if(p.name.empty()){
            p.name = pathText(it->path().stem());
        }
        p.description = textField(j, "description");
        p.file = it->path();
        v.push_back(std::move(p));
    }
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return lower(a.name) < lower(b.name); });
    return v;
}

std::optional<FxUserPreset> FxPresetStore::find(const std::string& name) const
{
    const auto key = lower(trimmed(name));
    for(auto& p : list()){
        if(lower(p.name) == key){
            return p;
        }
    }
    return std::nullopt;
}

bool FxPresetStore::save(const std::string& rawName, const std::string& description, const FxSettings& fx,
                         bool overwrite, std::string& error) const
{
    const auto name = trimmed(rawName);
    if(name.empty()){
        error = "il nome è vuoto";
        return false;
    }
    std::filesystem::path file;
    if(auto old = find(name)){
        if(!overwrite){
            error = "esiste già un preset \"" + old->name + "\"";
            return false;
        }
        file = old->file;
    }
    else{
        // Nomi diversi con lo stesso nome di file (es. accenti): numero in coda.
        const auto stem = fileStem(name);
        file = m_dir / (stem + ".json");
        std::error_code ec;
        for(int k = 2; std::filesystem::exists(file, ec); ++k){
            file = m_dir / (stem + " " + std::to_string(k) + ".json");
        }
    }
    return writeAtomic(file, fxPresetToJson(fx, name, trimmed(description)), error);
}

bool FxPresetStore::rename(const std::string& oldName, const std::string& rawNew, std::string& error) const
{
    const auto newName = trimmed(rawNew);
    auto p = find(oldName);
    if(!p){
        error = "preset \"" + oldName + "\" non trovato";
        return false;
    }
    if(newName.empty()){
        error = "il nome è vuoto";
        return false;
    }
    if(auto other = find(newName); other && other->file != p->file){
        error = "esiste già un preset \"" + other->name + "\"";
        return false;
    }
    // Nuovo file con il nuovo nome, poi via il vecchio (se il nome del file cambia).
    std::error_code ec;
    auto file = m_dir / (fileStem(newName) + ".json");
    if(file != p->file){
        for(int k = 2; std::filesystem::exists(file, ec); ++k){
            file = m_dir / (fileStem(newName) + " " + std::to_string(k) + ".json");
        }
    }
    if(!writeAtomic(file, fxPresetToJson(p->fx, newName, p->description), error)){
        return false;
    }
    if(file != p->file){
        std::filesystem::remove(p->file, ec);
    }
    return true;
}

bool FxPresetStore::remove(const std::string& name, std::string& error) const
{
    auto p = find(name);
    if(!p){
        error = "preset \"" + name + "\" non trovato";
        return false;
    }
    std::error_code ec;
    if(!std::filesystem::remove(p->file, ec) || ec){
        error = "impossibile eliminare " + p->file.string();
        return false;
    }
    return true;
}

// --- Preset pronti -------------------------------------------------------------
const std::vector<FxPreset>& builtinFxPresets()
{
    static const std::vector<FxPreset> presets = [] {
        std::vector<FxPreset> v;
        auto base = [] {
            FxSettings f;
            f.enabled = true;
            return f;
        };
        {
            FxSettings f = base();
            f.comp = {true, -26, 2.5f, 15, 180, 3};
            f.body = {true, BodyModel::Violin, 0.75f, 1.0f, 0.5f, 0.6f};
            f.tone = {true, 90, 1, 0, -1};
            f.reverb = {true, 0.45f, 0.5f, 15, 0.15f};
            v.push_back({"Violino acustico", "Cassa armonica e una piccola stanza: il suono del violino tradizionale.", f});
        }
        {
            FxSettings f = base();
            f.comp = {true, -28, 3, 20, 200, 4};
            f.body = {true, BodyModel::DarkViolin, 0.7f, 1.05f, 0.6f, 0.75f};
            f.drive = {true, DriveType::Tube, 0.2f, 0.35f, 0.5f, 0};
            f.tone = {true, 80, 4, -2, -3};
            f.reverb = {true, 0.65f, 0.6f, 25, 0.22f};
            v.push_back({"Violino caldo", "Corpo scuro, un filo di valvola e acuti morbidi.", f});
        }
        {
            FxSettings f = base();
            f.body = {true, BodyModel::Viola, 0.75f, 1.1f, 0.55f, 0.7f};
            f.tone = {true, 70, 2, 0, -1};
            f.reverb = {true, 0.55f, 0.55f, 20, 0.18f};
            v.push_back({"Viola", "Corpo più grande e voce più scura.", f});
        }
        {
            FxSettings f = base();
            f.comp = {true, -24, 3, 10, 150, 3};
            f.body = {true, BodyModel::Bright, 0.6f, 1.0f, 0.45f, 0.5f};
            f.tone = {true, 110, 0, 3, 2};
            f.reverb = {true, 0.6f, 0.4f, 30, 0.2f};
            v.push_back({"Solista brillante", "Bridge hill marcata: il violino passa sopra la band.", f});
        }
        {
            FxSettings f = base();
            f.comp = {true, -30, 4, 8, 120, 4};
            f.body = {true, BodyModel::Violin, 0.4f, 1.0f, 0.4f, 0.5f};
            f.drive = {true, DriveType::Overdrive, 0.5f, 0.55f, 1.0f, -3};
            f.tone = {true, 140, -2, 4, 0};
            f.delay = {true, 120, 0.15f, 0.5f, 0.12f};
            f.reverb = {true, 0.4f, 0.5f, 10, 0.12f};
            v.push_back({"Graffiante", "Overdrive e presenza: un violino che graffia, alla fiddle rock.", f});
        }
        {
            FxSettings f = base();
            f.comp = {true, -32, 6, 5, 100, 4};
            f.drive = {true, DriveType::Fuzz, 0.8f, 0.4f, 1.0f, -8};
            f.tone = {true, 160, 2, 2, -4};
            f.delay = {true, 380, 0.35f, 0.4f, 0.22f};
            f.reverb = {true, 0.5f, 0.5f, 20, 0.15f};
            v.push_back({"Distorto (fuzz)", "Saturazione piena, alla chitarra elettrica.", f});
        }
        {
            FxSettings f = base();
            f.body = {true, BodyModel::Violin, 0.7f, 1.0f, 0.5f, 0.6f};
            f.tone = {true, 80, 1, 0, 0};
            f.reverb = {true, 0.9f, 0.35f, 40, 0.35f};
            v.push_back({"Sala da concerto", "Cassa armonica e riverbero lungo di una sala.", f});
        }
        {
            FxSettings f = base();
            f.body = {true, BodyModel::Violin, 0.5f, 1.0f, 0.5f, 0.6f};
            f.tone = {true, 100, 0, -2, 2};
            f.chorus = {true, 0.4f, 0.5f, 0.4f};
            f.delay = {true, 520, 0.5f, 0.35f, 0.3f};
            f.reverb = {true, 0.95f, 0.3f, 60, 0.45f};
            v.push_back({"Ambient", "Chorus, eco lunga e riverbero ampio, per tappeti sonori.", f});
        }
        for(auto& p : v){
            sanitizeFx(p.fx);
        }
        return v;
    }();
    return presets;
}

// --- Catena per il thread audio -------------------------------------------------
/**
 * @brief Stato interno della catena di effetti.
 */
struct FxChain::Impl
{
    double fs = 48000;
    float smooth = 0.05f;    // coefficiente di inseguimento per blocco
    float fadeStep = 0.01f;  // passo della dissolvenza per campione
    FxSettings target;
    // Parametri correnti (inseguono target).
    FxSettings cur;
    bool primed = false;  // cur inizializzato al primo setTarget
    Fade chain, comp, body, drive, tone, chorus, delay, reverb;
    BodyModel bodyModel = BodyModel::Violin;  // modello in uso (cambia a dissolvenza finita)
    DriveType driveType = DriveType::Tube;

    // Compressore
    float env = 0;
    float grMin = 0;  // riduzione minima (più negativa) del buffer
    std::atomic<float> grShown{0};
    // Corpo
    std::array<Bq, kModes> modes{};
    Bq piezoMid, piezoHigh;
    float bodyNorm = 1;
    // Drive
    Bq drivePre, drivePost;
    double adaaX1 = 0;
    float dcX1 = 0, dcY1 = 0, dcR = 0.999f;
    // Tono
    Bq toneLow, toneWarm, tonePres, toneAir;
    // Chorus
    DelayLine chorusLine;
    double lfoPhase = 0;
    // Delay
    DelayLine delayLine;
    float delayLp = 0;
    float delaySamples = 0;
    // Riverbero
    DelayLine preDelay;
    std::array<Comb, 8> combs;
    std::array<AllPass, 4> allpasses;

    /**
     * @brief Ricalcola i coefficienti dei filtri.
     */
    void updateFilters() noexcept;
    /**
     * @brief Avvicina i parametri ai valori richiesti.
     */
    void smoothParams() noexcept;
    /**
     * @brief Azzera lo stato del modulo associato alla dissolvenza.
     * @param f Dissolvenza del modulo.
     */
    void clearModule(Fade& f) noexcept;
};

namespace {
/**
 * @brief Avanza una dissolvenza e restituisce il valore del campione.
 * @param f Dissolvenza del modulo.
 * @param step Variazione per campione.
 * @return Valore attuale della dissolvenza.
 */
inline float stepFade(Fade& f, float step) noexcept
{
    if(f.v < f.target){
        f.v = std::min(f.target, f.v + step);
    }
    else if(f.v > f.target){
        f.v = std::max(f.target, f.v - step);
    }
    return f.v;
}
/**
 * @brief Avvicina gradualmente un valore al suo obiettivo.
 * @param v Valore da aggiornare.
 * @param t Valore da raggiungere.
 * @param a Coefficiente di avvicinamento, 0..1.
 */
inline void follow(float& v, float t, float a) noexcept
{
    v += (t - v) * a;
}
}  // namespace

FxChain::FxChain()
    : m_impl(std::make_unique<Impl>())
{}
FxChain::~FxChain() = default;
FxChain::FxChain(FxChain&&) noexcept = default;
FxChain& FxChain::operator=(FxChain&&) noexcept = default;

void FxChain::prepare(double sampleRate)
{
    auto& m = *m_impl;
    m.fs = sampleRate > 0 ? sampleRate : 48000;
    m.smooth = static_cast<float>(1.0 - std::exp(-static_cast<double>(kFxBlock) / (kFxSmoothSec * m.fs)));
    m.fadeStep = static_cast<float>(1.0 / (kFxFadeSec * m.fs));
    m.chorusLine.allocate(static_cast<size_t>(kChorusBufSec * m.fs) + 4);
    m.delayLine.allocate(static_cast<size_t>(kMaxDelaySec * m.fs) + 4);
    m.preDelay.allocate(static_cast<size_t>(kMaxPreDelaySec * m.fs) + 4);
    const double k = m.fs / 44100.0;
    for(unsigned i = 0; i < 8; ++i){
        m.combs[i].buf.assign(std::max<size_t>(1, static_cast<size_t>(kCombTune[i] * k)), 0.0f);
        m.combs[i].pos = 0;
        m.combs[i].store = 0;
    }
    for(unsigned i = 0; i < 4; ++i){
        m.allpasses[i].buf.assign(std::max<size_t>(1, static_cast<size_t>(kAllPassTune[i] * k)), 0.0f);
        m.allpasses[i].pos = 0;
    }
    m.dcR = static_cast<float>(std::exp(-2.0 * kPi * 10.0 / m.fs));
    for(Fade* f : {&m.chain, &m.comp, &m.body, &m.drive, &m.tone, &m.chorus, &m.delay, &m.reverb}){
        f->v = 0;
    }
    for(Fade* f : {&m.comp, &m.body, &m.drive, &m.tone, &m.chorus, &m.delay, &m.reverb}){
        m.clearModule(*f);
    }
    m.cur = m.target;
    m.bodyModel = m.target.body.model;
    m.driveType = m.target.drive.type;
    m.delaySamples = static_cast<float>(m.cur.delay.timeMs * 0.001 * m.fs);
    m.updateFilters();
}

void FxChain::Impl::clearModule(Fade& f) noexcept
{
    if(&f == &comp){
        env = 0;
    }
    if(&f == &body){
        for(auto& b : modes){
            b.clear();
        }
        piezoMid.clear();
        piezoHigh.clear();
    }
    if(&f == &drive){
        drivePre.clear();
        drivePost.clear();
        adaaX1 = 0;
        dcX1 = dcY1 = 0;
    }
    if(&f == &tone){
        toneLow.clear();
        toneWarm.clear();
        tonePres.clear();
        toneAir.clear();
    }
    if(&f == &chorus){
        chorusLine.clear();
        lfoPhase = 0;
    }
    if(&f == &delay){
        delayLine.clear();
        delayLp = 0;
    }
    if(&f == &reverb){
        preDelay.clear();
        for(auto& c : combs){
            std::fill(c.buf.begin(), c.buf.end(), 0.0f);
            c.store = 0;
        }
        for(auto& a : allpasses){
            std::fill(a.buf.begin(), a.buf.end(), 0.0f);
        }
    }
}

void FxChain::setTarget(const FxSettings& fx) noexcept
{
    auto& m = *m_impl;
    m.target = fx;
    if(!m.primed){
        // Primo valore: niente inseguimento dai valori predefiniti.
        m.cur = fx;
        m.bodyModel = fx.body.model;
        m.driveType = fx.drive.type;
        m.delaySamples = static_cast<float>(fx.delay.timeMs * 0.001 * m.fs);
        m.primed = true;
        m.updateFilters();
    }
}

bool FxChain::active() const noexcept
{
    const auto& m = *m_impl;
    return m.target.enabled || m.chain.v > 0.0f;
}

float FxChain::gainReductionDb() const noexcept
{
    return m_impl->grShown.load(std::memory_order_relaxed);
}

void FxChain::Impl::smoothParams() noexcept
{
    const float a = smooth;
    const auto& t = target;
    follow(cur.inputDb, t.inputDb, a);
    follow(cur.outputDb, t.outputDb, a);
    follow(cur.comp.thresholdDb, t.comp.thresholdDb, a);
    follow(cur.comp.ratio, t.comp.ratio, a);
    cur.comp.attackMs = t.comp.attackMs;
    cur.comp.releaseMs = t.comp.releaseMs;
    follow(cur.comp.makeupDb, t.comp.makeupDb, a);
    follow(cur.body.mix, t.body.mix, a);
    follow(cur.body.size, t.body.size, a);
    follow(cur.body.resonance, t.body.resonance, a);
    follow(cur.body.piezo, t.body.piezo, a);
    follow(cur.drive.amount, t.drive.amount, a);
    follow(cur.drive.tone, t.drive.tone, a);
    follow(cur.drive.mix, t.drive.mix, a);
    follow(cur.drive.levelDb, t.drive.levelDb, a);
    follow(cur.tone.lowCutHz, t.tone.lowCutHz, a);
    follow(cur.tone.warmthDb, t.tone.warmthDb, a);
    follow(cur.tone.presenceDb, t.tone.presenceDb, a);
    follow(cur.tone.airDb, t.tone.airDb, a);
    follow(cur.chorus.rateHz, t.chorus.rateHz, a);
    follow(cur.chorus.depth, t.chorus.depth, a);
    follow(cur.chorus.mix, t.chorus.mix, a);
    follow(cur.delay.timeMs, t.delay.timeMs, a);
    follow(cur.delay.feedback, t.delay.feedback, a);
    follow(cur.delay.tone, t.delay.tone, a);
    follow(cur.delay.mix, t.delay.mix, a);
    follow(cur.reverb.size, t.reverb.size, a);
    follow(cur.reverb.damping, t.reverb.damping, a);
    follow(cur.reverb.preDelayMs, t.reverb.preDelayMs, a);
    follow(cur.reverb.mix, t.reverb.mix, a);
}

void FxChain::Impl::updateFilters() noexcept
{
    // Corpo: modi scalati per misura (corpo più grande = più basso) e risonanza.
    const float qScale = 0.5f + 1.5f * cur.body.resonance;  // 0,5x .. 2x
    const auto& tab = kBodyModes[static_cast<size_t>(bodyModel)];
    for(unsigned i = 0; i < kModes; ++i){
        modes[i].c = bandPass(tab[i].hz / cur.body.size, tab[i].q * qScale, fs);
    }
    bodyNorm = bodyNormalization(bodyModel, qScale);
    // Correzione del piezo: meno nasale (1,3 kHz) e meno frizzante (sopra 7 kHz).
    piezoMid.c = designBiquad(EqType::Peak, 1300, -5.0 * cur.body.piezo, 1.2, fs);
    piezoHigh.c = designBiquad(EqType::HighShelf, 7000, -10.0 * cur.body.piezo, 0.7, fs);
    // Drive: passa-alto prima (niente saturazione sui bassi), passa-basso dopo.
    drivePre.c = designBiquad(EqType::HighPass, 90, 0, 0.707, fs);
    drivePost.c = designBiquad(EqType::LowPass, 1200.0 * std::pow(10.0, cur.drive.tone), 0, 0.707, fs);
    // Tono
    toneLow.c = designBiquad(EqType::HighPass, cur.tone.lowCutHz, 0, 0.707, fs);
    toneWarm.c = designBiquad(EqType::Peak, 250, cur.tone.warmthDb, 0.7, fs);
    tonePres.c = designBiquad(EqType::Peak, 2500, cur.tone.presenceDb, 1.0, fs);
    toneAir.c = designBiquad(EqType::HighShelf, 8000, cur.tone.airDb, 0.7, fs);
}

void FxChain::process(const float* in, float* out, unsigned frames) noexcept
{
    auto& m = *m_impl;
    const auto& t = m.target;
    m.chain.target = t.enabled ? 1.0f : 0.0f;
    // Un blocco spento, o con modello/tipo da cambiare, si dissolve verso 0.
    m.comp.target = t.comp.on ? 1.0f : 0.0f;
    m.body.target = t.body.on && t.body.model == m.bodyModel ? 1.0f : 0.0f;
    m.drive.target = t.drive.on && t.drive.type == m.driveType ? 1.0f : 0.0f;
    m.tone.target = t.tone.on ? 1.0f : 0.0f;
    m.chorus.target = t.chorus.on ? 1.0f : 0.0f;
    m.delay.target = t.delay.on ? 1.0f : 0.0f;
    m.reverb.target = t.reverb.on ? 1.0f : 0.0f;
    if(m.chain.idle()){
        if(in != out){
            std::memcpy(out, in, sizeof(float) * frames);
        }
        m.grShown.store(0.0f, std::memory_order_relaxed);
        return;
    }
    m.grMin = 0;
    const float fs = static_cast<float>(m.fs);
    for(unsigned b0 = 0; b0 < frames; b0 += kFxBlock){
        const unsigned n = std::min(kFxBlock, frames - b0);
        m.smoothParams();
        // Cambio di modello o di tipo: avviene a blocco spento (dissolvenza finita).
        if(m.body.v == 0.0f && m.bodyModel != t.body.model){
            m.bodyModel = t.body.model;
            m.clearModule(m.body);
            m.body.target = t.body.on ? 1.0f : 0.0f;
        }
        if(m.drive.v == 0.0f && m.driveType != t.drive.type){
            m.driveType = t.drive.type;
            m.clearModule(m.drive);
            m.drive.target = t.drive.on ? 1.0f : 0.0f;
        }
        // Blocco che riparte da spento: niente code o stati vecchi.
        for(Fade* f : {&m.comp, &m.body, &m.drive, &m.tone, &m.chorus, &m.delay, &m.reverb}){
            if(f->v == 0.0f && f->target > 0.0f){
                m.clearModule(*f);
            }
        }
        m.updateFilters();
        const auto& c = m.cur;
        const float inG = dbToGain(c.inputDb), outG = dbToGain(c.outputDb);
        // Compressore
        const float attA = 1.0f - std::exp(-1.0f / (0.001f * c.comp.attackMs * fs));
        const float relA = 1.0f - std::exp(-1.0f / (0.001f * c.comp.releaseMs * fs));
        const float slope = 1.0f / std::max(1.0f, c.comp.ratio) - 1.0f;
        constexpr float knee = 6.0f;
        // Drive
        const float driveG = dbToGain(c.drive.amount * 36.0f);
        const float driveOut = dbToGain(c.drive.levelDb) / std::sqrt(driveG);
        // Chorus: due voci in controfase, 12 ms +/- fino a 7 ms.
        const double lfoStep = 2.0 * kPi * c.chorus.rateHz / m.fs;
        const double chBase = 0.012 * m.fs, chDepth = 0.007 * m.fs * c.chorus.depth;
        // Delay: ripetizioni filtrate (1,5..16 kHz) nel ritorno.
        const float delayTarget = static_cast<float>(c.delay.timeMs * 0.001 * m.fs);
        const float lpHz = 1500.0f * std::pow(10.0f, c.delay.tone * 1.03f);
        const float lpA = 1.0f - std::exp(-2.0f * static_cast<float>(kPi) * lpHz / fs);
        // Riverbero (valori di Freeverb)
        const float rvFb = 0.7f + 0.28f * c.reverb.size;
        const float rvDamp = 0.4f * c.reverb.damping;
        const double rvPre = std::max(1.0, c.reverb.preDelayMs * 0.001 * m.fs);
        const float step = m.fadeStep;

        for(unsigned i = b0; i < b0 + n; ++i){
            const float dry = in[i];
            float x = dry * inG;
            // 1. Compressore (rivelatore di picco, ginocchio morbido di 6 dB)
            if(!m.comp.idle()){
                const float g = stepFade(m.comp, step);
                const float a = std::fabs(x);
                m.env += (a > m.env ? attA : relA) * (a - m.env);
                const float lvl = 20.0f * std::log10(m.env + 1e-9f);
                const float over = lvl - c.comp.thresholdDb;
                float gr = 0.0f;
                if(2.0f * over > knee){
                    gr = slope * over;
                }
                else if(2.0f * over > -knee){
                    gr = slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
                }
                m.grMin = std::min(m.grMin, gr * g);
                const float y = x * dbToGain(gr + c.comp.makeupDb);
                x += g * (y - x);
            }
            // 2. Corpo acustico
            if(!m.body.idle()){
                const float g = stepFade(m.body, step);
                const float p = m.piezoHigh.run(m.piezoMid.run(x));
                float res = kBodyDirect * p;
                const auto& tab = kBodyModes[static_cast<size_t>(m.bodyModel)];
                for(unsigned k = 0; k < kModes; ++k){
                    res += tab[k].gain * m.modes[k].run(p);
                }
                const float wet = p + c.body.mix * (res * m.bodyNorm - p);
                x += g * (wet - x);
            }
            // 3. Drive (ADAA del primo ordine)
            if(!m.drive.idle()){
                const float g = stepFade(m.drive, step);
                const double u = m.drivePre.run(x) * driveG;
                const double du = u - m.adaaX1;
                double s;
                if(std::fabs(du) > 1e-5){
                    s = (shapeIntegral(m.driveType, u) - shapeIntegral(m.driveType, m.adaaX1)) / du;
                }
                else{
                    s = shape(m.driveType, 0.5 * (u + m.adaaX1));
                }
                m.adaaX1 = u;
                // La curva asimmetrica crea una componente continua: tolta qui.
                const float sv = static_cast<float>(s);
                const float dc = sv - m.dcX1 + m.dcR * m.dcY1;
                m.dcX1 = sv;
                m.dcY1 = dc;
                const float sat = m.drivePost.run(dc) * driveOut;
                const float wet = x + c.drive.mix * (sat - x);
                x += g * (wet - x);
            }
            // 4. Tono
            if(!m.tone.idle()){
                const float g = stepFade(m.tone, step);
                const float y = m.toneAir.run(m.tonePres.run(m.toneWarm.run(m.toneLow.run(x))));
                x += g * (y - x);
            }
            // 5. Chorus
            if(!m.chorus.idle()){
                const float g = stepFade(m.chorus, step);
                m.chorusLine.push(x);
                const double s1 = std::sin(m.lfoPhase);
                const float v1 = m.chorusLine.read(chBase + chDepth * s1);
                const float v2 = m.chorusLine.read(chBase - chDepth * s1);
                m.lfoPhase += lfoStep;
                if(m.lfoPhase > 2.0 * kPi){
                    m.lfoPhase -= 2.0 * kPi;
                }
                const float wet = x + c.chorus.mix * (0.5f * (v1 + v2) - x);
                x += g * (wet - x);
            }
            // 6. Delay (tempo inseguito: il cambio dà una breve variazione di intonazione, come un'eco a nastro)
            if(!m.delay.idle()){
                const float g = stepFade(m.delay, step);
                m.delaySamples += (delayTarget - m.delaySamples) * 0.0005f;
                const float d = m.delayLine.read(m.delaySamples);
                m.delayLp += lpA * (d - m.delayLp);
                m.delayLine.push(x + m.delayLp * c.delay.feedback);
                const float wet = x + c.delay.mix * d;
                x += g * (wet - x);
            }
            // 7. Riverbero
            if(!m.reverb.idle()){
                const float g = stepFade(m.reverb, step);
                m.preDelay.push(x);
                const float rin = m.preDelay.read(rvPre) * 0.015f;
                float acc = 0;
                for(auto& cb : m.combs){
                    acc += cb.run(rin, rvFb, rvDamp);
                }
                for(auto& ap : m.allpasses){
                    acc = ap.run(acc);
                }
                const float wet = x * (1.0f - 0.5f * c.reverb.mix) + c.reverb.mix * 3.0f * acc;
                x += g * (wet - x);
            }
            x *= outG;
            // Catena: dissolvenza fra diretto ed elaborato.
            const float gc = stepFade(m.chain, step);
            float y = dry + gc * (x - dry);
            if(!std::isfinite(y)){
                y = 0.0f;
            }
            out[i] = y;
        }
    }
    // Catena spenta del tutto: stato azzerato per la prossima accensione.
    if(m.chain.idle()){
        for(Fade* f : {&m.comp, &m.body, &m.drive, &m.tone, &m.chorus, &m.delay, &m.reverb}){
            if(f->v > 0.0f){
                m.clearModule(*f);
            }
            f->v = 0;
        }
    }
    m.grShown.store(m.grMin, std::memory_order_relaxed);
}

}  // namespace zl8
