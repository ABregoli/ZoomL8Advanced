// ZOOM L-8 ADVANCED - finestra principale e schermate.
// Fase 1: finestra ridimensionabile con le 11 schermate previste. Ogni
// schermata indica in modo esplicito in quale fase diventerà operativa.
// Fase 2: schermata SETTINGS (dispositivi, frequenza, buffer, DEMO, tono di
// prova, misura di latenza, meter di ingresso e uscita).
// Fase 3: schermata MIXER (strisce di canale con nome, pan, mute, solo,
// fader e meter; Master con uscite selezionabili). Stato in config/mixer.json.
// Fase 4: schermata SPECTRUM (un analizzatore per ingresso, FFT, media, peak
// hold, freeze, attivazione per canale, vista singola o a griglia).
#include "GuiApp.h"

#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Light_Button.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Tabs.H>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>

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

constexpr double kTimerSec = 1.0 / 30.0;
constexpr unsigned kRates[] = {44100, 48000, 88200, 96000};
constexpr unsigned kBuffers[] = {32, 64, 128, 256, 512, 1024, 2048, 4096};

// Le voci dei menu FLTK interpretano '/', '&', '\\' e '_': li neutralizza.
std::string menuText(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '/' || c == '\\' || c == '&' || c == '_') out += '\\';
        out += c;
    }
    return out;
}

void fillChoice(Fl_Choice* c, const std::vector<std::string>& items, int selected) {
    c->clear();
    for (const auto& it : items) c->add(menuText(it).c_str());
    c->value(items.empty() ? -1 : std::clamp(selected, 0, static_cast<int>(items.size()) - 1));
}

Fl_Box* sectionTitle(int x, int y, int w, const char* text) {
    auto* b = new Fl_Box(x, y, w, 24, text);
    b->labelfont(FL_HELVETICA_BOLD);
    b->labelsize(15);
    b->labelcolor(fl_rgb_color(240, 130, 30));
    b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    return b;
}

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

MainWindow::MainWindow(AppConfig& cfg, const AppPaths& paths, AudioEngine& engine)
    : Fl_Double_Window(cfg.ui.width, cfg.ui.height, "ZOOM L-8 ADVANCED"), cfg_(cfg), paths_(paths), engine_(engine) {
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
        const auto sc = static_cast<Screen>(i);
        screens_[i] = sc == Screen::Settings ? buildSettings(0, cy, W, ch)
                      : sc == Screen::Mixer    ? buildMixer(0, cy, W, ch)
                      : sc == Screen::Spectrum ? buildSpectrum(0, cy, W, ch)
                                               : buildScreen(sc, 0, cy, W, ch);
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

    showScreen(screenFromName(cfg_.ui.startScreen));
    refreshDevices();

    // Stato del mixer salvato all'ultima chiusura (applicato quando i canali
    // del dispositivo sono noti).
    if (std::ifstream in{paths_.root / "config" / "mixer.json", std::ios::binary}) {
        std::ostringstream ss;
        ss << in.rdbuf();
        pendingMixerJson_ = ss.str();
    }
    Fl::add_timeout(kTimerSec, timerCb, this);
}

MainWindow::~MainWindow() {
    Fl::remove_timeout(timerCb, this);
    saveMixerState();
}

