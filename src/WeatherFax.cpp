/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  weather fax Plugin
 * Author:   Sean D'Epagnier
 *
 ***************************************************************************
 *   Copyright (C) 2017 by Sean D'Epagnier                                 *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   51 Franklin Street, Fifth Floor, Boston, MA 02110-1301,  USA.         *
 ***************************************************************************
 */

#include <algorithm>
#include <cctype>
#include <list>
#include <string>
#include <vector>

#include "tinyxml.h"

#include "weatherfax_pi.h"
#include "WeatherFaxImage.h"
#include "WeatherFax.h"
#include "DecoderOptionsDialog.h"
#include "WeatherFaxWizard.h"
#include "AboutDialog.h"
#include "icons.h"

#include "georef.h"

#include "wximgkap.h"
#include "TiffDecoder.h"
#include "WindowScaling.h"

#include <wx/file.h>

#ifdef __OCPN__ANDROID__
#include <qdebug.h>
#include <QImage>
#endif

/* XPM */
const char * box_xpm[] = {
"20 20 3 1",
" 	c None",
".	c #FFFFFF",
"+	c #333333",
"....................",
".++++++++++++++++++.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".+................+.",
".++++++++++++++++++.",
"...................."};

/* XPM */
const char * check_xpm[] = {
"20 20 3 1",
" 	c None",
".	c #FFFFFF",
"+	c #333333",
"....................",
".++++++++++++++++++.",
".+................+.",
".+.++..........++.+.",
".+.+++........+++.+.",
".+..+++......+++..+.",
".+...+++....+++...+.",
".+....+++..+++....+.",
".+.....++++++.....+.",
".+......++++......+.",
".+......++++......+.",
".+.....++++++.....+.",
".+....+++..+++....+.",
".+...+++....+++...+.",
".+..+++......+++..+.",
".+.+++........+++.+.",
".+.++..........++.+.",
".+................+.",
".++++++++++++++++++.",
"...................."};

/* replace characters a in input with b */
wxString ReplaceChar(wxString input, wxChar a, wxChar b)
{
    wxString output;
    for(unsigned int i=0; i<input.length(); i++)
        if(input[i] == a)
            output += b;
        else
            output += input[i];
    return output;
}

double AttributeDouble(TiXmlElement *e, const char *name, double def)
{
    const char *attr = e->Attribute(name);
    if(!attr)
        return def;
    char *end;
    double d = strtod(attr, &end);
    if(end == attr)
        return def;
    return d;
}

int AttributeInt(TiXmlElement *e, const char *name, int def)
{
    const char *attr = e->Attribute(name);
    if(!attr)
        return def;
    char *end;
    long d = strtol(attr, &end, 10);
    if(end == attr)
        return def;
    return d;
}

