// ZOOM L-8 ADVANCED - Spartito che segue l'esecuzione.
//
// 1. Lettura MusicXML (pugixml; .mxl decompresso con miniz): parti, battute,
//    indicazioni di tempo, note, segni di chiamata, dinamiche. Ritornelli e
//    volte vengono srotolati nell'ordine di esecuzione.
// 2. Inseguitore: cromagramma dell'audio (12 classi di altezza) confrontato
//    con quello delle note scritte, su una griglia di 1/12 di quarto. La
//    posizione è una distribuzione di probabilità che avanza al tempo stimato
//    (rapporto sul tempo scritto, aggiornato dalla pendenza della posizione
//    nel tempo: segue rallentando e accelerando). Silenzio dove lo spartito ha
//    note = i musicisti si sono fermati.
#include "AudioApp.h"

#include <miniz.h>
#include <pugixml.hpp>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <numeric>
#include <set>
#include <sstream>

namespace zl8 {

// ===========================================================================
// Modello dello spartito
// ===========================================================================
int ScoreMeasure::conductBeats() const
{
    if(beatType == 8 && beats >= 6 && beats % 3 == 0){
        return beats / 3;  // tempi composti
    }
    return std::max(1, beats);
}

double ScoreMeasure::beatUnit() const
{
    const double unit = 4.0 / std::max(1, beatType);
    if(beatType == 8 && beats >= 6 && beats % 3 == 0){
        return unit * 3.0;
    }
    return unit;
}

double Score::length() const
{
    if(measures.empty()){
        return 0;
    }
    return measures.back().start + measures.back().length;
}

double Score::bpmAt(double pos) const
{
    double bpm = tempos.empty() ? 120.0 : tempos.front().bpm;
    for(const auto& t : tempos){
        if(t.pos > pos + 1e-9){
            break;
        }
        bpm = t.bpm;
    }
    return bpm;
}

double Score::secondsAt(double pos) const
{
    double sec = 0, at = 0, bpm = tempos.empty() ? 120.0 : tempos.front().bpm;
    for(const auto& t : tempos){
        if(t.pos >= pos){
            break;
        }
        if(t.pos > at){
            sec += (t.pos - at) * 60.0 / bpm;
            at = t.pos;
        }
        bpm = t.bpm;
    }
    return sec + (pos - at) * 60.0 / bpm;
}

double Score::posAtSeconds(double target) const
{
    double sec = 0, at = 0, bpm = tempos.empty() ? 120.0 : tempos.front().bpm;
    for(const auto& t : tempos){
        if(t.pos > at){
            const double segSec = (t.pos - at) * 60.0 / bpm;
            if(sec + segSec >= target){
                break;
            }
            sec += segSec;
            at = t.pos;
        }
        bpm = t.bpm;
    }
    return at + (target - sec) * bpm / 60.0;
}

int Score::measureAt(double pos) const
{
    if(measures.empty()){
        return -1;
    }
    const auto it = std::upper_bound(measures.begin(), measures.end(), pos,
                                     [](double p, const ScoreMeasure& m) { return p < m.start; });
    if(it == measures.begin()){
        return 0;
    }
    return static_cast<int>(std::distance(measures.begin(), it)) - 1;
}

int Score::findMeasure(const std::string& number) const
{
    for(size_t i = 0; i < measures.size(); ++i){
        if(measures[i].number == number){
            return static_cast<int>(i);
        }
    }
    return -1;
}

const char* followStatusName(FollowStatus s)
{
    switch(s){
        case FollowStatus::NoScore: return "NESSUNO SPARTITO";
        case FollowStatus::Waiting: return "IN ATTESA";
        case FollowStatus::Following: return "SEGUE";
        case FollowStatus::Stopped: return "FERMO";
        case FollowStatus::Lost: return "INCERTO";
        case FollowStatus::Ended: return "FINE";
    }
    return "?";
}

// ===========================================================================
// MusicXML
// ===========================================================================
namespace {

// Limiti contro i file rovinati o costruiti apposta: ben oltre qualsiasi
// partitura vera, ma tali da non esaurire la memoria del PC.
constexpr size_t kMaxScoreBytes = 64u * 1024 * 1024;  // anche dopo la decompressione
constexpr size_t kMaxScoreNotes = 2'000'000;          // con i ritornelli srotolati
constexpr double kMaxMeasureQuarters = 1024;
constexpr double kMaxScoreQuarters = 200'000;  // ~28 ore a 120

/**
 * @brief Testo del file in UTF-8 valido: i byte sbagliati diventano "?" (la pagina del direttore è JSON, che non accetta altro).
 * @param s Testo da elaborare.
 * @return Testo in UTF-8 valido.
 */
std::string validUtf8(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for(size_t i = 0; i < s.size();){
        const auto c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c <= 0xDF ? 2
                                    : c >= 0xE0 && c <= 0xEF   ? 3
                                    : c >= 0xF0 && c <= 0xF4   ? 4
                                                               : 0;
        bool ok = n > 0 && i + n <= s.size();
        for(size_t k = 1; ok && k < n; ++k){
            ok = (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        }
        if(ok && n > 2){
            const auto d = static_cast<unsigned char>(s[i + 1]);
            ok = !(c == 0xE0 && d < 0xA0) && !(c == 0xED && d > 0x9F) && !(c == 0xF0 && d < 0x90) && !(c == 0xF4 && d > 0x8F);
        }
        if(ok){
            out.append(s, i, n);
            i += n;
        }
        else{
            out += '?';
            ++i;
        }
    }
    return out;
}

/**
 * @brief Legge la durata di un elemento, in divisioni.
 *
 * Durata scritta nel file, in divisioni: mai negativa, infinita o NaN.
 * @param el Elemento XML da leggere.
 * @param divisions Divisioni per quarto.
 * @return Durata in divisioni.
 */
double durationOf(const pugi::xml_node& el, double divisions)
{
    const double d = el.child("duration").text().as_double(0) / divisions;
    return std::isfinite(d) ? std::clamp(d, 0.0, kMaxMeasureQuarters) : 0.0;
}

/**
 * @brief Restituisce il testo senza spazi esterni, in UTF-8 valido.
 * @param s Testo da elaborare.
 * @return Il testo senza spazi esterni, in UTF-8 valido.
 */
std::string trimmed(std::string s)
{
    const auto a = s.find_first_not_of(" \t\r\n");
    if(a == std::string::npos){
        return {};
    }
    const auto b = s.find_last_not_of(" \t\r\n");
    return validUtf8(s.substr(a, b - a + 1));
}

/**
 * @brief Eventi di una battuta del file, in quarti dall'inizio della battuta.
 */
typedef struct RawNote
{
    double onset = 0, dur = 0;
    int midi = 60;
    bool tied = false;
} RawNote;
/**
 * @brief Indicazione letta da una battuta del file.
 */
typedef struct RawMark
{
    double at = 0;
    ScoreMark::Kind kind = ScoreMark::Kind::Words;
    std::string text;
} RawMark;
/**
 * @brief Tempo metronomico letto da una battuta del file.
 */
typedef struct RawTempo
{
    double at = 0;
    double bpm = 120;
} RawTempo;
/**
 * @brief Battuta letta dal file, prima dei ritornelli.
 */
typedef struct RawMeasure
{
    std::string number;
    double length = 0;  // massimo raggiunto dalle parti
    int beats = 4, beatType = 4;
    bool forwardRepeat = false;
    bool backwardRepeat = false;
    int repeatTimes = 2;
    std::vector<int> ending;   // numeri della volta che inizia qui (vuoto = nessuna)
    bool endingStops = false;  // la volta finisce qui
    bool implicit = false;
    std::vector<std::vector<RawNote>> notes;  // per parte
    std::vector<RawMark> marks;
    std::vector<RawTempo> tempos;
} RawMeasure;

/**
 * @brief Restituisce il semitono corrispondente al nome della nota.
 * @param step Nome della nota, da C a B.
 * @return Il semitono corrispondente al nome della nota.
 */
int stepSemitone(char step)
{
    switch(step){
        case 'C': return 0;
        case 'D': return 2;
        case 'E': return 4;
        case 'F': return 5;
        case 'G': return 7;
        case 'A': return 9;
        case 'B': return 11;
    }
    return -1;
}

/**
 * @brief Restituisce i numeri delle volte di un ritornello.
 * @param text Testo da elaborare.
 * @return I numeri delle volte di un ritornello.
 */
std::vector<int> parseEndingNumbers(const std::string& text)
{
    std::vector<int> out;
    int cur = -1;
    for(char c : text + ","){
        if(c >= '0' && c <= '9'){
            cur = std::min(9999, (cur < 0 ? 0 : cur * 10) + (c - '0'));
        }
        else{
            if(cur > 0){
                out.push_back(cur);
            }
            cur = -1;
        }
    }
    return out;
}

/**
 * @brief Restituisce la durata in quarti di una figura musicale.
 * @param unit Nome della figura in MusicXML.
 * @param dotted true se la figura è puntata.
 * @return La durata in quarti di una figura musicale.
 */
double beatUnitQuarters(const std::string& unit, bool dotted)
{
    static const std::map<std::string, double> k = {{"whole", 4.0},  {"half", 2.0},  {"quarter", 1.0},
                                                    {"eighth", 0.5}, {"16th", 0.25}, {"32nd", 0.125},
                                                    {"breve", 8.0}};
    const auto it = k.find(unit);
    const double q = it == k.end() ? 1.0 : it->second;
    return dotted ? q * 1.5 : q;
}

const char* const kDynamics[] = {"pppppp", "ppppp", "pppp", "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff",
                                 "ffff", "fffff", "ffffff", "sf", "sfz", "sffz", "sfp", "sfpp", "fp", "rf",
                                 "rfz", "fz", "n", "pf", "sfzp"};

}  // namespace

bool parseMusicXml(std::string_view xml, Score& out, std::string& error, std::vector<std::string>* warnings)
{
    out = Score{};
    pugi::xml_document doc;
    const auto res = doc.load_buffer(xml.data(), xml.size(), pugi::parse_default, pugi::encoding_auto);
    if(!res){
        error = std::string("file MusicXML non valido: ") + res.description();
        return false;
    }
    const auto root = doc.child("score-partwise");
    if(!root){
        if(doc.child("score-timewise")){
            error = "formato MusicXML 'timewise' non supportato: esporta in 'partwise'";
        }
        else{
            error = "non è uno spartito MusicXML (manca score-partwise)";
        }
        return false;
    }
    auto warn = [&](const std::string& w) {
        if(warnings && std::find(warnings->begin(), warnings->end(), w) == warnings->end()){
            warnings->push_back(w);
        }
    };

    out.title = trimmed(root.child("work").child("work-title").text().as_string());
    if(out.title.empty()){
        out.title = trimmed(root.child("movement-title").text().as_string());
    }
    for(auto c : root.child("identification").children("creator")){
        if(std::string(c.attribute("type").as_string()) == "composer"){
            out.composer = trimmed(c.text().as_string());
        }
    }

    std::map<std::string, size_t> partIndex;
    for(auto sp : root.child("part-list").children("score-part")){
        ScorePart p;
        p.id = sp.attribute("id").as_string();
        p.name = trimmed(sp.child("part-name").text().as_string());
        if(p.name.empty()){
            p.name = trimmed(sp.child("part-abbreviation").text().as_string());
        }
        if(p.name.empty()){
            p.name = p.id;
        }
        partIndex[p.id] = out.parts.size();
        out.parts.push_back(p);
    }
    std::vector<pugi::xml_node> partNodes;
    for(auto pn : root.children("part")){
        const std::string id = pn.attribute("id").as_string();
        if(!partIndex.count(id)){
            partIndex[id] = out.parts.size();
            out.parts.push_back({id, id});
        }
        partNodes.push_back(pn);
    }
    if(partNodes.empty()){
        error = "lo spartito non contiene parti";
        return false;
    }
    if(out.parts.size() > 64){
        error = "troppe parti nello spartito (massimo 64)";
        return false;
    }

    std::vector<RawMeasure> raw;
    for(size_t pi = 0; pi < partNodes.size(); ++pi){
        const size_t part = partIndex[partNodes[pi].attribute("id").as_string()];
        double divisions = 1;
        int transpose = 0;
        int beats = 4, beatType = 4;
        size_t mi = 0;
        for(auto meas : partNodes[pi].children("measure")){
            if(raw.size() <= mi){
                raw.emplace_back();
                raw[mi].notes.resize(out.parts.size());
                raw[mi].number = validUtf8(meas.attribute("number").as_string());
                raw[mi].implicit = std::string(meas.attribute("implicit").as_string()) == "yes";
            }
            auto& rm = raw[mi];
            const bool first = pi == 0;
            double cursor = 0, maxCursor = 0, lastOnset = 0;
            for(auto el : meas.children()){
                const std::string name = el.name();
                if(name == "attributes"){
                    if(auto d = el.child("divisions")){
                        const double v = d.text().as_double(1);
                        divisions = std::isfinite(v) && v > 0 ? std::max(1e-3, v) : 1.0;
                    }
                    if(auto t = el.child("time")){
                        const std::string b = t.child_value("beats");
                        // "3+2" (tempi additivi): somma delle parti.
                        int sum = 0, curv = 0;
                        for(char c : b + "+"){
                            if(c >= '0' && c <= '9'){
                                curv = std::min(999, curv * 10 + (c - '0'));
                            }
                            else{
                                sum += curv;
                                curv = 0;
                            }
                        }
                        if(sum > 0){
                            beats = std::min(sum, 256);
                        }
                        const int bt = t.child("beat-type").text().as_int(0);
                        if(bt > 0){
                            beatType = std::min(bt, 1024);
                        }
                    }
                    if(auto tr = el.child("transpose")){
                        transpose = std::clamp(tr.child("chromatic").text().as_int(0), -60, 60) +
                                    12 * std::clamp(tr.child("octave-change").text().as_int(0), -9, 9);
                    }
                }
                else if(name == "note"){
                    if(el.child("grace") || el.child("cue")){
                        continue;  // nessuna durata
                    }
                    const double dur = durationOf(el, divisions);
                    const bool chord = static_cast<bool>(el.child("chord"));
                    const double onset = chord ? lastOnset : cursor;
                    if(!chord){
                        lastOnset = cursor;
                    }
                    if(auto pitch = el.child("pitch")){
                        const std::string step = pitch.child_value("step");
                        const int semi = step.empty() ? -1 : stepSemitone(step[0]);
                        if(semi >= 0){
                            RawNote n;
                            n.onset = onset;
                            n.dur = dur;
                            const double alter = pitch.child("alter").text().as_double(0);
                            n.midi = (std::clamp(pitch.child("octave").text().as_int(4), -1, 12) + 1) * 12 + semi +
                                     (std::isfinite(alter) ? static_cast<int>(std::lround(std::clamp(alter, -12.0, 12.0))) : 0) +
                                     transpose;
                            for(auto tie : el.children("tie")){
                                if(std::string(tie.attribute("type").as_string()) == "stop"){
                                    n.tied = true;
                                }
                            }
                            if(dur > 0){
                                rm.notes[part].push_back(n);
                            }
                        }
                    }
                    else if(el.child("unpitched")){
                        // Percussioni: nessuna altezza da riconoscere.
                    }
                    if(!chord){
                        cursor = std::min(kMaxMeasureQuarters, cursor + dur);
                    }
                }
                else if(name == "backup"){
                    cursor = std::max(0.0, cursor - durationOf(el, divisions));
                }
                else if(name == "forward"){
                    cursor = std::min(kMaxMeasureQuarters, cursor + durationOf(el, divisions));
                }
                else if(name == "direction" && first){
                    for(auto dt : el.children("direction-type")){
                        if(auto r = dt.child("rehearsal")){
                            rm.marks.push_back({cursor, ScoreMark::Kind::Rehearsal, trimmed(r.text().as_string())});
                        }
                        for(auto w : dt.children("words")){
                            const auto t = trimmed(w.text().as_string());
                            if(!t.empty()){
                                rm.marks.push_back({cursor, ScoreMark::Kind::Words, t});
                            }
                        }
                        if(auto d = dt.child("dynamics")){
                            for(auto c : d.children()){
                                std::string t = c.name();
                                if(t == "other-dynamics"){
                                    t = trimmed(c.text().as_string());
                                }
                                if(!t.empty()){
                                    rm.marks.push_back({cursor, ScoreMark::Kind::Dynamic, t});
                                }
                            }
                        }
                        if(auto m = dt.child("metronome")){
                            const double pm = m.child("per-minute").text().as_double(0);
                            if(pm > 0){
                                const double q = beatUnitQuarters(m.child_value("beat-unit"),
                                                                  static_cast<bool>(m.child("beat-unit-dot")));
                                rm.tempos.push_back({cursor, pm * q});
                            }
                        }
                    }
                    if(auto s = el.child("sound")){
                        if(auto t = s.attribute("tempo")){
                            if(t.as_double() > 0){
                                rm.tempos.push_back({cursor, t.as_double()});
                            }
                        }
                        if(s.attribute("dacapo") || s.attribute("dalsegno") || s.attribute("tocoda")){
                            warn("D.C., D.S. e Coda non vengono seguiti: lo spartito prosegue in ordine");
                        }
                    }
                }
                else if(name == "sound" && first){
                    if(auto t = el.attribute("tempo")){
                        if(t.as_double() > 0){
                            rm.tempos.push_back({cursor, t.as_double()});
                        }
                    }
                    if(el.attribute("dacapo") || el.attribute("dalsegno") || el.attribute("tocoda")){
                        warn("D.C., D.S. e Coda non vengono seguiti: lo spartito prosegue in ordine");
                    }
                }
                else if(name == "barline" && first){
                    if(auto rep = el.child("repeat")){
                        const std::string dir = rep.attribute("direction").as_string();
                        if(dir == "forward"){
                            rm.forwardRepeat = true;
                        }
                        if(dir == "backward"){
                            rm.backwardRepeat = true;
                            rm.repeatTimes = std::clamp(rep.attribute("times").as_int(2), 2, 16);
                        }
                    }
                    if(auto end = el.child("ending")){
                        const std::string type = end.attribute("type").as_string();
                        if(type == "start"){
                            rm.ending = parseEndingNumbers(end.attribute("number").as_string());
                        }
                        if(type == "stop" || type == "discontinue"){
                            rm.endingStops = true;
                        }
                    }
                }
                maxCursor = std::max(maxCursor, cursor);
            }
            if(first){
                rm.beats = beats;
                rm.beatType = beatType;
            }
            rm.length = std::max(rm.length, maxCursor);
            ++mi;
        }
    }
    if(raw.empty()){
        error = "lo spartito non contiene battute";
        return false;
    }
    for(auto& rm : raw){
        const double nominal = rm.beats * 4.0 / rm.beatType;
        // Battuta vuota o incompleta: misura scritta (le anacrusi restano corte).
        if(rm.length <= 1e-9 || (!rm.implicit && rm.length < nominal - 1e-6 && &rm != &raw.front())){
            rm.length = nominal;
        }
    }

    // Srotolamento dei ritornelli.
    std::vector<int> order;
    {
        const int n = static_cast<int>(raw.size());
        std::vector<int> done(raw.size(), 0);
        int repeatStart = 0, pass = 1;
        std::vector<int> ending;  // volta in corso (vuoto = nessuna)
        bool jumped = false;
        int i = 0;
        while(i < n && order.size() < 20000){
            const auto& m = raw[static_cast<size_t>(i)];
            if(m.forwardRepeat && !jumped){
                repeatStart = i;
                pass = 1;
            }
            jumped = false;
            if(!m.ending.empty() && std::find(m.ending.begin(), m.ending.end(), pass) == m.ending.end()){
                // Volta che non tocca a questo passaggio: salta alla sua fine.
                int j = i;
                while(j < n - 1 && !raw[static_cast<size_t>(j)].endingStops){
                    ++j;
                }
                i = j + 1;
                continue;
            }
            order.push_back(i);
            if(!m.ending.empty()){
                ending = m.ending;
            }
            const std::vector<int> volta = ending;
            if(m.endingStops){
                ending.clear();
            }
            if(m.backwardRepeat){
                auto& d = done[static_cast<size_t>(i)];
                // "1, 2" seguita da un'altra volta: si torna indietro a ogni
                // passaggio scritto, anche se il file non dice quante volte.
                const bool more = i + 1 < n && !raw[static_cast<size_t>(i) + 1].ending.empty();
                const int times = more ? std::max(m.repeatTimes, static_cast<int>(volta.size()) + 1) : m.repeatTimes;
                if(d < times - 1){
                    ++d;
                    ++pass;
                    i = repeatStart;
                    jumped = true;
                    continue;
                }
                d = 0;
                pass = 1;
                repeatStart = i + 1;
            }
            else if(m.endingStops){
                // Ultima volta finita: un ritornello successivo riparte da qui.
                pass = 1;
                repeatStart = i + 1;
            }
            ++i;
        }
        if(order.size() >= 20000){
            warn("ritornelli troppo lunghi: spartito troncato");
        }
    }

    double at = 0;
    std::vector<ScoreTempo> tempos;
    for(int idx : order){
        const auto& rm = raw[static_cast<size_t>(idx)];
        ScoreMeasure m;
        m.number = rm.number.empty() ? std::to_string(idx + 1) : rm.number;
        m.sourceIndex = idx;
        m.start = at;
        m.length = rm.length;
        m.beats = rm.beats;
        m.beatType = rm.beatType;
        out.measures.push_back(m);
        size_t count = 0;
        for(const auto& part : rm.notes){
            count += part.size();
        }
        if(out.notes.size() + count > kMaxScoreNotes || at + rm.length > kMaxScoreQuarters){
            out.measures.pop_back();
            warn("spartito troppo lungo: troncato alla battuta " + m.number);
            break;
        }
        for(size_t p = 0; p < rm.notes.size(); ++p){
            for(const auto& n : rm.notes[p]){
                out.notes.push_back({at + n.onset, n.dur, n.midi, static_cast<int>(p), n.tied});
            }
        }
        for(const auto& mk : rm.marks){
            out.marks.push_back({at + mk.at, mk.kind, mk.text});
        }
        for(const auto& t : rm.tempos){
            tempos.push_back({at + t.at, t.bpm});
        }
        at += rm.length;
    }
    out.sourceMeasures = static_cast<int>(raw.size());
    std::stable_sort(out.notes.begin(), out.notes.end(),
                     [](const ScoreNote& a, const ScoreNote& b) { return a.onset < b.onset; });
    std::stable_sort(out.marks.begin(), out.marks.end(),
                     [](const ScoreMark& a, const ScoreMark& b) { return a.pos < b.pos; });
    std::stable_sort(tempos.begin(), tempos.end(), [](const ScoreTempo& a, const ScoreTempo& b) { return a.pos < b.pos; });
    // Un solo tempo per posizione (sound e metronomo nello stesso punto).
    for(const auto& t : tempos){
        const double bpm = std::clamp(t.bpm, 10.0, 400.0);
        if(!out.tempos.empty() && std::fabs(out.tempos.back().pos - t.pos) < 1e-6){
            out.tempos.back().bpm = bpm;
        }
        else if(out.tempos.empty() || std::fabs(out.tempos.back().bpm - bpm) > 1e-6){
            out.tempos.push_back({t.pos, bpm});
        }
    }
    if(out.tempos.empty() || out.tempos.front().pos > 1e-6){
        if(out.tempos.empty()){
            warn("nessuna indicazione di tempo: si usa 120 alla semiminima");
        }
        out.tempos.insert(out.tempos.begin(), {0.0, out.tempos.empty() ? 120.0 : out.tempos.front().bpm});
    }
    if(out.notes.empty()){
        warn("lo spartito non ha note con altezza: con l'ascolto non si può seguire");
    }
    return true;
}

bool loadScore(const std::filesystem::path& file, Score& out, std::string& error, std::vector<std::string>* warnings)
{
    std::ifstream in(file, std::ios::binary);
    if(!in){
        error = "impossibile aprire " + file.filename().string();
        return false;
    }
    std::error_code ec;
    const auto fileSize = std::filesystem::file_size(file, ec);
    if(ec || fileSize > kMaxScoreBytes){  // misura controllata prima di leggere
        error = ec ? "impossibile leggere " + file.filename().string() : "file troppo grande";
        return false;
    }
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if(data.size() >= 4 && data.compare(0, 4, "PK\x03\x04", 4) == 0){
        // .mxl: zip. Il file principale è indicato in META-INF/container.xml.
        mz_zip_archive zip{};
        if(!mz_zip_reader_init_mem(&zip, data.data(), data.size(), 0)){
            error = "archivio .mxl non valido";
            return false;
        }
        auto extract = [&](const char* name, std::string& outText) {
            const int idx = mz_zip_reader_locate_file(&zip, name, nullptr, 0);
            if(idx < 0){
                return false;
            }
            // Pochi KB possono decomprimersi in molti GB: si guarda prima la misura dichiarata.
            mz_zip_archive_file_stat st{};
            if(!mz_zip_reader_file_stat(&zip, static_cast<mz_uint>(idx), &st) || st.m_uncomp_size > kMaxScoreBytes){
                return false;
            }
            size_t size = 0;
            void* p = mz_zip_reader_extract_to_heap(&zip, static_cast<mz_uint>(idx), &size, 0);
            if(!p){
                return false;
            }
            outText.assign(static_cast<const char*>(p), size);
            mz_free(p);
            return true;
        };
        std::string container, rootName, xml;
        if(extract("META-INF/container.xml", container)){
            pugi::xml_document c;
            if(c.load_buffer(container.data(), container.size())){
                rootName = c.child("container").child("rootfiles").child("rootfile").attribute("full-path").as_string();
            }
        }
        bool ok = !rootName.empty() && extract(rootName.c_str(), xml);
        if(!ok){
            // Senza container: il primo .xml / .musicxml fuori da META-INF.
            const mz_uint n = mz_zip_reader_get_num_files(&zip);
            for(mz_uint i = 0; i < n && !ok; ++i){
                char name[512];
                mz_zip_reader_get_filename(&zip, i, name, sizeof(name));
                const std::string s = name;
                const bool isXml = s.size() > 4 && (s.ends_with(".xml") || s.ends_with(".musicxml"));
                if(isXml && s.rfind("META-INF", 0) != 0){
                    ok = extract(name, xml);
                }
            }
        }
        mz_zip_reader_end(&zip);
        if(!ok){
            error = "nell'archivio .mxl non c'è lo spartito";
            return false;
        }
        data = std::move(xml);
    }
    return parseMusicXml(data, out, error, warnings);
}

// ===========================================================================
// Inseguitore
// ===========================================================================
namespace {
constexpr int kCellsPerQuarter = 12;  // griglia: terzine e sedicesimi
constexpr double kHopSec = 0.02;      // ~50 analisi al secondo
constexpr double kFrameSec = 0.085;   // finestra FFT (~4096 campioni a 48 kHz)
constexpr double kQueueSec = 2.0;
constexpr float kKappa = 7.0f;           // nitidezza del confronto delle note (tolleranza 0)
constexpr double kTempoWindowSec = 3.0;  // finestra per stimare il tempo
using Clock = std::chrono::steady_clock;

/**
 * @brief Tempo fisso: posizione dopo 'sec' secondi partendo da 'pos'.
 *
 * Con fixedBpm i movimenti del direttore hanno tutti la stessa durata (in 6/8 il movimento è la
 * semiminima puntata); senza, si va al tempo scritto per freeTempo.
 * @param sc Spartito da usare.
 * @param pos Posizione nello spartito, in quarti.
 * @param sec Tempo in secondi.
 * @param st Impostazioni dell'inseguitore.
 * @return Nuova posizione in quarti.
 */
double freeAdvance(const Score& sc, double pos, double sec, const FollowSettings& st)
{
    const double len = sc.length();
    if(st.fixedBpm <= 0){
        return std::min(len, sc.posAtSeconds(sc.secondsAt(pos) + sec * st.freeTempo));
    }
    int m = sc.measureAt(pos);
    while(sec > 0 && m >= 0 && m < static_cast<int>(sc.measures.size())){
        const auto& ms = sc.measures[static_cast<size_t>(m)];
        const double rate = st.fixedBpm * ms.beatUnit() / 60.0;  // quarti al secondo
        const double end = ms.start + ms.length;
        const double need = (end - pos) / rate;
        if(sec <= need){
            return pos + sec * rate;
        }
        sec -= need;
        pos = end;
        ++m;
    }
    return std::min(pos, len);
}

/**
 * @brief Restituisce la prima potenza di due non inferiore al valore.
 * @param v Valore da elaborare.
 * @return La prima potenza di due non inferiore al valore.
 */
unsigned nextPow2(unsigned v)
{
    unsigned p = 1;
    while(p < v){
        p <<= 1;
    }
    return p;
}
}  // namespace

/**
 * @brief Stato interno dell'inseguitore.
 */
struct ScoreFollower::Impl
{
    // --- Configurazione (thread GUI, protetta da mutex) ----------------------
    mutable std::mutex mutex;
    std::shared_ptr<const Score> score;
    FollowSettings settings;
    bool running = false;
    // Comandi in attesa per il thread di analisi.
    bool rebuild = false;  // nuovo spartito o nuove parti
    bool cmdLocate = false;
    double locateTo = 0;
    bool cmdStart = false;
    double backingSec = 0;
    bool backingPlaying = false;
    FollowState published;
    Clock::time_point publishedAt = Clock::now();
    uint64_t serial = 0;