void MainWindow::saveMixerState() {
    if (mixer_.size() == 0) return;
    const auto file = paths_.root / "config" / "mixer.json";
    const auto tmp = paths_.root / "config" / "mixer.json.tmp";
    bool written = false;
    {
        std::error_code dirEc;
        std::filesystem::create_directories(file.parent_path(), dirEc);
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << mixer_.toJson();
        out.flush();
        written = static_cast<bool>(out);
    }
    // Il file precedente viene sostituito solo se la scrittura è riuscita
    // (rename atomico); altrimenti resta intatto e il temporaneo si elimina.
    std::error_code ec;
    if (written) std::filesystem::rename(tmp, file, ec);
    if (!written || ec) {
        std::filesystem::remove(tmp, ec);
        // Siamo in chiusura: la barra di stato non si vedrebbe più.
        fl_alert("Impossibile salvare lo stato del mixer in %s", file.string().c_str());
    }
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

Fl_Group* MainWindow::buildSettings(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Settings)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    const int lx = x + 30, lw = 560, labW = 150;
    const int cx = lx + labW, cw = lw - labW;
    int yy = y + 20;

    sectionTitle(lx, yy, lw, "DISPOSITIVO AUDIO");
    yy += 32;
    api_ = new Fl_Choice(cx, yy, cw, 28, "API audio");
    api_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshDevices(); }, this);
    yy += 36;
    inDev_ = new Fl_Choice(cx, yy, cw, 28, "Ingresso");
    yy += 36;
    outDev_ = new Fl_Choice(cx, yy, cw, 28, "Uscita");
    yy += 36;
    rate_ = new Fl_Choice(cx, yy, 150, 28, "Frequenza");
    for (unsigned r : kRates) rate_->add((std::to_string(r) + " Hz").c_str());
    buffer_ = new Fl_Choice(cx + cw - 150, yy, 150, 28, "Buffer");
    for (unsigned b : kBuffers) buffer_->add(std::to_string(b).c_str());
    yy += 36;
    demo_ = new Fl_Check_Button(cx, yy, cw, 28, "Modalità DEMO (sorgenti virtuali, senza mixer)");
    yy += 40;

    auto* refresh = new Fl_Button(cx, yy, 130, 32, "Aggiorna elenco");
    refresh->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshDevices(); }, this);
    auto* startB = new Fl_Button(cx + 140, yy, 80, 32, "Avvia");
    startB->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->startEngine(); }, this);
    auto* stopB = new Fl_Button(cx + 230, yy, 80, 32, "Ferma");
    stopB->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->engine_.stop();
        self->toneBtn_->value(0);
    }, this);
    auto* saveB = new Fl_Button(cx + cw - 90, yy, 90, 32, "Salva");
    saveB->tooltip("Salva le impostazioni in config/user.json");
    saveB->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->readSettingsControls();
        std::string err;
        if (saveConfig(self->paths_.userConfig, self->cfg_, err))
            self->setStatus("Impostazioni salvate in " + self->paths_.userConfig.string());
        else
            self->setStatus("Errore nel salvataggio: " + err);
    }, this);
    yy += 50;

    sectionTitle(lx, yy, lw, "TONO DI PROVA (1 kHz, -20 dBFS)");
    yy += 32;
    toneOut_ = new Fl_Choice(cx, yy, cw - 130, 28, "Uscita");
    toneBtn_ = new Fl_Light_Button(cx + cw - 120, yy, 120, 28, "Tono ON/OFF");
    toneBtn_->selection_color(fl_rgb_color(240, 130, 30));
    // Cambio di uscita a tono acceso: il tono si sposta subito.
    toneOut_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (self->toneBtn_->value()) self->toneBtn_->do_callback();
    }, this);
    toneBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int ch = self->toneBtn_->value() ? self->toneOut_->value() : -1;
        if (self->toneBtn_->value() && ch < 0) { // nessuna uscita disponibile
            self->toneBtn_->value(0);
            self->setStatus("Tono di prova: nessuna uscita disponibile");
        }
        self->engine_.setTestTone(ch, 1000.0f, -20.0f);
    }, this);
    yy += 46;

    sectionTitle(lx, yy, lw, "MISURA DI LATENZA (andata e ritorno)");
    yy += 32;
    latOut_ = new Fl_Choice(cx, yy, cw, 28, "Impulso su");
    yy += 36;
    latIn_ = new Fl_Choice(cx, yy, cw, 28, "Ascolta su");
    yy += 36;
    latBtn_ = new Fl_Button(cx, yy, 130, 32, "Misura");
    latBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        std::string err;
        const int lo = self->latOut_->value(), li = self->latIn_->value();
        if (lo < 0 || li < 0)
            self->latText_ = "Errore: nessun canale di ingresso o di uscita disponibile";
        else if (self->engine_.startLatencyMeasurement(static_cast<unsigned>(lo), static_cast<unsigned>(li), err))
            self->latText_ = "Misura in corso...";
        else
            self->latText_ = "Errore: " + err;
        self->latResult_->label(self->latText_.c_str());
    }, this);
    latResult_ = new Fl_Box(cx + 140, yy, cw - 140, 32);
    latResult_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    yy += 38;
    auto* hint = new Fl_Box(lx, yy, lw, 54,
                            "Con lo L-8: impulso su USB1 > CH7 L, ascolto su MASTER L.\n"
                            "Sul mixer: INPUT SEL del canale 7 su USB e fader CH7 e MASTER alzati.");
    hint->labelsize(12);
    hint->labelcolor(fl_rgb_color(170, 170, 170));
    hint->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    yy += 60;

    sectionTitle(lx, yy, lw, "STATO DEL MOTORE");
    yy += 28;
    engineInfo_ = new Fl_Box(lx, yy, lw, std::max(120, y + h - yy - 20));
    engineInfo_->labelsize(13);
    engineInfo_->labelfont(FL_COURIER);
    engineInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP);

    // Meter a destra: ingressi sopra, uscite sotto.
    const int mx = lx + lw + 40, mw = x + w - mx - 30;
    sectionTitle(mx, y + 20, mw, "INGRESSI");
    const int inH = (h - 120) * 2 / 3;
    inMeters_ = new LevelMeterBank(mx, y + 50, mw, inH);
    sectionTitle(mx, y + 60 + inH, mw - 150, "USCITE (dopo il limiter di protezione, tetto -0,3 dBFS)");
    outMeters_ = new LevelMeterBank(mx, y + 90 + inH, std::min(mw, 420), h - inH - 110);

    // Sulla riga del titolo, allineato a destra: resta visibile anche a 1024 px.
    auto* resetClip = new Fl_Button(mx + mw - 140, y + 56 + inH, 140, 30, "Azzera CLIP");
    resetClip->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->engine_.resetClips(); }, this);

    g->resizable(inMeters_);
    g->end();
    return g;
}

