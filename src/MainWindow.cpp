// ZOOM L-8 ADVANCED - finestra principale e schermate.
// Fase 1: finestra ridimensionabile con le 11 schermate previste. Ogni
// schermata indica in modo esplicito in quale fase diventerà operativa.
// Fase 2: schermata SETTINGS (dispositivi, frequenza, buffer, DEMO, tono di
// prova, misura di latenza, meter di ingresso e uscita).
// Fase 3: schermata MIXER (strisce di canale con nome, pan, mute, solo,
// fader e meter; Master con uscite selezionabili). Stato in config/mixer.json.
// Fase 5: schermate MONITOR 1-4 (strisce delle mandate o matrice di routing,
// uscite, mono, mute, fader, meter, preset, avviso di anello) ed EQUALIZER
// (20 bande per uscita, grafico con curva e spettro dell'uscita).
// Fase 4: schermata SPECTRUM (un analizzatore per ingresso, FFT, media, peak
// hold, freeze, attivazione per canale, vista singola o a griglia).
// Fase 7: schermata RECORDING (REC/PAUSA/STOP, sessioni, formato, tracce,
// spazio libero, meter).
// Fase 8: schermata BACKING TRACK (base stereo, multitraccia, forma d'onda,
// loop, click) e strisce dei canali virtuali in MIXER e MONITOR.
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
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Value_Input.H>
#include <FL/fl_ask.H>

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
    {"EQUALIZER", 5, "EQ a 20 bande per uscita monitor e anti-Larsen (Fase 6)."},
    {"BACKING TRACK", 8, "Base stereo, multitraccia sincronizzata, loop e click."},
    {"RECORDING", 7, "Registrazione multitraccia WAV sincronizzata, con sessioni."},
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
                      : sc == Screen::Spectrum  ? buildSpectrum(0, cy, W, ch)
                      : sc == Screen::Monitor   ? buildMonitor(0, cy, W, ch)
                      : sc == Screen::Equalizer ? buildEqualizer(0, cy, W, ch)
                      : sc == Screen::Recording ? buildRecording(0, cy, W, ch)
                      : sc == Screen::BackingTrack ? buildBacking(0, cy, W, ch)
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
    refreshEqPanel();
    refreshMonitorPanel();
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
    for (auto& ui : bt_) {
        ui.waveCancel = true;
        if (ui.waveThread.joinable()) ui.waveThread.join();
    }
    if (recording_) {
        // Chiusura dell'app: i file e InfoSessione.json vengono completati.
        recording_ = false;
        const auto st = engine_.recorder().stop();
        recInfo_.stopped = localTimeIso();
        recInfo_.frames = st.frames;
        recInfo_.droppedFrames = st.droppedFrames;
        std::string err;
        writeSessionInfo(recSessionDir_, recInfo_, err);
    }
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
    const auto rows = visibleStrips();
    const int n = static_cast<int>(rows.size());
    const int sw = std::clamp(n ? (mixerArea_->w() - 20) / n : kStripMaxW, kStripMinW, kStripMaxW);
    const bool overflow = n * sw + 20 > mixerArea_->w();
    const int x0 = mixerArea_->x() + 10, y0 = mixerArea_->y() + 6;
    const int h0 = mixerArea_->h() - 12 - (overflow ? Fl::scrollbar_size() + 2 : 0);
    mixerArea_->begin();
    for (int i = 0; i < n; ++i) {
        const size_t g = rows[static_cast<size_t>(i)];
        const auto& ch = mixer_.strip(g);
        const bool virt = g >= mixer_.size();
        auto ctx = std::make_unique<StripCtx>(StripCtx{this, g});
        void* ud = ctx.get();
        stripCtx_.push_back(std::move(ctx));
        StripUi ui;
        const int sx = x0 + i * sw, inner = sw - 6;
        auto* bg = new Fl_Box(sx, y0, inner, h0);
        bg->box(FL_FLAT_BOX);
        // Canali virtuali (basi, click): sfondo azzurrato.
        bg->color(virt ? fl_rgb_color(26, 34, 44) : fl_rgb_color(30, 30, 33));

        ui.name = new Fl_Input(sx + 4, y0 + 6, inner - 8, 26);
        ui.name->value(ch.name.c_str());
        ui.name->textsize(13);
        ui.name->textfont(FL_HELVETICA_BOLD);
        ui.name->color(fl_rgb_color(225, 225, 225));
        ui.name->textcolor(fl_rgb_color(15, 15, 15));
        ui.name->when(FL_WHEN_CHANGED);
        ui.name->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.strip(c->index).name = static_cast<Fl_Input*>(w)->value();
        }, ud);

        ui.pan = new PanKnob(sx + inner / 2 - 26, y0 + 38, 52, 52);
        ui.pan->value(ch.pan);
        ui.pan->tooltip("PAN (doppio clic = centro)");
        ui.pan->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.strip(c->index).pan = static_cast<float>(static_cast<PanKnob*>(w)->value());
            c->win->publishMixer();
        }, ud);

        ui.solo = new LitButton(sx + 6, y0 + 96, inner - 12, 28, "SOLO", fl_rgb_color(240, 200, 40));
        ui.solo->value(ch.solo);
        ui.solo->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.strip(c->index).solo = static_cast<LitButton*>(w)->value() != 0;
            c->win->publishMixer();
        }, ud);
        ui.mute = new LitButton(sx + 6, y0 + 128, inner - 12, 28, "MUTE", fl_rgb_color(230, 40, 40));
        ui.mute->value(ch.mute);
        ui.mute->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.strip(c->index).mute = static_cast<LitButton*>(w)->value() != 0;
            c->win->publishMixer();
        }, ud);

        const int fy = y0 + 166, fh = h0 - 166 - 30;
        const int meterW = std::max(14, inner / 7);
        ui.fader = new L8Fader(sx + 2, fy, inner - meterW - 4, fh);
        ui.fader->setDb(ch.faderDb);
        ui.fader->tooltip("Doppio clic = 0 dB, Shift = movimento fine");
        ui.fader->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.strip(c->index).faderDb = static_cast<L8Fader*>(w)->db();
            c->win->publishMixer();
        }, ud);
        ui.meter = new LevelMeterBank(sx + inner - meterW - 2, fy, meterW, fh);
        ui.meter->setChannels({""});
        ui.meter->setCompact(true);

        ui.db = new Fl_Box(sx, fy + fh + 4, inner, 22);
        ui.db->labelsize(12);
        ui.db->labelfont(FL_COURIER_BOLD);
        ui.global = g;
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
        ui.dbText = fmt(mixer_.strip(ui.global).faderDb);
        ui.db->label(ui.dbText.c_str());
        // Canale non udibile per effetto del SOLO di un altro: nome attenuato.
        ui.name->color(mixer_.audible(ui.global) ? fl_rgb_color(225, 225, 225) : fl_rgb_color(110, 110, 110));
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
    // Un riavvio del motore chiude prima una registrazione in corso.
    if (recording_) stopRecording("Motore audio riavviato.");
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
    {
        auto recNames = in;
        recNames.push_back("MIX L");  // Master del software, non gli ingressi MASTER dello L-8
        recNames.push_back("MIX R");
        recMeterIn_ = nIn;
        recMeters_->setChannels(recNames);
    }
    // Le scelte precedenti restano (limitate ai canali del nuovo dispositivo).
    fillChoice(toneOut_, out, toneOut_->value());
    fillChoice(latOut_, out, latOut_->value());
    fillChoice(latIn_, in, latIn_->value());
    if (toneBtn_->value()) toneBtn_->do_callback();
    // Anche con 0 ingressi: niente strisce di un dispositivo sparito.
    rebuildMixerStrips();
    rebuildMonitorStrips();
    refreshEqPanel();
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
        if (c < strips_.size() && strips_[c].global == c) strips_[c].meter->update(0, m.peak, m.rms, m.clip, dt);
        if (c < monStrips_.size() && monStrips_[c].global == c) monStrips_[c].meter->update(0, m.peak, m.rms, m.clip, dt);
        if (c < recMeterIn_) recMeters_->update(c, m.peak, m.rms, m.clip, dt);
    }
    // Canali virtuali: una lettura per meter, poi le strisce che li mostrano.
    for (unsigned v = 0; v < kVirtualChannels; ++v) {
        auto m = engine_.readVirtualMeter(v);
        const size_t g = mixer_.size() + v;
        for (size_t k = mixer_.size(); k < strips_.size(); ++k)
            if (strips_[k].global == g) strips_[k].meter->update(0, m.peak, m.rms, m.clip, dt);
        for (size_t k = mixer_.size(); k < monStrips_.size(); ++k)
            if (monStrips_[k].global == g) monStrips_[k].meter->update(0, m.peak, m.rms, m.clip, dt);
        if (btMeters_) btMeters_->update(v, m.peak, m.rms, m.clip, dt);
    }
    for (unsigned c = 0; c < meterOut_; ++c) {
        auto m = engine_.readOutputMeter(c);
        outMeters_->update(c, m.peak, m.rms, m.clip, dt);
    }
    for (unsigned side = 0; side < 2 && masterMeter_; ++side) {
        auto m = engine_.readMasterMeter(side);
        masterMeter_->update(side, m.peak, m.rms, m.clip, dt);
        if (recMeters_ && recMeterIn_ + side < recMeters_->channels())
            recMeters_->update(recMeterIn_ + side, m.peak, m.rms, m.clip, dt);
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
    for (unsigned side = 0; side < 2 && monMeter_; ++side) {
        auto m = engine_.readMonitorMeter(monSel_, side);
        monMeter_->update(side, m.peak, m.rms, m.clip, dt);
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Monitor)]) {
        for (auto& st : monStrips_) st.meter->redraw();
        monMeter_->redraw();
    }
    updateAntiLarsen();
    updateRecording();
    updateBacking();
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Equalizer)]) {
        eqGraph_->setBadge(engine_.isActive() ? "" : "MOTORE FERMO");
        if (engine_.analyzer().read(kMonitorSourceBase + eqSel_, specFrame_)) eqGraph_->setFrame(specFrame_);
    }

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
    // Le uscite monitor vengono sempre analizzate (grafico EQ, Fase 6).
    for (unsigned b = 0; b < kMonitorBuses; ++b) engine_.analyzer().setEnabled(kMonitorSourceBase + b, true);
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

