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
#include <filesystem>
#include <functional>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

class Fl_Box;
class Fl_Button;
class Fl_Check_Button;
class Fl_Choice;
class Fl_Group;
class Fl_Hold_Browser;
class Fl_Input;
class Fl_Light_Button;
class Fl_Multi_Browser;
class Fl_Progress;
class Fl_Scroll;
class Fl_Tabs;
class Fl_Value_Input;
class Fl_Window;

namespace zl8::gui {

// Palette ispirata al pannello dello Zoom L-8 (CustomWidgets.cpp).
void applyL8Theme();

// Libreria di icone delle sorgenti (sourceTypes()): disegno vettoriale nel
// riquadro x,y,w,h, quindi nitido a ogni dimensione. Id sconosciuto = "other".
void drawSourceIcon(const std::string& id, int x, int y, int w, int h, Fl_Color color);

// Etichetta di un canale nelle strisce: icona della sorgente + descrizione.
// Clic = callback (modifica). Testo e icona sono copiati.
class SourceBadge : public Fl_Button {
public:
    SourceBadge(int x, int y, int w, int h);
    void set(const std::string& source, const std::string& label);
    void adoptState(const SourceBadge& o) { set(o.source_, o.label_); }
    void draw() override;

private:
    std::string source_, label_;
};

// Pulsante della libreria: icona grande e nome del tipo di sorgente.
class SourceIconButton : public Fl_Button {
public:
    SourceIconButton(int x, int y, int w, int h, const char* sourceId, const char* name);
    void draw() override;
    const char* sourceId() const { return id_; }

private:
    const char* id_;
};

// QR code di un testo (indirizzo della pagina per il telefono), con margine bianco.
class QrView : public Fl_Widget {
public:
    QrView(int x, int y, int w, int h);
    void setText(const std::string& text);
    void adoptState(const QrView& o) { text_ = o.text_; modules_ = o.modules_; size_ = o.size_; redraw(); }
    void draw() override;

private:
    std::string text_;
    std::vector<bool> modules_;
    int size_ = 0;
};

// Mappa del palco: le sorgenti posizionate (coordinate 0..1), ciascuna con
// icona, nome, etichetta, livello e stato del fader. Trascinamento = sposta,
// clic = onClick (mini mixer), clic destro = onRemove.
class StageMap : public Fl_Widget {
public:
    struct Token {
        size_t id = 0;           // indice globale della striscia
        float x = 0.5f, y = 0.5f;
        std::string source, name, label, dbText;
        float levelDb = -90.0f;  // livello di ingresso (picco con decadimento)
        float faderDb = 0.0f;
        bool mute = false, solo = false, audible = true, selected = false;
    };
    StageMap(int x, int y, int w, int h);
    void setTokens(std::vector<Token> tokens);
    void adoptState(const StageMap& o) { tokens_ = o.tokens_; topId_ = o.topId_; hasTop_ = o.hasTop_; redraw(); }
    void draw() override;
    int handle(int event) override;

    std::function<void(size_t id, float x, float y)> onMove;
    std::function<void(size_t id, int screenX, int screenY)> onClick;  // angolo alto-destro del token (schermo)
    std::function<void(size_t id)> onRemove;
    std::function<void(size_t id)> onSelect;

    static constexpr int kTokenW = 104, kTokenH = 96;

private:
    int hit(int ex, int ey) const;  // indice in tokens_ o -1
    void tokenRect(const Token& t, int& tx, int& ty) const;
    std::vector<Token> tokens_;
    int drag_ = -1;                 // indice del token trascinato (sempre l'ultimo)
    size_t topId_ = 0;              // ultimo token preso: resta disegnato sopra
    bool hasTop_ = false;
    int dragDx_ = 0, dragDy_ = 0, pushX_ = 0, pushY_ = 0;
    bool moved_ = false;
};

// Fila di meter verticali a LED (picco con decadimento e peak hold, RMS,
// indicatore di clip). Versione base della Fase 2; la grafica definitiva in
// stile L-8 arriva in Fase 3/10.
class LevelMeterBank : public Fl_Widget {
public:
    LevelMeterBank(int x, int y, int w, int h, const char* label = nullptr);