// ---------------------------------------------------------------------------
// Schermata MIXER (Fase 3)
// ---------------------------------------------------------------------------
namespace {
constexpr int kMasterW = 230;
constexpr int kStripMaxW = 130;
constexpr int kStripMinW = 96;
} // namespace

Fl_Group* MainWindow::buildMixer(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Mixer)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    mixerNote_ = new Fl_Box(x + 10, y + h - 26, w - kMasterW - 20, 22);
    mixerNote_->labelsize(12);
    mixerNote_->labelcolor(fl_rgb_color(170, 170, 170));
    mixerNote_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    // Area delle strisce: ricostruita quando cambia il dispositivo.
    // Area delle strisce scorrevole: con molti canali o finestra stretta le
    // strisce non finiscono sotto il pannello Master.
    mixerArea_ = new Fl_Scroll(x, y, w - kMasterW, h - 30);
    mixerArea_->type(Fl_Scroll::HORIZONTAL);
    mixerArea_->end();

    // Master a destra.
    const int mx = x + w - kMasterW, mw = kMasterW - 10;
    auto* panel = new Fl_Group(mx, y + 6, mw, h - 12);
    panel->box(FL_FLAT_BOX);
    panel->color(fl_rgb_color(30, 30, 33));
    auto* title = new Fl_Box(mx, y + 12, mw, 26, "MASTER");
    title->labelfont(FL_HELVETICA_BOLD);
    title->labelsize(16);
    title->labelcolor(fl_rgb_color(240, 130, 30));
    masterOutL_ = new Fl_Choice(mx + 70, y + 46, mw - 80, 26, "Uscita L");
    masterOutR_ = new Fl_Choice(mx + 70, y + 76, mw - 80, 26, "Uscita R");
    masterOutL_->labelsize(12);
    masterOutR_->labelsize(12);
    auto outCb = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->mixer_.master().outLeft = self->masterOutL_->value() - 1; // voce 0 = nessuna
        self->mixer_.master().outRight = self->masterOutR_->value() - 1;
        self->publishMixer();
    };
    masterOutL_->callback(outCb, this);
    masterOutR_->callback(outCb, this);
    masterMute_ = new LitButton(mx + 20, y + 112, mw - 40, 30, "MUTE", fl_rgb_color(230, 40, 40));
    masterMute_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->mixer_.master().mute = self->masterMute_->value() != 0;
        self->publishMixer();
    }, this);
    const int fy = y + 152, fh = h - 12 - (fy - y) - 40;
    masterFader_ = new L8Fader(mx + 10, fy, 110, fh);
    masterFader_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->mixer_.master().faderDb = self->masterFader_->db();
        self->publishMixer();
    }, this);
    masterMeter_ = new LevelMeterBank(mx + 125, fy, mw - 130, fh);
    masterMeter_->setChannels({"L", "R"});
    masterDb_ = new Fl_Box(mx + 10, fy + fh + 4, 110, 22);
    masterDb_->labelsize(13);
    masterDb_->labelfont(FL_COURIER_BOLD);
    panel->end();
    panel->resizable(masterFader_);

    g->resizable(mixerArea_);
    g->end();
    return g;
}