    // --- Audio ----------------------------------------------------------------
    std::unique_ptr<SpscRing<float>> ring;
    unsigned sampleRate = 48000;
    unsigned frameSize = 4096, hop = 960;

    // --- Thread di analisi (solo lui tocca i campi sotto) ---------------------
    std::mutex work;
    SpectrumCore core;
    std::vector<float> window, power, chunk;
    size_t filled = 0;
    std::vector<std::array<float, 12>> binChroma;  // pesi delle classi per ogni bin
    std::vector<int> binPc;
    std::vector<float> binW;
    // Spartito in forma di celle.
    std::shared_ptr<const Score> active;
    uint64_t partMask = 0;
    float tolerance = 1.0f;                        // semitoni (FollowSettings::toleranceSemi)
    std::vector<std::array<float, 12>> segChroma;  // modello per segmento
    std::vector<bool> segRest;
    std::vector<int> cellSeg;  // segmento di ogni cella
    std::vector<double> cellBpm;
    std::vector<float> prob, tmp, segLik, segSim;
    int cells = 0;
    // Stato.
    FollowStatus status = FollowStatus::NoScore;
    double pos = 0;     // quarti (uscita filtrata)
    double rawPos = 0;  // massimo della distribuzione
    double ratio = 1.0;
    float confidence = 0;
    float levelDb = -120;
    double analysisTime = 0;  // secondi di audio analizzati
    double silentFor = 0;
    double silenceStartPos = -1;
    double lowConfFor = 0;
    bool heardSound = false;
    std::deque<std::pair<double, double>> history;  // (tempo, posizione)
    // Libero / Base.
    Clock::time_point freeT0 = Clock::now();
    double freePos0 = 0;

