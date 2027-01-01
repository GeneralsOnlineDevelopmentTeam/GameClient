"""Per-layout rect overrides for GenOnline/tools/genonline_wnd_layouts.py.

FIXES maps a layout's archive path to {window NAME: (x0, y0, x1, y1)} in 800x600 units. The rects
are absolute and applied after every rule; descendants move along, and the rules never move these
windows. Add an entry only for what the rules cannot decide, after a screenshot review.

HEADINGS maps a layout's archive path to {heading NAME: column NAME}. After every rule and override
the heading moves sideways, keeping its width, so its left edge is the column window's final left edge.

LIST_HEADERS maps a layout's archive path to {list NAME: {"cells": (header NAME or None per list column), "corner":
NAME, "arrow": NAME}}, corner optional. Every pass the cells sit on the list top over their columns, None for a column
without a header (always for a 0% column), which widens the cell before it, the corner cell over the scroll bar and the sort arrow inside the first sorting
cell; the rules never move them.
"""

import os

# The slot count of the layouts the generator makes: the retail 8, or 12 for the 12 row variants it writes under names ending in 12.
SLOTS = int(os.environ.get("GENONLINE_WND_SLOTS", "8"))
SETUP_ROWS = SLOTS  # player rows of the online setup screen


def _setup_rects(zero_hour=True):
    """Layout G2 of the online game setup screen: the player rows and the chat on the left, the Game panel on the right, the
    buttons at the retail width. The status cell is the ping window: the accept box, the anti-cheat shield and the connection bars in that order, the accept markers stay hidden, the kick and ban buttons sit right of the team.
    The Game panel holds a fixed grid of options and the status list under the map. Generals has no starting cash, superweapon or army controls."""
    p = "GameSpyGameOptionsMenu.wnd:"
    rects = {
        p + "StaticTextPlayers": (99, 87, 217, 103),
        p + "StaticTextColor": (217, 87, 275, 103),
        p + "StaticTextFaction": (275, 87, 429, 103),
        p + "StaticTextTeam": (429, 87, 493, 103),
        p + "ListboxChatWindowGameSpyGameSetup": (47, 111 + SETUP_ROWS * 20, 531, 480),
        p + "TextEntryChat": (47, 486, 497, 511),
        p + "ButtonEmote": (501, 486, 531, 511),
        p + "ButtonStart": (47, 517, 219, 553),
        p + "ButtonBack": (581, 517, 753, 553),
        p + "StaticTextMapPreview": (545, 89, 745, 109),
        # the heading row is 41 to 79 tall, the pencil is a square of the 28 unit top bar button centred in it and right aligned like the room picker
        p + "ButtonEditLobby": (725, 46, 753, 74),
        p + "MapWindow": (572, 113, 718, 259),
        p + "StaticTextMapSymbols": (545, 262, 745, 276),
        p + "TextEntryMapDisplay": (545, 279, 745, 303),
        p + "ButtonSelectMap": (545, 306, 745, 330),
    }
    # the options under SELECT MAP are a fixed grid of two columns, Generals keeps the camera height in the left one
    left, right = (545, 643), (647, 745)
    camera = left if not zero_hour else right
    cash = right if not zero_hour else left
    rects[p + "MaxCameraHeightLabel"] = (camera[0], 336, camera[1], 352)
    rects[p + "TextEntryMaxCameraHeight"] = (camera[0], 354, camera[1], 374)
    rects[p + "StartingCashLabel"] = (cash[0], 336, cash[1], 352)
    rects[p + "ComboBoxStartingCash"] = (cash[0], 354, cash[1], 374)
    # the check boxes stack under the cash and camera row, the status list takes the rest of the panel and holds every row without scrolling
    checks = 380
    if zero_hour:
        rects[p + "CheckboxLimitSuperweapons"] = (545, 380, 745, 398)
        rects[p + "CheckBoxLimitArmies"] = (545, 400, 745, 418)
        checks = 420
    rects[p + "CheckBoxUseStats"] = (545, 380, 745, 398)
    rects[p + "CheckBoxAllowObservers"] = (545, checks, 745, checks + 18)
    rects[p + "ListboxInfo"] = (545, checks + 24, 745, 503)
    # the rows touch with no gap and the chat takes the space under them, so the game grows the chat over rows it hides
    for i in range(SETUP_ROWS):
        top = 105 + i * 20
        # the status cell packs the accept box, the shield and the connection bars, the player column takes the rest
        rects[p + f"GenericPing{i}"] = (47, top, 95, top + 20)
        rects[p + f"StaticTextPlayer{i}"] = (99, top, 217, top + 20)
        rects[p + f"ComboBoxPlayer{i}"] = (99, top, 217, top + 20)
        rects[p + f"ComboBoxColor{i}"] = (217, top, 275, top + 20)
        rects[p + f"ComboBoxPlayerTemplate{i}"] = (275, top, 429, top + 20)
        rects[p + f"ComboBoxTeam{i}"] = (429, top, 493, top + 20)
        # Remove and its menu of remove options form one split button that touches the team field, its menu segment as wide as a drop-down arrow.
        rects[p + f"ButtonKick{i}"] = (493, top, 512, top + 20)
        rects[p + f"ButtonBan{i}"] = (512, top, 531, top + 20)
    return rects