void MainWindow::rebuildMixerStrips() {
    // Nomi dei canali dal motore; il modello conserva le impostazioni esistenti.
    std::vector<std::string> names;
    for (unsigned c = 0; c < meterIn_; ++c) names.push_back(engine_.inputChannelName(c));
    mixer_.setChannels(names, meterL8_);
    // Lo stato salvato si applica solo quando ci sono canali: con 0 ingressi
    // (dispositivo non ancora pronto) resta in attesa.
    if (!pendingMixerJson_.empty() && mixer_.size() > 0) {
        std::string err;
        if (!mixer_.fromJson(pendingMixerJson_, err)) {
            // Copia di sicurezza: il salvataggio in chiusura sovrascrive mixer.json.
            const auto bad = paths_.root / "config" / "mixer.invalid.json";
            std::ofstream out{bad, std::ios::binary | std::ios::trunc};
            out << pendingMixerJson_;
            setStatus("mixer.json ignorato (" + err + "), copia in config/mixer.invalid.json");
        }
        pendingMixerJson_.clear();
    }

    mixerArea_->scroll_to(0, 0);
    mixerArea_->clear(); // elimina le strisce precedenti (non le barre di scorrimento)
    strips_.clear();
    stripCtx_.clear();
    const int n = static_cast<int>(mixer_.size());
    const int sw = std::clamp(n ? (mixerArea_->w() - 20) / n : kStripMaxW, kStripMinW, kStripMaxW);
    const bool overflow = n * sw + 20 > mixerArea_->w();
    const int x0 = mixerArea_->x() + 10, y0 = mixerArea_->y() + 6;
    const int h0 = mixerArea_->h() - 12 - (overflow ? Fl::scrollbar_size() + 2 : 0);
    mixerArea_->begin();
    for (int i = 0; i < n; ++i) {
        const auto& ch = mixer_.channel(static_cast<size_t>(i));
        auto ctx = std::make_unique<StripCtx>(StripCtx{this, static_cast<size_t>(i)});
        void* ud = ctx.get();
        stripCtx_.push_back(std::move(ctx));
        StripUi ui;
        const int sx = x0 + i * sw, inner = sw - 6;
        auto* bg = new Fl_Box(sx, y0, inner, h0);
        bg->box(FL_FLAT_BOX);
        bg->color(fl_rgb_color(30, 30, 33));

        ui.name = new Fl_Input(sx + 4, y0 + 6, inner - 8, 26);
        ui.name->value(ch.name.c_str());
        ui.name->textsize(13);
        ui.name->textfont(FL_HELVETICA_BOLD);
        ui.name->color(fl_rgb_color(225, 225, 225));
        ui.name->textcolor(fl_rgb_color(15, 15, 15));
        ui.name->when(FL_WHEN_CHANGED);
        ui.name->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.channel(c->index).name = static_cast<Fl_Input*>(w)->value();
        }, ud);

        ui.pan = new PanKnob(sx + inner / 2 - 26, y0 + 38, 52, 52);
        ui.pan->value(ch.pan);
        ui.pan->tooltip("PAN (doppio clic = centro)");
        ui.pan->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.channel(c->index).pan = static_cast<float>(static_cast<PanKnob*>(w)->value());
            c->win->publishMixer();
        }, ud);

        ui.solo = new LitButton(sx + 6, y0 + 96, inner - 12, 28, "SOLO", fl_rgb_color(240, 200, 40));
        ui.solo->value(ch.solo);
        ui.solo->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.channel(c->index).solo = static_cast<LitButton*>(w)->value() != 0;
            c->win->publishMixer();
        }, ud);
        ui.mute = new LitButton(sx + 6, y0 + 128, inner - 12, 28, "MUTE", fl_rgb_color(230, 40, 40));
        ui.mute->value(ch.mute);
        ui.mute->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.channel(c->index).mute = static_cast<LitButton*>(w)->value() != 0;
            c->win->publishMixer();
        }, ud);

        const int fy = y0 + 166, fh = h0 - 166 - 30;
        const int meterW = std::max(14, inner / 7);
        ui.fader = new L8Fader(sx + 2, fy, inner - meterW - 4, fh);
        ui.fader->setDb(ch.faderDb);
        ui.fader->tooltip("Doppio clic = 0 dB, Shift = movimento fine");
        ui.fader->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.channel(c->index).faderDb = static_cast<L8Fader*>(w)->db();
            c->win->publishMixer();
        }, ud);
        ui.meter = new LevelMeterBank(sx + inner - meterW - 2, fy, meterW, fh);
        ui.meter->setChannels({""});
        ui.meter->setCompact(true);

        ui.db = new Fl_Box(sx, fy + fh + 4, inner, 22);
        ui.db->labelsize(12);
        ui.db->labelfont(FL_COURIER_BOLD);
        strips_.push_back(std::move(ui));
    }
    mixerArea_->end();

    // Master e menu delle uscite (uscite salvate per un altro dispositivo
    // vengono riportate su uscite esistenti, così menu e audio coincidono).
    mixer_.fitOutputs(meterOut_);
    std::vector<std::string> outs = {"(nessuna)"};
    for (unsigned c = 0; c < meterOut_; ++c) outs.push_back(engine_.outputChannelName(c));
    fillChoice(masterOutL_, outs, mixer_.master().outLeft + 1);
    fillChoice(masterOutR_, outs, mixer_.master().outRight + 1);
    masterFader_->setDb(mixer_.master().faderDb);
    masterMute_->value(mixer_.master().mute);

    mixerNoteText_ = meterL8_ ? "Zoom L-8: il Master del software esce su USB1-2 (canale 7 del mixer). "
                                "MASTER L/R partono in MUTE per evitare un anello audio."
                              : "Il Master del software esce sulle uscite scelte a destra.";
    mixerNote_->label(mixerNoteText_.c_str());
    publishMixer();
    redraw();
}

void MainWindow::publishMixer() {
    engine_.setMixer(mixer_.snapshot());
    // Valori in dB sotto i fader.
    auto fmt = [](float db) {
        char buf[16];
        if (db <= kFaderMinDb) std::snprintf(buf, sizeof buf, "-inf dB");
        else std::snprintf(buf, sizeof buf, "%+.1f dB", db);
        return std::string(buf);
    };
    for (size_t i = 0; i < strips_.size(); ++i) {
        auto& ui = strips_[i];
        ui.dbText = fmt(mixer_.channel(i).faderDb);
        ui.db->label(ui.dbText.c_str());
        // Canale non udibile per effetto del SOLO di un altro: nome attenuato.
        ui.name->color(mixer_.audible(i) ? fl_rgb_color(225, 225, 225) : fl_rgb_color(110, 110, 110));
        ui.name->redraw();
        ui.db->redraw();
    }
    masterDbText_ = fmt(mixer_.master().faderDb);
    masterDb_->label(masterDbText_.c_str());
    masterDb_->redraw();
}

