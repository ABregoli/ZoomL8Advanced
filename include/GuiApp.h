// ZOOM L-8 ADVANCED - dichiarazioni della GUI FLTK.
// Il nucleo (AudioApp.h) non include mai questo file: il motore audio resta
// indipendente dall'interfaccia grafica.
#pragma once

#include "AudioApp.h"

#include <FL/Fl_Button.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Valuator.H>
#include <FL/Fl_Widget.H>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Choice;
class Fl_Group;
class Fl_Input;
class Fl_Light_Button;
class Fl_Scroll;
class Fl_Tabs;

namespace zl8::gui {

// Palette ispirata al pannello dello Zoom L-8 (CustomWidgets.cpp).
void applyL8Theme();

// Fila di meter verticali a LED (picco con decadimento e peak hold, RMS,
// indicatore di clip). Versione base della Fase 2; la grafica definitiva in
// stile L-8 arriva in Fase 3/10.
class LevelMeterBank : public Fl_Widget {
public:
    LevelMeterBank(int x, int y, int w, int h, const char* label = nullptr);

    void setChannels(const std::vector<std::string>& names);
    size_t channels() const { return ch_.size(); }
    // Valori lineari letti dal motore; dt = secondi dall'ultimo aggiornamento.
    void update(size_t ch, float peak, float rms, bool clip, float dt);
    // Senza scala in dB e senza nomi: per i meter stretti delle strisce.
    void setCompact(bool compact) { compact_ = compact; redraw(); }
    void draw() override;

private:
    void drawBars();
    bool compact_ = false;
    struct Ch {
        std::string name;
        float peakDb = -90, holdDb = -90, rmsDb = -90;
        float holdTime = 0;
        bool clip = false;
    };
    std::vector<Ch> ch_;
};

// Fader verticale in stile L-8: valore = corsa 0..1 (convertita in dB con
// faderPosToDb). Trascinamento relativo (con Shift: movimento fine), rotella,
// doppio clic = 0 dB. Scala stampata a sinistra.
class L8Fader : public Fl_Valuator {
public:
    L8Fader(int x, int y, int w, int h, const char* label = nullptr);
    float db() const { return faderPosToDb(static_cast<float>(value())); }
    void setDb(float db) { value(faderDbToPos(db)); }
    void draw() override;
    int handle(int event) override;

private:
    int dragStartY_ = 0;
    double dragStartValue_ = 0;
    bool dragFine_ = false;
    int slotTop() const;
    int slotBottom() const;
};

// Manopola rotante (pan): -1..+1, trascinamento verticale, doppio clic = centro.
class PanKnob : public Fl_Valuator {
public:
    PanKnob(int x, int y, int w, int h, const char* label = nullptr);
    void draw() override;
    int handle(int event) override;

private:
    int dragStartY_ = 0;
    double dragStartValue_ = 0;
};

// Pulsante a levetta illuminato (MUTE rosso, SOLO giallo...).
class LitButton : public Fl_Button {
public:
    LitButton(int x, int y, int w, int h, const char* label, Fl_Color litColor);
    void draw() override;

private:
    Fl_Color lit_;
};

// Analizzatore di spettro (Fase 4): asse logaritmico 20 Hz - 20 kHz, spettro
// mediato riempito, linea di peak hold, frequenze dominanti. Le classi derivate
// possono disegnare sopra lo spettro (curva dell'EQ, Fase 5) con drawOverlay().
class SpectrumView : public Fl_Widget {
public:
    SpectrumView(int x, int y, int w, int h, const char* label = nullptr);

    // Copia il frame; restituisce true se è nuovo (serial diverso).
    bool setFrame(const SpectrumFrame& f);
    void clearFrame();
    void setShowHold(bool on) { showHold_ = on; redraw(); }
    void setTitle(const std::string& t) { title_ = t; redraw(); }
    void setBadge(const std::string& b) { if (b != badge_) { badge_ = b; redraw(); } }
    void setCompact(bool c) { compact_ = c; redraw(); }
    void setRange(float minDb, float maxDb) { minDb_ = minDb; maxDb_ = maxDb; redraw(); }
    void draw() override;

    // Conversioni nell'area del grafico (anche per le classi derivate).
    int plotX() const { return x() + (compact_ ? 2 : 34); }
    int plotY() const { return y() + 2; }
    int plotW() const { return std::max(1, w() - (compact_ ? 4 : 36)); }
    int plotH() const { return std::max(1, h() - (compact_ ? 14 : 18)); }
    float hzToX(float hz) const;
    float xToHz(float px) const;
    float dbToY(float db) const;
    float yToDb(float py) const;

protected:
    virtual void drawOverlay() {}
    SpectrumFrame frame_;
    bool hasFrame_ = false;
    float minDb_ = -120.0f, maxDb_ = 0.0f;

private:
    float binValue(const std::vector<float>& db, float f0, float f1) const;
    bool showHold_ = true;
    bool compact_ = false;
    std::string title_, badge_;
};

// Schermate previste dalle specifiche (sezione 14).
enum class Screen {
    Mixer, Spectrum, Monitor, Equalizer, BackingTrack, Recording,
    SongProfiles, Scenes, Setlist, Live, Settings, Count
};

const char* screenName(Screen s);
// Fase del piano di lavoro in cui la schermata diventa operativa.
int screenPhase(Screen s);
Screen screenFromName(const std::string& name);

class MainWindow : public Fl_Double_Window {
public:
    MainWindow(AppConfig& cfg, const AppPaths& paths, AudioEngine& engine);
    ~MainWindow() override;

