/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  weather fax Plugin
 *
 ***************************************************************************
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 ***************************************************************************
 */

#include "WindowScaling.h"

#include <algorithm>
#include <memory>
#include <vector>

#include <wx/dialog.h>
#include <wx/image.h>
#include <wx/math.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/statbox.h>
#include <wx/stattext.h>

#include "ocpn_plugin.h"

#ifdef __OCPN__ANDROID__
#include <QMenu>
#include <QString>
#include <QWidget>
#endif

namespace WindowScaling {

namespace {

// the height of a line of dialog text on a 96 dpi screen, in pixels
const double REFERENCE_CHAR_HEIGHT = 16.0;

// wxSizer keeps the minimum size given to SetMinSize() in a protected
// member with no getter; reach it through a member pointer
struct SizerAccess : wxSizer {
    static wxSize wxSizer::*MinSize() { return &SizerAccess::m_minSize; }
};

int ScaleBy(int pixels, double factor, int limit) {
    if (pixels <= 0) return pixels;  // wxDefaultCoord and zero stay
    return std::min(wxRound(pixels * factor), std::max(limit, pixels));
}

// the part of the screen a window may use
wxSize Available() {
    wxRect area = wxGetClientDisplayRect();
#ifdef __OCPN__ANDROID__
    // leave room for the system bars, as OpenCPN's own dialogs do
    return wxSize(area.width * 19 / 20, area.height - 40);
#else
    return wxSize(area.width * 19 / 20, area.height * 19 / 20);
#endif
}

wxSize ScaleBy(const wxSize &size, double factor) {
    // a fixed size scaled up must still fit on the screen
    wxSize available = Available();
    return wxSize(ScaleBy(size.x, factor, available.x * 9 / 10),
                  ScaleBy(size.y, factor, available.y * 9 / 10));
}

// The fixed sizes a layout was drawn with, kept so the layout can be
// scaled again from them by another factor.
struct SavedLayout {
    struct WindowSizes { wxWindow *window; wxSize min, max; };
    struct SizerSize { wxSizer *sizer; wxSize min; };
    struct Border { wxSizerItem *item; int border; };
    struct Gaps { wxGridSizer *grid; int hgap, vgap; };
    std::vector<WindowSizes> windows;
    std::vector<SizerSize> sizers;
    std::vector<Border> borders;
    std::vector<Gaps> gaps;

    void Record(wxWindow *window) {
        if (!window->IsTopLevel())
            windows.push_back({window, window->GetMinSize(), window->GetMaxSize()});
        if (window->GetSizer()) Record(window->GetSizer());
        for (wxWindow *child : window->GetChildren())
            if (!child->IsTopLevel()) Record(child);
    }

    void Record(wxSizer *sizer) {
        sizers.push_back({sizer, sizer->*SizerAccess::MinSize()});
        if (wxGridSizer *grid = wxDynamicCast(sizer, wxGridSizer))
            gaps.push_back({grid, grid->GetHGap(), grid->GetVGap()});
        for (wxSizerItem *item : sizer->GetChildren()) {
            borders.push_back({item, item->GetBorder()});
            if (item->IsSizer()) Record(item->GetSizer());
        }
    }