void MainWindow::refreshDevices() {
    // Elenco API (solo la prima volta), poi dispositivi dell'API scelta.
    if (apiNames_.empty()) {
        apiNames_.push_back("auto");
        for (const auto& a : ZoomL8Device::compiledApis()) apiNames_.push_back(a);
        // Valori della configurazione assenti dai menu (API non compilata qui,
        // frequenza o buffer non standard): si aggiungono come voce in più,
        // così Avvia e Salva non li sostituiscono con la prima voce.
        if (std::find(apiNames_.begin(), apiNames_.end(), cfg_.audio.api) == apiNames_.end())
            apiNames_.push_back(cfg_.audio.api);
        int sel = 0;
        for (size_t i = 0; i < apiNames_.size(); ++i)
            if (apiNames_[i] == cfg_.audio.api) sel = static_cast<int>(i);
        fillChoice(api_, apiNames_, sel);
        rates_.assign(std::begin(kRates), std::end(kRates));
        buffers_.assign(std::begin(kBuffers), std::end(kBuffers));
        if (std::find(rates_.begin(), rates_.end(), cfg_.audio.sampleRate) == rates_.end()) {
            rates_.push_back(cfg_.audio.sampleRate);
            rate_->add((std::to_string(cfg_.audio.sampleRate) + " Hz").c_str());
        }
        if (std::find(buffers_.begin(), buffers_.end(), cfg_.audio.bufferFrames) == buffers_.end()) {
            buffers_.push_back(cfg_.audio.bufferFrames);
            buffer_->add(std::to_string(cfg_.audio.bufferFrames).c_str());
        }
        for (size_t i = 0; i < rates_.size(); ++i)
            if (rates_[i] == cfg_.audio.sampleRate) rate_->value(static_cast<int>(i));
        for (size_t i = 0; i < buffers_.size(); ++i)
            if (buffers_[i] == cfg_.audio.bufferFrames) buffer_->value(static_cast<int>(i));
        demo_->value(cfg_.audio.demoMode ? 1 : 0);
    }
    const std::string apiSel = apiNames_[static_cast<size_t>(std::max(0, api_->value()))];
    const std::string api = apiSel == "auto" ? ZoomL8Device::resolveApi("auto") : apiSel;
    std::string err;
    const auto devs = api.empty() ? std::vector<AudioDeviceInfo>{} : ZoomL8Device::listDevices(api, err);

    // inNames_/outNames_ contengono i nomi veri; i menu mostrano anche il
    // numero di canali. Un dispositivo salvato ma non collegato resta in elenco,
    // così "Salva" non cancella la scelta.
    inNames_ = {""};
    outNames_ = {""};
    std::vector<std::string> inLabels = {"(automatico: Zoom L-8 o predefinito)"};
    std::vector<std::string> outLabels = {"(automatico: stesso dispositivo dell'ingresso)"};
    int inSel = 0, outSel = 0;
    for (const auto& d : devs) {
        if (d.inputs) {
            if (d.name == cfg_.audio.inputDevice) inSel = static_cast<int>(inNames_.size());
            inNames_.push_back(d.name);
            inLabels.push_back(d.name + "  [" + std::to_string(d.inputs) + " in]");
        }
        if (d.outputs) {
            if (d.name == cfg_.audio.outputDevice) outSel = static_cast<int>(outNames_.size());
            outNames_.push_back(d.name);
            outLabels.push_back(d.name + "  [" + std::to_string(d.outputs) + " out]");
        }
    }
    if (!cfg_.audio.inputDevice.empty() && inSel == 0) {
        inSel = static_cast<int>(inNames_.size());
        inNames_.push_back(cfg_.audio.inputDevice);
        inLabels.push_back(cfg_.audio.inputDevice + "  (non collegato)");
    }
    if (!cfg_.audio.outputDevice.empty() && outSel == 0) {
        outSel = static_cast<int>(outNames_.size());
        outNames_.push_back(cfg_.audio.outputDevice);
        outLabels.push_back(cfg_.audio.outputDevice + "  (non collegato)");
    }
    fillChoice(inDev_, inLabels, inSel);
    fillChoice(outDev_, outLabels, outSel);
    if (!err.empty()) setStatus("Dispositivi: " + err);
    redraw();
}

void MainWindow::readSettingsControls() {
    auto& a = cfg_.audio;
    a.api = apiNames_.empty() ? "auto" : apiNames_[static_cast<size_t>(std::max(0, api_->value()))];
    a.inputDevice = inDev_->value() > 0 ? inNames_[static_cast<size_t>(inDev_->value())] : "";
    a.outputDevice = outDev_->value() > 0 ? outNames_[static_cast<size_t>(outDev_->value())] : "";
    if (rate_->value() >= 0 && static_cast<size_t>(rate_->value()) < rates_.size())
        a.sampleRate = rates_[static_cast<size_t>(rate_->value())];
    if (buffer_->value() >= 0 && static_cast<size_t>(buffer_->value()) < buffers_.size())
        a.bufferFrames = buffers_[static_cast<size_t>(buffer_->value())];
    a.demoMode = demo_->value() != 0;
}

