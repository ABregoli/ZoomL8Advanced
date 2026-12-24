// ZOOM L-8 ADVANCED - finestra principale e schermate.
// Fase 1: finestra ridimensionabile con le 11 schermate previste. Ogni
// schermata indica in modo esplicito in quale fase diventerà operativa.
// Fase 2: schermata SETTINGS (dispositivi, frequenza, buffer, DEMO, tono di
// prova, misura di latenza, meter di ingresso e uscita).
// Fase 3: schermata MIXER (strisce di canale con nome, pan, mute, solo,
// fader e meter; Master con uscite selezionabili). Stato in config/mixer.json.
// Fase 5: monitor 1-4 nella schermata MIXER (strisce delle mandate o matrice di routing,
// uscite, mono, mute, fader, meter, preset, avviso di anello) ed EQUALIZER
// (20 bande per uscita, grafico con curva e spettro dell'uscita).
// Fase 4: schermata SPECTRUM (un analizzatore per ingresso, FFT, media, peak
// hold, freeze, attivazione per canale, vista singola o a griglia).
// Fase 7: schermata RECORDING (REC/PAUSA/STOP, sessioni, formato, tracce,
// spazio libero, meter).
// Fase 8: schermata BACKING TRACK (base stereo, multitraccia, forma d'onda,
// loop, click) e strisce dei canali virtuali in MIXER e MONITOR.
// Fase 9: schermate SONG PROFILES (profili per brano, LOCK, backup, export),
// SCENES (scene del brano con transizioni) e SETLIST (scalette, NEXT/PREV,
// precaricamento del brano successivo nello slot non attivo del motore).
#include "GuiApp.h"
#include "ZoomL8Panels.h"  // generato da FLUID (ui/ZoomL8Panels.fl)
#if __has_include("zl8_gitinfo.h")
#include "zl8_gitinfo.h"  // generato da cmake/GitInfo.cmake a ogni compilazione
#endif
#ifndef ZL8_GIT_COMMIT  // progetto non ancora rigenerato da CMake: commit sconosciuto
#define ZL8_GIT_COMMIT ""
#define ZL8_GIT_BRANCH ""
#define ZL8_GIT_DIRTY 0
#endif
#ifndef ZL8_GIT_REPOSITORY  // zl8_gitinfo.h di una versione precedente
#define ZL8_GIT_REPOSITORY ""
#endif
#ifndef ZL8_PACKAGED  // 1 = programma del pacchetto installabile (opzione CMake ZL8_PACKAGE)
#define ZL8_PACKAGED 0
#endif
#ifndef ZL8_SOURCE_DIR
#define ZL8_SOURCE_DIR ""
#endif

#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Group.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/filename.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Light_Button.H>
#include <FL/Fl_Menu_Button.H>
#include <FL/Fl_Multi_Browser.H>
#include <FL/Fl_Progress.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/Fl_Scroll.H>
#include <FL/Fl_Scrollbar.H>
#include <FL/Fl_Tabs.H>
#include <FL/Fl_Value_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>
#include <FL/fl_ask.H>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <typeinfo>

namespace zl8::gui {

namespace {
constexpr bool kPackaged = ZL8_PACKAGED != 0;
}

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
    {"MIXER", 3, "Mixer: Master del software e i 4 monitor (tasti in alto), matrice di routing."},
    {"STAGE", 10, "Mappa del palco: dove sono le sorgenti, con livello e regolazione rapida."},
    {"SPECTRUM", 4, "Analizzatori FFT individuali per ogni ingresso, 20 Hz - 20 kHz."},
    {"EQUALIZER", 5, "EQ a 20 bande per uscita monitor e anti-Larsen (Fase 6)."},
    {"EFFECTS", 13, "Effetti d'insert per ingresso: cassa armonica, drive, tono, chorus, delay, riverbero."},
    {"ACCORDATORE", 15, "Accordatore cromatico per violino, chitarra, basso, voce e fiati, dall'ingresso scelto."},
    {"BACKING TRACK", 8, "Base stereo, multitraccia sincronizzata, loop e click."},
    {"SPARTITO", 14, "Spartito MusicXML che segue i musicisti: battuta, movimento e gesto del direttore."},
    {"RECORDING", 7, "Registrazione multitraccia WAV sincronizzata, con sessioni."},
    {"SCHEDA SD", 16, "Progetti registrati dal mixer sulla scheda SD: tracce, copia sul PC, ascolto nelle basi."},
    {"SONG PROFILES", 9, "Profili per brano: salvataggio e richiamo di tutte le impostazioni."},
    {"SCENES", 9, "Scene all'interno di ogni brano (intro, strofa, ritornello...)."},
    {"SETLIST", 9, "Scalette, navigazione NEXT/PREVIOUS e precaricamento."},
    {"LIVE", 10, "Schermata semplificata per il concerto con pulsanti grandi."},
    {"REMOTE", 12, "Controllo da telefono o tablet: pagina web servita dal PC (Wi-Fi o hotspot)."},
    {"SCHERMO 2", 17, "Secondo monitor fisso accanto al Master: meter, spettro, spettrogramma e stato; grafica sulla GPU."},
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


// --- Ricostruzione delle schermate a una nuova misura -----------------------
// Le schermate si disegnano per la misura che ricevono (testi, colonne e
// grafici calcolati su quella). Quando la finestra cambia misura vengono
// ricostruite e lo stato visibile passa dai vecchi widget ai nuovi, abbinati
// nello stesso ordine di costruzione: valori, voci dei menu e delle liste,
// etichette, colori, attivo/visibile e i dati dei widget personalizzati.

// Stato di un widget e dei suoi figli, copiato prima di costruire i nuovi
// (dopo, le stringhe a cui puntano le vecchie etichette possono non esistere più).
struct WidgetState {
    const Fl_Widget* widget = nullptr;  // vecchio widget: resta vivo fino alla fine (dati personalizzati)
    const std::type_info* type = nullptr;
    bool hasLabel = false;
    std::string label;
    Fl_Color color = 0, labelColor = 0, selColor = 0;
    bool active = true, visible = true;
    enum class Kind { None, Input, Valuator, Menu, Button, Browser } kind = Kind::None;
    std::string text;
    double value = 0, vmin = 0, vmax = 0;
    int index = 0, top = 0;
    std::vector<std::string> items;
    std::vector<void*> data;
    bool group = false;
    std::vector<WidgetState> children;
};

WidgetState captureState(const Fl_Widget* w) {
    WidgetState st;
    st.widget = w;
    st.type = &typeid(*w);
    st.hasLabel = w->label() != nullptr;
    if (st.hasLabel) st.label = w->label();
    st.color = w->color();
    st.labelColor = w->labelcolor();
    st.selColor = w->selection_color();
    st.active = w->active() != 0;
    st.visible = w->visible() != 0;
    using K = WidgetState::Kind;
    if (const auto* b = dynamic_cast<const Fl_Browser*>(w)) {
        st.kind = K::Browser;
        for (int i = 1; i <= b->size(); ++i) {
            st.items.emplace_back(b->text(i) ? b->text(i) : "");
            st.data.push_back(b->data(i));
        }
        st.index = b->value();
        st.top = b->topline();
        return st;  // le barre di scorrimento interne non contano
    }
    if (const auto* in = dynamic_cast<const Fl_Input_*>(w)) {
        st.kind = K::Input;
        st.text = in->value() ? in->value() : "";
    } else if (const auto* v = dynamic_cast<const Fl_Valuator*>(w)) {
        st.kind = K::Valuator;
        st.value = v->value();
        st.vmin = v->minimum();
        st.vmax = v->maximum();
    } else if (const auto* m = dynamic_cast<const Fl_Menu_*>(w)) {
        st.kind = K::Menu;
        for (int i = 0; m->menu() && i < m->size() - 1; ++i) {
            const char* t = m->menu()[i].label();
            st.items.emplace_back(t ? t : "");
        }
        st.index = m->value();
    } else if (const auto* bt = dynamic_cast<const Fl_Button*>(w)) {
        st.kind = K::Button;
        st.index = bt->value();
    }
    if (const auto* g = w->as_group()) {
        st.group = true;
        for (int i = 0; i < g->children(); ++i) st.children.push_back(captureState(g->child(i)));
    }
    return st;
}

template <class T>
bool adoptAs(const Fl_Widget* from, Fl_Widget* to) {
    const auto* f = dynamic_cast<const T*>(from);
    if (!f) return false;
    static_cast<T*>(to)->adoptState(*f);
    return true;
}

// Riporta lo stato sul nuovo widget (la misura resta quella nuova).
// Restituisce il numero di widget che non è stato possibile abbinare.
int restoreState(const WidgetState& st, Fl_Widget* to, const std::vector<const Fl_Widget*>& keepLabel, bool root = false) {
    if (*st.type != typeid(*to)) return 1;
    if (dynamic_cast<Fl_Scrollbar*>(to)) return 0;  // posizione ricalcolata dal contenitore
    if (std::find(keepLabel.begin(), keepLabel.end(), to) == keepLabel.end()) {
        const char* tl = to->label();
        if (!st.hasLabel) {
            if (tl) to->label(nullptr);
        } else if (!tl || st.label != tl) {
            to->copy_label(st.label.c_str());
        }
    }
    to->color(st.color);
    to->labelcolor(st.labelColor);
    to->selection_color(st.selColor);
    if (st.active) to->activate();
    else to->deactivate();
    if (!root) {
        if (st.visible) to->show();
        else to->hide();
    }
    // Widget personalizzati: dati propri.
    adoptAs<SourceBadge>(st.widget, to) || adoptAs<QrView>(st.widget, to) || adoptAs<StageMap>(st.widget, to) ||
        adoptAs<LevelMeterBank>(st.widget, to) || adoptAs<EqGraph>(st.widget, to) ||
        adoptAs<SpectrumView>(st.widget, to) || adoptAs<WaveformView>(st.widget, to) || adoptAs<LitButton>(st.widget, to) ||
        adoptAs<TunerView>(st.widget, to);

    using K = WidgetState::Kind;
    switch (st.kind) {
    case K::Browser: {
        auto* t = static_cast<Fl_Browser*>(to);
        t->clear();
        for (size_t i = 0; i < st.items.size(); ++i) t->add(st.items[i].c_str(), st.data[i]);
        if (st.index > 0) t->value(st.index);
        if (st.top > 0) t->topline(st.top);
        return 0;
    }
    case K::Input: static_cast<Fl_Input_*>(to)->value(st.text.c_str()); break;
    case K::Valuator: {
        auto* t = static_cast<Fl_Valuator*>(to);
        t->bounds(st.vmin, st.vmax);
        t->value(st.value);
        break;
    }
    case K::Menu: {
        auto* t = static_cast<Fl_Menu_*>(to);
        t->clear();
        for (const auto& it : st.items) t->add(menuText(it).c_str());
        if (auto* c = dynamic_cast<Fl_Choice*>(t)) c->value(st.index);
        else t->value(st.index);
        break;
    }
    case K::Button: static_cast<Fl_Button*>(to)->value(st.index); break;
    case K::None: break;
    }
    int missing = 0;
    if (auto* tg = to->as_group(); tg && st.group) {
        // Contenuto ricostruito a parte (strisce, pannelli): abbinato al secondo passaggio.
        if (static_cast<int>(st.children.size()) != tg->children()) return 1;
        for (int i = 0; i < tg->children(); ++i) missing += restoreState(st.children[static_cast<size_t>(i)], tg->child(i), keepLabel);
    }
    return missing;
}

} // namespace

bool loadWindowGeometry(const std::filesystem::path& file, WindowGeometry& g) {
    std::ifstream in{file, std::ios::binary};
    if (!in) return false;
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return false;
    try {
        WindowGeometry r;
        r.x = j.value("x", 0);
        r.y = j.value("y", 0);
        r.w = j.value("width", 0);
        r.h = j.value("height", 0);
        r.maximized = j.value("maximized", false);
        if (r.w < 200 || r.h < 200) return false;
        g = r;
        return true;
    } catch (const std::exception&) {
        return false;  // valori del tipo sbagliato: si usa la misura predefinita
    }
}

bool saveWindowGeometry(const std::filesystem::path& file, const WindowGeometry& g) {
    if (g.w < 200 || g.h < 200) return false;
    const nlohmann::json j = {{"format", "ZoomL8Advanced.Window"}, {"x", g.x}, {"y", g.y}, {"width", g.w}, {"height", g.h},
                              {"maximized", g.maximized}};
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out{file, std::ios::binary | std::ios::trunc};
    out << j.dump(2) << "\n";
    return static_cast<bool>(out);
}

const char* screenName(Screen s) { return kScreens[static_cast<size_t>(s)].name; }
int screenPhase(Screen s) { return kScreens[static_cast<size_t>(s)].phase; }

Screen screenFromName(const std::string& name) {
    const std::string n = upper(name);
    for (size_t i = 0; i < std::size(kScreens); ++i) {
        if (n == kScreens[i].name) return static_cast<Screen>(i);
    }
    return Screen::Mixer;
}

MainWindow::MainWindow(AppConfig& cfg, const AppPaths& paths, AudioEngine& engine, int width, int height)
    : Fl_Double_Window(width > 0 ? width : cfg.ui.width, height > 0 ? height : cfg.ui.height, "ZOOM L-8 ADVANCED"), cfg_(cfg), paths_(paths), engine_(engine) {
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
    tabs_->end();
    buildScreens(W, H - kHeaderH - kTabH - kStatusH);
    begin();

    status_ = new Fl_Box(0, H - kStatusH, W, kStatusH);
    status_->box(FL_FLAT_BOX);
    status_->color(fl_rgb_color(20, 20, 22));
    status_->labelsize(13);
    status_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    if (!statusText_.empty()) status_->label(statusText_.c_str());

    end();
    resizable(tabs_);
    size_range(1024, 600);
    normalGeom_ = {x(), y(), W, H, false};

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
    // Pulsante X della finestra (e Alt+F4): chiusura con conferma. La riduzione a
    // icona resta quella del sistema operativo e non ferma audio né registrazione.
    callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->requestClose(); }, this);
    // Recupero delle registrazioni interrotte, a finestra già visibile.
    Fl::add_timeout(0.8, [](void* d) { static_cast<MainWindow*>(d)->recoverInterruptedSessions(); }, this);
    // La costruzione delle schermate può riscrivere user.json con gli stessi
    // valori (formato normalizzato): non conta come modifica dell'utente.
    commitUserSettings(paths_.root / "config");
}

MainWindow::~MainWindow() {
    Fl::remove_timeout(timerCb, this);
    Fl::remove_timeout(relayoutCb, this);
    saveWindowGeometry(paths_.root / "config" / "finestra.json", normalGeom_);
    // Stato del mixer subito, prima delle attese: se un driver o un thread si
    // blocca e la chiusura viene forzata, le impostazioni sono già su disco.
    // Senza una scelta Salva / Non salvare (chiusura non passata dalla domanda)
    // le modifiche restano in mixer.autosave.json e si possono recuperare.
    setShutdownStage("finestra: salvataggio dello stato del mixer");
    if (!settingsDecided_) saveMixerState();
    setShutdownStage("finestra: arresto del controllo remoto");
    remote_.stop();  // nessun comando dal telefono durante la chiusura
    setShutdownStage("finestra: attesa della verifica aggiornamenti / git pull");
    if (updThread_.joinable()) updThread_.join();  // verifica o git pull in corso
    setShutdownStage("finestra: salvataggio profilo e stato");
    delete lostWin_;
    delete modelWin_;
    delete ssWin_;
    ssWin_ = nullptr;
    // Profilo modificato: salvato in chiusura se l'autosalvataggio è attivo.
    if (haveProfile_ && dirty_ && cfg_.live.autosave && !cur_.locked) saveProfile(true);
    setShutdownStage("finestra: attesa del calcolo delle forme d'onda");
    for (auto& ui : bt_) {
        ui.waveCancel = true;
        if (ui.waveThread.joinable()) ui.waveThread.join();
    }
    setShutdownStage("finestra: chiusura della registrazione");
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
}

// ---------------------------------------------------------------------------
// Schermate e ridimensionamento
// ---------------------------------------------------------------------------
namespace {
constexpr double kRelayoutSec = 0.12;  // pausa del trascinamento prima della ricostruzione
} // namespace

void MainWindow::buildScreens(int W, int ch) {
    Fl_Group::current(nullptr);
    sizeLabels_.clear();
    const int cy = kHeaderH + kTabH;
    for (size_t i = 0; i < screens_.size(); ++i) {
        const auto sc = static_cast<Screen>(i);
        Fl_Group* g = sc == Screen::Settings ? buildSettings(0, cy, W, ch)
                      : sc == Screen::Mixer    ? buildMixer(0, cy, W, ch)
                      : sc == Screen::Stage    ? buildStage(0, cy, W, ch)
                      : sc == Screen::Spectrum  ? buildSpectrum(0, cy, W, ch)
                      : sc == Screen::Equalizer ? buildEqualizer(0, cy, W, ch)
                      : sc == Screen::Effects   ? buildEffects(0, cy, W, ch)
                      : sc == Screen::Recording ? buildRecording(0, cy, W, ch)
                      : sc == Screen::BackingTrack ? buildBacking(0, cy, W, ch)
                      : sc == Screen::Score     ? buildScore(0, cy, W, ch)
                      : sc == Screen::Tuner     ? buildTuner(0, cy, W, ch)
                      : sc == Screen::SdCard    ? buildSdCard(0, cy, W, ch)
                      : sc == Screen::SongProfiles ? buildProfiles(0, cy, W, ch)
                      : sc == Screen::Scenes    ? buildScenes(0, cy, W, ch)
                      : sc == Screen::Setlist   ? buildSetlist(0, cy, W, ch)
                      : sc == Screen::Live      ? buildLive(0, cy, W, ch)
                      : sc == Screen::Remote    ? buildRemote(0, cy, W, ch)
                      : sc == Screen::SecondScreen ? buildSecondScreen(0, cy, W, ch)
                                                : buildScreen(sc, 0, cy, W, ch);
        // Il contenuto non si deforma in proporzione mentre si trascina il
        // bordo: resta com'è finché la schermata non viene ricostruita.
        g->resizable(nullptr);
        if (rebuilding_) g->hide();  // la scheda attiva la mostra tabs_->value()
        screens_[i] = g;
        tabs_->add(g);
        Fl_Group::current(nullptr);
    }
    // Schede: la loro altezza resta fissa quando la finestra cambia misura.
    tabs_->resizable(screens_[0]);
    builtW_ = W;
    builtH_ = ch;
    fitTabLabels();
}

void MainWindow::fitTabLabels() {
    // Testo delle schede più piccolo se non ci stanno tutte in larghezza.
    int size = 14;
    for (; size > 10; --size) {
        fl_font(FL_HELVETICA_BOLD, size);
        int total = 0;
        for (auto* g : screens_) total += static_cast<int>(fl_width(g->label())) + 2 * Fl::box_dw(FL_UP_BOX) + 10;
        if (total <= tabs_->w() - 4) break;
    }
    for (auto* g : screens_) g->labelsize(size);
    tabs_->redraw();
}

void MainWindow::resize(int X, int Y, int W, int H) {
    const bool sized = W != w() || H != h();
    Fl_Double_Window::resize(X, Y, W, H);
    if (shown()) {
        normalGeom_.maximized = maximize_active() != 0;
        if (!normalGeom_.maximized && !fullscreen_active()) normalGeom_ = {X, Y, W, H, false};
    }
    if (sized && builtW_ > 0) {
        Fl::remove_timeout(relayoutCb, this);
        Fl::add_timeout(kRelayoutSec, relayoutCb, this);
    }
}

void MainWindow::relayoutCb(void* self) { static_cast<MainWindow*>(self)->relayout(); }

void MainWindow::relayout() {
    const int W = w(), ch = h() - kHeaderH - kTabH - kStatusH;
    if (W == builtW_ && ch == builtH_) return;
    // Mai mentre un controllo è premuto, un menu è aperto o c'è una finestra
    // modale (la ricostruzione eliminerebbe il widget che la sta usando).
    if (Fl::pushed() || Fl::grab() || Fl::modal() || ch < 100) {
        Fl::remove_timeout(relayoutCb, this);
        Fl::add_timeout(kRelayoutSec, relayoutCb, this);
        return;
    }
    rebuilding_ = true;
    const auto old = screens_;
    size_t current = 0;
    for (size_t i = 0; i < old.size(); ++i)
        if (tabs_->value() == old[i]) current = i;
    std::vector<WidgetState> saved;
    for (auto* g : old) saved.push_back(captureState(g));
    for (auto* g : old) tabs_->remove(g);
    // Contesti delle callback creati dai costruttori delle schermate (i vecchi
    // widget non ricevono più eventi: vengono eliminati qui sotto).
    eqCtx_.clear();
    btCtx_.clear();
    buildScreens(W, ch);
    const int tabSize = screens_[0]->labelsize();
    // Primo passaggio: controlli fissi (servono ai contenuti ricostruiti sotto).
    for (size_t i = 0; i < old.size(); ++i) restoreState(saved[i], screens_[i], sizeLabels_, true);
    // Contenuti costruiti dal modello alla misura delle nuove aree.
    rebuildMixerStrips();
    rebuildMonitorStrips();
    rebuildSpectrumPanels();
    refreshEqPanel();
    refreshMonitorPanel();
    // Secondo passaggio: anche i contenuti appena ricostruiti.
    int missing = 0;
    for (size_t i = 0; i < old.size(); ++i) missing += restoreState(saved[i], screens_[i], sizeLabels_, true);
    reselectSdFiles();  // la selezione multipla non fa parte dello stato copiato
    for (auto* g : screens_) g->labelsize(tabSize);
    for (auto* g : old) delete g;
    tabs_->value(screens_[current]);
    if (missing) std::fprintf(stderr, "Ridimensionamento: %d widget senza stato precedente\n", missing);
    rebuilding_ = false;
    redraw();
}

void MainWindow::saveMixerState(bool closing) {
    if (mixer_.size() == 0 || !pendingMixerJson_.empty() || !mixerBaselineSet_) return;
    std::string json = mixer_.toJson();
    if (json == autosavedMixerJson_) return;
    if (json == savedMixerJson_ && autosavedMixerJson_.empty()) return;  // niente di nuovo
    if (!autosaveMixer(paths_.root / "config", json)) {
        const auto file = paths_.root / "config" / "mixer.autosave.json";
        if (closing) fl_alert("Impossibile salvare lo stato del mixer in %s", file.string().c_str());
        else setStatus("Stato del mixer non salvato in " + file.string());
        return;
    }
    autosavedMixerJson_ = std::move(json);
}

bool MainWindow::mixerChanged() const {
    return mixerBaselineSet_ && pendingMixerJson_.empty() && mixer_.size() > 0 && mixer_.toJson() != savedMixerJson_;
}

bool MainWindow::askSaveSettings(const char* title) {
    const auto cfgDir = paths_.root / "config";
    const bool mix = mixerChanged();
    const bool usr = userSettingsChanged(cfgDir);
    if (!mix && !usr) {
        settingsDecided_ = true;
        commitSettings(cfgDir, {});  // elimina l'autosalvataggio rimasto uguale
        return true;
    }
    std::string what = mix && usr ? "il mixer e la configurazione" : mix ? "il mixer" : "la configurazione";
    fl_message_title(title);
    const int c = fl_choice("Hai modificato le impostazioni (%s).\n\n"
                            "Salvarle?\nSe non le salvi, al prossimo avvio si riaprono le ultime impostazioni salvate.",
                            "Annulla", "Salva", "Non salvare", what.c_str());
    if (c == 0) return false;
    if (c == 1) {
        const std::string json = mix ? mixer_.toJson() : std::string();
        if (!commitSettings(cfgDir, json)) {
            fl_message_title(title);
            if (fl_choice("Impossibile salvare lo stato del mixer in %s.\n\nChiudere comunque?", "Annulla", "Chiudi",
                          nullptr, (cfgDir / "mixer.json").string().c_str()) != 1)
                return false;
        }
        if (mix) savedMixerJson_ = json;
    } else {
        revertSettings(cfgDir);
    }
    settingsDecided_ = true;
    return true;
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

    const int lx = x + 30, lw = 560;
    // Colonna sinistra disegnata in FLUID (ui/ZoomL8Panels.fl): qui solo
    // elenchi, valori e callback.
    // Creato già all'altezza finale (un resize successivo scalerebbe i controlli).
    const int panelH = std::max(750, h - 20);
    // Su schermi bassi la colonna non ci sta: scorre in verticale invece di
    // finire sotto la barra di stato.
    // Sempre presente (anche quando non serve): stessa struttura a ogni misura.
    auto* leftScroll = new Fl_Scroll(lx, y, lw + 20, h);
    leftScroll->type(Fl_Scroll::VERTICAL);
    leftScroll->box(FL_NO_BOX);
    auto* ui = new SettingsPanelUI(lx, y, lw, panelH);  // si aggiunge da solo a g (o allo scroll)
    api_ = ui->api;
    inDev_ = ui->inDev;
    model_ = ui->model;
    outDev_ = ui->outDev;
    rate_ = ui->rate;
    buffer_ = ui->buffer;
    demo_ = ui->demo;
    toneOut_ = ui->toneOut;
    toneBtn_ = ui->toneBtn;
    latOut_ = ui->latOut;
    latIn_ = ui->latIn;
    latBtn_ = ui->latBtn;
    latResult_ = ui->latResult;
    engineInfo_ = ui->engineInfo;
    engineInfo_->size(lw, y + panelH - engineInfo_->y());
    ui->init_sizes();
    leftScroll->end();
    ui->models->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->showModelList(); }, this);
    for (unsigned r : kRates) rate_->add((std::to_string(r) + " Hz").c_str());
    for (unsigned b : kBuffers) buffer_->add(std::to_string(b).c_str());
    api_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshDevices(); }, this);
    ui->refresh->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshDevices(); }, this);
    ui->start->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->startEngine(); }, this);
    ui->stop->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->engine_.stop();
        self->toneBtn_->value(0);
    }, this);
    ui->save->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->readSettingsControls();
        std::string err;
        if (saveConfig(self->paths_.userConfig, self->cfg_, err)) {
            commitUserSettings(self->paths_.root / "config");  // salvate esplicitamente
            self->setStatus("Impostazioni salvate in " + self->paths_.userConfig.string());
        }
        else
            self->setStatus("Errore nel salvataggio: " + err);
    }, this);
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

    // Meter a destra: ingressi sopra, uscite sotto.
    const int mx = lx + lw + 40, mw = x + w - mx - 30;
    sectionTitle(mx, y + 20, mw - 150, "INGRESSI");
    // Sulla riga del titolo INGRESSI, allineato a destra: resta visibile anche a 1024 px.
    auto* resetClip = new Fl_Button(mx + mw - 140, y + 16, 140, 30, "Azzera CLIP");
    resetClip->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->engine_.resetClips(); }, this);
    // Larghe: uscite e aggiornamenti affiancati sotto gli ingressi (il pannello
    // degli aggiornamenti ha bisogno di circa 430 px, i meter si stringono fino
    // a 330 px). Strette: uscite e aggiornamenti uno sotto l'altro.
    const bool narrow = mw < 330 + 20 + 400;
    constexpr int kUpdH = 200;  // titolo, versione, pulsanti, opzioni e risultato
    const int outH = narrow ? std::max(110, (h - 50 - kUpdH - 60) / 3) : 0;
    const int inH = narrow ? std::max(100, h - 50 - (30 + outH) - (30 + kUpdH) - 20) : (h - 120) * 2 / 3;
    inMeters_ = new LevelMeterBank(mx, y + 50, mw, inH);
    const int outW = narrow ? mw : std::clamp(mw - 400, 330, 420);
    sizeLabels_.push_back(sectionTitle(mx, y + 60 + inH, outW, outW >= 400 ? "USCITE (dopo il limiter, tetto -0,3 dBFS)" : "USCITE (limiter -0,3 dBFS)"));
    outMeters_ = new LevelMeterBank(mx, y + 90 + inH, outW, narrow ? outH : h - inH - 110);
    if (narrow) {
        const int uy = y + 90 + inH + outH + 40;
        buildUpdatePanel(mx, uy, mw, std::max(150, y + h - uy - 10));
    } else {
        const int ux = mx + outW + 20;
        buildUpdatePanel(ux, y + 90 + inH, std::max(260, mx + mw - ux), h - inH - 110);
    }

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

    // Tasti in alto, come MASTER e MIX A/B/C dello L-8: quale mix regolano le strisce.
    constexpr int kTop = 44;
    const int bw = std::clamp((w - 330) / 7, 90, 122), step = bw + 6;
    masterSelBtn_ = new LitButton(x + 10, y + 8, bw, 30, "MASTER", fl_rgb_color(240, 130, 30));
    masterSelBtn_->labelsize(13);
    masterSelBtn_->tooltip("Mix del software: registrato come MIX L/R e mandato alle uscite scelte");
    masterSelBtn_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->selectMasterView(); }, this);
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        auto* bt = new LitButton(x + 10 + static_cast<int>(b + 1) * step, y + 8, bw, 30, "", fl_rgb_color(230, 120, 30));
        bt->labelsize(13);
        bt->copy_label(mixer_.monitor(b).name.c_str());
        bt->tooltip("Mix monitor: mandate pre-fader, indipendenti dal Master");
        bt->callback([](Fl_Widget* w, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            for (unsigned i = 0; i < kMonitorBuses; ++i)
                if (self->monSelBtn_[i] == w) self->selectMonitor(i);
        }, this);
        monSelBtn_[b] = bt;
    }
    int bx = x + 10 + 5 * step + 14;
    matrixBtn_ = new LitButton(bx, y + 8, bw, 30, "MATRICE", fl_rgb_color(90, 160, 240));
    matrixBtn_->tooltip("Matrice di routing: tutti gli ingressi verso i 4 monitor");
    matrixBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->selectMonitor(self->monSel_);
    }, this);
    bx += step;
    auto* eqBtn = mixEqBtn_ = new Fl_Button(bx, y + 8, bw, 30, "EQ uscita");
    eqBtn->labelsize(13);
    eqBtn->tooltip("Apre l'EQUALIZER del monitor scelto");
    eqBtn->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->selectEqBus(self->monSel_);
        self->showScreen(Screen::Equalizer);
    }, this);
    bx += step + 4;
    mixHint_ = new Fl_Box(bx, y + 4, std::max(0, x + w - 10 - bx), 38);
    mixHint_->labelsize(12);
    mixHint_->labelcolor(fl_rgb_color(170, 170, 170));
    mixHint_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP | FL_ALIGN_WRAP);

    // Vista MASTER: strisce dei canali e pannello del Master.
    masterPane_ = new Fl_Group(x, y + kTop, w, h - kTop);
    const int py = y + kTop, ph = h - kTop;
    mixerNote_ = new Fl_Box(x + 10, y + h - 26, w - kMasterW - 20, 22);
    mixerNote_->labelsize(12);
    mixerNote_->labelcolor(fl_rgb_color(170, 170, 170));
    mixerNote_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

    // Area delle strisce scorrevole, ricostruita quando cambia il dispositivo:
    // con molti canali o finestra stretta le strisce non finiscono sotto il pannello Master.
    mixerArea_ = new Fl_Scroll(x, py, w - kMasterW, ph - 30);
    mixerArea_->type(Fl_Scroll::HORIZONTAL);
    mixerArea_->end();

    // Master a destra.
    const int mx = x + w - kMasterW, mw = kMasterW - 10;
    auto* panel = new Fl_Group(mx, py, mw, ph - 6);
    panel->box(FL_FLAT_BOX);
    panel->color(fl_rgb_color(30, 30, 33));
    auto* title = new Fl_Box(mx, py + 6, mw, 26, "MASTER");
    title->labelfont(FL_HELVETICA_BOLD);
    title->labelsize(16);
    title->labelcolor(fl_rgb_color(240, 130, 30));
    masterOutL_ = new Fl_Choice(mx + 70, py + 40, mw - 80, 26, "Uscita L");
    masterOutR_ = new Fl_Choice(mx + 70, py + 70, mw - 80, 26, "Uscita R");
    masterOutL_->labelsize(12);
    masterOutR_->labelsize(12);
    auto outCb = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->mixer_.master().outLeft = self->masterOutL_->value() - 1; // voce 0 = nessuna
        self->mixer_.master().outRight = self->masterOutR_->value() - 1;
        self->publishMixer();
        self->refreshMixerNote();
    };
    masterOutL_->callback(outCb, this);
    masterOutR_->callback(outCb, this);
    masterMute_ = new LitButton(mx + 20, py + 106, mw - 40, 30, "MUTE", fl_rgb_color(230, 40, 40));
    masterMute_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->mixer_.master().mute = self->masterMute_->value() != 0;
        self->publishMixer();
    }, this);
    const int fy = py + 146, fh = py + ph - 6 - fy - 34;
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
    masterPane_->resizable(mixerArea_);
    masterPane_->end();

    // Vista MONITOR 1-4 / MATRICE.
    buildMonitorPane(x, y + kTop, w, h - kTop);

    g->resizable(masterPane_);
    g->end();
    selectMasterView();
    return g;
}

void MainWindow::selectMasterView() {
    masterSelBtn_->value(1);
    for (auto* b : monSelBtn_) b->value(0);
    matrixBtn_->value(0);
    monPane_->hide();
    masterPane_->show();
    mixEqBtn_->deactivate();
    mixHint_->label("MASTER: mix del software, per la registrazione (MIX L/R) e le uscite a destra.");
    if (auto* p = masterPane_->parent()) p->redraw();
}

void MainWindow::refreshMixerNote() {
    const auto& ms = mixer_.master();
    if (!meterMixer_ || !meterMixer_->layout) {
        mixerNoteText_ = "Il Master del software esce sulle uscite scelte a destra.";
    } else if (ms.outLeft < 0 && ms.outRight < 0) {
        mixerNoteText_ = std::string(meterMixer_->name) +
                         ": Master senza uscite (USB 1-4 libere per i ritorni): finisce solo nella registrazione (MIX L/R).";
    } else {
        // Ogni coppia di uscite USB rientra in un canale del mixer (L-8: 1-2 -> CH7, 3-4 -> CH8).
        const auto ch = [&](int o) -> std::string {
            if (o < 0 || o > 3) return {};
            const auto& r = meterMixer_->layout->returns[static_cast<size_t>(o / 2)];
            return r.firstInput < 0 ? std::string() : r.channel;
        };
        const std::string a = ch(ms.outLeft), b = ch(ms.outRight);
        const std::string where = !a.empty() && !b.empty() && a != b ? a + " e " + b : a.empty() ? b : a;
        mixerNoteText_ = std::string(meterMixer_->name) + ": " +
                         (where.empty() ? std::string() : "il Master esce su USB e rientra in " + where + ". ") +
                         "MASTER L/R partono in MUTE per evitare un anello audio.";
    }
    mixerNote_->label(mixerNoteText_.c_str());
    mixerNote_->redraw();
}

