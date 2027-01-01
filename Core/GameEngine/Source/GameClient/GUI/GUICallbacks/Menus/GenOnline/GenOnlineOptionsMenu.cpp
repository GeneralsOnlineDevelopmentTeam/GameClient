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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GenOnlineMenus.h"

#include "Common/FramePacer.h"
#include "Common/FrameRateLimit.h"
#include "Common/GameAudio.h"
#include "Common/AudioSettings.h"
#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionPreferences.h"
#include "GameClient/Display.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/GameText.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GenOnlineUIKit.h"
#include "GameClient/GadgetSlider.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/LookAtXlat.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Mouse.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineOptionValues.h"
#include "GameNetwork/GenOnline/GenOnlineRelaunch.h"
#include "GameNetwork/GenOnline/ServiceConnectionPolicy.h"
#include "GameNetwork/GenOnline/ProxyLogin.h"
#include "WW3D2/Renderer.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <vector>

static GameWindow *networkControl(const char *name)
{
	return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name));
}

static void networkFillCombo(GameWindow *combo, const std::vector<std::wstring> &entries, Int selected)
{
	if (combo == nullptr)
	{
		return;
	}
	const Color white = GameMakeColor(255, 255, 255, 255);
	GadgetComboBoxReset(combo);
	for (const std::wstring &entry : entries)
	{
		GadgetComboBoxAddEntry(combo, UnicodeString(entry.c_str()), white);
	}
	GadgetComboBoxSetSelectedPos(combo, selected);
}

static void networkFillCombo(GameWindow *combo, std::initializer_list<const wchar_t *> entries, Int selected)
{
	networkFillCombo(combo, std::vector<std::wstring>(entries.begin(), entries.end()), selected);
}

// GenOnline @feature arcticdolphin 17/12/2026 The server and proxy moved to the connection page of the sign-in dialog, so the Network tab keeps only the LAN IP.
static void networkInit()
{
	if (GameWindow *label = networkControl("OptionsMenu.wnd:StaticTextLANIpAddresses"))
	{
		GadgetStaticTextSetText(label, UnicodeString(L"LAN IP"));
	}
	if (GameWindow *combo = networkControl("OptionsMenu.wnd:ComboBoxIP"))
	{
		combo->winSetTooltip(UnicodeString(L"The network adapter used for LAN games."));
	}
}

static void networkDefaults()
{
	GameWindow *comboBoxLANIP = networkControl("OptionsMenu.wnd:ComboBoxIP");
	if (comboBoxLANIP != nullptr)
	{
		GadgetComboBoxSetSelectedPos(comboBoxLANIP, 0);
		GadgetComboBoxSetText(comboBoxLANIP, L"***.***.***.***");
	}
}

static bool isNetworkControl(GameWindow *control, const char *name)
{
	return control->winGetWindowId() == TheNameKeyGenerator->nameToKey(name);
}

// The combo box entries in the order of GenOnlineChatFilterList::Level, so an entry position is the level.
static GameWindow *chatFilterCombo()
{
	return networkControl("OptionsMenu.wnd:ComboBoxChatFilter");
}

static void chatFilterSelect(GenOnlineChatFilterList::Level level)
{
	if (GameWindow *combo = chatFilterCombo())
	{
		GadgetComboBoxSetSelectedPos(combo, static_cast<Int>(level));
	}
}

