// ZOOM L-8 ADVANCED - secondo monitor.
// Finestra fissa sul secondo schermo, accanto alla finestra principale: stato
// del concerto con orologio, meter di Master, monitor e ingressi, spettro e
// spettrogramma del Master. Con ZL8_HAVE_GPU gli analizzatori sono disegnati
// dalla scheda video (OpenGL): lo spettrogramma è una texture ad anello in cui
// si carica solo la riga nuova, scalata, filtrata e colorata sulla GPU; senza
// OpenGL (o se l'utente lo spegne) si usa il disegno FLTK normale sulla CPU.
#include "GuiApp.h"

#include <FL/Fl.H>
#include <FL/fl_draw.H>
#if ZL8_HAVE_GPU
#include <FL/Fl_Gl_Window.H>
#include <FL/gl.h>
#endif

#include <cmath>
#include <cstdio>
#include <ctime>

namespace zl8::gui {

namespace {
// Intervallo di livelli dello spettrogramma e dello spettro del secondo monitor.
constexpr float kGramMinDb = -96.0f, kGramMaxDb = -6.0f;
constexpr float kSpecMinDb = -100.0f, kSpecMaxDb = 0.0f;
const float kLogSpan2 = std::log10(kSpectrumMaxHz / kSpectrumMinHz);

const float kGridHz[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
const char* kGridNames[] = {"20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"};

/**
 * @brief Restituisce la posizione di una frequenza sull'asse logaritmico, 0..1.
 * @param hz Frequenza in Hz.
 * @return La posizione di una frequenza sull'asse logaritmico, 0..1.
 */
float hzFraction(float hz)
{
    return std::log10(std::clamp(hz, kSpectrumMinHz, kSpectrumMaxHz) / kSpectrumMinHz) / kLogSpan2;
}

/**
 * @brief Restituisce l'ora locale come testo.
 * @return L'ora locale come testo.
 */
std::string clockNow()
{
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char b[16];
    std::snprintf(b, sizeof b, "%02d:%02d:%02d", tm.tm_hour, tm.tm_min, tm.tm_sec);
    return b;
}

/**
 * @brief Restituisce le frequenze dominanti come testo.
 * @param f Spettro da mostrare.
 * @return Le frequenze dominanti come testo.
 */
std::string peaksText(const SpectrumFrame& f)
{
    std::string t;
    for(size_t i = 0; i < f.peaks.size() && i < 3; ++i){
        char b[48];
        if(f.peaks[i].hz >= 1000.0f){
            std::snprintf(b, sizeof b, "%s%.2f kHz", t.empty() ? "" : "   ", f.peaks[i].hz / 1000.0f);
        }
        else{
            std::snprintf(b, sizeof b, "%s%.0f Hz", t.empty() ? "" : "   ", f.peaks[i].hz);
        }
        t += b;
        const std::string n = noteName(f.peaks[i].hz);
        if(!n.empty()){
            t += " " + n;
        }
    }
    return t;
}
}  // namespace

// ---------------------------------------------------------------------------
// Spettrogramma CPU
// ---------------------------------------------------------------------------
SpectrogramView::SpectrogramView(int X, int Y, int W, int H)
    : Fl_Widget(X, Y, W, H)
{
    box(FL_FLAT_BOX);
    color(fl_rgb_color(12, 12, 14));
}

void SpectrogramView::resize(int X, int Y, int W, int H)
{
    Fl_Widget::resize(X, Y, W, H);
    clear();  // nuova misura: la storia si ricomincia
}

void SpectrogramView::clear()
{
    m_cols = m_rows = m_head = m_filled = 0;
    m_rgb.clear();
    redraw();
}

void SpectrogramView::addFrame(const SpectrumFrame& f)
{
    const int cw = plotW(), rh = plotH();
    if(cw != m_cols || rh != m_rows){
        m_cols = cw;
        m_rows = rh;
        m_head = 0;
        m_filled = 0;
        m_rgb.assign(static_cast<size_t>(m_cols) * m_rows * 3, 0);
    }
    const auto& db = f.rawDb.size() == f.avgDb.size() && !f.rawDb.empty() ? f.rawDb : f.avgDb;
    spectrogramRow(db, f.sampleRate, f.fftSize, static_cast<unsigned>(m_cols), kGramMinDb, kGramMaxDb, m_row);
    m_head = (m_head + 1) % m_rows;
    unsigned char* p = m_rgb.data() + static_cast<size_t>(m_head) * m_cols * 3;
    for(int c = 0; c < m_cols; ++c){
        heatColor(m_row[static_cast<size_t>(c)], p[c * 3], p[c * 3 + 1], p[c * 3 + 2]);
    }
    m_filled = std::min(m_filled + 1, m_rows);
    redraw();
}

void SpectrogramView::draw()
{
    draw_box();
    const int px = x() + 2, py = y() + 2, pw = plotW(), ph = plotH();
    if(!m_rgb.empty() && m_cols == pw && m_rows == ph){
        // Riga più recente in alto: le righe da m_head a 0, poi da m_rows-1 in giù.
        // Ogni riga è un'immagine 1 x m_cols (la CPU copia tutti i pixel a ogni frame).
        for(int r = 0; r < m_filled; ++r){
            const int src = (m_head - r + m_rows) % m_rows;
            fl_draw_image(m_rgb.data() + static_cast<size_t>(src) * m_cols * 3, px, py + r, m_cols, 1, 3);
        }
    }
    fl_font(FL_HELVETICA, 11);
    for(size_t i = 0; i < std::size(kGridHz); ++i){
        const int gx = px + static_cast<int>(pw * hzFraction(kGridHz[i]));
        fl_color(fl_rgb_color(130, 130, 135));
        fl_line(gx, py + ph, gx, py + ph + 3);
        fl_draw(kGridNames[i], gx - 20, py + ph + 1, 40, 15, FL_ALIGN_CENTER);
    }
}

// ---------------------------------------------------------------------------
// Pannello degli analizzatori: spettro sopra, spettrogramma sotto.
// ---------------------------------------------------------------------------
/**
 * @brief Interfaccia comune dei pannelli degli analizzatori.
 */
class AnalyzerPanel
{
public:
/**
 * @brief Libera le risorse dell'oggetto.
 */
virtual ~AnalyzerPanel() = default;
/**
 * @brief Posiziona il pannello.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 */
virtual void place(int x, int y, int w, int h) = 0;
/**
 * @brief Mostra un nuovo spettro.
 * @param f Spettro da mostrare.
 */
virtual void setFrame(const SpectrumFrame& f) = 0;
/**
 * @brief Imposta la nota del pannello.
 * @param b Testo della nota.
 */
virtual void setBadge(const std::string& b) = 0;
/**
 * @brief Ridisegna il pannello.
 */
virtual void refresh() = 0;
/**
 * @brief Indica se il pannello è disegnato dalla GPU.
 * @return true se il pannello è disegnato dalla GPU, altrimenti false.
 */
virtual bool gpu() const = 0;
/**
 * @brief Restituisce la descrizione della scheda video.
 * @return La descrizione della scheda video.
 */
virtual std::string info() const
{
    return {};
}
};

namespace {

/**
 * @brief Pannello degli analizzatori disegnato dalla CPU.
 *
 * Disegno FLTK normale (CPU).
 */
class CpuAnalyzerPanel : public AnalyzerPanel
{
private:
    SpectrumView* m_spec = nullptr;
    SpectrogramView* m_gram = nullptr;

public:
/**
 * @brief Crea un oggetto CpuAnalyzerPanel.
 * @param X Coordinata sinistra in pixel.
 * @param Y Coordinata superiore in pixel.
 * @param W Larghezza in pixel.
 * @param H Altezza in pixel.
 * @param spectrum true per mostrare lo spettro.
 * @param gram true per mostrare lo spettrogramma.
 */
CpuAnalyzerPanel(int X, int Y, int W, int H, bool spectrum, bool gram)
{
    if(spectrum){
        m_spec = new SpectrumView(X, Y, W, H);
        m_spec->setRange(kSpecMinDb, kSpecMaxDb);
        m_spec->setTitle("MASTER");
    }
    if(gram){
        m_gram = new SpectrogramView(X, Y, W, H);
    }
    place(X, Y, W, H);
}
/**
 * @brief Posiziona il pannello.
 * @param X Coordinata sinistra in pixel.
 * @param Y Coordinata superiore in pixel.
 * @param W Larghezza in pixel.
 * @param H Altezza in pixel.
 */
void place(int X, int Y, int W, int H) override
{
    if(m_spec && m_gram){
        const int sh = H * 45 / 100;
        m_spec->resize(X, Y, W, sh);
        m_gram->resize(X, Y + sh + 6, W, H - sh - 6);
    }
    else if(m_spec){
        m_spec->resize(X, Y, W, H);
    }
    else if(m_gram){
        m_gram->resize(X, Y, W, H);
    }
}
/**
 * @brief Mostra un nuovo spettro.
 * @param f Spettro da mostrare.
 */
void setFrame(const SpectrumFrame& f) override
{
    if(m_spec){
        m_spec->setFrame(f);
    }
    if(m_gram){
        m_gram->addFrame(f);
    }
}
/**
 * @brief Imposta la nota del pannello.
 * @param b Testo della nota.
 */
void setBadge(const std::string& b) override
{
    if(m_spec){
        m_spec->setBadge(b);
    }
}
/**
 * @brief Ridisegna il pannello.
 */
void refresh() override
{}
/**
 * @brief Indica se il pannello è disegnato dalla GPU.
 * @return true se il pannello è disegnato dalla GPU, altrimenti false.
 */
bool gpu() const override
{
    return false;
}
};

#if ZL8_HAVE_GPU
/**
 * @brief Pannello degli analizzatori disegnato dalla GPU con OpenGL.
 *
 * Disegno OpenGL (GPU). Solo funzioni di OpenGL 1.1 (presenti in ogni driver, anche opengl32.dll
 * di Windows, senza caricatori di estensioni).
 */
class GpuAnalyzerPanel : public Fl_Gl_Window, public AnalyzerPanel
{
private:
    bool m_spectrum, m_gram;
    SpectrumFrame m_frame;
    bool m_has = false;
    std::string m_badge, m_info;
    std::vector<unsigned char> m_ring;  // copia della texture (per ricaricarla se il contesto cambia)
    std::vector<float> m_row, m_col;
    int m_head = 0, m_pending = 0;
    GLuint m_tex = 0;

/**
 * @brief Imposta il colore di disegno OpenGL.
 * @param r Componente rossa, 0..255.
 * @param g Componente verde, 0..255.
 * @param b Componente blu, 0..255.
 * @param a Opacità, 0..1.
 */
static void color(int r, int g, int b, float a = 1.0f)
{
    glColor4f(r / 255.0f, g / 255.0f, b / 255.0f, a);
}

/**
 * @brief Disegna un testo con OpenGL.
 * @param s Testo da disegnare.
 * @param x Coordinata orizzontale in pixel.
 * @param y Coordinata verticale della linea di base in pixel.
 * @param size Dimensione del carattere.
 */
void text(const std::string& s, float x, float y, int size)
{
    gl_font(FL_HELVETICA, size);
    gl_draw(s.c_str(), x, y);
}

/**
 * @brief Disegna lo spettro con OpenGL.
 * @param X Coordinata sinistra in pixel.
 * @param Y Coordinata superiore in pixel.
 * @param W Larghezza in pixel.
 * @param H Altezza in pixel.
 */
void drawSpectrum(int X, int Y, int W, int H)
{
    const float px = static_cast<float>(X + 40), py = static_cast<float>(Y + 4);
    const float pw = std::max(1.0f, static_cast<float>(W - 46)), ph = std::max(1.0f, static_cast<float>(H - 22));
    color(20, 20, 23);
    glBegin(GL_QUADS);
    glVertex2f(px, py);
    glVertex2f(px + pw, py);
    glVertex2f(px + pw, py + ph);
    glVertex2f(px, py + ph);
    glEnd();
    auto dbY = [&](float db) { return py + ph * (1.0f - (std::clamp(db, kSpecMinDb, kSpecMaxDb) - kSpecMinDb) / (kSpecMaxDb - kSpecMinDb)); };
    // Griglia.
    glLineWidth(1.0f);
    color(45, 47, 52);
    glBegin(GL_LINES);
    for(float hz : kGridHz){
        const float gx = px + pw * hzFraction(hz);
        glVertex2f(gx, py);
        glVertex2f(gx, py + ph);
    }
    for(float d = kSpecMaxDb; d >= kSpecMinDb - 0.1f; d -= 10.0f){
        glVertex2f(px, dbY(d));
        glVertex2f(px + pw, dbY(d));
    }
    glEnd();
    color(140, 140, 145);
    for(size_t i = 0; i < std::size(kGridHz); ++i){
        text(kGridNames[i], std::min(px + pw * hzFraction(kGridHz[i]) - 8.0f, px + pw - 22.0f), py + ph + 15.0f, 11);
    }
    for(float d = kSpecMaxDb; d >= kSpecMinDb - 0.1f; d -= 20.0f){
        char b[8];
        std::snprintf(b, sizeof b, "%.0f", d);
        text(b, static_cast<float>(X + 6), std::max(dbY(d) + 4.0f, py + 11.0f), 11);
    }
    if(m_has && m_frame.fftSize > 0){
        const unsigned cols = static_cast<unsigned>(std::max(2.0f, pw));
        // Spettro mediato: riempimento sfumato (colore per vertice, interpolato dalla GPU) e linea.
        spectrogramRow(m_frame.avgDb, m_frame.sampleRate, m_frame.fftSize, cols, kSpecMinDb, kSpecMaxDb, m_col);
        glBegin(GL_TRIANGLE_STRIP);
        for(unsigned c = 0; c < cols; ++c){
            const float gx = px + pw * (c + 0.5f) / cols, gy = py + ph * (1.0f - m_col[c]);
            color(230, 120, 30, 0.55f);
            glVertex2f(gx, gy);
            color(230, 120, 30, 0.06f);
            glVertex2f(gx, py + ph);
        }
        glEnd();
        glLineWidth(1.6f);
        color(255, 170, 70);
        glBegin(GL_LINE_STRIP);
        for(unsigned c = 0; c < cols; ++c){
            glVertex2f(px + pw * (c + 0.5f) / cols, py + ph * (1.0f - m_col[c]));
        }
        glEnd();
        if(m_frame.holdDb.size() == m_frame.avgDb.size()){
            spectrogramRow(m_frame.holdDb, m_frame.sampleRate, m_frame.fftSize, cols, kSpecMinDb, kSpecMaxDb, m_col);
            glLineWidth(1.0f);
            color(200, 200, 205, 0.7f);
            glBegin(GL_LINE_STRIP);
            for(unsigned c = 0; c < cols; ++c){
                glVertex2f(px + pw * (c + 0.5f) / cols, py + ph * (1.0f - m_col[c]));
            }
            glEnd();
        }
    }
    color(235, 235, 235);
    text("MASTER", px + 8.0f, py + 18.0f, 15);
    if(m_has){
        color(250, 200, 120);
        text(peaksText(m_frame), px + 90.0f, py + 18.0f, 13);
    }
    if(!m_badge.empty()){
        color(230, 120, 30);
        text(m_badge, px + pw - 9.0f * static_cast<float>(m_badge.size()) - 8.0f, py + 18.0f, 13);
    }
}

/**
 * @brief Disegna lo spettrogramma con OpenGL.
 * @param X Coordinata sinistra in pixel.
 * @param Y Coordinata superiore in pixel.
 * @param W Larghezza in pixel.
 * @param H Altezza in pixel.
 */
void drawGram(int X, int Y, int W, int H)
{
    const float px = static_cast<float>(X + 40), py = static_cast<float>(Y + 2);
    const float pw = std::max(1.0f, static_cast<float>(W - 46)), ph = std::max(1.0f, static_cast<float>(H - 20));
    glBindTexture(GL_TEXTURE_2D, m_tex);
    // Solo le righe nuove dall'ultimo disegno (una o due per frame).
    if(m_pending > 0){
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        for(int k = m_pending - 1; k >= 0; --k){
            const int r = (m_head - k + kRows) % kRows;
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, r, kCols, 1, GL_RGB, GL_UNSIGNED_BYTE,
                            m_ring.data() + static_cast<size_t>(r) * kCols * 3);
        }
        m_pending = 0;
    }
    // Riga più recente in alto: la coordinata t scorre con m_head (GL_REPEAT).
    const float tTop = (m_head + 1.0f) / kRows, tBottom = tTop - 1.0f;
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, tTop);
    glVertex2f(px, py);
    glTexCoord2f(1.0f, tTop);
    glVertex2f(px + pw, py);
    glTexCoord2f(1.0f, tBottom);
    glVertex2f(px + pw, py + ph);
    glTexCoord2f(0.0f, tBottom);
    glVertex2f(px, py + ph);
    glEnd();
    glDisable(GL_TEXTURE_2D);
    color(140, 140, 145);
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    for(float hz : kGridHz){
        const float gx = px + pw * hzFraction(hz);
        glVertex2f(gx, py + ph);
        glVertex2f(gx, py + ph + 4.0f);
    }
    glEnd();
    for(size_t i = 0; i < std::size(kGridHz); ++i){
        text(kGridNames[i], std::min(px + pw * hzFraction(kGridHz[i]) - 8.0f, px + pw - 22.0f), py + ph + 16.0f, 11);
    }
    // Tempo: adesso in alto, secondi indietro verso il basso (a 30 righe/s).
    char b[16];
    text("ora", static_cast<float>(X + 6), py + 12.0f, 11);
    std::snprintf(b, sizeof b, "-%ds", kRows / 30);
    text(b, static_cast<float>(X + 6), py + ph - 2.0f, 11);
}

public:
    static constexpr int kCols = 1024, kRows = 512;  // texture dello spettrogramma (~17 s a 30 righe/s)

/**
 * @brief Crea un oggetto GpuAnalyzerPanel.
 * @param X Coordinata sinistra in pixel.
 * @param Y Coordinata superiore in pixel.
 * @param W Larghezza in pixel.
 * @param H Altezza in pixel.
 * @param spectrum true per mostrare lo spettro.
 * @param gram true per mostrare lo spettrogramma.
 */
GpuAnalyzerPanel(int X, int Y, int W, int H, bool spectrum, bool gram)
    : Fl_Gl_Window(X, Y, W, H),
      m_spectrum(spectrum),
      m_gram(gram)
{
    mode(FL_RGB | FL_DOUBLE);
    m_ring.assign(static_cast<size_t>(kCols) * kRows * 3, 0);
    end();
}
/**
 * @brief Libera le risorse dell'oggetto.
 */
~GpuAnalyzerPanel() override
{
    if(m_tex && context()){
        make_current();
        glDeleteTextures(1, &m_tex);
    }
}
/**
 * @brief Posiziona il pannello.
 * @param X Coordinata sinistra in pixel.
 * @param Y Coordinata superiore in pixel.
 * @param W Larghezza in pixel.
 * @param H Altezza in pixel.
 */
void place(int X, int Y, int W, int H) override
{
    resize(X, Y, W, H);
}
/**
 * @brief Mostra un nuovo spettro.
 * @param f Spettro da mostrare.
 */
void setFrame(const SpectrumFrame& f) override
{
    m_frame = f;
    m_has = true;
    if(!m_gram){
        return;
    }
    const auto& db = f.rawDb.size() == f.avgDb.size() && !f.rawDb.empty() ? f.rawDb : f.avgDb;
    spectrogramRow(db, f.sampleRate, f.fftSize, kCols, kGramMinDb, kGramMaxDb, m_row);
    m_head = (m_head + 1) % kRows;
    unsigned char* p = m_ring.data() + static_cast<size_t>(m_head) * kCols * 3;
    for(int c = 0; c < kCols; ++c){
        heatColor(m_row[static_cast<size_t>(c)], p[c * 3], p[c * 3 + 1], p[c * 3 + 2]);
    }
    m_pending = std::min(m_pending + 1, kRows);
}
/**
 * @brief Imposta la nota del pannello.
 * @param b Testo della nota.
 */
void setBadge(const std::string& b) override
{
    m_badge = b;
}
/**
 * @brief Ridisegna il pannello.
 */
void refresh() override
{
    redraw();
}
/**
 * @brief Lascia il doppio clic alla finestra che contiene il pannello.
 *
 * Il doppio clic (schermo intero) va alla finestra che contiene il pannello.
 * @param event Evento FLTK.
 * @return 1 se l'evento è stato gestito, altrimenti 0.
 */
int handle(int event) override
{
    // Il clic singolo si ferma qui: passato alla finestra tornerebbe al pannello.
    if(event == FL_PUSH){
        return window() && Fl::event_clicks() > 0 && Fl::event_button() == FL_LEFT_MOUSE ? window()->handle(event) : 1;
    }
    return Fl_Gl_Window::handle(event);
}
/**
 * @brief Indica se il pannello è disegnato dalla GPU.
 * @return true se il pannello è disegnato dalla GPU, altrimenti false.
 */
bool gpu() const override
{
    return true;
}
/**
 * @brief Restituisce la descrizione della scheda video.
 * @return La descrizione della scheda video.
 */
std::string info() const override
{
    return m_info;
}

/**
 * @brief Disegna il contenuto.
 */
void draw() override
{
    if(!valid()){
        glViewport(0, 0, pixel_w(), pixel_h());
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, w(), h(), 0, -1, 1);  // coordinate FLTK: origine in alto a sinistra
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_LINE_SMOOTH);
    }
    if(!context_valid()){
        // Contesto nuovo (prima volta o ricreato dal sistema): la texture va
        // ricreata e ricaricata tutta.
        const char* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const char* ren = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        const char* ven = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
        m_info = std::string(ren ? ren : "?") + " (" + (ven ? ven : "?") + "), OpenGL " + (ver ? ver : "?");
        m_tex = 0;
        glGenTextures(1, &m_tex);
        glBindTexture(GL_TEXTURE_2D, m_tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);  // anello: scorre con le coordinate
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, kCols, kRows, 0, GL_RGB, GL_UNSIGNED_BYTE, m_ring.data());
        m_pending = 0;
    }
    glClearColor(12 / 255.0f, 12 / 255.0f, 14 / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    int top = 0;
    const int H = h();
    if(m_spectrum && m_gram){
        const int sh = H * 45 / 100;
        drawSpectrum(0, 0, w(), sh);
        top = sh + 6;
    }
    else if(m_spectrum){
        drawSpectrum(0, 0, w(), H);
    }
    if(m_gram){
        drawGram(0, top, w(), H - top);
    }
}
};
#endif

}  // namespace