void MainWindow::rebuildMixerStrips() {
    // Nomi dei canali dal motore; il modello conserva le impostazioni esistenti.
    std::vector<std::string> names;
    for (unsigned c = 0; c < meterIn_; ++c) names.push_back(engine_.inputChannelName(c));
    mixer_.setChannels(names, meterMixer_);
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
    // Riferimento per "impostazioni modificate": lo stato appena caricato.
    if (!mixerBaselineSet_ && pendingMixerJson_.empty() && mixer_.size() > 0) {
        savedMixerJson_ = mixer_.toJson();
        mixerBaselineSet_ = true;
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
        // Cosa è collegato: icona + etichetta (clic = modifica).
        ui.badge = new SourceBadge(sx + 2, y0 + 35, inner - 4, 24);
        ui.badge->set(ch.source, ch.label);
        ui.badge->callback([](Fl_Widget*, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->editChannelLabel(c->index);
        }, ud);

        ui.pan = new PanKnob(sx + inner / 2 - 26, y0 + 64, 52, 52);
        ui.pan->value(ch.pan);
        ui.pan->tooltip("PAN (doppio clic = centro)");
        ui.pan->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.strip(c->index).pan = static_cast<float>(static_cast<PanKnob*>(w)->value());
            c->win->publishMixer();
        }, ud);

        ui.solo = new LitButton(sx + 6, y0 + 122, inner - 12, 28, "SOLO", fl_rgb_color(240, 200, 40));
        ui.solo->value(ch.solo);
        ui.solo->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.strip(c->index).solo = static_cast<LitButton*>(w)->value() != 0;
            c->win->publishMixer();
        }, ud);
        ui.mute = new LitButton(sx + 6, y0 + 154, inner - 12, 28, "MUTE", fl_rgb_color(230, 40, 40));
        ui.mute->value(ch.mute);
        ui.mute->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->mixer_.strip(c->index).mute = static_cast<LitButton*>(w)->value() != 0;
            c->win->publishMixer();
        }, ud);

        const int fy = y0 + 192, fh = h0 - 192 - 30;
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

    refreshMixerNote();
    publishMixer();
    refreshStageList();
    refreshFxPanel();
    if (stPop_ && stPop_->shown()) {
        if (stPopG_ < mixer_.stripCount()) refreshStagePopup();
        else stPop_->hide();
    }
    redraw();
}

void MainWindow::publishMixer() {
    auto snap = mixer_.snapshot();
    snap.rampSec = rampSec_;  // 10 ms, o la transizione di scena/brano
    engine_.setMixer(snap);
    // Effetti: stesso momento (scene, profili, stato salvato all'avvio).
    publishEffects();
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
        // Modelli con i canali conosciuti; gli altri si usano con "automatico" o "generico".
        modelIds_ = {"auto"};
        std::vector<std::string> modelNames = {"(automatico: dal nome del dispositivo)"};
        for (const auto& p : mixerCatalog())
            if (p.layout) {
                modelIds_.emplace_back(p.id);
                modelNames.push_back(std::string(p.name) + "  [" + std::to_string(p.inputs) + " in / " +
                                     std::to_string(p.outputs) + " out]");
            }
        modelIds_.emplace_back(kGenericMixerId);
        modelNames.push_back("Generico (In 1, In 2...)");
        auto it = std::find(modelIds_.begin(), modelIds_.end(), cfg_.audio.mixerModel);
        if (it == modelIds_.end()) {  // id valido ma senza canali conosciuti (scritto a mano nel file)
            modelIds_.push_back(cfg_.audio.mixerModel);
            const auto* p = findMixerProfile(cfg_.audio.mixerModel);
            modelNames.push_back(p ? p->name : cfg_.audio.mixerModel);
            it = modelIds_.end() - 1;
        }
        fillChoice(model_, modelNames, static_cast<int>(it - modelIds_.begin()));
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
    std::vector<std::string> inLabels = {"(automatico: mixer riconosciuto o predefinito)"};
    std::vector<std::string> outLabels = {"(automatico: stesso dispositivo dell'ingresso)"};
    int inSel = 0, outSel = 0;
    for (const auto& d : devs) {
        if (d.inputs) {
            if (d.name == cfg_.audio.inputDevice) inSel = static_cast<int>(inNames_.size());
            inNames_.push_back(d.name);
            inLabels.push_back(d.name + "  [" + std::to_string(d.inputs) + " in]" + (d.mixer ? std::string("  = ") + d.mixer->name : ""));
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
    if (model_->value() >= 0 && static_cast<size_t>(model_->value()) < modelIds_.size())
        a.mixerModel = modelIds_[static_cast<size_t>(model_->value())];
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
        const auto* mx = st.mixer;
        const auto* wanted = findMixerProfile(cfg_.audio.mixerModel);
        if (mx && st.api != "demo" && mx->id == "zoom-stereo-mix")
            setStatus("Il mixer manda solo il MASTER stereo: per i canali separati metti l'audio USB in Multi Track sul "
                      "mixer e, su Windows, usa l'API asio (driver Zoom).");
        else if (mx && st.inputs < mx->inputs && st.api != "demo")
            // Tipico di WASAPI su Windows: solo due canali.
            setStatus("Attenzione: con l'API " + st.api + " " + mx->name + " mostra solo " + std::to_string(st.inputs) +
                      " ingressi. Per i " + std::to_string(mx->inputs) +
                      " canali separati installa il driver del costruttore e, su Windows, scegli l'API asio.");
        else if (wanted && wanted != mx && st.api != "demo")
            setStatus(std::string("Modello scelto (") + wanted->name + ") diverso dal dispositivo collegato: uso " +
                      (mx ? mx->name : "canali generici"));
        else if (mx && mx->layout && !mx->layout->orderConfirmed)
            setStatus(std::string("Motore audio avviato. ") + mx->name +
                      ": controlla sui meter che ogni canale corrisponda (ordine non documentato da Zoom)");
        else
            setStatus("Motore audio avviato");
    }
    syncChannelLists();
}

// Aggiorna nomi dei canali nei meter e nei menu quando cambia il dispositivo.
void MainWindow::syncChannelLists() {
    const unsigned nIn = engine_.inputChannels(), nOut = engine_.outputChannels();
    const auto st = engine_.status();
    // Anche un cambio di dispositivo con lo stesso numero di canali aggiorna i nomi.
    const std::string devKey = st.api + "|" + st.inputDevice + "|" + st.outputDevice;
    if (nIn == meterIn_ && nOut == meterOut_ && st.mixer == meterMixer_ && devKey == meterDevice_) return;
    meterIn_ = nIn;
    meterOut_ = nOut;
    const bool newModel = st.mixer != meterMixer_;
    meterMixer_ = st.mixer;
    if (monReturnBtn_) {
        monReturnText_ = returnRoutingLabel(meterMixer_);
        monReturnBtn_->label(monReturnText_.c_str());
    }
    meterDevice_ = devKey;
    std::vector<std::string> in, out;
    for (unsigned c = 0; c < nIn; ++c) in.push_back(engine_.inputChannelName(c));
    for (unsigned c = 0; c < nOut; ++c) out.push_back(engine_.outputChannelName(c));
    inMeters_->setChannels(in);
    outMeters_->setChannels(out);
    {
        auto recNames = in;
        recNames.push_back("MIX L");  // Master del software, non gli ingressi MASTER del mixer
        recNames.push_back("MIX R");
        recMeterIn_ = nIn;
        recMeters_->setChannels(recNames);
    }
    // Le scelte precedenti restano (limitate ai canali del nuovo dispositivo).
    fillChoice(toneOut_, out, toneOut_->value());
    fillChoice(latOut_, out, latOut_->value());
    // Modello nuovo: la latenza si ascolta sul suo MASTER L.
    fillChoice(latIn_, in, newModel && meterMixer_ && meterMixer_->layout ? static_cast<int>(meterMixer_->layout->masterLeft) : latIn_->value());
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
    // Con un menu a tendina aperto (Fl::grab) il timer continua a girare: quello che
    // ricostruisce menu o strisce aspetta, o eliminerebbe il widget in uso.
    const bool menuOpen = Fl::grab() != nullptr;
    if (!menuOpen) syncChannelLists();
    // Autosalvataggio dello stato del mixer: ogni modifica è su disco entro
    // pochi secondi, anche se il programma viene chiuso male o aggiornato.
    mixerAutosaveSec_ += kTimerSec;
    if (mixerAutosaveSec_ >= 3.0) {
        mixerAutosaveSec_ = 0.0;
        saveMixerState(false);
    }
    const float dt = static_cast<float>(kTimerSec);
    // STAGE: livello per striscia dalla stessa lettura (la lettura azzera il picco).
    if (stLevel_.size() != mixer_.stripCount()) {
        stLevel_.assign(mixer_.stripCount(), -90.0f);
        stMeter_.assign(mixer_.stripCount(), {});
    }
    auto stageLevel = [&](size_t g, float peak, float rms, bool clip) {
        if (g >= stLevel_.size()) return;
        const float db = peak > 1e-6f ? 20.0f * std::log10(peak) : -90.0f;
        stLevel_[g] = std::max(db, stLevel_[g] - 26.0f * dt);  // caduta 26 dB/s
        stMeter_[g] = {peak, rms, clip};
    };
    for (unsigned c = 0; c < meterIn_; ++c) {
        auto m = engine_.readInputMeter(c); // una sola lettura per entrambe le schermate
        stageLevel(c, m.peak, m.rms, m.clip);
        if (ssWin_) ssWin_->meterInput(c, m.peak, m.rms, m.clip, dt);
        inMeters_->update(c, m.peak, m.rms, m.clip, dt);
        if (c < strips_.size() && strips_[c].global == c) strips_[c].meter->update(0, m.peak, m.rms, m.clip, dt);
        if (c < monStrips_.size() && monStrips_[c].global == c) monStrips_[c].meter->update(0, m.peak, m.rms, m.clip, dt);
        if (c < recMeterIn_) recMeters_->update(c, m.peak, m.rms, m.clip, dt);
        if (c == fxSel_ && fxMeter_) fxMeter_->update(0, m.peak, m.rms, m.clip, dt);
    }
    // Canali virtuali: una lettura per meter, poi le strisce che li mostrano.
    for (unsigned v = 0; v < kVirtualChannels; ++v) {
        auto m = engine_.readVirtualMeter(v);
        const size_t g = mixer_.size() + v;
        stageLevel(g, m.peak, m.rms, m.clip);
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
        if (ssWin_) ssWin_->meterMaster(side, m.peak, m.rms, m.clip, dt);
        remMaster_[side] = std::max(m.peak > 1e-6f ? 20.0f * std::log10(m.peak) : -90.0f, remMaster_[side] - 26.0f * dt);
        if (lvMeters_) lvMeters_->update(side, m.peak, m.rms, m.clip, dt);
        if (recMeters_ && recMeterIn_ + side < recMeters_->channels())
            recMeters_->update(recMeterIn_ + side, m.peak, m.rms, m.clip, dt);
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Settings)]) {
        inMeters_->redraw();
        outMeters_->redraw();
    }
    const bool mixerTab = tabs_->value() == screens_[static_cast<size_t>(Screen::Mixer)];
    if (mixerTab && masterPane_->visible()) {
        for (auto& st : strips_) st.meter->redraw();
        masterMeter_->redraw();
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Spectrum)]) updateSpectrum();
    updateScore();
    updateTuner();
    updateSdCard();
    // Una lettura per bus (la lettura azzera il picco): MONITOR e LIVE insieme.
    for (unsigned b = 0; b < kMonitorBuses && monMeter_; ++b)
        for (unsigned side = 0; side < 2; ++side) {
            if (b != monSel_ && !lvMeters_ && !ssWin_) continue;
            auto m = engine_.readMonitorMeter(b, side);
            if (ssWin_) ssWin_->meterMonitor(b, side, m.peak, m.rms, m.clip, dt);
            remMon_[b][side] = std::max(m.peak > 1e-6f ? 20.0f * std::log10(m.peak) : -90.0f, remMon_[b][side] - 26.0f * dt);
            if (b == monSel_) monMeter_->update(side, m.peak, m.rms, m.clip, dt);
            if (lvMeters_) lvMeters_->update(2 + b * 2 + side, m.peak, m.rms, m.clip, dt);
        }
    if (mixerTab && monPane_->visible()) {
        for (auto& st : monStrips_) st.meter->redraw();
        monMeter_->redraw();
    }
    updateStage();
    updateAntiLarsen();
    updateRecording();
    updateBacking();
    updateEffects();
    if (!menuOpen) {
        updateLive();
        updateUpdates();
    }
    updateRemote();
    updateDevicePopup();
    updateSecondScreen();
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Live)]) updateLiveScreen();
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
    const std::string modelTag = st.mixer ? std::string("  [") + st.mixer->name + "]" : std::string();
    char buf[1024];
    std::snprintf(buf, sizeof buf,
                  "Stato        : %s\nAPI          : %s\nIngresso     : %s%s\nUscita       : %s\n"
                  "Canali       : %u in / %u out\nFormato      : %u Hz, buffer %u\n"
                  "Latenza drv  : %.2f ms\nCarico DSP   : %.1f %%\nOverflow/Underflow : %llu / %llu\n"
                  "Riconnessioni: %llu\nLimiter      : %.1f dB\n%s",
                  engineStateName(st.state), st.api.c_str(), st.inputDevice.c_str(), modelTag.c_str(),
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
    syncAnalyzerSources();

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
                self->syncAnalyzerSources();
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
// MONITOR 1-4 (Fase 5): seconda vista della schermata MIXER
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

void MainWindow::buildMonitorPane(int x, int y, int w, int h) {
    monPane_ = new Fl_Group(x, y, w, h);
    monArea_ = new Fl_Scroll(x, y, w - kBusPanelW, h);
    monArea_->type(Fl_Scroll::HORIZONTAL);
    monArea_->end();

    // Pannello del bus a destra.
    const int px = x + w - kBusPanelW, pw = kBusPanelW - 10;
    auto* panel = new Fl_Group(px, y, pw, h - 6);
    panel->box(FL_FLAT_BOX);
    panel->color(fl_rgb_color(30, 30, 33));
    int yy = y + 6;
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
    // Ritorno sui canali USB del mixer (L-8: 7 e 8), per usare i suoi mix come uscite.
    monReturnText_ = returnRoutingLabel(meterMixer_);
    auto* ret = monReturnBtn_ = new Fl_Button(px + 8, yy, pw - 16, 28, monReturnText_.c_str());
    ret->labelsize(12);
    ret->tooltip("MONITOR 1 -> USB 1-2, MONITOR 2 -> USB 3-4: rientrano in due canali stereo del mixer\n"
                 "(L-8: CH7 e CH8). Sul mixer li alzi nei mix monitor e li abbassi nel MASTER.");
    ret->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyReturnRouting(); }, this);
    yy += 34;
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
    const int fy = yy, fh = y + h - 6 - fy - 34;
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
    monPane_->resizable(monArea_);
    monPane_->end();
}

void MainWindow::applyReturnRouting() {
    if (!meterMixer_ || !meterMixer_->layout || meterMixer_->layout->returns[0].firstInput < 0 || meterOut_ < 2) {
        fl_alert("Il ritorno richiede un mixer Zoom LiveTrak collegato, con i canali separati via USB\n"
                 "(L-8: uscite USB 1-2 -> canale 7, USB 3-4 -> canale 8).\n\n"
                 "Se il mixer è collegato ma non riconosciuto, scegli il modello in SETTINGS > Mixer.");
        return;
    }
    const auto& ret = meterMixer_->layout->returns;
    const std::string a = ret[0].channel, b = ret[1].channel;
    const std::string text = "Impostare il ritorno su " + a + " e " + b + "?\n\n" +
        "- MONITOR 1 esce su USB 1-2 e torna in " + a + ".\n"
        "- MONITOR 2 esce su USB 3-4 e torna in " + b + ".\n"
        "- Da questi due monitor vengono tolti MASTER, " + a + " e " + b + " (anello audio);\n"
        "  se non mandavano ancora nessun ingresso, gli altri canali partono a -6 dB.\n"
        "- Il Master del software e gli altri monitor lasciano le uscite USB 1-4.\n\n"
        "Sul mixer: scegli USB come ingresso di " + a + " e " + b + ", alzali nei mix monitor (L-8: MIX A, B o C)\n"
        "che vuoi usare come uscite, abbassa gli altri canali in quei mix e tieni giù " + a + " e " + b + "\n"
        "nel MASTER. I loro ingressi fisici non sono disponibili in questa modalità.";
    if (fl_choice("%s", "Annulla", "Imposta", nullptr, text.c_str()) != 1) return;
    const unsigned n = mixer_.applyReturnRouting(meterOut_);
    if (n == 0) return;
    rebuildMixerStrips();     // menu delle uscite del Master
    publishMixer();
    rebuildMonitorStrips();
    publishMonitors();
    setStatus(n == 2 ? "Ritorno impostato: MONITOR 1 -> " + a + " (USB 1-2), MONITOR 2 -> " + b +
                           " (USB 3-4). Sul mixer alzali nei mix monitor e abbassali nel MASTER."
                     : "Ritorno impostato solo su " + a + " (USB 1-2): il dispositivo offre 2 uscite.");
}

// Elenco dei mixer e delle interfacce conosciute (pulsante "Modelli..." in SETTINGS).
void MainWindow::showModelList() {
    if (!modelWin_) {
        auto* current = Fl_Group::current();
        Fl_Group::current(nullptr);
        modelWin_ = new Fl_Double_Window(1040, 560, "Modelli conosciuti");
        auto* info = new Fl_Box(16, 10, 1008, 56,
                                "Il programma funziona con qualsiasi interfaccia audio. Con i mixer Zoom LiveTrak conosce anche "
                                "i nomi dei canali, il ritorno USB e la protezione dagli anelli; con gli altri i canali si "
                                "chiamano In 1, In 2... (si possono rinominare in STAGE).");
        info->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
        info->labelsize(13);
        auto* list = new Fl_Hold_Browser(16, 74, 1008, 430);
        static const int widths[] = {330, 110, 130, 0};
        list->column_widths(widths);
        list->column_char('\t');
        list->textsize(13);
        bool first = true;
        DeviceKind kind{};
        for (const auto& p : mixerCatalog()) {
            if (first || p.kind != kind) list->add((std::string("@b@C95") + deviceKindName(p.kind)).c_str());
            first = false;
            kind = p.kind;
            const std::string ch = p.inputs ? std::to_string(p.inputs) + " in / " + std::to_string(p.outputs) + " out"
                                            : std::string("da verificare");
            list->add((std::string("@.   ") + p.name + "\t@." + ch + "\t@." + p.rates + "\t@." + p.note).c_str());
        }
        auto* close = new Fl_Button(924, 514, 100, 32, "Chiudi");
        close->callback([](Fl_Widget*, void* d) { static_cast<Fl_Window*>(d)->hide(); }, modelWin_);
        modelWin_->resizable(list);
        modelWin_->end();
        Fl_Group::current(current);
    }
    modelWin_->position(x_root() + (w() - modelWin_->w()) / 2, y_root() + (h() - modelWin_->h()) / 2);
    modelWin_->show();
}

void MainWindow::selectMonitor(unsigned bus) {
    monSel_ = std::min(bus, kMonitorBuses - 1);
    masterSelBtn_->value(0);
    for (unsigned i = 0; i < kMonitorBuses; ++i) monSelBtn_[i]->value(i == monSel_);
    masterPane_->hide();
    monPane_->show();
    mixEqBtn_->activate();
    mixHint_->label("Mandate pre-fader: il Master e i suoi fader non cambiano i monitor.");
    rebuildMonitorStrips();
    if (auto* p = monPane_->parent()) p->redraw();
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
    auto snap = mixer_.monitorSnapshot();
    snap.rampSec = rampSec_;
    engine_.setMonitors(snap);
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
    auto* alTitle = new Fl_Box(bx, y + 8, 118, 30, "ANTI-LARSEN");
    alTitle->labelfont(FL_HELVETICA_BOLD);
    alTitle->labelsize(13);
    alTitle->labelcolor(fl_rgb_color(255, 90, 70));
    alTitle->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    alMode_ = new Fl_Choice(bx + 124, y + 8, 130, 30);
    alMode_->add("Spento");
    alMode_->add("Assistito");
    alMode_->add("Automatico");
    alMode_->tooltip("Assistito: segnala le frequenze sospette e propone il notch.\n"
                     "Automatico: crea e approfondisce da solo i notch, entro i limiti sotto il grafico.\n"
                     "Nessun rilevamento automatico garantisce l'assenza di Larsen.");
    alMode_->value(static_cast<int>(cfg_.antiLarsen.mode));

    // Altezza: la tabella delle bande prende righe compatte (22-30 px) e il
    // grafico tutto il resto, così non resta schiacciato su schermi bassi.
    const int rowH = std::clamp((h - 44 - 38 - 30 - std::max(220, h * 42 / 100)) / 10, 22, 30);
    const int gy = y + 44, gh = std::max(160, h - 44 - 4 - 34 - 22 - 10 * rowH - 10);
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
    alMaxCut_ = new Fl_Choice(x + 390, sy, 94, 28, "Att. max");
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
    auto* clearAuto = new Fl_Button(x + 494, sy, 100, 28, "Togli auto");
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
    // Schermata ricostruita (ridimensionamento): i testi vanno riassegnati ai nuovi widget.
    alInfoText_.clear();
    alInfoTip_.clear();
    for (auto& t : alApplyText_) t.clear();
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
    for (auto& d : fbInDetect_) d.setSensitivity(al.sensitivity);
    if (al.mode == AntiLarsenMode::Off) {
        for (auto& d : fbDetect_) d.reset();
        for (auto& d : fbInDetect_) d.reset();
        for (auto& s : fbSuspects_) s.clear();
        for (auto& s : fbInSuspects_) s.clear();
        for (auto& s : fbBusView_) s.clear();
        fbOutside_.clear();
    }
    syncAnalyzerSources();
    std::string err;
    if (!saveConfig(paths_.userConfig, cfg_, err)) setStatus("Impostazioni anti-Larsen non salvate: " + err);
    refreshSuspectButtons();
}

// Spettro attivo per un ingresso se lo chiede la schermata SPECTRUM o se
// l'anti-Larsen è acceso (rilevamento sugli ingressi).
void MainWindow::syncAnalyzerSources() {
    const unsigned n = std::min<unsigned>(meterIn_, kMonitorSourceBase);
    const bool al = cfg_.antiLarsen.mode != AntiLarsenMode::Off;
    for (unsigned c = 0; c < kMonitorSourceBase; ++c) {
        const bool spec = c < specState_.size() && specState_[c].on;
        engine_.analyzer().setEnabled(c, c < n && (spec || al));
    }
    engine_.analyzer().setEnabled(kMasterAnalyzerSource, ssWin_ && ssWin_->wantsSpectrum());
}

// Thread GUI, a ogni tick: analizza lo spettro delle 4 uscite monitor e degli
// ingressi fisici.
void MainWindow::updateAntiLarsen() {
    const auto& al = cfg_.antiLarsen;
    if (al.mode == AntiLarsenMode::Off) return;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - fbStart_).count();

    // 1. Ingressi fisici.
    const unsigned nIn = std::min<unsigned>(meterIn_, kMonitorSourceBase);
    bool inputsChanged = false;
    for (unsigned c = 0; c < kMonitorSourceBase; ++c) {
        if (c >= nIn) {
            if (!fbInSuspects_[c].empty()) { fbInSuspects_[c].clear(); inputsChanged = true; }
            continue;
        }
        if (!engine_.analyzer().read(c, specFrame_) || specFrame_.serial == fbInSerial_[c]) continue;
        fbInSerial_[c] = specFrame_.serial;
        fbInDetect_[c].setSensitivity(al.sensitivity);
        fbInDetect_[c].update(specFrame_.avgDb.data(), static_cast<unsigned>(specFrame_.avgDb.size()), specFrame_.fftSize,
                              specFrame_.sampleRate, now,
                                specFrame_.rawDb.size() == specFrame_.avgDb.size() ? specFrame_.rawDb.data() : nullptr);
        auto sus = fbInDetect_[c].suspects();
        if (!sus.empty() || !fbInSuspects_[c].empty()) inputsChanged = true;
        fbInSuspects_[c] = std::move(sus);
    }
    // Quali ingressi arrivano a quali uscite (mandata non nulla e uscita assegnata).
    bool anyInput = false;
    for (const auto& v : fbInSuspects_) anyInput = anyInput || !v.empty();
    MonitorSnapshot snap;
    if (anyInput || inputsChanged) snap = mixer_.monitorSnapshot();
    auto reaches = [&](unsigned b, unsigned c) {
        const auto& o = snap.bus[b];
        return (o.outLeft >= 0 || o.outRight >= 0) && (o.gainL[c] > 0.0f || o.gainR[c] > 0.0f);
    };

    // 2. Uscite monitor: i loro sospetti più quelli degli ingressi che le raggiungono.
    bool eqChanged = false;
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        bool fresh = false;
        if (engine_.analyzer().read(kMonitorSourceBase + b, specFrame_) && specFrame_.serial != fbSerial_[b]) {
            fbSerial_[b] = specFrame_.serial;
            fbDetect_[b].setSensitivity(al.sensitivity);
            fbDetect_[b].update(specFrame_.avgDb.data(), static_cast<unsigned>(specFrame_.avgDb.size()),
                                specFrame_.fftSize, specFrame_.sampleRate, now,
                                specFrame_.rawDb.size() == specFrame_.avgDb.size() ? specFrame_.rawDb.data() : nullptr);
            fbSuspects_[b] = fbDetect_[b].suspects();
            fresh = true;
        }
        if (!fresh && !inputsChanged) continue;
        auto view = fbSuspects_[b];
        if (anyInput)
            for (unsigned c = 0; c < nIn; ++c)
                if (!fbInSuspects_[c].empty() && reaches(b, c)) view = mergeFeedbackCandidates(std::move(view), fbInSuspects_[c]);
        fbBusView_[b] = std::move(view);
        auto& eq = mixer_.monitor(b).eq;
        if (fbAuto_[b].step(eq, fbBusView_[b], al, now)) {
            eqChanged = true;
            if (b == eqSel_) refreshEqPanel();
        }
        // Barra di stato: una volta per ogni nuova frequenza.
        if (!fbBusView_[b].empty() && std::fabs(fbBusView_[b][0].hz - fbAnnounced_[b]) > fbAnnounced_[b] * 0.03f) {
            fbAnnounced_[b] = fbBusView_[b][0].hz;
            char t[128];
            std::snprintf(t, sizeof t, "%s: possibile Larsen a %.0f Hz%s", mixer_.monitor(b).name.c_str(),
                          fbBusView_[b][0].hz, al.mode == AntiLarsenMode::Auto ? " (notch automatico)" : "");
            setStatus(t);
        } else if (fbBusView_[b].empty()) {
            fbAnnounced_[b] = 0;
        }
    }
    if (eqChanged) publishMonitors();

    // 3. Larsen sugli ingressi che non arrivano a nessuna uscita del programma:
    // il fischio passa solo dal mixer (MASTER, mix monitor) e un notch qui non
    // cambierebbe nulla. Lo si dice chiaramente invece di tacere.
    if (inputsChanged) {
        fbOutside_.clear();
        for (unsigned c = 0; c < nIn; ++c) {
            if (fbInSuspects_[c].empty()) { fbInAnnounced_[c] = 0; continue; }
            bool reached = false;
            for (unsigned b = 0; b < kMonitorBuses; ++b) reached = reached || reaches(b, c);
            if (!reached) fbOutside_.push_back({c, fbInSuspects_[c][0].hz});
        }
        // Prima i canali dei microfoni, poi il MASTER (che riceve lo stesso fischio).
        auto isMaster = [&](unsigned c) { return engine_.inputChannelName(c).find("MASTER") != std::string::npos; };
        std::stable_sort(fbOutside_.begin(), fbOutside_.end(),
                         [&](const OutsideLarsen& x, const OutsideLarsen& y) { return !isMaster(x.channel) && isMaster(y.channel); });
        // Un solo messaggio per frequenza nuova.
        for (const auto& o : fbOutside_) {
            if (std::fabs(o.hz - fbInAnnounced_[o.channel]) <= fbInAnnounced_[o.channel] * 0.03f) continue;
            for (const auto& x : fbOutside_)
                if (std::fabs(x.hz - o.hz) <= o.hz * 0.03f) fbInAnnounced_[x.channel] = x.hz;
            char t[256];
            const std::string name = engine_.inputChannelName(o.channel);
            if (isMaster(o.channel))
                std::snprintf(t, sizeof t,
                              "Larsen sul %s a %.0f Hz: esce dal mixer senza passare dal PC, i filtri non possono "
                              "agire. Abbassa sul mixer il canale del microfono o il MASTER.", name.c_str(), o.hz);
            else
                std::snprintf(t, sizeof t,
                              "Larsen su %s a %.0f Hz: arriva alla cassa dal mixer senza passare dal PC, i filtri non "
                              "possono agire. Abbassa gain/fader di %s sul mixer o usa %s.",
                              name.c_str(), o.hz, name.c_str(), returnRoutingLabel(meterMixer_).c_str());
            setStatus(t);
            break;
        }
    }

    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        // Selettore dell'uscita in rosso se ci sono sospetti.
        const Fl_Color c = fbBusView_[b].empty() ? fl_rgb_color(230, 120, 30) : fl_rgb_color(255, 40, 30);
        if (eqSelBtn_[b]->selection_color() != c) {
            eqSelBtn_[b]->selection_color(c);
            eqSelBtn_[b]->labelcolor(fbBusView_[b].empty() ? FL_FOREGROUND_COLOR : fl_rgb_color(255, 90, 70));
            eqSelBtn_[b]->redraw();
        }
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Equalizer)]) refreshSuspectButtons();
}