    std::thread thread;
    std::mutex wakeMutex;
    std::condition_variable wake;
    bool stopThread = false;

    /**
     * @brief Prepara finestre e memorie per la frequenza di campionamento.
     */
    void configureAudio()
    {
        frameSize = nextPow2(static_cast<unsigned>(kFrameSec * sampleRate));
        hop = std::max(64u, static_cast<unsigned>(kHopSec * sampleRate));
        core.prepare(frameSize);
        window.assign(frameSize, 0.0f);
        power.assign(core.bins(), 0.0f);
        chunk.assign(hop, 0.0f);
        filled = 0;
        binPc.assign(core.bins(), -1);
        binW.assign(core.bins(), 0.0f);
        for(unsigned b = 1; b < core.bins(); ++b){
            const double hz = static_cast<double>(b) * sampleRate / frameSize;
            if(hz < 150.0 || hz > 5000.0){
                continue;  // sotto i 150 Hz la FFT non distingue i semitoni
            }
            const double midi = 69.0 + 12.0 * std::log2(hz / 440.0);
            const double nearest = std::round(midi);
            const double dist = std::fabs(midi - nearest);
            // Ogni bin va alla nota più vicina, pesato meno se sta fra due note:
            // anche una nota calante o crescente conta (la tolleranza fa il resto).
            binPc[b] = static_cast<int>(static_cast<long>(nearest) % 12);
            binW[b] = static_cast<float>(1.0 - dist);
        }
    }