    void setChannels(const std::vector<std::string>& names);
    void adoptState(const LevelMeterBank& o) { ch_ = o.ch_; compact_ = o.compact_; redraw(); }
    size_t channels() const { return ch_.size(); }
    // Valori lineari letti dal motore; dt = secondi dall'ultimo aggiornamento.
    void update(size_t ch, float peak, float rms, bool clip, float dt);
    // Senza scala in dB e senza nomi: per i meter stretti delle strisce.
    void setCompact(bool compact) { compact_ = compact; redraw(); }
    // Larghezza massima di una barra (px): più larga sul secondo monitor.
    void setMaxBarWidth(int px) { maxBarW_ = std::max(1, px); redraw(); }
    void draw() override;

private:
    void drawBars();
    bool compact_ = false;
    int maxBarW_ = 28;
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

// Manopola degli effetti: nome sopra, valore sotto. Il valore è nelle unità
// del parametro (dB, ms, Hz, 0..1); 'scale' moltiplica il valore mostrato
// (0..1 -> 0..100 %), 'logScale' per tempi e frequenze. Trascina in verticale
// (Shift = fine), rotella, doppio clic = valore predefinito.
class FxKnob : public Fl_Valuator {
public:
    FxKnob(int x, int y, int w, int h, const char* label, double lo, double hi, double def, const char* format,
           double scale = 1.0, bool logScale = false);
    void draw() override;
    int handle(int event) override;
    double defaultValue() const { return def_; }
    void ringColor(Fl_Color c) { ring_ = c; redraw(); }

private:
    double toPos(double v) const;
    double fromPos(double p) const;
    double def_;
    std::string format_;
    double scale_;
    bool log_;
    Fl_Color ring_;
    int dragStartY_ = 0;
    double dragStartPos_ = 0;
};

// Pulsante a levetta illuminato (MUTE rosso, SOLO giallo...).
class LitButton : public Fl_Button {
public:
    LitButton(int x, int y, int w, int h, const char* label = nullptr, Fl_Color litColor = FL_RED);
    void litColor(Fl_Color c) { lit_ = c; redraw(); }  // per i pannelli FLUID
    void adoptState(const LitButton& o) { lit_ = o.lit_; }
    // Stato mostrato aggiornato dal timer della GUI. Non tocca il pulsante mentre
    // il mouse lo tiene premuto: Fl_Button::value() riscrive anche il valore di
    // partenza del clic, e al rilascio FLTK non vedrebbe più il cambio e non
    // chiamerebbe la callback (clic perso). Restituisce true se è cambiato.
    bool showState(int v);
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
    // Copia dati, impostazioni e segnaposto (non la misura) da un'altra vista.
    void adoptState(const SpectrumView& o);
    void draw() override;
    // Lettura col mouse: frequenza (e nota), livello medio e di picco sotto il
    // puntatore, con linea verticale. Clic = segnaposto fisso; clic destro lo toglie.
    int handle(int event) override;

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
    bool levelScale_ = true;  // scala dB dell'analizzatore nel margine sinistro
    virtual void drawOverlay() {}
    virtual void drawScale() {}  // scala propria nel margine (se levelScale_ è false)
    void drawProbe();
    bool probeAt(int mx, int my) const;     // dentro l'area del grafico
    int probeX_ = -1, probeY_ = -1;         // puntatore (-1 = fuori)
    float pinHz_ = 0;                       // segnaposto (0 = nessuno)
    SpectrumFrame frame_;
    bool hasFrame_ = false;
    float minDb_ = -120.0f, maxDb_ = 0.0f;

private:
    float binValue(const std::vector<float>& db, float f0, float f1) const;
    bool showHold_ = true;
    bool compact_ = false;
    std::string title_, badge_;
};

// Grafico dell'EQ di un'uscita (Fase 5): spettro del bus sullo sfondo, curva
// di risposta complessiva (scala ±24 dB a destra) e posizione delle bande.
// Fase 6: le bande si modificano sul grafico (trascina = frequenza e
// guadagno, rotella = Q, doppio clic = ON/OFF; ogni modifica chiama la
// callback, il nuovo EQ è in eq()); frequenze sospette di Larsen in rosso.
class EqGraph : public SpectrumView {
public:
    EqGraph(int x, int y, int w, int h);
    void setEq(const EqSettings& eq, double sampleRate);
    const EqSettings& eq() const { return eq_; }
    int editedBand() const { return edited_; }
    float curveDbToY(float db) const;
    float yToCurveDb(float py) const;
    void setSuspects(const std::vector<FeedbackCandidate>& s);
    void setAutoBands(const std::vector<unsigned>& bands);
    void adoptState(const EqGraph& o);
    int handle(int event) override;

protected:
    void drawScale() override;
    void drawOverlay() override;

private:
    int bandAt(int mx, int my) const;
    void bandPos(unsigned i, int& bx, int& by) const;
    std::vector<FeedbackCandidate> suspects_;
    std::vector<unsigned> autoBands_;
    int drag_ = -1, edited_ = -1;
    EqSettings eq_;
    double sampleRate_ = 48000;
    std::vector<float> curve_;  // risposta per colonna di pixel (cache)
    int curveW_ = -1;
    bool dirty_ = true;
};

// Matrice di routing ingressi x 4 monitor (Fase 5). Ogni cella mostra il
// livello della mandata: trascinamento verticale o rotella = livello,
// doppio clic = 0 dB / spenta, clic destro = MUTE. Lavora direttamente sul
// MixerModel; dopo ogni modifica chiama la callback.
class RoutingMatrix : public Fl_Widget {
public:
    RoutingMatrix(int x, int y, int w, int h);
    void setModel(MixerModel* m) { model_ = m; redraw(); }
    // Righe: indici globali delle strisce (ingressi, poi canali virtuali).
    void setRows(std::vector<size_t> rows) { rows_ = std::move(rows); redraw(); }
    void setHighlight(int bus) { highlight_ = bus; redraw(); }
    void draw() override;
    int handle(int event) override;
    // Altezza minima perché tutte le righe abbiano almeno 18 px.
    static int minHeight(int channels) { return kHeadH + channels * kMinRowH + 2; }

private:
    bool cellAt(int mx, int my, int& row, int& col) const;
    MonitorSend* sendAt(int row, int col) const;
    static constexpr int kMinRowH = 18;
    int rowH() const;
    static constexpr int kHeadH = 30;
    static constexpr int kNameW = 130;
    MixerModel* model_ = nullptr;
    std::vector<size_t> rows_;
    int highlight_ = -1;
    int dragRow_ = -1, dragCol_ = -1, dragY_ = 0;
    float dragPos_ = 0;
};

// Forma d'onda di una base (Fase 8): parte già suonata colorata, testina,
// zona di loop e punti di inizio/fine. Un clic sposta la riproduzione.
class WaveformView : public Fl_Widget {
public:
    WaveformView(int x, int y, int w, int h);
    void setPeaks(std::vector<float> peaks) { peaks_ = std::move(peaks); redraw(); }
    void setDuration(double sec) { duration_ = sec; redraw(); }
    void setPosition(double sec);
    void setRange(double startSec, double endSec, bool loop);
    void setMessage(const std::string& text) { message_ = text; redraw(); }
    void adoptState(const WaveformView& o) {
        peaks_ = o.peaks_; duration_ = o.duration_; position_ = o.position_; start_ = o.start_; end_ = o.end_;
        clicked_ = o.clicked_; loop_ = o.loop_; message_ = o.message_; redraw();
    }
    double clickedSeconds() const { return clicked_; }
    void draw() override;
    int handle(int event) override;

private:
    int xOf(double sec) const;
    std::vector<float> peaks_;
    double duration_ = 0, position_ = 0, start_ = 0, end_ = 0, clicked_ = 0;
    bool loop_ = false;
    std::string message_;
};

// Schermate previste dalle specifiche (sezione 14).
enum class Screen {
    // I 4 monitor stanno nella schermata MIXER (tasti MASTER / MONITOR 1-4).
    Mixer, Stage, Spectrum, Equalizer, Effects, Tuner, BackingTrack, Score, Recording, SdCard,
    SongProfiles, Scenes, Setlist, Live, Remote, SecondScreen, Settings, Count
};

// Posizione e misura della finestra all'ultima chiusura (config/finestra.json).
struct WindowGeometry {
    int x = 0, y = 0, w = 0, h = 0;
    bool maximized = false;
};
bool loadWindowGeometry(const std::filesystem::path& file, WindowGeometry& g);
bool saveWindowGeometry(const std::filesystem::path& file, const WindowGeometry& g);

const char* screenName(Screen s);
// Fase del piano di lavoro in cui la schermata diventa operativa.
int screenPhase(Screen s);
Screen screenFromName(const std::string& name);

// Direttore d'orchestra: numero di battuta, movimento grande, gesto della
// bacchetta (schema a 1-6 movimenti) con il punto che si muove al tempo,
// tempo attuale e prossima indicazione. Usato nella schermata SPARTITO e
// nella finestra a schermo intero per i musicisti.
class ConductorView : public Fl_Widget {
public:
    ConductorView(int x, int y, int w, int h);
    void setState(const FollowState& s);
    const FollowState& state() const { return st_; }
    void adoptState(const ConductorView& o) { st_ = o.st_; redraw(); }
    void draw() override;
    int handle(int event) override;
    bool fullscreenOnDoubleClick = false;  // finestra per i musicisti: doppio clic = schermo intero
    // Punti di battuta (ictus) del gesto per n movimenti, in -1..1 (y in basso).
    static std::vector<std::pair<double, double>> pattern(int beats);
    // Posizione della punta della bacchetta: movimento 1..n e fase 0..1.
    static std::pair<double, double> baton(int beats, int beat, double phase);

private:
    FollowState st_;
};

// Accordatore: nota grande, lancetta -50..+50 cent con zona intonata,
// frequenza letta e di riferimento, corde dello strumento (quella di
// riferimento evidenziata).
class TunerView : public Fl_Widget {
public:
    TunerView(int x, int y, int w, int h);
    void setState(const TunerState& s, const TunerSettings& settings);
    void adoptState(const TunerView& o) { st_ = o.st_; set_ = o.set_; redraw(); }
    void draw() override;

private:
    TunerState st_;
    TunerSettings set_;
};

// Spartito a "rullo": battute con numero, note delle parti (quelle seguite in
// arancio) e cursore della posizione. Clic = onLocate(posizione in quarti
// dell'inizio della battuta cliccata).
class ScoreRollView : public Fl_Widget {
public:
    ScoreRollView(int x, int y, int w, int h);
    void setScore(std::shared_ptr<const Score> score, uint64_t partMask);
    void setPosition(double pos, bool following);
    void adoptState(const ScoreRollView& o) {
        score_ = o.score_; mask_ = o.mask_; pos_ = o.pos_; following_ = o.following_; lo_ = o.lo_; hi_ = o.hi_; redraw();
    }
    void draw() override;
    int handle(int event) override;
    std::function<void(double)> onLocate;

private:
    double posAt(int px) const;
    std::shared_ptr<const Score> score_;
    uint64_t mask_ = 0;
    double pos_ = 0;
    bool following_ = false;
    int lo_ = 60, hi_ = 84;   // estensione delle note mostrate
};

// ---------------------------------------------------------------------------
// Secondo monitor (SecondScreen.cpp)
// ---------------------------------------------------------------------------
// Spettrogramma disegnato dalla CPU: la riga più recente in alto, una riga per
// ogni nuovo spettro. Versione GPU (OpenGL) in SecondScreen.cpp.
class SpectrogramView : public Fl_Widget {
public:
    SpectrogramView(int x, int y, int w, int h);
    void addFrame(const SpectrumFrame& f);
    void clear();
    void draw() override;
    void resize(int x, int y, int w, int h) override;

private:
    int plotW() const { return std::max(1, w() - 4); }
    int plotH() const { return std::max(1, h() - 18); }
    std::vector<unsigned char> rgb_;   // plotW x plotH, anello di righe
    int cols_ = 0, rows_ = 0, head_ = 0, filled_ = 0;
    std::vector<float> row_;
};

// Stato del concerto mostrato in alto sul secondo monitor.
struct SecondScreenStatus {
    std::string song, next, scene, player, click, rec;
    bool recording = false;
    bool engineRunning = false;
};

class AnalyzerPanel;      // spettro + spettrogramma (CPU o GPU)
class SecondStatusView;

// Finestra fissa sul secondo schermo, parallela alla finestra principale:
// stato del concerto con orologio, meter di Master, monitor e ingressi,
// spettro e spettrogramma del Master. Il contenuto non dipende dalla scheda
// aperta nella finestra principale. Doppio clic = schermo intero sì/no.
class SecondScreenWindow : public Fl_Double_Window {
public:
    SecondScreenWindow(int x, int y, int w, int h, const SecondScreenSettings& s);
    ~SecondScreenWindow() override;

