/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: WinMain.cpp //////////////////////////////////////////////////////////
//
// Entry point for game application
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include <windows.h>
#include <stdlib.h>
#include <crtdbg.h>
#include <eh.h>
#include <ole2.h>
#include <dbt.h>

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "WinMain.h"
#include "Common/AudioSettings.h"
#include "Common/CommandLine.h"
#include "Common/CriticalSection.h"
#include "Common/GlobalData.h"
#include "Common/GameEngine.h"
#include "Common/GameSounds.h"
#include "Common/Debug.h"
#include "Common/GameMemory.h"
#include "Common/StackDump.h"
#include "Common/MessageStream.h"
#include "Common/PlayerList.h"
#include "Common/Registry.h"
#include "Common/Team.h"
#include "GameClient/ClientInstance.h"
#include "GameClient/InGameUI.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"  ///< @todo for demo, remove
#include "GameClient/Mouse.h"
#include "GameClient/IMEManager.h"
#if defined(GENONLINE)
#include "GameNetwork/NetworkInterface.h"
#endif
#include "Win32Device/GameClient/Win32Mouse.h"
#include "Win32Device/Common/Win32GameEngine.h"
#include "Common/version.h"
#include "BuildVersion.h"
#include "GeneratedVersion.h"
#include "resource.h"

#ifdef RTS_ENABLE_CRASHDUMP
#include "MiniDumper/MiniDumper.h"
#endif
#if defined(GENONLINE)
#include "../GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineClientFile.h"
#include "GameNetwork/GenOnline/GenOnlineLogFile.h"
#endif


// GLOBALS ////////////////////////////////////////////////////////////////////
HINSTANCE ApplicationHInstance = nullptr;  ///< our application instance
HWND ApplicationHWnd = nullptr;  ///< our application window handle
Win32Mouse *TheWin32Mouse = nullptr;  ///< for the WndProc() only
DWORD TheMessageTime = 0;	///< For getting the time that a message was posted from Windows.

const Char *g_strFile = "data\\Generals.str";
const Char *g_csfFile = "data\\%s\\Generals.csf";
const char *gAppPrefix = ""; /// So WB can have a different debug log file name.

static Bool gInitializing = false;
static Bool gDoPaint = true;
static Bool isWinMainActive = false;

static HBITMAP gLoadScreenBitmap = nullptr;

//#define DEBUG_WINDOWS_MESSAGES

