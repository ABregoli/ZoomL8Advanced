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

float hzFraction(float hz) { return std::log10(std::clamp(hz, kSpectrumMinHz, kSpectrumMaxHz) / kSpectrumMinHz) / kLogSpan2; }

std::string clockNow() {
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

std::string peaksText(const SpectrumFrame& f) {
    std::string t;
    for (size_t i = 0; i < f.peaks.size() && i < 3; ++i) {
        char b[48];
        if (f.peaks[i].hz >= 1000.0f) std::snprintf(b, sizeof b, "%s%.2f kHz", t.empty() ? "" : "   ", f.peaks[i].hz / 1000.0f);
        else std::snprintf(b, sizeof b, "%s%.0f Hz", t.empty() ? "" : "   ", f.peaks[i].hz);
        t += b;
        const std::string n = noteName(f.peaks[i].hz);
        if (!n.empty()) t += " " + n;
    }
    return t;
}
} // namespace

// ---------------------------------------------------------------------------
// Spettrogramma CPU
// ---------------------------------------------------------------------------
SpectrogramView::SpectrogramView(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {
    box(FL_FLAT_BOX);
    color(fl_rgb_color(12, 12, 14));
}

void SpectrogramView::resize(int X, int Y, int W, int H) {
    Fl_Widget::resize(X, Y, W, H);
    clear();  // nuova misura: la storia si ricomincia
}

void SpectrogramView::clear() {
    cols_ = rows_ = head_ = filled_ = 0;
    rgb_.clear();
    redraw();
}

void SpectrogramView::addFrame(const SpectrumFrame& f) {
    const int cw = plotW(), rh = plotH();
    if (cw != cols_ || rh != rows_) {
        cols_ = cw;
        rows_ = rh;
        head_ = 0;
        filled_ = 0;
        rgb_.assign(static_cast<size_t>(cols_) * rows_ * 3, 0);
    }
    const auto& db = f.rawDb.size() == f.avgDb.size() && !f.rawDb.empty() ? f.rawDb : f.avgDb;
    spectrogramRow(db, f.sampleRate, f.fftSize, static_cast<unsigned>(cols_), kGramMinDb, kGramMaxDb, row_);
    head_ = (head_ + 1) % rows_;
    unsigned char* p = rgb_.data() + static_cast<size_t>(head_) * cols_ * 3;
    for (int c = 0; c < cols_; ++c) heatColor(row_[static_cast<size_t>(c)], p[c * 3], p[c * 3 + 1], p[c * 3 + 2]);
    filled_ = std::min(filled_ + 1, rows_);
    redraw();
}

void SpectrogramView::draw() {
    draw_box();
    const int px = x() + 2, py = y() + 2, pw = plotW(), ph = plotH();
    if (!rgb_.empty() && cols_ == pw && rows_ == ph) {
        // Riga più recente in alto: le righe da head_ a 0, poi da rows_-1 in giù.
        // Ogni riga è un'immagine 1 x cols_ (la CPU copia tutti i pixel a ogni frame).
        for (int r = 0; r < filled_; ++r) {
            const int src = (head_ - r + rows_) % rows_;
            fl_draw_image(rgb_.data() + static_cast<size_t>(src) * cols_ * 3, px, py + r, cols_, 1, 3);
        }
    }
    fl_font(FL_HELVETICA, 11);
    for (size_t i = 0; i < std::size(kGridHz); ++i) {
        const int gx = px + static_cast<int>(pw * hzFraction(kGridHz[i]));
        fl_color(fl_rgb_color(130, 130, 135));
        fl_line(gx, py + ph, gx, py + ph + 3);
        fl_draw(kGridNames[i], gx - 20, py + ph + 1, 40, 15, FL_ALIGN_CENTER);
    }
}

// ---------------------------------------------------------------------------
// Pannello degli analizzatori: spettro sopra, spettrogramma sotto.
// ---------------------------------------------------------------------------
class AnalyzerPanel {
public:
    virtual ~AnalyzerPanel() = default;
    virtual void place(int x, int y, int w, int h) = 0;
    virtual void setFrame(const SpectrumFrame& f) = 0;
    virtual void setBadge(const std::string& b) = 0;
    virtual void refresh() = 0;
    virtual bool gpu() const = 0;
    virtual std::string info() const { return {}; }
};

namespace {

// Disegno FLTK normale (CPU).
class CpuAnalyzerPanel : public AnalyzerPanel {
public:
    CpuAnalyzerPanel(int X, int Y, int W, int H, bool spectrum, bool gram) {
        if (spectrum) {
            spec_ = new SpectrumView(X, Y, W, H);
            spec_->setRange(kSpecMinDb, kSpecMaxDb);
            spec_->setTitle("MASTER");
        }
        if (gram) gram_ = new SpectrogramView(X, Y, W, H);
        place(X, Y, W, H);
    }
    void place(int X, int Y, int W, int H) override {
        if (spec_ && gram_) {
            const int sh = H * 45 / 100;
            spec_->resize(X, Y, W, sh);
            gram_->resize(X, Y + sh + 6, W, H - sh - 6);
        } else if (spec_) {
            spec_->resize(X, Y, W, H);
        } else if (gram_) {
            gram_->resize(X, Y, W, H);
        }
    }
    void setFrame(const SpectrumFrame& f) override {
        if (spec_) spec_->setFrame(f);
        if (gram_) gram_->addFrame(f);
    }
    void setBadge(const std::string& b) override {
        if (spec_) spec_->setBadge(b);
    }
    void refresh() override {}
    bool gpu() const override { return false; }

private:
    SpectrumView* spec_ = nullptr;
    SpectrogramView* gram_ = nullptr;
};

#if ZL8_HAVE_GPU
// Disegno OpenGL (GPU). Solo funzioni di OpenGL 1.1 (presenti in ogni driver,
// anche opengl32.dll di Windows, senza caricatori di estensioni).
class GpuAnalyzerPanel : public Fl_Gl_Window, public AnalyzerPanel {
public:
    static constexpr int kCols = 1024, kRows = 512;   // texture dello spettrogramma (~17 s a 30 righe/s)

    GpuAnalyzerPanel(int X, int Y, int W, int H, bool spectrum, bool gram)
        : Fl_Gl_Window(X, Y, W, H), spectrum_(spectrum), gram_(gram) {
        mode(FL_RGB | FL_DOUBLE);
        ring_.assign(static_cast<size_t>(kCols) * kRows * 3, 0);
        end();
    }
    ~GpuAnalyzerPanel() override {
        if (tex_ && context()) {
            make_current();
            glDeleteTextures(1, &tex_);
        }
    }
    void place(int X, int Y, int W, int H) override { resize(X, Y, W, H); }
    void setFrame(const SpectrumFrame& f) override {
        frame_ = f;
        has_ = true;
        if (!gram_) return;
        const auto& db = f.rawDb.size() == f.avgDb.size() && !f.rawDb.empty() ? f.rawDb : f.avgDb;
        spectrogramRow(db, f.sampleRate, f.fftSize, kCols, kGramMinDb, kGramMaxDb, row_);
        head_ = (head_ + 1) % kRows;
        unsigned char* p = ring_.data() + static_cast<size_t>(head_) * kCols * 3;
        for (int c = 0; c < kCols; ++c) heatColor(row_[static_cast<size_t>(c)], p[c * 3], p[c * 3 + 1], p[c * 3 + 2]);
        pending_ = std::min(pending_ + 1, kRows);
    }
    void setBadge(const std::string& b) override { badge_ = b; }
    void refresh() override { redraw(); }
    // Il doppio clic (schermo intero) va alla finestra che contiene il pannello.
    int handle(int event) override {
        if (event == FL_PUSH && window()) return window()->handle(event);
        return Fl_Gl_Window::handle(event);
    }
    bool gpu() const override { return true; }
    std::string info() const override { return info_; }

    void draw() override {
        if (!valid()) {
            glViewport(0, 0, pixel_w(), pixel_h());
            glMatrixMode(GL_PROJECTION);
            glLoadIdentity();
            glOrtho(0, w(), h(), 0, -1, 1);   // coordinate FLTK: origine in alto a sinistra
            glMatrixMode(GL_MODELVIEW);
            glLoadIdentity();
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_LIGHTING);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glEnable(GL_LINE_SMOOTH);
        }
        if (!context_valid()) {
            // Contesto nuovo (prima volta o ricreato dal sistema): la texture va
            // ricreata e ricaricata tutta.
            const char* ver = reinterpret_cast<const char*>(glGetString(GL_VERSION));
            const char* ren = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
            const char* ven = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
            info_ = std::string(ren ? ren : "?") + " (" + (ven ? ven : "?") + "), OpenGL " + (ver ? ver : "?");
            tex_ = 0;
            glGenTextures(1, &tex_);
            glBindTexture(GL_TEXTURE_2D, tex_);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);   // anello: scorre con le coordinate
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, kCols, kRows, 0, GL_RGB, GL_UNSIGNED_BYTE, ring_.data());
            pending_ = 0;
        }
        glClearColor(12 / 255.0f, 12 / 255.0f, 14 / 255.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        int top = 0;
        const int H = h();
        if (spectrum_ && gram_) {
            const int sh = H * 45 / 100;
            drawSpectrum(0, 0, w(), sh);
            top = sh + 6;
        } else if (spectrum_) {
            drawSpectrum(0, 0, w(), H);
        }
        if (gram_) drawGram(0, top, w(), H - top);
    }

private:
    static void color(int r, int g, int b, float a = 1.0f) { glColor4f(r / 255.0f, g / 255.0f, b / 255.0f, a); }

    void text(const std::string& s, float x, float y, int size) {
        gl_font(FL_HELVETICA, size);
        gl_draw(s.c_str(), x, y);
    }

    void drawSpectrum(int X, int Y, int W, int H) {
        const float px = static_cast<float>(X + 40), py = static_cast<float>(Y + 4);
        const float pw = std::max(1.0f, static_cast<float>(W - 46)), ph = std::max(1.0f, static_cast<float>(H - 22));
        color(20, 20, 23);
        glBegin(GL_QUADS);
        glVertex2f(px, py); glVertex2f(px + pw, py); glVertex2f(px + pw, py + ph); glVertex2f(px, py + ph);
        glEnd();
        auto dbY = [&](float db) { return py + ph * (1.0f - (std::clamp(db, kSpecMinDb, kSpecMaxDb) - kSpecMinDb) / (kSpecMaxDb - kSpecMinDb)); };
        // Griglia.
        glLineWidth(1.0f);
        color(45, 47, 52);
        glBegin(GL_LINES);
        for (float hz : kGridHz) {
            const float gx = px + pw * hzFraction(hz);
            glVertex2f(gx, py); glVertex2f(gx, py + ph);
        }
        for (float d = kSpecMaxDb; d >= kSpecMinDb - 0.1f; d -= 10.0f) {
            glVertex2f(px, dbY(d)); glVertex2f(px + pw, dbY(d));
        }
        glEnd();
        color(140, 140, 145);
        for (size_t i = 0; i < std::size(kGridHz); ++i)
            text(kGridNames[i], std::min(px + pw * hzFraction(kGridHz[i]) - 8.0f, px + pw - 22.0f), py + ph + 15.0f, 11);
        for (float d = kSpecMaxDb; d >= kSpecMinDb - 0.1f; d -= 20.0f) {
            char b[8];
            std::snprintf(b, sizeof b, "%.0f", d);
            text(b, static_cast<float>(X + 6), std::max(dbY(d) + 4.0f, py + 11.0f), 11);
        }
        if (has_ && frame_.fftSize > 0) {
            const unsigned cols = static_cast<unsigned>(std::max(2.0f, pw));
            // Spettro mediato: riempimento sfumato (colore per vertice, interpolato dalla GPU) e linea.
            spectrogramRow(frame_.avgDb, frame_.sampleRate, frame_.fftSize, cols, kSpecMinDb, kSpecMaxDb, col_);
            glBegin(GL_TRIANGLE_STRIP);
            for (unsigned c = 0; c < cols; ++c) {
                const float gx = px + pw * (c + 0.5f) / cols, gy = py + ph * (1.0f - col_[c]);
                color(230, 120, 30, 0.55f);
                glVertex2f(gx, gy);
                color(230, 120, 30, 0.06f);
                glVertex2f(gx, py + ph);
            }
            glEnd();
            glLineWidth(1.6f);
            color(255, 170, 70);
            glBegin(GL_LINE_STRIP);
            for (unsigned c = 0; c < cols; ++c) glVertex2f(px + pw * (c + 0.5f) / cols, py + ph * (1.0f - col_[c]));
            glEnd();
            if (frame_.holdDb.size() == frame_.avgDb.size()) {
                spectrogramRow(frame_.holdDb, frame_.sampleRate, frame_.fftSize, cols, kSpecMinDb, kSpecMaxDb, col_);
                glLineWidth(1.0f);
                color(200, 200, 205, 0.7f);
                glBegin(GL_LINE_STRIP);
                for (unsigned c = 0; c < cols; ++c) glVertex2f(px + pw * (c + 0.5f) / cols, py + ph * (1.0f - col_[c]));
                glEnd();
            }
        }
        color(235, 235, 235);
        text("MASTER", px + 8.0f, py + 18.0f, 15);
        if (has_) {
            color(250, 200, 120);
            text(peaksText(frame_), px + 90.0f, py + 18.0f, 13);
        }
        if (!badge_.empty()) {
            color(230, 120, 30);
            text(badge_, px + pw - 9.0f * static_cast<float>(badge_.size()) - 8.0f, py + 18.0f, 13);
        }
    }

    void drawGram(int X, int Y, int W, int H) {
        const float px = static_cast<float>(X + 40), py = static_cast<float>(Y + 2);
        const float pw = std::max(1.0f, static_cast<float>(W - 46)), ph = std::max(1.0f, static_cast<float>(H - 20));
        glBindTexture(GL_TEXTURE_2D, tex_);
        // Solo le righe nuove dall'ultimo disegno (una o due per frame).
        if (pending_ > 0) {
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            for (int k = pending_ - 1; k >= 0; --k) {
                const int r = (head_ - k + kRows) % kRows;
                glTexSubImage2D(GL_TEXTURE_2D, 0, 0, r, kCols, 1, GL_RGB, GL_UNSIGNED_BYTE,
                                ring_.data() + static_cast<size_t>(r) * kCols * 3);
            }
            pending_ = 0;
        }
        // Riga più recente in alto: la coordinata t scorre con head_ (GL_REPEAT).
        const float tTop = (head_ + 1.0f) / kRows, tBottom = tTop - 1.0f;
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, tTop);    glVertex2f(px, py);
        glTexCoord2f(1.0f, tTop);    glVertex2f(px + pw, py);
        glTexCoord2f(1.0f, tBottom); glVertex2f(px + pw, py + ph);
        glTexCoord2f(0.0f, tBottom); glVertex2f(px, py + ph);
        glEnd();
        glDisable(GL_TEXTURE_2D);
        color(140, 140, 145);
        glLineWidth(1.0f);
        glBegin(GL_LINES);
        for (float hz : kGridHz) {
            const float gx = px + pw * hzFraction(hz);
            glVertex2f(gx, py + ph); glVertex2f(gx, py + ph + 4.0f);
        }
        glEnd();
        for (size_t i = 0; i < std::size(kGridHz); ++i)
            text(kGridNames[i], std::min(px + pw * hzFraction(kGridHz[i]) - 8.0f, px + pw - 22.0f), py + ph + 16.0f, 11);
        // Tempo: adesso in alto, secondi indietro verso il basso (a 30 righe/s).
        char b[16];
        text("ora", static_cast<float>(X + 6), py + 12.0f, 11);
        std::snprintf(b, sizeof b, "-%ds", kRows / 30);
        text(b, static_cast<float>(X + 6), py + ph - 2.0f, 11);
    }

    bool spectrum_, gram_;
    SpectrumFrame frame_;
    bool has_ = false;
    std::string badge_, info_;
    std::vector<unsigned char> ring_;   // copia della texture (per ricaricarla se il contesto cambia)
    std::vector<float> row_, col_;
    int head_ = 0, pending_ = 0;
    GLuint tex_ = 0;
};
#endif

} // namespace