    /**
     * @brief Divide lo spartito nelle celle del modello probabilistico.
     */
    void buildCells()
    {
        segChroma.clear();
        segRest.clear();
        cellSeg.clear();
        cellBpm.clear();
        cells = 0;
        if(!active || active->measures.empty()){
            return;
        }
        const auto& sc = *active;
        cells = std::max(1, static_cast<int>(std::ceil(sc.length() * kCellsPerQuarter)));
        // Confini dei segmenti: attacchi e fine delle note seguite + battute.
        std::vector<double> bounds;
        std::vector<const ScoreNote*> notes;
        for(const auto& n : sc.notes){
            if(partMask && !(n.part < 64 && (partMask >> n.part) & 1u)){
                continue;
            }
            notes.push_back(&n);
            bounds.push_back(n.onset);
            bounds.push_back(n.onset + n.dur);
        }
        bounds.push_back(0);
        bounds.push_back(sc.length());
        std::sort(bounds.begin(), bounds.end());
        std::vector<double> uniq;
        for(double b : bounds){
            if(uniq.empty() || b - uniq.back() > 1.0 / (2 * kCellsPerQuarter)){
                uniq.push_back(b);
            }
        }
        const size_t nseg = uniq.size() > 1 ? uniq.size() - 1 : 1;
        segChroma.assign(nseg, {});
        segRest.assign(nseg, true);
        for(const auto* n : notes){
            const double end = n->onset + n->dur;
            auto it = std::upper_bound(uniq.begin(), uniq.end(), n->onset + 1e-6);
            size_t s = it == uniq.begin() ? 0 : static_cast<size_t>(std::distance(uniq.begin(), it)) - 1;
            for(; s < nseg && uniq[s] < end - 1e-6; ++s){
                auto& c = segChroma[s];
                const int pc = ((n->midi % 12) + 12) % 12;
                c[static_cast<size_t>(pc)] += 1.0f;
                c[static_cast<size_t>((pc + 7) % 12)] += 0.35f;  // 3a armonica
                c[static_cast<size_t>((pc + 4) % 12)] += 0.15f;  // 5a armonica
                segRest[s] = false;
            }
        }
        // Tolleranza: ogni nota scritta "vale" anche per le note vicine.
        if(tolerance > 0.01f){
            const float reach = tolerance + 0.5f;
            for(auto& c : segChroma){
                std::array<float, 12> blur{};
                for(int i = 0; i < 12; ++i){
                    for(int k = -3; k <= 3; ++k){
                        const float w = std::max(0.0f, 1.0f - static_cast<float>(std::abs(k)) / reach);
                        blur[static_cast<size_t>(((i + k) % 12 + 12) % 12)] += w * c[static_cast<size_t>(i)];
                    }
                }
                c = blur;
            }
        }
        for(auto& c : segChroma){
            float nrm = 0;
            for(float v : c){
                nrm += v * v;
            }
            nrm = std::sqrt(nrm);
            if(nrm > 0){
                for(float& v : c){
                    v /= nrm;
                }
            }
        }
        cellSeg.assign(static_cast<size_t>(cells), 0);
        cellBpm.assign(static_cast<size_t>(cells), 120.0);
        size_t s = 0;
        for(int c = 0; c < cells; ++c){
            const double p = (c + 0.5) / kCellsPerQuarter;
            while(s + 1 < nseg && uniq[s + 1] <= p){
                ++s;
            }
            cellSeg[static_cast<size_t>(c)] = static_cast<int>(s);
            cellBpm[static_cast<size_t>(c)] = sc.bpmAt(p);
        }
        prob.assign(static_cast<size_t>(cells), 0.0f);
        tmp.assign(static_cast<size_t>(cells), 0.0f);
        segLik.assign(nseg, 1.0f);
        segSim.assign(nseg, 0.0f);
    }