void MainWindow::startEngine() {
    if (!apiNames_.empty()) readSettingsControls();
    toneBtn_->value(0);
    std::string err;
    if (!engine_.start(cfg_.audio, err)) {
        setStatus("Motore audio non avviato: " + err);
    } else {
        const auto st = engine_.status();
        if (st.zoomL8 && st.inputs < ZoomL8Device::kUsbInputs && st.api != "demo")
            // Tipico di WASAPI su Windows: solo il Master stereo.
            setStatus("Attenzione: con l'API " + st.api + " lo L-8 mostra solo " + std::to_string(st.inputs) +
                      " ingressi. Per i 12 canali separati scegli l'API asio (driver Zoom).");
        else
            setStatus("Motore audio avviato");
    }
    syncChannelLists();
}

// Aggiorna nomi dei canali nei meter e nei menu quando cambia il dispositivo.
void MainWindow::syncChannelLists() {
    const unsigned nIn = engine_.inputChannels(), nOut = engine_.outputChannels();
    const auto st = engine_.status();
    const bool l8 = st.zoomL8;
    // Anche un cambio di dispositivo con lo stesso numero di canali aggiorna i nomi.
    const std::string devKey = st.api + "|" + st.inputDevice + "|" + st.outputDevice;
    if (nIn == meterIn_ && nOut == meterOut_ && l8 == meterL8_ && devKey == meterDevice_) return;
    meterIn_ = nIn;
    meterOut_ = nOut;
    meterL8_ = l8;
    meterDevice_ = devKey;
    std::vector<std::string> in, out;
    for (unsigned c = 0; c < nIn; ++c) in.push_back(engine_.inputChannelName(c));
    for (unsigned c = 0; c < nOut; ++c) out.push_back(engine_.outputChannelName(c));
    inMeters_->setChannels(in);
    outMeters_->setChannels(out);
    // Le scelte precedenti restano (limitate ai canali del nuovo dispositivo).
    fillChoice(toneOut_, out, toneOut_->value());
    fillChoice(latOut_, out, latOut_->value());
    fillChoice(latIn_, in, latIn_->value());
    if (toneBtn_->value()) toneBtn_->do_callback();
    rebuildMixerStrips(); // anche con 0 ingressi: niente strisce di un dispositivo sparito
    rebuildSpectrumPanels();
}

void MainWindow::timerCb(void* self) {
    static_cast<MainWindow*>(self)->onTimer();
    Fl::repeat_timeout(kTimerSec, timerCb, self);
}

void MainWindow::onTimer() {
    syncChannelLists();
    const float dt = static_cast<float>(kTimerSec);
    for (unsigned c = 0; c < meterIn_; ++c) {
        auto m = engine_.readInputMeter(c); // una sola lettura per entrambe le schermate
        inMeters_->update(c, m.peak, m.rms, m.clip, dt);
        if (c < strips_.size()) strips_[c].meter->update(0, m.peak, m.rms, m.clip, dt);
    }
    for (unsigned c = 0; c < meterOut_; ++c) {
        auto m = engine_.readOutputMeter(c);
        outMeters_->update(c, m.peak, m.rms, m.clip, dt);
    }
    for (unsigned side = 0; side < 2 && masterMeter_; ++side) {
        auto m = engine_.readMasterMeter(side);
        masterMeter_->update(side, m.peak, m.rms, m.clip, dt);
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Settings)]) {
        inMeters_->redraw();
        outMeters_->redraw();
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Mixer)]) {
        for (auto& st : strips_) st.meter->redraw();
        masterMeter_->redraw();
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Spectrum)]) updateSpectrum();

    double ms = 0;
    unsigned frames = 0;
    switch (engine_.pollLatency(ms, frames)) {
    case AudioEngine::LatencyState::Done: {
        char buf[96];
        std::snprintf(buf, sizeof buf, "Latenza: %.2f ms (%u campioni)", ms, frames);
        latText_ = buf;
        latResult_->label(latText_.c_str());
        break;
    }
    case AudioEngine::LatencyState::TimedOut:
        latText_ = "Impulso non rilevato: controlla routing e fader";
        latResult_->label(latText_.c_str());
        break;
    case AudioEngine::LatencyState::TooNoisy:
        latText_ = "Ingresso troppo rumoroso: abbassa le altre sorgenti";
        latResult_->label(latText_.c_str());
        break;
    default: break;
    }

    const auto st = engine_.status();
    char buf[1024];
    std::snprintf(buf, sizeof buf,
                  "Stato        : %s\nAPI          : %s\nIngresso     : %s%s\nUscita       : %s\n"
                  "Canali       : %u in / %u out\nFormato      : %u Hz, buffer %u\n"
                  "Latenza drv  : %.2f ms\nCarico DSP   : %.1f %%\nOverflow/Underflow : %llu / %llu\n"
                  "Riconnessioni: %llu\nLimiter      : %.1f dB\n%s",
                  engineStateName(st.state), st.api.c_str(), st.inputDevice.c_str(), st.zoomL8 ? "  [Zoom L-8]" : "",
                  st.outputDevice.c_str(), st.inputs, st.outputs, st.sampleRate, st.bufferFrames, st.streamLatencyMs,
                  st.dspLoad * 100.0f, static_cast<unsigned long long>(st.inputOverflows),
                  static_cast<unsigned long long>(st.outputUnderflows), static_cast<unsigned long long>(st.reconnections),
                  st.limiterReductionDb, st.message.c_str());
    if (engineInfoText_ != buf) {
        engineInfoText_ = buf;
        engineInfo_->label(engineInfoText_.c_str());
        engineInfo_->redraw();
    }

    char sbuf[512];
    std::snprintf(sbuf, sizeof sbuf, "Motore: %s  |  %s  |  %u Hz, buffer %u  |  %u in / %u out  |  DSP %.0f %%  |  Dati: %s",
                  engineStateName(st.state), st.inputDevice.empty() ? "nessun dispositivo" : st.inputDevice.c_str(),
                  st.sampleRate, st.bufferFrames, st.inputs, st.outputs, st.dspLoad * 100.0f, paths_.root.string().c_str());
    // I messaggi di setStatus() restano visibili 4 s prima dello stato continuo.
    if (std::chrono::steady_clock::now() >= statusHoldUntil_ && statusText_ != std::string("  ") + sbuf) {
        statusText_ = std::string("  ") + sbuf;
        status_->label(statusText_.c_str());
        status_->redraw();
    }
}

