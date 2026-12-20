/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  weather fax Plugin
 * Author:   Sean D'Epagnier
 *
 ***************************************************************************
 *   Copyright (C) 2014 by Sean D'Epagnier                                 *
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

#include <vector>

#ifdef __OCPN__ANDROID__
#include <wx/qt/private/wxQtGesture.h>
#endif

#include "WeatherFaxUI.h"

// Seconds a download from the internet may take. Only OpenCPN on Android
// uses it, for the whole transfer, so a large chart on a slow mobile
// connection needs more than the 10 seconds it had.
const int DOWNLOAD_TIMEOUT = 60;

extern const char * box_xpm[];
extern const char * check_xpm[];

class FaxArea
{
public:
    wxString name, description;
    double lat1, lat2, lon1, lon2;

    FaxArea() : lat1(NAN), lat2(NAN), lon1(NAN), lon2(NAN) {}

    bool ContainsLat(double lat) { return isnan(lat) || (lat >= lat1 && lat <= lat2); }
    bool ContainsLon(double lon) { return isnan(lon) ||
            (lon2 - lon1 < 180 && lon >= lon1 && lon <= lon2) ||
            (lon2 - lon1 >= 180 && (lon <= lon1 || lon >= lon2)); }

    wxString LatArea(double lat) { return wxString::Format(_T("%.0f"), fabs(lat))
            + ((lat >= 0) ? _T("N") : _T("S")); }
    wxString LonArea(double lon) { return wxString::Format(_T("%.0f"), fabs(lon))
            + ((lon >= 0) ? _T("E") : _T("W")); }
    wxString AreaDescription() {
        return description +
            ((!isnan(lat1) && !isnan(lat2)) ?
             _T(" ") + LatArea(lat1) + _T("-") + LatArea(lat2) : _T("")) +
            ((!isnan(lon1) && !isnan(lon2)) ?
             _T(" ") + LonArea(lon1) + _T("-") + LonArea(lon2) : _T(""));
    }
};

#include "SchedulesDialog.h"
#include "InternetRetrievalDialog.h"

class weatherfax_pi;
class WeatherFaxWizard;

class WeatherFax : public WeatherFaxBase
{
public:
    WeatherFax( weatherfax_pi &_weatherfax_pi, wxWindow* parent);
    ~WeatherFax();

#ifdef __OCPN__ANDROID__
    void OnEvtPanGesture( wxQT_PanGestureEvent &event);
#endif
    void OnLeftDown( wxMouseEvent& event );
    void OnLeftUp( wxMouseEvent& event );
    void OnDownTimer( wxTimerEvent & );

    void OnClose( wxCloseEvent& event ) { Hide(); }
    void EnableDisplayControls(bool enable);
    void OnFaxes( wxCommandEvent& event );
    void TransparencyChanged( wxScrollEvent& event );
    void WhiteTransparencyChanged( wxScrollEvent& event );
    void OnInvert( wxCommandEvent& event );
    void OnOpen( wxCommandEvent& event );
    void OnSaveAs( wxCommandEvent& event );
    void OnEdit( wxCommandEvent& event );
    void OnGoto( wxCommandEvent& event );
    void OnDelete( wxCommandEvent& event );
    void OnExport( wxCommandEvent& event );
    void OnPreferences( wxCommandEvent& event );
    void OnClose( wxCommandEvent& event ) { Hide(); }
    void OnCapture( wxCommandEvent& event );
    void OnSchedules( wxCommandEvent& event );
    void OnInternet( wxCommandEvent& event );
    void OnUpdateData( wxCommandEvent& event );
    void OnAbout( wxCommandEvent& event );

    bool Show( bool show = true );
    void WizardFinished(WeatherFaxWizard *wizard);
    bool WizardCleanup(WeatherFaxWizard *wizard);
    WeatherFaxWizard *OpenWav(wxString filename, long offset=0, wxString station=_T(""), wxString area=_T(""), wxString contents=_T(""));
    // false if the file could not be read as an image
    bool OpenImage(wxString filename, wxString station=_T(""), wxString area=_T(""), wxString contents=_T(""));
    void Goto(int selection);

    void UpdateMenuStates();
    void StopDecoder(WeatherFaxWizard *wizard);
    void SetDayBackground();

    // On Android one window is shown at a time: a dialog opened from the
    // main window takes the screen and the main window comes back when it
    // is hidden. Elsewhere the dialog is simply shown.
    void ShowDialogAlone(wxDialog *dialog);
    void DialogHidden(wxDialog *dialog);
    // shown, or hidden for a dialog shown alone
    bool IsShownOrActive() const;
    void HideAll();

    WeatherFaxImageCoordinateList m_BuiltinCoords, m_UserCoords;

    std::vector<WeatherFaxImage*>m_Faxes;
    // the dialog shown alone (declared before the dialogs, which may tell
    // this window they are hidden as they are destroyed)
    wxDialog *m_activeDialog = nullptr;
    SchedulesDialog m_SchedulesDialog;
    InternetRetrievalDialog m_InternetRetrievalDialog;

    weatherfax_pi &m_weatherfax_pi;

protected:
    void OnDeleteWizardTimer( wxTimerEvent & );

    std::list<WeatherFaxWizard *> m_AudioWizards;
    wxTimer m_tDeleteAudioWizard, m_tDownTimer;

private:
    bool DownloadDataFile( wxString filename );

#ifdef __OCPN__ANDROID__
    wxPoint m_downPos, m_startPos, m_startMouse;

    // wxQt on Android does not draw a frame's menu bar, so the File,
    // Retrieve and Help menus are detached from it and popped up from
    // a row of buttons instead, with a button to close the window at the
    // right (Android draws no title bar with one).
    void CreateAndroidMenuButtons();
    void PopupMenuBelow(wxWindow *button, wxMenu *menu);
#endif

    // the transparency sliders side by side under their labels, and Invert
    // at the end of their line, with no box around them, so the fax list
    // has the room; on Android the row ends in the window's resize grip
    wxBoxSizer *CompactTransparency();
    wxBoxSizer *m_transparencyRow = nullptr;
};

class FaxDecoder;
class DecoderThread : public wxThread
{
public:
    DecoderThread(FaxDecoder &decoder)
        : wxThread(wxTHREAD_JOINABLE), m_decoder(decoder) { Create(); }
    void *Entry();
private:
    FaxDecoder &m_decoder;
};