# the Generals retail layout has none of the Zero Hour only controls, which the generator adds after the overrides
_GENERALS_ADDED = {"CheckBoxUseStats", "CheckboxLimitSuperweapons", "CheckBoxLimitArmies", "ComboBoxStartingCash", "StartingCashLabel",
                   "MaxCameraHeightLabel", "CheckBoxAllowObservers"}


# the army stats of the welcome screen, two columns of armies with the army name over its share and count, each side followed by its generals in Zero Hour
# and the three sides alone in Generals, with WELCOME_COMMUNITY holding the rects both games share.
WELCOME_ARMIES = (("USA", "AmericaSuperWeaponGeneral", "AmericaLaserGeneral", "AmericaAirForceGeneral"),
                  ("China", "ChinaTankGeneral", "ChinaInfantryGeneral", "ChinaNukeGeneral"),
                  ("GLA", "GLAToxinGeneral", "GLADemolitionGeneral", "GLAStealthGeneral"))
WELCOME_LEFT, WELCOME_RIGHT, WELCOME_BOTTOM = 47, 753, 553  # edges of the content under the title
WELCOME_COLUMN = (473, WELCOME_RIGHT)  # the persona column at the right of the message box
WELCOME_ARMY_COLUMNS, WELCOME_ROW_PITCH, WELCOME_ROW_HEIGHT = 3, 48, 47
WELCOME_RANK_CARD = (141, 276)      # top and bottom of the rank card under the online counts
WELCOME_BUTTON_HEIGHT, WELCOME_GAP = 36, 6
WELCOME_ROW_BOTTOM, WELCOME_TOP = 135, 141  # bottom of the logo and counts row and top of the columns under it
WELCOME_GRID_TOP = 314              # top of the first army row, under the heading and its panel edge


def _welcome_cell(index):
    """The army cell at index, filled row by row across the army columns."""
    width = (WELCOME_COLUMN[1] - WELCOME_COLUMN[0] - 8) // WELCOME_ARMY_COLUMNS
    row, column = divmod(index, WELCOME_ARMY_COLUMNS)
    left, top = WELCOME_COLUMN[0] + 4 + width * column, WELCOME_GRID_TOP + WELCOME_ROW_PITCH * row
    return (left, top, left + width, top + WELCOME_ROW_HEIGHT)


def _welcome_panel(cells):
    return (WELCOME_COLUMN[0], WELCOME_GRID_TOP - 8, WELCOME_COLUMN[1], _welcome_cell(cells - 1)[3] + 6)


def _welcome_bar_button(index):
    """The button at index of the four column bar along the bottom that the lobby screens share."""
    width = (WELCOME_RIGHT - WELCOME_LEFT - 3 * WELCOME_GAP) // 4
    left = WELCOME_LEFT + index * (width + WELCOME_GAP)
    return (left, WELCOME_BOTTOM - WELCOME_BUTTON_HEIGHT, left + width, WELCOME_BOTTOM)


WELCOME_COMMUNITY = {
    "StaticTextCommunity": (WELCOME_COLUMN[0], WELCOME_RANK_CARD[1] + 4, WELCOME_COLUMN[1], WELCOME_GRID_TOP - 10),
    "CommunityInfoParent": _welcome_panel(len(WELCOME_ARMIES)),
    **{"Percent" + names[0]: _welcome_cell(index) for index, names in enumerate(WELCOME_ARMIES)},
}


