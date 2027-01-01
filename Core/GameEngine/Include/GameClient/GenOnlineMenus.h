/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

///////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameClient/GameWindow.h"

#include "GameNetwork/GenOnline/Realtime/RealtimeConversationList.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeFriendRoster.h"

#include <functional>
#include <string>
#include <vector>

namespace GenOnlineRealtime { struct StaffMenu; }

class WindowLayout;
class OptionPreferences;
class PSPlayerStats;
class Image;
struct StatsLobbyScreen;

extern void GenOnlinePopupJoinGameInit( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlinePopupJoinGameInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlinePopupJoinGameSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );

extern void GenOnlinePopupHostGameInit( WindowLayout *layout, void *userData );
extern void GenOnlinePopupHostGameUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlinePopupHostGameInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlinePopupHostGameSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
/// Opens the host game popup filled with the current lobby, for the host to change what can change after creation.
extern void GenOnlineOpenEditLobbyPopup();
// Rebuilds the room player list of the open lobby, nothing while no lobby shows.
extern void GenOnlineRefreshPlayerList( Bool forceRefresh );

enum LobbyPasswordResult
{
	LOBBY_PASSWORD_APPLIED,
	LOBBY_PASSWORD_OFFLINE,
	LOBBY_PASSWORD_NOT_HOST,
	LOBBY_PASSWORD_BAD_LENGTH,
	LOBBY_PASSWORD_NONE_SET,
};

/// Change the lobby of the game setup screen, shared by the slash commands and the edit popup. A null value keeps that setting.
extern Bool GenOnlineApplyLobbyDetails( const UnicodeString *newName, const Bool *friendsOnly );
/// A null password removes it.
extern LobbyPasswordResult GenOnlineChangeLobbyPassword( const UnicodeString *newPassword );

extern void GenOnlineRememberMapOnConfirm( const AsciiString &map );
extern void GenOnlineMapSelectMenuInit( WindowLayout *layout, void *userData );
extern void GenOnlineMapSelectMenuShutdown( WindowLayout *layout, void *userData );
extern void GenOnlineMapSelectMenuUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineMapSelectMenuInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlineMapSelectMenuSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );


extern void GenOnlineWelcomeMenuInit( WindowLayout *layout, void *userData );
extern void GenOnlineWelcomeMenuShutdown( WindowLayout *layout, void *userData );
extern void GenOnlineWelcomeMenuUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineWelcomeMenuInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlineWelcomeMenuSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );

extern void GenOnlineLoginMenuInit( WindowLayout *layout, void *userData );
extern void GenOnlineLoginMenuShutdown( WindowLayout *layout, void *userData );
extern void GenOnlineLoginMenuUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineLoginMenuInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlineLoginMenuSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );

extern void GenOnlineBuddyOverlayInit( WindowLayout *layout, void *userData );
extern void GenOnlineBuddyOverlayShutdown( WindowLayout *layout, void *userData );
extern void GenOnlineBuddyOverlayUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineBuddyOverlayInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlineBuddyOverlaySystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlinePopupBuddyNotificationSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern void GenOnlineBuddyOverlayRCMenuInit( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineBuddyOverlayRCMenuSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern void GenOnlineMessageRCMenuInit( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineMessageRCMenuSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
/// Selects the row of a chat message and opens its context menu at the mouse. Nothing opens for a line without a stored message.
extern void GenOnlineOpenMessageMenu( GameWindow *listbox, Int row, Int mouseX, Int mouseY, const char *messageID, int64_t authorID, const char *authorName );
extern void GenOnlineCloseRightClickMenus();
/// Opens the report category menu for the player in slot at x, y. Nothing opens when the player cannot be reported.
extern void GenOnlineOpenMatchReportMenu( Int slot, const UnicodeString &playerName, Int x, Int y );
/// Opens the report menu for a user the caller checked when report is set. notify shows the result.
extern void GenOnlineOpenPlayerReportMenu( int64_t userID, Bool report, const UnicodeString &playerName, Int x, Int y,
	std::function<void(const std::wstring &)> notify );
extern void GenOnlineCloseMatchReportMenu();
/// Updates the Report controls of the diplomacy menu while it shows.
extern void GenOnlineRefreshDiplomacyReport();

extern void GenOnlinePlayerInfoOverlayInit( WindowLayout *layout, void *userData );
extern void GenOnlinePlayerInfoOverlayShutdown( WindowLayout *layout, void *userData );
extern void GenOnlinePlayerInfoOverlayUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlinePlayerInfoOverlayInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlinePlayerInfoOverlaySystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );

extern void GenOnlineQuickMatchMenuInit( WindowLayout *layout, void *userData );
extern void GenOnlineQuickMatchMenuShutdown( WindowLayout *layout, void *userData );
extern void GenOnlineQuickMatchMenuUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineQuickMatchMenuInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlineQuickMatchMenuSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );

extern void GenOnlineLobbyMenuInit( WindowLayout *layout, void *userData );
extern void GenOnlineLobbyMenuShutdown( WindowLayout *layout, void *userData );
extern void GenOnlineLobbyMenuUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineLobbyMenuInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlineLobbyMenuSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );

extern void GenOnlineGameSetupMenuInit( WindowLayout *layout, void *userData );
extern void GenOnlineGameSetupMenuShutdown( WindowLayout *layout, void *userData );
extern void GenOnlineGameSetupMenuUpdate( WindowLayout *layout, void *userData );
extern WindowMsgHandledType GenOnlineGameSetupMenuInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );
extern WindowMsgHandledType GenOnlineGameSetupMenuSystem( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 );

// Sign in dialog over the main menu for the whole Online path. Open returns FALSE when its layout is missing.
extern Bool GOSignInDialogOpen( void );
extern Bool GOSignInDialogIsOpen( void );
// The next sign-in in the dialog opens on the saved accounts instead of signing in with the default one, for Switch account.
extern void GenOnlineSignInDialogRequestAccounts( void );
extern void GOSignInDialogShowChecking( GameWinMsgBoxFunc cancelFunc );
extern void GOSignInDialogShowError( UnicodeString title, UnicodeString message, GameWinMsgBoxFunc closeFunc );
// A failed version check, which the player can repeat with another connection or account.
extern void GenOnlineSignInDialogShowCheckFailed( UnicodeString title, UnicodeString message, GameWinMsgBoxFunc closeFunc );
extern void GOSignInDialogBeginSignIn( void );
extern void GOSignInDialogUpdate( void );
extern void GOSignInDialogDestroy( void );

extern void GenOnlineOptionsMenuInit( Bool locked, OptionPreferences &pref );
extern Bool GenOnlineOptionsMenuComboSelected( GameWindow *control );
extern void GenOnlineOptionsMenuSliderMoved( GameWindow *control );
extern Bool GenOnlineOptionsMenuButtonSelected( GameWindow *control );
extern Bool GenOnlineOptionsMenuAccept( OptionPreferences &pref );
extern void GenOnlineOptionsMenuDefaults();