#define FAIL(X) do { error = X; goto failed; } while(0)
#define FAIL2(X) do { error = X; goto failed2; } while(0)
static void LoadCoordinatesFromXml(WeatherFaxImageCoordinateList &coords, wxString coordinatesets)
{
    TiXmlDocument doc_default;

    wxString error;
    wxString coordinatesets_path = weatherfax_pi::StandardWriteablePath();
    wxString s = wxFileName::GetPathSeparator();
    wxString default_coordinatesets_path = GetPluginDataDir("weatherfax_pi") + s + _T("data") + s;

    coords.DeleteContents(true);
    if(!doc_default.LoadFile((default_coordinatesets_path + coordinatesets).mb_str()))
        FAIL(_("Failed to load coordinate sets"));
    else {
        TiXmlHandle root(doc_default.RootElement());

        if(strcmp(root.Element()->Value(), "WeatherFaxCoordinates"))
            FAIL(_("Invalid xml file"));

        for(TiXmlElement* e = root.FirstChild().Element(); e; e = e->NextSiblingElement())
            if(!strcmp(e->Value(), "Coordinate")) {
                wxString name = wxString::FromUTF8(e->Attribute("Name"));

                WeatherFaxImageCoordinates *coord = new WeatherFaxImageCoordinates(name);

                coord->p1.x = AttributeInt(e, "X1", 0);
                coord->p1.y = AttributeInt(e, "Y1", 0);
                coord->lat1 = AttributeDouble(e, "Lat1", 0);
                coord->lon1 = AttributeDouble(e, "Lon1", 0);

                coord->p2.x = AttributeInt(e, "X2", 0);
                coord->p2.y = AttributeInt(e, "Y2", 0);
                coord->lat2 = AttributeDouble(e, "Lat2", 0);
                coord->lon2 = AttributeDouble(e, "Lon2", 0);

                wxString rotation = wxString::FromUTF8(e->Attribute("Rotation"));
                if(rotation == _T("CW"))
                    coord->rotation = WeatherFaxImageCoordinates::CW;
                else if(rotation == _T("CCW"))
                    coord->rotation = WeatherFaxImageCoordinates::CCW;
                else if(rotation == _T("180"))
                    coord->rotation = WeatherFaxImageCoordinates::R180;
                else
                    coord->rotation = WeatherFaxImageCoordinates::NONE;

                coord->mapping = WeatherFaxImageCoordinates::GetMapType
                    (wxString::FromUTF8(e->Attribute("Mapping")));

                coord->inputpole.x = AttributeInt(e, "InputPoleX", 0);
                coord->inputpole.y = AttributeInt(e, "InputPoleY", 0);
                coord->inputequator = AttributeDouble(e, "InputEquator", 0);

                coord->inputtrueratio = AttributeDouble(e, "InputTrueRatio", 1.0);
                coord->mappingmultiplier = AttributeDouble(e, "MappingMultiplier", 1.0);
                coord->mappingratio = AttributeDouble(e, "MappingRatio", 1.0);

                //std::string m = name.ToStdString();
                //printf("Adding %s\n", m.c_str());
                coords.Append(coord);
            } else
                FAIL(_("Unrecognized xml node: ") + wxString::FromUTF8(e->Value()));
    }
failed:
    wxLogMessage(_("Weather Fax") + " : "+ error);

    // merge the "Writable" coordinatesets
    TiXmlDocument doc_update;
    if(!doc_update.LoadFile((coordinatesets_path + coordinatesets).mb_str()))
        FAIL2(_("Failed to load coordinate sets"));
    else {
        TiXmlHandle root(doc_update.RootElement());

        if(strcmp(root.Element()->Value(), "WeatherFaxCoordinates"))
            FAIL2(_("Invalid xml file"));

        for(TiXmlElement* e = root.FirstChild().Element(); e; e = e->NextSiblingElement()) {
            if (!strcmp(e->Value(), "Coordinate")) {
                wxString name = wxString::FromUTF8(e->Attribute("Name"));

                WeatherFaxImageCoordinates* coord_update =
                    new WeatherFaxImageCoordinates(name);

                coord_update->p1.x = AttributeInt(e, "X1", 0);
                coord_update->p1.y = AttributeInt(e, "Y1", 0);
                coord_update->lat1 = AttributeDouble(e, "Lat1", 0);
                coord_update->lon1 = AttributeDouble(e, "Lon1", 0);

                coord_update->p2.x = AttributeInt(e, "X2", 0);
                coord_update->p2.y = AttributeInt(e, "Y2", 0);
                coord_update->lat2 = AttributeDouble(e, "Lat2", 0);
                coord_update->lon2 = AttributeDouble(e, "Lon2", 0);

                wxString rotation =
                    wxString::FromUTF8(e->Attribute("Rotation"));
                if (rotation == _T("CW"))
                    coord_update->rotation = WeatherFaxImageCoordinates::CW;
                else if (rotation == _T("CCW"))
                    coord_update->rotation = WeatherFaxImageCoordinates::CCW;
                else if (rotation == _T("180"))
                    coord_update->rotation = WeatherFaxImageCoordinates::R180;
                else
                    coord_update->rotation = WeatherFaxImageCoordinates::NONE;

                coord_update->mapping = WeatherFaxImageCoordinates::GetMapType(
                    wxString::FromUTF8(e->Attribute("Mapping")));

                coord_update->inputpole.x = AttributeInt(e, "InputPoleX", 0);
                coord_update->inputpole.y = AttributeInt(e, "InputPoleY", 0);
                coord_update->inputequator =
                    AttributeDouble(e, "InputEquator", 0);

                coord_update->inputtrueratio =
                    AttributeDouble(e, "InputTrueRatio", 1.0);
                coord_update->mappingmultiplier =
                    AttributeDouble(e, "MappingMultiplier", 1.0);
                coord_update->mappingratio =
                    AttributeDouble(e, "MappingRatio", 1.0);

                // Search in default_doc for an exact name match
                // If found, update the record
                bool bfound = false;
                for (size_t i = 0; i < coords.GetCount(); i++) {
                    if (coords[i]->name == name) {
                      std::string m = name.ToStdString();
                      printf("   Updating %s\n", m.c_str());

                      coords[i]->p1.x = coord_update->p1.x;
                      coords[i]->p1.y = coord_update->p1.y;
                      coords[i]->lat1 = coord_update->lat1;
                      coords[i]->lon1 = coord_update->lon1;

                      coords[i]->p2.x = coord_update->p2.x;
                      coords[i]->p2.y = coord_update->p2.y;
                      coords[i]->lat2 = coord_update->lat2;
                      coords[i]->lon2 = coord_update->lon2;

                      coords[i]->rotation = coord_update->rotation;
                      coords[i]->mapping = coord_update->mapping;

                      coords[i]->inputpole.x = coord_update->inputpole.x;
                      coords[i]->inputpole.y = coord_update->inputpole.y;
                      coords[i]->inputequator = coord_update->inputequator;

                      coords[i]->inputtrueratio = coord_update->inputtrueratio;
                      coords[i]->mappingmultiplier =
                          coord_update->mappingmultiplier;
                      coords[i]->mappingratio = coord_update->mappingratio;

                      delete coord_update;

                      bfound = true;
                      break;  // i loop
                    }
                }             // i loop

                if (!bfound) {
                    // std::string m = name.ToStdString();
                    // printf("Adding %s\n", m.c_str());
                    coords.Append(coord_update);
                }
            }
            else
              FAIL2(_("Unrecognized xml node: ") + wxString::FromUTF8(e->Value()));
        }
    }
    return;
failed2:
    wxLogMessage(_("Weather Fax") + " : "+ error);
//    wxMessageDialog mdlg(NULL, "file: " + coordinatesets_path + coordinatesets + " : " + error, _("Weather Fax"), wxOK | wxICON_ERROR);
//    mdlg.ShowModal();
}

WeatherFax::WeatherFax( weatherfax_pi &_weatherfax_pi, wxWindow* parent)
    : WeatherFaxBase( parent ),
      m_SchedulesDialog(_weatherfax_pi, this),
      m_InternetRetrievalDialog(_weatherfax_pi, this),
      m_weatherfax_pi(_weatherfax_pi)
{
    wxIcon icon;
    icon.CopyFromBitmap(*_img_weatherfax);
    m_SchedulesDialog.SetIcon(icon);
    m_InternetRetrievalDialog.SetIcon(icon);

    UpdateMenuStates();

    LoadCoordinatesFromXml(m_BuiltinCoords, _T("CoordinateSets.xml"));
    if(m_BuiltinCoords.empty()) {
        wxMessageDialog mdlg(this, _("CoordinateSets.xml failed to load1"),
                             _("Weather Fax"), wxOK | wxICON_WARNING);
        mdlg.ShowModal();
    }

    LoadCoordinatesFromXml(m_UserCoords, _T("UserCoordinateSets.xml"));

    if(m_weatherfax_pi.m_bLoadSchedulesStart)
        m_SchedulesDialog.Load();

    m_tDeleteAudioWizard.Connect(wxEVT_TIMER, wxTimerEventHandler( WeatherFax::OnDeleteWizardTimer ), NULL, this);

#ifdef __OCPN__ANDROID__
    // no pan gesture on the window itself: it has no handler for one, and
    // it took the drags of the sliders (the watchdog plugin found the same).
    // Nor on the fax list: it moved the window, so a drag on the list's
    // scroll bar moved the window instead of scrolling the list. The window
    // is moved by its background (WindowScaling::MakeMovable).
// Leamas patch
//    m_lFaxes->Connect( wxEVT_LEFT_DOWN, wxMouseEventHandler( WeatherFaxBase::OnLeftDown ), NULL, this );
//    m_lFaxes->Connect( wxEVT_LEFT_UP, wxMouseEventHandler( WeatherFaxBase::OnLeftUp ), NULL, this );
    m_lFaxes->Connect( wxEVT_LEFT_DOWN, wxMouseEventHandler( WeatherFax::OnLeftDown ), NULL, this );
    m_lFaxes->Connect( wxEVT_LEFT_UP, wxMouseEventHandler( WeatherFax::OnLeftUp ), NULL, this );
    m_tDownTimer.Connect(wxEVT_TIMER, wxTimerEventHandler
                         ( WeatherFax::OnDownTimer ), NULL, this);

    CreateAndroidMenuButtons();
#endif
    m_transparencyRow = CompactTransparency();

#ifdef __OCPN__ANDROID__
    // before Prepare, so that the window is fit to the screen with it: added
    // after, it made the slider line wider than the window, which then cut
    // off the end of the line, Invert and the grip
    if (m_transparencyRow) {
        wxWindow *grip = WindowScaling::MakeResizeGrip(this, this);
        if (grip) m_transparencyRow->Add(grip, 0, wxALIGN_BOTTOM);
    }
#endif

    SetDayBackground();
    WindowScaling::Prepare(this);
    WindowScaling::PrepareMenu(m_menu1, this);
    WindowScaling::PrepareMenu(m_menu2, this);
    WindowScaling::PrepareMenu(m_menu3, this);
    WindowScaling::PrepareMenu(m_menu4, this);
    Fit();
#ifdef __OCPN__ANDROID__
    // Opened at the size the layout was drawn for; after that the window
    // may be made smaller with the grip, down to a fax list of a few lines
    // (the layout's minimum size is kept for that first size only).
    if (wxSizer *sizer = GetSizer()) sizer->SetMinSize(wxSize(0, 0));
    m_lFaxes->SetMinSize(wxSize(GetCharWidth() * 12, GetCharHeight() * 4));
    // and on the screen: a window fit taller than the screen is cut to it,
    // and laid out again, so the fax list gives up the height and the
    // sliders and the grip stay in view at the bottom
    WindowScaling::KeepOnScreen(this);
    Layout();
#endif
    WindowScaling::MakeMovable(this);
}