// ---------------------------------------------------------------------------
// Stato del concerto (riga in alto)
// ---------------------------------------------------------------------------
class SecondStatusView : public Fl_Widget {
public:
    SecondStatusView(int X, int Y, int W, int H) : Fl_Widget(X, Y, W, H) {}
    void setStatus(const SecondScreenStatus& s) {
        st_ = s;
        redraw();
    }
    void draw() override {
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
        fl_color(st_.recording ? fl_rgb_color(170, 30, 30) : fl_rgb_color(36, 36, 40));
        fl_rectf(recX, recY, recW, recH);
        fl_color(fl_rgb_color(240, 240, 240));
        fl_font(FL_HELVETICA_BOLD, smallText);
        fl_draw(st_.rec.c_str(), recX, recY, recW, recH, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
        // Brano e scena a sinistra, base e click al centro.
        const int lw = w() - recW - 40;
        fl_color(fl_rgb_color(230, 120, 30));
        fl_font(FL_HELVETICA_BOLD, big);
        fl_draw(st_.song.c_str(), x() + 12, y() + 4, lw * 55 / 100, H * 50 / 100, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
        fl_color(fl_rgb_color(200, 200, 205));
        fl_font(FL_HELVETICA, smallText);
        fl_draw((st_.scene + "    " + st_.next).c_str(), x() + 12, y() + H * 52 / 100, lw * 55 / 100, H * 44 / 100,
                FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
        const int mx = x() + 12 + lw * 57 / 100, mw = lw * 43 / 100;
        fl_font(FL_HELVETICA_BOLD, smallText + 2);
        fl_color(fl_rgb_color(235, 235, 235));
        fl_draw(st_.player.c_str(), mx, y() + 4, mw, H * 50 / 100, FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
        fl_font(FL_HELVETICA, smallText);
        fl_color(st_.engineRunning ? fl_rgb_color(200, 200, 205) : fl_rgb_color(230, 120, 30));
        fl_draw(st_.engineRunning ? st_.click.c_str() : "MOTORE AUDIO FERMO", mx, y() + H * 52 / 100, mw, H * 44 / 100,
                FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_CLIP);
    }

private:
    SecondScreenStatus st_;
};

// ---------------------------------------------------------------------------
// Finestra
// ---------------------------------------------------------------------------
bool SecondScreenWindow::gpuCompiled() {
#if ZL8_HAVE_GPU
    return true;
#else
    return false;
#endif
}

bool SecondScreenWindow::gpuAvailable() {
#if ZL8_HAVE_GPU
    return Fl_Gl_Window::can_do(FL_RGB | FL_DOUBLE) != 0;
#else
    return false;
#endif
}

SecondScreenWindow::SecondScreenWindow(int X, int Y, int W, int H, const SecondScreenSettings& s)
    : Fl_Double_Window(X, Y, W, H, "ZOOM L-8 ADVANCED - Secondo monitor"), settings_(s) {
    color(fl_rgb_color(16, 16, 18));
    if (settings_.status) status_ = new SecondStatusView(0, 0, W, 80);
    if (settings_.meters) {
        busMeters_ = new LevelMeterBank(0, 0, W, H);
        busMeters_->setMaxBarWidth(48);
        inMeters_ = new LevelMeterBank(0, 0, W, H);
        inMeters_->setMaxBarWidth(40);
    }
    if (wantsSpectrum()) {
#if ZL8_HAVE_GPU
        if (settings_.gpu && gpuAvailable())
            analyzer_ = new GpuAnalyzerPanel(0, 0, W, H, settings_.spectrum, settings_.spectrogram);
#endif
        if (!analyzer_) analyzer_ = new CpuAnalyzerPanel(0, 0, W, H, settings_.spectrum, settings_.spectrogram);
    }
    end();
    std::array<std::string, kMonitorBuses> mons;
    for (unsigned b = 0; b < kMonitorBuses; ++b) mons[b] = "MON " + std::to_string(b + 1);
    setChannels({}, mons);
    size_range(480, 320);
    resizable(this);
    layout();
}

SecondScreenWindow::~SecondScreenWindow() {
    // I pannelli sono figli della finestra (li elimina Fl_Group); il pannello
    // CPU non è un widget: va eliminato a parte.
    if (analyzer_ && !analyzer_->gpu()) delete analyzer_;
}

void SecondScreenWindow::resize(int X, int Y, int W, int H) {
    Fl_Double_Window::resize(X, Y, W, H);
    layout();
}

void SecondScreenWindow::layout() {
    const int W = w(), H = h(), pad = 8;
    int top = 0;
    if (status_) {
        const int sh = std::clamp(H / 9, 64, 130);
        status_->resize(0, 0, W, sh);
        top = sh;
    }
    const int bodyY = top + pad, bodyH = std::max(40, H - top - 2 * pad);
    int ax = pad, aw = W - 2 * pad;
    if (busMeters_) {
        // Meter a sinistra (tutta la larghezza se non ci sono analizzatori).
        const int mw = analyzer_ ? std::max(300, W * 38 / 100) : W - 2 * pad;
        const int bh = bodyH * 52 / 100;
        busMeters_->resize(pad, bodyY, mw, bh);
        inMeters_->resize(pad, bodyY + bh + pad, mw, bodyH - bh - pad);
        ax = pad + mw + pad;
        aw = W - ax - pad;
    }
    if (analyzer_) analyzer_->place(ax, bodyY, std::max(40, aw), bodyH);
    redraw();
}

void SecondScreenWindow::setChannels(const std::vector<std::string>& inputs,
                                     const std::array<std::string, kMonitorBuses>& monitors) {
    inNames_ = inputs;
    monNames_ = monitors;
    if (!busMeters_) return;
    // Nomi corti: sotto colonne strette i nomi lunghi si sovrapporrebbero.
    auto shortName = [](const std::string& n, size_t max) {
        if (n.size() <= max) return n;
        size_t cut = max;
        while (cut > 0 && (static_cast<unsigned char>(n[cut]) & 0xC0) == 0x80) --cut;  // non spezzare un carattere UTF-8
        return n.substr(0, cut);
    };
    std::vector<std::string> bus = {"MST L", "MST R"};
    for (unsigned b = 0; b < kMonitorBuses; ++b) {
        const std::string n = monitors[b].empty() || monitors[b].size() > 6 ? "MON" + std::to_string(b + 1) : monitors[b];
        bus.push_back(n + " L");
        bus.push_back(n + " R");
    }
    busMeters_->setChannels(bus);
    std::vector<std::string> in;
    for (const auto& n : inputs) {
        // Ingressi MASTER L/R dello L-8 (non il Master del software).
        if (n.rfind("MASTER ", 0) == 0) in.push_back("L-8 " + n.substr(7));
        else in.push_back(shortName(n, 7));
    }
    inMeters_->setChannels(in.empty() ? std::vector<std::string>{"-"} : in);
}

void SecondScreenWindow::meterMaster(unsigned side, float peak, float rms, bool clip, float dt) {
    if (busMeters_ && side < 2) busMeters_->update(side, peak, rms, clip, dt);
}

void SecondScreenWindow::meterMonitor(unsigned bus, unsigned side, float peak, float rms, bool clip, float dt) {
    if (busMeters_ && bus < kMonitorBuses && side < 2) busMeters_->update(2 + bus * 2 + side, peak, rms, clip, dt);
}

void SecondScreenWindow::meterInput(unsigned ch, float peak, float rms, bool clip, float dt) {
    if (inMeters_ && ch < inNames_.size()) inMeters_->update(ch, peak, rms, clip, dt);
}

void SecondScreenWindow::setSpectrum(const SpectrumFrame& f) {
    if (analyzer_) analyzer_->setFrame(f);
}

void SecondScreenWindow::setStatus(const SecondScreenStatus& s) {
    if (status_) status_->setStatus(s);
    if (analyzer_) analyzer_->setBadge(s.engineRunning ? "" : "MOTORE FERMO");
}

void SecondScreenWindow::refresh() {
    if (!shown()) return;
    if (busMeters_) {
        busMeters_->redraw();
        inMeters_->redraw();
    }
    if (analyzer_) analyzer_->refresh();
}

bool SecondScreenWindow::gpuActive() const { return analyzer_ && analyzer_->gpu(); }

std::string SecondScreenWindow::gpuInfo() const { return analyzer_ ? analyzer_->info() : std::string(); }

int SecondScreenWindow::handle(int event) {
    // Doppio clic: schermo intero sì/no (per spostarla a mano su un altro schermo).
    if (event == FL_PUSH && Fl::event_clicks() > 0 && Fl::event_button() == FL_LEFT_MOUSE) {
        if (fullscreen_active()) fullscreen_off();
        else fullscreen();
        return 1;
    }
    // Esc non chiude la finestra (sul palco sarebbe un incidente).
    if (event == FL_SHORTCUT && Fl::event_key() == FL_Escape) return 1;
    return Fl_Double_Window::handle(event);
}

} // namespace zl8::gui