// ---------------------------------------------------------------------------
// Schermata MONITOR 1-4 (Fase 5)
// ---------------------------------------------------------------------------
namespace {
constexpr int kBusPanelW = 260;

std::string dbLabel(float db) {
    char buf[16];
    if (db <= kFaderMinDb) std::snprintf(buf, sizeof buf, "-inf dB");
    else std::snprintf(buf, sizeof buf, "%+.1f dB", db);
    return buf;
}

// Nome di file sicuro per un preset.
std::string presetFileName(const std::string& name) {
    std::string out;
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        out += (std::isalnum(u) || c == '-' || c == '_' || c == ' ' || u >= 0x80) ? c : '_';
    }
    return out;
}
} // namespace

Fl_Group* MainWindow::buildMonitor(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Monitor)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    // Scelta del monitor e vista strisce/matrice.
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        static const char* labels[] = {"MONITOR 1", "MONITOR 2", "MONITOR 3", "MONITOR 4"};
        auto* bt = new LitButton(x + 10 + static_cast<int>(b) * 128, y + 8, 122, 30, labels[b], fl_rgb_color(230, 120, 30));
        bt->labelsize(13);
        bt->callback([](Fl_Widget* w, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            for (unsigned i = 0; i < kMonitorBuses; ++i)
                if (self->monSelBtn_[i] == w) self->selectMonitor(i);
        }, this);
        monSelBtn_[b] = bt;
    }
    matrixBtn_ = new LitButton(x + 10 + 4 * 128 + 20, y + 8, 120, 30, "MATRICE", fl_rgb_color(90, 160, 240));
    matrixBtn_->tooltip("Matrice di routing: tutti gli ingressi verso i 4 monitor");
    matrixBtn_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->rebuildMonitorStrips(); }, this);
    auto* eqBtn = new Fl_Button(x + 10 + 4 * 128 + 150, y + 8, 110, 30, "EQ uscita");
    eqBtn->labelsize(13);
    eqBtn->tooltip("Apre l'EQUALIZER di questo monitor");
    eqBtn->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->selectEqBus(self->monSel_);
        self->showScreen(Screen::Equalizer);
    }, this);
    auto* hint = new Fl_Box(x + 10 + 4 * 128 + 270, y + 8, std::max(0, w - (4 * 128 + 280) - kBusPanelW), 30,
                            "Mandate pre-fader: il Master e i fader del MIXER non cambiano i monitor.");
    hint->labelsize(12);
    hint->labelcolor(fl_rgb_color(170, 170, 170));
    hint->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

    monArea_ = new Fl_Scroll(x, y + 44, w - kBusPanelW, h - 44);
    monArea_->type(Fl_Scroll::HORIZONTAL);
    monArea_->end();

    // Pannello del bus a destra.
    const int px = x + w - kBusPanelW, pw = kBusPanelW - 10;
    auto* panel = new Fl_Group(px, y + 6, pw, h - 12);
    panel->box(FL_FLAT_BOX);
    panel->color(fl_rgb_color(30, 30, 33));
    int yy = y + 12;
    monName_ = new Fl_Input(px + 8, yy, pw - 16, 28);
    monName_->textfont(FL_HELVETICA_BOLD);
    monName_->textsize(15);
    monName_->color(fl_rgb_color(225, 225, 225));
    monName_->textcolor(fl_rgb_color(15, 15, 15));
    monName_->when(FL_WHEN_CHANGED);
    monName_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->mixer_.monitor(self->monSel_).name = self->monName_->value();
        if (self->matrix_) self->matrix_->redraw();
    }, this);
    yy += 36;
    monOutL_ = new Fl_Choice(px + 70, yy, pw - 80, 26, "Uscita L");
    monOutR_ = new Fl_Choice(px + 70, yy + 30, pw - 80, 26, "Uscita R");
    monOutL_->labelsize(12);
    monOutR_->labelsize(12);
    auto outCb = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& m = self->mixer_.monitor(self->monSel_);
        m.outLeft = self->monOutL_->value() - 1; // voce 0 = nessuna
        m.outRight = self->monOutR_->value() - 1;
        self->publishMonitors();
    };
    monOutL_->callback(outCb, this);
    monOutR_->callback(outCb, this);
    yy += 64;
    monMono_ = new LitButton(px + 8, yy, (pw - 24) / 2, 28, "MONO", fl_rgb_color(90, 160, 240));
    monMono_->tooltip("Mix mono: stesso segnale su L e R, pan ignorato");
    monMute_ = new LitButton(px + 16 + (pw - 24) / 2, yy, (pw - 24) / 2, 28, "MUTE", fl_rgb_color(230, 40, 40));
    auto flagCb = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& m = self->mixer_.monitor(self->monSel_);
        m.mono = self->monMono_->value() != 0;
        m.mute = self->monMute_->value() != 0;
        self->publishMonitors();
    };
    monMono_->callback(flagCb, this);
    monMute_->callback(flagCb, this);
    yy += 36;
    monWarn_ = new Fl_Box(px + 6, yy, pw - 12, 48);
    monWarn_->labelsize(12);
    monWarn_->labelcolor(fl_rgb_color(255, 90, 70));
    monWarn_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    yy += 52;
    // Preset del bus (Profiles/Monitor/*.json).
    monPreset_ = new Fl_Choice(px + 8, yy, pw - 16, 26);
    monPreset_->tooltip("Preset salvati in Profiles/Monitor");
    yy += 30;
    auto* load = new Fl_Button(px + 8, yy, (pw - 24) / 2, 26, "Carica");
    auto* save = new Fl_Button(px + 16 + (pw - 24) / 2, yy, (pw - 24) / 2, 26, "Salva preset");
    load->labelsize(12);
    save->labelsize(12);
    load->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int i = self->monPreset_->value();
        if (i < 0 || static_cast<size_t>(i) >= self->monPresetFiles_.size()) return;
        std::ifstream in(self->monPresetFiles_[static_cast<size_t>(i)], std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        std::string err;
        if (!in || !self->mixer_.monitorFromJson(self->monSel_, ss.str(), err)) {
            self->setStatus("Preset non caricato: " + (err.empty() ? std::string("file illeggibile") : err));
            return;
        }
        self->mixer_.fitOutputs(self->meterOut_);
        self->rebuildMonitorStrips();
        self->publishMonitors();
        self->setStatus("Preset caricato in " + self->mixer_.monitor(self->monSel_).name);
    }, this);
    save->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const char* name = fl_input("Nome del preset:", self->mixer_.monitor(self->monSel_).name.c_str());
        if (!name || !*name) return;
        const auto dir = self->paths_.profiles / "Monitor";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        const auto file = dir / (presetFileName(name) + ".json");
        const auto tmp = dir / (presetFileName(name) + ".json.tmp");
        bool ok = false;
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << self->mixer_.monitorToJson(self->monSel_);
            out.flush();
            ok = static_cast<bool>(out);
        }
        if (ok) std::filesystem::rename(tmp, file, ec);
        if (!ok || ec) {
            std::filesystem::remove(tmp, ec);
            self->setStatus("Preset non salvato in " + dir.string());
            return;
        }
        self->refreshMonitorPresets();
        self->setStatus("Preset salvato: " + file.string());
    }, this);
    yy += 36;
    const int fy = yy, fh = y + h - 12 - fy - 34;
    monFader_ = new L8Fader(px + 10, fy, 110, fh);
    monFader_->tooltip("Volume generale del monitor");
    monFader_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->mixer_.monitor(self->monSel_).faderDb = self->monFader_->db();
        self->publishMonitors();
    }, this);
    monMeter_ = new LevelMeterBank(px + 125, fy, pw - 130, fh);
    monMeter_->setChannels({"L", "R"});
    monDb_ = new Fl_Box(px + 10, fy + fh + 4, 110, 22);
    monDb_->labelsize(13);
    monDb_->labelfont(FL_COURIER_BOLD);
    panel->end();
    panel->resizable(monFader_);

    g->resizable(monArea_);
    g->end();
    monSelBtn_[0]->value(1);
    return g;
}

void MainWindow::selectMonitor(unsigned bus) {
    monSel_ = std::min(bus, kMonitorBuses - 1);
    for (unsigned i = 0; i < kMonitorBuses; ++i) monSelBtn_[i]->value(i == monSel_);
    rebuildMonitorStrips();
}

void MainWindow::refreshMonitorPresets() {
    monPresetFiles_.clear();
    std::vector<std::string> names;
    std::error_code ec;
    const auto dir = paths_.profiles / "Monitor";
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".json") continue;
        monPresetFiles_.push_back(it->path().string());
    }
    std::sort(monPresetFiles_.begin(), monPresetFiles_.end());
    for (const auto& f : monPresetFiles_) names.push_back(std::filesystem::path(f).stem().string());
    if (names.empty()) {
        monPreset_->clear();
        monPreset_->add("(nessun preset)");
        monPreset_->value(0);
        monPresetFiles_.clear();
        return;
    }
    fillChoice(monPreset_, names, 0);
}