    void setChannels(const std::vector<std::string>& inputs, const std::array<std::string, kMonitorBuses>& monitors);
    void meterMaster(unsigned side, float peak, float rms, bool clip, float dt);
    void meterMonitor(unsigned bus, unsigned side, float peak, float rms, bool clip, float dt);
    void meterInput(unsigned ch, float peak, float rms, bool clip, float dt);
    void setSpectrum(const SpectrumFrame& f);   // nuovo spettro del Master
    void setStatus(const SecondScreenStatus& s);
    void refresh();                              // ridisegno dei pannelli (timer)
    bool wantsSpectrum() const { return settings_.spectrum || settings_.spectrogram; }
    // Pannelli degli analizzatori disegnati dalla GPU (OpenGL).
    bool gpuActive() const;
    // Scheda video e versione OpenGL (vuoto finché non c'è stato un disegno).
    std::string gpuInfo() const;
    // Il programma è stato compilato con il supporto OpenGL.
    static bool gpuCompiled();
    // OpenGL utilizzabile su questo computer (finestra a doppio buffer RGB).
    static bool gpuAvailable();
    int handle(int event) override;
    void resize(int x, int y, int w, int h) override;

private:
    void layout();
    SecondScreenSettings settings_;
    SecondStatusView* status_ = nullptr;
    LevelMeterBank* busMeters_ = nullptr;    // MASTER L/R + monitor 1-4 L/R
    LevelMeterBank* inMeters_ = nullptr;
    AnalyzerPanel* analyzer_ = nullptr;
    std::vector<std::string> inNames_;
    std::array<std::string, kMonitorBuses> monNames_{};
};

class MainWindow : public Fl_Double_Window {
public:
    // width/height > 0: dimensione con cui costruire le schermate (quella reale
    // della finestra). Le schermate costruite più grandi e poi rimpicciolite
    // avevano testi sovrapposti e grafici schiacciati.
    MainWindow(AppConfig& cfg, const AppPaths& paths, AudioEngine& engine, int width = 0, int height = 0);
    ~MainWindow() override;

