// ZOOM L-8 ADVANCED - controlli grafici personalizzati in stile Zoom L-8.
// Fase 1: tema scuro dell'applicazione.
// Fase 3 e 10: fader, manopole, LED, VU/peak meter derivati dalle classi FLTK.
#include "GuiApp.h"

#include <FL/Fl.H>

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