void MainWindow::rebuildMonitorStrips() {
    auto& bus = mixer_.monitor(monSel_);
    monArea_->scroll_to(0, 0);
    monArea_->clear();
    monStrips_.clear();
    monCtx_.clear();
    matrix_ = nullptr;
    const auto rows = visibleStrips();
    const int n = static_cast<int>(rows.size());
    monArea_->type(matrixBtn_->value() ? Fl_Scroll::VERTICAL : Fl_Scroll::HORIZONTAL);
    monArea_->begin();
    if (matrixBtn_->value()) {
        // Su finestre basse la matrice supera l'area e monArea_ (Fl_Scroll) la fa scorrere.
        const int avail = monArea_->h() - 34;
        const int mh = std::max(avail, RoutingMatrix::minHeight(n));
        matrix_ = new RoutingMatrix(monArea_->x() + 10, monArea_->y() + 4,
                                    monArea_->w() - 20 - (mh > avail ? Fl::scrollbar_size() : 0), mh);
        matrix_->setModel(&mixer_);
        matrix_->setRows(visibleStrips());
        matrix_->setHighlight(static_cast<int>(monSel_));
        matrix_->tooltip("Trascina o usa la rotella per il livello, doppio clic = 0 dB / spento, clic destro = MUTE");
        matrix_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->publishMonitors(); }, this);
        auto* help = new Fl_Box(monArea_->x() + 10, monArea_->y() + 4 + mh + 2, monArea_->w() - 20, 24,
                                "Trascina o rotella: livello  |  doppio clic: 0 dB / spento  |  clic destro: MUTE  |  Shift: fine");
        help->labelsize(12);
        help->labelcolor(fl_rgb_color(170, 170, 170));
        help->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    } else {
        const int sw = std::clamp(n ? (monArea_->w() - 20) / n : kStripMaxW, kStripMinW, kStripMaxW);
        const bool overflow = n * sw + 20 > monArea_->w();
        const int x0 = monArea_->x() + 10, y0 = monArea_->y() + 4;
        const int h0 = monArea_->h() - 10 - (overflow ? Fl::scrollbar_size() + 2 : 0);
        for (int i = 0; i < n; ++i) {
            const size_t g = rows[static_cast<size_t>(i)];
            const auto& sd = mixer_.monitorSend(monSel_, g);
            auto ctx = std::make_unique<StripCtx>(StripCtx{this, g});
            void* ud = ctx.get();
            monCtx_.push_back(std::move(ctx));
            MonStripUi ui;
            const int sx = x0 + i * sw, inner = sw - 6;
            auto* bg = new Fl_Box(sx, y0, inner, h0);
            bg->box(FL_FLAT_BOX);
            bg->color(fl_rgb_color(30, 30, 33));
            auto* name = new Fl_Box(sx + 4, y0 + 6, inner - 8, 26);
            name->copy_label(mixer_.strip(g).name.c_str());
            name->box(FL_FLAT_BOX);
            name->color(g >= mixer_.size() ? fl_rgb_color(150, 205, 240) : fl_rgb_color(225, 225, 225));
            name->labelcolor(fl_rgb_color(15, 15, 15));
            name->labelfont(FL_HELVETICA_BOLD);
            name->labelsize(13);
            name->align(FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

            ui.pan = new PanKnob(sx + inner / 2 - 26, y0 + 38, 52, 52);
            ui.pan->value(sd.pan);
            ui.pan->tooltip(bus.mono ? "PAN (ignorato: monitor mono)" : "PAN (doppio clic = centro)");
            ui.pan->callback([](Fl_Widget* w, void* d) {
                auto* c = static_cast<StripCtx*>(d);
                c->win->mixer_.monitorSend(c->win->monSel_, c->index).pan = static_cast<float>(static_cast<PanKnob*>(w)->value());
                c->win->publishMonitors();
            }, ud);
            ui.solo = new LitButton(sx + 6, y0 + 96, inner - 12, 28, "SOLO", fl_rgb_color(240, 200, 40));
            ui.solo->value(sd.solo);
            ui.solo->tooltip("Solo all'interno di questo monitor");
            ui.solo->callback([](Fl_Widget* w, void* d) {
                auto* c = static_cast<StripCtx*>(d);
                c->win->mixer_.monitorSend(c->win->monSel_, c->index).solo = static_cast<LitButton*>(w)->value() != 0;
                c->win->publishMonitors();
            }, ud);
            ui.mute = new LitButton(sx + 6, y0 + 128, inner - 12, 28, "MUTE", fl_rgb_color(230, 40, 40));
            ui.mute->value(sd.mute);
            ui.mute->callback([](Fl_Widget* w, void* d) {
                auto* c = static_cast<StripCtx*>(d);
                c->win->mixer_.monitorSend(c->win->monSel_, c->index).mute = static_cast<LitButton*>(w)->value() != 0;
                c->win->publishMonitors();
            }, ud);
            const int fy = y0 + 166, fh = h0 - 166 - 30;
            const int meterW = std::max(14, inner / 7);
            ui.fader = new L8Fader(sx + 2, fy, inner - meterW - 4, fh);
            ui.fader->setDb(sd.levelDb);
            ui.fader->tooltip("Mandata verso il monitor (doppio clic = 0 dB)");
            ui.fader->callback([](Fl_Widget* w, void* d) {
                auto* c = static_cast<StripCtx*>(d);
                c->win->mixer_.monitorSend(c->win->monSel_, c->index).levelDb = static_cast<L8Fader*>(w)->db();
                c->win->publishMonitors();
            }, ud);
            ui.meter = new LevelMeterBank(sx + inner - meterW - 2, fy, meterW, fh);
            ui.meter->setChannels({""});
            ui.meter->setCompact(true);
            ui.db = new Fl_Box(sx, fy + fh + 4, inner, 22);
            ui.db->labelsize(12);
            ui.db->labelfont(FL_COURIER_BOLD);
            ui.global = g;
            monStrips_.push_back(std::move(ui));
        }
    }
    monArea_->end();
    refreshMonitorPanel();
    publishMonitors();
    redraw();
}

void MainWindow::refreshMonitorPanel() {
    const auto& bus = mixer_.monitor(monSel_);
    monName_->value(bus.name.c_str());
    std::vector<std::string> outs = {"(nessuna)"};
    for (unsigned c = 0; c < meterOut_; ++c) outs.push_back(engine_.outputChannelName(c));
    fillChoice(monOutL_, outs, bus.outLeft + 1);
    fillChoice(monOutR_, outs, bus.outRight + 1);
    monMono_->value(bus.mono);
    monMute_->value(bus.mute);
    monFader_->setDb(bus.faderDb);
    if (monPresetFiles_.empty()) refreshMonitorPresets();
}

void MainWindow::publishMonitors() {
    engine_.setMonitors(mixer_.monitorSnapshot());
    const auto& bus = mixer_.monitor(monSel_);
    const bool solo = mixer_.monitorAnySolo(monSel_);
    for (size_t i = 0; i < monStrips_.size(); ++i) {
        auto& ui = monStrips_[i];
        if (ui.global >= mixer_.stripCount()) continue;
        const auto& sd = mixer_.monitorSend(monSel_, ui.global);
        ui.dbText = dbLabel(sd.levelDb);
        ui.db->label(ui.dbText.c_str());
        // Mandata non udibile per il SOLO di un altro ingresso: valore attenuato.
        ui.db->labelcolor(!sd.mute && (!solo || sd.solo) ? fl_rgb_color(225, 225, 225) : fl_rgb_color(110, 110, 110));
        ui.db->redraw();
    }
    monDbText_ = dbLabel(bus.faderDb);
    monDb_->label(monDbText_.c_str());
    monDb_->redraw();
    std::string warn = mixer_.monitorLoopWarning(monSel_);
    if (warn.empty() && bus.outLeft < 0 && bus.outRight < 0)
        warn = "Nessuna uscita: il monitor è calcolato (meter, EQ) ma non si sente.";
    const auto& ms = mixer_.master();
    const auto shared = [&](int o) { return o >= 0 && (o == ms.outLeft || o == ms.outRight); };
    if (warn.empty() && (shared(bus.outLeft) || shared(bus.outRight)) && !ms.mute)
        warn = "Attenzione: uscita condivisa con il Master (i segnali si sommano).";
    if (warn != monWarnText_) {
        monWarnText_ = warn;
        monWarn_->label(monWarnText_.c_str());
        monWarn_->redraw();
    }
    if (matrix_) matrix_->redraw();
    for (unsigned i = 0; i < kMonitorBuses; ++i) {
        monSelBtn_[i]->copy_label(mixer_.monitor(i).name.c_str());
        eqSelBtn_[i]->copy_label(mixer_.monitor(i).name.c_str());
    }
}

