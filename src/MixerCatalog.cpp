// ZOOM L-8 ADVANCED - catalogo dei mixer e delle interfacce conosciute.
//
// Per i mixer Zoom LiveTrak c'è anche la disposizione dei canali USB: serve per
// i nomi, per la protezione dagli anelli audio (gli ingressi MASTER contengono
// ciò che il PC manda al mixer) e per il ritorno dei monitor. Per gli altri
// dispositivi bastano nome e numero di canali: gli ingressi si chiamano "In N".
// Fonti dei dati: docs/MODELLI_SUPPORTATI.md.
#include "AudioApp.h"

#include <algorithm>
#include <cctype>

namespace zl8 {

namespace {

// Nomi degli ingressi USB, nell'ordine in cui arrivano al PC.
constexpr const char* kL8In[] = {"MASTER L", "MASTER R", "CH1", "CH2", "CH3", "CH4",
                                 "CH5", "CH6", "CH7 L", "CH7 R", "CH8 L", "CH8 R"};
constexpr const char* kL12In[] = {"CH1", "CH2", "CH3", "CH4", "CH5", "CH6", "CH7", "CH8",
                                  "CH9", "CH10", "CH11", "CH12", "MASTER L", "MASTER R"};
constexpr const char* kL12MfIn[] = {"MASTER L", "MASTER R", "CH1", "CH2", "CH3", "CH4", "CH5", "CH6",
                                    "CH7", "CH8", "CH9", "CH10", "CH11", "CH12"};
constexpr const char* kL20In[] = {"CH1", "CH2", "CH3", "CH4", "CH5", "CH6", "CH7", "CH8", "CH9", "CH10", "CH11",
                                  "CH12", "CH13", "CH14", "CH15", "CH16", "CH17", "CH18", "CH19", "CH20",
                                  "MASTER L", "MASTER R"};
constexpr const char* kL20MfIn[] = {"MASTER L", "MASTER R", "CH1", "CH2", "CH3", "CH4", "CH5", "CH6",
                                    "CH7", "CH8", "CH9", "CH10", "CH11", "CH12", "CH13", "CH14",
                                    "CH15", "CH16", "CH17", "CH18", "CH19", "CH20"};
constexpr const char* kL6In[] = {"CH1", "CH2", "CH3 L", "CH3 R", "CH4 L", "CH4 R",
                                 "CH5 L", "CH5 R", "CH6 L", "CH6 R", "MASTER L", "MASTER R"};
constexpr const char* kL6maxIn[] = {"CH1", "CH2", "CH3", "CH4", "CH5 L", "CH5 R", "CH6 L", "CH6 R",
                                    "CH7 L", "CH7 R", "CH8 L", "CH8 R", "MASTER L", "MASTER R"};
constexpr const char* kStereoIn[] = {"MASTER L", "MASTER R"};

// {ingressi, MASTER L, prima coppia stereo, ritorno USB 1-2, ritorno USB 3-4, ordine confermato}
constexpr MixerLayout kL8Layout{kL8In, 0, 8, {{{"CH7", 8}, {"CH8", 10}}}, true};
constexpr MixerLayout kL12Layout{kL12In, 12, 8, {{{"CH9/10", 8}, {"CH11/12", 10}}}, true};
constexpr MixerLayout kL12MfLayout{kL12MfIn, 0, 10, {{{"CH9/10", 10}, {"CH11/12", 12}}}, true};
constexpr MixerLayout kL20Layout{kL20In, 20, 16, {{{"CH17/18", 16}, {"CH19/20", 18}}}, true};
constexpr MixerLayout kL20MfLayout{kL20MfIn, 0, 18, {{{"CH17/18", 18}, {"CH19/20", 20}}}, true};
// L6: il manuale dà il numero di canali ma non l'ordine; si usa quello di L6max.
constexpr MixerLayout kL6Layout{kL6In, 10, 2, {{{"CH5", 6}, {"CH6", 8}}}, false};
constexpr MixerLayout kL6maxLayout{kL6maxIn, 12, 4, {{{"CH7", 8}, {"CH8", 10}}}, true};
constexpr MixerLayout kStereoLayout{kStereoIn, 0, 0, {{{"", -1}, {"", -1}}}, true};

using K = DeviceKind;
constexpr const char* k48 = "48 kHz";
constexpr const char* k44_48 = "44,1 / 48 kHz";
constexpr const char* k44_96 = "44,1 / 48 / 96 kHz";

// Più specifici prima (L6max prima di L6, L-20R prima di L-20).
// Le varianti hanno la stessa famiglia del modello base e nessun nome da cercare.
constexpr MixerProfile kProfiles[] = {
    // --- Mixer Zoom LiveTrak ---------------------------------------------------
    {"zoom-l8", "zoom-l8", "Zoom LiveTrak L-8", K::LiveTrak, "zoom", "l-8|l8", 12, 4, k44_48, &kL8Layout, false,
     "Modello di riferimento, provato sul mixer reale."},
    {"zoom-l6max", "zoom-l6max", "Zoom LiveTrak L6max", K::LiveTrak, "zoom", "l6max|l-6max|l6 max", 14, 4, k48,
     &kL6maxLayout, true, "Modo Multi Track; in Stereo Mix solo MASTER L/R."},
    {"zoom-l6", "zoom-l6", "Zoom LiveTrak L6", K::LiveTrak, "zoom", "l6|l-6", 12, 4, k48, &kL6Layout, true,
     "Ordine dei canali da verificare sul mixer; in Stereo Mix solo MASTER L/R."},
    {"zoom-l12next", "zoom-l12next", "Zoom LiveTrak L12next", K::LiveTrak, "zoom", "l12next|l-12next|l12 next", 14, 4,
     k44_96, &kL12Layout, true, "Modo Multi Track; in Stereo Mix solo MASTER L/R."},
    {"zoom-l12", "zoom-l12", "Zoom LiveTrak L-12", K::LiveTrak, "zoom", "l-12|l12", 14, 4, k44_48, &kL12Layout, false,
     "MASTER sugli ultimi due canali (impostazione normale del driver)."},
    {"zoom-l12-master12", "zoom-l12", "Zoom LiveTrak L-12, MASTER su 1/2", K::LiveTrak, "zoom", "", 14, 4, k44_48,
     &kL12MfLayout, false, "Se nel driver v2 il MASTER è assegnato a 1/2 (da scegliere a mano)."},
    {"zoom-l20r", "zoom-l20", "Zoom LiveTrak L-20R", K::LiveTrak, "zoom", "l-20r|l20r", 22, 4, k44_48, &kL20Layout,
     false, "MASTER sugli ultimi due canali (impostazione normale del driver)."},
    {"zoom-l20", "zoom-l20", "Zoom LiveTrak L-20", K::LiveTrak, "zoom", "l-20|l20", 22, 4, k44_48, &kL20Layout, false,
     "MASTER sugli ultimi due canali (impostazione normale del driver)."},
    {"zoom-l20-master12", "zoom-l20", "Zoom LiveTrak L-20 / L-20R, MASTER su 1/2", K::LiveTrak, "zoom", "", 22, 4,
     k44_48, &kL20MfLayout, false, "Se nel driver v2 il MASTER è assegnato a 1/2 (da scegliere a mano)."},

    // --- Interfacce audio Zoom -------------------------------------------------
    {"zoom-uac8", "zoom-uac8", "Zoom UAC-8", K::Interface, "zoom", "uac-8|uac8", 18, 20, "44,1 - 192 kHz", nullptr,
     false, "18/20 fino a 48 kHz, 14/16 a 96 kHz; 8/10 in class compliant."},
    {"zoom-uac232", "zoom-uac232", "Zoom UAC-232", K::Interface, "zoom", "uac-232|uac232", 2, 2, "", nullptr, false, ""},
    {"zoom-uac2", "zoom-uac2", "Zoom UAC-2", K::Interface, "zoom", "uac-2|uac2", 2, 2, "fino a 192 kHz", nullptr, false,
     ""},
    {"zoom-ams44", "zoom-ams44", "Zoom AMS-44", K::Interface, "zoom", "ams-44", 4, 4, "44,1 - 96 kHz", nullptr, false, ""},
    {"zoom-ams24", "zoom-ams24", "Zoom AMS-24", K::Interface, "zoom", "ams-24", 2, 4, "44,1 - 96 kHz", nullptr, false, ""},
    {"zoom-ams22", "zoom-ams22", "Zoom AMS-22", K::Interface, "zoom", "ams-22", 2, 2, "44,1 - 96 kHz", nullptr, false, ""},
    {"zoom-u44", "zoom-u44", "Zoom U-44", K::Interface, "zoom", "u-44", 4, 4, "fino a 96 kHz", nullptr, false, ""},
    {"zoom-u24", "zoom-u24", "Zoom U-24", K::Interface, "zoom", "u-24", 0, 0, "fino a 96 kHz", nullptr, false, ""},
    {"zoom-u22", "zoom-u22", "Zoom U-22", K::Interface, "zoom", "u-22", 0, 0, "fino a 96 kHz", nullptr, false, ""},

    // --- Registratori Zoom usabili come interfaccia ----------------------------
    {"zoom-r20", "zoom-r20", "Zoom R20 MultiTrak", K::Recorder, "zoom", "r20", 8, 4, "44,1 kHz", nullptr, false,
     "Modo multitraccia; la frequenza va impostata a 44100 Hz."},
    {"zoom-r12", "zoom-r12", "Zoom R12 MultiTrak", K::Recorder, "zoom", "r12", 0, 0, "", nullptr, false, ""},
    {"zoom-r4", "zoom-r4", "Zoom R4 MultiTrak", K::Recorder, "zoom", "r4", 0, 0, "", nullptr, false, ""},
    {"zoom-r24", "zoom-r24", "Zoom R24", K::Recorder, "zoom", "r24", 0, 0, "", nullptr, false, ""},
    {"zoom-r16", "zoom-r16", "Zoom R16", K::Recorder, "zoom", "r16", 0, 0, "", nullptr, false, ""},
    {"zoom-h8", "zoom-h8", "Zoom H8", K::Recorder, "zoom", "h8", 12, 2, k44_96, nullptr, false, "Modo multitraccia."},
    {"zoom-h6studio", "zoom-h6studio", "Zoom H6studio", K::Recorder, "zoom", "h6studio", 6, 2, k44_96, nullptr, false,
     "Modo Multi."},
    {"zoom-h6essential", "zoom-h6essential", "Zoom H6essential", K::Recorder, "zoom", "h6essential", 6, 2, k44_96,
     nullptr, false, "Modo Multi."},
    {"zoom-h6", "zoom-h6", "Zoom H6", K::Recorder, "zoom", "h6", 6, 2, "", nullptr, false, "Modo Multi Track."},
    {"zoom-h5studio", "zoom-h5studio", "Zoom H5studio", K::Recorder, "zoom", "h5studio", 0, 0, "", nullptr, false, ""},
    {"zoom-h4essential", "zoom-h4essential", "Zoom H4essential", K::Recorder, "zoom", "h4essential", 0, 0, "", nullptr,
     false, ""},
    {"zoom-f8npro", "zoom-f8npro", "Zoom F8n Pro", K::Recorder, "zoom", "f8n pro|f8npro", 8, 4, "44,1 - 96 kHz", nullptr,
     false, "Modo Multi Track; 10/4 se registra anche su scheda."},
    {"zoom-f8n", "zoom-f8n", "Zoom F8n", K::Recorder, "zoom", "f8n", 0, 0, "", nullptr, false, ""},
    {"zoom-f6", "zoom-f6", "Zoom F6", K::Recorder, "zoom", "f6", 0, 0, "", nullptr, false, ""},
    {"zoom-p8", "zoom-p8", "Zoom PodTrak P8", K::Recorder, "zoom", "p8", 2, 2, "", nullptr, false,
     "Solo il mix stereo via USB."},
    {"zoom-p4next", "zoom-p4next", "Zoom PodTrak P4next", K::Recorder, "zoom", "p4next", 0, 0, "", nullptr, false, ""},
    {"zoom-p4", "zoom-p4", "Zoom PodTrak P4", K::Recorder, "zoom", "p4", 0, 0, "", nullptr, false, ""},

    // --- Mixer USB di altre marche ---------------------------------------------
    {"soundcraft-12mtk", "soundcraft-12mtk", "Soundcraft Signature 12 MTK", K::OtherBrand, "soundcraft|signature",
     "12 mtk|12mtk", 14, 12, k44_48, nullptr, false, "MASTER L/R sugli ingressi 13 e 14: tienili in MUTE."},
    {"soundcraft-22mtk", "soundcraft-22mtk", "Soundcraft Signature 22 MTK", K::OtherBrand, "soundcraft|signature",
     "22 mtk|22mtk", 24, 22, k44_48, nullptr, false, "MASTER L/R sugli ingressi 23 e 24: tienili in MUTE."},
    {"tascam-model12", "tascam-model12", "Tascam Model 12", K::OtherBrand, "tascam|model", "model 12", 12, 10, "", nullptr,
     false, ""},
    {"tascam-model16", "tascam-model16", "Tascam Model 16", K::OtherBrand, "tascam|model", "model 16", 16, 14, "", nullptr,
     false, ""},
    {"tascam-model24", "tascam-model24", "Tascam Model 24", K::OtherBrand, "tascam|model", "model 24", 24, 22, "", nullptr,
     false, ""},
    {"behringer-xr18", "behringer-xr18", "Behringer XR18", K::OtherBrand, "behringer|x-air|x18", "xr18|x18/xr18", 18, 18,
     k44_48, nullptr, false, ""},
    {"behringer-flow8", "behringer-flow8", "Behringer FLOW 8", K::OtherBrand, "behringer|flow", "flow 8", 10, 2, k48,
     nullptr, false, "Il costruttore indica 2 canali dal PC, altre fonti 4."},
    {"ah-qu16", "ah-qu16", "Allen & Heath Qu-16", K::OtherBrand, "allen|qu-16", "qu-16", 24, 22, "", nullptr, false, ""},
    {"ah-qu5", "ah-qu5", "Allen & Heath Qu-5 / Qu-6 / Qu-7", K::OtherBrand, "allen|qu-5|qu-6|qu-7", "qu-5|qu-6|qu-7", 32,
     32, "48 / 96 kHz", nullptr, false, ""},
    {"presonus-ar16c", "presonus-ar16c", "PreSonus StudioLive AR16c", K::OtherBrand, "presonus|studiolive", "ar16c", 22, 4,
     "44,1 - 96 kHz", nullptr, false, ""},
};

// Modo "Stereo Mix" dei LiveTrak più recenti: al PC arriva solo il MASTER.
constexpr MixerProfile kStereoMix{"zoom-stereo-mix", "zoom-stereo-mix", "Zoom LiveTrak in Stereo Mix", K::LiveTrak,
                                  "zoom", "", 2, 2, "", &kStereoLayout, false, ""};

/**
 * @brief Restituisce una copia del testo in minuscolo.
 * @param s Testo da elaborare.
 * @return Una copia del testo in minuscolo.
 */
std::string lowerCopy(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

/**
 * @brief Verifica se almeno una parola dell'elenco soddisfa una condizione.
 *
 * true se una delle parole di 'list' (separate da '|') soddisfa 'pred'.
 * @param list Parole separate dal carattere '|'.
 * @param pred Condizione da verificare.
 * @return true se almeno una la soddisfa, altrimenti false.
 */
template <typename Pred>
bool anyOf(std::string_view list, Pred pred)
{
    while(!list.empty()){
        const size_t bar = list.find('|');
        if(pred(list.substr(0, bar))){
            return true;
        }
        if(bar == std::string_view::npos){
            break;
        }
        list.remove_prefix(bar + 1);
    }
    return false;
}

}  // namespace

bool hasWord(std::string_view text, std::string_view word)
{
    if(word.empty()){
        return false;
    }
    for(size_t pos = text.find(word); pos != std::string_view::npos; pos = text.find(word, pos + 1)){
        const bool startOk = pos == 0 || !std::isalnum(static_cast<unsigned char>(text[pos - 1]));
        const size_t end = pos + word.size();
        const bool endOk = end >= text.size() || !std::isalnum(static_cast<unsigned char>(text[end]));
        if(startOk && endOk){
            return true;
        }
    }
    return false;
}

std::span<const MixerProfile> mixerCatalog()
{
    return kProfiles;
}

const char* deviceKindName(DeviceKind k)
{
    switch(k){
        case DeviceKind::LiveTrak: return "Mixer Zoom LiveTrak";
        case DeviceKind::Interface: return "Interfacce audio Zoom";
        case DeviceKind::Recorder: return "Registratori Zoom con funzione di interfaccia";
        case DeviceKind::OtherBrand: return "Mixer USB di altre marche";
    }
    return "?";
}

const MixerProfile* findMixerProfile(std::string_view id)
{
    for(const auto& p : kProfiles){
        if(p.id == id){
            return &p;
        }
    }
    return id == kStereoMix.id ? &kStereoMix : nullptr;
}

const MixerProfile& referenceMixer()
{
    return kProfiles[0];
}

const MixerProfile* detectMixer(const std::string& deviceName)
{
    const std::string n = lowerCopy(deviceName);
    const bool zoom = n.find("zoom") != std::string::npos || n.find("livetrak") != std::string::npos ||
                      n.find("podtrak") != std::string::npos;
    for(const auto& p : kProfiles){
        const bool brand = p.brand == "zoom"
                               ? zoom
                               : anyOf(p.brand, [&](std::string_view b) { return n.find(b) != std::string::npos; });
        const bool match = anyOf(p.names, [&](std::string_view w) {
            // I LiveTrak col trattino ("L-8 Audio") si riconoscono anche senza
            // la marca; "L8" o "H6" da soli sono troppo generici.
            const bool distinctive = p.kind == DeviceKind::LiveTrak && w.size() > 1 && w[1] == '-';
            return (brand || distinctive) && hasWord(n, w);
        });
        if(match){
            return &p;
        }
    }
    return nullptr;
}

const MixerProfile* chooseMixer(const std::string& setting, const MixerProfile* detected, unsigned inputs)
{
    const MixerProfile* p = detected;
    if(setting == kGenericMixerId){
        p = nullptr;
    }
    else if(const auto* wanted = findMixerProfile(setting)){
        // La scelta a mano vale per un dispositivo della stessa famiglia o, se
        // il nome non dice nulla, con lo stesso numero di ingressi. Altrimenti
        // (es. scheda del PC al posto del mixer) i nomi sarebbero sbagliati.
        if(detected ? detected->family == wanted->family : inputs == wanted->inputs){
            p = wanted;
        }
    }
    if(p && p->stereoMix && inputs > 0 && inputs <= 2){
        return &kStereoMix;
    }
    return p;
}

std::string mixerInputName(const MixerProfile* mixer, unsigned index)
{
    if(mixer && mixer->layout && index < mixer->layout->inputs.size()){
        return mixer->layout->inputs[index];
    }
    return "In " + std::to_string(index + 1);
}

std::string mixerOutputName(const MixerProfile* mixer, unsigned index)
{
    if(mixer && mixer->layout && index < 4){
        const auto& r = mixer->layout->returns[index / 2];
        const int in = r.firstInput < 0 ? -1 : r.firstInput + static_cast<int>(index % 2);
        if(in >= 0){
            return "USB" + std::to_string(index + 1) + " > " + mixer->layout->inputs[static_cast<size_t>(in)];
        }
    }
    return "Out " + std::to_string(index + 1);
}

std::string returnRoutingLabel(const MixerProfile* mixer)
{
    if(!mixer || !mixer->layout || mixer->layout->returns[0].firstInput < 0){
        return "RITORNO USB";
    }
    return std::string("RITORNO ") + mixer->layout->returns[0].channel + " / " + mixer->layout->returns[1].channel;
}

}  // namespace zl8