#ifdef DEBUG_WINDOWS_MESSAGES
static const char *messageToString(unsigned int message)
{
	static char name[32];

	switch (message)
	{
	case WM_NULL: return "WM_NULL";
	case WM_CREATE: return  "WM_CREATE";
	case WM_DESTROY: return  "WM_DESTROY";
	case WM_MOVE: return  "WM_MOVE";
	case WM_SIZE: return  "WM_SIZE";
	case WM_ACTIVATE: return  "WM_ACTIVATE";
	case WM_SETFOCUS: return  "WM_SETFOCUS";
	case WM_KILLFOCUS: return  "WM_KILLFOCUS";
	case WM_ENABLE: return  "WM_ENABLE";
	case WM_SETREDRAW: return  "WM_SETREDRAW";
	case WM_SETTEXT: return  "WM_SETTEXT";
	case WM_GETTEXT: return  "WM_GETTEXT";
	case WM_GETTEXTLENGTH: return  "WM_GETTEXTLENGTH";
	case WM_PAINT: return  "WM_PAINT";
	case WM_CLOSE: return  "WM_CLOSE";
	case WM_QUERYENDSESSION: return  "WM_QUERYENDSESSION";
	case WM_QUIT: return  "WM_QUIT";
	case WM_QUERYOPEN: return  "WM_QUERYOPEN";
	case WM_ERASEBKGND: return  "WM_ERASEBKGND";
	case WM_SYSCOLORCHANGE: return  "WM_SYSCOLORCHANGE";
	case WM_ENDSESSION: return  "WM_ENDSESSION";
	case WM_SHOWWINDOW: return  "WM_SHOWWINDOW";
	case WM_WININICHANGE: return "WM_WININICHANGE";
	case WM_DEVMODECHANGE: return  "WM_DEVMODECHANGE";
	case WM_ACTIVATEAPP: return  "WM_ACTIVATEAPP";
	case WM_FONTCHANGE: return  "WM_FONTCHANGE";
	case WM_TIMECHANGE: return  "WM_TIMECHANGE";
	case WM_CANCELMODE: return  "WM_CANCELMODE";
	case WM_SETCURSOR: return  "WM_SETCURSOR";
	case WM_MOUSEACTIVATE: return  "WM_MOUSEACTIVATE";
	case WM_CHILDACTIVATE: return  "WM_CHILDACTIVATE";
	case WM_QUEUESYNC: return  "WM_QUEUESYNC";
	case WM_GETMINMAXINFO: return  "WM_GETMINMAXINFO";
	case WM_PAINTICON: return  "WM_PAINTICON";
	case WM_ICONERASEBKGND: return  "WM_ICONERASEBKGND";
	case WM_NEXTDLGCTL: return  "WM_NEXTDLGCTL";
	case WM_SPOOLERSTATUS: return  "WM_SPOOLERSTATUS";
	case WM_DRAWITEM: return  "WM_DRAWITEM";
	case WM_MEASUREITEM: return  "WM_MEASUREITEM";
	case WM_DELETEITEM: return  "WM_DELETEITEM";
	case WM_VKEYTOITEM: return  "WM_VKEYTOITEM";
	case WM_CHARTOITEM: return  "WM_CHARTOITEM";
	case WM_SETFONT: return  "WM_SETFONT";
	case WM_GETFONT: return  "WM_GETFONT";
	case WM_SETHOTKEY: return  "WM_SETHOTKEY";
	case WM_GETHOTKEY: return  "WM_GETHOTKEY";
	case WM_QUERYDRAGICON: return  "WM_QUERYDRAGICON";
	case WM_COMPAREITEM: return  "WM_COMPAREITEM";
	case WM_COMPACTING: return  "WM_COMPACTING";
	case WM_COMMNOTIFY: return  "WM_COMMNOTIFY";
	case WM_WINDOWPOSCHANGING: return  "WM_WINDOWPOSCHANGING";
	case WM_WINDOWPOSCHANGED: return  "WM_WINDOWPOSCHANGED";
	case WM_POWER: return  "WM_POWER";
	case WM_COPYDATA: return  "WM_COPYDATA";
	case WM_CANCELJOURNAL: return  "WM_CANCELJOURNAL";
	case WM_NOTIFY: return  "WM_NOTIFY";
	case WM_INPUTLANGCHANGEREQUEST: return  "WM_INPUTLANGCHANGEREQUES";
	case WM_INPUTLANGCHANGE: return  "WM_INPUTLANGCHANGE";
	case WM_TCARD: return  "WM_TCARD";
	case WM_HELP: return  "WM_HELP";
	case WM_USERCHANGED: return  "WM_USERCHANGED";
	case WM_NOTIFYFORMAT: return  "WM_NOTIFYFORMAT";
	case WM_CONTEXTMENU: return  "WM_CONTEXTMENU";
	case WM_STYLECHANGING: return  "WM_STYLECHANGING";
	case WM_STYLECHANGED: return  "WM_STYLECHANGED";
	case WM_DISPLAYCHANGE: return  "WM_DISPLAYCHANGE";
	case WM_GETICON: return  "WM_GETICON";
	case WM_SETICON: return  "WM_SETICON";
	case WM_NCCREATE: return  "WM_NCCREATE";
	case WM_NCDESTROY: return  "WM_NCDESTROY";
	case WM_NCCALCSIZE: return  "WM_NCCALCSIZE";
	case WM_NCHITTEST: return  "WM_NCHITTEST";
	case WM_NCPAINT: return  "WM_NCPAINT";
	case WM_NCACTIVATE: return  "WM_NCACTIVATE";
	case WM_GETDLGCODE: return  "WM_GETDLGCODE";
	case WM_SYNCPAINT: return  "WM_SYNCPAINT";
	case WM_NCMOUSEMOVE: return  "WM_NCMOUSEMOVE";
	case WM_NCLBUTTONDOWN: return  "WM_NCLBUTTONDOWN";
	case WM_NCLBUTTONUP: return  "WM_NCLBUTTONUP";
	case WM_NCLBUTTONDBLCLK: return  "WM_NCLBUTTONDBLCLK";
	case WM_NCRBUTTONDOWN: return  "WM_NCRBUTTONDOWN";
	case WM_NCRBUTTONUP: return  "WM_NCRBUTTONUP";
	case WM_NCRBUTTONDBLCLK: return  "WM_NCRBUTTONDBLCLK";
	case WM_NCMBUTTONDOWN: return  "WM_NCMBUTTONDOWN";
	case WM_NCMBUTTONUP: return  "WM_NCMBUTTONUP";
	case WM_NCMBUTTONDBLCLK: return  "WM_NCMBUTTONDBLCLK";
	case WM_KEYDOWN: return  "WM_KEYDOWN";
	case WM_KEYUP: return  "WM_KEYUP";
	case WM_CHAR: return  "WM_CHAR";
	case WM_DEADCHAR: return  "WM_DEADCHAR";
	case WM_SYSKEYDOWN: return  "WM_SYSKEYDOWN";
	case WM_SYSKEYUP: return  "WM_SYSKEYUP";
	case WM_SYSCHAR: return  "WM_SYSCHAR";
	case WM_SYSDEADCHAR: return  "WM_SYSDEADCHAR";
	case WM_KEYLAST: return  "WM_KEYLAST";
	case WM_IME_STARTCOMPOSITION: return  "WM_IME_STARTCOMPOSITION";
	case WM_IME_ENDCOMPOSITION: return  "WM_IME_ENDCOMPOSITION";
	case WM_IME_COMPOSITION: return  "WM_IME_COMPOSITION";
	case WM_INITDIALOG: return  "WM_INITDIALOG";
	case WM_COMMAND: return  "WM_COMMAND";
	case WM_SYSCOMMAND: return  "WM_SYSCOMMAND";
	case WM_TIMER: return  "WM_TIMER";
	case WM_HSCROLL: return  "WM_HSCROLL";
	case WM_VSCROLL: return  "WM_VSCROLL";
	case WM_INITMENU: return  "WM_INITMENU";
	case WM_INITMENUPOPUP: return  "WM_INITMENUPOPUP";
	case WM_MENUSELECT: return  "WM_MENUSELECT";
	case WM_MENUCHAR: return  "WM_MENUCHAR";
	case WM_ENTERIDLE: return  "WM_ENTERIDLE";
	case WM_CTLCOLORMSGBOX: return  "WM_CTLCOLORMSGBOX";
	case WM_CTLCOLOREDIT: return  "WM_CTLCOLOREDIT";
	case WM_CTLCOLORLISTBOX: return  "WM_CTLCOLORLISTBOX";
	case WM_CTLCOLORBTN: return  "WM_CTLCOLORBTN";
	case WM_CTLCOLORDLG: return  "WM_CTLCOLORDLG";
	case WM_CTLCOLORSCROLLBAR: return  "WM_CTLCOLORSCROLLBAR";
	case WM_CTLCOLORSTATIC: return  "WM_CTLCOLORSTATIC";
	case WM_MOUSEMOVE: return  "WM_MOUSEMOVE";
	case WM_LBUTTONDOWN: return  "WM_LBUTTONDOWN";
	case WM_LBUTTONUP: return  "WM_LBUTTONUP";
	case WM_LBUTTONDBLCLK: return  "WM_LBUTTONDBLCLK";
	case WM_RBUTTONDOWN: return  "WM_RBUTTONDOWN";
	case WM_RBUTTONUP: return  "WM_RBUTTONUP";
	case WM_RBUTTONDBLCLK: return  "WM_RBUTTONDBLCLK";
	case WM_MBUTTONDOWN: return  "WM_MBUTTONDOWN";
	case WM_MBUTTONUP: return  "WM_MBUTTONUP";
	case WM_MBUTTONDBLCLK: return  "WM_MBUTTONDBLCLK";
//	case WM_MOUSEWHEEL: return  "WM_MOUSEWHEEL";
	case WM_PARENTNOTIFY: return  "WM_PARENTNOTIFY";
	case WM_ENTERMENULOOP: return  "WM_ENTERMENULOOP";
	case WM_EXITMENULOOP: return  "WM_EXITMENULOOP";
	case WM_NEXTMENU: return  "WM_NEXTMENU";
	case WM_SIZING: return  "WM_SIZING";
	case WM_CAPTURECHANGED: return  "WM_CAPTURECHANGED";
	case WM_MOVING: return  "WM_MOVING";
	case WM_POWERBROADCAST: return  "WM_POWERBROADCAST";
	case WM_DEVICECHANGE: return  "WM_DEVICECHANGE";
	case WM_MDICREATE: return  "WM_MDICREATE";
	case WM_MDIDESTROY: return  "WM_MDIDESTROY";
	case WM_MDIACTIVATE: return  "WM_MDIACTIVATE";
	case WM_MDIRESTORE: return  "WM_MDIRESTORE";
	case WM_MDINEXT: return  "WM_MDINEXT";
	case WM_MDIMAXIMIZE: return  "WM_MDIMAXIMIZE";
	case WM_MDITILE: return  "WM_MDITILE";
	case WM_MDICASCADE: return  "WM_MDICASCADE";
	case WM_MDIICONARRANGE: return  "WM_MDIICONARRANGE";
	case WM_MDIGETACTIVE: return  "WM_MDIGETACTIVE";
	case WM_MDISETMENU: return  "WM_MDISETMENU";
	case WM_ENTERSIZEMOVE: return  "WM_ENTERSIZEMOVE";
	case WM_EXITSIZEMOVE: return  "WM_EXITSIZEMOVE";
	case WM_DROPFILES: return  "WM_DROPFILES";
	case WM_MDIREFRESHMENU: return  "WM_MDIREFRESHMENU";
	case WM_IME_SETCONTEXT: return  "WM_IME_SETCONTEXT";
	case WM_IME_NOTIFY: return  "WM_IME_NOTIFY";
	case WM_IME_CONTROL: return  "WM_IME_CONTROL";
	case WM_IME_COMPOSITIONFULL: return  "WM_IME_COMPOSITIONFULL";
	case WM_IME_SELECT: return  "WM_IME_SELECT";
	case WM_IME_CHAR: return  "WM_IME_CHAR";
	case WM_IME_KEYDOWN: return  "WM_IME_KEYDOWN";
	case WM_IME_KEYUP: return  "WM_IME_KEYUP";
//	case WM_MOUSEHOVER: return  "WM_MOUSEHOVER";
//	case WM_MOUSELEAVE: return  "WM_MOUSELEAVE";
	case WM_CUT: return  "WM_CUT";
	case WM_COPY: return  "WM_COPY";
	case WM_PASTE: return  "WM_PASTE";
	case WM_CLEAR: return  "WM_CLEAR";
	case WM_UNDO: return  "WM_UNDO";
	case WM_RENDERFORMAT: return  "WM_RENDERFORMAT";
	case WM_RENDERALLFORMATS: return  "WM_RENDERALLFORMATS";
	case WM_DESTROYCLIPBOARD: return  "WM_DESTROYCLIPBOARD";
	case WM_DRAWCLIPBOARD: return  "WM_DRAWCLIPBOARD";
	case WM_PAINTCLIPBOARD: return  "WM_PAINTCLIPBOARD";
	case WM_VSCROLLCLIPBOARD: return  "WM_VSCROLLCLIPBOARD";
	case WM_SIZECLIPBOARD: return  "WM_SIZECLIPBOARD";
	case WM_ASKCBFORMATNAME: return  "WM_ASKCBFORMATNAME";
	case WM_CHANGECBCHAIN: return  "WM_CHANGECBCHAIN";
	case WM_HSCROLLCLIPBOARD: return  "WM_HSCROLLCLIPBOARD";
	case WM_QUERYNEWPALETTE: return  "WM_QUERYNEWPALETTE";
	case WM_PALETTEISCHANGING: return  "WM_PALETTEISCHANGING";
	case WM_PALETTECHANGED: return  "WM_PALETTECHANGED";
	case WM_HOTKEY: return  "WM_HOTKEY";
	case WM_PRINT: return  "WM_PRINT";
	case WM_PRINTCLIENT: return  "WM_PRINTCLIENT";
	case WM_HANDHELDFIRST: return  "WM_HANDHELDFIRST";
	case WM_HANDHELDLAST: return  "WM_HANDHELDLAST";
	case WM_AFXFIRST: return  "WM_AFXFIRST";
	case WM_AFXLAST: return  "WM_AFXLAST";
	case WM_PENWINFIRST: return  "WM_PENWINFIRST";
	case WM_PENWINLAST: return  "WM_PENWINLAST";
	default: return "WM_UNKNOWN";
	};
}
#endif