    void showScreen(Screen s);
    void setStatus(const std::string& text);
    // Avvia il motore con le impostazioni correnti e aggiorna la schermata.
    void startEngine();

private:
    Fl_Group* buildScreen(Screen s, int x, int y, int w, int h);
    Fl_Group* buildSettings(int x, int y, int w, int h);
    void refreshDevices();
    void readSettingsControls();
    void syncChannelLists();
    void onTimer();
    Fl_Group* buildMixer(int x, int y, int w, int h);
    void rebuildMixerStrips();
    void publishMixer();
    void saveMixerState();
    Fl_Group* buildSpectrum(int x, int y, int w, int h);
    void rebuildSpectrumPanels();
    void applyAnalyzerControls();
    void updateSpectrum();
    static void timerCb(void* self);

    AppConfig& cfg_;
    const AppPaths& paths_;
    AudioEngine& engine_;
    Fl_Tabs* tabs_ = nullptr;
    Fl_Box* status_ = nullptr;
    std::string statusText_;
    std::chrono::steady_clock::time_point statusHoldUntil_{};
    std::array<Fl_Group*, static_cast<size_t>(Screen::Count)> screens_{};

    // Schermata SETTINGS (Fase 2)
    Fl_Choice* api_ = nullptr;
    Fl_Choice* inDev_ = nullptr;
    Fl_Choice* outDev_ = nullptr;
    Fl_Choice* rate_ = nullptr;
    Fl_Choice* buffer_ = nullptr;
    Fl_Check_Button* demo_ = nullptr;
    Fl_Choice* toneOut_ = nullptr;
    Fl_Light_Button* toneBtn_ = nullptr;
    Fl_Choice* latOut_ = nullptr;
    Fl_Choice* latIn_ = nullptr;
    Fl_Button* latBtn_ = nullptr;
    Fl_Box* latResult_ = nullptr;
    Fl_Box* engineInfo_ = nullptr;
    LevelMeterBank* inMeters_ = nullptr;
    LevelMeterBank* outMeters_ = nullptr;
    std::vector<std::string> apiNames_;
    std::vector<unsigned> rates_, buffers_; // voci dei menu (standard + valore della configurazione)
    std::vector<std::string> inNames_, outNames_;
    std::string engineInfoText_, latText_;
    unsigned meterIn_ = 0, meterOut_ = 0;
    bool meterL8_ = false;
    std::string meterDevice_;

    // Schermata MIXER (Fase 3)
    MixerModel mixer_;
    std::string pendingMixerJson_;     // stato salvato da applicare ai canali
    Fl_Scroll* mixerArea_ = nullptr;    // contiene le strisce (ricostruite)
    struct StripUi {
        Fl_Input* name = nullptr;
        PanKnob* pan = nullptr;
        LitButton* mute = nullptr;
        LitButton* solo = nullptr;
        L8Fader* fader = nullptr;
        LevelMeterBank* meter = nullptr;
        Fl_Box* db = nullptr;
        std::string dbText;
    };
    std::vector<StripUi> strips_;
    struct StripCtx {
        MainWindow* win;
        size_t index;
    };
    std::vector<std::unique_ptr<StripCtx>> stripCtx_;
    L8Fader* masterFader_ = nullptr;
    LitButton* masterMute_ = nullptr;
    LevelMeterBank* masterMeter_ = nullptr;
    Fl_Choice* masterOutL_ = nullptr;
    Fl_Choice* masterOutR_ = nullptr;
    Fl_Box* masterDb_ = nullptr;
    std::string masterDbText_;
    Fl_Box* mixerNote_ = nullptr;
    std::string mixerNoteText_;

    // Schermata SPECTRUM (Fase 4)
    Fl_Group* specArea_ = nullptr;
    Fl_Choice* fftSize_ = nullptr;
    Fl_Choice* fftAvg_ = nullptr;
    Fl_Choice* fftHold_ = nullptr;
    Fl_Choice* specView_ = nullptr;
    struct SpecUi {
        SpectrumView* view = nullptr;
        LitButton* on = nullptr;
        LitButton* freeze = nullptr;
        LitButton* hold = nullptr;
    };
    struct SpecState {
        bool on = true;
        bool freeze = false;
        bool hold = true;
    };
    std::vector<SpecUi> specUi_;
    std::vector<unsigned> specIndex_;          // canale mostrato da ogni pannello
    std::vector<SpecState> specState_;         // per canale, conservato fra le ricostruzioni
    std::vector<std::unique_ptr<StripCtx>> specCtx_;
    SpectrumFrame specFrame_;
};

} // namespace zl8::gui