def _welcome_rects(zero_hour):
    """Layout of the welcome screen: a row under the title with the logo and the online counts across the full width, under it
    the message box at the left and the rank card and the army stats in the persona column at the right, and Quick Match,
    Custom Match and Main Menu in the bottom bar of the lobby screens. The Generals side boxes are not in its retail layout, the generator places them at
    WELCOME_COMMUNITY."""
    p = "WOLWelcomeMenu.wnd:"
    rects = {
        p + "StaticTextNumPlayersOnline": (WELCOME_LEFT, 89, WELCOME_RIGHT, WELCOME_ROW_BOTTOM),
        p + "InfoListbox": (WELCOME_LEFT, WELCOME_TOP, WELCOME_COLUMN[0] - WELCOME_GAP, WELCOME_BOTTOM - WELCOME_BUTTON_HEIGHT - WELCOME_GAP),
        p + "ButtonQuickMatch": _welcome_bar_button(0),
        p + "ButtonCustomMatch": _welcome_bar_button(1),
        p + "ButtonBack": _welcome_bar_button(3),
        p + "RankCard": (WELCOME_COLUMN[0], WELCOME_RANK_CARD[0], WELCOME_COLUMN[1], WELCOME_RANK_CARD[1]),
    }
    cells = sum(map(len, WELCOME_ARMIES)) if zero_hour else len(WELCOME_ARMIES)
    rects[p + "PlayerInfoParent"] = (WELCOME_COLUMN[0], WELCOME_TOP, WELCOME_COLUMN[1], _welcome_panel(cells)[3])
    if not zero_hour:
        return rects
    rects.update({p + name: rect for name, rect in WELCOME_COMMUNITY.items()})
    rects[p + "CommunityInfoParent"] = _welcome_panel(cells)
    for index, name in enumerate(name for names in WELCOME_ARMIES for name in names):
        rects[p + "Percent" + name] = _welcome_cell(index)
    return rects


def _quickmatch_rects(zero_hour=True):
    """The quick match setup and player info on one screen. The player block and the setup grid under it fill the left,
    the allowable maps the right, the progress list spans the width over the button row. Start and Widen sit left with
    the queue count beside them and Back sits right, like the other online screens."""
    p = "WOLQuickMatchMenu.wnd:"
    rects = {
        # the player block: the rank image with its progress bar and the career stats beside it
        p + "ParentStats": (47, 85, 497, 245),
        p + "StaticTextRank": (47, 85, 167, 105),
        p + "WinRankParent": (47, 107, 167, 245),
        p + "WinRank": (48, 108, 166, 224),
        p + "StaticTextRankNotSoMuch": (52, 206, 166, 222),
        p + "RankLine": (47, 224, 167, 225),
        p + "ProgressBarRank": (48, 226, 166, 244),
        p + "StaticTextPersona": (175, 85, 497, 105),
        p + "PanelStats": (175, 107, 497, 245),
        # the setup: two rows of three drop-downs under the player block, the maps in the right column
        p + "ParentOptions": (47, 85, 753, 339),
        p + "StaticTextAllowableMaps": (505, 85, 753, 105),
        p + "ListBoxMapSelect": (505, 107, 753, 339),
        p + "StaticTextMatchingProgress": (47, 347, 497, 365),
        p + "ListboxQuickMatch": (47, 367, 753, 511),
        p + "ButtonStart": (47, 517, 219, 553),
        p + "ButtonStop": (47, 517, 219, 553),
        p + "ButtonWiden": (225, 517, 397, 553),
        p + "StaticTextQueue": (403, 517, 575, 553),
        p + "ButtonBack": (581, 517, 753, 553),
    }
    stats = ("GamesPlayed", "Wins", "Losses", "Disconnects", "BestStreak", "Streak", "WinPercent")
    for i, stat in enumerate(stats):
        top = 110 + i * 19
        rects[p + f"StaticText{stat}"] = (183, top, 336, top + 19)
        rects[p + f"StaticText{stat}Value"] = (336, top, 489, top + 19)
    columns = ((47, 193), (199, 345), (351, 497))
    grid = (("NumPlayers", "Side", "Color"), ("MaxPing", "MaxDisconnects", "Ladder"))
    for row, names in enumerate(grid):
        top = 253 + row * 46
        for (left, right), control in zip(columns, names):
            rects[p + f"StaticText{control}"] = (left, top, right, top + 16)
            rects[p + f"ComboBox{control}"] = (left, top + 18, right, top + 40)
    if zero_hour:
        rects[p + "FactionImage"] = (130, 188, 166, 224)
    else:
        # Generals names the favourite army in text, at the right end of the stats heading
        rects[p + "StaticTextPersona"] = (175, 85, 335, 105)
        rects[p + "StaticTextFavoriteSideValue"] = (337, 85, 497, 105)
    return rects


def _communicator_rects():
    """The communicator: one window the code draws and moves above the communicator button of the dock when it opens,
    so the layout only holds the window at its rect while no dock shows."""
    return {"WOLBuddyOverlay.wnd:BuddyMenuParent": (331, 36, 759, 356)}