void MainWindow::refreshSuspectButtons() {
    if (!alInfo_) return;
    const auto& al = cfg_.antiLarsen;
    const auto& sus = fbBusView_[eqSel_];
    const auto& bus = mixer_.monitor(eqSel_);
    const bool noOutput = bus.outLeft < 0 && bus.outRight < 0;
    std::string info, tip;
    bool warn = false;
    if (al.mode == AntiLarsenMode::Off) {
        info = "Anti-Larsen spento";
    } else if (!sus.empty()) {
        info = "Possibile Larsen (" + std::to_string(sus.size()) + "):";
        warn = true;
    } else if (!fbOutside_.empty()) {
        char t[96];
        std::snprintf(t, sizeof t, "%s %.0f Hz: fuori dal PC", engine_.inputChannelName(fbOutside_[0].channel).c_str(),
                      fbOutside_[0].hz);
        info = t;
        tip = "Il Larsen c'è sull'ingresso, ma quel canale non arriva a nessuna uscita del programma:\n"
              "arriva alla cassa direttamente dal mixer (MASTER o mix monitor), dove i filtri del PC non agiscono.\n"
              "Abbassa gain o fader del canale sul mixer, oppure fai passare la cassa dal programma\n"
              "(MONITOR 1/2 con il pulsante " + returnRoutingLabel(meterMixer_) + " e i canali tolti dal MASTER sul mixer).";
        warn = true;
    } else if (noOutput) {
        info = "Senza uscita: EQ inattivo";
        tip = "Questa uscita non è assegnata a nessuna uscita USB: i filtri e i notch non cambiano il suono.\n"
              "Assegna l'uscita in MIXER > MONITOR o usa " + returnRoutingLabel(meterMixer_) + ".";
        warn = true;
    } else {
        info = "Nessuna frequenza sospetta";
    }
    if (info != alInfoText_ || tip != alInfoTip_) {
        alInfoText_ = info;
        alInfoTip_ = tip;
        alInfo_->label(alInfoText_.c_str());
        alInfo_->tooltip(alInfoTip_.empty() ? nullptr : alInfoTip_.c_str());
        alInfo_->labelcolor(warn ? fl_rgb_color(255, 90, 70) : fl_rgb_color(170, 170, 170));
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
    if (!status_) return;  // schermate in costruzione: il testo appare con la barra di stato
    status_->label(statusText_.c_str());
    status_->redraw();
}

// ---------------------------------------------------------------------------
// Schermata EFFECTS: effetti d'insert per ingresso (violino elettrico & co.)
// ---------------------------------------------------------------------------
namespace {
// Descrizione di una manopola: nome, limiti, predefinito, formato, scala, log.
struct KnobSpec {
    const char* name;
    double lo, hi, def;
    const char* fmt;
    double scale;
    bool log;
    const char* tip;
};
struct ModuleSpec {
    const char* title;
    const char* hint;
    Fl_Color color;
    std::vector<KnobSpec> knobs;
};
const std::array<ModuleSpec, 7>& fxModuleSpecs() {
    static const std::array<ModuleSpec, 7> specs = {{
        {"COMPRESSORE", "Livello più costante: l'arco non sparisce nei piano e non esplode nei forte.",
         fl_rgb_color(90, 170, 240),
         {{"Soglia", -60, 0, -24, "%.0f dB", 1, false, "Sopra questo livello il segnale viene compresso"},
          {"Rapporto", 1, 20, 3, "%.1f:1", 1, true, "Quanto comprimere: 2:1 leggero, 8:1 deciso"},
          {"Attacco", 0.5, 100, 10, "%.1f ms", 1, true, "Rapidità di intervento: lento lascia passare l'attacco dell'arco"},
          {"Rilascio", 20, 1000, 150, "%.0f ms", 1, true, "Tempo di ritorno dopo la compressione"},
          {"Guadagno", 0, 24, 0, "+%.1f dB", 1, false, "Recupera il volume tolto dalla compressione"}}},
        {"CORPO ACUSTICO", "Le risonanze della cassa armonica che il piezo non sente.",
         fl_rgb_color(200, 140, 70),
         {{"Corpo", 0, 1, 0.7, "%.0f %%", 100, false, "0 = solo piezo, 100 = solo corpo simulato"},
          {"Misura", 0.8, 1.3, 1.0, "%.2fx", 1, false, "Corpo più grande = risonanze più basse (viola: ~1,15)"},
          {"Risonanza", 0, 1, 0.5, "%.0f %%", 100, false, "Durata delle risonanze del legno"},
          {"Anti-piezo", 0, 1, 0.5, "%.0f %%", 100, false, "Toglie il suono nasale (1,3 kHz) e frizzante (sopra 7 kHz) del pickup"}}},
        {"DRIVE", "Saturazione: valvola = calda, overdrive = graffiante, fuzz = distorto.",
         fl_rgb_color(230, 70, 50),
         {{"Drive", 0, 1, 0.3, "%.0f %%", 100, false, "Quantità di saturazione"},
          {"Tono", 0, 1, 0.5, "%.0f %%", 100, false, "Filtro dopo la saturazione: basso = scuro, alto = aperto"},
          {"Mix", 0, 1, 1.0, "%.0f %%", 100, false, "Parallelo: pulito + saturato"},
          {"Livello", -24, 12, 0, "%+.1f dB", 1, false, "Volume dopo il drive"}}},
        {"TONO", "Equalizzazione finale: calore, presenza, aria.",
         fl_rgb_color(120, 200, 90),
         {{"Taglio", 20, 300, 80, "%.0f Hz", 1, true, "Taglio dei bassi (passa-alto): toglie rimbombo e rumori di manipolazione"},
          {"Calore", -12, 12, 0, "%+.1f dB", 1, false, "Campana a 250 Hz: corpo e calore"},
          {"Presenza", -12, 12, 0, "%+.1f dB", 1, false, "Campana a 2,5 kHz: il violino esce dal mix (+) o si ammorbidisce (-)"},
          {"Aria", -12, 12, 0, "%+.1f dB", 1, false, "Shelving da 8 kHz: brillantezza dell'arco"}}},
        {"CHORUS", "Due voci leggermente mosse: suono più largo, effetto sezione.",
         fl_rgb_color(160, 110, 230),
         {{"Velocità", 0.1, 5, 0.8, "%.2f Hz", 1, true, "Velocità della modulazione"},
          {"Profondità", 0, 1, 0.4, "%.0f %%", 100, false, "Ampiezza della modulazione"},
          {"Mix", 0, 1, 0.35, "%.0f %%", 100, false, "Quantità di effetto"}}},
        {"DELAY", "Eco: corta per lo slapback, lunga per gli assoli e i tappeti.",
         fl_rgb_color(60, 190, 190),
         {{"Tempo", 20, 1500, 350, "%.0f ms", 1, true, "Distanza fra le ripetizioni"},
          {"Ripetizioni", 0, 0.9, 0.3, "%.0f %%", 100, false, "Ritorno: quante volte si ripete"},
          {"Tono", 0, 1, 0.5, "%.0f %%", 100, false, "Ripetizioni più scure (basso) o più chiare (alto)"},
          {"Mix", 0, 1, 0.2, "%.0f %%", 100, false, "Volume delle ripetizioni"}}},
        {"RIVERBERO", "Lo spazio attorno allo strumento: stanza, sala, chiesa.",
         fl_rgb_color(90, 130, 230),
         {{"Ampiezza", 0, 1, 0.6, "%.0f %%", 100, false, "Dimensione dell'ambiente (durata della coda)"},
          {"Smorzam.", 0, 1, 0.5, "%.0f %%", 100, false, "Coda più scura (alto) o più brillante (basso)"},
          {"Pre-delay", 0, 200, 20, "%.0f ms", 1, false, "Pausa prima del riverbero: mantiene chiaro l'attacco"},
          {"Mix", 0, 1, 0.2, "%.0f %%", 100, false, "Quantità di riverbero"}}},
    }};
    return specs;
}

// Puntatori ai valori di FxSettings nell'ordine delle manopole.
std::array<std::vector<float*>, 7> fxValues(FxSettings& f) {
    return {{{&f.comp.thresholdDb, &f.comp.ratio, &f.comp.attackMs, &f.comp.releaseMs, &f.comp.makeupDb},
             {&f.body.mix, &f.body.size, &f.body.resonance, &f.body.piezo},
             {&f.drive.amount, &f.drive.tone, &f.drive.mix, &f.drive.levelDb},
             {&f.tone.lowCutHz, &f.tone.warmthDb, &f.tone.presenceDb, &f.tone.airDb},
             {&f.chorus.rateHz, &f.chorus.depth, &f.chorus.mix},
             {&f.delay.timeMs, &f.delay.feedback, &f.delay.tone, &f.delay.mix},
             {&f.reverb.size, &f.reverb.damping, &f.reverb.preDelayMs, &f.reverb.mix}}};
}
std::array<bool*, 7> fxSwitches(FxSettings& f) {
    return {&f.comp.on, &f.body.on, &f.drive.on, &f.tone.on, &f.chorus.on, &f.delay.on, &f.reverb.on};
}
} // namespace

Fl_Group* MainWindow::buildEffects(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Effects)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    auto cb = [](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readFxControls(); };

    // Riga in alto: canale, accensione della catena, preset.
    int bx = x + 10;
    auto* chLbl = new Fl_Box(bx, y + 8, 60, 30, "Ingresso");
    chLbl->labelsize(13);
    chLbl->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    bx += 62;
    const int chW = std::clamp(w / 7, 150, 240);
    fxChannel_ = new Fl_Choice(bx, y + 8, chW, 30);
    fxChannel_->tooltip("Ingresso a cui applicare gli effetti (es. il canale del violino)");
    fxChannel_->callback([](Fl_Widget* wd, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int v = static_cast<Fl_Choice*>(wd)->value();
        if (v >= 0) self->fxSel_ = static_cast<unsigned>(v);
        if (self->fxPreset_) self->fxPreset_->value(0);
        self->fxPresetNote_.clear();
        self->refreshFxPanel();
    }, this);
    bx += chW + 10;
    fxOn_ = new LitButton(bx, y + 8, 120, 30, "EFFETTI ON", fl_rgb_color(70, 200, 90));
    fxOn_->tooltip("Accende o esclude tutta la catena di questo ingresso (confronto con il suono diretto)");
    fxOn_->callback(cb, this);
    bx += 130;
    auto* pLbl = new Fl_Box(bx, y + 8, 50, 30, "Preset");
    pLbl->labelsize(13);
    pLbl->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    bx += 52;
    const int pW = std::clamp(w / 6, 170, 260);
    fxPreset_ = new Fl_Choice(bx, y + 8, pW, 30);
    fxPreset_->tooltip("Scegli un suono: viene applicato subito all'ingresso");
    fxPreset_->callback([](Fl_Widget* wd, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (self->fxRefreshing_ || self->fxSel_ >= self->mixer_.size()) return;
        const int i = static_cast<Fl_Choice*>(wd)->value();
        const auto& builtin = builtinFxPresets();
        FxSettings fx;
        std::string name, desc;
        if (i >= 1 && static_cast<size_t>(i) <= builtin.size()) {
            fx = builtin[static_cast<size_t>(i - 1)].fx;
            name = builtin[static_cast<size_t>(i - 1)].name;
            desc = builtin[static_cast<size_t>(i - 1)].description;
        } else if (const auto* u = self->selectedFxUserPreset()) {
            fx = u->fx;
            name = u->name;
            desc = u->description;
        } else {
            return;
        }
        self->mixer_.channel(self->fxSel_).fx = fx;
        self->fxPresetNote_ = "Preset \"" + name + "\"" + (desc.empty() ? std::string() : ": " + desc);
        self->refreshFxPanel();
        self->publishEffects();
        self->setStatus("Effetti \"" + name + "\" su " + self->mixer_.channel(self->fxSel_).name);
    }, this);
    bx += pW + 8;
    // Preset personalizzati: nuovo (con nome ed etichetta liberi), aggiorna, rinomina, elimina.
    auto* manage = new Fl_Menu_Button(bx, y + 8, 120, 30, "Miei preset");
    manage->labelsize(12);
    manage->tooltip("Crea un preset personalizzato con il tuo nome e una descrizione,\n"
                    "oppure aggiorna, rinomina o elimina il preset scelto (cartella Profiles/Effetti)");
    manage->add("Salva come nuovo preset...");
    manage->add("Aggiorna il preset scelto");
    manage->add("Rinomina il preset scelto...");
    manage->add("Elimina il preset scelto");
    manage->callback([](Fl_Widget* wd, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->fxPresetAction(static_cast<Fl_Menu_Button*>(wd)->value());
    }, this);
    bx += 128;
    auto* reset = new Fl_Button(bx, y + 8, 90, 30, "Azzera");
    reset->labelsize(12);
    reset->tooltip("Spegne tutti gli effetti di questo ingresso e riporta i valori iniziali");
    reset->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (self->fxSel_ >= self->mixer_.size()) return;
        if (fl_choice("Azzerare gli effetti di %s?", "Annulla", "Azzera", nullptr,
                      self->mixer_.channel(self->fxSel_).name.c_str()) != 1)
            return;
        self->mixer_.channel(self->fxSel_).fx = FxSettings{};
        self->fxPreset_->value(0);
        self->fxPresetNote_.clear();
        self->refreshFxPanel();
        self->publishEffects();
    }, this);

    fxInfo_ = new Fl_Box(x + 10, y + 42, w - 20, 22);
    fxInfo_->labelsize(12);
    fxInfo_->labelcolor(fl_rgb_color(170, 170, 170));
    fxInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    sizeLabels_.push_back(fxInfo_);

    // Pannelli: INGRESSO/USCITA + 7 blocchi, in ordine di elaborazione, su 2 righe da 4.
    const int top = y + 68, gap = 8;
    const int pw = (w - 20 - 3 * gap) / 4;
    const int ph = (h - (top - y) - 8 - gap) / 2;
    auto panelAt = [&](int k, int& px, int& py) {
        px = x + 10 + (k % 4) * (pw + gap);
        py = top + (k / 4) * (ph + gap);
    };
    auto panelBox = [&](int px, int py) {
        auto* bg = new Fl_Box(px, py, pw, ph);
        bg->box(FL_FLAT_BOX);
        bg->color(fl_rgb_color(30, 30, 33));
    };
    auto hintBox = [&](int px, int py, const char* text) {
        auto* hb = new Fl_Box(px + 6, py + ph - 38, pw - 12, 34, text);
        hb->labelsize(11);
        hb->labelcolor(fl_rgb_color(150, 150, 150));
        hb->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
    };
    // Altezza delle manopole: lo spazio fra titolo (e menu) e descrizione.
    auto knobRow = [&](int px, int kyTop, int kyBottom, const std::vector<KnobSpec>& ks, Fl_Color ring,
                       std::vector<FxKnob*>& out) {
        const int n = static_cast<int>(ks.size());
        const int kw = std::min(92, (pw - 8) / 5);  // stessa misura in tutti i pannelli (max 5 manopole)
        const int kh = std::clamp(kyBottom - kyTop, 50, std::max(50, kw + 30));
        const int kx0 = px + (pw - kw * n) / 2;
        const int ky = kyTop + std::max(0, (kyBottom - kyTop - kh) / 2);
        for (int i = 0; i < n; ++i) {
            const auto& s = ks[static_cast<size_t>(i)];
            auto* k = new FxKnob(kx0 + i * kw, ky, kw, kh, s.name, s.lo, s.hi, s.def, s.fmt, s.scale, s.log);
            k->ringColor(ring);
            k->color(fl_rgb_color(30, 30, 33));
            k->labelsize(kw < 60 ? 10 : 11);
            k->tooltip(s.tip);
            k->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readFxControls(); }, this);
            out.push_back(k);
        }
    };

    {   // 0: ingresso e uscita della catena, meter, compressione.
        int px, py;
        panelAt(0, px, py);
        panelBox(px, py);
        auto* t = new Fl_Box(px + 6, py + 4, pw - 12, 28, "INGRESSO / USCITA");
        t->labelfont(FL_HELVETICA_BOLD);
        t->labelsize(13);
        t->labelcolor(fl_rgb_color(230, 230, 230));
        t->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        const int mw = std::clamp(pw / 3, 76, 96);
        const int kw = std::min({92, (pw - mw - 16) / 2, (pw - 8) / 5 + 12});
        const int kh = std::clamp(ph - 36 - 44 - 26, 50, kw + 30);
        fxInput_ = new FxKnob(px + 6, py + 36, kw, kh, "Ingresso", -12, 24, 0, "%+.1f dB");
        fxInput_->color(fl_rgb_color(30, 30, 33));
        fxInput_->tooltip("Guadagno all'ingresso della catena (piezo debole: alza qui)");
        fxInput_->callback(cb, this);
        fxOutput_ = new FxKnob(px + 6 + kw, py + 36, kw, kh, "Uscita", -24, 12, 0, "%+.1f dB");
        fxOutput_->color(fl_rgb_color(30, 30, 33));
        fxOutput_->tooltip("Volume all'uscita della catena (verso Master e monitor)");
        fxOutput_->callback(cb, this);
        fxMeter_ = new LevelMeterBank(px + pw - mw - 6, py + 36, mw, ph - 36 - 44);
        fxMeter_->setChannels({"IN", "FX"});
        fxMeter_->tooltip("IN = segnale diretto dello strumento, FX = dopo gli effetti");
        fxGr_ = new Fl_Box(px + 6, py + 36 + kh + 2, pw - mw - 18, 22);
        fxGr_->labelsize(12);
        fxGr_->labelfont(FL_COURIER_BOLD);
        fxGr_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        hintBox(px, py, "Ordine: compressore, corpo, drive, tono, chorus, delay, riverbero.");
    }
    const auto& specs = fxModuleSpecs();
    for (int m = 0; m < kFxModules; ++m) {
        const auto& sp = specs[static_cast<size_t>(m)];
        int px, py;
        panelAt(m + 1, px, py);
        panelBox(px, py);
        auto& ui = fxUi_[static_cast<size_t>(m)];
        ui.knobs.clear();
        const bool hasType = m == kFxBody || m == kFxDrive;
        ui.on = new LitButton(px + 6, py + 4, hasType ? pw / 2 - 8 : pw - 12, 28, sp.title, sp.color);
        ui.on->tooltip("Accende o spegne questo effetto");
        ui.on->callback([](Fl_Widget* wd, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            // Acceso un effetto con la catena esclusa: si accende anche la catena.
            if (static_cast<LitButton*>(wd)->value() && !self->fxOn_->value()) self->fxOn_->value(1);
            self->readFxControls();
        }, this);
        ui.type = nullptr;
        if (hasType) {
            ui.type = new Fl_Choice(px + pw / 2, py + 4, pw / 2 - 6, 28);
            if (m == kFxBody)
                for (unsigned k = 0; k < static_cast<unsigned>(BodyModel::Count); ++k)
                    ui.type->add(bodyModelName(static_cast<BodyModel>(k)));
            else
                for (unsigned k = 0; k < static_cast<unsigned>(DriveType::Count); ++k)
                    ui.type->add(driveTypeName(static_cast<DriveType>(k)));
            ui.type->value(0);
            ui.type->tooltip(m == kFxBody ? "Modello di cassa armonica" : "Tipo di saturazione");
            ui.type->callback(cb, this);
        }
        knobRow(px, py + 36, py + ph - 40, sp.knobs, sp.color, ui.knobs);
        hintBox(px, py, sp.hint);
    }
    g->end();
    refreshFxPresets();
    refreshFxPanel();
    return g;
}

void MainWindow::refreshFxPresets(const std::string& select) {
    if (!fxPreset_) return;
    fxUserPresets_ = FxPresetStore(paths_.profiles / "Effetti").list();
    const auto& builtin = builtinFxPresets();
    fxRefreshing_ = true;
    fxPreset_->clear();
    fxPreset_->add("(scegli un suono)", 0, nullptr, nullptr, FL_MENU_DIVIDER);
    for (size_t i = 0; i < builtin.size(); ++i)
        fxPreset_->add(menuText(builtin[i].name).c_str(), 0, nullptr, nullptr,
                       i + 1 == builtin.size() && !fxUserPresets_.empty() ? FL_MENU_DIVIDER : 0);
    int sel = 0;
    for (size_t i = 0; i < fxUserPresets_.size(); ++i) {
        // Le etichette dell'utente in fondo, dopo la riga di separazione.
        fxPreset_->add(menuText("» " + fxUserPresets_[i].name).c_str());
        if (!select.empty() && fxUserPresets_[i].name == select) sel = static_cast<int>(builtin.size() + 1 + i);
    }
    fxPreset_->value(sel);
    fxRefreshing_ = false;
}

const FxUserPreset* MainWindow::selectedFxUserPreset() const {
    if (!fxPreset_) return nullptr;
    const int i = fxPreset_->value();
    const size_t b = builtinFxPresets().size();
    if (i <= static_cast<int>(b)) return nullptr;
    const size_t u = static_cast<size_t>(i) - b - 1;
    return u < fxUserPresets_.size() ? &fxUserPresets_[u] : nullptr;
}

namespace {
// Finestra per nome ed etichetta (descrizione) di un preset. true = confermata.
bool presetDialog(const char* title, const char* okLabel, std::string& name, std::string& desc) {
    Fl_Window win(480, 200, title);
    win.set_modal();
    auto* n = new Fl_Input(120, 20, 340, 28, "Nome");
    n->value(name.c_str());
    n->tooltip("Etichetta del preset nel menu (es. \"Violino - ballad\", \"Assolo rock\")");
    auto* ds = new Fl_Input(120, 58, 340, 28, "Descrizione");
    ds->value(desc.c_str());
    ds->tooltip("Facoltativa: compare sopra i pannelli quando scegli il preset");
    auto* hint = new Fl_Box(20, 94, 440, 44,
                            "Il preset salva tutta la catena dell'ingresso scelto: blocchi accesi, "
                            "modelli e manopole. Lo ritrovi nel menu Preset, in fondo, con il segno ».");
    hint->labelsize(12);
    hint->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP);
    int result = 0;
    auto* cancel = new Fl_Button(260, 152, 95, 30, "Annulla");
    auto* ok = new Fl_Return_Button(365, 152, 95, 30, okLabel);
    cancel->callback([](Fl_Widget*, void* r) { *static_cast<int*>(r) = -1; }, &result);
    ok->callback([](Fl_Widget*, void* r) { *static_cast<int*>(r) = 1; }, &result);
    win.end();
    win.show();
    n->take_focus();
    while (win.shown() && result == 0) Fl::wait();
    if (result != 1) return false;
    name = n->value();
    desc = ds->value();
    return true;
}
} // namespace

void MainWindow::fxPresetAction(int action) {
    if (fxSel_ >= std::min<size_t>(mixer_.size(), kPhysicalMaxChannels)) return;
    const FxPresetStore store(paths_.profiles / "Effetti");
    const FxUserPreset* cur = selectedFxUserPreset();
    std::string err;
    if (action == 0) {  // nuovo
        std::string name = cur ? cur->name + " (copia)" : "Il mio violino", desc;
        while (presetDialog("Nuovo preset di effetti", "Salva", name, desc)) {
            bool overwrite = false;
            if (auto old = store.find(name)) {
                const int c = fl_choice("Esiste già il preset \"%s\". Sostituirlo?", "Annulla", "Sostituisci",
                                        "Cambia nome", old->name.c_str());
                if (c == 0) return;
                if (c == 2) continue;
                overwrite = true;
            }
            if (!store.save(name, desc, mixer_.channel(fxSel_).fx, overwrite, err)) {
                fl_alert("Preset non salvato: %s", err.c_str());
                continue;
            }
            fxPresetNote_ = "Preset \"" + name + "\" salvato" + (desc.empty() ? std::string() : ": " + desc);
            refreshFxPresets(store.find(name) ? store.find(name)->name : name);
            refreshFxPanel();
            setStatus("Preset di effetti salvato: " + name);
            return;
        }
        return;
    }
    if (!cur) {
        fl_alert("Scegli prima uno dei tuoi preset (quelli con ») nel menu Preset.\n"
                 "I preset pronti non si possono modificare: usa \"Salva come nuovo preset\".");
        return;
    }
    const FxUserPreset p = *cur;  // copia: la lista viene ricaricata
    if (action == 1) {  // aggiorna con le impostazioni attuali
        if (fl_choice("Sostituire il preset \"%s\" con le impostazioni attuali di %s?", "Annulla", "Aggiorna",
                      nullptr, p.name.c_str(), mixer_.channel(fxSel_).name.c_str()) != 1)
            return;
        if (!store.save(p.name, p.description, mixer_.channel(fxSel_).fx, true, err)) {
            fl_alert("Preset non aggiornato: %s", err.c_str());
            return;
        }
        refreshFxPresets(p.name);
        setStatus("Preset aggiornato: " + p.name);
    } else if (action == 2) {  // rinomina (anche la descrizione)
        std::string name = p.name, desc = p.description;
        if (!presetDialog("Rinomina il preset", "Rinomina", name, desc)) return;
        if (!store.rename(p.name, name, err)) {
            fl_alert("Preset non rinominato: %s", err.c_str());
            return;
        }
        if (desc != p.description) {
            const auto renamed = store.find(name);
            if (!renamed || !store.save(renamed->name, desc, renamed->fx, true, err)) {
                fl_alert("Descrizione non salvata: %s", err.c_str());
                return;
            }
        }
        fxPresetNote_ = "Preset \"" + name + "\"" + (desc.empty() ? std::string() : ": " + desc);
        refreshFxPresets(store.find(name) ? store.find(name)->name : name);
        refreshFxPanel();
        setStatus("Preset rinominato: " + name);
    } else if (action == 3) {  // elimina
        if (fl_choice("Eliminare il preset \"%s\"?", "Annulla", "Elimina", nullptr, p.name.c_str()) != 1) return;
        if (!store.remove(p.name, err)) {
            fl_alert("Preset non eliminato: %s", err.c_str());
            return;
        }
        fxPresetNote_.clear();
        refreshFxPresets();
        refreshFxPanel();
        setStatus("Preset eliminato: " + p.name);
    }
}

void MainWindow::refreshFxPanel() {
    if (!fxChannel_) return;
    fxRefreshing_ = true;
    const size_t n = std::min<size_t>(mixer_.size(), kPhysicalMaxChannels);
    std::vector<std::string> names;
    for (size_t i = 0; i < n; ++i) {
        const auto& c = mixer_.channel(i);
        std::string t = c.name;
        if (!c.label.empty()) t += " - " + c.label;
        if (c.fx.enabled) t += "  [FX]";
        names.push_back(t);
    }
    if (names.empty()) {
        fxChannel_->clear();
        fxChannel_->add("(nessun ingresso)");
        fxChannel_->value(0);
    } else {
        if (fxSel_ == kNoFxSel) {
            // Primo ingresso con effetti; altrimenti il primo strumento (non i MASTER L/R del mixer).
            fxSel_ = 0;
            for (size_t i = n; i-- > 0;)
                if (mixer_.channel(i).name.rfind("MASTER", 0) != 0) fxSel_ = static_cast<unsigned>(i);
            for (size_t i = n; i-- > 0;)
                if (mixer_.channel(i).fx.enabled) fxSel_ = static_cast<unsigned>(i);
        }
        fxSel_ = std::min<unsigned>(fxSel_, static_cast<unsigned>(names.size() - 1));
        fillChoice(fxChannel_, names, static_cast<int>(fxSel_));
    }
    if (n == 0) fxSel_ = kNoFxSel;
    FxSettings fx = fxSel_ < n ? mixer_.channel(fxSel_).fx : FxSettings{};
    fxOn_->value(fx.enabled);
    fxInput_->value(fx.inputDb);
    fxOutput_->value(fx.outputDb);
    const auto vals = fxValues(fx);
    const auto sw = fxSwitches(fx);
    for (size_t m = 0; m < fxUi_.size(); ++m) {
        auto& ui = fxUi_[m];
        if (!ui.on) continue;
        ui.on->value(*sw[m]);
        for (size_t k = 0; k < ui.knobs.size() && k < vals[m].size(); ++k) ui.knobs[k]->value(*vals[m][k]);
    }
    if (fxUi_[kFxBody].type) fxUi_[kFxBody].type->value(static_cast<int>(fx.body.model));
    if (fxUi_[kFxDrive].type) fxUi_[kFxDrive].type->value(static_cast<int>(fx.drive.type));
    fxInfoText_ = n == 0 ? "Nessun ingresso disponibile: avvia il motore audio (SETTINGS)."
                  : !fxPresetNote_.empty() ? mixer_.channel(fxSel_).name + " - " + fxPresetNote_
                         : "Effetti su " + mixer_.channel(fxSel_).name +
                               ": vanno al Master e ai monitor. Registrazione, SPECTRUM e anti-Larsen usano il segnale diretto.";
    fxInfo_->label(fxInfoText_.c_str());
    fxRefreshing_ = false;
    if (auto* p = fxChannel_->parent()) p->redraw();
}

void MainWindow::readFxControls() {
    if (fxRefreshing_ || fxSel_ >= std::min<size_t>(mixer_.size(), kPhysicalMaxChannels)) return;
    FxSettings& fx = mixer_.channel(fxSel_).fx;
    const bool wasOn = fx.enabled;
    fx.enabled = fxOn_->value() != 0;
    fx.inputDb = static_cast<float>(fxInput_->value());
    fx.outputDb = static_cast<float>(fxOutput_->value());
    const auto vals = fxValues(fx);
    const auto sw = fxSwitches(fx);
    for (size_t m = 0; m < fxUi_.size(); ++m) {
        auto& ui = fxUi_[m];
        *sw[m] = ui.on->value() != 0;
        for (size_t k = 0; k < ui.knobs.size() && k < vals[m].size(); ++k)
            *vals[m][k] = static_cast<float>(ui.knobs[k]->value());
    }
    if (const int t = fxUi_[kFxBody].type->value(); t >= 0) fx.body.model = static_cast<BodyModel>(t);
    if (const int t = fxUi_[kFxDrive].type->value(); t >= 0) fx.drive.type = static_cast<DriveType>(t);
    sanitizeFx(fx);
    if (wasOn != fx.enabled) refreshFxPanel();  // [FX] nel menu degli ingressi
    publishEffects();
}

void MainWindow::publishEffects() { engine_.setEffects(mixer_.fxSnapshot()); }

void MainWindow::updateEffects() {
    if (!fxMeter_) return;
    const bool visible = tabs_->value() == screens_[static_cast<size_t>(Screen::Effects)];
    if (!visible) return;
    const float dt = static_cast<float>(kTimerSec);
    // IN arriva dalla lettura comune degli ingressi (onTimer); OUT da qui.
    if (fxSel_ < mixer_.size() && mixer_.channel(fxSel_).fx.enabled) {
        const auto m = engine_.readFxMeter(fxSel_);
        fxMeter_->update(1, m.peak, m.rms, m.clip, dt);
    } else {
        fxMeter_->update(1, 0, 0, false, dt);
    }
    fxMeter_->redraw();
    const float gr = fxSel_ < kPhysicalMaxChannels ? engine_.fxGainReduction(fxSel_) : 0.0f;
    fxGrShown_ = std::min(gr, fxGrShown_ + 20.0f * dt);  // risale lentamente per essere leggibile
    char buf[48];
    const bool compOn = fxSel_ < mixer_.size() && mixer_.channel(fxSel_).fx.enabled && mixer_.channel(fxSel_).fx.comp.on;
    if (compOn) std::snprintf(buf, sizeof buf, "Compr. %5.1f dB", fxGrShown_);
    else std::snprintf(buf, sizeof buf, "Compr. spento");
    if (fxGrText_ != buf) {
        fxGrText_ = buf;
        fxGr_->label(fxGrText_.c_str());
        fxGr_->redraw();
    }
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
    if (recRoot_.empty()) recRoot_ = paths_.recordings;  // poi la cartella scelta dall'utente

    const int lx = x + 30;
    // Colonna sinistra disegnata in FLUID (ui/ZoomL8Panels.fl).
    const int panelH = std::max(620, h - 10);  // altezza finale, vedi SETTINGS
    auto* ui = new RecordingPanelUI(lx, y, 600, panelH);  // si aggiunge da solo a g
    recBtn_ = ui->recBtn;
    recPause_ = ui->recPause;
    recStop_ = ui->recStop;
    recTime_ = ui->recTime;
    recName_ = ui->recName;
    recFolder_ = ui->recFolder;
    recFolderBtn_ = ui->recFolderBtn;
    recFormat_ = ui->recFormat;
    recInputs_ = ui->recInputs;
    recMaster_ = ui->recMaster;
    recMonitors_ = ui->recMonitors;
    recBacking_ = ui->recBacking;
    recClick_ = ui->recClick;
    recInfoBox_ = ui->recInfoBox;
    recInfoBox_->size(600, y + panelH - recInfoBox_->y());
    ui->init_sizes();
    recBtn_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (self->recording_) self->recBtn_->value(1);  // già in corso: si ferma con STOP
        else self->startRecording();
    }, this);
    recPause_->callback([](Fl_Widget* wd, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (!self->recording_) {
            static_cast<LitButton*>(wd)->value(0);
            return;
        }
        self->engine_.recorder().setPaused(static_cast<LitButton*>(wd)->value() != 0);
    }, this);
    recStop_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->stopRecording(); }, this);
    recName_->value(defaultSessionName().c_str());
    ui->newName->callback([](Fl_Widget*, void* d) {
        static_cast<MainWindow*>(d)->recName_->value(defaultSessionName().c_str());
    }, this);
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
    recFormat_->value(0);
    for (size_t i = 0; i < std::size(kRecFormats); ++i)
        if (kRecFormats[i] == cfg_.recording.format) recFormat_->value(static_cast<int>(i));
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
    copyIfExists(paths_.userConfig, dir / "Configurazione" / "user.json", warn);
    if (mixer_.size() > 0) {
        // Stato in uso del mixer (anche se non ancora salvato).
        std::ofstream mj(dir / "Configurazione" / "mixer.json", std::ios::binary | std::ios::trunc);
        mj << mixer_.toJson();
        if (!mj) warn += " mixer.json non copiato.";
    }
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
    // Il tempo serve anche a LIVE, al telefono e al secondo monitor: sempre aggiornato.
    const double secs = st.sampleRate ? static_cast<double>(st.frames) / st.sampleRate : 0.0;
    const std::string t = hms(recording_ ? secs : 0.0);
    if (t != recTimeText_) {
        recTimeText_ = t;
        recTime_->label(recTimeText_.c_str());
        recTime_->redraw();
    }
    if (tabs_->value() != screens_[static_cast<size_t>(Screen::Recording)]) return;

    // REC lampeggia in pausa.
    if (recording_ && st.state == Recorder::State::Paused) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        recBtn_->showState((ms / 500) % 2 == 0);
    } else {
        recBtn_->showState(recording_);
    }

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
    if (btLastDir_.empty()) btLastDir_ = paths_.root.string();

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
                            "TRACCIA 1-8 e CLICK nel MIXER (Master e monitor).\n"
                            "Il click parte in MUTE nel Master.");
    note->labelsize(12);
    note->labelcolor(fl_rgb_color(170, 170, 170));
    note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP);
    g->resizable(g);  // ridimensionamento proporzionale con la finestra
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
    // Stretto: inizio e fine del loop su una seconda riga sotto i comandi.
    const bool narrow = w < 1020;
    const int rangeRow = narrow ? 36 : 0;
    const int wh = std::max(60, h - 34 - 48 - extra - rangeRow - 8);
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
    const int timeW = narrow ? std::clamp(w - 276 - 88, 150, 300) : 300;
    ui.time = new Fl_Box(x + 276, ty, timeW, 40);
    ui.time->box(FL_FLAT_BOX);
    ui.time->color(fl_rgb_color(18, 18, 20));
    ui.time->labelfont(FL_COURIER_BOLD);
    ui.time->labelsize(16);
    ui.time->labelcolor(fl_rgb_color(235, 235, 235));
    ui.loop = new LitButton(x + 284 + timeW, ty, 80, 40, "LOOP", fl_rgb_color(110, 170, 240));
    // Riga dei punti: accanto ai comandi, o sotto (da x + 50) se la finestra è stretta.
    const int rx = narrow ? x + 50 - 724 : x, ry = narrow ? ty + 46 : ty;
    ui.start = new Fl_Value_Input(rx + 724, ry + 6, 80, 28, "Inizio");
    auto* setStart = new Fl_Button(rx + 806, ry + 6, 42, 28, "qui");
    setStart->tooltip("Inizio = posizione attuale");
    ui.end = new Fl_Value_Input(rx + 890, ry + 6, 80, 28, "Fine");
    auto* setEnd = new Fl_Button(rx + 972, ry + 6, 42, 28, "qui");
    setEnd->tooltip("Fine = posizione attuale (0 = fine del brano)");
    for (auto* v : {ui.start, ui.end}) {
        v->range(0, 36000);
        v->step(0.01);
        v->value(0);
        v->labelsize(12);
    }
    if (multi) {
        ui.tracks = new Fl_Box(x, ty + 46 + rangeRow, w, extra - 4);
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
    loadPlayerFiles(k, files);
}

bool MainWindow::loadPlayerFiles(unsigned k, const std::vector<std::filesystem::path>& files) {
    auto& ui = bt_[k];
    std::string err, warn;
    if (!ui.player->load(files, err, &warn)) {
        setStatus("Base non caricata: " + err);
        return false;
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
                    std::string n = utf8Prefix(t.name, 12);
                    if (t.channels == 2) n += c ? " R" : " L";
                    strip.name = n;
                    btAutoName_[v] = n;
                    if (t.channels == 2) strip.pan = c ? 1.0f : -1.0f;
                }
            }
    }
    startWaveform(k);
    refreshPlayerPanel(k);
    rebuildMixerStrips();
    rebuildMonitorStrips();
    setStatus(std::string(k == 1 ? "Multitraccia caricata: " : "Base caricata: ") +
              std::to_string(ui.player->tracks().size()) + " file" + (warn.empty() ? "" : "  | " + warn));
    return true;
}

