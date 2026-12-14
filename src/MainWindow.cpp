// ZOOM L-8 ADVANCED - finestra principale e schermate.
// Fase 1: finestra ridimensionabile con le 11 schermate previste. Ogni
// schermata indica in modo esplicito in quale fase diventerà operativa.
#include "GuiApp.h"

#include <FL/Fl.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Tabs.H>

#include <algorithm>
#include <cctype>

namespace zl8::gui {

namespace {

constexpr int kHeaderH = 48;
constexpr int kStatusH = 26;
constexpr int kTabH = 34;

struct ScreenInfo {
    const char* name;
    int phase;
    const char* description;
};

constexpr ScreenInfo kScreens[] = {
    {"MIXER", 3, "Mixer principale con tutti gli ingressi: fader, meter, mute, solo, pan."},
    {"SPECTRUM", 4, "Analizzatori FFT individuali per ogni ingresso, 20 Hz - 20 kHz."},
    {"MONITOR 1-4", 5, "Quattro mix monitor indipendenti dal Master e matrice di routing."},
    {"EQUALIZER", 6, "EQ parametrico a 8 bande per uscita e sistema anti-Larsen."},
    {"BACKING TRACK", 8, "Lettore basi stereo e multitraccia, click e metronomo."},
    {"RECORDING", 7, "Registrazione multitraccia WAV sul computer."},
    {"SONG PROFILES", 9, "Profili per brano: salvataggio e richiamo di tutte le impostazioni."},
    {"SCENES", 9, "Scene all'interno di ogni brano (intro, strofa, ritornello...)."},
    {"SETLIST", 9, "Scalette, navigazione NEXT/PREVIOUS e precaricamento."},
    {"LIVE", 10, "Schermata semplificata per il concerto con pulsanti grandi."},
    {"SETTINGS", 2, "Dispositivi audio, frequenza di campionamento, buffer."},
};
static_assert(std::size(kScreens) == static_cast<size_t>(Screen::Count));

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

} // namespace

const char* screenName(Screen s) { return kScreens[static_cast<size_t>(s)].name; }
int screenPhase(Screen s) { return kScreens[static_cast<size_t>(s)].phase; }

Screen screenFromName(const std::string& name) {
    const std::string n = upper(name);
    for (size_t i = 0; i < std::size(kScreens); ++i) {
        if (n == kScreens[i].name) return static_cast<Screen>(i);
    }
    return Screen::Mixer;
}

MainWindow::MainWindow(const AppConfig& cfg, const AppPaths& paths)
    : Fl_Double_Window(cfg.ui.width, cfg.ui.height, "ZOOM L-8 ADVANCED"), cfg_(cfg), paths_(paths) {
    const int W = w();
    const int H = h();

    auto* header = new Fl_Box(0, 0, W, kHeaderH, "ZOOM  L-8  ADVANCED");
    header->box(FL_FLAT_BOX);
    header->color(fl_rgb_color(20, 20, 22));
    header->labelcolor(fl_rgb_color(235, 235, 235));
    header->labelfont(FL_HELVETICA_BOLD);
    header->labelsize(22);
    header->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    tabs_ = new Fl_Tabs(0, kHeaderH, W, H - kHeaderH - kStatusH);
    tabs_->selection_color(fl_rgb_color(230, 120, 30)); // tab attivo: arancio L-8
    const int cy = kHeaderH + kTabH;
    const int ch = H - cy - kStatusH;
    for (size_t i = 0; i < screens_.size(); ++i) {
        screens_[i] = buildScreen(static_cast<Screen>(i), 0, cy, W, ch);
    }
    tabs_->end();

    status_ = new Fl_Box(0, H - kStatusH, W, kStatusH);
    status_->box(FL_FLAT_BOX);
    status_->color(fl_rgb_color(20, 20, 22));
    status_->labelsize(13);
    status_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    end();
    resizable(tabs_);
    size_range(1024, 640);

    setStatus(std::string(cfg_.audio.demoMode ? "Modalità DEMO" : "Modalità hardware") +
              "  |  " + std::to_string(cfg_.audio.sampleRate) + " Hz, buffer " +
              std::to_string(cfg_.audio.bufferFrames) + "  |  Dati: " + paths_.root.string() +
              "  |  Motore audio: non ancora attivo (Fase 2)");
    showScreen(screenFromName(cfg_.ui.startScreen));
}

Fl_Group* MainWindow::buildScreen(Screen s, int x, int y, int w, int h) {
    const auto& info = kScreens[static_cast<size_t>(s)];
    auto* g = new Fl_Group(x, y, w, h, info.name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    auto* title = new Fl_Box(x + 30, y + 30, w - 60, 40, info.name);
    title->labelsize(26);
    title->labelfont(FL_HELVETICA_BOLD);
    title->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    auto* desc = new Fl_Box(x + 30, y + 80, w - 60, 30, info.description);
    desc->labelsize(16);
    desc->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    // Testo copiato nel widget: FLTK gestisce la memoria.
    auto* phase = new Fl_Box(x + 30, y + 120, w - 60, 30);
    phase->copy_label(("Non ancora operativa: verrà implementata nella Fase " +
                       std::to_string(info.phase) + " del piano di lavoro.").c_str());
    phase->labelsize(15);
    phase->labelcolor(fl_rgb_color(230, 120, 30));
    phase->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    auto* filler = new Fl_Box(x, y + 160, w, h - 160);
    g->resizable(filler);
    g->end();
    return g;
}

void MainWindow::showScreen(Screen s) {
    tabs_->value(screens_[static_cast<size_t>(s)]);
}

void MainWindow::setStatus(const std::string& text) {
    statusText_ = "  " + text;
    status_->label(statusText_.c_str());
    status_->redraw();
}

} // namespace zl8::gui