def _staff_rows(menu, left, right, top, frame):
    """The Kick, Mute and Ban rows the generator adds under the retail rows of a player menu, and the menu frame grown to hold them."""
    p = menu + ".wnd:"
    rects = {p + "ParentRightClick": (frame[0], frame[1], frame[2], top + 3 * 24 + 4)}
    for i, button in enumerate(("ButtonKick", "ButtonMute", "ButtonBan")):
        rects[p + button] = (left, top + i * 24, right, top + i * 24 + 20)
    return rects


def _map_source_tabs(menu):
    """The map source tabs of a map select menu: one strip of equal tabs as wide as the list at the Options tab height. The line
    under the strip is the top of the content, where the search field and the player filter narrow the maps of the open tab
    above the list header row. The map count moves up into the row of the tabs."""
    tabs = ("All", "Official", "User", "Favourites", "QuickMatch")
    rects = {f"{menu}.wnd:ButtonTabMaps{tab}": (140 + 66 * i, 141, 206 + 66 * i, 165) for i, tab in enumerate(tabs)}
    rects[f"{menu}.wnd:TextEntryMapSearch"] = (146, 170, 370, 190)
    rects[f"{menu}.wnd:ComboBoxMapPlayers"] = (376, 170, 464, 190)
    rects[f"{menu}.wnd:StaticTextMapCount"] = (480, 143, 660, 163)
    return rects


def _player_info_rects(zero_hour=True):
    """The persona popup centred on the screen: one opaque frame under the heading band, the rank row, the portrait beside a
    label and value table as tall as it, the battle honors across the full width and the buttons in a row along the bottom.
    The retail layout hides the second stats column, its windows stay inside the table."""
    p = "PopupPlayerInfo.wnd:"
    left, right = 176, 624
    rects = {
        p + "PopupParent": (168, 94, 632, 496),
        p + "PopupParentOld": (168, 94, 632, 496),
        p + "StaticTextPlayerStatisticsLabel": (172, 98, 628, 120),
        p + "StaticTextStats": (528, 128, right, 146),
        p + "StaticTextRank": (left, 128, right, 146),
        p + "Line": (left, 149, right, 150),
        p + "PlayerInfoParent": (left, 154, right, 288),
        p + "RankBorder": (left, 154, 310, 288),
        p + "WinRank": (177, 155, 309, 287),
        p + "RankLine": (177, 286, 309, 287),
        p + "ProgressBarRank": (177, 287, 309, 288),
        p + "StaticTextInProgress": (177, 212, 309, 231),
        p + "PanelStats": (316, 154, right, 288),
        p + "StaticTextBattleHonors": (left, 296, right, 314),
        p + "ListboxInfo": (left, 316, right, 454),
        p + "ButtonCommunicator": (288, 462, 396, 486),
        p + "CheckBoxAsianText": (left, 462, 282, 486),
        p + "CheckBoxNonAsianText": (left, 462, 282, 486),
        p + "ButtonSetLocale": (288, 462, 396, 486),
        p + "ButtonDeleteAccount": (402, 462, 510, 486),
        p + "ButtonClose": (516, 462, right, 486),
    }
    if zero_hour:
        rects[p + "FactionImage"] = (275, 253, 309, 287)
    else:
        rects[p + "StaticTextFavoriteSideValue"] = (left, 128, 248, 146)
        rects[p + "StaticTextRank"] = (252, 128, right, 146)
    columns = (("GamesPlayed", "Wins", "Losses", "Disconnects", "BestStreak", "Streak", "WinPercent"),
               ("TotalKills", "TotalDeaths", "TotalBuilt", "BuildingsKilled", "BuildingsLost", "BuildingsBuilt", "LastLadder"))
    for (label_left, value_left, value_right), stats in zip(((322, 470, 618), (470, 544, 618)), columns):
        for row, stat in enumerate(stats):
            top = 158 + row * 18
            # the retail layout spells the last ladder windows with a trailing r
            label, value = ("LastLadderr", "LastLadderValuer") if stat == "LastLadder" else (stat, stat + "Value")
            rects[p + "StaticText" + label] = (label_left, top, value_left, top + 17)
            rects[p + "StaticText" + value] = (value_left, top, value_right, top + 17)
    return rects