// Forma d'onda in un thread (la decodifica completa può richiedere secondi).
void MainWindow::startWaveform(unsigned k) {
    auto& ui = bt_[k];
    ui.waveCancel = true;
    if (ui.waveThread.joinable()) ui.waveThread.join();
    ui.waveCancel = false;
    ui.waveDone = false;
    ui.wave->setPeaks({});
    std::vector<std::filesystem::path> files;
    for (const auto& t : ui.player->tracks()) files.push_back(t.path);
    if (files.empty()) return;
    ui.wave->setMessage("Calcolo della forma d'onda...");
    const double total = ui.player->duration();
    ui.waveThread = std::thread([&ui, files, total] {
        std::vector<float> all;
        std::string err;
        for (const auto& f : files) {
            std::vector<float> p;
            if (!computeWaveform(f, 2000, p, err, &ui.waveCancel)) continue;
            // Le tracce più corte occupano solo la loro parte del brano.
            AudioFileReader r;
            std::string e2;
            const double dur = r.open(f, e2) ? r.info().seconds() : 0.0;
            const size_t used = total > 0 ? std::min<size_t>(2000, static_cast<size_t>(2000 * dur / total + 0.5)) : 2000;
            if (all.empty()) all.assign(2000, 0.0f);
            for (size_t i = 0; i < used; ++i) all[i] = std::max(all[i], p[std::min<size_t>(1999, i * 2000 / std::max<size_t>(1, used))]);
        }
        ui.wavePeaks = std::move(all);
        ui.waveDone = true;
    });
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
        if (ui.play->showState(playing)) {  // non durante un clic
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

// ---------------------------------------------------------------------------
// Fase 9: SONG PROFILES, SCENES, SETLIST
// ---------------------------------------------------------------------------
namespace {
constexpr unsigned kTransitions[] = {50, 100, 250, 500};

// Le righe di Fl_Browser che iniziano con '@' sono comandi di formato.
std::string browserText(const std::string& s) { return "@." + s; }

std::string askName(const char* question, const std::string& def) {
    const char* r = fl_input("%s", def.c_str(), question);
    if (!r) return {};
    std::string n = r;
    while (!n.empty() && std::isspace(static_cast<unsigned char>(n.back()))) n.pop_back();
    while (!n.empty() && std::isspace(static_cast<unsigned char>(n.front()))) n.erase(n.begin());
    return n;
}

bool sameFiles(const PlayerSetup& a, const PlayerSetup& b) { return a.files == b.files; }

// Confronto delle modifiche: niente data di salvataggio, niente percorso base.
std::string comparable(SongProfile p) {
    p.modified.clear();
    return profileToJson(p, {});
}

LitButton* bigButton(int x, int y, int w, int h, const char* label, Fl_Color c) {
    auto* b = new LitButton(x, y, w, h, label, c);
    b->type(FL_NORMAL_BUTTON);  // pulsante a pressione (l'accensione la decide il programma)
    b->labelsize(16);
    b->labelfont(FL_HELVETICA_BOLD);
    return b;
}
} // namespace

float MainWindow::transitionSec() const {
    return static_cast<float>(std::clamp(cfg_.live.transitionMs, 50u, 500u)) / 1000.0f;
}

std::string MainWindow::selectedProfile() const {
    const int v = pfList_ ? pfList_->value() : 0;
    if (v <= 0) return {};
    const char* t = pfList_->text(v);
    return t && std::strlen(t) > 2 ? std::string(t + 2) : std::string();
}

// Stato attuale dell'applicazione come profilo (nome, LOCK e scene dal profilo aperto).
SongProfile MainWindow::captureProfile() const {
    SongProfile p = cur_;
    p.mixerJson = mixer_.toJson();
    p.analyzer = cfg_.analyzer;
    p.antiLarsen = cfg_.antiLarsen;
    p.recording = cfg_.recording;
    p.click = cfg_.click;
    p.score = scoreSetup_;
    for (unsigned k = 0; k < 2; ++k) {
        const BackingPlayer* pl = bt_[k].player;
        PlayerSetup& ps = k == 0 ? p.backing : p.multitrack;
        const auto tracks = pl->tracks();
        if (tracks.empty()) {
            // File del profilo non trovati (disco esterno scollegato...): restano
            // nel profilo, così un salvataggio non li perde.
            const PlayerSetup& old = k == 0 ? cur_.backing : cur_.multitrack;
            SongProfile probe;
            (k == 0 ? probe.backing : probe.multitrack) = old;
            if (old.files.empty() || missingFiles(probe).empty()) ps = PlayerSetup{};
            continue;
        }
        ps.files.clear();
        for (const auto& t : tracks) ps.files.push_back(t.path);
        ps.startSec = std::round(pl->startPoint() * 1000.0) / 1000.0;
        const double end = pl->endPoint();
        ps.endSec = end < pl->duration() - 1e-6 ? std::round(end * 1000.0) / 1000.0 : 0.0;
        ps.loop = pl->loop();
    }
    return p;
}

SceneData MainWindow::captureScene(const std::string& name) const {
    const auto p = captureProfile();
    SceneData sc;
    sc.name = name;
    sc.mixerJson = p.mixerJson;
    sc.click = p.click;
    sc.backing = p.backing;
    sc.multitrack = p.multitrack;
    sc.backing.files.clear();     // i file sono del brano, la scena ricorda solo i punti
    sc.multitrack.files.clear();
    return sc;
}

void MainWindow::markProfileSaved() {
    savedJson_ = comparable(captureProfile());
    dirty_ = false;
    if (pfList_) pfList_->deselect();  // la lista evidenzia il profilo aperto
    refreshProfileInfo();
}

// Mixer e monitor con la rampa della transizione scelta (50-500 ms).
void MainWindow::applyMixerState(const std::string& mixerJson, bool keepStage) {
    if (mixerJson.empty()) return;
    // Le scene cambiano livelli e routing, non cosa è collegato né dove sta.
    std::vector<ChannelStrip> before;
    if (keepStage)
        for (size_t g = 0; g < mixer_.stripCount(); ++g) before.push_back(mixer_.strip(g));
    std::string err;
    if (!mixer_.fromJson(mixerJson, err)) {
        setStatus("Mixer del profilo non applicato: " + err);
        return;
    }
    for (size_t g = 0; g < before.size() && g < mixer_.stripCount(); ++g) {
        auto& s = mixer_.strip(g);
        s.label = before[g].label;
        s.source = before[g].source;
        s.stageX = before[g].stageX;
        s.stageY = before[g].stageY;
    }
    for (unsigned b = 0; b < kMonitorBuses; ++b) fbAuto_[b].reset();  // le bande del profilo non sono "automatiche"
    rampSec_ = transitionSec();
    rebuildMixerStrips();
    rebuildMonitorStrips();
    refreshEqPanel();
    refreshMonitorPanel();
    rampSec_ = 0.01f;
}

// Riporta nei controlli le impostazioni di cfg_ (FFT, anti-Larsen, registrazione, click).
void MainWindow::applySettingsFromConfig() {
    fftSize_->value(nearestIndex(kFftSizes, cfg_.analyzer.fftSize));
    fftAvg_->value(nearestIndex(kAvgChoices, cfg_.analyzer.averagingMs));
    fftHold_->value(nearestIndex(kHoldChoices, cfg_.analyzer.peakHoldSec));
    applyAnalyzerControls();
    const auto& al = cfg_.antiLarsen;
    alMode_->value(static_cast<int>(al.mode));
    alSens_->value(al.sensitivity < 0.34f ? 0 : al.sensitivity > 0.66f ? 2 : 1);
    alMaxFilters_->value(std::clamp(static_cast<int>(al.maxAutoFilters), 1, 8) - 1);
    static const float kCuts[] = {-6, -9, -12, -15, -18, -24, -30};
    int cut = 0;
    for (int i = 0; i < 7; ++i)
        if (std::fabs(kCuts[i] - al.maxCutDb) < std::fabs(kCuts[cut] - al.maxCutDb)) cut = i;
    alMaxCut_->value(cut);
    applyAntiLarsenControls();
    if (!recording_) {
        for (size_t i = 0; i < std::size(kRecFormats); ++i)
            if (kRecFormats[i] == cfg_.recording.format) recFormat_->value(static_cast<int>(i));
        recInputs_->value(cfg_.recording.inputs);
        recMaster_->value(cfg_.recording.master);
        recMonitors_->value(cfg_.recording.monitors);
        recBacking_->value(cfg_.recording.backing);
        recClick_->value(cfg_.recording.click);
    }
    const auto& ck = cfg_.click;
    ckOn_->value(ck.enabled);
    ckFollow_->value(ck.followPlayer);
    ckBpm_->value(ck.bpm);
    ckMeter_->value(static_cast<int>(std::clamp(ck.beatsPerBar, 1u, 12u)) - 1);
    ckAccent_->value(ck.accent);
    ckLevel_->value(ck.levelDb);
    ckOffset_->value(ck.offsetSec);
    applyClickControls();  // salva anche la configurazione
}

// I pannelli BACKING TRACK seguono lo slot attivo del motore.
void MainWindow::followActiveSlot() {
    for (unsigned k = 0; k < 2; ++k) {
        auto& ui = bt_[k];
        BackingPlayer* p = k == 0 ? &engine_.backing() : &engine_.multitrack();
        if (ui.player == p) continue;
        ui.waveCancel = true;
        if (ui.waveThread.joinable()) ui.waveThread.join();
        ui.player = p;
        startWaveform(k);
        refreshPlayerPanel(k);
    }
}

// Cambio di brano: le basi vanno nello slot non attivo (o ci sono già, se
// precaricate), poi lo slot diventa attivo e il brano precedente si dissolve.
void MainWindow::applyProfile(const SongProfile& p) {
    const int target = 1 - engine_.activeSlot();
    std::string warn;
    const bool preloaded = preload_.ready && preload_.name == p.name && sameFiles(preload_.backing, p.backing) &&
                           sameFiles(preload_.multitrack, p.multitrack);
    for (unsigned k = 0; k < 2; ++k) {
        BackingPlayer& pl = k == 0 ? engine_.backingSlot(target) : engine_.multitrackSlot(target);
        const PlayerSetup& ps = k == 0 ? p.backing : p.multitrack;
        if (!preloaded) {
            std::vector<std::filesystem::path> files;
            std::error_code ec;
            for (const auto& f : ps.files)
                if (std::filesystem::is_regular_file(f, ec)) files.push_back(f);
                else warn += (warn.empty() ? "" : ", ") + f.filename().string() + " mancante";
            if (files.empty()) pl.unload();
            else {
                std::string err, w;
                if (!pl.load(files, err, &w)) warn += (warn.empty() ? "" : ", ") + err;
            }
        }
        if (pl.state() != BackingPlayer::State::Empty) {
            pl.setRange(ps.startSec, ps.endSec, ps.loop);
            pl.stop();  // al punto di inizio, fermo
        }
    }
    preload_ = Preload{};
    engine_.setActiveSlot(target, transitionSec());
    switchedAt_ = std::chrono::steady_clock::now();
    followActiveSlot();

    cfg_.analyzer = p.analyzer;
    cfg_.antiLarsen = p.antiLarsen;
    cfg_.recording = p.recording;
    cfg_.click = p.click;
    applySettingsFromConfig();
    btAutoName_ = {};  // i nomi delle tracce sono quelli salvati nel profilo
    applyMixerState(p.mixerJson);
    // Spartito del brano (o nessuno).
    scoreSetup_ = p.score;
    if (p.score.file.empty()) clearScore();
    else if (!loadScoreFile(p.score.file, true)) {
        clearScore();
        warn += (warn.empty() ? "" : ", ") + p.score.file.filename().string() + " non letto";
    }
    scoreSetup_.follow = p.score.follow;
    refreshScorePanel();
    readScoreControls();

    cur_ = p;
    haveProfile_ = true;
    cfg_.live.lastProfile = p.name;
    std::string err;
    saveConfig(paths_.userConfig, cfg_, err);
    markProfileSaved();
    if (p.autoPlay) {
        if (engine_.backing().state() != BackingPlayer::State::Empty) engine_.backing().play();
        if (engine_.multitrack().state() != BackingPlayer::State::Empty) engine_.multitrack().play();
    }
    refreshScenes();
    refreshSetlist();
    setStatus("Brano: " + p.name + (preloaded ? " (precaricato)" : "") + (warn.empty() ? "" : "  | " + warn));
}

void MainWindow::applyScene(size_t index) {
    if (!haveProfile_ || index >= cur_.scenes.size()) return;
    const SceneData sc = cur_.scenes[index];
    cfg_.click = sc.click;
    applySettingsFromConfig();
    applyMixerState(sc.mixerJson, true);
    for (unsigned k = 0; k < 2; ++k) {
        BackingPlayer* pl = bt_[k].player;
        if (pl->state() == BackingPlayer::State::Empty) continue;
        const PlayerSetup& ps = k == 0 ? sc.backing : sc.multitrack;
        pl->setRange(ps.startSec, ps.endSec, ps.loop);
        if (pl->state() != BackingPlayer::State::Playing) pl->seek(pl->startPoint());
        refreshPlayerPanel(k);
    }
    cur_.activeScene = static_cast<int>(index);
    refreshScenes();
    setStatus("Scena: " + sc.name);
}

// Prima di lasciare un profilo modificato: salva (autosalvataggio) o chiede.
bool MainWindow::confirmLeaveProfile() {
    if (!haveProfile_ || !dirty_ || cur_.locked) return true;
    if (cfg_.live.autosave) return saveProfile(true) || true;
    const int r = fl_choice("Il profilo %s ha modifiche non salvate.", "Annulla", "Salva", "Scarta", cur_.name.c_str());
    if (r == 0) return false;
    if (r == 1) return saveProfile(false);
    return true;
}

bool MainWindow::openProfile(const std::string& name) {
    SongProfile p;
    std::string err;
    std::vector<std::string> warn;
    if (!profiles_->load(name, p, err, &warn)) {
        setStatus("Profilo non caricato: " + err);
        return false;
    }
    applyProfile(p);
    if (!warn.empty()) setStatus("Brano " + p.name + ": " + warn.front() + (warn.size() > 1 ? " (+altri)" : ""));
    refreshProfileList();
    return true;
}

bool MainWindow::saveProfile(bool quiet) {
    if (!haveProfile_) return false;
    SongProfile p = captureProfile();
    std::string err;
    if (!profiles_->save(p, err)) {
        if (!quiet || !cur_.locked) setStatus("Profilo non salvato: " + err);
        return false;
    }
    profiles_->load(p.name, cur_, err);
    markProfileSaved();
    if (!quiet) setStatus("Profilo salvato: " + p.name);
    refreshProfileList();
    return true;
}

Fl_Group* MainWindow::buildProfiles(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::SongProfiles)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    if (!profiles_) profiles_ = std::make_unique<ProfileStore>(paths_.profiles / "Songs");
    if (!setlists_) setlists_ = std::make_unique<SetlistStore>(paths_.setlists);

    sectionTitle(x + 10, y + 6, 340, "PROFILI DEI BRANI");
    pfList_ = new Fl_Hold_Browser(x + 10, y + 34, 340, h - 44);
    pfList_->textsize(15);
    pfList_->callback([](Fl_Widget*, void* d) {
        if (Fl::event_clicks()) {  // doppio clic: apre il brano
            auto* self = static_cast<MainWindow*>(d);
            const auto n = self->selectedProfile();
            if (!n.empty() && self->confirmLeaveProfile()) self->openProfile(n);
        }
    }, this);

    const int bx = x + 370;
    pfTitle_ = new Fl_Box(bx, y + 6, w - bx - 10, 40);
    pfTitle_->labelsize(24);
    pfTitle_->labelfont(FL_HELVETICA_BOLD);
    pfTitle_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    struct B {
        const char* label;
        const char* tip;
        void (*fn)(MainWindow*);
    };
    static const B buttons[] = {
        {"CARICA", "Apre il brano selezionato (doppio clic nella lista)",
         [](MainWindow* s) {
             const auto n = s->selectedProfile();
             if (n.empty()) return s->setStatus("Seleziona un profilo nella lista");
             if (s->confirmLeaveProfile()) s->openProfile(n);
         }},
        {"SALVA", "Salva lo stato attuale nel profilo aperto (copia di sicurezza in Backup/)",
         [](MainWindow* s) {
             if (!s->haveProfile_) return s->setStatus("Nessun profilo aperto: usa NUOVO o SALVA CON NOME");
             s->saveProfile(false);
         }},
        {"NUOVO", "Crea un profilo dallo stato attuale (mixer, monitor, EQ, basi, click...)",
         [](MainWindow* s) {
             const auto n = askName("Nome del nuovo brano:", "");
             if (n.empty()) return;
             SongProfile p = s->captureProfile();
             p.scenes.clear();
             p.activeScene = -1;
             p.locked = false;
             p.autoPlay = false;
             std::string err;
             if (!s->profiles_->saveAs(p, n, err)) return s->setStatus(err);
             s->cur_ = p;
             s->haveProfile_ = true;
             s->cfg_.live.lastProfile = p.name;
             s->markProfileSaved();
             s->refreshProfileList();
             s->refreshScenes();
             s->setStatus("Nuovo profilo: " + p.name);
         }},
        {"SALVA CON NOME", "Salva lo stato attuale come nuovo profilo (non sovrascrive)",
         [](MainWindow* s) {
             const auto n = askName("Salva con nome:", s->haveProfile_ ? s->cur_.name + " copia" : "");
             if (n.empty()) return;
             SongProfile p = s->captureProfile();
             std::string err;
             if (!s->profiles_->saveAs(p, n, err)) return s->setStatus(err);
             s->cur_ = p;
             s->haveProfile_ = true;
             s->cfg_.live.lastProfile = p.name;
             s->markProfileSaved();
             s->refreshProfileList();
             s->setStatus("Profilo salvato come " + p.name);
         }},
        {"DUPLICA", "Copia il profilo selezionato con un altro nome",
         [](MainWindow* s) {
             const auto src = s->selectedProfile();
             if (src.empty()) return s->setStatus("Seleziona un profilo nella lista");
             const auto n = askName("Nome della copia:", src + " copia");
             std::string err;
             if (n.empty()) return;
             if (!s->profiles_->duplicate(src, n, err)) return s->setStatus(err);
             s->refreshProfileList();
         }},
        {"RINOMINA", "Rinomina il profilo selezionato (aggiorna le scalette aperte)",
         [](MainWindow* s) {
             const auto src = s->selectedProfile();
             if (src.empty()) return s->setStatus("Seleziona un profilo nella lista");
             const auto n = askName("Nuovo nome:", src);
             std::string err;
             if (n.empty()) return;
             if (!s->profiles_->rename(src, n, err)) return s->setStatus(err);
             const auto real = sanitizeSessionName(n);
             if (s->haveProfile_ && s->cur_.name == src) {
                 s->cur_.name = real;
                 s->cfg_.live.lastProfile = real;
             }
             for (auto& song : s->setlist_.songs)
                 if (song == src) {
                     song = real;
                     s->setlistDirty_ = true;
                 }
             s->refreshProfileList();
             s->refreshSetlist();
         }},
        {"ELIMINA", "Elimina il profilo selezionato (spostato in Backup/, recuperabile)",
         [](MainWindow* s) {
             const auto n = s->selectedProfile();
             if (n.empty()) return s->setStatus("Seleziona un profilo nella lista");
             if (fl_choice("Eliminare il profilo %s?\n(Il file viene spostato in Backup/.)", "Annulla", "Elimina", nullptr,
                           n.c_str()) != 1)
                 return;
             std::string err;
             if (!s->profiles_->remove(n, err)) return s->setStatus(err);
             if (s->haveProfile_ && s->cur_.name == n) s->haveProfile_ = false;
             s->refreshProfileList();
             s->refreshProfileInfo();
             s->refreshScenes();
         }},
        {"ESPORTA", "Copia il profilo selezionato con le sue basi in una cartella",
         [](MainWindow* s) {
             const auto n = s->selectedProfile();
             if (n.empty()) return s->setStatus("Seleziona un profilo nella lista");
             Fl_Native_File_Chooser fc;
             fc.title("Cartella di destinazione");
             fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
             if (fc.show() != 0 || !fc.filename() || !*fc.filename()) return;
             std::filesystem::path out;
             std::string err;
             if (!s->profiles_->exportTo(n, fc.filename(), out, err)) return s->setStatus("Esportazione non riuscita: " + err);
             s->setStatus("Profilo esportato in " + out.string());
         }},
        {"IMPORTA", "Importa un profilo esportato (con le basi accanto, in Audio/)",
         [](MainWindow* s) {
             Fl_Native_File_Chooser fc;
             fc.title("Profilo da importare");
             fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
             fc.filter("Profilo\t*.json");
             if (fc.show() != 0 || !fc.filename() || !*fc.filename()) return;
             std::string name, err;
             if (!s->profiles_->importFrom(fc.filename(), name, err)) return s->setStatus("Importazione non riuscita: " + err);
             s->refreshProfileList();
             s->setStatus("Profilo importato: " + name);
         }},
    };
    int by = y + 56;
    for (size_t i = 0; i < std::size(buttons); ++i) {
        auto* b = new Fl_Button(bx + static_cast<int>(i % 3) * 172, by + static_cast<int>(i / 3) * 46, 164, 40, buttons[i].label);
        b->labelfont(FL_HELVETICA_BOLD);
        b->tooltip(buttons[i].tip);
        b->callback([](Fl_Widget* wd, void* d) {
            const auto* bb = static_cast<const B*>(wd->user_data());
            (void)bb;
            (void)d;
        });
        // user_data contiene il pulsante della tabella; la finestra si ricava dal genitore.
        b->user_data(const_cast<B*>(&buttons[i]));
        b->callback([](Fl_Widget* wd, void* d) {
            auto* self = static_cast<MainWindow*>(wd->window());
            static_cast<const B*>(d)->fn(self);
        }, const_cast<B*>(&buttons[i]));
    }
    by += 3 * 46 + 6;
    pfLock_ = new LitButton(bx, by, 164, 40, "LOCK", fl_rgb_color(230, 70, 60));
    pfLock_->labelfont(FL_HELVETICA_BOLD);
    pfLock_->tooltip("Profilo bloccato: niente salvataggi (nemmeno automatici), rinomina o eliminazione");
    pfLock_->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if (!s->haveProfile_) {
            s->pfLock_->value(0);
            return s->setStatus("Nessun profilo aperto");
        }
        std::string err;
        const bool lock = !s->cur_.locked;
        if (lock && s->dirty_) s->saveProfile(true);  // le ultime modifiche entrano nel profilo bloccato
        if (!s->profiles_->setLocked(s->cur_.name, lock, err)) return s->setStatus(err);
        s->profiles_->load(s->cur_.name, s->cur_, err);
        s->markProfileSaved();
        s->refreshProfileList();
    }, this);

    pfTrans_ = new Fl_Choice(bx + 300, by + 6, 110, 30, "Transizione");
    for (unsigned t : kTransitions) pfTrans_->add((std::to_string(t) + " ms").c_str());
    pfTrans_->value(nearestIndex(kTransitions, cfg_.live.transitionMs));
    pfTrans_->tooltip("Durata del passaggio di volumi, mandate e basi al cambio di scena o di brano");
    pfAutoPlay_ = new Fl_Check_Button(bx + 420, by + 6, 200, 30, "Base in AUTOPLAY");
    pfAutoPlay_->tooltip("La base del brano parte da sola quando il brano viene richiamato");
    by += 46;
    pfAutosave_ = new Fl_Check_Button(bx, by, 240, 30, "Salvataggio automatico ogni");
    pfAutosave_->value(cfg_.live.autosave);
    pfAutosaveSec_ = new Fl_Value_Input(bx + 246, by, 60, 30);
    pfAutosaveSec_->range(15, 600);
    pfAutosaveSec_->step(5);
    pfAutosaveSec_->value(cfg_.live.autosaveSec);
    auto* sec = new Fl_Box(bx + 310, by, 30, 30, "s");
    sec->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    auto liveCb = [](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        auto& l = s->cfg_.live;
        l.transitionMs = kTransitions[std::clamp(s->pfTrans_->value(), 0, 3)];
        l.autosave = s->pfAutosave_->value() != 0;
        l.autosaveSec = static_cast<unsigned>(std::clamp(s->pfAutosaveSec_->value(), 15.0, 600.0));
        s->pfAutosaveSec_->value(l.autosaveSec);
        std::string err;
        if (!saveConfig(s->paths_.userConfig, s->cfg_, err)) s->setStatus("Impostazioni non salvate: " + err);
    };
    for (Fl_Widget* wd : std::initializer_list<Fl_Widget*>{pfTrans_, pfAutosave_, pfAutosaveSec_}) wd->callback(liveCb, this);
    pfAutoPlay_->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if (s->haveProfile_) s->cur_.autoPlay = s->pfAutoPlay_->value() != 0;  // il profilo risulta modificato
    }, this);
    by += 44;
    pfInfo_ = new Fl_Box(bx, by, w - bx - 10, y + h - by - 10);
    pfInfo_->box(FL_FLAT_BOX);
    pfInfo_->color(fl_rgb_color(30, 31, 34));
    pfInfo_->labelfont(FL_COURIER);
    pfInfo_->labelsize(14);
    pfInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_CLIP);
    g->resizable(pfInfo_);
    g->end();
    refreshProfileList();
    refreshProfileInfo();
    return g;
}

void MainWindow::refreshProfileList() {
    if (!pfList_) return;
    const auto sel = selectedProfile();
    pfList_->clear();
    int line = 0, i = 0;
    for (const auto& n : profiles_->list()) {
        ++i;
        const bool open = haveProfile_ && n == cur_.name;
        pfList_->add(((open ? "> " : "  ") + n).c_str());
        if (n == sel || (sel.empty() && open)) line = i;
    }
    if (line) pfList_->value(line);
    // Elenco per l'aggiunta alla scaletta.
    if (slAdd_) {
        slAddNames_ = profiles_->list();
        fillChoice(slAdd_, slAddNames_, slAdd_->value());
    }
    refreshProfileInfo();
}

void MainWindow::refreshProfileInfo() {
    if (!pfInfo_) return;
    pfTitleText_ = haveProfile_ ? cur_.name + (dirty_ ? "  *" : "") : "Nessun profilo aperto";
    pfTitle_->label(pfTitleText_.c_str());
    pfTitle_->labelcolor(haveProfile_ && cur_.locked ? fl_rgb_color(230, 90, 80) : fl_rgb_color(235, 235, 235));
    pfLock_->value(haveProfile_ && cur_.locked);
    pfAutoPlay_->value(haveProfile_ && cur_.autoPlay);
    std::string t;
    if (!haveProfile_) {
        t = "Crea un profilo con NUOVO: memorizza mixer, Master, monitor, routing,\n"
            "EQ e notch, basi (file, punti, loop), click, FFT, anti-Larsen e\n"
            "registrazione. Doppio clic su un brano per richiamarlo.";
    } else {
        auto line = [&](const std::string& a, const std::string& b) { t += a + std::string(a.size() < 14 ? 14 - a.size() : 0, ' ') + b + "\n"; };
        line("Stato", cur_.locked ? "BLOCCATO (LOCK)" : dirty_ ? "modificato, non salvato" : "salvato");
        line("Salvato il", cur_.modified.empty() ? "-" : cur_.modified);
        line("Scene", std::to_string(cur_.scenes.size()));
        line("Click", std::to_string(static_cast<int>(cur_.click.bpm)) + " BPM, " + std::to_string(cur_.click.beatsPerBar) + "/4" +
                          (cur_.click.enabled ? "" : " (spento)"));
        auto files = [](const PlayerSetup& ps) {
            std::string s;
            for (const auto& f : ps.files) s += (s.empty() ? "" : ", ") + f.filename().string();
            return s.empty() ? std::string("-") : s;
        };
        line("Base", files(cur_.backing));
        line("Multitraccia", files(cur_.multitrack));
        const auto miss = missingFiles(cur_);
        if (!miss.empty()) line("MANCANTI", std::to_string(miss.size()) + " file (es. " + miss.front().string() + ")");
        line("Copie", std::to_string(profiles_->backups(cur_.name).size()) + " in " + (profiles_->dir() / "Backup").string());
        line("File", profiles_->fileOf(cur_.name).string());
    }
    pfInfoText_ = t;
    pfInfo_->label(pfInfoText_.c_str());
    if (auto* p = pfInfo_->parent()) p->redraw();
}

Fl_Group* MainWindow::buildScenes(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Scenes)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    scTitle_ = new Fl_Box(x + 10, y + 6, w - 20, 34);
    scTitle_->labelsize(20);
    scTitle_->labelfont(FL_HELVETICA_BOLD);
    scTitle_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    scList_ = new Fl_Hold_Browser(x + 10, y + 46, 300, h - 56);
    scList_->textsize(15);
    scList_->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if (Fl::event_clicks() && s->scList_->value() > 0) s->applyScene(static_cast<size_t>(s->scList_->value() - 1));
    }, this);

    auto sel = [](MainWindow* s) { return s->scList_->value() - 1; };
    struct B {
        const char* label;
        const char* tip;
        void (*fn)(MainWindow*, int);
    };
    static const B buttons[] = {
        {"NUOVA", "Memorizza lo stato attuale come nuova scena del brano",
         [](MainWindow* s, int) {
             if (!s->haveProfile_) return s->setStatus("Apri o crea prima un profilo (SONG PROFILES)");
             const auto n = askName("Nome della scena:", "SCENA " + std::to_string(s->cur_.scenes.size() + 1));
             if (n.empty()) return;
             s->cur_.scenes.push_back(s->captureScene(n));
             s->cur_.activeScene = static_cast<int>(s->cur_.scenes.size()) - 1;
             s->refreshScenes();
         }},
        {"AGGIORNA", "Sostituisce la scena selezionata con lo stato attuale",
         [](MainWindow* s, int i) {
             if (i < 0) return s->setStatus("Seleziona una scena");
             s->cur_.scenes[static_cast<size_t>(i)] = s->captureScene(s->cur_.scenes[static_cast<size_t>(i)].name);
             s->refreshScenes();
         }},
        {"RICHIAMA", "Applica la scena selezionata (con la transizione scelta)",
         [](MainWindow* s, int i) {
             if (i >= 0) s->applyScene(static_cast<size_t>(i));
         }},
        {"RINOMINA", "Rinomina la scena selezionata",
         [](MainWindow* s, int i) {
             if (i < 0) return;
             const auto n = askName("Nuovo nome della scena:", s->cur_.scenes[static_cast<size_t>(i)].name);
             if (!n.empty()) s->cur_.scenes[static_cast<size_t>(i)].name = n;
             s->refreshScenes();
         }},
        {"ELIMINA", "Elimina la scena selezionata",
         [](MainWindow* s, int i) {
             if (i < 0) return;
             if (fl_choice("Eliminare la scena %s?", "Annulla", "Elimina", nullptr, s->cur_.scenes[static_cast<size_t>(i)].name.c_str()) != 1)
                 return;
             s->cur_.scenes.erase(s->cur_.scenes.begin() + i);
             s->cur_.activeScene = -1;
             s->refreshScenes();
         }},
        {"SU", "Sposta la scena prima",
         [](MainWindow* s, int i) {
             if (i <= 0) return;
             std::swap(s->cur_.scenes[static_cast<size_t>(i)], s->cur_.scenes[static_cast<size_t>(i - 1)]);
             s->cur_.activeScene = -1;
             s->refreshScenes();
             s->scList_->value(i);
         }},
        {"GIU'", "Sposta la scena dopo",
         [](MainWindow* s, int i) {
             if (i < 0 || i + 1 >= static_cast<int>(s->cur_.scenes.size())) return;
             std::swap(s->cur_.scenes[static_cast<size_t>(i)], s->cur_.scenes[static_cast<size_t>(i + 1)]);
             s->cur_.activeScene = -1;
             s->refreshScenes();
             s->scList_->value(i + 2);
         }},
    };
    const int bx = x + 324;
    // Passo dei pulsanti: 106 px, meno se la finestra è stretta (tutti visibili).
    const int nb = static_cast<int>(std::size(buttons));
    const int step = std::min(106, (x + w - 10 - bx + 6) / nb);
    for (size_t i = 0; i < std::size(buttons); ++i) {
        auto* b = new Fl_Button(bx + static_cast<int>(i) * step, y + 46, step - 6, 36, buttons[i].label);
        b->labelfont(FL_HELVETICA_BOLD);
        if (step < 100) b->labelsize(12);
        b->tooltip(buttons[i].tip);
        b->callback([](Fl_Widget* wd, void* d) {
            auto* self = static_cast<MainWindow*>(wd->window());
            const int i = self->scList_->value() - 1;
            static_cast<const B*>(d)->fn(self, self->haveProfile_ ? i : -1);
        }, const_cast<B*>(&buttons[i]));
    }
    (void)sel;

    // Pulsanti grandi: una scena per pulsante, più PREV/NEXT.
    const int gy = y + 100, gw = w - (bx - x) - 10;
    const int bw = (gw - 3 * 10) / 4, bh = std::clamp((h - 100 - 90) / 2 - 10, 60, 140);
    for (unsigned i = 0; i < kSceneButtons; ++i) {
        auto* b = bigButton(bx + static_cast<int>(i % 4) * (bw + 10), gy + static_cast<int>(i / 4) * (bh + 10), bw, bh, "",
                            fl_rgb_color(240, 150, 40));
        b->labelsize(20);
        b->callback([](Fl_Widget* wd, void* d) {
            static_cast<MainWindow*>(wd->window())->applyScene(reinterpret_cast<uintptr_t>(d));
        }, reinterpret_cast<void*>(static_cast<uintptr_t>(i)));
        scBig_[i] = b;
    }
    const int ny = gy + 2 * (bh + 10);
    auto* prev = bigButton(bx, ny, bw * 2 + 10, 70, "@<  SCENA PRECEDENTE", fl_rgb_color(110, 170, 240));
    auto* next = bigButton(bx + 2 * (bw + 10), ny, bw * 2 + 10, 70, "SCENA SUCCESSIVA  @>", fl_rgb_color(110, 170, 240));
    prev->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if (s->haveProfile_ && !s->cur_.scenes.empty()) s->applyScene(static_cast<size_t>(std::max(0, s->cur_.activeScene - 1)));
    }, this);
    next->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if (s->haveProfile_ && !s->cur_.scenes.empty())
            s->applyScene(static_cast<size_t>(std::min(static_cast<int>(s->cur_.scenes.size()) - 1, s->cur_.activeScene + 1)));
    }, this);
    auto* note = new Fl_Box(bx, ny + 80, gw, 40,
                            "Una scena ricorda volumi, pan, mute, solo, monitor, routing, EQ e notch, click e punti delle basi.\n"
                            "Le scene fanno parte del profilo del brano: salva il profilo (o lascia l'autosalvataggio).");
    note->labelsize(12);
    note->labelcolor(fl_rgb_color(170, 170, 170));
    note->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP);
    g->resizable(g);  // ridimensionamento proporzionale con la finestra
    g->end();
    refreshScenes();
    return g;
}

void MainWindow::refreshScenes() {
    if (!scList_) return;
    scTitleText_ = haveProfile_ ? "Scene di: " + cur_.name : "Nessun profilo aperto (SONG PROFILES)";
    scTitle_->label(scTitleText_.c_str());
    const int keep = scList_->value();
    scList_->clear();
    const auto& sc = cur_.scenes;
    for (size_t i = 0; haveProfile_ && i < sc.size(); ++i)
        scList_->add(browserText((static_cast<int>(i) == cur_.activeScene ? "> " : "  ") + std::to_string(i + 1) + ". " + sc[i].name).c_str());
    if (keep > 0 && keep <= scList_->size()) scList_->value(keep);
    for (unsigned i = 0; i < kSceneButtons; ++i) {
        auto* b = scBig_[i];
        if (haveProfile_ && i < sc.size()) {
            scBigText_[i] = menuText(sc[i].name);
            b->label(sc[i].name.c_str());
            b->copy_label(sc[i].name.c_str());
            b->value(static_cast<int>(i) == cur_.activeScene);
            b->activate();
        } else {
            b->label("");
            b->value(0);
            b->deactivate();
        }
    }
    if (auto* p = scList_->parent()) p->redraw();
}

