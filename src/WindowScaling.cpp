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
#include <vector>

#include <wx/dialog.h>
#include <wx/image.h>
#include <wx/listbox.h>
#include <wx/listctrl.h>
#include <wx/math.h>
#include <wx/menu.h>
#include <wx/panel.h>
#include <wx/scrolwin.h>
#include <wx/statusbr.h>
#include <wx/toolbar.h>
#include <wx/sizer.h>
#include <wx/statbmp.h>
#include <wx/statbox.h>
#include <wx/stattext.h>

#include "ocpn_plugin.h"

#ifdef __OCPN__ANDROID__
#include <QAbstractItemView>
#include <QHeaderView>
#include <QProxyStyle>
#include <QTreeView>
#include <QEvent>
#include <QItemSelectionModel>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QObject>
#include <QString>
#include <QWidget>
#endif

namespace WindowScaling {

namespace {

// the height of a line of dialog text on a 96 dpi screen, in pixels
const double REFERENCE_CHAR_HEIGHT = 16.0;

// the name of the resize grips MakeResizeGrip makes
const char *const GRIP_NAME = "WindowScalingResizeGrip";

// size a window's resize grips to its font: twice as large as its text,
// a fingertip. Their sizes are not in the layout's saved sizes, so this
// is done each time the font is set, after those are scaled.
void SizeGrips(wxWindow *window, wxWindow *top) {
    for (wxWindow *child : window->GetChildren()) {
        if (child->IsTopLevel()) continue;
        if (child->GetName() == GRIP_NAME) {
            wxFont font = top->GetFont();
            font.SetPointSize(std::max(font.GetPointSize() * 2, 1));
            child->SetFont(font);
            int h = top->GetCharHeight() * 2;
            child->SetMinSize(wxSize(h, h));
        } else
            SizeGrips(child, top);
    }
}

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

// forget the sizes the window and its controls measured themselves at, so
// the next layout asks them again (after the style sheet changed them)
void InvalidateBestSizes(wxWindow *window) {
    window->InvalidateBestSize();
    for (wxWindow *child : window->GetChildren())
        if (!child->IsTopLevel()) InvalidateBestSizes(child);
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
        "QSlider::groove:horizontal { height: %2px; background: rgb(0, 0, 0);"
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

#ifdef __OCPN__ANDROID__
namespace {

// Put a dialog's contents in a scrolled area, for a dialog that is larger
// than the screen even with the smallest font: every control can then be
// reached by scrolling, instead of being past the edge of the screen.
void MakeScrollable(wxWindow *window, const wxSize &available) {
    wxSizer *sizer = window->GetSizer();
    if (!sizer) return;
    const wxSize content = sizer->GetMinSize();

    wxScrolledWindow *scroll = new wxScrolledWindow(
        window, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHSCROLL | wxVSCROLL);
    scroll->SetFont(window->GetFont());
    wxWindowList children = window->GetChildren();  // a copy: it changes
    for (wxWindow *child : children) {
        if (child == scroll || child->IsTopLevel() ||
            wxDynamicCast(child, wxStatusBar) || wxDynamicCast(child, wxToolBar))
            continue;
        child->Reparent(scroll);
    }

    window->SetSizer(nullptr, false);  // keep the sizer: it moves
    scroll->SetSizer(sizer);
    int step = std::max(window->GetCharHeight(), 1);
    scroll->SetScrollRate(step, step);
    // as large as the contents, but no larger than the screen: the rest
    // is scrolled to
    scroll->SetMinSize(wxSize(std::min(content.x, available.x),
                              std::min(content.y, available.y)));

    wxBoxSizer *outer = new wxBoxSizer(wxVERTICAL);
    outer->Add(scroll, 1, wxEXPAND);
    window->SetSizer(outer);
    scroll->FitInside();
}

}  // namespace
#endif

wxRect UsableArea() {
    wxRect area = wxGetClientDisplayRect();
    return wxRect(area.GetPosition(), Available());
}

void FillScreen(wxWindow *window) {
    window->Move(wxGetClientDisplayRect().GetPosition());
    GrowTo(window, 1.0);
}

void Prepare(wxWindow *window, const std::function<void()> &adjust) {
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
#ifdef __OCPN__ANDROID__
        // the style sheet sets the padding and heights of buttons, check
        // boxes and sliders: measure the controls with it, or a button is
        // given less height than Qt draws it with and its text is cut off
        window->GetHandle()->setStyleSheet(StyleSheet(window->GetCharHeight()));
#endif
        layout.Apply(Factor(window));
        SizeGrips(window, window);
        InvalidateBestSizes(window);
        if (adjust) adjust();
        window->Layout();

        wxSize best = window->GetBestSize();
        if (best.x <= available.x && best.y <= available.y)
            break;
        if (size <= smallest || attempt >= 8) {
#ifdef __OCPN__ANDROID__
            if (wxDynamicCast(window, wxDialog)) MakeScrollable(window, available);
#endif
            break;
        }
        double shrink = std::min((double)available.x / best.x,
                                 (double)available.y / best.y);
        int next = (int)(size * std::max(0.8, std::min(0.95, shrink)));
        size = std::max(smallest, std::min(next, size - 1));
    }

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

// Moves a window while a finger (or the mouse) is dragged on one of its
// background widgets.
//
// This reads Qt's own mouse events, which Qt also makes from touches, and
// takes the place from wxGetMousePosition(), as the watchdog plugin does.
// The wx mouse events are not reliable there, and capturing the mouse on a
// press left it captured: a tap next to the Invert check box, which Qt
// passes on to the Transparency box, then took every later tap, so the
// sliders and the check box no longer worked. Nothing is captured here.
class DragFilter : public QObject {
public:
    DragFilter(QWidget *widget, wxWindow *top) : QObject(widget), m_top(top) {
        widget->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override {
        switch (event->type()) {
            case QEvent::MouseButtonPress:
                m_active = true;
                m_start = ::wxGetMousePosition();
                m_origin = m_top->GetPosition();
                return true;
            case QEvent::MouseMove:
                if (!m_active) return false;
                m_top->Move(m_origin + (::wxGetMousePosition() - m_start));
                KeepOnScreen(m_top);
                return true;
            case QEvent::MouseButtonRelease:
                if (!m_active) return false;
                m_active = false;
                return true;
            default:
                return false;
        }
    }

private:
    wxWindow *m_top;
    bool m_active = false;
    wxPoint m_start, m_origin;
};

// Resizes a window while a finger is dragged on its resize grip: the
// window's top left corner stays, its bottom right follows the finger.
class ResizeFilter : public QObject {
public:
    ResizeFilter(QWidget *widget, wxWindow *top) : QObject(widget), m_top(top) {
        widget->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override {
        switch (event->type()) {
            case QEvent::MouseButtonPress:
                m_active = true;
                m_start = ::wxGetMousePosition();
                m_origin = m_top->GetSize();
                return true;
            case QEvent::MouseMove: {
                if (!m_active) return false;
                wxPoint delta = ::wxGetMousePosition() - m_start;
                wxSize size(m_origin.x + delta.x, m_origin.y + delta.y);
                // no smaller than the controls need, no larger than the
                // screen right and below the window
                if (wxSizer *sizer = m_top->GetSizer()) {
                    wxSize min = sizer->GetMinSize() +
                                 (m_top->GetSize() - m_top->GetClientSize());
                    size.IncTo(min);
                }
                wxRect area = UsableArea();
                wxPoint pos = m_top->GetPosition();
                size.DecTo(wxSize(area.GetRight() + 1 - pos.x,
                                  area.GetBottom() + 1 - pos.y));
                if (size != m_top->GetSize()) m_top->SetSize(size);
                return true;
            }
            case QEvent::MouseButtonRelease:
                if (!m_active) return false;
                m_active = false;
                return true;
            default:
                return false;
        }
    }

private:
    wxWindow *m_top;
    bool m_active = false;
    wxPoint m_start;
    wxSize m_origin;
};

// can a touch on this control move the window? not on controls that take
// touches themselves, nor on drawing areas such as the wizard's image
bool IsBackground(wxWindow *w, wxWindow *top) {
    if (w == top) return true;
    if (w->GetName() == GRIP_NAME) return false;
    if (dynamic_cast<wxScrollHelperBase *>(w)) return false;
    return wxDynamicCast(w, wxStaticText) || wxDynamicCast(w, wxStaticBox) ||
           wxDynamicCast(w, wxStaticBitmap) ||
           (wxDynamicCast(w, wxPanel) && !wxDynamicCast(w, wxControl));
}

void BindDrag(wxWindow *w, wxWindow *top) {
    if (IsBackground(w, top)) {
        QWidget *widget = w->GetHandle();
        if (widget) new DragFilter(widget, top);
        // a frame's controls are on its central widget
        QMainWindow *main = qobject_cast<QMainWindow *>(widget);
        if (main && main->centralWidget()) new DragFilter(main->centralWidget(), top);
    }
    for (wxWindow *child : w->GetChildren())
        if (!child->IsTopLevel()) BindDrag(child, top);
}

}  // namespace
#endif

void MakeMovable(wxWindow *window) {
#ifdef __OCPN__ANDROID__
    // Android draws no title bar to drag a window by: drag its background
    BindDrag(window, window);
#else
    (void)window;
#endif
}

wxWindow *MakeResizeGrip(wxWindow *parent, wxWindow *top) {
#ifdef __OCPN__ANDROID__
    // a triangle in the corner, as large as a fingertip
    // sized by Prepare(top), with the font it gives the window
    wxStaticText *grip = new wxStaticText(
        parent, wxID_ANY, wxString::FromUTF8("\xE2\x97\xA2"), wxDefaultPosition,
        wxDefaultSize, wxALIGN_RIGHT, GRIP_NAME);
    grip->SetForegroundColour(wxColour(120, 120, 120));
    new ResizeFilter(grip->GetHandle(), top);
    return grip;
#else
    (void)parent;
    (void)top;
    return nullptr;
#endif
}

void MakeCompact(wxWindow *button) {
    button->SetMinSize(wxDefaultSize);
#ifdef __OCPN__ANDROID__
    // a little taller than a line of text: still a finger's height
    int h = button->GetCharHeight();
    button->GetHandle()->setStyleSheet(
        QString("QPushButton { padding: 1px %1px; min-height: %2px; }")
            .arg(h / 3)
            .arg(h * 11 / 10));
#endif
    button->InvalidateBestSize();
}

void MultiSelectByTouch(wxWindow *list, const std::function<void()> &changed) {
#ifdef __OCPN__ANDROID__
    QAbstractItemView *view = qobject_cast<QAbstractItemView *>(list->GetHandle());
    if (!view) return;
    view->setSelectionMode(QAbstractItemView::MultiSelection);
    if (changed && view->selectionModel()) {
        std::function<void()> call = changed;
        QObject::connect(view->selectionModel(), &QItemSelectionModel::selectionChanged,
                         view, [call]() { call(); });
    }
#else
    (void)list;
    (void)changed;
#endif
}

void SelectRow(wxListBox *list, int n) {
    if (n < 0 || n >= (int)list->GetCount()) return;
#ifdef __OCPN__ANDROID__
    QListWidget *widget = qobject_cast<QListWidget *>(list->GetHandle());
    if (widget && widget->item(n)) {
        widget->item(n)->setSelected(true);
        return;
    }
#endif
    list->SetSelection(n);
}

void FitColumns(wxListCtrl *list, const std::vector<int> &widths, int shrink,
                int minimum) {
    const int count = std::min((int)widths.size(), list->GetColumnCount());
    std::vector<int> fitted(widths.begin(), widths.begin() + count);
    if (shrink >= 0 && shrink < count) {
        int others = 0;
        for (int c = 0; c < count; c++)
            if (c != shrink) others += fitted[c];
        const int available = list->GetClientSize().x;
        if (available > 0 && others + fitted[shrink] > available)
            fitted[shrink] = std::max(std::min(minimum, fitted[shrink]),
                                      available - others);
    }
    for (int c = 0; c < count; c++)
        if (list->GetColumnWidth(c) != fitted[c]) list->SetColumnWidth(c, fitted[c]);
}

#ifdef __OCPN__ANDROID__
namespace {

// the style of a list's heading, with edges a finger can drag
class HeaderGripStyle : public QProxyStyle {
public:
    explicit HeaderGripStyle(int grip) : m_grip(grip) {}
    int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr,
                    const QWidget *widget = nullptr) const override {
        if (metric == PM_HeaderGripMargin) return m_grip;
        return QProxyStyle::pixelMetric(metric, option, widget);
    }

private:
    int m_grip;
};

}  // namespace
#endif

void ResizableColumns(wxListCtrl *list) {
#ifdef __OCPN__ANDROID__
    QTreeView *view = qobject_cast<QTreeView *>(list->GetHandle());
    if (!view || !view->header()) return;
    QHeaderView *header = view->header();
    header->setSectionResizeMode(QHeaderView::Interactive);
    // the margin is either side of an edge: half a finger's width
    HeaderGripStyle *style = new HeaderGripStyle(std::max(list->GetCharHeight() / 2, 4));
    style->setParent(header);  // deleted with it
    header->setStyle(style);
#else
    (void)list;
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