FIXES = {
    # the edit game dialog is 300 units wide, its checkboxes and buttons in two equal columns
    "Window/Menus/PopupHostGame.wnd": {"PopupHostGame.wnd:ParentHostPopUp": (250, 176, 550, 424), "PopupHostGame.wnd:GameNameLabel": (264, 212, 536, 230), "PopupHostGame.wnd:TextEntryGameName": (264, 231, 536, 253), "PopupHostGame.wnd:StaticTextPasswordLabel": (264, 262, 536, 280), "PopupHostGame.wnd:TextEntryGamePassword": (264, 281, 536, 303), "PopupHostGame.wnd:CheckBoxFriendsOnly": (264, 316, 397, 340), "PopupHostGame.wnd:CheckBoxRequireEac": (403, 316, 536, 340), "PopupHostGame.wnd:CheckBoxUseStats": (264, 340, 397, 364), "PopupHostGame.wnd:CheckBoxRemovePassword": (403, 340, 536, 364), "PopupHostGame.wnd:ButtonCreateGame": (264, 378, 397, 410), "PopupHostGame.wnd:ButtonCancel": (403, 378, 536, 410), "PopupHostGame.wnd:TitleLabel": (252, 176, 548, 204)},
    # the password field reaches the frame inset on the right once the close button moves into the heading band
    "Window/Menus/PopupJoinGame.wnd": {"PopupJoinGame.wnd:TextEntryGamePassword": (324, 277, 568, 299)},
    "Window/Menus/PopupPlayerInfo.wnd": _player_info_rects(),
    "Window/Menus/WOLMapSelectMenu.wnd": _map_source_tabs("WOLMapSelectMenu"),
    "Window/Menus/SkirmishMapSelectMenu.wnd": _map_source_tabs("SkirmishMapSelectMenu"),
    # the logo centres on the button column (540 to 748), the logo image centres its wordmark
    "Window/Menus/MainMenu.wnd": {"MainMenu.wnd:Logo": (500, 16, 788, 110)},
    # the score screen's four bottom buttons share one width, so Save Replay and Exit match when the middle two hide
    "Window/Menus/ScoreScreen.wnd": {"ScoreScreen.wnd:ButtonSaveReplay": (70, 516, 227, 553), "ScoreScreen.wnd:ButtonBuddy": (238, 516, 395, 553), "ScoreScreen.wnd:ButtonContinue": (406, 516, 563, 553), "ScoreScreen.wnd:ButtonOk": (574, 516, 731, 553)},
    # the LAN lobby takes the grid of the online lobby: the games on the left, the players and the game info on the right, the
    # chat under both and the four buttons at the online button width
    "Window/Menus/LanLobbyMenu.wnd": {
        "LanLobbyMenu.wnd:GadgetParent": (41, 41, 759, 559),
        "LanLobbyMenu.wnd:StaticTextTitle": (46, 44, 382, 80),
        "LanLobbyMenu.wnd:Line": (41, 79, 759, 80),
        "LanLobbyMenu.wnd:StaticTextPlayerName": (385, 47, 531, 71),
        "LanLobbyMenu.wnd:TextEntryPlayerName": (537, 47, 687, 71),
        "LanLobbyMenu.wnd:ButtonClear": (691, 47, 753, 71),
        "LanLobbyMenu.wnd:StaticTextGames": (47, 83, 531, 97),
        "LanLobbyMenu.wnd:ListboxGames": (47, 99, 531, 309),
        "LanLobbyMenu.wnd:StaticTextPlayers": (537, 83, 753, 97),
        "LanLobbyMenu.wnd:ListboxPlayers": (537, 99, 753, 205),
        "LanLobbyMenu.wnd:StaticTextGameInfoHeading": (537, 211, 753, 225),
        "LanLobbyMenu.wnd:StaticTextGameInfo": (537, 227, 753, 309),
        "LanLobbyMenu.wnd:ListboxChatWindowLanLobby": (47, 315, 753, 480),
        "LanLobbyMenu.wnd:TextEntryChat": (47, 486, 711, 511),
        "LanLobbyMenu.wnd:ButtonEmote": (717, 486, 753, 511),
        "LanLobbyMenu.wnd:ButtonHost": (47, 517, 219, 553),
        "LanLobbyMenu.wnd:ButtonJoin": (225, 517, 397, 553),
        "LanLobbyMenu.wnd:ButtonDirectConnect": (403, 517, 575, 553),
        "LanLobbyMenu.wnd:ButtonBack": (581, 517, 753, 553),
    },
    "Window/Menus/LanMapSelectMenu.wnd": _map_source_tabs("LanMapSelectMenu"),
    "Window/Menus/RCBuddiesMenu.wnd": _staff_rows("RCBuddiesMenu", 324, 412, 228, (320, 148, 416)),
    "Window/Menus/RCNonBuddiesMenu.wnd": _staff_rows("RCNonBuddiesMenu", 332, 420, 236, (328, 156, 424)),
    # the My reports row under Stats in the menu of the local player
    "Window/Menus/RCLocalPlayerMenu.wnd": {
        "RCLocalPlayerMenu.wnd:ParentRightClick": (320, 148, 416, 208),
        "RCLocalPlayerMenu.wnd:ButtonReports": (324, 180, 412, 200),
    },
    "Window/Menus/GameSpyGameOptionsMenu.wnd": _setup_rects(),
    "Window/Menus/WOLWelcomeMenu.wnd": _welcome_rects(True),
    "Window/Menus/WOLQuickMatchMenu.wnd": _quickmatch_rects(True),
    "Window/Menus/WOLBuddyOverlay.wnd": _communicator_rects(),
    # the default lobby dock layout of GenOnlineLobbyDock.h: the games list and the players of the room share the top row in two
    # thirds and one third, the chat spans the bottom, and each section starts under a 14 unit header strip, the lobby menu moves
    # and sizes all of them again at runtime from the layout the player saved
    # the room picker sits in a fixed bar over the dock because the room it joins sets both the players and the chat
    "Window/Menus/WOLCustomLobby.wnd": {
        "WOLCustomLobby.wnd:TextEntrySearch": (47, 88, 509, 108),
        "WOLCustomLobby.wnd:ParentGameListLarge": (47, 114, 509, 300),
        "WOLCustomLobby.wnd:ListboxGamesLarge": (47, 134, 509, 300),
        # the hidden lock header cell has no width, so it never overlaps the header cells over the name
        "WOLCustomLobby.wnd:StaticTextHeaderLock": (47, 114, 47, 134),
        # the room picker sits at the right end of the heading row like the pencil of the game setup, the refresh button closes the row
        "WOLCustomLobby.wnd:ComboBoxGroupRooms": (553, 50, 725, 70),
        "WOLCustomLobby.wnd:ButtonRefresh": (729, 48, 753, 72),
        "WOLCustomLobby.wnd:ListboxPlayers": (515, 88, 753, 300),
        "WOLCustomLobby.wnd:ListboxChat": (47, 320, 753, 480),
        "WOLCustomLobby.wnd:TextEntryChat": (47, 486, 717, 511),
        "WOLCustomLobby.wnd:ButtonEmote": (723, 486, 753, 511),
    },
}