// ---------------------------------------------------------------------------
// Schermata EQUALIZER (Fase 5: EQ parametrico; Fase 6: anti-Larsen)
// ---------------------------------------------------------------------------
Fl_Group* MainWindow::buildEqualizer(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Equalizer)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        auto* bt = new LitButton(x + 10 + static_cast<int>(b) * 128, y + 8, 122, 30, "", fl_rgb_color(230, 120, 30));
        bt->labelsize(13);
        bt->callback([](Fl_Widget* w, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            for (unsigned i = 0; i < kMonitorBuses; ++i)
                if (self->eqSelBtn_[i] == w) self->selectEqBus(i);
        }, this);
        bt->copy_label(mixer_.monitor(b).name.c_str());
        eqSelBtn_[b] = bt;
    }
    int bx = x + 10 + 4 * 128 + 20;
    eqBypass_ = new LitButton(bx, y + 8, 100, 30, "BYPASS", fl_rgb_color(240, 200, 40));
    eqBypass_->tooltip("Esclude tutto l'EQ di questa uscita");
    eqBypass_->callback([](Fl_Widget* w, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->mixer_.monitor(self->eqSel_).eq.bypass = static_cast<LitButton*>(w)->value() != 0;
        self->publishMonitors();
        self->eqGraph_->setEq(self->mixer_.monitor(self->eqSel_).eq, self->engine_.status().sampleRate);
    }, this);
    bx += 110;
    auto* reset = new Fl_Button(bx, y + 8, 110, 30, "Reset EQ");
    reset->labelsize(13);
    reset->tooltip("Riporta tutte le bande ai valori iniziali (spente)");
    reset->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (fl_choice("Azzerare l'EQ di %s?", "Annulla", "Azzera", nullptr,
                      self->mixer_.monitor(self->eqSel_).name.c_str()) != 1)
            return;
        self->mixer_.monitor(self->eqSel_).eq = EqSettings::defaults();
        self->refreshEqPanel();
        self->publishMonitors();
    }, this);
    bx += 130;
    // Anti-Larsen (Fase 6): modalità in alto, limiti e sospetti sotto il grafico.
    auto* alTitle = new Fl_Box(bx, y + 8, 110, 30, "ANTI-LARSEN");
    alTitle->labelfont(FL_HELVETICA_BOLD);
    alTitle->labelsize(13);
    alTitle->labelcolor(fl_rgb_color(255, 90, 70));
    alTitle->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    alMode_ = new Fl_Choice(bx + 106, y + 8, 120, 30);
    alMode_->add("Spento");
    alMode_->add("Assistito");
    alMode_->add("Automatico");
    alMode_->tooltip("Assistito: segnala le frequenze sospette e propone il notch.\n"
                     "Automatico: crea e approfondisce da solo i notch, entro i limiti sotto il grafico.\n"
                     "Nessun rilevamento automatico garantisce l'assenza di Larsen.");
    alMode_->value(static_cast<int>(cfg_.antiLarsen.mode));

    const int gy = y + 44, gh = std::max(200, (h - 44) * 45 / 100 - 36);
    eqGraph_ = new EqGraph(x + 10, gy, w - 20, gh);
    eqGraph_->tooltip("Trascina un punto: frequenza e guadagno. Rotella sul punto: Q. Doppio clic: ON/OFF.");
    eqGraph_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyEqFromGraph(); }, this);

    // Riga sotto il grafico: limiti, stato e fino a 4 pulsanti "applica notch".
    const int sy = gy + gh + 4;
    alSens_ = new Fl_Choice(x + 85, sy, 90, 28, "Sensibilità");
    for (const char* t : {"Bassa", "Media", "Alta"}) alSens_->add(t);
    alSens_->value(cfg_.antiLarsen.sensitivity < 0.34f ? 0 : cfg_.antiLarsen.sensitivity > 0.66f ? 2 : 1);
    alSens_->tooltip("Alta: picchi meno marcati e più brevi vengono segnalati (più falsi allarmi)");
    alMaxFilters_ = new Fl_Choice(x + 270, sy, 50, 28, "Notch auto");
    for (unsigned k = 1; k <= kEqNotches; ++k) alMaxFilters_->add(std::to_string(k).c_str());
    alMaxFilters_->value(static_cast<int>(cfg_.antiLarsen.maxAutoFilters) - 1);
    alMaxFilters_->tooltip("Numero massimo di notch che la modalità automatica può creare su un'uscita");
    alMaxCut_ = new Fl_Choice(x + 390, sy, 80, 28, "Att. max");
    alMaxCut_->tooltip("Attenuazione massima dei notch automatici");
    static const int kCuts[] = {-6, -9, -12, -15, -18, -24, -30};
    int cutSel = 2;
    for (int k = 0; k < 7; ++k) {
        alMaxCut_->add((std::to_string(kCuts[k]) + " dB").c_str());
        if (static_cast<int>(cfg_.antiLarsen.maxCutDb) == kCuts[k]) cutSel = k;
    }
    alMaxCut_->value(cutSel);
    for (Fl_Choice* c : {alSens_, alMaxFilters_, alMaxCut_}) c->labelsize(12);
    for (Fl_Choice* c : {alMode_, alSens_, alMaxFilters_, alMaxCut_})
        c->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyAntiLarsenControls(); }, this);
    auto* clearAuto = new Fl_Button(x + 480, sy, 110, 28, "Togli auto");
    clearAuto->labelsize(12);
    clearAuto->tooltip("Spegne i notch creati dalla modalità automatica su questa uscita");
    clearAuto->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->fbAuto_[self->eqSel_].clear(self->mixer_.monitor(self->eqSel_).eq);
        self->refreshEqPanel();
        self->publishMonitors();
    }, this);
    alInfo_ = new Fl_Box(x + 600, sy, 190, 28);
    alInfo_->labelsize(12);
    alInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    for (unsigned k = 0; k < kSuspectButtons; ++k) {
        // Solo i pulsanti che stanno nella larghezza della finestra.
        const int bxk = x + 795 + static_cast<int>(k) * 236;
        auto* b = new Fl_Button(bxk, sy, 230, 28);
        b->labelsize(12);
        b->color(fl_rgb_color(120, 30, 28));
        b->labelcolor(FL_WHITE);
        b->tooltip("Applica un notch su questa frequenza (stessa frequenza: lo approfondisce di 3 dB)");
        auto ctx = std::make_unique<StripCtx>(StripCtx{this, k});
        b->callback([](Fl_Widget*, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            auto* self = c->win;
            const float hz = self->alApplyHz_[c->index];
            auto& eq = self->mixer_.monitor(self->eqSel_).eq;
            const int band = applyFeedbackNotch(eq, hz, kSuggestedNotchCutDb, kSuggestedNotchQ, -3.0f, -30.0f);
            char t[96];
            if (band < 0) std::snprintf(t, sizeof t, "Nessun notch libero su %s", self->mixer_.monitor(self->eqSel_).name.c_str());
            else std::snprintf(t, sizeof t, "Notch %u a %.0f Hz, %.1f dB", band - kEqBandFirstNotch + 1, hz, eq.bands[static_cast<size_t>(band)].gainDb);
            self->setStatus(t);
            self->refreshEqPanel();
            self->publishMonitors();
        }, ctx.get());
        eqCtx_.push_back(std::move(ctx));
        b->hide();
        alApply_[k] = b;
        alFits_[k] = bxk + 230 <= x + w - 10;
    }

    // Tabella delle bande in due colonne di 10 righe.
    const int ty = sy + 34;
    const int colW = (w - 30) / 2;
    const int rowH = std::clamp((y + h - ty - 30) / 10, 22, 34);
    for (int col = 0; col < 2; ++col) {
        const int cx = x + 10 + col * (colW + 10);
        static const char* heads[] = {"ON", "Banda", "Freq (Hz)", "Guadagno (dB)", "Q"};
        const int hx[] = {0, 64, 200, 320, 450};
        for (int k = 0; k < 5; ++k) {
            auto* hb = new Fl_Box(cx + hx[k], ty, 120, 20, heads[k]);
            hb->labelsize(12);
            hb->labelfont(FL_HELVETICA_BOLD);
            hb->labelcolor(fl_rgb_color(240, 130, 30));
            hb->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        }
    }
    for (unsigned i = 0; i < kEqBands; ++i) {
        const int col = i < 10 ? 0 : 1;
        const int row = static_cast<int>(i % 10);
        const int cx = x + 10 + col * (colW + 10), ry = ty + 22 + row * rowH;
        auto ctx = std::make_unique<StripCtx>(StripCtx{this, i});
        void* ud = ctx.get();
        eqCtx_.push_back(std::move(ctx));
        auto& r = eqRows_[i];
        const auto def = EqSettings::defaults().bands[i];
        r.on = new LitButton(cx, ry, 56, rowH - 4, "ON", def.type == EqType::Notch ? fl_rgb_color(240, 70, 60)
                                                                                     : fl_rgb_color(90, 190, 255));
        auto* lab = new Fl_Box(cx + 64, ry, 130, rowH - 4);
        std::string name = eqTypeName(def.type);
        if (def.type == EqType::Peak) name += " " + std::to_string(i - kEqBandFirstPeak + 1);
        if (def.type == EqType::Notch) name += " " + std::to_string(i - kEqBandFirstNotch + 1);
        lab->copy_label((std::to_string(i + 1) + ". " + name).c_str());
        lab->labelsize(13);
        lab->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        r.freq = new Fl_Value_Input(cx + 200, ry, 110, rowH - 4);
        r.freq->range(20, 20000);
        r.freq->step(1);
        r.gain = new Fl_Value_Input(cx + 320, ry, 120, rowH - 4);
        r.gain->range(def.type == EqType::Notch ? -60 : -24, def.type == EqType::Notch ? 0 : 24);
        r.gain->step(0.1);
        r.q = new Fl_Value_Input(cx + 450, ry, 90, rowH - 4);
        r.q->range(0.1, 40);
        r.q->step(0.01);
        if (def.type == EqType::HighPass || def.type == EqType::LowPass) r.gain->deactivate();
        for (Fl_Value_Input* v : {r.freq, r.gain, r.q}) {
            v->textsize(13);
            v->when(FL_WHEN_CHANGED);
            v->tooltip("Trascina a sinistra/destra o scrivi il valore");
        }
        auto cb = [](Fl_Widget*, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            auto* self = c->win;
            auto& row = self->eqRows_[c->index];
            auto& eq = self->mixer_.monitor(self->eqSel_).eq;
            auto& band = eq.bands[c->index];
            band.enabled = row.on->value() != 0;
            band.freq = static_cast<float>(row.freq->value());
            band.gainDb = static_cast<float>(row.gain->value());
            band.q = static_cast<float>(row.q->value());
            sanitizeEq(eq);
            self->publishMonitors();
            self->eqGraph_->setEq(eq, self->engine_.status().sampleRate);
        };
        r.on->callback(cb, ud);
        r.freq->callback(cb, ud);
        r.gain->callback(cb, ud);
        r.q->callback(cb, ud);
    }
    g->resizable(eqGraph_);
    g->end();
    return g;
}

void MainWindow::selectEqBus(unsigned bus) {
    eqSel_ = std::min(bus, kMonitorBuses - 1);
    refreshEqPanel();
}

void MainWindow::refreshEqPanel() {
    const auto& eq = mixer_.monitor(eqSel_).eq;
    for (unsigned i = 0; i < kMonitorBuses; ++i) eqSelBtn_[i]->value(i == eqSel_);
    eqBypass_->value(eq.bypass);
    for (unsigned i = 0; i < kEqBands; ++i) {
        auto& r = eqRows_[i];
        r.on->value(eq.bands[i].enabled);
        r.freq->value(eq.bands[i].freq);
        r.gain->value(eq.bands[i].gainDb);
        r.q->value(eq.bands[i].q);
    }
    eqGraph_->setEq(eq, engine_.status().sampleRate);
    eqGraph_->setTitle(mixer_.monitor(eqSel_).name + "  (spettro dell'uscita)");
    eqGraph_->clearFrame();
    eqGraph_->setAutoBands(fbAuto_[eqSel_].ownedBands());
    refreshSuspectButtons();
    for (unsigned i = 0; i < kMonitorBuses; ++i) eqSelBtn_[i]->redraw();
}

void MainWindow::applyEqFromGraph() {
    // Il grafico ha già applicato e corretto la modifica: copia nel modello e nella tabella.
    auto& eq = mixer_.monitor(eqSel_).eq;
    eq = eqGraph_->eq();
    const int i = eqGraph_->editedBand();
    if (i >= 0) {
        auto& r = eqRows_[static_cast<size_t>(i)];
        const auto& b = eq.bands[static_cast<size_t>(i)];
        r.on->value(b.enabled);
        r.freq->value(b.freq);
        r.gain->value(b.gainDb);
        r.q->value(b.q);
    }
    publishMonitors();
}

void MainWindow::applyAntiLarsenControls() {
    auto& al = cfg_.antiLarsen;
    al.mode = static_cast<AntiLarsenMode>(std::clamp(alMode_->value(), 0, 2));
    static const float kSens[] = {0.15f, 0.5f, 0.85f};
    al.sensitivity = kSens[std::clamp(alSens_->value(), 0, 2)];
    al.maxAutoFilters = static_cast<unsigned>(std::max(0, alMaxFilters_->value()) + 1);
    static const float kCuts[] = {-6, -9, -12, -15, -18, -24, -30};
    al.maxCutDb = kCuts[std::clamp(alMaxCut_->value(), 0, 6)];
    for (auto& d : fbDetect_) d.setSensitivity(al.sensitivity);
    if (al.mode == AntiLarsenMode::Off) {
        for (auto& d : fbDetect_) d.reset();
        for (auto& s : fbSuspects_) s.clear();
    }
    std::string err;
    if (!saveConfig(paths_.userConfig, cfg_, err)) setStatus("Impostazioni anti-Larsen non salvate: " + err);
    refreshSuspectButtons();
}

