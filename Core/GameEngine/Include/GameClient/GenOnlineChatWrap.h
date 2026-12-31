#pragma once

#include "Common/UnicodeString.h"
#include "GameClient/Color.h"

#include <cstdint>
#include <functional>

class GameWindow;

// The engine wraps list text only at spaces, so a word wider than the list column is cut into pieces that fit.
UnicodeString GenOnlineBreakLongWords(GameWindow *list, const UnicodeString &text);

// True when text has a right-to-left letter, such as Arabic or Hebrew.
Bool GenOnlineHasRtlText(const UnicodeString &text);

// Measures text with its span markers the way the sentence builder draws it.
typedef std::function<Int(const UnicodeString &)> GenOnlineMeasureText;

// The sentence builder draws glyphs left to right in stored order, so text with right-to-left letters gets its Arabic
// letters joined, is broken at spaces into lines no wider than maxWidth and has each line put in display order.
// A maxWidth of 0 keeps one line. Without ICU the text keeps its stored order. Other text comes back unchanged.
UnicodeString GenOnlineBreakLongWords(const UnicodeString &text, Int maxWidth, const GenOnlineMeasureText &measure);

UnicodeString GenOnlineLayoutRtlText(const UnicodeString &text, Int maxWidth, const GenOnlineMeasureText &measure);
// True when the first strong letter of text is right-to-left, so the text reads from the right.
Bool GenOnlineIsRtlParagraph(const UnicodeString &text);

// GenOnlineBreakLongWords followed by GenOnlineLayoutRtlText at the width of the list column, for a chat list entry.
UnicodeString GenOnlineChatListText(GameWindow *list, const UnicodeString &text);

// The mark a chat line that shows its English translation ends with, room for the translated icon after its last word.
UnicodeString GenOnlineTranslatedLineMark();
// True when text ends with that mark, which GenOnlineChatLine trims from the end of player text.
Bool GenOnlineHasTranslatedLineMark(const UnicodeString &text);
// Draws the translated icon of the UI kit size pixels square with its top left at x and y, tinted with color.
void GenOnlineDrawChatTranslatedIcon(Int x, Int y, Int size, Color color);
// Draws the translated icon at the right edge of the shown rows of a chat list that end with the mark, after the list drew itself.
void GenOnlineDrawChatListTranslatedIcons(GameWindow *list);
// The text a deleted chat message shows in place of its content.
UnicodeString GenOnlineDeletedMessageText();

// Replaces the text of the chat row whose item data is the key, so a deleted message keeps its place. False without such a row.
Bool GenOnlineReplaceChatRow(GameWindow *list, uint32_t key, const UnicodeString &text, Color color);

// True when the player scrolled a chat list that holds more rows than it shows up to its first row and the list has room for
// another page of older rows, so the next page of older history is due.
Bool GenOnlineChatListWantsOlder(GameWindow *list);

// Inserts the row of a line of an older page at the given row, with the key as item data, and moves the top of the view down by one
// row so the rows the player read stay in place. False when the list is full.
Bool GenOnlineInsertOlderChatRow(GameWindow *list, const UnicodeString &text, Color color, uint32_t key, Int row);

// The parts of a chat line, where an empty part is left out.
struct GenOnlineChatLineParts
{
	UnicodeString time; // Small, in dimColor.
	UnicodeString scope; // In-game recipients such as All, in brackets and scopeColor.
	Color scopeColor = 0;
	UnicodeString role; // Service role, small and outlined in roleColor.
	Color roleColor = 0;
	UnicodeString clan; // Plain text in the name colour at half strength.
	UnicodeString name; // Bold, in nameColor.
	Color nameColor = 0;
	UnicodeString tag; // The #tag of the name, in dimColor.
	Color dimColor = 0;
	Bool action = FALSE; // An action has no colon after the name.
	Bool deleted = FALSE; // A deleted message shows GenOnlineDeletedMessageText in dimColor.
	UnicodeString message; // In the colour the line is drawn with.
};

// A player in a game setup lobby shows the name in the colour of their slot and the clan tag follows it. The message keeps the
// colour of the line. An observer and a slot without a colour, such as a random one, show the name in defaultColor.
inline void GenOnlineApplySlotChatColor(GenOnlineChatLineParts &parts, Int slotColorIndex, Int numColors, Color slotColor, Bool observer, Color defaultColor)
{
	parts.nameColor = observer || slotColorIndex < 0 || slotColorIndex >= numColors ? defaultColor : slotColor;
}

// Every room chat line shows the name in the retail ChatNormal colour of OnlineChatColors and the message in the body text
// colour, the local player's own lines and those of friends alike. A role keeps its own colour on the name.
inline void GenOnlineApplyRoomChatColor(GenOnlineChatLineParts &parts, Color &lineColor, Color nameColor, Color textColor)
{
	lineColor = textColor;
	if (parts.role.isEmpty())
	{
		parts.nameColor = nameColor;
	}
}

// The line reads "time [scope] ROLE clan name: message" with each part in its own span. A line with right-to-left text
// has each part in a first strong isolate, so a name and a message of different directions keep their places.
UnicodeString GenOnlineChatLine(const GenOnlineChatLineParts &parts);

// The "ROLE clan name" part of a chat line, so player lists show a name the way chat does.
UnicodeString GenOnlineChatName(const GenOnlineChatLineParts &parts);

// Strips span markers so text of a user cannot recolour or restyle a line.
UnicodeString GenOnlineStripSpans(const UnicodeString &text);