void WeatherFax::SetDayBackground()
{
#ifdef __WXMSW__
    // The controls sit on the frame itself, and on Windows a frame's own
    // background is the dark grey of an application workspace; OpenCPN's
    // day color scheme puts it back. Use the background of a dialog.
    const wxColour face = wxSystemSettings::GetColour(wxSYS_COLOUR_BTNFACE);
    SetBackgroundColour(face);
    // the sliders, taken out of their box onto the frame, were drawn on
    // black: give them the grey of the dialog too
    m_sTransparency->SetBackgroundColour(face);
    m_sWhiteTransparency->SetBackgroundColour(face);
    m_sTransparency->Refresh();
    m_sWhiteTransparency->Refresh();
    Refresh();
#endif
}

static void SaveCoordinatesToXml(WeatherFaxImageCoordinateList &coords, wxString filename)
{
    if(coords.empty()) // do not make blank file
        return;

    TiXmlDocument doc;
    TiXmlDeclaration* decl = new TiXmlDeclaration( "1.0", "utf-8", "" );
    doc.LinkEndChild( decl );

    TiXmlElement * root = new TiXmlElement( "WeatherFaxCoordinates" );
    doc.LinkEndChild( root );

    for(unsigned int i=0; i<coords.GetCount(); i++) {
        TiXmlElement *c = new TiXmlElement( "Coordinate" );

        c->SetAttribute("Name", coords[i]->name.mb_str());

        c->SetAttribute("X1", wxString::Format(_T("%d"), coords[i]->p1.x).mb_str());
        c->SetAttribute("Y1", wxString::Format(_T("%d"), coords[i]->p1.y).mb_str());
        c->SetAttribute("Lat1", wxString::Format(_T("%.5f"), coords[i]->lat1).mb_str());
        c->SetAttribute("Lon1", wxString::Format(_T("%.5f"), coords[i]->lon1).mb_str());

        c->SetAttribute("X2", wxString::Format(_T("%d"), coords[i]->p2.x).mb_str());
        c->SetAttribute("Y2", wxString::Format(_T("%d"), coords[i]->p2.y).mb_str());
        c->SetAttribute("Lat2", wxString::Format(_T("%.5f"), coords[i]->lat2).mb_str());
        c->SetAttribute("Lon2", wxString::Format(_T("%.5f"), coords[i]->lon2).mb_str());

        switch(coords[i]->rotation) {
        case WeatherFaxImageCoordinates::CW:  c->SetAttribute("Rotation", "CW"); break;
        case WeatherFaxImageCoordinates::CCW: c->SetAttribute("Rotation", "CCW"); break;
        case WeatherFaxImageCoordinates::R180: c->SetAttribute("Rotation", "180"); break;
        default: break;
        }

        c->SetAttribute("Mapping", WeatherFaxImageCoordinates::MapName(coords[i]->mapping).mb_str());

        if(coords[i]->mapping != WeatherFaxImageCoordinates::MERCATOR) {
            if(coords[i]->mapping != WeatherFaxImageCoordinates::FIXED_FLAT)
                c->SetAttribute("InputPoleX", wxString::Format
                                (_T("%d"), coords[i]->inputpole.x).mb_str());
            c->SetAttribute("InputPoleY", wxString::Format
                            (_T("%d"), coords[i]->inputpole.y).mb_str());
            c->SetAttribute("InputEquator", wxString::Format
                            (_T("%.5f"), coords[i]->inputequator).mb_str());
            c->SetAttribute("InputTrueRatio", wxString::Format
                            (_T("%.4f"), coords[i]->inputtrueratio).mb_str());
        }

        c->SetAttribute("MappingMultiplier", wxString::Format
                        (_T("%.4f"), coords[i]->mappingmultiplier).mb_str());
        c->SetAttribute("MappingRatio", wxString::Format
                        (_T("%.4f"), coords[i]->mappingratio).mb_str());

        root->LinkEndChild(c);
    }

    wxString coordinatesets_path = weatherfax_pi::StandardWriteablePath();
    if(!doc.SaveFile((coordinatesets_path + filename).mb_str()))
        wxLogMessage(_("Weather Fax") + wxString(_T(": ")) + _("Failed to save xml file: ") + filename);
}

WeatherFax::~WeatherFax()
{
    m_activeDialog = nullptr;

    // audio captures still open: stop their decoder threads now, while
    // this window and its dialogs are whole (they were left to be
    // destroyed with the window's children, after this was taken apart)
    m_tDeleteAudioWizard.Stop();
    m_SchedulesDialog.m_CaptureWizard = NULL;
    for(std::list<WeatherFaxWizard *>::iterator it = m_AudioWizards.begin();
        it != m_AudioWizards.end(); it++)
        delete *it;
    m_AudioWizards.clear();
#ifdef __OCPN__ANDROID__
    m_tDownTimer.Stop();
#endif
    SaveCoordinatesToXml(m_BuiltinCoords, _T("CoordinateSets.xml"));
    SaveCoordinatesToXml(m_UserCoords, _T("UserCoordinateSets.xml"));

    for(unsigned int i=0; i<m_Faxes.size(); i++)
        delete m_Faxes[i];

#ifdef __OCPN__ANDROID__
    // detached from the menu bar in CreateAndroidMenuButtons, so ours
    delete m_menu1;
    delete m_menu2;
    delete m_menu3;
#endif
}


