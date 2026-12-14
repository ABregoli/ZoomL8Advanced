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
    // Prima API in cui compare lo L-8, poi prima API con almeno un dispositivo.
    std::string firstWithDevices;
    for (const auto& a : apis) {
        std::string err;
        auto devs = listDevices(a, err);
        if (devs.empty()) continue;
        if (findZoomL8(devs)) return a;
        if (firstWithDevices.empty()) firstWithDevices = a;
    }
    return firstWithDevices;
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

bool ZoomL8Device::looksLikeZoomL8(const std::string& deviceName) {
    const std::string n = lower(deviceName);
    if (n.find("livetrak") != std::string::npos) return n.find("l-8") != std::string::npos || n.find("l8") != std::string::npos;
    if (n.find("l-8") != std::string::npos) return true; // es. "ZOOM L-8", "L-8 Audio"
    return n.find("zoom") != std::string::npos && n.find("l8") != std::string::npos;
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
    const std::string n = lower(name);
    for (const auto& d : devices)
        if (usable(d) && lower(d.name).find(n) != std::string::npos) return d;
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