// ---------------------------------------------------------------------------
// Schermata SPECTRUM (Fase 4)
// ---------------------------------------------------------------------------
namespace {
constexpr float kAvgChoices[] = {0.0f, 100.0f, 300.0f, 1000.0f, 3000.0f};
constexpr float kHoldChoices[] = {1.0f, 2.0f, 5.0f, 10.0f, 0.0f}; // 0 = infinito

template <typename T, size_t N>
int nearestIndex(const T (&arr)[N], T v) {
    int best = 0;
    for (size_t i = 0; i < N; ++i)
        if (std::fabs(static_cast<double>(arr[i]) - v) < std::fabs(static_cast<double>(arr[best]) - v))
            best = static_cast<int>(i);
    return best;
}
} // namespace

Fl_Group* MainWindow::buildSpectrum(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Spectrum)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    // Barra comandi comune a tutti gli analizzatori.
    int bx = x + 60;
    const int by = y + 8;
    fftSize_ = new Fl_Choice(bx, by, 90, 26, "FFT");
    for (unsigned n : kFftSizes) fftSize_->add(std::to_string(n).c_str());
    fftSize_->value(nearestIndex(kFftSizes, cfg_.analyzer.fftSize));
    fftSize_->tooltip("Campioni per FFT: più campioni = più risoluzione in frequenza, meno velocità");
    bx += 90 + 80;
    fftAvg_ = new Fl_Choice(bx, by, 100, 26, "Media");
    for (const char* t : {"Nessuna", "100 ms", "300 ms", "1 s", "3 s"}) fftAvg_->add(t);
    fftAvg_->value(nearestIndex(kAvgChoices, cfg_.analyzer.averagingMs));
    fftAvg_->tooltip("Media temporale dello spettro");
    bx += 100 + 100;
    fftHold_ = new Fl_Choice(bx, by, 100, 26, "Peak hold");
    for (const char* t : {"1 s", "2 s", "5 s", "10 s", "Infinito"}) fftHold_->add(t);
    fftHold_->value(nearestIndex(kHoldChoices, cfg_.analyzer.peakHoldSec));
    fftHold_->tooltip("Tempo di tenuta dei picchi prima della discesa");
    for (auto* c : {fftSize_, fftAvg_, fftHold_}) {
        c->labelsize(13);
        c->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyAnalyzerControls(); }, this);
    }
    bx += 100 + 12;
    auto* reset = new Fl_Button(bx, by, 120, 26, "Reset picchi");
    reset->labelsize(13);
    reset->callback([](Fl_Widget*, void* d) {
        static_cast<MainWindow*>(d)->engine_.analyzer().resetPeakHold(kAnalyzerSources);
    }, this);
    bx += 120 + 70;
    specView_ = new Fl_Choice(bx, by, 200, 26, "Vista");
    specView_->labelsize(13);
    specView_->add("Tutti gli ingressi");
    specView_->value(0);
    specView_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->rebuildSpectrumPanels(); }, this);

    specArea_ = new Fl_Group(x, y + 42, w, h - 42);
    specArea_->end();
    g->resizable(specArea_);
    g->end();

    engine_.analyzer().setSettings(cfg_.analyzer);
    return g;
}

void MainWindow::applyAnalyzerControls() {
    auto& a = cfg_.analyzer;
    a.fftSize = kFftSizes[std::clamp(fftSize_->value(), 0, static_cast<int>(std::size(kFftSizes)) - 1)];
    a.averagingMs = kAvgChoices[std::clamp(fftAvg_->value(), 0, static_cast<int>(std::size(kAvgChoices)) - 1)];
    a.peakHoldSec = kHoldChoices[std::clamp(fftHold_->value(), 0, static_cast<int>(std::size(kHoldChoices)) - 1)];
    engine_.analyzer().setSettings(a);
    std::string err;
    if (!saveConfig(paths_.userConfig, cfg_, err)) setStatus("Impostazioni FFT non salvate: " + err);
}

