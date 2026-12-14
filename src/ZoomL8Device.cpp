// ZOOM L-8 ADVANCED - rilevamento dispositivi audio e Zoom LiveTrak L-8.
//
// Lo L-8 via USB è un'interfaccia audio 12 in / 4 out (manuale Zoom):
//   ingressi verso il PC : MASTER L, MASTER R, CH1..CH6, CH7 L, CH7 R, CH8 L, CH8 R
//   uscite dal PC        : USB 1-2 -> canale 7, USB 3-4 -> canale 8
// Il riconoscimento per nome e l'ordine dei canali sono ipotesi (H2, H3, H4)
// da confermare con zl8_diag sul mixer reale.
#include "AudioApp.h"

#include <RtAudio.h>

#include <algorithm>
#include <cctype>

namespace zl8 {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Ordine di preferenza per "auto": ASIO (Windows, bassa latenza), JACK
// (Linux con JACK o PipeWire), ALSA, WASAPI, PulseAudio.
constexpr const char* kApiPriority[] = {"asio", "jack", "alsa", "wasapi", "pulse", "core", "ds", "oss"};

constexpr const char* kL8Inputs[] = {"MASTER L", "MASTER R", "CH1", "CH2", "CH3", "CH4",
                                     "CH5", "CH6", "CH7 L", "CH7 R", "CH8 L", "CH8 R"};
constexpr const char* kL8Outputs[] = {"USB1 > CH7 L", "USB2 > CH7 R", "USB3 > CH8 L", "USB4 > CH8 R"};

} // namespace

std::vector<std::string> ZoomL8Device::compiledApis() {
    std::vector<RtAudio::Api> apis;
    RtAudio::getCompiledApi(apis);
    std::vector<std::string> names;
    for (auto a : apis) {
        if (a == RtAudio::RTAUDIO_DUMMY) continue;
        names.push_back(RtAudio::getApiName(a));
    }
    std::stable_sort(names.begin(), names.end(), [](const std::string& x, const std::string& y) {
        auto rank = [](const std::string& n) {
            for (size_t i = 0; i < std::size(kApiPriority); ++i)
                if (n == kApiPriority[i]) return i;
            return std::size(kApiPriority);
        };
        return rank(x) < rank(y);
    });
    return names;
}

std::string ZoomL8Device::resolveApi(const std::string& api) {
    const auto apis = compiledApis();
    if (api != "auto" && api != "demo") {
        if (std::find(apis.begin(), apis.end(), api) != apis.end()) return api;
        return {};
    }
    // API in cui lo L-8 mostra più ingressi (su Windows ASIO ne dà 12, WASAPI
    // spesso solo il Master stereo); in mancanza, prima API con dispositivi.
    std::string firstWithDevices, bestL8;
    unsigned bestInputs = 0;
    for (const auto& a : apis) {
        std::string err;
        auto devs = listDevices(a, err);
        if (devs.empty()) continue;
        if (auto l8 = findZoomL8(devs); l8 && l8->inputs > bestInputs) {
            bestInputs = l8->inputs;
            bestL8 = a;
        }
        if (firstWithDevices.empty()) firstWithDevices = a;
    }
    return bestL8.empty() ? firstWithDevices : bestL8;
}

std::vector<AudioDeviceInfo> ZoomL8Device::listDevices(const std::string& api, std::string& error) {
    std::vector<AudioDeviceInfo> out;
    const RtAudio::Api a = RtAudio::getCompiledApiByName(api);
    if (a == RtAudio::UNSPECIFIED) {
        error = "API audio '" + api + "' non disponibile in questa build";
        return out;
    }
    std::string lastError;
    RtAudio rt(a, [&lastError](RtAudioErrorType, const std::string& text) { lastError = text; });
    rt.showWarnings(false);
    for (unsigned id : rt.getDeviceIds()) {
        RtAudio::DeviceInfo info = rt.getDeviceInfo(id);
        if (info.name.empty()) continue;
        AudioDeviceInfo d;
        d.id = id;
        d.name = info.name;
        d.inputs = info.inputChannels;
        d.outputs = info.outputChannels;
        d.sampleRates = info.sampleRates;
        d.preferredSampleRate = info.preferredSampleRate;
        d.defaultInput = info.isDefaultInput;
        d.defaultOutput = info.isDefaultOutput;
        d.isZoomL8 = looksLikeZoomL8(info.name);
        out.push_back(std::move(d));
    }
    if (out.empty() && !lastError.empty()) error = lastError;
    return out;
}

namespace {
// true se 'token' compare in 'text' come parola a sé (non preceduto né seguito
// da lettere o cifre), così "vol-8" o "l-80" non vengono scambiati per "l-8".
bool hasToken(const std::string& text, const std::string& token) {
    for (size_t pos = text.find(token); pos != std::string::npos; pos = text.find(token, pos + 1)) {
        const bool startOk = pos == 0 || !std::isalnum(static_cast<unsigned char>(text[pos - 1]));
        const size_t end = pos + token.size();
        const bool endOk = end >= text.size() || !std::isalnum(static_cast<unsigned char>(text[end]));
        if (startOk && endOk) return true;
    }
    return false;
}
} // namespace

bool ZoomL8Device::looksLikeZoomL8(const std::string& deviceName) {
    const std::string n = lower(deviceName);
    const bool l8 = hasToken(n, "l-8") || hasToken(n, "l8");
    if (!l8) return false;
    // "L-8" da solo basta (es. "L-8 Audio"); "L8" solo insieme a Zoom/LiveTrak.
    return hasToken(n, "l-8") || n.find("zoom") != std::string::npos || n.find("livetrak") != std::string::npos;
}

std::optional<AudioDeviceInfo> ZoomL8Device::findZoomL8(const std::vector<AudioDeviceInfo>& devices) {
    std::optional<AudioDeviceInfo> fallback;
    for (const auto& d : devices) {
        if (!d.isZoomL8 || d.inputs == 0) continue;
        if (d.inputs >= kUsbInputs) return d;
        if (!fallback) fallback = d;
    }
    return fallback;
}

std::optional<AudioDeviceInfo> ZoomL8Device::findByName(const std::vector<AudioDeviceInfo>& devices,
                                                        const std::string& name, bool wantInput) {
    auto usable = [&](const AudioDeviceInfo& d) { return wantInput ? d.inputs > 0 : d.outputs > 0; };
    if (name.empty()) {
        for (const auto& d : devices)
            if (usable(d) && (wantInput ? d.defaultInput : d.defaultOutput)) return d;
        for (const auto& d : devices)
            if (usable(d)) return d;
        return std::nullopt;
    }
    for (const auto& d : devices)
        if (usable(d) && d.name == name) return d;
    // Poi il nome come parola intera ("L-8" non trova "USB L-80 Interface").
    const std::string n = lower(name);
    for (const auto& d : devices)
        if (usable(d) && hasToken(lower(d.name), n)) return d;
    return std::nullopt;
}

std::string ZoomL8Device::inputChannelName(unsigned index, bool zoomL8) {
    if (zoomL8 && index < std::size(kL8Inputs)) return kL8Inputs[index];
    return "In " + std::to_string(index + 1);
}

std::string ZoomL8Device::outputChannelName(unsigned index, bool zoomL8) {
    if (zoomL8 && index < std::size(kL8Outputs)) return kL8Outputs[index];
    return "Out " + std::to_string(index + 1);
}

} // namespace zl8