    /**
     * @brief Concentra la probabilità su una sola posizione.
     * @param at Posizione in quarti.
     */
    void concentrate(double at)
    {
        if(cells <= 0){
            return;
        }
        std::fill(prob.begin(), prob.end(), 0.0f);
        const int c = std::clamp(static_cast<int>(std::floor(at * kCellsPerQuarter)), 0, cells - 1);
        prob[static_cast<size_t>(c)] = 1.0f;
        pos = rawPos = at;
        history.clear();
        silentFor = 0;
        silenceStartPos = -1;
        lowConfFor = 0;
        confidence = 1;
    }

    /**
     * @brief Esegue un passo di analisi sull'ultima finestra.
     *
     * Un passo di analisi sull'ultima finestra (thread di analisi).
     * @param frame Campioni della finestra.
     */
    void step(const float* frame)
    {
        // Livello e cromagramma.
        double ms = 0;
        for(unsigned i = 0; i < frameSize; ++i){
            ms += static_cast<double>(frame[i]) * frame[i];
        }
        levelDb = static_cast<float>(10.0 * std::log10(ms / frameSize + 1e-14));
        analysisTime += static_cast<double>(hop) / sampleRate;

        FollowSettings st;
        bool run, wantStart, wantLocate;
        double locTo;
        {
            std::lock_guard lk(mutex);
            st = settings;
            run = running;
            wantStart = cmdStart;
            wantLocate = cmdLocate;
            locTo = locateTo;
            cmdStart = cmdLocate = false;
        }
        if(st.mode != FollowMode::Audio || cells <= 0){
            return;
        }
        if(wantLocate){
            concentrate(locTo);
            status = FollowStatus::Waiting;
            heardSound = false;
        }
        if(wantStart){
            status = FollowStatus::Waiting;
            heardSound = false;
        }
        if(!run){
            if(status != FollowStatus::Waiting && status != FollowStatus::NoScore){
                status = FollowStatus::Stopped;
            }
            return;
        }
        if(status == FollowStatus::Ended){
            return;
        }

        const double dt = static_cast<double>(hop) / sampleRate;
        const bool sound = levelDb > st.gateDb;
        std::array<float, 12> chroma{};
        if(sound){
            core.compute(frame, power.data());
            for(size_t b = 0; b < power.size(); ++b){
                if(binPc[b] < 0){
                    continue;
                }
                chroma[static_cast<size_t>(binPc[b])] += binW[b] * std::sqrt(power[b]);
            }
            float nrm = 0;
            for(float v : chroma){
                nrm += v * v;
            }
            nrm = std::sqrt(nrm);
            if(nrm > 0){
                for(float& v : chroma){
                    v /= nrm;
                }
            }
        }

        // Stato: attesa del primo suono, fermata, ripresa.
        const int curCell = std::clamp(static_cast<int>(rawPos * kCellsPerQuarter), 0, cells - 1);
        const bool scoreRest = segRest[static_cast<size_t>(cellSeg[static_cast<size_t>(curCell)])];
        if(status == FollowStatus::Waiting){
            if(!sound){
                return;
            }
            status = FollowStatus::Following;
            heardSound = true;
            history.clear();
        }
        bool advance = true;
        if(!sound){
            if(silentFor == 0){
                silenceStartPos = rawPos;
            }
            silentFor += dt;
            if(!scoreRest && silentFor >= st.stopSec && status != FollowStatus::Stopped){
                // I musicisti hanno smesso dove lo spartito ha note: si torna al
                // punto in cui è iniziato il silenzio e si aspetta.
                concentrate(std::max(0.0, silenceStartPos));
                status = FollowStatus::Stopped;
            }
            if(status == FollowStatus::Stopped){
                advance = false;
            }
        }
        else{
            if(status == FollowStatus::Stopped){
                status = FollowStatus::Following;
                history.clear();
            }
            silentFor = 0;
        }
        if(!advance){
            return;
        }

        // Previsione: avanzamento al tempo stimato con incertezza.
        const double bpm = cellBpm[static_cast<size_t>(curCell)] * ratio;
        const double d = bpm / 60.0 * dt * kCellsPerQuarter;  // celle per passo
        const double sigma = 0.35 + 0.25 * d;
        const int k0 = static_cast<int>(std::floor(d - 3 * sigma)), k1 = static_cast<int>(std::ceil(d + 3 * sigma));
        float kern[64];
        const int kn = std::min(64, k1 - k0 + 1);
        float ksum = 0;
        for(int k = 0; k < kn; ++k){
            const double x = (k0 + k - d) / sigma;
            kern[k] = static_cast<float>(std::exp(-0.5 * x * x));
            ksum += kern[k];
        }
        for(int k = 0; k < kn; ++k){
            kern[k] /= ksum;
        }
        std::fill(tmp.begin(), tmp.end(), 0.0f);
        // Solo attorno alle celle con probabilità non trascurabile.
        float pmax = 0;
        for(float p : prob){
            pmax = std::max(pmax, p);
        }
        const float thr = pmax * 1e-6f;
        for(int c = 0; c < cells; ++c){
            const float p = prob[static_cast<size_t>(c)];
            if(p <= thr){
                continue;
            }
            for(int k = 0; k < kn; ++k){
                const int t = std::clamp(c + k0 + k, 0, cells - 1);
                tmp[static_cast<size_t>(t)] += p * kern[k];
            }
        }
        // Salto locale: un po' di probabilità poco indietro e fino a 4 quarti
        // avanti. Se il cursore resta indietro (nota sbagliata, passaggio
        // confuso) le note giuste che seguono lo riportano dove sono i musicisti.
        {
            double mass = 0;
            for(float v : tmp){
                mass += v;
            }
            const int a = std::max(0, curCell - kCellsPerQuarter), b = std::min(cells - 1, curCell + 4 * kCellsPerQuarter);
            const float add = static_cast<float>(mass * 2e-3 / (b - a + 1));
            for(int c = a; c <= b; ++c){
                tmp[static_cast<size_t>(c)] += add;
            }
        }
        // Osservazione.
        // Più tolleranza = confronto meno severo: il tempo stimato pesa di più
        // delle singole note, e un suono dove lo spartito tace (coda di una
        // nota, riverbero, nota in più) frena meno.
        const float kappa = kKappa / (1.0f + 0.6f * tolerance);
        const float restLik = std::min(0.5f, 0.08f + 0.12f * tolerance);
        bool informative = true;
        if(sound){
            for(size_t s = 0; s < segChroma.size(); ++s){
                if(segRest[s]){
                    segSim[s] = -1.0f;
                    segLik[s] = restLik;  // suono dove lo spartito tace: improbabile
                    continue;
                }
                float sim = 0;
                for(size_t i = 0; i < 12; ++i){
                    sim += chroma[i] * segChroma[s][i];
                }
                segSim[s] = sim;
                segLik[s] = std::exp(kappa * (sim - 1.0f));
            }
            // Nota che non somiglia a nessuna di quelle scritte qui attorno (nota
            // sbagliata, rumore, stonatura forte): non dice dove sono i musicisti.
            // Il direttore va avanti al tempo stimato invece di cercare altrove una
            // nota simile. Più tolleranza = più note considerate così.
            float best = -1.0f;
            const int span = 2 * kCellsPerQuarter;
            for(int c = std::max(0, curCell - span); c <= std::min(cells - 1, curCell + span); ++c){
                best = std::max(best, segSim[static_cast<size_t>(cellSeg[static_cast<size_t>(c)])]);
            }
            const float threshold = 0.55f;
            if(best < threshold){
                informative = false;
                std::fill(segLik.begin(), segLik.end(), 1.0f);
            }
        }
        else{
            for(size_t s = 0; s < segChroma.size(); ++s){
                segLik[s] = segRest[s] ? 1.0f : 0.35f;
            }
        }
        double total = 0;
        for(int c = 0; c < cells; ++c){
            auto& v = tmp[static_cast<size_t>(c)];
            v *= segLik[static_cast<size_t>(cellSeg[static_cast<size_t>(c)])];
            total += v;
        }
        // Piccola probabilità ovunque: se i musicisti ripartono da un altro punto,
        // la posizione può ritrovarli.
        const float floorP = static_cast<float>(std::max(total, 1e-30) * 1e-7 / cells);
        total = 0;
        for(int c = 0; c < cells; ++c){
            auto& v = tmp[static_cast<size_t>(c)];
            v += floorP * segLik[static_cast<size_t>(cellSeg[static_cast<size_t>(c)])];
            total += v;
        }
        if(total <= 0){
            return;
        }
        int best = 0;
        for(int c = 0; c < cells; ++c){
            prob[static_cast<size_t>(c)] = static_cast<float>(tmp[static_cast<size_t>(c)] / total);
            if(prob[static_cast<size_t>(c)] > prob[static_cast<size_t>(best)]){
                best = c;
            }
        }
        // Posizione: media attorno al massimo; fiducia = massa entro un quarto.
        double mass = 0, mean = 0;
        for(int c = std::max(0, best - kCellsPerQuarter); c <= std::min(cells - 1, best + kCellsPerQuarter); ++c){
            mass += prob[static_cast<size_t>(c)];
            mean += prob[static_cast<size_t>(c)] * (c + 0.5);
        }
        rawPos = mass > 0 ? mean / mass / kCellsPerQuarter : (best + 0.5) / kCellsPerQuarter;
        confidence = static_cast<float>(std::clamp(mass, 0.0, 1.0));

        // Uscita filtrata: avanza al tempo stimato e si corregge verso la stima;
        // i salti grandi (ripartenza da un altro punto) vengono presi subito.
        const double predicted = pos + bpm / 60.0 * dt;
        const double err = rawPos - predicted;
        pos = std::fabs(err) > 2.0 ? rawPos : predicted + 0.25 * err;
        if(std::fabs(err) > 2.0){
            history.clear();
        }

        // Tempo: pendenza della posizione nel tempo (solo con buona fiducia).
        if(sound && informative && confidence > 0.35f){
            history.emplace_back(analysisTime, rawPos);
            while(!history.empty() && history.front().first < analysisTime - kTempoWindowSec){
                history.pop_front();
            }
            if(history.size() > 20 && history.back().first - history.front().first > 1.5){
                double st0 = 0, sp = 0;
                for(const auto& [t, p] : history){
                    st0 += t;
                    sp += p;
                }
                const double n = static_cast<double>(history.size());
                st0 /= n;
                sp /= n;
                double num = 0, den = 0;
                for(const auto& [t, p] : history){
                    num += (t - st0) * (p - sp);
                    den += (t - st0) * (t - st0);
                }
                if(den > 0){
                    const double slope = num / den;  // quarti al secondo
                    const double nominal = cellBpm[static_cast<size_t>(curCell)] / 60.0;
                    // Passi piccoli: una nota sbagliata non deve far crollare il tempo.
                    const double r = std::clamp(slope / nominal, 0.4, 2.0);
                    ratio += std::clamp(0.08 * (r - ratio), -0.0015, 0.0015);
                }
            }
        }
        lowConfFor = confidence < 0.2f ? lowConfFor + dt : 0;
        if(status == FollowStatus::Following || status == FollowStatus::Lost){
            status = lowConfFor > 2.0 ? FollowStatus::Lost : FollowStatus::Following;
        }
        if(active && pos >= active->length() - 1e-3){
            pos = active->length();
            status = FollowStatus::Ended;
        }
    }

