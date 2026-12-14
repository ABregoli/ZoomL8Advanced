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
    fl_push_clip(x(), y(), w(), h());
    drawBars();
    fl_pop_clip();
}

void LevelMeterBank::drawBars() {
    const int labelH = 18, clipH = 10, pad = 6, scaleW = 30;
    const int n = static_cast<int>(ch_.size());
    // Le colonne si restringono per stare sempre nel widget.
    const int colW = std::max(2, (w() - scaleW - pad) / n);
    const int barW = std::max(1, std::min(28, colW - (colW > 10 ? 6 : 1)));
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
        fl_color(fl_rgb_color(210, 210, 210));
        fl_font(FL_HELVETICA, 10);
        fl_draw(c.name.c_str(), x() + scaleW + i * colW, bottom + 3, colW, labelH, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
    }
}

} // namespace zl8::gui