    void showScreen(Screen s);
    void setStatus(const std::string& text);
    // Avvia il motore con le impostazioni correnti e aggiorna la schermata.
    void startEngine();
    // Dopo un aggiornamento compilato: main() riavvia il programma alla chiusura.
    bool restartRequested() const { return restartRequested_; }
    bool settingsDecided() const { return settingsDecided_; }
    // Ridimensionamento: a fine trascinamento le schermate vengono ricostruite
    // alla nuova misura (come all'avvio), conservando valori e stato.
    void resize(int x, int y, int w, int h) override;

private:
    void buildScreens(int w, int h);       // tutte le schermate, nell'area sotto le schede
    void relayout();                       // ricostruzione alla misura attuale
    static void relayoutCb(void* self);
    void fitTabLabels();                   // testo delle schede adatto alla larghezza
    // Etichette che dipendono dalla misura (non vanno riprese dalla vecchia schermata).
    std::vector<const Fl_Widget*> sizeLabels_;
    int builtW_ = 0, builtH_ = 0;          // misura dell'area delle schermate costruite
    bool rebuilding_ = false;              // ricostruzione: niente effetti da primo avvio
    WindowGeometry normalGeom_;            // ultima posizione non ingrandita
    Fl_Group* buildScreen(Screen s, int x, int y, int w, int h);
    Fl_Group* buildSettings(int x, int y, int w, int h);
    void refreshDevices();
    void readSettingsControls();
    void syncChannelLists();
    void onTimer();
    Fl_Group* buildMixer(int x, int y, int w, int h);
    void rebuildMixerStrips();
    void publishMixer();
    // Autosalvataggio dello stato del mixer in config/mixer.autosave.json se è
    // cambiato (recupero dopo una chiusura forzata). mixer.json resta l'ultima
    // versione salvata fino alla scelta "Salva" in chiusura.
    void saveMixerState(bool closing = true);
    bool mixerChanged() const;          // stato diverso dall'ultimo salvato
    // Chiede se salvare le impostazioni modificate. false = Annulla.
    bool askSaveSettings(const char* title);
    Fl_Group* buildSpectrum(int x, int y, int w, int h);
    void rebuildSpectrumPanels();
    void applyAnalyzerControls();
    void updateSpectrum();
    // Parte MONITOR della schermata MIXER (strisce delle mandate o matrice + pannello del bus).
    void buildMonitorPane(int x, int y, int w, int h);
    void selectMasterView();           // MIXER: strisce del Master
    void refreshMixerNote();
    void rebuildMonitorStrips();
    void refreshMonitorPanel();
    void selectMonitor(unsigned bus);
    void applyReturnRouting();   // ritorno dei monitor sui canali USB del mixer (L-8: CH7/CH8)
    void showModelList();        // elenco dei modelli conosciuti
    void publishMonitors();
    void refreshMonitorPresets();
    Fl_Group* buildEqualizer(int x, int y, int w, int h);
    void refreshEqPanel();
    void selectEqBus(unsigned bus);
    void applyEqFromGraph();
    void updateAntiLarsen();
    void refreshSuspectButtons();
    void applyAntiLarsenControls();
    // Effetti d'insert per canale (schermata EFFECTS).
    Fl_Group* buildEffects(int x, int y, int w, int h);
    void refreshFxPanel();          // canali, preset e controlli dal modello
    void refreshFxPresets(const std::string& select = {});  // select: preset dell'utente da mostrare scelto
    const FxUserPreset* selectedFxUserPreset() const;      // nullptr = pronto o nessuno
    void fxPresetAction(int action);   // 0 nuovo, 1 aggiorna, 2 rinomina, 3 elimina
    void readFxControls();          // controlli -> modello -> motore
    void publishEffects();
    void updateEffects();           // meter e riduzione del compressore
    Fl_Group* buildRecording(int x, int y, int w, int h);
    void startRecording();
    void stopRecording(const char* reason = nullptr);
    void updateRecording();
    void refreshRecordingControls();
    std::vector<RecordSource> recordingSources() const;
    Fl_Group* buildBacking(int x, int y, int w, int h);
    void buildPlayerPanel(unsigned k, int x, int y, int w, int h);
    void loadPlayer(unsigned k);
    // Carica i file nel lettore k (0 = BASE, 1 = MULTITRACCIA) e aggiorna mixer e pannello.
    bool loadPlayerFiles(unsigned k, const std::vector<std::filesystem::path>& files);
    void refreshPlayerPanel(unsigned k);
    void applyPlayerRange(unsigned k);
    void applyClickControls();
    void updateBacking();
    std::vector<size_t> visibleStrips() const;
    // Spartito che segue l'esecuzione (schermata SPARTITO).
    Fl_Group* buildScore(int x, int y, int w, int h);
    void openScoreFile();
    bool loadScoreFile(const std::filesystem::path& file, bool quiet);
    void clearScore();
    void readScoreControls();       // controlli -> scoreSetup_ -> inseguitore
    void refreshScorePanel();       // scoreSetup_ e spartito -> controlli
    void updateScore();             // timer: direttore, rullo, livello, pagina web
    void saveScoreSetup();          // config/spartito.json (ultimo spartito aperto)
    void showConductorWindow();     // finestra a schermo intero per i musicisti
    void scoreGotoMeasure();
    std::string scoreStateJson(const FollowState& s) const;
    // Scheda SD del mixer (schermata SCHEDA SD).
    Fl_Group* buildSdCard(int x, int y, int w, int h);
    std::filesystem::path sdCopiesRoot() const;   // Recordings/SD L-8
    void refreshSdSources();        // schede trovate + copie sul PC + cartella scelta -> menu
    void sdScan(const std::filesystem::path& root);
    void refreshSdProjects();       // sdContent_ -> elenco progetti
    void refreshSdFiles();          // progetto scelto -> elenco tracce
    void reselectSdFiles();         // selezione delle tracce dopo una ricostruzione
    void sdCopy(bool all);
    void sdLoad(bool master);
    void updateSdCard();            // timer: schede inserite/tolte, avanzamento della copia
    // Accordatore (schermata ACCORDATORE).
    Fl_Group* buildTuner(int x, int y, int w, int h);
    void readTunerControls();       // controlli -> tunerSettings_ -> accordatore
    void refreshTunerPanel();       // tunerSettings_ -> controlli
    void updateTuner();             // timer: acceso solo con la schermata visibile
    // Fase 9: profili per brano, scene, scalette.
    Fl_Group* buildProfiles(int x, int y, int w, int h);
    Fl_Group* buildScenes(int x, int y, int w, int h);
    Fl_Group* buildSetlist(int x, int y, int w, int h);
    SongProfile captureProfile() const;
    SceneData captureScene(const std::string& name) const;
    void applyProfile(const SongProfile& p);
    void applyScene(size_t index);
    void applyMixerState(const std::string& mixerJson, bool keepStage = false);
    // Schermata STAGE: etichette, libreria di sorgenti e mappa del palco.
    Fl_Group* buildStage(int x, int y, int w, int h);
    void refreshStageList();
    void updateStage();
    void editChannelLabel(size_t g);
    void placeOnStage(size_t g);
    void showStagePopup(size_t g, int screenX, int screenY);
    void refreshStagePopup();
    void syncStripUi(size_t g);  // controlli MIXER e mini mixer dopo una modifica del modello
    size_t stageSelected() const;
    static bool stageSelectedValid(const MainWindow* self);
    void applySettingsFromConfig();
    bool openProfile(const std::string& name);
    bool saveProfile(bool quiet);
    bool confirmLeaveProfile();
    void markProfileSaved();
    void followActiveSlot();
    void startWaveform(unsigned k);
    void preloadNext();
    void updateLive();
    void refreshProfileList();
    void refreshProfileInfo();
    void refreshScenes();
    void refreshSetlist();
    void refreshSetlistFiles();
    void rememberSetlist();
    void gotoSong(int index);
    float transitionSec() const;
    std::string selectedProfile() const;
    // Fase 10: schermata LIVE e scorciatoie da tastiera.
    Fl_Group* buildLive(int x, int y, int w, int h);
    void updateLiveScreen();
    void liveAction(int action);
    int handle(int event) override;
    std::array<std::string, 7> liveTexts() const;
    // Controllo remoto da telefono (schermata REMOTE).
    Fl_Group* buildRemote(int x, int y, int w, int h);
    void startRemote();
    void stopRemote();
    void readRemoteControls();
    void refreshRemoteAddresses();
    void updateRemote();
    void applyRemoteCommand(const RemoteCommand& c);
    std::string remoteStateJson() const;
    // Secondo monitor (schermata SCHERMO 2).
    Fl_Group* buildSecondScreen(int x, int y, int w, int h);
    void readSecondScreenControls();   // controlli -> cfg_.secondScreen (salvato) -> finestra
    void refreshSecondScreenPanel();   // elenco schermi, stato della GPU
    void applySecondScreen();          // apre, riapre o chiude la finestra
    void updateSecondScreen();         // timer: meter, spettro, stato
    int secondScreenTarget();    // schermo su cui aprirla (-1 = nessun secondo schermo)
    // Aggiornamenti da GitHub (in SETTINGS).
    void buildUpdatePanel(int x, int y, int w, int h);
    void openWebPage(const std::string& url);
    void startUpdateCheck(bool quiet);
    void startInstall(bool automatic);   // git pull + ricompilazione (+ reinstallazione)
    void offerRestart();
    void closeForRestart();
    void updateUpdates();
    void refreshUpdatePanel();
    // Avviso a comparsa quando il dispositivo audio si spegne o si scollega.
    void updateDevicePopup();
    void showDevicePopup(const std::string& title, const std::string& text, Fl_Color color);
    // Chiusura come un'app normale: conferma, salvataggio di registrazione e profilo.
    void requestClose();
    // Repository per gli aggiornamenti: configurato o quello da cui è stato compilato.
    std::string updRepo() const;
    // All'avvio: ripara le sessioni rimaste aperte da un crash e lo segnala.
    void recoverInterruptedSessions();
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
    Fl_Choice* model_ = nullptr;             // modello del mixer (audio.mixerModel)
    std::vector<std::string> modelIds_;
    Fl_Window* modelWin_ = nullptr;          // elenco dei modelli conosciuti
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
    const MixerProfile* meterMixer_ = nullptr;   // modello collegato (nullptr = generico)
    std::string meterDevice_;