// ---------------------------------------------------------------------------
// Stato del concerto (riga in alto)
// ---------------------------------------------------------------------------
/**
 * @brief Riga con lo stato del concerto.
 */
class SecondStatusView : public Fl_Widget
{
private:
    SecondScreenStatus m_st;

public:
/**
 * @brief Crea un oggetto SecondStatusView.
 * @param X Coordinata sinistra in pixel.
 * @param Y Coordinata superiore in pixel.
 * @param W Larghezza in pixel.
 * @param H Altezza in pixel.
 */
SecondStatusView(int X, int Y, int W, int H)
    : Fl_Widget(X, Y, W, H)
{}
/**
 * @brief Imposta lo stato da mostrare.
 * @param s Stato del concerto.
 */
void setStatus(const SecondScreenStatus& s)
{
    m_st = s;
    redraw();
}
/**
 * @brief Disegna il contenuto.
 */
void draw() override
{
    fl_color(fl_rgb_color(20, 20, 22));
    fl_rectf(x(), y(), w(), h());
    const int H = h();
    const int big = std::clamp(H * 36 / 100, 16, 48), smallText = std::clamp(H * 20 / 100, 11, 24);
    // Orologio a destra.
    const std::string clock = clockNow();
    fl_font(FL_HELVETICA_BOLD, big + 6);
    const int cw = static_cast<int>(fl_width(clock.c_str())) + 24;
    fl_color(fl_rgb_color(235, 235, 235));
    fl_draw(clock.c_str(), x() + w() - cw, y(), cw - 12, H * 62 / 100, FL_ALIGN_RIGHT | FL_ALIGN_INSIDE);
    // Registrazione sotto l'orologio.
    const int recW = std::min(cw + 60, w() / 4);
    const int recX = x() + w() - recW - 12, recY = y() + H * 62 / 100, recH = H - H * 62 / 100 - 6;
    fl_color(m_st.recording ? fl_rgb_color(170, 30, 30) : fl_rgb_color(36, 36, 40));
    fl_rectf(recX, recY, recW, recH);
    fl_color(fl_rgb_color(240, 240, 240));
    fl_font(FL_HELVETICA_BOLD, smallText);
    fl_draw(m_st.rec.c_str(), recX, recY, recW, recH, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
    // Brano e scena a sinistra, base e click al centro.
    const int lw = w() - recW - 40;
    fl_color(fl_rgb_color(230, 120, 30));
    fl_font(FL_HELVETICA_BOLD, big);
    fl_draw(m_st.song.c_str(), x() + 12, y() + 4, lw * 55 / 100, H * 50 / 100, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    fl_color(fl_rgb_color(200, 200, 205));
    fl_font(FL_HELVETICA, smallText);
    fl_draw((m_st.scene + "    " + m_st.next).c_str(), x() + 12, y() + H * 52 / 100, lw * 55 / 100, H * 44 / 100,
            FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    const int mx = x() + 12 + lw * 57 / 100, mw = lw * 43 / 100;
    fl_font(FL_HELVETICA_BOLD, smallText + 2);
    fl_color(fl_rgb_color(235, 235, 235));
    fl_draw(m_st.player.c_str(), mx, y() + 4, mw, H * 50 / 100, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    fl_font(FL_HELVETICA, smallText);
    fl_color(m_st.engineRunning ? fl_rgb_color(200, 200, 205) : fl_rgb_color(230, 120, 30));
    fl_draw(m_st.engineRunning ? m_st.click.c_str() : "MOTORE AUDIO FERMO", mx, y() + H * 52 / 100, mw, H * 44 / 100,
            FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
}
};

// ---------------------------------------------------------------------------
// Finestra
// ---------------------------------------------------------------------------
bool SecondScreenWindow::gpuCompiled()
{
#if ZL8_HAVE_GPU
    return true;
#else
    return false;
#endif
}

bool SecondScreenWindow::gpuAvailable()
{
#if ZL8_HAVE_GPU
    return Fl_Gl_Window::can_do(FL_RGB | FL_DOUBLE) != 0;
#else
    return false;
#endif
}

SecondScreenWindow::SecondScreenWindow(int X, int Y, int W, int H, const SecondScreenSettings& s)
    : Fl_Double_Window(X, Y, W, H, "ZOOM L-8 ADVANCED - Secondo monitor"),
      m_settings(s)
{
    color(fl_rgb_color(16, 16, 18));
    if(m_settings.status){
        m_status = new SecondStatusView(0, 0, W, 80);
    }
    if(m_settings.meters){
        m_busMeters = new LevelMeterBank(0, 0, W, H);
        m_busMeters->setMaxBarWidth(48);
        m_inMeters = new LevelMeterBank(0, 0, W, H);
        m_inMeters->setMaxBarWidth(40);
    }
    if(wantsSpectrum()){
#if ZL8_HAVE_GPU
        if(m_settings.gpu && gpuAvailable()){
            m_analyzer = new GpuAnalyzerPanel(0, 0, W, H, m_settings.spectrum, m_settings.spectrogram);
        }
#endif
        if(!m_analyzer){
            m_analyzer = new CpuAnalyzerPanel(0, 0, W, H, m_settings.spectrum, m_settings.spectrogram);
        }
    }
    end();
    std::array<std::string, kMonitorBuses> mons;
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        mons[b] = "MON " + std::to_string(b + 1);
    }
    setChannels({}, mons);
    size_range(480, 320);
    resizable(this);
    layout();
}

SecondScreenWindow::~SecondScreenWindow()
{
    // I pannelli sono figli della finestra (li elimina Fl_Group); il pannello
    // CPU non è un widget: va eliminato a parte.
    if(m_analyzer && !m_analyzer->gpu()){
        delete m_analyzer;
    }
}

void SecondScreenWindow::resize(int X, int Y, int W, int H)
{
    Fl_Double_Window::resize(X, Y, W, H);
    layout();
}

void SecondScreenWindow::layout()
{
    const int W = w(), H = h(), pad = 8;
    int top = 0;
    if(m_status){
        const int sh = std::clamp(H / 9, 64, 130);
        m_status->resize(0, 0, W, sh);
        top = sh;
    }
    const int bodyY = top + pad, bodyH = std::max(40, H - top - 2 * pad);
    int ax = pad, aw = W - 2 * pad;
    if(m_busMeters){
        // Meter a sinistra (tutta la larghezza se non ci sono analizzatori).
        const int mw = m_analyzer ? std::max(300, W * 38 / 100) : W - 2 * pad;
        const int bh = bodyH * 52 / 100;
        m_busMeters->resize(pad, bodyY, mw, bh);
        m_inMeters->resize(pad, bodyY + bh + pad, mw, bodyH - bh - pad);
        ax = pad + mw + pad;
        aw = W - ax - pad;
    }
    if(m_analyzer){
        m_analyzer->place(ax, bodyY, std::max(40, aw), bodyH);
    }
    redraw();
}

void SecondScreenWindow::setChannels(const std::vector<std::string>& inputs,
                                     const std::array<std::string, kMonitorBuses>& monitors)
{
    m_inNames = inputs;
    m_monNames = monitors;
    if(!m_busMeters){
        return;
    }
    // Nomi corti: sotto colonne strette i nomi lunghi si sovrapporrebbero.
    auto shortName = [](const std::string& n, size_t max) { return utf8Prefix(n, max); };
    std::vector<std::string> bus = {"MST L", "MST R"};
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        const std::string n = monitors[b].empty() || monitors[b].size() > 6 ? "MON" + std::to_string(b + 1) : monitors[b];
        bus.push_back(n + " L");
        bus.push_back(n + " R");
    }
    m_busMeters->setChannels(bus);
    std::vector<std::string> in;
    for(const auto& n : inputs){
        // Ingressi MASTER L/R del mixer (non il Master del software).
        if(n.rfind("MASTER ", 0) == 0){
            in.push_back("MST " + n.substr(7));
        }
        else{
            in.push_back(shortName(n, 7));
        }
    }
    m_inMeters->setChannels(in.empty() ? std::vector<std::string>{"-"} : in);
}

void SecondScreenWindow::meterMaster(unsigned side, float peak, float rms, bool clip, float dt)
{
    if(m_busMeters && side < 2){
        m_busMeters->update(side, peak, rms, clip, dt);
    }
}

void SecondScreenWindow::meterMonitor(unsigned bus, unsigned side, float peak, float rms, bool clip, float dt)
{
    if(m_busMeters && bus < kMonitorBuses && side < 2){
        m_busMeters->update(2 + bus * 2 + side, peak, rms, clip, dt);
    }
}

void SecondScreenWindow::meterInput(unsigned ch, float peak, float rms, bool clip, float dt)
{
    if(m_inMeters && ch < m_inNames.size()){
        m_inMeters->update(ch, peak, rms, clip, dt);
    }
}

void SecondScreenWindow::setSpectrum(const SpectrumFrame& f)
{
    if(m_analyzer){
        m_analyzer->setFrame(f);
    }
}

void SecondScreenWindow::setStatus(const SecondScreenStatus& s)
{
    if(m_status){
        m_status->setStatus(s);
    }
    if(m_analyzer){
        m_analyzer->setBadge(s.engineRunning ? "" : "MOTORE FERMO");
    }
}

void SecondScreenWindow::refresh()
{
    if(!shown()){
        return;
    }
    if(m_busMeters){
        m_busMeters->redraw();
        m_inMeters->redraw();
    }
    if(m_analyzer){
        m_analyzer->refresh();
    }
}

bool SecondScreenWindow::gpuActive() const
{
    return m_analyzer && m_analyzer->gpu();
}

std::string SecondScreenWindow::gpuInfo() const
{
    return m_analyzer ? m_analyzer->info() : std::string();
}

int SecondScreenWindow::handle(int event)
{
    // Doppio clic: schermo intero sì/no (per spostarla a mano su un altro schermo).
    if(event == FL_PUSH && Fl::event_clicks() > 0 && Fl::event_button() == FL_LEFT_MOUSE){
        if(fullscreen_active()){
            fullscreen_off();
        }
        else{
            fullscreen();
        }
        return 1;
    }
    // Esc non chiude la finestra (sul palco sarebbe un incidente).
    if(event == FL_SHORTCUT && Fl::event_key() == FL_Escape){
        return 1;
    }
    return Fl_Double_Window::handle(event);
}

}  // namespace zl8::gui