Fl_Group* MainWindow::buildSetlist(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Setlist)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    // Colonna 1: file delle scalette.
    sectionTitle(x + 10, y + 6, 240, "SCALETTE");
    slFiles_ = new Fl_Hold_Browser(x + 10, y + 34, 240, h - 34 - 150);
    slFiles_->textsize(14);
    struct B {
        const char* label;
        void (*fn)(MainWindow*);
    };
    auto fileName = [](MainWindow* s) -> std::string {
        const int v = s->slFiles_->value();
        const char* t = v > 0 ? s->slFiles_->text(v) : nullptr;
        return t && std::strlen(t) > 2 ? std::string(t + 2) : std::string();
    };
    (void)fileName;
    static const B fileButtons[] = {
        {"NUOVA",
         [](MainWindow* s) {
             const auto n = askName("Nome della scaletta:", "");
             if (n.empty()) return;
             if (s->setlists_->exists(n)) return s->setStatus("Esiste già una scaletta con questo nome: " + sanitizeSessionName(n));
             Setlist fresh;
             fresh.name = sanitizeSessionName(n);
             std::string err;
             if (!s->setlists_->save(fresh, err)) return s->setStatus(err);
             s->setlist_ = fresh;
             s->songIdx_ = -1;
             s->setlistDirty_ = false;
             s->rememberSetlist();
             s->refreshSetlistFiles();
             s->refreshSetlist();
         }},
        {"APRI",
         [](MainWindow* s) {
             const int v = s->slFiles_->value();
             const char* t = v > 0 ? s->slFiles_->text(v) : nullptr;
             if (!t || std::strlen(t) <= 2) return s->setStatus("Seleziona una scaletta");
             Setlist sl;
             std::string err;
             if (!s->setlists_->load(t + 2, sl, err)) return s->setStatus(err);
             s->setlist_ = sl;
             s->songIdx_ = -1;
             s->setlistDirty_ = false;
             s->preload_ = Preload{};
             s->rememberSetlist();
             s->refreshSetlistFiles();
             s->refreshSetlist();
         }},
        {"SALVA",
         [](MainWindow* s) {
             if (s->setlist_.name.empty()) {
                 const auto n = askName("Nome della scaletta:", "");
                 if (n.empty()) return;
                 if (s->setlists_->exists(n))
                     return s->setStatus("Esiste già una scaletta con questo nome: " + sanitizeSessionName(n));
                 s->setlist_.name = sanitizeSessionName(n);
             }
             std::string err;
             if (!s->setlists_->save(s->setlist_, err)) return s->setStatus(err);
             s->setlistDirty_ = false;
             s->rememberSetlist();
             s->refreshSetlistFiles();
             s->refreshSetlist();
             s->setStatus("Scaletta salvata: " + s->setlist_.name);
         }},
        {"RINOMINA",
         [](MainWindow* s) {
             if (s->setlist_.name.empty()) return;
             const auto n = askName("Nuovo nome della scaletta:", s->setlist_.name);
             std::string err;
             if (n.empty()) return;
             if (!s->setlists_->rename(s->setlist_.name, n, err)) return s->setStatus(err);
             s->setlist_.name = sanitizeSessionName(n);
             s->rememberSetlist();
             s->refreshSetlistFiles();
             s->refreshSetlist();
         }},
        {"ELIMINA",
         [](MainWindow* s) {
             if (s->setlist_.name.empty()) return;
             if (fl_choice("Eliminare la scaletta %s?\n(I profili dei brani restano.)", "Annulla", "Elimina", nullptr,
                           s->setlist_.name.c_str()) != 1)
                 return;
             std::string err;
             if (!s->setlists_->remove(s->setlist_.name, err)) return s->setStatus(err);
             s->setlist_ = Setlist{};
             s->songIdx_ = -1;
             s->refreshSetlistFiles();
             s->refreshSetlist();
         }},
        {"ESPORTA PROGETTO",
         [](MainWindow* s) {
             if (s->setlist_.songs.empty()) return s->setStatus("Scaletta vuota");
             Fl_Native_File_Chooser fc;
             fc.title("Cartella di destinazione del progetto");
             fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
             if (fc.show() != 0 || !fc.filename() || !*fc.filename()) return;
             std::filesystem::path out;
             std::string err;
             if (!s->setlists_->exportProject(s->setlist_, *s->profiles_, fc.filename(), out, err))
                 return s->setStatus("Esportazione non riuscita: " + err);
             s->setStatus("Progetto esportato in " + out.string());
         }},
    };
    for (size_t i = 0; i < std::size(fileButtons); ++i) {
        auto* b = new Fl_Button(x + 10 + static_cast<int>(i % 2) * 122, y + h - 144 + static_cast<int>(i / 2) * 46, 118, 40,
                                fileButtons[i].label);
        b->labelsize(i == 5 ? 11 : 14);
        b->labelfont(FL_HELVETICA_BOLD);
        b->callback([](Fl_Widget* wd, void* d) { static_cast<const B*>(d)->fn(static_cast<MainWindow*>(wd->window())); },
                    const_cast<B*>(&fileButtons[i]));
    }

    // Colonna 2: brani della scaletta.
    const int sx = x + 266, sw = 360;
    slTitle_ = new Fl_Box(sx, y + 6, sw, 24);
    slTitle_->labelfont(FL_HELVETICA_BOLD);
    slTitle_->labelsize(15);
    slTitle_->labelcolor(fl_rgb_color(240, 130, 30));
    slTitle_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    slSongs_ = new Fl_Hold_Browser(sx, y + 34, sw, h - 34 - 104);
    slSongs_->textsize(16);
    slSongs_->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if (Fl::event_clicks() && s->slSongs_->value() > 0) s->gotoSong(s->slSongs_->value() - 1);
    }, this);
    slAdd_ = new Fl_Choice(sx, y + h - 98, sw - 106, 40);
    slAdd_->tooltip("Profilo da aggiungere alla scaletta");
    auto* add = new Fl_Button(sx + sw - 100, y + h - 98, 100, 40, "AGGIUNGI");
    add->labelfont(FL_HELVETICA_BOLD);
    add->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        const int v = s->slAdd_->value();
        if (v < 0 || v >= static_cast<int>(s->slAddNames_.size())) return s->setStatus("Nessun profilo da aggiungere");
        const int at = s->slSongs_->value() > 0 ? s->slSongs_->value() : static_cast<int>(s->setlist_.songs.size());
        s->setlist_.songs.insert(s->setlist_.songs.begin() + at, s->slAddNames_[static_cast<size_t>(v)]);
        if (s->songIdx_ >= at) ++s->songIdx_;
        s->setlistDirty_ = true;
        s->refreshSetlist();
        s->slSongs_->value(at + 1);
    }, this);
    static const B songButtons[] = {
        {"TOGLI",
         [](MainWindow* s) {
             const int i = s->slSongs_->value() - 1;
             if (i < 0) return;
             s->setlist_.songs.erase(s->setlist_.songs.begin() + i);
             if (s->songIdx_ == i) s->songIdx_ = -1;
             else if (s->songIdx_ > i) --s->songIdx_;
             s->setlistDirty_ = true;
             s->refreshSetlist();
         }},
        {"SU",
         [](MainWindow* s) {
             const int i = s->slSongs_->value() - 1;
             if (i <= 0) return;
             std::swap(s->setlist_.songs[static_cast<size_t>(i)], s->setlist_.songs[static_cast<size_t>(i - 1)]);
             if (s->songIdx_ == i) s->songIdx_ = i - 1;
             else if (s->songIdx_ == i - 1) s->songIdx_ = i;
             s->setlistDirty_ = true;
             s->refreshSetlist();
             s->slSongs_->value(i);
         }},
        {"GIU'",
         [](MainWindow* s) {
             const int i = s->slSongs_->value() - 1;
             if (i < 0 || i + 1 >= static_cast<int>(s->setlist_.songs.size())) return;
             std::swap(s->setlist_.songs[static_cast<size_t>(i)], s->setlist_.songs[static_cast<size_t>(i + 1)]);
             if (s->songIdx_ == i) s->songIdx_ = i + 1;
             else if (s->songIdx_ == i + 1) s->songIdx_ = i;
             s->setlistDirty_ = true;
             s->refreshSetlist();
             s->slSongs_->value(i + 2);
         }},
    };
    for (size_t i = 0; i < std::size(songButtons); ++i) {
        auto* b = new Fl_Button(sx + static_cast<int>(i) * 122, y + h - 52, 116, 40, songButtons[i].label);
        b->labelfont(FL_HELVETICA_BOLD);
        b->callback([](Fl_Widget* wd, void* d) { static_cast<const B*>(d)->fn(static_cast<MainWindow*>(wd->window())); },
                    const_cast<B*>(&songButtons[i]));
    }

    // Colonna 3: navigazione per il concerto.
    const int nx = sx + sw + 16, nw = w - (nx - x) - 10;
    sectionTitle(nx, y + 6, nw, "IN SCENA");
    slNow_ = new Fl_Box(nx, y + 34, nw, 90);
    slNow_->box(FL_FLAT_BOX);
    slNow_->color(fl_rgb_color(30, 31, 34));
    slNow_->labelsize(26);
    slNow_->labelfont(FL_HELVETICA_BOLD);
    slNow_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
    slNext_ = new Fl_Box(nx, y + 130, nw, 60);
    slNext_->box(FL_FLAT_BOX);
    slNext_->color(fl_rgb_color(30, 31, 34));
    slNext_->labelsize(17);
    slNext_->labelcolor(fl_rgb_color(170, 200, 225));
    slNext_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
    const int bh = std::clamp((h - 210 - 20) / 3, 60, 120);
    auto* prev = bigButton(nx, y + 200, nw / 2 - 5, bh, "@<  PREV SONG", fl_rgb_color(110, 170, 240));
    auto* next = bigButton(nx + nw / 2 + 5, y + 200, nw - nw / 2 - 5, bh, "NEXT SONG  @>", fl_rgb_color(110, 170, 240));
    auto* load = bigButton(nx, y + 210 + bh, nw, bh, "CARICA IL BRANO SELEZIONATO", fl_rgb_color(240, 150, 40));
    auto* play = bigButton(nx, y + 220 + 2 * bh, nw, bh, "@>  PLAY / PAUSA BASE", fl_rgb_color(70, 190, 90));
    prev->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        s->gotoSong(setlistPrevious(s->setlist_, s->songIdx_ < 0 ? 1 : s->songIdx_));
    }, this);
    next->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        s->gotoSong(setlistNext(s->setlist_, s->songIdx_));
    }, this);
    load->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if (s->slSongs_->value() > 0) s->gotoSong(s->slSongs_->value() - 1);
    }, this);
    play->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        for (auto* p : {&s->engine_.backing(), &s->engine_.multitrack()}) {
            if (p->state() == BackingPlayer::State::Empty) continue;
            if (p->state() == BackingPlayer::State::Playing) p->pause();
            else p->play();
        }
    }, this);
    for (auto* b : {prev, next, load, play}) b->when(FL_WHEN_RELEASE);
    g->resizable(g);  // ridimensionamento proporzionale con la finestra
    g->end();
    refreshSetlistFiles();
    refreshSetlist();
    return g;
}

// Scaletta da riaprire al prossimo avvio.
void MainWindow::rememberSetlist() {
    cfg_.live.lastSetlist = setlist_.name;
    std::string err;
    if (!saveConfig(paths_.userConfig, cfg_, err)) setStatus("Impostazioni non salvate: " + err);
}

void MainWindow::refreshSetlistFiles() {
    if (!slFiles_) return;
    slFiles_->clear();
    int i = 0;
    for (const auto& n : setlists_->list()) {
        ++i;
        const bool open = n == setlist_.name;
        slFiles_->add(((open ? "> " : "  ") + n).c_str());
        if (open) slFiles_->value(i);
    }
}

void MainWindow::refreshSetlist() {
    if (!slSongs_) return;
    slTitleText_ = setlist_.name.empty() ? std::string("BRANI (scaletta non salvata)")
                                         : "BRANI DI " + upper(setlist_.name) + (setlistDirty_ ? "  *" : "");
    slTitle_->label(slTitleText_.c_str());
    const int keep = slSongs_->value();
    slSongs_->clear();
    for (size_t i = 0; i < setlist_.songs.size(); ++i) {
        const auto& n = setlist_.songs[i];
        const bool exists = profiles_->exists(n);
        const bool now = static_cast<int>(i) == songIdx_;
        std::string line = std::string(now ? "@b" : "") + (exists ? "" : "@C1") + "@." + (now ? ">  " : "    ") +
                           std::to_string(i + 1) + ". " + n + (exists ? "" : "  (profilo mancante)");
        slSongs_->add(line.c_str());
    }
    if (keep > 0 && keep <= slSongs_->size()) slSongs_->value(keep);
    const bool current = songIdx_ >= 0 && songIdx_ < static_cast<int>(setlist_.songs.size()) && haveProfile_ &&
                         cur_.name == setlist_.songs[static_cast<size_t>(songIdx_)];
    slNowText_ = current ? std::to_string(songIdx_ + 1) + ". " + cur_.name
                         : haveProfile_ ? cur_.name + "  (fuori scaletta)" : std::string("-");
    slNow_->label(slNowText_.c_str());
    const int nxt = setlist_.songs.empty() ? -1 : songIdx_ + 1;
    if (nxt >= 0 && nxt < static_cast<int>(setlist_.songs.size())) {
        const auto& n = setlist_.songs[static_cast<size_t>(nxt)];
        slNextText_ = "Prossimo: " + n + (preload_.name == n ? (preload_.ready ? "   [basi precaricate]" : "   [" + preload_.error + "]")
                                                             : "   [precarico in attesa]");
    } else {
        slNextText_ = setlist_.songs.empty() ? "Scaletta vuota: aggiungi i brani" : "Fine della scaletta";
    }
    slNext_->label(slNextText_.c_str());
    if (auto* p = slSongs_->parent()) p->redraw();
}

void MainWindow::gotoSong(int index) {
    if (index < 0 || index >= static_cast<int>(setlist_.songs.size())) return;
    if (!confirmLeaveProfile()) return;
    const auto name = setlist_.songs[static_cast<size_t>(index)];
    if (!profiles_->exists(name)) {
        setStatus("Profilo mancante: " + name);
        return;
    }
    songIdx_ = index;
    openProfile(name);
    refreshSetlist();
}

// Precarica nello slot non attivo le basi del brano successivo della scaletta
// (a dissolvenza finita): il cambio di brano diventa immediato.
void MainWindow::preloadNext() {
    const int nxt = songIdx_ + 1;
    if (songIdx_ < 0 || nxt >= static_cast<int>(setlist_.songs.size())) return;
    const auto& name = setlist_.songs[static_cast<size_t>(nxt)];
    if (preload_.name == name) return;
    preload_ = Preload{};
    preload_.name = name;
    SongProfile p;
    std::string err;
    if (!profiles_->load(name, p, err)) {
        preload_.error = "profilo non leggibile";
        refreshSetlist();
        return;
    }
    const int slot = 1 - engine_.activeSlot();
    for (unsigned k = 0; k < 2; ++k) {
        BackingPlayer& pl = k == 0 ? engine_.backingSlot(slot) : engine_.multitrackSlot(slot);
        const PlayerSetup& ps = k == 0 ? p.backing : p.multitrack;
        if (!missingFiles(p).empty()) {
            preload_.error = "file mancanti";
            refreshSetlist();
            return;
        }
        if (ps.files.empty()) {
            pl.unload();
            continue;
        }
        if (!pl.load(ps.files, err)) {
            preload_.error = "basi non caricate";
            refreshSetlist();
            return;
        }
    }
    preload_.backing = p.backing;
    preload_.multitrack = p.multitrack;
    preload_.ready = true;
    refreshSetlist();
}

// Thread GUI, a ogni tick: profilo all'avvio, modifiche, autosalvataggio, precarico.
void MainWindow::updateLive() {
    const auto now = std::chrono::steady_clock::now();
    if (!startupDone_ && mixer_.size() > 0) {
        startupDone_ = true;
        if (!cfg_.live.lastSetlist.empty()) {
            Setlist sl;
            std::string err;
            if (setlists_->load(cfg_.live.lastSetlist, sl, err)) setlist_ = sl;
        }
        if (!cfg_.live.lastProfile.empty() && profiles_->exists(cfg_.live.lastProfile)) {
            openProfile(cfg_.live.lastProfile);
            for (size_t i = 0; i < setlist_.songs.size(); ++i)
                if (setlist_.songs[i] == cur_.name) {
                    songIdx_ = static_cast<int>(i);
                    break;
                }
        }
        refreshSetlistFiles();
        refreshSetlist();
    }
    if (!haveProfile_ || now - lastDirtyCheck_ < std::chrono::seconds(1)) return;
    lastDirtyCheck_ = now;
    const bool d = comparable(captureProfile()) != savedJson_;
    if (d && !dirty_) dirtySince_ = now;
    if (d != dirty_) {
        dirty_ = d;
        refreshProfileInfo();
    }
    if (dirty_ && cfg_.live.autosave && !cur_.locked && now - dirtySince_ >= std::chrono::seconds(cfg_.live.autosaveSec)) {
        if (saveProfile(true)) setStatus("Salvataggio automatico: " + cur_.name);
        else dirtySince_ = now;  // nuovo tentativo al prossimo intervallo
    }
    // Precarico solo a dissolvenza conclusa (lo slot non attivo è libero).
    if (now - switchedAt_ > std::chrono::milliseconds(1500)) preloadNext();
}

// ---------------------------------------------------------------------------
// Fase 10: schermata LIVE (concerto) e scorciatoie da tastiera
// ---------------------------------------------------------------------------
namespace {
Fl_Box* liveBox(int x, int y, int w, int h, int size, Fl_Color fg) {
    auto* b = new Fl_Box(x, y, w, h);
    b->box(FL_FLAT_BOX);
    b->color(fl_rgb_color(26, 27, 30));
    b->labelsize(size);
    b->labelfont(FL_HELVETICA_BOLD);
    b->labelcolor(fg);
    b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
    return b;
}
} // namespace

Fl_Group* MainWindow::buildLive(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Live)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int mw = 300;                       // meter a destra
    const int lw = w - mw - 30;
    const Fl_Color white = fl_rgb_color(240, 240, 240), blue = fl_rgb_color(150, 195, 235);
    // Testi grandi pensati per circa 1100 px di colonna: più piccoli se è stretta.
    const double f = std::clamp(lw / 1100.0, 0.6, 1.0);
    auto fs = [f](int size) { return std::max(9, static_cast<int>(std::lround(size * f))); };
    lvSong_ = liveBox(x + 10, y + 8, lw, 74, fs(40), white);
    lvNext_ = liveBox(x + 10, y + 86, lw, 40, fs(20), blue);
    const int iw = (lw - 20) / 3;
    lvScene_ = liveBox(x + 10, y + 132, iw, 64, fs(22), fl_rgb_color(245, 170, 60));
    lvPlayer_ = liveBox(x + 20 + iw, y + 132, iw, 64, fs(22), fl_rgb_color(120, 215, 130));
    lvClick_ = liveBox(x + 30 + 2 * iw, y + 132, lw - 2 * iw - 20, 64, fs(22), white);
    lvRec_ = liveBox(x + 10, y + 202, iw, 54, fs(18), white);
    lvOuts_ = liveBox(x + 20 + iw, y + 202, lw - iw - 10, 54, fs(14), fl_rgb_color(200, 200, 200));
    lvOuts_->labelfont(FL_COURIER_BOLD);

    // Pulsanti grandi: due righe da quattro.
    struct B {
        const char* label;
        int action;
        Fl_Color color;
    };
    const B buttons[] = {
        {"@<<  PREV SONG", kPrevSong, fl_rgb_color(110, 170, 240)},
        {"NEXT SONG  @>>", kNextSong, fl_rgb_color(110, 170, 240)},
        {"LOAD", kLoad, fl_rgb_color(240, 150, 40)},
        {"PREV SCENE", kPrevScene, fl_rgb_color(245, 170, 60)},
        {"@>  PLAY", kPlay, fl_rgb_color(70, 190, 90)},
        {"@square  STOP", kStop, fl_rgb_color(230, 80, 70)},
        {"@|<  RESTART", kRestart, fl_rgb_color(200, 200, 200)},
        {"NEXT SCENE", kNextScene, fl_rgb_color(245, 170, 60)},
    };
    const int top = y + 266, bh = std::max(70, (y + h - 40 - top) / 2 - 8), bw = (lw - 30) / 4;
    for (size_t i = 0; i < std::size(buttons); ++i) {
        auto* b = bigButton(x + 10 + static_cast<int>(i % 4) * (bw + 10), top + static_cast<int>(i / 4) * (bh + 10), bw, bh,
                            buttons[i].label, buttons[i].color);
        b->labelsize(fs(24));
        b->callback([](Fl_Widget* wd, void* d) {
            static_cast<MainWindow*>(wd->window())->liveAction(static_cast<int>(reinterpret_cast<intptr_t>(d)));
        }, reinterpret_cast<void*>(static_cast<intptr_t>(buttons[i].action)));
        if (buttons[i].action == kPlay) lvPlay_ = b;
    }
    auto* keys = new Fl_Box(x + 10, y + h - 30, lw, 24,
                            "Tastiera:  PagGiu / PagSu = brano succ./prec.   Invio = LOAD   Spazio = PLAY/PAUSA   "
                            "Fine = STOP   Home = RESTART   Freccia giu / su = scena succ./prec.");
    keys->labelsize(12);
    keys->labelcolor(fl_rgb_color(160, 160, 160));
    keys->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    const int mx = x + w - mw - 10;
    sectionTitle(mx, y + 8, mw, "USCITE");
    lvMeters_ = new LevelMeterBank(mx, y + 36, mw, h - 46);
    // Etichette brevi: Master (L R), poi i monitor (1L 1R ... 4L 4R).
    std::vector<std::string> names = {"L", "R"};
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        names.push_back(std::to_string(b + 1) + "L");
        names.push_back(std::to_string(b + 1) + "R");
    }
    lvMeters_->setChannels(names);
    g->resizable(g);  // ridimensionamento proporzionale con la finestra
    g->end();
    return g;
}

void MainWindow::liveAction(int action) {
    const std::array<BackingPlayer*, 2> players{&engine_.backing(), &engine_.multitrack()};
    switch (action) {
    case kPrevSong:
        if (!setlist_.songs.empty()) gotoSong(setlistPrevious(setlist_, songIdx_ < 0 ? 1 : songIdx_));
        break;
    case kNextSong:
        if (!setlist_.songs.empty()) gotoSong(setlistNext(setlist_, songIdx_));
        else setStatus("Nessuna scaletta aperta (SETLIST)");
        break;
    case kLoad: {
        // Il brano selezionato nella scaletta, altrimenti di nuovo il brano corrente.
        const int sel = slSongs_ ? slSongs_->value() - 1 : -1;
        if (sel >= 0 && sel != songIdx_) gotoSong(sel);
        else if (haveProfile_ && confirmLeaveProfile()) openProfile(cur_.name);
        break;
    }
    case kPlay: {
        bool any = false;
        const bool playing = engine_.backing().state() == BackingPlayer::State::Playing ||
                             engine_.multitrack().state() == BackingPlayer::State::Playing;
        for (auto* p : players) {
            if (p->state() == BackingPlayer::State::Empty) continue;
            any = true;
            if (playing) p->pause();
            else p->play();
        }
        if (!any) setStatus("Nessuna base caricata");
        break;
    }
    case kStop:
        for (auto* p : players)
            if (p->state() != BackingPlayer::State::Empty) p->stop();
        break;
    case kRestart:
        for (auto* p : players)
            if (p->state() != BackingPlayer::State::Empty) p->seek(p->startPoint());
        break;
    case kPrevScene:
    case kNextScene:
        if (!haveProfile_ || cur_.scenes.empty()) {
            setStatus("Il brano non ha scene (SCENES)");
            break;
        }
        applyScene(static_cast<size_t>(std::clamp(cur_.activeScene + (action == kNextScene ? 1 : -1), 0,
                                                  static_cast<int>(cur_.scenes.size()) - 1)));
        break;
    default: break;
    }
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::Live)]) updateLiveScreen();
}

// Scorciatoie attive solo nella schermata LIVE (i campi di testo hanno la precedenza).
int MainWindow::handle(int event) {
    if (event == FL_SHORTCUT && tabs_ && tabs_->value() == screens_[static_cast<size_t>(Screen::Live)]) {
        int a = -1;
        switch (Fl::event_key()) {
        case FL_Page_Down: a = kNextSong; break;
        case FL_Page_Up: a = kPrevSong; break;
        case FL_Enter:
        case FL_KP_Enter: a = kLoad; break;
        case ' ': a = kPlay; break;
        case FL_End: a = kStop; break;
        case FL_Home: a = kRestart; break;
        case FL_Down: a = kNextScene; break;
        case FL_Up: a = kPrevScene; break;
        default: break;
        }
        if (a >= 0) {
            liveAction(a);
            return 1;
        }
    }
    return Fl_Double_Window::handle(event);
}

// Testi della schermata LIVE (usati anche dalla pagina del telefono):
// 0 brano, 1 prossimo, 2 scena, 3 lettore, 4 click, 5 registrazione.
std::array<std::string, 7> MainWindow::liveTexts() const {
    std::array<std::string, 7> t;
    const bool inList = songIdx_ >= 0 && songIdx_ < static_cast<int>(setlist_.songs.size()) && haveProfile_ &&
                        cur_.name == setlist_.songs[static_cast<size_t>(songIdx_)];
    t[0] = " " + (haveProfile_ ? (inList ? std::to_string(songIdx_ + 1) + ". " : std::string()) + cur_.name +
                                     (cur_.locked ? "  [LOCK]" : "") + (dirty_ ? "  *" : "")
                               : std::string("Nessun brano"));
    const int n = songIdx_ + 1;
    if (!setlist_.songs.empty() && n < static_cast<int>(setlist_.songs.size())) {
        const auto& nm = setlist_.songs[static_cast<size_t>(n)];
        t[1] = "  Prossimo: " + nm + (preload_.name == nm && preload_.ready ? "   (pronto)" : "");
    } else {
        t[1] = setlist_.songs.empty() ? "  Nessuna scaletta" : "  Fine della scaletta";
    }
    const bool hasScene = haveProfile_ && cur_.activeScene >= 0 && cur_.activeScene < static_cast<int>(cur_.scenes.size());
    t[2] = " SCENA: " + (hasScene ? cur_.scenes[static_cast<size_t>(cur_.activeScene)].name : std::string("-"));
    BackingPlayer& bp = engine_.backing().state() != BackingPlayer::State::Empty ? engine_.backing() : engine_.multitrack();
    const auto st = bp.state();
    const char* sn = st == BackingPlayer::State::Playing ? "PLAY" : st == BackingPlayer::State::Paused ? "PAUSA"
                     : st == BackingPlayer::State::Stopped ? "STOP" : "NESSUNA BASE";
    t[3] = std::string(" ") + sn + (st == BackingPlayer::State::Empty ? "" : "  " + clockText(bp.position()) + " / " +
                                                                            clockText(bp.duration()));
    char ck[96];
    const auto& c = cfg_.click;
    std::snprintf(ck, sizeof ck, " CLICK %s  %.1f BPM  %u/4", c.enabled ? "ON" : "OFF", c.bpm, c.beatsPerBar);
    t[4] = ck;
    if (c.enabled) {
        const int beat = engine_.click().currentBeat();
        if (beat >= 0) t[4] += "  [" + std::to_string(beat + 1) + "]";
    }
    t[5] = recording_ ? " REC  " + recTimeText_ : std::string(" REC: ferma");
    return t;
}

void MainWindow::updateLiveScreen() {
    auto set = [&](size_t i, Fl_Box* b, const std::string& t) {
        if (lvText_[i] == t) return;
        lvText_[i] = t;
        b->label(lvText_[i].c_str());
        b->redraw();
    };
    const auto t = liveTexts();
    set(0, lvSong_, t[0]);
    set(1, lvNext_, t[1]);
    set(2, lvScene_, t[2]);
    set(3, lvPlayer_, t[3]);
    set(4, lvClick_, t[4]);
    set(5, lvRec_, t[5]);
    lvRec_->color(recording_ ? fl_rgb_color(150, 30, 30) : fl_rgb_color(26, 27, 30));
    std::string outs;
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        const auto& bus = mixer_.monitor(b);
        const std::string o = bus.outLeft < 0 && bus.outRight < 0
                                  ? "nessuna uscita"
                                  : "OUT " + (bus.outLeft >= 0 ? std::to_string(bus.outLeft + 1) : std::string("-")) + "/" +
                                        (bus.outRight >= 0 ? std::to_string(bus.outRight + 1) : std::string("-"));
        char line[96];
        std::snprintf(line, sizeof line, "%-12.12s %-14s %s%s", bus.name.c_str(), o.c_str(), bus.mute ? "MUTE" : "on",
                      b % 2 ? "\n" : "   |  ");
        outs += line;
    }
    set(6, lvOuts_, outs);
    const bool playing = engine_.backing().state() == BackingPlayer::State::Playing ||
                         engine_.multitrack().state() == BackingPlayer::State::Playing;
    if (lvPlay_->showState(playing)) {  // non durante un clic
        lvPlay_->label(playing ? "@||  PAUSA" : "@>  PLAY");
        lvPlay_->redraw();
    }
    lvMeters_->redraw();
}

// ---------------------------------------------------------------------------
// Aggiornamenti da GitHub (schermata SETTINGS)
// ---------------------------------------------------------------------------
void MainWindow::buildUpdatePanel(int x, int y, int w, int h) {
    build_.version = ZL8_VERSION_STRING;
    build_.commit = ZL8_GIT_COMMIT;
    build_.branch = ZL8_GIT_BRANCH;
    build_.localChanges = ZL8_GIT_DIRTY != 0;
    build_.sourceDir = ZL8_SOURCE_DIR;
    build_.binaryDir = ZL8_BINARY_DIR;
    build_.buildConfig = ZL8_BUILD_CONFIG;
    build_.cmakeCommand = ZL8_CMAKE_COMMAND;
    sectionTitle(x, y - 30, w, "AGGIORNAMENTI");
    updBuild_ = new Fl_Box(x, y, w, 48);
    updBuild_->labelsize(13);
    updBuild_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
    updBuildText_ = "Versione " + build_.version +
                    (build_.commit.empty() ? std::string("  (commit sconosciuto: sorgenti senza git)")
                                           : "  -  " + (build_.branch.empty() ? std::string("?") : build_.branch) + ", commit " +
                                                 build_.commit.substr(0, 7) + (build_.localChanges ? " + modifiche locali" : "")) +
                    "\nRepository: " + (updRepo().empty() ? std::string("sconosciuto (imposta updates.repository)") : updRepo());
    updBuild_->label(updBuildText_.c_str());
    const int ubw = (w - 12) / 3;  // tre pulsanti nella larghezza del pannello
    updCheck_ = new Fl_Button(x, y + 54, ubw, 32, "Verifica ora");
    updCheck_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->startUpdateCheck(false); }, this);
    updPull_ = new Fl_Button(x + ubw + 6, y + 54, ubw, 32, "Aggiorna");
    updPull_->tooltip(kPackaged ? "Apre la pagina di GitHub da cui scaricare il nuovo installer"
                                : "Scarica i nuovi sorgenti (git pull), ricompila il programma e propone il riavvio");
    updPull_->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if (kPackaged) s->openWebPage("https://github.com/" + s->updRepo() + "/releases");
        else if (s->updBuilt_) s->offerRestart();
        else s->startInstall(false);
    }, this);
    updOpen_ = new Fl_Button(x + 2 * (ubw + 6), y + 54, w - 2 * (ubw + 6), 32, "Apri GitHub");
    updOpen_->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        const std::string url = s->updHaveInfo_ && !s->updInfo_.pageUrl.empty() ? s->updInfo_.pageUrl
                                                                                : "https://github.com/" + s->updRepo();
        s->openWebPage(url);
    }, this);
    updAuto_ = new Fl_Check_Button(x, y + 92, std::min(190, w / 2), 26, "Controlla all'avvio");
    updAuto_->value(cfg_.updates.checkAtStartup);
    updAuto_->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        s->cfg_.updates.checkAtStartup = s->updAuto_->value() != 0;
        std::string err;
        if (!saveConfig(s->paths_.userConfig, s->cfg_, err)) s->setStatus("Impostazione non salvata: " + err);
        s->refreshUpdatePanel();
    }, this);
    updAutoInstall_ = new Fl_Check_Button(x + std::min(190, w / 2) + 6, y + 92, w - std::min(190, w / 2) - 6, 26, "e installa da solo");
    updAutoInstall_->value(cfg_.updates.autoInstall);
    updAutoInstall_->tooltip("All'avvio, se su GitHub c'è una versione nuova: git pull e compilazione a bassa priorità.\n"
                             "Il riavvio non è mai automatico: il programma lo chiede.");
    updAutoInstall_->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        s->cfg_.updates.autoInstall = s->updAutoInstall_->value() != 0;
        std::string err;
        if (!saveConfig(s->paths_.userConfig, s->cfg_, err)) s->setStatus("Impostazione non salvata: " + err);
    }, this);
    if (kPackaged) updAutoInstall_->hide();  // senza sorgenti non si può ricompilare
    updResult_ = new Fl_Box(x, y + 122, w, std::max(40, h - 122));
    updResult_->box(FL_FLAT_BOX);
    updResult_->color(fl_rgb_color(30, 31, 34));
    updResult_->labelsize(13);
    updResult_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
    refreshUpdatePanel();
}

void MainWindow::openWebPage(const std::string& url) {
    // L'indirizzo può arrivare da una risposta di rete: si aprono solo pagine di GitHub.
    if (url.rfind("https://github.com/", 0) != 0) {
        setStatus("Indirizzo non valido: pagina non aperta");
        return;
    }
    char msg[256] = "";
    if (!fl_open_uri(url.c_str(), msg, sizeof msg)) setStatus("Impossibile aprire il browser: " + std::string(msg));
}

void MainWindow::startUpdateCheck(bool quiet) {
    if (updJob_ != UpdJob::None) return;
    updJob_ = quiet ? UpdJob::QuietCheck : UpdJob::Check;
    updDone_ = false;
    updStatusText_ = "Verifica in corso...";
    refreshUpdatePanel();
    const std::string repo = updRepo();
    if (repo.empty()) {
        updJob_ = UpdJob::None;
        updDone_ = false;
        updStatusText_ = "Repository GitHub sconosciuto: sorgenti senza git, imposta updates.repository";
        refreshUpdatePanel();
        return;
    }
    const BuildInfo b = build_;
    updThread_ = std::thread([this, repo, b] {
        updInfo_ = checkForUpdates(repo, b);
        updDone_ = true;
    });
}

void MainWindow::startInstall(bool automatic) {
    if (updJob_ != UpdJob::None) return;
    std::error_code ec;
    if (build_.sourceDir.empty() || !std::filesystem::exists(std::filesystem::path(build_.sourceDir) / ".git", ec)) {
        setStatus("La cartella dei sorgenti non è un repository git: scarica l'aggiornamento da GitHub");
        return;
    }
    if (!automatic) {
        fl_message_title("Aggiornamento");
        if (fl_choice("Aggiornare ZOOM L-8 ADVANCED?\n\n"
                      "1. git pull in %s\n"
                      "2. compilazione (alcuni minuti, a bassa priorità: l'audio continua)\n"
                      "3. alla fine il programma chiede se riavviarsi",
                      "Annulla", "Aggiorna", nullptr, build_.sourceDir.c_str()) != 1)
            return;
    }
    updJob_ = UpdJob::Install;
    updAutomatic_ = automatic;
    updDone_ = false;
    updPhase_ = 0;
    updPhaseShown_ = -1;
    refreshUpdatePanel();
    const BuildInfo b = build_;
    const auto exe = currentExecutable();
    updThread_ = std::thread([this, b, exe] {
        std::string out, err, log;
        bool ok = pullSources(b.sourceDir, out, err);
        log = "$ git pull --ff-only\n" + out + (ok ? "" : "\n" + err) + "\n";
        if (ok) {
            updPhase_ = 1;
            std::string cmd;
            for (const auto& a : rebuildCommand(b)) cmd += (cmd.empty() ? "" : " ") + a;
            ok = rebuildProgram(b, exe, out, err);
            log += "\n$ " + cmd + "\n" + out + (ok ? "" : "\n" + err) + "\n";
        }
        updPullOk_ = ok;
        updPullText_ = ok ? std::string() : err;
        updLog_ = log;
        updDone_ = true;
    });
}

void MainWindow::offerRestart() {
    fl_message_title("Aggiornamento pronto");
    if (recording_) {
        fl_message("Aggiornamento compilato.\n\nRegistrazione in corso: il programma si riavvierà quando lo chiederai "
                   "(pulsante \"Riavvia\" in SETTINGS) o alla prossima apertura.");
        return;
    }
    if (fl_choice("Aggiornamento compilato.\n\nRiavviare ora ZOOM L-8 ADVANCED con la nuova versione?\n"
                  "(L'audio si ferma per qualche secondo.)",
                  "Più tardi", "Riavvia ora", nullptr) == 1)
        closeForRestart();
}

void MainWindow::closeForRestart() {
    if (recording_) {
        setStatus("Registrazione in corso: riavvio rimandato");
        return;
    }
    if (haveProfile_ && dirty_ && !cur_.locked && !cfg_.live.autosave) {
        fl_message_title("Riavvio");
        const int c = fl_choice("Il profilo \"%s\" ha modifiche non salvate.\n\nSalvarle prima del riavvio?", "Annulla",
                                "Salva e riavvia", "Riavvia senza salvare", cur_.name.c_str());
        if (c == 0) return;
        if (c == 1 && !saveProfile(true)) return;
        if (c == 2) dirty_ = false;
    }
    if (!askSaveSettings("Riavvio")) return;
    restartRequested_ = true;
    while (Fl_Window* w = Fl::first_window()) w->hide();
}

// Thread GUI, a ogni tick.
void MainWindow::updateUpdates() {
    if (!updStartupDone_ && cfg_.updates.checkAtStartup &&
        std::chrono::steady_clock::now() - startedAt_ > std::chrono::seconds(3)) {
        updStartupDone_ = true;
        startUpdateCheck(true);
    }
    if (updJob_ == UpdJob::Install && updPhase_.load() != updPhaseShown_) {
        updPhaseShown_ = updPhase_.load();
        updStatusText_ = updPhaseShown_ == 0 ? "1/2  Download dei sorgenti (git pull)..."
                                             : "2/2  Compilazione in corso (alcuni minuti, a bassa priorità)...";
        refreshUpdatePanel();
    }
    if (updJob_ == UpdJob::None || !updDone_.exchange(false)) return;
    if (updThread_.joinable()) updThread_.join();
    const auto job = updJob_;
    updJob_ = UpdJob::None;
    if (job == UpdJob::Install) {
        // Registro completo per capire un errore di compilazione.
        const auto logFile = paths_.root / "config" / "aggiornamento.log";
        if (std::ofstream f{logFile, std::ios::binary | std::ios::app})
            f << "==== " << localTimeIso() << (updAutomatic_ ? " (automatico)" : "") << "\n" << updLog_ << "\n";
        std::string t = updPullText_;
        while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
        if (t.size() > 700) t = "..." + t.substr(t.size() - 700);
        if (updPullOk_) {
            updBuilt_ = true;
            updStatusText_ = "Aggiornamento compilato: riavvia il programma per usare la nuova versione.";
            setStatus("Aggiornamento compilato: riavvia per usarlo");
        } else {
            updStatusText_ = "Aggiornamento non riuscito: " + t + "\n\nDettagli: " + logFile.string();
            setStatus("Aggiornamento non riuscito (vedi SETTINGS)");
        }
        refreshUpdatePanel();
        if (updPullOk_) offerRestart();
        return;
    }
    updHaveInfo_ = true;
    updStatusText_.clear();
    // All'avvio si avvisa solo se c'è qualcosa di nuovo.
    if (job == UpdJob::Check || updInfo_.available)
        setStatus(updInfo_.available ? "Aggiornamento disponibile: " + updInfo_.summary + " (vedi SETTINGS)" : updInfo_.summary);
    refreshUpdatePanel();
    // Installazione automatica: solo dopo la verifica d'avvio, con modifiche
    // davvero nuove su GitHub, sorgenti git e nessuna registrazione in corso.
    if (job == UpdJob::QuietCheck && cfg_.updates.autoInstall && updInfo_.available && updInfo_.aheadBy > 0 && !recording_ &&
        !build_.sourceDir.empty()) {
        setStatus("Aggiornamento automatico: download e compilazione in corso...");
        startInstall(true);
    }
}