#if defined(GENONLINE)
static void setWinMainActive(Bool active)
{
	isWinMainActive = active;

	if (TheGameEngine)
		TheGameEngine->setIsActive(isWinMainActive);

	if (isWinMainActive)
	{
		//restore mouse cursor to our custom version.
		if (TheWin32Mouse)
			TheWin32Mouse->setCursor(TheWin32Mouse->getMouseCursor());
	}
}

// GenOnline @bugfix arcticdolphin 07/11/2026 A windowed game is a normal window, so the taskbar, which is topmost, covered
// the part of a window as large as the monitor that lies over it. While the game has focus, such a window is topmost.
static const UINT_PTR WINDOWED_TOPMOST_TIMER_ID = 0x5450;
static void updateWindowedTopmost(HWND hWnd, Bool active);

static Bool isTaskbarAbove(HWND hWnd)
{
	char className[32];
	for (HWND above = GetWindow(hWnd, GW_HWNDPREV); above != nullptr; above = GetWindow(above, GW_HWNDPREV))
	{
		if (IsWindowVisible(above) && GetClassNameA(above, className, sizeof(className)) > 0
			&& (strcmp(className, "Shell_TrayWnd") == 0 || strcmp(className, "Shell_SecondaryTrayWnd") == 0))
		{
			return TRUE;
		}
	}
	return FALSE;
}

// the taskbar can raise itself again without a message to the game, so a focused topmost window checks a few times a second
static VOID CALLBACK windowedTopmostTimer(HWND hWnd, UINT, UINT_PTR, DWORD)
{
	updateWindowedTopmost(hWnd, isWinMainActive);
}

