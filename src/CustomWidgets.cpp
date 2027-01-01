// ZOOM L-8 ADVANCED - controlli grafici personalizzati in stile Zoom L-8.
// Fase 1: tema scuro dell'applicazione.
// Fase 3 e 10: fader, manopole, LED, VU/peak meter derivati dalle classi FLTK.
#include "GuiApp.h"

#include <qrcodegen.hpp>

#include <FL/Fl_Input_.H>
#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstdio>

namespace zl8::gui {

namespace {
/**
 * @brief Sceglie il raggio degli angoli di un controllo.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @return Raggio in pixel, 0 per i controlli minuscoli.
 */
int cornerRadius(int w, int h)
{
    const int m = std::min(w, h);
    return m >= 18 ? 4 : m >= 10 ? 2
                                 : 0;
}

/**
 * @brief Disegna un rettangolo con angoli arrotondati e bordo sottile.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param fill Colore interno.
 * @param stroke Colore del bordo.
 */
void drawRounded(int x, int y, int w, int h, Fl_Color fill, Fl_Color stroke)
{
    if(w <= 0 || h <= 0){
        return;
    }
    const int r = cornerRadius(w, h);
    fl_color(fill);
    if(r == 0){
        fl_rectf(x, y, w, h);
        fl_color(stroke);
        fl_rect(x, y, w, h);
        return;
    }
    fl_rounded_rectf(x, y, w, h, r);
    fl_color(stroke);
    fl_rounded_rect(x, y, w, h, r);
}

/**
 * @brief Schiarisce un colore.
 * @param c Colore di partenza.
 * @param amount Quantità di bianco, da 0 a 1.
 * @return Colore schiarito, attenuato se il widget è disattivato.
 */
Fl_Color raised(Fl_Color c, float amount)
{
    return Fl::box_color(fl_color_average(FL_WHITE, c, amount));
}

/**
 * @brief Riquadro dei controlli da premere (pulsanti, menu a tendina).
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param c Colore del widget.
 */
void fluentUpBox(int x, int y, int w, int h, Fl_Color c)
{
    drawRounded(x, y, w, h, raised(c, 0.10f), raised(c, 0.20f));
}

/**
 * @brief Riquadro dei controlli premuti, dei campi di testo e degli elenchi.
 *
 * I campi di testo (larghi e bassi) hanno la riga inferiore più chiara, come in Windows 11.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param c Colore del widget.
 */
void fluentDownBox(int x, int y, int w, int h, Fl_Color c)
{
    drawRounded(x, y, w, h, Fl::box_color(c), raised(c, 0.18f));
    if(h >= 18 && h <= 40 && w > 2 * h){
        fl_color(raised(c, 0.45f));
        fl_xyline(x + 4, y + h - 1, x + w - 5);
    }
}

/**
 * @brief Cornice senza riempimento.
 * @param x Coordinata sinistra in pixel.
 * @param y Coordinata superiore in pixel.
 * @param w Larghezza in pixel.
 * @param h Altezza in pixel.
 * @param c Colore del widget.
 */
void fluentFrame(int x, int y, int w, int h, Fl_Color c)
{
    const int r = cornerRadius(w, h);
    fl_color(raised(c, 0.20f));
    if(r == 0){
        fl_rect(x, y, w, h);
        return;
    }
    fl_rounded_rect(x, y, w, h, r);
}
}  // namespace

void applyL8Theme()
{
    // I riquadri dello schema "gtk+" vengono sostituiti prima di attivarlo: FLTK li
    // ricopia in FL_UP_BOX, FL_DOWN_BOX... ogni volta che ricarica lo schema (anche
    // in show(argc, argv)), quindi il tema resta valido. Stessi margini di "gtk+",
    // così testi e controlli restano dove sono.
    Fl::set_boxtype(_FL_GTK_UP_BOX, fluentUpBox, 2, 2, 4, 4);
    Fl::set_boxtype(_FL_GTK_DOWN_BOX, fluentDownBox, 2, 2, 4, 4);
    Fl::set_boxtype(_FL_GTK_THIN_UP_BOX, fluentUpBox, 1, 1, 2, 2);
    Fl::set_boxtype(_FL_GTK_THIN_DOWN_BOX, fluentDownBox, 1, 1, 2, 2);
    Fl::set_boxtype(_FL_GTK_UP_FRAME, fluentFrame, 2, 2, 4, 4);
    Fl::set_boxtype(_FL_GTK_DOWN_FRAME, fluentFrame, 2, 2, 4, 4);
    Fl::set_boxtype(_FL_GTK_THIN_UP_FRAME, fluentFrame, 1, 1, 2, 2);
    Fl::set_boxtype(_FL_GTK_THIN_DOWN_FRAME, fluentFrame, 1, 1, 2, 2);
    Fl::scheme("gtk+");
    Fl::box_border_radius_max(8);  // riquadri FL_RFLAT_BOX
    Fl::menu_linespacing(8);       // voci dei menu più distanziate
    Fl::background(32, 32, 32);
    Fl::background2(28, 28, 28);
    Fl::foreground(240, 240, 240);
    Fl::set_color(FL_SELECTION_COLOR, 230, 120, 30);  // arancio dei LED/tasti accesi
#ifdef _WIN32
    // Carattere di Windows. Il "grassetto" è la variante Semibold, che è una
    // famiglia a sé: per questo il nome inizia con uno spazio e non con 'B'.
    Fl::set_font(FL_HELVETICA, " Segoe UI");
    Fl::set_font(FL_HELVETICA_BOLD, " Segoe UI Semibold");
    Fl::set_font(FL_HELVETICA_ITALIC, "ISegoe UI");
    Fl::set_font(FL_HELVETICA_BOLD_ITALIC, "PSegoe UI");
#endif
#if !defined(_WIN32) && !defined(__APPLE__)
    // Su Linux "sans" di solito è DejaVu Sans o Inter, più larghi di Arial:
    // le schermate, misurate su Windows, avevano testi sovrapposti o tagliati.
    // Liberation Sans/Mono hanno le stesse larghezze di Arial e Courier New; se
    // non sono installate fontconfig ripiega sul carattere predefinito.
    // (Prima lettera: ' ' normale, 'B' grassetto, 'I' corsivo, 'P' grassetto corsivo.)
    Fl::set_font(FL_HELVETICA, " Liberation Sans");
    Fl::set_font(FL_HELVETICA_BOLD, "BLiberation Sans");
    Fl::set_font(FL_HELVETICA_ITALIC, "ILiberation Sans");
    Fl::set_font(FL_HELVETICA_BOLD_ITALIC, "PLiberation Sans");
    Fl::set_font(FL_COURIER, " Liberation Mono");
    Fl::set_font(FL_COURIER_BOLD, "BLiberation Mono");
    Fl::set_font(FL_COURIER_ITALIC, "ILiberation Mono");
    Fl::set_font(FL_COURIER_BOLD_ITALIC, "PLiberation Mono");
#endif
}

// ---------------------------------------------------------------------------
// NavBar
// ---------------------------------------------------------------------------
NavBar::NavBar(int x, int y, int w, int h, int textSize, const char* label)
    : Fl_Widget(x, y, w, h, label),
      m_textSize(textSize)
{
    box(FL_FLAT_BOX);
    color(kNavColor);
    labelfont(FL_HELVETICA_BOLD);
    align(FL_ALIGN_INSIDE);  // titolo disegnato da draw(), non dal gruppo
    clear_visible_focus();
}

void NavBar::setItems(const std::vector<std::string>& items, int value)
{
    if(items != m_items){
        m_items = items;
        m_left.clear();  // ricalcolate da draw()
        m_width.clear();
        m_hover = m_pushed = -1;
    }
    m_value = value;
    redraw();
}

void NavBar::value(int v)
{
    if(v != m_value){
        m_value = v;
        redraw();
    }
}

void NavBar::layoutItems()
{
    constexpr int kPad = 14, kGap = 4, kMinSize = 9;
    int left = x() + 10;
    if(label()){
        fl_font(labelfont(), labelsize());
        left += static_cast<int>(fl_width(label())) + 30;
    }
    const int room = x() + w() - 10 - left;
    const size_t n = m_items.size();
    m_left.assign(n, 0);
    m_width.assign(n, 0);
    for(int size = m_textSize; size >= kMinSize; --size){
        fl_font(FL_HELVETICA_BOLD, size);
        int total = 0;
        for(size_t i = 0; i < n; ++i){
            m_width[i] = static_cast<int>(fl_width(m_items[i].c_str())) + 2 * kPad;
            m_left[i] = left + total;
            total += m_width[i] + kGap;
        }
        if(total <= room){
            break;
        }
    }
}

int NavBar::itemAtMouse() const
{
    if(!Fl::event_inside(this)){
        return -1;
    }
    for(size_t i = 0; i < m_left.size(); ++i){
        if(Fl::event_x() >= m_left[i] && Fl::event_x() < m_left[i] + m_width[i]){
            return static_cast<int>(i);
        }
    }
    return -1;
}

void NavBar::draw()
{
    fl_push_clip(x(), y(), w(), h());
    draw_box();
    layoutItems();  // lascia impostato il carattere delle voci
    const Fl_Font itemFont = fl_font();
    const Fl_Fontsize itemSize = fl_size();
    if(label()){
        fl_font(labelfont(), labelsize());
        fl_color(labelcolor());
        fl_draw(label(), x() + 14, y(), w() - 14, h(), FL_ALIGN_LEFT);
        fl_font(itemFont, itemSize);
    }
    const int margin = h() > 40 ? 7 : 3;
    for(size_t i = 0; i < m_items.size(); ++i){
        const bool on = static_cast<int>(i) == m_value;
        const bool hover = static_cast<int>(i) == m_hover;
        const int bx = m_left[i], bw = m_width[i];
        if(on || hover){
            const Fl_Color fill = on ? fl_rgb_color(56, 56, 56) : fl_rgb_color(40, 40, 40);
            drawRounded(bx, y() + margin, bw, h() - 2 * margin, fill, fill);
        }
        fl_color(on ? FL_WHITE : fl_rgb_color(200, 200, 200));
        fl_draw(m_items[i].c_str(), bx, y(), bw, h(), FL_ALIGN_CENTER);
        if(on){  // trattino della voce scelta
            fl_rectf(bx + bw / 2 - 9, y() + h() - margin - 3, 18, 3, kAccentColor);
        }
    }
    fl_pop_clip();
}

int NavBar::handle(int event)
{
    switch(event){
        case FL_ENTER:
        case FL_MOVE:
        case FL_LEAVE:
        {
            const int over = event == FL_LEAVE ? -1 : itemAtMouse();
            if(over != m_hover){
                m_hover = over;
                redraw();
            }
            return 1;
        }
        case FL_PUSH:
            m_pushed = Fl::event_button() == FL_LEFT_MOUSE ? itemAtMouse() : -1;
            return 1;
        case FL_DRAG:
            return 1;
        case FL_RELEASE:
        {
            const int picked = m_pushed;
            m_pushed = -1;
            if(picked >= 0 && picked == itemAtMouse() && picked != m_value){
                m_value = picked;
                redraw();
                do_callback();
            }
            return 1;
        }
        default:
            return Fl_Widget::handle(event);
    }
}

}  // namespace zl8::gui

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
constexpr float kFallDbPerSec = 26.0f;  // decadimento del picco (simile a PPM)

/**
 * @brief Converte un livello lineare in dB.
 * @param v Livello lineare.
 * @return Livello in dB.
 */
float linToDb(float v)
{
    return v > 1e-6f ? 20.0f * std::log10(v) : -120.0f;
}
}  // namespace

LevelMeterBank::LevelMeterBank(int x, int y, int w, int h, const char* label)
    : Fl_Widget(x, y, w, h, label)
{
    box(FL_FLAT_BOX);
    color(fl_rgb_color(16, 16, 18));
}

void LevelMeterBank::setChannels(const std::vector<std::string>& names)
{
    m_ch.assign(names.size(), Ch{});
    for(size_t i = 0; i < names.size(); ++i){
        m_ch[i].name = names[i];
    }
    redraw();
}

void LevelMeterBank::update(size_t i, float peak, float rms, bool clip, float dt)
{
    if(i >= m_ch.size()){
        return;
    }
    Ch& c = m_ch[i];
    const float p = linToDb(peak);
    c.peakDb = std::max(p, c.peakDb - kFallDbPerSec * dt);
    if(p >= c.holdDb){
        c.holdDb = p;
        c.holdTime = 0;
    }
    else if((c.holdTime += dt) > kHoldSec){
        c.holdDb = std::max(c.peakDb, c.holdDb - kFallDbPerSec * dt);
    }
    c.rmsDb = linToDb(rms);
    c.clip = clip;
}

void LevelMeterBank::draw()
{
    draw_box();
    if(m_ch.empty()){
        return;
    }
    // Con molti canali in poco spazio le colonne non devono uscire dal widget.
    fl_push_clip(x(), y(), w(), h());
    drawBars();
    fl_pop_clip();
}

void LevelMeterBank::drawBars()
{
    const int labelH = m_compact ? 0 : 18, clipH = 10, pad = m_compact ? 3 : 6, scaleW = m_compact ? 0 : 30;
    const int n = static_cast<int>(m_ch.size());
    // Le colonne si restringono (fino a 1 px) per stare sempre nel widget:
    // con al massimo 32 canali bastano 32 px, quindi nessun canale resta nascosto.
    const int colW = std::max(1, (w() - scaleW - pad) / n);
    const int barW = m_compact ? std::max(1, colW - (colW > 4 ? 2 : 0))
                               : std::max(1, std::min(m_maxBarW, colW - (colW > 10 ? 6 : 1)));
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
    for(float db : {0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f}){
        if(m_compact){
            break;
        }
        const int yy = yOf(db);
        fl_color(fl_rgb_color(70, 70, 74));
        fl_line(x() + scaleW - 4, yy, x() + w() - pad, yy);
        fl_color(fl_rgb_color(150, 150, 150));
        char buf[8];
        std::snprintf(buf, sizeof buf, "%d", static_cast<int>(db));
        fl_draw(buf, x() + 2, yy - 6, scaleW - 8, 12, FL_ALIGN_RIGHT);
    }

    for(int i = 0; i < n; ++i){
        const Ch& c = m_ch[static_cast<size_t>(i)];
        const int bx = x() + scaleW + i * colW + (colW - barW) / 2;
        fl_rectf(bx, top, barW, barH, fl_rgb_color(30, 30, 33));
        // Segmenti a LED: verde fino a -18, giallo fino a -6, rosso sopra.
        const int segH = 4;
        for(int yy = bottom - segH; yy >= top; yy -= segH + 1){
            const float db = kMinDb + (static_cast<float>(bottom - yy) / barH) * -kMinDb;
            if(db > c.peakDb){
                break;
            }
            Fl_Color col = db > -6 ? fl_rgb_color(235, 50, 40) : db > -18 ? fl_rgb_color(235, 200, 40)
                                                                          : fl_rgb_color(60, 200, 80);
            fl_rectf(bx, yy, barW, segH, col);
        }
        // RMS come tacca bianca, peak hold come linea arancio.
        if(c.rmsDb > kMinDb){
            fl_rectf(bx, yOf(c.rmsDb), barW, 2, fl_rgb_color(230, 230, 230));
        }
        if(c.holdDb > kMinDb){
            fl_rectf(bx, yOf(c.holdDb), barW, 2, fl_rgb_color(240, 130, 30));
        }
        // LED di clip.
        fl_rectf(bx, y() + pad, barW, clipH, c.clip ? fl_rgb_color(255, 30, 30) : fl_rgb_color(60, 20, 20));
        if(m_compact){
            continue;
        }
        fl_color(fl_rgb_color(210, 210, 210));
        fl_font(FL_HELVETICA, 10);
        fl_draw(c.name.c_str(), x() + scaleW + i * colW, bottom + 3, colW, labelH, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
    }
}

}  // namespace zl8::gui