void MainWindow::refreshUpdatePanel() {
    if (!updResult_) return;
    std::string t;
    if (!updStatusText_.empty()) {
        t = updStatusText_;
    } else if (updHaveInfo_) {
        const auto& u = updInfo_;
        t = u.summary;
        if (!u.latestRelease.empty() && !u.newerRelease) t += "\nUltima release pubblicata: " + u.latestRelease;
        if (!u.commits.empty()) {
            t += "\n\nNovità:";
            for (size_t i = 0; i < u.commits.size() && i < 8; ++i) t += "\n- " + u.commits[i];
            if (u.commits.size() > 8) t += "\n  (e altre " + std::to_string(u.commits.size() - 8) + ")";
        }
        if (u.available) t += kPackaged ? "\n\n\"Scarica\" apre la pagina con gli installer pubblicati."
                                         : "\n\n\"Aggiorna\" scarica i sorgenti, ricompila e propone il riavvio.";
    } else {
        t = "Confronta la versione compilata con GitHub (serve Internet e curl,\n"
            "incluso in Windows 10/11).";
    }
    updResultText_ = t;
    updResult_->label(updResultText_.c_str());
    const bool busy = updJob_ != UpdJob::None;
    if (busy) updCheck_->deactivate();
    else updCheck_->activate();
    // "Aggiorna" anche senza verifica: un git pull senza novità ricompila comunque
    // (sorgenti scaricati in precedenza ma non compilati).
    updPull_->label(kPackaged ? "Scarica" : updBuilt_ ? "Riavvia" : "Aggiorna");
    if (!busy && (kPackaged ? !updRepo().empty() : !build_.sourceDir.empty())) updPull_->activate();
    else updPull_->deactivate();
    if (auto* p = updResult_->parent()) p->redraw();
}

// ---------------------------------------------------------------------------
// Avviso a comparsa: dispositivo audio spento o scollegato
// ---------------------------------------------------------------------------
void MainWindow::showDevicePopup(const std::string& title, const std::string& text, Fl_Color color) {
    if (!lostWin_) {
        const int pw = 560, ph = 250;
        Fl_Group::current(nullptr);  // finestra indipendente, non figlia di un gruppo aperto
        lostWin_ = new Fl_Window(x() + (w() - pw) / 2, y() + (h() - ph) / 2, pw, ph, "Dispositivo audio");
        lostWin_->color(fl_rgb_color(32, 33, 36));
        lostTitle_ = new Fl_Box(20, 16, pw - 40, 40);
        lostTitle_->labelfont(FL_HELVETICA_BOLD);
        lostTitle_->labelsize(24);
        lostTitle_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        lostText_ = new Fl_Box(20, 62, pw - 40, ph - 62 - 56);
        lostText_->labelsize(15);
        lostText_->labelcolor(fl_rgb_color(230, 230, 230));
        lostText_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
        auto* ok = new Fl_Button(pw - 140, ph - 48, 120, 34, "OK");
        ok->labelfont(FL_HELVETICA_BOLD);
        ok->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->lostWin_->hide(); }, this);
        lostWin_->end();
        lostWin_->set_non_modal();  // sopra la finestra principale, che resta utilizzabile
    }
    lostTitleText_ = title;
    lostBodyText_ = text;
    lostTitle_->label(lostTitleText_.c_str());
    lostTitle_->labelcolor(color);
    lostText_->label(lostBodyText_.c_str());
    lostWin_->redraw();
    if (!lostWin_->shown()) {
        lostWin_->position(x() + (w() - lostWin_->w()) / 2, y() + (h() - lostWin_->h()) / 2);
        lostWin_->show();
    }
}

// Thread GUI, a ogni tick.
void MainWindow::updateDevicePopup() {
    const auto st = engine_.status();
    if (st.deviceLosses > seenLosses_) {
        seenLosses_ = st.deviceLosses;
        lostWaiting_ = true;
        lostHideAt_ = {};
        std::string extra;
        lostRecStopped_ = recording_;
        if (recording_) {
            // Senza callback la registrazione resterebbe ferma: si chiude, i file restano validi.
            stopRecording("dispositivo audio perso");
            extra = "\n\nLa registrazione è stata fermata: i file registrati fin qui sono salvi.";
        }
        const std::string dev = st.mixer ? std::string(st.mixer->name) : std::string("Il dispositivo audio");
        showDevicePopup(st.mixer && st.mixer->kind == DeviceKind::LiveTrak ? "MIXER ZOOM SCOLLEGATO" : "DISPOSITIVO AUDIO SCOLLEGATO",
                        dev + " è stato spento o il cavo USB è stato staccato: l'audio del programma è fermo.\n\n"
                              "Riaccendi o ricollega il mixer: il programma si ricollega da solo (un tentativo ogni 2 "
                              "secondi), con le stesse impostazioni." + extra,
                        fl_rgb_color(240, 90, 70));
        setStatus("Dispositivo audio perso: in attesa che torni");
        return;
    }
    if (lostWaiting_ && st.state == EngineState::Running) {
        lostWaiting_ = false;
        showDevicePopup(st.mixer && st.mixer->kind == DeviceKind::LiveTrak ? "MIXER ZOOM DI NUOVO COLLEGATO" : "DISPOSITIVO DI NUOVO COLLEGATO",
                        std::string("L'audio è ripartito. Mixer, monitor e basi sono quelli di prima.") +
                            (lostRecStopped_ ? "\nLa registrazione era stata fermata: avviane una nuova da RECORDING." : ""),
                        fl_rgb_color(90, 210, 110));
        lostHideAt_ = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        setStatus("Dispositivo audio riconnesso");
        return;
    }
    if (lostWaiting_ && lostWin_ && lostWin_->shown() && st.state == EngineState::Reconnecting && !st.message.empty() &&
        st.message.rfind("Riconnessione fallita: ", 0) == 0) {
        // Motivo dell'attesa (es. "in attesa di ZOOM L-8") in fondo al testo.
        const auto pos = lostBodyText_.find("\n\nStato: ");
        const std::string body = (pos == std::string::npos ? lostBodyText_ : lostBodyText_.substr(0, pos)) + "\n\nStato: " +
                                 st.message.substr(23);
        if (body != lostBodyText_) {
            lostBodyText_ = body;
            lostText_->label(lostBodyText_.c_str());
            lostWin_->redraw();
        }
    }
    if (lostHideAt_ != std::chrono::steady_clock::time_point{} && std::chrono::steady_clock::now() >= lostHideAt_) {
        lostHideAt_ = {};
        if (lostWin_) lostWin_->hide();
    }
}


void MainWindow::requestClose() {
    // Esc non chiude l'applicazione (sul palco sarebbe un incidente).
    if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
    fl_message_title("Chiudi ZOOM L-8 ADVANCED");
    if (sdCopy_.running()) {
        if (fl_choice("È in corso la copia dalla scheda SD.\n\nInterromperla e chiudere? I file già copiati restano; "
                      "la prossima copia riprende da dove si è fermata.",
                      "Annulla", "Interrompi e chiudi", nullptr) != 1)
            return;
        sdCopy_.cancel();
        sdCopy_.wait();
        fl_message_title("Chiudi ZOOM L-8 ADVANCED");
        if (!recording_ && !(haveProfile_ && dirty_ && !cur_.locked && !cfg_.live.autosave)) {
            if (!askSaveSettings("Chiudi ZOOM L-8 ADVANCED")) return;
            while (Fl_Window* w = Fl::first_window()) w->hide();
            return;
        }
    }
    if (recording_) {
        const auto st = engine_.recorder().status();
        const std::string dur = hms(st.sampleRate ? static_cast<double>(st.frames) / st.sampleRate : 0.0);
        const int c = fl_choice("Registrazione in corso (%s) in\n%s\n\n"
                                "Fermare la registrazione, salvarla e chiudere il programma?",
                                "Annulla", "Salva e chiudi", nullptr, dur.c_str(), recSessionDir_.string().c_str());
        if (c != 1) return;
        stopRecording("Chiusura del programma:");
    } else if (haveProfile_ && dirty_ && !cur_.locked && !cfg_.live.autosave) {
        const int c = fl_choice("Il profilo \"%s\" ha modifiche non salvate.\n\nSalvarle prima di chiudere?", "Annulla",
                                "Salva e chiudi", "Chiudi senza salvare", cur_.name.c_str());
        if (c == 0) return;
        if (c == 1 && !saveProfile(true)) {
            fl_message_title("Chiudi ZOOM L-8 ADVANCED");
            if (fl_choice("Il profilo non è stato salvato. Chiudere comunque?", "Annulla", "Chiudi", nullptr) != 1) return;
        }
        if (c == 2) dirty_ = false;  // niente salvataggio automatico nel distruttore
    } else if (!mixerChanged() && !userSettingsChanged(paths_.root / "config")) {
        if (fl_choice("Chiudere ZOOM L-8 ADVANCED?", "Annulla", "Chiudi", nullptr) != 1) return;
    }
    // Impostazioni modificate: Salva / Non salvare (sostituisce la conferma semplice).
    if (!askSaveSettings("Chiudi ZOOM L-8 ADVANCED")) return;
    // Fl::run() termina quando non resta nessuna finestra aperta.
    while (Fl_Window* w = Fl::first_window()) w->hide();
}

void MainWindow::recoverInterruptedSessions() {
    std::error_code ec;
    if (recRoot_.empty() || !std::filesystem::is_directory(recRoot_, ec)) return;
    std::string report, errors;
    for (const auto& dir : findInterruptedSessions(recRoot_)) {
        if (recording_ && dir == recSessionDir_) continue;
        uint64_t frames = 0;
        std::string err;
        unsigned rate = 0;
        {
            std::ifstream in(dir / "InfoSessione.json", std::ios::binary);
            const auto j = nlohmann::json::parse(in, nullptr, false);
            if (j.is_object() && j.contains("sampleRate") && j["sampleRate"].is_number_unsigned()) rate = j["sampleRate"].get<unsigned>();
        }
        if (recoverSession(dir, frames, err)) {
            report += "\n- " + dir.filename().string() + "  (" + hms(rate ? static_cast<double>(frames) / rate : 0.0) + ")";
            if (!err.empty()) errors += "\n- " + dir.filename().string() + ": " + err;
        } else {
            errors += "\n- " + dir.filename().string() + ": " + err;
        }
    }
    if (report.empty() && errors.empty()) return;
    std::string msg;
    if (!report.empty())
        msg = "Il programma era stato chiuso durante una registrazione.\n"
              "Recuperato l'audio scritto fino all'ultimo backup (al massimo 2 s persi):" + report;
    if (!errors.empty()) msg += (msg.empty() ? "" : "\n\n") + std::string("Problemi nel recupero:") + errors;
    msg += "\n\nCartella: " + recRoot_.string();
    setStatus(report.empty() ? "Recupero registrazioni non riuscito" : "Registrazioni interrotte recuperate");
    fl_message_title("Registrazioni recuperate");
    fl_message("%s", msg.c_str());
}

std::string MainWindow::updRepo() const {
    return cfg_.updates.repository.empty() ? std::string(ZL8_GIT_REPOSITORY) : cfg_.updates.repository;
}

// ---------------------------------------------------------------------------
// Schermata STAGE: etichette dei canali, libreria di sorgenti, mappa del palco
// ---------------------------------------------------------------------------
namespace {
std::string stageDbText(float db) {
    char buf[16];
    if (db <= kFaderMinDb) std::snprintf(buf, sizeof buf, "-inf");
    else std::snprintf(buf, sizeof buf, "%+.1f", db);
    return buf;
}
} // namespace

Fl_Group* MainWindow::buildStage(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Stage)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int lx = x + 12, lw = 300;
    sectionTitle(lx, y + 8, lw, "SORGENTI (CANALI)");
    // La libreria (5 righe di icone) e il suggerimento hanno la precedenza: la lista prende il resto.
    const int cols = 4, bw = lw / cols, bh = 60;
    const int iconRows = static_cast<int>((sourceTypes().size() + cols - 1) / cols);
    const int listH = std::max(120, h - 36 - 42 - 28 - iconRows * bh - 60);
    stList_ = new Fl_Hold_Browser(lx, y + 36, lw, listH);
    stList_->textsize(13);
    stList_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (Fl::event_clicks() && stageSelectedValid(self)) self->editChannelLabel(self->stageSelected());
        self->updateStage();
    }, this);
    int yy = stList_->y() + stList_->h() + 6;
    auto* place = new Fl_Button(lx, yy, 98, 30, "Sul palco");
    place->tooltip("Mette la sorgente scelta sulla mappa (poi trascinala nella posizione reale)");
    place->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (stageSelectedValid(self)) self->placeOnStage(self->stageSelected());
    }, this);
    auto* remove = new Fl_Button(lx + 101, yy, 98, 30, "Togli");
    remove->tooltip("Toglie la sorgente scelta dalla mappa (anche: clic destro sulla mappa)");
    remove->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (!stageSelectedValid(self)) return;
        auto& s = self->mixer_.strip(self->stageSelected());
        s.stageX = s.stageY = -1.0f;
        self->refreshStageList();
        self->updateStage();
    }, this);
    auto* edit = new Fl_Button(lx + 202, yy, 98, 30, "Etichetta...");
    edit->tooltip("Nome, etichetta e tipo di sorgente (anche: doppio clic nella lista)");
    edit->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (stageSelectedValid(self)) self->editChannelLabel(self->stageSelected());
    }, this);
    yy += 42;
    sectionTitle(lx, yy, lw, "LIBRERIA (clic = tipo del canale scelto)");
    yy += 28;
    const auto& types = sourceTypes();
    for (size_t i = 0; i < types.size(); ++i) {
        auto* b = new SourceIconButton(lx + static_cast<int>(i % cols) * bw, yy + static_cast<int>(i / cols) * bh, bw - 2,
                                       bh - 2, types[i].id, types[i].name);
        b->copy_label(types[i].shortName);
        b->callback([](Fl_Widget* wd, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            if (!stageSelectedValid(self)) {
                self->setStatus("STAGE: scegli prima un canale nella lista");
                return;
            }
            const size_t gi = self->stageSelected();
            self->mixer_.strip(gi).source = static_cast<SourceIconButton*>(wd)->sourceId();
            if (self->mixer_.strip(gi).stageX < 0) self->placeOnStage(gi);
            self->syncStripUi(gi);
            self->refreshStageList();
            self->updateStage();
        }, this);
        stIcons_.push_back(b);
    }
    auto* hint = new Fl_Box(lx, y + h - 50, lw, 46,
                            "Mappa: trascina = sposta, clic = volume/pan/mute/solo, "
                            "clic destro = togli. Salvata con mixer e profili.");
    hint->labelsize(11);
    hint->labelcolor(fl_rgb_color(170, 170, 170));
    hint->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);

    const int mx = lx + lw + 14;
    stMap_ = new StageMap(mx, y + 8, x + w - mx - 10, h - 16);
    stMap_->onSelect = [this](size_t id) {
        for (size_t r = 0; r < stRows_.size(); ++r)
            if (stRows_[r] == id) stList_->select(static_cast<int>(r) + 1);
    };
    stMap_->onMove = [this](size_t id, float px, float py) {
        if (id >= mixer_.stripCount()) return;
        mixer_.strip(id).stageX = px;
        mixer_.strip(id).stageY = py;
        updateStage();
    };
    stMap_->onClick = [this](size_t id, int sx, int sy) { showStagePopup(id, sx, sy); };
    stMap_->onRemove = [this](size_t id) {
        if (id >= mixer_.stripCount()) return;
        mixer_.strip(id).stageX = mixer_.strip(id).stageY = -1.0f;
        if (stPop_ && stPop_->shown() && stPopG_ == id) stPop_->hide();
        refreshStageList();
        updateStage();
    };
    g->resizable(stMap_);
    g->end();
    return g;
}

bool MainWindow::stageSelectedValid(const MainWindow* self) {
    const int v = self->stList_ ? self->stList_->value() : 0;
    return v > 0 && static_cast<size_t>(v) <= self->stRows_.size() && self->stRows_[static_cast<size_t>(v) - 1] < self->mixer_.stripCount();
}

size_t MainWindow::stageSelected() const {
    const int v = stList_ ? stList_->value() : 0;
    return v > 0 && static_cast<size_t>(v) <= stRows_.size() ? stRows_[static_cast<size_t>(v) - 1] : static_cast<size_t>(-1);
}

void MainWindow::refreshStageList() {
    if (!stList_) return;
    const size_t sel = stageSelected();
    const int top = stList_->topline();
    stList_->clear();
    stRows_.clear();
    for (size_t gi = 0; gi < mixer_.stripCount(); ++gi) {
        const auto& s = mixer_.strip(gi);
        const auto* t = findSourceType(s.source);
        std::string line = (s.stageX >= 0 ? "@b@." : "@.") + s.name;
        if (!s.label.empty()) line += "  -  " + s.label;
        else if (t) line += "  -  " + std::string(t->name);
        stList_->add(line.c_str());
        stRows_.push_back(gi);
        if (gi == sel) stList_->select(static_cast<int>(stRows_.size()));
    }
    stList_->topline(top);
}

void MainWindow::placeOnStage(size_t gi) {
    if (gi >= mixer_.stripCount()) return;
    // Primo posto libero su una griglia, dal fronte palco verso il fondo.
    auto freeAt = [&](float px, float py) {
        for (size_t k = 0; k < mixer_.stripCount(); ++k) {
            const auto& s = mixer_.strip(k);
            if (k != gi && s.stageX >= 0 && std::fabs(s.stageX - px) < 0.1f && std::fabs(s.stageY - py) < 0.18f) return false;
        }
        return true;
    };
    float bx = 0.5f, by = 0.5f;
    bool found = false;
    for (int row = 0; row < 5 && !found; ++row)
        for (int col = 0; col < 8 && !found; ++col) {
            const float px = 0.06f + col * 0.125f, py = 0.9f - row * 0.2f;
            if (freeAt(px, py)) {
                bx = px;
                by = py;
                found = true;
            }
        }
    mixer_.strip(gi).stageX = bx;
    mixer_.strip(gi).stageY = by;
    refreshStageList();
    updateStage();
}

void MainWindow::updateStage() {
    if (!stMap_) return;
    const bool visible = tabs_->value() == screens_[static_cast<size_t>(Screen::Stage)];
    if (visible) {
        const size_t sel = stageSelected();
        std::vector<StageMap::Token> tokens;
        for (size_t gi = 0; gi < mixer_.stripCount(); ++gi) {
            const auto& s = mixer_.strip(gi);
            if (s.stageX < 0 || s.stageY < 0) continue;
            StageMap::Token t;
            t.id = gi;
            t.x = s.stageX;
            t.y = s.stageY;
            t.source = s.source;
            t.name = s.name;
            t.label = s.label;
            t.faderDb = s.faderDb;
            t.dbText = stageDbText(s.faderDb);
            t.mute = s.mute;
            t.solo = s.solo;
            t.audible = mixer_.audible(gi);
            t.levelDb = gi < stLevel_.size() ? stLevel_[gi] : -90.0f;
            t.selected = gi == sel;
            tokens.push_back(std::move(t));
        }
        stMap_->setTokens(std::move(tokens));
    }
    if (stPop_ && stPop_->shown() && stPopG_ < stMeter_.size()) {
        const auto& m = stMeter_[stPopG_];
        stPopMeter_->update(0, m.peak, m.rms, m.clip, static_cast<float>(kTimerSec));
        stPopMeter_->redraw();
    }
}

void MainWindow::syncStripUi(size_t gi) {
    if (gi >= mixer_.stripCount()) return;
    const auto& s = mixer_.strip(gi);
    for (auto& ui : strips_) {
        if (ui.global != gi) continue;
        ui.fader->setDb(s.faderDb);
        ui.pan->value(s.pan);
        ui.mute->value(s.mute);
        ui.solo->value(s.solo);
        if (ui.name->value() != s.name) ui.name->value(s.name.c_str());
        ui.badge->set(s.source, s.label);
        ui.fader->redraw();
        ui.pan->redraw();
        ui.mute->redraw();
        ui.solo->redraw();
    }
    publishMixer();
    if (stPop_ && stPop_->shown() && stPopG_ == gi) refreshStagePopup();
}

void MainWindow::showStagePopup(size_t gi, int screenX, int screenY) {
    if (gi >= mixer_.stripCount()) return;
    if (!stPop_) {
        const int pw = 250, ph = 330;
        Fl_Group::current(nullptr);  // finestra indipendente
        stPop_ = new Fl_Window(pw, ph, "Regolazione rapida");
        stPop_->color(fl_rgb_color(32, 33, 36));
        stPopTitle_ = new Fl_Box(10, 6, pw - 50, 44);
        stPopTitle_->labelfont(FL_HELVETICA_BOLD);
        stPopTitle_->labelsize(14);
        stPopTitle_->labelcolor(fl_rgb_color(235, 235, 235));
        stPopTitle_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
        auto* close = new Fl_Button(pw - 38, 8, 30, 28, "X");
        close->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->stPop_->hide(); }, this);
        stPopFader_ = new L8Fader(10, 56, 70, 230);
        stPopFader_->tooltip("Volume del canale (doppio clic = 0 dB)");
        stPopFader_->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->mixer_.strip(self->stPopG_).faderDb = self->stPopFader_->db();
            self->syncStripUi(self->stPopG_);
        }, this);
        stPopMeter_ = new LevelMeterBank(84, 56, 18, 230);
        stPopMeter_->setChannels({""});
        stPopMeter_->setCompact(true);
        stPopDb_ = new Fl_Box(10, 290, 100, 24);
        stPopDb_->labelfont(FL_COURIER_BOLD);
        stPopDb_->labelsize(13);
        stPopDb_->labelcolor(fl_rgb_color(225, 225, 225));
        stPopPan_ = new PanKnob(140, 60, 70, 70);
        stPopPan_->tooltip("PAN (doppio clic = centro)");
        stPopPan_->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->mixer_.strip(self->stPopG_).pan = static_cast<float>(self->stPopPan_->value());
            self->syncStripUi(self->stPopG_);
        }, this);
        stPopSolo_ = new LitButton(120, 150, 110, 40, "SOLO", fl_rgb_color(240, 200, 40));
        stPopSolo_->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->mixer_.strip(self->stPopG_).solo = self->stPopSolo_->value() != 0;
            self->syncStripUi(self->stPopG_);
        }, this);
        stPopMute_ = new LitButton(120, 198, 110, 40, "MUTE", fl_rgb_color(230, 40, 40));
        stPopMute_->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->mixer_.strip(self->stPopG_).mute = self->stPopMute_->value() != 0;
            self->syncStripUi(self->stPopG_);
        }, this);
        auto* edit = new Fl_Button(120, 250, 110, 30, "Etichetta...");
        edit->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->editChannelLabel(self->stPopG_);
        }, this);
        stPop_->end();
        stPop_->set_non_modal();  // sopra la finestra principale, che resta utilizzabile
    }
    stPopG_ = gi;
    refreshStagePopup();
    stPopMeter_->setChannels({""});
    // Accanto al punto cliccato, dentro lo schermo.
    int sx, sy, sw, sh;
    Fl::screen_work_area(sx, sy, sw, sh, screenX, screenY);
    // screenX/screenY = angolo in alto a destra del token: a destra se c'è posto, altrimenti a sinistra.
    int px = screenX + 8;
    if (px + stPop_->w() > sx + sw) px = screenX - StageMap::kTokenW - 8 - stPop_->w();
    px = std::clamp(px, sx, sx + sw - stPop_->w());
    const int py = std::clamp(screenY - 20, sy + 30, sy + sh - stPop_->h());
    stPop_->position(px, py);
    stPop_->show();
}

void MainWindow::refreshStagePopup() {
    if (!stPop_ || stPopG_ >= mixer_.stripCount()) return;
    const auto& s = mixer_.strip(stPopG_);
    const auto* t = findSourceType(s.source);
    stPopTitleText_ = s.name + (s.label.empty() ? std::string() : "\n" + s.label) +
                      (s.label.empty() && t ? "\n" + std::string(t->name) : std::string());
    stPopTitle_->label(stPopTitleText_.c_str());
    stPopFader_->setDb(s.faderDb);
    stPopPan_->value(s.pan);
    stPopMute_->value(s.mute);
    stPopSolo_->value(s.solo);
    stPopDbText_ = s.faderDb <= kFaderMinDb ? "-inf dB" : stageDbText(s.faderDb) + " dB";
    stPopDb_->label(stPopDbText_.c_str());
    stPop_->redraw();
}

void MainWindow::editChannelLabel(size_t gi) {
    if (gi >= mixer_.stripCount()) return;
    const ChannelStrip shownStrip = mixer_.strip(gi);
    Fl_Group::current(nullptr);
    Fl_Window dlg(420, 210, "Etichetta del canale");
    auto* name = new Fl_Input(140, 16, 260, 28, "Nome breve");
    name->value(shownStrip.name.c_str());
    auto* label = new Fl_Input(140, 52, 260, 28, "Collegato a");
    label->value(shownStrip.label.c_str());
    label->tooltip("Cosa è attaccato al canale, es. \"Voce Marco\", \"Cassa\", \"Chitarra Luca\"");
    auto* type = new Fl_Choice(140, 88, 260, 28, "Tipo di sorgente");
    type->add("(nessuno)");
    int cur = 0;
    const auto& types = sourceTypes();
    for (size_t i = 0; i < types.size(); ++i) {
        type->add(types[i].name);
        if (shownStrip.source == types[i].id) cur = static_cast<int>(i) + 1;
    }
    type->value(cur);
    auto* stage = new Fl_Check_Button(140, 122, 260, 26, "Sulla mappa del palco");
    stage->value(shownStrip.stageX >= 0);
    auto* ok = new Fl_Return_Button(206, 166, 94, 32, "OK");
    auto* cancel = new Fl_Button(306, 166, 94, 32, "Annulla");
    int result = 0;
    ok->callback([](Fl_Widget* w, void* r) { *static_cast<int*>(r) = 1; w->window()->hide(); }, &result);
    cancel->callback([](Fl_Widget* w, void*) { w->window()->hide(); });
    dlg.end();
    dlg.set_modal();
    dlg.position(x() + (w() - dlg.w()) / 2, y() + (h() - dlg.h()) / 3);
    dlg.show();
    while (dlg.shown()) Fl::wait();
    // Con la finestra aperta il mixer può essere stato ricostruito (dispositivo
    // ricollegato, altro brano dal telefono): la striscia si riprende da capo.
    if (result != 1 || gi >= mixer_.stripCount()) return;
    auto& s = mixer_.strip(gi);
    s.name = name->value();
    s.label = label->value();
    s.source = type->value() > 0 ? types[static_cast<size_t>(type->value()) - 1].id : "";
    const bool wantStage = stage->value() != 0;
    if (!wantStage) s.stageX = s.stageY = -1.0f;
    syncStripUi(gi);
    if (wantStage && s.stageX < 0) placeOnStage(gi);
    refreshStageList();
    updateStage();
}

// ---------------------------------------------------------------------------
// Controllo remoto da telefono (schermata REMOTE)
// ---------------------------------------------------------------------------
// Il server HTTP (RemoteServer) gira in thread propri: qui, nel timer della
// GUI, si applicano i comandi ricevuti e si pubblica lo stato 5 volte al secondo.
namespace {
static_assert(kRemoteLiveActions.size() == 8, "azioni LIVE: stesso ordine di MainWindow::LiveAction");

std::string shortAgent(const std::string& ua) {
    for (const char* k : {"iPhone", "iPad", "Android", "Windows", "Macintosh", "Linux"})
        if (ua.find(k) != std::string::npos) return std::string(k) == "Macintosh" ? "Mac" : k;
    return "browser";
}
} // namespace

Fl_Group* MainWindow::buildRemote(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Remote)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    for (auto& b : remMon_) b[0] = b[1] = -90.0f;
    const int lx = x + 30, lw = 600;
    int yy = y + 20;
    sectionTitle(lx, yy, lw, "CONTROLLO DA TELEFONO O TABLET");
    yy += 34;
    remEnable_ = new Fl_Check_Button(lx + 150, yy, lw - 150, 26, "Avvia all'apertura del programma");
    remEnable_->value(cfg_.remote.enabled);
    yy += 36;
    remPort_ = new Fl_Input(lx + 150, yy, 110, 28, "Porta");
    remPort_->value(std::to_string(cfg_.remote.port).c_str());
    remPort_->tooltip("1024..65535 (8080 di solito va bene)");
    remPin_ = new Fl_Input(lx + 400, yy, 120, 28, "Codice PIN");
    // Chi non ha mai usato il controllo da telefono parte con un codice casuale;
    // chi vuole il server aperto può svuotare il campo.
    remPin_->value(cfg_.remote.pin.empty() && !cfg_.remote.enabled ? randomRemotePin().c_str() : cfg_.remote.pin.c_str());
    remPin_->tooltip("Da 4 a 8 cifre, chiesto dal telefono al primo accesso. Vuoto = nessun codice (sconsigliato)");
    yy += 42;
    remStart_ = new Fl_Button(lx + 150, yy, 130, 32, "Avvia");
    remStart_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if (self->remote_.running()) self->stopRemote();
        else self->startRemote();
    }, this);
    auto* save = new Fl_Button(lx + 290, yy, 100, 32, "Salva");
    save->tooltip("Salva porta, PIN e avvio automatico in config/user.json");
    save->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->readRemoteControls();
        if (!self->remError_.empty()) {
            self->setStatus(self->remError_);
            return;
        }
        std::string err;
        if (saveConfig(self->paths_.userConfig, self->cfg_, err)) {
            commitUserSettings(self->paths_.root / "config");
            self->setStatus("Impostazioni del controllo remoto salvate");
        }
        else self->setStatus("Errore nel salvataggio: " + err);
    }, this);
    yy += 44;
    remStatus_ = new Fl_Box(lx, yy, lw, 44);
    remStatus_->labelsize(14);
    remStatus_->labelfont(FL_HELVETICA_BOLD);
    remStatus_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    yy += 54;

    sectionTitle(lx, yy, lw, "INDIRIZZI DEL PC (da aprire sul telefono)");
    auto* refresh = new Fl_Button(lx + lw - 100, yy - 2, 100, 26, "Aggiorna");
    refresh->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshRemoteAddresses(); }, this);
    yy += 30;
    remAddr_ = new Fl_Hold_Browser(lx, yy, lw, 110);
    remAddr_->textsize(14);
    remAddr_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int v = self->remAddr_->value();
        if (v > 0 && static_cast<size_t>(v) <= self->remUrls_.size()) {
            self->remUrlText_ = self->remUrls_[static_cast<size_t>(v) - 1];
            self->remQr_->setText(self->remUrlText_);
            self->remUrlBig_->label(self->remUrlText_.c_str());
        }
    }, this);
    yy += 120;
    sectionTitle(lx, yy, lw, "DISPOSITIVI COLLEGATI");
    yy += 28;
    remClients_ = new Fl_Box(lx, yy, lw, 48);
    remClients_->labelsize(13);
    remClients_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    yy += 56;
    auto* help = new Fl_Box(lx, yy, lw, std::max(60, y + h - yy - 10),
                            "Come si usa\n"
                            "1. Collega telefono e PC alla stessa rete: attiva l'hotspot del PC "
                            "(Windows: Impostazioni > Rete e Internet > Hotspot mobile; Linux: hotspot Wi-Fi di "
                            "NetworkManager) oppure usa lo stesso Wi-Fi.\n"
                            "2. Scegli un PIN e premi Avvia. Windows può chiedere il permesso del firewall: "
                            "consenti l'accesso sulle reti private.\n"
                            "3. Inquadra il QR code con la fotocamera del telefono (o scrivi l'indirizzo nel browser).\n"
                            "Dal telefono: fader, mute, solo e pan del MIXER, le mandate dei 4 MONITOR "
                            "(ogni musicista regola il proprio ascolto) e i comandi della schermata LIVE.");
    help->labelsize(13);
    help->labelcolor(fl_rgb_color(185, 185, 185));
    help->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);

    // Destra: QR code grande e indirizzo.
    const int rx = lx + lw + 40, rw = x + w - rx - 30;
    sectionTitle(rx, y + 20, rw, "INQUADRA CON IL TELEFONO");
    const int qs = std::max(160, std::min(rw, h - 140));
    remQr_ = new QrView(rx + (rw - qs) / 2, y + 54, qs, qs);
    remUrlBig_ = new Fl_Box(rx, y + 60 + qs, rw, 40);
    remUrlBig_->labelsize(26);
    remUrlBig_->labelfont(FL_COURIER_BOLD);
    remUrlBig_->labelcolor(fl_rgb_color(240, 240, 240));
    remUrlBig_->align(FL_ALIGN_INSIDE | FL_ALIGN_CENTER);
    auto* spacer = new Fl_Box(rx, y + 110 + qs, rw, std::max(1, h - 120 - qs));
    g->resizable(spacer);
    g->end();

    refreshRemoteAddresses();
    if (rebuilding_) {
        // Schermata ricostruita: il server resta com'è, lo stato torna dai vecchi widget.
    } else if (cfg_.remote.enabled) startRemote();
    else {
        remStatusText_ = "Fermo. Premi Avvia per accendere il controllo da telefono.";
        remStatus_->label(remStatusText_.c_str());
    }
    return g;
}

void MainWindow::readRemoteControls() {
    remError_.clear();
    cfg_.remote.enabled = remEnable_->value() != 0;
    const std::string portText = remPort_->value();
    const bool digits = !portText.empty() && portText.size() <= 5 &&
                        std::all_of(portText.begin(), portText.end(), [](char c) { return c >= '0' && c <= '9'; });
    const unsigned long port = digits ? std::stoul(portText) : 0;
    if (port < 1024 || port > 65535) remError_ = "Porta non valida: usa un numero tra 1024 e 65535";
    else cfg_.remote.port = static_cast<unsigned>(port);
    const std::string pin = remPin_->value();
    const bool pinDigits = std::all_of(pin.begin(), pin.end(), [](char c) { return c >= '0' && c <= '9'; });
    if (!pin.empty() && (!pinDigits || pin.size() < 4 || pin.size() > 8)) remError_ = "PIN non valido: da 4 a 8 cifre (o vuoto)";
    else if (remError_.empty()) cfg_.remote.pin = pin;
}

void MainWindow::startRemote() {
    const std::string oldPin = cfg_.remote.pin;
    readRemoteControls();
    if (remError_.empty() && cfg_.remote.pin != oldPin) {  // lo stesso codice anche al prossimo avvio
        std::string err;
        if (!saveConfig(paths_.userConfig, cfg_, err)) setStatus("PIN non salvato: " + err);
    }
    if (remError_.empty()) {
        std::string err;
        if (!remote_.start("0.0.0.0", cfg_.remote.port, cfg_.remote.pin, err)) remError_ = "Server non avviato: " + err;
    }
    if (!remError_.empty()) {
        remStatusText_ = remError_;
        remStatus_->labelcolor(fl_rgb_color(235, 80, 70));
    } else {
        remStatusText_ = "ATTIVO sulla porta " + std::to_string(remote_.port()) +
                         (cfg_.remote.pin.empty() ? "  -  nessun PIN: chiunque sulla rete può comandare il mixer"
                                                  : "  -  protetto da PIN");
        remStatus_->labelcolor(cfg_.remote.pin.empty() ? fl_rgb_color(245, 190, 60) : fl_rgb_color(90, 210, 110));
        remote_.publishState(remoteStateJson());
    }
    remStatus_->label(remStatusText_.c_str());
    remStatus_->redraw();
    remStart_->label(remote_.running() ? "Ferma" : "Avvia");
    remStart_->redraw();
    refreshRemoteAddresses();
}