#ifdef __OCPN__ANDROID__
void WeatherFax::OnEvtPanGesture( wxQT_PanGestureEvent &event)
{
    switch(event.GetState()){
        case GestureStarted:
            m_startPos = GetPosition();
            m_startMouse = event.GetCursorPos(); //g_mouse_pos_screen;
            break;
        default:
        {
            wxPoint pos = event.GetCursorPos();
            int x = wxMax(0, pos.x + m_startPos.x - m_startMouse.x);
            int y = wxMax(0, pos.y + m_startPos.y - m_startMouse.y);
            int xmax = ::wxGetDisplaySize().x - GetSize().x;
            x = wxMin(x, xmax);
            int ymax = ::wxGetDisplaySize().y - GetSize().y;          // Some fluff at the bottom
            y = wxMin(y, ymax);

            Move(x, y);
            m_tDownTimer.Stop();
        } break;
    }
}

void WeatherFax::OnLeftDown( wxMouseEvent& event )
{
    m_tDownTimer.Start(1200, true);
    m_downPos = event.GetPosition();
}

void WeatherFax::OnLeftUp( wxMouseEvent& event )
{
    m_tDownTimer.Stop();
}

void WeatherFax::OnDownTimer( wxTimerEvent & )
{
    m_lFaxes->PopupMenu( m_menu4, m_downPos );
}

void WeatherFax::CreateAndroidMenuButtons()
{
    // A menu attached to a menu bar cannot be popped up, so take the menus
    // off the (invisible) menu bar. Their items and the handlers bound to
    // them in WeatherFaxBase stay as they are, and so does UpdateMenuStates.
    m_menubar1->Remove(2);
    m_menubar1->Remove(1);
    m_menubar1->Remove(0);
    SetMenuBar(NULL);
    delete m_menubar1;
    m_menubar1 = NULL;

    wxBoxSizer *buttons = new wxBoxSizer(wxHORIZONTAL);
    struct { wxString label; wxMenu *menu; } entries[] = {
        { _("File"), m_menu1 },
        { _("Retrieve"), m_menu2 },
        { _("Help"), m_menu3 },
    };
    for (auto &entry : entries) {
        wxButton *button = new wxButton(this, wxID_ANY, entry.label);
        wxMenu *menu = entry.menu;
        button->Bind(wxEVT_BUTTON, [this, button, menu](wxCommandEvent &) {
            PopupMenuBelow(button, menu);
        });
        buttons->Add(button, 0, wxALL, 5);
    }

    // close, as File > Close does, at the right where a title bar has it
    buttons->AddStretchSpacer();
    wxButton *close = new wxButton(this, wxID_ANY, _("Close"), wxDefaultPosition,
                                   wxDefaultSize, wxBU_EXACTFIT);
    close->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Close(); });
    buttons->Add(close, 0, wxALL, 5);

    // put the buttons above the fax list, keeping the list as the row
    // that grows
    wxFlexGridSizer *sizer = dynamic_cast<wxFlexGridSizer *>(GetSizer());
    if (sizer) {
        sizer->Insert(0, buttons, 0, wxEXPAND);
        sizer->RemoveGrowableRow(0);
        sizer->AddGrowableRow(1);
    } else
        GetSizer()->Insert(0, buttons, 0, wxEXPAND);
}

void WeatherFax::PopupMenuBelow(wxWindow *button, wxMenu *menu)
{
    UpdateMenuStates();
    button->PopupMenu(menu, 0, button->GetSize().y);
}
#endif

wxBoxSizer *WeatherFax::CompactTransparency()
{
    // The layout has the two sliders one above the other in a box, with
    // Invert below them. Put them side by side, each under its own label,
    // with Invert at the end of the line, so the fax list has the room.
    wxStaticBoxSizer *box =
        wxDynamicCast(m_sTransparency->GetContainingSizer(), wxStaticBoxSizer);
    wxSizer *sizer = GetSizer();
    if (!box || !sizer)
        return NULL;
    int index = -1;
    wxSizerItemList &items = sizer->GetChildren();
    for (size_t i = 0; i < items.GetCount(); i++)
        if (items[i]->GetSizer() == box)
            index = i;
    if (index < 0)
        return NULL;

    wxWindow *controls[] = { m_sTransparency, m_sWhiteTransparency, m_cInvert };
    for (wxWindow *control : controls) {
        box->Detach(control);
        control->Reparent(this);
    }

    wxFlexGridSizer *grid = new wxFlexGridSizer(2, 3, 0, 0);
    grid->AddGrowableCol(0);
    grid->AddGrowableCol(1);
    grid->SetFlexibleDirection(wxBOTH);
    grid->Add(new wxStaticText(this, wxID_ANY, _("Fax transparency")), 0,
              wxLEFT | wxRIGHT | wxTOP, 5);
    grid->Add(new wxStaticText(this, wxID_ANY, _("Background")), 0,
              wxLEFT | wxRIGHT | wxTOP, 5);
    // Invert's text with the other labels, its check box under it
    grid->Add(new wxStaticText(this, wxID_ANY, m_cInvert->GetLabel()), 0,
              wxALIGN_CENTER_HORIZONTAL | wxLEFT | wxRIGHT | wxTOP, 5);
    m_cInvert->SetLabel(wxEmptyString);
    grid->Add(m_sTransparency, 0, wxEXPAND | wxALL, 5);
    grid->Add(m_sWhiteTransparency, 0, wxEXPAND | wxALL, 5);
    grid->Add(m_cInvert, 0, wxALIGN_CENTER | wxALL, 5);

    // the box sizer goes, and with it its static box
    sizer->Detach(box);
    delete box;

    // Each row its own height: the layout's grid made every row as tall as
    // the fax list's (its rows were not flexible), so the sliders were at
    // the top of a row as tall as the list, and not at the bottom of the
    // window. Now only the fax list grows with the window, and the
    // sliders stay at its bottom.
    if (wxFlexGridSizer *grid = wxDynamicCast(sizer, wxFlexGridSizer))
        grid->SetFlexibleDirection(wxBOTH);

    // a row, so that Android can end it with the window's resize grip
    wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
    row->Add(grid, 1, wxEXPAND);
    sizer->Insert(index, row, 0, wxEXPAND | wxLEFT | wxRIGHT, 5);
    return row;
}