static void updateWindowedTopmost(HWND hWnd, Bool active)
{
	if (TheGlobalData == nullptr || !TheGlobalData->m_windowed)
	{
		return;
	}

	Bool wantTopmost = FALSE;
	if (active && GetForegroundWindow() == hWnd && !IsIconic(hWnd))
	{
		RECT window;
		GetWindowRect(hWnd, &window);
		MONITORINFO monitorInfo = { sizeof(MONITORINFO) };
		GetMonitorInfo(MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST), &monitorInfo);
		RECT visible;
		if (IntersectRect(&visible, &window, &monitorInfo.rcMonitor))
		{
			// the part on the monitor reaches outside the work area, where the taskbar is
			wantTopmost = visible.left < monitorInfo.rcWork.left || visible.top < monitorInfo.rcWork.top
				|| visible.right > monitorInfo.rcWork.right || visible.bottom > monitorInfo.rcWork.bottom;
		}
	}

	const Bool isTopmost = (GetWindowLong(hWnd, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
	if (wantTopmost)
	{
		if (!isTopmost || isTaskbarAbove(hWnd))
		{
			SetWindowPos(hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
		}
		SetTimer(hWnd, WINDOWED_TOPMOST_TIMER_ID, 250, windowedTopmostTimer);
	}
	else
	{
		KillTimer(hWnd, WINDOWED_TOPMOST_TIMER_ID);
		if (isTopmost)
		{
			SetWindowPos(hWnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
			// leaving topmost puts the window above all normal windows, so it goes back behind a normal window that took focus
			// going behind a topmost window such as the taskbar would make it topmost again
			HWND foreground = GetForegroundWindow();
			if (foreground != nullptr && foreground != hWnd && (GetWindowLong(foreground, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0)
			{
				SetWindowPos(hWnd, foreground, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
			}
		}
	}
}

#endif
// WndProc ====================================================================
/** Window Procedure */
//=============================================================================
#if defined(GENONLINE)
static const UINT_PTR NETWORK_TIMER_ID = 1;
static const UINT NETWORK_TIMER_INTERVAL = USER_TIMER_MINIMUM;

LRESULT CALLBACK WndProc(HWND hWnd, UINT message,
	WPARAM wParam, LPARAM lParam)
#else
LRESULT CALLBACK WndProc( HWND hWnd, UINT message,
													WPARAM wParam, LPARAM lParam )
#endif
{

	try
	{
		// First let the IME manager do it's stuff.
		if ( TheIMEManager )
		{
			if ( TheIMEManager->serviceIMEMessage( hWnd, message, wParam, lParam ) )
			{
				// The manager intercepted an IME message so return the result
				return TheIMEManager->result();
			}
		}

#ifdef	DEBUG_WINDOWS_MESSAGES
		static msgCount=0;
		char testString[256];
#if defined(GENONLINE)
		snprintf(testString, sizeof(testString), "\n%d: %s (%X,%X)", msgCount++, messageToString(message), wParam, lParam);
#else
		sprintf(testString,"\n%d: %s (%X,%X)", msgCount++,messageToString(message), wParam, lParam);
#endif
		OutputDebugString(testString);
#endif

		// handle all window messages
		switch( message )
		{
			//-------------------------------------------------------------------------
			case WM_NCHITTEST:
				// Prevent the user from selecting the menu in fullscreen mode
				if( !TheGlobalData->m_windowed )
					return HTCLIENT;
				break;

			//-------------------------------------------------------------------------
			case WM_POWERBROADCAST:
				switch( wParam )
				{
					#ifndef PBT_APMQUERYSUSPEND
						#define PBT_APMQUERYSUSPEND 0x0000
					#endif
					case PBT_APMQUERYSUSPEND:
						// At this point, the app should save any data for open
						// network connections, files, etc., and prepare to go into
						// a suspended mode.
						return TRUE;

					#ifndef PBT_APMRESUMESUSPEND
						#define PBT_APMRESUMESUSPEND 0x0007
					#endif
					case PBT_APMRESUMESUSPEND:
						// At this point, the app should recover any data, network
						// connections, files, etc., and resume running from when
						// the app was suspended.
						return TRUE;
				}
				break;
			//-------------------------------------------------------------------------
#if defined(GENONLINE)
			// Online sessions step frames from a timer during the Windows move, size and menu loops.
		case WM_ENTERSIZEMOVE:
			if (TheMouse != nullptr)
				TheMouse->onWindowMoveSizeBegin();
			// fall through
		case WM_ENTERMENULOOP:
			if (TheGameEngine != nullptr)
				static_cast<Win32GameEngine*>(TheGameEngine)->releaseInputForModalLoop();
			SetTimer(hWnd, NETWORK_TIMER_ID, NETWORK_TIMER_INTERVAL, nullptr);
			break;

		case WM_EXITSIZEMOVE:
			if (TheMouse != nullptr)
				TheMouse->onWindowMoveSizeEnd();
			// fall through
		case WM_EXITMENULOOP:
			KillTimer(hWnd, NETWORK_TIMER_ID);
			if (TheGameEngine != nullptr)
				static_cast<Win32GameEngine*>(TheGameEngine)->releaseInputForModalLoop();
			break;
#else
			case WM_SYSCOMMAND:
				// Prevent moving/sizing and power loss in fullscreen mode
				switch( wParam & 0xFFF0 )
				{
					case SC_KEYMENU:
						// TheSuperHackers @bugfix Mauller 10/05/2025 Always handle this command to prevent halting the game when left Alt is pressed.
						return 1;
					case SC_MOVE:
					case SC_SIZE:
					case SC_MAXIMIZE:
					case SC_MONITORPOWER:
						if( !TheGlobalData->m_windowed )
							return 1;
						break;
				}
				break;
#endif

#if defined(GENONLINE)
		case WM_TIMER:
			if (wParam == NETWORK_TIMER_ID)
#else
			case WM_QUERYENDSESSION:
#endif
			{
#if defined(GENONLINE)
				Win32GameEngine* pEngine = static_cast<Win32GameEngine*>(TheGameEngine);
				if (pEngine == nullptr || !pEngine->stepFrameFromModalLoop())
#else
				if (TheGameEngine && !TheGameEngine->getQuitting())
#endif
				{
#if defined(GENONLINE)
					if (TheNetwork != nullptr)
#else
					if (TheMessageStream && TheMessageStream->isReadyForMessages())
#endif
					{
#if defined(GENONLINE)
						TheNetwork->liteupdate();
#else
						TheMessageStream->appendMessage(GameMessage::MSG_META_DEMO_INSTANT_QUIT);
					}
					else
					{
						TheGameEngine->setQuitting(TRUE);
#endif
					}
				}
#if !defined(GENONLINE)
				return 0;	//don't allow Windows to shutdown while game is running.
#endif
			}
#if defined(GENONLINE)
			break;
#endif

#if defined(GENONLINE)
		case WM_SYSCOMMAND:
			// Prevent moving/sizing and power loss in fullscreen mode
			switch (wParam & 0xFFF0)
#else
			// ------------------------------------------------------------------------
			case WM_CLOSE:
				// TheSuperHackers @feature Intercept Alt+F4/Close to show the quit menu in-game. 
				// Repeating the command when the menu is visible triggers a Self-Destruct followed by a sequenced quit.
				// If not in a match (e.g. main menu), the command instantly closes the application.
				if (TheGameEngine && !TheGameEngine->getQuitting())
				{
					if (TheMessageStream && TheMessageStream->isReadyForMessages())
					{
						TheMessageStream->appendMessage(GameMessage::MSG_META_DEMO_INSTANT_QUIT);
					}
					else
					{
						TheGameEngine->setQuitting(TRUE);
					}
				}
				return 0;

			//-------------------------------------------------------------------------
			case WM_MOVE:
#endif
			{
#if defined(GENONLINE)
			case SC_KEYMENU:
				// TheSuperHackers @bugfix Mauller 10/05/2025 Always handle this command to prevent halting the game when left Alt is pressed.
				return 1;
			case SC_MOVE:
			case SC_SIZE:
			case SC_MAXIMIZE:
			case SC_MONITORPOWER:
				if (!TheGlobalData->m_windowed)
					return 1;
#else
				if (TheMouse)
					TheMouse->refreshCursorCapture();

#endif
				break;
			}
#if defined(GENONLINE)
			break;
#endif

#if defined(GENONLINE)
		case WM_QUERYENDSESSION:
		{
			if (TheGameEngine && !TheGameEngine->getQuitting())
#else
			//-------------------------------------------------------------------------
			case WM_SIZE:
#endif
			{
#if defined(GENONLINE)
				if (TheMessageStream && TheMessageStream->isReadyForMessages())
				{
					TheMessageStream->appendMessage(GameMessage::MSG_META_DEMO_INSTANT_QUIT);
				}
				else
				{
					TheGameEngine->setQuitting(TRUE);
				}
#else
				// When W3D initializes, it resizes the window.  So stop repainting.
				if (!gInitializing)
					gDoPaint = false;

				if (TheMouse)
					TheMouse->refreshCursorCapture();

				break;
#endif
			}
#if defined(GENONLINE)
			return 0;	//don't allow Windows to shutdown while game is running.
		}
#endif

#if defined(GENONLINE)
		// ------------------------------------------------------------------------
		case WM_CLOSE:
			// TheSuperHackers @feature Intercept Alt+F4/Close to show the quit menu in-game. 
			// Repeating the command when the menu is visible triggers a Self-Destruct followed by a sequenced quit.
			// If not in a match (e.g. main menu), the command instantly closes the application.
			if (TheGameEngine && !TheGameEngine->getQuitting())
#else
			// ------------------------------------------------------------------------
			case WM_SETFOCUS:
#endif
			{
#if defined(GENONLINE)
				if (TheMessageStream && TheMessageStream->isReadyForMessages())
				{
					TheMessageStream->appendMessage(GameMessage::MSG_META_DEMO_INSTANT_QUIT);
				}
				else
				{
					TheGameEngine->setQuitting(TRUE);
				}
#else
				//
				// reset the state of our keyboard cause we haven't been paying
				// attention to the keys while focus was away
				//
				if (TheKeyboard)
					TheKeyboard->resetKeys();

				if (TheMouse)
					TheMouse->regainFocus();

				break;
#endif
			}
#if defined(GENONLINE)
			return 0;
#endif

#if defined(GENONLINE)
		case WM_MOVE:
		{
			if (TheMouse)
				TheMouse->refreshCursorCapture();
#else
			//-------------------------------------------------------------------------
			case WM_KILLFOCUS:
			{
				if (TheKeyboard)
					TheKeyboard->resetKeys();
#endif

#if defined(GENONLINE)
			break;
		}
#else
				if (TheMouse)
				{
					TheMouse->loseFocus();
#endif

#if defined(GENONLINE)
		//-------------------------------------------------------------------------
		case WM_SIZE:
		{
			// When W3D initializes, it resizes the window.  So stop repainting.
			if (!gInitializing)
				gDoPaint = false;
#else
					if (TheMouse->isCursorInside())
					{
						TheMouse->onCursorMovedOutside();
					}
				}
#endif

#if defined(GENONLINE)
			if (TheMouse)
				TheMouse->refreshCursorCapture();
#else
				break;
			}
#endif

#if defined(GENONLINE)
			break;
		}
#else
			//-------------------------------------------------------------------------
			case WM_ACTIVATEAPP:
			{
				if ((bool) wParam != isWinMainActive)
				{
					// TheSuperHackers @bugfix xezon 11/05/2025 This event originally called DX8Wrapper::Reset_Device,
					// intended to clear resources on a lost device in fullscreen, but effectively also in
					// windowed mode, if the DXMaximizedWindowedMode shim was applied in newer versions of Windows,
					// which lead to unfortunate application crashing. Resetting the device on WM_ACTIVATEAPP instead
					// of TestCooperativeLevel() == D3DERR_DEVICENOTRESET is not a requirement. There are other code
					// paths that take care of that.
#endif

#if defined(GENONLINE)
		// ------------------------------------------------------------------------
		case WM_SETFOCUS:
		{
			//
			// reset the state of our keyboard cause we haven't been paying
			// attention to the keys while focus was away
			//
			if (TheKeyboard)
				TheKeyboard->resetKeys();
#else
					isWinMainActive = (BOOL) wParam;
#endif

#if defined(GENONLINE)
			if (TheMouse)
				TheMouse->regainFocus();
#else
					if (TheGameEngine)
						TheGameEngine->setIsActive(isWinMainActive);
#endif

#if defined(GENONLINE)
			break;
		}
#else
					if (isWinMainActive)
					{
						//restore mouse cursor to our custom version.
						if (TheWin32Mouse)
							TheWin32Mouse->setCursor(TheWin32Mouse->getMouseCursor());
					}
				}
				return 0;
			}
#endif

#if defined(GENONLINE)
		//-------------------------------------------------------------------------
		case WM_KILLFOCUS:
		{
			if (TheKeyboard)
				TheKeyboard->resetKeys();

			if (TheMouse)
#else
			//-------------------------------------------------------------------------
			case WM_ACTIVATE:
#endif
			{
#if defined(GENONLINE)
				TheMouse->loseFocus();
#else
				Int active = LOWORD( wParam );
#endif

#if defined(GENONLINE)
				if (TheMouse->isCursorInside())
#else
				if( active == WA_INACTIVE )
				{
					if (TheAudio && !TheAudio->getAudioSettings()->m_playAudioInBackground)
						TheAudio->muteAudio(AudioManager::MuteAudioReason_WindowFocus);
				}
				else
#endif
				{
#if defined(GENONLINE)
					TheMouse->onCursorMovedOutside();
#else
					if (TheAudio)
						TheAudio->unmuteAudio(AudioManager::MuteAudioReason_WindowFocus);

					// Cursor can only be captured after one of the activation events.
					if (TheMouse)
						TheMouse->refreshCursorCapture();
#endif
				}
#if !defined(GENONLINE)
				break;
#endif
			}

#if defined(GENONLINE)
			break;
		}

		//-------------------------------------------------------------------------
		case WM_ACTIVATEAPP:
		{
			if ((bool)wParam != isWinMainActive)
#else
			//-------------------------------------------------------------------------
			case WM_KEYDOWN:
#endif
			{
#if defined(GENONLINE)
				// TheSuperHackers @bugfix xezon 11/05/2025 This event originally called DX8Wrapper::Reset_Device,
				// intended to clear resources on a lost device in fullscreen, but effectively also in
				// windowed mode, if the DXMaximizedWindowedMode shim was applied in newer versions of Windows,
				// which lead to unfortunate application crashing. Resetting the device on WM_ACTIVATEAPP instead
				// of TestCooperativeLevel() == D3DERR_DEVICENOTRESET is not a requirement. There are other code
				// paths that take care of that.
#else
				Int key = (Int)wParam;
#endif

#if defined(GENONLINE)
				setWinMainActive((BOOL)wParam);
#else
				switch( key )
				{
					case VK_ESCAPE:
					{
						PostQuitMessage( 0 );
						break;
					}
				}
				return 0;
#endif
			}
#if defined(GENONLINE)
			updateWindowedTopmost(hWnd, (Bool)wParam);
			return 0;
		}
#endif

#if defined(GENONLINE)
		//-------------------------------------------------------------------------
		case WM_WINDOWPOSCHANGED:
		{
			// a resize or move can bring the focused window over the taskbar
			if (isWinMainActive)
			{
				updateWindowedTopmost(hWnd, TRUE);
			}
			break;
		}
#else
			//-------------------------------------------------------------------------
			case WM_LBUTTONDOWN:
			case WM_LBUTTONUP:
			case WM_LBUTTONDBLCLK:
#endif

#if defined(GENONLINE)
		//-------------------------------------------------------------------------
		case WM_ACTIVATE:
		{
			Int active = LOWORD(wParam);
#else
			case WM_MBUTTONDOWN:
			case WM_MBUTTONUP:
			case WM_MBUTTONDBLCLK:
#endif

#if defined(GENONLINE)
			if (active == WA_INACTIVE)
			{
				if (TheAudio)
					TheAudio->muteAudio(AudioManager::MuteAudioReason_WindowFocus);
			}
			else
#else
			case WM_RBUTTONDOWN:
			case WM_RBUTTONUP:
			case WM_RBUTTONDBLCLK:
#endif
			{
#if defined(GENONLINE)
				if (TheAudio)
					TheAudio->unmuteAudio(AudioManager::MuteAudioReason_WindowFocus);
#else
				if( TheWin32Mouse )
					TheWin32Mouse->addWin32Event( message, wParam, lParam, TheMessageTime );
#endif

#if defined(GENONLINE)
				// taking over from the splash stays within the app, so no WM_ACTIVATEAPP arrives
				if (!isWinMainActive)
					setWinMainActive(TRUE);

				// Cursor can only be captured after one of the activation events.
				if (TheMouse)
					TheMouse->refreshCursorCapture();
#else
				return 0;
#endif
			}
#if defined(GENONLINE)
			break;
		}
#endif

#if defined(GENONLINE)
		//-------------------------------------------------------------------------
		case WM_KEYDOWN:
		{
			Int key = (Int)wParam;

			switch (key)
			{
			case VK_ESCAPE:
#else
			//-------------------------------------------------------------------------
			case 0x020A: // WM_MOUSEWHEEL
#endif
			{
#if defined(GENONLINE)
				PostQuitMessage(0);
				break;
			}
			}
			return 0;
		}

		//-------------------------------------------------------------------------
		case WM_LBUTTONDOWN:
		case WM_LBUTTONUP:
		case WM_LBUTTONDBLCLK:

		case WM_MBUTTONDOWN:
		case WM_MBUTTONUP:
		case WM_MBUTTONDBLCLK:
#else
				if( TheWin32Mouse == nullptr )
					return 0;
#endif

#if defined(GENONLINE)
		case WM_RBUTTONDOWN:
		case WM_RBUTTONUP:
		case WM_RBUTTONDBLCLK:
		{
			if (TheWin32Mouse)
				TheWin32Mouse->addWin32Event(message, wParam, lParam, TheMessageTime);
#else
				long x = (long) LOWORD(lParam);
				long y = (long) HIWORD(lParam);
				RECT rect;
#endif

#if defined(GENONLINE)
			return 0;
		}
#else
				// ignore when outside of client area
				GetWindowRect( ApplicationHWnd, &rect );
				if( x < rect.left || x > rect.right || y < rect.top || y > rect.bottom )
					return 0;
#endif

#if defined(GENONLINE)
		//-------------------------------------------------------------------------
		case 0x020A: // WM_MOUSEWHEEL
		{
			if (TheWin32Mouse == nullptr)
#else
				TheWin32Mouse->addWin32Event( message, wParam, lParam, TheMessageTime );
#endif
				return 0;
#if !defined(GENONLINE)
			}
#endif

#if defined(GENONLINE)
			long x = (long)LOWORD(lParam);
			long y = (long)HIWORD(lParam);
			RECT rect;

			// ignore when outside of client area
			GetWindowRect(ApplicationHWnd, &rect);
			if (x < rect.left || x > rect.right || y < rect.top || y > rect.bottom)
				return 0;
#else
			//-------------------------------------------------------------------------
			case WM_MOUSEMOVE:
			{
				if( TheWin32Mouse == nullptr )
					return 0;
#endif

#if defined(GENONLINE)
			TheWin32Mouse->addWin32Event(message, wParam, lParam, TheMessageTime);
			return 0;
		}
#else
				// ignore when window is not active
				if( !isWinMainActive )
					return 0;
#endif

#if defined(GENONLINE)
		//-------------------------------------------------------------------------
		case WM_MOUSEMOVE:
		{
			if (TheWin32Mouse == nullptr)
				return 0;
#else
				Int x = (Int)LOWORD( lParam );
				Int y = (Int)HIWORD( lParam );
				RECT rect;
#endif

#if defined(GENONLINE)
			// ignore when window is not active
			if (!isWinMainActive)
				return 0;
#else
				// ignore when outside of client area
				GetClientRect( ApplicationHWnd, &rect );
				if( x < rect.left || x > rect.right || y < rect.top || y > rect.bottom )
				{
					if ( TheMouse->isCursorInside() )
					{
						TheMouse->onCursorMovedOutside();
					}
					return 0;
				}
#endif

#if defined(GENONLINE)
			Int x = (Int)LOWORD(lParam);
			Int y = (Int)HIWORD(lParam);
			RECT rect;

			// ignore when outside of client area
			GetClientRect(ApplicationHWnd, &rect);
			if (x < rect.left || x > rect.right || y < rect.top || y > rect.bottom)
			{
				if (TheMouse->isCursorInside())
#else
				if( !TheMouse->isCursorInside() )
#endif
				{
#if defined(GENONLINE)
					TheMouse->onCursorMovedOutside();
#else
					TheMouse->onCursorMovedInside();
#endif
				}
#if !defined(GENONLINE)

				TheWin32Mouse->addWin32Event( message, wParam, lParam, TheMessageTime );
#endif
				return 0;
			}

#if defined(GENONLINE)
			if (!TheMouse->isCursorInside())
#else
			//-------------------------------------------------------------------------
			case WM_SETCURSOR:
#endif
			{
#if defined(GENONLINE)
				TheMouse->onCursorMovedInside();
#else
				if (TheWin32Mouse && (HWND)wParam == ApplicationHWnd)
					TheWin32Mouse->setCursor(TheWin32Mouse->getMouseCursor());
				return TRUE;	//tell Windows not to reset mouse cursor image to default.
#endif
			}

#if defined(GENONLINE)
			TheWin32Mouse->addWin32Event(message, wParam, lParam, TheMessageTime);
			return 0;
		}

		//-------------------------------------------------------------------------
		case WM_SETCURSOR:
		{
			// the title bar and borders keep the system cursor, also while the window is moved
			if (LOWORD(lParam) != HTCLIENT)
				break;

			if (TheWin32Mouse && (HWND)wParam == ApplicationHWnd)
				TheWin32Mouse->setCursor(TheWin32Mouse->getMouseCursor());
			return TRUE;	//tell Windows not to reset mouse cursor image to default.
		}

		case WM_PAINT:
		{
			if (gDoPaint) {
				PAINTSTRUCT paint;
				HDC dc = ::BeginPaint(hWnd, &paint);
#else
			case WM_PAINT:
			{
				if (gDoPaint) {
					PAINTSTRUCT paint;
					HDC dc = ::BeginPaint(hWnd, &paint);
#endif
#if 0
					::SetTextColor(dc, RGB(255,255,255));
					::SetBkColor(dc, RGB(0,0,0));
					::TextOut(dc, 30, 30, "Loading Command & Conquer Generals...", 37);
#endif
#if defined(GENONLINE)
				if (gLoadScreenBitmap != nullptr) {
					Int savContext = ::SaveDC(dc);
					HDC tmpDC = ::CreateCompatibleDC(dc);
					HBITMAP savBitmap = (HBITMAP)::SelectObject(tmpDC, gLoadScreenBitmap);
					::BitBlt(dc, 0, 0, DEFAULT_DISPLAY_WIDTH, DEFAULT_DISPLAY_HEIGHT, tmpDC, 0, 0, SRCCOPY);
					::SelectObject(tmpDC, savBitmap);
					::DeleteDC(tmpDC);
					::RestoreDC(dc, savContext);
#else
					if (gLoadScreenBitmap!=nullptr) {
						Int savContext = ::SaveDC(dc);
						HDC tmpDC = ::CreateCompatibleDC(dc);
						HBITMAP savBitmap = (HBITMAP)::SelectObject(tmpDC, gLoadScreenBitmap);
						::BitBlt(dc, 0, 0, DEFAULT_DISPLAY_WIDTH, DEFAULT_DISPLAY_HEIGHT, tmpDC, 0, 0, SRCCOPY);
						::SelectObject(tmpDC, savBitmap);
						::DeleteDC(tmpDC);
						::RestoreDC(dc, savContext);
					}
					::EndPaint(hWnd, &paint);
					return TRUE;
#endif
				}
#if defined(GENONLINE)
				::EndPaint(hWnd, &paint);
				return TRUE;
#else
				break;
#endif
			}
#if defined(GENONLINE)
			break;
		}
#endif

			case WM_ERASEBKGND:
			{
				if (!gDoPaint)
					return TRUE;	//we don't need to erase the background because we always draw entire window.
				break;
			}

// Well, it was a nice idea, but we don't get a message for an ejection.
// (Really unfortunate, actually.) I'm leaving this in in-case some one wants
// to trap a different device change (for instance, removal of a mouse) - jkmcd
#if 0
#if defined(GENONLINE)
		case WM_DEVICECHANGE:
		{
			if (((UINT)wParam) == DBT_DEVICEREMOVEPENDING)
#else
			case WM_DEVICECHANGE:
#endif
			{
#if defined(GENONLINE)
				DEV_BROADCAST_HDR* hdr = (DEV_BROADCAST_HDR*)lParam;
				if (!hdr) {
					break;
				}
#else
				if (((UINT) wParam) == DBT_DEVICEREMOVEPENDING)
				{
					DEV_BROADCAST_HDR *hdr = (DEV_BROADCAST_HDR*) lParam;
					if (!hdr) {
						break;
					}
#endif

					if (hdr->dbch_devicetype != DBT_DEVTYP_VOLUME)  {
						break;
					}

					// Lets discuss how Windows is a flaming pile of poo. I'm now casting the header
					// directly into the structure, because its the one I want, and this is just how
					// its done. I hate Windows. - jkmcd
					DEV_BROADCAST_VOLUME *vol = (DEV_BROADCAST_VOLUME*) (hdr);

#if defined(GENONLINE)
				return TRUE;
#else
					return TRUE;
				}
				break;
#endif
			}
#if defined(GENONLINE)
			break;
		}
#endif
#endif
		}

	}
	catch (...)
	{
		RELEASE_CRASH(("Uncaught exception in Main::WndProc... probably should not happen"));
		// no rethrow
	}

#if defined(GENONLINE)
	//In full-screen mode, only pass these messages onto the default windows handler.
	//Appears to fix issues with dual monitor systems but doesn't seem safe?
	///@todo: Look into proper support for dual monitor systems.
	/*	if (!TheGlobalData->m_windowed)
		switch (message)
		{
			case WM_PAINT:
			case WM_NCCREATE:
			case WM_NCDESTROY:
			case WM_NCCALCSIZE:
			case WM_NCPAINT:
					return DefWindowProc( hWnd, message, wParam, lParam );
		}
		return 0;*/

	return DefWindowProcW(hWnd, message, wParam, lParam);

}

// SplashWndProc ==============================================================
/** Paints the load screen bitmap; the bitmap lives exactly as long as this window. */
//=============================================================================
static LRESULT CALLBACK SplashWndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
		case WM_PAINT:
		{
			PAINTSTRUCT paint;
			HDC dc = ::BeginPaint(hWnd, &paint);
			if (gLoadScreenBitmap != nullptr)
			{
				RECT client;
				::GetClientRect(hWnd, &client);
				HDC tmpDC = ::CreateCompatibleDC(dc);
				HBITMAP savBitmap = (HBITMAP)::SelectObject(tmpDC, gLoadScreenBitmap);
				::BitBlt(dc, 0, 0, client.right, client.bottom, tmpDC, 0, 0, SRCCOPY);
				::SelectObject(tmpDC, savBitmap);
				::DeleteDC(tmpDC);
			}
			::EndPaint(hWnd, &paint);
			return 0;
		}

		case WM_ERASEBKGND:
			return TRUE;	// the bitmap covers the whole window

		case WM_NCDESTROY:
			if (gLoadScreenBitmap != nullptr)
			{
				::DeleteObject(gLoadScreenBitmap);
				gLoadScreenBitmap = nullptr;
			}
			break;
	}
	return DefWindowProc(hWnd, message, wParam, lParam);
}

// createSplashWindow =========================================================
/** Frameless window with the load screen bitmap, centred on the primary monitor. */
//=============================================================================
static HWND createSplashWindow(HINSTANCE hInstance, HICON icon)
{
	BITMAP bitmap;
	if (gLoadScreenBitmap == nullptr || ::GetObject(gLoadScreenBitmap, sizeof(bitmap), &bitmap) == 0
		|| bitmap.bmWidth <= 0 || bitmap.bmHeight <= 0)
	{
		return nullptr;
	}

	WNDCLASS splashClass = { 0, SplashWndProc, 0, 0, hInstance, icon,
							 LoadCursor(nullptr, IDC_APPSTARTING),
							 (HBRUSH)GetStockObject(BLACK_BRUSH), nullptr,
							 TEXT("Game Splash") };
	if (RegisterClass(&splashClass) == 0)
	{
		return nullptr;
	}

	const POINT origin = { 0, 0 };
	MONITORINFO monitorInfo = { sizeof(MONITORINFO) };
	GetMonitorInfo(MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY), &monitorInfo);
	const Int x = (monitorInfo.rcWork.left + monitorInfo.rcWork.right - bitmap.bmWidth) / 2;
	const Int y = (monitorInfo.rcWork.top + monitorInfo.rcWork.bottom - bitmap.bmHeight) / 2;

	HWND hWnd = CreateWindow(TEXT("Game Splash"), TEXT("Command and Conquer Generals"), WS_POPUP | WS_VISIBLE,
		x, y, bitmap.bmWidth, bitmap.bmHeight, nullptr, nullptr, hInstance, nullptr);
	if (hWnd != nullptr)
	{
		SetForegroundWindow(hWnd);
		UpdateWindow(hWnd);
	}
	return hWnd;
}
#else
//In full-screen mode, only pass these messages onto the default windows handler.
//Appears to fix issues with dual monitor systems but doesn't seem safe?
///@todo: Look into proper support for dual monitor systems.
/*	if (!TheGlobalData->m_windowed)
	switch (message)
	{
		case WM_PAINT:
		case WM_NCCREATE:
		case WM_NCDESTROY:
		case WM_NCCALCSIZE:
		case WM_NCPAINT:
				return DefWindowProc( hWnd, message, wParam, lParam );
	}
	return 0;*/

	return DefWindowProc( hWnd, message, wParam, lParam );

}
#endif

// initializeAppWindows =======================================================
/** Register windows class and create application windows. */
//=============================================================================
static Bool initializeAppWindows( HINSTANCE hInstance, Int nCmdShow, Bool runWindowed )
{
	DWORD windowStyle;
	Int startWidth = DEFAULT_DISPLAY_WIDTH,
			startHeight = DEFAULT_DISPLAY_HEIGHT;

#if defined(GENONLINE)
	// register the window class, Unicode so WM_CHAR and WM_IME_CHAR carry UTF-16 regardless of the code page
#else
	// register the window class
#endif

#if defined(GENONLINE)
	WNDCLASSW wndClass = { CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS, WndProc, 0, 0, hInstance,
						 LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_ApplicationIcon)),
						 nullptr/*LoadCursor(nullptr, IDC_ARROW)*/,
						 (HBRUSH)GetStockObject(BLACK_BRUSH), nullptr,
						   L"Game Window" };
	RegisterClassW(&wndClass);
#else
  WNDCLASS wndClass = { CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS, WndProc, 0, 0, hInstance,
                       LoadIcon (hInstance, MAKEINTRESOURCE(IDI_ApplicationIcon)),
                       nullptr/*LoadCursor(nullptr, IDC_ARROW)*/,
                       (HBRUSH)GetStockObject(BLACK_BRUSH), nullptr,
	                     TEXT("Game Window") };
  RegisterClass( &wndClass );
#endif

#if defined(GENONLINE)
	// The splash gets its own frameless window; the game window stays hidden until W3DDisplay hands over,
	// so it never shows stale splash pixels while its frame, size and render device are set up
	ApplicationSplashHWnd = createSplashWindow(hInstance, wndClass.hIcon);

	// Create our main window
	windowStyle = WS_POPUP;
	if (ApplicationSplashHWnd == nullptr)
		windowStyle |= WS_VISIBLE;
#else
   // Create our main window
	windowStyle =  WS_POPUP|WS_VISIBLE;
#endif
	if (runWindowed)
		windowStyle |= WS_MINIMIZEBOX | WS_SYSMENU | WS_DLGFRAME | WS_CAPTION;
	else
		windowStyle |= WS_EX_TOPMOST | WS_SYSMENU;

	RECT rect;
	rect.left = 0;
	rect.top = 0;
	rect.right = startWidth;
	rect.bottom = startHeight;
	AdjustWindowRect (&rect, windowStyle, FALSE);
	if (runWindowed) {
		// Makes the normal debug 800x600 window center in the screen.
		startWidth = DEFAULT_DISPLAY_WIDTH;
		startHeight= DEFAULT_DISPLAY_HEIGHT;
	}

	gInitializing = true;

#if defined(GENONLINE)
	HWND hWnd = CreateWindowW(L"Game Window",
		L"Command and Conquer Generals",
		windowStyle,
		(GetSystemMetrics(SM_CXSCREEN) / 2) - (startWidth / 2), // original position X
		(GetSystemMetrics(SM_CYSCREEN) / 2) - (startHeight / 2),// original position Y
		// Lorenzen nudged the window higher
		// so the constantdebug report would
		// not get obliterated by assert windows, thank you.
		//(GetSystemMetrics( SM_CXSCREEN ) / 2) - (startWidth / 2),   //this works with any screen res
		//(GetSystemMetrics( SM_CYSCREEN ) / 25) - (startHeight / 25),//this works with any screen res
		rect.right - rect.left,
		rect.bottom - rect.top,
		nullptr,
		nullptr,
		hInstance,
		nullptr);
#else
  HWND hWnd = CreateWindow( TEXT("Game Window"),
                            TEXT("Command and Conquer Generals"),
                            windowStyle,
														(GetSystemMetrics( SM_CXSCREEN ) / 2) - (startWidth / 2), // original position X
														(GetSystemMetrics( SM_CYSCREEN ) / 2) - (startHeight / 2),// original position Y
														// Lorenzen nudged the window higher
														// so the constantdebug report would
														// not get obliterated by assert windows, thank you.
														//(GetSystemMetrics( SM_CXSCREEN ) / 2) - (startWidth / 2),   //this works with any screen res
														//(GetSystemMetrics( SM_CYSCREEN ) / 25) - (startHeight / 25),//this works with any screen res
														rect.right-rect.left,
														rect.bottom-rect.top,
														nullptr,
														nullptr,
														hInstance,
														nullptr );
#endif


#if defined(GENONLINE)
    if (!runWindowed)
    {
#if defined(GENONLINE_WINDOWED_FULLSCREEN)
        SetWindowPos(hWnd, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
#else
        SetWindowPos(hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
#endif
    }
    else
        SetWindowPos(hWnd, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE);
#else
	if (!runWindowed)
	{	SetWindowPos(hWnd, HWND_TOPMOST, 0, 0, 0, 0,SWP_NOSIZE |SWP_NOMOVE);
	}
	else
		SetWindowPos(hWnd, HWND_TOP, 0, 0, 0, 0,SWP_NOSIZE |SWP_NOMOVE);
#endif

#if defined(GENONLINE)
	if (ApplicationSplashHWnd == nullptr)
	{
		SetFocus(hWnd);
#else
	SetFocus(hWnd);
#endif

#if defined(GENONLINE)
		SetForegroundWindow(hWnd);
		ShowWindow(hWnd, nCmdShow);
		UpdateWindow(hWnd);
	}
#else
	SetForegroundWindow(hWnd);
	ShowWindow( hWnd, nCmdShow );
	UpdateWindow( hWnd );
#endif

	// save our application window handle for future use
	ApplicationHWnd = hWnd;
	gInitializing = false;
#if defined(GENONLINE)
	if (!runWindowed || ApplicationSplashHWnd != nullptr) {
#else
	if (!runWindowed) {
#endif
		gDoPaint = false;
	}

	return true;  // success

}

// Necessary to allow memory managers and such to have useful critical sections
static CriticalSection critSec1, critSec2, critSec3, critSec4;

// UnHandledExceptionFilter ===================================================
/** Handler for unhandled win32 exceptions. */
//=============================================================================
#if defined(GENONLINE)
static void WriteGameCrashData(struct _EXCEPTION_POINTERS* e_info)
#else
static LONG WINAPI UnHandledExceptionFilter( struct _EXCEPTION_POINTERS* e_info )
#endif
{
	DumpExceptionInfo( e_info->ExceptionRecord->ExceptionCode, e_info );
#if defined(GENONLINE)
#ifdef RTS_ENABLE_CRASHDUMP
	if (TheMiniDumper && TheMiniDumper->IsInitialized())
	{
		// Create both minimal and full memory dumps
		TheMiniDumper->TriggerMiniDumpForException(e_info, DumpType_Minimal);
		// GenOnline @tweak arcticdolphin 24/11/2026 A full dump holds the whole process memory and is only wanted in debug mode.
		if (GenOnlineServicesManager::Settings.Debug_Enabled())
			TheMiniDumper->TriggerMiniDumpForException(e_info, DumpType_Full);
	}

	MiniDumper::shutdownMiniDumper();
#endif
}

#if defined(GENONLINE)
// GenOnline @bugfix arcticdolphin 08/11/2026 A fault while writing the crash data of the game must not stop the Sentry report
static void WriteGameCrashDataGuarded(struct _EXCEPTION_POINTERS* e_info)
{
	__try
	{
		WriteGameCrashData(e_info);
	}
	__except (EXCEPTION_EXECUTE_HANDLER)
	{
	}
}
#endif

static LONG WINAPI UnHandledExceptionFilter(struct _EXCEPTION_POINTERS* e_info)
{
#if defined(GENONLINE)
	// The dumps and crash info of the game come first, then the Sentry filter waits while its crash daemon uploads the report.
	// The game ends the process itself because the Sentry filter asks Windows to keep searching, which opens the Windows crash dialog.
	WriteGameCrashDataGuarded(e_info);
	LONG sentryResult = EXCEPTION_EXECUTE_HANDLER;
	GenOnlineServicesManager::ForwardCrashToSentry(e_info, &sentryResult);
#else
	WriteGameCrashData(e_info);
#endif
	return EXCEPTION_EXECUTE_HANDLER;
}

// WinMain ====================================================================
/** Application entry point */
//=============================================================================
Int APIENTRY WinMain( HINSTANCE hInstance, HINSTANCE hPrevInstance,
                      LPSTR lpCmdLine, Int nCmdShow )
#else
#ifdef RTS_ENABLE_CRASHDUMP
	if (TheMiniDumper && TheMiniDumper->IsInitialized())
	{
		// Create both minimal and full memory dumps
		TheMiniDumper->TriggerMiniDumpForException(e_info, DumpType_Minimal);
		TheMiniDumper->TriggerMiniDumpForException(e_info, DumpType_Full);
	}

	MiniDumper::shutdownMiniDumper();
#endif
	return EXCEPTION_EXECUTE_HANDLER;
}

// WinMain ====================================================================
/** Application entry point */
//=============================================================================
Int APIENTRY WinMain( HINSTANCE hInstance, HINSTANCE hPrevInstance,
                      LPSTR lpCmdLine, Int nCmdShow )
#endif
{
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 19/12/2026 First statement so the allocations that follow get randomized addresses.
	EnforceBottomUpAslr();
#endif
	Int exitcode = 1;

	try {

		SetUnhandledExceptionFilter( UnHandledExceptionFilter );
		//
		// there is something about checkin in and out the .dsp and .dsw files
		// that blows the working directory information away on each of the
		// developers machines so we're going to hack it for a while and set our
		// working directory to the directory with the .exe since that's not the
		// default in a DevStudio project
		//

		TheAsciiStringCriticalSection = &critSec1;
		TheUnicodeStringCriticalSection = &critSec2;
		TheDmaCriticalSection = &critSec3;
		TheMemoryPoolCriticalSection = &critSec4;

		// initialize the memory manager early
		initMemoryManager();

		CommandLine::parseCommandLineForStartup();


		#ifdef RTS_DEBUG
			// Turn on Memory heap tracking
			int tmpFlag = _CrtSetDbgFlag( _CRTDBG_REPORT_FLAG );
			tmpFlag |= (_CRTDBG_LEAK_CHECK_DF|_CRTDBG_ALLOC_MEM_DF);
			tmpFlag &= ~_CRTDBG_CHECK_CRT_DF;
			_CrtSetDbgFlag( tmpFlag );
		#endif



		// install debug callbacks
	//	WWDebug_Install_Message_Handler(WWDebug_Message_Callback);
	//	WWDebug_Install_Assert_Handler(WWAssert_Callback);


// Force "splash image" to be loaded from a file, not a resource so same exe can be used in different localizations.
#if defined(RTS_DEBUG)

			// check both localized directory and root dir
		char filePath[_MAX_PATH];
#if defined(GENONLINE)
		const char* fileName = "Install_Final.bmp";
		static const char* localizedPathFormat = "Data/%s/";
			snprintf(filePath, sizeof(filePath), localizedPathFormat, GetRegistryLanguage().str());
#else
		const char *fileName = "Install_Final.bmp";
		static const char *localizedPathFormat = "Data/%s/";
		sprintf(filePath,localizedPathFormat, GetRegistryLanguage().str());
#endif
		strlcat(filePath, fileName, ARRAY_SIZE(filePath));
		FILE *fileImage = fopen(filePath, "r");
		if (fileImage) {
			fclose(fileImage);
			gLoadScreenBitmap = (HBITMAP)LoadImage(hInstance, filePath, IMAGE_BITMAP, 0, 0, LR_SHARED|LR_LOADFROMFILE);
		}
		else {
			gLoadScreenBitmap = (HBITMAP)LoadImage(hInstance, fileName, IMAGE_BITMAP, 0, 0, LR_SHARED|LR_LOADFROMFILE);
		}
#else

		// in release, the file only ever lives in the root dir
		gLoadScreenBitmap = (HBITMAP)LoadImage(hInstance, "Install_Final.bmp", IMAGE_BITMAP, 0, 0, LR_SHARED|LR_LOADFROMFILE);
#endif

#ifdef RTS_ENABLE_CRASHDUMP
		// Initialize minidump facilities - requires TheGlobalData so performed after parseCommandLineForStartup
#if defined(GENONLINE)
		{
			// GenOnline @tweak arcticdolphin 24/11/2026 Dumps go to the GenOnline root, Documents is often synced to the cloud.
			const std::string dumpParent = GenOnlineClientFile::CrashDumpParentFolder();
			MiniDumper::initMiniDumper(dumpParent.empty() ? TheGlobalData->getPath_UserData().str() : dumpParent.c_str(), 'Z');
		}
#else
		MiniDumper::initMiniDumper(TheGlobalData->getPath_UserData().str(), 'Z');
#endif
#endif

		// register windows class and create application window
		if(!TheGlobalData->m_headless && initializeAppWindows(hInstance, nCmdShow, TheGlobalData->m_windowed) == false)
		{
			return exitcode;
		}

#if defined(GENONLINE)
		GenOnlineServicesManager::AttemptLoadSteam();

#endif
		// save our application instance for future use
		ApplicationHInstance = hInstance;

#if defined(GENONLINE)
		// the splash window owns the bitmap while it exists
		if (gLoadScreenBitmap != nullptr && ApplicationSplashHWnd == nullptr) {
#else
		if (gLoadScreenBitmap!=nullptr) {
#endif
			::DeleteObject(gLoadScreenBitmap);
			gLoadScreenBitmap = nullptr;
		}


		// BGC - initialize COM
	//	OleInitialize(nullptr);



		// Set up version info
		TheVersion = NEW Version;
		TheVersion->setVersion(VERSION_MAJOR, VERSION_MINOR, VERSION_BUILDNUM, VERSION_LOCALBUILDNUM,
			AsciiString(VERSION_BUILDUSER), AsciiString(VERSION_BUILDLOC),
			AsciiString(__TIME__), AsciiString(__DATE__));

		// TheSuperHackers @refactor The instance mutex now lives in its own class.

		if (!rts::ClientInstance::initialize())
		{
			HWND ccwindow = FindWindow(rts::ClientInstance::getFirstInstanceName(), nullptr);
			if (ccwindow)
			{
				SetForegroundWindow(ccwindow);
				ShowWindow(ccwindow, SW_RESTORE);
			}

			DEBUG_LOG(("Generals is already running...Bail!"));
			delete TheVersion;
			TheVersion = nullptr;
			shutdownMemoryManager();
			return exitcode;
		}
		DEBUG_LOG(("Create Generals Mutex okay."));

		DEBUG_LOG(("CRC message is %d", GameMessage::MSG_LOGIC_CRC));

		// run the game main loop
		exitcode = GameMain();

#if defined(GENONLINE)
		// startup ended before the first frame was drawn
		if (ApplicationSplashHWnd != nullptr) {
			::DestroyWindow(ApplicationSplashHWnd);
			ApplicationSplashHWnd = nullptr;
		}

#endif
		delete TheVersion;
		TheVersion = nullptr;

	#ifdef MEMORYPOOL_DEBUG
		TheMemoryPoolFactory->debugMemoryReport(REPORT_POOLINFO | REPORT_POOL_OVERFLOW | REPORT_SIMPLE_LEAKS, 0, 0);
	#endif
	#if defined(RTS_DEBUG)
		TheMemoryPoolFactory->memoryPoolUsageReport("AAAMemStats");
	#endif

		shutdownMemoryManager();

		// BGC - shut down COM
	//	OleUninitialize();
	}
	catch (...)
	{

	}

#ifdef RTS_ENABLE_CRASHDUMP
	MiniDumper::shutdownMiniDumper();
#endif
	TheUnicodeStringCriticalSection = nullptr;
	TheDmaCriticalSection = nullptr;
	TheMemoryPoolCriticalSection = nullptr;

	return exitcode;

}

// CreateGameEngine ===========================================================
/** Create the Win32 game engine we're going to use */
//=============================================================================
GameEngine *CreateGameEngine()
{
	Win32GameEngine *engine;

	engine = NEW Win32GameEngine;
	//game engine may not have existed when app got focus so make sure it
	//knows about current focus state.
	engine->setIsActive(isWinMainActive);

	return engine;

}