void MainWindow::stopRemote() {
    remote_.stop();
    remStatusText_ = "Fermo. Premi Avvia per accendere il controllo da telefono.";
    remStatus_->labelcolor(fl_rgb_color(225, 225, 225));
    remStatus_->label(remStatusText_.c_str());
    remStatus_->redraw();
    remStart_->label("Avvia");
    remStart_->redraw();
    remClientsText_.clear();
    remClients_->label("");
    remClients_->redraw();
}

void MainWindow::refreshRemoteAddresses() {
    const unsigned port = remote_.running() ? remote_.port() : cfg_.remote.port;
    const std::string keep = remUrlText_;
    remUrls_.clear();
    remAddr_->clear();
    for (const auto& a : localIPv4Addresses()) {
        const std::string url = "http://" + a.address + (port == 80 ? "" : ":" + std::to_string(port));
        remUrls_.push_back(url);
        remAddr_->add(("@." + url + "     " + a.interfaceName + (a.hotspot ? "   [HOTSPOT]" : "")).c_str());
    }
    if (remUrls_.empty()) remAddr_->add("@.Nessuna rete attiva: accendi l'hotspot o collega il Wi-Fi, poi Aggiorna");
    // Si tiene l'indirizzo scelto prima, altrimenti il primo (l'hotspot, se c'è).
    int sel = remUrls_.empty() ? 0 : 1;
    for (size_t i = 0; i < remUrls_.size(); ++i)
        if (remUrls_[i] == keep) sel = static_cast<int>(i) + 1;
    remAddr_->value(sel);
    remUrlText_ = sel > 0 ? remUrls_[static_cast<size_t>(sel) - 1] : std::string();
    remQr_->setText(remUrlText_);
    remUrlBig_->label(remUrlText_.c_str());
    remUrlBig_->redraw();
}

void MainWindow::updateRemote() {
    if (!remote_.running()) return;
    bool changed = false;
    if (!remBusy_) {
        remBusy_ = true;  // LOAD o cambio brano possono aprire una conferma modale
        for (const auto& c : remote_.takeCommands()) remPending_.push_back(c);
        // Un comando LIVE può ricostruire le schermate: con un menu a tendina
        // aperto sul PC aspetta, mentre fader e mute passano subito.
        const bool menuOpen = Fl::grab() != nullptr;
        std::vector<RemoteCommand> todo;
        todo.swap(remPending_);
        for (const auto& c : todo) {
            if (menuOpen && c.type == RemoteCommand::Type::Live) {
                remPending_.push_back(c);
                continue;
            }
            applyRemoteCommand(c);
            changed = true;
        }
        remBusy_ = false;
    }
    if (changed || ++remTick_ % 6 == 0) remote_.publishState(remoteStateJson());
    if (remTick_ % 30 == 0) {
        const auto clients = remote_.recentClients(5.0);
        std::string t;
        for (const auto& c : clients) t += (t.empty() ? "" : "\n") + c.address + "   (" + shortAgent(c.agent) + ")";
        if (t.empty()) t = "Nessuno (la pagina interroga il PC 4 volte al secondo mentre è aperta)";
        if (t != remClientsText_) {
            remClientsText_ = t;
            remClients_->label(remClientsText_.c_str());
            remClients_->redraw();
        }
    }
}

void MainWindow::applyRemoteCommand(const RemoteCommand& c) {
    using T = RemoteCommand::Type;
    const auto strip = static_cast<size_t>(std::max(c.strip, 0));
    const bool stripOk = c.strip >= 0 && strip < mixer_.stripCount();
    const bool busOk = c.bus >= 0 && c.bus < static_cast<int>(kMonitorBuses);
    const auto bus = static_cast<unsigned>(std::max(c.bus, 0));
    const float db = std::clamp(c.value, kFaderMinDb, kFaderMaxDb);
    // Mandata: aggiorna anche la striscia di MONITOR se è il bus visibile.
    auto syncSend = [&](size_t g) {
        if (bus != monSel_) return;
        const auto& sd = mixer_.monitorSend(bus, g);
        for (auto& ui : monStrips_) {
            if (ui.global != g) continue;
            ui.fader->setDb(sd.levelDb);
            ui.mute->value(sd.mute);
            ui.fader->redraw();
            ui.mute->redraw();
        }
    };
    switch (c.type) {
    case T::Fader:
    case T::Pan:
    case T::Mute:
    case T::Solo: {
        if (!stripOk) return;
        auto& s = mixer_.strip(strip);
        if (c.type == T::Fader) s.faderDb = db;
        else if (c.type == T::Pan) s.pan = std::clamp(c.value, -1.0f, 1.0f);
        else if (c.type == T::Mute) s.mute = c.on;
        else s.solo = c.on;
        syncStripUi(strip);  // strisce del MIXER, motore audio, mini mixer di STAGE
        break;
    }
    case T::MasterFader:
        mixer_.master().faderDb = db;
        masterFader_->setDb(db);
        masterFader_->redraw();
        publishMixer();
        break;
    case T::MasterMute:
        mixer_.master().mute = c.on;
        masterMute_->value(c.on);
        masterMute_->redraw();
        publishMixer();
        break;
    case T::SendLevel:
    case T::SendMute:
        if (!busOk || !stripOk) return;
        if (c.type == T::SendLevel) mixer_.monitorSend(bus, strip).levelDb = db;
        else mixer_.monitorSend(bus, strip).mute = c.on;
        syncSend(strip);
        publishMonitors();
        break;
    case T::MonitorFader:
    case T::MonitorMute:
        if (!busOk) return;
        if (c.type == T::MonitorFader) mixer_.monitor(bus).faderDb = db;
        else mixer_.monitor(bus).mute = c.on;
        if (bus == monSel_) refreshMonitorPanel();
        publishMonitors();
        break;
    case T::Live:
        if (c.action >= 0 && c.action < static_cast<int>(kRemoteLiveActions.size())) liveAction(c.action);
        break;
    }
}

std::string MainWindow::remoteStateJson() const {
    using nlohmann::json;
    // In double: arrotondati, senza le cifre spurie della conversione da float.
    auto r1 = [](float v) { return std::round(static_cast<double>(v) * 10.0) / 10.0; };
    auto r3 = [](float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; };
    json strips = json::array();
    for (size_t g = 0; g < mixer_.stripCount(); ++g) {
        const auto& s = mixer_.strip(g);
        const auto* type = findSourceType(s.source);
        strips.push_back({{"id", g},
                          {"name", s.name},
                          {"label", s.label},
                          {"source", s.source},
                          {"sourceName", type ? type->name : ""},
                          {"virtual", g >= mixer_.size()},
                          {"db", r1(s.faderDb)},
                          {"pos", r3(faderDbToPos(s.faderDb))},
                          {"pan", r3(s.pan)},
                          {"mute", s.mute},
                          {"solo", s.solo},
                          {"audible", mixer_.audible(g)},
                          {"level", r1(g < stLevel_.size() ? stLevel_[g] : -90.0f)}});
    }
    json monitors = json::array();
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        const auto& m = mixer_.monitor(b);
        json sends = json::array();
        for (size_t g = 0; g < mixer_.stripCount(); ++g) {
            const auto& sd = mixer_.monitorSend(b, g);
            sends.push_back({{"db", r1(sd.levelDb)}, {"pos", r3(faderDbToPos(sd.levelDb))}, {"mute", sd.mute}});
        }
        monitors.push_back({{"name", m.name},
                            {"db", r1(m.faderDb)},
                            {"pos", r3(faderDbToPos(m.faderDb))},
                            {"mute", m.mute},
                            {"level", {r1(remMon_[b][0]), r1(remMon_[b][1])}},
                            {"sends", std::move(sends)}});
    }
    const auto& ms = mixer_.master();
    auto trim = [](std::string t) {
        const auto a = t.find_first_not_of(' ');
        return a == std::string::npos ? std::string() : t.substr(a);
    };
    const auto lt = liveTexts();
    std::string scene = trim(lt[2]);
    if (scene.rfind("SCENA: ", 0) == 0) scene = scene.substr(7);
    const bool playing = engine_.backing().state() == BackingPlayer::State::Playing ||
                         engine_.multitrack().state() == BackingPlayer::State::Playing;
    const json j = {{"engine", engineStateName(engine_.status().state)},
                    {"minDb", kFaderMinDb},
                    {"maxDb", kFaderMaxDb},
                    {"strips", std::move(strips)},
                    {"master",
                     {{"db", r1(ms.faderDb)},
                      {"pos", r3(faderDbToPos(ms.faderDb))},
                      {"mute", ms.mute},
                      {"level", {r1(remMaster_[0]), r1(remMaster_[1])}}}},
                    {"monitors", std::move(monitors)},
                    {"live",
                     {{"song", trim(lt[0])},
                      {"next", trim(lt[1])},
                      {"scene", scene == "-" ? std::string() : scene},
                      {"player", trim(lt[3])},
                      {"rec", recording_ ? trim(lt[5]) : std::string()},
                      {"playing", playing}}}};
    // Un nome non in UTF-8 (es. file copiato da un altro sistema) non deve fermare il programma.
    return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// ---------------------------------------------------------------------------
// SPARTITO: spartito che segue l'esecuzione e direttore per i musicisti
// ---------------------------------------------------------------------------
namespace {
const char* const kFollowModes[] = {"Ascolto dei musicisti", "Base (BACKING TRACK)", "Tempo fisso (non ascolta)"};

Fl_Value_Input* scoreNumber(int x, int y, int w, const char* label, double lo, double hi, double step, const char* tip) {
    auto* v = new Fl_Value_Input(x, y, w, 28, label);
    v->bounds(lo, hi);
    v->step(step);
    v->tooltip(tip);
    v->when(FL_WHEN_RELEASE | FL_WHEN_ENTER_KEY);
    return v;
}
} // namespace

Fl_Group* MainWindow::buildScore(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Score)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int lx = x + 20, lw = std::clamp(w * 36 / 100, 380, 460);
    int yy = y + 12;
    auto cb = [](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readScoreControls(); };

    sectionTitle(lx, yy, lw, "SPARTITO (MusicXML)");
    yy += 28;
    auto* open = new Fl_Button(lx, yy, 110, 30, "Apri...");
    open->tooltip("Spartito MusicXML: .musicxml, .xml o .mxl (da MuseScore: File > Esporta > MusicXML)");
    open->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->openScoreFile(); }, this);
    auto* close = new Fl_Button(lx + 118, yy, 90, 30, "Chiudi");
    close->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->scoreSetup_.file.clear();
        self->clearScore();
        self->refreshScorePanel();
        self->saveScoreSetup();
    }, this);
    auto* full = new Fl_Button(lx + 216, yy, lw - 216, 30, "Direttore a schermo intero");
    full->tooltip("Finestra con solo il direttore: spostala sul secondo schermo per i musicisti (doppio clic = schermo intero)");
    full->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->showConductorWindow(); }, this);
    yy += 36;
    scFile_ = new Fl_Box(lx, yy, lw, 22);
    scFile_->labelfont(FL_HELVETICA_BOLD);
    scFile_->labelsize(14);
    scFile_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    yy += 22;
    scInfo_ = new Fl_Box(lx, yy, lw, 38);
    scInfo_->labelsize(12);
    scInfo_->labelcolor(fl_rgb_color(185, 185, 185));
    scInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    yy += 42;

    sectionTitle(lx, yy, lw, "COSA SEGUIRE");
    yy += 28;
    const int fx = lx + 100, fw = lw - 100;
    scPart_ = new Fl_Choice(fx, yy, fw, 28, "Parte");
    scPart_->tooltip("Le note da riconoscere: la parte di chi viene ascoltato, o tutte se ascolti l'insieme");
    scPart_->callback(cb, this);
    yy += 32;
    scMode_ = new Fl_Choice(fx, yy, fw, 28, "Segue");
    for (const char* m : kFollowModes) scMode_->add(m);
    scMode_->tooltip("Ascolto: rallenta e si ferma con i musicisti. Base: segue la base musicale. "
                     "Tempo fisso: ascolto spento, il direttore va ai BPM impostati (0 = tempo scritto)");
    scMode_->callback(cb, this);
    yy += 32;
    scInput_ = new Fl_Choice(fx, yy, fw, 28, "Ascolta");
    scInput_->tooltip("Ingresso del mixer da ascoltare (es. il violino), o il Master per l'insieme");
    scInput_->callback(cb, this);
    yy += 32;
    scGate_ = scoreNumber(fx, yy, 70, "Silenzio dB", -90, -10, 1,
                          "Sotto questo livello i musicisti tacciono (guarda il livello ascoltato qui a destra)");
    scGate_->callback(cb, this);
    scLevel_ = new Fl_Box(fx + 76, yy, fw - 76, 28);
    scLevel_->labelsize(12);
    scLevel_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    yy += 32;
    scStop_ = scoreNumber(fx, yy, 70, "Fermo dopo s", 0.2, 5, 0.1,
                          "Silenzio dove lo spartito ha note per questo tempo = i musicisti si sono fermati");
    scStop_->callback(cb, this);
    scTol_ = scoreNumber(fx + fw - 70, yy, 70, "Tolleranza", 0, 3, 0.5,
                         "Semitoni di differenza fra la nota suonata e quella scritta che contano ancora come giusti "
                         "(0..3). Serve a far andare avanti il direttore, non a controllare l'intonazione: "
                         "più alta = conta di più il tempo e meno le singole note");
    scTol_->callback(cb, this);
    yy += 32;
    scOffset_ = scoreNumber(fx, yy, 70, "Base: inizio", 0, 600, 0.01,
                            "Base: secondo della base in cui cade il primo movimento della battuta 1");
    scOffset_->callback(cb, this);
    scTempo_ = scoreNumber(fx + fw - 70, yy, 70, "BPM fissi", 0, 400, 1,
                           "Tempo fisso: movimenti al minuto del direttore (20..400). 0 = tempo scritto nello spartito");
    scTempo_->callback(cb, this);
    yy += 38;

    sectionTitle(lx, yy, lw, "COMANDI");
    yy += 28;
    scStart_ = new Fl_Button(lx, yy, 120, 34, "AVVIA");
    scStart_->labelfont(FL_HELVETICA_BOLD);
    scStart_->tooltip("Ascolto: aspetta il primo suono e parte con i musicisti");
    scStart_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& f = self->engine_.follower();
        if (f.running()) f.stop();
        else f.start();
    }, this);
    auto* home = new Fl_Button(lx + 128, yy, 130, 34, "Dall'inizio");
    home->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->engine_.follower().locate(0); }, this);
    yy += 40;
    scGoto_ = new Fl_Input(fx, yy, 70, 28, "Battuta");
    scGoto_->tooltip("Numero della battuta da cui ripartire (anche clic sul rullo dello spartito)");
    scGoto_->when(FL_WHEN_ENTER_KEY_ALWAYS);
    scGoto_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->scoreGotoMeasure(); }, this);
    auto* go = new Fl_Button(fx + 76, yy, 60, 28, "Vai");
    go->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->scoreGotoMeasure(); }, this);
    yy += 36;
    auto* help = new Fl_Box(lx, yy, lw, std::max(1, y + h - yy - 8),
                            "Ascolto: avvia e suona. La posizione segue le note che arrivano dall'ingresso scelto, "
                            "rallenta e accelera con i musicisti; se smettono dove lo spartito ha note torna al punto "
                            "in cui si sono fermati e aspetta. Le pause scritte vengono contate. "
                            "I musicisti vedono il direttore dalla finestra a schermo intero o da un tablet: "
                            "indirizzo del controllo remoto + /direttore (schermata REMOTE).");
    help->labelsize(12);
    help->labelcolor(fl_rgb_color(160, 160, 160));
    help->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);

    // Destra: direttore e rullo dello spartito.
    const int rx = lx + lw + 24, rw = x + w - rx - 16;
    const int rollH = std::clamp(h / 4, 110, 220);
    scConductor_ = new ConductorView(rx, y + 12, rw, h - rollH - 32);
    scRoll_ = new ScoreRollView(rx, y + h - rollH - 12, rw, rollH);
    scRoll_->onLocate = [this](double pos) { engine_.follower().locate(pos); };
    g->end();

    if (!rebuilding_) {
        // Ultimo spartito aperto (senza profilo di brano).
        std::ifstream in{paths_.root / "config" / "spartito.json", std::ios::binary};
        if (in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            ScoreSetup sc;
            if (scoreSetupFromJson(ss.str(), paths_.root / "config", sc)) {
                scoreSetup_ = sc;
                if (!sc.file.empty() && !loadScoreFile(sc.file, true)) clearScore();
                scoreSetup_.follow = sc.follow;
            }
        }
        engine_.follower().setSettings(scoreSetup_.follow);
    }
    refreshScorePanel();
    return g;
}

void MainWindow::refreshScorePanel() {
    if (!scPart_) return;
    const auto& f = scoreSetup_.follow;
    scPart_->clear();
    scPart_->add("Tutte le parti");
    int partSel = 0;
    if (score_)
        for (size_t i = 0; i < score_->parts.size() && i < 64; ++i) {
            scPart_->add(menuText(std::to_string(i + 1) + ". " + score_->parts[i].name).c_str());
            if (f.partMask == (uint64_t{1} << i)) partSel = static_cast<int>(i) + 1;
        }
    scPart_->value(partSel);
    scMode_->value(static_cast<int>(f.mode));
    const unsigned nIn = std::max(12u, engine_.inputChannels());
    scInput_->clear();
    scInput_->add("MASTER (insieme, dal mixer)");
    for (unsigned c = 0; c < nIn; ++c) {
        std::string name = c < engine_.inputChannels() ? engine_.inputChannelName(c) : "Ingresso " + std::to_string(c + 1);
        if (c < mixer_.size() && !mixer_.strip(c).label.empty()) name += "  -  " + mixer_.strip(c).label;
        scInput_->add(menuText(name).c_str());
    }
    scInput_->value(f.input == kFollowInputMaster ? 0 : std::clamp(f.input + 1, 1, static_cast<int>(nIn)));
    scGate_->value(f.gateDb);
    scStop_->value(f.stopSec);
    scOffset_->value(f.backingOffsetSec);
    scTempo_->value(std::round(f.fixedBpm));
    scTol_->value(f.toleranceSemi);
    const bool audio = f.mode == FollowMode::Audio;
    audio ? scInput_->activate() : scInput_->deactivate();
    audio ? scGate_->activate() : scGate_->deactivate();
    audio ? scStop_->activate() : scStop_->deactivate();
    audio ? scTol_->activate() : scTol_->deactivate();
    f.mode == FollowMode::Backing ? scOffset_->activate() : scOffset_->deactivate();
    f.mode == FollowMode::Free ? scTempo_->activate() : scTempo_->deactivate();
    if (score_) {
        scFileText_ = scoreSetup_.file.filename().string();
        const double bpm = score_->tempos.empty() ? 120 : score_->tempos.front().bpm;
        scInfoText_ = (score_->title.empty() ? std::string("(senza titolo)") : score_->title) +
                      (score_->composer.empty() ? "" : " - " + score_->composer) + "\n" +
                      std::to_string(score_->parts.size()) + (score_->parts.size() == 1 ? " parte, " : " parti, ") +
                      std::to_string(score_->sourceMeasures) + " battute" +
                      (static_cast<int>(score_->measures.size()) != score_->sourceMeasures
                           ? " (" + std::to_string(score_->measures.size()) + " con i ritornelli)"
                           : std::string()) +
                      ", tempo " + std::to_string(static_cast<int>(std::lround(bpm))) + ", " +
                      std::to_string(static_cast<int>(score_->secondsAt(score_->length()) / 60.0)) + "'" +
                      std::to_string(static_cast<int>(std::fmod(score_->secondsAt(score_->length()), 60.0))) + "\"";
    } else {
        scFileText_ = scoreSetup_.file.empty() ? "Nessuno spartito" : scoreSetup_.file.filename().string() + " (non letto)";
        scInfoText_ = "Esporta lo spartito in MusicXML da MuseScore, Finale, Sibelius o Dorico.";
    }
    scFile_->label(scFileText_.c_str());
    scInfo_->label(scInfoText_.c_str());
    scRoll_->setScore(score_, f.partMask);
    if (scGoto_->parent()) scGoto_->parent()->redraw();
}

void MainWindow::readScoreControls() {
    if (!scPart_) return;
    auto& f = scoreSetup_.follow;
    const int part = scPart_->value();
    // Senza spartito caricato (es. disco scollegato) l'elenco delle parti è vuoto: la scelta resta.
    if (score_) f.partMask = part <= 0 ? 0 : uint64_t{1} << (part - 1);
    f.mode = static_cast<FollowMode>(std::clamp(scMode_->value(), 0, 2));
    const int in = scInput_->value();
    f.input = in <= 0 ? kFollowInputMaster : in - 1;
    f.gateDb = static_cast<float>(std::clamp(scGate_->value(), -90.0, -10.0));
    f.stopSec = static_cast<float>(std::clamp(scStop_->value(), 0.2, 5.0));
    f.backingOffsetSec = std::clamp(scOffset_->value(), 0.0, 600.0);
    const double bpm = scTempo_->value();
    f.fixedBpm = bpm < 1 ? 0.0f : static_cast<float>(std::clamp(bpm, 20.0, 400.0));
    f.freeTempo = 1.0f;  // 0 BPM = esattamente il tempo scritto
    f.toleranceSemi = static_cast<float>(std::clamp(std::round(scTol_->value() * 2.0) / 2.0, 0.0, 3.0));
    engine_.follower().setSettings(f);
    refreshScorePanel();
    saveScoreSetup();
}

void MainWindow::saveScoreSetup() {
    // Senza profilo di brano lo spartito si riapre all'avvio; con il profilo
    // viaggia nel profilo (salvataggio del brano).
    std::ofstream out{paths_.root / "config" / "spartito.json", std::ios::binary | std::ios::trunc};
    if (out) out << scoreSetupToJson(scoreSetup_, paths_.root / "config");
}

void MainWindow::openScoreFile() {
    Fl_Native_File_Chooser fc;
    fc.title("Spartito MusicXML");
    fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
    fc.filter("MusicXML\t*.{musicxml,xml,mxl,MUSICXML,XML,MXL}");
    if (!scoreSetup_.file.empty()) fc.directory(scoreSetup_.file.parent_path().string().c_str());
    if (fc.show() != 0 || !fc.filename() || !*fc.filename()) return;
    if (loadScoreFile(std::filesystem::path(fc.filename()), false)) {
        scoreSetup_.follow.partMask = 0;  // nuovo spartito: tutte le parti, poi si sceglie
        engine_.follower().setSettings(scoreSetup_.follow);
        refreshScorePanel();
        saveScoreSetup();
    }
}

bool MainWindow::loadScoreFile(const std::filesystem::path& file, bool quiet) {
    auto sc = std::make_shared<Score>();
    std::string err;
    std::vector<std::string> warnings;
    if (!loadScore(file, *sc, err, &warnings)) {
        if (!quiet) fl_alert("Spartito non letto:\n%s", err.c_str());
        setStatus("Spartito non letto: " + err);
        return false;
    }
    score_ = sc;
    scoreSetup_.file = file;
    engine_.follower().setScore(score_);
    engine_.follower().setSettings(scoreSetup_.follow);
    std::string msg = "Spartito: " + (sc->title.empty() ? file.filename().string() : sc->title);
    for (const auto& w : warnings) msg += "  | " + w;
    setStatus(msg);
    refreshScorePanel();
    return true;
}

void MainWindow::clearScore() {
    score_.reset();
    engine_.follower().setScore(nullptr);
    refreshScorePanel();
}

void MainWindow::scoreGotoMeasure() {
    if (!score_ || !scGoto_) return;
    const std::string n = scGoto_->value();
    const int m = score_->findMeasure(n);
    if (m < 0) {
        setStatus("Battuta " + n + " non trovata nello spartito");
        return;
    }
    engine_.follower().locate(score_->measures[static_cast<size_t>(m)].start);
    setStatus("Si riparte dalla battuta " + n);
}

void MainWindow::showConductorWindow() {
    if (!condWin_) {
        condWin_ = new Fl_Double_Window(900, 600, "ZOOM L-8 ADVANCED - Direttore");
        condWinView_ = new ConductorView(0, 0, 900, 600);
        condWin_->resizable(condWinView_);
        condWin_->end();
        condWin_->size_range(320, 240);
        condWinView_->fullscreenOnDoubleClick = true;
        condWin_->callback([](Fl_Widget* w, void*) { w->hide(); });
    }
    condWin_->show();
}

void MainWindow::updateScore() {
    auto& f = engine_.follower();
    if (scoreSetup_.follow.mode == FollowMode::Backing) {
        const auto& pl = engine_.backing().state() != BackingPlayer::State::Empty ? engine_.backing() : engine_.multitrack();
        f.setBackingClock(pl.position(), pl.state() == BackingPlayer::State::Playing);
    }
    const bool tab = tabs_->value() == screens_[static_cast<size_t>(Screen::Score)];
    const bool win = condWin_ && condWin_->shown();
    if (!tab && !win && !remote_.running()) return;
    const auto s = f.state();
    if (tab) {
        scConductor_->setState(s);
        scRoll_->setPosition(s.pos, s.status == FollowStatus::Following);
        const bool run = f.running();
        if (std::string(scStart_->label()) != (run ? "FERMA" : "AVVIA")) {
            scStart_->label(run ? "FERMA" : "AVVIA");
            scStart_->redraw();
        }
        char buf[64];
        if (scoreSetup_.follow.mode == FollowMode::Audio)
            std::snprintf(buf, sizeof buf, "ascolto %.0f dB%s", std::max(-99.0f, s.levelDb),
                          s.levelDb > scoreSetup_.follow.gateDb ? "  (suono)" : "  (silenzio)");
        else
            buf[0] = 0;
        if (scLevelText_ != buf) {
            scLevelText_ = buf;
            scLevel_->label(scLevelText_.c_str());
            scLevel_->labelcolor(s.levelDb > scoreSetup_.follow.gateDb ? fl_rgb_color(90, 210, 110) : fl_rgb_color(170, 170, 175));
            scLevel_->redraw();
        }
    }
    if (win) condWinView_->setState(s);
    if (remote_.running()) remote_.publishScore(scoreStateJson(s));
}

std::string MainWindow::scoreStateJson(const FollowState& s) const {
    using nlohmann::json;
    auto r3 = [](double v) { return std::round(v * 1000.0) / 1000.0; };
    const json j = {{"status", followStatusName(s.status)},
                    {"following", s.status == FollowStatus::Following},
                    {"title", score_ ? score_->title : std::string()},
                    {"measure", s.measureNumber},
                    {"beat", s.beat},
                    {"beats", s.beatsInMeasure},
                    {"phase", r3(s.beatPhase)},
                    {"beatSec", r3(s.beatSec)},
                    {"bpm", std::round(s.bpm / std::max(1e-9, s.beatUnit))},
                    {"scoreBpm", std::round(s.scoreBpm / std::max(1e-9, s.beatUnit))},
                    {"ratio", r3(s.tempoRatio)},
                    {"rehearsal", s.rehearsal},
                    {"next", s.nextMark},
                    {"nextBeats", std::ceil(s.nextMarkBeats)},
                    {"pos", r3(s.pos)}};
    return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}


// ---------------------------------------------------------------------------
// ACCORDATORE
// ---------------------------------------------------------------------------
Fl_Group* MainWindow::buildTuner(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Tuner)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int lx = x + 20, lw = std::clamp(w * 34 / 100, 360, 440);
    const int fx = lx + 110, fw = lw - 110;
    int yy = y + 12;
    auto cb = [](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readTunerControls(); };

    sectionTitle(lx, yy, lw, "COSA ASCOLTARE");
    yy += 28;
    tuInput_ = new Fl_Choice(fx, yy, fw, 28, "Ingresso");
    tuInput_->tooltip("L'ingresso del mixer dove è collegato lo strumento da accordare");
    tuInput_->callback(cb, this);
    yy += 32;
    tuGate_ = scoreNumber(fx, yy, 70, "Soglia dB", -90, -10, 1,
                          "Sotto questo livello l'accordatore non legge (alzala se il rumore del palco dà letture false)");
    tuGate_->callback(cb, this);
    tuLevel_ = new Fl_Box(fx + 76, yy, fw - 76, 28);
    tuLevel_->labelsize(12);
    tuLevel_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    yy += 38;

    sectionTitle(lx, yy, lw, "STRUMENTO");
    yy += 28;
    tuInstrument_ = new Fl_Choice(fx, yy, fw, 28, "Strumento");
    for (const auto& ins : tunerInstruments()) tuInstrument_->add(menuText(ins.name).c_str());
    tuInstrument_->tooltip("Con uno strumento a corde la lettura è riferita alla corda più vicina");
    tuInstrument_->callback(cb, this);
    yy += 32;
    tuString_ = new Fl_Choice(fx, yy, fw, 28, "Corda");
    tuString_->tooltip("Automatica: la corda più vicina alla nota suonata. Una corda scelta: lo scarto è sempre da quella "
                       "(utile con una corda molto scordata)");
    tuString_->callback(cb, this);
    yy += 32;
    tuTranspose_ = new Fl_Choice(fx, yy, fw, 28, "Tonalità");
    for (const auto& t : tunerTransposes()) tuTranspose_->add(menuText(t.name).c_str());
    tuTranspose_->tooltip("Strumenti traspositori: la nota mostrata è quella scritta sulla parte");
    tuTranspose_->callback(cb, this);
    yy += 38;

    sectionTitle(lx, yy, lw, "RIFERIMENTO");
    yy += 28;
    tuRef_ = scoreNumber(fx, yy, 70, "La4 Hz", 415, 466, 0.5, "Frequenza del La centrale (440 standard, 442-443 orchestra)");
    tuRef_->callback(cb, this);
    const int qb = (fw - 76 - 8) / 3;
    const double quick[] = {440, 442, 443};
    for (int i = 0; i < 3; ++i) {
        auto* b = new Fl_Button(fx + 76 + i * (qb + 4), yy, qb, 28);
        b->copy_label(std::to_string(static_cast<int>(quick[i])).c_str());
        b->callback([](Fl_Widget* w, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->tuRef_->value(std::atof(w->label()));
            self->readTunerControls();
        }, this);
    }
    yy += 32;
    tuTol_ = scoreNumber(fx, yy, 70, "Tolleranza", 0.5, 20, 0.5, "Scarto in cent entro cui la nota è intonata (verde)");
    tuTol_->callback(cb, this);
    yy += 32;
    tuNotation_ = new Fl_Choice(fx, yy, fw, 28, "Nomi note");
    tuNotation_->add("Do Re Mi (italiano)");
    tuNotation_->add("C D E (inglese)");
    tuNotation_->callback(cb, this);
    yy += 38;
    auto* help = new Fl_Box(lx, yy, lw, std::max(1, y + h - yy - 8),
                            "Suona una nota alla volta, lasciandola suonare. La lancetta al centro e la nota in verde "
                            "= intonato; a sinistra la nota è calante (tendi la corda), a destra crescente (allentala). "
                            "L'accordatore ascolta solo mentre questa schermata è aperta e non cambia il suono: "
                            "se il pubblico non deve sentire l'accordatura abbassa il fader dello strumento sul mixer.");
    help->labelsize(12);
    help->labelcolor(fl_rgb_color(160, 160, 160));
    help->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);

    const int rx = lx + lw + 24, rw = x + w - rx - 16;
    tuView_ = new TunerView(rx, y + 12, rw, h - 24);
    g->end();

    if (!rebuilding_) {
        if (std::ifstream in{paths_.root / "config" / "accordatore.json", std::ios::binary}) {
            std::ostringstream ss;
            ss << in.rdbuf();
            tunerSettingsFromJson(ss.str(), tunerSettings_);
        }
        engine_.tuner().setSettings(tunerSettings_);
    }
    refreshTunerPanel();
    return g;
}

void MainWindow::refreshTunerPanel() {
    if (!tuInput_) return;
    const auto& s = tunerSettings_;
    const unsigned nIn = std::max(12u, engine_.inputChannels());
    tuInput_->clear();
    for (unsigned c = 0; c < nIn; ++c) {
        std::string name = c < engine_.inputChannels() ? engine_.inputChannelName(c) : "Ingresso " + std::to_string(c + 1);
        if (c < mixer_.size() && !mixer_.strip(c).label.empty()) name += "  -  " + mixer_.strip(c).label;
        tuInput_->add(menuText(name).c_str());
    }
    tuInput_->value(std::clamp(s.input, 0, static_cast<int>(nIn) - 1));
    tuInstrument_->value(s.instrument);
    tuString_->clear();
    tuString_->add("Automatica (la più vicina)");
    const auto& strings = tunerInstruments()[static_cast<size_t>(s.instrument)].strings;
    for (size_t i = 0; i < strings.size(); ++i)
        tuString_->add(menuText(std::to_string(i + 1) + ". " + tunerNoteName(strings[i], s.notation)).c_str());
    tuString_->value(s.string + 1);
    strings.empty() ? tuString_->deactivate() : tuString_->activate();
    tuTranspose_->value(s.transpose);
    tuRef_->value(s.referenceHz);
    tuTol_->value(s.toleranceCents);
    tuGate_->value(s.gateDb);
    tuNotation_->value(s.notation == TunerNotation::English ? 1 : 0);
    tuView_->setState(engine_.tuner().state(), s);
}

void MainWindow::readTunerControls() {
    if (!tuInput_) return;
    auto& s = tunerSettings_;
    s.input = std::max(0, tuInput_->value());
    const int ins = std::clamp(tuInstrument_->value(), 0, static_cast<int>(tunerInstruments().size()) - 1);
    if (ins != s.instrument) {
        s.instrument = ins;
        s.string = -1;  // altro strumento: corda automatica
    } else {
        s.string = tuString_->value() - 1;
    }
    s.transpose = std::max(0, tuTranspose_->value());
    s.referenceHz = static_cast<float>(std::clamp(tuRef_->value(), 415.0, 466.0));
    s.toleranceCents = static_cast<float>(std::clamp(tuTol_->value(), 0.5, 20.0));
    s.gateDb = static_cast<float>(std::clamp(tuGate_->value(), -90.0, -10.0));
    s.notation = tuNotation_->value() == 1 ? TunerNotation::English : TunerNotation::Italian;
    engine_.tuner().setSettings(s);
    refreshTunerPanel();
    std::ofstream out{paths_.root / "config" / "accordatore.json", std::ios::binary | std::ios::trunc};
    if (out) out << tunerSettingsToJson(s);
}

void MainWindow::updateTuner() {
    auto& t = engine_.tuner();
    const bool tab = tuView_ && tabs_->value() == screens_[static_cast<size_t>(Screen::Tuner)];
    if (tab && !t.enabled()) refreshTunerPanel();  // nomi e etichette degli ingressi aggiornati
    t.setEnabled(tab);
    if (!tab) return;
    const auto st = t.state();
    if (st.serial == tuSerial_) return;
    tuSerial_ = st.serial;
    tuView_->setState(st, tunerSettings_);
    char buf[64];
    const bool sound = st.levelDb >= tunerSettings_.gateDb;
    std::snprintf(buf, sizeof buf, "livello %.0f dB%s", std::max(-99.0f, st.levelDb), sound ? "" : "  (troppo basso)");
    if (tuLevelText_ != buf) {
        tuLevelText_ = buf;
        tuLevel_->label(tuLevelText_.c_str());
        tuLevel_->labelcolor(sound ? fl_rgb_color(90, 210, 110) : fl_rgb_color(170, 170, 175));
        tuLevel_->redraw();
    }
}