void WeatherFax::EnableDisplayControls(bool enable)
{
    m_sTransparency->Enable(enable);
    m_sWhiteTransparency->Enable(enable);
    m_cInvert->Enable(enable);
}

void WeatherFax::OnFaxes( wxCommandEvent& event )
{
    UpdateMenuStates();

    /* take first selection.. we could do an average for sliders, but whatever */
    int selection;
    for(selection = 0; !m_lFaxes->IsSelected(selection); selection++)
        if(selection == (int)m_Faxes.size())
            return;

    WeatherFaxImage &img = *m_Faxes[selection];
    m_sTransparency->SetValue(img.m_iTransparency);
    m_sWhiteTransparency->SetValue(img.m_iWhiteTransparency);
    m_cInvert->SetValue(img.m_bInvert);

    RequestRefresh( m_parent );
}

void WeatherFax::WizardFinished(WeatherFaxWizard *wizard)
{
    int selection = m_lFaxes->Append(wizard->FaxName);
    m_Faxes.push_back(&wizard->GetImage());

    m_lFaxes->DeselectAll();
    m_lFaxes->SetSelection(selection);
    Goto(selection);

    RequestRefresh( m_parent );
    UpdateMenuStates();

    WeatherFaxImageCoordinateList &CurrentWizardBuiltinCoordList = wizard->GetBuiltinCoords();
    if(CurrentWizardBuiltinCoordList.GetCount())
        m_BuiltinCoords.Append(CurrentWizardBuiltinCoordList[0]);
}

bool WeatherFax::WizardCleanup(WeatherFaxWizard *wizard)
{
    std::list<WeatherFaxWizard *>::iterator it;
    for(it = m_AudioWizards.begin(); it != m_AudioWizards.end(); it++)
        if(*it == wizard)
            break;

    if(it == m_AudioWizards.end())
        return false;

    if(m_AudioWizards.size() <= 1)
        m_mCapture->Enable();

    m_tDeleteAudioWizard.Start(10, wxTIMER_ONE_SHOT);
    return true;
}

WeatherFaxWizard* WeatherFax::OpenWav(wxString filename, long offset, wxString station, wxString area, wxString contents)
{
#ifdef __OCPN__ANDROID__
    // no sound input in the Android build: capture reads one through
    // PortAudio or /dev/dsp, and Android has neither
    if(filename.empty()) {
        wxMessageDialog mdlg(this, _("Audio capture is not available on Android.\n\n"
                                     "Capture records the sound of a radio fax with a microphone "
                                     "and decodes it. On Android, record the fax as a WAV file "
                                     "with another app, then open it with File > Open."),
                             _("Weather Fax"), wxOK | wxICON_INFORMATION);
        mdlg.ShowModal();
        return NULL;
    }
#endif

    int transparency = m_sTransparency->GetValue();
    int whitetransparency = m_sWhiteTransparency->GetValue();
    bool invert = m_cInvert->GetValue();

    WeatherFaxImage *img = new WeatherFaxImage(wxNullImage, transparency, whitetransparency, invert);
    wxString name = station.size() && area.size() ? (station + _T(" - ") + area) : _T("");

    for(unsigned int i=0; i<m_BuiltinCoords.GetCount(); i++)
        if(name == m_BuiltinCoords[i]->name)
            img->m_Coords = m_BuiltinCoords[i];

    FaxDecoderCaptureSettings CaptureSettings = m_weatherfax_pi.m_CaptureSettings;
    if(!filename.empty()) {
        CaptureSettings.type = FaxDecoderCaptureSettings::FILE;
        CaptureSettings.filename = filename;
        CaptureSettings.offset = offset;
    } else
        CaptureSettings.type = FaxDecoderCaptureSettings::AUDIO;

    WeatherFaxImageCoordinateList *coords = name.size() ? NULL : &m_UserCoords;
    WeatherFaxWizard *wizard = new WeatherFaxWizard
        (*img, CaptureSettings, *this, coords, name);

    if(wizard->m_decoder.m_CaptureSettings.type == FaxDecoderCaptureSettings::NONE) {
        delete img;
        delete wizard;
        return NULL;
    }

    m_mCapture->Enable(false);

    wizard->FaxName  = station.size() && contents.size() ? (station + _T(" - ") + contents) :
        filename.size() ? filename : wxString(_("Audio Capture") );
    wizard->Show();

    m_AudioWizards.push_back(wizard);
    return wizard;
}

// Read an image file into img, or say in error why it cannot be read.
//
// wxWidgets reads most images, but OpenCPN's wxWidgets on Android has no
// TIFF support, the format of the NOAA radiofax charts: those are read by
// the plugin's own TIFF reader, and on Android Qt is tried last.
static bool LoadFaxImage(const wxString &filename, wxImage &img, wxString &error)
{
    std::vector<unsigned char> data;
    {
        wxFile file;
        wxLogNull nolog;
        if (!wxFileExists(filename) || !file.Open(filename)) {
            error = _("The file does not exist or cannot be read.");
            return false;
        }
        wxFileOffset length = file.Length();
        if (length > 0) {
            data.resize((size_t)length);
            if (file.Read(data.data(), data.size()) != (ssize_t)data.size())
                data.clear();
        }
    }
    if (data.empty()) {
        error = _("The file is empty: the download may have failed.");
        return false;
    }

    {
        wxLogNull nolog;  // a failed attempt here is not an error yet
        if (!img.CanRead(filename))
            ::wxInitAllImageHandlers();
        if (img.CanRead(filename) && img.LoadFile(filename))
            return true;
    }

    wxString tifferror;
    if (tiffdecoder::IsTiff(data.data(), data.size())) {
        tiffdecoder::Image tiff;
        std::string reason;
        if (tiffdecoder::Decode(data.data(), data.size(), tiff, reason)) {
            img.Create(tiff.width, tiff.height, false);
            memcpy(img.GetData(), tiff.rgb.data(), tiff.rgb.size());
            return true;
        }
        tifferror = _("The TIFF image could not be read: ") + wxString(reason);
    }

#ifdef WIN32
    {
        // attempt to convert using PVW32Con.exe
        wxString s = wxFileName::GetPathSeparator();
        wxString pvw32con =
            GetPluginDataDir("weatherfax_pi") + s + _T("PVW32Con.exe");
        if (wxFileExists(pvw32con)) {
            wxString cmd = pvw32con + _T(" \"") + filename +
                           _T("\" -t --o \"" + filename + _T("\""));
            int ret = ::wxExecute(cmd, wxEXEC_SYNC);
            wxLogMessage(_("try to execute :") + cmd + _T("\nreturn code ") +
                         wxString::Format(_T("%d"), ret));
            wxLogNull nolog;
            if (img.LoadFile(filename))
                return true;
        }
    }
#endif

#ifdef __OCPN__ANDROID__
    {
        QImage qimg;
        if (qimg.load(QString::fromUtf8(filename.utf8_str().data())) && !qimg.isNull()) {
            qimg = qimg.convertToFormat(QImage::Format_RGB888);
            int w = qimg.width(), h = qimg.height();
            img.Create(w, h, false);
            for (int y = 0; y < h; y++)
                memcpy(img.GetData() + (size_t)y * w * 3, qimg.constScanLine(y), w * 3);
            return true;
        }
    }
#endif

    if (!tifferror.empty()) {
        error = tifferror;
        return false;
    }

    // say what the file is when it is not an image
    std::string head(data.begin(), data.begin() + std::min<size_t>(data.size(), 512));
    std::transform(head.begin(), head.end(), head.begin(),
                   [](char c) { return (char)std::tolower((unsigned char)c); });
    size_t start = head.find_first_not_of(" \t\r\n");
    if (start != std::string::npos &&
        (head.compare(start, 1, "<") == 0 || head.find("<html") != std::string::npos))
        error = _("The file is a web page, not an image: the server probably sent an error page.");
    else
        error = _("The image format is not supported.");
    return false;
}

