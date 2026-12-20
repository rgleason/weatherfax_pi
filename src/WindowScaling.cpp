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

#include <wx/dialog.h>
#include <wx/image.h>
#include <wx/math.h>
#include <wx/menu.h>
#include <wx/sizer.h>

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

wxSize ScaleBy(const wxSize &size, double factor) {
    // a fixed size scaled up must still fit on the screen
    wxSize display = wxGetDisplaySize();
    return wxSize(ScaleBy(size.x, factor, display.x * 9 / 10),
                  ScaleBy(size.y, factor, display.y * 9 / 10));
}

void ScaleSizer(wxSizer *sizer, double factor) {
    wxSize &min = sizer->*SizerAccess::MinSize();
    min = ScaleBy(min, factor);

    if (wxGridSizer *grid = wxDynamicCast(sizer, wxGridSizer)) {
        grid->SetHGap(ScaleBy(grid->GetHGap(), factor, 1000));
        grid->SetVGap(ScaleBy(grid->GetVGap(), factor, 1000));
    }

    for (wxSizerItem *item : sizer->GetChildren()) {
        item->SetBorder(ScaleBy(item->GetBorder(), factor, 1000));
        if (item->IsSizer()) ScaleSizer(item->GetSizer(), factor);
    }
}

void ScaleSizes(wxWindow *window, double factor) {
    if (!window->IsTopLevel()) {
        // the sizes given in the layout, which wx keeps as minimum
        // and maximum sizes
        wxSize min = window->GetMinSize(), max = window->GetMaxSize();
        if (min != wxDefaultSize) window->SetMinSize(ScaleBy(min, factor));
        if (max != wxDefaultSize) window->SetMaxSize(ScaleBy(max, factor));
    }
    if (window->GetSizer()) ScaleSizer(window->GetSizer(), factor);

    for (wxWindow *child : window->GetChildren())
        if (!child->IsTopLevel()) ScaleSizes(child, factor);
}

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
    SetFont(window, DialogFont(window));

    double factor = Factor(window);
    if (factor != 1.0) ScaleSizes(window, factor);

#ifdef __OCPN__ANDROID__
    window->GetHandle()->setStyleSheet(StyleSheet(window->GetCharHeight()));
#endif

    window->InvalidateBestSize();
    window->Layout();

    // the generated dialogs fit themselves to the old font and sizes
    if (wxDynamicCast(window, wxDialog)) {
        window->Fit();
        wxSize display = wxGetDisplaySize(), size = window->GetSize();
        if (size.x > display.x || size.y > display.y)
            window->SetSize(std::min(size.x, display.x),
                            std::min(size.y, display.y));
    }
}

void PrepareMenu(wxMenu *menu, wxWindow *window) {
#ifdef __OCPN__ANDROID__
    // Qt menus are separate windows: they take neither the window's font
    // nor its style sheet
    int h = window->GetCharHeight();
    QMenu *qmenu = menu->GetHandle();
    qmenu->setFont(DialogFont(window).GetHandle());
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