# the same overrides for the Generals layouts, which start from the Generals retail layouts: its score screen runs 30 units past the ruler,
# so the chat list shortens and the chat entry and the button row move up inside the frame
GENERALS_FIXES = {
    "Window/Menus/PopupPlayerInfo.wnd": _player_info_rects(False),
    "Window/Menus/WOLWelcomeMenu.wnd": _welcome_rects(False),
    "Window/Menus/WOLQuickMatchMenu.wnd": _quickmatch_rects(False),
    "Window/Menus/GameSpyGameOptionsMenu.wnd": {k: v for k, v in _setup_rects(False).items() if k.split(":")[-1] not in _GENERALS_ADDED},
    "Window/Menus/ScoreScreen.wnd": {
        "ScoreScreen.wnd:ListboxChatWindowScoreScreen": (69, 387, 735, 480),
        "ScoreScreen.wnd:TextEntryChat": (68, 488, 696, 513),
        "ScoreScreen.wnd:ButtonEmote": (700, 488, 736, 512),
        "ScoreScreen.wnd:ButtonSaveReplay": (68, 518, 230, 554),
        "ScoreScreen.wnd:ButtonBuddy": (240, 518, 402, 554),
        "ScoreScreen.wnd:ButtonContinue": (413, 518, 575, 554),
        "ScoreScreen.wnd:ButtonOk": (586, 518, 748, 554),
    },
}

# names for the unnamed windows of a layout in file order, so FIXES can place them; no code looks them up
WINDOW_NAMES = {
    "Window/Menus/LanLobbyMenu.wnd": ("StaticTextPlayerName", "StaticTextPlayers", "StaticTextGames", "StaticTextGameInfoHeading", "StaticTextTitle"),
    "Window/Menus/PopupPlayerInfo.wnd": ("StaticTextBattleHonors", "PanelStats", "StaticTextStats"),
    "Window/Menus/PopupLocaleSelect.wnd": ("LocaleSelectRoot", "StaticTextTitle"),
    "Window/Menus/PopupJoinGame.wnd": ("StaticTextGameNameLabel", "StaticTextPasswordLabel"),
    "Window/Menus/PopupHostGame.wnd": ("TitleLine", "StaticTextPasswordLabel"),
    "Window/Menus/WOLQuickMatchMenu.wnd": ("PanelStats", "StaticTextPersona"),
}