    // Schermata MIXER (Fase 3)
    MixerModel mixer_;
    std::string savedMixerJson_;       // stato del mixer salvato (mixer.json)
    bool mixerBaselineSet_ = false;    // savedMixerJson_ valido (canali pronti)
    std::string autosavedMixerJson_;   // ultimo contenuto di mixer.autosave.json
    bool settingsDecided_ = false;     // scelta Salva / Non salvare già fatta
    double mixerAutosaveSec_ = 0.0;    // tempo dall'ultimo controllo dell'autosalvataggio
    std::string pendingMixerJson_;     // stato salvato da applicare ai canali
    Fl_Scroll* mixerArea_ = nullptr;    // contiene le strisce (ricostruite)
    struct StripUi {
        Fl_Input* name = nullptr;
        SourceBadge* badge = nullptr;
        PanKnob* pan = nullptr;
        LitButton* mute = nullptr;
        LitButton* solo = nullptr;
        L8Fader* fader = nullptr;
        LevelMeterBank* meter = nullptr;
        Fl_Box* db = nullptr;
        std::string dbText;
        size_t global = 0;  // indice globale della striscia (MixerModel::strip)
    };
    std::vector<StripUi> strips_;
    // STAGE
    Fl_Hold_Browser* stList_ = nullptr;
    StageMap* stMap_ = nullptr;
    std::vector<size_t> stRows_;            // riga della lista -> striscia
    std::vector<SourceIconButton*> stIcons_;
    std::vector<float> stLevel_;            // livello per striscia (dB, con decadimento)
    struct MeterValue { float peak = 0, rms = 0; bool clip = false; };
    std::vector<MeterValue> stMeter_;       // ultima lettura per striscia (mini mixer)
    Fl_Window* stPop_ = nullptr;
    size_t stPopG_ = 0;
    Fl_Box* stPopTitle_ = nullptr;
    std::string stPopTitleText_, stPopDbText_;
    L8Fader* stPopFader_ = nullptr;
    LevelMeterBank* stPopMeter_ = nullptr;
    PanKnob* stPopPan_ = nullptr;
    LitButton* stPopMute_ = nullptr;
    LitButton* stPopSolo_ = nullptr;
    Fl_Box* stPopDb_ = nullptr;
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

