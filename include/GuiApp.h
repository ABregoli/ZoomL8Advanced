// ZOOM L-8 ADVANCED - dichiarazioni della GUI FLTK.
// Il nucleo (AudioApp.h) non include mai questo file: il motore audio resta
// indipendente dall'interfaccia grafica.
#pragma once

#include "AudioApp.h"

#include <FL/Fl_Double_Window.H>

#include <array>
#include <string>

class Fl_Box;
class Fl_Group;
class Fl_Tabs;

namespace zl8::gui {

// Palette ispirata al pannello dello Zoom L-8 (CustomWidgets.cpp).
void applyL8Theme();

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
    MainWindow(const AppConfig& cfg, const AppPaths& paths);

    void showScreen(Screen s);
    void setStatus(const std::string& text);

private:
    Fl_Group* buildScreen(Screen s, int x, int y, int w, int h);

    const AppConfig& cfg_;
    const AppPaths& paths_;
    Fl_Tabs* tabs_ = nullptr;
    Fl_Box* status_ = nullptr;
    std::string statusText_;
    std::array<Fl_Group*, static_cast<size_t>(Screen::Count)> screens_{};
};

} // namespace zl8::gui