    /**
     * @brief Pubblica lo stato per l'interfaccia.
     */
    void publish()
    {
        std::lock_guard lk(mutex);
        published.status = status;
        published.pos = pos;
        published.tempoRatio = ratio;
        published.confidence = confidence;
        published.levelDb = levelDb;
        published.serial = ++serial;
        publishedAt = Clock::now();
    }
};

ScoreFollower::ScoreFollower()
    : m_impl(std::make_unique<Impl>())
{
    prepare(48000);
}
ScoreFollower::~ScoreFollower()
{
    stopThread();
}

void ScoreFollower::setScore(std::shared_ptr<const Score> score)
{
    std::lock_guard lk(m_impl->mutex);
    m_impl->score = std::move(score);
    m_impl->rebuild = true;
    m_impl->running = false;
    m_impl->cmdLocate = true;
    m_impl->locateTo = 0;
    m_impl->freePos0 = 0;
    m_impl->published = FollowState{};
    m_impl->published.status = m_impl->score ? FollowStatus::Waiting : FollowStatus::NoScore;
    m_impl->publishedAt = Clock::now();
}

std::shared_ptr<const Score> ScoreFollower::score() const
{
    std::lock_guard lk(m_impl->mutex);
    return m_impl->score;
}

void ScoreFollower::setSettings(const FollowSettings& s)
{
    std::lock_guard lk(m_impl->mutex);
    FollowSettings c = s;
    c.gateDb = std::clamp(c.gateDb, -90.0f, -10.0f);
    c.stopSec = std::clamp(c.stopSec, 0.2f, 5.0f);
    c.freeTempo = std::clamp(c.freeTempo, 0.25f, 3.0f);
    c.toleranceSemi = std::clamp(c.toleranceSemi, 0.0f, 3.0f);
    c.fixedBpm = c.fixedBpm <= 0 ? 0.0f : std::clamp(c.fixedBpm, 20.0f, 400.0f);
    if(c.partMask != m_impl->settings.partMask || c.toleranceSemi != m_impl->settings.toleranceSemi){
        m_impl->rebuild = true;
    }
    // Libero: il cambio di tempo riparte dalla posizione attuale.
    if(m_impl->settings.mode == FollowMode::Free && m_impl->running){
        const double el = std::chrono::duration<double>(Clock::now() - m_impl->freeT0).count();
        const auto sc = m_impl->score;
        if(sc){
            m_impl->freePos0 = m_impl->published.pos = freeAdvance(*sc, m_impl->freePos0, el, m_impl->settings);
        }
        m_impl->freeT0 = Clock::now();
    }
    if(c.mode != m_impl->settings.mode){
        m_impl->running = false;
        m_impl->cmdLocate = true;
        m_impl->locateTo = m_impl->published.pos;
        m_impl->freePos0 = m_impl->published.pos;
    }
    m_impl->settings = c;
    m_input.store(c.mode == FollowMode::Audio ? c.input : kFollowInputNone, std::memory_order_relaxed);
}

FollowSettings ScoreFollower::settings() const
{
    std::lock_guard lk(m_impl->mutex);
    return m_impl->settings;
}

void ScoreFollower::start()
{
    std::lock_guard lk(m_impl->mutex);
    if(!m_impl->score){
        return;
    }
    m_impl->running = true;
    m_impl->cmdStart = true;
    m_impl->freeT0 = Clock::now();
    // Dopo la fine si riparte dall'inizio (a tempo fisso la fine è la posizione).
    const bool ended = m_impl->published.status == FollowStatus::Ended ||
                       (m_impl->settings.mode == FollowMode::Free && m_impl->published.pos >= m_impl->score->length() - 1e-3);
    m_impl->freePos0 = ended ? 0 : m_impl->published.pos;
    if(ended){
        m_impl->published.pos = 0;
        m_impl->cmdLocate = true;
        m_impl->locateTo = 0;
    }
    m_impl->published.status = m_impl->settings.mode == FollowMode::Audio ? FollowStatus::Waiting : FollowStatus::Following;
}

void ScoreFollower::stop()
{
    std::lock_guard lk(m_impl->mutex);
    if(m_impl->settings.mode == FollowMode::Free && m_impl->running && m_impl->score){
        const double el = std::chrono::duration<double>(Clock::now() - m_impl->freeT0).count();
        m_impl->freePos0 = freeAdvance(*m_impl->score, m_impl->freePos0, el, m_impl->settings);
        m_impl->published.pos = m_impl->freePos0;
    }
    m_impl->running = false;
    if(m_impl->score){
        m_impl->published.status = FollowStatus::Stopped;
    }
}

void ScoreFollower::locate(double pos)
{
    std::lock_guard lk(m_impl->mutex);
    const double len = m_impl->score ? m_impl->score->length() : 0;
    pos = std::clamp(pos, 0.0, std::max(0.0, len - 1e-3));
    m_impl->cmdLocate = true;
    m_impl->locateTo = pos;
    m_impl->freePos0 = pos;
    m_impl->freeT0 = Clock::now();
    m_impl->published.pos = pos;
    if(m_impl->score){
        m_impl->published.status = m_impl->running && m_impl->settings.mode != FollowMode::Audio ? FollowStatus::Following
                                                                                                 : FollowStatus::Waiting;
    }
}

bool ScoreFollower::running() const
{
    std::lock_guard lk(m_impl->mutex);
    return m_impl->running;
}

void ScoreFollower::setBackingClock(double seconds, bool playing)
{
    std::lock_guard lk(m_impl->mutex);
    m_impl->backingSec = seconds;
    m_impl->backingPlaying = playing;
}

FollowState ScoreFollower::state() const
{
    auto& d = *m_impl;
    FollowState s;
    std::shared_ptr<const Score> sc;
    FollowSettings st;
    bool running;
    double extra = 0;
    {
        std::lock_guard lk(d.mutex);
        s = d.published;
        sc = d.score;
        st = d.settings;
        running = d.running;
        if(st.mode == FollowMode::Audio && s.status == FollowStatus::Following && running){
            // Proiezione al momento della lettura: tempo trascorso dall'ultima
            // analisi + metà finestra (ritardo dell'analisi).
            extra = std::min(0.3, std::chrono::duration<double>(Clock::now() - d.publishedAt).count()) +
                    0.5 * d.frameSize / d.sampleRate;
        }
        if(st.mode == FollowMode::Free && sc){
            if(running){
                const double el = std::chrono::duration<double>(Clock::now() - d.freeT0).count();
                s.pos = freeAdvance(*sc, d.freePos0, el, st);
                s.status = FollowStatus::Following;
            }
            else{
                s.pos = d.freePos0;
            }
            s.tempoRatio = st.freeTempo;
            s.confidence = 1;
        }
        if(st.mode == FollowMode::Backing && sc){
            s.pos = sc->posAtSeconds(d.backingSec - st.backingOffsetSec);
            s.status = d.backingPlaying ? FollowStatus::Following : FollowStatus::Stopped;
            if(d.backingSec < st.backingOffsetSec){
                s.status = FollowStatus::Waiting;
            }
            s.tempoRatio = 1;
            s.confidence = 1;
        }
    }
    s.mode = st.mode;
    if(!sc || sc->measures.empty()){
        s.status = FollowStatus::NoScore;
        return s;
    }
    s.scoreBpm = sc->bpmAt(s.pos);
    if(st.mode == FollowMode::Free && st.fixedBpm > 0){
        const int mi = std::max(0, sc->measureAt(s.pos));
        s.tempoRatio = st.fixedBpm * sc->measures[static_cast<size_t>(mi)].beatUnit() / s.scoreBpm;
    }
    s.bpm = s.scoreBpm * s.tempoRatio;
    s.pos += extra * s.bpm / 60.0;
    s.pos = std::clamp(s.pos, 0.0, sc->length());
    if(s.pos >= sc->length() - 1e-6 && s.status == FollowStatus::Following){
        s.status = FollowStatus::Ended;
    }
    s.measure = sc->measureAt(s.pos);
    const auto& m = sc->measures[static_cast<size_t>(s.measure)];
    s.measureNumber = m.number;
    s.beatsInMeasure = m.conductBeats();
    s.beatUnit = m.beatUnit();
    double inMeasure = s.pos - m.start;
    // Anacrusi: battuta più corta della misura scritta, i movimenti sono gli ultimi.
    const double nominal = s.beatsInMeasure * s.beatUnit;
    if(m.length < nominal - 1e-6 && s.measure == 0){
        inMeasure += nominal - m.length;
    }
    const double beatF = inMeasure / s.beatUnit;
    s.beat = std::clamp(static_cast<int>(std::floor(beatF)) + 1, 1, s.beatsInMeasure);
    s.beatPhase = std::clamp(beatF - (s.beat - 1), 0.0, 1.0);
    s.beatSec = s.bpm > 0 ? s.beatUnit * 60.0 / s.bpm : 0.5;
    for(const auto& mk : sc->marks){
        if(mk.pos <= s.pos + 1e-6){
            if(mk.kind == ScoreMark::Kind::Rehearsal){
                s.rehearsal = mk.text;
            }
            continue;
        }
        s.nextMark = mk.text;
        s.nextMarkBeats = (mk.pos - s.pos) / s.beatUnit;
        break;
    }
    return s;
}

void ScoreFollower::prepare(unsigned sampleRate)
{
    std::lock_guard wk(m_impl->work);
    std::lock_guard lk(m_impl->mutex);  // state() legge frequenza e finestra
    m_impl->sampleRate = std::max(8000u, sampleRate);
    m_impl->ring = std::make_unique<SpscRing<float>>(static_cast<size_t>(kQueueSec * m_impl->sampleRate));
    m_impl->configureAudio();
}

void ScoreFollower::push(const float* data, unsigned frames) noexcept
{
    auto* r = m_impl->ring.get();
    if(!r){
        return;
    }
    r->push(data, frames);  // coda piena: il blocco si perde (l'analisi recupera)
    // Nessuna notifica dal thread audio: il thread di analisi si sveglia da solo ogni 15 ms.
}

unsigned ScoreFollower::processNow()
{
    auto& d = *m_impl;
    std::lock_guard wk(d.work);
    {
        std::lock_guard lk(d.mutex);
        if(d.rebuild || d.active != d.score){
            const bool newScore = d.active != d.score;
            d.active = d.score;
            d.partMask = d.settings.partMask;
            d.tolerance = d.settings.toleranceSemi;
            d.rebuild = false;
            d.buildCells();
            if(newScore || !d.active){
                d.concentrate(0);
                d.status = d.active ? FollowStatus::Waiting : FollowStatus::NoScore;
                d.ratio = 1.0;
            }
            else{
                // Stesso spartito, altre parti o tolleranza: si resta dove si è.
                const double keep = d.pos;
                const auto st = d.status;
                d.concentrate(keep);
                d.status = st;
            }
        }
    }
    unsigned steps = 0;
    if(!d.ring){
        return 0;
    }
    for(;;){
        const size_t need = d.hop - d.filled;
        const size_t got = d.ring->pop(d.chunk.data() + d.filled, need);
        d.filled += got;
        if(d.filled < d.hop){
            break;
        }
        d.filled = 0;
        // Finestra scorrevole: gli ultimi frameSize campioni.
        std::memmove(d.window.data(), d.window.data() + d.hop, sizeof(float) * (d.frameSize - d.hop));
        std::memcpy(d.window.data() + (d.frameSize - d.hop), d.chunk.data(), sizeof(float) * d.hop);
        d.step(d.window.data());
        ++steps;
    }
    bool audioMode;
    {
        std::lock_guard lk(d.mutex);
        audioMode = d.settings.mode == FollowMode::Audio;
        // Comandi arrivati senza audio (motore fermo): applicati subito.
        if(audioMode && d.cmdLocate && d.cells > 0){
            d.cmdLocate = false;
            d.concentrate(d.locateTo);
            d.status = FollowStatus::Waiting;
        }
    }
    if(steps && audioMode){
        d.publish();
    }
    return steps;
}

void ScoreFollower::startThread()
{
    if(m_impl->thread.joinable()){
        return;
    }
    m_impl->stopThread = false;
    m_impl->thread = std::thread([this] {
        auto& d = *m_impl;
        std::unique_lock lk(d.wakeMutex);
        while(!d.stopThread){
            d.wake.wait_for(lk, std::chrono::milliseconds(15));
            if(d.stopThread){
                break;
            }
            lk.unlock();
            processNow();
            lk.lock();
        }
    });
}

void ScoreFollower::stopThread()
{
    {
        std::lock_guard lk(m_impl->wakeMutex);
        m_impl->stopThread = true;
    }
    m_impl->wake.notify_all();
    if(m_impl->thread.joinable()){
        m_impl->thread.join();
    }
}

}  // namespace zl8