// Thread GUI, a ogni tick: analizza lo spettro delle 4 uscite monitor.
void MainWindow::updateAntiLarsen() {
    const auto& al = cfg_.antiLarsen;
    if (al.mode == AntiLarsenMode::Off) return;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - fbStart_).count();
    bool eqChanged = false;
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        if (!engine_.analyzer().read(kMonitorSourceBase + b, specFrame_) || specFrame_.serial == fbSerial_[b]) continue;
        fbSerial_[b] = specFrame_.serial;
        fbDetect_[b].setSensitivity(al.sensitivity);
        fbDetect_[b].update(specFrame_.avgDb.data(), static_cast<unsigned>(specFrame_.avgDb.size()), specFrame_.fftSize,
                            specFrame_.sampleRate, now);
        fbSuspects_[b] = fbDetect_[b].suspects();
        auto& eq = mixer_.monitor(b).eq;
        if (fbAuto_[b].step(eq, fbSuspects_[b], al, now)) {
            eqChanged = true;
            if (b == eqSel_) refreshEqPanel();
        }
        // Barra di stato: una volta per ogni nuova frequenza.
        if (!fbSuspects_[b].empty() && std::fabs(fbSuspects_[b][0].hz - fbAnnounced_[b]) > fbAnnounced_[b] * 0.03f) {
            fbAnnounced_[b] = fbSuspects_[b][0].hz;
            char t[128];
            std::snprintf(t, sizeof t, "%s: possibile Larsen a %.0f Hz%s", mixer_.monitor(b).name.c_str(),
                          fbSuspects_[b][0].hz, al.mode == AntiLarsenMode::Auto ? " (notch automatico)" : "");
            setStatus(t);
        } else if (fbSuspects_[b].empty()) {
            fbAnnounced_[b] = 0;
        }
    }
    if (eqChanged) publishMonitors();
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        // Selettore dell'uscita in rosso se ci sono sospetti.
        const Fl_Color c = fbSuspects_[b].empty() ? fl_rgb_color(230, 120, 30) : fl_rgb_color(255, 40, 30);
        if (eqSelBtn_[b]->selection_color() != c) {
            eqSelBtn_[b]->selection_color(c);
            eqSelBtn_[b]->labelcolor(fbSuspects_[b].empty() ? FL_FOREGROUND_COLOR : fl_rgb_color(255, 90, 70));
            eqSelBtn_[b]->redraw();
        }
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Equalizer)]) refreshSuspectButtons();
}

void MainWindow::refreshSuspectButtons() {
    if (!alInfo_) return;
    const auto& al = cfg_.antiLarsen;
    const auto& sus = fbSuspects_[eqSel_];
    std::string info;
    if (al.mode == AntiLarsenMode::Off) info = "Anti-Larsen spento";
    else if (sus.empty()) info = "Nessuna frequenza sospetta";
    else info = "Possibile Larsen (" + std::to_string(sus.size()) + "):";
    if (info != alInfoText_) {
        alInfoText_ = info;
        alInfo_->label(alInfoText_.c_str());
        alInfo_->labelcolor(sus.empty() || al.mode == AntiLarsenMode::Off ? fl_rgb_color(170, 170, 170)
                                                                           : fl_rgb_color(255, 90, 70));
        alInfo_->redraw();
    }
    for (unsigned k = 0; k < kSuspectButtons; ++k) {
        auto* b = alApply_[k];
        if (al.mode == AntiLarsenMode::Off || k >= sus.size() || !alFits_[k]) {
            if (b->visible()) b->hide();
            continue;
        }
        char t[96];
        std::snprintf(t, sizeof t, "%.0f Hz  +%.0f dB  %.0f s  -> NOTCH", sus[k].hz, sus[k].prominenceDb, sus[k].ageSec);
        if (alApplyText_[k] != t) {
            alApplyText_[k] = t;
            b->label(alApplyText_[k].c_str());
            b->redraw();
        }
        alApplyHz_[k] = sus[k].hz;
        if (!b->visible()) b->show();
    }
    eqGraph_->setSuspects(al.mode == AntiLarsenMode::Off ? std::vector<FeedbackCandidate>{} : sus);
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

// ---------------------------------------------------------------------------
// Schermata RECORDING (Fase 7)
// ---------------------------------------------------------------------------
namespace {
constexpr SampleFormat kRecFormats[] = {SampleFormat::Pcm16, SampleFormat::Pcm24, SampleFormat::Pcm32,
                                        SampleFormat::Float32};

std::string hms(double sec) {
    const auto t = static_cast<long long>(std::max(0.0, sec));
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02lld:%02lld:%02lld", t / 3600, (t / 60) % 60, t % 60);
    return buf;
}

std::string sizeText(double bytes) {
    char buf[32];
    if (bytes >= 1e9) std::snprintf(buf, sizeof buf, "%.1f GB", bytes / 1e9);
    else std::snprintf(buf, sizeof buf, "%.0f MB", bytes / 1e6);
    return buf;
}

// Copia un file se esiste; errori raccolti in 'warn'.
void copyIfExists(const std::filesystem::path& from, const std::filesystem::path& to, std::string& warn) {
    std::error_code ec;
    if (!std::filesystem::exists(from, ec)) return;
    std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) warn += " " + from.filename().string() + " non copiato (" + ec.message() + ").";
}
} // namespace

Fl_Group* MainWindow::buildRecording(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Recording)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    recRoot_ = paths_.recordings;

    const int lx = x + 30;
    sectionTitle(lx, y + 12, 600, "TRASPORTO");
    recBtn_ = new LitButton(lx, y + 42, 130, 56, "@circle  REC", fl_rgb_color(225, 40, 40));
    recBtn_->labelsize(18);
    recBtn_->tooltip("Avvia la registrazione di tutte le tracce scelte, sincronizzate sullo stesso campione");
    recBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (self->recording_) self->recBtn_->value(1);  // già in corso: si ferma con STOP
        else self->startRecording();
    }, this);
    recPause_ = new LitButton(lx + 140, y + 42, 110, 56, "@||  PAUSA", fl_rgb_color(240, 200, 40));
    recPause_->labelsize(16);
    recPause_->tooltip("Sospende tutte le tracce insieme; alla ripresa continuano negli stessi file");
    recPause_->callback([](Fl_Widget* wd, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (!self->recording_) {
            static_cast<LitButton*>(wd)->value(0);
            return;
        }
        self->engine_.recorder().setPaused(static_cast<LitButton*>(wd)->value() != 0);
    }, this);
    recStop_ = new Fl_Button(lx + 260, y + 42, 110, 56, "@square  STOP");
    recStop_->labelsize(16);
    recStop_->labelfont(FL_HELVETICA_BOLD);
    recStop_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->stopRecording(); }, this);
    recTime_ = new Fl_Box(lx + 380, y + 42, 220, 56, "00:00:00");
    recTime_->box(FL_FLAT_BOX);
    recTime_->color(fl_rgb_color(18, 18, 20));
    recTime_->labelcolor(fl_rgb_color(235, 235, 235));
    recTime_->labelfont(FL_COURIER_BOLD);
    recTime_->labelsize(34);

    sectionTitle(lx, y + 112, 600, "SESSIONE");
    recName_ = new Fl_Input(lx + 130, y + 142, 470, 30, "Nome");
    recName_->value(defaultSessionName().c_str());
    recName_->tooltip("Nome della cartella della sessione. Se esiste già si aggiunge _2, _3...");
    auto* newName = new Fl_Button(lx + 130, y + 176, 150, 26, "Nome con data/ora");
    newName->labelsize(12);
    newName->callback([](Fl_Widget*, void* d) {
        static_cast<MainWindow*>(d)->recName_->value(defaultSessionName().c_str());
    }, this);
    recFolder_ = new Fl_Box(lx + 130, y + 210, 470, 30);
    recFolder_->box(FL_DOWN_BOX);
    recFolder_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    recFolder_->labelsize(12);
    auto* fl = new Fl_Box(lx, y + 210, 125, 30, "Cartella");
    fl->align(FL_ALIGN_INSIDE | FL_ALIGN_RIGHT);
    recFolderBtn_ = new Fl_Button(lx + 130, y + 244, 150, 26, "Cambia cartella...");
    recFolderBtn_->labelsize(12);
    recFolderBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        Fl_Native_File_Chooser fc;
        fc.title("Cartella delle registrazioni");
        fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
        fc.directory(self->recRoot_.string().c_str());
        if (fc.show() != 0 || !fc.filename() || !*fc.filename()) return;
        self->recRoot_ = std::filesystem::path(fc.filename());
        self->cfg_.paths.recordings = self->recRoot_.string();
        std::string err;
        if (!saveConfig(self->paths_.userConfig, self->cfg_, err)) self->setStatus("Cartella non salvata: " + err);
        self->recFreeKnown_ = false;
        self->recSpaceAt_ = {};
        self->refreshRecordingControls();
    }, this);

    sectionTitle(lx, y + 284, 600, "FORMATO E TRACCE");
    recFormat_ = new Fl_Choice(lx + 130, y + 314, 200, 30, "Formato WAV");
    for (const char* t : {"16 bit PCM", "24 bit PCM", "32 bit PCM", "32 bit float"}) recFormat_->add(t);
    recFormat_->value(0);
    for (size_t i = 0; i < std::size(kRecFormats); ++i)
        if (kRecFormats[i] == cfg_.recording.format) recFormat_->value(static_cast<int>(i));
    recInputs_ = new Fl_Check_Button(lx + 130, y + 352, 470, 26, "Ingressi (una traccia mono per ingresso)");
    recMaster_ = new Fl_Check_Button(lx + 130, y + 380, 470, 26, "Mix Master del programma (stereo, dopo il fader, prima del limiter)");
    recMonitors_ = new Fl_Check_Button(lx + 130, y + 408, 470, 26, "Mix monitor 1-4 (stereo, dopo EQ e fader)");
    recBacking_ = new Fl_Check_Button(lx + 130, y + 436, 470, 26, "Basi caricate (base stereo e ogni traccia della multitraccia)");
    recClick_ = new Fl_Check_Button(lx + 130, y + 464, 470, 26, "Click (mono)");
    recInputs_->value(cfg_.recording.inputs);
    recMaster_->value(cfg_.recording.master);
    recMonitors_->value(cfg_.recording.monitors);
    recBacking_->value(cfg_.recording.backing);
    recClick_->value(cfg_.recording.click);
    auto saveRec = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& r = self->cfg_.recording;
        r.format = kRecFormats[std::clamp(self->recFormat_->value(), 0, 3)];
        r.inputs = self->recInputs_->value() != 0;
        r.master = self->recMaster_->value() != 0;
        r.monitors = self->recMonitors_->value() != 0;
        r.backing = self->recBacking_->value() != 0;
        r.click = self->recClick_->value() != 0;
        std::string err;
        if (!saveConfig(self->paths_.userConfig, self->cfg_, err)) self->setStatus("Impostazioni non salvate: " + err);
        self->refreshRecordingControls();
    };
    for (Fl_Widget* wd : std::initializer_list<Fl_Widget*>{recFormat_, recInputs_, recMaster_, recMonitors_, recBacking_, recClick_})
        wd->callback(saveRec, this);

    recInfoBox_ = new Fl_Box(lx, y + 500, 600, std::max(120, h - 510));
    recInfoBox_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP);
    recInfoBox_->labelfont(FL_COURIER);
    recInfoBox_->labelsize(13);

    const int mx = lx + 640, mw = std::max(200, w - (mx - x) - 30);
    sectionTitle(mx, y + 12, mw, "LIVELLI (INGRESSI E MIX MASTER)");
    recMeters_ = new LevelMeterBank(mx, y + 42, mw, std::max(200, h - 60));
    g->resizable(recMeters_);
    g->end();
    refreshRecordingControls();
    return g;
}