static void chatFilterInit()
{
	GameWindow *combo = chatFilterCombo();
	if (combo == nullptr)
	{
		return;
	}
	if (GameWindow *label = networkControl("OptionsMenu.wnd:StaticTextChatFilter"))
	{
		GadgetStaticTextSetText(label, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatFilter", L"Chat filter"));
	}
	networkFillCombo(combo, {
		TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatFilterOff", L"Off").str(),
		TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatFilterExtreme", L"Extreme only").str(),
		TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatFilterStandard", L"Standard").str(),
		TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatFilterStrict", L"Strict").str() },
		static_cast<Int>(GenOnlineServicesManager::Settings.Chat_FilterLevel()));
	combo->winSetTooltip(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatFilterTooltip",
		L"Hides words in text other players write. Extreme only hides slurs, Standard adds sexual words and insults, Strict adds all swearing. Your own text is never filtered."));
}

// The Options menu pages. A control is looked up by its window name and every lookup tolerates a missing window, because the layouts of the two games differ.

static const char *const optionTabs[] = { "Gameplay", "Controls", "Display", "Graphics", "Audio", "Interface", "Network" };
static const Int optionTabCount = static_cast<Int>(sizeof(optionTabs) / sizeof(optionTabs[0]));

static GameWindow *optionControl(const std::string &name)
{
	return networkControl(("OptionsMenu.wnd:" + name).c_str());
}

// Setting a control from code sends the same message as a click, so the changes made by the menu itself are not taken for a player choice.
static Bool optionUpdating = FALSE;

struct OptionUpdateScope
{
	OptionUpdateScope() : previous(optionUpdating) { optionUpdating = TRUE; }
	~OptionUpdateScope() { optionUpdating = previous; }
	Bool previous;
};

static void optionShowTab(Int shown)
{
	for (Int i = 0; i < optionTabCount; ++i)
	{
		if (GameWindow *page = optionControl(std::string("Page") + optionTabs[i]))
		{
			page->winHide(i != shown);
		}
		if (GameWindow *tab = optionControl(std::string("ButtonTab") + optionTabs[i]))
		{
			GadgetCheckLikeButtonSetVisualCheck(tab, i == shown);
			GenOnlineSetKitTabEnds(tab, i > 0, i == shown - 1);
		}
	}
}

static void optionJoinTabs()
{
	GameWindow *tabs[optionTabCount];
	for (Int i = 0; i < optionTabCount; ++i)
	{
		tabs[i] = optionControl(std::string("ButtonTab") + optionTabs[i]);
	}
	if (tabs[0] == nullptr || tabs[optionTabCount - 1] == nullptr)
	{
		return;
	}
	Int left, top, width, height, lastX, lastY, lastWidth, lastHeight;
	tabs[0]->winGetScreenPosition(&left, &top);
	tabs[0]->winGetSize(&width, &height);
	tabs[optionTabCount - 1]->winGetScreenPosition(&lastX, &lastY);
	tabs[optionTabCount - 1]->winGetSize(&lastWidth, &lastHeight);
	GenOnlineJoinKitTabs(tabs, optionTabCount, left, lastX + lastWidth, top + height);
}

static Int optionTabOf(GameWindow *control)
{
	for (Int i = 0; i < optionTabCount; ++i)
	{
		if (isNetworkControl(control, (std::string("OptionsMenu.wnd:ButtonTab") + optionTabs[i]).c_str()))
		{
			return i;
		}
	}
	return -1;
}

struct OptionText
{
	const char *window;
	const wchar_t *text;
	const char *tooltipTarget;
	const wchar_t *tooltip;
};

// The text of every control the layout leaves empty, fetched as GUI:GenOnline<window> with the English text as the fallback.
static const OptionText optionTexts[] =
{
	{ "ButtonTabGameplay", L"GAMEPLAY", nullptr, nullptr },
	{ "ButtonTabControls", L"CONTROLS", nullptr, nullptr },
	{ "ButtonTabDisplay", L"DISPLAY", nullptr, nullptr },
	{ "ButtonTabGraphics", L"GRAPHICS", nullptr, nullptr },
	{ "ButtonTabAudio", L"AUDIO", nullptr, nullptr },
	{ "ButtonTabInterface", L"INTERFACE", nullptr, nullptr },
	{ "ButtonTabNetwork", L"ONLINE", nullptr, nullptr },

	{ "SectionGameplay1", L"Controls", nullptr, nullptr },
	{ "SectionGameplay2", L"Observing", nullptr, nullptr },
	{ "SectionGameplay3", L"Replays", nullptr, nullptr },
	{ "SectionGameplay4", L"Camera", nullptr, nullptr },
	{ "SectionGameplay5", L"Mouse scrolling", nullptr, nullptr },
	{ "SectionDisplay1", L"Screen", nullptr, nullptr },
	{ "SectionDisplay2", L"Screenshots", nullptr, nullptr },
	{ "SectionDisplay3", L"Keep cursor in window", nullptr, nullptr },
	{ "SectionGraphics1", L"Quality", nullptr, nullptr },
	{ "SectionGraphics2", L"Lighting and shadows", nullptr, nullptr },
	{ "SectionGraphics4", L"Detail", nullptr, nullptr },
	{ "SectionAudio1", L"Volume", nullptr, nullptr },
	{ "SectionInfo", L"About this setting", nullptr, nullptr },
	{ "SectionInterface1", L"Menus", nullptr, nullptr },
	{ "SectionInterface2", L"Chat", nullptr, nullptr },
	{ "SectionInterface3", L"Friend notifications", nullptr, nullptr },
	{ "SectionInterface4", L"In game readouts", nullptr, nullptr },
	{ "SectionNetwork2", L"LAN", nullptr, nullptr },

	{ "ComboBoxDisplayModeLabel", L"Display mode", "ComboBoxDisplayMode", L"Fullscreen switches the monitor to the chosen resolution. Borderless covers the monitor at the desktop resolution. Windowed shows the chosen resolution in a window. -win or -fullscreen on the command line wins at start." },
	{ "ComboBoxAspectRatioLabel", L"Aspect ratio", "ComboBoxAspectRatio", L"Shows the resolutions of this shape. In fullscreen the graphics driver decides between black bars and stretching." },
	{ "SliderTransitionSpeedLabel", L"Menu animation speed", "SliderTransitionSpeed", L"How fast menu windows slide in and out." },
	{ "ComboBoxFpsLimitLabel", L"Frame rate limit", "ComboBoxFpsLimit", L"The most frames the game draws per second." },
	{ "CheckAdaptiveQualityLabel", L"Adaptive quality", "CheckAdaptiveQuality", L"Lowers effects for a moment when the frame rate drops." },
	{ "CheckSuperweaponEffectsLabel", L"Superweapon effects", "CheckSuperweaponEffects", L"Nukes and particle cannons light up nearby units and cast shadows. The particle cannon also adds lightning and camera shake. Not in the original game." },
	{ "CheckSunShadowsLabel", L"Sun shadows", "CheckSunShadows", L"Units and buildings cast shadows from the sun in place of the 3D and 2D shadows. Not in the original game." },
	{ "CheckFxaaLabel", L"FXAA", "CheckFxaa", L"Smooths jagged edges with a screen filter. It also softens fine texture detail. Not in the original game." },
	{ "CheckSharpenLabel", L"Sharpen", "CheckSharpen", L"Sharpens the picture and slightly raises color and contrast. Not in the original game." },
	{ "ComboBoxAntiAliasingLabel", L"Antialiasing", "ComboBoxAntiAliasing", L"Smooths the jagged edges of units, buildings and terrain. Higher levels cost more frame rate." },
	{ "ComboBoxTextureFilterLabel", L"Texture filtering", "ComboBoxTextureFilter", L"How textures are smoothed. Anisotropic keeps surfaces seen at an angle sharp." },
	{ "LowResSliderLabel", nullptr, "LowResSlider", L"The detail of the textures. Lower uses less video memory." },
	{ "ParticleCapSliderLabel", nullptr, "ParticleCapSlider", L"The most smoke, fire and debris particles shown at once. Lower helps the frame rate in big fights." },
	{ "CheckVSyncLabel", L"VSync", "CheckVSync", L"Waits for the monitor refresh before each frame, which stops screen tearing but can add input delay. Windowed with antialiasing keeps it off." },
	{ "ComboBoxRendererLabel", L"Renderer", "ComboBoxRenderer", L"The graphics interface the game draws with. A change takes effect when the game starts again." },
	{ "CheckCursorFullscreenGameLabel", L"Fullscreen, in game", "CheckCursorFullscreenGame", L"Keeps the mouse cursor inside the game window." },
	{ "CheckCursorFullscreenMenuLabel", L"Fullscreen, in menus", "CheckCursorFullscreenMenu", L"Keeps the mouse cursor inside the game window." },
	{ "CheckCursorWindowedGameLabel", L"Windowed, in game", "CheckCursorWindowedGame", L"Keeps the mouse cursor inside the game window." },
	{ "CheckCursorWindowedMenuLabel", L"Windowed, in menus", "CheckCursorWindowedMenu", L"Keeps the mouse cursor inside the game window." },
	{ "ComboBoxJpegQualityLabel", L"JPEG quality", "ComboBoxJpegQuality", L"The quality of screenshots saved as JPEG." },
	{ "SliderMoneyVolumeLabel", L"Money volume", "SliderMoneyVolume", L"The volume of the sound that plays while money is spent or earned." },
	{ "CheckRightMouseScrollLabel", L"Right mouse scrolling", "CheckRightMouseScroll", L"Scrolls the view with the right mouse button when the alternate mouse mode is on." },
	{ "CheckEdgeScrollFullscreenLabel", L"Edge scrolling, fullscreen", "CheckEdgeScrollFullscreen", L"Scrolls the view when the cursor touches the screen edge. Needs the cursor kept in the window in game, further down this page." },
	{ "CheckEdgeScrollWindowedLabel", L"Edge scrolling, windowed", "CheckEdgeScrollWindowed", L"Scrolls the view when the cursor touches the window edge. Needs the cursor kept in the window in game, further down this page." },
	{ "SliderCameraRotateLabel", L"Rotation speed", "SliderCameraRotate", L"How fast the keyboard rotates the camera." },
	{ "SliderCameraPitchLabel", L"Pitch speed", "SliderCameraPitch", L"How fast the keyboard tilts the camera." },
	{ "SliderCameraZoomLabel", L"Zoom speed", "SliderCameraZoom", L"How fast the keyboard and the mouse wheel zoom the camera." },
	{ "CheckPlayerObserverLabel", L"Player observer", "CheckPlayerObserver", L"Lets a player switch to observing the other players during a game." },
	{ "CheckMoneyPerMinuteLabel", L"Money per minute", "CheckMoneyPerMinute", L"Shows the income per minute next to the money." },
	{ "CheckArchiveReplaysLabel", L"Archive replays", "CheckArchiveReplays", L"Moves the replays of earlier sessions into an archive folder." },
	{ "ComboBoxTextScaleLabel", L"Text scale", "ComboBoxTextScale", L"Scales the text of the menus. Automatic follows the screen resolution." },
	{ "ComboBoxFontFpsLabel", L"Frame rate", "ComboBoxFontFps", L"The size of the frame rate in game. Off hides it." },
	{ "ComboBoxFontLatencyLabel", L"Latency", "ComboBoxFontLatency", L"The size of the network latency in game. Off hides it." },
	{ "ComboBoxFontSystemTimeLabel", L"System time", "ComboBoxFontSystemTime", L"The size of the clock in game. Off hides it." },
	{ "ComboBoxFontGameTimeLabel", L"Game time", "ComboBoxFontGameTime", L"The size of the game time in game. Off hides it." },
	{ "ComboBoxFontPlayerListLabel", L"Player list", "ComboBoxFontPlayerList", L"The size of the player list in game. Off hides it." },
	{ "ComboBoxFontObserverStatsLabel", L"Observer statistics", "ComboBoxFontObserverStats", L"The size of the player statistics while observing. Off hides them." },
	{ "ComboBoxFontObserverNotesLabel", L"Observer notifications", "ComboBoxFontObserverNotes", L"The size of the notifications while observing. Off hides them." },
	{ "ComboBoxChatFadeLabel", L"Chat fade time", "ComboBoxChatFade", L"How long a chat line stays on the screen in game before it fades out." },
	{ "CheckObserverPowerUsedLabel", L"Special power used", "CheckObserverPowerUsed", L"Notifies when a player uses a special power." },
	{ "CheckObserverPowerBoughtLabel", L"Special power bought", "CheckObserverPowerBought", L"Notifies when a player buys a special power." },
	{ "CheckObserverMilestoneLabel", L"Milestones", "CheckObserverMilestone", L"Notifies when a player reaches a milestone." },
	{ "FriendMenusHead", L"In menus", nullptr, nullptr },
	{ "FriendGameHead", L"In game", nullptr, nullptr },
	{ "FriendOnlineLabel", L"Friend comes online", nullptr, nullptr },
	{ "FriendOfflineLabel", L"Friend goes offline", nullptr, nullptr },
	{ "RequestAcceptedLabel", L"Request accepted", nullptr, nullptr },
	{ "RequestReceivedLabel", L"Request received", nullptr, nullptr },
};

struct OptionLater
{
	const char *label;
	bool restart;
};

// The settings the running game cannot take, so their label says when they apply.
static const OptionLater optionsLater[] =
{
	{ "CheckPlayerObserverLabel", false },
	{ "ComboBoxRendererLabel", true },
};

// The graphics settings a match reads when it loads, so their description says when they apply.
static const char *const optionsNextGame[] =
{
	"CheckShowProps",
	"CheckExtraAnimations",
};

static void optionLaterInit()
{
	const UnicodeString restart = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineAppliesAfterRestart", L"(after restart)");
	const UnicodeString nextMatch = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineAppliesNextMatch", L"(next match)");
	for (const OptionLater &entry : optionsLater)
	{
		GameWindow *window = optionControl(entry.label);
		if (window == nullptr)
		{
			continue;
		}
		const UnicodeString &note = entry.restart ? restart : nextMatch;
		UnicodeString text = GadgetStaticTextGetText(window);
		const std::wstring current(text.str());
		const std::wstring suffix(note.str());
		if (current.size() >= suffix.size() && current.compare(current.size() - suffix.size(), suffix.size(), suffix) == 0)
		{
			continue;
		}
		text.concat(L" ");
		text.concat(note);
		GadgetStaticTextSetText(window, text);
	}
	const UnicodeString nextGame = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineAppliesNextGame", L"Takes effect in the next game.");
	const std::wstring nextGameSuffix(nextGame.str());
	for (const char *name : optionsNextGame)
	{
		GameWindow *window = optionControl(name);
		if (window == nullptr)
		{
			continue;
		}
		UnicodeString tip = window->winGetInstanceData()->getTooltipText();
		const std::wstring current(tip.str());
		if (current.size() >= nextGameSuffix.size() && current.compare(current.size() - nextGameSuffix.size(), nextGameSuffix.size(), nextGameSuffix) == 0)
		{
			continue;
		}
		if (!current.empty())
		{
			if (current.back() != L'.')
			{
				tip.concat(L".");
			}
			tip.concat(L" ");
		}
		tip.concat(nextGame);
		window->winSetTooltip(tip);
	}
}

// A drop-down shows its tooltip over its arrow button and its field too, which are child windows of their own.
static void optionComboTooltips(GameWindow *window)
{
	for (; window != nullptr; window = window->winGetNext())
	{
		WinInstanceData *data = window->winGetInstanceData();
		if (BitIsSet(window->winGetStyle(), GWS_COMBO_BOX) && data->getTooltipTextLength() > 0)
		{
			const UnicodeString tip = data->getTooltipText();
			if (GameWindow *button = GadgetComboBoxGetDropDownButton(window))
			{
				button->winSetTooltip(tip);
			}
			if (GameWindow *field = GadgetComboBoxGetEditBox(window))
			{
				field->winSetTooltip(tip);
			}
		}
		optionComboTooltips(window->winGetChild());
	}
}

static void optionTextsInit()
{
	for (const OptionText &entry : optionTexts)
	{
		GameWindow *window = optionControl(entry.window);
		if (window == nullptr)
		{
			continue;
		}
		const std::string key = std::string("GUI:GenOnline") + entry.window;
		// a label without a text here keeps the retail one of the layout
		if (entry.text != nullptr)
		{
			const UnicodeString text = TheGameText->FETCH_OR_SUBSTITUTE(key.c_str(), entry.text);
			if (std::string(entry.window).compare(0, 9, "ButtonTab") == 0)
			{
				GadgetButtonSetText(window, text);
			}
			else
			{
				GadgetStaticTextSetText(window, text);
			}
		}
		if (entry.tooltip != nullptr)
		{
			if (GameWindow *target = optionControl(entry.tooltipTarget))
			{
				target->winSetTooltip(TheGameText->FETCH_OR_SUBSTITUTE((key + "Tooltip").c_str(), entry.tooltip));
			}
		}
	}
}

// The combo boxes that list numbers keep their list, so a position maps back to the value.
static std::map<std::string, std::vector<int>> optionLists;

static std::wstring optionNumber(int value)
{
	return std::to_wstring(value);
}

static std::wstring optionSize(int value)
{
	return value <= 0 ? std::wstring(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineOff", L"Off").str()) : optionNumber(value);
}

static std::wstring optionPercent(int value)
{
	return value == GenOnlineOptionValues::TextScaleAutomatic ? std::wstring(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineAutomatic", L"Automatic").str()) : optionNumber(value) + L"%";
}

static std::wstring optionSeconds(int value)
{
	return optionNumber(value) + L" s";
}

static std::wstring optionFps(int value)
{
	return value >= static_cast<int>(RenderFpsPreset::UncappedFpsValue) ? std::wstring(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineUnlimited", L"Unlimited").str()) : optionNumber(value) + L" FPS";
}

static std::vector<int> optionFpsValues()
{
	std::vector<int> values;
	UnsignedInt fps = RenderFpsPreset::getPrevFpsValue(0);
	values.push_back(static_cast<int>(fps));
	while (fps != RenderFpsPreset::UncappedFpsValue)
	{
		fps = RenderFpsPreset::getNextFpsValue(fps);
		values.push_back(static_cast<int>(fps));
	}
	return values;
}

static void optionFillValues(const char *name, const std::vector<int> &base, int saved, std::wstring (*format)(int))
{
	GameWindow *combo = optionControl(name);
	if (combo == nullptr)
	{
		return;
	}
	const std::vector<int> values = GenOnlineOptionValues::WithSaved(base, saved);
	std::vector<std::wstring> entries;
	for (int value : values)
	{
		entries.push_back(format(value));
	}
	networkFillCombo(combo, entries, GenOnlineOptionValues::IndexOf(values, saved));
	optionLists[name] = values;
}

// A texture filtering entry holds the filter mode times this scale plus the anisotropy level, or 0 for no level.
static const int optionTextureFilterScale = 100;

// bgfx has no anisotropy level, an anisotropic sampler takes the device maximum, so its menu offers one anisotropic entry.
static std::vector<int> optionTextureFilterValues()
{
	const int anisotropic = TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC * optionTextureFilterScale;
	if (!Renderer::Supports_Anisotropy_Level())
	{
		return { TextureFilterClass::TEXTURE_FILTER_BILINEAR * optionTextureFilterScale, TextureFilterClass::TEXTURE_FILTER_TRILINEAR * optionTextureFilterScale, anisotropic };
	}
	return { TextureFilterClass::TEXTURE_FILTER_BILINEAR * optionTextureFilterScale, TextureFilterClass::TEXTURE_FILTER_TRILINEAR * optionTextureFilterScale,
		anisotropic + TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC_2X, anisotropic + TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC_4X,
		anisotropic + TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC_8X, anisotropic + TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC_16X };
}

static int optionTextureFilterSaved(const OptionPreferences &pref)
{
	const int mode = pref.getTextureFilterMode();
	if (!Renderer::Supports_Anisotropy_Level())
	{
		return mode * optionTextureFilterScale;
	}
	const int level = mode == TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC ? static_cast<int>(pref.getTextureAnisotropyLevel()) : 0;
	return mode * optionTextureFilterScale + level;
}

static std::wstring optionTextureFilterName(int value)
{
	const int level = value % optionTextureFilterScale;
	switch (value / optionTextureFilterScale)
	{
	case TextureFilterClass::TEXTURE_FILTER_NONE: return L"None";
	case TextureFilterClass::TEXTURE_FILTER_POINT: return L"Point";
	case TextureFilterClass::TEXTURE_FILTER_BILINEAR: return L"Bilinear";
	case TextureFilterClass::TEXTURE_FILTER_TRILINEAR: return L"Trilinear";
	default: return level > 0 ? L"Anisotropic " + std::to_wstring(level) + L"x" : std::wstring(L"Anisotropic");
	}
}

static int optionComboValue(const char *name, int fallback)
{
	const auto list = optionLists.find(name);
	GameWindow *combo = optionControl(name);
	if (combo == nullptr || list == optionLists.end())
	{
		return fallback;
	}
	Int selected = -1;
	GadgetComboBoxGetSelectedPos(combo, &selected);
	return GenOnlineOptionValues::ValueAt(list->second, selected, fallback);
}

static void optionSelectValue(const char *name, int value)
{
	const auto list = optionLists.find(name);
	GameWindow *combo = optionControl(name);
	if (combo != nullptr && list != optionLists.end())
	{
		GadgetComboBoxSetSelectedPos(combo, GenOnlineOptionValues::IndexOf(list->second, value));
	}
}

static void optionCheck(const std::string &name, Bool checked)
{
	if (GameWindow *check = optionControl(name))
	{
		GadgetCheckBoxSetChecked(check, checked);
	}
}

static Bool optionChecked(const std::string &name, Bool fallback)
{
	GameWindow *check = optionControl(name);
	return check != nullptr ? GadgetCheckBoxIsChecked(check) : fallback;
}

// The windows under a hidden row move up into its place.
static void optionRowCollapse(const char *row, const char *rowAbove)
{
	GameWindow *rowWindow = optionControl(row);
	GameWindow *aboveWindow = optionControl(rowAbove);
	if (rowWindow == nullptr || aboveWindow == nullptr || rowWindow->winGetParent() == nullptr)
	{
		return;
	}
	Int x = 0;
	Int rowY = 0;
	Int aboveY = 0;
	rowWindow->winGetPosition(&x, &rowY);
	aboveWindow->winGetPosition(&x, &aboveY);
	const Int pitch = rowY - aboveY;
	for (GameWindow *window = rowWindow->winGetParent()->winGetChild(); window != nullptr; window = window->winGetNext())
	{
		Int windowX = 0;
		Int windowY = 0;
		window->winGetPosition(&windowX, &windowY);
		if (window != rowWindow && windowY > rowY)
		{
			window->winSetPosition(windowX, windowY - pitch);
		}
	}
}

// Only the bgfx renderer of Zero Hour draws the superweapon effects and the sun shadows, so other builds hide their rows.
static void optionLightingShow()
{
#if RTS_ZEROHOUR
	if (Renderer::Supports_Superweapon_Lighting() && Renderer::Supports_Sun_Shadow_Map())
	{
		return;
	}
#endif
	GameWindow *sunShadows = optionControl("CheckSunShadowsLabel");
	if (sunShadows == nullptr || sunShadows->winIsHidden())
	{
		return;
	}
	for (const char *name : { "CheckSuperweaponEffectsLabel", "CheckSuperweaponEffects", "CheckSunShadowsLabel", "CheckSunShadows" })
	{
		if (GameWindow *window = optionControl(name))
		{
			window->winHide(TRUE);
		}
	}
	optionRowCollapse("CheckSunShadowsLabel", "Check2DShadowsLabel");
}

// Sun shadows replace the 3D and 2D shadows, so their toggles are disabled while it is on and keep their values.
static void optionShadowChecksEnable()
{
	GameWindow *sunShadows = optionControl("CheckSunShadows");
	const Bool sunShadowsOn = sunShadows != nullptr && !sunShadows->winIsHidden() && GadgetCheckBoxIsChecked(sunShadows);
	for (const char *name : { "Check3DShadowsLabel", "Check3DShadows", "Check2DShadowsLabel", "Check2DShadows" })
	{
		if (GameWindow *window = optionControl(name))
		{
			window->winEnable(!sunShadowsOn);
		}
	}
}

// Only the bgfx renderer of Zero Hour has the FXAA and sharpen passes, so other builds hide their rows.
static void optionPostEffectsShow()
{
#if RTS_ZEROHOUR
	if (Renderer::Supports_Scene_Post_Process())
	{
		return;
	}
#endif
	for (const char *name : { "CheckFxaaLabel", "CheckFxaa", "CheckSharpenLabel", "CheckSharpen" })
	{
		if (GameWindow *window = optionControl(name))
		{
			window->winHide(TRUE);
		}
	}
}

// A slider shows a value clamped to its range. The value from the file is kept unless the player moves the slider.
struct OptionSlider
{
	const char *window;
	Int shownPosition;
	Int savedValue;
};

static OptionSlider optionSliders[] =
{
	{ "SliderTransitionSpeed", 0, 0 },
	{ "SliderMoneyVolume", 0, 0 },
	{ "SliderCameraRotate", 0, 0 },
	{ "SliderCameraPitch", 0, 0 },
	{ "SliderCameraZoom", 0, 0 },
};

static OptionSlider &optionSlider(const char *name)
{
	for (OptionSlider &slider : optionSliders)
	{
		if (std::string(slider.window) == name)
		{
			return slider;
		}
	}
	return optionSliders[0];
}

static void optionSliderShow(const char *name, Int value, Int minimum, Int maximum)
{
	GameWindow *slider = optionControl(name);
	if (slider == nullptr)
	{
		return;
	}
	OptionSlider &memo = optionSlider(name);
	TheWindowManager->winSendSystemMsg(slider, GSM_SET_MIN_MAX, minimum, maximum);
	memo.shownPosition = std::clamp<Int>(value, minimum, maximum);
	memo.savedValue = value;
	GadgetSliderSetPosition(slider, memo.shownPosition);
}

static Int optionSliderValue(const char *name, Int fallback)
{
	GameWindow *slider = optionControl(name);
	if (slider == nullptr)
	{
		return fallback;
	}
	const OptionSlider &memo = optionSlider(name);
	const Int position = GadgetSliderGetPosition(slider);
	return position == memo.shownPosition ? memo.savedValue : position;
}

static const Int optionSpeedMinimum = 10;
static const Int optionSpeedMaximum = 50;
static const Real optionDefaultTransitionSpeed = 2.5f;
static const Int optionDefaultFontSize = 8;

// The Options.ini check boxes. The getter gives the saved value and the default is what the getter falls back to.
struct OptionPrefCheck
{
	const char *window;
	const char *key;
	Bool (OptionPreferences::*read)() const;
	Bool defaultValue;
};

static const OptionPrefCheck optionPrefChecks[] =
{
	{ "CheckCursorFullscreenGame", "CursorCaptureEnabledInFullscreenGame", &OptionPreferences::getCursorCaptureEnabledInFullscreenGame, (CursorCaptureMode_Default & CursorCaptureMode_EnabledInFullscreenGame) != 0 },
	{ "CheckCursorFullscreenMenu", "CursorCaptureEnabledInFullscreenMenu", &OptionPreferences::getCursorCaptureEnabledInFullscreenMenu, (CursorCaptureMode_Default & CursorCaptureMode_EnabledInFullscreenMenu) != 0 },
	{ "CheckCursorWindowedGame", "CursorCaptureEnabledInWindowedGame", &OptionPreferences::getCursorCaptureEnabledInWindowedGame, (CursorCaptureMode_Default & CursorCaptureMode_EnabledInWindowedGame) != 0 },
	{ "CheckCursorWindowedMenu", "CursorCaptureEnabledInWindowedMenu", &OptionPreferences::getCursorCaptureEnabledInWindowedMenu, (CursorCaptureMode_Default & CursorCaptureMode_EnabledInWindowedMenu) != 0 },
	{ "CheckEdgeScrollFullscreen", "ScreenEdgeScrollEnabledInFullscreenApp", &OptionPreferences::getScreenEdgeScrollEnabledInFullscreenApp, (ScreenEdgeScrollMode_Default & ScreenEdgeScrollMode_EnabledInFullscreenApp) != 0 },
	{ "CheckEdgeScrollWindowed", "ScreenEdgeScrollEnabledInWindowedApp", &OptionPreferences::getScreenEdgeScrollEnabledInWindowedApp, (ScreenEdgeScrollMode_Default & ScreenEdgeScrollMode_EnabledInWindowedApp) != 0 },
	{ "CheckRightMouseScroll", "UseRightMouseScrollWithAlternateMouse", &OptionPreferences::getRightMouseScrollWithAlternateMouseEnabled, FALSE },
	{ "CheckPlayerObserver", "PlayerObserverEnabled", &OptionPreferences::getPlayerObserverEnabled, TRUE },
	{ "CheckMoneyPerMinute", "ShowMoneyPerMinute", &OptionPreferences::getShowMoneyPerMinute, FALSE },
	{ "CheckArchiveReplays", "ArchiveReplays", &OptionPreferences::getArchiveReplaysEnabled, FALSE },
};

// The Options.ini font size keys of the readouts in game, with the combo box of each.
struct OptionFontSize
{
	const char *window;
	const char *key;
	Int (OptionPreferences::*read)();
};

static const OptionFontSize optionFontSizes[] =
{
	{ "ComboBoxFontFps", "RenderFpsFontSize", &OptionPreferences::getRenderFpsFontSize },
	{ "ComboBoxFontLatency", "NetworkLatencyFontSize", &OptionPreferences::getNetworkLatencyFontSize },
	{ "ComboBoxFontSystemTime", "SystemTimeFontSize", &OptionPreferences::getSystemTimeFontSize },
	{ "ComboBoxFontGameTime", "GameTimeFontSize", &OptionPreferences::getGameTimeFontSize },
	{ "ComboBoxFontPlayerList", "PlayerInfoListFontSize", &OptionPreferences::getPlayerInfoListFontSize },
};

// The friend notification rows, the check boxes are Check<row>Menus and Check<row>Game.
static const char *const optionFriendRows[] = { "FriendOnline", "FriendOffline", "RequestAccepted", "RequestReceived" };

static Bool optionFriendValue(Int row, Bool menus)
{
	GenOnlineSettings &settings = GenOnlineServicesManager::Settings;
	switch (row)
	{
	case 0: return menus ? settings.Social_Notifications_FriendComesOnline_Menus() : settings.Social_Notifications_FriendComesOnline_Gameplay();
	case 1: return menus ? settings.Social_Notifications_FriendGoesOffline_Menus() : settings.Social_Notifications_FriendGoesOffline_Gameplay();
	case 2: return menus ? settings.Social_Notifications_PlayerAcceptsRequest_Menus() : settings.Social_Notifications_PlayerAcceptsRequest_Gameplay();
	default: return menus ? settings.Social_Notifications_PlayerSendsRequest_Menus() : settings.Social_Notifications_PlayerSendsRequest_Gameplay();
	}
}

static Bool optionFriendDefault(Int, Bool)
{
	return TRUE;
}

static std::string optionFriendCheck(Int row, Bool menus)
{
	return std::string("Check") + optionFriendRows[row] + (menus ? "Menus" : "Game");
}

static void optionFriendsShow(Bool (*value)(Int, Bool))
{
	for (Int row = 0; row < 4; ++row)
	{
		optionCheck(optionFriendCheck(row, TRUE), value(row, TRUE));
		optionCheck(optionFriendCheck(row, FALSE), value(row, FALSE));
	}
}

static Int optionCameraFactor(Real real)
{
	return GenOnlineClientOptions::ClampCameraFactor(real * 100.0);
}

static Int optionMoneyVolumeValue(OptionPreferences &pref)
{
	return static_cast<Int>(std::lround(pref.getMoneyTransactionVolume()));
}

static Int optionTransitionSpeedPosition(Real speed)
{
	return static_cast<Int>(std::lround(speed * 10.0f));
}

extern HWND ApplicationHWnd;

static void optionDisplayTipsShow();

// The entries of the display mode combo box.
enum OptionDisplayMode
{
	OptionDisplayMode_Fullscreen,
	OptionDisplayMode_Borderless,
	OptionDisplayMode_Windowed,
};

// The entries of the aspect ratio combo box.
static const Real optionAspectRatios[] = { 4.0f / 3.0f, 16.0f / 9.0f, 16.0f / 10.0f };

static Int optionDisplayModeShown = OptionDisplayMode_Fullscreen;
// Upstream locks the resolution in a match and while logged in.
static Bool optionResolutionChangeable = FALSE;

static Int optionDisplayModeOf(Bool windowed, Bool borderless)
{
	if (windowed)
	{
		return OptionDisplayMode_Windowed;
	}
	return borderless ? OptionDisplayMode_Borderless : OptionDisplayMode_Fullscreen;
}

static Int optionAspectRatioOf(Int width, Int height)
{
	const Real ratio = static_cast<Real>(width) / static_cast<Real>(height);
	Int closest = 0;
	for (Int i = 1; i < static_cast<Int>(sizeof(optionAspectRatios) / sizeof(optionAspectRatios[0])); ++i)
	{
		if (std::fabs(optionAspectRatios[i] - ratio) < std::fabs(optionAspectRatios[closest] - ratio))
		{
			closest = i;
		}
	}
	return closest;
}

static void optionDesktopSize(Int &width, Int &height)
{
#if defined(SAGE_USE_SDL3)
	// The GetMonitorInfo shim off Windows always reports 1920x1080. The SDL display mode list ends at the
	// desktop size, so its largest entry is the desktop.
	width = 0;
	height = 0;
	for (Int mode = 0; mode < TheDisplay->getDisplayModeCount(); ++mode)
	{
		Int xres = 0;
		Int yres = 0;
		Int bitDepth = 0;
		TheDisplay->getDisplayModeDescription(mode, &xres, &yres, &bitDepth);
		if (xres * yres > width * height)
		{
			width = xres;
			height = yres;
		}
	}
	if (width > 0 && height > 0)
	{
		return;
	}
#endif
	MONITORINFO monitor = {sizeof(MONITORINFO)};
	::GetMonitorInfo(::MonitorFromWindow(ApplicationHWnd, MONITOR_DEFAULTTOPRIMARY), &monitor);
	width = monitor.rcMonitor.right - monitor.rcMonitor.left;
	height = monitor.rcMonitor.bottom - monitor.rcMonitor.top;
}

// Each entry carries its display mode index for the resolution change of the options menu, and -1 for a resolution that is no display mode.
static void optionResolutionFill(Int aspect, Int width, Int height)
{
	GameWindow *combo = optionControl("ComboBoxResolution");
	if (combo == nullptr)
	{
		return;
	}
	const Color white = GameMakeColor(255, 255, 255, 255);
	GadgetComboBoxReset(combo);
	Int selected = -1;
	for (Int mode = 0; mode < TheDisplay->getDisplayModeCount(); ++mode)
	{
		Int xres = 0;
		Int yres = 0;
		Int bitDepth = 0;
		TheDisplay->getDisplayModeDescription(mode, &xres, &yres, &bitDepth);
		const Bool current = xres == width && yres == height;
		if (optionAspectRatioOf(xres, yres) != aspect && !current)
		{
			continue;
		}
		UnicodeString text;
		text.format(L"%d x %d", xres, yres);
		const Int entry = GadgetComboBoxAddEntry(combo, text, white);
		GadgetComboBoxSetItemData(combo, entry, reinterpret_cast<void *>(static_cast<intptr_t>(mode)));
		if (current)
		{
			selected = entry;
		}
	}
	if (selected < 0)
	{
		UnicodeString text;
		text.format(L"%d x %d", width, height);
		selected = GadgetComboBoxAddEntry(combo, text, white);
		GadgetComboBoxSetItemData(combo, selected, reinterpret_cast<void *>(static_cast<intptr_t>(-1)));
	}
	GadgetComboBoxSetSelectedPos(combo, selected);
}

// Accept applies only the selected resolution, so a new aspect ratio selects its display mode closest in height to the current one.
static void optionResolutionOfRatio(Int aspect, Int &width, Int &height)
{
	if (optionAspectRatioOf(width, height) == aspect)
	{
		return;
	}
	const Int currentHeight = height;
	Int bestDistance = -1;
	for (Int mode = 0; mode < TheDisplay->getDisplayModeCount(); ++mode)
	{
		Int xres = 0;
		Int yres = 0;
		Int bitDepth = 0;
		TheDisplay->getDisplayModeDescription(mode, &xres, &yres, &bitDepth);
		if (optionAspectRatioOf(xres, yres) != aspect)
		{
			continue;
		}
		const Int distance = std::abs(yres - currentHeight);
		if (bestDistance < 0 || distance < bestDistance || (distance == bestDistance && yres > height))
		{
			bestDistance = distance;
			width = xres;
			height = yres;
		}
	}
}

// Borderless runs at the desktop resolution, so it shows that resolution and locks the aspect ratio and resolution boxes.
static void optionDisplayModeShow(Int mode)
{
	OptionUpdateScope scope;
	GameWindow *aspect = optionControl("ComboBoxAspectRatio");
	GameWindow *resolution = optionControl("ComboBoxResolution");
	if (mode == OptionDisplayMode_Borderless)
	{
		Int width = 0;
		Int height = 0;
		optionDesktopSize(width, height);
		const Int ratio = optionAspectRatioOf(width, height);
		if (aspect != nullptr)
		{
			GadgetComboBoxSetSelectedPos(aspect, ratio);
		}
		optionResolutionFill(ratio, width, height);
	}
	const Bool changeable = optionResolutionChangeable && mode != OptionDisplayMode_Borderless;
	if (aspect != nullptr)
	{
		aspect->winEnable(changeable);
	}
	if (resolution != nullptr)
	{
		resolution->winEnable(changeable);
	}
}

static void optionAspectRatioInit()
{
	const Int ratio = optionAspectRatioOf(TheDisplay->getWidth(), TheDisplay->getHeight());
	networkFillCombo(optionControl("ComboBoxAspectRatio"), { L"4:3", L"16:9", L"16:10" }, ratio);
	optionResolutionFill(ratio, TheDisplay->getWidth(), TheDisplay->getHeight());
	GameWindow *resolution = optionControl("ComboBoxResolution");
	optionResolutionChangeable = resolution != nullptr && resolution->winGetEnabled();
	optionDisplayModeShow(optionDisplayModeShown);
}

// The display reads the fullscreen mode from the settings, so a failed change puts the old settings back.
static void optionDisplayModeApply(Int mode)
{
	GenOnlineSettings &settings = GenOnlineServicesManager::Settings;
	const Bool oldWindowed = TheGlobalData->m_windowed;
	const Bool oldBorderless = settings.Render_UseBorderless();
	const Bool windowed = mode == OptionDisplayMode_Windowed;
	settings.Display_SetWindowed(windowed);
	if (!windowed)
	{
		settings.Render_SetBorderless(mode == OptionDisplayMode_Borderless);
	}
	TheWritableGlobalData->m_windowed = windowed;
	if (!TheDisplay->setDisplayMode(TheDisplay->getWidth(), TheDisplay->getHeight(), TheDisplay->getBitDepth(), windowed))
	{
		TheWritableGlobalData->m_windowed = oldWindowed;
		settings.Display_SetWindowed(oldWindowed);
		settings.Render_SetBorderless(oldBorderless);
		return;
	}
	// The resolution change of the options menu skips a locked box, so the desktop resolution of borderless needs it unlocked.
	GameWindow *resolution = optionControl("ComboBoxResolution");
	if (mode == OptionDisplayMode_Borderless && optionResolutionChangeable && resolution != nullptr)
	{
		resolution->winEnable(TRUE);
	}
}

// The entries of the renderer combo box, only the backends this exe has.
static std::vector<GenOnlineRenderBackend> optionRenderers;
static GenOnlineRenderBackend optionRendererShown = GenOnlineRenderBackends::Default;

static UnicodeString optionRendererName(GenOnlineRenderBackend backend)
{
	switch (backend)
	{
	case GenOnlineRenderBackend::D3D8:
		return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineRendererD3D8", L"Direct3D 8");
	case GenOnlineRenderBackend::Bgfx:
		return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineRendererBgfx", L"bgfx");
	case GenOnlineRenderBackend::D3D9Ex:
	default:
		return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineRendererD3D9Ex", L"Direct3D 9Ex");
	}
}

static void optionRendererSelect(GenOnlineRenderBackend backend)
{
	GameWindow *combo = optionControl("ComboBoxRenderer");
	if (combo == nullptr)
	{
		return;
	}
	for (size_t i = 0; i < optionRenderers.size(); ++i)
	{
		if (optionRenderers[i] == backend)
		{
			GadgetComboBoxSetSelectedPos(combo, static_cast<Int>(i));
		}
	}
}

// The row shows the backend this exe runs, so a stored backend the exe lacks stays stored until the player picks another one.
static void optionRendererInit()
{
	optionRenderers.clear();
	for (GenOnlineRenderBackend backend : { GenOnlineRenderBackend::D3D9Ex, GenOnlineRenderBackend::Bgfx })
	{
		if (GenOnlineSettings::Render_Backend_Available(backend))
		{
			optionRenderers.push_back(backend);
		}
	}
	optionRendererShown = GenOnlineServicesManager::Settings.Render_RunningBackend();
	// Direct3D 8 fails to start on many systems, so the row lists it only while a hand edited setting runs it.
	if (std::find(optionRenderers.begin(), optionRenderers.end(), optionRendererShown) == optionRenderers.end())
	{
		optionRenderers.push_back(optionRendererShown);
	}
	std::vector<std::wstring> names;
	for (GenOnlineRenderBackend backend : optionRenderers)
	{
		names.push_back(optionRendererName(backend).str());
	}
	GameWindow *combo = optionControl("ComboBoxRenderer");
	networkFillCombo(combo, names, 0);
	optionRendererSelect(optionRendererShown);
	if (combo != nullptr)
	{
		combo->winEnable(optionRenderers.size() > 1);
	}
}

// Returns true when the player picked another backend, which is stored for the next start.
static Bool optionRendererAccept()
{
	GameWindow *combo = optionControl("ComboBoxRenderer");
	if (combo == nullptr)
	{
		return FALSE;
	}
	Int selected = -1;
	GadgetComboBoxGetSelectedPos(combo, &selected);
	if (selected < 0 || selected >= static_cast<Int>(optionRenderers.size()) || optionRenderers[selected] == optionRendererShown)
	{
		return FALSE;
	}
	optionRendererShown = optionRenderers[selected];
	GenOnlineServicesManager::Settings.Render_SetBackend(optionRendererShown);
	return TRUE;
}

static void optionRestartNow()
{
	GenOnlineRelaunch::requestRelaunch();
}

// A restart in a match would leave it, so only the menus offer one, and only a launcher that sets launcher.relaunch starts the game again.
static void optionRendererRestartAsk()
{
	const UnicodeString title = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineRendererTitle", L"Renderer");
	const Bool inMatch = TheGameLogic != nullptr && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	if (GenOnlineServicesManager::Settings.Launcher_Relaunch() && !inMatch)
	{
		MessageBoxYesNo(title, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineRendererRestartNow", L"The new renderer starts with the next start of the game. Restart the game now?"),
			optionRestartNow, nullptr);
	}
	else
	{
		MessageBoxOk(title, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineRendererRestartLater", L"The new renderer starts with the next start of the game. Close the game and start it again to use it."), nullptr);
	}
}

static void optionValuesInit(OptionPreferences &pref)
{
	GenOnlineSettings &settings = GenOnlineServicesManager::Settings;

	optionDisplayModeShown = optionDisplayModeOf(settings.Display_HasWindowed() ? settings.Display_Windowed() : TheGlobalData->m_windowed, settings.Render_UseBorderless());
	networkFillCombo(optionControl("ComboBoxDisplayMode"), {
		TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineFullscreen", L"Fullscreen").str(),
		TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineBorderless", L"Borderless").str(),
		TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineWindowed", L"Windowed").str() },
		optionDisplayModeShown);
	optionAspectRatioInit();
	optionSliderShow("SliderTransitionSpeed", optionTransitionSpeedPosition(pref.getGameWindowTransitionSpeedMultiplier()), optionSpeedMinimum, optionSpeedMaximum);
	optionFillValues("ComboBoxFpsLimit", optionFpsValues(), settings.Graphics_GetFPSLimit(), optionFps);
	optionFillValues("ComboBoxTextureFilter", optionTextureFilterValues(), optionTextureFilterSaved(pref), optionTextureFilterName);
	optionCheck("CheckAdaptiveQuality", settings.Graphics_AdaptiveQuality());
	optionCheck("CheckSuperweaponEffects", settings.Graphics_SuperweaponEffects());
	optionCheck("CheckSunShadows", settings.Graphics_SunShadows());
	optionLightingShow();
	optionShadowChecksEnable();
	optionCheck("CheckFxaa", settings.Graphics_Fxaa());
	optionCheck("CheckSharpen", settings.Graphics_Sharpen());
	optionPostEffectsShow();
	optionCheck("CheckVSync", settings.Graphics_VSync());
	optionRendererInit();
	optionDisplayTipsShow();
	optionFillValues("ComboBoxJpegQuality", GenOnlineOptionValues::JpegQualities(), pref.getJpegQuality(), optionNumber);

	for (const OptionPrefCheck &check : optionPrefChecks)
	{
		optionCheck(check.window, (pref.*check.read)());
	}
	optionSliderShow("SliderMoneyVolume", optionMoneyVolumeValue(pref), 0, 100);
	optionSliderShow("SliderCameraRotate", optionCameraFactor(settings.Camera_GetRotateFactor()), 0, 100);
	optionSliderShow("SliderCameraPitch", optionCameraFactor(settings.Camera_GetPitchFactor()), 0, 100);
	optionSliderShow("SliderCameraZoom", optionCameraFactor(settings.Camera_GetZoomFactor()), 0, 100);

	const Real scale = pref.getResolutionFontAdjustment();
	optionFillValues("ComboBoxTextScale", GenOnlineOptionValues::TextScalePercents(), scale < 0.0f ? GenOnlineOptionValues::TextScaleAutomatic : static_cast<int>(std::lround(scale * 100.0f)), optionPercent);
	for (const OptionFontSize &font : optionFontSizes)
	{
		optionFillValues(font.window, GenOnlineOptionValues::HudFontSizes(), (pref.*font.read)(), optionSize);
	}
	optionFillValues("ComboBoxFontObserverStats", GenOnlineOptionValues::ObserverFontSizes(), settings.Observer_GetStatsFontSize(), optionSize);
	optionFillValues("ComboBoxFontObserverNotes", GenOnlineOptionValues::ObserverFontSizes(), settings.Observer_GetNotificationFontSize(), optionSize);
	optionFillValues("ComboBoxChatFade", GenOnlineOptionValues::ChatFadeSeconds(), settings.GetChatLifeSeconds(), optionSeconds);
	optionCheck("CheckObserverPowerUsed", settings.Observer_NotificationSpecialPowerUsage());
	optionCheck("CheckObserverPowerBought", settings.Observer_NotificationSpecialPowerPurchase());
	optionCheck("CheckObserverMilestone", settings.Observer_NotificationMilestone());
	optionFriendsShow(optionFriendValue);
}

// A preset shows its values in the toggles and sliders of the graphics page, changing one of them makes the detail level Custom.
static const char *const optionGraphicsChecks[] =
{
	"Check3DShadows", "Check2DShadows", "CheckCloudShadows", "CheckGroundLighting", "CheckSmoothWater", "CheckBehindBuilding",
	"CheckShowProps", "CheckExtraAnimations", "CheckNoDynamicLOD", "CheckHeatEffects",
};

static const char *const optionGraphicsSliders[] = { "LowResSlider", "ParticleCapSlider" };

// The custom graphics values apply live, only the preset combo stays locked in a match as in retail.
static void optionGraphicsInit()
{
	if (GameWindow *advanced = optionControl("WinAdvancedDisplayOptions"))
	{
		advanced->winHide(FALSE);
	}
}

static void optionShowPreset(Int level)
{
	if (level < STATIC_GAME_LOD_FIRST || level > STATIC_GAME_LOD_LAST)
	{
		return;
	}
	OptionUpdateScope scope;
	const StaticGameLODInfo &info = TheGameLODManager->m_staticGameLODInfo[level];
	optionCheck("Check3DShadows", info.m_useShadowVolumes);
	optionCheck("Check2DShadows", info.m_useShadowDecals);
	optionCheck("CheckCloudShadows", info.m_useCloudMap);
	optionCheck("CheckGroundLighting", info.m_useLightMap);
	optionCheck("CheckSmoothWater", info.m_showSoftWaterEdge);
	optionCheck("CheckShowProps", info.m_useTrees);
	optionCheck("CheckExtraAnimations", info.m_useBuildupScaffolds);
	optionCheck("CheckNoDynamicLOD", !info.m_enableDynamicLOD);
#if RTS_ZEROHOUR
	optionCheck("CheckHeatEffects", info.m_useHeatEffects);
#endif
	if (GameWindow *texture = optionControl("LowResSlider"))
	{
		GadgetSliderSetPosition(texture, 2 - TheGameLODManager->getLevelTextureReduction(static_cast<StaticGameLODLevel>(level)));
	}
	if (GameWindow *particles = optionControl("ParticleCapSlider"))
	{
		GadgetSliderSetPosition(particles, info.m_maxParticleCount);
	}
}

static void optionSetDetailCustom()
{
	GameWindow *detail = optionControl("ComboBoxDetail");
	if (detail == nullptr)
	{
		return;
	}
	OptionUpdateScope scope;
	GadgetComboBoxSetSelectedPos(detail, STATIC_GAME_LOD_CUSTOM);
}

static Bool optionIsOneOf(GameWindow *control, const char *const *names, size_t count)
{
	for (size_t i = 0; i < count; ++i)
	{
		if (isNetworkControl(control, (std::string("OptionsMenu.wnd:") + names[i]).c_str()))
		{
			return TRUE;
		}
	}
	return FALSE;
}

static void optionDefaults()
{
	OptionUpdateScope scope;
	optionSliderShow("SliderTransitionSpeed", optionTransitionSpeedPosition(optionDefaultTransitionSpeed), optionSpeedMinimum, optionSpeedMaximum);
	optionSelectValue("ComboBoxFpsLimit", 60);
	// The defaults of the options menu pick 800 x 600 by its place in the full list, which the filtered list puts back.
	Int mode = OptionDisplayMode_Fullscreen;
	if (GameWindow *display = optionControl("ComboBoxDisplayMode"))
	{
		GadgetComboBoxGetSelectedPos(display, &mode);
	}
	if (mode != OptionDisplayMode_Borderless && optionResolutionChangeable)
	{
		const Int ratio = optionAspectRatioOf(DEFAULT_DISPLAY_WIDTH, DEFAULT_DISPLAY_HEIGHT);
		if (GameWindow *aspect = optionControl("ComboBoxAspectRatio"))
		{
			GadgetComboBoxSetSelectedPos(aspect, ratio);
		}
		optionResolutionFill(ratio, DEFAULT_DISPLAY_WIDTH, DEFAULT_DISPLAY_HEIGHT);
	}
	else
	{
		optionResolutionFill(optionAspectRatioOf(TheDisplay->getWidth(), TheDisplay->getHeight()), TheDisplay->getWidth(), TheDisplay->getHeight());
		optionDisplayModeShow(mode);
	}
	optionRendererSelect(GenOnlineRenderBackends::Running(GenOnlineRenderBackends::Default));
	optionCheck("CheckAdaptiveQuality", TRUE);
	optionCheck("CheckSuperweaponEffects", FALSE);
	optionCheck("CheckSunShadows", FALSE);
	optionShadowChecksEnable();
	optionCheck("CheckFxaa", FALSE);
	optionCheck("CheckSharpen", FALSE);
	optionCheck("CheckVSync", GenOnlineClientOptions::VSyncDefault);
	optionDisplayTipsShow();
	optionSelectValue("ComboBoxJpegQuality", DEFAULT_JPEG_QUALITY);
	optionSelectValue("ComboBoxTextureFilter", TextureFilterClass::TEXTURE_FILTER_BILINEAR * optionTextureFilterScale);
	for (const OptionPrefCheck &check : optionPrefChecks)
	{
		optionCheck(check.window, check.defaultValue);
	}
	optionSliderShow("SliderMoneyVolume", static_cast<Int>(std::lround(TheAudio->getAudioSettings()->m_defaultMoneyTransactionVolume * 100.0f)), 0, 100);
	optionSliderShow("SliderCameraRotate", GenOnlineClientOptions::CameraFactorDefault, 0, 100);
	optionSliderShow("SliderCameraPitch", GenOnlineClientOptions::CameraFactorDefault, 0, 100);
	optionSliderShow("SliderCameraZoom", GenOnlineClientOptions::CameraFactorDefault, 0, 100);
	optionSelectValue("ComboBoxTextScale", GenOnlineOptionValues::TextScaleAutomatic);
	for (const OptionFontSize &font : optionFontSizes)
	{
		optionSelectValue(font.window, optionDefaultFontSize);
	}
	optionSelectValue("ComboBoxFontObserverStats", GenOnlineClientOptions::ObserverStatsFontSizeDefault);
	optionSelectValue("ComboBoxFontObserverNotes", GenOnlineClientOptions::ObserverNotificationFontSizeDefault);
	optionSelectValue("ComboBoxChatFade", 30);
	optionCheck("CheckObserverPowerUsed", GenOnlineClientOptions::ObserverNotificationDefault);
	optionCheck("CheckObserverPowerBought", GenOnlineClientOptions::ObserverNotificationDefault);
	optionCheck("CheckObserverMilestone", GenOnlineClientOptions::ObserverNotificationDefault);
	optionFriendsShow(optionFriendDefault);
}

static void optionSetKey(OptionPreferences &pref, const char *key, const std::string &value)
{
	pref[key] = value.c_str();
}

static void optionFrameRateApply(int fps)
{
	GenOnlineSettings &settings = GenOnlineServicesManager::Settings;
	if (fps == settings.Graphics_GetFPSLimit())
	{
		return;
	}
	TheFramePacer->setFramesPerSecondLimit(fps);
	TheWritableGlobalData->m_useFpsLimit = (fps != static_cast<int>(RenderFpsPreset::UncappedFpsValue));
	TheFramePacer->keepPlayerFramesPerSecondLimit();
	settings.Graphics_SetFPS(fps, TheWritableGlobalData->m_useFpsLimit);
}

// The options menu saves the antialiasing level from the same combo box, and the mode change applies it to the running device.
static void optionAntiAliasingApply()
{
	GameWindow *combo = optionControl("ComboBoxAntiAliasing");
	if (combo == nullptr)
	{
		return;
	}
	Int index = -1;
	GadgetComboBoxGetSelectedPos(combo, &index);
	if (index < 0)
	{
		return;
	}
	const UnsignedInt level = index > 0 ? 1u << index : 0u;
	const UnsignedInt oldLevel = TheGlobalData->m_antiAliasLevel;
	if (level == oldLevel)
	{
		return;
	}
	TheWritableGlobalData->m_antiAliasLevel = level;
	if (!TheDisplay->setDisplayMode(TheDisplay->getWidth(), TheDisplay->getHeight(), TheDisplay->getBitDepth(), TheGlobalData->m_windowed))
	{
		TheWritableGlobalData->m_antiAliasLevel = oldLevel;
	}
}

// The display reads the vsync setting at every mode change, so the same mode applies it to the running device.
static void optionVSyncApply(Bool vsync)
{
	GenOnlineSettings &settings = GenOnlineServicesManager::Settings;
	if (vsync == settings.Graphics_VSync())
	{
		return;
	}
	settings.Graphics_SetVSync(vsync);
	if (!TheDisplay->setDisplayMode(TheDisplay->getWidth(), TheDisplay->getHeight(), TheDisplay->getBitDepth(), TheGlobalData->m_windowed))
	{
		settings.Graphics_SetVSync(!vsync);
	}
}

// The filter tables apply at every texture bind, so the new filtering shows at once on both renderers.
static void optionTextureFilterApply(OptionPreferences &pref, int value)
{
	const int mode = value / optionTextureFilterScale;
	int level = value % optionTextureFilterScale;
	if (!Renderer::Supports_Anisotropy_Level() && mode == TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC)
	{
		level = TextureFilterClass::TEXTURE_FILTER_ANISOTROPIC_16X;
	}
	if (mode < TextureFilterClass::TEXTURE_FILTER_NONE || mode >= TextureFilterClass::TEXTURE_FILTER_COUNT)
	{
		return;
	}
	optionSetKey(pref, "TextureFilter", TextureFilterClass::TextureFilterModeString[mode]);
	if (level > 0)
	{
		optionSetKey(pref, "AnisotropyLevel", std::to_string(level));
		TheWritableGlobalData->m_textureAnisotropyLevel = level;
		WW3D::Set_Anisotropy_Level(level);
	}
	TheWritableGlobalData->m_textureFilteringMode = mode;
	WW3D::Set_Texture_Filter(mode);
}

// The Options.ini values are written to the preferences, saveOptions of the menu applies them and the file is written after it.
static void optionPrefsAccept(OptionPreferences &pref)
{
	if (optionControl("SliderTransitionSpeed") != nullptr)
	{
		const Int position = optionSliderValue("SliderTransitionSpeed", optionTransitionSpeedPosition(pref.getGameWindowTransitionSpeedMultiplier()));
		optionSetKey(pref, "GameWindowTransitionSpeedMultiplier", std::to_string(position / 10.0));
	}
	if (optionControl("ComboBoxJpegQuality") != nullptr)
	{
		optionSetKey(pref, "JpegQuality", std::to_string(optionComboValue("ComboBoxJpegQuality", pref.getJpegQuality())));
	}
	if (optionControl("ComboBoxTextureFilter") != nullptr)
	{
		optionTextureFilterApply(pref, optionComboValue("ComboBoxTextureFilter", optionTextureFilterSaved(pref)));
	}
	for (const OptionPrefCheck &check : optionPrefChecks)
	{
		if (optionControl(check.window) != nullptr)
		{
			pref[check.key] = optionChecked(check.window, (pref.*check.read)()) ? "yes" : "no";
		}
	}
	if (optionControl("SliderMoneyVolume") != nullptr)
	{
		optionSetKey(pref, "MoneyTransactionVolume", std::to_string(optionSliderValue("SliderMoneyVolume", optionMoneyVolumeValue(pref))));
	}
	if (optionControl("ComboBoxTextScale") != nullptr)
	{
		const int scale = optionComboValue("ComboBoxTextScale", GenOnlineOptionValues::TextScaleAutomatic);
		optionSetKey(pref, "ResolutionFontAdjustment", std::to_string(scale == GenOnlineOptionValues::TextScaleAutomatic ? -100 : scale));
	}
	for (const OptionFontSize &font : optionFontSizes)
	{
		if (optionControl(font.window) != nullptr)
		{
			optionSetKey(pref, font.key, std::to_string(optionComboValue(font.window, (pref.*font.read)())));
		}
	}
}

// The settings.client.json values are assigned together and saved once.
static void optionSettingsAccept()
{
	GenOnlineSettings &settings = GenOnlineServicesManager::Settings;
	const int statsFontSize = settings.Observer_GetStatsFontSize();
	const int notificationFontSize = settings.Observer_GetNotificationFontSize();

	if (GameWindow *mode = optionControl("ComboBoxDisplayMode"))
	{
		Int selected = OptionDisplayMode_Fullscreen;
		GadgetComboBoxGetSelectedPos(mode, &selected);
		if (selected != optionDisplayModeShown && selected >= OptionDisplayMode_Fullscreen && selected <= OptionDisplayMode_Windowed)
		{
			optionDisplayModeApply(selected);
		}
	}
	if (optionControl("ComboBoxFpsLimit") != nullptr)
	{
		optionFrameRateApply(optionComboValue("ComboBoxFpsLimit", settings.Graphics_GetFPSLimit()));
	}
	settings.Graphics_SetAdaptiveQuality(optionChecked("CheckAdaptiveQuality", settings.Graphics_AdaptiveQuality()));
	settings.Graphics_SetSuperweaponEffects(optionChecked("CheckSuperweaponEffects", settings.Graphics_SuperweaponEffects()));
	settings.Graphics_SetSunShadows(optionChecked("CheckSunShadows", settings.Graphics_SunShadows()));
	settings.Graphics_SetFxaa(optionChecked("CheckFxaa", settings.Graphics_Fxaa()));
	settings.Graphics_SetSharpen(optionChecked("CheckSharpen", settings.Graphics_Sharpen()));
	optionVSyncApply(optionChecked("CheckVSync", settings.Graphics_VSync()));
	optionAntiAliasingApply();
	settings.Camera_SetFactors(
		optionSliderValue("SliderCameraRotate", optionCameraFactor(settings.Camera_GetRotateFactor())),
		optionSliderValue("SliderCameraPitch", optionCameraFactor(settings.Camera_GetPitchFactor())),
		optionSliderValue("SliderCameraZoom", optionCameraFactor(settings.Camera_GetZoomFactor())));
	settings.Chat_SetLifeSeconds(optionComboValue("ComboBoxChatFade", settings.GetChatLifeSeconds()));
	settings.Observer_SetStatsFontSize(optionComboValue("ComboBoxFontObserverStats", statsFontSize));
	settings.Observer_SetNotificationFontSize(optionComboValue("ComboBoxFontObserverNotes", notificationFontSize));
	settings.Observer_SetNotifications(
		optionChecked("CheckObserverPowerUsed", settings.Observer_NotificationSpecialPowerUsage()),
		optionChecked("CheckObserverPowerBought", settings.Observer_NotificationSpecialPowerPurchase()),
		optionChecked("CheckObserverMilestone", settings.Observer_NotificationMilestone()));
	settings.Social_SetFriendComesOnline(optionChecked(optionFriendCheck(0, TRUE), optionFriendValue(0, TRUE)), optionChecked(optionFriendCheck(0, FALSE), optionFriendValue(0, FALSE)));
	settings.Social_SetFriendGoesOffline(optionChecked(optionFriendCheck(1, TRUE), optionFriendValue(1, TRUE)), optionChecked(optionFriendCheck(1, FALSE), optionFriendValue(1, FALSE)));
	settings.Social_SetPlayerAcceptsRequest(optionChecked(optionFriendCheck(2, TRUE), optionFriendValue(2, TRUE)), optionChecked(optionFriendCheck(2, FALSE), optionFriendValue(2, FALSE)));
	settings.Social_SetPlayerSendsRequest(optionChecked(optionFriendCheck(3, TRUE), optionFriendValue(3, TRUE)), optionChecked(optionFriendCheck(3, FALSE), optionFriendValue(3, FALSE)));
	const Bool rendererChanged = optionRendererAccept();
	const bool saved = settings.SaveAll();
	// The options layout closes after Accept, so the question waits for the next frame and shows over the menu below.
	if (rendererChanged && saved)
	{
		ServiceConnection::RunOnMainThread(optionRendererRestartAsk);
	}

	TheWritableGlobalData->applyGenOnlineClientSettings();
	if (TheInGameUI != nullptr)
	{
		if (settings.Observer_GetStatsFontSize() != statsFontSize)
		{
			TheInGameUI->initObserverOverlay();
		}
		if (settings.Observer_GetNotificationFontSize() != notificationFontSize)
		{
			TheInGameUI->refreshObserverNotificationResources();
		}
	}
}

// Every slider has a value label named after it, so each step of the slider shows as a number.
static const char *const optionValueSliders[] =
{
	"SliderScrollSpeed", "SliderCameraRotate", "SliderCameraPitch", "SliderCameraZoom", "SliderGamma", "LowResSlider",
	"ParticleCapSlider", "SliderMusicVolume", "SliderSFXVolume", "SliderVoiceVolume", "SliderMoneyVolume", "SliderTransitionSpeed",
};

static void optionSliderValuesShow()
{
	for (const char *name : optionValueSliders)
	{
		GameWindow *slider = optionControl(name);
		GameWindow *label = optionControl(std::string(name) + "Value");
		if (slider == nullptr || label == nullptr)
		{
			continue;
		}
		const Int position = GadgetSliderGetPosition(slider);
		if (std::string(name) == "LowResSlider")
		{
			const UnicodeString level = position <= 0 ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:Low", L"Low")
				: position == 1 ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:Medium", L"Medium")
				: TheGameText->FETCH_OR_SUBSTITUTE("GUI:High", L"High");
			GadgetStaticTextSetText(label, level);
		}
		else
		{
			GadgetStaticTextSetText(label, UnicodeString(optionNumber(position).c_str()));
		}
	}
}

// The info column shows the tooltip text of the setting under the mouse in place of a tooltip at the cursor.
static UnicodeString optionInfoShown;

static void optionInfoShow(const UnicodeString &text)
{
	if (text.compare(optionInfoShown) == 0)
	{
		return;
	}
	optionInfoShown = text;
	if (GameWindow *info = optionControl("OptionInfoText"))
	{
		GadgetStaticTextSetText(info, text);
	}
}

static void optionInfoDefault()
{
	optionInfoShow(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineOptionInfoHint", L"Point at a setting to read what it does."));
}

// A control shares its text with its label and the parts of a combo box, so every window that shows the old text takes the new one.
static void optionTipReplace(GameWindow *window, const UnicodeString &from, const UnicodeString &to)
{
	for (; window != nullptr; window = window->winGetNext())
	{
		if (window->winGetInstanceData()->getTooltipText().compare(from) == 0)
		{
			window->winSetTooltip(to);
		}
		optionTipReplace(window->winGetChild(), from, to);
	}
}

static void optionTipShow(const char *control, const char *key, const wchar_t *text)
{
	GameWindow *window = optionControl(control);
	GameWindow *page = optionControl("PageDisplay");
	if (window == nullptr || page == nullptr)
	{
		return;
	}
	const UnicodeString from = window->winGetInstanceData()->getTooltipText();
	const UnicodeString to = TheGameText->FETCH_OR_SUBSTITUTE(key, text);
	if (from.compare(to) == 0)
	{
		return;
	}
	optionTipReplace(page->winGetChild(), from, to);
	if (optionInfoShown.compare(from) == 0)
	{
		optionInfoShow(to);
	}
}

// The D3D9Ex backend presents borderless through the flip model, which shows at most one frame per monitor refresh, so the hints follow the selected mode.
static void optionDisplayTipsShow()
{
	GenOnlineSettings &settings = GenOnlineServicesManager::Settings;
	const Bool useD3D9Ex = settings.Render_UseD3D9Ex();
	if (!useD3D9Ex)
	{
		return;
	}
	Int mode = optionDisplayModeShown;
	if (GameWindow *combo = optionControl("ComboBoxDisplayMode"))
	{
		GadgetComboBoxGetSelectedPos(combo, &mode);
	}
	const Bool vsync = optionChecked("CheckVSync", settings.Graphics_VSync());
	switch (mode)
	{
	case OptionDisplayMode_Borderless:
		optionTipShow("ComboBoxDisplayMode", "GUI:GenOnlineDisplayModeBorderlessTooltip",
			L"Borderless covers the monitor at the desktop resolution and switches to other windows at once. The frame rate stops at the refresh rate of the monitor. Fullscreen allows a higher frame rate. -win or -fullscreen on the command line wins at start.");
		optionTipShow("CheckVSync", "GUI:GenOnlineVSyncBorderlessTooltip",
			L"Borderless already shows one frame per monitor refresh while the game covers the screen alone, so the frame rate stops at the refresh rate either way. VSync still holds the frame rate down while overlays or other windows share the screen.");
		optionTipShow("ComboBoxFpsLimit", "GUI:GenOnlineFpsLimitBorderlessTooltip",
			L"The most frames the game draws per second. In borderless the refresh rate of the monitor is the highest frame rate. Menus and a game without focus draw at most 60.");
		break;
	case OptionDisplayMode_Windowed:
		optionTipShow("ComboBoxDisplayMode", "GUI:GenOnlineDisplayModeWindowedTooltip",
			L"Windowed shows the chosen resolution in a window on the desktop. The desktop shows the newest frame without tearing. -win or -fullscreen on the command line wins at start.");
		optionTipShow("CheckVSync", "GUI:GenOnlineVSyncWindowedTooltip",
			L"On holds the frame rate to the refresh rate of the monitor. Off draws as many frames as the frame rate limit allows and the desktop still shows them without tearing.");
		optionTipShow("ComboBoxFpsLimit", vsync ? "GUI:GenOnlineFpsLimitVSyncTooltip" : "GUI:GenOnlineFpsLimitTooltip", vsync
			? L"The most frames the game draws per second. With VSync on the refresh rate of the monitor is the highest frame rate. Menus and a game without focus draw at most 60."
			: L"The most frames the game draws per second. Menus and a game without focus draw at most 60.");
		break;
	default:
		optionTipShow("ComboBoxDisplayMode", "GUI:GenOnlineDisplayModeFullscreenTooltip",
			L"Fullscreen switches the monitor to the chosen resolution and gives the game the screen alone. It allows the highest frame rate and the lowest input delay, but switching to other windows takes a moment. -win or -fullscreen on the command line wins at start.");
		optionTipShow("CheckVSync", "GUI:GenOnlineVSyncFullscreenTooltip",
			L"On waits for the monitor refresh before each frame, which stops screen tearing but adds input delay. Off lets the frame rate pass the refresh rate of the monitor and the picture can tear.");
		optionTipShow("ComboBoxFpsLimit", vsync ? "GUI:GenOnlineFpsLimitVSyncTooltip" : "GUI:GenOnlineFpsLimitTooltip", vsync
			? L"The most frames the game draws per second. With VSync on the refresh rate of the monitor is the highest frame rate. Menus and a game without focus draw at most 60."
			: L"The most frames the game draws per second. Menus and a game without focus draw at most 60.");
		break;
	}
}

static void optionInfoTooltip(GameWindow *window, WinInstanceData *data, UnsignedInt mouse)
{
	optionInfoShow(data->getTooltipText());
}

// The labels whose name is not their control name followed by Label.
static const char *const optionInfoLabels[][2] =
{
	{ "StaticTextLANIpAddresses", "ComboBoxIP" },
	{ "StaticTextChatFilter", "ComboBoxChatFilter" },
	{ "MusicVolumeLabel", "SliderMusicVolume" },
	{ "SFXVolumeLabel", "SliderSFXVolume" },
	{ "VoiceVolumeLabel", "SliderVoiceVolume" },
	{ "GammaLabel", "SliderGamma" },
	{ "ResolutionLabel", "ComboBoxResolution" },
	{ "ScrollSpeedLabel", "SliderScrollSpeed" },
	{ "DetailLabel", "ComboBoxDetail" },
};

static void optionInfoCopy(GameWindow *to, GameWindow *from)
{
	if (to != nullptr && from != nullptr && to->winGetInstanceData()->getTooltipTextLength() == 0)
	{
		to->winSetTooltip(from->winGetInstanceData()->getTooltipText());
	}
}

// The label and the value of a row are named after their control, CheckArchiveReplaysLabel and SliderGammaValue.
static void optionInfoCopyNamed(GameWindow *window)
{
	for (; window != nullptr; window = window->winGetNext())
	{
		const AsciiString &name = window->winGetInstanceData()->m_decoratedNameString;
		for (const char *suffix : { "Label", "Value" })
		{
			const Int suffixLength = static_cast<Int>(strlen(suffix));
			if (name.endsWith(suffix) && name.getLength() > suffixLength)
			{
				const std::string control(name.str(), name.getLength() - suffixLength);
				optionInfoCopy(window, networkControl(control.c_str()));
			}
		}
		optionInfoCopyNamed(window->winGetChild());
	}
}

// A window takes the text of its parent when it has none, so the thumb of a slider and the parts of a combo box show it too.
static void optionInfoInstall(GameWindow *window, const UnicodeString &inherited)
{
	for (; window != nullptr; window = window->winGetNext())
	{
		WinInstanceData *data = window->winGetInstanceData();
		if (data->getTooltipTextLength() == 0 && inherited.getLength() > 0)
		{
			window->winSetTooltip(inherited);
		}
		const UnicodeString text = data->getTooltipText();
		if (text.getLength() > 0)
		{
			window->winSetTooltipFunc(optionInfoTooltip);
		}
		optionInfoInstall(window->winGetChild(), text);
	}
}

static void optionInfoInit()
{
	for (const char *const *pair : optionInfoLabels)
	{
		optionInfoCopy(optionControl(pair[0]), optionControl(pair[1]));
	}
	for (Int i = 0; i < optionTabCount; ++i)
	{
		if (GameWindow *page = optionControl(std::string("Page") + optionTabs[i]))
		{
			optionInfoCopyNamed(page->winGetChild());
		}
	}
	if (GameWindow *info = optionControl("OptionInfoText"))
	{
		if (TextData *data = static_cast<TextData *>(info->winGetUserData()))
		{
			data->centeredVertically = FALSE;
		}
	}
	for (Int i = 0; i < optionTabCount; ++i)
	{
		if (GameWindow *page = optionControl(std::string("Page") + optionTabs[i]))
		{
			optionInfoInstall(page->winGetChild(), UnicodeString::TheEmptyString);
		}
	}
	optionInfoShown.clear();
	optionInfoDefault();
}

void GenOnlineOptionsMenuInit( Bool, OptionPreferences &pref )
{
	OptionUpdateScope scope;
	optionTextsInit();
	optionLaterInit();
	if (GameWindow *root = optionControl("ButtonTabGameplay"))
	{
		while (root->winGetParent() != nullptr)
		{
			root = root->winGetParent();
		}
		optionComboTooltips(root->winGetChild());
	}
	chatFilterInit();
	networkInit();
	optionValuesInit(pref);
	optionGraphicsInit();
	optionJoinTabs();
	optionSliderValuesShow();
	optionInfoInit();
	optionShowTab(0);
}

Bool GenOnlineOptionsMenuComboSelected( GameWindow *control )
{
	if (!optionUpdating && isNetworkControl(control, "OptionsMenu.wnd:ComboBoxDisplayMode"))
	{
		Int mode = OptionDisplayMode_Fullscreen;
		GadgetComboBoxGetSelectedPos(control, &mode);
		optionDisplayModeShow(mode);
		optionDisplayTipsShow();
		return TRUE;
	}
	if (!optionUpdating && isNetworkControl(control, "OptionsMenu.wnd:ComboBoxAspectRatio"))
	{
		Int ratio = 0;
		GadgetComboBoxGetSelectedPos(control, &ratio);
		Int width = TheDisplay->getWidth();
		Int height = TheDisplay->getHeight();
		optionResolutionOfRatio(ratio, width, height);
		OptionUpdateScope scope;
		optionResolutionFill(ratio, width, height);
		return TRUE;
	}
	if (!optionUpdating && isNetworkControl(control, "OptionsMenu.wnd:ComboBoxDetail"))
	{
		Int level = -1;
		GadgetComboBoxGetSelectedPos(control, &level);
		optionShowPreset(level);
		optionSliderValuesShow();
	}
	return FALSE;
}

void GenOnlineOptionsMenuSliderMoved( GameWindow *control )
{
	optionSliderValuesShow();
	if (!optionUpdating && optionIsOneOf(control, optionGraphicsSliders, sizeof(optionGraphicsSliders) / sizeof(optionGraphicsSliders[0])))
	{
		optionSetDetailCustom();
	}
}

Bool GenOnlineOptionsMenuButtonSelected( GameWindow *control )
{
	const Int tab = optionTabOf(control);
	if (tab >= 0)
	{
		optionShowTab(tab);
		optionInfoDefault();
		return TRUE;
	}
	if (isNetworkControl(control, "OptionsMenu.wnd:CheckVSync"))
	{
		optionDisplayTipsShow();
		return TRUE;
	}
	if (isNetworkControl(control, "OptionsMenu.wnd:CheckSunShadows"))
	{
		optionShadowChecksEnable();
		return TRUE;
	}
	if (optionIsOneOf(control, optionGraphicsChecks, sizeof(optionGraphicsChecks) / sizeof(optionGraphicsChecks[0])))
	{
		if (!optionUpdating)
		{
			optionSetDetailCustom();
		}
		return TRUE;
	}
	return FALSE;
}

Bool GenOnlineOptionsMenuAccept( OptionPreferences &pref )
{
	if (GameWindow *combo = chatFilterCombo())
	{
		Int selected = -1;
		GadgetComboBoxGetSelectedPos(combo, &selected);
		if (selected >= static_cast<Int>(GenOnlineChatFilterList::Level::Off) && selected <= static_cast<Int>(GenOnlineChatFilterList::Level::Strict))
		{
			GenOnlineServicesManager::Settings.Chat_SetFilterLevel(static_cast<GenOnlineChatFilterList::Level>(selected));
		}
	}
	optionPrefsAccept(pref);
	// The readouts rebuild from the global sizes when the options are saved, which the game otherwise only reads at startup.
	TheWritableGlobalData->m_renderFpsFontSize = pref.getRenderFpsFontSize();
	TheWritableGlobalData->m_networkLatencyFontSize = pref.getNetworkLatencyFontSize();
	TheWritableGlobalData->m_systemTimeFontSize = pref.getSystemTimeFontSize();
	TheWritableGlobalData->m_gameTimeFontSize = pref.getGameTimeFontSize();
	TheWritableGlobalData->m_playerInfoListFontSize = pref.getPlayerInfoListFontSize();
	optionSettingsAccept();
	return TRUE;
}

void GenOnlineOptionsMenuDefaults()
{
	chatFilterSelect(GenOnlineChatFilterList::Level::Standard);
	networkDefaults();
	optionDefaults();
	optionSliderValuesShow();
}