// ---------------------------------------------------------------------------
// SCHEDA SD dello L-8
// ---------------------------------------------------------------------------
Fl_Group* MainWindow::buildSdCard(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::SdCard)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int lx = x + 20, right = x + w - 20;
    int yy = y + 12;

    sdSource_ = new Fl_Choice(lx + 70, yy, std::clamp(w * 36 / 100, 300, 560), 28, "Sorgente");
    sdSource_->tooltip("La scheda SD del mixer (trovata da sola quando il PC la vede), le copie già fatte sul PC "
                       "o una cartella scelta da te");
    sdSource_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int i = self->sdSource_->value();
        if (i >= 0 && static_cast<size_t>(i) < self->sdSourcePaths_.size()) self->sdScan(self->sdSourcePaths_[static_cast<size_t>(i)]);
    }, this);
    int bx = sdSource_->x() + sdSource_->w() + 8;
    auto* again = new Fl_Button(bx, yy, 120, 28, "Rileggi");
    again->tooltip("Cerca di nuovo le schede collegate e rilegge la sorgente scelta");
    again->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->sdCards_ = findL8Cards();
        self->refreshSdSources();
        if (!self->sdRoot_.empty()) self->sdScan(self->sdRoot_);
        else if (!self->sdCards_.empty()) self->sdScan(self->sdCards_.front());
    }, this);
    bx += 128;
    auto* pick = new Fl_Button(bx, yy, 160, 28, "Scegli cartella...");
    pick->tooltip("La scheda (o una sua copia) da una cartella qualsiasi: la radice della scheda, la cartella "
                  "PROJECT o la cartella di un progetto");
    pick->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        Fl_Native_File_Chooser fc;
        fc.title("Cartella della scheda SD o di un progetto del mixer");
        fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
        if (!self->sdRoot_.empty()) fc.directory(pathText(self->sdRoot_).c_str());
        if (fc.show() != 0 || !fc.filename() || !*fc.filename()) return;
        self->sdCustom_ = fc.filename();
        self->refreshSdSources();
        self->sdScan(self->sdCustom_);
    }, this);
    bx += 168;
    sdInfo_ = new Fl_Box(bx, yy, std::max(1, right - bx), 28);
    sdInfo_->labelsize(12);
    sdInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    yy += 40;

    const int helpH = 64, actH = 34, progH = 26;
    const int listBottom = y + h - 12 - helpH - 8 - progH - 8 - actH - 8;
    const int lw = std::clamp(w * 42 / 100, 380, 720);
    const int rx = lx + lw + 20, rw = right - rx;

    sectionTitle(lx, yy, lw, "PROGETTI SULLA SCHEDA");
    sectionTitle(rx, yy, rw, "TRACCE DEL PROGETTO");
    yy += 28;
    sdProjects_ = new Fl_Hold_Browser(lx, yy, lw, std::max(60, listBottom - yy));
    sdProjects_->format_char(0);  // i nomi dei file possono contenere '@'
    sdProjects_->textsize(13);
    const int pw = lw - 20;
    sdProjCols_ = {pw * 30 / 100, pw * 30 / 100, pw * 13 / 100, pw * 11 / 100, 0, 0};  // 0 = fine dell'elenco
    sdProjects_->column_widths(sdProjCols_.data());
    sdProjects_->column_char('\t');
    sdProjects_->tooltip("Nome (data e ora di registrazione), durata, tracce e misura di ogni progetto");
    sdProjects_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int line = self->sdProjects_->value();
        self->sdProject_ = line > 0 ? line - 1 : -1;
        self->sdSel_.clear();
        self->refreshSdFiles();
    }, this);

    const int detailH = 44;
    sdDetail_ = new Fl_Box(rx, yy, rw, detailH);
    sdDetail_->labelsize(12);
    sdDetail_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
    sdFiles_ = new Fl_Multi_Browser(rx, yy + detailH + 4, rw, std::max(40, listBottom - yy - detailH - 4));
    sdFiles_->format_char(0);
    sdFiles_->textsize(13);
    const int fw = rw - 20;
    sdFileCols_ = {fw * 15 / 100, fw * 24 / 100, fw * 24 / 100, fw * 11 / 100, fw * 12 / 100, 0, 0};
    sdFiles_->column_widths(sdFileCols_.data());
    sdFiles_->column_char('\t');
    sdFiles_->tooltip("Scegli le tracce da mettere nella MULTITRACCIA (Ctrl o Maiusc + clic per sceglierne più d'una)");
    sdFiles_->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->sdSel_.clear();
        for (int i = 1; i <= self->sdFiles_->size(); ++i)
            if (self->sdFiles_->selected(i)) self->sdSel_.push_back(i - 1);
    }, this);

    yy = listBottom + 8;
    sdCopyBtn_ = new Fl_Button(lx, yy, (lw - 8) / 2, actH, "Copia il progetto sul PC");
    sdCopyBtn_->tooltip("Copia la cartella del progetto in Recordings/SD L-8 (la scheda non viene modificata)");
    sdCopyBtn_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdCopy(false); }, this);
    sdCopyAllBtn_ = new Fl_Button(lx + (lw - 8) / 2 + 8, yy, (lw - 8) / 2, actH, "Copia tutta la scheda");
    sdCopyAllBtn_->tooltip("Copia tutti i progetti e i SOUND PAD in Recordings/SD L-8; i file già copiati si saltano");
    sdCopyAllBtn_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdCopy(true); }, this);
    sdMasterBtn_ = new Fl_Button(rx, yy, (rw - 8) / 2, actH, "MASTER nella BASE");
    sdMasterBtn_->tooltip("Carica MASTER.WAV del progetto come base stereo nella schermata BACKING TRACK");
    sdMasterBtn_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdLoad(true); }, this);
    sdMultiBtn_ = new Fl_Button(rx + (rw - 8) / 2 + 8, yy, (rw - 8) / 2, actH, "Tracce nella MULTITRACCIA");
    sdMultiBtn_->tooltip("Carica le tracce scelte (o, se nessuna è scelta, CH1-CH7 = 8 canali) nella MULTITRACCIA");
    sdMultiBtn_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdLoad(false); }, this);
    yy += actH + 8;

    sdProgress_ = new Fl_Progress(lx, yy, right - lx - 130, progH);
    sdProgress_->minimum(0);
    sdProgress_->maximum(1);
    sdProgress_->selection_color(fl_rgb_color(240, 130, 30));
    sdProgress_->labelsize(12);
    sdCancelBtn_ = new Fl_Button(right - 120, yy, 120, progH, "Annulla copia");
    sdCancelBtn_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdCopy_.cancel(); }, this);
    yy += progH + 8;

    auto* help = new Fl_Box(lx, yy, right - lx, helpH,
                            "Per vedere la scheda dal PC: sullo L-8 premi RECORDER, poi SETTING > SD CARD > CARD READER > YES "
                            "(oppure inserisci la scheda in un lettore del PC). In CARD READER lo L-8 non fa da scheda "
                            "audio: copia i progetti sul PC, esci dal modo CARD READER, poi scegli \"Copie sul PC\" per "
                            "ascoltarli nelle basi. La scheda viene solo letta, mai modificata.");
    help->labelsize(12);
    help->labelcolor(fl_rgb_color(160, 160, 160));
    help->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    g->end();

    if (!rebuilding_) {
        sdCards_ = findL8Cards();
        sdRoot_ = !sdCards_.empty() ? sdCards_.front() : sdCopiesRoot();
        sdContent_ = scanSdCard(sdRoot_);
        sdLastCardCheck_ = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    refreshSdSources();
    refreshSdProjects();
    return g;
}

std::filesystem::path MainWindow::sdCopiesRoot() const { return paths_.recordings / "SD L-8"; }

void MainWindow::refreshSdSources() {
    if (!sdSource_) return;
    sdSourcePaths_.clear();
    sdSource_->clear();
    for (const auto& c : sdCards_) {
        sdSourcePaths_.push_back(c);
        sdSource_->add(menuText("Scheda del mixer  (" + pathText(c) + ")").c_str());
    }
    sdSourcePaths_.push_back(sdCopiesRoot());
    sdSource_->add(menuText("Copie sul PC  (" + pathText(sdCopiesRoot()) + ")").c_str());
    if (!sdCustom_.empty() && std::find(sdSourcePaths_.begin(), sdSourcePaths_.end(), sdCustom_) == sdSourcePaths_.end()) {
        sdSourcePaths_.push_back(sdCustom_);
        sdSource_->add(menuText("Cartella: " + pathText(sdCustom_)).c_str());
    }
    const auto it = std::find(sdSourcePaths_.begin(), sdSourcePaths_.end(), sdRoot_);
    sdSource_->value(it != sdSourcePaths_.end() ? static_cast<int>(it - sdSourcePaths_.begin()) : -1);
}

void MainWindow::sdScan(const std::filesystem::path& root) {
    fl_cursor(FL_CURSOR_WAIT);
    Fl::check();
    const std::string keep = sdProject_ >= 0 && static_cast<size_t>(sdProject_) < sdContent_.projects.size()
                                 ? sdContent_.projects[static_cast<size_t>(sdProject_)].name
                                 : std::string();
    const bool same = root == sdRoot_;
    sdRoot_ = root;
    sdContent_ = scanSdCard(root);
    sdProject_ = -1;
    if (same && !keep.empty())
        for (size_t i = 0; i < sdContent_.projects.size(); ++i)
            if (sdContent_.projects[i].name == keep) sdProject_ = static_cast<int>(i);
    if (sdProject_ < 0) sdSel_.clear();
    fl_cursor(FL_CURSOR_DEFAULT);
    refreshSdSources();
    refreshSdProjects();
}

void MainWindow::refreshSdProjects() {
    if (!sdProjects_) return;
    const auto& c = sdContent_;
    std::error_code ec;
    if (!std::filesystem::is_directory(c.root, ec))
        sdInfoText_ = c.root == sdCopiesRoot() ? "Nessuna copia sul PC per ora" : "Cartella non raggiungibile: scheda scollegata?";
    else if (c.projects.empty())
        sdInfoText_ = c.l8 ? "Nessun progetto" : "Qui non ci sono progetti di un mixer Zoom";
    else {
        size_t n = 0;
        for (const auto& p : c.projects) n += p.soundPad ? 0 : 1;
        sdInfoText_ = std::to_string(n) + (n == 1 ? " progetto, " : " progetti, ") + sdFormatBytes(c.bytes);
    }
    sdInfo_->label(sdInfoText_.c_str());
    sdInfo_->redraw();
    sdProjects_->clear();
    for (const auto& p : c.projects) {
        size_t tracks = 0;
        for (const auto& f : p.files) tracks += f.part == 0 && f.role != SdFileRole::Master ? 1 : 0;
        std::string line = p.name + "\t" + (p.soundPad ? std::string("suoni dei pad") : p.dateText) + "\t" +
                           (p.seconds > 0 ? sdFormatDuration(p.seconds) : std::string("-")) + "\t" +
                           std::to_string(p.soundPad ? p.files.size() : tracks) + (p.soundPad ? " file" : " tr.") + "\t" +
                           sdFormatBytes(p.bytes);
        sdProjects_->add(line.c_str());
    }
    if (sdProject_ < 0 && !c.projects.empty()) sdProject_ = 0;
    if (sdProject_ >= static_cast<int>(c.projects.size())) sdProject_ = -1;
    if (sdProject_ >= 0) sdProjects_->value(sdProject_ + 1);
    refreshSdFiles();
}

void MainWindow::refreshSdFiles() {
    if (!sdFiles_) return;
    sdFiles_->clear();
    const bool have = sdProject_ >= 0 && static_cast<size_t>(sdProject_) < sdContent_.projects.size();
    if (!have) {
        sdDetailText_ = sdContent_.projects.empty() ? "" : "Scegli un progetto a sinistra.";
    } else {
        const auto& p = sdContent_.projects[static_cast<size_t>(sdProject_)];
        for (const auto& f : p.files) {
            std::string fmt = "-", dur = "-", note;
            if (f.valid) {
                char b[64];
                std::snprintf(b, sizeof b, "%s %.1f kHz %u bit%s", f.wav.channels == 1 ? "mono" : f.wav.channels == 2 ? "stereo" : "multi",
                              f.wav.sampleRate / 1000.0, f.wav.bits, f.wav.floatFormat ? " float" : "");
                fmt = b;
                dur = sdFormatDuration(f.wav.seconds());
                if (f.wav.truncated) note = "interrotto";
            } else {
                note = f.error;
            }
            sdFiles_->add((f.label() + "\t" + f.name + "\t" + fmt + "\t" + dur + "\t" + sdFormatBytes(f.bytes) + "\t" + note).c_str());
        }
        sdDetailText_ = pathText(p.dir);
        if (p.soundPad) sdDetailText_ += "\nSuoni registrati o importati per i SOUND PAD.";
        else {
            sdDetailText_ += "\n" + (p.dateText.empty() ? std::string("Progetto rinominato") : "Registrato il " + p.dateText);
            if (p.sampleRate) sdDetailText_ += ", " + std::to_string(p.sampleRate) + " Hz " + std::to_string(p.bits) + " bit";
            if (!p.hasProjectData) sdDetailText_ += ", senza L8PRJDATA.ZDT";
        }
    }
    sdDetail_->label(sdDetailText_.c_str());
    sdDetail_->redraw();
    reselectSdFiles();
    // Pulsanti: attivi solo quando hanno qualcosa da fare.
    const bool busy = sdCopy_.running();
    const bool fromCopies = sdRoot_ == sdCopiesRoot();
    bool hasMaster = false, hasTracks = false;
    if (have)
        for (const auto& f : sdContent_.projects[static_cast<size_t>(sdProject_)].files) {
            hasMaster = hasMaster || (f.role == SdFileRole::Master && f.valid);
            hasTracks = hasTracks || (f.valid && f.part == 0);
        }
    (have && !busy && !fromCopies) ? sdCopyBtn_->activate() : sdCopyBtn_->deactivate();
    (!sdContent_.projects.empty() && !busy && !fromCopies) ? sdCopyAllBtn_->activate() : sdCopyAllBtn_->deactivate();
    hasMaster ? sdMasterBtn_->activate() : sdMasterBtn_->deactivate();
    hasTracks ? sdMultiBtn_->activate() : sdMultiBtn_->deactivate();
    busy ? sdCancelBtn_->activate() : sdCancelBtn_->deactivate();
}

void MainWindow::reselectSdFiles() {
    if (!sdFiles_) return;
    for (int i = 1; i <= sdFiles_->size(); ++i) sdFiles_->select(i, 0);
    for (int i : sdSel_)
        if (i + 1 <= sdFiles_->size()) sdFiles_->select(i + 1, 1);
}

void MainWindow::sdCopy(bool all) {
    if (sdCopy_.running()) return;
    std::vector<SdCopyJob::Item> items;
    std::string what;
    if (all) {
        for (const auto& p : sdContent_.projects) {
            auto v = sdCopyPlan(p, sdCopiesRoot());
            items.insert(items.end(), v.begin(), v.end());
        }
        what = "tutta la scheda";
    } else if (sdProject_ >= 0 && static_cast<size_t>(sdProject_) < sdContent_.projects.size()) {
        const auto& p = sdContent_.projects[static_cast<size_t>(sdProject_)];
        items = sdCopyPlan(p, sdCopiesRoot());
        what = p.name;
    }
    if (items.empty()) {
        setStatus("Niente da copiare");
        return;
    }
    // Spazio libero sul disco del PC.
    uint64_t need = 0;
    for (const auto& i : items) need += i.bytes;
    std::error_code ec;
    std::filesystem::create_directories(sdCopiesRoot(), ec);
    const auto sp = std::filesystem::space(sdCopiesRoot(), ec);
    if (!ec && sp.available < need) {
        fl_message_title("Copia dalla scheda SD");
        fl_alert("Spazio insufficiente sul PC: servono %s, liberi %s.", sdFormatBytes(need).c_str(),
                 sdFormatBytes(sp.available).c_str());
        return;
    }
    sdCopy_.start(std::move(items));
    sdCopyWasRunning_ = true;
    sdProgressText_ = "Copia di " + what + "...";
    setStatus("Copia dalla scheda SD: " + what + " -> " + pathText(sdCopiesRoot()));
    refreshSdFiles();
}

void MainWindow::sdLoad(bool master) {
    if (sdProject_ < 0 || static_cast<size_t>(sdProject_) >= sdContent_.projects.size()) return;
    const auto& p = sdContent_.projects[static_cast<size_t>(sdProject_)];
    std::vector<std::filesystem::path> files;
    std::string note;
    if (master) {
        for (const auto& f : p.files)
            if (f.role == SdFileRole::Master && f.part == 0 && f.valid) files.push_back(f.path);
    } else {
        std::vector<int> pick = sdSel_;
        if (pick.empty())  // nessuna scelta: le tracce nell'ordine, fino a 8 canali
            for (size_t i = 0; i < p.files.size(); ++i)
                if (p.files[i].role == SdFileRole::Track || p.soundPad) pick.push_back(static_cast<int>(i));
        unsigned channels = 0;
        size_t skippedParts = 0, dropped = 0;
        for (int i : pick) {
            if (i < 0 || static_cast<size_t>(i) >= p.files.size()) continue;
            const auto& f = p.files[static_cast<size_t>(i)];
            if (!f.valid) continue;
            if (f.part > 0) {
                ++skippedParts;  // il lettore apre un file per traccia: la continuazione resta fuori
                continue;
            }
            const unsigned ch = std::min(2u, f.wav.channels);
            if (channels + ch > kMultiMaxChannels) {
                ++dropped;
                continue;
            }
            channels += ch;
            files.push_back(f.path);
        }
        if (dropped) note += "  | " + std::to_string(dropped) + " tracce oltre gli 8 canali della multitraccia lasciate fuori";
        if (skippedParts) note += "  | le parti oltre 2 GB (_01...) non sono caricate";
    }
    if (files.empty()) {
        setStatus("Nessuna traccia valida da caricare");
        return;
    }
    const unsigned k = master ? 0u : 1u;
    if (!loadPlayerFiles(k, files)) return;
    if (sdRoot_ != sdCopiesRoot() && std::find(sdCards_.begin(), sdCards_.end(), sdRoot_) != sdCards_.end())
        note += "  | letti dalla scheda: se il mixer è in CARD READER copia prima sul PC";
    showScreen(Screen::BackingTrack);
    setStatus(std::string(master ? "MASTER di " : "Tracce di ") + p.name + (master ? " nella BASE" : " nella MULTITRACCIA") + note);
}

void MainWindow::updateSdCard() {
    if (!sdProgress_) return;
    const auto pg = sdCopy_.progress();
    if (pg.running || sdCopyWasRunning_) {
        const float frac = pg.total ? static_cast<float>(static_cast<double>(pg.done) / static_cast<double>(pg.total)) : 0.0f;
        char b[200];
        if (pg.running)
            std::snprintf(b, sizeof b, "File %zu di %zu: %s   %s di %s", pg.file, pg.files, pg.current.c_str(),
                          sdFormatBytes(pg.done).c_str(), sdFormatBytes(pg.total).c_str());
        else if (pg.finished)
            std::snprintf(b, sizeof b, "Copia finita: %zu file, %s%s", pg.files, sdFormatBytes(pg.total).c_str(),
                          pg.skipped ? (", " + std::to_string(pg.skipped) + " già presenti").c_str() : "");
        else if (pg.cancelled)
            std::snprintf(b, sizeof b, "Copia annullata (%s copiati)", sdFormatBytes(pg.done).c_str());
        else
            std::snprintf(b, sizeof b, "Copia non riuscita: %s", pg.error.c_str());
        if (sdProgressText_ != b) {
            sdProgressText_ = b;
            sdProgress_->value(pg.finished ? 1.0f : frac);
            sdProgress_->label(sdProgressText_.c_str());
            sdProgress_->redraw();
        }
        if (!pg.running) {
            sdCopyWasRunning_ = false;
            setStatus(sdProgressText_ + (pg.finished ? "  -> " + pathText(sdCopiesRoot()) : std::string()));
            refreshSdFiles();
        }
    }
    // Schede inserite o tolte: controllo ogni 3 s, solo con la schermata visibile
    // e senza menu aperti (l'elenco delle sorgenti verrebbe rifatto sotto il menu).
    if (Fl::grab() || tabs_->value() != screens_[static_cast<size_t>(Screen::SdCard)]) return;
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (now - sdLastCardCheck_ < 3.0) return;
    sdLastCardCheck_ = now;
    auto cards = findL8Cards();
    if (cards == sdCards_) return;
    std::vector<std::filesystem::path> added;
    for (const auto& c : cards)
        if (std::find(sdCards_.begin(), sdCards_.end(), c) == sdCards_.end()) added.push_back(c);
    const bool lost = std::find(sdCards_.begin(), sdCards_.end(), sdRoot_) != sdCards_.end() &&
                      std::find(cards.begin(), cards.end(), sdRoot_) == cards.end();
    sdCards_ = std::move(cards);
    if (!added.empty()) {
        setStatus("Scheda SD del mixer trovata: " + pathText(added.front()));
        sdScan(added.front());
    } else if (lost) {
        setStatus("Scheda SD del mixer scollegata");
        sdScan(sdCopiesRoot());
    } else {
        refreshSdSources();
    }
}


// ---------------------------------------------------------------------------
// SCHERMO 2: secondo monitor fisso accanto alla finestra principale
// ---------------------------------------------------------------------------
Fl_Group* MainWindow::buildSecondScreen(int x, int y, int w, int h) {
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::SecondScreen)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const auto& ss = cfg_.secondScreen;
    const int lx = x + 30, lw = std::min(620, w / 2 - 40);
    int yy = y + 20;
    sectionTitle(lx, yy, lw, "SECONDO MONITOR");
    yy += 34;
    ssOpen_ = new Fl_Light_Button(lx, yy, 300, 34, "Mostra il secondo monitor");
    ssOpen_->labelfont(FL_HELVETICA_BOLD);
    ssOpen_->selection_color(fl_rgb_color(90, 210, 110));
    ssOpen_->value(ss.enabled);
    ssOpen_->tooltip("Apre la finestra fissa sul secondo schermo (riaperta da sola all'avvio)");
    ssOpen_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
    auto* refresh = new Fl_Button(lx + 320, yy + 2, 150, 30, "Aggiorna schermi");
    refresh->tooltip("Rilegge gli schermi collegati (dopo aver collegato o staccato un monitor)");
    refresh->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->refreshSecondScreenPanel();
        if (self->ssWin_) self->applySecondScreen();
    }, this);
    yy += 48;
    ssScreen_ = new Fl_Choice(lx + 90, yy, lw - 90, 28, "Schermo");
    ssScreen_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
    yy += 38;
    ssFull_ = new Fl_Check_Button(lx + 90, yy, lw - 90, 26, "A tutto schermo (doppio clic sulla finestra = sì/no)");
    ssFull_->value(ss.fullscreen);
    ssFull_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
    yy += 44;

    sectionTitle(lx, yy, lw, "COSA MOSTRA (sempre, qualunque scheda sia aperta qui)");
    yy += 32;
    auto check = [&](Fl_Check_Button*& b, const char* label, bool v, const char* tip) {
        b = new Fl_Check_Button(lx + 20, yy, lw - 20, 26, label);
        b->value(v);
        b->tooltip(tip);
        b->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
        yy += 30;
    };
    check(ssStatus_, "Stato: orologio, brano, scena, base, click, registrazione", ss.status,
          "Riga in alto con le informazioni della schermata LIVE e l'ora");
    check(ssMeters_, "Meter: MASTER, MONITOR 1-4 e ingressi", ss.meters,
          "Livelli del Master del software, dei 4 monitor e di tutti gli ingressi");
    check(ssSpectrum_, "Spettro del MASTER", ss.spectrum, "Analizzatore FFT del Master del software, 20 Hz - 20 kHz");
    check(ssSpectrogram_, "Spettrogramma del MASTER (ultimi secondi a cascata)", ss.spectrogram,
          "Frequenze nel tempo: si vedono subito risonanze e Larsen che restano fermi");
    yy += 14;

    sectionTitle(lx, yy, lw, "ELABORAZIONE GPU");
    yy += 32;
    ssGpu_ = new Fl_Check_Button(lx + 20, yy, lw - 20, 26, "Disegna spettro e spettrogramma con la scheda video (OpenGL)");
    ssGpu_->value(ss.gpu);
    ssGpu_->tooltip("La GPU scala, filtra e disegna i grafici: meno lavoro per il processore. "
                    "Se OpenGL non è disponibile si usa il disegno normale.");
    ssGpu_->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
    if (!SecondScreenWindow::gpuCompiled()) ssGpu_->deactivate();
    yy += 36;

    const int rx = x + w / 2, rw = w / 2 - 30;
    int ry = y + 20;
    sectionTitle(rx, ry, rw, "STATO");
    ry += 32;
    ssInfo_ = new Fl_Box(rx, ry, rw, 210);
    ssInfo_->box(FL_FLAT_BOX);
    ssInfo_->color(fl_rgb_color(30, 30, 33));
    ssInfo_->labelsize(13);
    ssInfo_->labelfont(FL_COURIER);
    ssInfo_->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    sizeLabels_.push_back(ssInfo_);
    ry += 224;
    auto* help = new Fl_Box(rx, ry, rw, std::max(60, y + h - ry - 10),
                            "Come si usa\n"
                            "1. Collega il secondo monitor (o il televisore/proiettore) e impostalo come schermo esteso "
                            "(Windows: Win+P > Estendi).\n"
                            "2. Premi \"Mostra il secondo monitor\": la finestra si apre sull'altro schermo e ci resta, "
                            "mentre qui puoi cambiare scheda liberamente. Si riapre da sola all'avvio.\n"
                            "3. Con un solo schermo si apre come finestra normale, da spostare dove vuoi.\n\n"
                            "Elaborazione GPU: i grafici del secondo monitor sono disegnati dalla scheda video. "
                            "L'audio (mixer, EQ, effetti, analisi FFT) resta sul processore: passare i campioni alla "
                            "GPU e ritorno aggiungerebbe latenza a ogni buffer, cosa da evitare dal vivo.");
    help->labelsize(13);
    help->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    g->end();
    ssScreenItems_.clear();  // menu nuovo, da riempire
    ssInfoText_.clear();  // riquadro nuovo (anche dopo una ricostruzione): testo da riscrivere
    refreshSecondScreenPanel();
    // Apertura all'avvio, a finestra principale già visibile (serve il suo schermo).
    if (!rebuilding_ && ss.enabled)
        Fl::add_timeout(0.6, [](void* d) { static_cast<MainWindow*>(d)->applySecondScreen(); }, this);
    return g;
}

void MainWindow::readSecondScreenControls() {
    auto& ss = cfg_.secondScreen;
    ss.enabled = ssOpen_->value() != 0;
    const int v = ssScreen_->value();
    ss.screen = v <= 0 ? -1 : v - 1;
    ss.fullscreen = ssFull_->value() != 0;
    ss.status = ssStatus_->value() != 0;
    ss.meters = ssMeters_->value() != 0;
    ss.spectrum = ssSpectrum_->value() != 0;
    ss.spectrogram = ssSpectrogram_->value() != 0;
    ss.gpu = ssGpu_->value() != 0;
    std::string err;
    if (!saveConfig(paths_.userConfig, cfg_, err)) setStatus("Impostazioni del secondo monitor non salvate: " + err);
    applySecondScreen();
}

int MainWindow::secondScreenTarget() {
    const int n = Fl::screen_count();
    const int want = cfg_.secondScreen.screen;
    if (want >= 0 && want < n) return want;
    if (n < 2) return -1;
    // Automatico: il primo schermo diverso da quello della finestra principale.
    const int mainScreen = shown() ? Fl::screen_num(x() + w() / 2, y() + h() / 2) : 0;
    for (int i = 0; i < n; ++i)
        if (i != mainScreen) return i;
    return -1;
}

void MainWindow::refreshSecondScreenPanel() {
    if (!ssScreen_) return;
    const int n = std::min(Fl::screen_count(), kMaxScreens);
    const int mainScreen = shown() ? Fl::screen_num(x() + w() / 2, y() + h() / 2) : 0;
    std::vector<std::string> items{"Automatico (uno diverso da quello di questa finestra)"};
    for (int i = 0; i < n; ++i) {
        int sx = 0, sy = 0, sw = 0, sh = 0;
        Fl::screen_xywh(sx, sy, sw, sh, i);
        char b[128];
        std::snprintf(b, sizeof b, "Schermo %d: %d x %d (in %d, %d)%s", i + 1, sw, sh, sx, sy,
                      i == mainScreen ? " - finestra principale" : "");
        items.push_back(b);
    }
    const int want = cfg_.secondScreen.screen;
    if (want >= n) {
        char b[96];
        std::snprintf(b, sizeof b, "Schermo %d (non collegato: si usa l'automatico)", want + 1);
        for (int i = n; i < want; ++i) items.push_back("Schermo " + std::to_string(i + 1) + " (non collegato)");
        items.push_back(b);
    }
    // Questa funzione gira a ogni tick con la scheda aperta: il menu si rifà solo se
    // cambia (e mai mentre è aperto) e il pulsante non si tocca durante un clic.
    if (!Fl::grab()) {
        if (items != ssScreenItems_) {
            ssScreen_->clear();
            for (const auto& it : items) ssScreen_->add(menuText(it).c_str());
            ssScreenItems_ = std::move(items);
        }
        const int sel = want < 0 ? 0 : want + 1;
        if (ssScreen_->value() != sel) ssScreen_->value(sel);
    }
    if (Fl::pushed() != ssOpen_ && (ssOpen_->value() != 0) != cfg_.secondScreen.enabled)
        ssOpen_->value(cfg_.secondScreen.enabled);

    std::string t;
    char b[256];
    std::snprintf(b, sizeof b, "Schermi collegati : %d\n", Fl::screen_count());
    t += b;
    const int target = secondScreenTarget();
    if (!cfg_.secondScreen.enabled) t += "Secondo monitor   : chiuso\n";
    else if (target < 0) t += "Secondo monitor   : finestra (un solo schermo)\n";
    else {
        std::snprintf(b, sizeof b, "Secondo monitor   : schermo %d%s\n", target + 1,
                      cfg_.secondScreen.fullscreen ? ", tutto schermo" : "");
        t += b;
    }
    t += "\nGrafica GPU\n";
    if (!SecondScreenWindow::gpuCompiled()) {
        t += "  Non compilata: la FLTK usata non ha OpenGL.\n  Ricompila FLTK con FLTK_BUILD_GL=ON.\n";
    } else if (!SecondScreenWindow::gpuAvailable()) {
        t += "  OpenGL non disponibile su questo PC:\n  si usa il disegno CPU.\n";
    } else if (!cfg_.secondScreen.gpu) {
        t += "  Spenta: spettro e spettrogramma con la CPU.\n";
    } else if (ssWin_ && ssWin_->gpuActive()) {
        const std::string info = ssWin_->gpuInfo();
        t += "  Attiva" + (info.empty() ? std::string(" (in avvio)") : ": " + info) + "\n";
        // Driver software (nessuna scheda video): funziona ma non alleggerisce la CPU.
        std::string low = info;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (low.find("llvmpipe") != std::string::npos || low.find("softpipe") != std::string::npos ||
            low.find("gdi generic") != std::string::npos || low.find("software") != std::string::npos)
            t += "  Attenzione: driver OpenGL software, nessuna\n  scheda video in uso. Installa il driver della GPU.\n";
    } else if (ssWin_ && !ssWin_->wantsSpectrum()) {
        t += "  Pronta (nessun grafico scelto da disegnare).\n";
    } else {
        t += "  Pronta: si attiva con il secondo monitor aperto.\n";
    }
    if (t != ssInfoText_) {
        ssInfoText_ = t;
        ssInfo_->label(ssInfoText_.c_str());
        ssInfo_->redraw();
    }
}

void MainWindow::applySecondScreen() {
    if (ssWin_) {
        ssWin_->hide();
        delete ssWin_;
        ssWin_ = nullptr;
    }
    ssChannelsKey_.clear();
    ssSerial_ = 0;
    const auto& ss = cfg_.secondScreen;
    if (ss.enabled) {
        const int target = secondScreenTarget();
        int sx = 0, sy = 0, sw = 0, sh = 0;
        if (target >= 0) {
            Fl::screen_work_area(sx, sy, sw, sh, target);
        } else {
            // Un solo schermo: finestra normale, spostabile a mano.
            Fl::screen_work_area(sx, sy, sw, sh);
            const int ww = std::min(1280, sw - 80), wh = std::min(720, sh - 80);
            sx += (sw - ww) / 2;
            sy += (sh - wh) / 2;
            sw = ww;
            sh = wh;
        }
        Fl_Group::current(nullptr);  // finestra indipendente, mai figlia di un gruppo aperto
        ssWin_ = new SecondScreenWindow(sx, sy, std::max(480, sw), std::max(320, sh), ss);
        ssWin_->callback([](Fl_Widget* w, void* d) {
            // X della finestra: chiusa anche per i prossimi avvii.
            auto* self = static_cast<MainWindow*>(d);
            if (Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape) return;
            w->hide();
            self->cfg_.secondScreen.enabled = false;
            std::string err;
            saveConfig(self->paths_.userConfig, self->cfg_, err);
            // La finestra si elimina fuori dalla sua callback.
            Fl::add_timeout(0.0, [](void* p) { static_cast<MainWindow*>(p)->applySecondScreen(); }, self);
        }, this);
        ssWin_->show();
        if (target >= 0 && ss.fullscreen) {
            ssWin_->fullscreen_screens(target, target, target, target);
            ssWin_->fullscreen();
        }
        if (target < 0 && Fl::screen_count() < 2)
            setStatus("Un solo schermo collegato: il secondo monitor si apre in una finestra");
    }
    engine_.analyzer().setEnabled(kMasterAnalyzerSource, ssWin_ && ssWin_->wantsSpectrum());
    refreshSecondScreenPanel();
}

void MainWindow::updateSecondScreen() {
    if (!ssWin_ || !ssWin_->shown()) {
        if (ssInfo_ && tabs_->value() == screens_[static_cast<size_t>(Screen::SecondScreen)]) refreshSecondScreenPanel();
        return;
    }
    // Nomi dei canali (con la descrizione data nella schermata STAGE).
    std::vector<std::string> in;
    for (unsigned c = 0; c < meterIn_; ++c) {
        std::string n = engine_.inputChannelName(c);
        if (c < mixer_.size() && !mixer_.strip(c).label.empty()) n = mixer_.strip(c).label;
        in.push_back(n);
    }
    std::array<std::string, kMonitorBuses> mons;
    std::string key;
    for (const auto& n : in) key += n + '\n';
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        mons[b] = mixer_.monitor(b).name;
        key += mons[b] + '\n';
    }
    if (key != ssChannelsKey_) {
        ssChannelsKey_ = key;
        ssWin_->setChannels(in, mons);
    }
    if (ssWin_->wantsSpectrum() && engine_.analyzer().read(kMasterAnalyzerSource, specFrame_) &&
        specFrame_.serial != ssSerial_) {
        ssSerial_ = specFrame_.serial;
        ssWin_->setSpectrum(specFrame_);
    }
    const auto t = liveTexts();
    SecondScreenStatus st;
    auto trim = [](const std::string& s) { return s.substr(std::min(s.find_first_not_of(' '), s.size())); };
    st.song = trim(t[0]);
    st.next = trim(t[1]);
    st.scene = trim(t[2]);
    st.player = trim(t[3]);
    st.click = trim(t[4]);
    st.rec = trim(t[5]);
    st.recording = recording_;
    st.engineRunning = engine_.isActive();
    ssWin_->setStatus(st);
    ssWin_->refresh();
    if (tabs_->value() == screens_[static_cast<size_t>(Screen::SecondScreen)]) refreshSecondScreenPanel();
}

} // namespace zl8::gui