std::vector<RecordSource> MainWindow::recordingSources() const {
    std::vector<RecordSource> v;
    const auto& r = cfg_.recording;
    if (r.inputs) {
        const unsigned n = engine_.inputChannels();
        for (unsigned c = 0; c < n; ++c) {
            // Nome dato dall'utente nel MIXER, altrimenti quello del dispositivo.
            std::string name = c < mixer_.size() && !mixer_.channel(c).name.empty() ? mixer_.channel(c).name
                                                                                    : engine_.inputChannelName(c);
            v.push_back({TapKind::Input, c, 1, name});
        }
    }
    if (r.master) v.push_back({TapKind::Master, 0, 2, "Mix Master"});
    if (r.monitors)
        for (unsigned b = 0; b < kMonitorBuses; ++b) v.push_back({TapKind::Monitor, b, 2, mixer_.monitor(b).name});
    if (r.backing) {
        // Solo i lettori con file caricati: tracce già sincronizzate con gli ingressi.
        auto& bp = engine_.backing();
        if (!bp.tracks().empty()) v.push_back({TapKind::Virtual, kVirtBackingL, 2, "Base " + bp.tracks().front().name});
        for (const auto& t : engine_.multitrack().tracks())
            v.push_back({TapKind::Virtual, kVirtMultiFirst + t.firstChannel, t.channels, "Traccia " + t.name});
    }
    if (r.click && cfg_.click.enabled) v.push_back({TapKind::Virtual, kVirtClick, 1, "Click"});
    return v;
}

void MainWindow::startRecording() {
    recBtn_->value(0);
    if (recording_) return;
    if (!engine_.isActive()) {
        setStatus("Registrazione non avviata: il motore audio è fermo (SETTINGS > Avvia)");
        return;
    }
    const auto sources = recordingSources();
    if (sources.empty()) {
        setStatus("Registrazione non avviata: nessuna traccia scelta");
        return;
    }
    std::string name = sanitizeSessionName(recName_->value());
    if (name.empty()) name = defaultSessionName();
    std::string err;
    std::filesystem::path dir;
    if (!createSessionFolders(recRoot_, name, dir, err)) {
        setStatus("Registrazione non avviata: " + err);
        return;
    }
    // Configurazione e preset correnti salvati con la sessione.
    std::string warn;
    saveMixerState();
    copyIfExists(paths_.userConfig, dir / "Configurazione" / "user.json", warn);
    copyIfExists(paths_.root / "config" / "mixer.json", dir / "Configurazione" / "mixer.json", warn);
    {
        std::error_code ec;
        const auto presets = paths_.profiles / "Monitor";
        if (std::filesystem::is_directory(presets, ec)) {
            std::filesystem::create_directories(dir / "Preset" / "Monitor", ec);
            for (std::filesystem::directory_iterator it(presets, ec), end; !ec && it != end; it.increment(ec))
                if (it->path().extension() == ".json")
                    copyIfExists(it->path(), dir / "Preset" / "Monitor" / it->path().filename(), warn);
        }
    }

    const auto st = engine_.status();
    const auto fmt = cfg_.recording.format;
    if (!engine_.recorder().start(dir / "Audio", sources, st.sampleRate, fmt, err)) {
        setStatus("Registrazione non avviata: " + err);
        return;
    }
    recording_ = true;
    recSessionDir_ = dir;
    recInfo_ = SessionInfo{};
    recInfo_.name = dir.filename().string();
    recInfo_.started = localTimeIso();
    recInfo_.sampleRate = st.sampleRate;
    recInfo_.format = fmt;
    recInfo_.sources = sources;
    recInfo_.device = st.api + " | " + st.inputDevice;
    for (const auto& f : engine_.recorder().files())
        recInfo_.files.push_back((std::filesystem::path("Audio") / f.filename()).generic_string());
    if (!writeSessionInfo(dir, recInfo_, err)) warn += " " + err;
    recBtn_->value(1);
    recPause_->value(0);
    refreshRecordingControls();
    setStatus("Registrazione in corso: " + std::to_string(sources.size()) + " tracce in " + dir.string() +
              (warn.empty() ? "" : "  | Attenzione:" + warn));
}

void MainWindow::stopRecording(const char* reason) {
    if (!recording_) return;
    const auto st = engine_.recorder().stop();
    recording_ = false;
    recInfo_.stopped = localTimeIso();
    recInfo_.frames = st.frames;
    recInfo_.droppedFrames = st.droppedFrames;
    std::string err;
    const bool infoOk = writeSessionInfo(recSessionDir_, recInfo_, err);
    recBtn_->value(0);
    recPause_->value(0);
    recName_->value(defaultSessionName().c_str());
    refreshRecordingControls();
    std::string msg = st.state == Recorder::State::Error ? "Registrazione interrotta: " + st.error
                                                         : "Registrazione salvata";
    msg += " (" + hms(st.sampleRate ? static_cast<double>(st.frames) / st.sampleRate : 0.0) + ", " +
           std::to_string(st.tracks) + " file) in " + recSessionDir_.string();
    if (st.droppedFrames)
        msg += "  | ATTENZIONE: " + std::to_string(st.droppedFrames) + " campioni persi (disco troppo lento)";
    if (!infoOk) msg += "  | " + err;
    if (reason) msg = std::string(reason) + " " + msg;
    setStatus(msg);
    if (st.state == Recorder::State::Error) fl_alert("%s", msg.c_str());
}

void MainWindow::refreshRecordingControls() {
    recFolderText_ = recRoot_.string();
    recFolder_->label(recFolderText_.c_str());
    for (Fl_Widget* wd : std::initializer_list<Fl_Widget*>{recName_, recFolderBtn_, recFormat_, recInputs_, recMaster_, recMonitors_,
                                                            recBacking_, recClick_}) {
        if (recording_) wd->deactivate();
        else wd->activate();
    }
    redraw();
}

// Thread GUI, a ogni tick.
void MainWindow::updateRecording() {
    auto& rec = engine_.recorder();
    const auto st = rec.status();
    if (recording_ && st.state == Recorder::State::Error) {
        stopRecording();  // errore di scrittura: chiude i file validi fin qui e avvisa
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now >= recSpaceAt_) {
        recSpaceAt_ = now + std::chrono::seconds(1);
        // La cartella potrebbe non esistere ancora: si misura il primo genitore esistente.
        std::error_code ec;
        auto p = recRoot_;
        while (!p.empty() && !std::filesystem::exists(p, ec) && p.has_parent_path() && p.parent_path() != p)
            p = p.parent_path();
        const auto sp = std::filesystem::space(p.empty() ? std::filesystem::path(".") : p, ec);
        recFreeKnown_ = !ec;
        recFreeBytes_ = ec ? 0 : sp.available;
    }
    if (tabs_->value() != screens_[static_cast<size_t>(Screen::Recording)]) return;

    const double secs = st.sampleRate ? static_cast<double>(st.frames) / st.sampleRate : 0.0;
    const std::string t = hms(recording_ ? secs : 0.0);
    if (t != recTimeText_) {
        recTimeText_ = t;
        recTime_->label(recTimeText_.c_str());
        recTime_->redraw();
    }
    // REC lampeggia in pausa.
    if (recording_ && st.state == Recorder::State::Paused) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        recBtn_->value((ms / 500) % 2 == 0);
    } else {
        recBtn_->value(recording_);
    }
    recBtn_->redraw();

    // Riepilogo: tracce, occupazione, autonomia del disco.
    const auto sources = recording_ ? recInfo_.sources : recordingSources();
    unsigned channels = 0;
    for (const auto& s : sources) channels += s.channels;
    const unsigned rate = engine_.isActive() ? engine_.status().sampleRate : cfg_.audio.sampleRate;
    const double bytesPerSec = static_cast<double>(channels) * rate * sampleFormatBits(cfg_.recording.format) / 8.0;
    std::string text;
    text += "Stato        : ";
    text += !recording_ ? (engine_.isActive() ? "pronto" : "motore audio fermo")
            : st.state == Recorder::State::Paused ? "IN PAUSA"
                                                  : "IN REGISTRAZIONE";
    text += "\nTracce       : " + std::to_string(sources.size()) + " file, " + std::to_string(channels) + " canali";
    char buf[160];
    std::snprintf(buf, sizeof buf, "\nOccupazione  : %.1f MB al minuto (%u Hz)", bytesPerSec * 60.0 / 1e6, rate);
    text += buf;
    if (recFreeKnown_) {
        text += "\nSpazio libero: " + sizeText(static_cast<double>(recFreeBytes_));
        if (bytesPerSec > 0) text += "  (circa " + hms(static_cast<double>(recFreeBytes_) / bytesPerSec) + " di registrazione)";
        if (recFreeBytes_ < 2e9) text += "\n               ATTENZIONE: meno di 2 GB liberi";
    } else {
        text += "\nSpazio libero: non disponibile";
    }
    if (recording_) {
        text += "\nScritti      : " + sizeText(static_cast<double>(st.bytesWritten));
        text += "\nCampioni persi: " + std::to_string(st.droppedFrames) +
                (st.droppedFrames ? "  (disco troppo lento: tracce comunque allineate)" : "");
        text += "\nSessione     : " + recSessionDir_.string();
    } else {
        text += "\nLe tracce partono, vanno in pausa e si fermano sullo stesso campione.";
        text += "\nOgni sessione: Audio/ (WAV), Preset/, Configurazione/, InfoSessione.json";
    }
    if (text != recInfoText_) {
        recInfoText_ = text;
        recInfoBox_->label(recInfoText_.c_str());
        recInfoBox_->redraw();
    }
    recMeters_->redraw();
}

// ---------------------------------------------------------------------------
// Schermata BACKING TRACK (Fase 8)
// ---------------------------------------------------------------------------
namespace {
std::string clockText(double sec) {
    const double s = std::max(0.0, sec);
    const auto t = static_cast<long long>(s);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02lld:%02lld.%d", t / 60, t % 60, static_cast<int>((s - static_cast<double>(t)) * 10));
    return buf;
}
} // namespace

