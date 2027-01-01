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
#include <atomic>
#include <map>
#include <mutex>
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
class Fl_Value_Input;
class Fl_Window;
class Fl_Wizard;

namespace zl8::gui {

// Colori di base del tema scuro in stile Windows 11. Lo sfondo delle schermate è
// FL_BACKGROUND_COLOR (applyL8Theme()).
inline const Fl_Color kNavColor = fl_rgb_color(24, 24, 24);      // barre di navigazione e di stato
inline const Fl_Color kCardColor = fl_rgb_color(43, 43, 43);     // riquadri sopra lo sfondo
inline const Fl_Color kAccentColor = fl_rgb_color(230, 120, 30);  // arancio dello L-8

/**
 * @brief Applica il tema grafico dell'applicazione.
 *
 * Tema scuro in stile Windows 11 (angoli arrotondati, superfici piatte) con l'arancio dello
 * Zoom L-8 come colore principale (CustomWidgets.cpp).
 */
void applyL8Theme();

/**
 * @brief Barra di navigazione orizzontale in stile Windows 11.
 *
 * Usata due volte nella finestra principale: gruppi di schermate e schermate del gruppo scelto.
 * L'etichetta del widget, se c'è, è il titolo a sinistra. Se le voci non ci stanno il testo si
 * rimpicciolisce. Non prende il focus, così i tasti di LIVE restano alla finestra. La callback
 * parte quando l'utente sceglie una voce.
 */
class NavBar : public Fl_Widget
{
private:
    std::vector<std::string> m_items;
    std::vector<int> m_left, m_width;  // posizione delle voci, calcolata da draw()
    int m_value = 0;
    int m_hover = -1;   // voce sotto il mouse
    int m_pushed = -1;  // voce su cui è iniziato il clic
    int m_textSize;

/**
 * @brief Calcola posizione e larghezza delle voci e imposta il carattere.
 */
void layoutItems();
/**
 * @brief Cerca la voce sotto il mouse.
 * @return Indice della voce, -1 se non c'è.
 */
int itemAtMouse() const;

public:
/**
 * @brief Crea un oggetto NavBar.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param textSize Dimensione massima del testo delle voci.
 * @param label Titolo a sinistra, nullptr = nessuno.
 */
NavBar(int x, int y, int w, int h, int textSize, const char* label = nullptr);
/**
 * @brief Imposta le voci e quella scelta, senza chiamare la callback.
 * @param items Testi delle voci.
 * @param value Indice della voce scelta.
 */
void setItems(const std::vector<std::string>& items, int value);
/**
 * @brief Imposta la voce scelta, senza chiamare la callback.
 * @param v Indice della voce.
 */
void value(int v);
/**
 * @brief Restituisce la voce scelta.
 * @return Indice della voce.
 */
int value() const
{
    return m_value;
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce gli eventi del widget.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

/**
 * @brief Disegna l'icona di un tipo di sorgente.
 *
 * Libreria di icone delle sorgenti (sourceTypes()): disegno vettoriale nel riquadro x,y,w,h,
 * quindi nitido a ogni dimensione. Id sconosciuto = "other".
 * @param id Identificativo.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param color Colore da usare.
 */
void drawSourceIcon(const std::string& id, int x, int y, int w, int h, Fl_Color color);

/**
 * @brief Etichetta di un canale nelle strisce: icona della sorgente + descrizione.
 *
 * Clic = callback (modifica). Testo e icona sono copiati.
 */
class SourceBadge : public Fl_Button
{
private:
    std::string m_source, m_label;

public:
/**
 * @brief Crea un oggetto SourceBadge.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
SourceBadge(int x, int y, int w, int h);
/**
 * @brief Imposta icona e descrizione del canale.
 * @param source Identificativo del tipo di sorgente.
 * @param label Descrizione del canale.
 */
void set(const std::string& source, const std::string& label);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const SourceBadge& o)
{
    set(o.m_source, o.m_label);
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
};

/**
 * @brief Pulsante della libreria: icona grande e nome del tipo di sorgente.
 */
class SourceIconButton : public Fl_Button
{
private:
    const char* m_id;

public:
/**
 * @brief Crea un oggetto SourceIconButton.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param sourceId Identificativo del tipo di sorgente.
 * @param name Nome del tipo di sorgente.
 */
SourceIconButton(int x, int y, int w, int h, const char* sourceId, const char* name);
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Restituisce l'identificativo della sorgente.
 * @return L'identificativo della sorgente.
 */
const char* sourceId() const
{
    return m_id;
}
};

/**
 * @brief QR code di un testo (indirizzo della pagina per il telefono), con margine bianco.
 */
class QrView : public Fl_Widget
{
private:
    std::string m_text;
    std::vector<bool> m_modules;
    int m_size = 0;

public:
/**
 * @brief Crea un oggetto QrView.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
QrView(int x, int y, int w, int h);
/**
 * @brief Imposta il testo da codificare.
 * @param text Testo da mostrare.
 */
void setText(const std::string& text);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const QrView& o)
{
    m_text = o.m_text;
    m_modules = o.m_modules;
    m_size = o.m_size;
    redraw();
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
};

/**
 * @brief Mappa del palco: le sorgenti posizionate (coordinate 0..1), ciascuna con icona, nome, etichetta, livello e stato del fader.
 *
 * Trascinamento = sposta, clic = m_onClick (mini mixer), clic destro = m_onRemove.
 */
class StageMap : public Fl_Widget
{
public:
    /**
     * @brief Sorgente posizionata sulla mappa.
     */
    typedef struct Token
    {
        size_t id = 0;  // indice globale della striscia
        float x = 0.5f, y = 0.5f;
        std::string source, name, label, dbText;
        float levelDb = -90.0f;  // livello di ingresso (picco con decadimento)
        float faderDb = 0.0f;
        bool mute = false, solo = false, audible = true, selected = false;
    } Token;

private:
    std::vector<Token> m_tokens;
    int m_drag = -1;     // indice del token trascinato (sempre l'ultimo)
    size_t m_topId = 0;  // ultimo token preso: resta disegnato sopra
    bool m_hasTop = false;
    int m_dragDx = 0, m_dragDy = 0, m_pushX = 0, m_pushY = 0;
    bool m_moved = false;

/**
 * @brief Trova la sorgente sotto il puntatore.
 * @param ex Coordinata orizzontale del puntatore.
 * @param ey Coordinata verticale del puntatore.
 * @return Indice in m_tokens, -1 se nessuna.
 */
int hit(int ex, int ey) const;  // indice in m_tokens o -1
/**
 * @brief Calcola l'angolo in alto a sinistra di una sorgente, in pixel.
 * @param t Sorgente sulla mappa.
 * @param tx Coordinata sinistra calcolata.
 * @param ty Coordinata superiore calcolata.
 */
void tokenRect(const Token& t, int& tx, int& ty) const;

public:
    std::function<void(size_t id, float x, float y)> m_onMove;
    std::function<void(size_t id, int screenX, int screenY)> m_onClick;  // angolo alto-destro del token (schermo)
    std::function<void(size_t id)> m_onRemove;
    std::function<void(size_t id)> m_onSelect;

    static constexpr int kTokenW = 104, kTokenH = 96;

/**
 * @brief Crea un oggetto StageMap.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
StageMap(int x, int y, int w, int h);
/**
 * @brief Imposta le sorgenti da mostrare.
 * @param tokens Sorgenti da mostrare.
 */
void setTokens(std::vector<Token> tokens);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const StageMap& o)
{
    m_tokens = o.m_tokens;
    m_topId = o.m_topId;
    m_hasTop = o.m_hasTop;
    redraw();
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

/**
 * @brief Fila di meter verticali a LED (picco con decadimento e peak hold, RMS, indicatore di clip).
 *
 * Versione base della Fase 2; la grafica definitiva in stile L-8 arriva in Fase 3/10.
 */
class LevelMeterBank : public Fl_Widget
{
private:
    bool m_compact = false;
    int m_maxBarW = 28;
    /**
     * @brief Stato di un meter della fila.
     */
    typedef struct Ch
    {
        std::string name;
        float peakDb = -90, holdDb = -90, rmsDb = -90;
        float holdTime = 0;
        bool clip = false;
    } Ch;
    std::vector<Ch> m_ch;

/**
 * @brief Disegna le barre dei livelli.
 */
void drawBars();

public:
/**
 * @brief Crea un oggetto LevelMeterBank.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param label Etichetta del widget.
 */
LevelMeterBank(int x, int y, int w, int h, const char* label = nullptr);

/**
 * @brief Imposta il numero e i nomi dei canali.
 * @param names Nomi dei canali.
 */
void setChannels(const std::vector<std::string>& names);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const LevelMeterBank& o)
{
    m_ch = o.m_ch;
    m_compact = o.m_compact;
    redraw();
}
/**
 * @brief Restituisce il numero di canali mostrati.
 * @return Il numero di canali mostrati.
 */
size_t channels() const
{
    return m_ch.size();
}
/**
 * @brief Aggiorna il livello di un canale.
 *
 * Valori lineari letti dal motore; dt = secondi dall'ultimo aggiornamento.
 * @param ch Indice del canale.
 * @param peak Livello di picco lineare.
 * @param rms Livello efficace lineare.
 * @param clip true se il segnale ha saturato.
 * @param dt Secondi dall'ultimo aggiornamento.
 */
void update(size_t ch, float peak, float rms, bool clip, float dt);
/**
 * @brief Attiva o disattiva l'aspetto compatto.
 *
 * Senza scala in dB e senza nomi: per i meter stretti delle strisce.
 * @param compact true per l'aspetto compatto.
 */
void setCompact(bool compact)
{
    m_compact = compact;
    redraw();
}
/**
 * @brief Imposta la larghezza massima di una barra.
 *
 * Larghezza massima di una barra (px): più larga sul secondo monitor.
 * @param px Larghezza massima in pixel.
 */
void setMaxBarWidth(int px)
{
    m_maxBarW = std::max(1, px);
    redraw();
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
};

/**
 * @brief Fader verticale in stile L-8: valore = corsa 0..1 (convertita in dB con faderPosToDb).
 *
 * Trascinamento relativo (con Shift: movimento fine), rotella, doppio clic = 0 dB. Scala stampata
 * a sinistra.
 */
class L8Fader : public Fl_Valuator
{
private:
    int m_dragStartY = 0;
    double m_dragStartValue = 0;
    bool m_dragFine = false;

/**
 * @brief Restituisce la coordinata superiore della corsa.
 * @return La coordinata superiore della corsa.
 */
int slotTop() const;
/**
 * @brief Restituisce la coordinata inferiore della corsa.
 * @return La coordinata inferiore della corsa.
 */
int slotBottom() const;

public:
/**
 * @brief Crea un oggetto L8Fader.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param label Etichetta del widget.
 */
L8Fader(int x, int y, int w, int h, const char* label = nullptr);
/**
 * @brief Restituisce il livello del fader in dB.
 * @return Il livello del fader in dB.
 */
float db() const
{
    return faderPosToDb(static_cast<float>(value()));
}
/**
 * @brief Imposta il livello del fader in dB.
 * @param db Livello in dB.
 */
void setDb(float db)
{
    value(faderDbToPos(db));
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

/**
 * @brief Manopola rotante (pan): -1..+1, trascinamento verticale, doppio clic = centro.
 */
class PanKnob : public Fl_Valuator
{
private:
    int m_dragStartY = 0;
    double m_dragStartValue = 0;

public:
/**
 * @brief Crea un oggetto PanKnob.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param label Etichetta del widget.
 */
PanKnob(int x, int y, int w, int h, const char* label = nullptr);
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

/**
 * @brief Manopola degli effetti: nome sopra, valore sotto.
 *
 * Il valore è nelle unità del parametro (dB, ms, Hz, 0..1); 'scale' moltiplica il valore mostrato
 * (0..1 -> 0..100 %), 'logScale' per tempi e frequenze. Trascina in verticale (Shift = fine),
 * rotella, doppio clic = valore predefinito.
 */
class FxKnob : public Fl_Valuator
{
private:
    double m_def;
    std::string m_format;
    double m_scale;
    bool m_log;
    Fl_Color m_ring;
    int m_dragStartY = 0;
    double m_dragStartPos = 0;

/**
 * @brief Converte un valore nella posizione della manopola.
 * @param v Valore da elaborare.
 * @return Posizione, 0..1.
 */
double toPos(double v) const;
/**
 * @brief Converte la posizione della manopola nel valore.
 * @param p Posizione della manopola, 0..1.
 * @return Valore del parametro.
 */
double fromPos(double p) const;

public:
/**
 * @brief Crea un oggetto FxKnob.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param label Etichetta del widget.
 * @param lo Valore minimo.
 * @param hi Valore massimo.
 * @param def Valore predefinito.
 * @param format Formato del testo, come in printf.
 * @param scale Fattore applicato al valore mostrato.
 * @param logScale true per la scala logaritmica.
 */
FxKnob(int x, int y, int w, int h, const char* label, double lo, double hi, double def, const char* format,
       double scale = 1.0, bool logScale = false);
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
/**
 * @brief Restituisce il valore predefinito.
 * @return Il valore predefinito.
 */
double defaultValue() const
{
    return m_def;
}
/**
 * @brief Imposta il colore dell'anello.
 * @param c Colore da usare.
 */
void ringColor(Fl_Color c)
{
    m_ring = c;
    redraw();
}
};

/**
 * @brief Pulsante a levetta illuminato (MUTE rosso, SOLO giallo...).
 */
class LitButton : public Fl_Button
{
private:
    Fl_Color m_lit;

public:
/**
 * @brief Crea un oggetto LitButton.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param label Etichetta del widget.
 * @param litColor Colore del pulsante acceso.
 */
LitButton(int x, int y, int w, int h, const char* label = nullptr, Fl_Color litColor = FL_RED);
/**
 * @brief Imposta il colore del pulsante acceso.
 * @param c Colore da usare.
 */
void litColor(Fl_Color c)
{
    m_lit = c;
    redraw();
}  // per i pannelli FLUID
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const LitButton& o)
{
    m_lit = o.m_lit;
}
/**
 * @brief Aggiorna lo stato mostrato senza disturbare un clic in corso.
 *
 * Stato mostrato aggiornato dal timer della GUI. Non tocca il pulsante mentre il mouse lo tiene
 * premuto: Fl_Button::value() riscrive anche il valore di partenza del clic, e al rilascio FLTK
 * non vedrebbe più il cambio e non chiamerebbe la callback (clic perso). Restituisce true se è
 * cambiato.
 * @param v Stato da mostrare, 0 o 1.
 * @return true se lo stato è cambiato, altrimenti false.
 */
bool showState(int v);
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 *
 * Il pulsante non prende il fuoco: alla pressione conferma il campo di testo in modifica, così
 * per esempio REC usa i BPM appena scritti anche senza Invio.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

/**
 * @brief Analizzatore di spettro (Fase 4): asse logaritmico 20 Hz - 20 kHz, spettro mediato riempito, linea di peak hold, frequenze dominanti.
 *
 * Le classi derivate possono disegnare sopra lo spettro (curva dell'EQ, Fase 5) con drawOverlay().
 */
class SpectrumView : public Fl_Widget
{
private:
    bool m_showHold = true;
    bool m_compact = false;
    std::string m_title, m_badge;

/**
 * @brief Calcola il livello in un intervallo di frequenze.
 * @param db Spettro in dB.
 * @param f0 Frequenza iniziale in Hz.
 * @param f1 Frequenza finale in Hz.
 * @return Livello in dB.
 */
float binValue(const std::vector<float>& db, float f0, float f1) const;

protected:
    bool m_levelScale = true;          // scala dB dell'analizzatore nel margine sinistro
    int m_probeX = -1, m_probeY = -1;  // puntatore (-1 = fuori)
    float m_pinHz = 0;                 // segnaposto (0 = nessuno)
    SpectrumFrame m_frame;
    bool m_hasFrame = false;
    float m_minDb = -120.0f, m_maxDb = 0.0f;

/**
 * @brief Disegna gli elementi sopra lo spettro. Qui non fa nulla.
 */
virtual void drawOverlay()
{}
/**
 * @brief Disegna una scala propria nel margine. Qui non fa nulla.
 */
virtual void drawScale()
{}  // scala propria nel margine (se m_levelScale è false)
/**
 * @brief Disegna la lettura del mouse e il segnaposto.
 */
void drawProbe();
/**
 * @brief Indica se il punto è dentro l'area del grafico.
 * @param mx Coordinata orizzontale del puntatore.
 * @param my Coordinata verticale del puntatore.
 * @return true se il punto è dentro l'area del grafico, altrimenti false.
 */
bool probeAt(int mx, int my) const;  // dentro l'area del grafico

public:
/**
 * @brief Crea un oggetto SpectrumView.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param label Etichetta del widget.
 */
SpectrumView(int x, int y, int w, int h, const char* label = nullptr);

/**
 * @brief Copia il frame; restituisce true se è nuovo (serial diverso).
 * @param f Spettro da mostrare.
 * @return true se il frame è nuovo, altrimenti false.
 */
bool setFrame(const SpectrumFrame& f);
/**
 * @brief Cancella lo spettro mostrato.
 */
void clearFrame();
/**
 * @brief Mostra o nasconde la linea dei picchi.
 * @param on true per attivare.
 */
void setShowHold(bool on)
{
    m_showHold = on;
    redraw();
}
/**
 * @brief Imposta il titolo del grafico.
 * @param t Titolo del grafico.
 */
void setTitle(const std::string& t)
{
    m_title = t;
    redraw();
}
/**
 * @brief Imposta la nota mostrata nel grafico.
 * @param b Testo della nota.
 */
void setBadge(const std::string& b)
{
    if(b != m_badge){
        m_badge = b;
        redraw();
    }
}
/**
 * @brief Attiva o disattiva l'aspetto compatto.
 * @param c true per l'aspetto compatto.
 */
void setCompact(bool c)
{
    m_compact = c;
    redraw();
}
/**
 * @brief Imposta l'intervallo di livelli mostrato.
 * @param minDb Livello minimo in dB.
 * @param maxDb Livello massimo in dB.
 */
void setRange(float minDb, float maxDb)
{
    m_minDb = minDb;
    m_maxDb = maxDb;
    redraw();
}
/**
 * @brief Copia dati, impostazioni e segnaposto (non la misura) da un'altra vista.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const SpectrumView& o);
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce la lettura col mouse e il segnaposto.
 *
 * Lettura col mouse: frequenza (e nota), livello medio e di picco sotto il puntatore, con linea
 * verticale. Clic = segnaposto fisso; clic destro lo toglie.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;

/**
 * @brief Restituisce la coordinata sinistra del grafico.
 *
 * Conversioni nell'area del grafico (anche per le classi derivate).
 * @return La coordinata sinistra del grafico.
 */
int plotX() const
{
    return x() + (m_compact ? 2 : 34);
}
/**
 * @brief Restituisce la coordinata superiore del grafico.
 * @return La coordinata superiore del grafico.
 */
int plotY() const
{
    return y() + 2;
}
/**
 * @brief Restituisce la larghezza del grafico.
 * @return La larghezza del grafico.
 */
int plotW() const
{
    return std::max(1, w() - (m_compact ? 4 : 36));
}
/**
 * @brief Restituisce l'altezza del grafico.
 * @return L'altezza del grafico.
 */
int plotH() const
{
    return std::max(1, h() - (m_compact ? 14 : 18));
}
/**
 * @brief Converte una frequenza nella coordinata orizzontale.
 * @param hz Frequenza in Hz.
 * @return Coordinata in pixel.
 */
float hzToX(float hz) const;
/**
 * @brief Converte una coordinata orizzontale in frequenza.
 * @param px Coordinata orizzontale in pixel.
 * @return Frequenza in Hz.
 */
float xToHz(float px) const;
/**
 * @brief Converte un livello nella coordinata verticale.
 * @param db Livello in dB.
 * @return Coordinata in pixel.
 */
float dbToY(float db) const;
/**
 * @brief Converte una coordinata verticale in livello.
 * @param py Coordinata verticale in pixel.
 * @return Livello in dB.
 */
float yToDb(float py) const;
};

/**
 * @brief Grafico dell'EQ di un'uscita (Fase 5): spettro del bus sullo sfondo, curva di risposta complessiva (scala ±24 dB a destra) e posizione delle bande.
 *
 * Fase 6: le bande si modificano sul grafico (trascina = frequenza e guadagno, rotella = Q, doppio
 * clic = ON/OFF; ogni modifica chiama la callback, il nuovo EQ è in eq()); frequenze sospette di
 * Larsen in rosso.
 */
class EqGraph : public SpectrumView
{
private:
    std::vector<FeedbackCandidate> m_suspects;
    std::vector<unsigned> m_autoBands;
    int m_drag = -1, m_edited = -1;
    EqSettings m_eq;
    double m_sampleRate = 48000;
    std::vector<float> m_curve;  // risposta per colonna di pixel (cache)
    int m_curveW = -1;
    bool m_dirty = true;

/**
 * @brief Trova la banda sotto il puntatore.
 * @param mx Coordinata orizzontale del puntatore.
 * @param my Coordinata verticale del puntatore.
 * @return Indice della banda, -1 se nessuna.
 */
int bandAt(int mx, int my) const;
/**
 * @brief Calcola la posizione di una banda sul grafico.
 * @param i Indice della banda.
 * @param bx Coordinata orizzontale calcolata.
 * @param by Coordinata verticale calcolata.
 */
void bandPos(unsigned i, int& bx, int& by) const;

protected:
/**
 * @brief Disegna la scala dei guadagni.
 */
void drawScale() override;
/**
 * @brief Disegna la curva di risposta, le bande e i sospetti.
 */
void drawOverlay() override;

public:
/**
 * @brief Crea un oggetto EqGraph.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
EqGraph(int x, int y, int w, int h);
/**
 * @brief Imposta l'equalizzatore da mostrare.
 * @param eq Impostazioni dell'equalizzatore.
 * @param sampleRate Frequenza di campionamento in Hz.
 */
void setEq(const EqSettings& eq, double sampleRate);
/**
 * @brief Restituisce l'equalizzatore mostrato.
 * @return L'equalizzatore mostrato.
 */
const EqSettings& eq() const
{
    return m_eq;
}
/**
 * @brief Restituisce la banda modificata per ultima, -1 se nessuna.
 * @return La banda modificata per ultima, -1 se nessuna.
 */
int editedBand() const
{
    return m_edited;
}
/**
 * @brief Converte un guadagno della curva nella coordinata verticale.
 * @param db Livello in dB.
 * @return Coordinata in pixel.
 */
float curveDbToY(float db) const;
/**
 * @brief Converte una coordinata verticale in guadagno della curva.
 * @param py Coordinata verticale in pixel.
 * @return Guadagno in dB.
 */
float yToCurveDb(float py) const;
/**
 * @brief Imposta le frequenze sospette da evidenziare.
 * @param s Frequenze sospette.
 */
void setSuspects(const std::vector<FeedbackCandidate>& s);
/**
 * @brief Imposta le bande create dalla modalità automatica.
 * @param bands Indici delle bande.
 */
void setAutoBands(const std::vector<unsigned>& bands);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const EqGraph& o);
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

/**
 * @brief Matrice di routing ingressi x 4 monitor (Fase 5).
 *
 * Ogni cella mostra il livello della mandata: trascinamento verticale o rotella = livello, doppio
 * clic = 0 dB / spenta, clic destro = MUTE. Lavora direttamente sul MixerModel; dopo ogni modifica
 * chiama la callback.
 */
class RoutingMatrix : public Fl_Widget
{
private:
    static constexpr int kMinRowH = 18;
    static constexpr int kHeadH = 30;
    static constexpr int kNameW = 130;
    MixerModel* m_model = nullptr;
    std::vector<size_t> m_rows;
    int m_highlight = -1;
    int m_dragRow = -1, m_dragCol = -1, m_dragY = 0;
    float m_dragPos = 0;

/**
 * @brief Trova la cella sotto il puntatore.
 * @param mx Coordinata orizzontale del puntatore.
 * @param my Coordinata verticale del puntatore.
 * @param row Riga trovata.
 * @param col Colonna trovata.
 * @return true se il punto è su una cella, altrimenti false.
 */
bool cellAt(int mx, int my, int& row, int& col) const;
/**
 * @brief Restituisce la mandata di una cella.
 * @param row Riga della cella.
 * @param col Colonna della cella.
 * @return La mandata di una cella.
 */
MonitorSend* sendAt(int row, int col) const;
/**
 * @brief Restituisce l'altezza di una riga in pixel.
 * @return L'altezza di una riga in pixel.
 */
int rowH() const;

public:
/**
 * @brief Crea un oggetto RoutingMatrix.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
RoutingMatrix(int x, int y, int w, int h);
/**
 * @brief Imposta il modello del mixer da modificare.
 * @param m Modello del mixer.
 */
void setModel(MixerModel* m)
{
    m_model = m;
    redraw();
}
/**
 * @brief Imposta le righe da mostrare.
 *
 * Righe: indici globali delle strisce (ingressi, poi canali virtuali).
 * @param rows Indici globali delle strisce.
 */
void setRows(std::vector<size_t> rows)
{
    m_rows = std::move(rows);
    redraw();
}
/**
 * @brief Evidenzia la colonna di un monitor.
 * @param bus Indice del monitor.
 */
void setHighlight(int bus)
{
    m_highlight = bus;
    redraw();
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
/**
 * @brief Calcola l'altezza minima della matrice.
 *
 * Altezza minima perché tutte le righe abbiano almeno 18 px.
 * @param channels Numero di righe.
 * @return Altezza in pixel.
 */
static int minHeight(int channels)
{
    return kHeadH + channels * kMinRowH + 2;
}
};

/**
 * @brief Forma d'onda di una base (Fase 8): parte già suonata colorata, testina, zona di loop e punti di inizio/fine.
 *
 * Un clic sposta la riproduzione.
 */
class WaveformView : public Fl_Widget
{
private:
    std::vector<float> m_peaks;
    double m_duration = 0, m_position = 0, m_start = 0, m_end = 0, m_clicked = 0;
    bool m_loop = false;
    std::string m_message;

/**
 * @brief Converte un tempo nella coordinata orizzontale.
 * @param sec Tempo in secondi.
 * @return Coordinata in pixel.
 */
int xOf(double sec) const;

public:
/**
 * @brief Crea un oggetto WaveformView.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
WaveformView(int x, int y, int w, int h);
/**
 * @brief Imposta i picchi della forma d'onda.
 * @param peaks Picchi della forma d'onda, 0..1.
 */
void setPeaks(std::vector<float> peaks)
{
    m_peaks = std::move(peaks);
    redraw();
}
/**
 * @brief Imposta la durata della base.
 * @param sec Durata in secondi.
 */
void setDuration(double sec)
{
    m_duration = sec;
    redraw();
}
/**
 * @brief Imposta la posizione della testina.
 * @param sec Tempo in secondi.
 */
void setPosition(double sec);
/**
 * @brief Imposta i punti di inizio, fine e ripetizione.
 * @param startSec Punto di inizio in secondi.
 * @param endSec Punto di fine in secondi.
 * @param loop true per ripetere.
 */
void setRange(double startSec, double endSec, bool loop);
/**
 * @brief Imposta il messaggio mostrato al posto della forma d'onda.
 * @param text Testo da mostrare.
 */
void setMessage(const std::string& text)
{
    m_message = text;
    redraw();
}
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const WaveformView& o)
{
    m_peaks = o.m_peaks;
    m_duration = o.m_duration;
    m_position = o.m_position;
    m_start = o.m_start;
    m_end = o.m_end;
    m_clicked = o.m_clicked;
    m_loop = o.m_loop;
    m_message = o.m_message;
    redraw();
}
/**
 * @brief Restituisce la posizione dell'ultimo clic in secondi.
 * @return La posizione dell'ultimo clic in secondi.
 */
double clickedSeconds() const
{
    return m_clicked;
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

/**
 * @brief Linea del tempo di una registrazione: una corsia per traccia, righello, testina e zoom.
 *
 * A sinistra di ogni corsia: ON/OFF dell'ascolto, nome e volume (trascinamento, doppio clic = 0 dB);
 * nelle sovraincisioni anche una X per eliminare quella sola traccia.
 * Clic o trascinamento sul tempo = sposta la testina. Rotella = scorre le tracce, Ctrl+rotella =
 * zoom, Maiusc+rotella = scorre il tempo. Disegnata dal codice: dipende dal numero di tracce.
 */
class TakeTimeline : public Fl_Widget
{
public:
    /**
     * @brief Traccia mostrata in una corsia.
     */
    typedef struct Lane
    {
        std::string name;
        bool listen = true;
        float gainDb = 0.0f;
        double start = 0.0;   // inizio in secondi
        double length = 0.0;  // durata in secondi
        unsigned take = 0;    // oltre 0 = sovraincisione
        std::vector<float> peaks;
    } Lane;

private:
    enum class Drag { None, Seek, Gain, Remove };
    std::vector<Lane> m_lanes;
    double m_duration = 0.0, m_position = 0.0;
    double m_viewStart = 0.0, m_viewLength = 0.0;  // parte visibile; 0 = tutta
    double m_recordFrom = -1.0;                    // inizio della sovraincisione in corso, -1 = nessuna
    double m_dragSec = -1.0;                       // testina trascinata, -1 = nessuna
    size_t m_firstLane = 0;
    size_t m_dragLane = 0;
    Drag m_drag = Drag::None;
    std::string m_message;

/**
 * @brief Restituisce la larghezza della parte sinistra delle corsie.
 * @return Larghezza in pixel.
 */
int headWidth() const;
/**
 * @brief Restituisce l'altezza di una corsia.
 * @return Altezza in pixel.
 */
int laneHeight() const;
/**
 * @brief Restituisce il numero di corsie visibili.
 * @return Numero di corsie, almeno 1.
 */
size_t visibleLanes() const;
/**
 * @brief Restituisce la durata visibile.
 * @return Durata in secondi.
 */
double viewLength() const;
/**
 * @brief Converte un tempo nella coordinata orizzontale.
 * @param sec Tempo in secondi.
 * @return Coordinata in pixel, anche fuori dal widget.
 */
int xOf(double sec) const;
/**
 * @brief Converte una coordinata orizzontale nel tempo.
 * @param px Coordinata in pixel.
 * @return Tempo in secondi, entro la durata.
 */
double secAt(int px) const;
/**
 * @brief Cambia la parte visibile, entro la durata.
 * @param start Inizio in secondi.
 * @param length Durata visibile in secondi.
 */
void setView(double start, double length);
/**
 * @brief Disegna il righello dei tempi.
 */
void drawRuler();
/**
 * @brief Disegna una corsia.
 * @param i Indice della traccia.
 * @param top Coordinata superiore in pixel.
 */
void drawLane(size_t i, int top);
/**
 * @brief Imposta il volume della corsia trascinata dalla posizione del mouse.
 */
void dragGain();
/**
 * @brief Indica se il mouse è sulla X che elimina una corsia (solo sovraincisioni, non mentre si registra).
 * @param lane Indice della traccia.
 * @return true se il mouse è sulla X, altrimenti false.
 */
bool onRemoveMark(size_t lane) const;

public:
    std::function<void(double sec)> m_onSeek;
    std::function<void(size_t lane, bool on)> m_onListen;
    std::function<void(size_t lane, float gainDb, bool done)> m_onGain;  // done = mouse rilasciato
    std::function<void(size_t lane)> m_onRemove;  // X di una sovraincisione

/**
 * @brief Crea un oggetto TakeTimeline.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
TakeTimeline(int x, int y, int w, int h);
/**
 * @brief Imposta le tracce. Lo zoom resta se la durata non cambia.
 * @param lanes Tracce da mostrare.
 * @param duration Durata totale in secondi.
 */
void setLanes(std::vector<Lane> lanes, double duration);
/**
 * @brief Imposta la forma d'onda di una traccia.
 * @param lane Indice della traccia.
 * @param peaks Picchi, 0..1.
 */
void setPeaks(size_t lane, std::vector<float> peaks);
/**
 * @brief Imposta la testina; se esce dalla parte visibile la vista la segue.
 * @param sec Posizione in secondi.
 */
void setPosition(double sec);
/**
 * @brief Segna in rosso la sovraincisione in corso e blocca lo spostamento.
 * @param fromSec Inizio in secondi, -1 = nessuna.
 */
void setRecordFrom(double fromSec);
/**
 * @brief Imposta il testo mostrato quando non ci sono tracce.
 * @param text Testo da mostrare.
 */
void setMessage(const std::string& text);
/**
 * @brief Ingrandisce o riduce attorno alla testina.
 * @param factor Fattore sulla durata visibile: sotto 1 ingrandisce, 0 = mostra tutto.
 */
void zoom(double factor);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const TakeTimeline& o);
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

/**
 * @brief Ingressi da registrare nella sovraincisione: una casella per ingresso, rossa se scelta.
 *
 * Come i tasti REC/PLAY dello L-8. Disegnata dal codice: dipende dal numero di ingressi.
 */
class ArmBar : public Fl_Widget
{
private:
    std::vector<std::string> m_names;
    std::vector<bool> m_armed;

/**
 * @brief Calcola colonne e righe delle caselle.
 * @param cols Numero di colonne.
 * @param rows Numero di righe.
 */
void grid(int& cols, int& rows) const;

public:
    std::function<void(size_t input, bool on)> m_onToggle;

/**
 * @brief Crea un oggetto ArmBar.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
ArmBar(int x, int y, int w, int h);
/**
 * @brief Imposta gli ingressi; ridisegna solo se qualcosa è cambiato.
 * @param names Nomi degli ingressi.
 * @param armed Ingressi scelti.
 */
void setInputs(const std::vector<std::string>& names, const std::vector<bool>& armed);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const ArmBar& o)
{
    setInputs(o.m_names, o.m_armed);
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

// Schermate previste dalle specifiche (sezione 14).
enum class Screen {
    // I 4 monitor stanno nella schermata MIXER (tasti MASTER / MONITOR 1-4).
    Mixer, Stage, Spectrum, Equalizer, Effects, Tuner, BackingTrack, Score, Recording, SdCard,
    SongProfiles, Scenes, Setlist, Live, Remote, SecondScreen, Settings, Count
};

/**
 * @brief Posizione e misura della finestra all'ultima chiusura (config/finestra.json).
 */
typedef struct WindowGeometry
{
    int x = 0, y = 0, w = 0, h = 0;
    bool maximized = false;
} WindowGeometry;
/**
 * @brief Legge posizione e misura della finestra.
 * @param file Percorso del file.
 * @param g Posizione e misura della finestra.
 * @return true se i dati sono validi, altrimenti false.
 */
bool loadWindowGeometry(const std::filesystem::path& file, WindowGeometry& g);
/**
 * @brief Salva posizione e misura della finestra.
 * @param file Percorso del file.
 * @param g Posizione e misura della finestra.
 * @return true se il salvataggio riesce, altrimenti false.
 */
bool saveWindowGeometry(const std::filesystem::path& file, const WindowGeometry& g);

/**
 * @brief Restituisce il nome di una schermata.
 * @param s Schermata.
 * @return Il nome di una schermata.
 */
const char* screenName(Screen s);
/**
 * @brief Fase del piano di lavoro in cui la schermata diventa operativa.
 * @param s Schermata.
 * @return Numero della fase.
 */
int screenPhase(Screen s);
/**
 * @brief Restituisce la schermata con il nome indicato.
 * @param name Nome della schermata.
 * @return La schermata con il nome indicato.
 */
Screen screenFromName(const std::string& name);

/**
 * @brief Direttore d'orchestra: numero di battuta, movimento grande, gesto della bacchetta (schema a 1-6 movimenti) con il punto che si muove al tempo, tempo attuale e prossima indicazione.
 *
 * Usato nella schermata SPARTITO e nella finestra a schermo intero per i musicisti.
 */
class ConductorView : public Fl_Widget
{
private:
    FollowState m_st;

public:
    bool m_fullscreenOnDoubleClick = false;  // finestra per i musicisti: doppio clic = schermo intero

/**
 * @brief Crea un oggetto ConductorView.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
ConductorView(int x, int y, int w, int h);
/**
 * @brief Imposta lo stato da mostrare.
 * @param s Stato dell'inseguitore.
 */
void setState(const FollowState& s);
/**
 * @brief Restituisce lo stato mostrato.
 * @return Lo stato mostrato.
 */
const FollowState& state() const
{
    return m_st;
}
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const ConductorView& o)
{
    m_st = o.m_st;
    redraw();
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
/**
 * @brief Punti di battuta (ictus) del gesto per n movimenti, in -1..1 (y in basso).
 * @param beats Numero di movimenti della battuta.
 * @return Coordinate dei punti di battuta.
 */
static std::vector<std::pair<double, double>> pattern(int beats);
/**
 * @brief Posizione della punta della bacchetta: movimento 1..n e fase 0..1.
 * @param beats Numero di movimenti della battuta.
 * @param beat Movimento attuale, da 1.
 * @param phase Fase del movimento, 0..1.
 * @return Coordinate della punta.
 */
static std::pair<double, double> baton(int beats, int beat, double phase);
};

/**
 * @brief Accordatore: nota grande, lancetta -50..+50 cent con zona intonata, frequenza letta e di riferimento, corde dello strumento (quella di riferimento evidenziata).
 */
class TunerView : public Fl_Widget
{
private:
    TunerState m_st;
    TunerSettings m_set;

public:
/**
 * @brief Crea un oggetto TunerView.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
TunerView(int x, int y, int w, int h);
/**
 * @brief Imposta lettura e impostazioni da mostrare.
 * @param s Lettura dell'accordatore.
 * @param settings Impostazioni da usare.
 */
void setState(const TunerState& s, const TunerSettings& settings);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const TunerView& o)
{
    m_st = o.m_st;
    m_set = o.m_set;
    redraw();
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
};

/**
 * @brief Spartito a "rullo": battute con numero, note delle parti (quelle seguite in arancio) e cursore della posizione.
 *
 * Clic = m_onLocate(posizione in quarti dell'inizio della battuta cliccata).
 */
class ScoreRollView : public Fl_Widget
{
private:
    std::shared_ptr<const Score> m_score;
    uint64_t m_mask = 0;
    double m_pos = 0;
    bool m_following = false;
    int m_lo = 60, m_hi = 84;  // estensione delle note mostrate

/**
 * @brief Converte una coordinata orizzontale nella posizione dello spartito.
 * @param px Coordinata orizzontale in pixel.
 * @return Posizione in quarti.
 */
double posAt(int px) const;

public:
    std::function<void(double)> m_onLocate;

/**
 * @brief Crea un oggetto ScoreRollView.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
ScoreRollView(int x, int y, int w, int h);
/**
 * @brief Imposta lo spartito e le parti seguite.
 * @param score Spartito da usare.
 * @param partMask Parti seguite, un bit per parte; 0 per tutte.
 */
void setScore(std::shared_ptr<const Score> score, uint64_t partMask);
/**
 * @brief Imposta la posizione del cursore.
 * @param pos Posizione nello spartito, in quarti.
 * @param following true se l'inseguitore è in movimento.
 */
void setPosition(double pos, bool following);
/**
 * @brief Riprende lo stato da un altro widget dello stesso tipo.
 * @param o Oggetto da cui copiare lo stato.
 */
void adoptState(const ScoreRollView& o)
{
    m_score = o.m_score;
    m_mask = o.m_mask;
    m_pos = o.m_pos;
    m_following = o.m_following;
    m_lo = o.m_lo;
    m_hi = o.m_hi;
    redraw();
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
};

// ---------------------------------------------------------------------------
// Secondo monitor (SecondScreen.cpp)
// ---------------------------------------------------------------------------
/**
 * @brief Spettrogramma disegnato dalla CPU.
 *
 * Spettrogramma disegnato dalla CPU: la riga più recente in alto, una riga per ogni nuovo spettro.
 * Versione GPU (OpenGL) in SecondScreen.cpp.
 */
class SpectrogramView : public Fl_Widget
{
private:
    std::vector<unsigned char> m_rgb;  // plotW x plotH, anello di righe
    int m_cols = 0, m_rows = 0, m_head = 0, m_filled = 0;
    std::vector<float> m_row;

/**
 * @brief Restituisce la larghezza del grafico.
 * @return La larghezza del grafico.
 */
int plotW() const
{
    return std::max(1, w() - 4);
}
/**
 * @brief Restituisce l'altezza del grafico.
 * @return L'altezza del grafico.
 */
int plotH() const
{
    return std::max(1, h() - 18);
}

public:
/**
 * @brief Crea un oggetto SpectrogramView.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
SpectrogramView(int x, int y, int w, int h);
/**
 * @brief Aggiunge una riga con un nuovo spettro.
 * @param f Spettro da mostrare.
 */
void addFrame(const SpectrumFrame& f);
/**
 * @brief Cancella lo spettrogramma.
 */
void clear();
/**
 * @brief Disegna il contenuto.
 */
void draw() override;
/**
 * @brief Cambia posizione e misura.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
void resize(int x, int y, int w, int h) override;
};

/**
 * @brief Stato del concerto mostrato in alto sul secondo monitor.
 */
typedef struct SecondScreenStatus
{
    std::string song, next, scene, player, click, rec;
    bool recording = false;
    bool engineRunning = false;
} SecondScreenStatus;

class AnalyzerPanel;  // spettro + spettrogramma (CPU o GPU)
class SecondStatusView;

/**
 * @brief Finestra fissa sul secondo schermo, parallela alla finestra principale: stato del concerto con orologio, meter di Master, monitor e ingressi, spettro e spettrogramma del Master.
 *
 * Il contenuto non dipende dalla scheda aperta nella finestra principale. Doppio clic = schermo
 * intero sì/no.
 */
class SecondScreenWindow : public Fl_Double_Window
{
private:
    SecondScreenSettings m_settings;
    SecondStatusView* m_status = nullptr;
    LevelMeterBank* m_busMeters = nullptr;  // MASTER L/R + monitor 1-4 L/R
    LevelMeterBank* m_inMeters = nullptr;
    AnalyzerPanel* m_analyzer = nullptr;
    std::vector<std::string> m_inNames;
    std::array<std::string, kMonitorBuses> m_monNames{};

/**
 * @brief Dispone i pannelli nella finestra.
 */
void layout();

public:
/**
 * @brief Crea un oggetto SecondScreenWindow.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param s Impostazioni del secondo schermo.
 */
SecondScreenWindow(int x, int y, int w, int h, const SecondScreenSettings& s);
/**
 * @brief Libera le risorse dell'oggetto.
 */
~SecondScreenWindow() override;

/**
 * @brief Imposta i nomi di ingressi e monitor.
 * @param inputs Nomi degli ingressi.
 * @param monitors Nomi dei monitor.
 */
void setChannels(const std::vector<std::string>& inputs, const std::array<std::string, kMonitorBuses>& monitors);
/**
 * @brief Aggiorna il meter di un lato del Master.
 * @param side Lato: 0 sinistro, 1 destro.
 * @param peak Livello di picco lineare.
 * @param rms Livello efficace lineare.
 * @param clip true se il segnale ha saturato.
 * @param dt Secondi dall'ultimo aggiornamento.
 */
void meterMaster(unsigned side, float peak, float rms, bool clip, float dt);
/**
 * @brief Aggiorna il meter di un lato di un monitor.
 * @param bus Indice del monitor.
 * @param side Lato: 0 sinistro, 1 destro.
 * @param peak Livello di picco lineare.
 * @param rms Livello efficace lineare.
 * @param clip true se il segnale ha saturato.
 * @param dt Secondi dall'ultimo aggiornamento.
 */
void meterMonitor(unsigned bus, unsigned side, float peak, float rms, bool clip, float dt);
/**
 * @brief Aggiorna il meter di un ingresso.
 * @param ch Indice del canale.
 * @param peak Livello di picco lineare.
 * @param rms Livello efficace lineare.
 * @param clip true se il segnale ha saturato.
 * @param dt Secondi dall'ultimo aggiornamento.
 */
void meterInput(unsigned ch, float peak, float rms, bool clip, float dt);
/**
 * @brief Mostra un nuovo spettro del Master.
 * @param f Spettro da mostrare.
 */
void setSpectrum(const SpectrumFrame& f);  // nuovo spettro del Master
/**
 * @brief Aggiorna lo stato del concerto.
 * @param s Stato del concerto.
 */
void setStatus(const SecondScreenStatus& s);
/**
 * @brief Ridisegna i pannelli. Chiamata dal timer.
 */
void refresh();  // ridisegno dei pannelli (timer)
/**
 * @brief Indica se la finestra usa lo spettro del Master.
 * @return true se la finestra usa lo spettro del Master, altrimenti false.
 */
bool wantsSpectrum() const
{
    return m_settings.spectrum || m_settings.spectrogram;
}
/**
 * @brief Indica se i pannelli sono disegnati dalla GPU.
 *
 * Pannelli degli analizzatori disegnati dalla GPU (OpenGL).
 * @return true se i pannelli sono disegnati dalla GPU, altrimenti false.
 */
bool gpuActive() const;
/**
 * @brief Restituisce la scheda video e la versione di OpenGL.
 *
 * Scheda video e versione OpenGL (vuoto finché non c'è stato un disegno).
 * @return La scheda video e la versione di OpenGL.
 */
std::string gpuInfo() const;
/**
 * @brief Indica se il programma è stato compilato con il supporto OpenGL.
 *
 * Il programma è stato compilato con il supporto OpenGL.
 * @return true se il programma è stato compilato con il supporto OpenGL, altrimenti false.
 */
static bool gpuCompiled();
/**
 * @brief Indica se OpenGL è utilizzabile su questo computer.
 *
 * OpenGL utilizzabile su questo computer (finestra a doppio buffer RGB).
 * @return true se OpenGL è utilizzabile su questo computer, altrimenti false.
 */
static bool gpuAvailable();
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
/**
 * @brief Cambia posizione e misura.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
void resize(int x, int y, int w, int h) override;
};

/**
 * @brief Finestra principale dell'applicazione.
 */
class MainWindow : public Fl_Double_Window
{
private:
    // Etichette che dipendono dalla misura (non vanno riprese dalla vecchia schermata).
    std::vector<const Fl_Widget*> m_sizeLabels;
    int m_builtW = 0, m_builtH = 0;  // misura dell'area delle schermate costruite
    bool m_rebuilding = false;       // ricostruzione: niente effetti da primo avvio
    WindowGeometry m_normalGeom;     // ultima posizione non ingrandita

    AppConfig& m_cfg;
    const AppPaths& m_paths;
    AudioEngine& m_engine;
    NavBar* m_groupBar = nullptr;     // gruppi di schermate
    NavBar* m_pageBar = nullptr;      // schermate del gruppo scelto
    Fl_Wizard* m_pages = nullptr;     // contiene le schermate, una visibile alla volta
    size_t m_group = 0;               // gruppo scelto
    std::vector<Screen> m_groupPage;  // ultima schermata aperta di ogni gruppo
    Fl_Box* m_status = nullptr;
    std::string m_statusText;
    std::chrono::steady_clock::time_point m_statusHoldUntil{};
    std::array<Fl_Group*, static_cast<size_t>(Screen::Count)> m_screens{};

    // Schermata SETTINGS (Fase 2)
    Fl_Choice* m_api = nullptr;
    Fl_Choice* m_inDev = nullptr;
    Fl_Choice* m_model = nullptr;  // modello del mixer (audio.mixerModel)
    std::vector<std::string> m_modelIds;
    Fl_Window* m_modelWin = nullptr;  // elenco dei modelli conosciuti
    Fl_Choice* m_outDev = nullptr;
    Fl_Choice* m_rate = nullptr;
    Fl_Choice* m_buffer = nullptr;
    Fl_Check_Button* m_demo = nullptr;
    Fl_Choice* m_toneOut = nullptr;
    Fl_Light_Button* m_toneBtn = nullptr;
    Fl_Choice* m_latOut = nullptr;
    Fl_Choice* m_latIn = nullptr;
    Fl_Button* m_latBtn = nullptr;
    Fl_Box* m_latResult = nullptr;
    Fl_Box* m_engineInfo = nullptr;
    LevelMeterBank* m_inMeters = nullptr;
    LevelMeterBank* m_outMeters = nullptr;
    std::vector<std::string> m_apiNames;
    std::vector<unsigned> m_rates, m_buffers;  // voci dei menu (standard + valore della configurazione)
    std::vector<std::string> m_inNames, m_outNames;
    std::string m_engineInfoText, m_latText;
    unsigned m_meterIn = 0, m_meterOut = 0;
    const MixerProfile* m_meterMixer = nullptr;  // modello collegato (nullptr = generico)
    std::string m_meterDevice;

    // Schermata MIXER (Fase 3)
    MixerModel m_mixer;
    std::string m_savedMixerJson;      // stato del mixer salvato (mixer.json)
    bool m_mixerBaselineSet = false;   // m_savedMixerJson valido (canali pronti)
    std::string m_autosavedMixerJson;  // ultimo contenuto di mixer.autosave.json
    bool m_settingsDecided = false;    // scelta Salva / Non salvare già fatta
    double m_mixerAutosaveSec = 0.0;   // tempo dall'ultimo controllo dell'autosalvataggio
    std::string m_pendingMixerJson;    // stato salvato da applicare ai canali
    Fl_Scroll* m_mixerArea = nullptr;  // contiene le strisce (ricostruite)
    /**
     * @brief Controlli di una striscia del mixer.
     */
    typedef struct StripUi
    {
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
    } StripUi;
    std::vector<StripUi> m_strips;
    // STAGE
    Fl_Hold_Browser* m_stList = nullptr;
    StageMap* m_stMap = nullptr;
    std::vector<size_t> m_stRows;  // riga della lista -> striscia
    std::vector<SourceIconButton*> m_stIcons;
    std::vector<float> m_stLevel;  // livello per striscia (dB, con decadimento)
    /**
     * @brief Lettura di un meter.
     */
    typedef struct MeterValue
    {
        float peak = 0, rms = 0;
        bool clip = false;
    } MeterValue;
    std::vector<MeterValue> m_stMeter;  // ultima lettura per striscia (mini mixer)
    Fl_Window* m_stPop = nullptr;
    size_t m_stPopG = 0;
    Fl_Box* m_stPopTitle = nullptr;
    std::string m_stPopTitleText, m_stPopDbText;
    L8Fader* m_stPopFader = nullptr;
    LevelMeterBank* m_stPopMeter = nullptr;
    PanKnob* m_stPopPan = nullptr;
    LitButton* m_stPopMute = nullptr;
    LitButton* m_stPopSolo = nullptr;
    Fl_Box* m_stPopDb = nullptr;
    /**
     * @brief Finestra e indice passati alle callback FLTK.
     */
    typedef struct StripCtx
    {
        MainWindow* win;
        size_t index;
    } StripCtx;
    std::vector<std::unique_ptr<StripCtx>> m_stripCtx;
    L8Fader* m_masterFader = nullptr;
    LitButton* m_masterMute = nullptr;
    LevelMeterBank* m_masterMeter = nullptr;
    Fl_Choice* m_masterOutL = nullptr;
    Fl_Choice* m_masterOutR = nullptr;
    Fl_Box* m_masterDb = nullptr;
    std::string m_masterDbText;
    Fl_Box* m_mixerNote = nullptr;
    std::string m_mixerNoteText;

    // Schermata SPECTRUM (Fase 4)
    Fl_Group* m_specArea = nullptr;
    Fl_Choice* m_fftSize = nullptr;
    Fl_Choice* m_fftAvg = nullptr;
    Fl_Choice* m_fftHold = nullptr;
    Fl_Choice* m_specView = nullptr;
    /**
     * @brief Controlli di un pannello dello spettro.
     */
    typedef struct SpecUi
    {
        SpectrumView* view = nullptr;
        LitButton* on = nullptr;
        LitButton* freeze = nullptr;
        LitButton* hold = nullptr;
    } SpecUi;
    /**
     * @brief Stato di un pannello dello spettro.
     */
    typedef struct SpecState
    {
        bool on = true;
        bool freeze = false;
        bool hold = true;
    } SpecState;
    std::vector<SpecUi> m_specUi;
    std::vector<unsigned> m_specIndex;   // canale mostrato da ogni pannello
    std::vector<SpecState> m_specState;  // per canale, conservato fra le ricostruzioni
    std::vector<std::unique_ptr<StripCtx>> m_specCtx;
    SpectrumFrame m_specFrame;

    // Monitor 1-4 (Fase 5), dentro la schermata MIXER
    LitButton* m_masterSelBtn = nullptr;
    Fl_Group* m_masterPane = nullptr;  // strisce del Master + pannello MASTER
    Fl_Group* m_monPane = nullptr;     // strisce delle mandate o matrice + pannello del bus
    Fl_Box* m_mixHint = nullptr;
    Fl_Button* m_mixEqBtn = nullptr;  // EQ del monitor scelto (spento in vista MASTER)
    unsigned m_monSel = 0;
    std::array<LitButton*, kMonitorBuses> m_monSelBtn{};
    LitButton* m_matrixBtn = nullptr;
    Fl_Scroll* m_monArea = nullptr;
    RoutingMatrix* m_matrix = nullptr;
    /**
     * @brief Controlli di una mandata monitor.
     */
    typedef struct MonStripUi
    {
        PanKnob* pan = nullptr;
        LitButton* mute = nullptr;
        LitButton* solo = nullptr;
        L8Fader* fader = nullptr;
        LevelMeterBank* meter = nullptr;
        Fl_Box* db = nullptr;
        std::string dbText;
        size_t global = 0;
    } MonStripUi;
    std::vector<MonStripUi> m_monStrips;
    std::vector<std::unique_ptr<StripCtx>> m_monCtx;
    Fl_Input* m_monName = nullptr;
    Fl_Choice* m_monOutL = nullptr;
    Fl_Choice* m_monOutR = nullptr;
    LitButton* m_monMono = nullptr;
    LitButton* m_monMute = nullptr;
    L8Fader* m_monFader = nullptr;
    LevelMeterBank* m_monMeter = nullptr;
    Fl_Box* m_monDb = nullptr;
    std::string m_monDbText;
    Fl_Box* m_monWarn = nullptr;
    Fl_Button* m_monReturnBtn = nullptr;
    std::string m_monReturnText;
    std::string m_monWarnText;
    Fl_Choice* m_monPreset = nullptr;
    std::vector<std::string> m_monPresetFiles;

    // Schermata EQUALIZER (Fase 5; anti-Larsen nella Fase 6)
    unsigned m_eqSel = 0;
    std::array<LitButton*, kMonitorBuses> m_eqSelBtn{};
    EqGraph* m_eqGraph = nullptr;
    LitButton* m_eqBypass = nullptr;
    /**
     * @brief Controlli di una banda dell'equalizzatore.
     */
    typedef struct EqRowUi
    {
        LitButton* on = nullptr;
        Fl_Value_Input* freq = nullptr;
        Fl_Value_Input* gain = nullptr;
        Fl_Value_Input* q = nullptr;
    } EqRowUi;
    std::array<EqRowUi, kEqBands> m_eqRows{};
    std::vector<std::unique_ptr<StripCtx>> m_eqCtx;

    // Anti-Larsen (Fase 6): un rilevatore e una modalità automatica per uscita.
    std::array<FeedbackDetector, kMonitorBuses> m_fbDetect{};
    std::array<FeedbackAutoNotcher, kMonitorBuses> m_fbAuto{};
    std::array<uint64_t, kMonitorBuses> m_fbSerial{};
    std::array<std::vector<FeedbackCandidate>, kMonitorBuses> m_fbSuspects{};
    std::array<float, kMonitorBuses> m_fbAnnounced{};  // ultima frequenza segnalata in barra di stato
    // Anche gli ingressi fisici vengono analizzati: il Larsen nasce sul
    // microfono e spesso arriva alla cassa dal mixer senza passare dal PC
    // (MASTER e MIX A/B/C), dove nessun filtro del programma può agire.
    std::array<FeedbackDetector, kMonitorSourceBase> m_fbInDetect{};
    std::array<uint64_t, kMonitorSourceBase> m_fbInSerial{};
    std::array<std::vector<FeedbackCandidate>, kMonitorSourceBase> m_fbInSuspects{};
    std::array<float, kMonitorSourceBase> m_fbInAnnounced{};
    // Sospetti mostrati per ogni uscita: i suoi più quelli degli ingressi che le arrivano.
    std::array<std::vector<FeedbackCandidate>, kMonitorBuses> m_fbBusView{};
    /**
     * @brief Larsen su un ingresso che non raggiunge nessuna uscita del programma.
     */
    typedef struct OutsideLarsen
    {
        unsigned channel = 0;
        float hz = 0;
    } OutsideLarsen;
    std::vector<OutsideLarsen> m_fbOutside;
    std::chrono::steady_clock::time_point m_fbStart = std::chrono::steady_clock::now();
    Fl_Choice* m_alMode = nullptr;
    Fl_Choice* m_alSens = nullptr;
    Fl_Choice* m_alMaxFilters = nullptr;
    Fl_Choice* m_alMaxCut = nullptr;
    Fl_Box* m_alInfo = nullptr;
    std::string m_alInfoText;
    std::string m_alInfoTip;
    static constexpr unsigned kSuspectButtons = 4;
    std::array<Fl_Button*, kSuspectButtons> m_alApply{};
    std::array<std::string, kSuspectButtons> m_alApplyText{};
    std::array<float, kSuspectButtons> m_alApplyHz{};
    std::array<bool, kSuspectButtons> m_alFits{};

    // Schermata EFFECTS
    unsigned m_fxSel = kNoFxSel;               // ingresso fisico scelto
    static constexpr unsigned kNoFxSel = ~0u;  // non ancora scelto: primo con effetti o primo strumento
    Fl_Choice* m_fxChannel = nullptr;
    LitButton* m_fxOn = nullptr;
    Fl_Choice* m_fxPreset = nullptr;
    std::vector<FxUserPreset> m_fxUserPresets;  // preset dell'utente (dopo quelli pronti)
    std::string m_fxPresetNote;                 // preset applicato e sua descrizione (riga sotto)
    Fl_Box* m_fxInfo = nullptr;
    std::string m_fxInfoText;
    FxKnob* m_fxInput = nullptr;
    FxKnob* m_fxOutput = nullptr;
    LevelMeterBank* m_fxMeter = nullptr;
    Fl_Box* m_fxGr = nullptr;
    std::string m_fxGrText;
    float m_fxGrShown = 0;
    /**
     * @brief Controlli di un modulo della catena di effetti.
     */
    typedef struct FxModuleUi
    {
        LitButton* on = nullptr;
        Fl_Choice* type = nullptr;  // modello del corpo / tipo di drive
        std::vector<FxKnob*> knobs;
    } FxModuleUi;
    enum FxModule { kFxComp, kFxBody, kFxDrive, kFxTone, kFxChorus, kFxDelay, kFxReverb, kFxModules };
    std::array<FxModuleUi, kFxModules> m_fxUi{};
    bool m_fxRefreshing = false;

    // Schermata RECORDING (Fase 7)
    std::filesystem::path m_recRoot;  // cartella delle sessioni
    bool m_recording = false;
    SessionInfo m_recInfo;
    std::filesystem::path m_recSessionDir;
    LitButton* m_recBtn = nullptr;
    LitButton* m_recPause = nullptr;
    Fl_Button* m_recStop = nullptr;
    Fl_Box* m_recTime = nullptr;
    std::string m_recTimeText;
    Fl_Input* m_recName = nullptr;
    Fl_Box* m_recFolder = nullptr;
    std::string m_recFolderText;
    Fl_Button* m_recFolderBtn = nullptr;
    Fl_Choice* m_recFormat = nullptr;
    Fl_Check_Button* m_recInputs = nullptr;
    Fl_Check_Button* m_recMaster = nullptr;
    Fl_Check_Button* m_recMonitors = nullptr;
    Fl_Check_Button* m_recBacking = nullptr;
    Fl_Check_Button* m_recClick = nullptr;
    Fl_Box* m_recInfoBox = nullptr;
    std::string m_recInfoText;
    LevelMeterBank* m_recMeters = nullptr;
    unsigned m_recMeterIn = 0;
    std::chrono::steady_clock::time_point m_recSpaceAt{};

    // Riascolto e sovraincisione (RECORDING, colonna destra)
    std::filesystem::path m_takeDir;  // sessione aperta; vuoto = nessuna
    bool m_takePending = false;       // ancora in "Da salvare"
    SessionInfo m_takeInfo;
    bool m_overdubbing = false;
    int64_t m_odStart = 0;           // inizio della sovraincisione, in campioni
    std::vector<bool> m_odArmed;     // ingressi scelti
    double m_measuredLatMs = -1.0;   // dalla misura in SETTINGS, -1 = non fatta
    std::thread m_takeWaveThread;
    std::atomic<bool> m_takeWaveCancel{false};
    std::mutex m_takeWaveMutex;
    std::vector<std::pair<std::string, std::vector<float>>> m_takeWaveReady;  // file calcolati dal thread
    std::map<std::string, std::vector<float>> m_takePeaks;                    // forme d'onda per file (GUI)
    TakeTimeline* m_rvLine = nullptr;
    ArmBar* m_rvArm = nullptr;
    LitButton* m_rvPlay = nullptr;
    LitButton* m_rvOverdub = nullptr;
    Fl_Button* m_rvStart = nullptr;
    Fl_Button* m_rvSave = nullptr;
    Fl_Button* m_rvDiscard = nullptr;
    Fl_Button* m_rvUndo = nullptr;
    Fl_Button* m_rvOpen = nullptr;
    Fl_Button* m_rvClose = nullptr;
    Fl_Box* m_rvTime = nullptr;
    std::string m_rvTimeText;
    Fl_Box* m_rvInfo = nullptr;
    std::string m_rvInfoText;
    Fl_Choice* m_rvOut = nullptr;
    Fl_Value_Input* m_rvLevel = nullptr;
    Fl_Value_Input* m_rvLatency = nullptr;
    // Metronomo di RECORDING. All'avvio è sempre spento: non deve partire da solo dal vivo.
    bool m_metroOn = false;
    bool m_metroRec = false;     // registrazione nuova in corso partita con il metronomo
    double m_metroFirst = 0.0;   // primo battito nella linea del tempo, in secondi
    std::vector<double> m_metroTaps;
    LitButton* m_rvMetro = nullptr;
    Fl_Value_Input* m_rvBpm = nullptr;
    Fl_Button* m_rvTap = nullptr;
    Fl_Button* m_rvMetroMenu = nullptr;

    /**
     * @brief Controlli e stato di un lettore di basi.
     *
     * Schermata BACKING TRACK (Fase 8): 0 = base stereo, 1 = multitraccia.
     */
    typedef struct PlayerUi
    {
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
        std::vector<float> wavePeaks;  // scritto dal thread, letto dopo waveDone
        std::string waveError;
    } PlayerUi;
    std::array<PlayerUi, 2> m_bt{};
    std::string m_btLastDir;
    std::vector<std::unique_ptr<StripCtx>> m_btCtx;
    std::array<std::string, kVirtualChannels> m_btAutoName{};  // nomi dati dai file caricati
    LitButton* m_ckOn = nullptr;
    Fl_Value_Input* m_ckBpm = nullptr;
    Fl_Choice* m_ckMeter = nullptr;
    LitButton* m_ckAccent = nullptr;
    LitButton* m_ckFollow = nullptr;
    Fl_Value_Input* m_ckLevel = nullptr;
    Fl_Value_Input* m_ckOffset = nullptr;
    std::array<Fl_Box*, 12> m_ckBeat{};
    int m_ckShownBeat = -2;
    std::vector<double> m_ckTaps;
    LevelMeterBank* m_btMeters = nullptr;
    uint64_t m_recFreeBytes = 0;
    bool m_recFreeKnown = false;

    // Schermate SONG PROFILES, SCENES, SETLIST (Fase 9)
    std::unique_ptr<ProfileStore> m_profiles;
    std::unique_ptr<SetlistStore> m_setlists;
    SongProfile m_cur;  // profilo aperto (stato all'ultimo salvataggio o richiamo)
    bool m_haveProfile = false;
    std::string m_savedJson;  // per riconoscere le modifiche
    bool m_dirty = false;
    std::chrono::steady_clock::time_point m_dirtySince{}, m_lastDirtyCheck{}, m_switchedAt{};
    bool m_startupDone = false;
    float m_rampSec = 0.01f;  // durata delle rampe della prossima pubblicazione
    Setlist m_setlist;
    bool m_setlistDirty = false;
    int m_songIdx = -1;
    /**
     * @brief Brano precaricato nello slot non attivo.
     */
    typedef struct Preload
    {
        std::string name;  // profilo precaricato nello slot non attivo
        PlayerSetup backing, multitrack;
        bool ready = false;
        std::string error;
    } Preload;
    Preload m_preload;
    Fl_Hold_Browser* m_pfList = nullptr;
    Fl_Box* m_pfInfo = nullptr;
    std::string m_pfInfoText;
    Fl_Box* m_pfTitle = nullptr;
    std::string m_pfTitleText;
    LitButton* m_pfLock = nullptr;
    Fl_Choice* m_pfTrans = nullptr;
    Fl_Check_Button* m_pfAutoPlay = nullptr;
    Fl_Check_Button* m_pfAutosave = nullptr;
    Fl_Value_Input* m_pfAutosaveSec = nullptr;
    Fl_Hold_Browser* m_scList = nullptr;
    Fl_Box* m_scTitle = nullptr;
    std::string m_scTitleText;
    static constexpr unsigned kSceneButtons = 8;
    std::array<LitButton*, kSceneButtons> m_scBig{};
    std::array<std::string, kSceneButtons> m_scBigText{};
    Fl_Hold_Browser* m_slFiles = nullptr;
    Fl_Hold_Browser* m_slSongs = nullptr;
    Fl_Choice* m_slAdd = nullptr;
    std::vector<std::string> m_slAddNames;
    Fl_Box* m_slTitle = nullptr;
    std::string m_slTitleText;
    Fl_Box* m_slNow = nullptr;
    std::string m_slNowText;
    Fl_Box* m_slNext = nullptr;
    std::string m_slNextText;

    // Schermata LIVE (Fase 10)
    enum LiveAction { kPrevSong, kNextSong, kLoad, kPlay, kStop, kRestart, kPrevScene, kNextScene };
    Fl_Box* m_lvSong = nullptr;
    Fl_Box* m_lvNext = nullptr;
    Fl_Box* m_lvScene = nullptr;
    Fl_Box* m_lvPlayer = nullptr;
    Fl_Box* m_lvClick = nullptr;
    Fl_Box* m_lvRec = nullptr;
    Fl_Box* m_lvOuts = nullptr;
    LitButton* m_lvPlay = nullptr;
    std::array<std::string, 7> m_lvText{};
    LevelMeterBank* m_lvMeters = nullptr;

    // Aggiornamenti (un lavoro alla volta in un thread: verifica o git pull)
    BuildInfo m_build;
    std::thread m_updThread;
    std::atomic<bool> m_updDone{false};
    enum class UpdJob { None, Check, QuietCheck, Install } m_updJob = UpdJob::None;
    std::atomic<int> m_updPhase{0};  // Install: 0 download, 1 compilazione
    int m_updPhaseShown = -1;
    bool m_updAutomatic = false;  // Install partito da solo all'avvio
    bool m_updBuilt = false;      // c'è un programma nuovo compilato: riavvio da fare
    bool m_restartRequested = false;
    std::string m_updLog;  // uscita di git e cmake (config/aggiornamento.log)
    Fl_Check_Button* m_updAutoInstall = nullptr;
    UpdateInfo m_updInfo;  // scritto dal thread, letto dopo m_updDone
    bool m_updHaveInfo = false;
    bool m_updPullOk = false;
    std::string m_updPullText;
    std::string m_updStatusText;
    std::chrono::steady_clock::time_point m_startedAt = std::chrono::steady_clock::now();
    bool m_updStartupDone = false;
    Fl_Box* m_updBuild = nullptr;
    std::string m_updBuildText;
    Fl_Box* m_updResult = nullptr;
    std::string m_updResultText;
    Fl_Button* m_updCheck = nullptr;
    Fl_Button* m_updPull = nullptr;
    Fl_Button* m_updOpen = nullptr;
    Fl_Check_Button* m_updAuto = nullptr;

    // Avviso di dispositivo perso
    Fl_Window* m_lostWin = nullptr;
    Fl_Box* m_lostTitle = nullptr;
    Fl_Box* m_lostText = nullptr;
    std::string m_lostTitleText, m_lostBodyText;
    uint64_t m_seenLosses = 0;
    bool m_lostWaiting = false;     // perso e non ancora riconnesso
    bool m_lostRecStopped = false;  // registrazione fermata dalla perdita
    std::chrono::steady_clock::time_point m_lostHideAt{};

    // Controllo remoto (REMOTE)
    // SPARTITO
    std::shared_ptr<const Score> m_score;
    ScoreSetup m_scoreSetup;
    std::string m_scFileText, m_scInfoText, m_scLevelText;
    Fl_Box* m_scFile = nullptr;
    Fl_Box* m_scInfo = nullptr;
    Fl_Box* m_scLevel = nullptr;
    Fl_Choice* m_scPart = nullptr;
    Fl_Choice* m_scInput = nullptr;
    Fl_Choice* m_scMode = nullptr;
    Fl_Value_Input* m_scGate = nullptr;
    Fl_Value_Input* m_scStop = nullptr;
    Fl_Value_Input* m_scOffset = nullptr;
    Fl_Value_Input* m_scTempo = nullptr;  // BPM fissi (tempo fisso)
    Fl_Value_Input* m_scTol = nullptr;    // tolleranza sulle note (semitoni)
    Fl_Input* m_scGoto = nullptr;
    Fl_Button* m_scStart = nullptr;
    ConductorView* m_scConductor = nullptr;
    ScoreRollView* m_scRoll = nullptr;
    Fl_Double_Window* m_condWin = nullptr;
    ConductorView* m_condWinView = nullptr;
    uint64_t m_scLastSerial = 0;

    // ACCORDATORE
    TunerSettings m_tunerSettings;
    Fl_Choice* m_tuInput = nullptr;
    Fl_Choice* m_tuInstrument = nullptr;
    Fl_Choice* m_tuString = nullptr;
    Fl_Choice* m_tuNotation = nullptr;
    Fl_Choice* m_tuTranspose = nullptr;
    Fl_Value_Input* m_tuRef = nullptr;
    Fl_Value_Input* m_tuTol = nullptr;
    Fl_Value_Input* m_tuGate = nullptr;
    Fl_Box* m_tuLevel = nullptr;
    std::string m_tuLevelText;
    TunerView* m_tuView = nullptr;
    uint64_t m_tuSerial = 0;

    // SCHEDA SD
    SdCardContent m_sdContent;
    std::vector<std::filesystem::path> m_sdCards;        // schede L-8 trovate
    std::vector<std::filesystem::path> m_sdSourcePaths;  // voci del menu Sorgente
    std::filesystem::path m_sdRoot;                      // cartella letta ora
    std::filesystem::path m_sdCustom;                    // cartella scelta a mano
    int m_sdProject = -1;
    std::vector<int> m_sdSel;  // tracce selezionate (indici dei file)
    SdCopyJob m_sdCopy;
    bool m_sdCopyWasRunning = false;
    bool m_sdCopyToCopies = false;
    double m_sdLastCardCheck = -1e9;
    std::array<int, 6> m_sdProjCols{};
    std::array<int, 7> m_sdFileCols{};
    Fl_Choice* m_sdSource = nullptr;
    Fl_Hold_Browser* m_sdProjects = nullptr;
    Fl_Multi_Browser* m_sdFiles = nullptr;
    Fl_Box* m_sdInfo = nullptr;
    Fl_Box* m_sdDetail = nullptr;
    Fl_Progress* m_sdProgress = nullptr;
    Fl_Button* m_sdCopyBtn = nullptr;
    Fl_Button* m_sdCopyAllBtn = nullptr;
    Fl_Button* m_sdCancelBtn = nullptr;
    Fl_Button* m_sdMasterBtn = nullptr;
    Fl_Button* m_sdMultiBtn = nullptr;
    std::string m_sdInfoText, m_sdDetailText, m_sdProgressText;

    // SCHERMO 2
    SecondScreenWindow* m_ssWin = nullptr;
    Fl_Light_Button* m_ssOpen = nullptr;
    Fl_Choice* m_ssScreen = nullptr;
    std::vector<std::string> m_ssScreenItems;  // voci già nel menu
    Fl_Check_Button* m_ssFull = nullptr;
    Fl_Check_Button* m_ssStatus = nullptr;
    Fl_Check_Button* m_ssMeters = nullptr;
    Fl_Check_Button* m_ssSpectrum = nullptr;
    Fl_Check_Button* m_ssSpectrogram = nullptr;
    Fl_Check_Button* m_ssGpu = nullptr;
    Fl_Box* m_ssInfo = nullptr;
    std::string m_ssInfoText;
    std::string m_ssChannelsKey;  // nomi dei canali già passati alla finestra
    uint64_t m_ssSerial = 0;      // ultimo spettro del Master passato

    RemoteServer m_remote;
    Fl_Check_Button* m_remEnable = nullptr;
    Fl_Input* m_remPort = nullptr;
    Fl_Input* m_remPin = nullptr;
    Fl_Button* m_remStart = nullptr;
    Fl_Box* m_remStatus = nullptr;
    std::string m_remStatusText;
    Fl_Hold_Browser* m_remAddr = nullptr;
    std::vector<std::string> m_remUrls;
    QrView* m_remQr = nullptr;
    Fl_Box* m_remUrlBig = nullptr;
    std::string m_remUrlText;
    Fl_Box* m_remClients = nullptr;
    std::string m_remClientsText;
    std::string m_remError;
    unsigned m_remTick = 0;
    std::vector<RemoteCommand> m_remPending;  // comandi LIVE in attesa che si chiuda un menu
    MetronomeClock m_remClock;                // tempo del metronomo per i telefoni
    unsigned m_remRecCount = 0;               // comandi di registrazione eseguiti: la pagina sa quando il suo è arrivato
    std::string m_remRecText;                 // esito dell'ultimo comando di registrazione dal telefono
    bool m_remBusy = false;                   // un comando ha aperto una finestra modale: niente comandi annidati
    float m_remMaster[2] = {-90.0f, -90.0f};  // dB, con caduta come i meter
    float m_remMon[kMonitorBuses][2] = {};

/**
 * @brief Costruisce tutte le schermate.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
void buildScreens(int w, int h);  // tutte le schermate, nell'area sotto la navigazione
/**
 * @brief Ricostruisce le schermate alla misura attuale.
 */
void relayout();                  // ricostruzione alla misura attuale
/**
 * @brief Callback FLTK che ricostruisce le schermate.
 * @param self Finestra principale.
 */
static void relayoutCb(void* self);
/**
 * @brief Apre un gruppo di schermate sull'ultima usata.
 * @param group Indice del gruppo.
 */
void showGroup(size_t group);
/**
 * @brief Costruisce la schermata indicata.
 * @param s Schermata.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildScreen(Screen s, int x, int y, int w, int h);
/**
 * @brief Costruisce la schermata SETTINGS.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildSettings(int x, int y, int w, int h);
/**
 * @brief Aggiorna gli elenchi dei dispositivi audio.
 */
void refreshDevices();
/**
 * @brief Legge i controlli di SETTINGS nella configurazione.
 */
void readSettingsControls();
/**
 * @brief Allinea gli elenchi dei canali al dispositivo attuale.
 */
void syncChannelLists();
/**
 * @brief Aggiorna periodicamente l'interfaccia.
 */
void onTimer();
/**
 * @brief Costruisce la schermata MIXER.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildMixer(int x, int y, int w, int h);
/**
 * @brief Ricostruisce le strisce del mixer.
 */
void rebuildMixerStrips();
/**
 * @brief Invia al motore i parametri del mixer.
 */
void publishMixer();
/**
 * @brief Autosalvataggio dello stato del mixer in config/mixer.autosave.json se è cambiato (recupero dopo una chiusura forzata). mixer.json resta l'ultima versione salvata fino alla scelta "Salva" in chiusura.
 * @param closing true se la finestra si sta chiudendo.
 */
void saveMixerState(bool closing = true);
/**
 * @brief Indica se il mixer è diverso dall'ultimo stato salvato.
 * @return true se il mixer è diverso dall'ultimo stato salvato, altrimenti false.
 */
bool mixerChanged() const;  // stato diverso dall'ultimo salvato
/**
 * @brief Chiede se salvare le impostazioni modificate. false = Annulla.
 * @param title Titolo della finestra.
 * @return true se si può continuare, false se l'utente ha scelto Annulla.
 */
bool askSaveSettings(const char* title);
/**
 * @brief Costruisce la schermata SPECTRUM.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildSpectrum(int x, int y, int w, int h);
/**
 * @brief Ricostruisce i pannelli degli spettri.
 */
void rebuildSpectrumPanels();
/**
 * @brief Applica i controlli degli analizzatori.
 */
void applyAnalyzerControls();
/**
 * @brief Aggiorna gli spettri mostrati.
 */
void updateSpectrum();
/**
 * @brief Costruisce la parte MONITOR della schermata MIXER.
 *
 * Parte MONITOR della schermata MIXER (strisce delle mandate o matrice + pannello del bus).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
void buildMonitorPane(int x, int y, int w, int h);
/**
 * @brief Mostra le strisce del Master nella schermata MIXER.
 */
void selectMasterView();  // MIXER: strisce del Master
/**
 * @brief Aggiorna la nota della schermata MIXER.
 */
void refreshMixerNote();
/**
 * @brief Ricostruisce le strisce delle mandate monitor.
 */
void rebuildMonitorStrips();
/**
 * @brief Aggiorna i controlli del monitor scelto.
 */
void refreshMonitorPanel();
/**
 * @brief Sceglie il monitor da mostrare.
 * @param bus Indice del monitor.
 */
void selectMonitor(unsigned bus);
/**
 * @brief Imposta il ritorno dei monitor sui canali USB del mixer.
 */
void applyReturnRouting();  // ritorno dei monitor sui canali USB del mixer (L-8: CH7/CH8)
/**
 * @brief Mostra l'elenco dei modelli conosciuti.
 */
void showModelList();       // elenco dei modelli conosciuti
/**
 * @brief Invia al motore i parametri dei monitor.
 */
void publishMonitors();
/**
 * @brief Aggiorna l'elenco dei preset dei monitor.
 */
void refreshMonitorPresets();
/**
 * @brief Costruisce la schermata EQUALIZER.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildEqualizer(int x, int y, int w, int h);
/**
 * @brief Aggiorna i controlli dell'equalizzatore.
 */
void refreshEqPanel();
/**
 * @brief Sceglie il monitor da equalizzare.
 * @param bus Indice del monitor.
 */
void selectEqBus(unsigned bus);
/**
 * @brief Applica le modifiche fatte sul grafico dell'equalizzatore.
 */
void applyEqFromGraph();
/**
 * @brief Aggiorna il rilevamento e la correzione del Larsen.
 */
void updateAntiLarsen();
/**
 * @brief Aggiorna i pulsanti delle frequenze sospette.
 */
void refreshSuspectButtons();
/**
 * @brief Applica i controlli dell'anti-Larsen.
 */
void applyAntiLarsenControls();
/**
 * @brief Costruisce la schermata EFFECTS.
 *
 * Effetti d'insert per canale (schermata EFFECTS).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildEffects(int x, int y, int w, int h);
/**
 * @brief Aggiorna i controlli degli effetti dal modello.
 */
void refreshFxPanel();                                  // canali, preset e controlli dal modello
/**
 * @brief Aggiorna l'elenco dei preset di effetti.
 * @param select Nome del preset da selezionare.
 */
void refreshFxPresets(const std::string& select = {});  // select: preset dell'utente da mostrare scelto
/**
 * @brief Restituisce il preset dell'utente scelto.
 * @return Il preset dell'utente scelto.
 */
const FxUserPreset* selectedFxUserPreset() const;       // nullptr = pronto o nessuno
/**
 * @brief Esegue un'azione sui preset dell'utente.
 * @param action Azione: 0 nuovo, 1 aggiorna, 2 rinomina, 3 elimina.
 */
void fxPresetAction(int action);                        // 0 nuovo, 1 aggiorna, 2 rinomina, 3 elimina
/**
 * @brief Applica i controlli degli effetti al modello e al motore.
 */
void readFxControls();                                  // controlli -> modello -> motore
/**
 * @brief Invia al motore i parametri degli effetti.
 */
void publishEffects();
/**
 * @brief Aggiorna i livelli e la riduzione del compressore.
 */
void updateEffects();  // meter e riduzione del compressore
/**
 * @brief Costruisce la schermata RECORDING.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildRecording(int x, int y, int w, int h);
/**
 * @brief Avvia una registrazione.
 */
void startRecording();
/**
 * @brief Ferma la registrazione.
 * @param reason Motivo dell'arresto, facoltativo.
 */
void stopRecording(const char* reason = nullptr);
/**
 * @brief Aggiorna tempo, livelli e stato della registrazione.
 */
void updateRecording();
/**
 * @brief Aggiorna i controlli della registrazione.
 */
void refreshRecordingControls();
/**
 * @brief Restituisce le sorgenti da registrare.
 * @return Le sorgenti da registrare.
 */
std::vector<RecordSource> recordingSources() const;
/**
 * @brief Costruisce i controlli di riascolto e sovraincisione, sotto i livelli di RECORDING.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
void buildReview(int x, int y, int w, int h);
/**
 * @brief Avvia la sovraincisione degli ingressi scelti dal punto della testina.
 */
void startOverdub();
/**
 * @brief Completa m_recInfo con l'esito della registrazione o della sovraincisione appena fermata.
 * @param st Stato finale del registratore.
 */
void completeRecordingInfo(const Recorder::Status& st);
/**
 * @brief Sceglie le tracce da ascoltare in una registrazione nuova: gli strumenti, non i mix.
 * @param info Descrizione della sessione, aggiornata.
 */
void chooseListenedTracks(SessionInfo& info) const;
/**
 * @brief Apre una sessione nel riascolto.
 * @param dir Cartella della sessione.
 * @param pending true se è ancora da salvare.
 * @param posSec Posizione iniziale in secondi.
 * @return true se l'operazione riesce, altrimenti false.
 */
bool openTake(const std::filesystem::path& dir, bool pending, double posSec = 0.0);
/**
 * @brief Chiude la sessione aperta nel riascolto; i file restano dove sono.
 */
void closeTake();
/**
 * @brief Ferma il calcolo delle forme d'onda.
 */
void stopTakeWaves();
/**
 * @brief Calcola in un thread le forme d'onda che mancano.
 */
void startTakeWaves();
/**
 * @brief Sposta la registrazione in esame nella cartella di destinazione, con il nome scritto in RECORDING.
 * @param reopen true per lasciarla aperta nel riascolto.
 * @param error Messaggio in caso di errore.
 * @return true se non c'è più niente da salvare, altrimenti false (la registrazione resta in esame).
 */
bool saveTake(bool reopen, std::string& error);
/**
 * @brief Riapre la registrazione da salvare più recente, se non ce n'è un'altra aperta.
 */
void reopenPendingTake();
/**
 * @brief Alla chiusura del programma chiede che cosa fare della registrazione in esame.
 * @return false se l'utente annulla la chiusura.
 */
bool askPendingTake();
/**
 * @brief Passa al motore le impostazioni del metronomo e aggiorna i suoi controlli.
 */
void applyMetronome();
/**
 * @brief Applica una modifica dell'utente al metronomo e la salva, anche nella registrazione aperta.
 */
void changeMetronome();
/**
 * @brief Apre il menu del metronomo: metrica, conteggio, volume, accento, primo battito.
 */
void showMetronomeMenu();
/**
 * @brief Restituisce la durata del conteggio prima della registrazione.
 * @param sampleRate Frequenza di campionamento in Hz.
 * @return Durata in campioni, 0 a metronomo spento.
 */
int64_t countInFrames(unsigned sampleRate) const;
/**
 * @brief Restituisce il ritardo fra ciò che si sente e ciò che si registra: manuale, misurato o dichiarato.
 * @return Ritardo in millisecondi, 0..1000.
 */
double roundTripMs() const;
/**
 * @brief Elimina, dopo conferma, una sola traccia sovraincisa.
 * @param lane Indice della traccia.
 */
void removeTakeLane(size_t lane);
/**
 * @brief Applica al lettore uscita, volume generale e volumi delle tracce.
 */
void applyTakeMix();
/**
 * @brief Salva in InfoSessione.json ascolto e volumi delle tracce.
 */
void storeTakeMix();
/**
 * @brief Riempie l'elenco delle uscite del riascolto.
 */
void refreshTakeOutputs();
/**
 * @brief Aggiorna testi e pulsanti attivi del riascolto.
 */
void refreshTakeControls();
/**
 * @brief Aggiorna testina, tempo e forme d'onda del riascolto. Chiamata dal timer.
 */
void updateTake();
/**
 * @brief Costruisce la schermata BACKING TRACK.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildBacking(int x, int y, int w, int h);
/**
 * @brief Costruisce il pannello di un lettore.
 * @param k Lettore: 0 base stereo, 1 multitraccia.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
void buildPlayerPanel(unsigned k, int x, int y, int w, int h);
/**
 * @brief Chiede i file e li carica in un lettore.
 * @param k Lettore: 0 base stereo, 1 multitraccia.
 */
void loadPlayer(unsigned k);
/**
 * @brief Carica i file nel lettore k (0 = BASE, 1 = MULTITRACCIA) e aggiorna mixer e pannello.
 * @param k Lettore: 0 base stereo, 1 multitraccia.
 * @param files File da caricare.
 * @return true se il caricamento riesce, altrimenti false.
 */
bool loadPlayerFiles(unsigned k, const std::vector<std::filesystem::path>& files);
/**
 * @brief Aggiorna il pannello di un lettore.
 * @param k Lettore: 0 base stereo, 1 multitraccia.
 */
void refreshPlayerPanel(unsigned k);
/**
 * @brief Applica i punti di inizio, fine e ripetizione.
 * @param k Lettore: 0 base stereo, 1 multitraccia.
 */
void applyPlayerRange(unsigned k);
/**
 * @brief Applica i controlli del click.
 */
void applyClickControls();
/**
 * @brief Aggiorna i lettori e il click.
 */
void updateBacking();
/**
 * @brief Restituisce gli indici globali delle strisce da mostrare.
 * @return Gli indici globali delle strisce da mostrare.
 */
std::vector<size_t> visibleStrips() const;
/**
 * @brief Costruisce la schermata SPARTITO.
 *
 * Spartito che segue l'esecuzione (schermata SPARTITO).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildScore(int x, int y, int w, int h);
/**
 * @brief Chiede e apre un file di spartito.
 */
void openScoreFile();
/**
 * @brief Carica un file di spartito.
 * @param file Percorso del file.
 * @param quiet true per non mostrare finestre di avviso.
 * @return true se il caricamento riesce, altrimenti false.
 */
bool loadScoreFile(const std::filesystem::path& file, bool quiet);
/**
 * @brief Chiude lo spartito.
 */
void clearScore();
/**
 * @brief Applica i controlli dello spartito all'inseguitore.
 */
void readScoreControls();    // controlli -> m_scoreSetup -> inseguitore
/**
 * @brief Aggiorna i controlli dello spartito.
 */
void refreshScorePanel();    // m_scoreSetup e spartito -> controlli
/**
 * @brief Aggiorna direttore, rullo, livello e pagina web.
 */
void updateScore();          // timer: direttore, rullo, livello, pagina web
/**
 * @brief Salva lo spartito e le sue impostazioni.
 */
void saveScoreSetup();       // config/spartito.json (ultimo spartito aperto)
/**
 * @brief Mostra la finestra del direttore per i musicisti.
 */
void showConductorWindow();  // finestra a schermo intero per i musicisti
/**
 * @brief Sposta il cursore alla battuta indicata dall'utente.
 */
void scoreGotoMeasure();
/**
 * @brief Serializza lo stato del direttore per la pagina web.
 * @param s Stato dell'inseguitore.
 * @return Testo JSON dello stato.
 */
std::string scoreStateJson(const FollowState& s) const;
/**
 * @brief Costruisce la schermata SCHEDA SD.
 *
 * Scheda SD del mixer (schermata SCHEDA SD).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildSdCard(int x, int y, int w, int h);
/**
 * @brief Restituisce la cartella delle copie delle schede SD.
 * @return La cartella delle copie delle schede SD.
 */
std::filesystem::path sdCopiesRoot() const;  // Recordings/SD L-8
/**
 * @brief Aggiorna il menu delle sorgenti.
 */
void refreshSdSources();                     // schede trovate + copie sul PC + cartella scelta -> menu
/**
 * @brief Legge il contenuto di una cartella o scheda.
 * @param root Cartella radice.
 */
void sdScan(const std::filesystem::path& root);
/**
 * @brief Aggiorna l'elenco dei progetti.
 */
void refreshSdProjects();  // m_sdContent -> elenco progetti
/**
 * @brief Aggiorna l'elenco delle tracce del progetto scelto.
 */
void refreshSdFiles();     // progetto scelto -> elenco tracce
/**
 * @brief Ripristina la selezione delle tracce dopo una ricostruzione.
 */
void reselectSdFiles();    // selezione delle tracce dopo una ricostruzione
/**
 * @brief Copia sul PC il progetto scelto o tutti i progetti.
 * @param all true per copiare tutti i progetti, false solo quello scelto.
 */
void sdCopy(bool all);
/**
 * @brief Carica nel lettore il MASTER o le tracce del progetto.
 * @param master true per il MASTER, false per le singole tracce.
 */
void sdLoad(bool master);
/**
 * @brief Controlla le schede inserite e l'avanzamento della copia.
 */
void updateSdCard();  // timer: schede inserite/tolte, avanzamento della copia
/**
 * @brief Costruisce la schermata ACCORDATORE.
 *
 * Accordatore (schermata ACCORDATORE).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildTuner(int x, int y, int w, int h);
/**
 * @brief Applica i controlli all'accordatore.
 */
void readTunerControls();  // controlli -> m_tunerSettings -> accordatore
/**
 * @brief Aggiorna i controlli dell'accordatore.
 */
void refreshTunerPanel();  // m_tunerSettings -> controlli
/**
 * @brief Accende e aggiorna l'accordatore quando è visibile.
 */
void updateTuner();        // timer: acceso solo con la schermata visibile
/**
 * @brief Costruisce la schermata SONG PROFILES.
 *
 * Fase 9: profili per brano, scene, scalette.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildProfiles(int x, int y, int w, int h);
/**
 * @brief Costruisce la schermata SCENES.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildScenes(int x, int y, int w, int h);
/**
 * @brief Costruisce la schermata SETLIST.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildSetlist(int x, int y, int w, int h);
/**
 * @brief Restituisce un profilo con lo stato attuale.
 * @return Un profilo con lo stato attuale.
 */
SongProfile captureProfile() const;
/**
 * @brief Restituisce una scena con lo stato attuale.
 * @param name Nome da usare.
 * @return Una scena con lo stato attuale.
 */
SceneData captureScene(const std::string& name) const;
/**
 * @brief Applica un profilo.
 * @param p Profilo del brano.
 */
void applyProfile(const SongProfile& p);
/**
 * @brief Applica una scena del profilo aperto.
 * @param index Indice della scena.
 */
void applyScene(size_t index);
/**
 * @brief Applica uno stato salvato del mixer.
 * @param mixerJson Stato del mixer in formato JSON.
 * @param keepStage true per conservare etichette e mappa del palco.
 */
void applyMixerState(const std::string& mixerJson, bool keepStage = false);
/**
 * @brief Costruisce la schermata STAGE.
 *
 * Schermata STAGE: etichette, libreria di sorgenti e mappa del palco.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildStage(int x, int y, int w, int h);
/**
 * @brief Aggiorna l'elenco delle sorgenti del palco.
 */
void refreshStageList();
/**
 * @brief Aggiorna i livelli e la mappa del palco.
 */
void updateStage();
/**
 * @brief Modifica etichetta e icona di una striscia.
 * @param g Indice globale della striscia.
 */
void editChannelLabel(size_t g);
/**
 * @brief Posiziona una striscia sulla mappa del palco.
 * @param g Indice globale della striscia.
 */
void placeOnStage(size_t g);
/**
 * @brief Mostra il mini mixer di una striscia.
 * @param g Indice globale della striscia.
 * @param screenX Coordinata orizzontale sullo schermo.
 * @param screenY Coordinata verticale sullo schermo.
 */
void showStagePopup(size_t g, int screenX, int screenY);
/**
 * @brief Aggiorna il mini mixer.
 */
void refreshStagePopup();
/**
 * @brief Allinea i controlli di una striscia al modello.
 * @param g Indice globale della striscia.
 */
void syncStripUi(size_t g);  // controlli MIXER e mini mixer dopo una modifica del modello
/**
 * @brief Restituisce la striscia scelta nell'elenco del palco.
 * @return La striscia scelta nell'elenco del palco.
 */
size_t stageSelected() const;
/**
 * @brief Indica se nell'elenco del palco è scelta una striscia.
 * @param self Finestra principale.
 * @return true se nell'elenco del palco è scelta una striscia, altrimenti false.
 */
static bool stageSelectedValid(const MainWindow* self);
/**
 * @brief Aggiorna i controlli dalla configurazione.
 */
void applySettingsFromConfig();
/**
 * @brief Apre un profilo.
 * @param name Nome da usare.
 * @return true se l'apertura riesce, altrimenti false.
 */
bool openProfile(const std::string& name);
/**
 * @brief Salva il profilo aperto.
 * @param quiet true per non mostrare finestre di avviso.
 * @return true se il salvataggio riesce, altrimenti false.
 */
bool saveProfile(bool quiet);
/**
 * @brief Chiede se salvare prima di lasciare il profilo.
 * @return true se si può continuare, altrimenti false.
 */
bool confirmLeaveProfile();
/**
 * @brief Memorizza lo stato attuale del profilo come salvato.
 */
void markProfileSaved();
/**
 * @brief Collega i pannelli ai lettori dello slot attivo.
 */
void followActiveSlot();
/**
 * @brief Avvia il calcolo della forma d'onda di un lettore.
 * @param k Lettore: 0 base stereo, 1 multitraccia.
 */
void startWaveform(unsigned k);
/**
 * @brief Precarica il brano successivo nello slot non attivo.
 */
void preloadNext();
/**
 * @brief Aggiorna salvataggio automatico, precarico e modifiche.
 */
void updateLive();
/**
 * @brief Aggiorna l'elenco dei profili.
 */
void refreshProfileList();
/**
 * @brief Aggiorna le informazioni del profilo.
 */
void refreshProfileInfo();
/**
 * @brief Aggiorna l'elenco e i pulsanti delle scene.
 */
void refreshScenes();
/**
 * @brief Aggiorna i brani della scaletta.
 */
void refreshSetlist();
/**
 * @brief Aggiorna l'elenco delle scalette salvate.
 */
void refreshSetlistFiles();
/**
 * @brief Memorizza nella configurazione la scaletta in uso.
 */
void rememberSetlist();
/**
 * @brief Passa a un brano della scaletta.
 * @param index Indice del brano nella scaletta.
 */
void gotoSong(int index);
/**
 * @brief Restituisce la durata della transizione in secondi.
 * @return La durata della transizione in secondi.
 */
float transitionSec() const;
/**
 * @brief Restituisce il nome del profilo scelto nell'elenco.
 * @return Il nome del profilo scelto nell'elenco.
 */
std::string selectedProfile() const;
/**
 * @brief Costruisce la schermata LIVE.
 *
 * Fase 10: schermata LIVE e scorciatoie da tastiera.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildLive(int x, int y, int w, int h);
/**
 * @brief Aggiorna la schermata LIVE.
 */
void updateLiveScreen();
/**
 * @brief Esegue un'azione della schermata LIVE.
 * @param action Valore di LiveAction.
 */
void liveAction(int action);
/**
 * @brief Gestisce un evento FLTK.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override;
/**
 * @brief Restituisce i testi mostrati nella schermata LIVE.
 * @return I testi mostrati nella schermata LIVE.
 */
std::array<std::string, 7> liveTexts() const;
/**
 * @brief Costruisce la schermata REMOTE.
 *
 * Controllo remoto da telefono (schermata REMOTE).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildRemote(int x, int y, int w, int h);
/**
 * @brief Avvia il controllo remoto.
 */
void startRemote();
/**
 * @brief Ferma il controllo remoto.
 */
void stopRemote();
/**
 * @brief Legge i controlli di REMOTE nella configurazione.
 */
void readRemoteControls();
/**
 * @brief Aggiorna l'elenco degli indirizzi.
 */
void refreshRemoteAddresses();
/**
 * @brief Esegue i comandi remoti e pubblica lo stato.
 */
void updateRemote();
/**
 * @brief Applica un comando ricevuto dal telefono.
 * @param c Comando da applicare.
 */
void applyRemoteCommand(const RemoteCommand& c);
/**
 * @brief Avvia o ferma la registrazione su richiesta del telefono.
 * @param start true per avviare, false per fermare.
 */
void remoteRecord(bool start);
/**
 * @brief Serializza lo stato per il telefono.
 * @return Testo JSON dello stato.
 */
std::string remoteStateJson() const;
/**
 * @brief Costruisce la schermata SCHERMO 2.
 *
 * Secondo monitor (schermata SCHERMO 2).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Gruppo creato.
 */
Fl_Group* buildSecondScreen(int x, int y, int w, int h);
/**
 * @brief Applica e salva i controlli del secondo schermo.
 */
void readSecondScreenControls();  // controlli -> m_cfg.secondScreen (salvato) -> finestra
/**
 * @brief Aggiorna l'elenco degli schermi e lo stato della GPU.
 */
void refreshSecondScreenPanel();  // elenco schermi, stato della GPU
/**
 * @brief Apre, riapre o chiude la finestra del secondo schermo.
 */
void applySecondScreen();         // apre, riapre o chiude la finestra
/**
 * @brief Aggiorna meter, spettro e stato del secondo schermo.
 */
void updateSecondScreen();        // timer: meter, spettro, stato
/**
 * @brief Restituisce lo schermo su cui aprire la finestra, -1 se non c'è.
 * @return Lo schermo su cui aprire la finestra, -1 se non c'è.
 */
int secondScreenTarget();         // schermo su cui aprirla (-1 = nessun secondo schermo)
/**
 * @brief Costruisce il pannello degli aggiornamenti.
 *
 * Aggiornamenti da GitHub (in SETTINGS).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
void buildUpdatePanel(int x, int y, int w, int h);
/**
 * @brief Apre un indirizzo nel browser.
 * @param url Indirizzo web.
 */
void openWebPage(const std::string& url);
/**
 * @brief Avvia la verifica degli aggiornamenti.
 * @param quiet true per non mostrare finestre di avviso.
 */
void startUpdateCheck(bool quiet);
/**
 * @brief Avvia download e ricompilazione del programma.
 * @param automatic true se l'aggiornamento è partito da solo.
 */
void startInstall(bool automatic);  // git pull + ricompilazione (+ reinstallazione)
/**
 * @brief Propone il riavvio dopo un aggiornamento.
 */
void offerRestart();
/**
 * @brief Chiude il programma per riavviarlo.
 */
void closeForRestart();
/**
 * @brief Controlla l'avanzamento di verifica e aggiornamento.
 */
void updateUpdates();
/**
 * @brief Aggiorna il pannello degli aggiornamenti.
 */
void refreshUpdatePanel();
/**
 * @brief Aggiorna l'avviso sullo stato del dispositivo audio.
 *
 * Avviso a comparsa quando il dispositivo audio si spegne o si scollega.
 */
void updateDevicePopup();
/**
 * @brief Mostra l'avviso sullo stato del dispositivo.
 * @param title Titolo della finestra.
 * @param text Testo da mostrare.
 * @param color Colore da usare.
 */
void showDevicePopup(const std::string& title, const std::string& text, Fl_Color color);
/**
 * @brief Chiude il programma dopo le conferme e i salvataggi necessari.
 *
 * Chiusura come un'app normale: conferma, salvataggio di registrazione e profilo.
 */
void requestClose();
/**
 * @brief Restituisce il repository da usare per gli aggiornamenti.
 *
 * Repository per gli aggiornamenti: configurato o quello da cui è stato compilato.
 * @return Il repository da usare per gli aggiornamenti.
 */
std::string updRepo() const;
/**
 * @brief Ripara all'avvio le registrazioni interrotte.
 *
 * All'avvio: ripara le sessioni rimaste aperte da un crash e lo segnala.
 */
void recoverInterruptedSessions();
/**
 * @brief Callback FLTK del timer dell'interfaccia.
 * @param self Finestra principale.
 */
static void timerCb(void* self);
/**
 * @brief Accende gli analizzatori richiesti dalle schermate e dall'anti-Larsen.
 */
void syncAnalyzerSources();

public:
/**
 * @brief Costruisce la finestra principale.
 *
 * width/height > 0: dimensione con cui costruire le schermate (quella reale della finestra). Le
 * schermate costruite più grandi e poi rimpicciolite avevano testi sovrapposti e grafici
 * schiacciati.
 * @param cfg Configurazione dell'applicazione.
 * @param paths Percorsi dell'applicazione.
 * @param engine Motore audio.
 * @param width Larghezza in pixel, 0 per quella della configurazione.
 * @param height Altezza in pixel, 0 per quella della configurazione.
 */
MainWindow(AppConfig& cfg, const AppPaths& paths, AudioEngine& engine, int width = 0, int height = 0);
/**
 * @brief Libera le risorse dell'oggetto.
 */
~MainWindow() override;

/**
 * @brief Mostra una schermata.
 * @param s Schermata.
 */
void showScreen(Screen s);
/**
 * @brief Mostra un messaggio nella barra di stato.
 * @param text Testo da mostrare.
 */
void setStatus(const std::string& text);
/**
 * @brief Avvia il motore con le impostazioni correnti e aggiorna la schermata.
 */
void startEngine();
/**
 * @brief Indica se il programma va riavviato dopo la chiusura.
 *
 * Dopo un aggiornamento compilato: main() riavvia il programma alla chiusura.
 * @return true se il programma va riavviato dopo la chiusura, altrimenti false.
 */
bool restartRequested() const
{
    return m_restartRequested;
}
/**
 * @brief Indica se l'utente ha già scelto se salvare le impostazioni.
 * @return true se l'utente ha già scelto se salvare le impostazioni, altrimenti false.
 */
bool settingsDecided() const
{
    return m_settingsDecided;
}
/**
 * @brief Ridimensiona la finestra e programma la ricostruzione delle schermate.
 *
 * Ridimensionamento: a fine trascinamento le schermate vengono ricostruite alla nuova misura (come
 * all'avvio), conservando valori e stato.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
void resize(int x, int y, int w, int h) override;
};

}  // namespace zl8::gui