    // Monitor 1-4 (Fase 5), dentro la schermata MIXER
    LitButton* masterSelBtn_ = nullptr;
    Fl_Group* masterPane_ = nullptr;   // strisce del Master + pannello MASTER
    Fl_Group* monPane_ = nullptr;      // strisce delle mandate o matrice + pannello del bus
    Fl_Box* mixHint_ = nullptr;
    Fl_Button* mixEqBtn_ = nullptr;   // EQ del monitor scelto (spento in vista MASTER)
    unsigned monSel_ = 0;
    std::array<LitButton*, kMonitorBuses> monSelBtn_{};
    LitButton* matrixBtn_ = nullptr;
    Fl_Scroll* monArea_ = nullptr;
    RoutingMatrix* matrix_ = nullptr;
    struct MonStripUi {
        PanKnob* pan = nullptr;
        LitButton* mute = nullptr;
        LitButton* solo = nullptr;
        L8Fader* fader = nullptr;
        LevelMeterBank* meter = nullptr;
        Fl_Box* db = nullptr;
        std::string dbText;
        size_t global = 0;
    };
    std::vector<MonStripUi> monStrips_;
    std::vector<std::unique_ptr<StripCtx>> monCtx_;
    Fl_Input* monName_ = nullptr;
    Fl_Choice* monOutL_ = nullptr;
    Fl_Choice* monOutR_ = nullptr;
    LitButton* monMono_ = nullptr;
    LitButton* monMute_ = nullptr;
    L8Fader* monFader_ = nullptr;
    LevelMeterBank* monMeter_ = nullptr;
    Fl_Box* monDb_ = nullptr;
    std::string monDbText_;
    Fl_Box* monWarn_ = nullptr;
    Fl_Button* monReturnBtn_ = nullptr;
    std::string monReturnText_;
    std::string monWarnText_;
    Fl_Choice* monPreset_ = nullptr;
    std::vector<std::string> monPresetFiles_;

    // Schermata EQUALIZER (Fase 5; anti-Larsen nella Fase 6)
    unsigned eqSel_ = 0;
    std::array<LitButton*, kMonitorBuses> eqSelBtn_{};
    EqGraph* eqGraph_ = nullptr;
    LitButton* eqBypass_ = nullptr;
    struct EqRowUi {
        LitButton* on = nullptr;
        Fl_Value_Input* freq = nullptr;
        Fl_Value_Input* gain = nullptr;
        Fl_Value_Input* q = nullptr;
    };
    std::array<EqRowUi, kEqBands> eqRows_{};
    std::vector<std::unique_ptr<StripCtx>> eqCtx_;

    // Anti-Larsen (Fase 6): un rilevatore e una modalità automatica per uscita.
    std::array<FeedbackDetector, kMonitorBuses> fbDetect_{};
    std::array<FeedbackAutoNotcher, kMonitorBuses> fbAuto_{};
    std::array<uint64_t, kMonitorBuses> fbSerial_{};
    std::array<std::vector<FeedbackCandidate>, kMonitorBuses> fbSuspects_{};
    std::array<float, kMonitorBuses> fbAnnounced_{};   // ultima frequenza segnalata in barra di stato
    // Anche gli ingressi fisici vengono analizzati: il Larsen nasce sul
    // microfono e spesso arriva alla cassa dal mixer senza passare dal PC
    // (MASTER e MIX A/B/C), dove nessun filtro del programma può agire.
    std::array<FeedbackDetector, kMonitorSourceBase> fbInDetect_{};
    std::array<uint64_t, kMonitorSourceBase> fbInSerial_{};
    std::array<std::vector<FeedbackCandidate>, kMonitorSourceBase> fbInSuspects_{};
    std::array<float, kMonitorSourceBase> fbInAnnounced_{};
    // Sospetti mostrati per ogni uscita: i suoi più quelli degli ingressi che le arrivano.
    std::array<std::vector<FeedbackCandidate>, kMonitorBuses> fbBusView_{};
    // Larsen su un ingresso che non raggiunge nessuna uscita del programma.
    struct OutsideLarsen {
        unsigned channel = 0;
        float hz = 0;
    };
    std::vector<OutsideLarsen> fbOutside_;
    void syncAnalyzerSources();
    std::chrono::steady_clock::time_point fbStart_ = std::chrono::steady_clock::now();
    Fl_Choice* alMode_ = nullptr;
    Fl_Choice* alSens_ = nullptr;
    Fl_Choice* alMaxFilters_ = nullptr;
    Fl_Choice* alMaxCut_ = nullptr;
    Fl_Box* alInfo_ = nullptr;
    std::string alInfoText_;
    std::string alInfoTip_;
    static constexpr unsigned kSuspectButtons = 4;
    std::array<Fl_Button*, kSuspectButtons> alApply_{};
    std::array<std::string, kSuspectButtons> alApplyText_{};
    std::array<float, kSuspectButtons> alApplyHz_{};
    std::array<bool, kSuspectButtons> alFits_{};

    // Schermata EFFECTS
    unsigned fxSel_ = kNoFxSel;            // ingresso fisico scelto
    static constexpr unsigned kNoFxSel = ~0u;  // non ancora scelto: primo con effetti o primo strumento
    Fl_Choice* fxChannel_ = nullptr;
    LitButton* fxOn_ = nullptr;
    Fl_Choice* fxPreset_ = nullptr;
    std::vector<FxUserPreset> fxUserPresets_;  // preset dell'utente (dopo quelli pronti)
    std::string fxPresetNote_;                 // preset applicato e sua descrizione (riga sotto)
    Fl_Box* fxInfo_ = nullptr;
    std::string fxInfoText_;
    FxKnob* fxInput_ = nullptr;
    FxKnob* fxOutput_ = nullptr;
    LevelMeterBank* fxMeter_ = nullptr;
    Fl_Box* fxGr_ = nullptr;
    std::string fxGrText_;
    float fxGrShown_ = 0;
    struct FxModuleUi {
        LitButton* on = nullptr;
        Fl_Choice* type = nullptr;          // modello del corpo / tipo di drive
        std::vector<FxKnob*> knobs;
    };
    enum FxModule { kFxComp, kFxBody, kFxDrive, kFxTone, kFxChorus, kFxDelay, kFxReverb, kFxModules };
    std::array<FxModuleUi, kFxModules> fxUi_{};
    bool fxRefreshing_ = false;