# panels that take the dialog fill in place of the DIALOG_HEADERS frame, because the frame itself draws nothing
WINDOW_FILLS = {
    "Window/Menus/PopupPlayerInfo.wnd": ("PopupPlayerInfo.wnd:PopupParentOld",),
    "Window/Menus/GenOnlineSanctionDialog.wnd": ("SanctionDialogParent",),
    "Window/Menus/GenOnlineMyReportsDialog.wnd": ("MyReportsDialogParent",),
    "Window/Menus/GOSignInDialog.wnd": ("GOSignInDialogParent",),
    "Window/Menus/ProxyLogin.wnd": ("ProxyLoginParent",),
}

# the communicator buttons the user section in the ruler strip replaces, they stay in the layouts for the code's lookups but never show
# the user section menu opens the persona and the options, so the welcome screen buttons for them never show
# Dialogs that take the heading of the GenOnline dialogs, listing the frame, the title window and an optional close button by name, where the generator puts a
# bordered band of DIALOG_HEADER_HEIGHT across the frame top with the title in it, drops the old title lines and moves the content under the band.
DIALOG_HEADERS = {
    "Window/Menus/MessageBox.wnd": ("MessageBoxParent", "StaticTextTitle"),
    "Window/Menus/QuitMessageBox.wnd": ("MessageBoxParent", "StaticTextTitle"),
    "Window/Menus/GOShellQuitMessageBox.wnd": ("MessageBoxParent", "StaticTextTitle"),
    "Window/Menus/PopupHostGame.wnd": ("ParentHostPopUp", "TitleLabel"),
    "Window/Menus/WOLMapSelectMenu.wnd": ("WinGadgetBorder", "StaticTextTitle"),
    "Window/Menus/SkirmishMapSelectMenu.wnd": ("WinGadgetBorder", "StaticTextTitle"),
    "Window/Menus/LanMapSelectMenu.wnd": ("WinGadgetBorder", "StaticTextTitle"),
    "Window/Menus/PopupLadderSelect.wnd": ("Parent", "StaticTextChooseLadder"),
    "Window/Menus/PopupReplay.wnd": ("PopupReplaySubMenu", "StaticTextTitle"),
    "Window/Menus/PopupPlayerInfo.wnd": ("PopupParent", "StaticTextPlayerStatisticsLabel"),
    "Window/Menus/PopupJoinGame.wnd": ("ParentJoinPopUp", "StaticTextGameName", "ButtonCancel"),
    "Window/Menus/PopupLocaleSelect.wnd": ("ParentLocaleSelect", "StaticTextTitle"),
}
DIALOG_HEADER_HEIGHT = 28  # the band height of the sign-in, sanction and report dialogs
# dialogs narrowed to this width around their centre: the frame by name and the width in layout units
DIALOG_WIDTHS = {
    "Window/Menus/MessageBox.wnd": ("MessageBoxParent", 288),
    "Window/Menus/QuitMessageBox.wnd": ("MessageBoxParent", 288),
    "Window/Menus/GOShellQuitMessageBox.wnd": ("MessageBoxParent", 288),
    "Window/Menus/PopupHostGame.wnd": ("ParentHostPopUp", 300),
    "Window/Menus/PopupJoinGame.wnd": ("ParentJoinPopUp", 300),
    "Window/Menus/PopupLocaleSelect.wnd": ("ParentLocaleSelect", 288),
    "Window/Menus/GOSignInDialog.wnd": ("GOSignInDialogParent", 440),
    "Window/Menus/GenOnlineSanctionDialog.wnd": ("SanctionDialogParent", 288),
    "Window/Menus/GenOnlineMyReportsDialog.wnd": ("MyReportsDialogParent", 340),
}

# the message box holds a short message and a button row, so it takes this height of its frame
DIALOG_HEIGHTS = {
    "Window/Menus/MessageBox.wnd": ("MessageBoxParent", 180),
}