    void Apply(double factor) const {
        for (const WindowSizes &w : windows) {
            if (w.min != wxDefaultSize) w.window->SetMinSize(ScaleBy(w.min, factor));
            if (w.max != wxDefaultSize) w.window->SetMaxSize(ScaleBy(w.max, factor));
        }
        for (const SizerSize &s : sizers)
            s.sizer->*SizerAccess::MinSize() = ScaleBy(s.min, factor);
        for (const Border &b : borders)
            b.item->SetBorder(ScaleBy(b.border, factor, 1000));
        for (const Gaps &g : gaps) {
            g.grid->SetHGap(ScaleBy(g.hgap, factor, 1000));
            g.grid->SetVGap(ScaleBy(g.vgap, factor, 1000));
        }
    }
};

void SetFont(wxWindow *window, const wxFont &base) {
    // keep the weight and slant the layout gave a control (bold buttons)
    wxFont font = base;
    const wxFont current = window->GetFont();
    if (current.IsOk()) {
        font.SetWeight(current.GetWeight());
        font.SetStyle(current.GetStyle());
        font.SetUnderlined(current.GetUnderlined());
    }
    window->SetFont(font);

    for (wxWindow *child : window->GetChildren())
        if (!child->IsTopLevel()) SetFont(child, base);
}

wxFont DialogFont(wxWindow *window) {
    // the font OpenCPN gives its own dialogs: the user's choice, and on
    // Android scaled for the screen
    wxFont font = GetOCPNGUIScaledFont_PlugIn(_("Dialog"));
    return font.IsOk() ? font : window->GetFont();
}

#ifdef __OCPN__ANDROID__
QString StyleSheet(int h) {
    // sizes in proportion to the height of a line of text, h; no font
    // sizes, so every control keeps the dialog font
    int bar = h * 11 / 10, indicator = h * 9 / 10, groove = std::max(h / 5, 2);
    int handle = h;
    QString s;
    s += QString(
        "QScrollBar:horizontal { border: 0px; background-color: rgb(240, 240, 240);"
        " height: %1px; margin: 0px 1px 0px 1px; }"
        "QScrollBar:vertical { border: 0px; background-color: rgb(240, 240, 240);"
        " width: %1px; margin: 1px 0px 1px 0px; }"
        "QScrollBar::handle:horizontal { background-color: rgb(200, 200, 200);"
        " min-width: %1px; border-radius: %2px; }"
        "QScrollBar::handle:vertical { background-color: rgb(200, 200, 200);"
        " min-height: %1px; border-radius: %2px; }"
        "QScrollBar::add-line, QScrollBar::sub-line { width: 0px; height: 0px;"
        " border: 0px; }")
             .arg(bar)
             .arg(bar / 3);
    s += QString(
        "QCheckBox, QRadioButton { spacing: %1px; }"
        "QCheckBox::indicator, QRadioButton::indicator { width: %2px;"
        " height: %2px; }")
             .arg(h / 2)
             .arg(indicator);
    s += QString(
        "QPushButton { padding: %1px %2px; min-height: %3px; }"
        "QTreeWidget::item, QListWidget::item { min-height: %4px; }")
             .arg(h / 5)
             .arg(h / 2)
             .arg(h)
             .arg(h * 3 / 2);
    s += QString(
        "QSlider { min-height: %1px; }"
        "QSlider::groove:horizontal { height: %2px; background: rgb(200, 200, 200);"
        " border-radius: %3px; }"
        "QSlider::handle:horizontal { width: %1px; margin: -%4px 0px;"
        " border-radius: %5px; background: rgb(90, 90, 90); }")
             .arg(handle)
             .arg(groove)
             .arg(groove / 2)
             .arg((handle - groove) / 2)
             .arg(handle / 2);
    return s;
}
#endif

}  // namespace

double Factor(wxWindow *window) {
    double factor = window->GetCharHeight() / REFERENCE_CHAR_HEIGHT;
    // leave a normal desktop layout exactly as drawn
    if (factor < 1.15) return 1.0;
    return std::min(factor, 6.0);
}

int Scale(int pixels, wxWindow *window) {
    return ScaleBy(pixels, Factor(window), 100000);
}

wxSize Scale(const wxSize &size, wxWindow *window) {
    return ScaleBy(size, Factor(window));
}

void Prepare(wxWindow *window) {
    SavedLayout layout;
    layout.Record(window);

    // OpenCPN's dialog font, made smaller while the window would not fit on
    // the screen (a phone in portrait), but not below 6/10 of it
    // (whole points: OpenCPN's wxWidgets on Android has no fractional sizes)
    const wxFont font = DialogFont(window);
    const wxSize available = Available();
    const int original = font.GetPointSize();
    const int smallest = std::max(1, original * 6 / 10);
    int size = original;
    for (int attempt = 0;; attempt++) {
        wxFont f = font;
        if (size > 0 && size != original) f.SetPointSize(size);
        SetFont(window, f);
        layout.Apply(Factor(window));
        window->InvalidateBestSize();
        window->Layout();

        wxSize best = window->GetBestSize();
        if ((best.x <= available.x && best.y <= available.y) ||
            size <= smallest || attempt >= 8)
            break;
        double shrink = std::min((double)available.x / best.x,
                                 (double)available.y / best.y);
        int next = (int)(size * std::max(0.8, std::min(0.95, shrink)));
        size = std::max(smallest, std::min(next, size - 1));
    }

#ifdef __OCPN__ANDROID__
    window->GetHandle()->setStyleSheet(StyleSheet(window->GetCharHeight()));
#endif

    // the generated dialogs fit themselves to the old font and sizes
    if (window->IsTopLevel()) {
        window->Fit();
        KeepOnScreen(window);
    }
}

void KeepOnScreen(wxWindow *window) {
    wxSize available = Available(), size = window->GetSize();
    if (size.x > available.x || size.y > available.y) {
        size.x = std::min(size.x, available.x);
        size.y = std::min(size.y, available.y);
        window->SetSize(size);
    }
    wxRect area = wxGetClientDisplayRect();
    wxPoint pos = window->GetPosition();
    pos.x = std::max(area.x, std::min(pos.x, area.GetRight() - size.x));
    pos.y = std::max(area.y, std::min(pos.y, area.GetBottom() - size.y));
    if (pos != window->GetPosition()) window->Move(pos);
}

void GrowTo(wxWindow *window, double fraction) {
    wxSize available = Available(), size = window->GetSize();
    size.x = std::max(size.x, wxRound(available.x * fraction));
    size.y = std::max(size.y, wxRound(available.y * fraction));
    window->SetSize(size);
    KeepOnScreen(window);
}

#ifdef __OCPN__ANDROID__
namespace {

struct Drag {
    bool active = false;
    wxPoint start, origin;
};

// can a touch on this control move the window? not on controls that take
// touches themselves, nor on drawing areas such as the wizard's image
bool IsBackground(wxWindow *w, wxWindow *top) {
    if (w == top) return true;
    if (dynamic_cast<wxScrollHelperBase *>(w)) return false;
    return wxDynamicCast(w, wxStaticText) || wxDynamicCast(w, wxStaticBox) ||
           wxDynamicCast(w, wxStaticBitmap) ||
           (wxDynamicCast(w, wxPanel) && !wxDynamicCast(w, wxControl));
}

void BindDrag(wxWindow *w, wxWindow *top, std::shared_ptr<Drag> drag) {
    if (IsBackground(w, top)) {
        w->Bind(wxEVT_LEFT_DOWN, [w, top, drag](wxMouseEvent &event) {
            drag->active = true;
            drag->start = w->ClientToScreen(event.GetPosition());
            drag->origin = top->GetPosition();
            if (!w->HasCapture()) w->CaptureMouse();
            event.Skip();
        });
        w->Bind(wxEVT_MOTION, [w, top, drag](wxMouseEvent &event) {
            if (drag->active && event.LeftIsDown()) {
                wxPoint now = w->ClientToScreen(event.GetPosition());
                top->Move(drag->origin + (now - drag->start));
                KeepOnScreen(top);
            }
            event.Skip();
        });
        w->Bind(wxEVT_LEFT_UP, [w, drag](wxMouseEvent &event) {
            drag->active = false;
            if (w->HasCapture()) w->ReleaseMouse();
            event.Skip();
        });
        w->Bind(wxEVT_MOUSE_CAPTURE_LOST,
                [drag](wxMouseCaptureLostEvent &) { drag->active = false; });
    }
    for (wxWindow *child : w->GetChildren())
        if (!child->IsTopLevel()) BindDrag(child, top, drag);
}

}  // namespace
#endif

void MakeMovable(wxWindow *window) {
#ifdef __OCPN__ANDROID__
    // Android draws no title bar to drag a window by: drag its background
    BindDrag(window, window, std::make_shared<Drag>());
#else
    (void)window;
#endif
}

void PrepareMenu(wxMenu *menu, wxWindow *window) {
#ifdef __OCPN__ANDROID__
    // Qt menus are separate windows: they take neither the window's font
    // nor its style sheet
    int h = window->GetCharHeight();
    QMenu *qmenu = menu->GetHandle();
    qmenu->setFont(window->GetFont().GetHandle());
    qmenu->setStyleSheet(QString("QMenu::item { padding: %1px %2px; }"
                                 "QMenu::separator { height: %3px; }")
                             .arg(h / 3)
                             .arg(h)
                             .arg(std::max(h / 8, 1)));
    for (wxMenuItem *item : menu->GetMenuItems())
        if (item->GetSubMenu()) PrepareMenu(item->GetSubMenu(), window);
#else
    (void)menu;
    (void)window;
#endif
}

wxBitmap ScaledBitmap(const char *const *xpm, double factor) {
    wxBitmap bitmap(xpm);
    if (factor == 1.0 || !bitmap.IsOk()) return bitmap;
    wxImage image = bitmap.ConvertToImage();
    image.Rescale(wxRound(image.GetWidth() * factor),
                  wxRound(image.GetHeight() * factor), wxIMAGE_QUALITY_HIGH);
    return wxBitmap(image);
}

}  // namespace WindowScaling
