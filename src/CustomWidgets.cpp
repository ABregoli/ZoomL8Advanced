// ZOOM L-8 ADVANCED - controlli grafici personalizzati in stile Zoom L-8.
// Fase 1: tema scuro dell'applicazione.
// Fase 3 e 10: fader, manopole, LED, VU/peak meter derivati dalle classi FLTK.
#include "GuiApp.h"

#include <FL/Fl.H>

#include <cstdio>

namespace zl8::gui {

void applyL8Theme() {
    Fl::scheme("gtk+");
    // Pannello antracite simile alla superficie del mixer.
    Fl::background(38, 39, 42);
    Fl::background2(24, 25, 27);
    Fl::foreground(225, 225, 225);
    Fl::set_color(FL_SELECTION_COLOR, 230, 120, 30); // arancio dei LED/tasti accesi
}

} // namespace zl8::gui

// ---------------------------------------------------------------------------
// LevelMeterBank
// ---------------------------------------------------------------------------
#include <FL/fl_draw.H>

#include <algorithm>
#include <cmath>

namespace zl8::gui {

namespace {
constexpr float kMinDb = -60.0f;
constexpr float kHoldSec = 1.5f;
constexpr float kFallDbPerSec = 26.0f; // decadimento del picco (simile a PPM)

float linToDb(float v) { return v > 1e-6f ? 20.0f * std::log10(v) : -120.0f; }
} // namespace

LevelMeterBank::LevelMeterBank(int x, int y, int w, int h, const char* label) : Fl_Widget(x, y, w, h, label) {
    box(FL_FLAT_BOX);
    color(fl_rgb_color(16, 16, 18));
}

void LevelMeterBank::setChannels(const std::vector<std::string>& names) {
    ch_.assign(names.size(), Ch{});
    for (size_t i = 0; i < names.size(); ++i) ch_[i].name = names[i];
    redraw();
}

void LevelMeterBank::update(size_t i, float peak, float rms, bool clip, float dt) {
    if (i >= ch_.size()) return;
    Ch& c = ch_[i];
    const float p = linToDb(peak);
    c.peakDb = std::max(p, c.peakDb - kFallDbPerSec * dt);
    if (p >= c.holdDb) {
        c.holdDb = p;
        c.holdTime = 0;
    } else if ((c.holdTime += dt) > kHoldSec) {
        c.holdDb = std::max(c.peakDb, c.holdDb - kFallDbPerSec * dt);
    }
    c.rmsDb = linToDb(rms);
    c.clip = clip;
}

void LevelMeterBank::draw() {
    draw_box();
    if (ch_.empty()) return;
    // Con molti canali in poco spazio le colonne non devono uscire dal widget.
    fl_push_clip(x(), y(), w(), h());
    drawBars();
    fl_pop_clip();
}

void LevelMeterBank::drawBars() {
    const int labelH = compact_ ? 0 : 18, clipH = 10, pad = compact_ ? 3 : 6, scaleW = compact_ ? 0 : 30;
    const int n = static_cast<int>(ch_.size());
    // Le colonne si restringono (fino a 1 px) per stare sempre nel widget:
    // con al massimo 32 canali bastano 32 px, quindi nessun canale resta nascosto.
    const int colW = std::max(1, (w() - scaleW - pad) / n);
    const int barW = compact_ ? std::max(1, colW - (colW > 4 ? 2 : 0))
                              : std::max(1, std::min(28, colW - (colW > 10 ? 6 : 1)));
    const int top = y() + pad + clipH + 4;
    // Widget molto basso: barra di almeno 10 px, con bottom sempre sotto top
    // (scala e LED usano gli stessi riferimenti; l'eccedenza viene ritagliata).
    const int bottom = std::max(y() + h() - labelH - pad, top + 10);
    const int barH = bottom - top;
    auto yOf = [&](float db) {
        const float t = std::clamp((db - kMinDb) / -kMinDb, 0.0f, 1.0f);
        return bottom - static_cast<int>(t * barH);
    };

    // Scala in dB.
    fl_font(FL_HELVETICA, 10);
    for (float db : {0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f}) {
        if (compact_) break;
        const int yy = yOf(db);
        fl_color(fl_rgb_color(70, 70, 74));
        fl_line(x() + scaleW - 4, yy, x() + w() - pad, yy);
        fl_color(fl_rgb_color(150, 150, 150));
        char buf[8];
        std::snprintf(buf, sizeof buf, "%d", static_cast<int>(db));
        fl_draw(buf, x() + 2, yy - 6, scaleW - 8, 12, FL_ALIGN_RIGHT);
    }

    for (int i = 0; i < n; ++i) {
        const Ch& c = ch_[static_cast<size_t>(i)];
        const int bx = x() + scaleW + i * colW + (colW - barW) / 2;
        fl_rectf(bx, top, barW, barH, fl_rgb_color(30, 30, 33));
        // Segmenti a LED: verde fino a -18, giallo fino a -6, rosso sopra.
        const int segH = 4;
        for (int yy = bottom - segH; yy >= top; yy -= segH + 1) {
            const float db = kMinDb + (static_cast<float>(bottom - yy) / barH) * -kMinDb;
            if (db > c.peakDb) break;
            Fl_Color col = db > -6 ? fl_rgb_color(235, 50, 40) : db > -18 ? fl_rgb_color(235, 200, 40) : fl_rgb_color(60, 200, 80);
            fl_rectf(bx, yy, barW, segH, col);
        }
        // RMS come tacca bianca, peak hold come linea arancio.
        if (c.rmsDb > kMinDb) fl_rectf(bx, yOf(c.rmsDb), barW, 2, fl_rgb_color(230, 230, 230));
        if (c.holdDb > kMinDb) fl_rectf(bx, yOf(c.holdDb), barW, 2, fl_rgb_color(240, 130, 30));
        // LED di clip.
        fl_rectf(bx, y() + pad, barW, clipH, c.clip ? fl_rgb_color(255, 30, 30) : fl_rgb_color(60, 20, 20));
        if (compact_) continue;
        fl_color(fl_rgb_color(210, 210, 210));
        fl_font(FL_HELVETICA, 10);
        fl_draw(c.name.c_str(), x() + scaleW + i * colW, bottom + 3, colW, labelH, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
    }
}

} // namespace zl8::gui

// ---------------------------------------------------------------------------
// Fase 3: L8Fader, PanKnob, LitButton
// ---------------------------------------------------------------------------
namespace zl8::gui {

namespace {
const Fl_Color kPanelText = fl_rgb_color(200, 200, 200);
const Fl_Color kSlot = fl_rgb_color(8, 8, 9);
constexpr float kFaderMarks[] = {10, 5, 0, -5, -10, -20, -30, -40, -50, kFaderMinDb};
} // namespace

L8Fader::L8Fader(int x, int y, int w, int h, const char* label) : Fl_Valuator(x, y, w, h, label) {
    bounds(0.0, 1.0);
    value(faderDbToPos(0.0f));
    box(FL_NO_BOX);
}

int L8Fader::slotTop() const { return y() + 16; }
int L8Fader::slotBottom() const { return y() + h() - 16; }

void L8Fader::draw() {
    fl_push_clip(x(), y(), w(), h());
    fl_rectf(x(), y(), w(), h(), parent() ? parent()->color() : FL_BACKGROUND_COLOR);
    const int top = slotTop(), bottom = slotBottom();
    const int cx = x() + w() * 3 / 5;
    // Scala in dB a sinistra della fessura.
    fl_font(FL_HELVETICA, 10);
    for (float db : kFaderMarks) {
        const int yy = bottom - static_cast<int>(faderDbToPos(db) * (bottom - top));
        fl_color(db == 0.0f ? fl_rgb_color(240, 130, 30) : fl_rgb_color(120, 120, 124));
        fl_line(cx - 14, yy, cx - 7, yy);
        char buf[8];
        if (db <= kFaderMinDb) std::snprintf(buf, sizeof buf, "-\xE2\x88\x9E");
        else std::snprintf(buf, sizeof buf, db > 0 ? "+%d" : "%d", static_cast<int>(db));
        fl_color(kPanelText);
        fl_draw(buf, x(), yy - 6, cx - x() - 16, 12, FL_ALIGN_RIGHT);
    }
    // Fessura.
    fl_rectf(cx - 3, top, 6, bottom - top, kSlot);
    // Cursore: tappo nero con linea bianca centrale, come lo L-8.
    const int capH = 30, capW = std::min(w() - (cx - x()) + 18, 34);
    const int capY = bottom - static_cast<int>(value() * (bottom - top)) - capH / 2;
    const int capX = cx - capW / 2;
    fl_rectf(capX + 2, capY + 3, capW, capH, fl_rgb_color(5, 5, 5)); // ombra
    fl_rectf(capX, capY, capW, capH, fl_rgb_color(48, 48, 52));
    fl_rectf(capX, capY, capW, capH / 2, fl_rgb_color(62, 62, 66));
    fl_color(fl_rgb_color(20, 20, 22));
    fl_rect(capX, capY, capW, capH);
    fl_rectf(capX + 2, capY + capH / 2 - 1, capW - 4, 3, fl_rgb_color(235, 235, 235));
    if (Fl::focus() == this) {
        fl_color(fl_rgb_color(240, 130, 30));
        fl_rect(capX - 1, capY - 1, capW + 2, capH + 2);
    }
    fl_pop_clip();
}

int L8Fader::handle(int event) {
    const int range = std::max(1, slotBottom() - slotTop());
    switch (event) {
    case FL_PUSH:
        if (Fl::event_clicks()) { // doppio clic: 0 dB
            Fl::event_clicks(0);
            handle_drag(clamp(faderDbToPos(0.0f)));
            handle_release();
            return 1;
        }
        dragStartY_ = Fl::event_y();
        dragStartValue_ = value();
        dragFine_ = (Fl::event_state() & FL_SHIFT) != 0;
        handle_push();
        take_focus();
        return 1;
    case FL_DRAG: {
        const bool fine = (Fl::event_state() & FL_SHIFT) != 0;
        if (fine != dragFine_) { // cambio di Shift: riparte dalla posizione attuale, niente salti
            dragFine_ = fine;
            dragStartValue_ = value();
            dragStartY_ = Fl::event_y();
        }
        const double scale = fine ? 0.2 : 1.0;
        handle_drag(clamp(dragStartValue_ + scale * (dragStartY_ - Fl::event_y()) / range));
        return 1;
    }
    case FL_RELEASE:
        handle_release();
        return 1;
    case FL_MOUSEWHEEL:
        handle_drag(clamp(value() - Fl::event_dy() * 0.01));
        return 1;
    case FL_KEYBOARD:
        if (Fl::event_key() == FL_Up || Fl::event_key() == FL_Down) {
            handle_drag(clamp(value() + (Fl::event_key() == FL_Up ? 0.01 : -0.01)));
            return 1;
        }
        return 0;
    case FL_FOCUS:
    case FL_UNFOCUS:
        redraw();
        return 1;
    case FL_ENTER:
    case FL_LEAVE:
        return 1;
    default:
        return Fl_Valuator::handle(event);
    }
}

PanKnob::PanKnob(int x, int y, int w, int h, const char* label) : Fl_Valuator(x, y, w, h, label) {
    bounds(-1.0, 1.0);
    value(0.0);
    box(FL_NO_BOX);
}

void PanKnob::draw() {
    fl_rectf(x(), y(), w(), h(), parent() ? parent()->color() : FL_BACKGROUND_COLOR);
    const int d = std::min(w(), h()) - 6;
    const int cx = x() + w() / 2, cy = y() + h() / 2;
    const int r = d / 2;
    // Arco della scala: -135° .. +135°.
    fl_color(fl_rgb_color(90, 90, 94));
    fl_arc(cx - r - 3, cy - r - 3, d + 6, d + 6, -45, 225);
    fl_color(fl_rgb_color(30, 30, 32));
    fl_pie(cx - r, cy - r, d, d, 0, 360);
    fl_color(fl_rgb_color(70, 70, 74));
    fl_pie(cx - r + 3, cy - r + 3, d - 6, d - 6, 0, 360);
    const double ang = (value() * 135.0 - 90.0) * 3.14159265358979 / 180.0;
    fl_color(fl_rgb_color(240, 240, 240));
    fl_line_style(FL_SOLID, 3);
    fl_line(cx + static_cast<int>(std::cos(ang) * r * 0.2), cy + static_cast<int>(std::sin(ang) * r * 0.2),
            cx + static_cast<int>(std::cos(ang) * (r - 3)), cy + static_cast<int>(std::sin(ang) * (r - 3)));
    fl_line_style(0);
}

int PanKnob::handle(int event) {
    switch (event) {
    case FL_PUSH:
        if (Fl::event_clicks()) {
            Fl::event_clicks(0);
            handle_drag(0.0);
            handle_release();
            return 1;
        }
        dragStartY_ = Fl::event_y();
        dragStartValue_ = value();
        handle_push();
        return 1;
    case FL_DRAG:
        handle_drag(clamp(dragStartValue_ + (dragStartY_ - Fl::event_y()) / 100.0));
        return 1;
    case FL_RELEASE:
        handle_release();
        return 1;
    case FL_MOUSEWHEEL:
        handle_drag(clamp(value() - Fl::event_dy() * 0.05));
        return 1;
    case FL_ENTER:
    case FL_LEAVE:
        return 1;
    default:
        return Fl_Valuator::handle(event);
    }
}

LitButton::LitButton(int x, int y, int w, int h, const char* label, Fl_Color litColor)
    : Fl_Button(x, y, w, h, label), lit_(litColor) {
    type(FL_TOGGLE_BUTTON);
    labelsize(12);
    labelfont(FL_HELVETICA_BOLD);
    clear_visible_focus();
}

void LitButton::draw() {
    const bool on = value() != 0;
    fl_rectf(x(), y(), w(), h(), fl_rgb_color(18, 18, 20));
    fl_rectf(x() + 2, y() + 2, w() - 4, h() - 4, on ? lit_ : fl_rgb_color(52, 52, 56));
    if (on) { // alone luminoso
        fl_color(fl_color_average(lit_, FL_WHITE, 0.6f));
        fl_rect(x() + 2, y() + 2, w() - 4, h() - 4);
    }
    fl_color(on ? fl_rgb_color(20, 20, 20) : fl_rgb_color(190, 190, 190));
    fl_font(labelfont(), labelsize());
    fl_draw(label(), x(), y(), w(), h(), FL_ALIGN_CENTER);
}


// ---------------------------------------------------------------------------
// SpectrumView (Fase 4)
// ---------------------------------------------------------------------------
namespace {
const float kLogSpan = std::log10(kSpectrumMaxHz / kSpectrumMinHz);

std::string hzText(float hz) {
    char b[32];
    // 999,5 Hz e oltre arrotonderebbero a "1000 Hz": già in kHz.
    if (hz >= 999.5f) std::snprintf(b, sizeof b, hz >= 9995.0f ? "%.1f kHz" : "%.2f kHz", hz / 1000.0f);
    else std::snprintf(b, sizeof b, "%.0f Hz", hz);
    return b;
}
} // namespace

SpectrumView::SpectrumView(int x, int y, int w, int h, const char* label) : Fl_Widget(x, y, w, h, label) {
    box(FL_FLAT_BOX);
    color(fl_rgb_color(14, 15, 17));
}

bool SpectrumView::setFrame(const SpectrumFrame& f) {
    if (hasFrame_ && f.serial == frame_.serial && f.fftSize == frame_.fftSize) return false;
    frame_ = f;
    hasFrame_ = f.valid;
    redraw();
    return true;
}

void SpectrumView::clearFrame() {
    if (!hasFrame_) return;
    hasFrame_ = false;
    redraw();
}

float SpectrumView::hzToX(float hz) const {
    hz = std::clamp(hz, kSpectrumMinHz, kSpectrumMaxHz);
    return plotX() + plotW() * std::log10(hz / kSpectrumMinHz) / kLogSpan;
}
float SpectrumView::xToHz(float px) const {
    return kSpectrumMinHz * std::pow(10.0f, kLogSpan * (px - plotX()) / plotW());
}
float SpectrumView::dbToY(float db) const {
    const float t = (std::clamp(db, minDb_, maxDb_) - minDb_) / (maxDb_ - minDb_);
    return plotY() + plotH() * (1.0f - t);
}
float SpectrumView::yToDb(float py) const {
    return minDb_ + (maxDb_ - minDb_) * (1.0f - (py - plotY()) / plotH());
}

// Valore di una colonna di pixel: massimo dei bin che vi cadono o, alle basse
// frequenze (meno di un bin per pixel), interpolazione lineare.
float SpectrumView::binValue(const std::vector<float>& db, float f0, float f1) const {
    const float binHz = static_cast<float>(frame_.sampleRate) / frame_.fftSize;
    const float b0 = f0 / binHz, b1 = f1 / binHz;
    const int last = static_cast<int>(db.size()) - 1;
    if (b1 - b0 < 1.0f) {
        const float b = 0.5f * (b0 + b1);
        const int k = std::clamp(static_cast<int>(b), 0, last - 1);
        const float t = std::clamp(b - k, 0.0f, 1.0f);
        return db[k] + (db[k + 1] - db[k]) * t;
    }
    const int k0 = std::clamp(static_cast<int>(std::ceil(b0)), 0, last);
    const int k1 = std::clamp(static_cast<int>(b1), k0, last);
    float v = db[k0];
    for (int k = k0 + 1; k <= k1; ++k) v = std::max(v, db[k]);
    return v;
}

void SpectrumView::draw() {
    draw_box();
    fl_push_clip(x(), y(), w(), h());
    const int px = plotX(), py = plotY(), pw = plotW(), ph = plotH();
    fl_font(FL_HELVETICA, compact_ ? 9 : 11);

    // Griglia: decadi e 2/5, righe ogni 20 dB (10 dB se c'è spazio).
    static const float marks[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
    static const char* names[] = {"20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"};
    for (size_t i = 0; i < std::size(marks); ++i) {
        const int gx = static_cast<int>(hzToX(marks[i]));
        fl_color(fl_rgb_color(40, 42, 46));
        fl_line(gx, py, gx, py + ph);
        fl_color(fl_rgb_color(130, 130, 135));
        if (i + 1 < std::size(marks) || !compact_)
            fl_draw(names[i], gx - 20, py + ph, 40, compact_ ? 12 : 16, FL_ALIGN_CENTER);
    }
    const float step = ph > 220 ? 10.0f : 20.0f;
    for (float d = maxDb_; d >= minDb_ - 0.1f; d -= step) {
        const int gy = static_cast<int>(dbToY(d));
        fl_color(fl_rgb_color(40, 42, 46));
        fl_line(px, gy, px + pw, gy);
        if (!compact_) {
            char b[16];
            std::snprintf(b, sizeof b, "%.0f", d);
            fl_color(fl_rgb_color(130, 130, 135));
            fl_draw(b, x() + 1, gy - 7, 30, 14, FL_ALIGN_RIGHT);
        }
    }

    if (hasFrame_ && frame_.fftSize > 0 && !frame_.avgDb.empty()) {
        fl_push_clip(px, py, pw, ph);
        // Spettro mediato: area riempita + bordo.
        std::vector<int> ys(static_cast<size_t>(pw));
        for (int i = 0; i < pw; ++i) {
            const float v = binValue(frame_.avgDb, xToHz(static_cast<float>(px + i)), xToHz(static_cast<float>(px + i + 1)));
            ys[static_cast<size_t>(i)] = static_cast<int>(dbToY(v));
        }
        fl_color(fl_rgb_color(120, 60, 15));
        for (int i = 0; i < pw; ++i) fl_yxline(px + i, py + ph, ys[static_cast<size_t>(i)]);
        fl_color(fl_rgb_color(245, 140, 40));
        fl_begin_line();
        for (int i = 0; i < pw; ++i) fl_vertex(px + i, ys[static_cast<size_t>(i)]);
        fl_end_line();
        // Peak hold.
        if (showHold_ && frame_.holdDb.size() == frame_.avgDb.size()) {
            fl_color(fl_rgb_color(235, 215, 90));
            fl_begin_line();
            for (int i = 0; i < pw; ++i) {
                const float v = binValue(frame_.holdDb, xToHz(static_cast<float>(px + i)), xToHz(static_cast<float>(px + i + 1)));
                fl_vertex(px + i, dbToY(v));
            }
            fl_end_line();
        }
        drawOverlay();
        // Frequenze dominanti: marcatori e testo.
        const size_t shown = std::min<size_t>(frame_.peaks.size(), compact_ ? 1 : 3);
        for (size_t i = 0; i < frame_.peaks.size() && i < 5; ++i) {
            const auto& p = frame_.peaks[i];
            const int mx = static_cast<int>(hzToX(p.hz)), my = static_cast<int>(dbToY(p.db));
            fl_color(i == 0 ? fl_rgb_color(255, 255, 255) : fl_rgb_color(170, 200, 255));
            fl_polygon(mx - 4, my - 9, mx + 4, my - 9, mx, my - 3);
        }
        fl_pop_clip();
        for (size_t i = 0; i < shown; ++i) {
            const auto& p = frame_.peaks[i];
            char b[48];
            std::snprintf(b, sizeof b, "%s  %.1f dB", hzText(p.hz).c_str(), p.db);
            fl_color(i == 0 ? fl_rgb_color(255, 255, 255) : fl_rgb_color(170, 200, 255));
            fl_draw(b, px + pw - 150, py + 2 + static_cast<int>(i) * (compact_ ? 11 : 14), 146, 14, FL_ALIGN_RIGHT);
        }
    } else {
        drawOverlay();
    }

    fl_font(FL_HELVETICA_BOLD, compact_ ? 11 : 13);
    if (!title_.empty()) {
        fl_color(fl_rgb_color(230, 230, 230));
        fl_draw(title_.c_str(), px + 4, py + 2, pw / 2, 16, FL_ALIGN_LEFT);
    }
    if (!badge_.empty()) {
        fl_color(fl_rgb_color(240, 130, 30));
        fl_draw(badge_.c_str(), px, py + 2, pw, 16, FL_ALIGN_CENTER);
    }
    fl_pop_clip();
}

} // namespace zl8::gui