bool WeatherFax::OpenImage(wxString filename, wxString station, wxString area, wxString contents) {
    int transparency = m_sTransparency->GetValue();
    int whitetransparency = m_sWhiteTransparency->GetValue();
    bool invert = m_cInvert->GetValue();

    WeatherFaxImageCoordinateList BuiltinCoordList;
    wxImage wimg;
    wxString error;
    if (!LoadFaxImage(filename, wimg, error)) {
        wxMessageDialog mdlg(this, _("Failed to load input file: ") + filename +
                             _T("\n\n") + error,
                             _("Weather Fax"), wxOK | wxICON_ERROR);
        mdlg.ShowModal();
        return false;
    }

    WeatherFaxImage* img =
        new WeatherFaxImage(wimg, transparency, whitetransparency, invert);
    wxString name =
        station.size() && area.size() ? (station + _T(" - ") + area) : _T("");
#ifdef __OCPN__ANDROID__
    qDebug() << "image ok";
#endif
    for (unsigned int i = 0; i < m_BuiltinCoords.GetCount(); i++) {
      if (name == m_BuiltinCoords[i]->name) {
        img->m_Coords = m_BuiltinCoords[i];
        img->MakePhasedImage();
        if (img->MakeMappedImage(this)) goto wizarddone;
      }
    }

    {
        FaxDecoderCaptureSettings CaptureSettings = m_weatherfax_pi.m_CaptureSettings;
        CaptureSettings.type = FaxDecoderCaptureSettings::NONE;

#ifdef __OCPN__ANDROID__
        qDebug() << "create wizard...";
#endif
        WeatherFaxWizard wizard(*img, CaptureSettings, *this, name.size() ? &BuiltinCoordList : &m_UserCoords, name);
#ifdef __OCPN__ANDROID__
        qDebug() << "run wizard...";
#endif
        wizard.RunWizard(0);
        if(wizard.GetReturnCode() == wxID_OK) {
            if(name.size() == 0) {
                wxFileName filenamec(filename);
                name = filenamec.GetFullName();
            }
        } else {
            delete img;
            return true;
        }
    }

wizarddone:
    name = station.size() && contents.size() ? (station + _T(" - ") + contents) : filename;
    int selection = m_lFaxes->Append(name);
    m_Faxes.push_back(img);

    m_lFaxes->DeselectAll();
    m_lFaxes->SetSelection(selection);
    Goto(selection);

    RequestRefresh( m_parent );
    UpdateMenuStates();

    if(BuiltinCoordList.GetCount())
        m_BuiltinCoords.Append(BuiltinCoordList[0]);
    return true;
}

void WeatherFax::Goto(int selection)
{
    assert(selection >= 0);
    WeatherFaxImage &image = *m_Faxes[selection];
    double lat0 = image.m_Coords->lat(0), lat1 = image.m_Coords->lat(image.m_mappedimg.GetHeight());
    double lon0 = image.m_Coords->lon(0), lon1 = image.m_Coords->lon(image.m_mappedimg.GetWidth());
    if(lon0 - lon1 > 180)
        lon1 += 360;

    double distance;
#if 0 // for opencpn 3.3 and later
    DistanceBearingMercator_Plugin(lat0, lon0, lat1, lon1, NULL, &distance);
#else
    WFDistanceBearingMercator(lat0, lon0, lat1, lon1, NULL, &distance);
#endif
    if(!isnan(distance))
        JumpToPosition((lat0 + lat1) / 2, (lon0 + lon1) / 2, .5/distance);
}

void WeatherFax::OnOpen( wxCommandEvent& event )
{
    wxString filename;
    int response = PlatformFileSelectorDialog(this, &filename, _("Choose a file"), m_weatherfax_pi.m_path, "", _( "\
Supported Files|*.BMP;*.bmp;*.XBM;*.xbm;*.XPM;*.xpm;\
*.TIF;*.tif;*.TIFF;*.tiff;*.GIF;*.gif;*.JPEG;*.jpeg;*.JPG;*.jpg;*.PNM;*.pnm;*.PNG;*.png;\
*.PCX;*.pcx;*.PICT;*.pict;*.TGA;*.tga;*.WAV;*.wav|\
All files (*.*)|*.*" ));

    if( response == wxID_OK ) {
        wxFileName filenamec(filename);
        m_weatherfax_pi.m_path = filenamec.GetPath();
        if(filenamec.GetExt() == _T("wav") || filenamec.GetExt() == _T("WAV")) {
            if(m_AudioWizards.size()) {
                wxMessageDialog mdlg(this, _("Cannot open audio weather fax already in progress."),
                                     _("Weather Fax"), wxOK | wxICON_ERROR);
                mdlg.ShowModal();
                return;
            }
            OpenWav(filename);
        } else
            OpenImage(filename);
    }
}