std::vector<size_t> MainWindow::visibleStrips() const {
    std::vector<size_t> v;
    for (size_t i = 0; i < mixer_.size(); ++i) v.push_back(i);
    const size_t base = mixer_.size();
    v.push_back(base + kVirtBackingL);
    v.push_back(base + kVirtBackingR);
    // Tracce della multitraccia: solo i canali in uso.
    unsigned used = 0;
    for (const auto& t : engine_.multitrack().tracks()) used = std::max(used, t.firstChannel + t.channels);
    for (unsigned k = 0; k < used; ++k) v.push_back(base + kVirtMultiFirst + k);
    v.push_back(base + kVirtClick);
    return v;
}

Fl_Group* MainWindow::buildBacking(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::BackingTrack)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    bt_[0].player = &engine_.backing();
    bt_[1].player = &engine_.multitrack();
    btLastDir_ = paths_.root.string();

    const int rw = 300;                       // colonna destra: click e meter
    const int lw = w - rw - 30;
    const int ph = (h - 16) / 2;
    buildPlayerPanel(0, x + 10, y + 6, lw, ph);
    buildPlayerPanel(1, x + 10, y + 10 + ph, lw, ph);

    // --- Click -------------------------------------------------------------
    const int cx = x + w - rw - 10;
    sectionTitle(cx, y + 6, rw, "CLICK");
    const auto& ck = cfg_.click;
    ckOn_ = new LitButton(cx, y + 36, 90, 34, "CLICK", fl_rgb_color(90, 200, 120));
    ckOn_->value(ck.enabled);
    ckOn_->tooltip("Accende il click (canale CLICK del mixer: di norma solo nei monitor)");
    ckFollow_ = new LitButton(cx + 98, y + 36, 200, 34, "SEGUE LA BASE", fl_rgb_color(110, 170, 240));
    ckFollow_->value(ck.followPlayer);
    ckFollow_->tooltip("Battiti agganciati alla posizione della base (anche dopo spostamenti e loop).\n"
                       "Spento: il click gira da solo dal momento in cui lo accendi.");
    ckBpm_ = new Fl_Value_Input(cx + 70, y + 80, 80, 30, "BPM");
    ckBpm_->range(30, 300);
    ckBpm_->step(0.5);
    ckBpm_->value(ck.bpm);
    ckBpm_->textsize(16);
    auto* tap = new Fl_Button(cx + 160, y + 80, 70, 30, "TAP");
    tap->tooltip("Batti a tempo (almeno 2 volte) per impostare i BPM");
    tap->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        auto& t = self->ckTaps_;
        if (!t.empty() && now - t.back() > 2.0) t.clear();  // pausa lunga: si ricomincia
        t.push_back(now);
        if (t.size() > 8) t.erase(t.begin());
        if (t.size() >= 2) {
            const double bpm = 60.0 * static_cast<double>(t.size() - 1) / (t.back() - t.front());
            self->ckBpm_->value(std::clamp(std::round(bpm * 2) / 2, 30.0, 300.0));
            self->applyClickControls();
        }
    }, this);
    ckMeter_ = new Fl_Choice(cx + 70, y + 118, 80, 30, "Metrica");
    for (unsigned k = 1; k <= 12; ++k) ckMeter_->add(menuText(std::to_string(k) + "/4").c_str());
    ckMeter_->value(static_cast<int>(std::clamp(ck.beatsPerBar, 1u, 12u)) - 1);
    ckAccent_ = new LitButton(cx + 160, y + 118, 138, 30, "ACCENTO 1°", fl_rgb_color(240, 200, 40));
    ckAccent_->value(ck.accent);
    ckLevel_ = new Fl_Value_Input(cx + 70, y + 156, 80, 30, "Volume");
    ckLevel_->range(-40, 0);
    ckLevel_->step(1);
    ckLevel_->value(ck.levelDb);
    ckLevel_->tooltip("Livello del click in dBFS (poi fader e mandate del canale CLICK)");
    auto* db = new Fl_Box(cx + 152, y + 156, 30, 30, "dB");
    db->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    ckOffset_ = new Fl_Value_Input(cx + 70, y + 194, 80, 30, "Offset");
    ckOffset_->range(0, 10);
    ckOffset_->step(0.001);
    ckOffset_->value(ck.offsetSec);
    ckOffset_->tooltip("Posizione del primo battito nella base, in secondi");
    auto* s = new Fl_Box(cx + 152, y + 194, 30, 30, "s");
    s->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    for (Fl_Widget* wd : std::initializer_list<Fl_Widget*>{ckOn_, ckFollow_, ckBpm_, ckMeter_, ckAccent_, ckLevel_, ckOffset_})
        wd->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyClickControls(); }, this);
    for (size_t k = 0; k < ckBeat_.size(); ++k) {
        auto* b = new Fl_Box(cx + static_cast<int>(k) * 25, y + 234, 22, 22);
        b->box(FL_FLAT_BOX);
        b->color(fl_rgb_color(45, 46, 50));
        ckBeat_[k] = b;
    }

    sectionTitle(cx, y + 266, rw, "LIVELLI");
    btMeters_ = new LevelMeterBank(cx, y + 294, rw, std::max(150, h - 294 - 70));
    std::vector<std::string> names;
    for (unsigned v = 0; v < kVirtualChannels; ++v) {
        std::string n = virtualChannelDefaultName(v);
        if (v >= kVirtMultiFirst && v < kVirtClick) n = "T" + std::to_string(v - kVirtMultiFirst + 1);
        if (v == kVirtBackingL) n = "B L";
        if (v == kVirtBackingR) n = "B R";
        if (v == kVirtClick) n = "CLK";
        names.push_back(n);
    }
    btMeters_->setChannels(names);
    auto* note = new Fl_Box(cx, y + h - 66, rw, 60,
                            "Volumi, pan e invio ai monitor: canali BASE L/R,\n"
                            "TRACCIA 1-8 e CLICK in MIXER e MONITOR 1-4.\n"
                            "Il click parte in MUTE nel Master.");
    note->labelsize(12);
    note->labelcolor(fl_rgb_color(170, 170, 170));
    note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP);
    g->resizable(nullptr);
    g->end();
    applyClickControls();
    refreshPlayerPanel(0);
    refreshPlayerPanel(1);
    return g;
}

void MainWindow::buildPlayerPanel(unsigned k, int x, int y, int w, int h) {
    auto& ui = bt_[k];
    const bool multi = k == 1;
    sectionTitle(x, y, 220, multi ? "MULTITRACCIA" : "BASE STEREO");
    auto* load = new Fl_Button(x + 230, y, 150, 28, multi ? "Carica tracce..." : "Carica base...");
    load->tooltip(multi ? "Più file (WAV, AIFF, FLAC, MP3, OGG) che partono insieme; fino a 8 canali"
                        : "Un file WAV, AIFF, FLAC, MP3 o OGG (mono o stereo)");
    auto* unload = new Fl_Button(x + 386, y, 80, 28, "Togli");
    ui.file = new Fl_Box(x + 476, y, w - 476, 28);
    ui.file->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    ui.file->labelsize(13);
    const int extra = multi ? 44 : 0;
    const int wh = std::max(60, h - 34 - 48 - extra - 8);
    ui.wave = new WaveformView(x, y + 34, w, wh);
    ui.wave->tooltip("Clic: sposta la riproduzione");
    const int ty = y + 34 + wh + 6;
    auto* restart = new Fl_Button(x, ty, 56, 40, "@|<");
    restart->tooltip("Torna al punto di inizio");
    ui.play = new LitButton(x + 62, ty, 110, 40, "@>  PLAY", fl_rgb_color(70, 190, 90));
    ui.play->labelsize(15);
    ui.play->tooltip("PLAY / PAUSA");
    auto* stop = new Fl_Button(x + 178, ty, 90, 40, "@square  STOP");
    stop->labelfont(FL_HELVETICA_BOLD);
    ui.time = new Fl_Box(x + 276, ty, 300, 40);
    ui.time->box(FL_FLAT_BOX);
    ui.time->color(fl_rgb_color(18, 18, 20));
    ui.time->labelfont(FL_COURIER_BOLD);
    ui.time->labelsize(16);
    ui.time->labelcolor(fl_rgb_color(235, 235, 235));
    ui.loop = new LitButton(x + 584, ty, 80, 40, "LOOP", fl_rgb_color(110, 170, 240));
    ui.start = new Fl_Value_Input(x + 724, ty + 6, 80, 28, "Inizio");
    auto* setStart = new Fl_Button(x + 806, ty + 6, 42, 28, "qui");
    setStart->tooltip("Inizio = posizione attuale");
    ui.end = new Fl_Value_Input(x + 890, ty + 6, 80, 28, "Fine");
    auto* setEnd = new Fl_Button(x + 972, ty + 6, 42, 28, "qui");
    setEnd->tooltip("Fine = posizione attuale (0 = fine del brano)");
    for (auto* v : {ui.start, ui.end}) {
        v->range(0, 36000);
        v->step(0.01);
        v->value(0);
        v->labelsize(12);
    }
    if (multi) {
        ui.tracks = new Fl_Box(x, ty + 46, w, extra - 4);
        ui.tracks->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
        ui.tracks->labelsize(12);
        ui.tracks->labelcolor(fl_rgb_color(170, 200, 225));
    }

    // Callback: finestra e indice del lettore in un contesto (come le strisce).
    btCtx_.push_back(std::make_unique<StripCtx>(StripCtx{this, k}));
    void* ud = btCtx_.back().get();
    struct Cb {
        static MainWindow* win(void* d) { return static_cast<StripCtx*>(d)->win; }
        static unsigned idx(void* d) { return static_cast<unsigned>(static_cast<StripCtx*>(d)->index); }
    };
    load->callback([](Fl_Widget*, void* d) { Cb::win(d)->loadPlayer(Cb::idx(d)); }, ud);
    unload->callback([](Fl_Widget*, void* d) {
        auto* self = Cb::win(d);
        const auto kk = Cb::idx(d);
        auto& u = self->bt_[kk];
        u.waveCancel = true;
        if (u.waveThread.joinable()) u.waveThread.join();
        u.player->unload();
        u.wave->setPeaks({});
        self->refreshPlayerPanel(kk);
        self->rebuildMixerStrips();
        self->rebuildMonitorStrips();
    }, ud);
    restart->callback([](Fl_Widget*, void* d) {
        auto& u = Cb::win(d)->bt_[Cb::idx(d)];
        u.player->seek(u.player->startPoint());
    }, ud);
    ui.play->callback([](Fl_Widget*, void* d) {
        auto& u = Cb::win(d)->bt_[Cb::idx(d)];
        if (u.player->state() == BackingPlayer::State::Playing) u.player->pause();
        else u.player->play();
    }, ud);
    stop->callback([](Fl_Widget*, void* d) { Cb::win(d)->bt_[Cb::idx(d)].player->stop(); }, ud);
    ui.wave->callback([](Fl_Widget*, void* d) {
        auto& u = Cb::win(d)->bt_[Cb::idx(d)];
        u.player->seek(u.wave->clickedSeconds());
    }, ud);
    for (Fl_Widget* wd : std::initializer_list<Fl_Widget*>{ui.loop, ui.start, ui.end}) {
        wd->callback([](Fl_Widget*, void* d) { Cb::win(d)->applyPlayerRange(Cb::idx(d)); }, ud);
    }
    setStart->callback([](Fl_Widget*, void* d) {
        auto* self = Cb::win(d);
        auto& u = self->bt_[Cb::idx(d)];
        u.start->value(std::round(u.player->position() * 100) / 100);
        self->applyPlayerRange(Cb::idx(d));
    }, ud);
    setEnd->callback([](Fl_Widget*, void* d) {
        auto* self = Cb::win(d);
        auto& u = self->bt_[Cb::idx(d)];
        u.end->value(std::round(u.player->position() * 100) / 100);
        self->applyPlayerRange(Cb::idx(d));
    }, ud);
}