HIDDEN_WINDOWS = {
    "Window/Menus/WOLWelcomeMenu.wnd": tuple("WOLWelcomeMenu.wnd:" + name for name in (
        "ButtonBuddies", "RankLine", "ProgressBarRank", "RankBorder", "WinRank", "StaticTextRank",
        "ButtonMyInfo", "ButtonOptions")),
    "Window/Menus/WOLQuickMatchMenu.wnd": ("WOLQuickMatchMenu.wnd:ButtonBuddies", "WOLQuickMatchMenu.wnd:ButtonOptions"),
    # the heading band names the player, and the rank progress shows on the welcome card
    "Window/Menus/PopupPlayerInfo.wnd": tuple("PopupPlayerInfo.wnd:" + name for name in ("StaticTextStats", "RankLine", "ProgressBarRank")),
    # the heading band names the game
    "Window/Menus/PopupJoinGame.wnd": ("PopupJoinGame.wnd:StaticTextGameNameLabel",),
    "Window/Menus/GameSpyGameOptionsMenu.wnd": ("GameSpyGameOptionsMenu.wnd:ButtonCommunicator",
                                                *(f"GameSpyGameOptionsMenu.wnd:ButtonAccept{i}" for i in range(SETUP_ROWS))),
    "Window/Menus/ScoreScreen.wnd": ("ScoreScreen.wnd:ButtonBuddy",),
    # the game list hover cards show the game details, so the details panel never shows
    # the Filters button beside the search field replaces the filter drop-down, so it never shows
    # the players header cell reaches over the lock, observer, ranked and anti-cheat columns, so the lock header cell never shows
    "Window/Menus/WOLCustomLobby.wnd": ("WOLCustomLobby.wnd:ParentGameDetails", "WOLCustomLobby.wnd:ComboBoxLobbyFilter",
                                        "WOLCustomLobby.wnd:StaticTextHeaderLock"),
}

# the Generals online setup screen hides the accept markers of its player rows like Zero Hour
GENERALS_HIDDEN_WINDOWS = {
    "Window/Menus/PopupPlayerInfo.wnd": tuple("PopupPlayerInfo.wnd:" + name for name in ("StaticTextStats", "RankLine", "ProgressBarRank")),
    # the heading band names the game
    "Window/Menus/PopupJoinGame.wnd": ("PopupJoinGame.wnd:StaticTextGameNameLabel",),
    "Window/Menus/GameSpyGameOptionsMenu.wnd": ("GameSpyGameOptionsMenu.wnd:ButtonCommunicator",
                                                *(f"GameSpyGameOptionsMenu.wnd:ButtonAccept{i}" for i in range(SETUP_ROWS))),
}

# column headings of the game setup screens, left aligned over their player list column or map preview
HEADINGS = {
    "Window/Menus/LanGameOptionsMenu.wnd": {
        "LanGameOptionsMenu.wnd:StaticTextFaction": "LanGameOptionsMenu.wnd:ComboBoxPlayerTemplate0",
    },
    "Window/Menus/SkirmishGameOptionsMenu.wnd": {
        "SkirmishGameOptionsMenu.wnd:StaticTextPlayers": "SkirmishGameOptionsMenu.wnd:TextEntryPlayerName",
        "SkirmishGameOptionsMenu.wnd:StaticTextMapPreview": "SkirmishGameOptionsMenu.wnd:MapWindow",
    },
}

# GO signs in on the GameSpy login screen, only the backdrop, the frame, the title and the GO sign-in panel show there
BLANK_LAYOUTS = {
    "Window/Menus/GameSpyLoginProfile.wnd": (
        "GameSpyLoginProfile.wnd:Line",
        # the GO sign-in panel (GenOnline/tools/wnd_sources), WOLLoginMenu.cpp shows the windows of each sign-in state
        "GameSpyLoginProfile.wnd:StaticTextSignInStatus",
        "GameSpyLoginProfile.wnd:ButtonUseAnotherAccount",
        "GameSpyLoginProfile.wnd:ButtonCancel",
    ),
    # retail only pushes the quick login, GO keeps it blank with its backdrop, without the W3DMainMenuDraw strip
    "Window/Menus/GameSpyLoginQuick.wnd": ("GameSpyLoginQuick.wnd:WOLLoginMenuParent",),
}

# sort headers of the online game list, the columns follow the COLUMN_ enum in Core LobbyUtils.cpp
LIST_HEADERS = {
    "Window/Menus/WOLCustomLobby.wnd": {
        "WOLCustomLobby.wnd:ListboxGamesLarge": {
            # one continuous kit header strip on the list top: every cell draws the same fill and bottom line, labelled cells after the first add a faint divider
            "cells": (
                "WOLCustomLobby.wnd:StaticTextHeaderLogo",  # the game logo
                "WOLCustomLobby.wnd:ButtonHeaderName",
                "WOLCustomLobby.wnd:ButtonHeaderMap",
                None,  # ladder
                "WOLCustomLobby.wnd:ButtonHeaderPlayers",
                None,  # lock, the players header reaches over the lock, observer, ranked and anti-cheat icon columns
                None,  # observers
                None,  # ranked
                None,  # anti-cheat
                "WOLCustomLobby.wnd:ButtonHeaderPing",
            ),
            "corner": "WOLCustomLobby.wnd:StaticTextHeaderCorner",
            "arrow": "WOLCustomLobby.wnd:WindowHeaderArrow",
        },
    },
}