void WeatherFax::OnSaveAs( wxCommandEvent& event )
{
    for(int selection = 0; selection < (int)m_Faxes.size(); selection++) {
        if(!m_lFaxes->IsSelected(selection))
            continue;

        WeatherFaxImage &image = *m_Faxes[selection];

        wxFileDialog saveDialog
            ( this, _( "Save Weather Fax To Image" ),
              m_weatherfax_pi.m_export_path, image.m_Coords->name + _T(".png"),
              _ ( "\
All files (*.*)|*.*" ), wxFD_SAVE);
#ifdef __OCPN__ANDROID__
        wxSize sz = ::wxGetDisplaySize();
        saveDialog.SetSize(0, 0, sz.x, sz.y-40);
#endif

        if( saveDialog.ShowModal() == wxID_OK ) {
            wxString filename = saveDialog.GetPath();
            m_weatherfax_pi.m_export_path = saveDialog.GetDirectory();

            if(!image.m_mappedimg.SaveFile(filename)) {
                wxMessageDialog mdlg(this, _("Failed to save file: ") + filename,
                                 _("Weather Fax"), wxOK | wxICON_ERROR);
                mdlg.ShowModal();
            }
        }
    }
}

void WeatherFax::OnEdit( wxCommandEvent& event )
{
    /* take first selection.. we could instead edit all in order... */
    int selection;
    for(selection = 0; !m_lFaxes->IsSelected(selection); selection++)
        if(selection == (int)m_Faxes.size())
            return;

    WeatherFaxImage &image = *m_Faxes[selection];
    WeatherFaxImage backupimage = image;

    bool builtin=false;
    WeatherFaxImageCoordinateList BuiltinCoordList;
    for(unsigned int i=0; i<m_BuiltinCoords.GetCount(); i++)
        if(m_BuiltinCoords[i] == image.m_Coords) {
            BuiltinCoordList.Append(image.m_Coords);
            builtin = true;
        }

    FaxDecoderCaptureSettings CaptureSettings = m_weatherfax_pi.m_CaptureSettings;
    CaptureSettings.type = FaxDecoderCaptureSettings::NONE;
    WeatherFaxWizard wizard(image, CaptureSettings, *this, builtin ? &BuiltinCoordList : &m_UserCoords, _T(""));
    if(wizard.RunWizard(0) == wxID_OK)
        image.FreeData();
    else
        image = backupimage;

    m_parent->SetFocus(); /* try this to see if it helps or not */
    RequestRefresh( m_parent );
}

void WeatherFax::OnGoto( wxCommandEvent& event )
{
    /* take first selection.. we could instead average or something... */
    int selection;
    for(selection = 0; !m_lFaxes->IsSelected(selection); selection++)
        if(selection == (int)m_Faxes.size())
            return;

    Goto(selection);
}

void WeatherFax::OnExport( wxCommandEvent& event )
{
    for(int selection = 0; selection < (int)m_Faxes.size(); selection++) {
        if(!m_lFaxes->IsSelected(selection))
            continue;

        WeatherFaxImage &image = *m_Faxes[selection];

        wxFileDialog saveDialog
            ( this, _( "Save Weather Fax To KAP" ),
              m_weatherfax_pi.m_export_path, image.m_Coords->name + _T(".kap"),
              _ ( "\
KAP Files|*.KAP;*.kap|\
All files (*.*)|*.*" ), wxFD_SAVE);
#ifdef __OCPN__ANDROID__
        wxSize sz = ::wxGetDisplaySize();
        saveDialog.SetSize(0, 0, sz.x, sz.y-40);
#endif
        if( saveDialog.ShowModal() == wxID_OK ) {
            wxString filename = saveDialog.GetPath();
            m_weatherfax_pi.m_export_path = saveDialog.GetDirectory();

            wximgtokap(image, m_weatherfax_pi.m_iExportColors,
                       m_weatherfax_pi.m_bExportDepthMeters ? METERS : FATHOMS,
                       m_weatherfax_pi.m_sExportSoundingDatum.mb_str(), filename.mb_str());
        } else
            break;
    }
}

void WeatherFax::OnDelete( wxCommandEvent& event )
{
    for(int selection = 0; selection < (int)m_Faxes.size(); selection++) {
        if(!m_lFaxes->IsSelected(selection))
            continue;

        delete m_Faxes[selection];
        m_Faxes.erase(m_Faxes.begin() + selection);

        m_lFaxes->Delete(selection);
        UpdateMenuStates();

        RequestRefresh( m_parent );
        selection--;
    }
}

void WeatherFax::TransparencyChanged( wxScrollEvent& event )
{
    bool update = false;
    for(int selection = 0; selection < (int)m_Faxes.size(); selection++) {
        if(!m_lFaxes->IsSelected(selection))
            continue;

        WeatherFaxImage &image = *m_Faxes[selection];
        image.m_iTransparency = event.GetPosition();
        update = true;
    }

    if(update)
        RequestRefresh( m_parent );
}

void WeatherFax::WhiteTransparencyChanged( wxScrollEvent& event )
{
    bool update = false;
    for(int selection = 0; selection < (int)m_Faxes.size(); selection++) {
        if(!m_lFaxes->IsSelected(selection))
            continue;

        WeatherFaxImage &image = *m_Faxes[selection];
        image.m_iWhiteTransparency = event.GetPosition();
        image.FreeData();
        update = true;
    }

    if(update)
        RequestRefresh( m_parent );
}

void WeatherFax::OnInvert( wxCommandEvent& event )
{
    bool update = false;
    for(int selection = 0; selection < (int)m_Faxes.size(); selection++) {
        if(!m_lFaxes->IsSelected(selection))
            continue;

        WeatherFaxImage &image = *m_Faxes[selection];
        image.m_bInvert = event.IsChecked();
        image.FreeData();
        update = true;
    }

    if(update)
        RequestRefresh( m_parent );
}

void WeatherFax::OnCapture( wxCommandEvent& event )
{
    OpenWav(_T(""));
}

void WeatherFax::OnSchedules( wxCommandEvent& event )
{
    m_SchedulesDialog.Load();
    ShowDialogAlone(&m_SchedulesDialog);
}

void WeatherFax::OnInternet( wxCommandEvent& event )
{
    m_InternetRetrievalDialog.Load();
    ShowDialogAlone(&m_InternetRetrievalDialog);
}

void WeatherFax::OnPreferences( wxCommandEvent& event )
{
#ifdef __OCPN__ANDROID__
    WeatherFaxBase::Show(false);  // one window at a time
#endif
    m_weatherfax_pi.ShowPreferencesDialog( this );
#ifdef __OCPN__ANDROID__
    WeatherFaxBase::Show(true);
#endif
}