    // Schermata RECORDING (Fase 7)
    std::filesystem::path recRoot_;           // cartella delle sessioni
    bool recording_ = false;
    SessionInfo recInfo_;
    std::filesystem::path recSessionDir_;
    LitButton* recBtn_ = nullptr;
    LitButton* recPause_ = nullptr;
    Fl_Button* recStop_ = nullptr;
    Fl_Box* recTime_ = nullptr;
    std::string recTimeText_;
    Fl_Input* recName_ = nullptr;
    Fl_Box* recFolder_ = nullptr;
    std::string recFolderText_;
    Fl_Button* recFolderBtn_ = nullptr;
    Fl_Choice* recFormat_ = nullptr;
    Fl_Check_Button* recInputs_ = nullptr;
    Fl_Check_Button* recMaster_ = nullptr;
    Fl_Check_Button* recMonitors_ = nullptr;
    Fl_Check_Button* recBacking_ = nullptr;
    Fl_Check_Button* recClick_ = nullptr;
    Fl_Box* recInfoBox_ = nullptr;
    std::string recInfoText_;
    LevelMeterBank* recMeters_ = nullptr;
    unsigned recMeterIn_ = 0;
    std::chrono::steady_clock::time_point recSpaceAt_{};

    // Schermata BACKING TRACK (Fase 8): 0 = base stereo, 1 = multitraccia.
    struct PlayerUi {
        BackingPlayer* player = nullptr;
        Fl_Box* file = nullptr;
        std::string fileText;
        Fl_Box* tracks = nullptr;
        std::string tracksText;
        WaveformView* wave = nullptr;
        LitButton* play = nullptr;
        LitButton* loop = nullptr;
        Fl_Box* time = nullptr;
        std::string timeText;
        Fl_Value_Input* start = nullptr;
        Fl_Value_Input* end = nullptr;
        std::thread waveThread;
        std::atomic<bool> waveCancel{false};
        std::atomic<bool> waveDone{false};
        std::vector<float> wavePeaks;      // scritto dal thread, letto dopo waveDone
        std::string waveError;
    };
    std::array<PlayerUi, 2> bt_{};
    std::string btLastDir_;
    std::vector<std::unique_ptr<StripCtx>> btCtx_;
    std::array<std::string, kVirtualChannels> btAutoName_{};  // nomi dati dai file caricati
    LitButton* ckOn_ = nullptr;
    Fl_Value_Input* ckBpm_ = nullptr;
    Fl_Choice* ckMeter_ = nullptr;
    LitButton* ckAccent_ = nullptr;
    LitButton* ckFollow_ = nullptr;
    Fl_Value_Input* ckLevel_ = nullptr;
    Fl_Value_Input* ckOffset_ = nullptr;
    std::array<Fl_Box*, 12> ckBeat_{};
    int ckShownBeat_ = -2;
    std::vector<double> ckTaps_;
    LevelMeterBank* btMeters_ = nullptr;
    uint64_t recFreeBytes_ = 0;
    bool recFreeKnown_ = false;

    // Schermate SONG PROFILES, SCENES, SETLIST (Fase 9)
    std::unique_ptr<ProfileStore> profiles_;
    std::unique_ptr<SetlistStore> setlists_;
    SongProfile cur_;                  // profilo aperto (stato all'ultimo salvataggio o richiamo)
    bool haveProfile_ = false;
    std::string savedJson_;            // per riconoscere le modifiche
    bool dirty_ = false;
    std::chrono::steady_clock::time_point dirtySince_{}, lastDirtyCheck_{}, switchedAt_{};
    bool startupDone_ = false;
    float rampSec_ = 0.01f;            // durata delle rampe della prossima pubblicazione
    Setlist setlist_;
    bool setlistDirty_ = false;
    int songIdx_ = -1;
    struct Preload {
        std::string name;              // profilo precaricato nello slot non attivo
        PlayerSetup backing, multitrack;
        bool ready = false;
        std::string error;
    } preload_;
    Fl_Hold_Browser* pfList_ = nullptr;
    Fl_Box* pfInfo_ = nullptr;
    std::string pfInfoText_;
    Fl_Box* pfTitle_ = nullptr;
    std::string pfTitleText_;
    LitButton* pfLock_ = nullptr;
    Fl_Choice* pfTrans_ = nullptr;
    Fl_Check_Button* pfAutoPlay_ = nullptr;
    Fl_Check_Button* pfAutosave_ = nullptr;
    Fl_Value_Input* pfAutosaveSec_ = nullptr;
    Fl_Hold_Browser* scList_ = nullptr;
    Fl_Box* scTitle_ = nullptr;
    std::string scTitleText_;
    static constexpr unsigned kSceneButtons = 8;
    std::array<LitButton*, kSceneButtons> scBig_{};
    std::array<std::string, kSceneButtons> scBigText_{};
    Fl_Hold_Browser* slFiles_ = nullptr;
    Fl_Hold_Browser* slSongs_ = nullptr;
    Fl_Choice* slAdd_ = nullptr;
    std::vector<std::string> slAddNames_;
    Fl_Box* slTitle_ = nullptr;
    std::string slTitleText_;
    Fl_Box* slNow_ = nullptr;
    std::string slNowText_;
    Fl_Box* slNext_ = nullptr;
    std::string slNextText_;

    // Schermata LIVE (Fase 10)
    enum LiveAction { kPrevSong, kNextSong, kLoad, kPlay, kStop, kRestart, kPrevScene, kNextScene };
    Fl_Box* lvSong_ = nullptr;
    Fl_Box* lvNext_ = nullptr;
    Fl_Box* lvScene_ = nullptr;
    Fl_Box* lvPlayer_ = nullptr;
    Fl_Box* lvClick_ = nullptr;
    Fl_Box* lvRec_ = nullptr;
    Fl_Box* lvOuts_ = nullptr;
    LitButton* lvPlay_ = nullptr;
    std::array<std::string, 7> lvText_{};
    LevelMeterBank* lvMeters_ = nullptr;

    // Aggiornamenti (un lavoro alla volta in un thread: verifica o git pull)
    BuildInfo build_;
    std::thread updThread_;
    std::atomic<bool> updDone_{false};
    enum class UpdJob { None, Check, QuietCheck, Install } updJob_ = UpdJob::None;
    std::atomic<int> updPhase_{0};      // Install: 0 download, 1 compilazione
    int updPhaseShown_ = -1;
    bool updAutomatic_ = false;         // Install partito da solo all'avvio
    bool updBuilt_ = false;             // c'è un programma nuovo compilato: riavvio da fare
    bool restartRequested_ = false;
    std::string updLog_;                // uscita di git e cmake (config/aggiornamento.log)
    Fl_Check_Button* updAutoInstall_ = nullptr;
    UpdateInfo updInfo_;               // scritto dal thread, letto dopo updDone_
    bool updHaveInfo_ = false;
    bool updPullOk_ = false;
    std::string updPullText_;
    std::string updStatusText_;
    std::chrono::steady_clock::time_point startedAt_ = std::chrono::steady_clock::now();
    bool updStartupDone_ = false;
    Fl_Box* updBuild_ = nullptr;
    std::string updBuildText_;
    Fl_Box* updResult_ = nullptr;
    std::string updResultText_;
    Fl_Button* updCheck_ = nullptr;
    Fl_Button* updPull_ = nullptr;
    Fl_Button* updOpen_ = nullptr;
    Fl_Check_Button* updAuto_ = nullptr;

