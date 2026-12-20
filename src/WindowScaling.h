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

// Make the plugin's windows follow the screen density and OpenCPN's fonts.
//
// The layouts in WeatherFaxUI.cpp were drawn for a 96 dpi screen: their
// fixed sizes are in pixels and their text uses whatever font the toolkit
// gives. Prepare() gives a window OpenCPN's dialog font, then scales those
// fixed sizes by how much bigger that font is than a 96 dpi dialog font, so
// a high density screen, or a larger font chosen in OpenCPN, gets a layout
// in proportion. On Android it also sets a Qt style sheet sized to the font.

#ifndef _WINDOWSCALING_H_
#define _WINDOWSCALING_H_

#include <functional>
#include <vector>

#include <wx/bitmap.h>
#include <wx/window.h>

class wxMenu;
class wxListBox;
class wxListCtrl;

namespace WindowScaling {

// how much bigger than at 96 dpi the window's text is: 1 or more
double Factor(wxWindow *window);

// Give a window and its children OpenCPN's dialog font, scale its fixed
// sizes, and on Android style it; a window that would not fit on the
// screen gets a smaller font. A top level window is then fit to its
// contents and kept on the screen. On Android, a dialog that still does
// not fit gets its contents in a scrolled area the size of the screen.
// Call once, after the window's controls are made. adjust, if given, is
// called each time the font is set, before the window is measured: for a
// layout that depends on the font, such as text wrapped to a width.
void Prepare(wxWindow *window, const std::function<void()> &adjust = nullptr);

// the part of the screen a window may use, clear of the system bars
wxRect UsableArea();

// give a window all of the usable area of the screen
void FillScreen(wxWindow *window);

// shrink a window that is larger than the screen and move it onto it
void KeepOnScreen(wxWindow *window);

// make a window at least this fraction of the usable screen in each
// direction (a list dialog that would otherwise fit its contents tightly)
void GrowTo(wxWindow *window, double fraction);

// on Android, where windows have no title bar, let a window be moved by
// dragging its background (labels, frames, empty space)
void MakeMovable(wxWindow *window);

// on Android, a grip for the window's bottom right corner: dragging it
// resizes top (not smaller than its sizer's minimum, not off the screen).
// Add it to a sizer of parent; call before Prepare(top), which sizes it
// to the font and counts it when fitting top to the screen, and before
// MakeMovable(top). Elsewhere, where windows have borders to resize by,
// nullptr.
wxWindow *MakeResizeGrip(wxWindow *parent, wxWindow *top);

// a button only a little taller than its text, for a row of small buttons
// where space is short: on Android, where the style sheet makes buttons
// tall enough for a finger with room to spare, less padding; on every
// platform, the minimum size the layout fixed for it (wxFIXED_MINSIZE, at
// the toolkit's font and then scaled up) is dropped, so it is sized to its
// text. Call from Prepare's adjust, as it depends on the font.
void MakeCompact(wxWindow *button);

// On Android, let a finger select several rows of a list (wxListBox or a
// report wxListCtrl that allows several): a tap toggles a row, keeping
// the others, and a drag over rows selects them all. Qt's usual mode for
// these needs Ctrl or Shift, which a touch screen does not have. changed,
// if given, is called whenever the selection changes, at once, from Qt's
// signal (by the user or by the program): wx sends its selection events
// only when the current row changes, so not when a row tapped again is
// deselected. Elsewhere, nothing.
void MultiSelectByTouch(wxWindow *list, const std::function<void()> &changed = nullptr);

// Add row n to a list box's selection, leaving the other rows selected
// and the current row as it is. On Android wxListBox::SetSelection makes
// the row the current one, which can take the selection from the others
// and sends a selection event, as a tap would.
void SelectRow(wxListBox *list, int n);

// Set the widths of a report list's columns to widths (what each needs);
// when they do not all fit across the list, column shrink, the least
// important, is narrowed first, but not below minimum, and the rest is
// scrolled to.
void FitColumns(wxListCtrl *list, const std::vector<int> &widths, int shrink,
                int minimum);

// On Android, let a finger resize a report list's columns: the edges of
// the column headings are given a finger's width to be dragged by (they
// were a few pixels). Elsewhere, nothing.
void ResizableColumns(wxListCtrl *list);

// a menu popped up from a prepared window: on Android, its font and
// spacing (desktop menus are native and already follow the screen)
void PrepareMenu(wxMenu *menu, wxWindow *window);

// a bitmap of an XPM image drawn for 96 dpi, scaled by factor
wxBitmap ScaledBitmap(const char *const *xpm, double factor);

// a size given in 96 dpi pixels, scaled for the window
int Scale(int pixels, wxWindow *window);
wxSize Scale(const wxSize &size, wxWindow *window);

}  // namespace WindowScaling

#endif