void WeatherFax::ShowDialogAlone(wxDialog *dialog)
{
#ifdef __OCPN__ANDROID__
    // WeatherFaxBase::Show: the audio capture wizards stay as they are
    m_activeDialog = dialog;
    WeatherFaxBase::Show(false);
    WindowScaling::FillScreen(dialog);
#endif
    dialog->Show();
    dialog->Raise();
}

void WeatherFax::DialogHidden(wxDialog *dialog)
{
    if (!m_activeDialog || m_activeDialog != dialog)
        return;
    m_activeDialog = nullptr;
    WeatherFaxBase::Show(true);
    Raise();
}

bool WeatherFax::IsShownOrActive() const
{
    return IsShown() || (m_activeDialog && m_activeDialog->IsShown());
}

void WeatherFax::HideAll()
{
    m_activeDialog = nullptr;  // so hiding it does not bring this back
    m_SchedulesDialog.Hide();
    m_InternetRetrievalDialog.Hide();
    Show(false);
}

void WeatherFax::OnAbout( wxCommandEvent& event )
{
    AboutDialog dlg(this);
    dlg.ShowModal();
}

bool WeatherFax::DownloadDataFile( wxString filename )
{
    const wxString url = m_weatherfax_pi.m_UpdateDataBaseUrl + filename;
    const wxString target_filename = m_weatherfax_pi.StandardDataPath() + filename;
    const wxString tmp_filename = wxFileName::CreateTempFileName( _T("weatherfax_") );
    _OCPN_DLStatus res = OCPN_downloadFile( url, tmp_filename, _("WeatherFax Data update"),
                            _("Reading Headers: ") + url, wxNullBitmap, this,
                                OCPN_DLDS_ELAPSED_TIME|OCPN_DLDS_ESTIMATED_TIME|OCPN_DLDS_REMAINING_TIME|
                                OCPN_DLDS_SPEED|OCPN_DLDS_SIZE|OCPN_DLDS_URL|
                                OCPN_DLDS_CAN_PAUSE|OCPN_DLDS_CAN_ABORT|
                                OCPN_DLDS_AUTO_CLOSE, DOWNLOAD_TIMEOUT );

    switch( res )
    {
        case OCPN_DL_NO_ERROR:
            if( wxFileExists( target_filename ) )
                wxRenameFile(target_filename, target_filename + _T(".bak"));
            wxRenameFile(tmp_filename, target_filename);
            break;
        case OCPN_DL_UNKNOWN:
        case OCPN_DL_USER_TIMEOUT:
        case OCPN_DL_STARTED:
        case OCPN_DL_FAILED:
        {
            wxMessageDialog mdlg(this, _("Failed to Download: ") +
                                 url + _T("\n") +
                                 _("Verify there is a working internet connection.") + _T("\n") +
                                 _("If the url is incorrect please edit the xml and/or post a bug report."),
                                 _("Weather Fax"), wxOK | wxICON_ERROR);
            mdlg.ShowModal();
            wxRemoveFile( filename );
            return false;
        }
        case OCPN_DL_ABORTED:
            return false;
    }
    return true;
}

void WeatherFax::OnUpdateData( wxCommandEvent& event )
{
    bool bdlOK = false;
    if( DownloadDataFile( _T("WeatherFaxInternetRetrieval_NOAA.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_NOAA_OPC.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_NAVY.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_EUMetSat_ASCAT.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_PWx_Amer_Atl.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_PWx_Euro_Atl.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_LaMMA.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_Europe.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_PWx_India.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_Australia.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_PWx_Pacific.xml") ) &&
      DownloadDataFile( _T("WeatherFaxInternetRetrieval_Misc.xml") ) &&
      DownloadDataFile( _T("CoordinateSets.xml") ) ) {
        m_InternetRetrievalDialog.Load(true);
        bdlOK = true;
    }
    if( DownloadDataFile( _T("WeatherFaxSchedules.xml") ) ) {
        m_SchedulesDialog.Load(true);
    }

    if (bdlOK){
        wxString sCSfile = weatherfax_pi::StandardWriteablePath();
        sCSfile += "CoordinateSets.xml";
        if( wxFileExists( sCSfile ) ) {
            if( wxFileExists( sCSfile + ".save" ) ) {
                wxRemoveFile(sCSfile + _T(".save"));
            }
            wxRenameFile(sCSfile, sCSfile + _T(".save"));
        }

        wxCopyFile(weatherfax_pi::StandardDataPath() + "CoordinateSets.xml",
                   weatherfax_pi::StandardWriteablePath() + "CoordinateSets.xml");

        wxString message = _("Installation xml files updated.");
        message += "\n";
        message += _("User writable coordinateSets.xml renamed to CoordinateSets.xml.save");
        message += "\n";
        message += _("If you have customizations in these files you can merge them manually.");

        wxMessageDialog mdlg(this, message,
                            _("Weather Fax"), wxOK | wxICON_INFORMATION);
        mdlg.ShowModal();

    }
}

bool WeatherFax::Show( bool show )
{
    for(std::list<WeatherFaxWizard *>::iterator it = m_AudioWizards.begin();
        it != m_AudioWizards.end(); it++)
        (*it)->Show(show);
    return WeatherFaxBase::Show(show);
}

void WeatherFax::UpdateMenuStates()
{
    wxArrayInt Selections;
    bool e = m_lFaxes->GetSelections(Selections) != 0;
    m_mSaveAs->Enable(e);
    m_mEdit->Enable(e);
    m_mGoto->Enable(e);
    m_mExport->Enable(e);
    m_mDelete->Enable(e);
    EnableDisplayControls(e);
}

void WeatherFax::StopDecoder(WeatherFaxWizard *wizard)
{
    // only stop if it's in the list
    for(std::list<WeatherFaxWizard *>::iterator it = m_AudioWizards.begin();
        it != m_AudioWizards.end(); it++)
        if(*it == wizard) {
            wizard->StopDecoder();
            break;
        }
}

void WeatherFax::OnDeleteWizardTimer( wxTimerEvent & )
{
    for(std::list<WeatherFaxWizard *>::iterator it = m_AudioWizards.begin();
        it != m_AudioWizards.end(); it++) {
        if(!(*it)->IsShown()) {
            if(m_SchedulesDialog.m_CaptureWizard == *it)
                m_SchedulesDialog.m_CaptureWizard = NULL;
            delete *it;
            m_AudioWizards.erase(it);
            return;
        }
    }
}

void *DecoderThread::Entry() {
    m_decoder.DecodeFax();
    return NULL;
}