    // Avviso di dispositivo perso
    Fl_Window* lostWin_ = nullptr;
    Fl_Box* lostTitle_ = nullptr;
    Fl_Box* lostText_ = nullptr;
    std::string lostTitleText_, lostBodyText_;
    uint64_t seenLosses_ = 0;
    bool lostWaiting_ = false;          // perso e non ancora riconnesso
    bool lostRecStopped_ = false;       // registrazione fermata dalla perdita
    std::chrono::steady_clock::time_point lostHideAt_{};

    // Controllo remoto (REMOTE)
    // SPARTITO
    std::shared_ptr<const Score> score_;
    ScoreSetup scoreSetup_;
    std::string scFileText_, scInfoText_, scLevelText_;
    Fl_Box* scFile_ = nullptr;
    Fl_Box* scInfo_ = nullptr;
    Fl_Box* scLevel_ = nullptr;
    Fl_Choice* scPart_ = nullptr;
    Fl_Choice* scInput_ = nullptr;
    Fl_Choice* scMode_ = nullptr;
    Fl_Value_Input* scGate_ = nullptr;
    Fl_Value_Input* scStop_ = nullptr;
    Fl_Value_Input* scOffset_ = nullptr;
    Fl_Value_Input* scTempo_ = nullptr;   // BPM fissi (tempo fisso)
    Fl_Value_Input* scTol_ = nullptr;     // tolleranza sulle note (semitoni)
    Fl_Input* scGoto_ = nullptr;
    Fl_Button* scStart_ = nullptr;
    ConductorView* scConductor_ = nullptr;
    ScoreRollView* scRoll_ = nullptr;
    Fl_Double_Window* condWin_ = nullptr;
    ConductorView* condWinView_ = nullptr;
    uint64_t scLastSerial_ = 0;

    // ACCORDATORE
    TunerSettings tunerSettings_;
    Fl_Choice* tuInput_ = nullptr;
    Fl_Choice* tuInstrument_ = nullptr;
    Fl_Choice* tuString_ = nullptr;
    Fl_Choice* tuNotation_ = nullptr;
    Fl_Choice* tuTranspose_ = nullptr;
    Fl_Value_Input* tuRef_ = nullptr;
    Fl_Value_Input* tuTol_ = nullptr;
    Fl_Value_Input* tuGate_ = nullptr;
    Fl_Box* tuLevel_ = nullptr;
    std::string tuLevelText_;
    TunerView* tuView_ = nullptr;
    uint64_t tuSerial_ = 0;

    // SCHEDA SD
    SdCardContent sdContent_;
    std::vector<std::filesystem::path> sdCards_;        // schede L-8 trovate
    std::vector<std::filesystem::path> sdSourcePaths_;  // voci del menu Sorgente
    std::filesystem::path sdRoot_;                      // cartella letta ora
    std::filesystem::path sdCustom_;                    // cartella scelta a mano
    int sdProject_ = -1;
    std::vector<int> sdSel_;                            // tracce selezionate (indici dei file)
    SdCopyJob sdCopy_;
    bool sdCopyWasRunning_ = false;
    bool sdCopyToCopies_ = false;
    double sdLastCardCheck_ = -1e9;
    std::array<int, 6> sdProjCols_{};
    std::array<int, 7> sdFileCols_{};
    Fl_Choice* sdSource_ = nullptr;
    Fl_Hold_Browser* sdProjects_ = nullptr;
    Fl_Multi_Browser* sdFiles_ = nullptr;
    Fl_Box* sdInfo_ = nullptr;
    Fl_Box* sdDetail_ = nullptr;
    Fl_Progress* sdProgress_ = nullptr;
    Fl_Button* sdCopyBtn_ = nullptr;
    Fl_Button* sdCopyAllBtn_ = nullptr;
    Fl_Button* sdCancelBtn_ = nullptr;
    Fl_Button* sdMasterBtn_ = nullptr;
    Fl_Button* sdMultiBtn_ = nullptr;
    std::string sdInfoText_, sdDetailText_, sdProgressText_;

    // SCHERMO 2
    SecondScreenWindow* ssWin_ = nullptr;
    Fl_Light_Button* ssOpen_ = nullptr;
    Fl_Choice* ssScreen_ = nullptr;
    std::vector<std::string> ssScreenItems_;  // voci già nel menu
    Fl_Check_Button* ssFull_ = nullptr;
    Fl_Check_Button* ssStatus_ = nullptr;
    Fl_Check_Button* ssMeters_ = nullptr;
    Fl_Check_Button* ssSpectrum_ = nullptr;
    Fl_Check_Button* ssSpectrogram_ = nullptr;
    Fl_Check_Button* ssGpu_ = nullptr;
    Fl_Box* ssInfo_ = nullptr;
    std::string ssInfoText_;
    std::string ssChannelsKey_;        // nomi dei canali già passati alla finestra
    uint64_t ssSerial_ = 0;            // ultimo spettro del Master passato

    RemoteServer remote_;
    Fl_Check_Button* remEnable_ = nullptr;
    Fl_Input* remPort_ = nullptr;
    Fl_Input* remPin_ = nullptr;
    Fl_Button* remStart_ = nullptr;
    Fl_Box* remStatus_ = nullptr;
    std::string remStatusText_;
    Fl_Hold_Browser* remAddr_ = nullptr;
    std::vector<std::string> remUrls_;
    QrView* remQr_ = nullptr;
    Fl_Box* remUrlBig_ = nullptr;
    std::string remUrlText_;
    Fl_Box* remClients_ = nullptr;
    std::string remClientsText_;
    std::string remError_;
    unsigned remTick_ = 0;
    std::vector<RemoteCommand> remPending_;  // comandi LIVE in attesa che si chiuda un menu
    bool remBusy_ = false;  // un comando ha aperto una finestra modale: niente comandi annidati
    float remMaster_[2] = {-90.0f, -90.0f};                // dB, con caduta come i meter
    float remMon_[kMonitorBuses][2] = {};
};

} // namespace zl8::gui