extern void GenOnlineMapSelectMenuApplyMap( const AsciiString& map );
extern void GenOnlineUpdateLocalPlayerStats();
extern void GenOnlineSetLookAtPlayer( int64_t id, UnicodeString nick );
extern void GenOnlinePopulatePlayerInfoWindows( AsciiString parentWindowName );
extern Int GenOnlineCalculateRank( const PSPlayerStats& stats );
extern Int GenOnlineGetFavoriteSide( const PSPlayerStats& stats );
// The persona of the welcome screen: the rank image by army and rank, the general image over it or NULL, and the rank name.
// TRUE while the player menu or the clan menu of the communicator is open.
extern Bool GenOnlineCommunicatorMenuOpen();
extern void GenOnlineGetPersona( const PSPlayerStats& stats, const Image **rankImage, const Image **generalImage, UnicodeString *rankName );
// The portrait of a player as the dock draws it: the rank icon of the cached stats, the new player icon until the stats are known.
extern const Image *GenOnlinePortraitImage( int64_t userID );
// The presence dot and the status wording of a friend, the same text the conversation header and the player lists show.
extern std::string GenOnlineFriendDot( const FriendsEntry &entry );
extern std::wstring GenOnlineFriendStatusText( const FriendsEntry &entry );
extern void GenOnlineHandleBuddyResponses();
extern void GenOnlineUpdateBuddyInfo( bool bIsAutoRefresh = false, bool bUseCache = false );
extern void GenOnlineRefreshIgnoreList();
// The tabs of the communicator. A conversation key (a DM peer or a group key) opens the Messages tab on that conversation, -1 opens the communicator on the tab.
enum GenOnlineCommunicatorTab { GENONLINE_COMMUNICATOR_MESSAGES, GENONLINE_COMMUNICATOR_FRIENDS, GENONLINE_COMMUNICATOR_CLAN, GENONLINE_COMMUNICATOR_TABS };
extern void GenOnlineOpenCommunicator( Int tab, int64_t conversationKey );
extern void GenOnlineGetConversationPeer( int64_t userID, UnicodeString &name, std::string &dot, UnicodeString &status );
extern Bool GenOnlineSendConversationLine( int64_t peerID, UnicodeString text, UnicodeString *failure );
// TRUE when the user plays or observes the running match of the local player, where private messages are disabled.
extern Bool GenOnlineIsPrivateMessageBlockedInMatch( int64_t peerID );
// Every conversation of the local player as one list, newest activity first, with the ones the service refuses in the running match flagged.
extern std::vector<GenOnlineRealtime::ConversationEntry> GenOnlineGetConversationList();
// Opens the conversation of a DM peer or of a group key (GroupConversationKey), shared by the communicator, the toasts and the panels.
extern void GenOnlineConversationOpen( int64_t key );
// Draws the presence dot of the user section: online, idle, do_not_disturb, invisible or offline.
extern void GenOnlineDrawPresenceDot( const char *status, Int x, Int y, Int size );
// Draws that dot inside a dark ring on the bottom right corner of an image whose corner is at imageRight, imageBottom.
extern void GenOnlineDrawPresenceBadge( const char *status, Int imageRight, Int imageBottom, Int size );
// The colour of that presence dot.
extern Color GenOnlinePresenceColor( const char *status );
/// The name tag of a user as "#0042", which views draw dimmed after the name, empty when the service sent none.
extern UnicodeString GenOnlineTagText( int64_t userID );
/// The role prefix of a user as "[GM] ", formatted like room chat, empty without a role tag.
extern UnicodeString GenOnlineRolePrefix( int64_t userID );
/// The colour of the first badge of a user, false without a badge colour.
extern Bool GenOnlineRoleColor( int64_t userID, Color *color );
// Draws a dock icon of the UI kit, GODockChat, GODockClose, GODockChevronDown or GODockChevronRight, lit when hovered.
// on draws the icon in the colour of a block or a mute that is in effect
extern void GenOnlineDrawDockIcon( const char *name, Bool lit, Int left, Int top, Int size, Bool on = FALSE );
extern Color GenOnlineIconOnColor( Bool lit );
extern Bool GenOnlineLobbyMenuIsActive();
extern void GenOnlineSetGameListEmptyText( const UnicodeString &text ); ///< the reason an empty lobby list shows, empty for none
// Joins the game of a lobby invite once the game list shows it, without its password.
extern void GenOnlineLobbyMenuJoinInvite( int64_t lobbyID );
extern Bool GenOnlineWelcomeMenuOpenLobby();
extern void GenOnlineRaiseNotificationBox();
extern void GenOnlineDeleteNotificationBox();
// Joins the lobby of an invite from the welcome screen or the game list. FALSE sets the reason to show.
extern Bool GenOnlineJoinInvitedLobby( int64_t lobbyID, UnicodeString *failure );
// Joins the lobby of an invite note and marks the invite of that conversation acted on success only, so its card greys out.
extern Bool GenOnlineJoinInvite( int64_t peer, int64_t lobbyID, UnicodeString *failure );
// Opens the player menu of a friend, a request or any other player at the mouse.
extern void GenOnlineOpenPlayerMenu( int64_t userID, const UnicodeString& name, Int mouseX, Int mouseY );
extern void GenOnlineRequestBuddyAdd( Int profileID, AsciiString nick );
extern void GenOnlinePopBackToLobby();
extern void GenOnlinePositionStartSpots();
extern void GenOnlineDisplayGameOptions();
extern void GenOnlineDisplaySlotList();
extern void GenOnlineSetLobbyAttemptHostJoin( Bool start );
extern void GenOnlinePopulateLobbyPlayerListbox();
extern const Image *GenOnlineLookupSmallRankImage( Int side, Int rankPoints );
extern void GenOnlineHandleNetSlashCommand( AsciiString subcommand, AsciiString value, GameWindow *listbox );
extern void OnKickedFromLobby();

extern Bool GenOnlineGameSetupMenuSubmitChatLine( UnicodeString text );
extern Bool GenOnlineLobbyMenuSubmitChatLine( UnicodeString text );
/// Describes the game setup controls for the stats readers lobby control. FALSE when the screen is not open.
extern Bool GenOnlineGameSetupMenuStatsLobby( StatsLobbyScreen& out );

extern GameWindow *GenOnlineQuickMatchTextWindow;	///< Text box on the quick match screen
extern GameWindow *GenOnlineListboxGameSetupChat;	///< Chat box on the game setup screen
extern WindowLayout *GenOnlineMapSelectLayout;		///< Map selection overlay