void MainWindow::loadPlayer(unsigned k) {
    auto& ui = bt_[k];
    Fl_Native_File_Chooser fc;
    fc.title(k == 1 ? "Tracce della multitraccia" : "Base stereo");
    fc.type(k == 1 ? Fl_Native_File_Chooser::BROWSE_MULTI_FILE : Fl_Native_File_Chooser::BROWSE_FILE);
    fc.filter("File audio\t*.{wav,wave,aif,aiff,aifc,flac,mp3,ogg,oga,WAV,AIF,AIFF,FLAC,MP3,OGG}");
    fc.directory(btLastDir_.c_str());
    if (fc.show() != 0) return;
    std::vector<std::filesystem::path> files;
    for (int i = 0; i < fc.count(); ++i)
        if (fc.filename(i) && *fc.filename(i)) files.emplace_back(fc.filename(i));
    if (files.empty()) return;
    std::sort(files.begin(), files.end());  // ordine stabile delle tracce
    btLastDir_ = files.front().parent_path().string();
    std::string err, warn;
    if (!ui.player->load(files, err, &warn)) {
        setStatus("Base non caricata: " + err);
        return;
    }
    // Nomi delle strisce TRACCIA: dal nome del file, se l'utente non li ha cambiati.
    if (k == 1) {
        for (const auto& t : ui.player->tracks())
            for (unsigned c = 0; c < t.channels; ++c) {
                const unsigned v = kVirtMultiFirst + t.firstChannel + c;
                auto& strip = mixer_.virtualChannel(v);
                // Rinominate solo se hanno il nome predefinito o quello dato
                // da un caricamento precedente (mai un nome scelto dall'utente).
                if (strip.name == virtualChannelDefaultName(v) || strip.name == btAutoName_[v]) {
                    std::string n = t.name.substr(0, 12);
                    if (t.channels == 2) n += c ? " R" : " L";
                    strip.name = n;
                    btAutoName_[v] = n;
                    if (t.channels == 2) strip.pan = c ? 1.0f : -1.0f;
                }
            }
    }
    // Forma d'onda in un thread (la decodifica completa può richiedere secondi).
    ui.waveCancel = true;
    if (ui.waveThread.joinable()) ui.waveThread.join();
    ui.waveCancel = false;
    ui.waveDone = false;
    ui.wave->setPeaks({});
    ui.wave->setMessage("Calcolo della forma d'onda...");
    ui.waveThread = std::thread([&ui, files] {
        std::vector<float> all;
        std::string err;
        for (const auto& f : files) {
            std::vector<float> p;
            if (!computeWaveform(f, 2000, p, err, &ui.waveCancel)) continue;
            // Le tracce più corte occupano solo la loro parte del brano.
            AudioFileReader r;
            std::string e2;
            const double dur = r.open(f, e2) ? r.info().seconds() : 0.0;
            const double total = ui.player->duration();
            const size_t used = total > 0 ? std::min<size_t>(2000, static_cast<size_t>(2000 * dur / total + 0.5)) : 2000;
            if (all.empty()) all.assign(2000, 0.0f);
            for (size_t i = 0; i < used; ++i) all[i] = std::max(all[i], p[std::min<size_t>(1999, i * 2000 / std::max<size_t>(1, used))]);
        }
        ui.wavePeaks = std::move(all);
        ui.waveDone = true;
    });
    refreshPlayerPanel(k);
    rebuildMixerStrips();
    rebuildMonitorStrips();
    setStatus(std::string(k == 1 ? "Multitraccia caricata: " : "Base caricata: ") +
              std::to_string(ui.player->tracks().size()) + " file" + (warn.empty() ? "" : "  | " + warn));
}

void MainWindow::refreshPlayerPanel(unsigned k) {
    auto& ui = bt_[k];
    const auto tracks = ui.player->tracks();
    if (tracks.empty()) {
        ui.fileText = k == 1 ? "Nessuna traccia (fino a 8 canali: mono o stereo)" : "Nessuna base";
        ui.wave->setMessage(k == 1 ? "Carica le tracce: partono insieme, sincronizzate al campione"
                                   : "Carica una base: WAV, AIFF, FLAC, MP3, OGG");
    } else {
        const auto& i0 = tracks.front().info;
        char buf[160];
        std::snprintf(buf, sizeof buf, "  (%s, %u Hz%s, %s)", i0.format.c_str(), i0.sampleRate,
                      i0.sampleRate != engine_.status().sampleRate && engine_.isActive() ? " ricampionata" : "",
                      clockText(ui.player->duration()).c_str());
        ui.fileText = (k == 1 ? std::to_string(tracks.size()) + " tracce" : tracks.front().name) + buf;
        ui.wave->setMessage("");
    }
    ui.file->label(ui.fileText.c_str());
    if (ui.tracks) {
        ui.tracksText.clear();
        for (const auto& t : tracks) {
            if (!ui.tracksText.empty()) ui.tracksText += "   ";
            ui.tracksText += "TRACCIA " + std::to_string(t.firstChannel + 1) +
                             (t.channels == 2 ? "-" + std::to_string(t.firstChannel + 2) : "") + ": " + t.name + " (" +
                             t.info.format + ")";
        }
        ui.tracks->label(ui.tracksText.c_str());
    }
    ui.wave->setDuration(ui.player->duration());
    ui.loop->value(ui.player->loop());
    ui.start->value(ui.player->startPoint());
    ui.end->value(ui.player->endPoint() < ui.player->duration() - 1e-6 ? ui.player->endPoint() : 0.0);
    redraw();
}

void MainWindow::applyPlayerRange(unsigned k) {
    auto& ui = bt_[k];
    ui.player->setRange(ui.start->value(), ui.end->value(), ui.loop->value() != 0);
    // Valori corretti dal lettore (limiti del brano).
    ui.start->value(ui.player->startPoint());
    ui.end->value(ui.player->endPoint() < ui.player->duration() - 1e-6 ? ui.player->endPoint() : 0.0);
}

void MainWindow::applyClickControls() {
    auto& ck = cfg_.click;
    ck.enabled = ckOn_->value() != 0;
    ck.followPlayer = ckFollow_->value() != 0;
    ck.bpm = static_cast<float>(std::clamp(ckBpm_->value(), 30.0, 300.0));
    ck.beatsPerBar = static_cast<unsigned>(std::max(0, ckMeter_->value()) + 1);
    ck.accent = ckAccent_->value() != 0;
    ck.levelDb = static_cast<float>(std::clamp(ckLevel_->value(), -40.0, 0.0));
    ck.offsetSec = static_cast<float>(std::clamp(ckOffset_->value(), 0.0, 10.0));
    ckBpm_->value(ck.bpm);
    ckLevel_->value(ck.levelDb);
    ckOffset_->value(ck.offsetSec);
    engine_.click().setSettings(ck);
    for (size_t b = 0; b < ckBeat_.size(); ++b) {
        if (b < ck.beatsPerBar) ckBeat_[b]->show();
        else ckBeat_[b]->hide();
    }
    ckShownBeat_ = -2;
    std::string err;
    if (!saveConfig(paths_.userConfig, cfg_, err)) setStatus("Impostazioni del click non salvate: " + err);
}

// Thread GUI, a ogni tick.
void MainWindow::updateBacking() {
    for (unsigned k = 0; k < 2; ++k) {
        auto& ui = bt_[k];
        if (ui.waveDone.exchange(false)) {
            if (ui.waveThread.joinable()) ui.waveThread.join();
            ui.wave->setPeaks(std::move(ui.wavePeaks));
            ui.wave->setMessage("");
        }
    }
    if (tabs_->value() != screens_[static_cast<size_t>(Screen::BackingTrack)]) return;
    for (unsigned k = 0; k < 2; ++k) {
        auto& ui = bt_[k];
        auto* p = ui.player;
        const auto st = p->state();
        const double pos = p->position(), dur = p->duration();
        std::string t = st == BackingPlayer::State::Empty
                            ? "--:--.- / --:--.-"
                            : clockText(pos) + " / " + clockText(dur) + "  -" + clockText(p->endPoint() - pos);
        if (t != ui.timeText) {
            ui.timeText = t;
            ui.time->label(ui.timeText.c_str());
            ui.time->redraw();
        }
        const bool playing = st == BackingPlayer::State::Playing;
        if ((ui.play->value() != 0) != playing) {
            ui.play->value(playing);
            ui.play->label(playing ? "@||  PAUSA" : "@>  PLAY");
            ui.play->redraw();
        }
        ui.wave->setPosition(pos);
        ui.wave->setRange(p->startPoint(), p->endPoint() < dur - 1e-6 ? p->endPoint() : 0.0, p->loop());
    }
    const int beat = cfg_.click.enabled ? engine_.click().currentBeat() : -1;
    if (beat != ckShownBeat_) {
        ckShownBeat_ = beat;
        for (int b = 0; b < static_cast<int>(ckBeat_.size()); ++b) {
            ckBeat_[static_cast<size_t>(b)]->color(b == beat ? (b == 0 && cfg_.click.accent ? fl_rgb_color(240, 200, 40)
                                                                                           : fl_rgb_color(90, 200, 120))
                                                             : fl_rgb_color(45, 46, 50));
            ckBeat_[static_cast<size_t>(b)]->redraw();
        }
    }
    btMeters_->redraw();
}

} // namespace zl8::gui
