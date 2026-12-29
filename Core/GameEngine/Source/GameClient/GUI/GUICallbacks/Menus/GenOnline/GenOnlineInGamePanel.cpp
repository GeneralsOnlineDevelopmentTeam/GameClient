#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GenOnlineInGamePanel.h"

#include "GameClient/GenOnlineChatWrap.h"
#include "GameClient/GenOnlineMenus.h"
#include "GameClient/GenOnlineUIKit.h"
#include "GameClient/GenOnlineWhisper.h"

#include "Common/AudioAffect.h"
#include "Common/AudioSettings.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/GOUIColors.h"
#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/GenOnline/ConnectionRating.h"
#include "GameNetwork/GenOnline/GenOnlineGame.h"
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineLobbyInterface.h"
#include "GameNetwork/GenOnline/GenOnlineModeration.h"
#include "GameNetwork/GenOnline/GenOnlineSlotValidation.h"
#include "GameNetwork/GenOnline/GenOnlineSocialInterface.h"
#include "GameNetwork/GenOnline/Provider/GenOnlineNetworkOverlay.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace
{
	const Real PitchStepDegrees = 1.0f;
	const Real RotationStepDegrees = 5.0f;
	const Int ScrollStep = 10;
	const Int ScrollMin = 10;
	const Int ScrollMax = 500;
	const Int VolumeStep = 5;

	// 800x600 layout units, scaled to the display where they are used.
	const Int PanelTop = 148;
	const Int PanelWidth = 208;
	const Int Pad = 3;
	const Int TabHeight = 20;
	const Int TitleHeight = 14;
	const Int RowHeight = 14;
	const Int PlayerRowHeight = 27;
	const Int SectionHeight = 18;
	const Int LineHeight = 12;
	const Int ButtonRowHeight = 20;
	const Int EntryHeight = 16;
	const Int BottomMargin = 4;
	const Int MinimumPageHeight = 24;
	// An open conversation keeps one height, so a long one scrolls instead of growing the panel. The list is as tall as its rows.
	const Int CommunicatorPageHeight = 200;
	const Int Inset = 5;
	const Int IconSize = 11;
	const Int TabIconSize = 12;
	const Int StepWidth = 14;
	const Int ValueWidth = 30;
	const Int RefreshMs = 250;
	const Int StringPoolSize = 160;

	enum RowKind
	{
		ROW_SECTION,
		ROW_NOTE,
		ROW_DELAY,
		ROW_MATCH_CHAT,
		ROW_CONVERSATION,
		ROW_BACK,
		ROW_LINE,
		ROW_PLAYER,
		ROW_SETTING,
		ROW_BUTTONS,
	};

	enum Setting
	{
		SETTING_HEIGHT,
		SETTING_PITCH,
		SETTING_ROTATION,
		SETTING_SCROLL,
		SETTING_MUSIC,
		SETTING_EFFECTS,
		SETTING_VOICES,
		SETTING_RETALIATION,
	};

	enum Action
	{
		ACTION_NONE,
		ACTION_MATCH_CHAT,
		ACTION_OPEN,
		ACTION_BACK,
		ACTION_MUTE,
		ACTION_BLOCK,
		ACTION_REPORT,
		ACTION_DOWN,
		ACTION_UP,
		ACTION_TOGGLE,
		ACTION_SAVE_DEFAULT,
		ACTION_RESET,
		ACTION_DETAILS,
		ACTION_SIDE,
	};

	struct PanelRect
	{
		Int left;
		Int top;
		Int right;
		Int bottom;

		Bool contains(Int x, Int y) const
		{
			return x >= left && x < right && y >= top && y < bottom;
		}
	};

	// Item is the peer index, the Diplomacy row index or the Setting of the row.
	struct Row
	{
		RowKind kind;
		Int item;
		UnicodeString text;
	};

	struct Hit
	{
		PanelRect rect;
		Int row;
		Action action;
	};

	// A wrapped line of the open conversation, or of the notice that replaces the reply button.
	struct ConversationLine
	{
		UnicodeString text;
		Bool notice;
	};

	struct DiplomacyRow
	{
		Int slot;
		UnicodeString name;
		Color color;
		Bool local;
		Bool canMute;
		Bool muted;
		Bool canBlock;
		Bool blocked;
		Bool canReport;
		GenOnlinePlayerState state;
		UnicodeString side;
		const Image* sideIcon;
		UnicodeString team;
		Int group;
	};

	// Teams list in their order, players without a team follow and observers come last.
	Int diplomacyGroup(Int teamNumber, Bool observer)
	{
		if (observer)
		{
			return MAX_SLOTS + 1;
		}
		return teamNumber >= 0 ? teamNumber : MAX_SLOTS;
	}

	Bool s_interfaceHidden = FALSE;
	Bool s_controlBarWasShown = FALSE;
	Bool s_menuWasShown = FALSE;
	Bool s_inMatch = FALSE;
	Bool s_defaultApplied = FALSE;
	UnsignedInt s_lastFrame = 0;
	GenOnlineInGamePanelTab s_tab = GENONLINE_PANEL_QUICK_OPTIONS;

	Int s_musicVolume = 0;
	Int s_effectsVolume = 0;
	Int s_voicesVolume = 0;

	std::vector<Row> s_rows;
	std::vector<Hit> s_hits;
	std::vector<GenOnlineRealtime::ConversationEntry> s_conversations;
	// The conversation the Communicator tab shows, -1 for the list.
	int64_t s_openConversation = -1;
	Bool s_openBlocked = FALSE;
	// The field that writes to the open conversation, a child of the panel below the page.
	GameWindow* s_entry = nullptr;
	GameWinDrawFunc s_entryDraw = nullptr;
	GameWinInputFunc s_entryInput = nullptr;
	std::vector<ConversationLine> s_conversationLines;
	// How many of the newest cached lines the open conversation shows, and the key of the first one, so a growing top keeps the view.
	size_t s_shownLines = 0;
	uint32_t s_firstShownKey = 0;
	// Set once the player scrolls up in the open conversation, which allows its top to show more lines and load older ones.
	Bool s_conversationScrolled = FALSE;
	GenOnlineMatchChatTarget s_matchChats[3];
	Int s_matchChatCount = 0;
	std::vector<DiplomacyRow> s_diplomacyRows;
	Int s_friendsOnline = 0;
	// The keyboard focus: a row index, or -1 for the tab strip, and the action of the row it rests on.
	Int s_focusRow = -1;
	Int s_focusColumn = 0;
	Bool s_focusFirstRow = FALSE;
	Bool s_focusLastRow = FALSE;
	// The position the player dragged the panel to, kept for the rest of the session.
	Bool s_moved = FALSE;
	Int s_panelX = 0;
	Int s_panelY = 0;
	Bool s_dragging = FALSE;
	// The step the mouse holds down, which repeats after a moment so a value needs no row of clicks.
	Action s_holdAction = ACTION_NONE;
	Int s_holdRow = -1;
	UnsignedInt s_holdStart = 0;
	UnsignedInt s_holdLast = 0;
	Bool s_holdRepeated = FALSE;
	Int s_dragOffsetX = 0;
	Int s_dragOffsetY = 0;
	Int s_firstRow = 0;
	GenOnlineMatchConnection s_connection;
	Bool s_connectionValid = FALSE;
	Bool s_dirty = TRUE;
	UnsignedInt s_lastRefresh = 0;
	DisplayString* s_pool[2][StringPoolSize] = {};
	Int s_nextString[2] = { 0, 0 };

	Int scaleX(Int units)
	{
		return GameWindowManager::winScaleRounded(units, TheDisplay->getWidth(), 800);
	}

	Int scaleY(Int units)
	{
		return GameWindowManager::winScaleRounded(units, TheDisplay->getHeight(), 600);
	}

	Color okColor()
	{
		return GameMakeColor(178, 183, 255, 255);
	}

	Color warnColor()
	{
		return GameMakeColor(255, 195, 50, 255);
	}

	Color badColor()
	{
		return GameMakeColor(255, 90, 80, 255);
	}

	Color dimColor()
	{
		return GOUIColor(GOUICOLOR_MUTED, GameMakeColor(154, 163, 199, 255));
	}

	// The kit edge of a control at rest, which outlines the keyboard focus.
	Color focusColor()
	{
		return GOUIColor(GOUICOLOR_LINE_HILITE, GameMakeColor(37, 52, 255, 255));
	}

	Color lineColor()
	{
		return GOUIColor(GOUICOLOR_LINE, GameMakeColor(47, 55, 168, 255));
	}

	Color severityColor(Int severity)
	{
		if (severity >= ConnectionRating::SEVERITY_BAD)
		{
			return badColor();
		}
		return severity == ConnectionRating::SEVERITY_WARN ? warnColor() : okColor();
	}

	GameWindow* findWindow(const char* name)
	{
		AsciiString full;
		full.format("GenOnlineInGamePanel.wnd:%s", name);
		return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(full));
	}

	GameWindow* panelParent()
	{
		return TheWindowManager != nullptr ? findWindow("PanelParent") : nullptr;
	}

	Bool isPanelShown()
	{
		GameWindow* parent = panelParent();
		return parent != nullptr && !parent->winIsHidden();
	}

	// The focus highlight shows only while the keys reach the panel.
	Bool hasKeyboard()
	{
		GameWindow* parent = panelParent();
		return parent != nullptr && TheWindowManager->winGetFocus() == parent;
	}

	Bool entryHasKeyboard()
	{
		return s_entry != nullptr && TheWindowManager != nullptr && TheWindowManager->winGetFocus() == s_entry;
	}

	Bool entryShown()
	{
		return s_entry != nullptr && s_tab == GENONLINE_PANEL_COMMUNICATOR && s_openConversation >= 0 && !s_openBlocked;
	}

	void releaseKeyboard()
	{
		if (hasKeyboard() || entryHasKeyboard())
		{
			TheWindowManager->winSetFocus(nullptr);
		}
	}

	Bool isInMatch()
	{
		return TheGameLogic != nullptr && TheGameLogic->isInInteractiveGame() && TheTacticalView != nullptr
			&& !(TheShell != nullptr && TheShell->isShellActive());
	}

	PanelRect windowRect(GameWindow* window)
	{
		Int x, y, width, height;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&width, &height);
		PanelRect rect = { x, y, x + width, y + height };
		return rect;
	}

	// The tabs the panel shows: outside a match with a roster only Quick Options makes sense.
	Int shownTabs(GenOnlineInGamePanelTab* tabs)
	{
		Int count = 0;
		if (GenOnlineInGamePanelIsAvailable())
		{
			tabs[count++] = GENONLINE_PANEL_COMMUNICATOR;
			tabs[count++] = GENONLINE_PANEL_DIPLOMACY;
		}
		tabs[count++] = GENONLINE_PANEL_QUICK_OPTIONS;
		return count;
	}

	PanelRect tabRect(const PanelRect& strip, Int index, Int count)
	{
		const Int width = strip.right - strip.left;
		const Int top = strip.top + scaleY(TitleHeight);
		PanelRect rect = { strip.left + width * index / count, top, strip.left + width * (index + 1) / count, top + scaleY(TabHeight) };
		return rect;
	}

	PanelRect titleRect(const PanelRect& strip)
	{
		PanelRect rect = { strip.left, strip.top, strip.right, strip.top + scaleY(TitleHeight) };
		return rect;
	}

	PanelRect closeRect(const PanelRect& strip)
	{
		const Int size = scaleY(TitleHeight);
		PanelRect rect = { strip.right - size, strip.top, strip.right, strip.top + size };
		return rect;
	}

	UnicodeString tabLabel(GenOnlineInGamePanelTab tab)
	{
		switch (tab)
		{
		case GENONLINE_PANEL_COMMUNICATOR:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelChat", L"Chat");
		case GENONLINE_PANEL_DIPLOMACY:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelDiplomacy", L"Players");
		default:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelOptions", L"Options");
		}
	}

	const char* tabIcon(GenOnlineInGamePanelTab tab)
	{
		switch (tab)
		{
		case GENONLINE_PANEL_COMMUNICATOR:
			return "GODockChat";
		case GENONLINE_PANEL_DIPLOMACY:
			return "GODockDiplomacy";
		default:
			return "GODockQuickOptions";
		}
	}

	UnicodeString tabTooltip(GenOnlineInGamePanelTab tab)
	{
		switch (tab)
		{
		case GENONLINE_PANEL_COMMUNICATOR:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelChatTip", L"Chat");
		case GENONLINE_PANEL_DIPLOMACY:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelDiplomacyTip", L"Players (Tab)");
		default:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelOptionsTip", L"Options (Insert)");
		}
	}

	DisplayString* poolString(Bool tiny)
	{
		const Int font = tiny ? 1 : 0;
		DisplayString*& string = s_pool[font][s_nextString[font]++ % StringPoolSize];
		if (string == nullptr)
		{
			string = TheDisplayStringManager->newDisplayString();
			GameFont* gameFont = TheHeaderTemplateManager->getFontFromTemplate(tiny ? "GOLabelTiny" : "GOLabelSmall");
			if (gameFont != nullptr)
			{
				string->setFont(gameFont);
			}
			string->setWordWrap(0);
		}
		return string;
	}

	void freeStrings()
	{
		for (Int font = 0; font < 2; ++font)
		{
			for (Int i = 0; i < StringPoolSize; ++i)
			{
				if (s_pool[font][i] != nullptr && TheDisplayStringManager != nullptr)
				{
					TheDisplayStringManager->freeDisplayString(s_pool[font][i]);
				}
				s_pool[font][i] = nullptr;
			}
		}
	}

	Int textWidth(Bool tiny, const UnicodeString& text)
	{
		DisplayString* string = poolString(tiny);
		string->setText(text);
		Int width, height;
		string->getSize(&width, &height);
		return width;
	}

	// Draws the text centred between top and bottom, clipped at the limit, and returns its width.
	Int drawText(Bool tiny, const UnicodeString& text, Int x, Int top, Int bottom, Int limit, Color color, Bool rightAligned = FALSE)
	{
		DisplayString* string = poolString(tiny);
		string->setText(text);
		Int width, height;
		string->getSize(&width, &height);
		if (rightAligned)
		{
			x = limit - width;
		}
		const Int y = top + (bottom - top - height) / 2;
		IRegion2D clip;
		clip.lo.x = x;
		clip.lo.y = y - height;
		clip.hi.x = limit;
		clip.hi.y = y + 2 * height;
		string->setClipRegion(&clip);
		string->draw(x, y, color, GameMakeColor(0, 0, 0, 255));
		return width;
	}

	void drawCentredText(Bool tiny, const UnicodeString& text, const PanelRect& rect, Color color)
	{
		const Int width = textWidth(tiny, text);
		drawText(tiny, text, rect.left + (std::max)(0, (rect.right - rect.left - width) / 2), rect.top, rect.bottom, rect.right, color);
	}

	void beginTextFrame()
	{
		s_nextString[0] = 0;
		s_nextString[1] = 0;
	}

	// The connection of the match and the rows of the lists are read at most every RefreshMs, or at once after an action.
	Bool dueForRefresh()
	{
		const UnsignedInt now = timeGetTime();
		if (!s_dirty && now - s_lastRefresh < (UnsignedInt)RefreshMs)
		{
			return FALSE;
		}
		s_lastRefresh = now;
		s_dirty = FALSE;
		return TRUE;
	}

	// The open conversation first shows this many of its newest lines, and this many more each time the player scrolls to its top.
	const size_t ConversationHistoryLines = 30;

	UnicodeString blockedText(int64_t key)
	{
		return UnicodeString(GenOnlineRealtime::IsGroupConversationKey(key) ? GenOnlineRealtime::MATCH_GROUP_MESSAGE_TEXT : GenOnlineRealtime::MATCH_PRIVATE_MESSAGE_TEXT);
	}

	void wrapInto(const UnicodeString& text, Bool notice, Int width)
	{
		if (GenOnlineHasRtlText(text))
		{
			// The lines come back in display order already broken to the width, so they are only split.
			const std::wstring laid = GenOnlineLayoutRtlText(text, width, [](const UnicodeString& part) { return textWidth(FALSE, part); }).str();
			size_t start = 0;
			while (true)
			{
				const size_t end = laid.find(L'\n', start);
				ConversationLine wrapped = { UnicodeString(laid.substr(start, end - start).c_str()), notice };
				s_conversationLines.push_back(wrapped);
				if (end == std::wstring::npos)
				{
					return;
				}
				start = end + 1;
			}
		}
		const std::vector<std::wstring> lines = GenOnlineInGamePanelWrap(std::wstring(text.str()), width, [](const std::wstring& part)
			{
				return textWidth(FALSE, UnicodeString(part.c_str()));
			});
		for (const std::wstring& line : lines)
		{
			ConversationLine wrapped = { UnicodeString(line.c_str()), notice };
			s_conversationLines.push_back(wrapped);
		}
	}

	void refreshConversations()
	{
		s_friendsOnline = 0;
		s_conversations = GenOnlineGetConversationList();
		const Bool canChat = TheGameLogic->isInMultiplayerGame() && !TheGameLogic->isInReplayGame() && ThePlayerList->getLocalPlayer() != nullptr;
		const Bool localObserver = canChat && !ThePlayerList->getLocalPlayer()->isPlayerActive();
		s_matchChatCount = GenOnlineInGamePanelMatchChatTargets(canChat, localObserver, LocalObserverChatsToEveryone(), s_matchChats);
		GenOnlineSocialInterface* social = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
		if (social == nullptr)
		{
			return;
		}
		for (const auto& pair : social->GetCachedFriendsList())
		{
			s_friendsOnline += pair.second.online ? 1 : 0;
		}

		s_conversationLines.clear();
		if (s_openConversation < 0)
		{
			return;
		}
		s_openBlocked = FALSE;
		for (const GenOnlineRealtime::ConversationEntry& entry : s_conversations)
		{
			if (entry.key == s_openConversation)
			{
				s_openBlocked = entry.blockedInMatch;
			}
		}
		// Viewing the conversation loads its history once and marks it read while it is open.
		if (social->GetNumberUnreadChatMessagesForUser(s_openConversation) > 0)
		{
			social->ViewConversation(s_openConversation);
		}
		const std::vector<GenOnlineRealtime::DirectChatLine> lines = social->GetChatMessagesForUser(s_openConversation);
		const Int width = scaleX(PanelWidth) - 2 * scaleX(Pad) - 2 * scaleX(Inset);
		s_shownLines = (std::max)(s_shownLines, ConversationHistoryLines);
		if (s_conversationScrolled && s_firstRow == 0)
		{
			if (lines.size() > s_shownLines)
			{
				s_shownLines += ConversationHistoryLines;
			}
			else if (social->CanLoadOlderConversation(s_openConversation))
			{
				social->LoadOlderConversation(s_openConversation);
			}
		}
		const size_t first = lines.size() > s_shownLines ? lines.size() - s_shownLines : 0;
		Int addedRows = 0;
		uint32_t firstKey = 0;
		for (size_t i = first; i < lines.size(); ++i)
		{
			if (s_firstShownKey != 0 && lines[i].key == s_firstShownKey)
			{
				addedRows = static_cast<Int>(s_conversationLines.size());
			}
			if (firstKey == 0)
			{
				firstKey = lines[i].key;
			}
			wrapInto(GenOnlineStripSpans(GenOnlineSocialInterface::GetChatLineText(lines[i])), FALSE, width);
		}
		// Lines added above the one the view started at move it down by their rows.
		s_firstRow += addedRows;
		s_firstShownKey = firstKey;
		if (s_openBlocked)
		{
			wrapInto(blockedText(s_openConversation), TRUE, width);
		}
	}

	void refreshDiplomacy()
	{
		s_connectionValid = IsOnlineMatch() && GenOnlineReadMatchConnection(s_connection);
		s_diplomacyRows.clear();
		if (TheGameInfo == nullptr)
		{
			return;
		}
		for (Int slotNum = 0; slotNum < MAX_SLOTS; ++slotNum)
		{
			const GameSlot* slot = TheGameInfo->getConstSlot(slotNum);
			if (slot == nullptr || !slot->isOccupied())
			{
				continue;
			}
			Player* player = ThePlayerList->getPlayerFromSlotIndex(slotNum);
			if (player == nullptr)
			{
				continue;
			}

			// Skirmish has no network, so its human player counts as connected.
			Bool isInGame = FALSE;
			if (TheNetwork != nullptr && TheNetwork->isPlayerConnected(slotNum))
			{
				isInGame = TRUE;
			}
			else if (TheNetwork == nullptr && slot->isHuman())
			{
				isInGame = TRUE;
			}
			if (slot->isAI())
			{
				isInGame = TRUE;
			}
			const Bool isAlive = !TheVictoryConditions->hasSinglePlayerBeenDefeated(player);
			const Bool isObserver = player->isPlayerObserver();

			DiplomacyRow row;
			row.slot = slotNum;
			row.name = slot->getName();
			const MultiplayerColorDefinition* definition = TheMultiplayerSettings->getColor(slot->getApparentColor());
			row.color = definition != nullptr ? definition->getColor() : GameMakeColor(128, 128, 128, 255);
			row.local = TheGameInfo->getLocalSlotNum() == slotNum;
			row.canMute = slot->isHuman() && !row.local && isInGame;
			row.muted = slot->isMuted();
			row.canBlock = ShowsMatchBlockForSlot(slotNum);
			row.blocked = row.canBlock && IsMatchSlotBlocked(slotNum);
			row.canReport = ShowsMatchReportForSlot(slotNum);
			row.state = GenOnlineInGamePanelPlayerState(isInGame, isAlive, isObserver);
			// The side and the team read as on the retail Diplomacy screen, so a random side stays hidden.
			Int templateIndex = slot->getApparentPlayerTemplate();
			row.side = slot->getApparentPlayerTemplateDisplayName();
#if defined(GENONLINE_REVEAL_TEAMS)
			templateIndex = slot->getPlayerTemplate();
			if (const PlayerTemplate* revealed = templateIndex >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(templateIndex) : nullptr)
			{
				row.side = revealed->getDisplayName();
			}
#endif
			const PlayerTemplate* playerTemplate = templateIndex >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(templateIndex) : nullptr;
			row.sideIcon = playerTemplate != nullptr && !isObserver ? playerTemplate->getSideIconImage() : nullptr;
			AsciiString teamKey;
			teamKey.format("Team:%d", slot->getTeamNumber() + 1);
			if (slot->isAI() && slot->getTeamNumber() == -1)
			{
				teamKey = "Team:AI";
			}
			// Retail strings stop at Team:4, so teams 5 and 6 of 12 slot games show the bare number.
			row.team = TheGameText->fetchOrSubstituteFormat(teamKey.str(), L"%d", slot->getTeamNumber() + 1);
			row.group = diplomacyGroup(slot->getTeamNumber(), isObserver);
			s_diplomacyRows.push_back(row);
		}
		std::stable_sort(s_diplomacyRows.begin(), s_diplomacyRows.end(),
			[](const DiplomacyRow& a, const DiplomacyRow& b) { return a.group < b.group; });
	}

	UnicodeString diplomacyGroupLabel(const DiplomacyRow& row)
	{
		if (row.group > MAX_SLOTS)
		{
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelObservers", L"Observers");
		}
		if (row.group == MAX_SLOTS)
		{
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelNoTeam", L"No team");
		}
		UnicodeString label;
		label.format(L"%ls %ls", TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelTeam", L"Team").str(), row.team.str());
		return label;
	}

	// The view stretches the camera heights by the width of the screen against 4:3 (W3DView::setDefaultView), the panel shows
	// and saves heights in the 4:3 units of the lobby max camera height.
	Real heightScale()
	{
		const Real aspect = (Real)TheDisplay->getWidth() / (Real)TheDisplay->getHeight();
		return fabs(1.0f + (aspect - 800.0f / 600.0f));
	}

	Real normalizedDegrees(Real radians)
	{
		Real degrees = fmod(RAD_TO_DEGF(radians), 360.0f);
		return degrees < 0.0f ? degrees + 360.0f : degrees;
	}

	UnicodeString settingLabel(Int setting)
	{
		switch (setting)
		{
		case SETTING_HEIGHT:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOCameraHeight", L"Height");
		case SETTING_PITCH:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOCameraPitch", L"Pitch");
		case SETTING_ROTATION:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOCameraRotation", L"Rotation");
		case SETTING_SCROLL:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelScrollSpeed", L"Scroll speed");
		case SETTING_MUSIC:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelMusic", L"Music");
		case SETTING_EFFECTS:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelEffects", L"Effects");
		case SETTING_VOICES:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelVoices", L"Voices");
		default:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelRetaliation", L"Retaliation");
		}
	}

	UnicodeString settingValue(Int setting)
	{
		UnicodeString text;
		switch (setting)
		{
		case SETTING_HEIGHT:
			text.format(L"%.0f", TheTacticalView->getHeightAboveGround() / heightScale());
			break;
		case SETTING_PITCH:
			text.format(L"%.1f\x00B0", RAD_TO_DEGF(TheTacticalView->getPitch()));
			break;
		case SETTING_ROTATION:
			text.format(L"%.0f\x00B0", normalizedDegrees(TheTacticalView->getAngle()));
			break;
		case SETTING_SCROLL:
			text.format(L"%d", REAL_TO_INT(TheGlobalData->m_keyboardScrollFactor * 100.0f + 0.5f));
			break;
		case SETTING_MUSIC:
			text.format(L"%d", s_musicVolume);
			break;
		case SETTING_EFFECTS:
			text.format(L"%d", s_effectsVolume);
			break;
		case SETTING_VOICES:
			text.format(L"%d", s_voicesVolume);
			break;
		default:
			text = TheGlobalData->m_clientRetaliationModeEnabled ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelOn", L"On")
				: TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelOff", L"Off");
			break;
		}
		return text;
	}

	UnicodeString actionText(Action action)
	{
		switch (action)
		{
		case ACTION_SAVE_DEFAULT:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelSave", L"SAVE");
		default:
			return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelReset", L"RESET");
		}
	}

	// The actions the keyboard steps through with Left and Right on a row, in the order they show from the left.
	Int rowActions(const Row& row, Action* actions)
	{
		Int count = 0;
		switch (row.kind)
		{
		case ROW_MATCH_CHAT:
			actions[count++] = ACTION_MATCH_CHAT;
			break;
		case ROW_CONVERSATION:
			actions[count++] = ACTION_OPEN;
			break;
		case ROW_BACK:
			actions[count++] = ACTION_BACK;
			break;
		case ROW_PLAYER:
		{
			const DiplomacyRow& player = s_diplomacyRows[row.item];
			if (player.canMute)
			{
				actions[count++] = ACTION_MUTE;
			}
			if (player.canBlock)
			{
				actions[count++] = ACTION_BLOCK;
			}
			if (player.canReport)
			{
				actions[count++] = ACTION_REPORT;
			}
			break;
		}
		case ROW_SETTING:
			if (row.item == SETTING_RETALIATION)
			{
				actions[count++] = ACTION_TOGGLE;
			}
			break;
		case ROW_BUTTONS:
			actions[count++] = ACTION_SAVE_DEFAULT;
			actions[count++] = ACTION_RESET;
			break;
		default:
			break;
		}
		return count;
	}

	Bool isFocusable(const Row& row)
	{
		Action actions[3];
		return row.kind == ROW_SETTING || rowActions(row, actions) > 0;
	}

	// A std::vector of Bool packs its values into bits and has no array to hand to GenOnlineInGamePanelStepFocus.
	std::unique_ptr<Bool[]> focusableRows()
	{
		std::unique_ptr<Bool[]> focusable(new Bool[s_rows.size() + 1]);
		for (size_t i = 0; i < s_rows.size(); ++i)
		{
			focusable[i] = isFocusable(s_rows[i]);
		}
		return focusable;
	}

	Int rowUnits(RowKind kind)
	{
		switch (kind)
		{
		case ROW_SECTION:
			return SectionHeight;
		case ROW_BUTTONS:
			return ButtonRowHeight;
		case ROW_PLAYER:
			return PlayerRowHeight;
		case ROW_LINE:
			return LineHeight;
		default:
			return RowHeight;
		}
	}

	void addRow(RowKind kind, Int item, const UnicodeString& text = UnicodeString::TheEmptyString)
	{
		Row row = { kind, item, text };
		s_rows.push_back(row);
	}

	void buildRows()
	{
		s_rows.clear();
		if (s_tab == GENONLINE_PANEL_COMMUNICATOR)
		{
			if (s_openConversation >= 0)
			{
				addRow(ROW_BACK, 0);
				for (size_t i = 0; i < s_conversationLines.size(); ++i)
				{
					addRow(ROW_LINE, (Int)i);
				}
				if (s_conversationLines.empty())
				{
					addRow(ROW_NOTE, 0, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelNoMessages", L"No messages yet"));
				}
			}
			else
			{
				addRow(ROW_SECTION, 0, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelMessages", L"Messages"));
				if (s_conversations.empty())
				{
					addRow(ROW_NOTE, 0, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelNoConversations", L"No conversations"));
				}
				for (size_t i = 0; i < s_conversations.size(); ++i)
				{
					addRow(ROW_CONVERSATION, (Int)i);
				}
				addRow(ROW_NOTE, 0, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelWhisperHint", L"/w name \x00B7 /r replies"));
			}
		}
		else if (s_tab == GENONLINE_PANEL_DIPLOMACY)
		{
			if (s_connectionValid)
			{
				addRow(ROW_DELAY, 0);
			}
			// A free for all without observers needs no headers, every other match lists its players under their team.
			Bool grouped = FALSE;
			for (const DiplomacyRow& player : s_diplomacyRows)
			{
				grouped = grouped || player.group != MAX_SLOTS;
			}
			for (size_t i = 0; i < s_diplomacyRows.size(); ++i)
			{
				if (grouped && (i == 0 || s_diplomacyRows[i].group != s_diplomacyRows[i - 1].group))
				{
					addRow(ROW_SECTION, 0, diplomacyGroupLabel(s_diplomacyRows[i]));
				}
				addRow(ROW_PLAYER, (Int)i);
			}
		}
		else
		{
#if RTS_ZEROHOUR
			// Generals has no retaliation logic, so it has no Game section.
			addRow(ROW_SECTION, 0, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelGame", L"Game"));
			addRow(ROW_SETTING, SETTING_RETALIATION);
#endif
			addRow(ROW_SECTION, 0, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelSound", L"Sound"));
			addRow(ROW_SETTING, SETTING_MUSIC);
			addRow(ROW_SETTING, SETTING_EFFECTS);
			addRow(ROW_SETTING, SETTING_VOICES);
			addRow(ROW_SECTION, 0, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelCamera", L"Camera"));
			addRow(ROW_SETTING, SETTING_SCROLL);
			addRow(ROW_SETTING, SETTING_HEIGHT);
			addRow(ROW_SETTING, SETTING_PITCH);
			addRow(ROW_SETTING, SETTING_ROTATION);
			addRow(ROW_BUTTONS, 0);
		}

		const std::unique_ptr<Bool[]> focusable = focusableRows();
		const Int count = (Int)s_rows.size();
		if (s_focusFirstRow)
		{
			s_focusFirstRow = FALSE;
			s_focusRow = GenOnlineInGamePanelStepFocus(focusable.get(), count, -1, 1);
		}
		else if (s_focusLastRow)
		{
			s_focusLastRow = FALSE;
			s_focusRow = GenOnlineInGamePanelStepFocus(focusable.get(), count, count, -1);
		}
		else if (s_focusRow >= count || (s_focusRow >= 0 && !focusable[s_focusRow]))
		{
			// A shorter list moves the focus to the nearest focusable row above.
			s_focusRow = GenOnlineInGamePanelStepFocus(focusable.get(), count, (std::min)(s_focusRow, count), -1);
		}
		if (s_focusRow >= 0)
		{
			Action actions[3];
			s_focusColumn = clampLowFirst(s_focusColumn, 0, (std::max)(0, rowActions(s_rows[s_focusRow], actions) - 1));
		}
	}

	// The panel ends above the control bar, so it never covers the radar or the command buttons.
	Int bottomLimit()
	{
		Int limit = TheDisplay->getHeight() - scaleY(BottomMargin);
		GameWindow* controlBar = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey("ControlBar.wnd:ControlBarParent"));
		if (controlBar != nullptr && !controlBar->winIsHidden())
		{
			Int x, y;
			controlBar->winGetScreenPosition(&x, &y);
			limit = (std::min)(limit, y - scaleY(BottomMargin));
		}
		return limit;
	}

	Int rowsHeight(Int first, Int last)
	{
		Int height = 0;
		for (Int i = first; i <= last; ++i)
		{
			height += scaleY(rowUnits(s_rows[i].kind));
		}
		return height;
	}

	// Sizes the panel to the rows of the open tab on every update, so a tab change or a drag never keeps the size of another tab.
	void layoutPanel(GameWindow* parent)
	{
		GameWindow* strip = findWindow("TabStrip");
		GameWindow* page = findWindow("Page");
		if (strip == nullptr || page == nullptr)
		{
			return;
		}
		const Int padX = scaleX(Pad);
		const Int padY = scaleY(Pad);
		const Int width = scaleX(PanelWidth);
		// The title bar and the tab strip lie on the frame of the panel, so their outlines are one line.
		const Int stripHeight = scaleY(TitleHeight) + scaleY(TabHeight);
		const Int minimumHeight = stripHeight + scaleY(MinimumPageHeight);
		const Int left = clampLowFirst(s_moved ? s_panelX : 0, 0, (Int)TheDisplay->getWidth() - width);
		const Int wantedTop = clampLowFirst(s_moved ? s_panelY : scaleY(PanelTop), 0, (Int)TheDisplay->getHeight() - minimumHeight);
		if (s_moved)
		{
			s_panelX = left;
			s_panelY = wantedTop;
		}

		const Int count = (Int)s_rows.size();
		Int total = 0;
		for (const Row& row : s_rows)
		{
			total += scaleY(rowUnits(row.kind));
		}
		// The panel only moves up for a tall tab for as long as that tab is open, the dragged position stays as it is.
		const Int footer = entryShown() ? scaleY(EntryHeight) + padY : 0;
		const Bool fixedPage = s_tab == GENONLINE_PANEL_COMMUNICATOR && s_openConversation >= 0;
		const Int content = fixedPage ? scaleY(CommunicatorPageHeight) : total;
		const GenOnlineInGamePanelPlacement placement = GenOnlineInGamePanelPlace(wantedTop, stripHeight + padY, content + footer, scaleY(MinimumPageHeight),
			bottomLimit(), (Int)TheDisplay->getHeight() - scaleY(BottomMargin));
		const Int top = placement.top;
		const Int pageTop = top + stripHeight;
		const Int maxPage = (std::max)(0, placement.pageHeight - footer);

		// The first row is the lowest one that still fills the page, and it moves to keep the focused row in view.
		Int lastFirst = count;
		for (Int fill = 0; lastFirst > 0 && fill + scaleY(rowUnits(s_rows[lastFirst - 1].kind)) <= maxPage; --lastFirst)
		{
			fill += scaleY(rowUnits(s_rows[lastFirst - 1].kind));
		}
		if (s_focusRow >= 0 && hasKeyboard())
		{
			s_firstRow = (std::min)(s_firstRow, s_focusRow);
			while (s_firstRow < s_focusRow && rowsHeight(s_firstRow, s_focusRow) > maxPage)
			{
				++s_firstRow;
			}
		}
		s_firstRow = clampLowFirst(s_firstRow, 0, (std::min)(lastFirst, (std::max)(0, count - 1)));

		const Int pageHeight = fixedPage ? maxPage : (std::min)(total, maxPage);
		parent->winSetPosition(left, top);
		parent->winSetSize(width, pageTop + pageHeight + footer + padY - top);
		strip->winSetPosition(0, 0);
		strip->winSetSize(width, stripHeight);
		page->winSetPosition(padX, pageTop - top);
		page->winSetSize(width - 2 * padX, pageHeight);
		if (s_entry != nullptr)
		{
			if (footer > 0)
			{
				s_entry->winSetPosition(padX, pageTop - top + pageHeight + padY);
				s_entry->winSetSize(width - 2 * padX, scaleY(EntryHeight));
			}
			else if (entryHasKeyboard())
			{
				TheWindowManager->winSetFocus(parent);
			}
			s_entry->winHide(footer == 0);
		}
	}

	void addHit(const PanelRect& rect, Int row, Action action)
	{
		Hit hit = { rect, row, action };
		s_hits.push_back(hit);
	}

	const Hit* hitAt(Int x, Int y)
	{
		for (const Hit& hit : s_hits)
		{
			if (hit.rect.contains(x, y))
			{
				return &hit;
			}
		}
		return nullptr;
	}

	void drawStrip(GameWindow* window, WinInstanceData*)
	{
		beginTextFrame();
		const PanelRect strip = windowRect(window);
		const MouseIO* mouse = TheMouse->getMouseStatus();
		GenOnlineInGamePanelTab tabs[3];
		const Int count = shownTabs(tabs);
		Int openIndex = 0;
		for (Int i = 0; i < count; ++i)
		{
			if (tabs[i] == s_tab)
			{
				openIndex = i;
			}
		}

		const Int tabHeight = scaleY(TabHeight);
		for (Int i = 0; i < count; ++i)
		{
			const PanelRect rect = tabRect(strip, i, count);
			const Bool open = i == openIndex;
			const Bool lit = !open && rect.contains(mouse->pos.x, mouse->pos.y);
			GenOnlineDrawKitStripTab(rect.left, rect.top, rect.right - rect.left, tabHeight, i == 0, open, i + 1 == openIndex, lit);
			if (open && s_focusRow < 0 && hasKeyboard())
			{
				TheWindowManager->winOpenRect(focusColor(), 1.0f, rect.left, rect.top, rect.right, rect.top + tabHeight);
			}

			// A tab shows its icon and its name, centred together, and the icon alone where the name does not fit.
			const Int icon = scaleY(TabIconSize);
			const UnicodeString label = tabLabel(tabs[i]);
			const Int gap = scaleX(3);
			const Int labelWidth = textWidth(FALSE, label);
			const Bool showLabel = icon + gap + labelWidth <= rect.right - rect.left - scaleX(4);
			const Int iconLeft = rect.left + (rect.right - rect.left - (showLabel ? icon + gap + labelWidth : icon)) / 2;
			GenOnlineDrawDockIcon(tabIcon(tabs[i]), lit || open, iconLeft, rect.top + (tabHeight - icon) / 2, icon);
			if (showLabel)
			{
				drawText(FALSE, label, iconLeft + icon + gap, rect.top, rect.top + tabHeight, rect.right, GenOnlineKitTextColor(lit || open));
			}
			if (tabs[i] == GENONLINE_PANEL_COMMUNICATOR)
			{
				GenOnlineSocialInterface* social = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
				const Int unread = social != nullptr ? social->GetNumUnreadConversations() : 0;
				if (unread > 0)
				{
					UnicodeString text;
					text.format(unread > 9 ? L"9+" : L"%d", unread);
					const Int badge = (std::max)(scaleY(8), textWidth(TRUE, text) + scaleX(2));
					const Int right = rect.right - scaleX(2);
					const Int top = rect.top + scaleY(2);
					TheWindowManager->winFillRect(GameMakeColor(255, 74, 74, 255), 1.0f, right - badge, top, right, top + scaleY(8));
					drawCentredText(TRUE, text, PanelRect{ right - badge, top, right, top + scaleY(8) }, GameMakeColor(255, 255, 255, 255));
				}
			}
		}

		const PanelRect title = titleRect(strip);
		const PanelRect close = closeRect(strip);
		TheWindowManager->winFillRect(GameMakeColor(47, 55, 168, 110), 1.0f, title.left, title.top, title.right, title.bottom);
		// The close button lights up under the mouse with the hover fill and edge of the kit tabs.
		const Bool closeLit = close.contains(mouse->pos.x, mouse->pos.y);
		if (closeLit)
		{
			TheWindowManager->winFillRect(GameMakeColor(43, 52, 184, 160), 1.0f, close.left, close.top, close.right, close.bottom);
			TheWindowManager->winOpenRect(GOUIColor(GOUICOLOR_LINE_HILITE, GameMakeColor(37, 52, 255, 255)), 1.0f, close.left, close.top, close.right, close.bottom);
		}
		drawCentredText(FALSE, UnicodeString(L"\x00D7"), close, closeLit ? GenOnlineKitTextColor(TRUE) : dimColor());
		const Int left = strip.left + scaleX(Inset);
		const Int limit = close.left;
		UnicodeString heading;
		if (s_tab == GENONLINE_PANEL_COMMUNICATOR)
		{
			heading.format(L"%ls \x00B7 %d %ls", tabLabel(s_tab).str(), s_friendsOnline,
				TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelOnline", L"online").str());
		}
		else
		{
			heading = tabLabel(s_tab);
		}
		drawText(FALSE, heading, left, title.top, title.bottom, limit, GenOnlineKitTextColor(FALSE));
	}

	PanelRect iconRect(Int right, Int top, Int bottom)
	{
		const Int icon = scaleY(IconSize);
		const Int iconTop = top + (bottom - top - icon) / 2;
		PanelRect rect = { right - icon, iconTop, right, iconTop + icon };
		return rect;
	}

	void drawMatchChat(const PanelRect& row, Int index, Bool lit)
	{
		addHit(row, index, ACTION_MATCH_CHAT);
		const Int target = s_rows[index].item;
		UnicodeString name;
		Color color;
		if (target == GENONLINE_MATCH_CHAT_ALL)
		{
			name = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatAll", L"All");
			color = GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255));
		}
		else if (target == GENONLINE_MATCH_CHAT_ALLIES)
		{
			name = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatAllies", L"Allies");
			color = okColor();
		}
		else
		{
			name = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatObservers", L"Observers");
			color = GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255));
		}
		drawText(FALSE, name, row.left + scaleX(Inset), row.top, row.bottom, row.right - scaleX(Inset), color);
	}

	const wchar_t* kindText(GenOnlineRealtime::ConversationKind kind)
	{
		switch (kind)
		{
		case GenOnlineRealtime::ConversationKind::Group:
			return L"group";
		case GenOnlineRealtime::ConversationKind::Clan:
			return L"clan";
		case GenOnlineRealtime::ConversationKind::Staff:
			return L"staff";
		default:
			return L"";
		}
	}

	// A conversation with a player of this match stays in the list greyed, so the player sees why it does not open.
	void drawConversation(const PanelRect& row, Int index, Bool lit)
	{
		const GenOnlineRealtime::ConversationEntry& entry = s_conversations[s_rows[index].item];
		addHit(row, index, ACTION_OPEN);
		const Int inset = scaleX(Inset);
		Int right = row.right - inset;
		UnicodeString side;
		Color sideColor = dimColor();
		if (entry.unread > 0 && !entry.blockedInMatch)
		{
			side.format(L"%d %ls", entry.unread, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelNew", L"new").str());
			sideColor = okColor();
		}
		else if (!entry.status.empty() && (entry.blockedInMatch || entry.kind == GenOnlineRealtime::ConversationKind::Dm))
		{
			side = UnicodeString(from_utf8(entry.status).c_str());
		}
		else
		{
			side = UnicodeString(kindText(entry.kind));
		}
		if (!side.isEmpty())
		{
			right -= drawText(TRUE, side, row.left, row.top, row.bottom, right, sideColor, TRUE) + inset;
		}
		const Color nameColor = entry.blockedInMatch ? dimColor() : (entry.kind == GenOnlineRealtime::ConversationKind::Dm && !entry.online ? dimColor() : GenOnlineKitTextColor(FALSE));
		drawText(FALSE, UnicodeString(from_utf8(entry.name).c_str()), row.left + inset, row.top, row.bottom, right, nameColor);
	}

	void drawBack(const PanelRect& row, Int index, Bool lit)
	{
		addHit(row, index, ACTION_BACK);
		UnicodeString name;
		std::string dot;
		UnicodeString status;
		GenOnlineGetConversationPeer(s_openConversation, name, dot, status);
		UnicodeString text;
		text.format(L"\x2039 %ls", name.str());
		drawText(FALSE, text, row.left + scaleX(Inset), row.top, row.bottom, row.right - scaleX(Inset), GenOnlineKitTextColor(FALSE));
	}

	void drawLine(const PanelRect& row, Int index)
	{
		const ConversationLine& line = s_conversationLines[s_rows[index].item];
		drawText(FALSE, line.text, row.left + scaleX(Inset), row.top, row.bottom, row.right - scaleX(Inset), line.notice ? warnColor() : GameMakeColor(255, 255, 255, 255));
	}

	void drawDelay(const PanelRect& row)
	{
		const Int inset = scaleX(Inset);
		UnicodeString text;
		text.format(L"%ls %d ms", TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelDelay", L"Delay").str(), s_connection.delayMs);
		const Int right = row.right - inset;
		const wchar_t* trend = s_connection.trend > 0 ? L"rising" : (s_connection.trend < 0 ? L"lowering" : L"steady");
		const Color trendColor = s_connection.trend > 0 ? warnColor() : (s_connection.trend < 0 ? okColor() : dimColor());
		const Int trendWidth = drawText(TRUE, UnicodeString(trend), row.left, row.top, row.bottom, right, trendColor, TRUE);
		drawText(TRUE, text, row.left + inset, row.top, row.bottom, right - trendWidth - inset, s_connection.stalled ? badColor() : GenOnlineKitTextColor(FALSE));
	}

	Int worstSeverity(const GenOnlineSlotConnection& connection)
	{
		Int worst = (std::max)(connection.lossSeverity, (std::max)(connection.lateSeverity, connection.stallSeverity));
		return connection.slowPc ? (std::max)(worst, (Int)ConnectionRating::SEVERITY_WARN) : worst;
	}

	// Draws the bars and the ping of a player at the right end of the first line and returns the left edge.
	Int drawConnection(const PanelRect& line, Int index, const DiplomacyRow& player, Int right, std::vector<std::pair<PanelRect, Int>>& indicators)
	{
		const Int gap = scaleX(2);
		if (!s_connectionValid || !s_connection.slots[player.slot].used)
		{
			return right;
		}
		const GenOnlineSlotConnection& connection = s_connection.slots[player.slot];
		UnicodeString text;
		text.format(L"%d", connection.pingMs);
		const Int textLeft = right - drawText(TRUE, text, line.left, line.top, line.bottom, right, severityColor(worstSeverity(connection)), TRUE);
		const Int bars = scaleY(IconSize);
		const PanelRect indicator = { textLeft - gap - bars, line.top + (line.bottom - line.top - bars) / 2, textLeft - gap, 0 };
		indicators.push_back(std::make_pair(indicator, connection.bars));
		const PanelRect details = { indicator.left, line.top, right, line.bottom };
		addHit(details, index, ACTION_DETAILS);
		return indicator.left - gap;
	}

	UnicodeString stateText(GenOnlinePlayerState state)
	{
		switch (state)
		{
		case GENONLINE_PLAYER_ALIVE:
			return TheGameText->fetch("GUI:PlayerAlive");
		case GENONLINE_PLAYER_DEFEATED:
			return TheGameText->fetch("GUI:PlayerDead");
		case GENONLINE_PLAYER_OBSERVER:
			return TheGameText->fetch("GUI:PlayerObserver");
		case GENONLINE_PLAYER_LEFT:
			return TheGameText->fetch("GUI:PlayerGone");
		default:
			return TheGameText->fetch("GUI:PlayerObserverGone");
		}
	}

	// The colours of the retail Diplomacy screen, where green only means alive.
	Color stateColor(GenOnlinePlayerState state)
	{
		switch (state)
		{
		case GENONLINE_PLAYER_ALIVE:
			return GameMakeColor(0, 255, 0, 255);
		case GENONLINE_PLAYER_DEFEATED:
			return GameMakeColor(255, 0, 0, 255);
		case GENONLINE_PLAYER_OBSERVER:
			return GameMakeColor(255, 255, 255, 255);
		case GENONLINE_PLAYER_LEFT:
			return GameMakeColor(196, 0, 0, 255);
		default:
			return GameMakeColor(196, 196, 196, 255);
		}
	}

	// Appends one part to the second line of a player and returns where the next part starts.
	Int drawPart(const UnicodeString& text, Int x, const PanelRect& line, Int limit, Color color)
	{
		if (text.isEmpty() || x >= limit)
		{
			return x;
		}
		UnicodeString part;
		part.format(L"%ls ", text.str());
		return x + drawText(FALSE, part, x, line.top, line.bottom, limit, color);
	}

	// The first line holds the colour, the side icon, the name in the player colour and the connection or the actions, the second
	// line the team, the side, the state of the retail Diplomacy screen and any connection problem.
	void drawPlayer(const PanelRect& row, Int index, Bool lit, Bool focused, const MouseIO* mouse, std::vector<std::pair<PanelRect, Int>>& indicators)
	{
		const DiplomacyRow& player = s_diplomacyRows[s_rows[index].item];
		const Int inset = scaleX(Inset);
		const PanelRect first = { row.left, row.top, row.right, row.top + scaleY(RowHeight) };
		const PanelRect second = { row.left, first.bottom - scaleY(1), row.right, row.bottom };
		const Int square = scaleY(8);
		const Int squareTop = first.top + (first.bottom - first.top - square) / 2;
		TheWindowManager->winFillRect(player.color, 1.0f, row.left + inset, squareTop, row.left + inset + square, squareTop + square);
		TheWindowManager->winOpenRect(GameMakeColor(0, 0, 0, 255), 1.0f, row.left + inset, squareTop, row.left + inset + square, squareTop + square);
		Int nameLeft = row.left + inset + square + scaleX(3);
		if (player.sideIcon != nullptr)
		{
			const Int icon = scaleY(IconSize);
			const PanelRect rect = { nameLeft, first.top + (first.bottom - first.top - icon) / 2, nameLeft + icon, first.top + (first.bottom - first.top - icon) / 2 + icon };
			TheDisplay->drawImage(player.sideIcon, rect.left, rect.top, rect.right, rect.bottom);
			addHit(rect, index, ACTION_SIDE);
			nameLeft = rect.right + scaleX(2);
		}

		// Under the mouse or the keyboard the row shows its actions, otherwise the connection and the actions that are on.
		Action actions[3];
		const Int count = rowActions(s_rows[index], actions);
		Int right = row.right - inset;
		const Bool showActions = lit && count > 0;
		if (!showActions)
		{
			right = drawConnection(first, index, player, right, indicators);
		}
		for (Int column = count - 1; column >= 0; --column)
		{
			const Action action = actions[column];
			const Bool on = (action == ACTION_MUTE && player.muted) || (action == ACTION_BLOCK && player.blocked);
			if (!showActions && !on)
			{
				continue;
			}
			const PanelRect rect = iconRect(right, first.top, first.bottom);
			addHit(rect, index, action);
			const char* image = action == ACTION_MUTE ? "GODockChatMute" : (action == ACTION_BLOCK ? "GODockBlock" : "GODockReport");
			GenOnlineDrawDockIcon(image, rect.contains(mouse->pos.x, mouse->pos.y), rect.left, rect.top, rect.right - rect.left, on);
			if (focused && column == s_focusColumn)
			{
				TheWindowManager->winOpenRect(focusColor(), 1.0f, rect.left - 1, rect.top - 1, rect.right + 1, rect.bottom + 1);
			}
			right = rect.left - scaleX(2);
		}
		drawText(FALSE, player.name, nameLeft, first.top, first.bottom, right, player.color);

		// The second line starts under the name, so the colour square and the side icon stand clear of the text.
		Int x = nameLeft;
		const Int limit = row.right - inset;
		// The team is the header above the row and a player still in the game needs no state, so the line shows only what stands out.
		x = drawPart(player.side, x, second, limit, GameMakeColor(255, 255, 255, 255));
		if (player.state != GENONLINE_PLAYER_ALIVE)
		{
			x = drawPart(stateText(player.state), x, second, limit, stateColor(player.state));
		}
		if (s_connectionValid && s_connection.slots[player.slot].used)
		{
			const GenOnlineSlotConnection& connection = s_connection.slots[player.slot];
			UnicodeString text;
			if (connection.slowPc)
			{
				x = drawPart(UnicodeString(L"slow PC"), x, second, limit, warnColor());
			}
			if (connection.lossPercent >= 0.5f)
			{
				text.format(L"loss %.0f%%", connection.lossPercent);
				x = drawPart(text, x, second, limit, severityColor(connection.lossSeverity));
			}
			if (connection.latePercent >= 0.5f)
			{
				text.format(L"late %.0f%%", connection.latePercent);
				x = drawPart(text, x, second, limit, severityColor(connection.lateSeverity));
			}
			if (connection.stalls > 0)
			{
				text.format(L"stalls %d", connection.stalls);
				x = drawPart(text, x, second, limit, severityColor(connection.stallSeverity));
			}
		}
		else if (player.local && s_connectionValid && s_connection.qualityValid && s_connection.qualityLevel > 0)
		{
			UnicodeString text;
			text.format(L"quality %d", s_connection.qualityLevel);
			drawPart(text, x, second, limit, warnColor());
		}
	}

	void drawSetting(const PanelRect& row, Int index, Bool lit, Bool focused, const MouseIO* mouse)
	{
		const Int setting = s_rows[index].item;
		const Int inset = scaleX(Inset);
		const Int right = row.right - inset;
		const UnicodeString value = settingValue(setting);
		Int labelLimit;
		if (setting == SETTING_RETALIATION)
		{
			// The switch is a kit button as wide as a value with its two steps, so the controls of all rows share their edges.
			addHit(row, index, ACTION_TOGGLE);
			const PanelRect box = { right - 2 * scaleX(StepWidth) - scaleX(ValueWidth), row.top + scaleY(1), right, row.bottom - scaleY(1) };
			GenOnlineDrawKitButton(box.left, box.top, box.right - box.left, box.bottom - box.top, lit);
			// On a lit row the state takes the text colour of a lit kit button, which reads on the highlight.
			drawCentredText(FALSE, value, box, lit ? GenOnlineKitTextColor(TRUE) : (TheGlobalData->m_clientRetaliationModeEnabled ? okColor() : dimColor()));
			labelLimit = box.left - inset;
		}
		else
		{
			const Int step = scaleX(StepWidth);
			const PanelRect up = { right - step, row.top, right, row.bottom };
			const PanelRect valueRect = { up.left - scaleX(ValueWidth), row.top, up.left, row.bottom };
			const PanelRect down = { valueRect.left - step, row.top, valueRect.left, row.bottom };
			addHit(down, index, ACTION_DOWN);
			addHit(up, index, ACTION_UP);
			// The steps light like kit buttons under the mouse, the keyboard focus shows on the row art.
			const Bool downLit = down.contains(mouse->pos.x, mouse->pos.y);
			const Bool upLit = up.contains(mouse->pos.x, mouse->pos.y);
			GenOnlineDrawKitButton(down.left, down.top + scaleY(1), down.right - down.left, down.bottom - down.top - scaleY(2), downLit);
			GenOnlineDrawKitButton(up.left, up.top + scaleY(1), up.right - up.left, up.bottom - up.top - scaleY(2), upLit);
			drawCentredText(FALSE, UnicodeString(L"-"), down, GenOnlineKitTextColor(downLit));
			drawCentredText(FALSE, UnicodeString(L"+"), up, GenOnlineKitTextColor(upLit));
			drawCentredText(FALSE, value, valueRect, focused ? GenOnlineKitTextColor(FALSE) : okColor());
			labelLimit = down.left - inset;
		}
		drawText(FALSE, settingLabel(setting), row.left + inset, row.top, row.bottom, labelLimit, GenOnlineKitTextColor(FALSE));
	}

	void drawButtons(const PanelRect& row, Int index, Bool focused, const MouseIO* mouse)
	{
		Action actions[3];
		const Int count = rowActions(s_rows[index], actions);
		const Int inset = scaleX(Inset);
		const Int gap = scaleX(4);
		const Int top = row.top + scaleY(4);
		const Int bottom = row.bottom - scaleY(2);
		const Int width = (row.right - row.left - 2 * inset - (count - 1) * gap) / (std::max)(1, count);
		Int left = row.left + inset;
		for (Int i = 0; i < count; ++i)
		{
			const UnicodeString text = actionText(actions[i]);
			const PanelRect rect = { left, top, left + width, bottom };
			addHit(rect, index, actions[i]);
			const Bool hovered = rect.contains(mouse->pos.x, mouse->pos.y);
			GenOnlineDrawKitButton(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top, hovered || (focused && i == s_focusColumn));
			drawCentredText(FALSE, text, rect, GenOnlineKitTextColor(hovered));
			left = rect.right + gap;
		}
	}

	void perform(Int index, Action action);

	void drawPage(GameWindow* window, WinInstanceData*)
	{
		beginTextFrame();
		s_hits.clear();
		const PanelRect page = windowRect(window);
		const MouseIO* mouse = TheMouse->getMouseStatus();
		const Bool keyboard = hasKeyboard();
		std::vector<std::pair<PanelRect, Int>> indicators;
		Int top = page.top;
		for (Int index = s_firstRow; index < (Int)s_rows.size(); ++index)
		{
			const Row& row = s_rows[index];
			const PanelRect rect = { page.left, top, page.right, top + scaleY(rowUnits(row.kind)) };
			if (rect.bottom > page.bottom)
			{
				break;
			}
			top = rect.bottom;
			const Bool focused = keyboard && index == s_focusRow;
			const Bool hovered = rect.contains(mouse->pos.x, mouse->pos.y) && isFocusable(row);
			if ((focused || hovered) && row.kind != ROW_BUTTONS)
			{
				GenOnlineDrawKitRow(rect.left, rect.top, rect.right, rect.bottom, focused);
			}
			switch (row.kind)
			{
			case ROW_SECTION:
				drawText(FALSE, row.text, rect.left + scaleX(Inset), rect.top + scaleY(6), rect.bottom - 1, rect.right, dimColor());
				TheWindowManager->winFillRect(lineColor(), 1.0f, rect.left + scaleX(Inset), rect.bottom - 1, rect.right - scaleX(Inset), rect.bottom);
				break;
			case ROW_NOTE:
				drawText(FALSE, row.text, rect.left + scaleX(Inset), rect.top, rect.bottom, rect.right - scaleX(Inset), dimColor());
				break;
			case ROW_DELAY:
				drawDelay(rect);
				break;
			case ROW_MATCH_CHAT:
				drawMatchChat(rect, index, focused || hovered);
				break;
			case ROW_CONVERSATION:
				drawConversation(rect, index, focused || hovered);
				break;
			case ROW_BACK:
				drawBack(rect, index, focused || hovered);
				break;
			case ROW_LINE:
				drawLine(rect, index);
				break;
			case ROW_PLAYER:
				drawPlayer(rect, index, focused || hovered, focused, mouse, indicators);
				break;
			case ROW_SETTING:
				drawSetting(rect, index, focused || hovered, focused, mouse);
				break;
			case ROW_BUTTONS:
				drawButtons(rect, index, focused, mouse);
				break;
			}
		}

		// A held step repeats after 400 ms, every 70 ms, until the button comes up or the mouse leaves the step.
		if (s_holdAction != ACTION_NONE)
		{
			const Hit* held = hitAt(mouse->pos.x, mouse->pos.y);
			const UnsignedInt now = timeGetTime();
			if (held == nullptr || held->row != s_holdRow || held->action != s_holdAction)
			{
				s_holdAction = ACTION_NONE;
			}
			else if (now - s_holdStart >= 400 && now - s_holdLast >= 70)
			{
				s_holdLast = now;
				s_holdRepeated = TRUE;
				perform(s_holdRow, s_holdAction);
			}
		}

		// The indicators draw in one batch after the text, a text draw must not sit inside a batch.
		if (!indicators.empty())
		{
			ScopedDisplayBatch batch;
			for (const auto& indicator : indicators)
			{
				ConnectionRating::DrawIndicator(indicator.first.left, indicator.first.top, scaleY(IconSize), indicator.second);
			}
		}

		// A thin bar at the right edge shows where the page sits in a list that scrolls.
		Int total = 0;
		Int before = 0;
		for (Int index = 0; index < (Int)s_rows.size(); ++index)
		{
			const Int height = scaleY(rowUnits(s_rows[index].kind));
			total += height;
			before += index < s_firstRow ? height : 0;
		}
		const Int pageHeight = page.bottom - page.top;
		if (total > pageHeight && total > 0)
		{
			const Int barTop = page.top + pageHeight * before / total;
			const Int barBottom = barTop + (std::max)(scaleY(4), pageHeight * pageHeight / total);
			// The scroll bar is a thumb on a darker track, wide enough to see.
			const Int barWidth = (std::max)(3, scaleX(2));
			TheWindowManager->winFillRect(GameMakeColor(0, 0, 0, 120), 1.0f, page.right - barWidth, page.top, page.right, page.bottom);
			TheWindowManager->winFillRect(dimColor(), 1.0f, page.right - barWidth, barTop, page.right, (std::min)(barBottom, page.bottom));
		}
	}

	// The user camera calls respect a locked or scripted camera, and the action count is restored because the game moves the camera.
	void applyView(const GenOnlineClientOptions::CameraDefaultView& view)
	{
		const UnsignedInt actions = TheTacticalView->getUserActionCount();
		TheTacticalView->userSetAngle(DEG_TO_RADF(view.angle));
		TheTacticalView->userSetPitch(DEG_TO_RADF(view.pitch));
		TheTacticalView->userZoom(view.height * heightScale() - TheTacticalView->getHeightAboveGround());
		TheTacticalView->restoreUserActionCount(actions);
	}

	AsciiString numberText(Int value)
	{
		AsciiString text;
		text.format("%d", value);
		return text;
	}

	void setScrollSpeed(Int speed)
	{
		speed = clampLowFirst(speed, ScrollMin, ScrollMax);
		TheWritableGlobalData->m_keyboardScrollFactor = speed / 100.0f;
		OptionPreferences pref;
		pref["ScrollFactor"] = numberText(speed);
		pref.write();
	}

	void setMusicVolume(Int volume)
	{
		s_musicVolume = clampLowFirst(volume, 0, 100);
		TheAudio->setVolume(s_musicVolume / 100.0f, (AudioAffect)(AudioAffect_Music | AudioAffect_SystemSetting));
		OptionPreferences pref;
		pref["MusicVolume"] = numberText(s_musicVolume);
		pref.write();
	}

	void setVoicesVolume(Int volume)
	{
		s_voicesVolume = clampLowFirst(volume, 0, 100);
		TheAudio->setVolume(s_voicesVolume / 100.0f, (AudioAffect)(AudioAffect_Speech | AudioAffect_SystemSetting));
		OptionPreferences pref;
		pref["VoiceVolume"] = numberText(s_voicesVolume);
		pref.write();
	}

	// Both the 2D and the 3D effects share one value, and the relative setting of the audio data lowers one of them, as the Options menu does.
	void setEffectsVolume(Int volume)
	{
		s_effectsVolume = clampLowFirst(volume, 0, 100);
		Real sound2DVolume = s_effectsVolume / 100.0f;
		Real sound3DVolume = s_effectsVolume / 100.0f;
		Real relative2DVolume = TheAudio->getAudioSettings()->m_relative2DVolume;
		relative2DVolume = (std::min)(1.0f, (std::max)(-1.0f, relative2DVolume));
		if (relative2DVolume < 0.0f)
		{
			sound2DVolume *= 1.0f + relative2DVolume;
		}
		else
		{
			sound3DVolume *= 1.0f - relative2DVolume;
		}
		TheAudio->setVolume(sound2DVolume, (AudioAffect)(AudioAffect_Sound | AudioAffect_SystemSetting));
		TheAudio->setVolume(sound3DVolume, (AudioAffect)(AudioAffect_Sound3D | AudioAffect_SystemSetting));
		OptionPreferences pref;
		pref["SFXVolume"] = numberText(REAL_TO_INT(sound2DVolume * 100.0f));
		pref["SFX3DVolume"] = numberText(REAL_TO_INT(sound3DVolume * 100.0f));
		pref.write();
	}

	void setRetaliation(Bool enabled)
	{
		TheWritableGlobalData->m_clientRetaliationModeEnabled = enabled;
		OptionPreferences pref;
		pref["Retaliation"] = enabled ? "yes" : "no";
		pref.write();
	}

	void loadVolumes()
	{
		OptionPreferences pref;
		s_musicVolume = REAL_TO_INT(pref.getMusicVolume());
		s_effectsVolume = REAL_TO_INT((std::max)(pref.getSoundVolume(), pref.get3DSoundVolume()));
		s_voicesVolume = REAL_TO_INT(pref.getSpeechVolume());
	}

	void adjustSetting(Int setting, Int direction)
	{
		View* view = TheTacticalView;
		switch (setting)
		{
		case SETTING_HEIGHT:
		{
			const Real shown = view->getHeightAboveGround() / heightScale();
			view->userZoom((GenOnlineCameraHeightStep(shown, direction) - shown) * heightScale());
			break;
		}
		case SETTING_PITCH:
			view->userSetPitch(view->getPitch() + DEG_TO_RADF(direction * PitchStepDegrees));
			break;
		case SETTING_ROTATION:
			view->userSetAngle(view->getAngle() + DEG_TO_RADF(direction * RotationStepDegrees));
			break;
		case SETTING_SCROLL:
			setScrollSpeed(REAL_TO_INT(TheGlobalData->m_keyboardScrollFactor * 100.0f + 0.5f) + direction * ScrollStep);
			break;
		case SETTING_MUSIC:
			setMusicVolume(s_musicVolume + direction * VolumeStep);
			break;
		case SETTING_EFFECTS:
			setEffectsVolume(s_effectsVolume + direction * VolumeStep);
			break;
		case SETTING_VOICES:
			setVoicesVolume(s_voicesVolume + direction * VolumeStep);
			break;
		default:
			setRetaliation(!TheGlobalData->m_clientRetaliationModeEnabled);
			break;
		}
	}

	void setInterfaceHidden(Bool hide)
	{
		if (hide == s_interfaceHidden)
		{
			return;
		}
		s_interfaceHidden = hide;
		GameWindow* controlBar = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey("ControlBar.wnd:ControlBarParent"));
		GameWindow* parent = panelParent();
		if (hide)
		{
			s_controlBarWasShown = controlBar != nullptr && !controlBar->winIsHidden();
			s_menuWasShown = isPanelShown();
			if (s_controlBarWasShown)
			{
				HideControlBar(TRUE);
			}
			if (parent != nullptr)
			{
				GenOnlineCloseMatchReportMenu();
				releaseKeyboard();
				parent->winHide(TRUE);
			}
		}
		else
		{
			if (s_controlBarWasShown)
			{
				ShowControlBar(TRUE);
			}
			if (parent != nullptr && s_menuWasShown)
			{
				parent->winHide(FALSE);
			}
		}
	}

	void openConversation(int64_t key)
	{
		s_openConversation = key;
		s_conversationLines.clear();
		s_shownLines = 0;
		s_firstShownKey = 0;
		s_conversationScrolled = FALSE;
		s_firstRow = 0;
		s_focusColumn = 0;
		s_focusLastRow = TRUE;
		s_dirty = TRUE;
		if (s_entry != nullptr && isPanelShown())
		{
			TheWindowManager->winSetFocus(s_entry);
		}
	}

	void closeConversation()
	{
		if (s_entry != nullptr)
		{
			GadgetTextEntrySetText(s_entry, UnicodeString::TheEmptyString);
			if (entryHasKeyboard())
			{
				TheWindowManager->winSetFocus(panelParent());
			}
		}
		s_openConversation = -1;
		s_conversationLines.clear();
		s_shownLines = 0;
		s_firstShownKey = 0;
		s_conversationScrolled = FALSE;
		s_firstRow = 0;
		s_focusColumn = 0;
		s_focusFirstRow = TRUE;
		s_dirty = TRUE;
	}

	void selectTab(GenOnlineInGamePanelTab tab)
	{
		if (tab == s_tab)
		{
			return;
		}
		GenOnlineCloseMatchReportMenu();
		s_tab = tab;
		s_firstRow = 0;
		s_focusColumn = 0;
		s_dirty = TRUE;
	}

	void closePanel()
	{
		GenOnlineCloseMatchReportMenu();
		releaseKeyboard();
		if (GameWindow* parent = panelParent())
		{
			parent->winHide(TRUE);
		}
	}

	void openReportMenu(Int index, const DiplomacyRow& player)
	{
		// The menu opens under the icon that was drawn, or under the row for a row scrolled out of view.
		Int x = 0;
		Int y = 0;
		for (const Hit& hit : s_hits)
		{
			if (hit.row == index)
			{
				x = hit.rect.left;
				y = hit.rect.bottom;
				if (hit.action == ACTION_REPORT)
				{
					break;
				}
			}
		}
		GenOnlineOpenMatchReportMenu(player.slot, player.name, x, y);
	}

	void perform(Int index, Action action)
	{
		if (index < 0 || index >= (Int)s_rows.size())
		{
			return;
		}
		const Row& row = s_rows[index];
		switch (action)
		{
		case ACTION_MATCH_CHAT:
			// Observers write to the observers through the chat to everyone, as the game does.
			GenOnlineMatchChatOpen(row.item == GENONLINE_MATCH_CHAT_ALLIES ? INGAME_CHAT_ALLIES : INGAME_CHAT_EVERYONE);
			return;
		case ACTION_OPEN:
			if (row.item < (Int)s_conversations.size())
			{
				const GenOnlineRealtime::ConversationEntry& entry = s_conversations[row.item];
				if (entry.blockedInMatch)
				{
					TheInGameUI->messageNoFormat(blockedText(entry.key));
				}
				else
				{
					openConversation(entry.key);
				}
			}
			return;
		case ACTION_BACK:
			closeConversation();
			return;
		default:
			break;
		}
		if (row.kind == ROW_PLAYER)
		{
			if (row.item >= (Int)s_diplomacyRows.size())
			{
				return;
			}
			const DiplomacyRow& player = s_diplomacyRows[row.item];
			if (action == ACTION_MUTE && TheGameInfo != nullptr && TheGameInfo->getSlot(player.slot) != nullptr)
			{
				TheGameInfo->getSlot(player.slot)->mute(!player.muted);
			}
			else if (action == ACTION_BLOCK)
			{
				ToggleMatchSlotBlock(player.slot);
			}
			else if (action == ACTION_REPORT)
			{
				openReportMenu(index, player);
			}
			s_dirty = TRUE;
			return;
		}
		switch (action)
		{
		case ACTION_DOWN:
		case ACTION_UP:
		case ACTION_TOGGLE:
			adjustSetting(row.item, action == ACTION_DOWN ? -1 : 1);
			break;
		case ACTION_SAVE_DEFAULT:
		{
			View* view = TheTacticalView;
			GenOnlineServicesManager::Settings.Camera_SetDefaultView(view->getHeightAboveGround() / heightScale(), RAD_TO_DEGF(view->getPitch()),
				normalizedDegrees(view->getAngle()));
			// shortcut: a repeat within five seconds counts as still shown, read the real message delay if InGameUI gets an accessor for it.
			static UnsignedInt s_confirmedFrame = ~0u;
			const UnsignedInt frame = TheGameLogic->getFrame();
			if (frame >= s_confirmedFrame && frame - s_confirmedFrame < 5 * LOGICFRAMES_PER_SECOND)
			{
				break;
			}
			s_confirmedFrame = frame;
			TheInGameUI->messageNoFormat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOCameraSaved", L"The camera view is the default for new matches"));
			break;
		}
		case ACTION_RESET:
			if (!GenOnlineInGamePanelApplyDefaultView())
			{
				TheTacticalView->userSetAngleToDefault();
				TheTacticalView->userSetPitchToDefault();
				TheTacticalView->userSetZoomToDefault();
			}
			break;
		default:
			break;
		}
	}

	void cycleTab(Int direction)
	{
		GenOnlineInGamePanelTab tabs[3];
		const Int count = shownTabs(tabs);
		Int index = 0;
		for (Int i = 0; i < count; ++i)
		{
			if (tabs[i] == s_tab)
			{
				index = i;
			}
		}
		selectTab(tabs[(index + direction + count) % count]);
	}

	void moveFocus(Int step)
	{
		const std::unique_ptr<Bool[]> focusable = focusableRows();
		const Int next = GenOnlineInGamePanelStepFocus(focusable.get(), (Int)s_rows.size(), s_focusRow, step);
		if (next != s_focusRow)
		{
			s_focusRow = next;
			s_focusColumn = 0;
		}
	}

	// Left and Right switch tabs on the tab strip, change a value, or step through the actions of a row.
	void moveSideways(Int direction)
	{
		// In the communicator Right opens the focused conversation and Left goes back to the list.
		if (s_tab == GENONLINE_PANEL_COMMUNICATOR && direction < 0 && s_openConversation >= 0)
		{
			closeConversation();
			return;
		}
		if (s_tab == GENONLINE_PANEL_COMMUNICATOR && direction > 0 && s_focusRow >= 0 && s_rows[s_focusRow].kind == ROW_CONVERSATION)
		{
			perform(s_focusRow, ACTION_OPEN);
			return;
		}
		if (s_focusRow < 0)
		{
			cycleTab(direction);
			return;
		}
		const Row& row = s_rows[s_focusRow];
		if (row.kind == ROW_SETTING)
		{
			adjustSetting(row.item, direction);
			return;
		}
		Action actions[3];
		const Int count = rowActions(row, actions);
		s_focusColumn = clampLowFirst(s_focusColumn + direction, 0, (std::max)(0, count - 1));
	}

	void activateFocus()
	{
		// Enter in an open conversation goes to the field, apart from on the back row.
		if (entryShown() && (s_focusRow < 0 || s_rows[s_focusRow].kind != ROW_BACK))
		{
			TheWindowManager->winSetFocus(s_entry);
			return;
		}
		if (s_focusRow < 0)
		{
			moveFocus(1);
			return;
		}
		Action actions[3];
		const Int count = rowActions(s_rows[s_focusRow], actions);
		if (count > 0)
		{
			perform(s_focusRow, actions[clampLowFirst(s_focusColumn, 0, count - 1)]);
		}
	}

	// The keys of the panel commands close the panel or switch its tab, so they go on to the game.
	Bool isPanelKey(UnsignedByte key, UnsignedInt state)
	{
		Int modState = NONE;
		modState |= BitIsSet(state, KEY_STATE_CONTROL) ? CTRL : NONE;
		modState |= BitIsSet(state, KEY_STATE_ALT) ? ALT : NONE;
		modState |= BitIsSet(state, KEY_STATE_SHIFT) ? SHIFT : NONE;
		for (const MetaMapRec* map = TheMetaMap != nullptr ? TheMetaMap->getFirstMetaMapRec() : nullptr; map != nullptr; map = map->m_next)
		{
			const Bool panelCommand = map->m_meta == GameMessage::MSG_META_DIPLOMACY || map->m_meta == GameMessage::MSG_META_TOGGLE_QUICK_OPTIONS
				|| map->m_meta == GameMessage::MSG_META_TOGGLE_COMMUNICATOR || map->m_meta == GameMessage::MSG_META_ALT_TOGGLE_COMMUNICATOR;
			if (panelCommand && map->m_key == key && map->m_modState == modState)
			{
				return TRUE;
			}
		}
		return FALSE;
	}

	// While the panel is open it keeps every key apart from the keys of the panel commands, in both their down and up events. Enter
	// and Escape act on the key release, so their release never reaches the chat line or the game after the panel hands over the keyboard.
	Bool handleKey(UnsignedByte key, UnsignedInt state)
	{
		const Bool down = BitIsSet(state, KEY_STATE_DOWN);
		static UnsignedByte s_pressedKey = KEY_NONE;
		const Bool released = GenOnlineInGamePanelReleaseActs(s_pressedKey, key, down);
		switch (key)
		{
		case KEY_UP:
		case KEY_DOWN:
			if (down)
			{
				moveFocus(key == KEY_DOWN ? 1 : -1);
			}
			return TRUE;
		case KEY_LEFT:
		case KEY_RIGHT:
			if (down)
			{
				moveSideways(key == KEY_RIGHT ? 1 : -1);
			}
			return TRUE;
		case KEY_MINUS:
		case KEY_KPMINUS:
		case KEY_EQUAL:
		case KEY_KPPLUS:
			if (down && s_focusRow >= 0 && s_rows[s_focusRow].kind == ROW_SETTING)
			{
				adjustSetting(s_rows[s_focusRow].item, key == KEY_MINUS || key == KEY_KPMINUS ? -1 : 1);
			}
			return TRUE;
		case KEY_ENTER:
		case KEY_KPENTER:
		case KEY_SPACE:
			if (released)
			{
				GenOnlinePlayKitClick();
				activateFocus();
			}
			return TRUE;
		case KEY_ESC:
			// Escape leaves an open conversation before it closes the panel.
			if (released && s_tab == GENONLINE_PANEL_COMMUNICATOR && s_openConversation >= 0)
			{
				closeConversation();
			}
			else if (released)
			{
				closePanel();
			}
			return TRUE;
		case KEY_LCTRL:
		case KEY_RCTRL:
		case KEY_LALT:
		case KEY_RALT:
		case KEY_LSHIFT:
		case KEY_RSHIFT:
			// the game keeps the modes of the modifier keys, so it sees their presses and releases while the panel is open
			return FALSE;
		default:
			return !isPanelKey(key, state);
		}
	}

	WindowMsgHandledType panelInput(GameWindow* window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		if (msg == GWM_CHAR)
		{
			return handleKey((UnsignedByte)mData1, (UnsignedInt)mData2) ? MSG_HANDLED : MSG_IGNORED;
		}
		if (msg == GWM_LEFT_DOWN)
		{
			TheWindowManager->winSetFocus(panelParent());
		}
		return GameWinBlockInput(window, msg, mData1, mData2);
	}

	WindowMsgHandledType stripInput(GameWindow* window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		if (msg == GWM_CHAR)
		{
			return MSG_IGNORED;
		}
		const PanelRect strip = windowRect(window);
		const MouseIO* mouse = TheMouse->getMouseStatus();
		GameWindow* parent = panelParent();
		// A panel that closed during a drag lost the mouse without a release, so that drag is over.
		if (s_dragging && TheWindowManager->winGetCapture() != window)
		{
			s_dragging = FALSE;
		}
		if (msg == GWM_LEFT_DRAG && s_dragging && parent != nullptr)
		{
			s_moved = TRUE;
			s_panelX = mouse->pos.x - s_dragOffsetX;
			s_panelY = mouse->pos.y - s_dragOffsetY;
			layoutPanel(parent);
			return MSG_HANDLED;
		}
		if (msg == GWM_LEFT_UP && s_dragging)
		{
			s_dragging = FALSE;
			TheWindowManager->winRelease(window);
			return MSG_HANDLED;
		}
		if (msg == GWM_LEFT_DOWN && parent != nullptr && titleRect(strip).contains(mouse->pos.x, mouse->pos.y)
			&& !closeRect(strip).contains(mouse->pos.x, mouse->pos.y))
		{
			TheWindowManager->winSetFocus(parent);
			Int x, y;
			parent->winGetScreenPosition(&x, &y);
			s_dragOffsetX = mouse->pos.x - x;
			s_dragOffsetY = mouse->pos.y - y;
			s_dragging = TRUE;
			TheWindowManager->winCapture(window);
			return MSG_HANDLED;
		}
		if (msg == GWM_LEFT_UP && closeRect(strip).contains(mouse->pos.x, mouse->pos.y))
		{
			GenOnlinePlayKitClick();
			closePanel();
			return MSG_HANDLED;
		}
		if (msg == GWM_LEFT_DOWN || msg == GWM_LEFT_UP)
		{
			TheWindowManager->winSetFocus(parent);
			GenOnlineInGamePanelTab tabs[3];
			const Int count = shownTabs(tabs);
			for (Int i = 0; i < count; ++i)
			{
				if (tabRect(strip, i, count).contains(mouse->pos.x, mouse->pos.y))
				{
					if (msg == GWM_LEFT_DOWN)
					{
						GenOnlinePlayKitClick();
					}
					else
					{
						selectTab(tabs[i]);
						s_focusRow = -1;
					}
					break;
				}
			}
		}
		return GameWinBlockInput(window, msg, mData1, mData2);
	}

	WindowMsgHandledType pageInput(GameWindow* window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		const MouseIO* mouse = TheMouse->getMouseStatus();
		switch (msg)
		{
		case GWM_CHAR:
			return MSG_IGNORED;
		case GWM_LEFT_DOWN:
		{
			TheWindowManager->winSetFocus(panelParent());
			const Hit* hit = hitAt(mouse->pos.x, mouse->pos.y);
			if (hit != nullptr && hit->action != ACTION_DETAILS && hit->action != ACTION_SIDE)
			{
				GenOnlinePlayKitClick();
			}
			s_holdAction = ACTION_NONE;
			s_holdRepeated = FALSE;
			if (hit != nullptr && (hit->action == ACTION_UP || hit->action == ACTION_DOWN))
			{
				s_holdAction = hit->action;
				s_holdRow = hit->row;
				s_holdStart = timeGetTime();
				s_holdLast = s_holdStart;
			}
			return MSG_HANDLED;
		}
		case GWM_LEFT_UP:
		{
			const Hit* hit = hitAt(mouse->pos.x, mouse->pos.y);
			// A step that already repeated while it was held does not step once more on release.
			const Bool repeated = s_holdRepeated;
			s_holdAction = ACTION_NONE;
			s_holdRepeated = FALSE;
			if (hit == nullptr || hit->action == ACTION_DETAILS || hit->action == ACTION_SIDE || repeated)
			{
				return GameWinBlockInput(window, msg, mData1, mData2);
			}
			// A click moves the keyboard focus to the clicked control, so the keys go on from there.
			const Hit clicked = *hit;
			Action actions[3];
			const Int count = rowActions(s_rows[clicked.row], actions);
			s_focusRow = clicked.row;
			s_focusColumn = 0;
			for (Int i = 0; i < count; ++i)
			{
				if (actions[i] == clicked.action)
				{
					s_focusColumn = i;
				}
			}
			perform(clicked.row, clicked.action);
			return GameWinBlockInput(window, msg, mData1, mData2);
		}
		case GWM_WHEEL_UP:
			s_firstRow = (std::max)(0, s_firstRow - 1);
			s_conversationScrolled = s_conversationScrolled || s_openConversation >= 0;
			return MSG_HANDLED;
		case GWM_WHEEL_DOWN:
			// layoutPanel clamps the first row to the end of the list.
			++s_firstRow;
			return MSG_HANDLED;
		}
		return GameWinBlockInput(window, msg, mData1, mData2);
	}

	void stripTooltip(GameWindow* window, WinInstanceData*, UnsignedInt)
	{
		const PanelRect strip = windowRect(window);
		const MouseIO* mouse = TheMouse->getMouseStatus();
		if (closeRect(strip).contains(mouse->pos.x, mouse->pos.y))
		{
			TheMouse->setCursorTooltip(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelCloseTip", L"Close (Esc)"), -1, nullptr);
			return;
		}
		GenOnlineInGamePanelTab tabs[3];
		const Int count = shownTabs(tabs);
		for (Int i = 0; i < count; ++i)
		{
			if (tabRect(strip, i, count).contains(mouse->pos.x, mouse->pos.y))
			{
				TheMouse->setCursorTooltip(tabTooltip(tabs[i]), -1, nullptr);
				return;
			}
		}
	}

	UnicodeString connectionDetails(const DiplomacyRow& player)
	{
		UnicodeString text;
		if (!s_connection.slots[player.slot].used)
		{
			text.format(L"Quality level %d", s_connection.qualityLevel);
			return text;
		}
		const GenOnlineSlotConnection& connection = s_connection.slots[player.slot];
		text.format(L"%d ms", connection.pingMs);
		UnicodeString part;
		if (connection.lossPercent >= 0.5f)
		{
			part.format(L" \x00B7 loss %.0f%%", connection.lossPercent);
			text.concat(part);
		}
		if (connection.latePercent >= 0.5f)
		{
			part.format(L" \x00B7 late %.0f%%", connection.latePercent);
			text.concat(part);
		}
		if (connection.stalls > 0)
		{
			part.format(L" \x00B7 stalls %d", connection.stalls);
			text.concat(part);
		}
		if (connection.slowPc)
		{
			text.concat(L" \x00B7 slow PC");
		}
		return text;
	}

	void pageTooltip(GameWindow*, WinInstanceData*, UnsignedInt)
	{
		const MouseIO* mouse = TheMouse->getMouseStatus();
		const Hit* hit = hitAt(mouse->pos.x, mouse->pos.y);
		if (hit != nullptr && hit->action == ACTION_BACK)
		{
			TheMouse->setCursorTooltip(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelBackTip", L"Back (Esc)"), -1, nullptr);
			return;
		}
		if (hit != nullptr && hit->action == ACTION_SAVE_DEFAULT)
		{
			TheMouse->setCursorTooltip(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelSaveTip", L"Save the current view as the default for new matches"), -1, nullptr);
			return;
		}
		if (hit == nullptr || hit->row >= (Int)s_rows.size() || s_rows[hit->row].kind != ROW_PLAYER
			|| s_rows[hit->row].item >= (Int)s_diplomacyRows.size())
		{
			return;
		}
		const DiplomacyRow& player = s_diplomacyRows[s_rows[hit->row].item];
		UnicodeString text;
		switch (hit->action)
		{
		case ACTION_MUTE:
			text = player.muted ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelUnmuteChat", L"Unmute chat") : TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelMuteChat", L"Mute chat");
			break;
		case ACTION_BLOCK:
			text = player.blocked ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOUnblock", L"Unblock") : TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOBlock", L"Block");
			break;
		case ACTION_REPORT:
			text = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOReportPlayer", L"Report");
			break;
		case ACTION_DETAILS:
			text = connectionDetails(player);
			break;
		case ACTION_SIDE:
			text = player.side;
			break;
		default:
			return;
		}
		TheMouse->setCursorTooltip(text, -1, nullptr);
	}

	// The next match shows or hides the control bar itself, so only the flags reset here.
	void resetMatchState()
	{
		s_interfaceHidden = FALSE;
		s_controlBarWasShown = FALSE;
		s_menuWasShown = FALSE;
		s_defaultApplied = FALSE;
		s_tab = GENONLINE_PANEL_QUICK_OPTIONS;
		s_firstRow = 0;
		s_focusRow = -1;
		s_focusColumn = 0;
		s_focusFirstRow = FALSE;
		s_focusLastRow = FALSE;
		s_openConversation = -1;
		s_conversationLines.clear();
		s_shownLines = 0;
		s_firstShownKey = 0;
		s_conversationScrolled = FALSE;
		s_conversations.clear();
		s_dragging = FALSE;
		s_dirty = TRUE;
		s_rows.clear();
		s_diplomacyRows.clear();
		s_hits.clear();
		s_connectionValid = FALSE;
		GenOnlineCloseMatchReportMenu();
		if (GameWindow* parent = panelParent())
		{
			TheWindowManager->winDestroy(parent);
		}
		s_entry = nullptr;
		freeStrings();
	}

	void sendEntry()
	{
		UnicodeString text = GadgetTextEntryGetText(s_entry);
		text.trim();
		// A failed line stays in the field, the reason shows as a message line.
		if (text.isEmpty() || (s_openConversation >= 0 && GenOnlineWhisperSend(s_openConversation, text)))
		{
			GadgetTextEntrySetText(s_entry, UnicodeString::TheEmptyString);
		}
		s_dirty = TRUE;
	}

	WindowMsgHandledType panelSystem(GameWindow*, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		if (msg == GEM_EDIT_DONE && s_entry != nullptr && reinterpret_cast<GameWindow*>(mData1) == s_entry)
		{
			sendEntry();
			return MSG_HANDLED;
		}
		if (msg == GWM_INPUT_FOCUS)
		{
			if (mData1 == TRUE)
			{
				*(Bool*)mData2 = TRUE;
			}
			return MSG_HANDLED;
		}
		return MSG_IGNORED;
	}

	// The arrow keys move through the panel, so the field hands them to the panel.
	WindowMsgHandledType entryInput(GameWindow* window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
	{
		if (msg == GWM_CHAR && (mData1 == KEY_UP || mData1 == KEY_DOWN || mData1 == KEY_LEFT || mData1 == KEY_RIGHT))
		{
			if (BitIsSet(mData2, KEY_STATE_DOWN))
			{
				TheWindowManager->winSetFocus(panelParent());
				handleKey((UnsignedByte)mData1, (UnsignedInt)mData2);
			}
			return MSG_HANDLED;
		}
		return s_entryInput(window, msg, mData1, mData2);
	}

	void drawEntry(GameWindow* window, WinInstanceData* instData)
	{
		s_entryDraw(window, instData);
		if (!GadgetTextEntryGetText(window).isEmpty() || entryHasKeyboard())
		{
			return;
		}
		Int x, y, width, height;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&width, &height);
		UnicodeString name;
		GenOnlineWhisperPeerName(s_openConversation, name);
		UnicodeString hint;
		hint.format(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlinePanelMessageHint", L"Message %ls").str(), name.str());
		drawText(FALSE, hint, x + scaleX(Inset), y, y + height, x + width - scaleX(Inset), dimColor());
	}

	void createEntry(GameWindow* parent)
	{
		WinInstanceData instance;
		instance.init();
		instance.m_style = GWS_ENTRY_FIELD;
		EntryData entryData;
		memset(&entryData, 0, sizeof(entryData));
		entryData.maxTextLen = 100;
		GameFont* font = TheHeaderTemplateManager->getFontFromTemplate("GOLabelSmall");
		s_entry = TheWindowManager->gogoGadgetTextEntry(parent, WIN_STATUS_ENABLED | WIN_STATUS_IMAGE, 0, 0, scaleX(100), scaleY(EntryHeight), &instance, &entryData, font, FALSE);
		if (s_entry == nullptr)
		{
			return;
		}
		if (font != nullptr)
		{
			GadgetTextEntrySetFont(s_entry, font);
		}
		GenOnlineSetKitTextEntryArt(s_entry);
		s_entryDraw = s_entry->winGetDrawFunc();
		s_entry->winSetDrawFunc(drawEntry);
		s_entryInput = s_entry->winGetInputFunc();
		s_entry->winSetInputFunc(entryInput);
		const Color white = GameMakeColor(255, 255, 255, 255);
		const Color black = GameMakeColor(0, 0, 0, 255);
		s_entry->winSetEnabledTextColors(white, black);
		s_entry->winSetHiliteTextColors(white, black);
		s_entry->winSetDisabledTextColors(white, black);
		s_entry->winHide(TRUE);
	}

	GameWindow* ensurePanel()
	{
		GameWindow* parent = panelParent();
		if (parent != nullptr)
		{
			return parent;
		}
		parent = TheWindowManager->winCreateFromScript("Menus/GenOnlineInGamePanel.wnd");
		if (parent == nullptr)
		{
			return nullptr;
		}
		parent->winSetSystemFunc(panelSystem);
		parent->winSetInputFunc(panelInput);
		if (GameWindow* strip = findWindow("TabStrip"))
		{
			strip->winSetDrawFunc(drawStrip);
			strip->winSetInputFunc(stripInput);
			strip->winSetTooltipFunc(stripTooltip);
		}
		if (GameWindow* page = findWindow("Page"))
		{
			page->winSetDrawFunc(drawPage);
			page->winSetInputFunc(pageInput);
			page->winSetTooltipFunc(pageTooltip);
		}
		createEntry(parent);
		parent->winHide(TRUE);
		return parent;
	}

	void refreshRows()
	{
		if (dueForRefresh())
		{
			if (s_tab == GENONLINE_PANEL_COMMUNICATOR)
			{
				refreshConversations();
			}
			else if (s_tab == GENONLINE_PANEL_DIPLOMACY)
			{
				refreshDiplomacy();
			}
		}
		buildRows();
	}
}

void GenOnlineInGamePanelOpenConversation(int64_t key)
{
	if (!GenOnlineInGamePanelIsAvailable() || s_interfaceHidden)
	{
		return;
	}
	GameWindow* parent = ensurePanel();
	if (parent == nullptr)
	{
		return;
	}
	selectTab(GENONLINE_PANEL_COMMUNICATOR);
	openConversation(key);
	refreshRows();
	layoutPanel(parent);
	parent->winHide(FALSE);
	TheWindowManager->winSetFocus(entryShown() ? s_entry : parent);
}

Bool GenOnlineInGamePanelIsAvailable()
{
	return isInMatch() && (TheGameLogic->isInMultiplayerGame() || TheGameLogic->isInSkirmishGame() || TheGameLogic->isInReplayGame());
}

void GenOnlineInGamePanelToggle(GenOnlineInGamePanelTab tab)
{
	if (!isInMatch())
	{
		return;
	}
	if (s_interfaceHidden)
	{
		setInterfaceHidden(FALSE);
		return;
	}
	if (tab != GENONLINE_PANEL_QUICK_OPTIONS && !GenOnlineInGamePanelIsAvailable())
	{
		return;
	}

	GameWindow* parent = ensurePanel();
	if (parent == nullptr)
	{
		return;
	}
	const GenOnlineInGamePanelState current = { isPanelShown(), s_tab, hasKeyboard() };
	const GenOnlineInGamePanelState next = GenOnlineInGamePanelPressTab(current, tab);
	if (!next.open)
	{
		closePanel();
		return;
	}
	// Taking the keyboard back keeps the focused row, a newly opened panel or tab starts on its first row.
	// The player list starts on the tab strip, since a focused player row hides the connection of that player.
	if (!current.open || current.tab != next.tab)
	{
		s_focusFirstRow = next.tab != GENONLINE_PANEL_DIPLOMACY;
		if (next.tab == GENONLINE_PANEL_DIPLOMACY)
		{
			s_focusRow = -1;
		}
	}
	selectTab(next.tab);
	s_dirty = TRUE;
	loadVolumes();
	refreshRows();
	layoutPanel(parent);
	parent->winHide(FALSE);
	TheWindowManager->winSetFocus(parent);
}

void GenOnlineInGamePanelClaimKeyboard()
{
	GameWindow* parent = panelParent();
	if (!isInMatch() || parent == nullptr || parent->winIsHidden())
	{
		return;
	}
	GameWindow* focus = TheWindowManager->winGetFocus();
	GenOnlineKeyboardHolder holder = GENONLINE_KEYBOARD_OTHER_WINDOW;
	if (focus == nullptr)
	{
		holder = GENONLINE_KEYBOARD_NOBODY;
	}
	else if (focus == parent)
	{
		holder = GENONLINE_KEYBOARD_PANEL;
	}
	else if (BitIsSet(focus->winGetStyle(), GWS_ENTRY_FIELD))
	{
		holder = GENONLINE_KEYBOARD_TEXT_FIELD;
	}
	const Bool modalShown = TheInGameUI->isQuitMenuVisible() || (TheDisconnectMenu != nullptr && TheDisconnectMenu->isScreenVisible());
	if (GenOnlineInGamePanelTakesKeyboard(TRUE, holder, modalShown))
	{
		TheWindowManager->winSetFocus(parent);
	}
}

void GenOnlineInGamePanelUpdate()
{
	if (!isInMatch())
	{
		if (s_inMatch)
		{
			resetMatchState();
		}
		s_inMatch = FALSE;
		return;
	}

	// A restarted match starts again at frame 0 without leaving the interactive game.
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!s_inMatch || frame < s_lastFrame)
	{
		resetMatchState();
	}
	s_inMatch = TRUE;
	s_lastFrame = frame;

	if (!s_defaultApplied && frame > 0 && !TheTacticalView->isDoingScriptedCamera() && !TheTacticalView->isUserControlLocked())
	{
		s_defaultApplied = TRUE;
		const GenOnlineClientOptions::CameraDefaultView& saved = GenOnlineServicesManager::Settings.Camera_GetDefaultView();
		if (saved.saved)
		{
			applyView(saved);
		}
	}

	// The quit and disconnect screens always show, so the player is never stuck behind a hidden interface.
	if (s_interfaceHidden && (TheInGameUI->isQuitMenuVisible() || (TheDisconnectMenu != nullptr && TheDisconnectMenu->isScreenVisible())))
	{
		setInterfaceHidden(FALSE);
	}

	GameWindow* parent = panelParent();
	if (parent == nullptr || parent->winIsHidden())
	{
		return;
	}
	GenOnlineInGamePanelClaimKeyboard();
	// The frame shows whether the keys reach the panel.
	parent->winSetEnabledBorderColor(0, hasKeyboard() || entryHasKeyboard() ? focusColor() : lineColor());
	refreshRows();
	layoutPanel(parent);
}

void GenOnlineInGamePanelStepPitch(Int direction)
{
	if (isInMatch())
	{
		adjustSetting(SETTING_PITCH, direction);
	}
}

void GenOnlineInGamePanelStepZoom(Int direction)
{
	if (isInMatch())
	{
		adjustSetting(SETTING_HEIGHT, direction);
	}
}

Bool GenOnlineInGamePanelApplyDefaultView()
{
	const GenOnlineClientOptions::CameraDefaultView& saved = GenOnlineServicesManager::Settings.Camera_GetDefaultView();
	if (!saved.saved || TheTacticalView == nullptr)
	{
		return FALSE;
	}
	applyView(saved);
	return TRUE;
}

void GenOnlineInGamePanelToggleInterface()
{
	if (isInMatch())
	{
		setInterfaceHidden(!s_interfaceHidden);
	}
}

Bool GenOnlineInGamePanelIsInterfaceHidden()
{
	return s_interfaceHidden;
}
