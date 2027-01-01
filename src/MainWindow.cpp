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
#include <FL/Fl_Value_Input.H>
#include <FL/Fl_Return_Button.H>
#include <FL/Fl_Window.H>
#include <FL/Fl_Wizard.H>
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
constexpr int kPageBarH = 34;

/**
 * @brief Nome, fase e descrizione di una schermata.
 */
typedef struct ScreenInfo
{
    const char* name;
    int phase;
    const char* description;
} ScreenInfo;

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

/**
 * @brief Gruppo di schermate nella barra in alto.
 */
typedef struct ScreenGroup
{
    const char* name;
    size_t count;  // schermate usate in pages
    std::array<Screen, 3> pages;
} ScreenGroup;

// Navigazione della finestra: interfaccia costruita solo via codice (nessun .fl), perché voci e
// misure dipendono da questa tabella. Per spostare una schermata basta cambiarla di gruppo qui.
constexpr ScreenGroup kGroups[] = {
    {"Mixer", 2, {Screen::Mixer, Screen::Stage}},
    {"Suono", 3, {Screen::Spectrum, Screen::Equalizer, Screen::Effects}},
    {"Basi e registrazione", 3, {Screen::BackingTrack, Screen::Recording, Screen::SdCard}},
    {"Musica", 2, {Screen::Score, Screen::Tuner}},
    {"Brani", 3, {Screen::SongProfiles, Screen::Scenes, Screen::Setlist}},
    {"Live", 1, {Screen::Live}},
    {"Sistema", 3, {Screen::Remote, Screen::SecondScreen, Screen::Settings}},
};

/**
 * @brief Controlla che ogni schermata stia in un gruppo, una volta sola.
 * @return true se la tabella dei gruppi è completa.
 */
constexpr bool everyScreenInOneGroup()
{
    for(size_t s = 0; s < static_cast<size_t>(Screen::Count); ++s){
        int found = 0;
        for(const auto& g : kGroups){
            for(size_t i = 0; i < g.count; ++i){
                found += static_cast<size_t>(g.pages[i]) == s ? 1 : 0;
            }
        }
        if(found != 1){
            return false;
        }
    }
    return true;
}
static_assert(everyScreenInOneGroup());

constexpr double kTimerSec = 1.0 / 30.0;
constexpr unsigned kRates[] = {44100, 48000, 88200, 96000};
constexpr unsigned kBuffers[] = {32, 64, 128, 256, 512, 1024, 2048, 4096};

/**
 * @brief Neutralizza i caratteri speciali dei menu FLTK.
 *
 * Le voci dei menu FLTK interpretano '/', '&', '\\' e '_': li neutralizza.
 * @param s Testo da elaborare.
 * @return Testo utilizzabile nei menu.
 */
std::string menuText(const std::string& s)
{
    std::string out;
    for(char c : s){
        if(c == '/' || c == '\\' || c == '&' || c == '_'){
            out += '\\';
        }
        out += c;
    }
    return out;
}

/**
 * @brief Calcola i BPM dai colpi sul pulsante TAP, arrotondati a mezzo BPM.
 * @param taps Istanti dei colpi precedenti in secondi, aggiornati.
 * @return BPM entro 30..300, 0 al primo colpo.
 */
double tapTempo(std::vector<double>& taps)
{
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if(!taps.empty() && now - taps.back() > 2.0){
        taps.clear();  // pausa lunga: si ricomincia
    }
    taps.push_back(now);
    if(taps.size() > 8){
        taps.erase(taps.begin());
    }
    const double span = taps.back() - taps.front();
    if(taps.size() < 2 || span <= 0.0){
        return 0.0;
    }
    return std::clamp(std::round(60.0 * static_cast<double>(taps.size() - 1) / span * 2) / 2, 30.0, 300.0);
}

/**
 * @brief Riempie un menu e seleziona una voce.
 * @param c Menu da riempire.
 * @param items Voci del menu.
 * @param selected Indice della voce da selezionare.
 */
void fillChoice(Fl_Choice* c, const std::vector<std::string>& items, int selected)
{
    c->clear();
    for(const auto& it : items){
        c->add(menuText(it).c_str());
    }
    c->value(items.empty() ? -1 : std::clamp(selected, 0, static_cast<int>(items.size()) - 1));
}

/**
 * @brief Crea il titolo di una sezione.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param text Titolo da mostrare.
 * @return Casella creata.
 */
Fl_Box* sectionTitle(int x, int y, int w, const char* text)
{
    auto* b = new Fl_Box(x, y, w, 24, text);
    b->labelfont(FL_HELVETICA_BOLD);
    b->labelsize(15);
    b->labelcolor(fl_rgb_color(240, 130, 30));
    b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    return b;
}

/**
 * @brief Restituisce il testo in maiuscolo.
 * @param s Testo da elaborare.
 * @return Il testo in maiuscolo.
 */
std::string upper(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}


// --- Ricostruzione delle schermate a una nuova misura -----------------------
// Le schermate si disegnano per la misura che ricevono (testi, colonne e
// grafici calcolati su quella). Quando la finestra cambia misura vengono
// ricostruite e lo stato visibile passa dai vecchi widget ai nuovi, abbinati
// nello stesso ordine di costruzione: valori, voci dei menu e delle liste,
// etichette, colori, attivo/visibile e i dati dei widget personalizzati.

/**
 * @brief Stato di un widget e dei suoi figli, copiato prima di costruire i nuovi (dopo, le stringhe a cui puntano le vecchie etichette possono non esistere più).
 */
typedef struct WidgetState
{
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
} WidgetState;

/**
 * @brief Copia lo stato di un widget e dei suoi figli.
 * @param w Widget da esaminare.
 * @return Stato copiato.
 */
WidgetState captureState(const Fl_Widget* w)
{
    WidgetState st;
    st.widget = w;
    st.type = &typeid(*w);
    st.hasLabel = w->label() != nullptr;
    if(st.hasLabel){
        st.label = w->label();
    }
    st.color = w->color();
    st.labelColor = w->labelcolor();
    st.selColor = w->selection_color();
    st.active = w->active() != 0;
    st.visible = w->visible() != 0;
    using K = WidgetState::Kind;
    if(const auto* b = dynamic_cast<const Fl_Browser*>(w)){
        st.kind = K::Browser;
        for(int i = 1; i <= b->size(); ++i){
            st.items.emplace_back(b->text(i) ? b->text(i) : "");
            st.data.push_back(b->data(i));
        }
        st.index = b->value();
        st.top = b->topline();
        return st;  // le barre di scorrimento interne non contano
    }
    if(const auto* in = dynamic_cast<const Fl_Input_*>(w)){
        st.kind = K::Input;
        st.text = in->value() ? in->value() : "";
    }
    else if(const auto* v = dynamic_cast<const Fl_Valuator*>(w)){
        st.kind = K::Valuator;
        st.value = v->value();
        st.vmin = v->minimum();
        st.vmax = v->maximum();
    }
    else if(const auto* m = dynamic_cast<const Fl_Menu_*>(w)){
        st.kind = K::Menu;
        for(int i = 0; m->menu() && i < m->size() - 1; ++i){
            const char* t = m->menu()[i].label();
            st.items.emplace_back(t ? t : "");
        }
        st.index = m->value();
    }
    else if(const auto* bt = dynamic_cast<const Fl_Button*>(w)){
        st.kind = K::Button;
        st.index = bt->value();
    }
    if(const auto* g = w->as_group()){
        st.group = true;
        for(int i = 0; i < g->children(); ++i){
            st.children.push_back(captureState(g->child(i)));
        }
    }
    return st;
}

/**
 * @brief Riprende lo stato se il widget è del tipo T.
 * @param from Widget da cui copiare lo stato.
 * @param to Widget da aggiornare.
 * @return true se il tipo corrisponde, altrimenti false.
 */
template <class T>
bool adoptAs(const Fl_Widget* from, Fl_Widget* to)
{
    const auto* f = dynamic_cast<const T*>(from);
    if(!f){
        return false;
    }
    static_cast<T*>(to)->adoptState(*f);
    return true;
}

/**
 * @brief Riporta lo stato sul nuovo widget (la misura resta quella nuova).
 *
 * Restituisce il numero di widget che non è stato possibile abbinare.
 * @param st Stato copiato.
 * @param to Widget da aggiornare.
 * @param keepLabel Widget di cui non riprendere l'etichetta.
 * @param root true per il widget iniziale.
 * @return Numero di widget non ripristinati.
 */
int restoreState(const WidgetState& st, Fl_Widget* to, const std::vector<const Fl_Widget*>& keepLabel, bool root = false)
{
    if(*st.type != typeid(*to)){
        return 1;
    }
    if(dynamic_cast<Fl_Scrollbar*>(to)){
        return 0;  // posizione ricalcolata dal contenitore
    }
    if(std::find(keepLabel.begin(), keepLabel.end(), to) == keepLabel.end()){
        const char* tl = to->label();
        if(!st.hasLabel){
            if(tl){
                to->label(nullptr);
            }
        }
        else if(!tl || st.label != tl){
            to->copy_label(st.label.c_str());
        }
    }
    to->color(st.color);
    to->labelcolor(st.labelColor);
    to->selection_color(st.selColor);
    if(st.active){
        to->activate();
    }
    else{
        to->deactivate();
    }
    if(!root){
        if(st.visible){
            to->show();
        }
        else{
            to->hide();
        }
    }
    // Widget personalizzati: dati propri.
    adoptAs<SourceBadge>(st.widget, to) || adoptAs<QrView>(st.widget, to) || adoptAs<StageMap>(st.widget, to) ||
        adoptAs<LevelMeterBank>(st.widget, to) || adoptAs<EqGraph>(st.widget, to) ||
        adoptAs<SpectrumView>(st.widget, to) || adoptAs<WaveformView>(st.widget, to) || adoptAs<LitButton>(st.widget, to) ||
        adoptAs<TunerView>(st.widget, to) || adoptAs<TakeTimeline>(st.widget, to) || adoptAs<ArmBar>(st.widget, to);

    using K = WidgetState::Kind;
    switch(st.kind){
        case K::Browser:
        {
            auto* t = static_cast<Fl_Browser*>(to);
            t->clear();
            for(size_t i = 0; i < st.items.size(); ++i){
                t->add(st.items[i].c_str(), st.data[i]);
            }
            if(st.index > 0){
                t->value(st.index);
            }
            if(st.top > 0){
                t->topline(st.top);
            }
            return 0;
        }
        case K::Input: static_cast<Fl_Input_*>(to)->value(st.text.c_str()); break;
        case K::Valuator:
        {
            auto* t = static_cast<Fl_Valuator*>(to);
            t->bounds(st.vmin, st.vmax);
            t->value(st.value);
            break;
        }
        case K::Menu:
        {
            auto* t = static_cast<Fl_Menu_*>(to);
            t->clear();
            for(const auto& it : st.items){
                t->add(menuText(it).c_str());
            }
            if(auto* c = dynamic_cast<Fl_Choice*>(t)){
                c->value(st.index);
            }
            else{
                t->value(st.index);
            }
            break;
        }
        case K::Button: static_cast<Fl_Button*>(to)->value(st.index); break;
        case K::None: break;
    }
    int missing = 0;
    if(auto* tg = to->as_group(); tg && st.group){
        // Contenuto ricostruito a parte (strisce, pannelli): abbinato al secondo passaggio.
        if(static_cast<int>(st.children.size()) != tg->children()){
            return 1;
        }
        for(int i = 0; i < tg->children(); ++i){
            missing += restoreState(st.children[static_cast<size_t>(i)], tg->child(i), keepLabel);
        }
    }
    return missing;
}

}  // namespace

bool loadWindowGeometry(const std::filesystem::path& file, WindowGeometry& g)
{
    std::ifstream in{file, std::ios::binary};
    if(!in){
        return false;
    }
    const auto j = nlohmann::json::parse(in, nullptr, false);
    if(j.is_discarded() || !j.is_object()){
        return false;
    }
    try{
        WindowGeometry r;
        r.x = j.value("x", 0);
        r.y = j.value("y", 0);
        r.w = j.value("width", 0);
        r.h = j.value("height", 0);
        r.maximized = j.value("maximized", false);
        if(r.w < 200 || r.h < 200){
            return false;
        }
        g = r;
        return true;
    }
    catch(const std::exception&){
        return false;  // valori del tipo sbagliato: si usa la misura predefinita
    }
}

bool saveWindowGeometry(const std::filesystem::path& file, const WindowGeometry& g)
{
    if(g.w < 200 || g.h < 200){
        return false;
    }
    const nlohmann::json j = {{"format", "ZoomL8Advanced.Window"}, {"x", g.x}, {"y", g.y}, {"width", g.w}, {"height", g.h},
                              {"maximized", g.maximized}};
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out{file, std::ios::binary | std::ios::trunc};
    out << j.dump(2) << "\n";
    return static_cast<bool>(out);
}

const char* screenName(Screen s)
{
    return kScreens[static_cast<size_t>(s)].name;
}
int screenPhase(Screen s)
{
    return kScreens[static_cast<size_t>(s)].phase;
}

Screen screenFromName(const std::string& name)
{
    const std::string n = upper(name);
    for(size_t i = 0; i < std::size(kScreens); ++i){
        if(n == kScreens[i].name){
            return static_cast<Screen>(i);
        }
    }
    return Screen::Mixer;
}

MainWindow::MainWindow(AppConfig& cfg, const AppPaths& paths, AudioEngine& engine, int width, int height)
    : Fl_Double_Window(width > 0 ? width : cfg.ui.width, height > 0 ? height : cfg.ui.height, "ZOOM L-8 ADVANCED"),
      m_cfg(cfg),
      m_paths(paths),
      m_engine(engine)
{
    const int W = w();
    const int H = h();

    m_groupBar = new NavBar(0, 0, W, kHeaderH, 15, "ZOOM L-8 ADVANCED");
    m_groupBar->labelsize(16);
    m_groupBar->labelcolor(kAccentColor);
    m_groupBar->tooltip("Gruppi di schermate (Ctrl+1 ... Ctrl+7)");
    m_groupBar->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->showGroup(static_cast<size_t>(self->m_groupBar->value()));
    },
                         this);
    std::vector<std::string> groupNames;
    for(const auto& g : kGroups){
        groupNames.emplace_back(g.name);
        m_groupPage.push_back(g.pages[0]);
    }
    m_groupBar->setItems(groupNames, 0);
    m_pageBar = new NavBar(0, kHeaderH, W, kPageBarH, 13);
    m_pageBar->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->showScreen(kGroups[self->m_group].pages[static_cast<size_t>(self->m_pageBar->value())]);
    },
                        this);

    m_pages = new Fl_Wizard(0, kHeaderH + kPageBarH, W, H - kHeaderH - kPageBarH - kStatusH);
    m_pages->box(FL_FLAT_BOX);
    m_pages->end();
    buildScreens(W, H - kHeaderH - kPageBarH - kStatusH);
    begin();

    m_status = new Fl_Box(0, H - kStatusH, W, kStatusH);
    m_status->box(FL_FLAT_BOX);
    m_status->color(kNavColor);
    m_status->labelsize(13);
    m_status->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    if(!m_statusText.empty()){
        m_status->label(m_statusText.c_str());
    }

    end();
    resizable(m_pages);
    size_range(1024, 600);
    m_normalGeom = {x(), y(), W, H, false};

    showScreen(screenFromName(m_cfg.ui.startScreen));
    refreshEqPanel();
    refreshMonitorPanel();
    refreshDevices();

    // Stato del mixer salvato all'ultima chiusura (applicato quando i canali
    // del dispositivo sono noti).
    if(std::ifstream in{m_paths.root / "config" / "mixer.json", std::ios::binary}){
        std::ostringstream ss;
        ss << in.rdbuf();
        m_pendingMixerJson = ss.str();
    }
    Fl::add_timeout(kTimerSec, timerCb, this);
    // Pulsante X della finestra (e Alt+F4): chiusura con conferma. La riduzione a
    // icona resta quella del sistema operativo e non ferma audio né registrazione.
    callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->requestClose(); }, this);
    // Recupero delle registrazioni interrotte, a finestra già visibile; poi si
    // riapre nel riascolto l'eventuale registrazione ancora da salvare.
    Fl::add_timeout(0.8, [](void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->recoverInterruptedSessions();
        self->reopenPendingTake();
    },
                    this);
    // La costruzione delle schermate può riscrivere user.json con gli stessi
    // valori (formato normalizzato): non conta come modifica dell'utente.
    commitUserSettings(m_paths.root / "config");
}

MainWindow::~MainWindow()
{
    Fl::remove_timeout(timerCb, this);
    Fl::remove_timeout(relayoutCb, this);
    saveWindowGeometry(m_paths.root / "config" / "finestra.json", m_normalGeom);
    // Stato del mixer subito, prima delle attese: se un driver o un thread si
    // blocca e la chiusura viene forzata, le impostazioni sono già su disco.
    // Senza una scelta Salva / Non salvare (chiusura non passata dalla domanda)
    // le modifiche restano in mixer.autosave.json e si possono recuperare.
    setShutdownStage("finestra: salvataggio dello stato del mixer");
    if(!m_settingsDecided){
        saveMixerState();
    }
    setShutdownStage("finestra: arresto del controllo remoto");
    m_remote.stop();  // nessun comando dal telefono durante la chiusura
    setShutdownStage("finestra: attesa della verifica aggiornamenti / git pull");
    if(m_updThread.joinable()){
        m_updThread.join();  // verifica o git pull in corso
    }
    setShutdownStage("finestra: salvataggio profilo e stato");
    delete m_lostWin;
    delete m_modelWin;
    delete m_ssWin;
    m_ssWin = nullptr;
    // Profilo modificato: salvato in chiusura se l'autosalvataggio è attivo.
    if(m_haveProfile && m_dirty && m_cfg.live.autosave && !m_cur.locked){
        saveProfile(true);
    }
    setShutdownStage("finestra: attesa del calcolo delle forme d'onda");
    for(auto& ui : m_bt){
        ui.waveCancel = true;
        if(ui.waveThread.joinable()){
            ui.waveThread.join();
        }
    }
    setShutdownStage("finestra: chiusura della registrazione");
    if(m_recording){
        // Chiusura dell'app: i file e InfoSessione.json vengono completati. Una
        // registrazione nuova resta in "Da salvare" e si riapre al prossimo avvio.
        m_recording = false;
        completeRecordingInfo(m_engine.recorder().stop());
        std::string err;
        writeSessionInfo(m_recSessionDir, m_recInfo, err);
    }
    stopTakeWaves();
    m_engine.takes().unload();
}

// ---------------------------------------------------------------------------
// Schermate e ridimensionamento
// ---------------------------------------------------------------------------
namespace {
constexpr double kRelayoutSec = 0.12;  // pausa del trascinamento prima della ricostruzione
}  // namespace

void MainWindow::buildScreens(int W, int ch)
{
    Fl_Group::current(nullptr);
    m_sizeLabels.clear();
    const int cy = kHeaderH + kPageBarH;
    for(size_t i = 0; i < m_screens.size(); ++i){
        const auto sc = static_cast<Screen>(i);
        Fl_Group* g = sc == Screen::Settings       ? buildSettings(0, cy, W, ch)
                      : sc == Screen::Mixer        ? buildMixer(0, cy, W, ch)
                      : sc == Screen::Stage        ? buildStage(0, cy, W, ch)
                      : sc == Screen::Spectrum     ? buildSpectrum(0, cy, W, ch)
                      : sc == Screen::Equalizer    ? buildEqualizer(0, cy, W, ch)
                      : sc == Screen::Effects      ? buildEffects(0, cy, W, ch)
                      : sc == Screen::Recording    ? buildRecording(0, cy, W, ch)
                      : sc == Screen::BackingTrack ? buildBacking(0, cy, W, ch)
                      : sc == Screen::Score        ? buildScore(0, cy, W, ch)
                      : sc == Screen::Tuner        ? buildTuner(0, cy, W, ch)
                      : sc == Screen::SdCard       ? buildSdCard(0, cy, W, ch)
                      : sc == Screen::SongProfiles ? buildProfiles(0, cy, W, ch)
                      : sc == Screen::Scenes       ? buildScenes(0, cy, W, ch)
                      : sc == Screen::Setlist      ? buildSetlist(0, cy, W, ch)
                      : sc == Screen::Live         ? buildLive(0, cy, W, ch)
                      : sc == Screen::Remote       ? buildRemote(0, cy, W, ch)
                      : sc == Screen::SecondScreen ? buildSecondScreen(0, cy, W, ch)
                                                   : buildScreen(sc, 0, cy, W, ch);
        // Il contenuto non si deforma in proporzione mentre si trascina il
        // bordo: resta com'è finché la schermata non viene ricostruita.
        g->resizable(nullptr);
        if(m_rebuilding){
            g->hide();  // la scheda attiva la mostra m_pages->value()
        }
        m_screens[i] = g;
        m_pages->add(g);
        Fl_Group::current(nullptr);
    }
    m_pages->resizable(m_screens[0]);
    m_builtW = W;
    m_builtH = ch;
}

void MainWindow::resize(int X, int Y, int W, int H)
{
    const bool sized = W != w() || H != h();
    Fl_Double_Window::resize(X, Y, W, H);
    if(shown()){
        m_normalGeom.maximized = maximize_active() != 0;
        if(!m_normalGeom.maximized && !fullscreen_active()){
            m_normalGeom = {X, Y, W, H, false};
        }
    }
    if(sized && m_builtW > 0){
        Fl::remove_timeout(relayoutCb, this);
        Fl::add_timeout(kRelayoutSec, relayoutCb, this);
    }
}

void MainWindow::relayoutCb(void* self)
{
    static_cast<MainWindow*>(self)->relayout();
}

void MainWindow::relayout()
{
    const int W = w(), ch = h() - kHeaderH - kPageBarH - kStatusH;
    if(W == m_builtW && ch == m_builtH){
        return;
    }
    // Mai mentre un controllo è premuto, un menu è aperto o c'è una finestra
    // modale (la ricostruzione eliminerebbe il widget che la sta usando).
    if(Fl::pushed() || Fl::grab() || Fl::modal() || ch < 100){
        Fl::remove_timeout(relayoutCb, this);
        Fl::add_timeout(kRelayoutSec, relayoutCb, this);
        return;
    }
    m_rebuilding = true;
    const auto old = m_screens;
    size_t current = 0;
    for(size_t i = 0; i < old.size(); ++i){
        if(m_pages->value() == old[i]){
            current = i;
        }
    }
    std::vector<WidgetState> saved;
    for(auto* g : old){
        saved.push_back(captureState(g));
    }
    for(auto* g : old){
        m_pages->remove(g);
    }
    // Contesti delle callback creati dai costruttori delle schermate (i vecchi
    // widget non ricevono più eventi: vengono eliminati qui sotto).
    m_eqCtx.clear();
    m_btCtx.clear();
    buildScreens(W, ch);
    // Primo passaggio: controlli fissi (servono ai contenuti ricostruiti sotto).
    for(size_t i = 0; i < old.size(); ++i){
        restoreState(saved[i], m_screens[i], m_sizeLabels, true);
    }
    // Contenuti costruiti dal modello alla misura delle nuove aree.
    rebuildMixerStrips();
    rebuildMonitorStrips();
    rebuildSpectrumPanels();
    refreshEqPanel();
    refreshMonitorPanel();
    // Secondo passaggio: anche i contenuti appena ricostruiti.
    int missing = 0;
    for(size_t i = 0; i < old.size(); ++i){
        missing += restoreState(saved[i], m_screens[i], m_sizeLabels, true);
    }
    reselectSdFiles();  // la selezione multipla non fa parte dello stato copiato
    for(auto* g : old){
        delete g;
    }
    m_pages->value(m_screens[current]);
    if(missing){
        std::fprintf(stderr, "Ridimensionamento: %d widget senza stato precedente\n", missing);
    }
    m_rebuilding = false;
    redraw();
}

void MainWindow::saveMixerState(bool closing)
{
    if(m_mixer.size() == 0 || !m_pendingMixerJson.empty() || !m_mixerBaselineSet){
        return;
    }
    std::string json = m_mixer.toJson();
    if(json == m_autosavedMixerJson){
        return;
    }
    if(json == m_savedMixerJson && m_autosavedMixerJson.empty()){
        return;  // niente di nuovo
    }
    if(!autosaveMixer(m_paths.root / "config", json)){
        const auto file = m_paths.root / "config" / "mixer.autosave.json";
        if(closing){
            fl_alert("Impossibile salvare lo stato del mixer in %s", file.string().c_str());
        }
        else{
            setStatus("Stato del mixer non salvato in " + file.string());
        }
        return;
    }
    m_autosavedMixerJson = std::move(json);
}

bool MainWindow::mixerChanged() const
{
    return m_mixerBaselineSet && m_pendingMixerJson.empty() && m_mixer.size() > 0 && m_mixer.toJson() != m_savedMixerJson;
}

bool MainWindow::askSaveSettings(const char* title)
{
    const auto cfgDir = m_paths.root / "config";
    const bool mix = mixerChanged();
    const bool usr = userSettingsChanged(cfgDir);
    if(!mix && !usr){
        m_settingsDecided = true;
        commitSettings(cfgDir, {});  // elimina l'autosalvataggio rimasto uguale
        return true;
    }
    std::string what = mix && usr ? "il mixer e la configurazione" : mix ? "il mixer"
                                                                         : "la configurazione";
    fl_message_title(title);
    const int c = fl_choice("Hai modificato le impostazioni (%s).\n\n"
                            "Salvarle?\nSe non le salvi, al prossimo avvio si riaprono le ultime impostazioni salvate.",
                            "Annulla", "Salva", "Non salvare", what.c_str());
    if(c == 0){
        return false;
    }
    if(c == 1){
        const std::string json = mix ? m_mixer.toJson() : std::string();
        if(!commitSettings(cfgDir, json)){
            fl_message_title(title);
            if(fl_choice("Impossibile salvare lo stato del mixer in %s.\n\nChiudere comunque?", "Annulla", "Chiudi",
                         nullptr, (cfgDir / "mixer.json").string().c_str()) != 1){
                return false;
            }
        }
        if(mix){
            m_savedMixerJson = json;
        }
    }
    else{
        revertSettings(cfgDir);
    }
    m_settingsDecided = true;
    return true;
}

Fl_Group* MainWindow::buildScreen(Screen s, int x, int y, int w, int h)
{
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
                       std::to_string(info.phase) + " del piano di lavoro.")
                          .c_str());
    phase->labelsize(15);
    phase->labelcolor(fl_rgb_color(230, 120, 30));
    phase->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    auto* filler = new Fl_Box(x, y + 160, w, h - 160);
    g->resizable(filler);
    g->end();
    return g;
}

Fl_Group* MainWindow::buildSettings(int x, int y, int w, int h)
{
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
    m_api = ui->m_api;
    m_inDev = ui->m_inDev;
    m_model = ui->m_model;
    m_outDev = ui->m_outDev;
    m_rate = ui->m_rate;
    m_buffer = ui->m_buffer;
    m_demo = ui->m_demo;
    m_toneOut = ui->m_toneOut;
    m_toneBtn = ui->m_toneBtn;
    m_latOut = ui->m_latOut;
    m_latIn = ui->m_latIn;
    m_latBtn = ui->m_latBtn;
    m_latResult = ui->m_latResult;
    m_engineInfo = ui->m_engineInfo;
    m_engineInfo->size(lw, y + panelH - m_engineInfo->y());
    ui->init_sizes();
    leftScroll->end();
    ui->m_models->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->showModelList(); }, this);
    for(unsigned r : kRates){
        m_rate->add((std::to_string(r) + " Hz").c_str());
    }
    for(unsigned b : kBuffers){
        m_buffer->add(std::to_string(b).c_str());
    }
    m_api->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshDevices(); }, this);
    ui->m_refresh->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshDevices(); }, this);
    ui->m_start->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->startEngine(); }, this);
    ui->m_stop->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_engine.stop();
        self->m_toneBtn->value(0);
    },
                         this);
    ui->m_save->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->readSettingsControls();
        std::string err;
        if(saveConfig(self->m_paths.userConfig, self->m_cfg, err)){
            commitUserSettings(self->m_paths.root / "config");  // salvate esplicitamente
            self->setStatus("Impostazioni salvate in " + self->m_paths.userConfig.string());
        }
        else{
            self->setStatus("Errore nel salvataggio: " + err);
        }
    },
                         this);
    // Cambio di uscita a tono acceso: il tono si sposta subito.
    m_toneOut->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(self->m_toneBtn->value()){
            self->m_toneBtn->do_callback();
        }
    },
                        this);
    m_toneBtn->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int ch = self->m_toneBtn->value() ? self->m_toneOut->value() : -1;
        if(self->m_toneBtn->value() && ch < 0){  // nessuna uscita disponibile
            self->m_toneBtn->value(0);
            self->setStatus("Tono di prova: nessuna uscita disponibile");
        }
        self->m_engine.setTestTone(ch, 1000.0f, -20.0f);
    },
                        this);
    m_latBtn->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        std::string err;
        const int lo = self->m_latOut->value(), li = self->m_latIn->value();
        if(lo < 0 || li < 0){
            self->m_latText = "Errore: nessun canale di ingresso o di uscita disponibile";
        }
        else if(self->m_engine.startLatencyMeasurement(static_cast<unsigned>(lo), static_cast<unsigned>(li), err)){
            self->m_latText = "Misura in corso...";
        }
        else{
            self->m_latText = "Errore: " + err;
        }
        self->m_latResult->label(self->m_latText.c_str());
    },
                       this);

    // Meter a destra: ingressi sopra, uscite sotto.
    const int mx = lx + lw + 40, mw = x + w - mx - 30;
    sectionTitle(mx, y + 20, mw - 150, "INGRESSI");
    // Sulla riga del titolo INGRESSI, allineato a destra: resta visibile anche a 1024 px.
    auto* resetClip = new Fl_Button(mx + mw - 140, y + 16, 140, 30, "Azzera CLIP");
    resetClip->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->m_engine.resetClips(); }, this);
    // Larghe: uscite e aggiornamenti affiancati sotto gli ingressi (il pannello
    // degli aggiornamenti ha bisogno di circa 430 px, i meter si stringono fino
    // a 330 px). Strette: uscite e aggiornamenti uno sotto l'altro.
    const bool narrow = mw < 330 + 20 + 400;
    constexpr int kUpdH = 200;  // titolo, versione, pulsanti, opzioni e risultato
    const int outH = narrow ? std::max(110, (h - 50 - kUpdH - 60) / 3) : 0;
    const int inH = narrow ? std::max(100, h - 50 - (30 + outH) - (30 + kUpdH) - 20) : (h - 120) * 2 / 3;
    m_inMeters = new LevelMeterBank(mx, y + 50, mw, inH);
    const int outW = narrow ? mw : std::clamp(mw - 400, 330, 420);
    m_sizeLabels.push_back(sectionTitle(mx, y + 60 + inH, outW, outW >= 400 ? "USCITE (dopo il limiter, tetto -0,3 dBFS)" : "USCITE (limiter -0,3 dBFS)"));
    m_outMeters = new LevelMeterBank(mx, y + 90 + inH, outW, narrow ? outH : h - inH - 110);
    if(narrow){
        const int uy = y + 90 + inH + outH + 40;
        buildUpdatePanel(mx, uy, mw, std::max(150, y + h - uy - 10));
    }
    else{
        const int ux = mx + outW + 20;
        buildUpdatePanel(ux, y + 90 + inH, std::max(260, mx + mw - ux), h - inH - 110);
    }

    g->resizable(m_inMeters);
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
}  // namespace

Fl_Group* MainWindow::buildMixer(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Mixer)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    // Tasti in alto, come MASTER e MIX A/B/C dello L-8: quale mix regolano le strisce.
    constexpr int kTop = 44;
    const int bw = std::clamp((w - 330) / 7, 90, 122), step = bw + 6;
    m_masterSelBtn = new LitButton(x + 10, y + 8, bw, 30, "MASTER", fl_rgb_color(240, 130, 30));
    m_masterSelBtn->labelsize(13);
    m_masterSelBtn->tooltip("Mix del software: registrato come MIX L/R e mandato alle uscite scelte");
    m_masterSelBtn->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->selectMasterView(); }, this);
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        auto* bt = new LitButton(x + 10 + static_cast<int>(b + 1) * step, y + 8, bw, 30, "", fl_rgb_color(230, 120, 30));
        bt->labelsize(13);
        bt->copy_label(m_mixer.monitor(b).name.c_str());
        bt->tooltip("Mix monitor: mandate pre-fader, indipendenti dal Master");
        bt->callback([](Fl_Widget* w, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            for(unsigned i = 0; i < kMonitorBuses; ++i){
                if(self->m_monSelBtn[i] == w){
                    self->selectMonitor(i);
                }
            }
        },
                     this);
        m_monSelBtn[b] = bt;
    }
    int bx = x + 10 + 5 * step + 14;
    m_matrixBtn = new LitButton(bx, y + 8, bw, 30, "MATRICE", fl_rgb_color(90, 160, 240));
    m_matrixBtn->tooltip("Matrice di routing: tutti gli ingressi verso i 4 monitor");
    m_matrixBtn->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->selectMonitor(self->m_monSel);
    },
                          this);
    bx += step;
    auto* eqBtn = m_mixEqBtn = new Fl_Button(bx, y + 8, bw, 30, "EQ uscita");
    eqBtn->labelsize(13);
    eqBtn->tooltip("Apre l'EQUALIZER del monitor scelto");
    eqBtn->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->selectEqBus(self->m_monSel);
        self->showScreen(Screen::Equalizer);
    },
                    this);
    bx += step + 4;
    m_mixHint = new Fl_Box(bx, y + 4, std::max(0, x + w - 10 - bx), 38);
    m_mixHint->labelsize(12);
    m_mixHint->labelcolor(fl_rgb_color(170, 170, 170));
    m_mixHint->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP | FL_ALIGN_WRAP);

    // Vista MASTER: strisce dei canali e pannello del Master.
    m_masterPane = new Fl_Group(x, y + kTop, w, h - kTop);
    const int py = y + kTop, ph = h - kTop;
    m_mixerNote = new Fl_Box(x + 10, y + h - 26, w - kMasterW - 20, 22);
    m_mixerNote->labelsize(12);
    m_mixerNote->labelcolor(fl_rgb_color(170, 170, 170));
    m_mixerNote->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

    // Area delle strisce scorrevole, ricostruita quando cambia il dispositivo:
    // con molti canali o finestra stretta le strisce non finiscono sotto il pannello Master.
    m_mixerArea = new Fl_Scroll(x, py, w - kMasterW, ph - 30);
    m_mixerArea->type(Fl_Scroll::HORIZONTAL);
    m_mixerArea->end();

    // Master a destra.
    const int mx = x + w - kMasterW, mw = kMasterW - 10;
    auto* panel = new Fl_Group(mx, py, mw, ph - 6);
    panel->box(FL_RFLAT_BOX);
    panel->color(kCardColor);
    auto* title = new Fl_Box(mx, py + 6, mw, 26, "MASTER");
    title->labelfont(FL_HELVETICA_BOLD);
    title->labelsize(16);
    title->labelcolor(fl_rgb_color(240, 130, 30));
    m_masterOutL = new Fl_Choice(mx + 70, py + 40, mw - 80, 26, "Uscita L");
    m_masterOutR = new Fl_Choice(mx + 70, py + 70, mw - 80, 26, "Uscita R");
    m_masterOutL->labelsize(12);
    m_masterOutR->labelsize(12);
    auto outCb = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_mixer.master().outLeft = self->m_masterOutL->value() - 1;  // voce 0 = nessuna
        self->m_mixer.master().outRight = self->m_masterOutR->value() - 1;
        self->publishMixer();
        self->refreshMixerNote();
    };
    m_masterOutL->callback(outCb, this);
    m_masterOutR->callback(outCb, this);
    m_masterMute = new LitButton(mx + 20, py + 106, mw - 40, 30, "MUTE", fl_rgb_color(230, 40, 40));
    m_masterMute->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_mixer.master().mute = self->m_masterMute->value() != 0;
        self->publishMixer();
    },
                           this);
    const int fy = py + 146, fh = py + ph - 6 - fy - 34;
    m_masterFader = new L8Fader(mx + 10, fy, 110, fh);
    m_masterFader->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_mixer.master().faderDb = self->m_masterFader->db();
        self->publishMixer();
    },
                            this);
    m_masterMeter = new LevelMeterBank(mx + 125, fy, mw - 130, fh);
    m_masterMeter->setChannels({"L", "R"});
    m_masterDb = new Fl_Box(mx + 10, fy + fh + 4, 110, 22);
    m_masterDb->labelsize(13);
    m_masterDb->labelfont(FL_COURIER_BOLD);
    panel->end();
    panel->resizable(m_masterFader);
    m_masterPane->resizable(m_mixerArea);
    m_masterPane->end();

    // Vista MONITOR 1-4 / MATRICE.
    buildMonitorPane(x, y + kTop, w, h - kTop);

    g->resizable(m_masterPane);
    g->end();
    selectMasterView();
    return g;
}

void MainWindow::selectMasterView()
{
    m_masterSelBtn->value(1);
    for(auto* b : m_monSelBtn){
        b->value(0);
    }
    m_matrixBtn->value(0);
    m_monPane->hide();
    m_masterPane->show();
    m_mixEqBtn->deactivate();
    m_mixHint->label("MASTER: mix del software, per la registrazione (MIX L/R) e le uscite a destra.");
    if(auto* p = m_masterPane->parent()){
        p->redraw();
    }
}

void MainWindow::refreshMixerNote()
{
    const auto& ms = m_mixer.master();
    if(!m_meterMixer || !m_meterMixer->layout){
        m_mixerNoteText = "Il Master del software esce sulle uscite scelte a destra.";
    }
    else if(ms.outLeft < 0 && ms.outRight < 0){
        m_mixerNoteText = std::string(m_meterMixer->name) +
                          ": Master senza uscite (USB 1-4 libere per i ritorni): finisce solo nella registrazione (MIX L/R).";
    }
    else{
        // Ogni coppia di uscite USB rientra in un canale del mixer (L-8: 1-2 -> CH7, 3-4 -> CH8).
        const auto ch = [&](int o) -> std::string {
            if(o < 0 || o > 3){
                return {};
            }
            const auto& r = m_meterMixer->layout->returns[static_cast<size_t>(o / 2)];
            return r.firstInput < 0 ? std::string() : r.channel;
        };
        const std::string a = ch(ms.outLeft), b = ch(ms.outRight);
        const std::string where = !a.empty() && !b.empty() && a != b ? a + " e " + b : a.empty() ? b
                                                                                                 : a;
        m_mixerNoteText = std::string(m_meterMixer->name) + ": " +
                          (where.empty() ? std::string() : "il Master esce su USB e rientra in " + where + ". ") +
                          "MASTER L/R partono in MUTE per evitare un anello audio.";
    }
    m_mixerNote->label(m_mixerNoteText.c_str());
    m_mixerNote->redraw();
}

void MainWindow::rebuildMixerStrips()
{
    // Nomi dei canali dal motore; il modello conserva le impostazioni esistenti.
    std::vector<std::string> names;
    for(unsigned c = 0; c < m_meterIn; ++c){
        names.push_back(m_engine.inputChannelName(c));
    }
    m_mixer.setChannels(names, m_meterMixer);
    // Lo stato salvato si applica solo quando ci sono canali: con 0 ingressi
    // (dispositivo non ancora pronto) resta in attesa.
    if(!m_pendingMixerJson.empty() && m_mixer.size() > 0){
        std::string err;
        if(!m_mixer.fromJson(m_pendingMixerJson, err)){
            // Copia di sicurezza: il salvataggio in chiusura sovrascrive mixer.json.
            const auto bad = m_paths.root / "config" / "mixer.invalid.json";
            std::ofstream out{bad, std::ios::binary | std::ios::trunc};
            out << m_pendingMixerJson;
            setStatus("mixer.json ignorato (" + err + "), copia in config/mixer.invalid.json");
        }
        m_pendingMixerJson.clear();
    }
    // Riferimento per "impostazioni modificate": lo stato appena caricato.
    if(!m_mixerBaselineSet && m_pendingMixerJson.empty() && m_mixer.size() > 0){
        m_savedMixerJson = m_mixer.toJson();
        m_mixerBaselineSet = true;
    }

    m_mixerArea->scroll_to(0, 0);
    m_mixerArea->clear();  // elimina le strisce precedenti (non le barre di scorrimento)
    m_strips.clear();
    m_stripCtx.clear();
    const auto rows = visibleStrips();
    const int n = static_cast<int>(rows.size());
    const int sw = std::clamp(n ? (m_mixerArea->w() - 20) / n : kStripMaxW, kStripMinW, kStripMaxW);
    const bool overflow = n * sw + 20 > m_mixerArea->w();
    const int x0 = m_mixerArea->x() + 10, y0 = m_mixerArea->y() + 6;
    const int h0 = m_mixerArea->h() - 12 - (overflow ? Fl::scrollbar_size() + 2 : 0);
    m_mixerArea->begin();
    for(int i = 0; i < n; ++i){
        const size_t g = rows[static_cast<size_t>(i)];
        const auto& ch = m_mixer.strip(g);
        const bool virt = g >= m_mixer.size();
        auto ctx = std::make_unique<StripCtx>(StripCtx{this, g});
        void* ud = ctx.get();
        m_stripCtx.push_back(std::move(ctx));
        StripUi ui;
        const int sx = x0 + i * sw, inner = sw - 6;
        auto* bg = new Fl_Box(sx, y0, inner, h0);
        bg->box(FL_RFLAT_BOX);
        // Canali virtuali (basi, click): sfondo azzurrato.
        bg->color(virt ? fl_rgb_color(36, 47, 60) : kCardColor);

        ui.name = new Fl_Input(sx + 4, y0 + 6, inner - 8, 26);
        ui.name->value(ch.name.c_str());
        ui.name->textsize(13);
        ui.name->textfont(FL_HELVETICA_BOLD);
        ui.name->color(fl_rgb_color(225, 225, 225));
        ui.name->textcolor(fl_rgb_color(15, 15, 15));
        ui.name->when(FL_WHEN_CHANGED);
        ui.name->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->m_mixer.strip(c->index).name = static_cast<Fl_Input*>(w)->value();
        },
                          ud);
        // Cosa è collegato: icona + etichetta (clic = modifica).
        ui.badge = new SourceBadge(sx + 2, y0 + 35, inner - 4, 24);
        ui.badge->set(ch.source, ch.label);
        ui.badge->callback([](Fl_Widget*, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->editChannelLabel(c->index);
        },
                           ud);

        ui.pan = new PanKnob(sx + inner / 2 - 26, y0 + 64, 52, 52);
        ui.pan->value(ch.pan);
        ui.pan->color(bg->color());
        ui.pan->tooltip("PAN (doppio clic = centro)");
        ui.pan->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->m_mixer.strip(c->index).pan = static_cast<float>(static_cast<PanKnob*>(w)->value());
            c->win->publishMixer();
        },
                         ud);

        ui.solo = new LitButton(sx + 6, y0 + 122, inner - 12, 28, "SOLO", fl_rgb_color(240, 200, 40));
        ui.solo->value(ch.solo);
        ui.solo->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->m_mixer.strip(c->index).solo = static_cast<LitButton*>(w)->value() != 0;
            c->win->publishMixer();
        },
                          ud);
        ui.mute = new LitButton(sx + 6, y0 + 154, inner - 12, 28, "MUTE", fl_rgb_color(230, 40, 40));
        ui.mute->value(ch.mute);
        ui.mute->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->m_mixer.strip(c->index).mute = static_cast<LitButton*>(w)->value() != 0;
            c->win->publishMixer();
        },
                          ud);

        const int fy = y0 + 192, fh = h0 - 192 - 30;
        const int meterW = std::max(14, inner / 7);
        ui.fader = new L8Fader(sx + 2, fy, inner - meterW - 4, fh);
        ui.fader->setDb(ch.faderDb);
        ui.fader->color(bg->color());
        ui.fader->tooltip("Doppio clic = 0 dB, Shift = movimento fine");
        ui.fader->callback([](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            c->win->m_mixer.strip(c->index).faderDb = static_cast<L8Fader*>(w)->db();
            c->win->publishMixer();
        },
                           ud);
        ui.meter = new LevelMeterBank(sx + inner - meterW - 2, fy, meterW, fh);
        ui.meter->setChannels({""});
        ui.meter->setCompact(true);

        ui.db = new Fl_Box(sx, fy + fh + 4, inner, 22);
        ui.db->labelsize(12);
        ui.db->labelfont(FL_COURIER_BOLD);
        ui.global = g;
        m_strips.push_back(std::move(ui));
    }
    m_mixerArea->end();

    // Master e menu delle uscite (uscite salvate per un altro dispositivo
    // vengono riportate su uscite esistenti, così menu e audio coincidono).
    m_mixer.fitOutputs(m_meterOut);
    std::vector<std::string> outs = {"(nessuna)"};
    for(unsigned c = 0; c < m_meterOut; ++c){
        outs.push_back(m_engine.outputChannelName(c));
    }
    fillChoice(m_masterOutL, outs, m_mixer.master().outLeft + 1);
    fillChoice(m_masterOutR, outs, m_mixer.master().outRight + 1);
    m_masterFader->setDb(m_mixer.master().faderDb);
    m_masterMute->value(m_mixer.master().mute);

    refreshMixerNote();
    publishMixer();
    refreshStageList();
    refreshFxPanel();
    if(m_stPop && m_stPop->shown()){
        if(m_stPopG < m_mixer.stripCount()){
            refreshStagePopup();
        }
        else{
            m_stPop->hide();
        }
    }
    redraw();
}

void MainWindow::publishMixer()
{
    auto snap = m_mixer.snapshot();
    snap.rampSec = m_rampSec;  // 10 ms, o la transizione di scena/brano
    m_engine.setMixer(snap);
    // Effetti: stesso momento (scene, profili, stato salvato all'avvio).
    publishEffects();
    // Valori in dB sotto i fader.
    auto fmt = [](float db) {
        char buf[16];
        if(db <= kFaderMinDb){
            std::snprintf(buf, sizeof buf, "-inf dB");
        }
        else{
            std::snprintf(buf, sizeof buf, "%+.1f dB", db);
        }
        return std::string(buf);
    };
    for(size_t i = 0; i < m_strips.size(); ++i){
        auto& ui = m_strips[i];
        ui.dbText = fmt(m_mixer.strip(ui.global).faderDb);
        ui.db->label(ui.dbText.c_str());
        // Canale non udibile per effetto del SOLO di un altro: nome attenuato.
        ui.name->color(m_mixer.audible(ui.global) ? fl_rgb_color(225, 225, 225) : fl_rgb_color(110, 110, 110));
        ui.name->redraw();
        ui.db->redraw();
    }
    m_masterDbText = fmt(m_mixer.master().faderDb);
    m_masterDb->label(m_masterDbText.c_str());
    m_masterDb->redraw();
}

void MainWindow::refreshDevices()
{
    // Elenco API (solo la prima volta), poi dispositivi dell'API scelta.
    if(m_apiNames.empty()){
        m_apiNames.push_back("auto");
        for(const auto& a : ZoomL8Device::compiledApis()){
            m_apiNames.push_back(a);
        }
        // Valori della configurazione assenti dai menu (API non compilata qui,
        // frequenza o buffer non standard): si aggiungono come voce in più,
        // così Avvia e Salva non li sostituiscono con la prima voce.
        if(std::find(m_apiNames.begin(), m_apiNames.end(), m_cfg.audio.api) == m_apiNames.end()){
            m_apiNames.push_back(m_cfg.audio.api);
        }
        int sel = 0;
        for(size_t i = 0; i < m_apiNames.size(); ++i){
            if(m_apiNames[i] == m_cfg.audio.api){
                sel = static_cast<int>(i);
            }
        }
        fillChoice(m_api, m_apiNames, sel);
        m_rates.assign(std::begin(kRates), std::end(kRates));
        m_buffers.assign(std::begin(kBuffers), std::end(kBuffers));
        if(std::find(m_rates.begin(), m_rates.end(), m_cfg.audio.sampleRate) == m_rates.end()){
            m_rates.push_back(m_cfg.audio.sampleRate);
            m_rate->add((std::to_string(m_cfg.audio.sampleRate) + " Hz").c_str());
        }
        if(std::find(m_buffers.begin(), m_buffers.end(), m_cfg.audio.bufferFrames) == m_buffers.end()){
            m_buffers.push_back(m_cfg.audio.bufferFrames);
            m_buffer->add(std::to_string(m_cfg.audio.bufferFrames).c_str());
        }
        for(size_t i = 0; i < m_rates.size(); ++i){
            if(m_rates[i] == m_cfg.audio.sampleRate){
                m_rate->value(static_cast<int>(i));
            }
        }
        for(size_t i = 0; i < m_buffers.size(); ++i){
            if(m_buffers[i] == m_cfg.audio.bufferFrames){
                m_buffer->value(static_cast<int>(i));
            }
        }
        m_demo->value(m_cfg.audio.demoMode ? 1 : 0);
        // Modelli con i canali conosciuti; gli altri si usano con "automatico" o "generico".
        m_modelIds = {"auto"};
        std::vector<std::string> modelNames = {"(automatico: dal nome del dispositivo)"};
        for(const auto& p : mixerCatalog()){
            if(p.layout){
                m_modelIds.emplace_back(p.id);
                modelNames.push_back(std::string(p.name) + "  [" + std::to_string(p.inputs) + " in / " +
                                     std::to_string(p.outputs) + " out]");
            }
        }
        m_modelIds.emplace_back(kGenericMixerId);
        modelNames.push_back("Generico (In 1, In 2...)");
        auto it = std::find(m_modelIds.begin(), m_modelIds.end(), m_cfg.audio.mixerModel);
        if(it == m_modelIds.end()){  // id valido ma senza canali conosciuti (scritto a mano nel file)
            m_modelIds.push_back(m_cfg.audio.mixerModel);
            const auto* p = findMixerProfile(m_cfg.audio.mixerModel);
            modelNames.push_back(p ? p->name : m_cfg.audio.mixerModel);
            it = m_modelIds.end() - 1;
        }
        fillChoice(m_model, modelNames, static_cast<int>(it - m_modelIds.begin()));
    }
    const std::string apiSel = m_apiNames[static_cast<size_t>(std::max(0, m_api->value()))];
    const std::string api = apiSel == "auto" ? ZoomL8Device::resolveApi("auto") : apiSel;
    std::string err;
    const auto devs = api.empty() ? std::vector<AudioDeviceInfo>{} : ZoomL8Device::listDevices(api, err);

    // m_inNames/m_outNames contengono i nomi veri; i menu mostrano anche il
    // numero di canali. Un dispositivo salvato ma non collegato resta in elenco,
    // così "Salva" non cancella la scelta.
    m_inNames = {""};
    m_outNames = {""};
    std::vector<std::string> inLabels = {"(automatico: mixer riconosciuto o predefinito)"};
    std::vector<std::string> outLabels = {"(automatico: stesso dispositivo dell'ingresso)"};
    int inSel = 0, outSel = 0;
    for(const auto& d : devs){
        if(d.inputs){
            if(d.name == m_cfg.audio.inputDevice){
                inSel = static_cast<int>(m_inNames.size());
            }
            m_inNames.push_back(d.name);
            inLabels.push_back(d.name + "  [" + std::to_string(d.inputs) + " in]" + (d.mixer ? std::string("  = ") + d.mixer->name : ""));
        }
        if(d.outputs){
            if(d.name == m_cfg.audio.outputDevice){
                outSel = static_cast<int>(m_outNames.size());
            }
            m_outNames.push_back(d.name);
            outLabels.push_back(d.name + "  [" + std::to_string(d.outputs) + " out]");
        }
    }
    if(!m_cfg.audio.inputDevice.empty() && inSel == 0){
        inSel = static_cast<int>(m_inNames.size());
        m_inNames.push_back(m_cfg.audio.inputDevice);
        inLabels.push_back(m_cfg.audio.inputDevice + "  (non collegato)");
    }
    if(!m_cfg.audio.outputDevice.empty() && outSel == 0){
        outSel = static_cast<int>(m_outNames.size());
        m_outNames.push_back(m_cfg.audio.outputDevice);
        outLabels.push_back(m_cfg.audio.outputDevice + "  (non collegato)");
    }
    fillChoice(m_inDev, inLabels, inSel);
    fillChoice(m_outDev, outLabels, outSel);
    if(!err.empty()){
        setStatus("Dispositivi: " + err);
    }
    redraw();
}

void MainWindow::readSettingsControls()
{
    auto& a = m_cfg.audio;
    a.api = m_apiNames.empty() ? "auto" : m_apiNames[static_cast<size_t>(std::max(0, m_api->value()))];
    a.inputDevice = m_inDev->value() > 0 ? m_inNames[static_cast<size_t>(m_inDev->value())] : "";
    a.outputDevice = m_outDev->value() > 0 ? m_outNames[static_cast<size_t>(m_outDev->value())] : "";
    if(m_rate->value() >= 0 && static_cast<size_t>(m_rate->value()) < m_rates.size()){
        a.sampleRate = m_rates[static_cast<size_t>(m_rate->value())];
    }
    if(m_buffer->value() >= 0 && static_cast<size_t>(m_buffer->value()) < m_buffers.size()){
        a.bufferFrames = m_buffers[static_cast<size_t>(m_buffer->value())];
    }
    a.demoMode = m_demo->value() != 0;
    if(m_model->value() >= 0 && static_cast<size_t>(m_model->value()) < m_modelIds.size()){
        a.mixerModel = m_modelIds[static_cast<size_t>(m_model->value())];
    }
}

void MainWindow::startEngine()
{
    // Un riavvio del motore chiude prima una registrazione in corso.
    if(m_recording){
        stopRecording("Motore audio riavviato.");
    }
    m_engine.takes().pause();
    m_measuredLatMs = -1.0;  // dipende da dispositivo, frequenza e buffer
    if(!m_apiNames.empty()){
        readSettingsControls();
    }
    m_toneBtn->value(0);
    std::string err;
    if(!m_engine.start(m_cfg.audio, err)){
        setStatus("Motore audio non avviato: " + err);
    }
    else{
        const auto st = m_engine.status();
        const auto* mx = st.mixer;
        const auto* wanted = findMixerProfile(m_cfg.audio.mixerModel);
        if(mx && st.api != "demo" && mx->id == "zoom-stereo-mix"){
            setStatus("Il mixer manda solo il MASTER stereo: per i canali separati metti l'audio USB in Multi Track sul "
                      "mixer e, su Windows, usa l'API asio (driver Zoom).");
        }
        else if(mx && st.inputs < mx->inputs && st.api != "demo"){
            // Tipico di WASAPI su Windows: solo due canali.
            setStatus("Attenzione: con l'API " + st.api + " " + mx->name + " mostra solo " + std::to_string(st.inputs) +
                      " ingressi. Per i " + std::to_string(mx->inputs) +
                      " canali separati installa il driver del costruttore e, su Windows, scegli l'API asio.");
        }
        else if(wanted && wanted != mx && st.api != "demo"){
            setStatus(std::string("Modello scelto (") + wanted->name + ") diverso dal dispositivo collegato: uso " +
                      (mx ? mx->name : "canali generici"));
        }
        else if(mx && mx->layout && !mx->layout->orderConfirmed){
            setStatus(std::string("Motore audio avviato. ") + mx->name +
                      ": controlla sui meter che ogni canale corrisponda (ordine non documentato da Zoom)");
        }
        else{
            setStatus("Motore audio avviato");
        }
    }
    syncChannelLists();
}

// Aggiorna nomi dei canali nei meter e nei menu quando cambia il dispositivo.
void MainWindow::syncChannelLists()
{
    const unsigned nIn = m_engine.inputChannels(), nOut = m_engine.outputChannels();
    const auto st = m_engine.status();
    // Anche un cambio di dispositivo con lo stesso numero di canali aggiorna i nomi.
    const std::string devKey = st.api + "|" + st.inputDevice + "|" + st.outputDevice;
    if(nIn == m_meterIn && nOut == m_meterOut && st.mixer == m_meterMixer && devKey == m_meterDevice){
        return;
    }
    m_meterIn = nIn;
    m_meterOut = nOut;
    const bool newModel = st.mixer != m_meterMixer;
    m_meterMixer = st.mixer;
    if(m_monReturnBtn){
        m_monReturnText = returnRoutingLabel(m_meterMixer);
        m_monReturnBtn->label(m_monReturnText.c_str());
    }
    m_meterDevice = devKey;
    std::vector<std::string> in, out;
    for(unsigned c = 0; c < nIn; ++c){
        in.push_back(m_engine.inputChannelName(c));
    }
    for(unsigned c = 0; c < nOut; ++c){
        out.push_back(m_engine.outputChannelName(c));
    }
    m_inMeters->setChannels(in);
    m_outMeters->setChannels(out);
    {
        auto recNames = in;
        recNames.push_back("MIX L");  // Master del software, non gli ingressi MASTER del mixer
        recNames.push_back("MIX R");
        m_recMeterIn = nIn;
        m_recMeters->setChannels(recNames);
    }
    refreshTakeOutputs();
    // Le scelte precedenti restano (limitate ai canali del nuovo dispositivo).
    fillChoice(m_toneOut, out, m_toneOut->value());
    fillChoice(m_latOut, out, m_latOut->value());
    // Modello nuovo: la latenza si ascolta sul suo MASTER L.
    fillChoice(m_latIn, in, newModel && m_meterMixer && m_meterMixer->layout ? static_cast<int>(m_meterMixer->layout->masterLeft) : m_latIn->value());
    if(m_toneBtn->value()){
        m_toneBtn->do_callback();
    }
    // Anche con 0 ingressi: niente strisce di un dispositivo sparito.
    rebuildMixerStrips();
    rebuildMonitorStrips();
    refreshEqPanel();
    rebuildSpectrumPanels();
}

void MainWindow::timerCb(void* self)
{
    static_cast<MainWindow*>(self)->onTimer();
    Fl::repeat_timeout(kTimerSec, timerCb, self);
}

void MainWindow::onTimer()
{
    // Con un menu a tendina aperto (Fl::grab) il timer continua a girare: quello che
    // ricostruisce menu o strisce aspetta, o eliminerebbe il widget in uso.
    const bool menuOpen = Fl::grab() != nullptr;
    if(!menuOpen){
        syncChannelLists();
    }
    // Autosalvataggio dello stato del mixer: ogni modifica è su disco entro
    // pochi secondi, anche se il programma viene chiuso male o aggiornato.
    m_mixerAutosaveSec += kTimerSec;
    if(m_mixerAutosaveSec >= 3.0){
        m_mixerAutosaveSec = 0.0;
        saveMixerState(false);
    }
    const float dt = static_cast<float>(kTimerSec);
    // STAGE: livello per striscia dalla stessa lettura (la lettura azzera il picco).
    if(m_stLevel.size() != m_mixer.stripCount()){
        m_stLevel.assign(m_mixer.stripCount(), -90.0f);
        m_stMeter.assign(m_mixer.stripCount(), {});
    }
    auto stageLevel = [&](size_t g, float peak, float rms, bool clip) {
        if(g >= m_stLevel.size()){
            return;
        }
        const float db = peak > 1e-6f ? 20.0f * std::log10(peak) : -90.0f;
        m_stLevel[g] = std::max(db, m_stLevel[g] - 26.0f * dt);  // caduta 26 dB/s
        m_stMeter[g] = {peak, rms, clip};
    };
    for(unsigned c = 0; c < m_meterIn; ++c){
        auto m = m_engine.readInputMeter(c);  // una sola lettura per entrambe le schermate
        stageLevel(c, m.peak, m.rms, m.clip);
        if(m_ssWin){
            m_ssWin->meterInput(c, m.peak, m.rms, m.clip, dt);
        }
        m_inMeters->update(c, m.peak, m.rms, m.clip, dt);
        if(c < m_strips.size() && m_strips[c].global == c){
            m_strips[c].meter->update(0, m.peak, m.rms, m.clip, dt);
        }
        if(c < m_monStrips.size() && m_monStrips[c].global == c){
            m_monStrips[c].meter->update(0, m.peak, m.rms, m.clip, dt);
        }
        if(c < m_recMeterIn){
            m_recMeters->update(c, m.peak, m.rms, m.clip, dt);
        }
        if(c == m_fxSel && m_fxMeter){
            m_fxMeter->update(0, m.peak, m.rms, m.clip, dt);
        }
    }
    // Canali virtuali: una lettura per meter, poi le strisce che li mostrano.
    for(unsigned v = 0; v < kVirtualChannels; ++v){
        auto m = m_engine.readVirtualMeter(v);
        const size_t g = m_mixer.size() + v;
        stageLevel(g, m.peak, m.rms, m.clip);
        for(size_t k = m_mixer.size(); k < m_strips.size(); ++k){
            if(m_strips[k].global == g){
                m_strips[k].meter->update(0, m.peak, m.rms, m.clip, dt);
            }
        }
        for(size_t k = m_mixer.size(); k < m_monStrips.size(); ++k){
            if(m_monStrips[k].global == g){
                m_monStrips[k].meter->update(0, m.peak, m.rms, m.clip, dt);
            }
        }
        if(m_btMeters){
            m_btMeters->update(v, m.peak, m.rms, m.clip, dt);
        }
    }
    for(unsigned c = 0; c < m_meterOut; ++c){
        auto m = m_engine.readOutputMeter(c);
        m_outMeters->update(c, m.peak, m.rms, m.clip, dt);
    }
    for(unsigned side = 0; side < 2 && m_masterMeter; ++side){
        auto m = m_engine.readMasterMeter(side);
        m_masterMeter->update(side, m.peak, m.rms, m.clip, dt);
        if(m_ssWin){
            m_ssWin->meterMaster(side, m.peak, m.rms, m.clip, dt);
        }
        m_remMaster[side] = std::max(m.peak > 1e-6f ? 20.0f * std::log10(m.peak) : -90.0f, m_remMaster[side] - 26.0f * dt);
        if(m_lvMeters){
            m_lvMeters->update(side, m.peak, m.rms, m.clip, dt);
        }
        if(m_recMeters && m_recMeterIn + side < m_recMeters->channels()){
            m_recMeters->update(m_recMeterIn + side, m.peak, m.rms, m.clip, dt);
        }
    }
    if(m_pages->value() == m_screens[static_cast<size_t>(Screen::Settings)]){
        m_inMeters->redraw();
        m_outMeters->redraw();
    }
    const bool mixerTab = m_pages->value() == m_screens[static_cast<size_t>(Screen::Mixer)];
    if(mixerTab && m_masterPane->visible()){
        for(auto& st : m_strips){
            st.meter->redraw();
        }
        m_masterMeter->redraw();
    }
    if(m_pages->value() == m_screens[static_cast<size_t>(Screen::Spectrum)]){
        updateSpectrum();
    }
    updateScore();
    updateTuner();
    updateSdCard();
    // Una lettura per bus (la lettura azzera il picco): MONITOR e LIVE insieme.
    for(unsigned b = 0; b < kMonitorBuses && m_monMeter; ++b){
        for(unsigned side = 0; side < 2; ++side){
            if(b != m_monSel && !m_lvMeters && !m_ssWin){
                continue;
            }
            auto m = m_engine.readMonitorMeter(b, side);
            if(m_ssWin){
                m_ssWin->meterMonitor(b, side, m.peak, m.rms, m.clip, dt);
            }
            m_remMon[b][side] = std::max(m.peak > 1e-6f ? 20.0f * std::log10(m.peak) : -90.0f, m_remMon[b][side] - 26.0f * dt);
            if(b == m_monSel){
                m_monMeter->update(side, m.peak, m.rms, m.clip, dt);
            }
            if(m_lvMeters){
                m_lvMeters->update(2 + b * 2 + side, m.peak, m.rms, m.clip, dt);
            }
        }
    }
    if(mixerTab && m_monPane->visible()){
        for(auto& st : m_monStrips){
            st.meter->redraw();
        }
        m_monMeter->redraw();
    }
    updateStage();
    updateAntiLarsen();
    updateRecording();
    updateBacking();
    updateEffects();
    if(!menuOpen){
        updateLive();
        updateUpdates();
    }
    updateRemote();
    updateDevicePopup();
    updateSecondScreen();
    if(m_pages->value() == m_screens[static_cast<size_t>(Screen::Live)]){
        updateLiveScreen();
    }
    if(m_pages->value() == m_screens[static_cast<size_t>(Screen::Equalizer)]){
        m_eqGraph->setBadge(m_engine.isActive() ? "" : "MOTORE FERMO");
        if(m_engine.analyzer().read(kMonitorSourceBase + m_eqSel, m_specFrame)){
            m_eqGraph->setFrame(m_specFrame);
        }
    }

    double ms = 0;
    unsigned frames = 0;
    switch(m_engine.pollLatency(ms, frames)){
        case AudioEngine::LatencyState::Done:
        {
            char buf[96];
            std::snprintf(buf, sizeof buf, "Latenza: %.2f ms (%u campioni)", ms, frames);
            m_latText = buf;
            m_latResult->label(m_latText.c_str());
            m_measuredLatMs = ms;  // usata dalla sovraincisione
            break;
        }
        case AudioEngine::LatencyState::TimedOut:
            m_latText = "Impulso non rilevato: controlla routing e fader";
            m_latResult->label(m_latText.c_str());
            break;
        case AudioEngine::LatencyState::TooNoisy:
            m_latText = "Ingresso troppo rumoroso: abbassa le altre sorgenti";
            m_latResult->label(m_latText.c_str());
            break;
        default: break;
    }

    const auto st = m_engine.status();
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
    if(m_engineInfoText != buf){
        m_engineInfoText = buf;
        m_engineInfo->label(m_engineInfoText.c_str());
        m_engineInfo->redraw();
    }

    char sbuf[512];
    std::snprintf(sbuf, sizeof sbuf, "Motore: %s  |  %s  |  %u Hz, buffer %u  |  %u in / %u out  |  DSP %.0f %%  |  Dati: %s",
                  engineStateName(st.state), st.inputDevice.empty() ? "nessun dispositivo" : st.inputDevice.c_str(),
                  st.sampleRate, st.bufferFrames, st.inputs, st.outputs, st.dspLoad * 100.0f, m_paths.root.string().c_str());
    // I messaggi di setStatus() restano visibili 4 s prima dello stato continuo.
    if(std::chrono::steady_clock::now() >= m_statusHoldUntil && m_statusText != std::string("  ") + sbuf){
        m_statusText = std::string("  ") + sbuf;
        m_status->label(m_statusText.c_str());
        m_status->redraw();
    }
}

// ---------------------------------------------------------------------------
// Schermata SPECTRUM (Fase 4)
// ---------------------------------------------------------------------------
namespace {
constexpr float kAvgChoices[] = {0.0f, 100.0f, 300.0f, 1000.0f, 3000.0f};
constexpr float kHoldChoices[] = {1.0f, 2.0f, 5.0f, 10.0f, 0.0f};  // 0 = infinito

/**
 * @brief Restituisce l'indice del valore più vicino.
 * @param arr Valori disponibili.
 * @param v Valore da elaborare.
 * @return L'indice del valore più vicino.
 */
template <typename T, size_t N>
int nearestIndex(const T (&arr)[N], T v)
{
    int best = 0;
    for(size_t i = 0; i < N; ++i){
        if(std::fabs(static_cast<double>(arr[i]) - v) < std::fabs(static_cast<double>(arr[best]) - v)){
            best = static_cast<int>(i);
        }
    }
    return best;
}
}  // namespace

Fl_Group* MainWindow::buildSpectrum(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Spectrum)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    // Barra comandi comune a tutti gli analizzatori.
    int bx = x + 60;
    const int by = y + 8;
    m_fftSize = new Fl_Choice(bx, by, 90, 26, "FFT");
    for(unsigned n : kFftSizes){
        m_fftSize->add(std::to_string(n).c_str());
    }
    m_fftSize->value(nearestIndex(kFftSizes, m_cfg.analyzer.fftSize));
    m_fftSize->tooltip("Campioni per FFT: più campioni = più risoluzione in frequenza, meno velocità");
    bx += 90 + 80;
    m_fftAvg = new Fl_Choice(bx, by, 100, 26, "Media");
    for(const char* t : {"Nessuna", "100 ms", "300 ms", "1 s", "3 s"}){
        m_fftAvg->add(t);
    }
    m_fftAvg->value(nearestIndex(kAvgChoices, m_cfg.analyzer.averagingMs));
    m_fftAvg->tooltip("Media temporale dello spettro");
    bx += 100 + 100;
    m_fftHold = new Fl_Choice(bx, by, 100, 26, "Peak hold");
    for(const char* t : {"1 s", "2 s", "5 s", "10 s", "Infinito"}){
        m_fftHold->add(t);
    }
    m_fftHold->value(nearestIndex(kHoldChoices, m_cfg.analyzer.peakHoldSec));
    m_fftHold->tooltip("Tempo di tenuta dei picchi prima della discesa");
    for(auto* c : {m_fftSize, m_fftAvg, m_fftHold}){
        c->labelsize(13);
        c->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyAnalyzerControls(); }, this);
    }
    bx += 100 + 12;
    auto* reset = new Fl_Button(bx, by, 120, 26, "Reset picchi");
    reset->labelsize(13);
    reset->callback([](Fl_Widget*, void* d) {
        static_cast<MainWindow*>(d)->m_engine.analyzer().resetPeakHold(kAnalyzerSources);
    },
                    this);
    bx += 120 + 70;
    m_specView = new Fl_Choice(bx, by, 200, 26, "Vista");
    m_specView->labelsize(13);
    m_specView->add("Tutti gli ingressi");
    m_specView->value(0);
    m_specView->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->rebuildSpectrumPanels(); }, this);

    m_specArea = new Fl_Group(x, y + 42, w, h - 42);
    m_specArea->end();
    g->resizable(m_specArea);
    g->end();

    m_engine.analyzer().setSettings(m_cfg.analyzer);
    // Le uscite monitor vengono sempre analizzate (grafico EQ, Fase 6).
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        m_engine.analyzer().setEnabled(kMonitorSourceBase + b, true);
    }
    return g;
}

void MainWindow::applyAnalyzerControls()
{
    auto& a = m_cfg.analyzer;
    a.fftSize = kFftSizes[std::clamp(m_fftSize->value(), 0, static_cast<int>(std::size(kFftSizes)) - 1)];
    a.averagingMs = kAvgChoices[std::clamp(m_fftAvg->value(), 0, static_cast<int>(std::size(kAvgChoices)) - 1)];
    a.peakHoldSec = kHoldChoices[std::clamp(m_fftHold->value(), 0, static_cast<int>(std::size(kHoldChoices)) - 1)];
    m_engine.analyzer().setSettings(a);
    std::string err;
    if(!saveConfig(m_paths.userConfig, m_cfg, err)){
        setStatus("Impostazioni FFT non salvate: " + err);
    }
}

void MainWindow::rebuildSpectrumPanels()
{
    const unsigned n = m_meterIn;
    m_specState.resize(n);
    syncAnalyzerSources();

    // Menu della vista: tutti o un solo ingresso.
    const int prevView = m_specView->value();
    std::vector<std::string> views = {"Tutti gli ingressi"};
    for(unsigned c = 0; c < n; ++c){
        views.push_back(m_engine.inputChannelName(c));
    }
    fillChoice(m_specView, views, prevView);

    m_specArea->clear();
    m_specUi.clear();
    m_specIndex.clear();
    m_specCtx.clear();
    if(n == 0){
        m_specArea->redraw();
        return;
    }
    if(m_specView->value() > 0){
        m_specIndex.push_back(static_cast<unsigned>(m_specView->value() - 1));
    }
    else{
        for(unsigned c = 0; c < n; ++c){
            m_specIndex.push_back(c);
        }
    }

    const int count = static_cast<int>(m_specIndex.size());
    const int cols = count == 1 ? 1 : count <= 4 ? 2
                                  : count <= 9   ? 3
                                  : count <= 16  ? 4
                                                 : 6;
    const int rows = (count + cols - 1) / cols;
    const int ax = m_specArea->x() + 6, ay = m_specArea->y(), aw = m_specArea->w() - 12, ah = m_specArea->h() - 6;
    const int pw = aw / cols, ph = ah / rows;
    const bool compact = count > 4;
    m_specArea->begin();
    for(int i = 0; i < count; ++i){
        const unsigned ch = m_specIndex[static_cast<size_t>(i)];
        const int px = ax + (i % cols) * pw, py = ay + (i / cols) * ph;
        auto ctx = std::make_unique<StripCtx>(StripCtx{this, static_cast<size_t>(i)});
        void* ud = ctx.get();
        m_specCtx.push_back(std::move(ctx));
        auto* bg = new Fl_Box(px, py, pw - 6, ph - 6);
        bg->box(FL_RFLAT_BOX);
        bg->color(kCardColor);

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
        name->copy_label(m_engine.inputChannelName(ch).c_str());
        name->labelfont(FL_HELVETICA_BOLD);
        name->labelsize(13);
        name->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

        ui.view = new SpectrumView(px + 3, py + bh + 6, pw - 12, ph - bh - 15);
        ui.view->setCompact(compact);
        ui.view->setShowHold(m_specState[ch].hold);
        ui.on->value(m_specState[ch].on);
        ui.freeze->value(m_specState[ch].freeze);
        ui.hold->value(m_specState[ch].hold);

        auto toggle = [](Fl_Widget* w, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            auto* self = c->win;
            const unsigned chn = self->m_specIndex[c->index];
            auto& ui2 = self->m_specUi[c->index];
            auto& st = self->m_specState[chn];
            const bool v = static_cast<LitButton*>(w)->value() != 0;
            if(w == ui2.on){
                st.on = v;
                self->syncAnalyzerSources();
            }
            else if(w == ui2.freeze){
                st.freeze = v;
            }
            else{
                st.hold = v;
                ui2.view->setShowHold(v);
            }
        };
        ui.on->callback(toggle, ud);
        ui.freeze->callback(toggle, ud);
        ui.hold->callback(toggle, ud);
        m_specUi.push_back(ui);
    }
    m_specArea->end();
    m_specArea->redraw();
}

void MainWindow::updateSpectrum()
{
    auto& an = m_engine.analyzer();
    for(size_t i = 0; i < m_specUi.size(); ++i){
        const unsigned ch = m_specIndex[i];
        auto& ui = m_specUi[i];
        const auto& st = m_specState[ch];
        if(!st.on){
            ui.view->clearFrame();
            ui.view->setBadge("ANALISI SPENTA");
            continue;
        }
        if(st.freeze){
            ui.view->setBadge("FREEZE");
            continue;
        }
        ui.view->setBadge(m_engine.isActive() ? "" : "MOTORE FERMO");
        if(an.read(ch, m_specFrame)){
            ui.view->setFrame(m_specFrame);
        }
    }
}

// ---------------------------------------------------------------------------
// MONITOR 1-4 (Fase 5): seconda vista della schermata MIXER
// ---------------------------------------------------------------------------
namespace {
constexpr int kBusPanelW = 260;

/**
 * @brief Restituisce un livello in dB come testo.
 * @param db Livello in dB.
 * @return Un livello in dB come testo.
 */
std::string dbLabel(float db)
{
    char buf[16];
    if(db <= kFaderMinDb){
        std::snprintf(buf, sizeof buf, "-inf dB");
    }
    else{
        std::snprintf(buf, sizeof buf, "%+.1f dB", db);
    }
    return buf;
}

/**
 * @brief Nome di file sicuro per un preset.
 * @param name Nome da usare.
 * @return Nome del file.
 */
std::string presetFileName(const std::string& name)
{
    std::string out;
    for(char c : name){
        const unsigned char u = static_cast<unsigned char>(c);
        out += (std::isalnum(u) || c == '-' || c == '_' || c == ' ' || u >= 0x80) ? c : '_';
    }
    return out;
}
}  // namespace

void MainWindow::buildMonitorPane(int x, int y, int w, int h)
{
    m_monPane = new Fl_Group(x, y, w, h);
    m_monArea = new Fl_Scroll(x, y, w - kBusPanelW, h);
    m_monArea->type(Fl_Scroll::HORIZONTAL);
    m_monArea->end();

    // Pannello del bus a destra.
    const int px = x + w - kBusPanelW, pw = kBusPanelW - 10;
    auto* panel = new Fl_Group(px, y, pw, h - 6);
    panel->box(FL_RFLAT_BOX);
    panel->color(kCardColor);
    int yy = y + 6;
    m_monName = new Fl_Input(px + 8, yy, pw - 16, 28);
    m_monName->textfont(FL_HELVETICA_BOLD);
    m_monName->textsize(15);
    m_monName->color(fl_rgb_color(225, 225, 225));
    m_monName->textcolor(fl_rgb_color(15, 15, 15));
    m_monName->when(FL_WHEN_CHANGED);
    m_monName->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_mixer.monitor(self->m_monSel).name = self->m_monName->value();
        if(self->m_matrix){
            self->m_matrix->redraw();
        }
    },
                        this);
    yy += 36;
    m_monOutL = new Fl_Choice(px + 70, yy, pw - 80, 26, "Uscita L");
    m_monOutR = new Fl_Choice(px + 70, yy + 30, pw - 80, 26, "Uscita R");
    m_monOutL->labelsize(12);
    m_monOutR->labelsize(12);
    auto outCb = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& m = self->m_mixer.monitor(self->m_monSel);
        m.outLeft = self->m_monOutL->value() - 1;  // voce 0 = nessuna
        m.outRight = self->m_monOutR->value() - 1;
        self->publishMonitors();
    };
    m_monOutL->callback(outCb, this);
    m_monOutR->callback(outCb, this);
    yy += 64;
    m_monMono = new LitButton(px + 8, yy, (pw - 24) / 2, 28, "MONO", fl_rgb_color(90, 160, 240));
    m_monMono->tooltip("Mix mono: stesso segnale su L e R, pan ignorato");
    m_monMute = new LitButton(px + 16 + (pw - 24) / 2, yy, (pw - 24) / 2, 28, "MUTE", fl_rgb_color(230, 40, 40));
    auto flagCb = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& m = self->m_mixer.monitor(self->m_monSel);
        m.mono = self->m_monMono->value() != 0;
        m.mute = self->m_monMute->value() != 0;
        self->publishMonitors();
    };
    m_monMono->callback(flagCb, this);
    m_monMute->callback(flagCb, this);
    yy += 36;
    // Ritorno sui canali USB del mixer (L-8: 7 e 8), per usare i suoi mix come uscite.
    m_monReturnText = returnRoutingLabel(m_meterMixer);
    auto* ret = m_monReturnBtn = new Fl_Button(px + 8, yy, pw - 16, 28, m_monReturnText.c_str());
    ret->labelsize(12);
    ret->tooltip("MONITOR 1 -> USB 1-2, MONITOR 2 -> USB 3-4: rientrano in due canali stereo del mixer\n"
                 "(L-8: CH7 e CH8). Sul mixer li alzi nei mix monitor e li abbassi nel MASTER.");
    ret->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyReturnRouting(); }, this);
    yy += 34;
    m_monWarn = new Fl_Box(px + 6, yy, pw - 12, 48);
    m_monWarn->labelsize(12);
    m_monWarn->labelcolor(fl_rgb_color(255, 90, 70));
    m_monWarn->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    yy += 52;
    // Preset del bus (Profiles/Monitor/*.json).
    m_monPreset = new Fl_Choice(px + 8, yy, pw - 16, 26);
    m_monPreset->tooltip("Preset salvati in Profiles/Monitor");
    yy += 30;
    auto* load = new Fl_Button(px + 8, yy, (pw - 24) / 2, 26, "Carica");
    auto* save = new Fl_Button(px + 16 + (pw - 24) / 2, yy, (pw - 24) / 2, 26, "Salva preset");
    load->labelsize(12);
    save->labelsize(12);
    load->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int i = self->m_monPreset->value();
        if(i < 0 || static_cast<size_t>(i) >= self->m_monPresetFiles.size()){
            return;
        }
        std::ifstream in(self->m_monPresetFiles[static_cast<size_t>(i)], std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        std::string err;
        if(!in || !self->m_mixer.monitorFromJson(self->m_monSel, ss.str(), err)){
            self->setStatus("Preset non caricato: " + (err.empty() ? std::string("file illeggibile") : err));
            return;
        }
        self->m_mixer.fitOutputs(self->m_meterOut);
        self->rebuildMonitorStrips();
        self->publishMonitors();
        self->setStatus("Preset caricato in " + self->m_mixer.monitor(self->m_monSel).name);
    },
                   this);
    save->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const char* name = fl_input("Nome del preset:", self->m_mixer.monitor(self->m_monSel).name.c_str());
        if(!name || !*name){
            return;
        }
        const auto dir = self->m_paths.profiles / "Monitor";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        const auto file = dir / (presetFileName(name) + ".json");
        const auto tmp = dir / (presetFileName(name) + ".json.tmp");
        bool ok = false;
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out << self->m_mixer.monitorToJson(self->m_monSel);
            out.flush();
            ok = static_cast<bool>(out);
        }
        if(ok){
            std::filesystem::rename(tmp, file, ec);
        }
        if(!ok || ec){
            std::filesystem::remove(tmp, ec);
            self->setStatus("Preset non salvato in " + dir.string());
            return;
        }
        self->refreshMonitorPresets();
        self->setStatus("Preset salvato: " + file.string());
    },
                   this);
    yy += 36;
    const int fy = yy, fh = y + h - 6 - fy - 34;
    m_monFader = new L8Fader(px + 10, fy, 110, fh);
    m_monFader->tooltip("Volume generale del monitor");
    m_monFader->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_mixer.monitor(self->m_monSel).faderDb = self->m_monFader->db();
        self->publishMonitors();
    },
                         this);
    m_monMeter = new LevelMeterBank(px + 125, fy, pw - 130, fh);
    m_monMeter->setChannels({"L", "R"});
    m_monDb = new Fl_Box(px + 10, fy + fh + 4, 110, 22);
    m_monDb->labelsize(13);
    m_monDb->labelfont(FL_COURIER_BOLD);
    panel->end();
    panel->resizable(m_monFader);
    m_monPane->resizable(m_monArea);
    m_monPane->end();
}

void MainWindow::applyReturnRouting()
{
    if(!m_meterMixer || !m_meterMixer->layout || m_meterMixer->layout->returns[0].firstInput < 0 || m_meterOut < 2){
        fl_alert("Il ritorno richiede un mixer Zoom LiveTrak collegato, con i canali separati via USB\n"
                 "(L-8: uscite USB 1-2 -> canale 7, USB 3-4 -> canale 8).\n\n"
                 "Se il mixer è collegato ma non riconosciuto, scegli il modello in SETTINGS > Mixer.");
        return;
    }
    const auto& ret = m_meterMixer->layout->returns;
    const std::string a = ret[0].channel, b = ret[1].channel;
    const std::string text = "Impostare il ritorno su " + a + " e " + b + "?\n\n" +
                             "- MONITOR 1 esce su USB 1-2 e torna in " + a + ".\n"
                                                                             "- MONITOR 2 esce su USB 3-4 e torna in " +
                             b + ".\n"
                                 "- Da questi due monitor vengono tolti MASTER, " +
                             a + " e " + b + " (anello audio);\n"
                                             "  se non mandavano ancora nessun ingresso, gli altri canali partono a -6 dB.\n"
                                             "- Il Master del software e gli altri monitor lasciano le uscite USB 1-4.\n\n"
                                             "Sul mixer: scegli USB come ingresso di " +
                             a + " e " + b + ", alzali nei mix monitor (L-8: MIX A, B o C)\n"
                                             "che vuoi usare come uscite, abbassa gli altri canali in quei mix e tieni giù " +
                             a + " e " + b + "\n"
                                             "nel MASTER. I loro ingressi fisici non sono disponibili in questa modalità.";
    if(fl_choice("%s", "Annulla", "Imposta", nullptr, text.c_str()) != 1){
        return;
    }
    const unsigned n = m_mixer.applyReturnRouting(m_meterOut);
    if(n == 0){
        return;
    }
    rebuildMixerStrips();  // menu delle uscite del Master
    publishMixer();
    rebuildMonitorStrips();
    publishMonitors();
    setStatus(n == 2 ? "Ritorno impostato: MONITOR 1 -> " + a + " (USB 1-2), MONITOR 2 -> " + b +
                           " (USB 3-4). Sul mixer alzali nei mix monitor e abbassali nel MASTER."
                     : "Ritorno impostato solo su " + a + " (USB 1-2): il dispositivo offre 2 uscite.");
}

// Elenco dei mixer e delle interfacce conosciute (pulsante "Modelli..." in SETTINGS).
void MainWindow::showModelList()
{
    if(!m_modelWin){
        auto* current = Fl_Group::current();
        Fl_Group::current(nullptr);
        m_modelWin = new Fl_Double_Window(1040, 560, "Modelli conosciuti");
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
        for(const auto& p : mixerCatalog()){
            if(first || p.kind != kind){
                list->add((std::string("@b@C95") + deviceKindName(p.kind)).c_str());
            }
            first = false;
            kind = p.kind;
            const std::string ch = p.inputs ? std::to_string(p.inputs) + " in / " + std::to_string(p.outputs) + " out"
                                            : std::string("da verificare");
            list->add((std::string("@.   ") + p.name + "\t@." + ch + "\t@." + p.rates + "\t@." + p.note).c_str());
        }
        auto* close = new Fl_Button(924, 514, 100, 32, "Chiudi");
        close->callback([](Fl_Widget*, void* d) { static_cast<Fl_Window*>(d)->hide(); }, m_modelWin);
        m_modelWin->resizable(list);
        m_modelWin->end();
        Fl_Group::current(current);
    }
    m_modelWin->position(x_root() + (w() - m_modelWin->w()) / 2, y_root() + (h() - m_modelWin->h()) / 2);
    m_modelWin->show();
}

void MainWindow::selectMonitor(unsigned bus)
{
    m_monSel = std::min(bus, kMonitorBuses - 1);
    m_masterSelBtn->value(0);
    for(unsigned i = 0; i < kMonitorBuses; ++i){
        m_monSelBtn[i]->value(i == m_monSel);
    }
    m_masterPane->hide();
    m_monPane->show();
    m_mixEqBtn->activate();
    m_mixHint->label("Mandate pre-fader: il Master e i suoi fader non cambiano i monitor.");
    rebuildMonitorStrips();
    if(auto* p = m_monPane->parent()){
        p->redraw();
    }
}

void MainWindow::refreshMonitorPresets()
{
    m_monPresetFiles.clear();
    std::vector<std::string> names;
    std::error_code ec;
    const auto dir = m_paths.profiles / "Monitor";
    for(std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)){
        if(it->path().extension() != ".json"){
            continue;
        }
        m_monPresetFiles.push_back(it->path().string());
    }
    std::sort(m_monPresetFiles.begin(), m_monPresetFiles.end());
    for(const auto& f : m_monPresetFiles){
        names.push_back(std::filesystem::path(f).stem().string());
    }
    if(names.empty()){
        m_monPreset->clear();
        m_monPreset->add("(nessun preset)");
        m_monPreset->value(0);
        m_monPresetFiles.clear();
        return;
    }
    fillChoice(m_monPreset, names, 0);
}

void MainWindow::rebuildMonitorStrips()
{
    auto& bus = m_mixer.monitor(m_monSel);
    m_monArea->scroll_to(0, 0);
    m_monArea->clear();
    m_monStrips.clear();
    m_monCtx.clear();
    m_matrix = nullptr;
    const auto rows = visibleStrips();
    const int n = static_cast<int>(rows.size());
    m_monArea->type(m_matrixBtn->value() ? Fl_Scroll::VERTICAL : Fl_Scroll::HORIZONTAL);
    m_monArea->begin();
    if(m_matrixBtn->value()){
        // Su finestre basse la matrice supera l'area e m_monArea (Fl_Scroll) la fa scorrere.
        const int avail = m_monArea->h() - 34;
        const int mh = std::max(avail, RoutingMatrix::minHeight(n));
        m_matrix = new RoutingMatrix(m_monArea->x() + 10, m_monArea->y() + 4,
                                     m_monArea->w() - 20 - (mh > avail ? Fl::scrollbar_size() : 0), mh);
        m_matrix->setModel(&m_mixer);
        m_matrix->setRows(visibleStrips());
        m_matrix->setHighlight(static_cast<int>(m_monSel));
        m_matrix->tooltip("Trascina o usa la rotella per il livello, doppio clic = 0 dB / spento, clic destro = MUTE");
        m_matrix->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->publishMonitors(); }, this);
        auto* help = new Fl_Box(m_monArea->x() + 10, m_monArea->y() + 4 + mh + 2, m_monArea->w() - 20, 24,
                                "Trascina o rotella: livello  |  doppio clic: 0 dB / spento  |  clic destro: MUTE  |  Shift: fine");
        help->labelsize(12);
        help->labelcolor(fl_rgb_color(170, 170, 170));
        help->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    }
    else{
        const int sw = std::clamp(n ? (m_monArea->w() - 20) / n : kStripMaxW, kStripMinW, kStripMaxW);
        const bool overflow = n * sw + 20 > m_monArea->w();
        const int x0 = m_monArea->x() + 10, y0 = m_monArea->y() + 4;
        const int h0 = m_monArea->h() - 10 - (overflow ? Fl::scrollbar_size() + 2 : 0);
        for(int i = 0; i < n; ++i){
            const size_t g = rows[static_cast<size_t>(i)];
            const auto& sd = m_mixer.monitorSend(m_monSel, g);
            auto ctx = std::make_unique<StripCtx>(StripCtx{this, g});
            void* ud = ctx.get();
            m_monCtx.push_back(std::move(ctx));
            MonStripUi ui;
            const int sx = x0 + i * sw, inner = sw - 6;
            auto* bg = new Fl_Box(sx, y0, inner, h0);
            bg->box(FL_RFLAT_BOX);
            bg->color(kCardColor);
            auto* name = new Fl_Box(sx + 4, y0 + 6, inner - 8, 26);
            name->copy_label(m_mixer.strip(g).name.c_str());
            name->box(FL_FLAT_BOX);
            name->color(g >= m_mixer.size() ? fl_rgb_color(150, 205, 240) : fl_rgb_color(225, 225, 225));
            name->labelcolor(fl_rgb_color(15, 15, 15));
            name->labelfont(FL_HELVETICA_BOLD);
            name->labelsize(13);
            name->align(FL_ALIGN_INSIDE | FL_ALIGN_CLIP);

            ui.pan = new PanKnob(sx + inner / 2 - 26, y0 + 38, 52, 52);
            ui.pan->value(sd.pan);
            ui.pan->color(bg->color());
            ui.pan->tooltip(bus.mono ? "PAN (ignorato: monitor mono)" : "PAN (doppio clic = centro)");
            ui.pan->callback([](Fl_Widget* w, void* d) {
                auto* c = static_cast<StripCtx*>(d);
                c->win->m_mixer.monitorSend(c->win->m_monSel, c->index).pan = static_cast<float>(static_cast<PanKnob*>(w)->value());
                c->win->publishMonitors();
            },
                             ud);
            ui.solo = new LitButton(sx + 6, y0 + 96, inner - 12, 28, "SOLO", fl_rgb_color(240, 200, 40));
            ui.solo->value(sd.solo);
            ui.solo->tooltip("Solo all'interno di questo monitor");
            ui.solo->callback([](Fl_Widget* w, void* d) {
                auto* c = static_cast<StripCtx*>(d);
                c->win->m_mixer.monitorSend(c->win->m_monSel, c->index).solo = static_cast<LitButton*>(w)->value() != 0;
                c->win->publishMonitors();
            },
                              ud);
            ui.mute = new LitButton(sx + 6, y0 + 128, inner - 12, 28, "MUTE", fl_rgb_color(230, 40, 40));
            ui.mute->value(sd.mute);
            ui.mute->callback([](Fl_Widget* w, void* d) {
                auto* c = static_cast<StripCtx*>(d);
                c->win->m_mixer.monitorSend(c->win->m_monSel, c->index).mute = static_cast<LitButton*>(w)->value() != 0;
                c->win->publishMonitors();
            },
                              ud);
            const int fy = y0 + 166, fh = h0 - 166 - 30;
            const int meterW = std::max(14, inner / 7);
            ui.fader = new L8Fader(sx + 2, fy, inner - meterW - 4, fh);
            ui.fader->setDb(sd.levelDb);
            ui.fader->color(bg->color());
            ui.fader->tooltip("Mandata verso il monitor (doppio clic = 0 dB)");
            ui.fader->callback([](Fl_Widget* w, void* d) {
                auto* c = static_cast<StripCtx*>(d);
                c->win->m_mixer.monitorSend(c->win->m_monSel, c->index).levelDb = static_cast<L8Fader*>(w)->db();
                c->win->publishMonitors();
            },
                               ud);
            ui.meter = new LevelMeterBank(sx + inner - meterW - 2, fy, meterW, fh);
            ui.meter->setChannels({""});
            ui.meter->setCompact(true);
            ui.db = new Fl_Box(sx, fy + fh + 4, inner, 22);
            ui.db->labelsize(12);
            ui.db->labelfont(FL_COURIER_BOLD);
            ui.global = g;
            m_monStrips.push_back(std::move(ui));
        }
    }
    m_monArea->end();
    refreshMonitorPanel();
    publishMonitors();
    redraw();
}

void MainWindow::refreshMonitorPanel()
{
    const auto& bus = m_mixer.monitor(m_monSel);
    m_monName->value(bus.name.c_str());
    std::vector<std::string> outs = {"(nessuna)"};
    for(unsigned c = 0; c < m_meterOut; ++c){
        outs.push_back(m_engine.outputChannelName(c));
    }
    fillChoice(m_monOutL, outs, bus.outLeft + 1);
    fillChoice(m_monOutR, outs, bus.outRight + 1);
    m_monMono->value(bus.mono);
    m_monMute->value(bus.mute);
    m_monFader->setDb(bus.faderDb);
    if(m_monPresetFiles.empty()){
        refreshMonitorPresets();
    }
}

void MainWindow::publishMonitors()
{
    auto snap = m_mixer.monitorSnapshot();
    snap.rampSec = m_rampSec;
    m_engine.setMonitors(snap);
    const auto& bus = m_mixer.monitor(m_monSel);
    const bool solo = m_mixer.monitorAnySolo(m_monSel);
    for(size_t i = 0; i < m_monStrips.size(); ++i){
        auto& ui = m_monStrips[i];
        if(ui.global >= m_mixer.stripCount()){
            continue;
        }
        const auto& sd = m_mixer.monitorSend(m_monSel, ui.global);
        ui.dbText = dbLabel(sd.levelDb);
        ui.db->label(ui.dbText.c_str());
        // Mandata non udibile per il SOLO di un altro ingresso: valore attenuato.
        ui.db->labelcolor(!sd.mute && (!solo || sd.solo) ? fl_rgb_color(225, 225, 225) : fl_rgb_color(110, 110, 110));
        ui.db->redraw();
    }
    m_monDbText = dbLabel(bus.faderDb);
    m_monDb->label(m_monDbText.c_str());
    m_monDb->redraw();
    std::string warn = m_mixer.monitorLoopWarning(m_monSel);
    if(warn.empty() && bus.outLeft < 0 && bus.outRight < 0){
        warn = "Nessuna uscita: il monitor è calcolato (meter, EQ) ma non si sente.";
    }
    const auto& ms = m_mixer.master();
    const auto shared = [&](int o) { return o >= 0 && (o == ms.outLeft || o == ms.outRight); };
    if(warn.empty() && (shared(bus.outLeft) || shared(bus.outRight)) && !ms.mute){
        warn = "Attenzione: uscita condivisa con il Master (i segnali si sommano).";
    }
    if(warn != m_monWarnText){
        m_monWarnText = warn;
        m_monWarn->label(m_monWarnText.c_str());
        m_monWarn->redraw();
    }
    if(m_matrix){
        m_matrix->redraw();
    }
    for(unsigned i = 0; i < kMonitorBuses; ++i){
        m_monSelBtn[i]->copy_label(m_mixer.monitor(i).name.c_str());
        m_eqSelBtn[i]->copy_label(m_mixer.monitor(i).name.c_str());
    }
}

// ---------------------------------------------------------------------------
// Schermata EQUALIZER (Fase 5: EQ parametrico; Fase 6: anti-Larsen)
// ---------------------------------------------------------------------------
Fl_Group* MainWindow::buildEqualizer(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Equalizer)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        auto* bt = new LitButton(x + 10 + static_cast<int>(b) * 128, y + 8, 122, 30, "", fl_rgb_color(230, 120, 30));
        bt->labelsize(13);
        bt->callback([](Fl_Widget* w, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            for(unsigned i = 0; i < kMonitorBuses; ++i){
                if(self->m_eqSelBtn[i] == w){
                    self->selectEqBus(i);
                }
            }
        },
                     this);
        bt->copy_label(m_mixer.monitor(b).name.c_str());
        m_eqSelBtn[b] = bt;
    }
    int bx = x + 10 + 4 * 128 + 20;
    m_eqBypass = new LitButton(bx, y + 8, 100, 30, "BYPASS", fl_rgb_color(240, 200, 40));
    m_eqBypass->tooltip("Esclude tutto l'EQ di questa uscita");
    m_eqBypass->callback([](Fl_Widget* w, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_mixer.monitor(self->m_eqSel).eq.bypass = static_cast<LitButton*>(w)->value() != 0;
        self->publishMonitors();
        self->m_eqGraph->setEq(self->m_mixer.monitor(self->m_eqSel).eq, self->m_engine.status().sampleRate);
    },
                         this);
    bx += 110;
    auto* reset = new Fl_Button(bx, y + 8, 110, 30, "Reset EQ");
    reset->labelsize(13);
    reset->tooltip("Riporta tutte le bande ai valori iniziali (spente)");
    reset->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(fl_choice("Azzerare l'EQ di %s?", "Annulla", "Azzera", nullptr,
                     self->m_mixer.monitor(self->m_eqSel).name.c_str()) != 1){
            return;
        }
        self->m_mixer.monitor(self->m_eqSel).eq = EqSettings::defaults();
        self->refreshEqPanel();
        self->publishMonitors();
    },
                    this);
    bx += 130;
    // Anti-Larsen (Fase 6): modalità in alto, limiti e sospetti sotto il grafico.
    auto* alTitle = new Fl_Box(bx, y + 8, 118, 30, "ANTI-LARSEN");
    alTitle->labelfont(FL_HELVETICA_BOLD);
    alTitle->labelsize(13);
    alTitle->labelcolor(fl_rgb_color(255, 90, 70));
    alTitle->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    m_alMode = new Fl_Choice(bx + 124, y + 8, 130, 30);
    m_alMode->add("Spento");
    m_alMode->add("Assistito");
    m_alMode->add("Automatico");
    m_alMode->tooltip("Assistito: segnala le frequenze sospette e propone il notch.\n"
                      "Automatico: crea e approfondisce da solo i notch, entro i limiti sotto il grafico.\n"
                      "Nessun rilevamento automatico garantisce l'assenza di Larsen.");
    m_alMode->value(static_cast<int>(m_cfg.antiLarsen.mode));

    // Altezza: la tabella delle bande prende righe compatte (22-30 px) e il
    // grafico tutto il resto, così non resta schiacciato su schermi bassi.
    const int rowH = std::clamp((h - 44 - 38 - 30 - std::max(220, h * 42 / 100)) / 10, 22, 30);
    const int gy = y + 44, gh = std::max(160, h - 44 - 4 - 34 - 22 - 10 * rowH - 10);
    m_eqGraph = new EqGraph(x + 10, gy, w - 20, gh);
    m_eqGraph->tooltip("Trascina un punto: frequenza e guadagno. Rotella sul punto: Q. Doppio clic: ON/OFF.");
    m_eqGraph->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyEqFromGraph(); }, this);

    // Riga sotto il grafico: limiti, stato e fino a 4 pulsanti "applica notch".
    const int sy = gy + gh + 4;
    m_alSens = new Fl_Choice(x + 85, sy, 90, 28, "Sensibilità");
    for(const char* t : {"Bassa", "Media", "Alta"}){
        m_alSens->add(t);
    }
    m_alSens->value(m_cfg.antiLarsen.sensitivity < 0.34f ? 0 : m_cfg.antiLarsen.sensitivity > 0.66f ? 2
                                                                                                    : 1);
    m_alSens->tooltip("Alta: picchi meno marcati e più brevi vengono segnalati (più falsi allarmi)");
    m_alMaxFilters = new Fl_Choice(x + 270, sy, 50, 28, "Notch auto");
    for(unsigned k = 1; k <= kEqNotches; ++k){
        m_alMaxFilters->add(std::to_string(k).c_str());
    }
    m_alMaxFilters->value(static_cast<int>(m_cfg.antiLarsen.maxAutoFilters) - 1);
    m_alMaxFilters->tooltip("Numero massimo di notch che la modalità automatica può creare su un'uscita");
    m_alMaxCut = new Fl_Choice(x + 390, sy, 94, 28, "Att. max");
    m_alMaxCut->tooltip("Attenuazione massima dei notch automatici");
    static const int kCuts[] = {-6, -9, -12, -15, -18, -24, -30};
    int cutSel = 2;
    for(int k = 0; k < 7; ++k){
        m_alMaxCut->add((std::to_string(kCuts[k]) + " dB").c_str());
        if(static_cast<int>(m_cfg.antiLarsen.maxCutDb) == kCuts[k]){
            cutSel = k;
        }
    }
    m_alMaxCut->value(cutSel);
    for(Fl_Choice* c : {m_alSens, m_alMaxFilters, m_alMaxCut}){
        c->labelsize(12);
    }
    for(Fl_Choice* c : {m_alMode, m_alSens, m_alMaxFilters, m_alMaxCut}){
        c->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyAntiLarsenControls(); }, this);
    }
    auto* clearAuto = new Fl_Button(x + 494, sy, 100, 28, "Togli auto");
    clearAuto->labelsize(12);
    clearAuto->tooltip("Spegne i notch creati dalla modalità automatica su questa uscita");
    clearAuto->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_fbAuto[self->m_eqSel].clear(self->m_mixer.monitor(self->m_eqSel).eq);
        self->refreshEqPanel();
        self->publishMonitors();
    },
                        this);
    m_alInfo = new Fl_Box(x + 600, sy, 190, 28);
    m_alInfo->labelsize(12);
    m_alInfo->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    // Schermata ricostruita (ridimensionamento): i testi vanno riassegnati ai nuovi widget.
    m_alInfoText.clear();
    m_alInfoTip.clear();
    for(auto& t : m_alApplyText){
        t.clear();
    }
    for(unsigned k = 0; k < kSuspectButtons; ++k){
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
            const float hz = self->m_alApplyHz[c->index];
            auto& eq = self->m_mixer.monitor(self->m_eqSel).eq;
            const int band = applyFeedbackNotch(eq, hz, kSuggestedNotchCutDb, kSuggestedNotchQ, -3.0f, -30.0f);
            char t[96];
            if(band < 0){
                std::snprintf(t, sizeof t, "Nessun notch libero su %s", self->m_mixer.monitor(self->m_eqSel).name.c_str());
            }
            else{
                std::snprintf(t, sizeof t, "Notch %u a %.0f Hz, %.1f dB", band - kEqBandFirstNotch + 1, hz, eq.bands[static_cast<size_t>(band)].gainDb);
            }
            self->setStatus(t);
            self->refreshEqPanel();
            self->publishMonitors();
        },
                    ctx.get());
        m_eqCtx.push_back(std::move(ctx));
        b->hide();
        m_alApply[k] = b;
        m_alFits[k] = bxk + 230 <= x + w - 10;
    }

    // Tabella delle bande in due colonne di 10 righe.
    const int ty = sy + 34;
    const int colW = (w - 30) / 2;
    for(int col = 0; col < 2; ++col){
        const int cx = x + 10 + col * (colW + 10);
        static const char* heads[] = {"ON", "Banda", "Freq (Hz)", "Guadagno (dB)", "Q"};
        const int hx[] = {0, 64, 200, 320, 450};
        for(int k = 0; k < 5; ++k){
            auto* hb = new Fl_Box(cx + hx[k], ty, 120, 20, heads[k]);
            hb->labelsize(12);
            hb->labelfont(FL_HELVETICA_BOLD);
            hb->labelcolor(fl_rgb_color(240, 130, 30));
            hb->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        }
    }
    for(unsigned i = 0; i < kEqBands; ++i){
        const int col = i < 10 ? 0 : 1;
        const int row = static_cast<int>(i % 10);
        const int cx = x + 10 + col * (colW + 10), ry = ty + 22 + row * rowH;
        auto ctx = std::make_unique<StripCtx>(StripCtx{this, i});
        void* ud = ctx.get();
        m_eqCtx.push_back(std::move(ctx));
        auto& r = m_eqRows[i];
        const auto def = EqSettings::defaults().bands[i];
        r.on = new LitButton(cx, ry, 56, rowH - 4, "ON", def.type == EqType::Notch ? fl_rgb_color(240, 70, 60) : fl_rgb_color(90, 190, 255));
        auto* lab = new Fl_Box(cx + 64, ry, 130, rowH - 4);
        std::string name = eqTypeName(def.type);
        if(def.type == EqType::Peak){
            name += " " + std::to_string(i - kEqBandFirstPeak + 1);
        }
        if(def.type == EqType::Notch){
            name += " " + std::to_string(i - kEqBandFirstNotch + 1);
        }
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
        if(def.type == EqType::HighPass || def.type == EqType::LowPass){
            r.gain->deactivate();
        }
        for(Fl_Value_Input* v : {r.freq, r.gain, r.q}){
            v->textsize(13);
            v->when(FL_WHEN_CHANGED);
            v->tooltip("Trascina a sinistra/destra o scrivi il valore");
        }
        auto cb = [](Fl_Widget*, void* d) {
            auto* c = static_cast<StripCtx*>(d);
            auto* self = c->win;
            auto& row = self->m_eqRows[c->index];
            auto& eq = self->m_mixer.monitor(self->m_eqSel).eq;
            auto& band = eq.bands[c->index];
            band.enabled = row.on->value() != 0;
            band.freq = static_cast<float>(row.freq->value());
            band.gainDb = static_cast<float>(row.gain->value());
            band.q = static_cast<float>(row.q->value());
            sanitizeEq(eq);
            self->publishMonitors();
            self->m_eqGraph->setEq(eq, self->m_engine.status().sampleRate);
        };
        r.on->callback(cb, ud);
        r.freq->callback(cb, ud);
        r.gain->callback(cb, ud);
        r.q->callback(cb, ud);
    }
    g->resizable(m_eqGraph);
    g->end();
    return g;
}

void MainWindow::selectEqBus(unsigned bus)
{
    m_eqSel = std::min(bus, kMonitorBuses - 1);
    refreshEqPanel();
}

void MainWindow::refreshEqPanel()
{
    const auto& eq = m_mixer.monitor(m_eqSel).eq;
    for(unsigned i = 0; i < kMonitorBuses; ++i){
        m_eqSelBtn[i]->value(i == m_eqSel);
    }
    m_eqBypass->value(eq.bypass);
    for(unsigned i = 0; i < kEqBands; ++i){
        auto& r = m_eqRows[i];
        r.on->value(eq.bands[i].enabled);
        r.freq->value(eq.bands[i].freq);
        r.gain->value(eq.bands[i].gainDb);
        r.q->value(eq.bands[i].q);
    }
    m_eqGraph->setEq(eq, m_engine.status().sampleRate);
    m_eqGraph->setTitle(m_mixer.monitor(m_eqSel).name + "  (spettro dell'uscita)");
    m_eqGraph->clearFrame();
    m_eqGraph->setAutoBands(m_fbAuto[m_eqSel].ownedBands());
    refreshSuspectButtons();
    for(unsigned i = 0; i < kMonitorBuses; ++i){
        m_eqSelBtn[i]->redraw();
    }
}

void MainWindow::applyEqFromGraph()
{
    // Il grafico ha già applicato e corretto la modifica: copia nel modello e nella tabella.
    auto& eq = m_mixer.monitor(m_eqSel).eq;
    eq = m_eqGraph->eq();
    const int i = m_eqGraph->editedBand();
    if(i >= 0){
        auto& r = m_eqRows[static_cast<size_t>(i)];
        const auto& b = eq.bands[static_cast<size_t>(i)];
        r.on->value(b.enabled);
        r.freq->value(b.freq);
        r.gain->value(b.gainDb);
        r.q->value(b.q);
    }
    publishMonitors();
}

void MainWindow::applyAntiLarsenControls()
{
    auto& al = m_cfg.antiLarsen;
    al.mode = static_cast<AntiLarsenMode>(std::clamp(m_alMode->value(), 0, 2));
    static const float kSens[] = {0.15f, 0.5f, 0.85f};
    al.sensitivity = kSens[std::clamp(m_alSens->value(), 0, 2)];
    al.maxAutoFilters = static_cast<unsigned>(std::max(0, m_alMaxFilters->value()) + 1);
    static const float kCuts[] = {-6, -9, -12, -15, -18, -24, -30};
    al.maxCutDb = kCuts[std::clamp(m_alMaxCut->value(), 0, 6)];
    for(auto& d : m_fbDetect){
        d.setSensitivity(al.sensitivity);
    }
    for(auto& d : m_fbInDetect){
        d.setSensitivity(al.sensitivity);
    }
    if(al.mode == AntiLarsenMode::Off){
        for(auto& d : m_fbDetect){
            d.reset();
        }
        for(auto& d : m_fbInDetect){
            d.reset();
        }
        for(auto& s : m_fbSuspects){
            s.clear();
        }
        for(auto& s : m_fbInSuspects){
            s.clear();
        }
        for(auto& s : m_fbBusView){
            s.clear();
        }
        m_fbOutside.clear();
    }
    syncAnalyzerSources();
    std::string err;
    if(!saveConfig(m_paths.userConfig, m_cfg, err)){
        setStatus("Impostazioni anti-Larsen non salvate: " + err);
    }
    refreshSuspectButtons();
}

// Spettro attivo per un ingresso se lo chiede la schermata SPECTRUM o se
// l'anti-Larsen è acceso (rilevamento sugli ingressi).
void MainWindow::syncAnalyzerSources()
{
    const unsigned n = std::min<unsigned>(m_meterIn, kMonitorSourceBase);
    const bool al = m_cfg.antiLarsen.mode != AntiLarsenMode::Off;
    for(unsigned c = 0; c < kMonitorSourceBase; ++c){
        const bool spec = c < m_specState.size() && m_specState[c].on;
        m_engine.analyzer().setEnabled(c, c < n && (spec || al));
    }
    m_engine.analyzer().setEnabled(kMasterAnalyzerSource, m_ssWin && m_ssWin->wantsSpectrum());
}

// Thread GUI, a ogni tick: analizza lo spettro delle 4 uscite monitor e degli
// ingressi fisici.
void MainWindow::updateAntiLarsen()
{
    const auto& al = m_cfg.antiLarsen;
    if(al.mode == AntiLarsenMode::Off){
        return;
    }
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_fbStart).count();

    // 1. Ingressi fisici.
    const unsigned nIn = std::min<unsigned>(m_meterIn, kMonitorSourceBase);
    bool inputsChanged = false;
    for(unsigned c = 0; c < kMonitorSourceBase; ++c){
        if(c >= nIn){
            if(!m_fbInSuspects[c].empty()){
                m_fbInSuspects[c].clear();
                inputsChanged = true;
            }
            continue;
        }
        if(!m_engine.analyzer().read(c, m_specFrame) || m_specFrame.serial == m_fbInSerial[c]){
            continue;
        }
        m_fbInSerial[c] = m_specFrame.serial;
        m_fbInDetect[c].setSensitivity(al.sensitivity);
        m_fbInDetect[c].update(m_specFrame.avgDb.data(), static_cast<unsigned>(m_specFrame.avgDb.size()), m_specFrame.fftSize,
                               m_specFrame.sampleRate, now,
                               m_specFrame.rawDb.size() == m_specFrame.avgDb.size() ? m_specFrame.rawDb.data() : nullptr);
        auto sus = m_fbInDetect[c].suspects();
        if(!sus.empty() || !m_fbInSuspects[c].empty()){
            inputsChanged = true;
        }
        m_fbInSuspects[c] = std::move(sus);
    }
    // Quali ingressi arrivano a quali uscite (mandata non nulla e uscita assegnata).
    bool anyInput = false;
    for(const auto& v : m_fbInSuspects){
        anyInput = anyInput || !v.empty();
    }
    MonitorSnapshot snap;
    if(anyInput || inputsChanged){
        snap = m_mixer.monitorSnapshot();
    }
    auto reaches = [&](unsigned b, unsigned c) {
        const auto& o = snap.bus[b];
        return (o.outLeft >= 0 || o.outRight >= 0) && (o.gainL[c] > 0.0f || o.gainR[c] > 0.0f);
    };

    // 2. Uscite monitor: i loro sospetti più quelli degli ingressi che le raggiungono.
    bool eqChanged = false;
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        bool fresh = false;
        if(m_engine.analyzer().read(kMonitorSourceBase + b, m_specFrame) && m_specFrame.serial != m_fbSerial[b]){
            m_fbSerial[b] = m_specFrame.serial;
            m_fbDetect[b].setSensitivity(al.sensitivity);
            m_fbDetect[b].update(m_specFrame.avgDb.data(), static_cast<unsigned>(m_specFrame.avgDb.size()),
                                 m_specFrame.fftSize, m_specFrame.sampleRate, now,
                                 m_specFrame.rawDb.size() == m_specFrame.avgDb.size() ? m_specFrame.rawDb.data() : nullptr);
            m_fbSuspects[b] = m_fbDetect[b].suspects();
            fresh = true;
        }
        if(!fresh && !inputsChanged){
            continue;
        }
        auto view = m_fbSuspects[b];
        if(anyInput){
            for(unsigned c = 0; c < nIn; ++c){
                if(!m_fbInSuspects[c].empty() && reaches(b, c)){
                    view = mergeFeedbackCandidates(std::move(view), m_fbInSuspects[c]);
                }
            }
        }
        m_fbBusView[b] = std::move(view);
        auto& eq = m_mixer.monitor(b).eq;
        if(m_fbAuto[b].step(eq, m_fbBusView[b], al, now)){
            eqChanged = true;
            if(b == m_eqSel){
                refreshEqPanel();
            }
        }
        // Barra di stato: una volta per ogni nuova frequenza.
        if(!m_fbBusView[b].empty() && std::fabs(m_fbBusView[b][0].hz - m_fbAnnounced[b]) > m_fbAnnounced[b] * 0.03f){
            m_fbAnnounced[b] = m_fbBusView[b][0].hz;
            char t[128];
            std::snprintf(t, sizeof t, "%s: possibile Larsen a %.0f Hz%s", m_mixer.monitor(b).name.c_str(),
                          m_fbBusView[b][0].hz, al.mode == AntiLarsenMode::Auto ? " (notch automatico)" : "");
            setStatus(t);
        }
        else if(m_fbBusView[b].empty()){
            m_fbAnnounced[b] = 0;
        }
    }
    if(eqChanged){
        publishMonitors();
    }

    // 3. Larsen sugli ingressi che non arrivano a nessuna uscita del programma:
    // il fischio passa solo dal mixer (MASTER, mix monitor) e un notch qui non
    // cambierebbe nulla. Lo si dice chiaramente invece di tacere.
    if(inputsChanged){
        m_fbOutside.clear();
        for(unsigned c = 0; c < nIn; ++c){
            if(m_fbInSuspects[c].empty()){
                m_fbInAnnounced[c] = 0;
                continue;
            }
            bool reached = false;
            for(unsigned b = 0; b < kMonitorBuses; ++b){
                reached = reached || reaches(b, c);
            }
            if(!reached){
                m_fbOutside.push_back({c, m_fbInSuspects[c][0].hz});
            }
        }
        // Prima i canali dei microfoni, poi il MASTER (che riceve lo stesso fischio).
        auto isMaster = [&](unsigned c) { return m_engine.inputChannelName(c).find("MASTER") != std::string::npos; };
        std::stable_sort(m_fbOutside.begin(), m_fbOutside.end(),
                         [&](const OutsideLarsen& x, const OutsideLarsen& y) { return !isMaster(x.channel) && isMaster(y.channel); });
        // Un solo messaggio per frequenza nuova.
        for(const auto& o : m_fbOutside){
            if(std::fabs(o.hz - m_fbInAnnounced[o.channel]) <= m_fbInAnnounced[o.channel] * 0.03f){
                continue;
            }
            for(const auto& x : m_fbOutside){
                if(std::fabs(x.hz - o.hz) <= o.hz * 0.03f){
                    m_fbInAnnounced[x.channel] = x.hz;
                }
            }
            char t[256];
            const std::string name = m_engine.inputChannelName(o.channel);
            if(isMaster(o.channel)){
                std::snprintf(t, sizeof t,
                              "Larsen sul %s a %.0f Hz: esce dal mixer senza passare dal PC, i filtri non possono "
                              "agire. Abbassa sul mixer il canale del microfono o il MASTER.",
                              name.c_str(), o.hz);
            }
            else{
                std::snprintf(t, sizeof t,
                              "Larsen su %s a %.0f Hz: arriva alla cassa dal mixer senza passare dal PC, i filtri non "
                              "possono agire. Abbassa gain/fader di %s sul mixer o usa %s.",
                              name.c_str(), o.hz, name.c_str(), returnRoutingLabel(m_meterMixer).c_str());
            }
            setStatus(t);
            break;
        }
    }

    for(unsigned b = 0; b < kMonitorBuses; ++b){
        // Selettore dell'uscita in rosso se ci sono sospetti.
        const Fl_Color c = m_fbBusView[b].empty() ? fl_rgb_color(230, 120, 30) : fl_rgb_color(255, 40, 30);
        if(m_eqSelBtn[b]->selection_color() != c){
            m_eqSelBtn[b]->selection_color(c);
            m_eqSelBtn[b]->labelcolor(m_fbBusView[b].empty() ? FL_FOREGROUND_COLOR : fl_rgb_color(255, 90, 70));
            m_eqSelBtn[b]->redraw();
        }
    }
    if(m_pages->value() == m_screens[static_cast<size_t>(Screen::Equalizer)]){
        refreshSuspectButtons();
    }
}

void MainWindow::refreshSuspectButtons()
{
    if(!m_alInfo){
        return;
    }
    const auto& al = m_cfg.antiLarsen;
    const auto& sus = m_fbBusView[m_eqSel];
    const auto& bus = m_mixer.monitor(m_eqSel);
    const bool noOutput = bus.outLeft < 0 && bus.outRight < 0;
    std::string info, tip;
    bool warn = false;
    if(al.mode == AntiLarsenMode::Off){
        info = "Anti-Larsen spento";
    }
    else if(!sus.empty()){
        info = "Possibile Larsen (" + std::to_string(sus.size()) + "):";
        warn = true;
    }
    else if(!m_fbOutside.empty()){
        char t[96];
        std::snprintf(t, sizeof t, "%s %.0f Hz: fuori dal PC", m_engine.inputChannelName(m_fbOutside[0].channel).c_str(),
                      m_fbOutside[0].hz);
        info = t;
        tip = "Il Larsen c'è sull'ingresso, ma quel canale non arriva a nessuna uscita del programma:\n"
              "arriva alla cassa direttamente dal mixer (MASTER o mix monitor), dove i filtri del PC non agiscono.\n"
              "Abbassa gain o fader del canale sul mixer, oppure fai passare la cassa dal programma\n"
              "(MONITOR 1/2 con il pulsante " +
              returnRoutingLabel(m_meterMixer) + " e i canali tolti dal MASTER sul mixer).";
        warn = true;
    }
    else if(noOutput){
        info = "Senza uscita: EQ inattivo";
        tip = "Questa uscita non è assegnata a nessuna uscita USB: i filtri e i notch non cambiano il suono.\n"
              "Assegna l'uscita in MIXER > MONITOR o usa " +
              returnRoutingLabel(m_meterMixer) + ".";
        warn = true;
    }
    else{
        info = "Nessuna frequenza sospetta";
    }
    if(info != m_alInfoText || tip != m_alInfoTip){
        m_alInfoText = info;
        m_alInfoTip = tip;
        m_alInfo->label(m_alInfoText.c_str());
        m_alInfo->tooltip(m_alInfoTip.empty() ? nullptr : m_alInfoTip.c_str());
        m_alInfo->labelcolor(warn ? fl_rgb_color(255, 90, 70) : fl_rgb_color(170, 170, 170));
        m_alInfo->redraw();
    }
    for(unsigned k = 0; k < kSuspectButtons; ++k){
        auto* b = m_alApply[k];
        if(al.mode == AntiLarsenMode::Off || k >= sus.size() || !m_alFits[k]){
            if(b->visible()){
                b->hide();
            }
            continue;
        }
        char t[96];
        std::snprintf(t, sizeof t, "%.0f Hz  +%.0f dB  %.0f s  -> NOTCH", sus[k].hz, sus[k].prominenceDb, sus[k].ageSec);
        if(m_alApplyText[k] != t){
            m_alApplyText[k] = t;
            b->label(m_alApplyText[k].c_str());
            b->redraw();
        }
        m_alApplyHz[k] = sus[k].hz;
        if(!b->visible()){
            b->show();
        }
    }
    m_eqGraph->setSuspects(al.mode == AntiLarsenMode::Off ? std::vector<FeedbackCandidate>{} : sus);
}

void MainWindow::showScreen(Screen s)
{
    m_pages->value(m_screens[static_cast<size_t>(s)]);
    for(size_t g = 0; g < std::size(kGroups); ++g){
        const auto& group = kGroups[g];
        std::vector<std::string> names;
        int current = -1;
        for(size_t i = 0; i < group.count; ++i){
            names.emplace_back(screenName(group.pages[i]));
            if(group.pages[i] == s){
                current = static_cast<int>(i);
            }
        }
        if(current >= 0){
            m_group = g;
            m_groupPage[g] = s;
            m_groupBar->value(static_cast<int>(g));
            m_pageBar->setItems(names, current);
            return;
        }
    }
}

void MainWindow::showGroup(size_t group)
{
    if(group < m_groupPage.size()){
        showScreen(m_groupPage[group]);
    }
}

void MainWindow::setStatus(const std::string& text)
{
    m_statusHoldUntil = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    m_statusText = "  " + text;
    if(!m_status){
        return;  // schermate in costruzione: il testo appare con la barra di stato
    }
    m_status->label(m_statusText.c_str());
    m_status->redraw();
}

// ---------------------------------------------------------------------------
// Schermata EFFECTS: effetti d'insert per ingresso (violino elettrico & co.)
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Descrizione di una manopola: nome, limiti, predefinito, formato, scala, log.
 */
typedef struct KnobSpec
{
    const char* name;
    double lo, hi, def;
    const char* fmt;
    double scale;
    bool log;
    const char* tip;
} KnobSpec;
/**
 * @brief Descrizione di un modulo di effetti e delle sue manopole.
 */
typedef struct ModuleSpec
{
    const char* title;
    const char* hint;
    Fl_Color color;
    std::vector<KnobSpec> knobs;
} ModuleSpec;
/**
 * @brief Restituisce la descrizione dei moduli di effetti.
 * @return La descrizione dei moduli di effetti.
 */
const std::array<ModuleSpec, 7>& fxModuleSpecs()
{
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

/**
 * @brief Puntatori ai valori di FxSettings nell'ordine delle manopole.
 * @param f Impostazioni a cui puntare.
 * @return Puntatori ai valori, per modulo.
 */
std::array<std::vector<float*>, 7> fxValues(FxSettings& f)
{
    return {{{&f.comp.thresholdDb, &f.comp.ratio, &f.comp.attackMs, &f.comp.releaseMs, &f.comp.makeupDb},
             {&f.body.mix, &f.body.size, &f.body.resonance, &f.body.piezo},
             {&f.drive.amount, &f.drive.tone, &f.drive.mix, &f.drive.levelDb},
             {&f.tone.lowCutHz, &f.tone.warmthDb, &f.tone.presenceDb, &f.tone.airDb},
             {&f.chorus.rateHz, &f.chorus.depth, &f.chorus.mix},
             {&f.delay.timeMs, &f.delay.feedback, &f.delay.tone, &f.delay.mix},
             {&f.reverb.size, &f.reverb.damping, &f.reverb.preDelayMs, &f.reverb.mix}}};
}
/**
 * @brief Restituisce i puntatori agli interruttori dei moduli.
 * @param f Impostazioni a cui puntare.
 * @return I puntatori agli interruttori dei moduli.
 */
std::array<bool*, 7> fxSwitches(FxSettings& f)
{
    return {&f.comp.on, &f.body.on, &f.drive.on, &f.tone.on, &f.chorus.on, &f.delay.on, &f.reverb.on};
}
}  // namespace

Fl_Group* MainWindow::buildEffects(int x, int y, int w, int h)
{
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
    m_fxChannel = new Fl_Choice(bx, y + 8, chW, 30);
    m_fxChannel->tooltip("Ingresso a cui applicare gli effetti (es. il canale del violino)");
    m_fxChannel->callback([](Fl_Widget* wd, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int v = static_cast<Fl_Choice*>(wd)->value();
        if(v >= 0){
            self->m_fxSel = static_cast<unsigned>(v);
        }
        if(self->m_fxPreset){
            self->m_fxPreset->value(0);
        }
        self->m_fxPresetNote.clear();
        self->refreshFxPanel();
    },
                          this);
    bx += chW + 10;
    m_fxOn = new LitButton(bx, y + 8, 120, 30, "EFFETTI ON", fl_rgb_color(70, 200, 90));
    m_fxOn->tooltip("Accende o esclude tutta la catena di questo ingresso (confronto con il suono diretto)");
    m_fxOn->callback(cb, this);
    bx += 130;
    auto* pLbl = new Fl_Box(bx, y + 8, 50, 30, "Preset");
    pLbl->labelsize(13);
    pLbl->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    bx += 52;
    const int pW = std::clamp(w / 6, 170, 260);
    m_fxPreset = new Fl_Choice(bx, y + 8, pW, 30);
    m_fxPreset->tooltip("Scegli un suono: viene applicato subito all'ingresso");
    m_fxPreset->callback([](Fl_Widget* wd, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(self->m_fxRefreshing || self->m_fxSel >= self->m_mixer.size()){
            return;
        }
        const int i = static_cast<Fl_Choice*>(wd)->value();
        const auto& builtin = builtinFxPresets();
        FxSettings fx;
        std::string name, desc;
        if(i >= 1 && static_cast<size_t>(i) <= builtin.size()){
            fx = builtin[static_cast<size_t>(i - 1)].fx;
            name = builtin[static_cast<size_t>(i - 1)].name;
            desc = builtin[static_cast<size_t>(i - 1)].description;
        }
        else if(const auto* u = self->selectedFxUserPreset()){
            fx = u->fx;
            name = u->name;
            desc = u->description;
        }
        else{
            return;
        }
        self->m_mixer.channel(self->m_fxSel).fx = fx;
        self->m_fxPresetNote = "Preset \"" + name + "\"" + (desc.empty() ? std::string() : ": " + desc);
        self->refreshFxPanel();
        self->publishEffects();
        self->setStatus("Effetti \"" + name + "\" su " + self->m_mixer.channel(self->m_fxSel).name);
    },
                         this);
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
    },
                     this);
    bx += 128;
    auto* reset = new Fl_Button(bx, y + 8, 90, 30, "Azzera");
    reset->labelsize(12);
    reset->tooltip("Spegne tutti gli effetti di questo ingresso e riporta i valori iniziali");
    reset->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(self->m_fxSel >= self->m_mixer.size()){
            return;
        }
        if(fl_choice("Azzerare gli effetti di %s?", "Annulla", "Azzera", nullptr,
                     self->m_mixer.channel(self->m_fxSel).name.c_str()) != 1){
            return;
        }
        self->m_mixer.channel(self->m_fxSel).fx = FxSettings{};
        self->m_fxPreset->value(0);
        self->m_fxPresetNote.clear();
        self->refreshFxPanel();
        self->publishEffects();
    },
                    this);

    m_fxInfo = new Fl_Box(x + 10, y + 42, w - 20, 22);
    m_fxInfo->labelsize(12);
    m_fxInfo->labelcolor(fl_rgb_color(170, 170, 170));
    m_fxInfo->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    m_sizeLabels.push_back(m_fxInfo);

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
        bg->box(FL_RFLAT_BOX);
        bg->color(kCardColor);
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
        for(int i = 0; i < n; ++i){
            const auto& s = ks[static_cast<size_t>(i)];
            auto* k = new FxKnob(kx0 + i * kw, ky, kw, kh, s.name, s.lo, s.hi, s.def, s.fmt, s.scale, s.log);
            k->ringColor(ring);
            k->color(kCardColor);
            k->labelsize(kw < 60 ? 10 : 11);
            k->tooltip(s.tip);
            k->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readFxControls(); }, this);
            out.push_back(k);
        }
    };

    {  // 0: ingresso e uscita della catena, meter, compressione.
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
        m_fxInput = new FxKnob(px + 6, py + 36, kw, kh, "Ingresso", -12, 24, 0, "%+.1f dB");
        m_fxInput->color(kCardColor);
        m_fxInput->tooltip("Guadagno all'ingresso della catena (piezo debole: alza qui)");
        m_fxInput->callback(cb, this);
        m_fxOutput = new FxKnob(px + 6 + kw, py + 36, kw, kh, "Uscita", -24, 12, 0, "%+.1f dB");
        m_fxOutput->color(kCardColor);
        m_fxOutput->tooltip("Volume all'uscita della catena (verso Master e monitor)");
        m_fxOutput->callback(cb, this);
        m_fxMeter = new LevelMeterBank(px + pw - mw - 6, py + 36, mw, ph - 36 - 44);
        m_fxMeter->setChannels({"IN", "FX"});
        m_fxMeter->tooltip("IN = segnale diretto dello strumento, FX = dopo gli effetti");
        m_fxGr = new Fl_Box(px + 6, py + 36 + kh + 2, pw - mw - 18, 22);
        m_fxGr->labelsize(12);
        m_fxGr->labelfont(FL_COURIER_BOLD);
        m_fxGr->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        hintBox(px, py, "Ordine: compressore, corpo, drive, tono, chorus, delay, riverbero.");
    }
    const auto& specs = fxModuleSpecs();
    for(int m = 0; m < kFxModules; ++m){
        const auto& sp = specs[static_cast<size_t>(m)];
        int px, py;
        panelAt(m + 1, px, py);
        panelBox(px, py);
        auto& ui = m_fxUi[static_cast<size_t>(m)];
        ui.knobs.clear();
        const bool hasType = m == kFxBody || m == kFxDrive;
        ui.on = new LitButton(px + 6, py + 4, hasType ? pw / 2 - 8 : pw - 12, 28, sp.title, sp.color);
        ui.on->tooltip("Accende o spegne questo effetto");
        ui.on->callback([](Fl_Widget* wd, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            // Acceso un effetto con la catena esclusa: si accende anche la catena.
            if(static_cast<LitButton*>(wd)->value() && !self->m_fxOn->value()){
                self->m_fxOn->value(1);
            }
            self->readFxControls();
        },
                        this);
        ui.type = nullptr;
        if(hasType){
            ui.type = new Fl_Choice(px + pw / 2, py + 4, pw / 2 - 6, 28);
            if(m == kFxBody){
                for(unsigned k = 0; k < static_cast<unsigned>(BodyModel::Count); ++k){
                    ui.type->add(bodyModelName(static_cast<BodyModel>(k)));
                }
            }
            else{
                for(unsigned k = 0; k < static_cast<unsigned>(DriveType::Count); ++k){
                    ui.type->add(driveTypeName(static_cast<DriveType>(k)));
                }
            }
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

void MainWindow::refreshFxPresets(const std::string& select)
{
    if(!m_fxPreset){
        return;
    }
    m_fxUserPresets = FxPresetStore(m_paths.profiles / "Effetti").list();
    const auto& builtin = builtinFxPresets();
    m_fxRefreshing = true;
    m_fxPreset->clear();
    m_fxPreset->add("(scegli un suono)", 0, nullptr, nullptr, FL_MENU_DIVIDER);
    for(size_t i = 0; i < builtin.size(); ++i){
        m_fxPreset->add(menuText(builtin[i].name).c_str(), 0, nullptr, nullptr,
                        i + 1 == builtin.size() && !m_fxUserPresets.empty() ? FL_MENU_DIVIDER : 0);
    }
    int sel = 0;
    for(size_t i = 0; i < m_fxUserPresets.size(); ++i){
        // Le etichette dell'utente in fondo, dopo la riga di separazione.
        m_fxPreset->add(menuText("» " + m_fxUserPresets[i].name).c_str());
        if(!select.empty() && m_fxUserPresets[i].name == select){
            sel = static_cast<int>(builtin.size() + 1 + i);
        }
    }
    m_fxPreset->value(sel);
    m_fxRefreshing = false;
}

const FxUserPreset* MainWindow::selectedFxUserPreset() const
{
    if(!m_fxPreset){
        return nullptr;
    }
    const int i = m_fxPreset->value();
    const size_t b = builtinFxPresets().size();
    if(i <= static_cast<int>(b)){
        return nullptr;
    }
    const size_t u = static_cast<size_t>(i) - b - 1;
    return u < m_fxUserPresets.size() ? &m_fxUserPresets[u] : nullptr;
}

namespace {
/**
 * @brief Finestra per nome ed etichetta (descrizione) di un preset. true = confermata.
 * @param title Titolo della finestra.
 * @param okLabel Testo del pulsante di conferma.
 * @param name Nome, letto e aggiornato.
 * @param desc Descrizione, letta e aggiornata.
 * @return true se l'utente ha confermato, altrimenti false.
 */
bool presetDialog(const char* title, const char* okLabel, std::string& name, std::string& desc)
{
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
    while(win.shown() && result == 0){
        Fl::wait();
    }
    if(result != 1){
        return false;
    }
    name = n->value();
    desc = ds->value();
    return true;
}
}  // namespace

void MainWindow::fxPresetAction(int action)
{
    if(m_fxSel >= std::min<size_t>(m_mixer.size(), kPhysicalMaxChannels)){
        return;
    }
    const FxPresetStore store(m_paths.profiles / "Effetti");
    const FxUserPreset* cur = selectedFxUserPreset();
    std::string err;
    if(action == 0){  // nuovo
        std::string name = cur ? cur->name + " (copia)" : "Il mio violino", desc;
        while(presetDialog("Nuovo preset di effetti", "Salva", name, desc)){
            bool overwrite = false;
            if(auto old = store.find(name)){
                const int c = fl_choice("Esiste già il preset \"%s\". Sostituirlo?", "Annulla", "Sostituisci",
                                        "Cambia nome", old->name.c_str());
                if(c == 0){
                    return;
                }
                if(c == 2){
                    continue;
                }
                overwrite = true;
            }
            if(!store.save(name, desc, m_mixer.channel(m_fxSel).fx, overwrite, err)){
                fl_alert("Preset non salvato: %s", err.c_str());
                continue;
            }
            m_fxPresetNote = "Preset \"" + name + "\" salvato" + (desc.empty() ? std::string() : ": " + desc);
            refreshFxPresets(store.find(name) ? store.find(name)->name : name);
            refreshFxPanel();
            setStatus("Preset di effetti salvato: " + name);
            return;
        }
        return;
    }
    if(!cur){
        fl_alert("Scegli prima uno dei tuoi preset (quelli con ») nel menu Preset.\n"
                 "I preset pronti non si possono modificare: usa \"Salva come nuovo preset\".");
        return;
    }
    const FxUserPreset p = *cur;  // copia: la lista viene ricaricata
    if(action == 1){             // aggiorna con le impostazioni attuali
        if(fl_choice("Sostituire il preset \"%s\" con le impostazioni attuali di %s?", "Annulla", "Aggiorna",
                     nullptr, p.name.c_str(), m_mixer.channel(m_fxSel).name.c_str()) != 1){
            return;
        }
        if(!store.save(p.name, p.description, m_mixer.channel(m_fxSel).fx, true, err)){
            fl_alert("Preset non aggiornato: %s", err.c_str());
            return;
        }
        refreshFxPresets(p.name);
        setStatus("Preset aggiornato: " + p.name);
    }
    else if(action == 2){  // rinomina (anche la descrizione)
        std::string name = p.name, desc = p.description;
        if(!presetDialog("Rinomina il preset", "Rinomina", name, desc)){
            return;
        }
        if(!store.rename(p.name, name, err)){
            fl_alert("Preset non rinominato: %s", err.c_str());
            return;
        }
        if(desc != p.description){
            const auto renamed = store.find(name);
            if(!renamed || !store.save(renamed->name, desc, renamed->fx, true, err)){
                fl_alert("Descrizione non salvata: %s", err.c_str());
                return;
            }
        }
        m_fxPresetNote = "Preset \"" + name + "\"" + (desc.empty() ? std::string() : ": " + desc);
        refreshFxPresets(store.find(name) ? store.find(name)->name : name);
        refreshFxPanel();
        setStatus("Preset rinominato: " + name);
    }
    else if(action == 3){  // elimina
        if(fl_choice("Eliminare il preset \"%s\"?", "Annulla", "Elimina", nullptr, p.name.c_str()) != 1){
            return;
        }
        if(!store.remove(p.name, err)){
            fl_alert("Preset non eliminato: %s", err.c_str());
            return;
        }
        m_fxPresetNote.clear();
        refreshFxPresets();
        refreshFxPanel();
        setStatus("Preset eliminato: " + p.name);
    }
}

void MainWindow::refreshFxPanel()
{
    if(!m_fxChannel){
        return;
    }
    m_fxRefreshing = true;
    const size_t n = std::min<size_t>(m_mixer.size(), kPhysicalMaxChannels);
    std::vector<std::string> names;
    for(size_t i = 0; i < n; ++i){
        const auto& c = m_mixer.channel(i);
        std::string t = c.name;
        if(!c.label.empty()){
            t += " - " + c.label;
        }
        if(c.fx.enabled){
            t += "  [FX]";
        }
        names.push_back(t);
    }
    if(names.empty()){
        m_fxChannel->clear();
        m_fxChannel->add("(nessun ingresso)");
        m_fxChannel->value(0);
    }
    else{
        if(m_fxSel == kNoFxSel){
            // Primo ingresso con effetti; altrimenti il primo strumento (non i MASTER L/R del mixer).
            m_fxSel = 0;
            for(size_t i = n; i-- > 0;){
                if(m_mixer.channel(i).name.rfind("MASTER", 0) != 0){
                    m_fxSel = static_cast<unsigned>(i);
                }
            }
            for(size_t i = n; i-- > 0;){
                if(m_mixer.channel(i).fx.enabled){
                    m_fxSel = static_cast<unsigned>(i);
                }
            }
        }
        m_fxSel = std::min<unsigned>(m_fxSel, static_cast<unsigned>(names.size() - 1));
        fillChoice(m_fxChannel, names, static_cast<int>(m_fxSel));
    }
    if(n == 0){
        m_fxSel = kNoFxSel;
    }
    FxSettings fx = m_fxSel < n ? m_mixer.channel(m_fxSel).fx : FxSettings{};
    m_fxOn->value(fx.enabled);
    m_fxInput->value(fx.inputDb);
    m_fxOutput->value(fx.outputDb);
    const auto vals = fxValues(fx);
    const auto sw = fxSwitches(fx);
    for(size_t m = 0; m < m_fxUi.size(); ++m){
        auto& ui = m_fxUi[m];
        if(!ui.on){
            continue;
        }
        ui.on->value(*sw[m]);
        for(size_t k = 0; k < ui.knobs.size() && k < vals[m].size(); ++k){
            ui.knobs[k]->value(*vals[m][k]);
        }
    }
    if(m_fxUi[kFxBody].type){
        m_fxUi[kFxBody].type->value(static_cast<int>(fx.body.model));
    }
    if(m_fxUi[kFxDrive].type){
        m_fxUi[kFxDrive].type->value(static_cast<int>(fx.drive.type));
    }
    m_fxInfoText = n == 0                    ? "Nessun ingresso disponibile: avvia il motore audio (SETTINGS)."
                   : !m_fxPresetNote.empty() ? m_mixer.channel(m_fxSel).name + " - " + m_fxPresetNote
                                             : "Effetti su " + m_mixer.channel(m_fxSel).name +
                                                   ": vanno al Master e ai monitor. Registrazione, SPECTRUM e anti-Larsen usano il segnale diretto.";
    m_fxInfo->label(m_fxInfoText.c_str());
    m_fxRefreshing = false;
    if(auto* p = m_fxChannel->parent()){
        p->redraw();
    }
}

void MainWindow::readFxControls()
{
    if(m_fxRefreshing || m_fxSel >= std::min<size_t>(m_mixer.size(), kPhysicalMaxChannels)){
        return;
    }
    FxSettings& fx = m_mixer.channel(m_fxSel).fx;
    const bool wasOn = fx.enabled;
    fx.enabled = m_fxOn->value() != 0;
    fx.inputDb = static_cast<float>(m_fxInput->value());
    fx.outputDb = static_cast<float>(m_fxOutput->value());
    const auto vals = fxValues(fx);
    const auto sw = fxSwitches(fx);
    for(size_t m = 0; m < m_fxUi.size(); ++m){
        auto& ui = m_fxUi[m];
        *sw[m] = ui.on->value() != 0;
        for(size_t k = 0; k < ui.knobs.size() && k < vals[m].size(); ++k){
            *vals[m][k] = static_cast<float>(ui.knobs[k]->value());
        }
    }
    if(const int t = m_fxUi[kFxBody].type->value(); t >= 0){
        fx.body.model = static_cast<BodyModel>(t);
    }
    if(const int t = m_fxUi[kFxDrive].type->value(); t >= 0){
        fx.drive.type = static_cast<DriveType>(t);
    }
    sanitizeFx(fx);
    if(wasOn != fx.enabled){
        refreshFxPanel();  // [FX] nel menu degli ingressi
    }
    publishEffects();
}

void MainWindow::publishEffects()
{
    m_engine.setEffects(m_mixer.fxSnapshot());
}

void MainWindow::updateEffects()
{
    if(!m_fxMeter){
        return;
    }
    const bool visible = m_pages->value() == m_screens[static_cast<size_t>(Screen::Effects)];
    if(!visible){
        return;
    }
    const float dt = static_cast<float>(kTimerSec);
    // IN arriva dalla lettura comune degli ingressi (onTimer); OUT da qui.
    if(m_fxSel < m_mixer.size() && m_mixer.channel(m_fxSel).fx.enabled){
        const auto m = m_engine.readFxMeter(m_fxSel);
        m_fxMeter->update(1, m.peak, m.rms, m.clip, dt);
    }
    else{
        m_fxMeter->update(1, 0, 0, false, dt);
    }
    m_fxMeter->redraw();
    const float gr = m_fxSel < kPhysicalMaxChannels ? m_engine.fxGainReduction(m_fxSel) : 0.0f;
    m_fxGrShown = std::min(gr, m_fxGrShown + 20.0f * dt);  // risale lentamente per essere leggibile
    char buf[48];
    const bool compOn = m_fxSel < m_mixer.size() && m_mixer.channel(m_fxSel).fx.enabled && m_mixer.channel(m_fxSel).fx.comp.on;
    if(compOn){
        std::snprintf(buf, sizeof buf, "Compr. %5.1f dB", m_fxGrShown);
    }
    else{
        std::snprintf(buf, sizeof buf, "Compr. spento");
    }
    if(m_fxGrText != buf){
        m_fxGrText = buf;
        m_fxGr->label(m_fxGrText.c_str());
        m_fxGr->redraw();
    }
}

// ---------------------------------------------------------------------------
// Schermata RECORDING (Fase 7)
// ---------------------------------------------------------------------------
namespace {
constexpr SampleFormat kRecFormats[] = {SampleFormat::Pcm16, SampleFormat::Pcm24, SampleFormat::Pcm32,
                                        SampleFormat::Float32};

/**
 * @brief Restituisce una durata nel formato ore:minuti:secondi.
 * @param sec Durata in secondi.
 * @return Una durata nel formato ore:minuti:secondi.
 */
std::string hms(double sec)
{
    const auto t = static_cast<long long>(std::max(0.0, sec));
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02lld:%02lld:%02lld", t / 3600, (t / 60) % 60, t % 60);
    return buf;
}

/**
 * @brief Restituisce una dimensione in MB o GB.
 * @param bytes Dimensione in byte.
 * @return Una dimensione in MB o GB.
 */
std::string sizeText(double bytes)
{
    char buf[32];
    if(bytes >= 1e9){
        std::snprintf(buf, sizeof buf, "%.1f GB", bytes / 1e9);
    }
    else{
        std::snprintf(buf, sizeof buf, "%.0f MB", bytes / 1e6);
    }
    return buf;
}

/**
 * @brief Copia un file se esiste; errori raccolti in 'warn'.
 * @param from Percorso di origine.
 * @param to Percorso di destinazione.
 * @param warn Messaggi sugli errori di copia.
 */
void copyIfExists(const std::filesystem::path& from, const std::filesystem::path& to, std::string& warn)
{
    std::error_code ec;
    if(!std::filesystem::exists(from, ec)){
        return;
    }
    std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing, ec);
    if(ec){
        warn += " " + from.filename().string() + " non copiato (" + ec.message() + ").";
    }
}
}  // namespace

Fl_Group* MainWindow::buildRecording(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Recording)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    if(m_recRoot.empty()){
        m_recRoot = m_paths.recordings;  // poi la cartella scelta dall'utente
    }

    const int lx = x + 30;
    // Colonna sinistra disegnata in FLUID (ui/ZoomL8Panels.fl).
    const int panelH = std::max(620, h - 10);             // altezza finale, vedi SETTINGS
    auto* ui = new RecordingPanelUI(lx, y, 600, panelH);  // si aggiunge da solo a g
    m_recBtn = ui->m_recBtn;
    m_recPause = ui->m_recPause;
    m_recStop = ui->m_recStop;
    m_recTime = ui->m_recTime;
    m_recName = ui->m_recName;
    m_recFolder = ui->m_recFolder;
    m_recFolderBtn = ui->m_recFolderBtn;
    m_recFormat = ui->m_recFormat;
    m_recInputs = ui->m_recInputs;
    m_recMaster = ui->m_recMaster;
    m_recMonitors = ui->m_recMonitors;
    m_recBacking = ui->m_recBacking;
    m_recClick = ui->m_recClick;
    m_recInfoBox = ui->m_recInfoBox;
    m_recInfoBox->size(600, y + panelH - m_recInfoBox->y());
    ui->init_sizes();
    m_recBtn->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(self->m_recording){
            self->m_recBtn->value(1);  // già in corso: si ferma con STOP
        }
        else{
            self->startRecording();
        }
    },
                       this);
    m_recPause->callback([](Fl_Widget* wd, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(!self->m_recording){
            static_cast<LitButton*>(wd)->value(0);
            return;
        }
        if(self->m_overdubbing){
            static_cast<LitButton*>(wd)->value(0);
            self->setStatus("In sovraincisione non c'è la pausa: premi STOP e riparti dal punto che vuoi");
            return;
        }
        if(self->m_metroRec){
            static_cast<LitButton*>(wd)->value(0);
            self->setStatus("Con il metronomo non c'è la pausa: la registrazione andrebbe fuori tempo");
            return;
        }
        self->m_engine.recorder().setPaused(static_cast<LitButton*>(wd)->value() != 0);
    },
                         this);
    m_recStop->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(self->m_recording){
            self->stopRecording();
        }
        else{
            self->m_engine.takes().pause();
        }
    },
                        this);
    m_recName->value(defaultSessionName().c_str());
    ui->m_newName->callback([](Fl_Widget*, void* d) {
        static_cast<MainWindow*>(d)->m_recName->value(defaultSessionName().c_str());
    },
                            this);
    m_recFolderBtn->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        Fl_Native_File_Chooser fc;
        fc.title("Cartella delle registrazioni");
        fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
        fc.directory(self->m_recRoot.string().c_str());
        if(fc.show() != 0 || !fc.filename() || !*fc.filename()){
            return;
        }
        self->m_recRoot = std::filesystem::path(fc.filename());
        self->m_cfg.paths.recordings = self->m_recRoot.string();
        std::string err;
        if(!saveConfig(self->m_paths.userConfig, self->m_cfg, err)){
            self->setStatus("Cartella non salvata: " + err);
        }
        self->m_recFreeKnown = false;
        self->m_recSpaceAt = {};
        self->refreshRecordingControls();
    },
                             this);
    m_recFormat->value(0);
    for(size_t i = 0; i < std::size(kRecFormats); ++i){
        if(kRecFormats[i] == m_cfg.recording.format){
            m_recFormat->value(static_cast<int>(i));
        }
    }
    m_recInputs->value(m_cfg.recording.inputs);
    m_recMaster->value(m_cfg.recording.master);
    m_recMonitors->value(m_cfg.recording.monitors);
    m_recBacking->value(m_cfg.recording.backing);
    m_recClick->value(m_cfg.recording.click);
    auto saveRec = [](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& r = self->m_cfg.recording;
        r.format = kRecFormats[std::clamp(self->m_recFormat->value(), 0, 3)];
        r.inputs = self->m_recInputs->value() != 0;
        r.master = self->m_recMaster->value() != 0;
        r.monitors = self->m_recMonitors->value() != 0;
        r.backing = self->m_recBacking->value() != 0;
        r.click = self->m_recClick->value() != 0;
        std::string err;
        if(!saveConfig(self->m_paths.userConfig, self->m_cfg, err)){
            self->setStatus("Impostazioni non salvate: " + err);
        }
        self->refreshRecordingControls();
    };
    for(Fl_Widget* wd : std::initializer_list<Fl_Widget*>{m_recFormat, m_recInputs, m_recMaster, m_recMonitors, m_recBacking, m_recClick}){
        wd->callback(saveRec, this);
    }

    const int mx = lx + 640, mw = std::max(200, w - (mx - x) - 30);
    const int meterH = h < 560 ? 76 : std::clamp(h / 4, 110, 260);  // finestra bassa: più posto alle tracce
    sectionTitle(mx, y + 12, mw, "LIVELLI (INGRESSI E MIX MASTER)");
    m_recMeters = new LevelMeterBank(mx, y + 42, mw, meterH);
    buildReview(mx, y + 48 + meterH, mw, h - 54 - meterH);
    g->resizable(m_rvLine);
    g->end();
    refreshRecordingControls();
    return g;
}

std::vector<RecordSource> MainWindow::recordingSources() const
{
    std::vector<RecordSource> v;
    const auto& r = m_cfg.recording;
    if(r.inputs){
        const unsigned n = m_engine.inputChannels();
        for(unsigned c = 0; c < n; ++c){
            // Nome dato dall'utente nel MIXER, altrimenti quello del dispositivo.
            std::string name = c < m_mixer.size() && !m_mixer.channel(c).name.empty() ? m_mixer.channel(c).name
                                                                                      : m_engine.inputChannelName(c);
            v.push_back({TapKind::Input, c, 1, name});
        }
    }
    if(r.master){
        v.push_back({TapKind::Master, 0, 2, "Mix Master"});
    }
    if(r.monitors){
        for(unsigned b = 0; b < kMonitorBuses; ++b){
            v.push_back({TapKind::Monitor, b, 2, m_mixer.monitor(b).name});
        }
    }
    if(r.backing){
        // Solo i lettori con file caricati: tracce già sincronizzate con gli ingressi.
        auto& bp = m_engine.backing();
        if(!bp.tracks().empty()){
            v.push_back({TapKind::Virtual, kVirtBackingL, 2, "Base " + bp.tracks().front().name});
        }
        for(const auto& t : m_engine.multitrack().tracks()){
            v.push_back({TapKind::Virtual, kVirtMultiFirst + t.firstChannel, t.channels, "Traccia " + t.name});
        }
    }
    if(r.click && m_cfg.click.enabled){
        v.push_back({TapKind::Virtual, kVirtClick, 1, "Click"});
    }
    return v;
}

void MainWindow::startRecording()
{
    m_recBtn->value(0);
    if(m_recording){
        return;
    }
    if(!m_takeDir.empty() && m_rvOverdub->value()){
        startOverdub();
        return;
    }
    if(!m_engine.isActive()){
        setStatus("Registrazione non avviata: il motore audio è fermo (SETTINGS > Avvia)");
        return;
    }
    const auto sources = recordingSources();
    if(sources.empty()){
        setStatus("Registrazione non avviata: nessuna traccia scelta");
        return;
    }
    // REC non si ferma a fare domande (dal vivo si passa al brano dopo): la
    // registrazione in esame viene salvata da sola. Se non riesce resta in "Da salvare".
    std::string warn;
    if(!m_takeDir.empty()){
        std::string e;
        if(!saveTake(false, e)){
            warn += " la registrazione precedente resta da salvare (" + e + ").";
        }
        closeTake();
    }
    std::string name = sanitizeSessionName(m_recName->value());
    if(name.empty()){
        name = defaultSessionName();
    }
    std::string err;
    std::filesystem::path dir;
    if(!createSessionFolders(m_recRoot / kPendingFolder, name, dir, err)){
        setStatus("Registrazione non avviata: " + err);
        return;
    }
    // Configurazione e preset correnti salvati con la sessione.
    copyIfExists(m_paths.userConfig, dir / "Configurazione" / "user.json", warn);
    if(m_mixer.size() > 0){
        // Stato in uso del mixer (anche se non ancora salvato).
        std::ofstream mj(dir / "Configurazione" / "mixer.json", std::ios::binary | std::ios::trunc);
        mj << m_mixer.toJson();
        if(!mj){
            warn += " mixer.json non copiato.";
        }
    }
    {
        std::error_code ec;
        const auto presets = m_paths.profiles / "Monitor";
        if(std::filesystem::is_directory(presets, ec)){
            std::filesystem::create_directories(dir / "Preset" / "Monitor", ec);
            for(std::filesystem::directory_iterator it(presets, ec), end; !ec && it != end; it.increment(ec)){
                if(it->path().extension() == ".json"){
                    copyIfExists(it->path(), dir / "Preset" / "Monitor" / it->path().filename(), warn);
                }
            }
        }
    }

    const auto st = m_engine.status();
    const auto fmt = m_cfg.recording.format;
    const bool metro = m_metroOn;
    RecordOptions opt;
    if(metro){
        // Il file comincia quando chi suona sente il primo battito: le sovraincisioni restano a tempo.
        opt.followTransport = true;
        opt.skipFrames = static_cast<uint64_t>(std::llround(roundTripMs() * st.sampleRate / 1000.0));
        m_metroFirst = 0.0;
        applyMetronome();
    }
    if(!m_engine.recorder().start(dir / "Audio", sources, st.sampleRate, fmt, err, opt)){
        setStatus("Registrazione non avviata: " + err);
        return;
    }
    m_recording = true;
    m_recSessionDir = dir;
    m_recInfo = SessionInfo{};
    m_recInfo.name = dir.filename().string();
    m_recInfo.started = localTimeIso();
    m_recInfo.sampleRate = st.sampleRate;
    m_recInfo.format = fmt;
    m_recInfo.sources = sources;
    m_recInfo.takes.assign(sources.size(), TrackTake{});
    chooseListenedTracks(m_recInfo);
    m_recInfo.device = st.api + " | " + st.inputDevice;
    m_metroRec = metro;
    if(metro){
        m_recInfo.metroBpm = m_cfg.review.metronome.bpm;
        m_recInfo.metroBeats = m_cfg.review.metronome.beatsPerBar;
    }
    for(const auto& f : m_engine.recorder().files()){
        m_recInfo.files.push_back((std::filesystem::path("Audio") / f.filename()).generic_string());
    }
    if(!writeSessionInfo(dir, m_recInfo, err)){
        warn += " " + err;
    }
    m_recBtn->value(1);
    m_recPause->value(0);
    m_rvLine->setMessage("Registrazione in corso. Dopo lo STOP qui compaiono le tracce da riascoltare.");
    refreshRecordingControls();
    if(metro){
        m_engine.startTransport(0, countInFrames(st.sampleRate), false);
    }
    setStatus("Registrazione in corso: " + std::to_string(sources.size()) + " tracce in " + dir.string() +
              (warn.empty() ? "" : "  | Attenzione:" + warn));
}

void MainWindow::stopRecording(const char* reason)
{
    if(!m_recording){
        return;
    }
    const auto st = m_engine.recorder().stop();
    const bool overdub = m_overdubbing;
    m_engine.takes().pause();
    m_engine.stopTransport();
    const bool metro = m_metroRec;
    m_metroRec = false;
    m_recording = false;
    completeRecordingInfo(st);
    m_rvLine->setRecordFrom(-1.0);
    std::string err;
    m_recBtn->value(0);
    m_recPause->value(0);
    if(metro && st.frames == 0 && st.state != Recorder::State::Error && discardPendingSession(m_recSessionDir, err)){
        refreshRecordingControls();
        setStatus("Registrazione annullata durante il conteggio");
        return;  // nessun file vuoto da salvare
    }
    const bool infoOk = writeSessionInfo(m_recSessionDir, m_recInfo, err);
    const double rate = std::max(1u, st.sampleRate);
    std::string msg;
    if(st.state == Recorder::State::Error){
        msg = (overdub ? "Sovraincisione interrotta: " : "Registrazione interrotta: ") + st.error;
    }
    else{
        msg = overdub ? "Sovraincisione aggiunta" : "Registrazione fermata: riascoltala, poi premi SALVA";
    }
    msg += " (" + hms(static_cast<double>(st.frames) / rate) + ", " + std::to_string(st.tracks) + " file) in " +
           m_recSessionDir.string();
    if(st.droppedFrames){
        msg += "  | ATTENZIONE: " + std::to_string(st.droppedFrames) + " campioni persi (disco troppo lento)";
        if(overdub){
            msg += ": la traccia può essere fuori tempo, conviene rifarla";
        }
    }
    if(!infoOk){
        msg += "  | " + err;
    }
    // Nel riascolto: dall'inizio, o dal punto in cui è partita la sovraincisione.
    if(!overdub){
        m_recName->value(m_recSessionDir.filename().string().c_str());  // il nome con cui verrà salvata
    }
    if(overdub && st.frames == 0){
        // Fermata prima di cominciare: niente file vuoti nella sessione.
        m_engine.takes().unload();
        std::string e;
        removeLastTake(m_recSessionDir, m_recInfo, e);
        msg = "Sovraincisione annullata: fermata prima dell'inizio";
    }
    openTake(m_recSessionDir, overdub ? m_takePending : true, overdub ? static_cast<double>(m_odStart) / rate : 0.0);
    refreshRecordingControls();
    if(reason){
        msg = std::string(reason) + " " + msg;
    }
    setStatus(msg);
    if(st.state == Recorder::State::Error){
        fl_alert("%s", msg.c_str());
    }
}

void MainWindow::refreshRecordingControls()
{
    m_recFolderText = m_recRoot.string();
    m_recFolder->label(m_recFolderText.c_str());
    for(Fl_Widget* wd : std::initializer_list<Fl_Widget*>{m_recName, m_recFolderBtn, m_recFormat, m_recInputs, m_recMaster, m_recMonitors,
                                                          m_recBacking, m_recClick}){
        if(m_recording){
            wd->deactivate();
        }
        else{
            wd->activate();
        }
    }
    if(!m_recording && m_takePending){
        m_recFolderBtn->deactivate();  // la registrazione in esame sta nella cartella attuale: prima SALVA o SCARTA
    }
    refreshTakeControls();
    redraw();
}

// Thread GUI, a ogni tick.
void MainWindow::updateRecording()
{
    auto& rec = m_engine.recorder();
    const auto st = rec.status();
    if(m_recording && st.state == Recorder::State::Error){
        stopRecording();  // errore di scrittura: chiude i file validi fin qui e avvisa
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    if(now >= m_recSpaceAt){
        m_recSpaceAt = now + std::chrono::seconds(1);
        // La cartella potrebbe non esistere ancora: si misura il primo genitore esistente.
        std::error_code ec;
        auto p = m_recRoot;
        while(!p.empty() && !std::filesystem::exists(p, ec) && p.has_parent_path() && p.parent_path() != p){
            p = p.parent_path();
        }
        const auto sp = std::filesystem::space(p.empty() ? std::filesystem::path(".") : p, ec);
        m_recFreeKnown = !ec;
        m_recFreeBytes = ec ? 0 : sp.available;
    }
    // Il tempo serve anche a LIVE, al telefono e al secondo monitor: sempre aggiornato.
    const double secs = st.sampleRate ? static_cast<double>(st.frames) / st.sampleRate : 0.0;
    const std::string t = hms(m_recording ? secs : 0.0);
    if(t != m_recTimeText){
        m_recTimeText = t;
        m_recTime->label(m_recTimeText.c_str());
        m_recTime->redraw();
    }
    if(m_pages->value() != m_screens[static_cast<size_t>(Screen::Recording)]){
        return;
    }
    updateTake();

    // REC lampeggia in pausa.
    if(m_recording && st.state == Recorder::State::Paused){
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        m_recBtn->showState((ms / 500) % 2 == 0);
    }
    else{
        m_recBtn->showState(m_recording);
    }

    // Riepilogo: tracce, occupazione, autonomia del disco.
    auto sources = m_recording ? m_recInfo.sources : recordingSources();
    if(m_overdubbing){
        sources.erase(sources.begin(), sources.end() - static_cast<std::ptrdiff_t>(std::min<size_t>(st.tracks, sources.size())));
    }
    unsigned channels = 0;
    for(const auto& s : sources){
        channels += s.channels;
    }
    const unsigned rate = m_engine.isActive() ? m_engine.status().sampleRate : m_cfg.audio.sampleRate;
    const auto format = m_recording ? m_recInfo.format : m_cfg.recording.format;
    const double bytesPerSec = static_cast<double>(channels) * rate * sampleFormatBits(format) / 8.0;
    std::string text;
    text += "Stato        : ";
    text += !m_recording                          ? (m_engine.isActive() ? "pronto" : "motore audio fermo")
            : st.state == Recorder::State::Paused ? "IN PAUSA"
            : m_overdubbing                       ? "IN SOVRAINCISIONE"
                                                  : "IN REGISTRAZIONE";
    text += "\nTracce       : " + std::to_string(sources.size()) + " file, " + std::to_string(channels) + " canali";
    char buf[160];
    std::snprintf(buf, sizeof buf, "\nOccupazione  : %.1f MB al minuto (%u Hz)", bytesPerSec * 60.0 / 1e6, rate);
    text += buf;
    if(m_recFreeKnown){
        text += "\nSpazio libero: " + sizeText(static_cast<double>(m_recFreeBytes));
        if(bytesPerSec > 0){
            text += "  (circa " + hms(static_cast<double>(m_recFreeBytes) / bytesPerSec) + " di registrazione)";
        }
        if(m_recFreeBytes < 2e9){
            text += "\n               ATTENZIONE: meno di 2 GB liberi";
        }
    }
    else{
        text += "\nSpazio libero: non disponibile";
    }
    if(m_recording){
        text += "\nScritti      : " + sizeText(static_cast<double>(st.bytesWritten));
        text += "\nCampioni persi: " + std::to_string(st.droppedFrames) +
                (st.droppedFrames ? "  (disco troppo lento: tracce comunque allineate)" : "");
        text += "\nSessione     : " + m_recSessionDir.string();
    }
    else{
        text += "\nLe tracce partono, vanno in pausa e si fermano sullo stesso campione.";
        text += "\nOgni sessione: Audio/ (WAV), Preset/, Configurazione/, InfoSessione.json";
    }
    if(text != m_recInfoText){
        m_recInfoText = text;
        m_recInfoBox->label(m_recInfoText.c_str());
        m_recInfoBox->redraw();
    }
    m_recMeters->redraw();
}

// ---------------------------------------------------------------------------
// RECORDING: riascolto e sovraincisione
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Converte i dB del riascolto in guadagno.
 * @param db Livello in dB; il minimo della corsia (-40) è muto.
 * @return Guadagno lineare.
 */
float reviewGain(float db)
{
    return db <= -40.0f ? 0.0f : std::pow(10.0f, db / 20.0f);
}

/**
 * @brief Restituisce una posizione nel formato minuti:secondi.decimi.
 * @param sec Tempo in secondi.
 * @return Testo del tempo.
 */
std::string takeTime(double sec)
{
    const auto tenths = static_cast<long long>(std::max(0.0, sec) * 10.0 + 1e-6);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02lld:%02lld.%lld", tenths / 600, tenths / 10 % 60, tenths % 10);
    return buf;
}
}  // namespace

// Interfaccia costruita solo via codice (nessun .fl): larghezze e linea del tempo
// dipendono dalla finestra, dal numero di tracce e dagli ingressi del mixer.
void MainWindow::buildReview(int x, int y, int w, int h)
{
    const bool narrow = w < 560;
    m_sizeLabels.push_back(sectionTitle(x, y, w, narrow ? "RIASCOLTO" : "RIASCOLTO E SOVRAINCISIONE"));
    m_rvInfo = new Fl_Box(x, y + 24, w, 18);
    m_rvInfo->labelsize(12);
    m_rvInfo->labelcolor(fl_rgb_color(185, 185, 185));
    m_rvInfo->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);

    // Dal basso: cartella, sovraincisione, uscita, trasporto; il resto è la linea del tempo.
    const int ySave = y + h - 32, yOver = ySave - 46, yMetro = yOver - 34, yOut = yMetro - 32, yPlay = yOut - 56;
    m_rvLine = new TakeTimeline(x, y + 46, w, std::max(60, yPlay - 6 - (y + 46)));
    m_rvLine->tooltip("Clic o trascinamento sul tempo: sposta la testina. Ctrl+rotella: zoom. Maiusc+rotella: scorre il tempo. "
                      "Rotella: scorre le tracce. A sinistra: ascolto e volume (doppio clic = 0 dB); X = elimina quella sovraincisione.");
    m_rvLine->m_onSeek = [this](double sec) {
        if(!m_recording){
            m_engine.takes().seek(sec);
        }
    };
    m_rvLine->m_onListen = [this](size_t lane, bool on) {
        if(lane < m_takeInfo.takes.size()){
            m_takeInfo.takes[lane].listen = on;
            applyTakeMix();
            storeTakeMix();
        }
    };
    m_rvLine->m_onGain = [this](size_t lane, float db, bool done) {
        if(lane < m_takeInfo.takes.size()){
            m_takeInfo.takes[lane].gainDb = db;
            applyTakeMix();
            if(done){
                storeTakeMix();
            }
        }
    };
    m_rvLine->m_onRemove = [this](size_t lane) { removeTakeLane(lane); };

    // Trasporto.
    const int bs = narrow ? 30 : 44, pw = narrow ? 84 : 120;
    m_rvStart = new Fl_Button(x, yPlay, bs, 36, "@|<");
    m_rvStart->tooltip("Torna all'inizio");
    m_rvStart->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(!self->m_recording){
            self->m_engine.takes().seekFrame(0);
        }
    },
                        this);
    m_rvPlay = new LitButton(x + bs + 4, yPlay, pw, 36, "@>  PLAY", fl_rgb_color(70, 190, 90));
    m_rvPlay->tooltip("Riascolta dal punto della testina / pausa");
    m_rvPlay->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& tp = self->m_engine.takes();
        if(self->m_recording){
            return;  // in sovraincisione si ferma con STOP
        }
        if(tp.playing()){
            tp.pause();
        }
        else if(!self->m_engine.isActive()){
            self->setStatus("Riascolto non avviato: il motore audio è fermo (SETTINGS > Avvia)");
        }
        else if(self->m_engine.outputChannels() == 0){
            self->setStatus("Riascolto non avviato: il dispositivo scelto non ha uscite (SETTINGS)");
        }
        else{
            tp.play();
        }
    },
                       this);
    const int zw = narrow ? 24 : 34, zAll = narrow ? 50 : 64;
    const int zx = x + w - 2 * (zw + 2) - zAll;
    const int tx = x + bs + pw + 8;
    m_rvTime = new Fl_Box(tx, yPlay, std::max(40, zx - 6 - tx), 36);
    m_rvTime->box(FL_FLAT_BOX);
    m_rvTime->color(fl_rgb_color(18, 18, 20));
    m_rvTime->labelfont(FL_COURIER_BOLD);
    m_rvTime->labelsize(narrow ? 13 : 17);
    m_rvTime->labelcolor(fl_rgb_color(235, 235, 235));
    m_rvTime->align(FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    auto* out = new Fl_Button(zx, yPlay, zw, 36, "-");
    out->tooltip("Zoom indietro");
    out->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->m_rvLine->zoom(2.0); }, this);
    auto* in = new Fl_Button(zx + zw + 2, yPlay, zw, 36, "+");
    in->tooltip("Zoom avanti");
    in->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->m_rvLine->zoom(0.5); }, this);
    auto* all = new Fl_Button(zx + 2 * (zw + 2), yPlay, zAll, 36, "TUTTO");
    all->labelsize(narrow ? 11 : 13);
    all->tooltip("Mostra tutta la registrazione");
    all->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->m_rvLine->zoom(0.0); }, this);

    // Uscita, volume, ritardo: etichette sopra i campi.
    const int fw = (w - 16) / 4;
    m_rvOut = new Fl_Choice(x, yOut, w - 2 * (fw + 8), 26, "Ascolto su");
    m_rvOut->tooltip("Uscite su cui si sente il riascolto. Sullo L-8 USB 1-2 rientra in CH7 e USB 3-4 in CH8.");
    m_rvLevel = new Fl_Value_Input(x + w - 2 * fw - 8, yOut, fw, 26, "Volume dB");
    m_rvLevel->range(-40, 6);
    m_rvLevel->step(1);
    m_rvLevel->value(m_cfg.review.levelDb);
    m_rvLatency = new Fl_Value_Input(x + w - fw, yOut, fw, 26, narrow ? "Ritardo ms" : "Ritardo ms (-1 = auto)");
    m_sizeLabels.push_back(m_rvLatency);
    m_rvLatency->range(-1, 1000);
    m_rvLatency->step(0.1);
    m_rvLatency->value(m_cfg.review.latencyMs);
    m_rvLatency->tooltip("Ritardo fra ciò che si sente e ciò che viene registrato, tolto dalla sovraincisione.\n"
                         "-1 = automatico: la misura fatta in SETTINGS, altrimenti il valore dichiarato dal driver.");
    for(auto* v : {m_rvLevel, m_rvLatency}){
        v->when(FL_WHEN_RELEASE | FL_WHEN_ENTER_KEY);  // valori limitati solo a numero completo
    }
    for(Fl_Widget* wd : std::initializer_list<Fl_Widget*>{m_rvOut, m_rvLevel, m_rvLatency}){
        wd->align(FL_ALIGN_TOP_LEFT);
        wd->labelsize(12);
        wd->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            auto& rv = self->m_cfg.review;
            rv.outputPair = static_cast<unsigned>(std::clamp(self->m_rvOut->value(), 0, static_cast<int>(kMaxOutputPairs) - 1));
            rv.levelDb = static_cast<float>(std::clamp(self->m_rvLevel->value(), -40.0, 6.0));
            const double ms = self->m_rvLatency->value();
            rv.latencyMs = ms < 0.0 ? -1.0f : static_cast<float>(std::min(ms, 1000.0));
            self->m_rvLevel->value(rv.levelDb);
            self->m_rvLatency->value(rv.latencyMs);
            self->applyTakeMix();
            std::string err;
            if(!saveConfig(self->m_paths.userConfig, self->m_cfg, err)){
                self->setStatus("Impostazioni non salvate: " + err);
            }
        },
                     this);
    }

    // Metronomo: il resto delle impostazioni sta nel menu, la riga è stretta.
    const int mbw = narrow ? 88 : 120, mtw = narrow ? 40 : 56;
    m_rvMetro = new LitButton(x, yMetro, mbw, 28, "METRONOMO", fl_rgb_color(90, 200, 120));
    m_rvMetro->value(m_metroOn);
    m_rvMetro->tooltip("Batte con PLAY e con REC, sulle uscite di \"Ascolto su\". Non entra nelle tracce registrate.");
    if(narrow){
        m_rvMetro->labelsize(11);
    }
    m_rvMetro->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_metroOn = self->m_rvMetro->value() != 0;
        self->applyMetronome();
    },
                        this);
    m_rvBpm = new Fl_Value_Input(x + mbw + 4, yMetro, 54, 28, "BPM");
    m_rvBpm->align(FL_ALIGN_RIGHT);
    m_rvBpm->labelsize(12);
    m_rvBpm->range(30, 300);
    m_rvBpm->step(0.5);
    m_rvBpm->value(m_cfg.review.metronome.bpm);
    m_rvBpm->when(FL_WHEN_RELEASE | FL_WHEN_ENTER_KEY);  // a ogni tasto il limite minimo cancellerebbe ciò che si scrive
    m_rvBpm->tooltip("Tempo del metronomo, 30..300 battiti al minuto (Invio per confermare)");
    m_rvBpm->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(self->m_rvBpm->value() > 0.0){  // campo vuoto: resta il tempo di prima
            self->m_cfg.review.metronome.bpm = static_cast<float>(std::clamp(self->m_rvBpm->value(), 30.0, 300.0));
        }
        self->changeMetronome();
    },
                      this);
    const int mtx = x + mbw + 4 + 54 + 36;
    m_rvTap = new Fl_Button(mtx, yMetro, mtw, 28, "TAP");
    m_rvTap->labelsize(12);
    m_rvTap->tooltip("Batti a tempo (almeno 2 volte) per impostare i BPM");
    m_rvTap->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(const double bpm = tapTempo(self->m_metroTaps); bpm > 0.0){
            self->m_cfg.review.metronome.bpm = static_cast<float>(bpm);
            self->changeMetronome();
        }
    },
                      this);
    m_rvMetroMenu = new Fl_Button(mtx + mtw + 4, yMetro, std::max(60, x + w - (mtx + mtw + 4)), 28);
    m_rvMetroMenu->labelsize(12);
    m_rvMetroMenu->align(FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    m_rvMetroMenu->tooltip("Metrica, conteggio prima di REC, volume, accento e primo battito");
    m_rvMetroMenu->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->showMetronomeMenu(); }, this);
    applyMetronome();

    // Sovraincisione.
    const int ow = narrow ? 96 : 130;
    m_rvOverdub = new LitButton(x, yOver, ow, 40, "OVERDUB", fl_rgb_color(225, 40, 40));
    m_rvOverdub->tooltip("Acceso: REC riproduce la registrazione dal punto della testina e ci registra sopra gli ingressi\n"
                         "scelti qui accanto, su tracce nuove. Spento: REC comincia una registrazione nuova.");
    m_rvArm = new ArmBar(x + ow + 6, yOver, w - ow - 6, 40);
    m_rvArm->tooltip("Ingressi da registrare nella sovraincisione (rosso = registra)");
    m_rvArm->m_onToggle = [this](size_t input, bool on) {
        if(input >= m_odArmed.size()){
            m_odArmed.resize(input + 1, false);
        }
        m_odArmed[input] = on;
    };

    // Cartella.
    const int unit = (w - 16) * 2 / 11, fs = narrow ? 10 : 13;
    int bx = x;
    auto button = [&](const char* label, int bw, const char* tip) {
        auto* b = new Fl_Button(bx, ySave, bw, 30, label);
        b->labelsize(fs);
        b->tooltip(tip);
        bx += bw + 4;
        return b;
    };
    m_rvSave = button("SALVA", unit, "Sposta la registrazione nella cartella di destinazione, con il nome scritto a sinistra");
    m_rvDiscard = button("SCARTA", unit, "Elimina la registrazione in esame");
    m_rvUndo = button("TOGLI ULTIMA", unit * 3 / 2, "Elimina l'ultima sovraincisione");
    m_rvOpen = button("APRI...", unit, "Apre una registrazione già salvata, per riascoltarla o suonarci sopra");
    m_rvClose = button("CHIUDI", unit, "Chiude la registrazione aperta; i file restano nella loro cartella");
    m_rvSave->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        std::string err;
        if(!self->saveTake(true, err)){
            self->setStatus("Registrazione non salvata: " + err);
            fl_alert("Registrazione non salvata: %s\n\nLa registrazione resta in esame.", err.c_str());
            return;
        }
        self->setStatus("Registrazione salvata in " + self->m_takeDir.string());
    },
                       this);
    m_rvDiscard->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const auto dir = self->m_takeDir;
        fl_message_title("Scarta la registrazione");
        if(fl_choice("Eliminare la registrazione \"%s\" con tutte le sue tracce?\n\nNon si può recuperare.", "Annulla", "Elimina",
                     nullptr, dir.filename().string().c_str()) != 1){
            return;
        }
        // Durante la domanda il programma continua: deve essere ancora la stessa registrazione.
        if(self->m_recording || !self->m_takePending || self->m_takeDir != dir){
            return;
        }
        self->closeTake();
        std::string err;
        const bool ok = discardPendingSession(dir, err);
        self->m_recName->value(defaultSessionName().c_str());
        self->setStatus(ok ? "Registrazione eliminata" : "Registrazione non eliminata: " + err);
        if(ok){
            self->reopenPendingTake();
        }
    },
                          this);
    m_rvUndo->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const auto dir = self->m_takeDir;
        fl_message_title("Togli l'ultima sovraincisione");
        if(fl_choice("Eliminare l'ultima sovraincisione?\n\nI suoi file non si possono recuperare; le altre tracce restano.",
                     "Annulla", "Elimina", nullptr) != 1 ||
           self->m_recording || dir.empty() || self->m_takeDir != dir){
            return;
        }
        const double at = self->m_engine.takes().position();
        self->stopTakeWaves();
        self->m_engine.takes().unload();  // su Windows un file aperto non si elimina
        std::string err;
        const bool ok = removeLastTake(dir, self->m_takeInfo, err);
        self->openTake(dir, self->m_takePending, at);
        self->setStatus(ok ? "Ultima sovraincisione eliminata" : "Sovraincisione non eliminata: " + err);
    },
                       this);
    m_rvOpen->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        Fl_Native_File_Chooser fc;
        fc.title("Cartella della registrazione da riascoltare");
        fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
        fc.directory(self->m_recRoot.string().c_str());
        if(fc.show() != 0 || !fc.filename() || !*fc.filename() || self->m_recording || self->m_takePending){
            return;
        }
        const std::filesystem::path dir(fc.filename());
        SessionInfo info;
        std::string err;
        if(!readSessionInfo(dir, info, err)){
            self->setStatus("Registrazione non aperta: " + err);
            fl_alert("Scegli la cartella di una registrazione del programma (quella con InfoSessione.json).\n\n%s", err.c_str());
            return;
        }
        const bool pending = dir.parent_path() == self->m_recRoot / kPendingFolder;
        if(self->openTake(dir, pending)){
            if(pending){
                self->m_recName->value(dir.filename().string().c_str());
            }
            self->setStatus("Registrazione aperta: " + dir.string());
        }
    },
                       this);
    m_rvClose->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(!self->m_recording && !self->m_takePending){
            self->closeTake();
            self->reopenPendingTake();
        }
    },
                        this);
    refreshTakeOutputs();
}

void MainWindow::removeTakeLane(size_t lane)
{
    if(m_recording || lane >= m_takeInfo.files.size() || m_takeInfo.takes[lane].take == 0){
        return;
    }
    const auto dir = m_takeDir;
    const std::string file = m_takeInfo.files[lane];
    fl_message_title("Elimina la traccia");
    if(fl_choice("Eliminare solo la traccia \"%s\"?\n\nIl suo file non si può recuperare; le altre tracce restano.", "Annulla",
                 "Elimina", nullptr, m_takeInfo.sources[lane].name.c_str()) != 1){
        return;
    }
    // Durante la domanda il programma continua: deve essere ancora la stessa traccia.
    if(m_recording || m_takeDir != dir || lane >= m_takeInfo.files.size() || m_takeInfo.files[lane] != file){
        return;
    }
    const double at = m_engine.takes().position();
    stopTakeWaves();
    m_engine.takes().unload();  // su Windows un file aperto non si elimina
    std::string err;
    const bool ok = removeTakeTrack(dir, m_takeInfo, lane, err);
    openTake(dir, m_takePending, at);
    setStatus(ok ? "Traccia eliminata: le altre non sono cambiate" : "Traccia non eliminata: " + err);
}

void MainWindow::chooseListenedTracks(SessionInfo& info) const
{
    const auto* layout = m_meterMixer ? m_meterMixer->layout : nullptr;
    // Ingressi che riportano al PC ciò che il PC manda (RITORNO CH7 / CH8): ripeterebbero gli altri.
    auto isReturn = [&](unsigned input) {
        for(size_t k = 0; layout && k < layout->returns.size(); ++k){
            const int first = layout->returns[k].firstInput;
            if(first < 0 || (input != static_cast<unsigned>(first) && input != static_cast<unsigned>(first) + 1)){
                continue;
            }
            auto uses = [&](int out) { return out >= 0 && static_cast<size_t>(out) / 2 == k; };
            bool used = uses(m_mixer.master().outLeft) || uses(m_mixer.master().outRight);
            for(unsigned b = 0; b < kMonitorBuses; ++b){
                used = used || uses(m_mixer.monitor(b).outLeft) || uses(m_mixer.monitor(b).outRight);
            }
            return used;
        }
        return false;
    };
    bool any = false;
    for(size_t i = 0; i < info.sources.size() && i < info.takes.size(); ++i){
        const auto& s = info.sources[i];
        const bool mix = s.kind == TapKind::Master || s.kind == TapKind::Monitor ||
                         (s.kind == TapKind::Virtual && s.index == kVirtClick) ||
                         (s.kind == TapKind::Input && ((layout && layout->isMaster(s.index)) || isReturn(s.index)));
        info.takes[i].listen = !mix;
        any = any || !mix;
    }
    if(!any && !info.takes.empty()){
        info.takes.front().listen = true;  // solo mix registrati: si ascolta il primo
    }
}

void MainWindow::completeRecordingInfo(const Recorder::Status& st)
{
    unsigned last = 0;
    for(const auto& t : m_recInfo.takes){
        last = std::max(last, t.take);
    }
    for(auto& t : m_recInfo.takes){
        if(t.take == last){
            t.frames = st.frames;
        }
    }
    m_recInfo.stopped = localTimeIso();
    m_recInfo.frames = sessionLength(m_recInfo);
    m_recInfo.droppedFrames += st.droppedFrames;
    m_overdubbing = false;
}

void MainWindow::applyMetronome()
{
    const auto& mt = m_cfg.review.metronome;
    ClickSettings s;
    s.enabled = m_metroOn;
    s.bpm = mt.bpm;
    s.beatsPerBar = mt.beatsPerBar;
    s.accent = mt.accent;
    s.levelDb = mt.levelDb;
    s.followPlayer = true;
    s.offsetSec = static_cast<float>(m_metroFirst);
    m_engine.metronome().setSettings(s);
    m_rvBpm->value(mt.bpm);
    const std::string text = std::to_string(mt.beatsPerBar) + "/4  " +
                             (mt.countInBars ? "conta " + std::to_string(mt.countInBars) : std::string("senza conta"));
    m_rvMetroMenu->copy_label(text.c_str());
}

void MainWindow::changeMetronome()
{
    applyMetronome();
    std::string err;
    if(!saveConfig(m_paths.userConfig, m_cfg, err)){
        setStatus("Impostazioni non salvate: " + err);
    }
    if(m_recording || m_takeDir.empty() || m_takeInfo.files.empty()){
        return;
    }
    m_takeInfo.metroBpm = m_cfg.review.metronome.bpm;
    m_takeInfo.metroBeats = m_cfg.review.metronome.beatsPerBar;
    m_takeInfo.metroFirstSec = m_metroFirst;
    if(!writeSessionInfo(m_takeDir, m_takeInfo, err)){
        setStatus("Tempo non salvato nella registrazione: " + err);
    }
}

void MainWindow::showMetronomeMenu()
{
    enum : long { kAccent = 1, kFirstHead, kFirstZero, kMeter = 100, kCount = 200, kLevel = 300 };
    auto& mt = m_cfg.review.metronome;
    auto* group = Fl_Group::current();
    Fl_Group::current(nullptr);
    Fl_Menu_Button menu(0, 0, 10, 10);  // solo per costruire le voci: il menu si apre con popup()
    Fl_Group::current(group);
    auto add = [&menu](const std::string& path, long code, int flags) {
        menu.add(path.c_str(), 0, nullptr, reinterpret_cast<void*>(static_cast<intptr_t>(code)), flags);
    };
    auto radio = [](bool on) { return FL_MENU_RADIO | (on ? FL_MENU_VALUE : 0); };
    for(unsigned k = 1; k <= 12; ++k){
        add("Metrica/" + menuText(std::to_string(k) + "/4"), kMeter + static_cast<long>(k), radio(k == mt.beatsPerBar));
    }
    const char* counts[] = {"Nessuno", "1 battuta", "2 battute"};
    for(unsigned k = 0; k < 3; ++k){
        add(std::string("Conteggio prima di REC/") + counts[k], kCount + static_cast<long>(k), radio(k == mt.countInBars));
    }
    for(const int db : {0, -3, -6, -9, -12, -18, -24, -30}){
        add("Volume/" + std::to_string(db) + " dB", kLevel - db, radio(std::lround(mt.levelDb) == db));
    }
    add("Accento sul primo battito", kAccent, FL_MENU_TOGGLE | (mt.accent ? FL_MENU_VALUE : 0) | FL_MENU_DIVIDER);
    const bool open = m_engine.takes().loaded();
    add("Primo battito alla testina", kFirstHead, open ? 0 : FL_MENU_INACTIVE);
    add("Primo battito all'inizio della registrazione", kFirstZero, open ? 0 : FL_MENU_INACTIVE);
    menu.menu_end();  // elenco proprio: il timer può riempire altri menu mentre questo è aperto
    const Fl_Menu_Item* it = menu.menu()->popup(Fl::event_x(), Fl::event_y());
    if(!it || m_recording){
        return;
    }
    const auto code = static_cast<long>(reinterpret_cast<intptr_t>(it->user_data()));
    if(code == kAccent){
        mt.accent = !mt.accent;
    }
    else if(code == kFirstHead){
        m_metroFirst = m_engine.takes().position();
    }
    else if(code == kFirstZero){
        m_metroFirst = 0.0;
    }
    else if(code >= kLevel){
        mt.levelDb = static_cast<float>(kLevel - code);
    }
    else if(code >= kCount){
        mt.countInBars = static_cast<unsigned>(code - kCount);
    }
    else if(code > kMeter){
        mt.beatsPerBar = static_cast<unsigned>(code - kMeter);
    }
    else{
        return;
    }
    changeMetronome();
}

int64_t MainWindow::countInFrames(unsigned sampleRate) const
{
    const auto& mt = m_cfg.review.metronome;
    return m_metroOn ? std::llround(mt.countInBars * mt.beatsPerBar * 60.0 / mt.bpm * sampleRate) : 0;
}

double MainWindow::roundTripMs() const
{
    const double ms = m_cfg.review.latencyMs >= 0.0f ? m_cfg.review.latencyMs
                      : m_measuredLatMs >= 0.0       ? m_measuredLatMs
                                                     : m_engine.status().streamLatencyMs;
    return std::clamp(ms, 0.0, 1000.0);
}

void MainWindow::startOverdub()
{
    if(!m_engine.isActive()){
        setStatus("Sovraincisione non avviata: il motore audio è fermo (SETTINGS > Avvia)");
        return;
    }
    const auto st = m_engine.status();
    auto& tp = m_engine.takes();
    if(!tp.loaded()){
        setStatus("Sovraincisione non avviata: la registrazione aperta non ha tracce leggibili");
        return;
    }
    if(st.sampleRate != m_takeInfo.sampleRate){
        setStatus("Sovraincisione non avviata: la registrazione è a " + std::to_string(m_takeInfo.sampleRate) +
                  " Hz, il motore a " + std::to_string(st.sampleRate) + " Hz. Cambia la frequenza in SETTINGS.");
        return;
    }
    unsigned take = 0;
    for(const auto& t : m_takeInfo.takes){
        take = std::max(take, t.take);
    }
    ++take;
    std::vector<RecordSource> sources;
    for(unsigned c = 0; c < m_engine.inputChannels(); ++c){
        if(c < m_odArmed.size() && m_odArmed[c]){
            const std::string name = c < m_mixer.size() && !m_mixer.channel(c).name.empty() ? m_mixer.channel(c).name
                                                                                            : m_engine.inputChannelName(c);
            sources.push_back({TapKind::Input, c, 1, name + " sovr. " + std::to_string(take)});
        }
    }
    if(sources.empty()){
        setStatus("Sovraincisione non avviata: accendi in rosso almeno un ingresso accanto a OVERDUB");
        return;
    }
    if(m_takeInfo.takes.size() + sources.size() > TakePlayer::kMaxTracks){
        setStatus("Sovraincisione non avviata: la registrazione ha già troppe tracce");
        return;
    }
    const double ms = roundTripMs();
    RecordOptions opt;
    opt.followTransport = true;
    opt.skipFrames = static_cast<uint64_t>(std::llround(ms * st.sampleRate / 1000.0));
    opt.firstNumber = static_cast<unsigned>(m_takeInfo.sources.size()) + 1;
    tp.pause();
    m_odStart = tp.seekFrame(tp.positionFrames());
    std::string err;
    if(!m_engine.recorder().start(m_takeDir / "Audio", sources, st.sampleRate, m_takeInfo.format, err, opt)){
        setStatus("Sovraincisione non avviata: " + err);
        return;
    }
    m_recSessionDir = m_takeDir;
    m_recInfo = m_takeInfo;
    m_recInfo.stopped.clear();  // fino allo STOP la sessione risulta interrotta: un blocco si recupera all'avvio
    m_recInfo.recovered = false;
    if(m_metroOn){
        m_recInfo.metroBpm = m_cfg.review.metronome.bpm;
        m_recInfo.metroBeats = m_cfg.review.metronome.beatsPerBar;
        m_recInfo.metroFirstSec = m_metroFirst;
    }
    TrackTake tk;
    tk.offsetFrames = static_cast<uint64_t>(m_odStart);
    tk.take = take;
    for(const auto& s : sources){
        m_recInfo.sources.push_back(s);
        m_recInfo.takes.push_back(tk);
    }
    for(const auto& f : m_engine.recorder().files()){
        m_recInfo.files.push_back("Audio/" + pathText(f.filename()));
    }
    const bool infoOk = writeSessionInfo(m_takeDir, m_recInfo, err);
    m_recording = true;
    m_overdubbing = true;
    m_recBtn->value(1);
    m_recPause->value(0);
    m_rvLine->setRecordFrom(static_cast<double>(m_odStart) / st.sampleRate);
    refreshRecordingControls();
    // Il registratore aspetta: parte sullo stesso campione in cui parte il riascolto, dopo l'eventuale conteggio.
    m_engine.startTransport(m_odStart, countInFrames(st.sampleRate), true);
    tp.play(true);
    char buf[96];
    std::snprintf(buf, sizeof buf, "da %s, ritardo compensato %.1f ms", takeTime(static_cast<double>(m_odStart) / st.sampleRate).c_str(), ms);
    setStatus("Sovraincisione in corso: " + std::to_string(sources.size()) + " tracce " + buf +
              (infoOk ? "" : "  | Attenzione: " + err));
}

bool MainWindow::openTake(const std::filesystem::path& dir, bool pending, double posSec)
{
    stopTakeWaves();
    m_engine.takes().unload();
    SessionInfo info;
    std::string err, warn;
    const bool infoOk = readSessionInfo(dir, info, err);
    if(!infoOk && !pending){
        closeTake();
        setStatus("Registrazione non aperta: " + err);
        return false;
    }
    if(m_takeDir != dir){
        m_takePeaks.clear();          // altre registrazioni hanno file con gli stessi nomi
        m_rvLine->setLanes({}, 0.0);  // azzera lo zoom
    }
    m_takeDir = dir;
    m_takePending = pending;
    m_takeInfo = std::move(info);
    m_metroFirst = m_takeInfo.metroFirstSec;
    if(m_takeInfo.metroBpm > 0.0f){
        m_cfg.review.metronome.bpm = m_takeInfo.metroBpm;
        m_cfg.review.metronome.beatsPerBar = m_takeInfo.metroBeats;
    }
    applyMetronome();
    std::vector<TakePlayer::Track> tracks;
    for(size_t i = 0; i < m_takeInfo.files.size(); ++i){
        tracks.push_back({sessionTrackPath(dir, m_takeInfo, i), m_takeInfo.takes[i].offsetFrames});
    }
    auto& tp = m_engine.takes();
    const bool ok = infoOk && tp.load(tracks, err, &warn);
    if(ok){
        tp.seek(posSec);
    }
    m_rvLine->setMessage(ok ? "" : "Tracce non leggibili: " + err);
    // Restano le forme d'onda già calcolate dei file che ci sono ancora.
    std::map<std::string, std::vector<float>> peaks;
    std::vector<TakeTimeline::Lane> lanes;
    const double rate = std::max(1u, m_takeInfo.sampleRate);
    for(size_t i = 0; ok && i < m_takeInfo.files.size(); ++i){
        const auto& t = m_takeInfo.takes[i];
        TakeTimeline::Lane ln;
        ln.name = m_takeInfo.sources[i].name;
        ln.listen = t.listen;
        ln.gainDb = t.gainDb;
        ln.start = static_cast<double>(t.offsetFrames) / rate;
        ln.length = static_cast<double>(t.frames) / rate;
        ln.take = t.take;
        if(const auto it = m_takePeaks.find(m_takeInfo.files[i]); it != m_takePeaks.end()){
            ln.peaks = it->second;
            peaks.insert(*it);
        }
        lanes.push_back(std::move(ln));
    }
    m_takePeaks = std::move(peaks);
    m_rvLine->setLanes(std::move(lanes), ok ? tp.duration() : 0.0);
    m_rvLine->setPosition(ok ? tp.position() : 0.0);
    applyTakeMix();
    startTakeWaves();
    refreshRecordingControls();
    if(!warn.empty()){
        setStatus("Attenzione, tracce non lette: " + warn);
    }
    return true;
}

void MainWindow::closeTake()
{
    stopTakeWaves();
    m_engine.takes().unload();
    m_takePeaks.clear();
    m_takeDir.clear();
    m_takePending = false;
    m_takeInfo = SessionInfo{};
    m_rvOverdub->value(0);
    m_rvLine->setLanes({}, 0.0);
    m_rvLine->setPosition(0.0);
    refreshRecordingControls();
}

void MainWindow::stopTakeWaves()
{
    m_takeWaveCancel = true;
    if(m_takeWaveThread.joinable()){
        m_takeWaveThread.join();
    }
    // Ciò che era già pronto si tiene: il calcolo riprende dai file che mancano.
    for(auto& r : m_takeWaveReady){
        m_takePeaks[r.first] = std::move(r.second);
    }
    m_takeWaveReady.clear();
}

void MainWindow::startTakeWaves()
{
    std::vector<std::pair<std::string, std::filesystem::path>> todo;
    for(size_t i = 0; i < m_takeInfo.files.size(); ++i){
        if(!m_takePeaks.contains(m_takeInfo.files[i])){
            todo.emplace_back(m_takeInfo.files[i], sessionTrackPath(m_takeDir, m_takeInfo, i));
        }
    }
    if(todo.empty()){
        return;
    }
    m_takeWaveCancel = false;
    m_takeWaveThread = std::thread([this, todo] {
        for(const auto& f : todo){
            AudioFileReader r;
            std::string err;
            const double sec = r.open(f.second, err) ? r.info().seconds() : 0.0;
            r.close();
            // 20 punti al secondo: lo zoom mostra i dettagli senza rileggere il file.
            const auto points = static_cast<size_t>(std::clamp(sec * 20.0, 200.0, 20000.0));
            std::vector<float> peaks;
            computeWaveform(f.second, points, peaks, err, &m_takeWaveCancel);
            if(m_takeWaveCancel){
                return;
            }
            std::lock_guard<std::mutex> lk(m_takeWaveMutex);
            m_takeWaveReady.emplace_back(f.first, std::move(peaks));
        }
    });
}

bool MainWindow::saveTake(bool reopen, std::string& error)
{
    if(m_takeDir.empty() || !m_takePending){
        return true;
    }
    const double at = m_engine.takes().position();
    storeTakeMix();
    // Su Windows una cartella con file aperti non si sposta.
    stopTakeWaves();
    m_engine.takes().unload();
    std::filesystem::path saved;
    if(!savePendingSession(m_takeDir, m_recRoot, m_recName->value(), saved, error)){
        openTake(m_takeDir, true, at);
        return false;
    }
    m_recName->value(defaultSessionName().c_str());
    if(reopen){
        m_takeDir = saved;  // stessa registrazione, altro posto: zoom e forme d'onda restano
        openTake(saved, false, at);
    }
    else{
        closeTake();
    }
    return true;
}

void MainWindow::reopenPendingTake()
{
    if(m_recording || !m_takeDir.empty() || m_recRoot.empty()){
        return;
    }
    const auto found = findPendingSessions(m_recRoot);
    if(found.empty() || !openTake(found.back(), true)){
        return;
    }
    m_recName->value(found.back().filename().string().c_str());
    setStatus("Registrazione da salvare: " + found.back().filename().string() + " (RECORDING: riascoltala, poi SALVA o SCARTA)" +
              (found.size() > 1 ? "  | altre " + std::to_string(found.size() - 1) + " in attesa" : ""));
}

bool MainWindow::askPendingTake()
{
    if(m_takeDir.empty() || !m_takePending){
        return true;
    }
    fl_message_title("Registrazione da salvare");
    const int c = fl_choice("La registrazione \"%s\" non è ancora stata salvata.\n\n"
                            "Con \"Decido dopo\" resta al sicuro e si riapre al prossimo avvio.",
                            "Annulla", "Salva", "Decido dopo", m_takeDir.filename().string().c_str());
    if(c == 0){
        return false;
    }
    std::string err;
    if(c == 1 && !saveTake(false, err)){
        fl_alert("Registrazione non salvata: %s\n\nResta in esame.", err.c_str());
        return false;
    }
    return true;
}

void MainWindow::applyTakeMix()
{
    auto& tp = m_engine.takes();
    for(size_t i = 0; i < m_takeInfo.takes.size(); ++i){
        const auto& t = m_takeInfo.takes[i];
        tp.setTrackGain(i, t.listen ? reviewGain(t.gainDb) : 0.0f);
    }
    tp.setLevel(reviewGain(m_cfg.review.levelDb));
    const unsigned nOut = m_engine.outputChannels();
    const unsigned left = m_cfg.review.outputPair * 2;
    m_engine.setTakeOutput(nOut == 0 || left < nOut ? static_cast<int>(left) : 0);
}

void MainWindow::storeTakeMix()
{
    if(m_takeDir.empty()){
        return;
    }
    if(m_recording){
        // In sovraincisione il file descrive anche le tracce nuove: lo scrive lo STOP.
        for(size_t i = 0; m_overdubbing && i < m_takeInfo.takes.size() && i < m_recInfo.takes.size(); ++i){
            m_recInfo.takes[i].listen = m_takeInfo.takes[i].listen;
            m_recInfo.takes[i].gainDb = m_takeInfo.takes[i].gainDb;
        }
        return;
    }
    if(m_takeInfo.files.empty()){
        return;  // descrizione non letta: non va sovrascritta
    }
    std::string err;
    if(!writeSessionInfo(m_takeDir, m_takeInfo, err)){
        setStatus("Volumi del riascolto non salvati: " + err);
    }
}

void MainWindow::refreshTakeOutputs()
{
    std::vector<std::string> items;
    const unsigned n = m_engine.outputChannels();
    for(unsigned c = 0; c < n && c / 2 < kMaxOutputPairs; c += 2){
        items.push_back(m_engine.outputChannelName(c) + (c + 1 < n ? " + " + m_engine.outputChannelName(c + 1) : ""));
    }
    if(items.empty()){
        items.push_back("nessuna uscita");
    }
    fillChoice(m_rvOut, items, m_cfg.review.outputPair < items.size() ? static_cast<int>(m_cfg.review.outputPair) : 0);
    applyTakeMix();
}

void MainWindow::refreshTakeControls()
{
    auto enable = [](Fl_Widget* wd, bool on) {
        if(on){
            wd->activate();
        }
        else{
            wd->deactivate();
        }
    };
    const bool open = !m_takeDir.empty() && !m_recording;
    bool overdubs = false;
    for(const auto& t : m_takeInfo.takes){
        overdubs = overdubs || t.take > 0;
    }
    enable(m_rvStart, open);
    enable(m_rvPlay, open);
    enable(m_rvOverdub, open);
    enable(m_rvArm, !m_recording);
    enable(m_rvLatency, !m_recording);
    enable(m_rvMetro, !m_recording || m_overdubbing || m_metroRec);
    enable(m_rvBpm, !m_recording);
    enable(m_rvTap, !m_recording);
    enable(m_rvMetroMenu, !m_recording);
    enable(m_rvSave, open && m_takePending);
    enable(m_rvDiscard, open && m_takePending);
    enable(m_rvUndo, open && overdubs);
    enable(m_rvOpen, !m_recording && !m_takePending);
    enable(m_rvClose, open && !m_takePending);
    if(m_takeDir.empty()){
        m_rvInfoText = m_recording ? "Registrazione in corso" : "Nessuna registrazione aperta";
        if(!m_recording){
            m_rvLine->setMessage("Registra qualcosa o apri una registrazione: qui la riascolti e ci suoni sopra.");
        }
    }
    else{
        m_rvInfoText = (m_takePending ? "DA SALVARE: " : "Salvata: ") + m_takeDir.filename().string() + "  (" +
                       std::to_string(m_takeInfo.files.size()) + " tracce, " + std::to_string(m_takeInfo.sampleRate) + " Hz)";
    }
    m_rvInfo->label(m_rvInfoText.c_str());
    m_rvInfo->labelcolor(m_takePending ? fl_rgb_color(240, 200, 40) : fl_rgb_color(185, 185, 185));
}

// Thread GUI, a ogni tick con RECORDING visibile.
void MainWindow::updateTake()
{
    std::vector<std::pair<std::string, std::vector<float>>> ready;
    {
        std::lock_guard<std::mutex> lk(m_takeWaveMutex);
        ready.swap(m_takeWaveReady);
    }
    for(auto& r : ready){
        for(size_t i = 0; i < m_takeInfo.files.size(); ++i){
            if(m_takeInfo.files[i] == r.first){
                m_rvLine->setPeaks(i, r.second);
            }
        }
        m_takePeaks[r.first] = std::move(r.second);
    }
    std::vector<std::string> names;
    for(unsigned c = 0; c < m_engine.inputChannels(); ++c){
        names.push_back(c < m_mixer.size() && !m_mixer.channel(c).name.empty() ? m_mixer.channel(c).name
                                                                               : m_engine.inputChannelName(c));
    }
    auto armed = m_odArmed;
    armed.resize(names.size(), false);
    m_rvArm->setInputs(names, armed);

    const auto& tp = m_engine.takes();
    const double pos = tp.position();
    const bool playing = tp.playing();
    if(m_rvPlay->showState(playing)){  // non durante un clic
        m_rvPlay->label(playing ? "@||  PAUSA" : "@>  PLAY");
        m_rvPlay->redraw();
    }
    m_rvLine->setPosition(pos);
    std::string t = tp.loaded() ? takeTime(pos) : "--:--.-";
    if(tp.loaded() && m_rvTime->w() >= 190){
        t += " / " + takeTime(tp.duration());
    }
    if(m_recording && m_engine.countingIn()){
        const int beat = m_engine.metronome().currentBeat();
        t = beat >= 0 ? "CONTA " + std::to_string(beat + 1) : "CONTA";
    }
    if(t != m_rvTimeText){
        m_rvTimeText = t;
        m_rvTime->label(m_rvTimeText.c_str());
        m_rvTime->redraw();
    }
}

// ---------------------------------------------------------------------------
// Schermata BACKING TRACK (Fase 8)
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Restituisce una durata nel formato minuti:secondi.decimi.
 * @param sec Durata in secondi.
 * @return Una durata nel formato minuti:secondi.decimi.
 */
std::string clockText(double sec)
{
    const double s = std::max(0.0, sec);
    const auto t = static_cast<long long>(s);
    char buf[32];
    std::snprintf(buf, sizeof buf, "%02lld:%02lld.%d", t / 60, t % 60, static_cast<int>((s - static_cast<double>(t)) * 10));
    return buf;
}
}  // namespace

std::vector<size_t> MainWindow::visibleStrips() const
{
    std::vector<size_t> v;
    for(size_t i = 0; i < m_mixer.size(); ++i){
        v.push_back(i);
    }
    const size_t base = m_mixer.size();
    v.push_back(base + kVirtBackingL);
    v.push_back(base + kVirtBackingR);
    // Tracce della multitraccia: solo i canali in uso.
    unsigned used = 0;
    for(const auto& t : m_engine.multitrack().tracks()){
        used = std::max(used, t.firstChannel + t.channels);
    }
    for(unsigned k = 0; k < used; ++k){
        v.push_back(base + kVirtMultiFirst + k);
    }
    v.push_back(base + kVirtClick);
    return v;
}

Fl_Group* MainWindow::buildBacking(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::BackingTrack)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    m_bt[0].player = &m_engine.backing();
    m_bt[1].player = &m_engine.multitrack();
    if(m_btLastDir.empty()){
        m_btLastDir = m_paths.root.string();
    }

    const int rw = 300;  // colonna destra: click e meter
    const int lw = w - rw - 30;
    const int ph = (h - 16) / 2;
    buildPlayerPanel(0, x + 10, y + 6, lw, ph);
    buildPlayerPanel(1, x + 10, y + 10 + ph, lw, ph);

    // --- Click -------------------------------------------------------------
    const int cx = x + w - rw - 10;
    sectionTitle(cx, y + 6, rw, "CLICK");
    const auto& ck = m_cfg.click;
    m_ckOn = new LitButton(cx, y + 36, 90, 34, "CLICK", fl_rgb_color(90, 200, 120));
    m_ckOn->value(ck.enabled);
    m_ckOn->tooltip("Accende il click (canale CLICK del mixer: di norma solo nei monitor)");
    m_ckFollow = new LitButton(cx + 98, y + 36, 200, 34, "SEGUE LA BASE", fl_rgb_color(110, 170, 240));
    m_ckFollow->value(ck.followPlayer);
    m_ckFollow->tooltip("Battiti agganciati alla posizione della base (anche dopo spostamenti e loop).\n"
                        "Spento: il click gira da solo dal momento in cui lo accendi.");
    m_ckBpm = new Fl_Value_Input(cx + 70, y + 80, 80, 30, "BPM");
    m_ckBpm->range(30, 300);
    m_ckBpm->step(0.5);
    m_ckBpm->value(ck.bpm);
    m_ckBpm->textsize(16);
    auto* tap = new Fl_Button(cx + 160, y + 80, 70, 30, "TAP");
    tap->tooltip("Batti a tempo (almeno 2 volte) per impostare i BPM");
    tap->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(const double bpm = tapTempo(self->m_ckTaps); bpm > 0.0){
            self->m_ckBpm->value(bpm);
            self->applyClickControls();
        }
    },
                  this);
    m_ckMeter = new Fl_Choice(cx + 70, y + 118, 80, 30, "Metrica");
    for(unsigned k = 1; k <= 12; ++k){
        m_ckMeter->add(menuText(std::to_string(k) + "/4").c_str());
    }
    m_ckMeter->value(static_cast<int>(std::clamp(ck.beatsPerBar, 1u, 12u)) - 1);
    m_ckAccent = new LitButton(cx + 160, y + 118, 138, 30, "ACCENTO 1°", fl_rgb_color(240, 200, 40));
    m_ckAccent->value(ck.accent);
    m_ckLevel = new Fl_Value_Input(cx + 70, y + 156, 80, 30, "Volume");
    m_ckLevel->range(-40, 0);
    m_ckLevel->step(1);
    m_ckLevel->value(ck.levelDb);
    m_ckLevel->tooltip("Livello del click in dBFS (poi fader e mandate del canale CLICK)");
    auto* db = new Fl_Box(cx + 152, y + 156, 30, 30, "dB");
    db->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    m_ckOffset = new Fl_Value_Input(cx + 70, y + 194, 80, 30, "Offset");
    m_ckOffset->range(0, 10);
    m_ckOffset->step(0.001);
    m_ckOffset->value(ck.offsetSec);
    m_ckOffset->tooltip("Posizione del primo battito nella base, in secondi");
    auto* s = new Fl_Box(cx + 152, y + 194, 30, 30, "s");
    s->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    for(auto* v : {m_ckBpm, m_ckLevel, m_ckOffset}){
        v->when(FL_WHEN_RELEASE | FL_WHEN_ENTER_KEY);  // valori limitati solo a numero completo
    }
    for(Fl_Widget* wd : std::initializer_list<Fl_Widget*>{m_ckOn, m_ckFollow, m_ckBpm, m_ckMeter, m_ckAccent, m_ckLevel, m_ckOffset}){
        wd->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->applyClickControls(); }, this);
    }
    for(size_t k = 0; k < m_ckBeat.size(); ++k){
        auto* b = new Fl_Box(cx + static_cast<int>(k) * 25, y + 234, 22, 22);
        b->box(FL_FLAT_BOX);
        b->color(fl_rgb_color(45, 46, 50));
        m_ckBeat[k] = b;
    }

    sectionTitle(cx, y + 266, rw, "LIVELLI");
    m_btMeters = new LevelMeterBank(cx, y + 294, rw, std::max(150, h - 294 - 70));
    std::vector<std::string> names;
    for(unsigned v = 0; v < kVirtualChannels; ++v){
        std::string n = virtualChannelDefaultName(v);
        if(v >= kVirtMultiFirst && v < kVirtClick){
            n = "T" + std::to_string(v - kVirtMultiFirst + 1);
        }
        if(v == kVirtBackingL){
            n = "B L";
        }
        if(v == kVirtBackingR){
            n = "B R";
        }
        if(v == kVirtClick){
            n = "CLK";
        }
        names.push_back(n);
    }
    m_btMeters->setChannels(names);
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

void MainWindow::buildPlayerPanel(unsigned k, int x, int y, int w, int h)
{
    auto& ui = m_bt[k];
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
    for(auto* v : {ui.start, ui.end}){
        v->range(0, 36000);
        v->step(0.01);
        v->when(FL_WHEN_RELEASE | FL_WHEN_ENTER_KEY);  // valori corretti solo a numero completo
        v->value(0);
        v->labelsize(12);
    }
    if(multi){
        ui.tracks = new Fl_Box(x, ty + 46 + rangeRow, w, extra - 4);
        ui.tracks->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
        ui.tracks->labelsize(12);
        ui.tracks->labelcolor(fl_rgb_color(170, 200, 225));
    }

    // Callback: finestra e indice del lettore in un contesto (come le strisce).
    m_btCtx.push_back(std::make_unique<StripCtx>(StripCtx{this, k}));
    void* ud = m_btCtx.back().get();
    /**
     * @brief Accesso ai dati passati alle callback.
     */
    typedef struct Cb
    {
        static MainWindow* win(void* d)
        {
            return static_cast<StripCtx*>(d)->win;
        }
        static unsigned idx(void* d)
        {
            return static_cast<unsigned>(static_cast<StripCtx*>(d)->index);
        }
    } Cb;
    load->callback([](Fl_Widget*, void* d) { Cb::win(d)->loadPlayer(Cb::idx(d)); }, ud);
    unload->callback([](Fl_Widget*, void* d) {
        auto* self = Cb::win(d);
        const auto kk = Cb::idx(d);
        auto& u = self->m_bt[kk];
        u.waveCancel = true;
        if(u.waveThread.joinable()){
            u.waveThread.join();
        }
        u.player->unload();
        u.wave->setPeaks({});
        self->refreshPlayerPanel(kk);
        self->rebuildMixerStrips();
        self->rebuildMonitorStrips();
    },
                     ud);
    restart->callback([](Fl_Widget*, void* d) {
        auto& u = Cb::win(d)->m_bt[Cb::idx(d)];
        u.player->seek(u.player->startPoint());
    },
                      ud);
    ui.play->callback([](Fl_Widget*, void* d) {
        auto& u = Cb::win(d)->m_bt[Cb::idx(d)];
        if(u.player->state() == BackingPlayer::State::Playing){
            u.player->pause();
        }
        else{
            u.player->play();
        }
    },
                      ud);
    stop->callback([](Fl_Widget*, void* d) { Cb::win(d)->m_bt[Cb::idx(d)].player->stop(); }, ud);
    ui.wave->callback([](Fl_Widget*, void* d) {
        auto& u = Cb::win(d)->m_bt[Cb::idx(d)];
        u.player->seek(u.wave->clickedSeconds());
    },
                      ud);
    for(Fl_Widget* wd : std::initializer_list<Fl_Widget*>{ui.loop, ui.start, ui.end}){
        wd->callback([](Fl_Widget*, void* d) { Cb::win(d)->applyPlayerRange(Cb::idx(d)); }, ud);
    }
    setStart->callback([](Fl_Widget*, void* d) {
        auto* self = Cb::win(d);
        auto& u = self->m_bt[Cb::idx(d)];
        u.start->value(std::round(u.player->position() * 100) / 100);
        self->applyPlayerRange(Cb::idx(d));
    },
                       ud);
    setEnd->callback([](Fl_Widget*, void* d) {
        auto* self = Cb::win(d);
        auto& u = self->m_bt[Cb::idx(d)];
        u.end->value(std::round(u.player->position() * 100) / 100);
        self->applyPlayerRange(Cb::idx(d));
    },
                     ud);
}

void MainWindow::loadPlayer(unsigned k)
{
    Fl_Native_File_Chooser fc;
    fc.title(k == 1 ? "Tracce della multitraccia" : "Base stereo");
    fc.type(k == 1 ? Fl_Native_File_Chooser::BROWSE_MULTI_FILE : Fl_Native_File_Chooser::BROWSE_FILE);
    fc.filter("File audio\t*.{wav,wave,aif,aiff,aifc,flac,mp3,ogg,oga,WAV,AIF,AIFF,FLAC,MP3,OGG}");
    fc.directory(m_btLastDir.c_str());
    if(fc.show() != 0){
        return;
    }
    std::vector<std::filesystem::path> files;
    for(int i = 0; i < fc.count(); ++i){
        if(fc.filename(i) && *fc.filename(i)){
            files.emplace_back(fc.filename(i));
        }
    }
    if(files.empty()){
        return;
    }
    std::sort(files.begin(), files.end());  // ordine stabile delle tracce
    m_btLastDir = files.front().parent_path().string();
    loadPlayerFiles(k, files);
}

bool MainWindow::loadPlayerFiles(unsigned k, const std::vector<std::filesystem::path>& files)
{
    auto& ui = m_bt[k];
    std::string err, warn;
    if(!ui.player->load(files, err, &warn)){
        setStatus("Base non caricata: " + err);
        return false;
    }
    // Nomi delle strisce TRACCIA: dal nome del file, se l'utente non li ha cambiati.
    if(k == 1){
        for(const auto& t : ui.player->tracks()){
            for(unsigned c = 0; c < t.channels; ++c){
                const unsigned v = kVirtMultiFirst + t.firstChannel + c;
                auto& strip = m_mixer.virtualChannel(v);
                // Rinominate solo se hanno il nome predefinito o quello dato
                // da un caricamento precedente (mai un nome scelto dall'utente).
                if(strip.name == virtualChannelDefaultName(v) || strip.name == m_btAutoName[v]){
                    std::string n = utf8Prefix(t.name, 12);
                    if(t.channels == 2){
                        n += c ? " R" : " L";
                    }
                    strip.name = n;
                    m_btAutoName[v] = n;
                    if(t.channels == 2){
                        strip.pan = c ? 1.0f : -1.0f;
                    }
                }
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
void MainWindow::startWaveform(unsigned k)
{
    auto& ui = m_bt[k];
    ui.waveCancel = true;
    if(ui.waveThread.joinable()){
        ui.waveThread.join();
    }
    ui.waveCancel = false;
    ui.waveDone = false;
    ui.wave->setPeaks({});
    std::vector<std::filesystem::path> files;
    for(const auto& t : ui.player->tracks()){
        files.push_back(t.path);
    }
    if(files.empty()){
        return;
    }
    ui.wave->setMessage("Calcolo della forma d'onda...");
    const double total = ui.player->duration();
    ui.waveThread = std::thread([&ui, files, total] {
        std::vector<float> all;
        std::string err;
        for(const auto& f : files){
            std::vector<float> p;
            if(!computeWaveform(f, 2000, p, err, &ui.waveCancel)){
                continue;
            }
            // Le tracce più corte occupano solo la loro parte del brano.
            AudioFileReader r;
            std::string e2;
            const double dur = r.open(f, e2) ? r.info().seconds() : 0.0;
            const size_t used = total > 0 ? std::min<size_t>(2000, static_cast<size_t>(2000 * dur / total + 0.5)) : 2000;
            if(all.empty()){
                all.assign(2000, 0.0f);
            }
            for(size_t i = 0; i < used; ++i){
                all[i] = std::max(all[i], p[std::min<size_t>(1999, i * 2000 / std::max<size_t>(1, used))]);
            }
        }
        ui.wavePeaks = std::move(all);
        ui.waveDone = true;
    });
}

void MainWindow::refreshPlayerPanel(unsigned k)
{
    auto& ui = m_bt[k];
    const auto tracks = ui.player->tracks();
    if(tracks.empty()){
        ui.fileText = k == 1 ? "Nessuna traccia (fino a 8 canali: mono o stereo)" : "Nessuna base";
        ui.wave->setMessage(k == 1 ? "Carica le tracce: partono insieme, sincronizzate al campione"
                                   : "Carica una base: WAV, AIFF, FLAC, MP3, OGG");
    }
    else{
        const auto& i0 = tracks.front().info;
        char buf[160];
        std::snprintf(buf, sizeof buf, "  (%s, %u Hz%s, %s)", i0.format.c_str(), i0.sampleRate,
                      i0.sampleRate != m_engine.status().sampleRate && m_engine.isActive() ? " ricampionata" : "",
                      clockText(ui.player->duration()).c_str());
        ui.fileText = (k == 1 ? std::to_string(tracks.size()) + " tracce" : tracks.front().name) + buf;
        ui.wave->setMessage("");
    }
    ui.file->label(ui.fileText.c_str());
    if(ui.tracks){
        ui.tracksText.clear();
        for(const auto& t : tracks){
            if(!ui.tracksText.empty()){
                ui.tracksText += "   ";
            }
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

void MainWindow::applyPlayerRange(unsigned k)
{
    auto& ui = m_bt[k];
    ui.player->setRange(ui.start->value(), ui.end->value(), ui.loop->value() != 0);
    // Valori corretti dal lettore (limiti del brano).
    ui.start->value(ui.player->startPoint());
    ui.end->value(ui.player->endPoint() < ui.player->duration() - 1e-6 ? ui.player->endPoint() : 0.0);
}

void MainWindow::applyClickControls()
{
    auto& ck = m_cfg.click;
    ck.enabled = m_ckOn->value() != 0;
    ck.followPlayer = m_ckFollow->value() != 0;
    if(m_ckBpm->value() > 0.0){  // campo vuoto: resta il tempo di prima
        ck.bpm = static_cast<float>(std::clamp(m_ckBpm->value(), 30.0, 300.0));
    }
    ck.beatsPerBar = static_cast<unsigned>(std::max(0, m_ckMeter->value()) + 1);
    ck.accent = m_ckAccent->value() != 0;
    ck.levelDb = static_cast<float>(std::clamp(m_ckLevel->value(), -40.0, 0.0));
    ck.offsetSec = static_cast<float>(std::clamp(m_ckOffset->value(), 0.0, 10.0));
    m_ckBpm->value(ck.bpm);
    m_ckLevel->value(ck.levelDb);
    m_ckOffset->value(ck.offsetSec);
    m_engine.click().setSettings(ck);
    for(size_t b = 0; b < m_ckBeat.size(); ++b){
        if(b < ck.beatsPerBar){
            m_ckBeat[b]->show();
        }
        else{
            m_ckBeat[b]->hide();
        }
    }
    m_ckShownBeat = -2;
    std::string err;
    if(!saveConfig(m_paths.userConfig, m_cfg, err)){
        setStatus("Impostazioni del click non salvate: " + err);
    }
}

// Thread GUI, a ogni tick.
void MainWindow::updateBacking()
{
    for(unsigned k = 0; k < 2; ++k){
        auto& ui = m_bt[k];
        if(ui.waveDone.exchange(false)){
            if(ui.waveThread.joinable()){
                ui.waveThread.join();
            }
            ui.wave->setPeaks(std::move(ui.wavePeaks));
            ui.wave->setMessage("");
        }
    }
    if(m_pages->value() != m_screens[static_cast<size_t>(Screen::BackingTrack)]){
        return;
    }
    for(unsigned k = 0; k < 2; ++k){
        auto& ui = m_bt[k];
        auto* p = ui.player;
        const auto st = p->state();
        const double pos = p->position(), dur = p->duration();
        std::string t = st == BackingPlayer::State::Empty
                            ? "--:--.- / --:--.-"
                            : clockText(pos) + " / " + clockText(dur) + "  -" + clockText(p->endPoint() - pos);
        if(t != ui.timeText){
            ui.timeText = t;
            ui.time->label(ui.timeText.c_str());
            ui.time->redraw();
        }
        const bool playing = st == BackingPlayer::State::Playing;
        if(ui.play->showState(playing)){  // non durante un clic
            ui.play->label(playing ? "@||  PAUSA" : "@>  PLAY");
            ui.play->redraw();
        }
        ui.wave->setPosition(pos);
        ui.wave->setRange(p->startPoint(), p->endPoint() < dur - 1e-6 ? p->endPoint() : 0.0, p->loop());
    }
    const int beat = m_cfg.click.enabled ? m_engine.click().currentBeat() : -1;
    if(beat != m_ckShownBeat){
        m_ckShownBeat = beat;
        for(int b = 0; b < static_cast<int>(m_ckBeat.size()); ++b){
            m_ckBeat[static_cast<size_t>(b)]->color(b == beat ? (b == 0 && m_cfg.click.accent ? fl_rgb_color(240, 200, 40)
                                                                                              : fl_rgb_color(90, 200, 120))
                                                              : fl_rgb_color(45, 46, 50));
            m_ckBeat[static_cast<size_t>(b)]->redraw();
        }
    }
    m_btMeters->redraw();
}

// ---------------------------------------------------------------------------
// Fase 9: SONG PROFILES, SCENES, SETLIST
// ---------------------------------------------------------------------------
namespace {
constexpr unsigned kTransitions[] = {50, 100, 250, 500};

/**
 * @brief Neutralizza i comandi di formato di Fl_Browser.
 *
 * Le righe di Fl_Browser che iniziano con '@' sono comandi di formato.
 * @param s Testo da elaborare.
 * @return Testo utilizzabile nell'elenco.
 */
std::string browserText(const std::string& s)
{
    return "@." + s;
}

/**
 * @brief Chiede un nome all'utente.
 * @param question Domanda da mostrare.
 * @param def Testo iniziale.
 * @return Nome inserito, vuoto se annullato.
 */
std::string askName(const char* question, const std::string& def)
{
    const char* r = fl_input("%s", def.c_str(), question);
    if(!r){
        return {};
    }
    std::string n = r;
    while(!n.empty() && std::isspace(static_cast<unsigned char>(n.back()))){
        n.pop_back();
    }
    while(!n.empty() && std::isspace(static_cast<unsigned char>(n.front()))){
        n.erase(n.begin());
    }
    return n;
}

/**
 * @brief Indica se i due lettori usano gli stessi file.
 * @param a Primo lettore.
 * @param b Secondo lettore.
 * @return true se i due lettori usano gli stessi file, altrimenti false.
 */
bool sameFiles(const PlayerSetup& a, const PlayerSetup& b)
{
    return a.files == b.files;
}

/**
 * @brief Serializza il profilo per riconoscere le modifiche.
 *
 * Confronto delle modifiche: niente data di salvataggio, niente percorso base.
 * @param p Profilo del brano.
 * @return Testo JSON da confrontare.
 */
std::string comparable(SongProfile p)
{
    p.modified.clear();
    return profileToJson(p, {});
}

/**
 * @brief Crea un pulsante grande a levetta.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param label Etichetta del widget.
 * @param c Colore da usare.
 * @return Pulsante creato.
 */
LitButton* bigButton(int x, int y, int w, int h, const char* label, Fl_Color c)
{
    auto* b = new LitButton(x, y, w, h, label, c);
    b->type(FL_NORMAL_BUTTON);  // pulsante a pressione (l'accensione la decide il programma)
    b->labelsize(16);
    b->labelfont(FL_HELVETICA_BOLD);
    return b;
}
}  // namespace

float MainWindow::transitionSec() const
{
    return static_cast<float>(std::clamp(m_cfg.live.transitionMs, 50u, 500u)) / 1000.0f;
}

std::string MainWindow::selectedProfile() const
{
    const int v = m_pfList ? m_pfList->value() : 0;
    if(v <= 0){
        return {};
    }
    const char* t = m_pfList->text(v);
    return t && std::strlen(t) > 2 ? std::string(t + 2) : std::string();
}

// Stato attuale dell'applicazione come profilo (nome, LOCK e scene dal profilo aperto).
SongProfile MainWindow::captureProfile() const
{
    SongProfile p = m_cur;
    p.mixerJson = m_mixer.toJson();
    p.analyzer = m_cfg.analyzer;
    p.antiLarsen = m_cfg.antiLarsen;
    p.recording = m_cfg.recording;
    p.click = m_cfg.click;
    p.score = m_scoreSetup;
    for(unsigned k = 0; k < 2; ++k){
        const BackingPlayer* pl = m_bt[k].player;
        PlayerSetup& ps = k == 0 ? p.backing : p.multitrack;
        const auto tracks = pl->tracks();
        if(tracks.empty()){
            // File del profilo non trovati (disco esterno scollegato...): restano
            // nel profilo, così un salvataggio non li perde.
            const PlayerSetup& old = k == 0 ? m_cur.backing : m_cur.multitrack;
            SongProfile probe;
            (k == 0 ? probe.backing : probe.multitrack) = old;
            if(old.files.empty() || missingFiles(probe).empty()){
                ps = PlayerSetup{};
            }
            continue;
        }
        ps.files.clear();
        for(const auto& t : tracks){
            ps.files.push_back(t.path);
        }
        ps.startSec = std::round(pl->startPoint() * 1000.0) / 1000.0;
        const double end = pl->endPoint();
        ps.endSec = end < pl->duration() - 1e-6 ? std::round(end * 1000.0) / 1000.0 : 0.0;
        ps.loop = pl->loop();
    }
    return p;
}

SceneData MainWindow::captureScene(const std::string& name) const
{
    const auto p = captureProfile();
    SceneData sc;
    sc.name = name;
    sc.mixerJson = p.mixerJson;
    sc.click = p.click;
    sc.backing = p.backing;
    sc.multitrack = p.multitrack;
    sc.backing.files.clear();  // i file sono del brano, la scena ricorda solo i punti
    sc.multitrack.files.clear();
    return sc;
}

void MainWindow::markProfileSaved()
{
    m_savedJson = comparable(captureProfile());
    m_dirty = false;
    if(m_pfList){
        m_pfList->deselect();  // la lista evidenzia il profilo aperto
    }
    refreshProfileInfo();
}

// Mixer e monitor con la rampa della transizione scelta (50-500 ms).
void MainWindow::applyMixerState(const std::string& mixerJson, bool keepStage)
{
    if(mixerJson.empty()){
        return;
    }
    // Le scene cambiano livelli e routing, non cosa è collegato né dove sta.
    std::vector<ChannelStrip> before;
    if(keepStage){
        for(size_t g = 0; g < m_mixer.stripCount(); ++g){
            before.push_back(m_mixer.strip(g));
        }
    }
    std::string err;
    if(!m_mixer.fromJson(mixerJson, err)){
        setStatus("Mixer del profilo non applicato: " + err);
        return;
    }
    for(size_t g = 0; g < before.size() && g < m_mixer.stripCount(); ++g){
        auto& s = m_mixer.strip(g);
        s.label = before[g].label;
        s.source = before[g].source;
        s.stageX = before[g].stageX;
        s.stageY = before[g].stageY;
    }
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        m_fbAuto[b].reset();  // le bande del profilo non sono "automatiche"
    }
    m_rampSec = transitionSec();
    rebuildMixerStrips();
    rebuildMonitorStrips();
    refreshEqPanel();
    refreshMonitorPanel();
    m_rampSec = 0.01f;
}

// Riporta nei controlli le impostazioni di m_cfg (FFT, anti-Larsen, registrazione, click).
void MainWindow::applySettingsFromConfig()
{
    m_fftSize->value(nearestIndex(kFftSizes, m_cfg.analyzer.fftSize));
    m_fftAvg->value(nearestIndex(kAvgChoices, m_cfg.analyzer.averagingMs));
    m_fftHold->value(nearestIndex(kHoldChoices, m_cfg.analyzer.peakHoldSec));
    applyAnalyzerControls();
    const auto& al = m_cfg.antiLarsen;
    m_alMode->value(static_cast<int>(al.mode));
    m_alSens->value(al.sensitivity < 0.34f ? 0 : al.sensitivity > 0.66f ? 2
                                                                        : 1);
    m_alMaxFilters->value(std::clamp(static_cast<int>(al.maxAutoFilters), 1, 8) - 1);
    static const float kCuts[] = {-6, -9, -12, -15, -18, -24, -30};
    int cut = 0;
    for(int i = 0; i < 7; ++i){
        if(std::fabs(kCuts[i] - al.maxCutDb) < std::fabs(kCuts[cut] - al.maxCutDb)){
            cut = i;
        }
    }
    m_alMaxCut->value(cut);
    applyAntiLarsenControls();
    if(!m_recording){
        for(size_t i = 0; i < std::size(kRecFormats); ++i){
            if(kRecFormats[i] == m_cfg.recording.format){
                m_recFormat->value(static_cast<int>(i));
            }
        }
        m_recInputs->value(m_cfg.recording.inputs);
        m_recMaster->value(m_cfg.recording.master);
        m_recMonitors->value(m_cfg.recording.monitors);
        m_recBacking->value(m_cfg.recording.backing);
        m_recClick->value(m_cfg.recording.click);
    }
    const auto& ck = m_cfg.click;
    m_ckOn->value(ck.enabled);
    m_ckFollow->value(ck.followPlayer);
    m_ckBpm->value(ck.bpm);
    m_ckMeter->value(static_cast<int>(std::clamp(ck.beatsPerBar, 1u, 12u)) - 1);
    m_ckAccent->value(ck.accent);
    m_ckLevel->value(ck.levelDb);
    m_ckOffset->value(ck.offsetSec);
    applyClickControls();  // salva anche la configurazione
}

// I pannelli BACKING TRACK seguono lo slot attivo del motore.
void MainWindow::followActiveSlot()
{
    for(unsigned k = 0; k < 2; ++k){
        auto& ui = m_bt[k];
        BackingPlayer* p = k == 0 ? &m_engine.backing() : &m_engine.multitrack();
        if(ui.player == p){
            continue;
        }
        ui.waveCancel = true;
        if(ui.waveThread.joinable()){
            ui.waveThread.join();
        }
        ui.player = p;
        startWaveform(k);
        refreshPlayerPanel(k);
    }
}

// Cambio di brano: le basi vanno nello slot non attivo (o ci sono già, se
// precaricate), poi lo slot diventa attivo e il brano precedente si dissolve.
void MainWindow::applyProfile(const SongProfile& p)
{
    const int target = 1 - m_engine.activeSlot();
    std::string warn;
    const bool preloaded = m_preload.ready && m_preload.name == p.name && sameFiles(m_preload.backing, p.backing) &&
                           sameFiles(m_preload.multitrack, p.multitrack);
    for(unsigned k = 0; k < 2; ++k){
        BackingPlayer& pl = k == 0 ? m_engine.backingSlot(target) : m_engine.multitrackSlot(target);
        const PlayerSetup& ps = k == 0 ? p.backing : p.multitrack;
        if(!preloaded){
            std::vector<std::filesystem::path> files;
            std::error_code ec;
            for(const auto& f : ps.files){
                if(std::filesystem::is_regular_file(f, ec)){
                    files.push_back(f);
                }
                else{
                    warn += (warn.empty() ? "" : ", ") + f.filename().string() + " mancante";
                }
            }
            if(files.empty()){
                pl.unload();
            }
            else{
                std::string err, w;
                if(!pl.load(files, err, &w)){
                    warn += (warn.empty() ? "" : ", ") + err;
                }
            }
        }
        if(pl.state() != BackingPlayer::State::Empty){
            pl.setRange(ps.startSec, ps.endSec, ps.loop);
            pl.stop();  // al punto di inizio, fermo
        }
    }
    m_preload = Preload{};
    m_engine.setActiveSlot(target, transitionSec());
    m_switchedAt = std::chrono::steady_clock::now();
    followActiveSlot();

    m_cfg.analyzer = p.analyzer;
    m_cfg.antiLarsen = p.antiLarsen;
    m_cfg.recording = p.recording;
    m_cfg.click = p.click;
    applySettingsFromConfig();
    m_btAutoName = {};  // i nomi delle tracce sono quelli salvati nel profilo
    applyMixerState(p.mixerJson);
    // Spartito del brano (o nessuno).
    m_scoreSetup = p.score;
    if(p.score.file.empty()){
        clearScore();
    }
    else if(!loadScoreFile(p.score.file, true)){
        clearScore();
        warn += (warn.empty() ? "" : ", ") + p.score.file.filename().string() + " non letto";
    }
    m_scoreSetup.follow = p.score.follow;
    refreshScorePanel();
    readScoreControls();

    m_cur = p;
    m_haveProfile = true;
    m_cfg.live.lastProfile = p.name;
    std::string err;
    saveConfig(m_paths.userConfig, m_cfg, err);
    markProfileSaved();
    if(p.autoPlay){
        if(m_engine.backing().state() != BackingPlayer::State::Empty){
            m_engine.backing().play();
        }
        if(m_engine.multitrack().state() != BackingPlayer::State::Empty){
            m_engine.multitrack().play();
        }
    }
    refreshScenes();
    refreshSetlist();
    setStatus("Brano: " + p.name + (preloaded ? " (precaricato)" : "") + (warn.empty() ? "" : "  | " + warn));
}

void MainWindow::applyScene(size_t index)
{
    if(!m_haveProfile || index >= m_cur.scenes.size()){
        return;
    }
    const SceneData sc = m_cur.scenes[index];
    m_cfg.click = sc.click;
    applySettingsFromConfig();
    applyMixerState(sc.mixerJson, true);
    for(unsigned k = 0; k < 2; ++k){
        BackingPlayer* pl = m_bt[k].player;
        if(pl->state() == BackingPlayer::State::Empty){
            continue;
        }
        const PlayerSetup& ps = k == 0 ? sc.backing : sc.multitrack;
        pl->setRange(ps.startSec, ps.endSec, ps.loop);
        if(pl->state() != BackingPlayer::State::Playing){
            pl->seek(pl->startPoint());
        }
        refreshPlayerPanel(k);
    }
    m_cur.activeScene = static_cast<int>(index);
    refreshScenes();
    setStatus("Scena: " + sc.name);
}

// Prima di lasciare un profilo modificato: salva (autosalvataggio) o chiede.
bool MainWindow::confirmLeaveProfile()
{
    if(!m_haveProfile || !m_dirty || m_cur.locked){
        return true;
    }
    if(m_cfg.live.autosave){
        return saveProfile(true) || true;
    }
    const int r = fl_choice("Il profilo %s ha modifiche non salvate.", "Annulla", "Salva", "Scarta", m_cur.name.c_str());
    if(r == 0){
        return false;
    }
    if(r == 1){
        return saveProfile(false);
    }
    return true;
}

bool MainWindow::openProfile(const std::string& name)
{
    SongProfile p;
    std::string err;
    std::vector<std::string> warn;
    if(!m_profiles->load(name, p, err, &warn)){
        setStatus("Profilo non caricato: " + err);
        return false;
    }
    applyProfile(p);
    if(!warn.empty()){
        setStatus("Brano " + p.name + ": " + warn.front() + (warn.size() > 1 ? " (+altri)" : ""));
    }
    refreshProfileList();
    return true;
}

bool MainWindow::saveProfile(bool quiet)
{
    if(!m_haveProfile){
        return false;
    }
    SongProfile p = captureProfile();
    std::string err;
    if(!m_profiles->save(p, err)){
        if(!quiet || !m_cur.locked){
            setStatus("Profilo non salvato: " + err);
        }
        return false;
    }
    m_profiles->load(p.name, m_cur, err);
    markProfileSaved();
    if(!quiet){
        setStatus("Profilo salvato: " + p.name);
    }
    refreshProfileList();
    return true;
}

Fl_Group* MainWindow::buildProfiles(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::SongProfiles)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    if(!m_profiles){
        m_profiles = std::make_unique<ProfileStore>(m_paths.profiles / "Songs");
    }
    if(!m_setlists){
        m_setlists = std::make_unique<SetlistStore>(m_paths.setlists);
    }

    sectionTitle(x + 10, y + 6, 340, "PROFILI DEI BRANI");
    m_pfList = new Fl_Hold_Browser(x + 10, y + 34, 340, h - 44);
    m_pfList->textsize(15);
    m_pfList->callback([](Fl_Widget*, void* d) {
        if(Fl::event_clicks()){  // doppio clic: apre il brano
            auto* self = static_cast<MainWindow*>(d);
            const auto n = self->selectedProfile();
            if(!n.empty() && self->confirmLeaveProfile()){
                self->openProfile(n);
            }
        }
    },
                       this);

    const int bx = x + 370;
    m_pfTitle = new Fl_Box(bx, y + 6, w - bx - 10, 40);
    m_pfTitle->labelsize(24);
    m_pfTitle->labelfont(FL_HELVETICA_BOLD);
    m_pfTitle->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    /**
     * @brief Descrizione di un pulsante e della sua azione.
     */
    typedef struct B
    {
        const char* label;
        const char* tip;
        void (*fn)(MainWindow*);
    } B;
    static const B buttons[] = {
        {"CARICA", "Apre il brano selezionato (doppio clic nella lista)",
         [](MainWindow* s) {
             const auto n = s->selectedProfile();
             if(n.empty()){
                 return s->setStatus("Seleziona un profilo nella lista");
             }
             if(s->confirmLeaveProfile()){
                 s->openProfile(n);
             }
         }},
        {"SALVA", "Salva lo stato attuale nel profilo aperto (copia di sicurezza in Backup/)",
         [](MainWindow* s) {
             if(!s->m_haveProfile){
                 return s->setStatus("Nessun profilo aperto: usa NUOVO o SALVA CON NOME");
             }
             s->saveProfile(false);
         }},
        {"NUOVO", "Crea un profilo dallo stato attuale (mixer, monitor, EQ, basi, click...)",
         [](MainWindow* s) {
             const auto n = askName("Nome del nuovo brano:", "");
             if(n.empty()){
                 return;
             }
             SongProfile p = s->captureProfile();
             p.scenes.clear();
             p.activeScene = -1;
             p.locked = false;
             p.autoPlay = false;
             std::string err;
             if(!s->m_profiles->saveAs(p, n, err)){
                 return s->setStatus(err);
             }
             s->m_cur = p;
             s->m_haveProfile = true;
             s->m_cfg.live.lastProfile = p.name;
             s->markProfileSaved();
             s->refreshProfileList();
             s->refreshScenes();
             s->setStatus("Nuovo profilo: " + p.name);
         }},
        {"SALVA CON NOME", "Salva lo stato attuale come nuovo profilo (non sovrascrive)",
         [](MainWindow* s) {
             const auto n = askName("Salva con nome:", s->m_haveProfile ? s->m_cur.name + " copia" : "");
             if(n.empty()){
                 return;
             }
             SongProfile p = s->captureProfile();
             std::string err;
             if(!s->m_profiles->saveAs(p, n, err)){
                 return s->setStatus(err);
             }
             s->m_cur = p;
             s->m_haveProfile = true;
             s->m_cfg.live.lastProfile = p.name;
             s->markProfileSaved();
             s->refreshProfileList();
             s->setStatus("Profilo salvato come " + p.name);
         }},
        {"DUPLICA", "Copia il profilo selezionato con un altro nome",
         [](MainWindow* s) {
             const auto src = s->selectedProfile();
             if(src.empty()){
                 return s->setStatus("Seleziona un profilo nella lista");
             }
             const auto n = askName("Nome della copia:", src + " copia");
             std::string err;
             if(n.empty()){
                 return;
             }
             if(!s->m_profiles->duplicate(src, n, err)){
                 return s->setStatus(err);
             }
             s->refreshProfileList();
         }},
        {"RINOMINA", "Rinomina il profilo selezionato (aggiorna le scalette aperte)",
         [](MainWindow* s) {
             const auto src = s->selectedProfile();
             if(src.empty()){
                 return s->setStatus("Seleziona un profilo nella lista");
             }
             const auto n = askName("Nuovo nome:", src);
             std::string err;
             if(n.empty()){
                 return;
             }
             if(!s->m_profiles->rename(src, n, err)){
                 return s->setStatus(err);
             }
             const auto real = sanitizeSessionName(n);
             if(s->m_haveProfile && s->m_cur.name == src){
                 s->m_cur.name = real;
                 s->m_cfg.live.lastProfile = real;
             }
             for(auto& song : s->m_setlist.songs){
                 if(song == src){
                     song = real;
                     s->m_setlistDirty = true;
                 }
             }
             s->refreshProfileList();
             s->refreshSetlist();
         }},
        {"ELIMINA", "Elimina il profilo selezionato (spostato in Backup/, recuperabile)",
         [](MainWindow* s) {
             const auto n = s->selectedProfile();
             if(n.empty()){
                 return s->setStatus("Seleziona un profilo nella lista");
             }
             if(fl_choice("Eliminare il profilo %s?\n(Il file viene spostato in Backup/.)", "Annulla", "Elimina", nullptr,
                          n.c_str()) != 1){
                 return;
             }
             std::string err;
             if(!s->m_profiles->remove(n, err)){
                 return s->setStatus(err);
             }
             if(s->m_haveProfile && s->m_cur.name == n){
                 s->m_haveProfile = false;
             }
             s->refreshProfileList();
             s->refreshProfileInfo();
             s->refreshScenes();
         }},
        {"ESPORTA", "Copia il profilo selezionato con le sue basi in una cartella",
         [](MainWindow* s) {
             const auto n = s->selectedProfile();
             if(n.empty()){
                 return s->setStatus("Seleziona un profilo nella lista");
             }
             Fl_Native_File_Chooser fc;
             fc.title("Cartella di destinazione");
             fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
             if(fc.show() != 0 || !fc.filename() || !*fc.filename()){
                 return;
             }
             std::filesystem::path out;
             std::string err;
             if(!s->m_profiles->exportTo(n, fc.filename(), out, err)){
                 return s->setStatus("Esportazione non riuscita: " + err);
             }
             s->setStatus("Profilo esportato in " + out.string());
         }},
        {"IMPORTA", "Importa un profilo esportato (con le basi accanto, in Audio/)",
         [](MainWindow* s) {
             Fl_Native_File_Chooser fc;
             fc.title("Profilo da importare");
             fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
             fc.filter("Profilo\t*.json");
             if(fc.show() != 0 || !fc.filename() || !*fc.filename()){
                 return;
             }
             std::string name, err;
             if(!s->m_profiles->importFrom(fc.filename(), name, err)){
                 return s->setStatus("Importazione non riuscita: " + err);
             }
             s->refreshProfileList();
             s->setStatus("Profilo importato: " + name);
         }},
    };
    int by = y + 56;
    for(size_t i = 0; i < std::size(buttons); ++i){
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
        },
                    const_cast<B*>(&buttons[i]));
    }
    by += 3 * 46 + 6;
    m_pfLock = new LitButton(bx, by, 164, 40, "LOCK", fl_rgb_color(230, 70, 60));
    m_pfLock->labelfont(FL_HELVETICA_BOLD);
    m_pfLock->tooltip("Profilo bloccato: niente salvataggi (nemmeno automatici), rinomina o eliminazione");
    m_pfLock->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if(!s->m_haveProfile){
            s->m_pfLock->value(0);
            return s->setStatus("Nessun profilo aperto");
        }
        std::string err;
        const bool lock = !s->m_cur.locked;
        if(lock && s->m_dirty){
            s->saveProfile(true);  // le ultime modifiche entrano nel profilo bloccato
        }
        if(!s->m_profiles->setLocked(s->m_cur.name, lock, err)){
            return s->setStatus(err);
        }
        s->m_profiles->load(s->m_cur.name, s->m_cur, err);
        s->markProfileSaved();
        s->refreshProfileList();
    },
                       this);

    m_pfTrans = new Fl_Choice(bx + 300, by + 6, 110, 30, "Transizione");
    for(unsigned t : kTransitions){
        m_pfTrans->add((std::to_string(t) + " ms").c_str());
    }
    m_pfTrans->value(nearestIndex(kTransitions, m_cfg.live.transitionMs));
    m_pfTrans->tooltip("Durata del passaggio di volumi, mandate e basi al cambio di scena o di brano");
    m_pfAutoPlay = new Fl_Check_Button(bx + 420, by + 6, 200, 30, "Base in AUTOPLAY");
    m_pfAutoPlay->tooltip("La base del brano parte da sola quando il brano viene richiamato");
    by += 46;
    m_pfAutosave = new Fl_Check_Button(bx, by, 240, 30, "Salvataggio automatico ogni");
    m_pfAutosave->value(m_cfg.live.autosave);
    m_pfAutosaveSec = new Fl_Value_Input(bx + 246, by, 60, 30);
    m_pfAutosaveSec->range(15, 600);
    m_pfAutosaveSec->step(5);
    m_pfAutosaveSec->when(FL_WHEN_RELEASE | FL_WHEN_ENTER_KEY);  // valori limitati solo a numero completo
    m_pfAutosaveSec->value(m_cfg.live.autosaveSec);
    auto* sec = new Fl_Box(bx + 310, by, 30, 30, "s");
    sec->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    auto liveCb = [](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        auto& l = s->m_cfg.live;
        l.transitionMs = kTransitions[std::clamp(s->m_pfTrans->value(), 0, 3)];
        l.autosave = s->m_pfAutosave->value() != 0;
        l.autosaveSec = static_cast<unsigned>(std::clamp(s->m_pfAutosaveSec->value(), 15.0, 600.0));
        s->m_pfAutosaveSec->value(l.autosaveSec);
        std::string err;
        if(!saveConfig(s->m_paths.userConfig, s->m_cfg, err)){
            s->setStatus("Impostazioni non salvate: " + err);
        }
    };
    for(Fl_Widget* wd : std::initializer_list<Fl_Widget*>{m_pfTrans, m_pfAutosave, m_pfAutosaveSec}){
        wd->callback(liveCb, this);
    }
    m_pfAutoPlay->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if(s->m_haveProfile){
            s->m_cur.autoPlay = s->m_pfAutoPlay->value() != 0;  // il profilo risulta modificato
        }
    },
                           this);
    by += 44;
    m_pfInfo = new Fl_Box(bx, by, w - bx - 10, y + h - by - 10);
    m_pfInfo->box(FL_RFLAT_BOX);
    m_pfInfo->color(kCardColor);
    m_pfInfo->labelfont(FL_COURIER);
    m_pfInfo->labelsize(14);
    m_pfInfo->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_CLIP);
    g->resizable(m_pfInfo);
    g->end();
    refreshProfileList();
    refreshProfileInfo();
    return g;
}

void MainWindow::refreshProfileList()
{
    if(!m_pfList){
        return;
    }
    const auto sel = selectedProfile();
    m_pfList->clear();
    int line = 0, i = 0;
    for(const auto& n : m_profiles->list()){
        ++i;
        const bool open = m_haveProfile && n == m_cur.name;
        m_pfList->add(((open ? "> " : "  ") + n).c_str());
        if(n == sel || (sel.empty() && open)){
            line = i;
        }
    }
    if(line){
        m_pfList->value(line);
    }
    // Elenco per l'aggiunta alla scaletta.
    if(m_slAdd){
        m_slAddNames = m_profiles->list();
        fillChoice(m_slAdd, m_slAddNames, m_slAdd->value());
    }
    refreshProfileInfo();
}

void MainWindow::refreshProfileInfo()
{
    if(!m_pfInfo){
        return;
    }
    m_pfTitleText = m_haveProfile ? m_cur.name + (m_dirty ? "  *" : "") : "Nessun profilo aperto";
    m_pfTitle->label(m_pfTitleText.c_str());
    m_pfTitle->labelcolor(m_haveProfile && m_cur.locked ? fl_rgb_color(230, 90, 80) : fl_rgb_color(235, 235, 235));
    m_pfLock->value(m_haveProfile && m_cur.locked);
    m_pfAutoPlay->value(m_haveProfile && m_cur.autoPlay);
    std::string t;
    if(!m_haveProfile){
        t = "Crea un profilo con NUOVO: memorizza mixer, Master, monitor, routing,\n"
            "EQ e notch, basi (file, punti, loop), click, FFT, anti-Larsen e\n"
            "registrazione. Doppio clic su un brano per richiamarlo.";
    }
    else{
        auto line = [&](const std::string& a, const std::string& b) { t += a + std::string(a.size() < 14 ? 14 - a.size() : 0, ' ') + b + "\n"; };
        line("Stato", m_cur.locked ? "BLOCCATO (LOCK)" : m_dirty ? "modificato, non salvato"
                                                                 : "salvato");
        line("Salvato il", m_cur.modified.empty() ? "-" : m_cur.modified);
        line("Scene", std::to_string(m_cur.scenes.size()));
        line("Click", std::to_string(static_cast<int>(m_cur.click.bpm)) + " BPM, " + std::to_string(m_cur.click.beatsPerBar) + "/4" +
                          (m_cur.click.enabled ? "" : " (spento)"));
        auto files = [](const PlayerSetup& ps) {
            std::string s;
            for(const auto& f : ps.files){
                s += (s.empty() ? "" : ", ") + f.filename().string();
            }
            return s.empty() ? std::string("-") : s;
        };
        line("Base", files(m_cur.backing));
        line("Multitraccia", files(m_cur.multitrack));
        const auto miss = missingFiles(m_cur);
        if(!miss.empty()){
            line("MANCANTI", std::to_string(miss.size()) + " file (es. " + miss.front().string() + ")");
        }
        line("Copie", std::to_string(m_profiles->backups(m_cur.name).size()) + " in " + (m_profiles->dir() / "Backup").string());
        line("File", m_profiles->fileOf(m_cur.name).string());
    }
    m_pfInfoText = t;
    m_pfInfo->label(m_pfInfoText.c_str());
    if(auto* p = m_pfInfo->parent()){
        p->redraw();
    }
}

Fl_Group* MainWindow::buildScenes(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Scenes)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    m_scTitle = new Fl_Box(x + 10, y + 6, w - 20, 34);
    m_scTitle->labelsize(20);
    m_scTitle->labelfont(FL_HELVETICA_BOLD);
    m_scTitle->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    m_scList = new Fl_Hold_Browser(x + 10, y + 46, 300, h - 56);
    m_scList->textsize(15);
    m_scList->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if(Fl::event_clicks() && s->m_scList->value() > 0){
            s->applyScene(static_cast<size_t>(s->m_scList->value() - 1));
        }
    },
                       this);

    auto sel = [](MainWindow* s) { return s->m_scList->value() - 1; };
    /**
     * @brief Descrizione di un pulsante e della sua azione.
     */
    typedef struct B
    {
        const char* label;
        const char* tip;
        void (*fn)(MainWindow*, int);
    } B;
    static const B buttons[] = {
        {"NUOVA", "Memorizza lo stato attuale come nuova scena del brano",
         [](MainWindow* s, int) {
             if(!s->m_haveProfile){
                 return s->setStatus("Apri o crea prima un profilo (SONG PROFILES)");
             }
             const auto n = askName("Nome della scena:", "SCENA " + std::to_string(s->m_cur.scenes.size() + 1));
             if(n.empty()){
                 return;
             }
             s->m_cur.scenes.push_back(s->captureScene(n));
             s->m_cur.activeScene = static_cast<int>(s->m_cur.scenes.size()) - 1;
             s->refreshScenes();
         }},
        {"AGGIORNA", "Sostituisce la scena selezionata con lo stato attuale",
         [](MainWindow* s, int i) {
             if(i < 0){
                 return s->setStatus("Seleziona una scena");
             }
             s->m_cur.scenes[static_cast<size_t>(i)] = s->captureScene(s->m_cur.scenes[static_cast<size_t>(i)].name);
             s->refreshScenes();
         }},
        {"RICHIAMA", "Applica la scena selezionata (con la transizione scelta)",
         [](MainWindow* s, int i) {
             if(i >= 0){
                 s->applyScene(static_cast<size_t>(i));
             }
         }},
        {"RINOMINA", "Rinomina la scena selezionata",
         [](MainWindow* s, int i) {
             if(i < 0){
                 return;
             }
             const auto n = askName("Nuovo nome della scena:", s->m_cur.scenes[static_cast<size_t>(i)].name);
             if(!n.empty()){
                 s->m_cur.scenes[static_cast<size_t>(i)].name = n;
             }
             s->refreshScenes();
         }},
        {"ELIMINA", "Elimina la scena selezionata",
         [](MainWindow* s, int i) {
             if(i < 0){
                 return;
             }
             if(fl_choice("Eliminare la scena %s?", "Annulla", "Elimina", nullptr, s->m_cur.scenes[static_cast<size_t>(i)].name.c_str()) != 1){
                 return;
             }
             s->m_cur.scenes.erase(s->m_cur.scenes.begin() + i);
             s->m_cur.activeScene = -1;
             s->refreshScenes();
         }},
        {"SU", "Sposta la scena prima",
         [](MainWindow* s, int i) {
             if(i <= 0){
                 return;
             }
             std::swap(s->m_cur.scenes[static_cast<size_t>(i)], s->m_cur.scenes[static_cast<size_t>(i - 1)]);
             s->m_cur.activeScene = -1;
             s->refreshScenes();
             s->m_scList->value(i);
         }},
        {"GIU'", "Sposta la scena dopo",
         [](MainWindow* s, int i) {
             if(i < 0 || i + 1 >= static_cast<int>(s->m_cur.scenes.size())){
                 return;
             }
             std::swap(s->m_cur.scenes[static_cast<size_t>(i)], s->m_cur.scenes[static_cast<size_t>(i + 1)]);
             s->m_cur.activeScene = -1;
             s->refreshScenes();
             s->m_scList->value(i + 2);
         }},
    };
    const int bx = x + 324;
    // Passo dei pulsanti: 106 px, meno se la finestra è stretta (tutti visibili).
    const int nb = static_cast<int>(std::size(buttons));
    const int step = std::min(106, (x + w - 10 - bx + 6) / nb);
    for(size_t i = 0; i < std::size(buttons); ++i){
        auto* b = new Fl_Button(bx + static_cast<int>(i) * step, y + 46, step - 6, 36, buttons[i].label);
        b->labelfont(FL_HELVETICA_BOLD);
        if(step < 100){
            b->labelsize(12);
        }
        b->tooltip(buttons[i].tip);
        b->callback([](Fl_Widget* wd, void* d) {
            auto* self = static_cast<MainWindow*>(wd->window());
            const int i = self->m_scList->value() - 1;
            static_cast<const B*>(d)->fn(self, self->m_haveProfile ? i : -1);
        },
                    const_cast<B*>(&buttons[i]));
    }
    (void)sel;

    // Pulsanti grandi: una scena per pulsante, più PREV/NEXT.
    const int gy = y + 100, gw = w - (bx - x) - 10;
    const int bw = (gw - 3 * 10) / 4, bh = std::clamp((h - 100 - 90) / 2 - 10, 60, 140);
    for(unsigned i = 0; i < kSceneButtons; ++i){
        auto* b = bigButton(bx + static_cast<int>(i % 4) * (bw + 10), gy + static_cast<int>(i / 4) * (bh + 10), bw, bh, "",
                            fl_rgb_color(240, 150, 40));
        b->labelsize(20);
        b->callback([](Fl_Widget* wd, void* d) {
            static_cast<MainWindow*>(wd->window())->applyScene(reinterpret_cast<uintptr_t>(d));
        },
                    reinterpret_cast<void*>(static_cast<uintptr_t>(i)));
        m_scBig[i] = b;
    }
    const int ny = gy + 2 * (bh + 10);
    auto* prev = bigButton(bx, ny, bw * 2 + 10, 70, "@<  SCENA PRECEDENTE", fl_rgb_color(110, 170, 240));
    auto* next = bigButton(bx + 2 * (bw + 10), ny, bw * 2 + 10, 70, "SCENA SUCCESSIVA  @>", fl_rgb_color(110, 170, 240));
    prev->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if(s->m_haveProfile && !s->m_cur.scenes.empty()){
            s->applyScene(static_cast<size_t>(std::max(0, s->m_cur.activeScene - 1)));
        }
    },
                   this);
    next->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if(s->m_haveProfile && !s->m_cur.scenes.empty()){
            s->applyScene(static_cast<size_t>(std::min(static_cast<int>(s->m_cur.scenes.size()) - 1, s->m_cur.activeScene + 1)));
        }
    },
                   this);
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

void MainWindow::refreshScenes()
{
    if(!m_scList){
        return;
    }
    m_scTitleText = m_haveProfile ? "Scene di: " + m_cur.name : "Nessun profilo aperto (SONG PROFILES)";
    m_scTitle->label(m_scTitleText.c_str());
    const int keep = m_scList->value();
    m_scList->clear();
    const auto& sc = m_cur.scenes;
    for(size_t i = 0; m_haveProfile && i < sc.size(); ++i){
        m_scList->add(browserText((static_cast<int>(i) == m_cur.activeScene ? "> " : "  ") + std::to_string(i + 1) + ". " + sc[i].name).c_str());
    }
    if(keep > 0 && keep <= m_scList->size()){
        m_scList->value(keep);
    }
    for(unsigned i = 0; i < kSceneButtons; ++i){
        auto* b = m_scBig[i];
        if(m_haveProfile && i < sc.size()){
            m_scBigText[i] = menuText(sc[i].name);
            b->label(sc[i].name.c_str());
            b->copy_label(sc[i].name.c_str());
            b->value(static_cast<int>(i) == m_cur.activeScene);
            b->activate();
        }
        else{
            b->label("");
            b->value(0);
            b->deactivate();
        }
    }
    if(auto* p = m_scList->parent()){
        p->redraw();
    }
}

Fl_Group* MainWindow::buildSetlist(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Setlist)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);

    // Colonna 1: file delle scalette.
    sectionTitle(x + 10, y + 6, 240, "SCALETTE");
    m_slFiles = new Fl_Hold_Browser(x + 10, y + 34, 240, h - 34 - 150);
    m_slFiles->textsize(14);
    /**
     * @brief Descrizione di un pulsante e della sua azione.
     */
    typedef struct B
    {
        const char* label;
        void (*fn)(MainWindow*);
    } B;
    auto fileName = [](MainWindow* s) -> std::string {
        const int v = s->m_slFiles->value();
        const char* t = v > 0 ? s->m_slFiles->text(v) : nullptr;
        return t && std::strlen(t) > 2 ? std::string(t + 2) : std::string();
    };
    (void)fileName;
    static const B fileButtons[] = {
        {"NUOVA",
         [](MainWindow* s) {
             const auto n = askName("Nome della scaletta:", "");
             if(n.empty()){
                 return;
             }
             if(s->m_setlists->exists(n)){
                 return s->setStatus("Esiste già una scaletta con questo nome: " + sanitizeSessionName(n));
             }
             Setlist fresh;
             fresh.name = sanitizeSessionName(n);
             std::string err;
             if(!s->m_setlists->save(fresh, err)){
                 return s->setStatus(err);
             }
             s->m_setlist = fresh;
             s->m_songIdx = -1;
             s->m_setlistDirty = false;
             s->rememberSetlist();
             s->refreshSetlistFiles();
             s->refreshSetlist();
         }},
        {"APRI",
         [](MainWindow* s) {
             const int v = s->m_slFiles->value();
             const char* t = v > 0 ? s->m_slFiles->text(v) : nullptr;
             if(!t || std::strlen(t) <= 2){
                 return s->setStatus("Seleziona una scaletta");
             }
             Setlist sl;
             std::string err;
             if(!s->m_setlists->load(t + 2, sl, err)){
                 return s->setStatus(err);
             }
             s->m_setlist = sl;
             s->m_songIdx = -1;
             s->m_setlistDirty = false;
             s->m_preload = Preload{};
             s->rememberSetlist();
             s->refreshSetlistFiles();
             s->refreshSetlist();
         }},
        {"SALVA",
         [](MainWindow* s) {
             if(s->m_setlist.name.empty()){
                 const auto n = askName("Nome della scaletta:", "");
                 if(n.empty()){
                     return;
                 }
                 if(s->m_setlists->exists(n)){
                     return s->setStatus("Esiste già una scaletta con questo nome: " + sanitizeSessionName(n));
                 }
                 s->m_setlist.name = sanitizeSessionName(n);
             }
             std::string err;
             if(!s->m_setlists->save(s->m_setlist, err)){
                 return s->setStatus(err);
             }
             s->m_setlistDirty = false;
             s->rememberSetlist();
             s->refreshSetlistFiles();
             s->refreshSetlist();
             s->setStatus("Scaletta salvata: " + s->m_setlist.name);
         }},
        {"RINOMINA",
         [](MainWindow* s) {
             if(s->m_setlist.name.empty()){
                 return;
             }
             const auto n = askName("Nuovo nome della scaletta:", s->m_setlist.name);
             std::string err;
             if(n.empty()){
                 return;
             }
             if(!s->m_setlists->rename(s->m_setlist.name, n, err)){
                 return s->setStatus(err);
             }
             s->m_setlist.name = sanitizeSessionName(n);
             s->rememberSetlist();
             s->refreshSetlistFiles();
             s->refreshSetlist();
         }},
        {"ELIMINA",
         [](MainWindow* s) {
             if(s->m_setlist.name.empty()){
                 return;
             }
             if(fl_choice("Eliminare la scaletta %s?\n(I profili dei brani restano.)", "Annulla", "Elimina", nullptr,
                          s->m_setlist.name.c_str()) != 1){
                 return;
             }
             std::string err;
             if(!s->m_setlists->remove(s->m_setlist.name, err)){
                 return s->setStatus(err);
             }
             s->m_setlist = Setlist{};
             s->m_songIdx = -1;
             s->refreshSetlistFiles();
             s->refreshSetlist();
         }},
        {"ESPORTA PROGETTO",
         [](MainWindow* s) {
             if(s->m_setlist.songs.empty()){
                 return s->setStatus("Scaletta vuota");
             }
             Fl_Native_File_Chooser fc;
             fc.title("Cartella di destinazione del progetto");
             fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
             if(fc.show() != 0 || !fc.filename() || !*fc.filename()){
                 return;
             }
             std::filesystem::path out;
             std::string err;
             if(!s->m_setlists->exportProject(s->m_setlist, *s->m_profiles, fc.filename(), out, err)){
                 return s->setStatus("Esportazione non riuscita: " + err);
             }
             s->setStatus("Progetto esportato in " + out.string());
         }},
    };
    for(size_t i = 0; i < std::size(fileButtons); ++i){
        auto* b = new Fl_Button(x + 10 + static_cast<int>(i % 2) * 122, y + h - 144 + static_cast<int>(i / 2) * 46, 118, 40,
                                fileButtons[i].label);
        b->labelsize(i == 5 ? 11 : 14);
        b->labelfont(FL_HELVETICA_BOLD);
        b->callback([](Fl_Widget* wd, void* d) { static_cast<const B*>(d)->fn(static_cast<MainWindow*>(wd->window())); },
                    const_cast<B*>(&fileButtons[i]));
    }

    // Colonna 2: brani della scaletta.
    const int sx = x + 266, sw = 360;
    m_slTitle = new Fl_Box(sx, y + 6, sw, 24);
    m_slTitle->labelfont(FL_HELVETICA_BOLD);
    m_slTitle->labelsize(15);
    m_slTitle->labelcolor(fl_rgb_color(240, 130, 30));
    m_slTitle->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    m_slSongs = new Fl_Hold_Browser(sx, y + 34, sw, h - 34 - 104);
    m_slSongs->textsize(16);
    m_slSongs->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if(Fl::event_clicks() && s->m_slSongs->value() > 0){
            s->gotoSong(s->m_slSongs->value() - 1);
        }
    },
                        this);
    m_slAdd = new Fl_Choice(sx, y + h - 98, sw - 106, 40);
    m_slAdd->tooltip("Profilo da aggiungere alla scaletta");
    auto* add = new Fl_Button(sx + sw - 100, y + h - 98, 100, 40, "AGGIUNGI");
    add->labelfont(FL_HELVETICA_BOLD);
    add->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        const int v = s->m_slAdd->value();
        if(v < 0 || v >= static_cast<int>(s->m_slAddNames.size())){
            return s->setStatus("Nessun profilo da aggiungere");
        }
        const int at = s->m_slSongs->value() > 0 ? s->m_slSongs->value() : static_cast<int>(s->m_setlist.songs.size());
        s->m_setlist.songs.insert(s->m_setlist.songs.begin() + at, s->m_slAddNames[static_cast<size_t>(v)]);
        if(s->m_songIdx >= at){
            ++s->m_songIdx;
        }
        s->m_setlistDirty = true;
        s->refreshSetlist();
        s->m_slSongs->value(at + 1);
    },
                  this);
    static const B songButtons[] = {
        {"TOGLI",
         [](MainWindow* s) {
             const int i = s->m_slSongs->value() - 1;
             if(i < 0){
                 return;
             }
             s->m_setlist.songs.erase(s->m_setlist.songs.begin() + i);
             if(s->m_songIdx == i){
                 s->m_songIdx = -1;
             }
             else if(s->m_songIdx > i){
                 --s->m_songIdx;
             }
             s->m_setlistDirty = true;
             s->refreshSetlist();
         }},
        {"SU",
         [](MainWindow* s) {
             const int i = s->m_slSongs->value() - 1;
             if(i <= 0){
                 return;
             }
             std::swap(s->m_setlist.songs[static_cast<size_t>(i)], s->m_setlist.songs[static_cast<size_t>(i - 1)]);
             if(s->m_songIdx == i){
                 s->m_songIdx = i - 1;
             }
             else if(s->m_songIdx == i - 1){
                 s->m_songIdx = i;
             }
             s->m_setlistDirty = true;
             s->refreshSetlist();
             s->m_slSongs->value(i);
         }},
        {"GIU'",
         [](MainWindow* s) {
             const int i = s->m_slSongs->value() - 1;
             if(i < 0 || i + 1 >= static_cast<int>(s->m_setlist.songs.size())){
                 return;
             }
             std::swap(s->m_setlist.songs[static_cast<size_t>(i)], s->m_setlist.songs[static_cast<size_t>(i + 1)]);
             if(s->m_songIdx == i){
                 s->m_songIdx = i + 1;
             }
             else if(s->m_songIdx == i + 1){
                 s->m_songIdx = i;
             }
             s->m_setlistDirty = true;
             s->refreshSetlist();
             s->m_slSongs->value(i + 2);
         }},
    };
    for(size_t i = 0; i < std::size(songButtons); ++i){
        auto* b = new Fl_Button(sx + static_cast<int>(i) * 122, y + h - 52, 116, 40, songButtons[i].label);
        b->labelfont(FL_HELVETICA_BOLD);
        b->callback([](Fl_Widget* wd, void* d) { static_cast<const B*>(d)->fn(static_cast<MainWindow*>(wd->window())); },
                    const_cast<B*>(&songButtons[i]));
    }

    // Colonna 3: navigazione per il concerto.
    const int nx = sx + sw + 16, nw = w - (nx - x) - 10;
    sectionTitle(nx, y + 6, nw, "IN SCENA");
    m_slNow = new Fl_Box(nx, y + 34, nw, 90);
    m_slNow->box(FL_RFLAT_BOX);
    m_slNow->color(kCardColor);
    m_slNow->labelsize(26);
    m_slNow->labelfont(FL_HELVETICA_BOLD);
    m_slNow->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
    m_slNext = new Fl_Box(nx, y + 130, nw, 60);
    m_slNext->box(FL_RFLAT_BOX);
    m_slNext->color(kCardColor);
    m_slNext->labelsize(17);
    m_slNext->labelcolor(fl_rgb_color(170, 200, 225));
    m_slNext->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
    const int bh = std::clamp((h - 210 - 20) / 3, 60, 120);
    auto* prev = bigButton(nx, y + 200, nw / 2 - 5, bh, "@<  PREV SONG", fl_rgb_color(110, 170, 240));
    auto* next = bigButton(nx + nw / 2 + 5, y + 200, nw - nw / 2 - 5, bh, "NEXT SONG  @>", fl_rgb_color(110, 170, 240));
    auto* load = bigButton(nx, y + 210 + bh, nw, bh, "CARICA IL BRANO SELEZIONATO", fl_rgb_color(240, 150, 40));
    auto* play = bigButton(nx, y + 220 + 2 * bh, nw, bh, "@>  PLAY / PAUSA BASE", fl_rgb_color(70, 190, 90));
    prev->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        s->gotoSong(setlistPrevious(s->m_setlist, s->m_songIdx < 0 ? 1 : s->m_songIdx));
    },
                   this);
    next->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        s->gotoSong(setlistNext(s->m_setlist, s->m_songIdx));
    },
                   this);
    load->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if(s->m_slSongs->value() > 0){
            s->gotoSong(s->m_slSongs->value() - 1);
        }
    },
                   this);
    play->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        for(auto* p : {&s->m_engine.backing(), &s->m_engine.multitrack()}){
            if(p->state() == BackingPlayer::State::Empty){
                continue;
            }
            if(p->state() == BackingPlayer::State::Playing){
                p->pause();
            }
            else{
                p->play();
            }
        }
    },
                   this);
    for(auto* b : {prev, next, load, play}){
        b->when(FL_WHEN_RELEASE);
    }
    g->resizable(g);  // ridimensionamento proporzionale con la finestra
    g->end();
    refreshSetlistFiles();
    refreshSetlist();
    return g;
}

// Scaletta da riaprire al prossimo avvio.
void MainWindow::rememberSetlist()
{
    m_cfg.live.lastSetlist = m_setlist.name;
    std::string err;
    if(!saveConfig(m_paths.userConfig, m_cfg, err)){
        setStatus("Impostazioni non salvate: " + err);
    }
}

void MainWindow::refreshSetlistFiles()
{
    if(!m_slFiles){
        return;
    }
    m_slFiles->clear();
    int i = 0;
    for(const auto& n : m_setlists->list()){
        ++i;
        const bool open = n == m_setlist.name;
        m_slFiles->add(((open ? "> " : "  ") + n).c_str());
        if(open){
            m_slFiles->value(i);
        }
    }
}

void MainWindow::refreshSetlist()
{
    if(!m_slSongs){
        return;
    }
    m_slTitleText = m_setlist.name.empty() ? std::string("BRANI (scaletta non salvata)")
                                           : "BRANI DI " + upper(m_setlist.name) + (m_setlistDirty ? "  *" : "");
    m_slTitle->label(m_slTitleText.c_str());
    const int keep = m_slSongs->value();
    m_slSongs->clear();
    for(size_t i = 0; i < m_setlist.songs.size(); ++i){
        const auto& n = m_setlist.songs[i];
        const bool exists = m_profiles->exists(n);
        const bool now = static_cast<int>(i) == m_songIdx;
        std::string line = std::string(now ? "@b" : "") + (exists ? "" : "@C1") + "@." + (now ? ">  " : "    ") +
                           std::to_string(i + 1) + ". " + n + (exists ? "" : "  (profilo mancante)");
        m_slSongs->add(line.c_str());
    }
    if(keep > 0 && keep <= m_slSongs->size()){
        m_slSongs->value(keep);
    }
    const bool current = m_songIdx >= 0 && m_songIdx < static_cast<int>(m_setlist.songs.size()) && m_haveProfile &&
                         m_cur.name == m_setlist.songs[static_cast<size_t>(m_songIdx)];
    m_slNowText = current         ? std::to_string(m_songIdx + 1) + ". " + m_cur.name
                  : m_haveProfile ? m_cur.name + "  (fuori scaletta)"
                                  : std::string("-");
    m_slNow->label(m_slNowText.c_str());
    const int nxt = m_setlist.songs.empty() ? -1 : m_songIdx + 1;
    if(nxt >= 0 && nxt < static_cast<int>(m_setlist.songs.size())){
        const auto& n = m_setlist.songs[static_cast<size_t>(nxt)];
        m_slNextText = "Prossimo: " + n + (m_preload.name == n ? (m_preload.ready ? "   [basi precaricate]" : "   [" + m_preload.error + "]") : "   [precarico in attesa]");
    }
    else{
        m_slNextText = m_setlist.songs.empty() ? "Scaletta vuota: aggiungi i brani" : "Fine della scaletta";
    }
    m_slNext->label(m_slNextText.c_str());
    if(auto* p = m_slSongs->parent()){
        p->redraw();
    }
}

void MainWindow::gotoSong(int index)
{
    if(index < 0 || index >= static_cast<int>(m_setlist.songs.size())){
        return;
    }
    if(!confirmLeaveProfile()){
        return;
    }
    const auto name = m_setlist.songs[static_cast<size_t>(index)];
    if(!m_profiles->exists(name)){
        setStatus("Profilo mancante: " + name);
        return;
    }
    m_songIdx = index;
    openProfile(name);
    refreshSetlist();
}

// Precarica nello slot non attivo le basi del brano successivo della scaletta
// (a dissolvenza finita): il cambio di brano diventa immediato.
void MainWindow::preloadNext()
{
    const int nxt = m_songIdx + 1;
    if(m_songIdx < 0 || nxt >= static_cast<int>(m_setlist.songs.size())){
        return;
    }
    const auto& name = m_setlist.songs[static_cast<size_t>(nxt)];
    if(m_preload.name == name){
        return;
    }
    m_preload = Preload{};
    m_preload.name = name;
    SongProfile p;
    std::string err;
    if(!m_profiles->load(name, p, err)){
        m_preload.error = "profilo non leggibile";
        refreshSetlist();
        return;
    }
    const int slot = 1 - m_engine.activeSlot();
    for(unsigned k = 0; k < 2; ++k){
        BackingPlayer& pl = k == 0 ? m_engine.backingSlot(slot) : m_engine.multitrackSlot(slot);
        const PlayerSetup& ps = k == 0 ? p.backing : p.multitrack;
        if(!missingFiles(p).empty()){
            m_preload.error = "file mancanti";
            refreshSetlist();
            return;
        }
        if(ps.files.empty()){
            pl.unload();
            continue;
        }
        if(!pl.load(ps.files, err)){
            m_preload.error = "basi non caricate";
            refreshSetlist();
            return;
        }
    }
    m_preload.backing = p.backing;
    m_preload.multitrack = p.multitrack;
    m_preload.ready = true;
    refreshSetlist();
}

// Thread GUI, a ogni tick: profilo all'avvio, modifiche, autosalvataggio, precarico.
void MainWindow::updateLive()
{
    const auto now = std::chrono::steady_clock::now();
    if(!m_startupDone && m_mixer.size() > 0){
        m_startupDone = true;
        if(!m_cfg.live.lastSetlist.empty()){
            Setlist sl;
            std::string err;
            if(m_setlists->load(m_cfg.live.lastSetlist, sl, err)){
                m_setlist = sl;
            }
        }
        if(!m_cfg.live.lastProfile.empty() && m_profiles->exists(m_cfg.live.lastProfile)){
            openProfile(m_cfg.live.lastProfile);
            for(size_t i = 0; i < m_setlist.songs.size(); ++i){
                if(m_setlist.songs[i] == m_cur.name){
                    m_songIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        refreshSetlistFiles();
        refreshSetlist();
    }
    if(!m_haveProfile || now - m_lastDirtyCheck < std::chrono::seconds(1)){
        return;
    }
    m_lastDirtyCheck = now;
    const bool d = comparable(captureProfile()) != m_savedJson;
    if(d && !m_dirty){
        m_dirtySince = now;
    }
    if(d != m_dirty){
        m_dirty = d;
        refreshProfileInfo();
    }
    if(m_dirty && m_cfg.live.autosave && !m_cur.locked && now - m_dirtySince >= std::chrono::seconds(m_cfg.live.autosaveSec)){
        if(saveProfile(true)){
            setStatus("Salvataggio automatico: " + m_cur.name);
        }
        else{
            m_dirtySince = now;  // nuovo tentativo al prossimo intervallo
        }
    }
    // Precarico solo a dissolvenza conclusa (lo slot non attivo è libero).
    if(now - m_switchedAt > std::chrono::milliseconds(1500)){
        preloadNext();
    }
}

// ---------------------------------------------------------------------------
// Fase 10: schermata LIVE (concerto) e scorciatoie da tastiera
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Crea un riquadro di testo della schermata LIVE.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param size Dimensione del carattere.
 * @param fg Colore del testo.
 * @return Riquadro creato.
 */
Fl_Box* liveBox(int x, int y, int w, int h, int size, Fl_Color fg)
{
    auto* b = new Fl_Box(x, y, w, h);
    b->box(FL_RFLAT_BOX);
    b->color(kCardColor);
    b->labelsize(size);
    b->labelfont(FL_HELVETICA_BOLD);
    b->labelcolor(fg);
    b->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
    return b;
}
}  // namespace

Fl_Group* MainWindow::buildLive(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Live)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int mw = 300;  // meter a destra
    const int lw = w - mw - 30;
    const Fl_Color white = fl_rgb_color(240, 240, 240), blue = fl_rgb_color(150, 195, 235);
    // Testi grandi pensati per circa 1100 px di colonna: più piccoli se è stretta.
    const double f = std::clamp(lw / 1100.0, 0.6, 1.0);
    auto fs = [f](int size) { return std::max(9, static_cast<int>(std::lround(size * f))); };
    m_lvSong = liveBox(x + 10, y + 8, lw, 74, fs(40), white);
    m_lvNext = liveBox(x + 10, y + 86, lw, 40, fs(20), blue);
    const int iw = (lw - 20) / 3;
    m_lvScene = liveBox(x + 10, y + 132, iw, 64, fs(22), fl_rgb_color(245, 170, 60));
    m_lvPlayer = liveBox(x + 20 + iw, y + 132, iw, 64, fs(22), fl_rgb_color(120, 215, 130));
    m_lvClick = liveBox(x + 30 + 2 * iw, y + 132, lw - 2 * iw - 20, 64, fs(22), white);
    m_lvRec = liveBox(x + 10, y + 202, iw, 54, fs(18), white);
    m_lvOuts = liveBox(x + 20 + iw, y + 202, lw - iw - 10, 54, fs(14), fl_rgb_color(200, 200, 200));
    m_lvOuts->labelfont(FL_COURIER_BOLD);

    /**
     * @brief Descrizione di un pulsante grande e della sua azione.
     *
     * Pulsanti grandi: due righe da quattro.
     */
    typedef struct B
    {
        const char* label;
        int action;
        Fl_Color color;
    } B;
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
    for(size_t i = 0; i < std::size(buttons); ++i){
        auto* b = bigButton(x + 10 + static_cast<int>(i % 4) * (bw + 10), top + static_cast<int>(i / 4) * (bh + 10), bw, bh,
                            buttons[i].label, buttons[i].color);
        b->labelsize(fs(24));
        b->callback([](Fl_Widget* wd, void* d) {
            static_cast<MainWindow*>(wd->window())->liveAction(static_cast<int>(reinterpret_cast<intptr_t>(d)));
        },
                    reinterpret_cast<void*>(static_cast<intptr_t>(buttons[i].action)));
        if(buttons[i].action == kPlay){
            m_lvPlay = b;
        }
    }
    auto* keys = new Fl_Box(x + 10, y + h - 30, lw, 24,
                            "Tastiera:  PagGiu / PagSu = brano succ./prec.   Invio = LOAD   Spazio = PLAY/PAUSA   "
                            "Fine = STOP   Home = RESTART   Freccia giu / su = scena succ./prec.");
    keys->labelsize(12);
    keys->labelcolor(fl_rgb_color(160, 160, 160));
    keys->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);

    const int mx = x + w - mw - 10;
    sectionTitle(mx, y + 8, mw, "USCITE");
    m_lvMeters = new LevelMeterBank(mx, y + 36, mw, h - 46);
    // Etichette brevi: Master (L R), poi i monitor (1L 1R ... 4L 4R).
    std::vector<std::string> names = {"L", "R"};
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        names.push_back(std::to_string(b + 1) + "L");
        names.push_back(std::to_string(b + 1) + "R");
    }
    m_lvMeters->setChannels(names);
    g->resizable(g);  // ridimensionamento proporzionale con la finestra
    g->end();
    return g;
}

void MainWindow::liveAction(int action)
{
    const std::array<BackingPlayer*, 2> players{&m_engine.backing(), &m_engine.multitrack()};
    switch(action){
        case kPrevSong:
            if(!m_setlist.songs.empty()){
                gotoSong(setlistPrevious(m_setlist, m_songIdx < 0 ? 1 : m_songIdx));
            }
            break;
        case kNextSong:
            if(!m_setlist.songs.empty()){
                gotoSong(setlistNext(m_setlist, m_songIdx));
            }
            else{
                setStatus("Nessuna scaletta aperta (SETLIST)");
            }
            break;
        case kLoad:
        {
            // Il brano selezionato nella scaletta, altrimenti di nuovo il brano corrente.
            const int sel = m_slSongs ? m_slSongs->value() - 1 : -1;
            if(sel >= 0 && sel != m_songIdx){
                gotoSong(sel);
            }
            else if(m_haveProfile && confirmLeaveProfile()){
                openProfile(m_cur.name);
            }
            break;
        }
        case kPlay:
        {
            bool any = false;
            const bool playing = m_engine.backing().state() == BackingPlayer::State::Playing ||
                                 m_engine.multitrack().state() == BackingPlayer::State::Playing;
            for(auto* p : players){
                if(p->state() == BackingPlayer::State::Empty){
                    continue;
                }
                any = true;
                if(playing){
                    p->pause();
                }
                else{
                    p->play();
                }
            }
            if(!any){
                setStatus("Nessuna base caricata");
            }
            break;
        }
        case kStop:
            for(auto* p : players){
                if(p->state() != BackingPlayer::State::Empty){
                    p->stop();
                }
            }
            break;
        case kRestart:
            for(auto* p : players){
                if(p->state() != BackingPlayer::State::Empty){
                    p->seek(p->startPoint());
                }
            }
            break;
        case kPrevScene:
        case kNextScene:
            if(!m_haveProfile || m_cur.scenes.empty()){
                setStatus("Il brano non ha scene (SCENES)");
                break;
            }
            applyScene(static_cast<size_t>(std::clamp(m_cur.activeScene + (action == kNextScene ? 1 : -1), 0,
                                                      static_cast<int>(m_cur.scenes.size()) - 1)));
            break;
        default: break;
    }
    if(m_pages->value() == m_screens[static_cast<size_t>(Screen::Live)]){
        updateLiveScreen();
    }
}

// Ctrl+numero per i gruppi; le altre scorciatoie solo nella schermata LIVE (i campi di testo hanno la precedenza).
int MainWindow::handle(int event)
{
    // Ctrl+1 ... Ctrl+7: gruppi di schermate, da qualsiasi schermata.
    if(event == FL_SHORTCUT && m_pages && Fl::event_state(FL_CTRL) && !Fl::event_state(FL_SHIFT | FL_ALT)){
        const int n = Fl::event_key() - '1';
        if(n >= 0 && n < static_cast<int>(std::size(kGroups))){
            showGroup(static_cast<size_t>(n));
            return 1;
        }
    }
    if(event == FL_SHORTCUT && m_pages && m_pages->value() == m_screens[static_cast<size_t>(Screen::Live)]){
        int a = -1;
        switch(Fl::event_key()){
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
        if(a >= 0){
            liveAction(a);
            return 1;
        }
    }
    return Fl_Double_Window::handle(event);
}

// Testi della schermata LIVE (usati anche dalla pagina del telefono):
// 0 brano, 1 prossimo, 2 scena, 3 lettore, 4 click, 5 registrazione.
std::array<std::string, 7> MainWindow::liveTexts() const
{
    std::array<std::string, 7> t;
    const bool inList = m_songIdx >= 0 && m_songIdx < static_cast<int>(m_setlist.songs.size()) && m_haveProfile &&
                        m_cur.name == m_setlist.songs[static_cast<size_t>(m_songIdx)];
    t[0] = " " + (m_haveProfile ? (inList ? std::to_string(m_songIdx + 1) + ". " : std::string()) + m_cur.name +
                                      (m_cur.locked ? "  [LOCK]" : "") + (m_dirty ? "  *" : "")
                                : std::string("Nessun brano"));
    const int n = m_songIdx + 1;
    if(!m_setlist.songs.empty() && n < static_cast<int>(m_setlist.songs.size())){
        const auto& nm = m_setlist.songs[static_cast<size_t>(n)];
        t[1] = "  Prossimo: " + nm + (m_preload.name == nm && m_preload.ready ? "   (pronto)" : "");
    }
    else{
        t[1] = m_setlist.songs.empty() ? "  Nessuna scaletta" : "  Fine della scaletta";
    }
    const bool hasScene = m_haveProfile && m_cur.activeScene >= 0 && m_cur.activeScene < static_cast<int>(m_cur.scenes.size());
    t[2] = " SCENA: " + (hasScene ? m_cur.scenes[static_cast<size_t>(m_cur.activeScene)].name : std::string("-"));
    BackingPlayer& bp = m_engine.backing().state() != BackingPlayer::State::Empty ? m_engine.backing() : m_engine.multitrack();
    const auto st = bp.state();
    const char* sn = st == BackingPlayer::State::Playing ? "PLAY" : st == BackingPlayer::State::Paused ? "PAUSA"
                                                                : st == BackingPlayer::State::Stopped  ? "STOP"
                                                                                                       : "NESSUNA BASE";
    t[3] = std::string(" ") + sn + (st == BackingPlayer::State::Empty ? "" : "  " + clockText(bp.position()) + " / " + clockText(bp.duration()));
    char ck[96];
    const auto& c = m_cfg.click;
    std::snprintf(ck, sizeof ck, " CLICK %s  %.1f BPM  %u/4", c.enabled ? "ON" : "OFF", c.bpm, c.beatsPerBar);
    t[4] = ck;
    if(c.enabled){
        const int beat = m_engine.click().currentBeat();
        if(beat >= 0){
            t[4] += "  [" + std::to_string(beat + 1) + "]";
        }
    }
    t[5] = m_recording ? " REC  " + m_recTimeText : std::string(" REC: ferma");
    return t;
}

void MainWindow::updateLiveScreen()
{
    auto set = [&](size_t i, Fl_Box* b, const std::string& t) {
        if(m_lvText[i] == t){
            return;
        }
        m_lvText[i] = t;
        b->label(m_lvText[i].c_str());
        b->redraw();
    };
    const auto t = liveTexts();
    set(0, m_lvSong, t[0]);
    set(1, m_lvNext, t[1]);
    set(2, m_lvScene, t[2]);
    set(3, m_lvPlayer, t[3]);
    set(4, m_lvClick, t[4]);
    set(5, m_lvRec, t[5]);
    m_lvRec->color(m_recording ? fl_rgb_color(150, 30, 30) : kCardColor);
    std::string outs;
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        const auto& bus = m_mixer.monitor(b);
        const std::string o = bus.outLeft < 0 && bus.outRight < 0
                                  ? "nessuna uscita"
                                  : "OUT " + (bus.outLeft >= 0 ? std::to_string(bus.outLeft + 1) : std::string("-")) + "/" +
                                        (bus.outRight >= 0 ? std::to_string(bus.outRight + 1) : std::string("-"));
        char line[96];
        std::snprintf(line, sizeof line, "%-12.12s %-14s %s%s", bus.name.c_str(), o.c_str(), bus.mute ? "MUTE" : "on",
                      b % 2 ? "\n" : "   |  ");
        outs += line;
    }
    set(6, m_lvOuts, outs);
    const bool playing = m_engine.backing().state() == BackingPlayer::State::Playing ||
                         m_engine.multitrack().state() == BackingPlayer::State::Playing;
    if(m_lvPlay->showState(playing)){  // non durante un clic
        m_lvPlay->label(playing ? "@||  PAUSA" : "@>  PLAY");
        m_lvPlay->redraw();
    }
    m_lvMeters->redraw();
}

// ---------------------------------------------------------------------------
// Aggiornamenti da GitHub (schermata SETTINGS)
// ---------------------------------------------------------------------------
void MainWindow::buildUpdatePanel(int x, int y, int w, int h)
{
    m_build.version = ZL8_VERSION_STRING;
    m_build.commit = ZL8_GIT_COMMIT;
    m_build.branch = ZL8_GIT_BRANCH;
    m_build.localChanges = ZL8_GIT_DIRTY != 0;
    m_build.sourceDir = ZL8_SOURCE_DIR;
    m_build.binaryDir = ZL8_BINARY_DIR;
    m_build.buildConfig = ZL8_BUILD_CONFIG;
    m_build.cmakeCommand = ZL8_CMAKE_COMMAND;
    sectionTitle(x, y - 30, w, "AGGIORNAMENTI");
    m_updBuild = new Fl_Box(x, y, w, 48);
    m_updBuild->labelsize(13);
    m_updBuild->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
    m_updBuildText = "Versione " + m_build.version +
                     (m_build.commit.empty() ? std::string("  (commit sconosciuto: sorgenti senza git)")
                                             : "  -  " + (m_build.branch.empty() ? std::string("?") : m_build.branch) + ", commit " +
                                                   m_build.commit.substr(0, 7) + (m_build.localChanges ? " + modifiche locali" : "")) +
                     "\nRepository: " + (updRepo().empty() ? std::string("sconosciuto (imposta updates.repository)") : updRepo());
    m_updBuild->label(m_updBuildText.c_str());
    const int ubw = (w - 12) / 3;  // tre pulsanti nella larghezza del pannello
    m_updCheck = new Fl_Button(x, y + 54, ubw, 32, "Verifica ora");
    m_updCheck->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->startUpdateCheck(false); }, this);
    m_updPull = new Fl_Button(x + ubw + 6, y + 54, ubw, 32, "Aggiorna");
    m_updPull->tooltip(kPackaged ? "Apre la pagina di GitHub da cui scaricare il nuovo installer"
                                 : "Scarica i nuovi sorgenti (git pull), ricompila il programma e propone il riavvio");
    m_updPull->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        if(kPackaged){
            s->openWebPage("https://github.com/" + s->updRepo() + "/releases");
        }
        else if(s->m_updBuilt){
            s->offerRestart();
        }
        else{
            s->startInstall(false);
        }
    },
                        this);
    m_updOpen = new Fl_Button(x + 2 * (ubw + 6), y + 54, w - 2 * (ubw + 6), 32, "Apri GitHub");
    m_updOpen->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        const std::string url = s->m_updHaveInfo && !s->m_updInfo.pageUrl.empty() ? s->m_updInfo.pageUrl
                                                                                  : "https://github.com/" + s->updRepo();
        s->openWebPage(url);
    },
                        this);
    m_updAuto = new Fl_Check_Button(x, y + 92, std::min(190, w / 2), 26, "Controlla all'avvio");
    m_updAuto->value(m_cfg.updates.checkAtStartup);
    m_updAuto->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        s->m_cfg.updates.checkAtStartup = s->m_updAuto->value() != 0;
        std::string err;
        if(!saveConfig(s->m_paths.userConfig, s->m_cfg, err)){
            s->setStatus("Impostazione non salvata: " + err);
        }
        s->refreshUpdatePanel();
    },
                        this);
    m_updAutoInstall = new Fl_Check_Button(x + std::min(190, w / 2) + 6, y + 92, w - std::min(190, w / 2) - 6, 26, "e installa da solo");
    m_updAutoInstall->value(m_cfg.updates.autoInstall);
    m_updAutoInstall->tooltip("All'avvio, se su GitHub c'è una versione nuova: git pull e compilazione a bassa priorità.\n"
                              "Il riavvio non è mai automatico: il programma lo chiede.");
    m_updAutoInstall->callback([](Fl_Widget*, void* d) {
        auto* s = static_cast<MainWindow*>(d);
        s->m_cfg.updates.autoInstall = s->m_updAutoInstall->value() != 0;
        std::string err;
        if(!saveConfig(s->m_paths.userConfig, s->m_cfg, err)){
            s->setStatus("Impostazione non salvata: " + err);
        }
    },
                               this);
    if(kPackaged){
        m_updAutoInstall->hide();  // senza sorgenti non si può ricompilare
    }
    m_updResult = new Fl_Box(x, y + 122, w, std::max(40, h - 122));
    m_updResult->box(FL_RFLAT_BOX);
    m_updResult->color(kCardColor);
    m_updResult->labelsize(13);
    m_updResult->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
    refreshUpdatePanel();
}

void MainWindow::openWebPage(const std::string& url)
{
    // L'indirizzo può arrivare da una risposta di rete: si aprono solo pagine di GitHub.
    if(url.rfind("https://github.com/", 0) != 0){
        setStatus("Indirizzo non valido: pagina non aperta");
        return;
    }
    char msg[256] = "";
    if(!fl_open_uri(url.c_str(), msg, sizeof msg)){
        setStatus("Impossibile aprire il browser: " + std::string(msg));
    }
}

void MainWindow::startUpdateCheck(bool quiet)
{
    if(m_updJob != UpdJob::None){
        return;
    }
    m_updJob = quiet ? UpdJob::QuietCheck : UpdJob::Check;
    m_updDone = false;
    m_updStatusText = "Verifica in corso...";
    refreshUpdatePanel();
    const std::string repo = updRepo();
    if(repo.empty()){
        m_updJob = UpdJob::None;
        m_updDone = false;
        m_updStatusText = "Repository GitHub sconosciuto: sorgenti senza git, imposta updates.repository";
        refreshUpdatePanel();
        return;
    }
    const BuildInfo b = m_build;
    m_updThread = std::thread([this, repo, b] {
        m_updInfo = checkForUpdates(repo, b);
        m_updDone = true;
    });
}

void MainWindow::startInstall(bool automatic)
{
    if(m_updJob != UpdJob::None){
        return;
    }
    std::error_code ec;
    if(m_build.sourceDir.empty() || !std::filesystem::exists(std::filesystem::path(m_build.sourceDir) / ".git", ec)){
        setStatus("La cartella dei sorgenti non è un repository git: scarica l'aggiornamento da GitHub");
        return;
    }
    if(!automatic){
        fl_message_title("Aggiornamento");
        if(fl_choice("Aggiornare ZOOM L-8 ADVANCED?\n\n"
                     "1. git pull in %s\n"
                     "2. compilazione (alcuni minuti, a bassa priorità: l'audio continua)\n"
                     "3. alla fine il programma chiede se riavviarsi",
                     "Annulla", "Aggiorna", nullptr, m_build.sourceDir.c_str()) != 1){
            return;
        }
    }
    m_updJob = UpdJob::Install;
    m_updAutomatic = automatic;
    m_updDone = false;
    m_updPhase = 0;
    m_updPhaseShown = -1;
    refreshUpdatePanel();
    const BuildInfo b = m_build;
    const auto exe = currentExecutable();
    m_updThread = std::thread([this, b, exe] {
        std::string out, err, log;
        bool ok = pullSources(b.sourceDir, out, err);
        log = "$ git pull --ff-only\n" + out + (ok ? "" : "\n" + err) + "\n";
        if(ok){
            m_updPhase = 1;
            std::string cmd;
            for(const auto& a : rebuildCommand(b)){
                cmd += (cmd.empty() ? "" : " ") + a;
            }
            ok = rebuildProgram(b, exe, out, err);
            log += "\n$ " + cmd + "\n" + out + (ok ? "" : "\n" + err) + "\n";
        }
        m_updPullOk = ok;
        m_updPullText = ok ? std::string() : err;
        m_updLog = log;
        m_updDone = true;
    });
}

void MainWindow::offerRestart()
{
    fl_message_title("Aggiornamento pronto");
    if(m_recording){
        fl_message("Aggiornamento compilato.\n\nRegistrazione in corso: il programma si riavvierà quando lo chiederai "
                   "(pulsante \"Riavvia\" in SETTINGS) o alla prossima apertura.");
        return;
    }
    if(fl_choice("Aggiornamento compilato.\n\nRiavviare ora ZOOM L-8 ADVANCED con la nuova versione?\n"
                 "(L'audio si ferma per qualche secondo.)",
                 "Più tardi", "Riavvia ora", nullptr) == 1){
        closeForRestart();
    }
}

void MainWindow::closeForRestart()
{
    if(m_recording){
        setStatus("Registrazione in corso: riavvio rimandato");
        return;
    }
    if(m_haveProfile && m_dirty && !m_cur.locked && !m_cfg.live.autosave){
        fl_message_title("Riavvio");
        const int c = fl_choice("Il profilo \"%s\" ha modifiche non salvate.\n\nSalvarle prima del riavvio?", "Annulla",
                                "Salva e riavvia", "Riavvia senza salvare", m_cur.name.c_str());
        if(c == 0){
            return;
        }
        if(c == 1 && !saveProfile(true)){
            return;
        }
        if(c == 2){
            m_dirty = false;
        }
    }
    if(!askSaveSettings("Riavvio")){
        return;
    }
    m_restartRequested = true;
    while(Fl_Window* w = Fl::first_window()){
        w->hide();
    }
}

// Thread GUI, a ogni tick.
void MainWindow::updateUpdates()
{
    if(!m_updStartupDone && m_cfg.updates.checkAtStartup &&
       std::chrono::steady_clock::now() - m_startedAt > std::chrono::seconds(3)){
        m_updStartupDone = true;
        startUpdateCheck(true);
    }
    if(m_updJob == UpdJob::Install && m_updPhase.load() != m_updPhaseShown){
        m_updPhaseShown = m_updPhase.load();
        m_updStatusText = m_updPhaseShown == 0 ? "1/2  Download dei sorgenti (git pull)..."
                                               : "2/2  Compilazione in corso (alcuni minuti, a bassa priorità)...";
        refreshUpdatePanel();
    }
    if(m_updJob == UpdJob::None || !m_updDone.exchange(false)){
        return;
    }
    if(m_updThread.joinable()){
        m_updThread.join();
    }
    const auto job = m_updJob;
    m_updJob = UpdJob::None;
    if(job == UpdJob::Install){
        // Registro completo per capire un errore di compilazione.
        const auto logFile = m_paths.root / "config" / "aggiornamento.log";
        if(std::ofstream f{logFile, std::ios::binary | std::ios::app}){
            f << "==== " << localTimeIso() << (m_updAutomatic ? " (automatico)" : "") << "\n"
              << m_updLog << "\n";
        }
        std::string t = m_updPullText;
        while(!t.empty() && (t.back() == '\n' || t.back() == '\r')){
            t.pop_back();
        }
        if(t.size() > 700){
            t = "..." + t.substr(t.size() - 700);
        }
        if(m_updPullOk){
            m_updBuilt = true;
            m_updStatusText = "Aggiornamento compilato: riavvia il programma per usare la nuova versione.";
            setStatus("Aggiornamento compilato: riavvia per usarlo");
        }
        else{
            m_updStatusText = "Aggiornamento non riuscito: " + t + "\n\nDettagli: " + logFile.string();
            setStatus("Aggiornamento non riuscito (vedi SETTINGS)");
        }
        refreshUpdatePanel();
        if(m_updPullOk){
            offerRestart();
        }
        return;
    }
    m_updHaveInfo = true;
    m_updStatusText.clear();
    // All'avvio si avvisa solo se c'è qualcosa di nuovo.
    if(job == UpdJob::Check || m_updInfo.available){
        setStatus(m_updInfo.available ? "Aggiornamento disponibile: " + m_updInfo.summary + " (vedi SETTINGS)" : m_updInfo.summary);
    }
    refreshUpdatePanel();
    // Installazione automatica: solo dopo la verifica d'avvio, con modifiche
    // davvero nuove su GitHub, sorgenti git e nessuna registrazione in corso.
    if(job == UpdJob::QuietCheck && m_cfg.updates.autoInstall && m_updInfo.available && m_updInfo.aheadBy > 0 && !m_recording &&
       !m_build.sourceDir.empty()){
        setStatus("Aggiornamento automatico: download e compilazione in corso...");
        startInstall(true);
    }
}

void MainWindow::refreshUpdatePanel()
{
    if(!m_updResult){
        return;
    }
    std::string t;
    if(!m_updStatusText.empty()){
        t = m_updStatusText;
    }
    else if(m_updHaveInfo){
        const auto& u = m_updInfo;
        t = u.summary;
        if(!u.latestRelease.empty() && !u.newerRelease){
            t += "\nUltima release pubblicata: " + u.latestRelease;
        }
        if(!u.commits.empty()){
            t += "\n\nNovità:";
            for(size_t i = 0; i < u.commits.size() && i < 8; ++i){
                t += "\n- " + u.commits[i];
            }
            if(u.commits.size() > 8){
                t += "\n  (e altre " + std::to_string(u.commits.size() - 8) + ")";
            }
        }
        if(u.available){
            t += kPackaged ? "\n\n\"Scarica\" apre la pagina con gli installer pubblicati."
                           : "\n\n\"Aggiorna\" scarica i sorgenti, ricompila e propone il riavvio.";
        }
    }
    else{
        t = "Confronta la versione compilata con GitHub (serve Internet e curl,\n"
            "incluso in Windows 10/11).";
    }
    m_updResultText = t;
    m_updResult->label(m_updResultText.c_str());
    const bool busy = m_updJob != UpdJob::None;
    if(busy){
        m_updCheck->deactivate();
    }
    else{
        m_updCheck->activate();
    }
    // "Aggiorna" anche senza verifica: un git pull senza novità ricompila comunque
    // (sorgenti scaricati in precedenza ma non compilati).
    m_updPull->label(kPackaged ? "Scarica" : m_updBuilt ? "Riavvia"
                                                        : "Aggiorna");
    if(!busy && (kPackaged ? !updRepo().empty() : !m_build.sourceDir.empty())){
        m_updPull->activate();
    }
    else{
        m_updPull->deactivate();
    }
    if(auto* p = m_updResult->parent()){
        p->redraw();
    }
}

// ---------------------------------------------------------------------------
// Avviso a comparsa: dispositivo audio spento o scollegato
// ---------------------------------------------------------------------------
void MainWindow::showDevicePopup(const std::string& title, const std::string& text, Fl_Color color)
{
    if(!m_lostWin){
        const int pw = 560, ph = 250;
        Fl_Group::current(nullptr);  // finestra indipendente, non figlia di un gruppo aperto
        m_lostWin = new Fl_Window(x() + (w() - pw) / 2, y() + (h() - ph) / 2, pw, ph, "Dispositivo audio");
        m_lostWin->color(fl_rgb_color(32, 33, 36));
        m_lostTitle = new Fl_Box(20, 16, pw - 40, 40);
        m_lostTitle->labelfont(FL_HELVETICA_BOLD);
        m_lostTitle->labelsize(24);
        m_lostTitle->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
        m_lostText = new Fl_Box(20, 62, pw - 40, ph - 62 - 56);
        m_lostText->labelsize(15);
        m_lostText->labelcolor(fl_rgb_color(230, 230, 230));
        m_lostText->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
        auto* ok = new Fl_Button(pw - 140, ph - 48, 120, 34, "OK");
        ok->labelfont(FL_HELVETICA_BOLD);
        ok->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->m_lostWin->hide(); }, this);
        m_lostWin->end();
        m_lostWin->set_non_modal();  // sopra la finestra principale, che resta utilizzabile
    }
    m_lostTitleText = title;
    m_lostBodyText = text;
    m_lostTitle->label(m_lostTitleText.c_str());
    m_lostTitle->labelcolor(color);
    m_lostText->label(m_lostBodyText.c_str());
    m_lostWin->redraw();
    if(!m_lostWin->shown()){
        m_lostWin->position(x() + (w() - m_lostWin->w()) / 2, y() + (h() - m_lostWin->h()) / 2);
        m_lostWin->show();
    }
}

// Thread GUI, a ogni tick.
void MainWindow::updateDevicePopup()
{
    const auto st = m_engine.status();
    if(st.deviceLosses > m_seenLosses){
        m_seenLosses = st.deviceLosses;
        m_lostWaiting = true;
        m_lostHideAt = {};
        std::string extra;
        m_lostRecStopped = m_recording;
        if(m_recording){
            // Senza callback la registrazione resterebbe ferma: si chiude, i file restano validi.
            stopRecording("dispositivo audio perso");
            extra = "\n\nLa registrazione è stata fermata: i file registrati fin qui sono salvi.";
        }
        const std::string dev = st.mixer ? std::string(st.mixer->name) : std::string("Il dispositivo audio");
        showDevicePopup(st.mixer && st.mixer->kind == DeviceKind::LiveTrak ? "MIXER ZOOM SCOLLEGATO" : "DISPOSITIVO AUDIO SCOLLEGATO",
                        dev + " è stato spento o il cavo USB è stato staccato: l'audio del programma è fermo.\n\n"
                              "Riaccendi o ricollega il mixer: il programma si ricollega da solo (un tentativo ogni 2 "
                              "secondi), con le stesse impostazioni." +
                            extra,
                        fl_rgb_color(240, 90, 70));
        setStatus("Dispositivo audio perso: in attesa che torni");
        return;
    }
    if(m_lostWaiting && st.state == EngineState::Running){
        m_lostWaiting = false;
        showDevicePopup(st.mixer && st.mixer->kind == DeviceKind::LiveTrak ? "MIXER ZOOM DI NUOVO COLLEGATO" : "DISPOSITIVO DI NUOVO COLLEGATO",
                        std::string("L'audio è ripartito. Mixer, monitor e basi sono quelli di prima.") +
                            (m_lostRecStopped ? "\nLa registrazione era stata fermata: avviane una nuova da RECORDING." : ""),
                        fl_rgb_color(90, 210, 110));
        m_lostHideAt = std::chrono::steady_clock::now() + std::chrono::seconds(4);
        setStatus("Dispositivo audio riconnesso");
        return;
    }
    if(m_lostWaiting && m_lostWin && m_lostWin->shown() && st.state == EngineState::Reconnecting && !st.message.empty() &&
       st.message.rfind("Riconnessione fallita: ", 0) == 0){
        // Motivo dell'attesa (es. "in attesa di ZOOM L-8") in fondo al testo.
        const auto pos = m_lostBodyText.find("\n\nStato: ");
        const std::string body = (pos == std::string::npos ? m_lostBodyText : m_lostBodyText.substr(0, pos)) + "\n\nStato: " +
                                 st.message.substr(23);
        if(body != m_lostBodyText){
            m_lostBodyText = body;
            m_lostText->label(m_lostBodyText.c_str());
            m_lostWin->redraw();
        }
    }
    if(m_lostHideAt != std::chrono::steady_clock::time_point{} && std::chrono::steady_clock::now() >= m_lostHideAt){
        m_lostHideAt = {};
        if(m_lostWin){
            m_lostWin->hide();
        }
    }
}


void MainWindow::requestClose()
{
    // Esc non chiude l'applicazione (sul palco sarebbe un incidente).
    if(Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape){
        return;
    }
    fl_message_title("Chiudi ZOOM L-8 ADVANCED");
    if(m_sdCopy.running()){
        if(fl_choice("È in corso la copia dalla scheda SD.\n\nInterromperla e chiudere? I file già copiati restano; "
                     "la prossima copia riprende da dove si è fermata.",
                     "Annulla", "Interrompi e chiudi", nullptr) != 1){
            return;
        }
        m_sdCopy.cancel();
        m_sdCopy.wait();
        fl_message_title("Chiudi ZOOM L-8 ADVANCED");
        if(!m_recording && !(m_haveProfile && m_dirty && !m_cur.locked && !m_cfg.live.autosave)){
            if(!askPendingTake() || !askSaveSettings("Chiudi ZOOM L-8 ADVANCED")){
                return;
            }
            while(Fl_Window* w = Fl::first_window()){
                w->hide();
            }
            return;
        }
    }
    if(m_recording){
        const auto st = m_engine.recorder().status();
        const std::string dur = hms(st.sampleRate ? static_cast<double>(st.frames) / st.sampleRate : 0.0);
        const int c = fl_choice("Registrazione in corso (%s) in\n%s\n\n"
                                "Fermare la registrazione, salvarla e chiudere il programma?",
                                "Annulla", "Salva e chiudi", nullptr, dur.c_str(), m_recSessionDir.string().c_str());
        if(c != 1){
            return;
        }
        stopRecording("Chiusura del programma:");
        std::string err;
        if(!saveTake(false, err)){
            fl_alert("%s\n\nLa registrazione non è persa: resta in\n%s\ne si riapre al prossimo avvio.", err.c_str(),
                     m_takeDir.string().c_str());
        }
    }
    else if(m_haveProfile && m_dirty && !m_cur.locked && !m_cfg.live.autosave){
        const int c = fl_choice("Il profilo \"%s\" ha modifiche non salvate.\n\nSalvarle prima di chiudere?", "Annulla",
                                "Salva e chiudi", "Chiudi senza salvare", m_cur.name.c_str());
        if(c == 0){
            return;
        }
        if(c == 1 && !saveProfile(true)){
            fl_message_title("Chiudi ZOOM L-8 ADVANCED");
            if(fl_choice("Il profilo non è stato salvato. Chiudere comunque?", "Annulla", "Chiudi", nullptr) != 1){
                return;
            }
        }
        if(c == 2){
            m_dirty = false;  // niente salvataggio automatico nel distruttore
        }
    }
    else if(!mixerChanged() && !userSettingsChanged(m_paths.root / "config")){
        if(fl_choice("Chiudere ZOOM L-8 ADVANCED?", "Annulla", "Chiudi", nullptr) != 1){
            return;
        }
    }
    // Registrazione non ancora salvata, poi impostazioni modificate: Salva / Non
    // salvare (sostituisce la conferma semplice).
    if(!askPendingTake() || !askSaveSettings("Chiudi ZOOM L-8 ADVANCED")){
        return;
    }
    // Fl::run() termina quando non resta nessuna finestra aperta.
    while(Fl_Window* w = Fl::first_window()){
        w->hide();
    }
}

void MainWindow::recoverInterruptedSessions()
{
    std::error_code ec;
    if(m_recRoot.empty() || !std::filesystem::is_directory(m_recRoot, ec)){
        return;
    }
    std::string report, errors;
    auto interrupted = findInterruptedSessions(m_recRoot);
    for(auto& dir : findInterruptedSessions(m_recRoot / kPendingFolder)){
        interrupted.push_back(std::move(dir));
    }
    for(const auto& dir : interrupted){
        if(m_recording && dir == m_recSessionDir){
            continue;
        }
        uint64_t frames = 0;
        std::string err;
        unsigned rate = 0;
        {
            std::ifstream in(dir / "InfoSessione.json", std::ios::binary);
            const auto j = nlohmann::json::parse(in, nullptr, false);
            if(j.is_object() && j.contains("sampleRate") && j["sampleRate"].is_number_unsigned()){
                rate = j["sampleRate"].get<unsigned>();
            }
        }
        if(recoverSession(dir, frames, err)){
            report += "\n- " + dir.filename().string() + "  (" + hms(rate ? static_cast<double>(frames) / rate : 0.0) + ")";
            if(!err.empty()){
                errors += "\n- " + dir.filename().string() + ": " + err;
            }
        }
        else{
            errors += "\n- " + dir.filename().string() + ": " + err;
        }
    }
    if(report.empty() && errors.empty()){
        return;
    }
    std::string msg;
    if(!report.empty()){
        msg = "Il programma era stato chiuso durante una registrazione.\n"
              "Recuperato l'audio scritto fino all'ultimo backup (al massimo 2 s persi):" +
              report;
    }
    if(!errors.empty()){
        msg += (msg.empty() ? "" : "\n\n") + std::string("Problemi nel recupero:") + errors;
    }
    msg += "\n\nCartella: " + m_recRoot.string();
    setStatus(report.empty() ? "Recupero registrazioni non riuscito" : "Registrazioni interrotte recuperate");
    fl_message_title("Registrazioni recuperate");
    fl_message("%s", msg.c_str());
}

std::string MainWindow::updRepo() const
{
    return m_cfg.updates.repository.empty() ? std::string(ZL8_GIT_REPOSITORY) : m_cfg.updates.repository;
}

// ---------------------------------------------------------------------------
// Schermata STAGE: etichette dei canali, libreria di sorgenti, mappa del palco
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Restituisce un livello in dB come testo breve.
 * @param db Livello in dB.
 * @return Un livello in dB come testo breve.
 */
std::string stageDbText(float db)
{
    char buf[16];
    if(db <= kFaderMinDb){
        std::snprintf(buf, sizeof buf, "-inf");
    }
    else{
        std::snprintf(buf, sizeof buf, "%+.1f", db);
    }
    return buf;
}
}  // namespace

Fl_Group* MainWindow::buildStage(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Stage)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int lx = x + 12, lw = 300;
    sectionTitle(lx, y + 8, lw, "SORGENTI (CANALI)");
    // La libreria (5 righe di icone) e il suggerimento hanno la precedenza: la lista prende il resto.
    const int cols = 4, bw = lw / cols, bh = 60;
    const int iconRows = static_cast<int>((sourceTypes().size() + cols - 1) / cols);
    const int listH = std::max(120, h - 36 - 42 - 28 - iconRows * bh - 60);
    m_stList = new Fl_Hold_Browser(lx, y + 36, lw, listH);
    m_stList->textsize(13);
    m_stList->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(Fl::event_clicks() && stageSelectedValid(self)){
            self->editChannelLabel(self->stageSelected());
        }
        self->updateStage();
    },
                       this);
    int yy = m_stList->y() + m_stList->h() + 6;
    auto* place = new Fl_Button(lx, yy, 98, 30, "Sul palco");
    place->tooltip("Mette la sorgente scelta sulla mappa (poi trascinala nella posizione reale)");
    place->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(stageSelectedValid(self)){
            self->placeOnStage(self->stageSelected());
        }
    },
                    this);
    auto* remove = new Fl_Button(lx + 101, yy, 98, 30, "Togli");
    remove->tooltip("Toglie la sorgente scelta dalla mappa (anche: clic destro sulla mappa)");
    remove->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(!stageSelectedValid(self)){
            return;
        }
        auto& s = self->m_mixer.strip(self->stageSelected());
        s.stageX = s.stageY = -1.0f;
        self->refreshStageList();
        self->updateStage();
    },
                     this);
    auto* edit = new Fl_Button(lx + 202, yy, 98, 30, "Etichetta...");
    edit->tooltip("Nome, etichetta e tipo di sorgente (anche: doppio clic nella lista)");
    edit->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(stageSelectedValid(self)){
            self->editChannelLabel(self->stageSelected());
        }
    },
                   this);
    yy += 42;
    sectionTitle(lx, yy, lw, "LIBRERIA (clic = tipo del canale scelto)");
    yy += 28;
    const auto& types = sourceTypes();
    for(size_t i = 0; i < types.size(); ++i){
        auto* b = new SourceIconButton(lx + static_cast<int>(i % cols) * bw, yy + static_cast<int>(i / cols) * bh, bw - 2,
                                       bh - 2, types[i].id, types[i].name);
        b->copy_label(types[i].shortName);
        b->callback([](Fl_Widget* wd, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            if(!stageSelectedValid(self)){
                self->setStatus("STAGE: scegli prima un canale nella lista");
                return;
            }
            const size_t gi = self->stageSelected();
            self->m_mixer.strip(gi).source = static_cast<SourceIconButton*>(wd)->sourceId();
            if(self->m_mixer.strip(gi).stageX < 0){
                self->placeOnStage(gi);
            }
            self->syncStripUi(gi);
            self->refreshStageList();
            self->updateStage();
        },
                    this);
        m_stIcons.push_back(b);
    }
    auto* hint = new Fl_Box(lx, y + h - 50, lw, 46,
                            "Mappa: trascina = sposta, clic = volume/pan/mute/solo, "
                            "clic destro = togli. Salvata con mixer e profili.");
    hint->labelsize(11);
    hint->labelcolor(fl_rgb_color(170, 170, 170));
    hint->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);

    const int mx = lx + lw + 14;
    m_stMap = new StageMap(mx, y + 8, x + w - mx - 10, h - 16);
    m_stMap->m_onSelect = [this](size_t id) {
        for(size_t r = 0; r < m_stRows.size(); ++r){
            if(m_stRows[r] == id){
                m_stList->select(static_cast<int>(r) + 1);
            }
        }
    };
    m_stMap->m_onMove = [this](size_t id, float px, float py) {
        if(id >= m_mixer.stripCount()){
            return;
        }
        m_mixer.strip(id).stageX = px;
        m_mixer.strip(id).stageY = py;
        updateStage();
    };
    m_stMap->m_onClick = [this](size_t id, int sx, int sy) { showStagePopup(id, sx, sy); };
    m_stMap->m_onRemove = [this](size_t id) {
        if(id >= m_mixer.stripCount()){
            return;
        }
        m_mixer.strip(id).stageX = m_mixer.strip(id).stageY = -1.0f;
        if(m_stPop && m_stPop->shown() && m_stPopG == id){
            m_stPop->hide();
        }
        refreshStageList();
        updateStage();
    };
    g->resizable(m_stMap);
    g->end();
    return g;
}

bool MainWindow::stageSelectedValid(const MainWindow* self)
{
    const int v = self->m_stList ? self->m_stList->value() : 0;
    return v > 0 && static_cast<size_t>(v) <= self->m_stRows.size() && self->m_stRows[static_cast<size_t>(v) - 1] < self->m_mixer.stripCount();
}

size_t MainWindow::stageSelected() const
{
    const int v = m_stList ? m_stList->value() : 0;
    return v > 0 && static_cast<size_t>(v) <= m_stRows.size() ? m_stRows[static_cast<size_t>(v) - 1] : static_cast<size_t>(-1);
}

void MainWindow::refreshStageList()
{
    if(!m_stList){
        return;
    }
    const size_t sel = stageSelected();
    const int top = m_stList->topline();
    m_stList->clear();
    m_stRows.clear();
    for(size_t gi = 0; gi < m_mixer.stripCount(); ++gi){
        const auto& s = m_mixer.strip(gi);
        const auto* t = findSourceType(s.source);
        std::string line = (s.stageX >= 0 ? "@b@." : "@.") + s.name;
        if(!s.label.empty()){
            line += "  -  " + s.label;
        }
        else if(t){
            line += "  -  " + std::string(t->name);
        }
        m_stList->add(line.c_str());
        m_stRows.push_back(gi);
        if(gi == sel){
            m_stList->select(static_cast<int>(m_stRows.size()));
        }
    }
    m_stList->topline(top);
}

void MainWindow::placeOnStage(size_t gi)
{
    if(gi >= m_mixer.stripCount()){
        return;
    }
    // Primo posto libero su una griglia, dal fronte palco verso il fondo.
    auto freeAt = [&](float px, float py) {
        for(size_t k = 0; k < m_mixer.stripCount(); ++k){
            const auto& s = m_mixer.strip(k);
            if(k != gi && s.stageX >= 0 && std::fabs(s.stageX - px) < 0.1f && std::fabs(s.stageY - py) < 0.18f){
                return false;
            }
        }
        return true;
    };
    float bx = 0.5f, by = 0.5f;
    bool found = false;
    for(int row = 0; row < 5 && !found; ++row){
        for(int col = 0; col < 8 && !found; ++col){
            const float px = 0.06f + col * 0.125f, py = 0.9f - row * 0.2f;
            if(freeAt(px, py)){
                bx = px;
                by = py;
                found = true;
            }
        }
    }
    m_mixer.strip(gi).stageX = bx;
    m_mixer.strip(gi).stageY = by;
    refreshStageList();
    updateStage();
}

void MainWindow::updateStage()
{
    if(!m_stMap){
        return;
    }
    const bool visible = m_pages->value() == m_screens[static_cast<size_t>(Screen::Stage)];
    if(visible){
        const size_t sel = stageSelected();
        std::vector<StageMap::Token> tokens;
        for(size_t gi = 0; gi < m_mixer.stripCount(); ++gi){
            const auto& s = m_mixer.strip(gi);
            if(s.stageX < 0 || s.stageY < 0){
                continue;
            }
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
            t.audible = m_mixer.audible(gi);
            t.levelDb = gi < m_stLevel.size() ? m_stLevel[gi] : -90.0f;
            t.selected = gi == sel;
            tokens.push_back(std::move(t));
        }
        m_stMap->setTokens(std::move(tokens));
    }
    if(m_stPop && m_stPop->shown() && m_stPopG < m_stMeter.size()){
        const auto& m = m_stMeter[m_stPopG];
        m_stPopMeter->update(0, m.peak, m.rms, m.clip, static_cast<float>(kTimerSec));
        m_stPopMeter->redraw();
    }
}

void MainWindow::syncStripUi(size_t gi)
{
    if(gi >= m_mixer.stripCount()){
        return;
    }
    const auto& s = m_mixer.strip(gi);
    for(auto& ui : m_strips){
        if(ui.global != gi){
            continue;
        }
        ui.fader->setDb(s.faderDb);
        ui.pan->value(s.pan);
        ui.mute->value(s.mute);
        ui.solo->value(s.solo);
        if(ui.name->value() != s.name){
            ui.name->value(s.name.c_str());
        }
        ui.badge->set(s.source, s.label);
        ui.fader->redraw();
        ui.pan->redraw();
        ui.mute->redraw();
        ui.solo->redraw();
    }
    publishMixer();
    if(m_stPop && m_stPop->shown() && m_stPopG == gi){
        refreshStagePopup();
    }
}

void MainWindow::showStagePopup(size_t gi, int screenX, int screenY)
{
    if(gi >= m_mixer.stripCount()){
        return;
    }
    if(!m_stPop){
        const int pw = 250, ph = 330;
        Fl_Group::current(nullptr);  // finestra indipendente
        m_stPop = new Fl_Window(pw, ph, "Regolazione rapida");
        m_stPop->color(fl_rgb_color(32, 33, 36));
        m_stPopTitle = new Fl_Box(10, 6, pw - 50, 44);
        m_stPopTitle->labelfont(FL_HELVETICA_BOLD);
        m_stPopTitle->labelsize(14);
        m_stPopTitle->labelcolor(fl_rgb_color(235, 235, 235));
        m_stPopTitle->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
        auto* close = new Fl_Button(pw - 38, 8, 30, 28, "X");
        close->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->m_stPop->hide(); }, this);
        m_stPopFader = new L8Fader(10, 56, 70, 230);
        m_stPopFader->tooltip("Volume del canale (doppio clic = 0 dB)");
        m_stPopFader->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->m_mixer.strip(self->m_stPopG).faderDb = self->m_stPopFader->db();
            self->syncStripUi(self->m_stPopG);
        },
                               this);
        m_stPopMeter = new LevelMeterBank(84, 56, 18, 230);
        m_stPopMeter->setChannels({""});
        m_stPopMeter->setCompact(true);
        m_stPopDb = new Fl_Box(10, 290, 100, 24);
        m_stPopDb->labelfont(FL_COURIER_BOLD);
        m_stPopDb->labelsize(13);
        m_stPopDb->labelcolor(fl_rgb_color(225, 225, 225));
        m_stPopPan = new PanKnob(140, 60, 70, 70);
        m_stPopPan->tooltip("PAN (doppio clic = centro)");
        m_stPopPan->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->m_mixer.strip(self->m_stPopG).pan = static_cast<float>(self->m_stPopPan->value());
            self->syncStripUi(self->m_stPopG);
        },
                             this);
        m_stPopSolo = new LitButton(120, 150, 110, 40, "SOLO", fl_rgb_color(240, 200, 40));
        m_stPopSolo->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->m_mixer.strip(self->m_stPopG).solo = self->m_stPopSolo->value() != 0;
            self->syncStripUi(self->m_stPopG);
        },
                              this);
        m_stPopMute = new LitButton(120, 198, 110, 40, "MUTE", fl_rgb_color(230, 40, 40));
        m_stPopMute->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->m_mixer.strip(self->m_stPopG).mute = self->m_stPopMute->value() != 0;
            self->syncStripUi(self->m_stPopG);
        },
                              this);
        auto* edit = new Fl_Button(120, 250, 110, 30, "Etichetta...");
        edit->callback([](Fl_Widget*, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->editChannelLabel(self->m_stPopG);
        },
                       this);
        m_stPop->end();
        m_stPop->set_non_modal();  // sopra la finestra principale, che resta utilizzabile
    }
    m_stPopG = gi;
    refreshStagePopup();
    m_stPopMeter->setChannels({""});
    // Accanto al punto cliccato, dentro lo schermo.
    int sx, sy, sw, sh;
    Fl::screen_work_area(sx, sy, sw, sh, screenX, screenY);
    // screenX/screenY = angolo in alto a destra del token: a destra se c'è posto, altrimenti a sinistra.
    int px = screenX + 8;
    if(px + m_stPop->w() > sx + sw){
        px = screenX - StageMap::kTokenW - 8 - m_stPop->w();
    }
    px = std::clamp(px, sx, sx + sw - m_stPop->w());
    const int py = std::clamp(screenY - 20, sy + 30, sy + sh - m_stPop->h());
    m_stPop->position(px, py);
    m_stPop->show();
}

void MainWindow::refreshStagePopup()
{
    if(!m_stPop || m_stPopG >= m_mixer.stripCount()){
        return;
    }
    const auto& s = m_mixer.strip(m_stPopG);
    const auto* t = findSourceType(s.source);
    m_stPopTitleText = s.name + (s.label.empty() ? std::string() : "\n" + s.label) +
                       (s.label.empty() && t ? "\n" + std::string(t->name) : std::string());
    m_stPopTitle->label(m_stPopTitleText.c_str());
    m_stPopFader->setDb(s.faderDb);
    m_stPopPan->value(s.pan);
    m_stPopMute->value(s.mute);
    m_stPopSolo->value(s.solo);
    m_stPopDbText = s.faderDb <= kFaderMinDb ? "-inf dB" : stageDbText(s.faderDb) + " dB";
    m_stPopDb->label(m_stPopDbText.c_str());
    m_stPop->redraw();
}

void MainWindow::editChannelLabel(size_t gi)
{
    if(gi >= m_mixer.stripCount()){
        return;
    }
    const ChannelStrip shownStrip = m_mixer.strip(gi);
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
    for(size_t i = 0; i < types.size(); ++i){
        type->add(types[i].name);
        if(shownStrip.source == types[i].id){
            cur = static_cast<int>(i) + 1;
        }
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
    while(dlg.shown()){
        Fl::wait();
    }
    // Con la finestra aperta il mixer può essere stato ricostruito (dispositivo
    // ricollegato, altro brano dal telefono): la striscia si riprende da capo.
    if(result != 1 || gi >= m_mixer.stripCount()){
        return;
    }
    auto& s = m_mixer.strip(gi);
    s.name = name->value();
    s.label = label->value();
    s.source = type->value() > 0 ? types[static_cast<size_t>(type->value()) - 1].id : "";
    const bool wantStage = stage->value() != 0;
    if(!wantStage){
        s.stageX = s.stageY = -1.0f;
    }
    syncStripUi(gi);
    if(wantStage && s.stageX < 0){
        placeOnStage(gi);
    }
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

/**
 * @brief Restituisce il nome breve del dispositivo che usa il browser.
 * @param ua Intestazione User-Agent.
 * @return Il nome breve del dispositivo che usa il browser.
 */
std::string shortAgent(const std::string& ua)
{
    for(const char* k : {"iPhone", "iPad", "Android", "Windows", "Macintosh", "Linux"}){
        if(ua.find(k) != std::string::npos){
            return std::string(k) == "Macintosh" ? "Mac" : k;
        }
    }
    return "browser";
}
}  // namespace

Fl_Group* MainWindow::buildRemote(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Remote)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    for(auto& b : m_remMon){
        b[0] = b[1] = -90.0f;
    }
    const int lx = x + 30, lw = 600;
    int yy = y + 20;
    sectionTitle(lx, yy, lw, "CONTROLLO DA TELEFONO O TABLET");
    yy += 34;
    m_remEnable = new Fl_Check_Button(lx + 150, yy, lw - 150, 26, "Avvia all'apertura del programma");
    m_remEnable->value(m_cfg.remote.enabled);
    yy += 36;
    m_remPort = new Fl_Input(lx + 150, yy, 110, 28, "Porta");
    m_remPort->value(std::to_string(m_cfg.remote.port).c_str());
    m_remPort->tooltip("1024..65535 (8080 di solito va bene)");
    m_remPin = new Fl_Input(lx + 400, yy, 120, 28, "Codice PIN");
    // Chi non ha mai usato il controllo da telefono parte con un codice casuale;
    // chi vuole il server aperto può svuotare il campo.
    m_remPin->value(m_cfg.remote.pin.empty() && !m_cfg.remote.enabled ? randomRemotePin().c_str() : m_cfg.remote.pin.c_str());
    m_remPin->tooltip("Da 4 a 8 cifre, chiesto dal telefono al primo accesso. Vuoto = nessun codice (sconsigliato)");
    yy += 42;
    m_remStart = new Fl_Button(lx + 150, yy, 130, 32, "Avvia");
    m_remStart->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        if(self->m_remote.running()){
            self->stopRemote();
        }
        else{
            self->startRemote();
        }
    },
                         this);
    auto* save = new Fl_Button(lx + 290, yy, 100, 32, "Salva");
    save->tooltip("Salva porta, PIN e avvio automatico in config/user.json");
    save->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->readRemoteControls();
        if(!self->m_remError.empty()){
            self->setStatus(self->m_remError);
            return;
        }
        std::string err;
        if(saveConfig(self->m_paths.userConfig, self->m_cfg, err)){
            commitUserSettings(self->m_paths.root / "config");
            self->setStatus("Impostazioni del controllo remoto salvate");
        }
        else{
            self->setStatus("Errore nel salvataggio: " + err);
        }
    },
                   this);
    yy += 44;
    m_remStatus = new Fl_Box(lx, yy, lw, 44);
    m_remStatus->labelsize(14);
    m_remStatus->labelfont(FL_HELVETICA_BOLD);
    m_remStatus->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    yy += 54;

    sectionTitle(lx, yy, lw, "INDIRIZZI DEL PC (da aprire sul telefono)");
    auto* refresh = new Fl_Button(lx + lw - 100, yy - 2, 100, 26, "Aggiorna");
    refresh->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->refreshRemoteAddresses(); }, this);
    yy += 30;
    m_remAddr = new Fl_Hold_Browser(lx, yy, lw, 110);
    m_remAddr->textsize(14);
    m_remAddr->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int v = self->m_remAddr->value();
        if(v > 0 && static_cast<size_t>(v) <= self->m_remUrls.size()){
            self->m_remUrlText = self->m_remUrls[static_cast<size_t>(v) - 1];
            self->m_remQr->setText(self->m_remUrlText);
            self->m_remUrlBig->label(self->m_remUrlText.c_str());
        }
    },
                        this);
    yy += 120;
    sectionTitle(lx, yy, lw, "DISPOSITIVI COLLEGATI");
    yy += 28;
    m_remClients = new Fl_Box(lx, yy, lw, 48);
    m_remClients->labelsize(13);
    m_remClients->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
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
    m_remQr = new QrView(rx + (rw - qs) / 2, y + 54, qs, qs);
    m_remUrlBig = new Fl_Box(rx, y + 60 + qs, rw, 40);
    m_remUrlBig->labelsize(26);
    m_remUrlBig->labelfont(FL_COURIER_BOLD);
    m_remUrlBig->labelcolor(fl_rgb_color(240, 240, 240));
    m_remUrlBig->align(FL_ALIGN_INSIDE | FL_ALIGN_CENTER);
    auto* spacer = new Fl_Box(rx, y + 110 + qs, rw, std::max(1, h - 120 - qs));
    g->resizable(spacer);
    g->end();

    refreshRemoteAddresses();
    if(m_rebuilding){
        // Schermata ricostruita: il server resta com'è, lo stato torna dai vecchi widget.
    }
    else if(m_cfg.remote.enabled){
        startRemote();
    }
    else{
        m_remStatusText = "Fermo. Premi Avvia per accendere il controllo da telefono.";
        m_remStatus->label(m_remStatusText.c_str());
    }
    return g;
}

void MainWindow::readRemoteControls()
{
    m_remError.clear();
    m_cfg.remote.enabled = m_remEnable->value() != 0;
    const std::string portText = m_remPort->value();
    const bool digits = !portText.empty() && portText.size() <= 5 &&
                        std::all_of(portText.begin(), portText.end(), [](char c) { return c >= '0' && c <= '9'; });
    const unsigned long port = digits ? std::stoul(portText) : 0;
    if(port < 1024 || port > 65535){
        m_remError = "Porta non valida: usa un numero tra 1024 e 65535";
    }
    else{
        m_cfg.remote.port = static_cast<unsigned>(port);
    }
    const std::string pin = m_remPin->value();
    const bool pinDigits = std::all_of(pin.begin(), pin.end(), [](char c) { return c >= '0' && c <= '9'; });
    if(!pin.empty() && (!pinDigits || pin.size() < 4 || pin.size() > 8)){
        m_remError = "PIN non valido: da 4 a 8 cifre (o vuoto)";
    }
    else if(m_remError.empty()){
        m_cfg.remote.pin = pin;
    }
}

void MainWindow::startRemote()
{
    const std::string oldPin = m_cfg.remote.pin;
    readRemoteControls();
    if(m_remError.empty() && m_cfg.remote.pin != oldPin){  // lo stesso codice anche al prossimo avvio
        std::string err;
        if(!saveConfig(m_paths.userConfig, m_cfg, err)){
            setStatus("PIN non salvato: " + err);
        }
    }
    if(m_remError.empty()){
        std::string err;
        if(!m_remote.start("0.0.0.0", m_cfg.remote.port, m_cfg.remote.pin, err)){
            m_remError = "Server non avviato: " + err;
        }
    }
    if(!m_remError.empty()){
        m_remStatusText = m_remError;
        m_remStatus->labelcolor(fl_rgb_color(235, 80, 70));
    }
    else{
        m_remStatusText = "ATTIVO sulla porta " + std::to_string(m_remote.port()) +
                          (m_cfg.remote.pin.empty() ? "  -  nessun PIN: chiunque sulla rete può comandare il mixer"
                                                    : "  -  protetto da PIN");
        m_remStatus->labelcolor(m_cfg.remote.pin.empty() ? fl_rgb_color(245, 190, 60) : fl_rgb_color(90, 210, 110));
        m_remote.publishState(remoteStateJson());
    }
    m_remStatus->label(m_remStatusText.c_str());
    m_remStatus->redraw();
    m_remStart->label(m_remote.running() ? "Ferma" : "Avvia");
    m_remStart->redraw();
    refreshRemoteAddresses();
}

void MainWindow::stopRemote()
{
    m_remote.stop();
    m_remStatusText = "Fermo. Premi Avvia per accendere il controllo da telefono.";
    m_remStatus->labelcolor(fl_rgb_color(225, 225, 225));
    m_remStatus->label(m_remStatusText.c_str());
    m_remStatus->redraw();
    m_remStart->label("Avvia");
    m_remStart->redraw();
    m_remClientsText.clear();
    m_remClients->label("");
    m_remClients->redraw();
}

void MainWindow::refreshRemoteAddresses()
{
    const unsigned port = m_remote.running() ? m_remote.port() : m_cfg.remote.port;
    const std::string keep = m_remUrlText;
    m_remUrls.clear();
    m_remAddr->clear();
    for(const auto& a : localIPv4Addresses()){
        const std::string url = "http://" + a.address + (port == 80 ? "" : ":" + std::to_string(port));
        m_remUrls.push_back(url);
        m_remAddr->add(("@." + url + "     " + a.interfaceName + (a.hotspot ? "   [HOTSPOT]" : "")).c_str());
    }
    if(m_remUrls.empty()){
        m_remAddr->add("@.Nessuna rete attiva: accendi l'hotspot o collega il Wi-Fi, poi Aggiorna");
    }
    // Si tiene l'indirizzo scelto prima, altrimenti il primo (l'hotspot, se c'è).
    int sel = m_remUrls.empty() ? 0 : 1;
    for(size_t i = 0; i < m_remUrls.size(); ++i){
        if(m_remUrls[i] == keep){
            sel = static_cast<int>(i) + 1;
        }
    }
    m_remAddr->value(sel);
    m_remUrlText = sel > 0 ? m_remUrls[static_cast<size_t>(sel) - 1] : std::string();
    m_remQr->setText(m_remUrlText);
    m_remUrlBig->label(m_remUrlText.c_str());
    m_remUrlBig->redraw();
}

void MainWindow::updateRemote()
{
    if(!m_remote.running()){
        return;
    }
    bool changed = false;
    if(!m_remBusy){
        m_remBusy = true;  // LOAD o cambio brano possono aprire una conferma modale
        for(const auto& c : m_remote.takeCommands()){
            m_remPending.push_back(c);
        }
        // Un comando LIVE può ricostruire le schermate: con un menu a tendina
        // aperto sul PC aspetta, mentre fader e mute passano subito.
        const bool menuOpen = Fl::grab() != nullptr;
        std::vector<RemoteCommand> todo;
        todo.swap(m_remPending);
        for(const auto& c : todo){
            if(menuOpen && c.type == RemoteCommand::Type::Live){
                m_remPending.push_back(c);
                continue;
            }
            applyRemoteCommand(c);
            changed = true;
        }
        m_remBusy = false;
    }
    // Partenza o fine del tempo: i telefoni devono saperlo subito, non al giro successivo.
    const auto clock = m_engine.metronomeClock();
    const bool wasRunning = m_remClock.running;
    m_remClock = clock;
    m_remClock.running = clock.running && m_engine.isActive();
    changed = changed || m_remClock.running != wasRunning;
    if(++m_remTick % 6 == 0 || changed){
        m_remote.publishState(remoteStateJson());
    }
    if(m_remTick % 30 == 0){
        const auto clients = m_remote.recentClients(5.0);
        std::string t;
        for(const auto& c : clients){
            t += (t.empty() ? "" : "\n") + c.address + "   (" + shortAgent(c.agent) + ")";
        }
        if(t.empty()){
            t = "Nessuno (la pagina interroga il PC 4 volte al secondo mentre è aperta)";
        }
        if(t != m_remClientsText){
            m_remClientsText = t;
            m_remClients->label(m_remClientsText.c_str());
            m_remClients->redraw();
        }
    }
}

void MainWindow::applyRemoteCommand(const RemoteCommand& c)
{
    using T = RemoteCommand::Type;
    const auto strip = static_cast<size_t>(std::max(c.strip, 0));
    const bool stripOk = c.strip >= 0 && strip < m_mixer.stripCount();
    const bool busOk = c.bus >= 0 && c.bus < static_cast<int>(kMonitorBuses);
    const auto bus = static_cast<unsigned>(std::max(c.bus, 0));
    const float db = std::clamp(c.value, kFaderMinDb, kFaderMaxDb);
    // Mandata: aggiorna anche la striscia di MONITOR se è il bus visibile.
    auto syncSend = [&](size_t g) {
        if(bus != m_monSel){
            return;
        }
        const auto& sd = m_mixer.monitorSend(bus, g);
        for(auto& ui : m_monStrips){
            if(ui.global != g){
                continue;
            }
            ui.fader->setDb(sd.levelDb);
            ui.mute->value(sd.mute);
            ui.fader->redraw();
            ui.mute->redraw();
        }
    };
    switch(c.type){
        case T::Fader:
        case T::Pan:
        case T::Mute:
        case T::Solo:
        {
            if(!stripOk){
                return;
            }
            auto& s = m_mixer.strip(strip);
            if(c.type == T::Fader){
                s.faderDb = db;
            }
            else if(c.type == T::Pan){
                s.pan = std::clamp(c.value, -1.0f, 1.0f);
            }
            else if(c.type == T::Mute){
                s.mute = c.on;
            }
            else{
                s.solo = c.on;
            }
            syncStripUi(strip);  // strisce del MIXER, motore audio, mini mixer di STAGE
            break;
        }
        case T::MasterFader:
            m_mixer.master().faderDb = db;
            m_masterFader->setDb(db);
            m_masterFader->redraw();
            publishMixer();
            break;
        case T::MasterMute:
            m_mixer.master().mute = c.on;
            m_masterMute->value(c.on);
            m_masterMute->redraw();
            publishMixer();
            break;
        case T::SendLevel:
        case T::SendMute:
            if(!busOk || !stripOk){
                return;
            }
            if(c.type == T::SendLevel){
                m_mixer.monitorSend(bus, strip).levelDb = db;
            }
            else{
                m_mixer.monitorSend(bus, strip).mute = c.on;
            }
            syncSend(strip);
            publishMonitors();
            break;
        case T::MonitorFader:
        case T::MonitorMute:
            if(!busOk){
                return;
            }
            if(c.type == T::MonitorFader){
                m_mixer.monitor(bus).faderDb = db;
            }
            else{
                m_mixer.monitor(bus).mute = c.on;
            }
            if(bus == m_monSel){
                refreshMonitorPanel();
            }
            publishMonitors();
            break;
        case T::Live:
            if(c.action >= 0 && c.action < static_cast<int>(kRemoteLiveActions.size())){
                liveAction(c.action);
            }
            break;
        case T::Record: remoteRecord(c.on); break;
        case T::Metronome:
            // Una registrazione nuova partita senza metronomo non ha un tempo da seguire.
            if(!m_recording || m_overdubbing || m_metroRec){
                m_metroOn = c.on;
                m_rvMetro->showState(c.on);
                applyMetronome();
            }
            break;
    }
}

void MainWindow::remoteRecord(bool start)
{
    ++m_remRecCount;
    if(start == m_recording){
        return;  // già fatto: comando ripetuto
    }
    if(!start){
        const bool overdub = m_overdubbing;
        stopRecording();
        m_remRecText = m_takeDir.empty() ? "Annullata durante il conteggio"
                       : overdub         ? "Sovraincisione fermata: riascoltala sul PC"
                                         : "Registrazione fermata: riascoltala e salvala sul PC";
        return;
    }
    if(Fl::modal() || Fl::grab()){
        m_remRecText = "Non avviata: sul PC c'è una finestra o un menu aperto";
        return;
    }
    startRecording();
    m_remRecText.clear();
    if(!m_recording){
        // Il motivo è quello della barra di stato.
        const auto from = m_statusText.find_first_not_of(' ');
        m_remRecText = from == std::string::npos ? "Registrazione non avviata" : m_statusText.substr(from);
    }
}

std::string MainWindow::remoteStateJson() const
{
    using nlohmann::json;
    // In double: arrotondati, senza le cifre spurie della conversione da float.
    auto r1 = [](float v) { return std::round(static_cast<double>(v) * 10.0) / 10.0; };
    auto r3 = [](float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; };
    json strips = json::array();
    for(size_t g = 0; g < m_mixer.stripCount(); ++g){
        const auto& s = m_mixer.strip(g);
        const auto* type = findSourceType(s.source);
        strips.push_back({{"id", g},
                          {"name", s.name},
                          {"label", s.label},
                          {"source", s.source},
                          {"sourceName", type ? type->name : ""},
                          {"virtual", g >= m_mixer.size()},
                          {"db", r1(s.faderDb)},
                          {"pos", r3(faderDbToPos(s.faderDb))},
                          {"pan", r3(s.pan)},
                          {"mute", s.mute},
                          {"solo", s.solo},
                          {"audible", m_mixer.audible(g)},
                          {"level", r1(g < m_stLevel.size() ? m_stLevel[g] : -90.0f)}});
    }
    json monitors = json::array();
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        const auto& m = m_mixer.monitor(b);
        json sends = json::array();
        for(size_t g = 0; g < m_mixer.stripCount(); ++g){
            const auto& sd = m_mixer.monitorSend(b, g);
            sends.push_back({{"db", r1(sd.levelDb)}, {"pos", r3(faderDbToPos(sd.levelDb))}, {"mute", sd.mute}});
        }
        monitors.push_back({{"name", m.name},
                            {"db", r1(m.faderDb)},
                            {"pos", r3(faderDbToPos(m.faderDb))},
                            {"mute", m.mute},
                            {"level", {r1(m_remMon[b][0]), r1(m_remMon[b][1])}},
                            {"sends", std::move(sends)}});
    }
    const auto& ms = m_mixer.master();
    auto trim = [](std::string t) {
        const auto a = t.find_first_not_of(' ');
        return a == std::string::npos ? std::string() : t.substr(a);
    };
    const auto lt = liveTexts();
    std::string scene = trim(lt[2]);
    if(scene.rfind("SCENA: ", 0) == 0){
        scene = scene.substr(7);
    }
    const bool playing = m_engine.backing().state() == BackingPlayer::State::Playing ||
                         m_engine.multitrack().state() == BackingPlayer::State::Playing;
    // Istanti in millisecondi dell'orologio del PC (X-ZL8-Time): il telefono calcola da solo i battiti.
    // Si aggiunge metà del giro di andata e ritorno: il battito si sente dopo che è stato calcolato.
    const auto& mt = m_cfg.review.metronome;
    const double rate = std::max(1u, m_engine.status().sampleRate);
    const double heardMs = static_cast<double>(m_remClock.steadyUs) / 1000.0 + roundTripMs() / 2.0;
    const auto at = [&](double samples) { return heardMs + (samples - static_cast<double>(m_remClock.position)) * 1000.0 / rate; };
    const json metro = {{"on", m_metroOn},
                        {"bpm", mt.bpm},
                        {"beats", mt.beatsPerBar},
                        {"accent", mt.accent},
                        {"running", m_metroOn && m_remClock.running},
                        {"locked", m_recording && !m_overdubbing && !m_metroRec},
                        {"zeroAt", at(m_metroFirst * rate)},
                        {"startAt", at(static_cast<double>(m_remClock.startAt))}};
    const json rec = {{"on", m_recording},
                      {"paused", m_recording && m_engine.recorder().status().state == Recorder::State::Paused},
                      {"overdub", m_recording ? m_overdubbing : !m_takeDir.empty() && m_rvOverdub->value() != 0},
                      {"time", m_recTimeText},
                      {"n", m_remRecCount},
                      {"text", m_recording ? std::string() : m_remRecText}};
    const json j = {{"engine", engineStateName(m_engine.status().state)},
                    {"rec", rec},
                    {"metro", metro},
                    {"minDb", kFaderMinDb},
                    {"maxDb", kFaderMaxDb},
                    {"strips", std::move(strips)},
                    {"master",
                     {{"db", r1(ms.faderDb)},
                      {"pos", r3(faderDbToPos(ms.faderDb))},
                      {"mute", ms.mute},
                      {"level", {r1(m_remMaster[0]), r1(m_remMaster[1])}}}},
                    {"monitors", std::move(monitors)},
                    {"live",
                     {{"song", trim(lt[0])},
                      {"next", trim(lt[1])},
                      {"scene", scene == "-" ? std::string() : scene},
                      {"player", trim(lt[3])},
                      {"rec", m_recording ? trim(lt[5]) : std::string()},
                      {"playing", playing}}}};
    // Un nome non in UTF-8 (es. file copiato da un altro sistema) non deve fermare il programma.
    return j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// ---------------------------------------------------------------------------
// SPARTITO: spartito che segue l'esecuzione e direttore per i musicisti
// ---------------------------------------------------------------------------
namespace {
const char* const kFollowModes[] = {"Ascolto dei musicisti", "Base (BACKING TRACK)", "Tempo fisso (non ascolta)"};

/**
 * @brief Crea un campo numerico della schermata SPARTITO.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param label Etichetta del widget.
 * @param lo Valore minimo.
 * @param hi Valore massimo.
 * @param step Passo di modifica del valore.
 * @param tip Suggerimento del campo.
 * @return Campo creato.
 */
Fl_Value_Input* scoreNumber(int x, int y, int w, const char* label, double lo, double hi, double step, const char* tip)
{
    auto* v = new Fl_Value_Input(x, y, w, 28, label);
    v->bounds(lo, hi);
    v->step(step);
    v->tooltip(tip);
    v->when(FL_WHEN_RELEASE | FL_WHEN_ENTER_KEY);
    return v;
}
}  // namespace

Fl_Group* MainWindow::buildScore(int x, int y, int w, int h)
{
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
        self->m_scoreSetup.file.clear();
        self->clearScore();
        self->refreshScorePanel();
        self->saveScoreSetup();
    },
                    this);
    auto* full = new Fl_Button(lx + 216, yy, lw - 216, 30, "Direttore a schermo intero");
    full->tooltip("Finestra con solo il direttore: spostala sul secondo schermo per i musicisti (doppio clic = schermo intero)");
    full->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->showConductorWindow(); }, this);
    yy += 36;
    m_scFile = new Fl_Box(lx, yy, lw, 22);
    m_scFile->labelfont(FL_HELVETICA_BOLD);
    m_scFile->labelsize(14);
    m_scFile->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    yy += 22;
    m_scInfo = new Fl_Box(lx, yy, lw, 38);
    m_scInfo->labelsize(12);
    m_scInfo->labelcolor(fl_rgb_color(185, 185, 185));
    m_scInfo->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    yy += 42;

    sectionTitle(lx, yy, lw, "COSA SEGUIRE");
    yy += 28;
    const int fx = lx + 100, fw = lw - 100;
    m_scPart = new Fl_Choice(fx, yy, fw, 28, "Parte");
    m_scPart->tooltip("Le note da riconoscere: la parte di chi viene ascoltato, o tutte se ascolti l'insieme");
    m_scPart->callback(cb, this);
    yy += 32;
    m_scMode = new Fl_Choice(fx, yy, fw, 28, "Segue");
    for(const char* m : kFollowModes){
        m_scMode->add(m);
    }
    m_scMode->tooltip("Ascolto: rallenta e si ferma con i musicisti. Base: segue la base musicale. "
                      "Tempo fisso: ascolto spento, il direttore va ai BPM impostati (0 = tempo scritto)");
    m_scMode->callback(cb, this);
    yy += 32;
    m_scInput = new Fl_Choice(fx, yy, fw, 28, "Ascolta");
    m_scInput->tooltip("Ingresso del mixer da ascoltare (es. il violino), o il Master per l'insieme");
    m_scInput->callback(cb, this);
    yy += 32;
    m_scGate = scoreNumber(fx, yy, 70, "Silenzio dB", -90, -10, 1,
                           "Sotto questo livello i musicisti tacciono (guarda il livello ascoltato qui a destra)");
    m_scGate->callback(cb, this);
    m_scLevel = new Fl_Box(fx + 76, yy, fw - 76, 28);
    m_scLevel->labelsize(12);
    m_scLevel->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    yy += 32;
    m_scStop = scoreNumber(fx, yy, 70, "Fermo dopo s", 0.2, 5, 0.1,
                           "Silenzio dove lo spartito ha note per questo tempo = i musicisti si sono fermati");
    m_scStop->callback(cb, this);
    m_scTol = scoreNumber(fx + fw - 70, yy, 70, "Tolleranza", 0, 3, 0.5,
                          "Semitoni di differenza fra la nota suonata e quella scritta che contano ancora come giusti "
                          "(0..3). Serve a far andare avanti il direttore, non a controllare l'intonazione: "
                          "più alta = conta di più il tempo e meno le singole note");
    m_scTol->callback(cb, this);
    yy += 32;
    m_scOffset = scoreNumber(fx, yy, 70, "Base: inizio", 0, 600, 0.01,
                             "Base: secondo della base in cui cade il primo movimento della battuta 1");
    m_scOffset->callback(cb, this);
    m_scTempo = scoreNumber(fx + fw - 70, yy, 70, "BPM fissi", 0, 400, 1,
                            "Tempo fisso: movimenti al minuto del direttore (20..400). 0 = tempo scritto nello spartito");
    m_scTempo->callback(cb, this);
    yy += 38;

    sectionTitle(lx, yy, lw, "COMANDI");
    yy += 28;
    m_scStart = new Fl_Button(lx, yy, 120, 34, "AVVIA");
    m_scStart->labelfont(FL_HELVETICA_BOLD);
    m_scStart->tooltip("Ascolto: aspetta il primo suono e parte con i musicisti");
    m_scStart->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        auto& f = self->m_engine.follower();
        if(f.running()){
            f.stop();
        }
        else{
            f.start();
        }
    },
                        this);
    auto* home = new Fl_Button(lx + 128, yy, 130, 34, "Dall'inizio");
    home->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->m_engine.follower().locate(0); }, this);
    yy += 40;
    m_scGoto = new Fl_Input(fx, yy, 70, 28, "Battuta");
    m_scGoto->tooltip("Numero della battuta da cui ripartire (anche clic sul rullo dello spartito)");
    m_scGoto->when(FL_WHEN_ENTER_KEY_ALWAYS);
    m_scGoto->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->scoreGotoMeasure(); }, this);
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
    m_scConductor = new ConductorView(rx, y + 12, rw, h - rollH - 32);
    m_scRoll = new ScoreRollView(rx, y + h - rollH - 12, rw, rollH);
    m_scRoll->m_onLocate = [this](double pos) { m_engine.follower().locate(pos); };
    g->end();

    if(!m_rebuilding){
        // Ultimo spartito aperto (senza profilo di brano).
        std::ifstream in{m_paths.root / "config" / "spartito.json", std::ios::binary};
        if(in){
            std::ostringstream ss;
            ss << in.rdbuf();
            ScoreSetup sc;
            if(scoreSetupFromJson(ss.str(), m_paths.root / "config", sc)){
                m_scoreSetup = sc;
                if(!sc.file.empty() && !loadScoreFile(sc.file, true)){
                    clearScore();
                }
                m_scoreSetup.follow = sc.follow;
            }
        }
        m_engine.follower().setSettings(m_scoreSetup.follow);
    }
    refreshScorePanel();
    return g;
}

void MainWindow::refreshScorePanel()
{
    if(!m_scPart){
        return;
    }
    const auto& f = m_scoreSetup.follow;
    m_scPart->clear();
    m_scPart->add("Tutte le parti");
    int partSel = 0;
    if(m_score){
        for(size_t i = 0; i < m_score->parts.size() && i < 64; ++i){
            m_scPart->add(menuText(std::to_string(i + 1) + ". " + m_score->parts[i].name).c_str());
            if(f.partMask == (uint64_t{1} << i)){
                partSel = static_cast<int>(i) + 1;
            }
        }
    }
    m_scPart->value(partSel);
    m_scMode->value(static_cast<int>(f.mode));
    const unsigned nIn = std::max(12u, m_engine.inputChannels());
    m_scInput->clear();
    m_scInput->add("MASTER (insieme, dal mixer)");
    for(unsigned c = 0; c < nIn; ++c){
        std::string name = c < m_engine.inputChannels() ? m_engine.inputChannelName(c) : "Ingresso " + std::to_string(c + 1);
        if(c < m_mixer.size() && !m_mixer.strip(c).label.empty()){
            name += "  -  " + m_mixer.strip(c).label;
        }
        m_scInput->add(menuText(name).c_str());
    }
    m_scInput->value(f.input == kFollowInputMaster ? 0 : std::clamp(f.input + 1, 1, static_cast<int>(nIn)));
    m_scGate->value(f.gateDb);
    m_scStop->value(f.stopSec);
    m_scOffset->value(f.backingOffsetSec);
    m_scTempo->value(std::round(f.fixedBpm));
    m_scTol->value(f.toleranceSemi);
    const bool audio = f.mode == FollowMode::Audio;
    audio ? m_scInput->activate() : m_scInput->deactivate();
    audio ? m_scGate->activate() : m_scGate->deactivate();
    audio ? m_scStop->activate() : m_scStop->deactivate();
    audio ? m_scTol->activate() : m_scTol->deactivate();
    f.mode == FollowMode::Backing ? m_scOffset->activate() : m_scOffset->deactivate();
    f.mode == FollowMode::Free ? m_scTempo->activate() : m_scTempo->deactivate();
    if(m_score){
        m_scFileText = m_scoreSetup.file.filename().string();
        const double bpm = m_score->tempos.empty() ? 120 : m_score->tempos.front().bpm;
        m_scInfoText = (m_score->title.empty() ? std::string("(senza titolo)") : m_score->title) +
                       (m_score->composer.empty() ? "" : " - " + m_score->composer) + "\n" +
                       std::to_string(m_score->parts.size()) + (m_score->parts.size() == 1 ? " parte, " : " parti, ") +
                       std::to_string(m_score->sourceMeasures) + " battute" +
                       (static_cast<int>(m_score->measures.size()) != m_score->sourceMeasures
                            ? " (" + std::to_string(m_score->measures.size()) + " con i ritornelli)"
                            : std::string()) +
                       ", tempo " + std::to_string(static_cast<int>(std::lround(bpm))) + ", " +
                       std::to_string(static_cast<int>(m_score->secondsAt(m_score->length()) / 60.0)) + "'" +
                       std::to_string(static_cast<int>(std::fmod(m_score->secondsAt(m_score->length()), 60.0))) + "\"";
    }
    else{
        m_scFileText = m_scoreSetup.file.empty() ? "Nessuno spartito" : m_scoreSetup.file.filename().string() + " (non letto)";
        m_scInfoText = "Esporta lo spartito in MusicXML da MuseScore, Finale, Sibelius o Dorico.";
    }
    m_scFile->label(m_scFileText.c_str());
    m_scInfo->label(m_scInfoText.c_str());
    m_scRoll->setScore(m_score, f.partMask);
    if(m_scGoto->parent()){
        m_scGoto->parent()->redraw();
    }
}

void MainWindow::readScoreControls()
{
    if(!m_scPart){
        return;
    }
    auto& f = m_scoreSetup.follow;
    const int part = m_scPart->value();
    // Senza spartito caricato (es. disco scollegato) l'elenco delle parti è vuoto: la scelta resta.
    if(m_score){
        f.partMask = part <= 0 ? 0 : uint64_t{1} << (part - 1);
    }
    f.mode = static_cast<FollowMode>(std::clamp(m_scMode->value(), 0, 2));
    const int in = m_scInput->value();
    f.input = in <= 0 ? kFollowInputMaster : in - 1;
    f.gateDb = static_cast<float>(std::clamp(m_scGate->value(), -90.0, -10.0));
    f.stopSec = static_cast<float>(std::clamp(m_scStop->value(), 0.2, 5.0));
    f.backingOffsetSec = std::clamp(m_scOffset->value(), 0.0, 600.0);
    const double bpm = m_scTempo->value();
    f.fixedBpm = bpm < 1 ? 0.0f : static_cast<float>(std::clamp(bpm, 20.0, 400.0));
    f.freeTempo = 1.0f;  // 0 BPM = esattamente il tempo scritto
    f.toleranceSemi = static_cast<float>(std::clamp(std::round(m_scTol->value() * 2.0) / 2.0, 0.0, 3.0));
    m_engine.follower().setSettings(f);
    refreshScorePanel();
    saveScoreSetup();
}

void MainWindow::saveScoreSetup()
{
    // Senza profilo di brano lo spartito si riapre all'avvio; con il profilo
    // viaggia nel profilo (salvataggio del brano).
    std::ofstream out{m_paths.root / "config" / "spartito.json", std::ios::binary | std::ios::trunc};
    if(out){
        out << scoreSetupToJson(m_scoreSetup, m_paths.root / "config");
    }
}

void MainWindow::openScoreFile()
{
    Fl_Native_File_Chooser fc;
    fc.title("Spartito MusicXML");
    fc.type(Fl_Native_File_Chooser::BROWSE_FILE);
    fc.filter("MusicXML\t*.{musicxml,xml,mxl,MUSICXML,XML,MXL}");
    if(!m_scoreSetup.file.empty()){
        fc.directory(m_scoreSetup.file.parent_path().string().c_str());
    }
    if(fc.show() != 0 || !fc.filename() || !*fc.filename()){
        return;
    }
    if(loadScoreFile(std::filesystem::path(fc.filename()), false)){
        m_scoreSetup.follow.partMask = 0;  // nuovo spartito: tutte le parti, poi si sceglie
        m_engine.follower().setSettings(m_scoreSetup.follow);
        refreshScorePanel();
        saveScoreSetup();
    }
}

bool MainWindow::loadScoreFile(const std::filesystem::path& file, bool quiet)
{
    auto sc = std::make_shared<Score>();
    std::string err;
    std::vector<std::string> warnings;
    if(!loadScore(file, *sc, err, &warnings)){
        if(!quiet){
            fl_alert("Spartito non letto:\n%s", err.c_str());
        }
        setStatus("Spartito non letto: " + err);
        return false;
    }
    m_score = sc;
    m_scoreSetup.file = file;
    m_engine.follower().setScore(m_score);
    m_engine.follower().setSettings(m_scoreSetup.follow);
    std::string msg = "Spartito: " + (sc->title.empty() ? file.filename().string() : sc->title);
    for(const auto& w : warnings){
        msg += "  | " + w;
    }
    setStatus(msg);
    refreshScorePanel();
    return true;
}

void MainWindow::clearScore()
{
    m_score.reset();
    m_engine.follower().setScore(nullptr);
    refreshScorePanel();
}

void MainWindow::scoreGotoMeasure()
{
    if(!m_score || !m_scGoto){
        return;
    }
    const std::string n = m_scGoto->value();
    const int m = m_score->findMeasure(n);
    if(m < 0){
        setStatus("Battuta " + n + " non trovata nello spartito");
        return;
    }
    m_engine.follower().locate(m_score->measures[static_cast<size_t>(m)].start);
    setStatus("Si riparte dalla battuta " + n);
}

void MainWindow::showConductorWindow()
{
    if(!m_condWin){
        m_condWin = new Fl_Double_Window(900, 600, "ZOOM L-8 ADVANCED - Direttore");
        m_condWinView = new ConductorView(0, 0, 900, 600);
        m_condWin->resizable(m_condWinView);
        m_condWin->end();
        m_condWin->size_range(320, 240);
        m_condWinView->m_fullscreenOnDoubleClick = true;
        m_condWin->callback([](Fl_Widget* w, void*) { w->hide(); });
    }
    m_condWin->show();
}

void MainWindow::updateScore()
{
    auto& f = m_engine.follower();
    if(m_scoreSetup.follow.mode == FollowMode::Backing){
        const auto& pl = m_engine.backing().state() != BackingPlayer::State::Empty ? m_engine.backing() : m_engine.multitrack();
        f.setBackingClock(pl.position(), pl.state() == BackingPlayer::State::Playing);
    }
    const bool tab = m_pages->value() == m_screens[static_cast<size_t>(Screen::Score)];
    const bool win = m_condWin && m_condWin->shown();
    if(!tab && !win && !m_remote.running()){
        return;
    }
    const auto s = f.state();
    if(tab){
        m_scConductor->setState(s);
        m_scRoll->setPosition(s.pos, s.status == FollowStatus::Following);
        const bool run = f.running();
        if(std::string(m_scStart->label()) != (run ? "FERMA" : "AVVIA")){
            m_scStart->label(run ? "FERMA" : "AVVIA");
            m_scStart->redraw();
        }
        char buf[64];
        if(m_scoreSetup.follow.mode == FollowMode::Audio){
            std::snprintf(buf, sizeof buf, "ascolto %.0f dB%s", std::max(-99.0f, s.levelDb),
                          s.levelDb > m_scoreSetup.follow.gateDb ? "  (suono)" : "  (silenzio)");
        }
        else{
            buf[0] = 0;
        }
        if(m_scLevelText != buf){
            m_scLevelText = buf;
            m_scLevel->label(m_scLevelText.c_str());
            m_scLevel->labelcolor(s.levelDb > m_scoreSetup.follow.gateDb ? fl_rgb_color(90, 210, 110) : fl_rgb_color(170, 170, 175));
            m_scLevel->redraw();
        }
    }
    if(win){
        m_condWinView->setState(s);
    }
    if(m_remote.running()){
        m_remote.publishScore(scoreStateJson(s));
    }
}

std::string MainWindow::scoreStateJson(const FollowState& s) const
{
    using nlohmann::json;
    auto r3 = [](double v) { return std::round(v * 1000.0) / 1000.0; };
    const json j = {{"status", followStatusName(s.status)},
                    {"following", s.status == FollowStatus::Following},
                    {"title", m_score ? m_score->title : std::string()},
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
Fl_Group* MainWindow::buildTuner(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::Tuner)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int lx = x + 20, lw = std::clamp(w * 34 / 100, 360, 440);
    const int fx = lx + 110, fw = lw - 110;
    int yy = y + 12;
    auto cb = [](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readTunerControls(); };

    sectionTitle(lx, yy, lw, "COSA ASCOLTARE");
    yy += 28;
    m_tuInput = new Fl_Choice(fx, yy, fw, 28, "Ingresso");
    m_tuInput->tooltip("L'ingresso del mixer dove è collegato lo strumento da accordare");
    m_tuInput->callback(cb, this);
    yy += 32;
    m_tuGate = scoreNumber(fx, yy, 70, "Soglia dB", -90, -10, 1,
                           "Sotto questo livello l'accordatore non legge (alzala se il rumore del palco dà letture false)");
    m_tuGate->callback(cb, this);
    m_tuLevel = new Fl_Box(fx + 76, yy, fw - 76, 28);
    m_tuLevel->labelsize(12);
    m_tuLevel->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT);
    yy += 38;

    sectionTitle(lx, yy, lw, "STRUMENTO");
    yy += 28;
    m_tuInstrument = new Fl_Choice(fx, yy, fw, 28, "Strumento");
    for(const auto& ins : tunerInstruments()){
        m_tuInstrument->add(menuText(ins.name).c_str());
    }
    m_tuInstrument->tooltip("Con uno strumento a corde la lettura è riferita alla corda più vicina");
    m_tuInstrument->callback(cb, this);
    yy += 32;
    m_tuString = new Fl_Choice(fx, yy, fw, 28, "Corda");
    m_tuString->tooltip("Automatica: la corda più vicina alla nota suonata. Una corda scelta: lo scarto è sempre da quella "
                        "(utile con una corda molto scordata)");
    m_tuString->callback(cb, this);
    yy += 32;
    m_tuTranspose = new Fl_Choice(fx, yy, fw, 28, "Tonalità");
    for(const auto& t : tunerTransposes()){
        m_tuTranspose->add(menuText(t.name).c_str());
    }
    m_tuTranspose->tooltip("Strumenti traspositori: la nota mostrata è quella scritta sulla parte");
    m_tuTranspose->callback(cb, this);
    yy += 38;

    sectionTitle(lx, yy, lw, "RIFERIMENTO");
    yy += 28;
    m_tuRef = scoreNumber(fx, yy, 70, "La4 Hz", 415, 466, 0.5, "Frequenza del La centrale (440 standard, 442-443 orchestra)");
    m_tuRef->callback(cb, this);
    const int qb = (fw - 76 - 8) / 3;
    const double quick[] = {440, 442, 443};
    for(int i = 0; i < 3; ++i){
        auto* b = new Fl_Button(fx + 76 + i * (qb + 4), yy, qb, 28);
        b->copy_label(std::to_string(static_cast<int>(quick[i])).c_str());
        b->callback([](Fl_Widget* w, void* d) {
            auto* self = static_cast<MainWindow*>(d);
            self->m_tuRef->value(std::atof(w->label()));
            self->readTunerControls();
        },
                    this);
    }
    yy += 32;
    m_tuTol = scoreNumber(fx, yy, 70, "Tolleranza", 0.5, 20, 0.5, "Scarto in cent entro cui la nota è intonata (verde)");
    m_tuTol->callback(cb, this);
    yy += 32;
    m_tuNotation = new Fl_Choice(fx, yy, fw, 28, "Nomi note");
    m_tuNotation->add("Do Re Mi (italiano)");
    m_tuNotation->add("C D E (inglese)");
    m_tuNotation->callback(cb, this);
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
    m_tuView = new TunerView(rx, y + 12, rw, h - 24);
    g->end();

    if(!m_rebuilding){
        if(std::ifstream in{m_paths.root / "config" / "accordatore.json", std::ios::binary}){
            std::ostringstream ss;
            ss << in.rdbuf();
            tunerSettingsFromJson(ss.str(), m_tunerSettings);
        }
        m_engine.tuner().setSettings(m_tunerSettings);
    }
    refreshTunerPanel();
    return g;
}

void MainWindow::refreshTunerPanel()
{
    if(!m_tuInput){
        return;
    }
    const auto& s = m_tunerSettings;
    const unsigned nIn = std::max(12u, m_engine.inputChannels());
    m_tuInput->clear();
    for(unsigned c = 0; c < nIn; ++c){
        std::string name = c < m_engine.inputChannels() ? m_engine.inputChannelName(c) : "Ingresso " + std::to_string(c + 1);
        if(c < m_mixer.size() && !m_mixer.strip(c).label.empty()){
            name += "  -  " + m_mixer.strip(c).label;
        }
        m_tuInput->add(menuText(name).c_str());
    }
    m_tuInput->value(std::clamp(s.input, 0, static_cast<int>(nIn) - 1));
    m_tuInstrument->value(s.instrument);
    m_tuString->clear();
    m_tuString->add("Automatica (la più vicina)");
    const auto& strings = tunerInstruments()[static_cast<size_t>(s.instrument)].strings;
    for(size_t i = 0; i < strings.size(); ++i){
        m_tuString->add(menuText(std::to_string(i + 1) + ". " + tunerNoteName(strings[i], s.notation)).c_str());
    }
    m_tuString->value(s.string + 1);
    strings.empty() ? m_tuString->deactivate() : m_tuString->activate();
    m_tuTranspose->value(s.transpose);
    m_tuRef->value(s.referenceHz);
    m_tuTol->value(s.toleranceCents);
    m_tuGate->value(s.gateDb);
    m_tuNotation->value(s.notation == TunerNotation::English ? 1 : 0);
    m_tuView->setState(m_engine.tuner().state(), s);
}

void MainWindow::readTunerControls()
{
    if(!m_tuInput){
        return;
    }
    auto& s = m_tunerSettings;
    s.input = std::max(0, m_tuInput->value());
    const int ins = std::clamp(m_tuInstrument->value(), 0, static_cast<int>(tunerInstruments().size()) - 1);
    if(ins != s.instrument){
        s.instrument = ins;
        s.string = -1;  // altro strumento: corda automatica
    }
    else{
        s.string = m_tuString->value() - 1;
    }
    s.transpose = std::max(0, m_tuTranspose->value());
    s.referenceHz = static_cast<float>(std::clamp(m_tuRef->value(), 415.0, 466.0));
    s.toleranceCents = static_cast<float>(std::clamp(m_tuTol->value(), 0.5, 20.0));
    s.gateDb = static_cast<float>(std::clamp(m_tuGate->value(), -90.0, -10.0));
    s.notation = m_tuNotation->value() == 1 ? TunerNotation::English : TunerNotation::Italian;
    m_engine.tuner().setSettings(s);
    refreshTunerPanel();
    std::ofstream out{m_paths.root / "config" / "accordatore.json", std::ios::binary | std::ios::trunc};
    if(out){
        out << tunerSettingsToJson(s);
    }
}

void MainWindow::updateTuner()
{
    auto& t = m_engine.tuner();
    const bool tab = m_tuView && m_pages->value() == m_screens[static_cast<size_t>(Screen::Tuner)];
    if(tab && !t.enabled()){
        refreshTunerPanel();  // nomi e etichette degli ingressi aggiornati
    }
    t.setEnabled(tab);
    if(!tab){
        return;
    }
    const auto st = t.state();
    if(st.serial == m_tuSerial){
        return;
    }
    m_tuSerial = st.serial;
    m_tuView->setState(st, m_tunerSettings);
    char buf[64];
    const bool sound = st.levelDb >= m_tunerSettings.gateDb;
    std::snprintf(buf, sizeof buf, "livello %.0f dB%s", std::max(-99.0f, st.levelDb), sound ? "" : "  (troppo basso)");
    if(m_tuLevelText != buf){
        m_tuLevelText = buf;
        m_tuLevel->label(m_tuLevelText.c_str());
        m_tuLevel->labelcolor(sound ? fl_rgb_color(90, 210, 110) : fl_rgb_color(170, 170, 175));
        m_tuLevel->redraw();
    }
}


// ---------------------------------------------------------------------------
// SCHEDA SD dello L-8
// ---------------------------------------------------------------------------
Fl_Group* MainWindow::buildSdCard(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::SdCard)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const int lx = x + 20, right = x + w - 20;
    int yy = y + 12;

    m_sdSource = new Fl_Choice(lx + 70, yy, std::clamp(w * 36 / 100, 300, 560), 28, "Sorgente");
    m_sdSource->tooltip("La scheda SD del mixer (trovata da sola quando il PC la vede), le copie già fatte sul PC "
                        "o una cartella scelta da te");
    m_sdSource->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int i = self->m_sdSource->value();
        if(i >= 0 && static_cast<size_t>(i) < self->m_sdSourcePaths.size()){
            self->sdScan(self->m_sdSourcePaths[static_cast<size_t>(i)]);
        }
    },
                         this);
    int bx = m_sdSource->x() + m_sdSource->w() + 8;
    auto* again = new Fl_Button(bx, yy, 120, 28, "Rileggi");
    again->tooltip("Cerca di nuovo le schede collegate e rilegge la sorgente scelta");
    again->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_sdCards = findL8Cards();
        self->refreshSdSources();
        if(!self->m_sdRoot.empty()){
            self->sdScan(self->m_sdRoot);
        }
        else if(!self->m_sdCards.empty()){
            self->sdScan(self->m_sdCards.front());
        }
    },
                    this);
    bx += 128;
    auto* pick = new Fl_Button(bx, yy, 160, 28, "Scegli cartella...");
    pick->tooltip("La scheda (o una sua copia) da una cartella qualsiasi: la radice della scheda, la cartella "
                  "PROJECT o la cartella di un progetto");
    pick->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        Fl_Native_File_Chooser fc;
        fc.title("Cartella della scheda SD o di un progetto del mixer");
        fc.type(Fl_Native_File_Chooser::BROWSE_DIRECTORY);
        if(!self->m_sdRoot.empty()){
            fc.directory(pathText(self->m_sdRoot).c_str());
        }
        if(fc.show() != 0 || !fc.filename() || !*fc.filename()){
            return;
        }
        self->m_sdCustom = fc.filename();
        self->refreshSdSources();
        self->sdScan(self->m_sdCustom);
    },
                   this);
    bx += 168;
    m_sdInfo = new Fl_Box(bx, yy, std::max(1, right - bx), 28);
    m_sdInfo->labelsize(12);
    m_sdInfo->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_CLIP);
    yy += 40;

    const int helpH = 64, actH = 34, progH = 26;
    const int listBottom = y + h - 12 - helpH - 8 - progH - 8 - actH - 8;
    const int lw = std::clamp(w * 42 / 100, 380, 720);
    const int rx = lx + lw + 20, rw = right - rx;

    sectionTitle(lx, yy, lw, "PROGETTI SULLA SCHEDA");
    sectionTitle(rx, yy, rw, "TRACCE DEL PROGETTO");
    yy += 28;
    m_sdProjects = new Fl_Hold_Browser(lx, yy, lw, std::max(60, listBottom - yy));
    m_sdProjects->format_char(0);  // i nomi dei file possono contenere '@'
    m_sdProjects->textsize(13);
    const int pw = lw - 20;
    m_sdProjCols = {pw * 30 / 100, pw * 30 / 100, pw * 13 / 100, pw * 11 / 100, 0, 0};  // 0 = fine dell'elenco
    m_sdProjects->column_widths(m_sdProjCols.data());
    m_sdProjects->column_char('\t');
    m_sdProjects->tooltip("Nome (data e ora di registrazione), durata, tracce e misura di ogni progetto");
    m_sdProjects->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        const int line = self->m_sdProjects->value();
        self->m_sdProject = line > 0 ? line - 1 : -1;
        self->m_sdSel.clear();
        self->refreshSdFiles();
    },
                           this);

    const int detailH = 44;
    m_sdDetail = new Fl_Box(rx, yy, rw, detailH);
    m_sdDetail->labelsize(12);
    m_sdDetail->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP | FL_ALIGN_CLIP);
    m_sdFiles = new Fl_Multi_Browser(rx, yy + detailH + 4, rw, std::max(40, listBottom - yy - detailH - 4));
    m_sdFiles->format_char(0);
    m_sdFiles->textsize(13);
    const int fw = rw - 20;
    m_sdFileCols = {fw * 15 / 100, fw * 24 / 100, fw * 24 / 100, fw * 11 / 100, fw * 12 / 100, 0, 0};
    m_sdFiles->column_widths(m_sdFileCols.data());
    m_sdFiles->column_char('\t');
    m_sdFiles->tooltip("Scegli le tracce da mettere nella MULTITRACCIA (Ctrl o Maiusc + clic per sceglierne più d'una)");
    m_sdFiles->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->m_sdSel.clear();
        for(int i = 1; i <= self->m_sdFiles->size(); ++i){
            if(self->m_sdFiles->selected(i)){
                self->m_sdSel.push_back(i - 1);
            }
        }
    },
                        this);

    yy = listBottom + 8;
    m_sdCopyBtn = new Fl_Button(lx, yy, (lw - 8) / 2, actH, "Copia il progetto sul PC");
    m_sdCopyBtn->tooltip("Copia la cartella del progetto in Recordings/SD L-8 (la scheda non viene modificata)");
    m_sdCopyBtn->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdCopy(false); }, this);
    m_sdCopyAllBtn = new Fl_Button(lx + (lw - 8) / 2 + 8, yy, (lw - 8) / 2, actH, "Copia tutta la scheda");
    m_sdCopyAllBtn->tooltip("Copia tutti i progetti e i SOUND PAD in Recordings/SD L-8; i file già copiati si saltano");
    m_sdCopyAllBtn->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdCopy(true); }, this);
    m_sdMasterBtn = new Fl_Button(rx, yy, (rw - 8) / 2, actH, "MASTER nella BASE");
    m_sdMasterBtn->tooltip("Carica MASTER.WAV del progetto come base stereo nella schermata BACKING TRACK");
    m_sdMasterBtn->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdLoad(true); }, this);
    m_sdMultiBtn = new Fl_Button(rx + (rw - 8) / 2 + 8, yy, (rw - 8) / 2, actH, "Tracce nella MULTITRACCIA");
    m_sdMultiBtn->tooltip("Carica le tracce scelte (o, se nessuna è scelta, CH1-CH7 = 8 canali) nella MULTITRACCIA");
    m_sdMultiBtn->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->sdLoad(false); }, this);
    yy += actH + 8;

    m_sdProgress = new Fl_Progress(lx, yy, right - lx - 130, progH);
    m_sdProgress->minimum(0);
    m_sdProgress->maximum(1);
    m_sdProgress->selection_color(fl_rgb_color(240, 130, 30));
    m_sdProgress->labelsize(12);
    m_sdCancelBtn = new Fl_Button(right - 120, yy, 120, progH, "Annulla copia");
    m_sdCancelBtn->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->m_sdCopy.cancel(); }, this);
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

    if(!m_rebuilding){
        m_sdCards = findL8Cards();
        m_sdRoot = !m_sdCards.empty() ? m_sdCards.front() : sdCopiesRoot();
        m_sdContent = scanSdCard(m_sdRoot);
        m_sdLastCardCheck = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    refreshSdSources();
    refreshSdProjects();
    return g;
}

std::filesystem::path MainWindow::sdCopiesRoot() const
{
    return m_paths.recordings / "SD L-8";
}

void MainWindow::refreshSdSources()
{
    if(!m_sdSource){
        return;
    }
    m_sdSourcePaths.clear();
    m_sdSource->clear();
    for(const auto& c : m_sdCards){
        m_sdSourcePaths.push_back(c);
        m_sdSource->add(menuText("Scheda del mixer  (" + pathText(c) + ")").c_str());
    }
    m_sdSourcePaths.push_back(sdCopiesRoot());
    m_sdSource->add(menuText("Copie sul PC  (" + pathText(sdCopiesRoot()) + ")").c_str());
    if(!m_sdCustom.empty() && std::find(m_sdSourcePaths.begin(), m_sdSourcePaths.end(), m_sdCustom) == m_sdSourcePaths.end()){
        m_sdSourcePaths.push_back(m_sdCustom);
        m_sdSource->add(menuText("Cartella: " + pathText(m_sdCustom)).c_str());
    }
    const auto it = std::find(m_sdSourcePaths.begin(), m_sdSourcePaths.end(), m_sdRoot);
    m_sdSource->value(it != m_sdSourcePaths.end() ? static_cast<int>(it - m_sdSourcePaths.begin()) : -1);
}

void MainWindow::sdScan(const std::filesystem::path& root)
{
    fl_cursor(FL_CURSOR_WAIT);
    Fl::check();
    const std::string keep = m_sdProject >= 0 && static_cast<size_t>(m_sdProject) < m_sdContent.projects.size()
                                 ? m_sdContent.projects[static_cast<size_t>(m_sdProject)].name
                                 : std::string();
    const bool same = root == m_sdRoot;
    m_sdRoot = root;
    m_sdContent = scanSdCard(root);
    m_sdProject = -1;
    if(same && !keep.empty()){
        for(size_t i = 0; i < m_sdContent.projects.size(); ++i){
            if(m_sdContent.projects[i].name == keep){
                m_sdProject = static_cast<int>(i);
            }
        }
    }
    if(m_sdProject < 0){
        m_sdSel.clear();
    }
    fl_cursor(FL_CURSOR_DEFAULT);
    refreshSdSources();
    refreshSdProjects();
}

void MainWindow::refreshSdProjects()
{
    if(!m_sdProjects){
        return;
    }
    const auto& c = m_sdContent;
    std::error_code ec;
    if(!std::filesystem::is_directory(c.root, ec)){
        m_sdInfoText = c.root == sdCopiesRoot() ? "Nessuna copia sul PC per ora" : "Cartella non raggiungibile: scheda scollegata?";
    }
    else if(c.projects.empty()){
        m_sdInfoText = c.l8 ? "Nessun progetto" : "Qui non ci sono progetti di un mixer Zoom";
    }
    else{
        size_t n = 0;
        for(const auto& p : c.projects){
            n += p.soundPad ? 0 : 1;
        }
        m_sdInfoText = std::to_string(n) + (n == 1 ? " progetto, " : " progetti, ") + sdFormatBytes(c.bytes);
    }
    m_sdInfo->label(m_sdInfoText.c_str());
    m_sdInfo->redraw();
    m_sdProjects->clear();
    for(const auto& p : c.projects){
        size_t tracks = 0;
        for(const auto& f : p.files){
            tracks += f.part == 0 && f.role != SdFileRole::Master ? 1 : 0;
        }
        std::string line = p.name + "\t" + (p.soundPad ? std::string("suoni dei pad") : p.dateText) + "\t" +
                           (p.seconds > 0 ? sdFormatDuration(p.seconds) : std::string("-")) + "\t" +
                           std::to_string(p.soundPad ? p.files.size() : tracks) + (p.soundPad ? " file" : " tr.") + "\t" +
                           sdFormatBytes(p.bytes);
        m_sdProjects->add(line.c_str());
    }
    if(m_sdProject < 0 && !c.projects.empty()){
        m_sdProject = 0;
    }
    if(m_sdProject >= static_cast<int>(c.projects.size())){
        m_sdProject = -1;
    }
    if(m_sdProject >= 0){
        m_sdProjects->value(m_sdProject + 1);
    }
    refreshSdFiles();
}

void MainWindow::refreshSdFiles()
{
    if(!m_sdFiles){
        return;
    }
    m_sdFiles->clear();
    const bool have = m_sdProject >= 0 && static_cast<size_t>(m_sdProject) < m_sdContent.projects.size();
    if(!have){
        m_sdDetailText = m_sdContent.projects.empty() ? "" : "Scegli un progetto a sinistra.";
    }
    else{
        const auto& p = m_sdContent.projects[static_cast<size_t>(m_sdProject)];
        for(const auto& f : p.files){
            std::string fmt = "-", dur = "-", note;
            if(f.valid){
                char b[64];
                std::snprintf(b, sizeof b, "%s %.1f kHz %u bit%s", f.wav.channels == 1 ? "mono" : f.wav.channels == 2 ? "stereo"
                                                                                                                      : "multi",
                              f.wav.sampleRate / 1000.0, f.wav.bits, f.wav.floatFormat ? " float" : "");
                fmt = b;
                dur = sdFormatDuration(f.wav.seconds());
                if(f.wav.truncated){
                    note = "interrotto";
                }
            }
            else{
                note = f.error;
            }
            m_sdFiles->add((f.label() + "\t" + f.name + "\t" + fmt + "\t" + dur + "\t" + sdFormatBytes(f.bytes) + "\t" + note).c_str());
        }
        m_sdDetailText = pathText(p.dir);
        if(p.soundPad){
            m_sdDetailText += "\nSuoni registrati o importati per i SOUND PAD.";
        }
        else{
            m_sdDetailText += "\n" + (p.dateText.empty() ? std::string("Progetto rinominato") : "Registrato il " + p.dateText);
            if(p.sampleRate){
                m_sdDetailText += ", " + std::to_string(p.sampleRate) + " Hz " + std::to_string(p.bits) + " bit";
            }
            if(!p.hasProjectData){
                m_sdDetailText += ", senza L8PRJDATA.ZDT";
            }
        }
    }
    m_sdDetail->label(m_sdDetailText.c_str());
    m_sdDetail->redraw();
    reselectSdFiles();
    // Pulsanti: attivi solo quando hanno qualcosa da fare.
    const bool busy = m_sdCopy.running();
    const bool fromCopies = m_sdRoot == sdCopiesRoot();
    bool hasMaster = false, hasTracks = false;
    if(have){
        for(const auto& f : m_sdContent.projects[static_cast<size_t>(m_sdProject)].files){
            hasMaster = hasMaster || (f.role == SdFileRole::Master && f.valid);
            hasTracks = hasTracks || (f.valid && f.part == 0);
        }
    }
    (have && !busy && !fromCopies) ? m_sdCopyBtn->activate() : m_sdCopyBtn->deactivate();
    (!m_sdContent.projects.empty() && !busy && !fromCopies) ? m_sdCopyAllBtn->activate() : m_sdCopyAllBtn->deactivate();
    hasMaster ? m_sdMasterBtn->activate() : m_sdMasterBtn->deactivate();
    hasTracks ? m_sdMultiBtn->activate() : m_sdMultiBtn->deactivate();
    busy ? m_sdCancelBtn->activate() : m_sdCancelBtn->deactivate();
}

void MainWindow::reselectSdFiles()
{
    if(!m_sdFiles){
        return;
    }
    for(int i = 1; i <= m_sdFiles->size(); ++i){
        m_sdFiles->select(i, 0);
    }
    for(int i : m_sdSel){
        if(i + 1 <= m_sdFiles->size()){
            m_sdFiles->select(i + 1, 1);
        }
    }
}

void MainWindow::sdCopy(bool all)
{
    if(m_sdCopy.running()){
        return;
    }
    std::vector<SdCopyJob::Item> items;
    std::string what;
    if(all){
        for(const auto& p : m_sdContent.projects){
            auto v = sdCopyPlan(p, sdCopiesRoot());
            items.insert(items.end(), v.begin(), v.end());
        }
        what = "tutta la scheda";
    }
    else if(m_sdProject >= 0 && static_cast<size_t>(m_sdProject) < m_sdContent.projects.size()){
        const auto& p = m_sdContent.projects[static_cast<size_t>(m_sdProject)];
        items = sdCopyPlan(p, sdCopiesRoot());
        what = p.name;
    }
    if(items.empty()){
        setStatus("Niente da copiare");
        return;
    }
    // Spazio libero sul disco del PC.
    uint64_t need = 0;
    for(const auto& i : items){
        need += i.bytes;
    }
    std::error_code ec;
    std::filesystem::create_directories(sdCopiesRoot(), ec);
    const auto sp = std::filesystem::space(sdCopiesRoot(), ec);
    if(!ec && sp.available < need){
        fl_message_title("Copia dalla scheda SD");
        fl_alert("Spazio insufficiente sul PC: servono %s, liberi %s.", sdFormatBytes(need).c_str(),
                 sdFormatBytes(sp.available).c_str());
        return;
    }
    m_sdCopy.start(std::move(items));
    m_sdCopyWasRunning = true;
    m_sdProgressText = "Copia di " + what + "...";
    setStatus("Copia dalla scheda SD: " + what + " -> " + pathText(sdCopiesRoot()));
    refreshSdFiles();
}

void MainWindow::sdLoad(bool master)
{
    if(m_sdProject < 0 || static_cast<size_t>(m_sdProject) >= m_sdContent.projects.size()){
        return;
    }
    const auto& p = m_sdContent.projects[static_cast<size_t>(m_sdProject)];
    std::vector<std::filesystem::path> files;
    std::string note;
    if(master){
        for(const auto& f : p.files){
            if(f.role == SdFileRole::Master && f.part == 0 && f.valid){
                files.push_back(f.path);
            }
        }
    }
    else{
        std::vector<int> pick = m_sdSel;
        if(pick.empty()){  // nessuna scelta: le tracce nell'ordine, fino a 8 canali
            for(size_t i = 0; i < p.files.size(); ++i){
                if(p.files[i].role == SdFileRole::Track || p.soundPad){
                    pick.push_back(static_cast<int>(i));
                }
            }
        }
        unsigned channels = 0;
        size_t skippedParts = 0, dropped = 0;
        for(int i : pick){
            if(i < 0 || static_cast<size_t>(i) >= p.files.size()){
                continue;
            }
            const auto& f = p.files[static_cast<size_t>(i)];
            if(!f.valid){
                continue;
            }
            if(f.part > 0){
                ++skippedParts;  // il lettore apre un file per traccia: la continuazione resta fuori
                continue;
            }
            const unsigned ch = std::min(2u, f.wav.channels);
            if(channels + ch > kMultiMaxChannels){
                ++dropped;
                continue;
            }
            channels += ch;
            files.push_back(f.path);
        }
        if(dropped){
            note += "  | " + std::to_string(dropped) + " tracce oltre gli 8 canali della multitraccia lasciate fuori";
        }
        if(skippedParts){
            note += "  | le parti oltre 2 GB (_01...) non sono caricate";
        }
    }
    if(files.empty()){
        setStatus("Nessuna traccia valida da caricare");
        return;
    }
    const unsigned k = master ? 0u : 1u;
    if(!loadPlayerFiles(k, files)){
        return;
    }
    if(m_sdRoot != sdCopiesRoot() && std::find(m_sdCards.begin(), m_sdCards.end(), m_sdRoot) != m_sdCards.end()){
        note += "  | letti dalla scheda: se il mixer è in CARD READER copia prima sul PC";
    }
    showScreen(Screen::BackingTrack);
    setStatus(std::string(master ? "MASTER di " : "Tracce di ") + p.name + (master ? " nella BASE" : " nella MULTITRACCIA") + note);
}

void MainWindow::updateSdCard()
{
    if(!m_sdProgress){
        return;
    }
    const auto pg = m_sdCopy.progress();
    if(pg.running || m_sdCopyWasRunning){
        const float frac = pg.total ? static_cast<float>(static_cast<double>(pg.done) / static_cast<double>(pg.total)) : 0.0f;
        char b[200];
        if(pg.running){
            std::snprintf(b, sizeof b, "File %zu di %zu: %s   %s di %s", pg.file, pg.files, pg.current.c_str(),
                          sdFormatBytes(pg.done).c_str(), sdFormatBytes(pg.total).c_str());
        }
        else if(pg.finished){
            std::snprintf(b, sizeof b, "Copia finita: %zu file, %s%s", pg.files, sdFormatBytes(pg.total).c_str(),
                          pg.skipped ? (", " + std::to_string(pg.skipped) + " già presenti").c_str() : "");
        }
        else if(pg.cancelled){
            std::snprintf(b, sizeof b, "Copia annullata (%s copiati)", sdFormatBytes(pg.done).c_str());
        }
        else{
            std::snprintf(b, sizeof b, "Copia non riuscita: %s", pg.error.c_str());
        }
        if(m_sdProgressText != b){
            m_sdProgressText = b;
            m_sdProgress->value(pg.finished ? 1.0f : frac);
            m_sdProgress->label(m_sdProgressText.c_str());
            m_sdProgress->redraw();
        }
        if(!pg.running){
            m_sdCopyWasRunning = false;
            setStatus(m_sdProgressText + (pg.finished ? "  -> " + pathText(sdCopiesRoot()) : std::string()));
            refreshSdFiles();
        }
    }
    // Schede inserite o tolte: controllo ogni 3 s, solo con la schermata visibile
    // e senza menu aperti (l'elenco delle sorgenti verrebbe rifatto sotto il menu).
    if(Fl::grab() || m_pages->value() != m_screens[static_cast<size_t>(Screen::SdCard)]){
        return;
    }
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if(now - m_sdLastCardCheck < 3.0){
        return;
    }
    m_sdLastCardCheck = now;
    auto cards = findL8Cards();
    if(cards == m_sdCards){
        return;
    }
    std::vector<std::filesystem::path> added;
    for(const auto& c : cards){
        if(std::find(m_sdCards.begin(), m_sdCards.end(), c) == m_sdCards.end()){
            added.push_back(c);
        }
    }
    const bool lost = std::find(m_sdCards.begin(), m_sdCards.end(), m_sdRoot) != m_sdCards.end() &&
                      std::find(cards.begin(), cards.end(), m_sdRoot) == cards.end();
    m_sdCards = std::move(cards);
    if(!added.empty()){
        setStatus("Scheda SD del mixer trovata: " + pathText(added.front()));
        sdScan(added.front());
    }
    else if(lost){
        setStatus("Scheda SD del mixer scollegata");
        sdScan(sdCopiesRoot());
    }
    else{
        refreshSdSources();
    }
}


// ---------------------------------------------------------------------------
// SCHERMO 2: secondo monitor fisso accanto alla finestra principale
// ---------------------------------------------------------------------------
Fl_Group* MainWindow::buildSecondScreen(int x, int y, int w, int h)
{
    auto* g = new Fl_Group(x, y, w, h, kScreens[static_cast<size_t>(Screen::SecondScreen)].name);
    g->labelsize(14);
    g->labelfont(FL_HELVETICA_BOLD);
    const auto& ss = m_cfg.secondScreen;
    const int lx = x + 30, lw = std::min(620, w / 2 - 40);
    int yy = y + 20;
    sectionTitle(lx, yy, lw, "SECONDO MONITOR");
    yy += 34;
    m_ssOpen = new Fl_Light_Button(lx, yy, 300, 34, "Mostra il secondo monitor");
    m_ssOpen->labelfont(FL_HELVETICA_BOLD);
    m_ssOpen->selection_color(fl_rgb_color(90, 210, 110));
    m_ssOpen->value(ss.enabled);
    m_ssOpen->tooltip("Apre la finestra fissa sul secondo schermo (riaperta da sola all'avvio)");
    m_ssOpen->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
    auto* refresh = new Fl_Button(lx + 320, yy + 2, 150, 30, "Aggiorna schermi");
    refresh->tooltip("Rilegge gli schermi collegati (dopo aver collegato o staccato un monitor)");
    refresh->callback([](Fl_Widget*, void* d) {
        auto* self = static_cast<MainWindow*>(d);
        self->refreshSecondScreenPanel();
        if(self->m_ssWin){
            self->applySecondScreen();
        }
    },
                      this);
    yy += 48;
    m_ssScreen = new Fl_Choice(lx + 90, yy, lw - 90, 28, "Schermo");
    m_ssScreen->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
    yy += 38;
    m_ssFull = new Fl_Check_Button(lx + 90, yy, lw - 90, 26, "A tutto schermo (doppio clic sulla finestra = sì/no)");
    m_ssFull->value(ss.fullscreen);
    m_ssFull->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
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
    check(m_ssStatus, "Stato: orologio, brano, scena, base, click, registrazione", ss.status,
          "Riga in alto con le informazioni della schermata LIVE e l'ora");
    check(m_ssMeters, "Meter: MASTER, MONITOR 1-4 e ingressi", ss.meters,
          "Livelli del Master del software, dei 4 monitor e di tutti gli ingressi");
    check(m_ssSpectrum, "Spettro del MASTER", ss.spectrum, "Analizzatore FFT del Master del software, 20 Hz - 20 kHz");
    check(m_ssSpectrogram, "Spettrogramma del MASTER (ultimi secondi a cascata)", ss.spectrogram,
          "Frequenze nel tempo: si vedono subito risonanze e Larsen che restano fermi");
    yy += 14;

    sectionTitle(lx, yy, lw, "ELABORAZIONE GPU");
    yy += 32;
    m_ssGpu = new Fl_Check_Button(lx + 20, yy, lw - 20, 26, "Disegna spettro e spettrogramma con la scheda video (OpenGL)");
    m_ssGpu->value(ss.gpu);
    m_ssGpu->tooltip("La GPU scala, filtra e disegna i grafici: meno lavoro per il processore. "
                     "Se OpenGL non è disponibile si usa il disegno normale.");
    m_ssGpu->callback([](Fl_Widget*, void* d) { static_cast<MainWindow*>(d)->readSecondScreenControls(); }, this);
    if(!SecondScreenWindow::gpuCompiled()){
        m_ssGpu->deactivate();
    }
    yy += 36;

    const int rx = x + w / 2, rw = w / 2 - 30;
    int ry = y + 20;
    sectionTitle(rx, ry, rw, "STATO");
    ry += 32;
    m_ssInfo = new Fl_Box(rx, ry, rw, 210);
    m_ssInfo->box(FL_RFLAT_BOX);
    m_ssInfo->color(kCardColor);
    m_ssInfo->labelsize(13);
    m_ssInfo->labelfont(FL_COURIER);
    m_ssInfo->align(FL_ALIGN_INSIDE | FL_ALIGN_LEFT | FL_ALIGN_TOP | FL_ALIGN_WRAP);
    m_sizeLabels.push_back(m_ssInfo);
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
    m_ssScreenItems.clear();  // menu nuovo, da riempire
    m_ssInfoText.clear();     // riquadro nuovo (anche dopo una ricostruzione): testo da riscrivere
    refreshSecondScreenPanel();
    // Apertura all'avvio, a finestra principale già visibile (serve il suo schermo).
    if(!m_rebuilding && ss.enabled){
        Fl::add_timeout(0.6, [](void* d) { static_cast<MainWindow*>(d)->applySecondScreen(); }, this);
    }
    return g;
}

void MainWindow::readSecondScreenControls()
{
    auto& ss = m_cfg.secondScreen;
    ss.enabled = m_ssOpen->value() != 0;
    const int v = m_ssScreen->value();
    ss.screen = v <= 0 ? -1 : v - 1;
    ss.fullscreen = m_ssFull->value() != 0;
    ss.status = m_ssStatus->value() != 0;
    ss.meters = m_ssMeters->value() != 0;
    ss.spectrum = m_ssSpectrum->value() != 0;
    ss.spectrogram = m_ssSpectrogram->value() != 0;
    ss.gpu = m_ssGpu->value() != 0;
    std::string err;
    if(!saveConfig(m_paths.userConfig, m_cfg, err)){
        setStatus("Impostazioni del secondo monitor non salvate: " + err);
    }
    applySecondScreen();
}

int MainWindow::secondScreenTarget()
{
    const int n = Fl::screen_count();
    const int want = m_cfg.secondScreen.screen;
    if(want >= 0 && want < n){
        return want;
    }
    if(n < 2){
        return -1;
    }
    // Automatico: il primo schermo diverso da quello della finestra principale.
    const int mainScreen = shown() ? Fl::screen_num(x() + w() / 2, y() + h() / 2) : 0;
    for(int i = 0; i < n; ++i){
        if(i != mainScreen){
            return i;
        }
    }
    return -1;
}

void MainWindow::refreshSecondScreenPanel()
{
    if(!m_ssScreen){
        return;
    }
    const int n = std::min(Fl::screen_count(), kMaxScreens);
    const int mainScreen = shown() ? Fl::screen_num(x() + w() / 2, y() + h() / 2) : 0;
    std::vector<std::string> items{"Automatico (uno diverso da quello di questa finestra)"};
    for(int i = 0; i < n; ++i){
        int sx = 0, sy = 0, sw = 0, sh = 0;
        Fl::screen_xywh(sx, sy, sw, sh, i);
        char b[128];
        std::snprintf(b, sizeof b, "Schermo %d: %d x %d (in %d, %d)%s", i + 1, sw, sh, sx, sy,
                      i == mainScreen ? " - finestra principale" : "");
        items.push_back(b);
    }
    const int want = m_cfg.secondScreen.screen;
    if(want >= n){
        char b[96];
        std::snprintf(b, sizeof b, "Schermo %d (non collegato: si usa l'automatico)", want + 1);
        for(int i = n; i < want; ++i){
            items.push_back("Schermo " + std::to_string(i + 1) + " (non collegato)");
        }
        items.push_back(b);
    }
    // Questa funzione gira a ogni tick con la scheda aperta: il menu si rifà solo se
    // cambia (e mai mentre è aperto) e il pulsante non si tocca durante un clic.
    if(!Fl::grab()){
        if(items != m_ssScreenItems){
            m_ssScreen->clear();
            for(const auto& it : items){
                m_ssScreen->add(menuText(it).c_str());
            }
            m_ssScreenItems = std::move(items);
        }
        const int sel = want < 0 ? 0 : want + 1;
        if(m_ssScreen->value() != sel){
            m_ssScreen->value(sel);
        }
    }
    if(Fl::pushed() != m_ssOpen && (m_ssOpen->value() != 0) != m_cfg.secondScreen.enabled){
        m_ssOpen->value(m_cfg.secondScreen.enabled);
    }

    std::string t;
    char b[256];
    std::snprintf(b, sizeof b, "Schermi collegati : %d\n", Fl::screen_count());
    t += b;
    const int target = secondScreenTarget();
    if(!m_cfg.secondScreen.enabled){
        t += "Secondo monitor   : chiuso\n";
    }
    else if(target < 0){
        t += "Secondo monitor   : finestra (un solo schermo)\n";
    }
    else{
        std::snprintf(b, sizeof b, "Secondo monitor   : schermo %d%s\n", target + 1,
                      m_cfg.secondScreen.fullscreen ? ", tutto schermo" : "");
        t += b;
    }
    t += "\nGrafica GPU\n";
    if(!SecondScreenWindow::gpuCompiled()){
        t += "  Non compilata: la FLTK usata non ha OpenGL.\n  Ricompila FLTK con FLTK_BUILD_GL=ON.\n";
    }
    else if(!SecondScreenWindow::gpuAvailable()){
        t += "  OpenGL non disponibile su questo PC:\n  si usa il disegno CPU.\n";
    }
    else if(!m_cfg.secondScreen.gpu){
        t += "  Spenta: spettro e spettrogramma con la CPU.\n";
    }
    else if(m_ssWin && m_ssWin->gpuActive()){
        const std::string info = m_ssWin->gpuInfo();
        t += "  Attiva" + (info.empty() ? std::string(" (in avvio)") : ": " + info) + "\n";
        // Driver software (nessuna scheda video): funziona ma non alleggerisce la CPU.
        std::string low = info;
        std::transform(low.begin(), low.end(), low.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if(low.find("llvmpipe") != std::string::npos || low.find("softpipe") != std::string::npos ||
           low.find("gdi generic") != std::string::npos || low.find("software") != std::string::npos){
            t += "  Attenzione: driver OpenGL software, nessuna\n  scheda video in uso. Installa il driver della GPU.\n";
        }
    }
    else if(m_ssWin && !m_ssWin->wantsSpectrum()){
        t += "  Pronta (nessun grafico scelto da disegnare).\n";
    }
    else{
        t += "  Pronta: si attiva con il secondo monitor aperto.\n";
    }
    if(t != m_ssInfoText){
        m_ssInfoText = t;
        m_ssInfo->label(m_ssInfoText.c_str());
        m_ssInfo->redraw();
    }
}

void MainWindow::applySecondScreen()
{
    if(m_ssWin){
        m_ssWin->hide();
        delete m_ssWin;
        m_ssWin = nullptr;
    }
    m_ssChannelsKey.clear();
    m_ssSerial = 0;
    const auto& ss = m_cfg.secondScreen;
    if(ss.enabled){
        const int target = secondScreenTarget();
        int sx = 0, sy = 0, sw = 0, sh = 0;
        if(target >= 0){
            Fl::screen_work_area(sx, sy, sw, sh, target);
        }
        else{
            // Un solo schermo: finestra normale, spostabile a mano.
            Fl::screen_work_area(sx, sy, sw, sh);
            const int ww = std::min(1280, sw - 80), wh = std::min(720, sh - 80);
            sx += (sw - ww) / 2;
            sy += (sh - wh) / 2;
            sw = ww;
            sh = wh;
        }
        Fl_Group::current(nullptr);  // finestra indipendente, mai figlia di un gruppo aperto
        m_ssWin = new SecondScreenWindow(sx, sy, std::max(480, sw), std::max(320, sh), ss);
        m_ssWin->callback([](Fl_Widget* w, void* d) {
            // X della finestra: chiusa anche per i prossimi avvii.
            auto* self = static_cast<MainWindow*>(d);
            if(Fl::event() == FL_SHORTCUT && Fl::event_key() == FL_Escape){
                return;
            }
            w->hide();
            self->m_cfg.secondScreen.enabled = false;
            std::string err;
            saveConfig(self->m_paths.userConfig, self->m_cfg, err);
            // La finestra si elimina fuori dalla sua callback.
            Fl::add_timeout(0.0, [](void* p) { static_cast<MainWindow*>(p)->applySecondScreen(); }, self);
        },
                          this);
        m_ssWin->show();
        if(target >= 0 && ss.fullscreen){
            m_ssWin->fullscreen_screens(target, target, target, target);
            m_ssWin->fullscreen();
        }
        if(target < 0 && Fl::screen_count() < 2){
            setStatus("Un solo schermo collegato: il secondo monitor si apre in una finestra");
        }
    }
    m_engine.analyzer().setEnabled(kMasterAnalyzerSource, m_ssWin && m_ssWin->wantsSpectrum());
    refreshSecondScreenPanel();
}

void MainWindow::updateSecondScreen()
{
    if(!m_ssWin || !m_ssWin->shown()){
        if(m_ssInfo && m_pages->value() == m_screens[static_cast<size_t>(Screen::SecondScreen)]){
            refreshSecondScreenPanel();
        }
        return;
    }
    // Nomi dei canali (con la descrizione data nella schermata STAGE).
    std::vector<std::string> in;
    for(unsigned c = 0; c < m_meterIn; ++c){
        std::string n = m_engine.inputChannelName(c);
        if(c < m_mixer.size() && !m_mixer.strip(c).label.empty()){
            n = m_mixer.strip(c).label;
        }
        in.push_back(n);
    }
    std::array<std::string, kMonitorBuses> mons;
    std::string key;
    for(const auto& n : in){
        key += n + '\n';
    }
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        mons[b] = m_mixer.monitor(b).name;
        key += mons[b] + '\n';
    }
    if(key != m_ssChannelsKey){
        m_ssChannelsKey = key;
        m_ssWin->setChannels(in, mons);
    }
    if(m_ssWin->wantsSpectrum() && m_engine.analyzer().read(kMasterAnalyzerSource, m_specFrame) &&
       m_specFrame.serial != m_ssSerial){
        m_ssSerial = m_specFrame.serial;
        m_ssWin->setSpectrum(m_specFrame);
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
    st.recording = m_recording;
    st.engineRunning = m_engine.isActive();
    m_ssWin->setStatus(st);
    m_ssWin->refresh();
    if(m_pages->value() == m_screens[static_cast<size_t>(Screen::SecondScreen)]){
        refreshSecondScreenPanel();
    }
}

}  // namespace zl8::gui