void MainWindow::rebuildSpectrumPanels() {
    const unsigned n = meterIn_;
    specState_.resize(n);
    for (unsigned c = 0; c < kMonitorSourceBase; ++c)
        engine_.analyzer().setEnabled(c, c < n && specState_[c].on);

    // Menu della vista: tutti o un solo ingresso.
    const int prevView = specView_->value();
    std::vector<std::string> views = {"Tutti gli ingressi"};
    for (unsigned c = 0; c < n; ++c) views.push_back(engine_.inputChannelName(c));
    fillChoice(specView_, views, prevView);

    specArea_->clear();
    specUi_.clear();
    specIndex_.clear();
    specCtx_.clear();
    if (n == 0) {
        specArea_->redraw();
        return;
    }
    if (specView_->value() > 0) specIndex_.push_back(static_cast<unsigned>(specView_->value() - 1));
    else for (unsigned c = 0; c < n; ++c) specIndex_.push_back(c);

    const int count = static_cast<int>(specIndex_.size());
    const int cols = count == 1 ? 1 : count <= 4 ? 2 : count <= 9 ? 3 : count <= 16 ? 4 : 6;
    const int rows = (count + cols - 1) / cols;
    const int ax = specArea_->x() + 6, ay = specArea_->y(), aw = specArea_->w() - 12, ah = specArea_->h() - 6;
    const int pw = aw / cols, ph = ah / rows;
    const bool compact = count > 4;
    specArea_->begin();
    for (int i = 0; i < count; ++i) {
        const unsigned ch = specIndex_[static_cast<size_t>(i)];
        const int px = ax + (i % cols) * pw, py = ay + (i / cols) * ph;
        auto ctx = std::make_unique<StripCtx>(StripCtx{this, static_cast<size_t>(i)});
        void* ud = ctx.get();
        specCtx_.push_back(std::move(ctx));
        auto* bg = new Fl_Box(px, py, pw - 6, ph - 6);
        bg->box(FL_FLAT_BOX);
        bg->color(fl_rgb_color(30, 30, 33));

        SpecUi ui;
        const int bw = 46, bh = 22, btnY = py + 3;
        int bxr = px + pw - 6 - 4 - bw;
        ui.hold = new LitButton(bxr, btnY, bw, bh, "HOLD", fl_rgb_color(235, 215, 90));
        bxr -= bw + 4;
        ui.freeze = new LitButton(bxr, btnY, bw, bh, "FRZ", fl_rgb_color(90, 160, 240));
        bxr -= bw + 4;
        ui.on = new LitButton(bxr, btnY, bw, bh, "ON", fl_rgb_color(80, 200, 90));
        ui.on->tooltip("Attiva o disattiva l'analisi di questo ingresso");
        ui.freeze->tooltip("Congela il grafico");
        ui.hold->tooltip("Mostra la linea di peak hold");
        auto* name = new Fl_Box(px + 6, btnY, bxr - px - 10, bh);
        name->copy_label(engine_.inputChannelName(ch).c_str());
        name->labelfont(FL_HELVETICA_BOLD);
        name->labelsize(13);
        name->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

        ui.view = new SpectrumView(px + 3, py + bh + 6, pw - 12, ph - bh - 15);
        ui.view->setCompact(compact);
        ui.view->setShowHold(specState_[ch].hold);
        ui.on->value(specState_[ch].on);
        ui.freeze->value(specState_[ch].freeze);
        ui.hold->value(specState_[ch].hold);

        auto toggle = [](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            auto* self = c->win;
            const unsigned chn = self->specIndex_[c->index];
            auto& ui2 = self->specUi_[c->index];
            auto& st = self->specState_[chn];
            const bool v = static_cast<LitButton*>(w)->value() != 0;
            if (w == ui2.on) {
                st.on = v;
                self->engine_.analyzer().setEnabled(chn, v);
            } else if (w == ui2.freeze) {
                st.freeze = v;
            } else {
                st.hold = v;
                ui2.view->setShowHold(v);
            }
        };
        ui.on->callback(toggle, ud);
        ui.freeze->callback(toggle, ud);
        ui.hold->callback(toggle, ud);
        specUi_.push_back(ui);
    }
    specArea_->end();
    specArea_->redraw();
}

void MainWindow::updateSpectrum() {
    auto& an = engine_.analyzer();
    for (size_t i = 0; i < specUi_.size(); ++i) {
        const unsigned ch = specIndex_[i];
        auto& ui = specUi_[i];
        const auto& st = specState_[ch];
        if (!st.on) {
            ui.view->clearFrame();
            ui.view->setBadge("ANALISI SPENTA");
            continue;
        }
        if (st.freeze) {
            ui.view->setBadge("FREEZE");
            continue;
        }
        ui.view->setBadge(engine_.isActive() ? "" : "MOTORE FERMO");
        if (an.read(ch, specFrame_)) ui.view->setFrame(specFrame_);
    }
}

void MainWindow::showScreen(Screen s) {
    tabs_->value(screens_[static_cast<size_t>(s)]);
}

void MainWindow::setStatus(const std::string& text) {
    statusHoldUntil_ = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    statusText_ = "  " + text;
    status_->label(statusText_.c_str());
    status_->redraw();
}

} // namespace zl8::gui