// ---------------------------------------------------------------------------
// Fase 3: L8Fader, PanKnob, LitButton
// ---------------------------------------------------------------------------
namespace zl8::gui {

namespace {
const Fl_Color kPanelText = fl_rgb_color(200, 200, 200);
const Fl_Color kSlot = fl_rgb_color(8, 8, 9);
/**
 * @brief Colore dello sfondo sotto un controllo.
 * @param w Controllo; il suo colore, se impostato, è quello del riquadro su cui si trova.
 * @return Colore del controllo o, se non impostato, del contenitore.
 */
Fl_Color panelColor(const Fl_Widget* w)
{
    if(w->color() != FL_BACKGROUND_COLOR){
        return w->color();
    }
    return w->parent() ? w->parent()->color() : FL_BACKGROUND_COLOR;
}
constexpr float kFaderMarks[] = {10, 5, 0, -5, -10, -20, -30, -40, -50, kFaderMinDb};
}  // namespace

L8Fader::L8Fader(int x, int y, int w, int h, const char* label)
    : Fl_Valuator(x, y, w, h, label)
{
    bounds(0.0, 1.0);
    value(faderDbToPos(0.0f));
    box(FL_NO_BOX);
}

int L8Fader::slotTop() const
{
    return y() + 16;
}
int L8Fader::slotBottom() const
{
    return y() + h() - 16;
}

void L8Fader::draw()
{
    fl_push_clip(x(), y(), w(), h());
    fl_rectf(x(), y(), w(), h(), panelColor(this));
    const int top = slotTop(), bottom = slotBottom();
    const int cx = x() + w() * 3 / 5;
    // Scala in dB a sinistra della fessura.
    fl_font(FL_HELVETICA, 10);
    for(float db : kFaderMarks){
        const int yy = bottom - static_cast<int>(faderDbToPos(db) * (bottom - top));
        fl_color(db == 0.0f ? fl_rgb_color(240, 130, 30) : fl_rgb_color(120, 120, 124));
        fl_line(cx - 14, yy, cx - 7, yy);
        char buf[8];
        if(db <= kFaderMinDb){
            std::snprintf(buf, sizeof buf, "-\xE2\x88\x9E");
        }
        else{
            std::snprintf(buf, sizeof buf, db > 0 ? "+%d" : "%d", static_cast<int>(db));
        }
        fl_color(kPanelText);
        fl_draw(buf, x(), yy - 6, cx - x() - 16, 12, FL_ALIGN_RIGHT);
    }
    // Fessura.
    fl_rectf(cx - 3, top, 6, bottom - top, kSlot);
    // Cursore: tappo nero con linea bianca centrale, come lo L-8.
    const int capH = 30, capW = std::min(w() - (cx - x()) + 18, 34);
    const int capY = bottom - static_cast<int>(value() * (bottom - top)) - capH / 2;
    const int capX = cx - capW / 2;
    fl_rectf(capX + 2, capY + 3, capW, capH, fl_rgb_color(5, 5, 5));  // ombra
    fl_rectf(capX, capY, capW, capH, fl_rgb_color(48, 48, 52));
    fl_rectf(capX, capY, capW, capH / 2, fl_rgb_color(62, 62, 66));
    fl_color(fl_rgb_color(20, 20, 22));
    fl_rect(capX, capY, capW, capH);
    fl_rectf(capX + 2, capY + capH / 2 - 1, capW - 4, 3, fl_rgb_color(235, 235, 235));
    if(Fl::focus() == this){
        fl_color(fl_rgb_color(240, 130, 30));
        fl_rect(capX - 1, capY - 1, capW + 2, capH + 2);
    }
    fl_pop_clip();
}

int L8Fader::handle(int event)
{
    const int range = std::max(1, slotBottom() - slotTop());
    switch(event){
        case FL_PUSH:
            if(Fl::event_clicks()){  // doppio clic: 0 dB
                Fl::event_clicks(0);
                handle_drag(clamp(faderDbToPos(0.0f)));
                handle_release();
                return 1;
            }
            m_dragStartY = Fl::event_y();
            m_dragStartValue = value();
            m_dragFine = (Fl::event_state() & FL_SHIFT) != 0;
            handle_push();
            take_focus();
            return 1;
        case FL_DRAG:
        {
            const bool fine = (Fl::event_state() & FL_SHIFT) != 0;
            if(fine != m_dragFine){  // cambio di Shift: riparte dalla posizione attuale, niente salti
                m_dragFine = fine;
                m_dragStartValue = value();
                m_dragStartY = Fl::event_y();
            }
            const double scale = fine ? 0.2 : 1.0;
            handle_drag(clamp(m_dragStartValue + scale * (m_dragStartY - Fl::event_y()) / range));
            return 1;
        }
        case FL_RELEASE:
            handle_release();
            return 1;
        case FL_MOUSEWHEEL:
            handle_drag(clamp(value() - Fl::event_dy() * 0.01));
            return 1;
        case FL_KEYBOARD:
            if(Fl::event_key() == FL_Up || Fl::event_key() == FL_Down){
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

PanKnob::PanKnob(int x, int y, int w, int h, const char* label)
    : Fl_Valuator(x, y, w, h, label)
{
    bounds(-1.0, 1.0);
    value(0.0);
    box(FL_NO_BOX);
}

void PanKnob::draw()
{
    fl_rectf(x(), y(), w(), h(), panelColor(this));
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

int PanKnob::handle(int event)
{
    switch(event){
        case FL_PUSH:
            if(Fl::event_clicks()){
                Fl::event_clicks(0);
                handle_drag(0.0);
                handle_release();
                return 1;
            }
            m_dragStartY = Fl::event_y();
            m_dragStartValue = value();
            handle_push();
            return 1;
        case FL_DRAG:
            handle_drag(clamp(m_dragStartValue + (m_dragStartY - Fl::event_y()) / 100.0));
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

FxKnob::FxKnob(int x, int y, int w, int h, const char* label, double lo, double hi, double def, const char* format,
               double scale, bool logScale)
    : Fl_Valuator(x, y, w, h, label),
      m_def(def),
      m_format(format),
      m_scale(scale),
      m_log(logScale && lo > 0),
      m_ring(fl_rgb_color(230, 120, 30))
{
    bounds(lo, hi);
    value(def);
    box(FL_NO_BOX);
    align(FL_ALIGN_INSIDE);  // nome disegnato da draw(), non dal gruppo
    labelsize(11);
}

double FxKnob::toPos(double v) const
{
    const double lo = minimum(), hi = maximum();
    if(hi <= lo){
        return 0;
    }
    if(m_log){
        return std::log(std::clamp(v, lo, hi) / lo) / std::log(hi / lo);
    }
    return (std::clamp(v, lo, hi) - lo) / (hi - lo);
}

double FxKnob::fromPos(double p) const
{
    const double lo = minimum(), hi = maximum();
    p = std::clamp(p, 0.0, 1.0);
    return m_log ? lo * std::pow(hi / lo, p) : lo + p * (hi - lo);
}

void FxKnob::draw()
{
    fl_rectf(x(), y(), w(), h(), color());  // colore del pannello (impostato da chi la crea)
    const int textH = 14;
    // Testo più piccolo se non ci sta nella larghezza della manopola.
    auto fit = [&](Fl_Font f, const char* t) {
        int sz = labelsize();
        fl_font(f, sz);
        while(sz > 8 && fl_width(t) > w() - 2){
            fl_font(f, --sz);
        }
    };
    fl_color(active_r() ? fl_rgb_color(200, 200, 200) : fl_rgb_color(110, 110, 110));
    if(label()){
        fit(FL_HELVETICA, label());
        fl_draw(label(), x(), y(), w(), textH, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
    }
    char buf[32];
    std::snprintf(buf, sizeof buf, m_format.c_str(), value() * m_scale);
    fit(FL_HELVETICA_BOLD, buf);
    fl_color(active_r() ? fl_rgb_color(240, 240, 240) : fl_rgb_color(110, 110, 110));
    fl_draw(buf, x(), y() + h() - textH, w(), textH, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
    const int d = std::max(10, std::min(w() - 8, h() - 2 * textH - 6));
    const int cx = x() + w() / 2, cy = y() + textH + (h() - 2 * textH) / 2;
    const int r = d / 2;
    // Corona: grigia per tutta la corsa, colorata fino al valore (-135°..+135°).
    const double pos = toPos(value());
    fl_line_style(FL_SOLID, 3);
    fl_color(fl_rgb_color(60, 60, 64));
    fl_arc(cx - r, cy - r, d, d, -45, 225);
    fl_color(active_r() ? m_ring : fl_rgb_color(90, 90, 94));
    if(pos > 0.002){
        fl_arc(cx - r, cy - r, d, d, 225 - 270 * pos, 225);
    }
    fl_line_style(0);
    const int k = std::max(6, d - 10);
    fl_color(fl_rgb_color(30, 30, 32));
    fl_pie(cx - k / 2, cy - k / 2, k, k, 0, 360);
    fl_color(fl_rgb_color(70, 70, 74));
    fl_pie(cx - k / 2 + 2, cy - k / 2 + 2, k - 4, k - 4, 0, 360);
    const double ang = (pos * 270.0 - 135.0 - 90.0) * 3.14159265358979 / 180.0;
    fl_color(fl_rgb_color(240, 240, 240));
    fl_line_style(FL_SOLID, 2);
    fl_line(cx + static_cast<int>(std::cos(ang) * k * 0.12), cy + static_cast<int>(std::sin(ang) * k * 0.12),
            cx + static_cast<int>(std::cos(ang) * (k / 2 - 2)), cy + static_cast<int>(std::sin(ang) * (k / 2 - 2)));
    fl_line_style(0);
}

int FxKnob::handle(int event)
{
    switch(event){
        case FL_PUSH:
            if(Fl::event_clicks()){
                Fl::event_clicks(0);
                handle_push();
                handle_drag(m_def);
                handle_release();
                return 1;
            }
            m_dragStartY = Fl::event_y();
            m_dragStartPos = toPos(value());
            handle_push();
            return 1;
        case FL_DRAG:
        {
            const double span = (Fl::event_state() & FL_SHIFT) ? 800.0 : 160.0;
            handle_drag(fromPos(m_dragStartPos + (m_dragStartY - Fl::event_y()) / span));
            return 1;
        }
        case FL_RELEASE:
            handle_release();
            return 1;
        case FL_MOUSEWHEEL:
            handle_push();
            handle_drag(fromPos(toPos(value()) - Fl::event_dy() * ((Fl::event_state() & FL_SHIFT) ? 0.005 : 0.025)));
            handle_release();
            return 1;
        case FL_ENTER:
        case FL_LEAVE:
            return 1;
        default:
            return Fl_Valuator::handle(event);
    }
}

LitButton::LitButton(int x, int y, int w, int h, const char* label, Fl_Color litColor)
    : Fl_Button(x, y, w, h, label),
      m_lit(litColor)
{
    type(FL_TOGGLE_BUTTON);
    labelsize(12);
    labelfont(FL_HELVETICA_BOLD);
    clear_visible_focus();
}

bool LitButton::showState(int v)
{
    if(Fl::pushed() == this){
        return false;  // clic in corso: decide il rilascio
    }
    if((value() != 0) == (v != 0)){
        return false;
    }
    value(v);
    return true;
}

int LitButton::handle(int event)
{
    if(event == FL_PUSH && dynamic_cast<Fl_Input_*>(Fl::focus())){
        Fl_Widget_Tracker alive(this);
        Fl::focus(nullptr);
        if(alive.deleted()){
            return 1;
        }
    }
    return Fl_Button::handle(event);
}

void LitButton::draw()
{
    const bool on = value() != 0;
    const Fl_Color fill = on ? m_lit : fl_rgb_color(58, 58, 60);
    // Acceso: bordo più chiaro, come un alone luminoso.
    drawRounded(x(), y(), w(), h(), fill, fl_color_average(FL_WHITE, fill, on ? 0.4f : 0.12f));
    fl_color(on ? fl_rgb_color(20, 20, 20) : fl_rgb_color(215, 215, 215));
    fl_font(labelfont(), labelsize());
    fl_draw(label(), x(), y(), w(), h(), FL_ALIGN_CENTER);
}


// ---------------------------------------------------------------------------
// SpectrumView (Fase 4)
// ---------------------------------------------------------------------------
namespace {
const float kLogSpan = std::log10(kSpectrumMaxHz / kSpectrumMinHz);

/**
 * @brief Restituisce una frequenza come testo leggibile.
 * @param hz Frequenza in Hz.
 * @return Una frequenza come testo leggibile.
 */
std::string hzText(float hz)
{
    char b[32];
    // 999,5 Hz e oltre arrotonderebbero a "1000 Hz": già in kHz.
    if(hz >= 999.5f){
        std::snprintf(b, sizeof b, hz >= 9995.0f ? "%.1f kHz" : "%.2f kHz", hz / 1000.0f);
    }
    else{
        std::snprintf(b, sizeof b, "%.0f Hz", hz);
    }
    return b;
}
}  // namespace

SpectrumView::SpectrumView(int x, int y, int w, int h, const char* label)
    : Fl_Widget(x, y, w, h, label)
{
    box(FL_FLAT_BOX);
    color(fl_rgb_color(14, 15, 17));
}

void SpectrumView::adoptState(const SpectrumView& o)
{
    m_levelScale = o.m_levelScale;
    m_pinHz = o.m_pinHz;
    m_frame = o.m_frame;
    m_hasFrame = o.m_hasFrame;
    m_minDb = o.m_minDb;
    m_maxDb = o.m_maxDb;
    m_showHold = o.m_showHold;
    m_compact = o.m_compact;
    m_title = o.m_title;
    m_badge = o.m_badge;
    redraw();
}

bool SpectrumView::setFrame(const SpectrumFrame& f)
{
    if(m_hasFrame && f.serial == m_frame.serial && f.fftSize == m_frame.fftSize){
        return false;
    }
    m_frame = f;
    m_hasFrame = f.valid;
    redraw();
    return true;
}

void SpectrumView::clearFrame()
{
    if(!m_hasFrame){
        return;
    }
    m_hasFrame = false;
    redraw();
}

float SpectrumView::hzToX(float hz) const
{
    hz = std::clamp(hz, kSpectrumMinHz, kSpectrumMaxHz);
    return plotX() + plotW() * std::log10(hz / kSpectrumMinHz) / kLogSpan;
}
float SpectrumView::xToHz(float px) const
{
    return kSpectrumMinHz * std::pow(10.0f, kLogSpan * (px - plotX()) / plotW());
}
float SpectrumView::dbToY(float db) const
{
    const float t = (std::clamp(db, m_minDb, m_maxDb) - m_minDb) / (m_maxDb - m_minDb);
    return plotY() + plotH() * (1.0f - t);
}
float SpectrumView::yToDb(float py) const
{
    return m_minDb + (m_maxDb - m_minDb) * (1.0f - (py - plotY()) / plotH());
}

// Valore di una colonna di pixel: massimo dei bin che vi cadono o, alle basse
// frequenze (meno di un bin per pixel), interpolazione lineare.
float SpectrumView::binValue(const std::vector<float>& db, float f0, float f1) const
{
    const float binHz = static_cast<float>(m_frame.sampleRate) / m_frame.fftSize;
    const float b0 = f0 / binHz, b1 = f1 / binHz;
    const int last = static_cast<int>(db.size()) - 1;
    if(b1 - b0 < 1.0f){
        const float b = 0.5f * (b0 + b1);
        const int k = std::clamp(static_cast<int>(b), 0, last - 1);
        const float t = std::clamp(b - k, 0.0f, 1.0f);
        return db[k] + (db[k + 1] - db[k]) * t;
    }
    const int k0 = std::clamp(static_cast<int>(std::ceil(b0)), 0, last);
    const int k1 = std::clamp(static_cast<int>(b1), k0, last);
    float v = db[k0];
    for(int k = k0 + 1; k <= k1; ++k){
        v = std::max(v, db[k]);
    }
    return v;
}

void SpectrumView::draw()
{
    draw_box();
    fl_push_clip(x(), y(), w(), h());
    const int px = plotX(), py = plotY(), pw = plotW(), ph = plotH();
    fl_font(FL_HELVETICA, m_compact ? 9 : 11);

    // Griglia: decadi e 2/5, righe ogni 20 dB (10 dB se c'è spazio).
    static const float marks[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
    static const char* names[] = {"20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k"};
    for(size_t i = 0; i < std::size(marks); ++i){
        const int gx = static_cast<int>(hzToX(marks[i]));
        fl_color(fl_rgb_color(40, 42, 46));
        fl_line(gx, py, gx, py + ph);
        fl_color(fl_rgb_color(130, 130, 135));
        if(i + 1 < std::size(marks) || !m_compact){
            fl_draw(names[i], gx - 20, py + ph, 40, m_compact ? 12 : 16, FL_ALIGN_CENTER);
        }
    }
    const float step = ph > 220 ? 10.0f : 20.0f;
    for(float d = m_maxDb; m_levelScale && d >= m_minDb - 0.1f; d -= step){
        const int gy = static_cast<int>(dbToY(d));
        fl_color(fl_rgb_color(40, 42, 46));
        fl_line(px, gy, px + pw, gy);
        if(!m_compact){
            char b[16];
            std::snprintf(b, sizeof b, "%.0f", d);
            fl_color(fl_rgb_color(130, 130, 135));
            fl_draw(b, x() + 1, gy - 7, 30, 14, FL_ALIGN_RIGHT);
        }
    }

    if(!m_levelScale && !m_compact){
        drawScale();
        fl_font(FL_HELVETICA, 11);
    }

    if(m_hasFrame && m_frame.fftSize > 0 && !m_frame.avgDb.empty()){
        fl_push_clip(px, py, pw, ph);
        // Spettro mediato: area riempita + bordo.
        std::vector<int> ys(static_cast<size_t>(pw));
        for(int i = 0; i < pw; ++i){
            const float v = binValue(m_frame.avgDb, xToHz(static_cast<float>(px + i)), xToHz(static_cast<float>(px + i + 1)));
            ys[static_cast<size_t>(i)] = static_cast<int>(dbToY(v));
        }
        fl_color(fl_rgb_color(120, 60, 15));
        for(int i = 0; i < pw; ++i){
            fl_yxline(px + i, py + ph, ys[static_cast<size_t>(i)]);
        }
        fl_color(fl_rgb_color(245, 140, 40));
        fl_begin_line();
        for(int i = 0; i < pw; ++i){
            fl_vertex(px + i, ys[static_cast<size_t>(i)]);
        }
        fl_end_line();
        // Peak hold.
        if(m_showHold && m_frame.holdDb.size() == m_frame.avgDb.size()){
            fl_color(fl_rgb_color(235, 215, 90));
            fl_begin_line();
            for(int i = 0; i < pw; ++i){
                const float v = binValue(m_frame.holdDb, xToHz(static_cast<float>(px + i)), xToHz(static_cast<float>(px + i + 1)));
                fl_vertex(px + i, dbToY(v));
            }
            fl_end_line();
        }
        drawOverlay();
        // Frequenze dominanti: marcatori e testo.
        const size_t shown = std::min<size_t>(m_frame.peaks.size(), m_compact ? 1 : 3);
        for(size_t i = 0; i < m_frame.peaks.size() && i < 5; ++i){
            const auto& p = m_frame.peaks[i];
            const int mx = static_cast<int>(hzToX(p.hz)), my = static_cast<int>(dbToY(p.db));
            fl_color(i == 0 ? fl_rgb_color(255, 255, 255) : fl_rgb_color(170, 200, 255));
            fl_polygon(mx - 4, my - 9, mx + 4, my - 9, mx, my - 3);
        }
        fl_pop_clip();
        for(size_t i = 0; i < shown; ++i){
            const auto& p = m_frame.peaks[i];
            char b[48];
            std::snprintf(b, sizeof b, "%s  %.1f dB", hzText(p.hz).c_str(), p.db);
            fl_color(i == 0 ? fl_rgb_color(255, 255, 255) : fl_rgb_color(170, 200, 255));
            fl_draw(b, px + pw - 150, py + 2 + static_cast<int>(i) * (m_compact ? 11 : 14), 146, 14, FL_ALIGN_RIGHT);
        }
    }
    else{
        drawOverlay();
    }

    drawProbe();
    fl_font(FL_HELVETICA_BOLD, m_compact ? 11 : 13);
    if(!m_title.empty()){
        fl_color(fl_rgb_color(230, 230, 230));
        fl_draw(m_title.c_str(), px + 4, py + 2, pw / 2, 16, FL_ALIGN_LEFT);
    }
    if(!m_badge.empty()){
        fl_color(fl_rgb_color(240, 130, 30));
        fl_draw(m_badge.c_str(), px, py + 2, pw, 16, FL_ALIGN_CENTER);
    }
    fl_pop_clip();
}


// ---------------------------------------------------------------------------
// EqGraph (Fase 5)
// ---------------------------------------------------------------------------
namespace {
constexpr float kEqRangeDb = 24.0f;
}

EqGraph::EqGraph(int x, int y, int w, int h)
    : SpectrumView(x, y, w, h)
{
    setShowHold(false);
    m_levelScale = false;  // il grafico usa la scala dell'EQ (drawOverlay)
}

void EqGraph::setEq(const EqSettings& eq, double sampleRate)
{
    m_eq = eq;
    m_sampleRate = sampleRate > 0 ? sampleRate : 48000;
    m_dirty = true;
    redraw();
}

float EqGraph::curveDbToY(float db) const
{
    const float t = (std::clamp(db, -kEqRangeDb, kEqRangeDb) + kEqRangeDb) / (2.0f * kEqRangeDb);
    return plotY() + plotH() * (1.0f - t);
}

float EqGraph::yToCurveDb(float py) const
{
    const float t = 1.0f - (py - plotY()) / static_cast<float>(plotH());
    return std::clamp(t * 2.0f * kEqRangeDb - kEqRangeDb, -kEqRangeDb, kEqRangeDb);
}

void EqGraph::setSuspects(const std::vector<FeedbackCandidate>& s)
{
    bool same = s.size() == m_suspects.size();
    for(size_t i = 0; same && i < s.size(); ++i){
        same = std::fabs(s[i].hz - m_suspects[i].hz) < 0.5f;
    }
    m_suspects = s;
    if(!same){
        redraw();
    }
}

void EqGraph::setAutoBands(const std::vector<unsigned>& bands)
{
    if(bands != m_autoBands){
        m_autoBands = bands;
        redraw();
    }
}

void EqGraph::adoptState(const EqGraph& o)
{
    SpectrumView::adoptState(o);
    m_suspects = o.m_suspects;
    m_autoBands = o.m_autoBands;
    m_eq = o.m_eq;
    m_sampleRate = o.m_sampleRate;
    m_edited = o.m_edited;
    m_dirty = true;  // la curva va ricalcolata alla nuova larghezza
}

void EqGraph::bandPos(unsigned i, int& bx, int& by) const
{
    const auto& b = m_eq.bands[i];
    const bool pass = b.type == EqType::HighPass || b.type == EqType::LowPass;
    bx = static_cast<int>(hzToX(b.freq));
    by = static_cast<int>(curveDbToY(pass ? 0.0f : b.gainDb));
}

int EqGraph::bandAt(int mx, int my) const
{
    // La banda più vicina entro 10 px; a parità vince quella accesa.
    int best = -1, bestD = 101;
    for(unsigned i = 0; i < kEqBands; ++i){
        int bx = 0, by = 0;
        bandPos(i, bx, by);
        const int d = (bx - mx) * (bx - mx) + (by - my) * (by - my) - (m_eq.bands[i].enabled ? 20 : 0);
        if(d < bestD){
            bestD = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

bool SpectrumView::probeAt(int mx, int my) const
{
    return mx >= plotX() && mx < plotX() + plotW() && my >= plotY() && my < plotY() + plotH();
}

int SpectrumView::handle(int event)
{
    switch(event){
        case FL_ENTER:
            return 1;
        case FL_MOVE:
        case FL_DRAG:
        {
            const int mx = Fl::event_x(), my = Fl::event_y();
            const bool in = probeAt(mx, my);
            if(in != (m_probeX >= 0) || (in && (mx != m_probeX || my != m_probeY))){
                m_probeX = in ? mx : -1;
                m_probeY = in ? my : -1;
                redraw();
            }
            return 1;
        }
        case FL_LEAVE:
            if(m_probeX >= 0){
                m_probeX = m_probeY = -1;
                redraw();
            }
            return 1;
        case FL_PUSH:
            if(Fl::event_button() == FL_RIGHT_MOUSE){
                m_pinHz = 0;
            }
            else if(probeAt(Fl::event_x(), Fl::event_y())){
                m_pinHz = xToHz(static_cast<float>(Fl::event_x()));
            }
            redraw();
            return 1;
        default:
            return Fl_Widget::handle(event);
    }
}

// Linee e riquadro della lettura col mouse (sopra lo spettro).
void SpectrumView::drawProbe()
{
    const int px = plotX(), py = plotY(), pw = plotW(), ph = plotH();
    auto valueAt = [&](const std::vector<float>& db, float hz, float& out) {
        if(!m_hasFrame || m_frame.fftSize == 0 || db.empty()){
            return false;
        }
        const float binHz = static_cast<float>(m_frame.sampleRate) / m_frame.fftSize;
        const float b = hz / binHz;
        const int last = static_cast<int>(db.size()) - 1;
        if(b < 0 || b > static_cast<float>(last)){
            return false;
        }
        const int k = std::clamp(static_cast<int>(b), 0, std::max(0, last - 1));
        const float t = std::clamp(b - static_cast<float>(k), 0.0f, 1.0f);
        out = last > 0 ? db[static_cast<size_t>(k)] + (db[static_cast<size_t>(k + 1)] - db[static_cast<size_t>(k)]) * t
                       : db[0];
        return true;
    };
    auto label = [&](float hz, bool withLevels) {
        char b[160];
        std::string t = hzText(hz);
        const std::string note = noteName(hz);
        if(!note.empty()){
            t += "  " + note;
        }
        float avg = 0, hold = 0;
        if(withLevels && valueAt(m_frame.avgDb, hz, avg)){
            std::snprintf(b, sizeof b, "   %.1f dB", avg);
            t += b;
            if(m_showHold && m_frame.holdDb.size() == m_frame.avgDb.size() && valueAt(m_frame.holdDb, hz, hold)){
                std::snprintf(b, sizeof b, "  (picco %.1f)", hold);
                t += b;
            }
        }
        return t;
    };
    fl_push_clip(px, py, pw, ph);
    if(m_pinHz > 0){
        const int gx = static_cast<int>(hzToX(m_pinHz));
        fl_color(fl_rgb_color(90, 200, 230));
        fl_line_style(FL_DASH, 1);
        fl_line(gx, py, gx, py + ph);
        fl_line_style(0);
        fl_font(FL_HELVETICA_BOLD, m_compact ? 9 : 12);
        const std::string t = label(m_pinHz, !m_compact);
        const int tw = static_cast<int>(fl_width(t.c_str())) + 8;
        const int tx = gx + 4 + tw > px + pw ? gx - 4 - tw : gx + 4;
        fl_draw(t.c_str(), tx, py + ph - (m_compact ? 14 : 34), tw, 14, FL_ALIGN_LEFT);
    }
    if(m_probeX >= 0){
        const float hz = xToHz(static_cast<float>(m_probeX));
        fl_color(fl_rgb_color(200, 200, 205));
        fl_line(m_probeX, py, m_probeX, py + ph);
        float avg = 0;
        if(valueAt(m_frame.avgDb, hz, avg)){
            const int gy = static_cast<int>(dbToY(avg));
            fl_color(fl_rgb_color(255, 255, 255));
            fl_rectf(m_probeX - 3, gy - 3, 7, 7);
        }
        // Riquadro con frequenza, nota e livelli, dalla parte libera del grafico.
        fl_font(FL_HELVETICA_BOLD, m_compact ? 10 : 13);
        const std::string t = label(hz, true);
        const int tw = static_cast<int>(fl_width(t.c_str())) + 12, th = m_compact ? 14 : 20;
        int tx = m_probeX + 8;
        if(tx + tw > px + pw){
            tx = m_probeX - 8 - tw;
        }
        const int ty = std::clamp(m_probeY - th - 6, py + 2, py + ph - th - 2);
        fl_color(fl_rgb_color(30, 32, 36));
        fl_rectf(tx, ty, tw, th);
        fl_color(fl_rgb_color(200, 200, 205));
        fl_rect(tx, ty, tw, th);
        fl_color(fl_rgb_color(255, 255, 255));
        fl_draw(t.c_str(), tx + 6, ty, tw - 6, th, FL_ALIGN_LEFT);
    }
    fl_pop_clip();
}

int EqGraph::handle(int event)
{
    switch(event){
        case FL_PUSH:
        {
            m_drag = bandAt(Fl::event_x(), Fl::event_y());
            if(m_drag < 0){
                return SpectrumView::handle(event);  // fuori dalle bande: segnaposto
            }
            m_edited = m_drag;
            auto& b = m_eq.bands[static_cast<size_t>(m_drag)];
            if(Fl::event_clicks()){  // doppio clic: ON/OFF
                Fl::event_clicks(0);
                b.enabled = !b.enabled;
                m_drag = -1;
                m_dirty = true;
                redraw();
                do_callback();
            }
            return 1;
        }
        case FL_DRAG:
        {
            if(m_drag < 0){
                return SpectrumView::handle(event);
            }
            m_probeX = -1;
            auto& b = m_eq.bands[static_cast<size_t>(m_drag)];
            b.freq = std::clamp(xToHz(static_cast<float>(Fl::event_x())), kSpectrumMinHz, kSpectrumMaxHz);
            if(b.type != EqType::HighPass && b.type != EqType::LowPass){
                b.gainDb = std::round(yToCurveDb(static_cast<float>(Fl::event_y())) * 2.0f) / 2.0f;  // passi di 0,5 dB
            }
            b.enabled = true;  // trascinare una banda la accende
            sanitizeEq(m_eq);
            m_dirty = true;
            redraw();
            do_callback();
            return 1;
        }
        case FL_RELEASE:
            m_drag = -1;
            return 1;
        case FL_MOUSEWHEEL:
        {
            const int i = bandAt(Fl::event_x(), Fl::event_y());
            if(i < 0){
                return 0;
            }
            int bx = 0, by = 0;
            bandPos(static_cast<unsigned>(i), bx, by);
            if(std::abs(bx - Fl::event_x()) > 12 || std::abs(by - Fl::event_y()) > 12){
                return 0;
            }
            m_edited = i;
            auto& b = m_eq.bands[static_cast<size_t>(i)];
            b.q = static_cast<float>(b.q * std::pow(1.15, -Fl::event_dy()));
            sanitizeEq(m_eq);
            m_dirty = true;
            redraw();
            do_callback();
            return 1;
        }
        default:
            return SpectrumView::handle(event);
    }
}

// Scala dell'EQ (blu) nel margine sinistro, al posto di quella in dB
// dell'analizzatore: due scale sovrapposte non si leggevano.
void EqGraph::drawScale()
{
    fl_font(FL_HELVETICA, 10);
    for(int d = -18; d <= 18; d += 6){
        const int gy = static_cast<int>(curveDbToY(static_cast<float>(d)));
        char b[8];
        std::snprintf(b, sizeof b, "%+d", d);
        fl_color(fl_rgb_color(120, 170, 230));
        fl_draw(b, x() + 1, gy - 7, 30, 14, FL_ALIGN_RIGHT);
    }
}

void EqGraph::drawOverlay()
{
    const int px = plotX(), py = plotY(), pw = plotW(), ph = plotH();
    if(m_dirty || m_curveW != pw){
        m_curve.resize(static_cast<size_t>(pw));
        for(int i = 0; i < pw; ++i){
            m_curve[static_cast<size_t>(i)] = static_cast<float>(eqResponseDb(m_eq, xToHz(px + i + 0.5f), m_sampleRate));
        }
        m_curveW = pw;
        m_dirty = false;
    }
    fl_push_clip(px, py, pw, ph);
    // Linee a ±6/12/18 dB, 0 dB evidenziato.
    for(int d = -18; d <= 18; d += 6){
        const int gy = static_cast<int>(curveDbToY(static_cast<float>(d)));
        fl_color(d == 0 ? fl_rgb_color(90, 90, 96) : fl_rgb_color(48, 50, 56));
        fl_line(px, gy, px + pw, gy);
    }
    // Curva di risposta complessiva.
    fl_color(m_eq.bypass ? fl_rgb_color(110, 110, 115) : fl_rgb_color(90, 190, 255));
    fl_line_style(FL_SOLID, 2);
    fl_begin_line();
    for(int i = 0; i < pw; ++i){
        fl_vertex(px + i, curveDbToY(m_curve[static_cast<size_t>(i)]));
    }
    fl_end_line();
    fl_line_style(0);
    // Bande: cerchio pieno se accese; notch in rosso.
    for(unsigned i = 0; i < kEqBands; ++i){
        const auto& b = m_eq.bands[i];
        const bool pass = b.type == EqType::HighPass || b.type == EqType::LowPass;
        const int bx = static_cast<int>(hzToX(b.freq));
        const int by = static_cast<int>(curveDbToY(pass ? 0.0f : b.gainDb));
        const Fl_Color col = b.type == EqType::Notch ? fl_rgb_color(240, 70, 60) : fl_rgb_color(90, 190, 255);
        fl_color(b.enabled ? col : fl_rgb_color(80, 80, 86));
        if(b.enabled){
            fl_pie(bx - 6, by - 6, 12, 12, 0, 360);
        }
        else{
            fl_arc(bx - 5, by - 5, 10, 10, 0, 360);
        }
        if(b.enabled){
            const bool isAuto = std::find(m_autoBands.begin(), m_autoBands.end(), i) != m_autoBands.end();
            char t[8];
            std::snprintf(t, sizeof t, isAuto ? "%uA" : "%u", i + 1);
            fl_color(FL_WHITE);
            fl_draw(t, bx - 12, by - 22, 24, 14, FL_ALIGN_CENTER);
        }
    }
    // Frequenze sospette di Larsen: linea rossa tratteggiata con etichetta.
    fl_font(FL_HELVETICA_BOLD, 12);
    for(const auto& s : m_suspects){
        const int sx = static_cast<int>(hzToX(s.hz));
        fl_color(fl_rgb_color(255, 60, 50));
        fl_line_style(FL_DASH, 2);
        fl_line(sx, py, sx, py + ph);
        fl_line_style(0);
        char t[32];
        std::snprintf(t, sizeof t, "LARSEN? %.0f Hz", s.hz);
        fl_draw(t, sx + 4, py + 4, 140, 16, FL_ALIGN_LEFT);
    }
    fl_pop_clip();
}

// ---------------------------------------------------------------------------
// RoutingMatrix (Fase 5)
// ---------------------------------------------------------------------------
RoutingMatrix::RoutingMatrix(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{
    box(FL_FLAT_BOX);
    color(fl_rgb_color(24, 25, 27));
}

int RoutingMatrix::rowH() const
{
    const int n = static_cast<int>(m_rows.size());
    return n ? std::clamp((h() - kHeadH) / n, kMinRowH, 34) : 30;
}

MonitorSend* RoutingMatrix::sendAt(int row, int col) const
{
    if(!m_model || row < 0 || col < 0 || col >= static_cast<int>(kMonitorBuses)){
        return nullptr;
    }
    if(static_cast<size_t>(row) >= m_rows.size() || m_rows[static_cast<size_t>(row)] >= m_model->stripCount()){
        return nullptr;
    }
    return &m_model->monitorSend(static_cast<size_t>(col), m_rows[static_cast<size_t>(row)]);
}

bool RoutingMatrix::cellAt(int mx, int my, int& row, int& col) const
{
    if(!m_model){
        return false;
    }
    const int cw = (w() - kNameW) / static_cast<int>(kMonitorBuses);
    if(mx < x() + kNameW || my < y() + kHeadH || cw <= 0){
        return false;
    }
    col = (mx - x() - kNameW) / cw;
    row = (my - y() - kHeadH) / rowH();
    return col >= 0 && col < static_cast<int>(kMonitorBuses) && row >= 0 && row < static_cast<int>(m_rows.size());
}

void RoutingMatrix::draw()
{
    draw_box();
    if(!m_model){
        return;
    }
    fl_push_clip(x(), y(), w(), h());
    const int n = static_cast<int>(m_rows.size());
    const int cw = (w() - kNameW) / static_cast<int>(kMonitorBuses), rh = rowH();
    fl_font(FL_HELVETICA_BOLD, 13);
    for(unsigned b = 0; b < kMonitorBuses; ++b){
        const int cx = x() + kNameW + static_cast<int>(b) * cw;
        fl_rectf(cx + 1, y() + 1, cw - 2, kHeadH - 2,
                 static_cast<int>(b) == m_highlight ? fl_rgb_color(230, 120, 30) : fl_rgb_color(44, 45, 50));
        fl_color(static_cast<int>(b) == m_highlight ? fl_rgb_color(20, 20, 20) : fl_rgb_color(230, 230, 230));
        fl_draw(m_model->monitor(b).name.c_str(), cx, y(), cw, kHeadH, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
    }
    for(int r = 0; r < n; ++r){
        const int ry = y() + kHeadH + r * rh;
        const size_t g = m_rows[static_cast<size_t>(r)];
        if(g >= m_model->stripCount()){
            continue;
        }
        const bool virt = g >= m_model->size();
        // Canali virtuali (basi, click) con il nome in azzurro.
        fl_rectf(x(), ry, kNameW - 2, rh - 1, r % 2 ? fl_rgb_color(34, 35, 38) : fl_rgb_color(40, 41, 45));
        fl_color(virt ? fl_rgb_color(110, 190, 240) : fl_rgb_color(225, 225, 225));
        fl_font(FL_HELVETICA_BOLD, 12);
        fl_draw(m_model->strip(g).name.c_str(), x() + 6, ry, kNameW - 10, rh, FL_ALIGN_LEFT | FL_ALIGN_CLIP);
        for(unsigned b = 0; b < kMonitorBuses; ++b){
            const auto& sd = m_model->monitorSend(b, g);
            const int cx = x() + kNameW + static_cast<int>(b) * cw;
            Fl_Color bg = fl_rgb_color(28, 29, 32);
            std::string text = "-";
            if(sd.mute){
                bg = fl_rgb_color(150, 30, 30);
                text = "MUTE";
            }
            else if(sd.levelDb > kFaderMinDb){
                // Più chiaro con il livello più alto.
                const float t = std::clamp((sd.levelDb + 40.0f) / 50.0f, 0.0f, 1.0f);
                bg = fl_color_average(fl_rgb_color(230, 120, 30), fl_rgb_color(45, 40, 36), 0.25f + 0.75f * t);
                char buf[16];
                std::snprintf(buf, sizeof buf, "%+.1f", sd.levelDb);
                text = buf;
            }
            fl_rectf(cx + 1, ry, cw - 2, rh - 1, bg);
            if(sd.solo){
                fl_color(fl_rgb_color(240, 200, 40));
                fl_rect(cx + 2, ry + 1, cw - 4, rh - 3);
            }
            fl_color(sd.mute || sd.levelDb > kFaderMinDb ? fl_rgb_color(15, 15, 15) : fl_rgb_color(110, 110, 110));
            if(sd.mute){
                fl_color(FL_WHITE);
            }
            fl_font(FL_COURIER_BOLD, 13);
            fl_draw(text.c_str(), cx, ry, cw, rh, FL_ALIGN_CENTER);
        }
    }
    fl_pop_clip();
}

int RoutingMatrix::handle(int event)
{
    int row = 0, col = 0;
    switch(event){
        case FL_PUSH:
        {
            if(!cellAt(Fl::event_x(), Fl::event_y(), row, col)){
                return 1;
            }
            auto* sp = sendAt(row, col);
            if(!sp){
                return 1;
            }
            auto& sd = *sp;
            if(Fl::event_button() == FL_RIGHT_MOUSE){
                sd.mute = !sd.mute;
            }
            else if(Fl::event_clicks()){
                Fl::event_clicks(0);
                sd.levelDb = sd.levelDb > kFaderMinDb ? kFaderMinDb : 0.0f;
            }
            else{
                m_dragRow = row;
                m_dragCol = col;
                m_dragY = Fl::event_y();
                m_dragPos = faderDbToPos(sd.levelDb);
                return 1;
            }
            redraw();
            do_callback();
            return 1;
        }
        case FL_DRAG:
        {
            auto* sp = sendAt(m_dragRow, m_dragCol);
            if(!sp){
                return 1;
            }
            const float scale = (Fl::event_state() & FL_SHIFT) ? 0.0008f : 0.004f;
            const float pos = std::clamp(m_dragPos + (m_dragY - Fl::event_y()) * scale, 0.0f, 1.0f);
            auto& sd = *sp;
            const float db = faderPosToDb(pos);
            sd.levelDb = db <= kFaderMinDb + 0.5f ? kFaderMinDb : std::round(db * 2.0f) / 2.0f;  // passi di 0,5 dB
            redraw();
            do_callback();
            return 1;
        }
        case FL_RELEASE:
            m_dragRow = m_dragCol = -1;
            return 1;
        case FL_MOUSEWHEEL:
        {
            if(!cellAt(Fl::event_x(), Fl::event_y(), row, col)){
                return 0;
            }
            auto* sp = sendAt(row, col);
            if(!sp){
                return 0;
            }
            auto& sd = *sp;
            if(sd.levelDb <= kFaderMinDb){
                sd.levelDb = Fl::event_dy() < 0 ? -40.0f : kFaderMinDb;
            }
            else{
                sd.levelDb = std::clamp(sd.levelDb - static_cast<float>(Fl::event_dy()), -60.0f, kFaderMaxDb);
            }
            if(sd.levelDb < -59.5f){
                sd.levelDb = kFaderMinDb;
            }
            redraw();
            do_callback();
            return 1;
        }
        case FL_ENTER:
        case FL_LEAVE:
            return 1;
        default:
            return Fl_Widget::handle(event);
    }
}

// ---------------------------------------------------------------------------
// WaveformView (Fase 8)
// ---------------------------------------------------------------------------
WaveformView::WaveformView(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{
    box(FL_FLAT_BOX);
    color(fl_rgb_color(18, 19, 21));
}

int WaveformView::xOf(double sec) const
{
    if(m_duration <= 0){
        return x();
    }
    return x() + static_cast<int>(std::lround(std::clamp(sec / m_duration, 0.0, 1.0) * (w() - 1)));
}

void WaveformView::setPosition(double sec)
{
    if(xOf(sec) == xOf(m_position)){
        m_position = sec;
        return;
    }
    m_position = sec;
    redraw();
}

void WaveformView::setRange(double startSec, double endSec, bool loop)
{
    if(startSec == m_start && endSec == m_end && loop == m_loop){
        return;
    }
    m_start = startSec;
    m_end = endSec;
    m_loop = loop;
    redraw();
}

void WaveformView::draw()
{
    draw_box();
    fl_push_clip(x(), y(), w(), h());
    const int mid = y() + h() / 2;
    if(m_duration > 0){
        const int xs = xOf(m_start), xe = xOf(m_end > 0 ? m_end : m_duration);
        // Zona riprodotta (inizio-fine); in loop più evidente.
        fl_rectf(xs, y(), std::max(1, xe - xs), h(), m_loop ? fl_rgb_color(30, 44, 60) : fl_rgb_color(26, 28, 32));
    }
    const int xp = xOf(m_position);
    if(!m_peaks.empty()){
        for(int px = 0; px < w(); ++px){
            const size_t a = static_cast<size_t>(px) * m_peaks.size() / static_cast<size_t>(w());
            const size_t b = std::max(a + 1, static_cast<size_t>(px + 1) * m_peaks.size() / static_cast<size_t>(w()));
            float pk = 0;
            for(size_t k = a; k < b && k < m_peaks.size(); ++k){
                pk = std::max(pk, m_peaks[k]);
            }
            const int hh = static_cast<int>(pk * (h() / 2 - 2));
            fl_color(x() + px < xp ? fl_rgb_color(240, 140, 40) : fl_rgb_color(120, 150, 170));
            fl_yxline(x() + px, mid - hh, mid + hh);
        }
    }
    else{
        fl_color(fl_rgb_color(60, 62, 68));
        fl_xyline(x(), mid, x() + w());
    }
    if(m_duration > 0){
        fl_color(fl_rgb_color(90, 200, 120));  // inizio
        fl_yxline(xOf(m_start), y(), y() + h());
        if(m_end > 0){
            fl_color(fl_rgb_color(230, 60, 60));  // fine
            fl_yxline(xOf(m_end), y(), y() + h());
        }
        fl_color(FL_WHITE);  // testina
        fl_line_style(FL_SOLID, 2);
        fl_yxline(xp, y(), y() + h());
        fl_line_style(0);
    }
    if(!m_message.empty()){
        fl_color(fl_rgb_color(170, 170, 170));
        fl_font(FL_HELVETICA, 14);
        fl_draw(m_message.c_str(), x(), y(), w(), h(), FL_ALIGN_CENTER);
    }
    fl_pop_clip();
}

int WaveformView::handle(int event)
{
    switch(event){
        case FL_PUSH:
        case FL_DRAG:
            if(m_duration <= 0){
                return 1;
            }
            m_clicked = std::clamp(static_cast<double>(Fl::event_x() - x()) / std::max(1, w() - 1), 0.0, 1.0) * m_duration;
            return 1;
        case FL_RELEASE:
            do_callback();  // trascinando si sposta al rilascio
            return 1;
        default:
            return Fl_Widget::handle(event);
    }
}

// ---------------------------------------------------------------------------
// TakeTimeline e ArmBar: riascolto e sovraincisione
// ---------------------------------------------------------------------------
namespace {
constexpr int kRulerH = 22;
constexpr int kOnW = 34, kOnH = 18;
constexpr int kRemoveW = 20;  // X delle sovraincisioni
constexpr float kTakeMinDb = -40.0f, kTakeMaxDb = 6.0f;

/**
 * @brief Restituisce un tempo per il righello: m:ss, o m:ss.d con passi sotto il secondo.
 * @param sec Tempo in secondi.
 * @param step Passo del righello in secondi.
 * @return Testo del tempo.
 */
std::string rulerText(double sec, double step)
{
    const auto tenths = static_cast<long long>(std::llround(sec * 10.0));
    const long long s = tenths / 10;
    char buf[32];
    if(step < 1.0){
        std::snprintf(buf, sizeof buf, "%lld:%02lld.%lld", s / 60, s % 60, tenths % 10);
    }
    else if(s >= 3600){
        std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", s / 3600, s / 60 % 60, s % 60);
    }
    else{
        std::snprintf(buf, sizeof buf, "%lld:%02lld", s / 60, s % 60);
    }
    return buf;
}
}  // namespace

TakeTimeline::TakeTimeline(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{
    box(FL_FLAT_BOX);
    color(fl_rgb_color(18, 19, 21));
}

int TakeTimeline::headWidth() const
{
    return std::clamp(w() / 4, 110, 200);
}

int TakeTimeline::laneHeight() const
{
    const int n = std::max(1, static_cast<int>(m_lanes.size()));
    return std::clamp((h() - kRulerH) / n, 36, 90);
}

size_t TakeTimeline::visibleLanes() const
{
    return static_cast<size_t>(std::max(1, (h() - kRulerH) / laneHeight()));
}

double TakeTimeline::viewLength() const
{
    return m_viewLength > 0.0 ? m_viewLength : std::max(m_duration, 0.001);
}

int TakeTimeline::xOf(double sec) const
{
    const int left = x() + headWidth();
    const double px = (sec - m_viewStart) / viewLength() * (x() + w() - 1 - left);
    return left + static_cast<int>(std::lround(std::clamp(px, -10000.0, 100000.0)));
}

double TakeTimeline::secAt(int px) const
{
    const int left = x() + headWidth();
    const double t = static_cast<double>(px - left) / std::max(1, x() + w() - 1 - left);
    return std::clamp(m_viewStart + std::clamp(t, 0.0, 1.0) * viewLength(), 0.0, m_duration);
}

void TakeTimeline::setView(double start, double length)
{
    if(m_duration <= 0.0 || length >= m_duration){
        m_viewStart = 0.0;
        m_viewLength = 0.0;
    }
    else{
        m_viewLength = std::max(length, std::min(2.0, m_duration));
        m_viewStart = std::clamp(start, 0.0, std::max(0.0, m_duration - m_viewLength));
    }
    redraw();
}

void TakeTimeline::zoom(double factor)
{
    if(factor <= 0.0){
        setView(0.0, m_duration);
        return;
    }
    const double len = viewLength() * factor;
    // La testina resta dov'è sullo schermo, se è visibile; altrimenti va al centro.
    const double rel = (m_position - m_viewStart) / viewLength();
    setView(m_position - (rel >= 0.0 && rel <= 1.0 ? rel : 0.5) * len, len);
}

void TakeTimeline::setLanes(std::vector<Lane> lanes, double duration)
{
    m_lanes = std::move(lanes);
    if(duration != m_duration){
        m_duration = duration;
        setView(m_viewStart, m_viewLength > 0.0 ? m_viewLength : duration);
    }
    const size_t n = visibleLanes();
    m_firstLane = std::min(m_firstLane, m_lanes.size() > n ? m_lanes.size() - n : 0);
    m_drag = Drag::None;
    m_dragSec = -1.0;
    redraw();
}

void TakeTimeline::setPeaks(size_t lane, std::vector<float> peaks)
{
    if(lane < m_lanes.size()){
        m_lanes[lane].peaks = std::move(peaks);
        redraw();
    }
}

void TakeTimeline::setPosition(double sec)
{
    if(sec == m_position){
        return;
    }
    const int before = xOf(m_position);
    m_position = sec;
    if(m_recordFrom >= 0.0 && sec > m_duration){
        m_duration = sec;  // la sovraincisione prosegue oltre la fine
        redraw();
    }
    if(m_viewLength > 0.0 && m_drag == Drag::None && (sec < m_viewStart || sec > m_viewStart + m_viewLength)){
        setView(sec, m_viewLength);
    }
    if(xOf(sec) != before){
        redraw();
    }
}

void TakeTimeline::setRecordFrom(double fromSec)
{
    if(fromSec == m_recordFrom){
        return;
    }
    m_recordFrom = fromSec;
    m_dragSec = -1.0;
    if(m_drag == Drag::Seek){
        m_drag = Drag::None;
    }
    redraw();
}

void TakeTimeline::setMessage(const std::string& text)
{
    if(text != m_message){
        m_message = text;
        redraw();
    }
}

void TakeTimeline::adoptState(const TakeTimeline& o)
{
    m_lanes = o.m_lanes;
    m_duration = o.m_duration;
    m_position = o.m_position;
    m_viewStart = o.m_viewStart;
    m_viewLength = o.m_viewLength;
    m_recordFrom = o.m_recordFrom;
    m_message = o.m_message;
    const size_t n = visibleLanes();
    m_firstLane = std::min(o.m_firstLane, m_lanes.size() > n ? m_lanes.size() - n : 0);
    redraw();
}

void TakeTimeline::drawRuler()
{
    const int left = x() + headWidth(), right = x() + w();
    fl_rectf(x(), y(), w(), kRulerH, fl_rgb_color(30, 31, 34));
    if(m_duration <= 0.0){
        return;
    }
    constexpr double kSteps[] = {0.5, 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1200, 1800, 3600, 7200};
    const double pxPerSec = (right - 1 - left) / viewLength();
    double step = kSteps[std::size(kSteps) - 1];
    for(const double s : kSteps){
        if(s * pxPerSec >= 64.0){
            step = s;
            break;
        }
    }
    fl_font(FL_HELVETICA, 11);
    fl_push_clip(left, y(), right - left, h());
    for(double k = std::floor(m_viewStart / step); k * step <= m_viewStart + viewLength(); k += 1.0){
        const int px = xOf(k * step);
        fl_color(fl_rgb_color(50, 52, 57));
        fl_yxline(px, y() + kRulerH - 6, y() + h());
        fl_color(fl_rgb_color(185, 185, 185));
        fl_draw(rulerText(k * step, step).c_str(), px + 3, y() + kRulerH - 8);
    }
    if(m_recordFrom >= 0.0){
        const int from = xOf(m_recordFrom);
        fl_rectf(from, y() + kRulerH - 5, std::max(1, xOf(m_position) - from), 5, fl_rgb_color(225, 40, 40));
    }
    fl_pop_clip();
}

void TakeTimeline::drawLane(size_t i, int top)
{
    const auto& ln = m_lanes[i];
    const int hw = headWidth(), lh = laneHeight(), left = x() + hw;
    // Parte sinistra: ascolto, nome, volume.
    fl_rectf(x(), top, hw - 2, lh - 1, kCardColor);
    fl_rectf(x() + 4, top + 4, kOnW, kOnH, ln.listen ? fl_rgb_color(60, 150, 80) : fl_rgb_color(70, 70, 74));
    fl_color(FL_WHITE);
    fl_font(FL_HELVETICA_BOLD, 11);
    fl_draw(ln.listen ? "ON" : "OFF", x() + 4, top + 4, kOnW, kOnH, FL_ALIGN_CENTER);
    fl_font(FL_HELVETICA, 12);
    fl_color(ln.take ? fl_rgb_color(255, 150, 130) : fl_rgb_color(225, 225, 225));
    const bool removable = ln.take > 0 && m_recordFrom < 0.0;
    fl_draw(ln.name.c_str(), x() + kOnW + 9, top + 4, hw - kOnW - 13 - (removable ? kRemoveW : 0), kOnH,
            FL_ALIGN_LEFT | FL_ALIGN_CLIP, nullptr, 0);
    if(removable){
        const int rx = x() + hw - 4 - kRemoveW, ry = top + 4;
        fl_rectf(rx, ry, kRemoveW, kOnH, fl_rgb_color(110, 45, 42));
        fl_color(FL_WHITE);
        fl_line_style(FL_SOLID, 2);
        fl_line(rx + 6, ry + 5, rx + kRemoveW - 7, ry + kOnH - 6);
        fl_line(rx + 6, ry + kOnH - 6, rx + kRemoveW - 7, ry + 5);
        fl_line_style(0);
    }
    const int bw = hw - 58, by = top + 28;
    const float rel = (std::clamp(ln.gainDb, kTakeMinDb, kTakeMaxDb) - kTakeMinDb) / (kTakeMaxDb - kTakeMinDb);
    fl_rectf(x() + 4, by, bw, 4, fl_rgb_color(70, 70, 74));
    fl_rectf(x() + 4, by, static_cast<int>(rel * bw), 4, kAccentColor);
    char db[16];
    std::snprintf(db, sizeof db, "%+.0f dB", ln.gainDb);
    fl_color(fl_rgb_color(185, 185, 185));
    fl_font(FL_HELVETICA, 11);
    fl_draw(db, x() + bw + 6, by + 6);

    // Forma d'onda.
    const int right = x() + w();
    const int mid = top + lh / 2;
    fl_push_clip(left, top, right - left, lh);
    fl_color(fl_rgb_color(50, 52, 57));
    fl_xyline(left, top + lh - 1, right);
    const int from = std::max(left, xOf(ln.start)), to = std::min(right, xOf(ln.start + ln.length));
    if(ln.length > 0.0 && from < to){
        const int head = std::clamp(xOf(m_position), from, to);
        const Fl_Color done = !ln.listen ? fl_rgb_color(80, 82, 88) : ln.take ? fl_rgb_color(235, 90, 75)
                                                                              : fl_rgb_color(240, 140, 40);
        const Fl_Color todo = !ln.listen ? fl_rgb_color(80, 82, 88) : ln.take ? fl_rgb_color(190, 120, 115)
                                                                              : fl_rgb_color(120, 150, 170);
        fl_color(done);
        fl_xyline(from, mid, head);
        const double secPerPx = viewLength() / std::max(1, right - 1 - left);
        const auto n = static_cast<double>(ln.peaks.size());
        for(int px = from; px < to; ++px){
            if(px == head){
                fl_color(todo);
                fl_xyline(head, mid, to);
            }
            if(ln.peaks.empty()){
                px = px < head ? head - 1 : to;  // solo la linea centrale, finché si calcola
                continue;
            }
            const double t = (m_viewStart + (px - left) * secPerPx - ln.start) / ln.length;
            const auto a = static_cast<size_t>(std::clamp(t * n, 0.0, n - 1.0));
            const auto b = std::max(a + 1, static_cast<size_t>(std::clamp((t + secPerPx / ln.length) * n, 0.0, n)));
            float pk = 0.0f;
            for(size_t k = a; k < b; ++k){
                pk = std::max(pk, ln.peaks[k]);
            }
            const int hh = static_cast<int>(pk * static_cast<float>(lh / 2 - 3));
            fl_yxline(px, mid - hh, mid + hh);
        }
    }
    fl_pop_clip();
}

void TakeTimeline::draw()
{
    draw_box();
    fl_push_clip(x(), y(), w(), h());
    drawRuler();
    if(m_lanes.empty()){
        fl_color(fl_rgb_color(170, 170, 170));
        fl_font(FL_HELVETICA, 14);
        fl_draw(m_message.c_str(), x() + 10, y() + kRulerH, w() - 20, h() - kRulerH, FL_ALIGN_CENTER | FL_ALIGN_WRAP, nullptr, 0);
        fl_pop_clip();
        return;
    }
    const int lh = laneHeight();
    const size_t shown = visibleLanes();
    for(size_t i = m_firstLane; i < m_lanes.size() && i <= m_firstLane + shown; ++i){
        drawLane(i, y() + kRulerH + static_cast<int>(i - m_firstLane) * lh);
    }
    if(m_lanes.size() > shown){
        // Barra che indica quali tracce si vedono (si scorre con la rotella).
        const double span = h() - kRulerH, n = static_cast<double>(m_lanes.size());
        fl_rectf(x() + w() - 5, y() + kRulerH + static_cast<int>(span * static_cast<double>(m_firstLane) / n), 4,
                 std::max(8, static_cast<int>(span * static_cast<double>(shown) / n)), fl_rgb_color(130, 130, 136));
    }
    const int px = xOf(m_dragSec >= 0.0 ? m_dragSec : m_position);
    if(px >= x() + headWidth() && px < x() + w()){
        fl_color(m_recordFrom >= 0.0 ? fl_rgb_color(255, 70, 70) : FL_WHITE);
        fl_line_style(FL_SOLID, 2);
        fl_yxline(px, y(), y() + h());
        fl_line_style(0);
    }
    fl_pop_clip();
}

bool TakeTimeline::onRemoveMark(size_t lane) const
{
    if(lane < m_firstLane || lane >= m_lanes.size() || m_lanes[lane].take == 0 || m_recordFrom >= 0.0){
        return false;
    }
    const int rx = x() + headWidth() - 4 - kRemoveW;
    const int ry = y() + kRulerH + static_cast<int>(lane - m_firstLane) * laneHeight() + 4;
    return Fl::event_inside(rx, ry, kRemoveW, kOnH) != 0;
}

void TakeTimeline::dragGain()
{
    const int bw = headWidth() - 58;
    const float t = std::clamp(static_cast<float>(Fl::event_x() - x() - 4) / static_cast<float>(std::max(1, bw)), 0.0f, 1.0f);
    m_lanes[m_dragLane].gainDb = std::round(kTakeMinDb + t * (kTakeMaxDb - kTakeMinDb));
    redraw();
}

int TakeTimeline::handle(int event)
{
    switch(event){
        case FL_ENTER:
        case FL_LEAVE:
            return 1;
        case FL_PUSH:
        {
            m_drag = Drag::None;
            if(m_lanes.empty() || Fl::event_button() != FL_LEFT_MOUSE){
                return 1;
            }
            const int ly = Fl::event_y() - y() - kRulerH;
            if(Fl::event_x() >= x() + headWidth()){
                if(m_recordFrom < 0.0){
                    m_drag = Drag::Seek;
                    m_dragSec = secAt(Fl::event_x());
                    redraw();
                }
                return 1;
            }
            const size_t lane = m_firstLane + static_cast<size_t>(std::max(0, ly) / laneHeight());
            if(ly < 0 || lane >= m_lanes.size()){
                return 1;
            }
            const int inLane = ly % laneHeight();
            if(inLane < 4 + kOnH + 2){
                if(Fl::event_x() < x() + 4 + kOnW + 2){
                    m_lanes[lane].listen = !m_lanes[lane].listen;
                    redraw();
                    if(m_onListen){
                        m_onListen(lane, m_lanes[lane].listen);
                    }
                }
                else if(onRemoveMark(lane)){
                    m_drag = Drag::Remove;  // si conferma rilasciando sulla X
                    m_dragLane = lane;
                }
                return 1;
            }
            m_dragLane = lane;
            if(Fl::event_clicks()){
                Fl::event_clicks(0);
                m_lanes[lane].gainDb = 0.0f;
                redraw();
                if(m_onGain){
                    m_onGain(lane, 0.0f, true);
                }
                return 1;
            }
            m_drag = Drag::Gain;
            dragGain();
            if(m_onGain){
                m_onGain(lane, m_lanes[lane].gainDb, false);
            }
            return 1;
        }
        case FL_DRAG:
            if(m_drag == Drag::Seek){
                m_dragSec = secAt(Fl::event_x());
                redraw();
            }
            else if(m_drag == Drag::Gain){
                dragGain();
                if(m_onGain){
                    m_onGain(m_dragLane, m_lanes[m_dragLane].gainDb, false);
                }
            }
            return 1;
        case FL_RELEASE:
        {
            const Drag was = m_drag;
            const double sec = m_dragSec;
            m_drag = Drag::None;
            m_dragSec = -1.0;
            redraw();
            if(was == Drag::Seek && m_onSeek){
                m_onSeek(sec);
            }
            else if(was == Drag::Gain && m_onGain){
                m_onGain(m_dragLane, m_lanes[m_dragLane].gainDb, true);
            }
            else if(was == Drag::Remove && m_onRemove && onRemoveMark(m_dragLane)){
                // La domanda di conferma lascia girare il programma: dopo non si usa più questo oggetto.
                const auto remove = m_onRemove;
                remove(m_dragLane);
            }
            return 1;
        }
        case FL_MOUSEWHEEL:
        {
            if(m_lanes.empty()){
                return 0;
            }
            const int dy = Fl::event_dy(), dx = Fl::event_dx();
            if(Fl::event_state(FL_CTRL)){
                const double at = secAt(Fl::event_x());
                const double rel = (at - m_viewStart) / viewLength();
                const double len = viewLength() * (dy > 0 ? 1.4 : 1.0 / 1.4);
                setView(at - rel * len, len);
            }
            else if(Fl::event_state(FL_SHIFT) || dx != 0){
                setView(m_viewStart + (dx != 0 ? dx : dy) * viewLength() * 0.1, viewLength());
            }
            else{
                const size_t n = visibleLanes();
                const auto last = static_cast<long long>(m_lanes.size() > n ? m_lanes.size() - n : 0);
                m_firstLane = static_cast<size_t>(std::clamp<long long>(static_cast<long long>(m_firstLane) + (dy > 0 ? 1 : -1), 0, last));
                redraw();
            }
            return 1;
        }
        default:
            return Fl_Widget::handle(event);
    }
}

ArmBar::ArmBar(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{
    box(FL_FLAT_BOX);
    color(fl_rgb_color(18, 19, 21));
}

void ArmBar::grid(int& cols, int& rows) const
{
    const int n = std::max(1, static_cast<int>(m_names.size()));
    cols = std::clamp(w() / 62, 1, n);
    rows = (n + cols - 1) / cols;
    while(h() / rows < 14 && cols < n){
        ++cols;  // molti ingressi in poco spazio: caselle più strette invece che più basse
        rows = (n + cols - 1) / cols;
    }
}

void ArmBar::setInputs(const std::vector<std::string>& names, const std::vector<bool>& armed)
{
    if(names == m_names && armed == m_armed){
        return;
    }
    m_names = names;
    m_armed = armed;
    m_armed.resize(m_names.size(), false);
    redraw();
}

void ArmBar::draw()
{
    draw_box();
    if(m_names.empty()){
        return;
    }
    int cols = 1, rows = 1;
    grid(cols, rows);
    const int cw = w() / cols, ch = std::max(1, h() / rows);
    fl_push_clip(x(), y(), w(), h());
    fl_font(FL_HELVETICA_BOLD, ch < 18 ? 10 : 12);
    for(size_t i = 0; i < m_names.size(); ++i){
        const int cx = x() + static_cast<int>(i) % cols * cw, cy = y() + static_cast<int>(i) / cols * ch;
        fl_rectf(cx + 1, cy + 1, cw - 2, ch - 2, m_armed[i] ? fl_rgb_color(205, 40, 40) : fl_rgb_color(56, 57, 62));
        fl_color(active_r() ? FL_WHITE : fl_rgb_color(140, 140, 140));
        fl_draw(m_names[i].c_str(), cx + 3, cy + 1, cw - 6, ch - 2, FL_ALIGN_CENTER | FL_ALIGN_CLIP, nullptr, 0);
    }
    fl_pop_clip();
}

int ArmBar::handle(int event)
{
    switch(event){
        case FL_ENTER:
        case FL_LEAVE:
            return 1;
        case FL_PUSH:
        {
            int cols = 1, rows = 1;
            grid(cols, rows);
            const int c = (Fl::event_x() - x()) / std::max(1, w() / cols);
            const int r = (Fl::event_y() - y()) / std::max(1, h() / rows);
            const auto i = static_cast<size_t>(std::max(0, r * cols + c));
            if(c >= 0 && c < cols && r >= 0 && i < m_names.size()){
                m_armed[i] = !m_armed[i];
                redraw();
                if(m_onToggle){
                    m_onToggle(i, m_armed[i]);
                }
            }
            return 1;
        }
        default:
            return Fl_Widget::handle(event);
    }
}

// ---------------------------------------------------------------------------
// Libreria di icone delle sorgenti
// ---------------------------------------------------------------------------
namespace {
/**
 * @brief Disegna un cerchio dell'icona.
 *
 * Coordinate dell'icona in 0..100 (trasformate da fl_push_matrix).
 * @param cx Coordinata orizzontale del centro.
 * @param cy Coordinata verticale del centro.
 * @param r Raggio.
 * @param fill true per la forma piena, false per il contorno.
 */
void iCircle(double cx, double cy, double r, bool fill)
{
    if(fill){
        fl_begin_polygon();
    }
    else{
        fl_begin_loop();
    }
    fl_circle(cx, cy, r);
    if(fill){
        fl_end_polygon();
    }
    else{
        fl_end_loop();
    }
}
/**
 * @brief Disegna un'ellisse dell'icona.
 * @param cx Coordinata orizzontale del centro.
 * @param cy Coordinata verticale del centro.
 * @param rx Raggio orizzontale.
 * @param ry Raggio verticale.
 * @param fill true per la forma piena, false per il contorno.
 */
void iEllipse(double cx, double cy, double rx, double ry, bool fill)
{
    fl_push_matrix();
    fl_translate(cx, cy);
    fl_scale(rx, ry);
    iCircle(0, 0, 1, fill);
    fl_pop_matrix();
}
/**
 * @brief Disegna un poligono dell'icona.
 * @param pts Coordinate dei vertici, alternate x e y.
 * @param fill true per la forma piena, false per il contorno.
 */
void iPoly(std::initializer_list<std::pair<double, double>> pts, bool fill)
{
    if(fill){
        fl_begin_polygon();
    }
    else{
        fl_begin_loop();
    }
    for(const auto& p : pts){
        fl_vertex(p.first, p.second);
    }
    if(fill){
        fl_end_polygon();
    }
    else{
        fl_end_loop();
    }
}
/**
 * @brief Disegna un rettangolo dell'icona.
 * @param x Coordinata sinistra.
 * @param y Coordinata superiore.
 * @param w Larghezza.
 * @param h Altezza.
 * @param fill true per la forma piena, false per il contorno.
 */
void iRect(double x, double y, double w, double h, bool fill)
{
    iPoly({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}, fill);
}
/**
 * @brief Disegna una linea dell'icona.
 * @param x1 Coordinata orizzontale iniziale.
 * @param y1 Coordinata verticale iniziale.
 * @param x2 Coordinata orizzontale finale.
 * @param y2 Coordinata verticale finale.
 */
void iLine(double x1, double y1, double x2, double y2)
{
    fl_begin_line();
    fl_vertex(x1, y1);
    fl_vertex(x2, y2);
    fl_end_line();
}
/**
 * @brief Disegna un arco dell'icona.
 * @param cx Coordinata orizzontale del centro.
 * @param cy Coordinata verticale del centro.
 * @param r Raggio.
 * @param a1 Angolo iniziale in gradi.
 * @param a2 Angolo finale in gradi.
 */
void iArc(double cx, double cy, double r, double a1, double a2)
{
    fl_begin_line();
    fl_arc(cx, cy, r, a1, a2);
    fl_end_line();
}
}  // namespace

void drawSourceIcon(const std::string& id, int x, int y, int w, int h, Fl_Color color)
{
    const int s = std::min(w, h);
    if(s < 8){
        return;
    }
    const Fl_Color dark = fl_rgb_color(30, 30, 33);
    fl_push_matrix();
    fl_translate(x + (w - s) / 2.0, y + (h - s) / 2.0);
    fl_scale(s / 100.0, s / 100.0);
    fl_color(color);
    fl_line_style(FL_SOLID | FL_CAP_ROUND, std::max(1, s / 22));
    const std::string k = findSourceType(id) ? id : "other";
    if(k == "vox" || k == "vox_wireless"){
        iCircle(50, 26, 17, true);
        iPoly({{37, 40}, {63, 40}, {56, 92}, {44, 92}}, true);
        fl_color(dark);
        for(int i = -1; i <= 1; ++i){
            iLine(38, 26 + i * 8, 62, 26 + i * 8);
        }
        fl_color(color);
        if(k == "vox_wireless"){
            iArc(50, 26, 28, 20, 70);
            iArc(50, 26, 36, 25, 65);
        }
    }
    else if(k == "inst_mic"){
        fl_push_matrix();
        fl_translate(50, 50);
        fl_rotate(-35);
        iRect(-9, -40, 18, 22, true);  // griglia
        iPoly({{-9, -16}, {9, -16}, {6, 40}, {-6, 40}}, true);
        fl_color(dark);
        iLine(-9, -30, 9, -30);
        fl_pop_matrix();
    }
    else if(k == "condenser"){
        iRect(36, 8, 28, 50, true);
        iCircle(50, 8, 14, true);
        iCircle(50, 58, 14, true);
        fl_color(dark);
        for(int i = 0; i < 4; ++i){
            iLine(38, 14 + i * 10, 62, 14 + i * 10);
        }
        fl_color(color);
        iArc(50, 40, 26, 200, 340);
        iLine(50, 66, 50, 94);
        iLine(36, 94, 64, 94);
    }
    else if(k == "kick"){
        iCircle(50, 46, 40, false);
        iCircle(50, 46, 28, false);
        iCircle(50, 46, 7, true);
        iLine(22, 78, 12, 96);
        iLine(78, 78, 88, 96);
    }
    else if(k == "snare" || k == "tom"){
        const double top = k == "snare" ? 34 : 22, bot = k == "snare" ? 66 : 78;
        iRect(14, top, 72, bot - top, false);
        iEllipse(50, top, 36, 10, true);
        iEllipse(50, bot, 36, 10, false);
        for(int i = 0; i < 4; ++i){
            iLine(22 + i * 19, top + 6, 22 + i * 19, bot);
        }
    }
    else if(k == "hihat"){
        iEllipse(50, 30, 42, 7, true);
        iEllipse(50, 42, 42, 7, true);
        iLine(50, 18, 50, 92);
        iLine(30, 92, 70, 92);
    }
    else if(k == "overhead"){
        iEllipse(42, 70, 40, 8, true);
        iLine(42, 70, 42, 96);
        fl_push_matrix();
        fl_translate(70, 30);
        fl_rotate(-30);
        iRect(-6, -26, 12, 40, true);
        fl_pop_matrix();
    }
    else if(k == "guitar_el" || k == "guitar_ac" || k == "bass"){
        fl_push_matrix();
        fl_translate(50, 50);
        fl_rotate(-40);
        const bool bass = k == "bass", ac = k == "guitar_ac";
        const double neckTop = bass ? -50 : -44;
        iRect(-4, neckTop, 8, 46, true);        // manico
        iRect(-7, neckTop - 10, 14, 12, true);  // paletta
        iCircle(0, 12, ac ? 18 : 15, true);     // corpo
        iCircle(0, 32, ac ? 22 : 19, true);
        fl_color(dark);
        if(ac){
            iCircle(0, 16, 6, true);  // buca
        }
        else{
            iRect(-10, 24, 20, 4, true);  // pickup
            if(!bass){
                iRect(-10, 14, 20, 4, true);
            }
        }
        iLine(0, neckTop + 4, 0, 40);  // corde
        fl_pop_matrix();
    }
    else if(k == "keys"){
        iRect(6, 30, 88, 44, false);
        for(int i = 1; i < 8; ++i){
            iLine(6 + i * 11, 30, 6 + i * 11, 74);
        }
        for(int i : {0, 1, 3, 4, 5}){
            iRect(13 + i * 11, 30, 7, 26, true);
        }
        iLine(18, 74, 14, 94);
        iLine(82, 74, 86, 94);
    }
    else if(k == "di"){
        iRect(14, 26, 72, 48, false);
        iCircle(32, 50, 9, false);
        iCircle(68, 50, 9, false);
        iCircle(32, 50, 3, true);
        iCircle(68, 50, 3, true);
        fl_font(FL_HELVETICA_BOLD, std::max(6, s / 5));
        fl_pop_matrix();
        fl_draw("DI", x, y + h / 2 - s / 3, w, s / 4, FL_ALIGN_CENTER);
        fl_line_style(0);
        return;
    }
    else if(k == "computer"){
        iRect(18, 18, 64, 44, false);
        iRect(24, 24, 52, 32, true);
        iPoly({{8, 70}, {92, 70}, {98, 82}, {2, 82}}, true);
    }
    else if(k == "wind"){
        iRect(8, 44, 50, 10, true);                             // canna
        iPoly({{56, 40}, {94, 22}, {94, 76}, {56, 58}}, true);  // campana
        iRect(24, 32, 5, 12, true);
        iRect(34, 32, 5, 12, true);
        iRect(44, 32, 5, 12, true);
    }
    else{  // altro: nota musicale
        iEllipse(38, 76, 16, 12, true);
        iRect(50, 18, 6, 58, true);
        iPoly({{56, 18}, {80, 30}, {80, 42}, {56, 32}}, true);
    }
    fl_line_style(0);
    fl_pop_matrix();
}

SourceBadge::SourceBadge(int x, int y, int w, int h)
    : Fl_Button(x, y, w, h)
{
    box(FL_FLAT_BOX);
    clear_visible_focus();
}

void SourceBadge::set(const std::string& source, const std::string& label)
{
    if(source == m_source && label == m_label){
        return;
    }
    m_source = source;
    m_label = label;
    const auto* t = findSourceType(source);
    tooltip(nullptr);
    copy_tooltip(((label.empty() ? std::string("Senza etichetta") : label) + (t ? std::string(" - ") + t->name : std::string()) +
                  "\nClic: modifica etichetta e tipo di sorgente")
                     .c_str());
    redraw();
}

void SourceBadge::draw()
{
    const bool on = value() != 0;
    fl_rectf(x(), y(), w(), h(), on ? fl_rgb_color(70, 70, 76) : fl_rgb_color(44, 44, 48));
    const int is = h() - 4;
    const bool hasIcon = !m_source.empty();
    if(hasIcon){
        drawSourceIcon(m_source, x() + 2, y() + 2, is, is, fl_rgb_color(240, 130, 30));
    }
    fl_font(FL_HELVETICA, 11);
    fl_color(m_label.empty() ? fl_rgb_color(120, 120, 120) : fl_rgb_color(225, 225, 225));
    const int tx = x() + (hasIcon ? is + 5 : 4);
    fl_push_clip(tx, y(), x() + w() - tx - 2, h());
    fl_draw(m_label.empty() ? "+ etichetta" : m_label.c_str(), tx, y(), x() + w() - tx - 2, h(), FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    fl_pop_clip();
}

SourceIconButton::SourceIconButton(int x, int y, int w, int h, const char* sourceId, const char* name)
    : Fl_Button(x, y, w, h),
      m_id(sourceId)
{
    tooltip(name);
    clear_visible_focus();
}

void SourceIconButton::draw()
{
    const bool on = value() != 0;
    fl_rectf(x(), y(), w(), h(), on ? fl_rgb_color(80, 62, 40) : fl_rgb_color(40, 40, 44));
    fl_color(fl_rgb_color(60, 60, 66));
    fl_rect(x(), y(), w(), h());
    const int is = std::min(w() - 8, h() - 20);
    drawSourceIcon(m_id, x() + (w() - is) / 2, y() + 3, is, is, fl_rgb_color(240, 130, 30));
    fl_font(FL_HELVETICA, 10);
    fl_color(fl_rgb_color(210, 210, 210));
    fl_draw(label() ? label() : (tooltip() ? tooltip() : ""), x() + 1, y() + h() - 16, w() - 2, 14, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
}

// ---------------------------------------------------------------------------
// QR code (indirizzo della pagina per il telefono)
// ---------------------------------------------------------------------------
QrView::QrView(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{}

void QrView::setText(const std::string& text)
{
    if(text == m_text){
        return;
    }
    m_text = text;
    m_modules.clear();
    m_size = 0;
    if(!text.empty()){
        try{
            const auto qr = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
            m_size = qr.getSize();
            m_modules.resize(static_cast<size_t>(m_size * m_size));
            for(int yy = 0; yy < m_size; ++yy){
                for(int xx = 0; xx < m_size; ++xx){
                    m_modules[static_cast<size_t>(yy * m_size + xx)] = qr.getModule(xx, yy);
                }
            }
        }
        catch(const std::exception&){  // testo troppo lungo: nessun codice
            m_size = 0;
            m_modules.clear();
        }
    }
    redraw();
}

void QrView::draw()
{
    fl_rectf(x(), y(), w(), h(), fl_rgb_color(32, 33, 36));
    if(m_size <= 0){
        fl_font(FL_HELVETICA, 14);
        fl_color(fl_rgb_color(140, 140, 140));
        fl_draw("Nessun indirizzo di rete", x(), y(), w(), h(), FL_ALIGN_CENTER);
        return;
    }
    // Margine di 4 moduli (zona di quiete), moduli interi per una lettura sicura.
    const int total = m_size + 8;
    const int cell = std::max(1, std::min(w(), h()) / total);
    const int side = cell * total;
    const int ox = x() + (w() - side) / 2, oy = y() + (h() - side) / 2;
    fl_rectf(ox, oy, side, side, FL_WHITE);
    fl_color(FL_BLACK);
    for(int yy = 0; yy < m_size; ++yy){
        for(int xx = 0; xx < m_size; ++xx){
            if(m_modules[static_cast<size_t>(yy * m_size + xx)]){
                fl_rectf(ox + (xx + 4) * cell, oy + (yy + 4) * cell, cell, cell);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Mappa del palco
// ---------------------------------------------------------------------------
StageMap::StageMap(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{}

void StageMap::setTokens(std::vector<Token> tokens)
{
    const bool dragging = m_drag >= 0 && m_drag < static_cast<int>(m_tokens.size());
    const Token* cur = dragging ? &m_tokens[static_cast<size_t>(m_drag)] : nullptr;
    // L'ultimo token preso resta in cima (disegnato per ultimo); durante il
    // trascinamento conta la posizione sotto il mouse, non quella del modello.
    auto top = std::find_if(tokens.begin(), tokens.end(), [&](const Token& t) { return m_hasTop && t.id == m_topId; });
    const bool found = top != tokens.end();
    if(found){
        if(cur){
            top->x = cur->x;
            top->y = cur->y;
        }
        std::rotate(top, top + 1, tokens.end());
    }
    m_tokens = std::move(tokens);
    if(dragging){
        m_drag = found ? static_cast<int>(m_tokens.size()) - 1 : -1;
    }
    redraw();
}

void StageMap::tokenRect(const Token& t, int& tx, int& ty) const
{
    const int iw = std::max(1, w() - kTokenW), ih = std::max(1, h() - kTokenH - 22);
    tx = x() + static_cast<int>(std::lround(t.x * iw));
    ty = y() + 22 + static_cast<int>(std::lround(t.y * ih));
}

int StageMap::hit(int ex, int ey) const
{
    for(int i = static_cast<int>(m_tokens.size()) - 1; i >= 0; --i){  // sopra = disegnato per ultimo
        int tx, ty;
        tokenRect(m_tokens[static_cast<size_t>(i)], tx, ty);
        if(ex >= tx && ex < tx + kTokenW && ey >= ty && ey < ty + kTokenH){
            return i;
        }
    }
    return -1;
}

void StageMap::draw()
{
    // Palco: pavimento scuro, fondo in alto, pubblico in basso.
    fl_rectf(x(), y(), w(), h(), fl_rgb_color(24, 24, 27));
    fl_color(fl_rgb_color(34, 34, 38));
    for(int gx = x() + 40; gx < x() + w(); gx += 40){
        fl_line(gx, y() + 22, gx, y() + h() - 22);
    }
    for(int gy = y() + 22 + 40; gy < y() + h() - 22; gy += 40){
        fl_line(x(), gy, x() + w(), gy);
    }
    fl_rectf(x(), y(), w(), 20, fl_rgb_color(40, 40, 44));
    fl_rectf(x(), y() + h() - 20, w(), 20, fl_rgb_color(60, 42, 24));
    fl_font(FL_HELVETICA_BOLD, 12);
    fl_color(fl_rgb_color(150, 150, 150));
    fl_draw("FONDO PALCO", x(), y(), w(), 20, FL_ALIGN_CENTER);
    fl_color(fl_rgb_color(240, 170, 100));
    fl_draw("PUBBLICO / FRONTE PALCO", x(), y() + h() - 20, w(), 20, FL_ALIGN_CENTER);
    if(m_tokens.empty()){
        fl_font(FL_HELVETICA, 15);
        fl_color(fl_rgb_color(130, 130, 130));
        fl_draw("Scegli una sorgente a sinistra e premi \"Sul palco\" o un'icona della libreria,\n"
                "poi trascinala nella posizione reale.",
                x(), y(), w(), h(), FL_ALIGN_CENTER);
        return;
    }
    fl_push_clip(x(), y(), w(), h());
    for(const auto& t : m_tokens){
        int tx, ty;
        tokenRect(t, tx, ty);
        const Fl_Color bg = t.selected ? fl_rgb_color(70, 52, 30) : fl_rgb_color(42, 42, 46);
        fl_rectf(tx, ty, kTokenW, kTokenH, bg);
        fl_color(t.selected ? fl_rgb_color(240, 130, 30) : t.mute ? fl_rgb_color(200, 40, 40)
                                                                  : fl_rgb_color(70, 70, 76));
        fl_rect(tx, ty, kTokenW, kTokenH);
        if(t.mute){
            fl_rect(tx + 1, ty + 1, kTokenW - 2, kTokenH - 2);
        }
        const Fl_Color ic = !t.audible ? fl_rgb_color(110, 110, 110) : fl_rgb_color(240, 130, 30);
        drawSourceIcon(t.source.empty() ? "other" : t.source, tx + 6, ty + 4, 44, 44, ic);
        // Livello: barra verticale a destra dell'icona (-60..0 dBFS).
        const int bx = tx + kTokenW - 16, by = ty + 6, bh = 52;
        fl_rectf(bx, by, 8, bh, fl_rgb_color(14, 14, 16));
        const float lv = std::clamp((t.levelDb + 60.0f) / 60.0f, 0.0f, 1.0f);
        const int fillH = static_cast<int>(lv * bh);
        const Fl_Color lc = t.levelDb > -3.0f    ? fl_rgb_color(230, 40, 40)
                            : t.levelDb > -12.0f ? fl_rgb_color(240, 200, 40)
                                                 : fl_rgb_color(60, 200, 80);
        if(fillH > 0){
            fl_rectf(bx, by + bh - fillH, 8, fillH, lc);
        }
        // Fader: posizione come tacca accanto alla barra.
        // Volume del fader (numero sopra, unità sotto) tra l'icona e la barra.
        fl_font(FL_COURIER_BOLD, 11);
        fl_color(t.mute ? fl_rgb_color(230, 60, 60) : fl_rgb_color(220, 220, 220));
        fl_draw(t.mute ? "MUTE" : t.dbText.c_str(), tx + 50, ty + 6, bx - tx - 52, 14, FL_ALIGN_RIGHT | FL_ALIGN_CLIP);
        if(!t.mute){
            fl_font(FL_HELVETICA, 9);
            fl_color(fl_rgb_color(150, 150, 150));
            fl_draw("dB", tx + 50, ty + 19, bx - tx - 52, 11, FL_ALIGN_RIGHT);
        }
        if(t.solo){
            fl_font(FL_HELVETICA_BOLD, 11);
            fl_rectf(bx - 18, ty + 34, 16, 14, fl_rgb_color(240, 200, 40));
            fl_color(FL_BLACK);
            fl_draw("S", bx - 18, ty + 34, 16, 14, FL_ALIGN_CENTER);
        }
        fl_font(FL_HELVETICA_BOLD, 12);
        fl_color(fl_rgb_color(235, 235, 235));
        fl_draw(t.name.c_str(), tx + 3, ty + 52, kTokenW - 6, 18, FL_ALIGN_CENTER | FL_ALIGN_CLIP);
        fl_font(FL_HELVETICA, 11);
        fl_color(fl_rgb_color(170, 200, 230));
        fl_draw(t.label.c_str(), tx + 3, ty + 70, kTokenW - 6, 22, FL_ALIGN_CENTER | FL_ALIGN_CLIP | FL_ALIGN_WRAP);
    }
    fl_pop_clip();
}

int StageMap::handle(int event)
{
    switch(event){
        case FL_PUSH:
        {
            const int i = hit(Fl::event_x(), Fl::event_y());
            if(i < 0){
                return 1;
            }
            const size_t id = m_tokens[static_cast<size_t>(i)].id;
            if(Fl::event_button() == FL_RIGHT_MOUSE){
                if(m_onRemove){
                    m_onRemove(id);
                }
                return 1;
            }
            // Il token preso va in cima.
            std::rotate(m_tokens.begin() + i, m_tokens.begin() + i + 1, m_tokens.end());
            m_drag = static_cast<int>(m_tokens.size()) - 1;
            m_topId = id;
            m_hasTop = true;
            int tx, ty;
            tokenRect(m_tokens.back(), tx, ty);
            m_dragDx = Fl::event_x() - tx;
            m_dragDy = Fl::event_y() - ty;
            m_pushX = Fl::event_x();
            m_pushY = Fl::event_y();
            m_moved = false;
            if(m_onSelect){
                m_onSelect(id);
            }
            redraw();
            return 1;
        }
        case FL_DRAG:
        {
            if(m_drag < 0){
                return 1;
            }
            if(std::abs(Fl::event_x() - m_pushX) + std::abs(Fl::event_y() - m_pushY) > 4){
                m_moved = true;
            }
            if(!m_moved){
                return 1;
            }
            auto& t = m_tokens[static_cast<size_t>(m_drag)];
            const int iw = std::max(1, w() - kTokenW), ih = std::max(1, h() - kTokenH - 22);
            t.x = std::clamp(static_cast<float>(Fl::event_x() - m_dragDx - x()) / iw, 0.0f, 1.0f);
            t.y = std::clamp(static_cast<float>(Fl::event_y() - m_dragDy - y() - 22) / ih, 0.0f, 1.0f);
            redraw();
            return 1;
        }
        case FL_RELEASE:
        {
            if(m_drag < 0){
                return 1;
            }
            const auto t = m_tokens[static_cast<size_t>(m_drag)];
            m_drag = -1;
            if(m_moved){
                if(m_onMove){
                    m_onMove(t.id, t.x, t.y);
                }
            }
            else if(m_onClick){
                // Coordinate dello schermo del bordo destro del token: il mini menu gli si affianca.
                int tx, ty;
                tokenRect(t, tx, ty);
                m_onClick(t.id, tx + kTokenW + Fl::event_x_root() - Fl::event_x(), ty + Fl::event_y_root() - Fl::event_y());
            }
            return 1;
        }
        default:
            return Fl_Widget::handle(event);
    }
}

}  // namespace zl8::gui

// ---------------------------------------------------------------------------
// Spartito che segue: direttore e rullo
// ---------------------------------------------------------------------------
namespace zl8::gui {

ConductorView::ConductorView(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{}

void ConductorView::setState(const FollowState& s)
{
    m_st = s;
    redraw();
}

std::vector<std::pair<double, double>> ConductorView::pattern(int beats)
{
    // Schemi classici visti da chi suona (y verso il basso): il primo
    // movimento sempre in basso al centro, l'ultimo sale verso l'alto.
    switch(beats){
        case 1: return {{0.0, 0.65}};
        case 2: return {{0.0, 0.65}, {0.35, 0.35}};
        case 3: return {{0.0, 0.65}, {0.6, 0.4}, {0.2, -0.3}};
        case 4: return {{0.0, 0.65}, {-0.6, 0.35}, {0.65, 0.35}, {0.2, -0.3}};
        case 5: return {{0.0, 0.65}, {-0.45, 0.4}, {-0.75, 0.25}, {0.65, 0.35}, {0.2, -0.3}};
        case 6: return {{0.0, 0.65}, {-0.35, 0.45}, {-0.7, 0.3}, {0.35, 0.45}, {0.7, 0.3}, {0.2, -0.3}};
        default: break;
    }
    // Altri: in basso, poi da sinistra a destra, ultimo in alto.
    std::vector<std::pair<double, double>> p{{0.0, 0.65}};
    const int mid = std::max(0, beats - 2);
    for(int i = 0; i < mid; ++i){
        p.push_back({-0.75 + 1.5 * (i + 0.5) / mid, 0.35});
    }
    if(beats > 1){
        p.push_back({0.2, -0.3});
    }
    return p;
}

std::pair<double, double> ConductorView::baton(int beats, int beat, double phase)
{
    const auto p = pattern(std::max(1, beats));
    const size_t n = p.size();
    const size_t a = static_cast<size_t>(std::clamp(beat, 1, static_cast<int>(n))) - 1, b = (a + 1) % n;
    // Curva da un movimento al successivo con rimbalzo verso l'alto: la
    // bacchetta rallenta in cima e accelera verso il punto di battuta.
    const double t = std::clamp(phase, 0.0, 1.0);
    const double e = t * t * (3 - 2 * t);
    // Rimbalzo: dall'ultimo movimento la bacchetta sale e ricade sull'1.
    const bool last = b == 0;
    const double cx = last ? p[a].first : (p[a].first + p[b].first) / 2;
    const double cy = std::min(p[a].second, p[b].second) - (last ? 0.55 : 0.4);
    const double u = 1 - e;
    const double x = u * u * p[a].first + 2 * u * e * cx + e * e * p[b].first;
    const double y = u * u * p[a].second + 2 * u * e * cy + e * e * p[b].second;
    return {x, y};
}

void ConductorView::draw()
{
    fl_push_clip(x(), y(), w(), h());
    fl_color(fl_rgb_color(14, 14, 16));
    fl_rectf(x(), y(), w(), h());
    const bool active = m_st.status == FollowStatus::Following || m_st.status == FollowStatus::Lost;
    const Fl_Color orange = fl_rgb_color(240, 130, 30), dim = fl_rgb_color(70, 70, 76), text = fl_rgb_color(235, 235, 235);
    const int pad = std::max(8, w() / 60);
    // In alto: battuta, segno di chiamata, stato.
    const int topH = std::max(40, h() / 7);
    char buf[160];
    fl_font(FL_HELVETICA_BOLD, std::max(14, topH * 2 / 5));
    fl_color(fl_rgb_color(170, 170, 175));
    fl_draw("BATTUTA", x() + pad, y() + pad, w() / 3, topH / 3, FL_ALIGN_LEFT | FL_ALIGN_TOP);
    fl_font(FL_HELVETICA_BOLD, std::max(18, topH * 4 / 5));
    fl_color(text);
    fl_draw(m_st.measure >= 0 ? m_st.measureNumber.c_str() : "-", x() + pad, y() + pad + topH / 3, w() / 3,
            topH, FL_ALIGN_LEFT | FL_ALIGN_TOP);
    if(!m_st.rehearsal.empty()){
        const int bs = topH;
        const int bx = x() + w() / 2 - bs / 2, by = y() + pad;
        fl_color(orange);
        fl_rect(bx, by, bs, bs);
        fl_rect(bx + 1, by + 1, bs - 2, bs - 2);
        fl_font(FL_HELVETICA_BOLD, std::max(14, bs * 3 / 5));
        fl_draw(m_st.rehearsal.c_str(), bx, by, bs, bs, FL_ALIGN_CENTER);
    }
    fl_font(FL_HELVETICA_BOLD, std::max(12, topH / 3));
    const Fl_Color stc = m_st.status == FollowStatus::Following ? fl_rgb_color(90, 210, 110)
                         : m_st.status == FollowStatus::Lost    ? fl_rgb_color(245, 190, 60)
                         : m_st.status == FollowStatus::Stopped ? fl_rgb_color(235, 80, 70)
                                                                : fl_rgb_color(170, 170, 175);
    fl_color(stc);
    fl_draw(followStatusName(m_st.status), x() + w() * 2 / 3, y() + pad, w() / 3 - pad, topH / 3, FL_ALIGN_RIGHT | FL_ALIGN_TOP);
    if(m_st.bpm > 0){
        std::snprintf(buf, sizeof buf, "%.0f BPM", m_st.bpm / m_st.beatUnit);
        fl_color(text);
        fl_font(FL_HELVETICA_BOLD, std::max(16, topH * 3 / 5));
        fl_draw(buf, x() + w() * 2 / 3, y() + pad + topH / 3, w() / 3 - pad, topH * 2 / 3, FL_ALIGN_RIGHT | FL_ALIGN_TOP);
        if(std::fabs(m_st.tempoRatio - 1.0) > 0.03){
            std::snprintf(buf, sizeof buf, "scritto %.0f  (%+.0f%%)", m_st.scoreBpm / m_st.beatUnit, (m_st.tempoRatio - 1) * 100);
            fl_font(FL_HELVETICA, std::max(11, topH / 4));
            fl_color(fl_rgb_color(170, 170, 175));
            fl_draw(buf, x() + w() * 2 / 3, y() + pad + topH, w() / 3 - pad, topH / 3, FL_ALIGN_RIGHT | FL_ALIGN_TOP);
        }
    }

    // In basso: prossima indicazione.
    const int botH = std::max(24, h() / 10);
    if(!m_st.nextMark.empty() && m_st.status != FollowStatus::NoScore){
        std::snprintf(buf, sizeof buf, "tra %.0f: %s", std::ceil(m_st.nextMarkBeats), m_st.nextMark.c_str());
        fl_font(FL_HELVETICA_BOLD, std::max(12, botH / 2));
        fl_color(m_st.nextMarkBeats <= m_st.beatsInMeasure ? orange : fl_rgb_color(170, 170, 175));
        fl_draw(buf, x() + pad, y() + h() - botH, w() - 2 * pad, botH - pad, FL_ALIGN_CENTER);
    }

    // Centro: gesto + numero del movimento.
    const int areaY = y() + topH + 2 * pad, areaH = h() - topH - botH - 3 * pad;
    const int n = std::max(1, m_st.beatsInMeasure);
    const int side = std::max(20, std::min(w() * 3 / 5, areaH));
    const int gx = x() + w() / 2 + (w() > areaH * 2 ? side / 3 : 0), gy = areaY + areaH / 2;
    const double rad = side / 2.0;
    if(m_st.status != FollowStatus::NoScore && m_st.beat > 0){
        // Traccia del gesto.
        fl_color(dim);
        fl_line_style(FL_SOLID, std::max(2, side / 120));
        for(int b = 1; b <= n; ++b){
            fl_begin_line();
            for(int k = 0; k <= 24; ++k){
                const auto [px, py] = baton(n, b, k / 24.0);
                fl_vertex(gx + px * rad, gy + py * rad);
            }
            fl_end_line();
        }
        fl_line_style(0);
        const auto pts = pattern(n);
        fl_font(FL_HELVETICA_BOLD, std::max(10, side / 16));
        for(size_t i = 0; i < pts.size(); ++i){
            const int px = static_cast<int>(gx + pts[i].first * rad), py = static_cast<int>(gy + pts[i].second * rad);
            const bool cur = static_cast<int>(i) + 1 == m_st.beat;
            fl_color(cur ? orange : dim);
            const int r = std::max(4, side / 40);
            fl_pie(px - r, py - r, 2 * r, 2 * r, 0, 360);
            std::snprintf(buf, sizeof buf, "%d", static_cast<int>(i) + 1);
            fl_draw(buf, px + r + 2, py - 2 * r, 3 * r, 2 * r, FL_ALIGN_LEFT);
        }
        // Punta della bacchetta.
        const double ph = active ? m_st.beatPhase : 0.0;
        const auto [bx, by] = baton(n, m_st.beat, ph);
        const int br = std::max(8, side / 18);
        // Lampo sul punto di battuta (inizio del movimento).
        const double flash = active ? std::max(0.0, 1.0 - ph * 4.0) : 0.0;
        const auto mix = [&](int a, int b) { return static_cast<uchar>(a + (b - a) * flash); };
        fl_color(fl_rgb_color(mix(240, 255), mix(130, 240), mix(30, 200)));
        const int rr = static_cast<int>(br * (1.0 + 0.6 * flash));
        fl_pie(static_cast<int>(gx + bx * rad) - rr, static_cast<int>(gy + by * rad) - rr, 2 * rr, 2 * rr, 0, 360);
    }
    // Numero del movimento, grande a sinistra del gesto.
    if(m_st.beat > 0){
        std::snprintf(buf, sizeof buf, "%d", m_st.beat);
        const int fs = std::max(30, std::min(areaH * 2 / 3, w() / 4));
        fl_font(FL_HELVETICA_BOLD, fs);
        fl_color(active ? text : fl_rgb_color(120, 120, 125));
        const int bw = w() > areaH * 2 ? w() / 3 : w() / 4;
        fl_draw(buf, x() + pad, areaY, bw, areaH, FL_ALIGN_CENTER);
        std::snprintf(buf, sizeof buf, "di %d", n);
        fl_font(FL_HELVETICA_BOLD, std::max(12, fs / 6));
        fl_color(fl_rgb_color(150, 150, 155));
        fl_draw(buf, x() + pad, areaY + areaH / 2 + fs / 2, bw, fs / 4, FL_ALIGN_CENTER);
    }
    else{
        fl_font(FL_HELVETICA_BOLD, std::max(14, h() / 16));
        fl_color(fl_rgb_color(150, 150, 155));
        fl_draw(m_st.status == FollowStatus::NoScore ? "Apri uno spartito MusicXML" : followStatusName(m_st.status),
                x(), areaY, w(), areaH, FL_ALIGN_CENTER);
    }
    fl_pop_clip();
}

int ConductorView::handle(int event)
{
    if(event == FL_PUSH && m_fullscreenOnDoubleClick && Fl::event_clicks() > 0){
        if(auto* win = window()){
            if(win->fullscreen_active()){
                win->fullscreen_off();
            }
            else{
                win->fullscreen();
            }
        }
        return 1;
    }
    if(event == FL_PUSH && m_fullscreenOnDoubleClick){
        return 1;
    }
    return Fl_Widget::handle(event);
}

ScoreRollView::ScoreRollView(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{}

void ScoreRollView::setScore(std::shared_ptr<const Score> score, uint64_t partMask)
{
    m_score = std::move(score);
    m_mask = partMask;
    m_lo = 127;
    m_hi = 0;
    if(m_score){
        for(const auto& n : m_score->notes){
            m_lo = std::min(m_lo, n.midi);
            m_hi = std::max(m_hi, n.midi);
        }
    }
    if(m_lo > m_hi){
        m_lo = 60;
        m_hi = 84;
    }
    m_lo -= 2;
    m_hi += 2;
    redraw();
}

void ScoreRollView::setPosition(double pos, bool following)
{
    if(std::fabs(pos - m_pos) < 1e-4 && following == m_following){
        return;
    }
    m_pos = pos;
    m_following = following;
    redraw();
}

namespace {
constexpr double kRollBefore = 3.0, kRollAfter = 13.0;  // quarti visibili prima e dopo il cursore
}

double ScoreRollView::posAt(int px) const
{
    return m_pos - kRollBefore + (px - x()) * (kRollBefore + kRollAfter) / std::max(1, w());
}

void ScoreRollView::draw()
{
    fl_push_clip(x(), y(), w(), h());
    fl_color(fl_rgb_color(20, 20, 23));
    fl_rectf(x(), y(), w(), h());
    if(!m_score || m_score->measures.empty()){
        fl_color(fl_rgb_color(120, 120, 125));
        fl_font(FL_HELVETICA, 14);
        fl_draw("Nessuno spartito", x(), y(), w(), h(), FL_ALIGN_CENTER);
        fl_pop_clip();
        return;
    }
    const double span = kRollBefore + kRollAfter, q0 = m_pos - kRollBefore;
    const double pxq = w() / span;
    auto X = [&](double q) { return x() + static_cast<int>((q - q0) * pxq); };
    const int headH = 22;
    const int ny = y() + headH, nh = h() - headH;
    auto Y = [&](int midi) { return ny + nh - static_cast<int>((midi - m_lo + 0.5) * nh / (m_hi - m_lo + 1)); };
    // Battute e segni di chiamata.
    fl_font(FL_HELVETICA_BOLD, 12);
    for(size_t i = 0; i < m_score->measures.size(); ++i){
        const auto& m = m_score->measures[i];
        if(m.start > q0 + span){
            break;
        }
        if(m.start + m.length < q0){
            continue;
        }
        const int mx = X(m.start);
        fl_color(fl_rgb_color(85, 85, 92));
        fl_line(mx, y(), mx, y() + h());
        fl_color(fl_rgb_color(48, 48, 54));
        for(double b = m.beatUnit(); b < m.length - 1e-6; b += m.beatUnit()){
            fl_line(X(m.start + b), ny, X(m.start + b), y() + h());
        }
        fl_color(fl_rgb_color(200, 200, 205));
        fl_draw(m.number.c_str(), mx + 3, y() + 2, 60, headH - 4, FL_ALIGN_LEFT | FL_ALIGN_TOP);
    }
    for(const auto& mk : m_score->marks){
        if(mk.pos < q0 || mk.pos > q0 + span){
            continue;
        }
        if(mk.kind != ScoreMark::Kind::Rehearsal && mk.kind != ScoreMark::Kind::Dynamic){
            continue;
        }
        const int mx = X(mk.pos);
        fl_font(mk.kind == ScoreMark::Kind::Dynamic ? FL_TIMES_BOLD_ITALIC : FL_HELVETICA_BOLD, 13);
        const int tw = static_cast<int>(fl_width(mk.text.c_str())) + 8;
        fl_color(fl_rgb_color(240, 130, 30));
        if(mk.kind == ScoreMark::Kind::Rehearsal){
            fl_rect(mx + 28, y() + 2, tw, headH - 4);
            fl_draw(mk.text.c_str(), mx + 28, y() + 2, tw, headH - 4, FL_ALIGN_CENTER);
        }
        else{
            fl_draw(mk.text.c_str(), mx + 2, y() + h() - 18, tw, 16, FL_ALIGN_LEFT);
        }
    }
    // Note: prima le parti non seguite (grigie), poi quelle seguite.
    const int nhgt = std::max(3, nh / (m_hi - m_lo + 1));
    for(int pass = 0; pass < 2; ++pass){
        for(const auto& n : m_score->notes){
            if(n.onset > q0 + span){
                break;
            }
            if(n.onset + n.dur < q0){
                continue;
            }
            const bool followed = !m_mask || (n.part < 64 && (m_mask >> n.part) & 1u);
            if(followed != (pass == 1)){
                continue;
            }
            const bool now = n.onset <= m_pos && m_pos < n.onset + n.dur;
            fl_color(!followed ? fl_rgb_color(80, 80, 88) : now ? fl_rgb_color(255, 200, 110)
                                                                : fl_rgb_color(230, 120, 30));
            const int x0 = X(n.onset) + 1, x1 = X(n.onset + n.dur) - 1;
            fl_rectf(x0, Y(n.midi) - nhgt / 2, std::max(2, x1 - x0), nhgt);
        }
    }
    // Cursore.
    const int cx = X(m_pos);
    fl_color(m_following ? fl_rgb_color(90, 210, 110) : fl_rgb_color(235, 235, 235));
    fl_rectf(cx - 1, y(), 3, h());
    fl_pop_clip();
}

int ScoreRollView::handle(int event)
{
    if(event == FL_PUSH && m_score && !m_score->measures.empty()){
        const double p = std::clamp(posAt(Fl::event_x()), 0.0, m_score->length());
        const int m = m_score->measureAt(p);
        if(m_onLocate && m >= 0){
            m_onLocate(m_score->measures[static_cast<size_t>(m)].start);
        }
        return 1;
    }
    return Fl_Widget::handle(event);
}

}  // namespace zl8::gui

// ---------------------------------------------------------------------------
// TunerView
// ---------------------------------------------------------------------------
namespace zl8::gui {

TunerView::TunerView(int x, int y, int w, int h)
    : Fl_Widget(x, y, w, h)
{
    box(FL_FLAT_BOX);
}

void TunerView::setState(const TunerState& s, const TunerSettings& settings)
{
    m_st = s;
    m_set = settings;
    redraw();
}

void TunerView::draw()
{
    fl_push_clip(x(), y(), w(), h());
    fl_color(fl_rgb_color(14, 14, 16));
    fl_rectf(x(), y(), w(), h());
    const Fl_Color green = fl_rgb_color(90, 210, 110), orange = fl_rgb_color(240, 130, 30);
    const Fl_Color grey = fl_rgb_color(170, 170, 175), dim = fl_rgb_color(70, 70, 76), text = fl_rgb_color(235, 235, 235);
    const int pad = std::max(8, w() / 60);
    const bool on = m_st.active;
    const float tol = std::max(0.5f, m_set.toleranceCents);
    const bool inTune = on && std::fabs(m_st.reading.cents) <= tol;
    const Fl_Color accent = !on ? dim : m_st.held ? grey
                                    : inTune      ? green
                                                  : orange;
    char buf[160];

    // Corde dello strumento in basso.
    const auto& instruments = tunerInstruments();
    const auto& ins = instruments[static_cast<size_t>(std::clamp(m_set.instrument, 0, static_cast<int>(instruments.size()) - 1))];
    const int strH = std::max(34, h() / 9);
    const int bottom = y() + h() - pad;
    if(!ins.strings.empty()){
        const int n = static_cast<int>(ins.strings.size());
        const int gap = pad;
        const int bw = std::min(140, (w() - 2 * pad - (n - 1) * gap) / n);
        int bx = x() + (w() - (n * bw + (n - 1) * gap)) / 2;
        const int by = bottom - strH;
        const auto& tr = tunerTransposes();
        const int semis = tr[static_cast<size_t>(std::clamp(m_set.transpose, 0, static_cast<int>(tr.size()) - 1))].semitones;
        for(int i = 0; i < n; ++i, bx += bw + gap){
            const bool target = on && m_st.reading.string == i;
            const bool fixed = m_set.string == i;
            fl_color(target ? accent : fl_rgb_color(32, 32, 36));
            fl_rectf(bx, by, bw, strH);
            fl_color(fixed ? orange : dim);
            fl_rect(bx, by, bw, strH);
            if(fixed){
                fl_rect(bx + 1, by + 1, bw - 2, strH - 2);
            }
            fl_font(FL_HELVETICA_BOLD, std::max(12, strH * 2 / 5));
            fl_color(target ? fl_rgb_color(14, 14, 16) : text);
            const std::string nm = tunerNoteName(ins.strings[static_cast<size_t>(i)] + semis, m_set.notation);
            fl_draw(nm.c_str(), bx, by, bw, strH, FL_ALIGN_CENTER);
        }
    }
    else{
        fl_font(FL_HELVETICA_BOLD, std::max(12, strH / 3));
        fl_color(grey);
        fl_draw("CROMATICO", x(), bottom - strH, w(), strH, FL_ALIGN_CENTER);
    }

    // Riga di stato sopra le corde: riferimento, tolleranza, trasposizione.
    const int smallH = std::max(14, h() / 45);
    const int statusY = bottom - strH - pad - smallH;
    fl_font(FL_HELVETICA, smallH);
    fl_color(grey);
    const auto& tr = tunerTransposes();
    const auto& tp = tr[static_cast<size_t>(std::clamp(m_set.transpose, 0, static_cast<int>(tr.size()) - 1))];
    std::snprintf(buf, sizeof buf, "La4 = %.1f Hz     tolleranza %.1f cent%s%s", m_set.referenceHz, tol,
                  tp.semitones ? "     note scritte in " : "", tp.semitones ? tp.name : "");
    fl_draw(buf, x(), statusY, w(), smallH + 2, FL_ALIGN_CENTER);

    // Scala ad arco -50..+50 cent con la zona intonata; sotto il perno la
    // nota grande, lo scarto e le frequenze.
    const int areaTop = y() + pad, areaBottom = statusY - pad;
    const int areaH = areaBottom - areaTop;
    const int r = std::max(30, std::min((w() - 6 * pad) * 45 / 100, areaH * 46 / 100));
    const int cx = x() + w() / 2, cy = areaTop + r * 115 / 100 + pad;
    auto angleOf = [](double cents) { return 90.0 - std::clamp(cents, -50.0, 50.0) * 60.0 / 50.0; };  // gradi, 0 = destra
    auto pt = [&](double deg, double rad) {
        const double a = deg * 3.14159265358979323846 / 180.0;
        return std::pair<int, int>{cx + static_cast<int>(std::lround(rad * std::cos(a))), cy - static_cast<int>(std::lround(rad * std::sin(a)))};
    };
    fl_color(fl_rgb_color(30, 66, 38));
    fl_pie(cx - r, cy - r, 2 * r, 2 * r, angleOf(tol), angleOf(-tol));
    fl_color(fl_rgb_color(14, 14, 16));
    fl_pie(cx - r * 3 / 4, cy - r * 3 / 4, r * 3 / 2, r * 3 / 2, 0, 180);
    fl_font(FL_HELVETICA, std::max(10, r / 14));
    for(int c = -50; c <= 50; c += 5){
        const bool major = c % 10 == 0;
        const auto [x1, y1] = pt(angleOf(c), r);
        const auto [x2, y2] = pt(angleOf(c), r * (major ? 0.86 : 0.92));
        fl_color(c == 0 ? green : major ? grey
                                        : dim);
        fl_line_style(FL_SOLID, c == 0 ? 3 : major ? 2
                                                   : 1);
        fl_line(x1, y1, x2, y2);
        if(major){
            const auto [tx, ty] = pt(angleOf(c), r * 1.09);
            std::snprintf(buf, sizeof buf, "%+d", c);
            fl_color(grey);
            fl_draw(c == 0 ? "0" : buf, tx - 30, ty - 12, 60, 24, FL_ALIGN_CENTER);
        }
    }
    fl_line_style(0);
    const int sideH = std::max(16, r / 9);
    fl_font(FL_HELVETICA_BOLD, sideH);
    const bool flat = on && !m_st.held && m_st.reading.cents < -tol, sharp = on && !m_st.held && m_st.reading.cents > tol;
    const int sideY = cy - r / 2 - sideH;
    fl_color(flat ? orange : dim);
    fl_draw("CALANTE", cx - r * 115 / 100, sideY + r / 2, r / 2, sideH, FL_ALIGN_LEFT);
    fl_color(sharp ? orange : dim);
    fl_draw("CRESCENTE", cx + r * 115 / 100 - r / 2, sideY + r / 2, r / 2, sideH, FL_ALIGN_RIGHT);
    if(on){
        const auto [nx, ny] = pt(angleOf(m_st.reading.cents), r * 0.97);
        fl_color(accent);
        fl_line_style(FL_SOLID | FL_CAP_ROUND, std::max(3, r / 60));
        fl_line(cx, cy, nx, ny);
        fl_line_style(0);
    }
    fl_color(on ? accent : dim);
    const int hub = std::max(6, r / 18);
    fl_pie(cx - hub, cy - hub, 2 * hub, 2 * hub, 0, 360);

    const int noteY = cy + hub + pad;
    const int infoH = std::max(16, std::min(r / 8, (areaBottom - noteY) / 7));
    const int noteH = std::max(24, std::min(r * 45 / 100, areaBottom - noteY - 2 * infoH - 3 * pad));
    if(on){
        const std::string name = tunerNoteName(m_st.reading.written, m_set.notation, false);
        const int pc = ((m_st.reading.written % 12) + 12) % 12;
        const std::string oct = std::to_string((m_st.reading.written - pc) / 12 - 1);
        fl_font(FL_HELVETICA_BOLD, noteH);
        const int nw = static_cast<int>(fl_width(name.c_str()));
        fl_font(FL_HELVETICA_BOLD, noteH / 2);
        const int ow = static_cast<int>(fl_width(oct.c_str()));
        const int sx = cx - (nw + ow) / 2;
        fl_color(accent);
        fl_font(FL_HELVETICA_BOLD, noteH);
        fl_draw(name.c_str(), sx, noteY, nw, noteH, FL_ALIGN_LEFT | FL_ALIGN_TOP);
        fl_font(FL_HELVETICA_BOLD, noteH / 2);
        fl_draw(oct.c_str(), sx + nw + 2, noteY + noteH / 2, ow + 4, noteH / 2, FL_ALIGN_LEFT | FL_ALIGN_TOP);
        const int infoY = noteY + noteH + pad / 2;
        fl_font(FL_HELVETICA_BOLD, infoH);
        std::snprintf(buf, sizeof buf, "%+.1f cent%s", m_st.reading.cents,
                      m_st.held ? "   (ultima lettura)" : inTune ? "   INTONATO"
                                                                 : "");
        fl_draw(buf, x(), infoY, w(), infoH + 4, FL_ALIGN_CENTER);
        fl_font(FL_HELVETICA, std::max(12, infoH * 3 / 4));
        fl_color(grey);
        std::snprintf(buf, sizeof buf, "%.2f Hz   (%s = %.2f Hz)", m_st.hz,
                      tunerNoteName(m_st.reading.written, m_set.notation).c_str(), m_st.reading.targetHz);
        fl_draw(buf, x(), infoY + infoH + pad, w(), infoH, FL_ALIGN_CENTER);
    }
    else{
        fl_font(FL_HELVETICA_BOLD, std::max(14, noteH / 3));
        fl_color(grey);
        fl_draw("Suona una nota", x(), noteY, w(), noteH, FL_ALIGN_CENTER);
    }
    fl_pop_clip();
}

}  // namespace zl8::gui
