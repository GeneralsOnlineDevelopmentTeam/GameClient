#include "PreRTS.h"

#include "GameClient/GenOnlineChatWrap.h"

#include "GameClient/Gadget.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Display.h"
#include "GameClient/GameFont.h"
#include "GameClient/Image.h"
#include "Common/GOUIColors.h"
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "WW3D2/render2dsentence.h"
#include "ICU/bidi.h"

#include <vector>

namespace
{

void appendSpanColor(UnicodeString &line, Color color)
{
	UnsignedByte r, g, b, a;
	GameGetColorComponents(color, &r, &g, &b, &a);
	line.concat((WideChar)SENTENCE_SPAN_COLOR);
	line.concat((WideChar)(SENTENCE_SPAN_CHANNEL + r));
	line.concat((WideChar)(SENTENCE_SPAN_CHANNEL + g));
	line.concat((WideChar)(SENTENCE_SPAN_CHANNEL + b));
}

void appendSpanStyle(UnicodeString &line, Int style)
{
	line.concat((WideChar)SENTENCE_SPAN_STYLE);
	line.concat((WideChar)(SENTENCE_SPAN_CHANNEL + style));
}

Bool isBreakChar(WideChar c)
{
	return c == L' ' || c == L'\t' || c == L'\n' || c == L'\r';
}

// GameWindowManager::winGetTextSize is an empty stub that reports 0, so the width comes from a display string.
Int textWidth(DisplayString *measure, const UnicodeString &text)
{
	Int width = 0;
	measure->setText(text);
	measure->getSize(&width, nullptr);
	return width;
}

// The list wraps its text inside the column less the text offset, and a little less keeps rounding from wrapping again.
Int listTextLimit(GameWindow *list)
{
	ListboxData *data = list != nullptr ? (ListboxData *)list->winGetUserData() : nullptr;
	if (data == nullptr || data->columns < 1)
	{
		return 0;
	}
	return data->columnWidth[0] - GameWindowManager::winScaleLayoutSize(TEXT_WIDTH_OFFSET) - GameWindowManager::winScaleLayoutSize(2);
}

const WideChar FirstStrongIsolate = 0x2068;
const WideChar PopDirectionalIsolate = 0x2069;

Bool isRtlChar(WideChar c)
{
	return (c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF);
}

// The font draws a box for these invisible characters, so they never reach the sentence builder.
Bool isBidiControl(WideChar c)
{
	return c == 0x061C || c == 0x200E || c == 0x200F || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069);
}

// The colour and style the sentence builder draws a character with, where a colour of 0 is the colour of the line.
struct SpanState
{
	Color color = 0;
	Int style = 0;

	bool operator==(const SpanState &other) const = default;
};

// Span markers set state for the text after them, so a character moved by reordering gets the markers of its own state.
void appendSpanState(UnicodeString &line, SpanState &current, const SpanState &next)
{
	if (next.color == 0 && current.color != 0)
	{
		line.concat((WideChar)SENTENCE_SPAN_RESET);
		current = SpanState();
	}
	if (next.style != current.style)
	{
		appendSpanStyle(line, next.style);
	}
	if (next.color != current.color)
	{
		appendSpanColor(line, next.color);
	}
	current = next;
}

// Text in logical order without span markers, with the state of each character.
struct StyledText
{
	std::vector<WideChar> chars;
	std::vector<SpanState> states;
};

StyledText readSpans(const UnicodeString &text)
{
	StyledText result;
	SpanState state;
	const WideChar *p = text.str();
	while (*p != 0)
	{
		const Int span = Sentence_Span_Length(p);
		if (span == 0)
		{
			result.chars.push_back(*p);
			result.states.push_back(state);
			++p;
			continue;
		}
		if (span == 4)
		{
			state.color = GameMakeColor(p[1] - SENTENCE_SPAN_CHANNEL, p[2] - SENTENCE_SPAN_CHANNEL, p[3] - SENTENCE_SPAN_CHANNEL, 255);
		}
		else if (span == 2)
		{
			state.style = p[1] - SENTENCE_SPAN_CHANNEL;
		}
		else
		{
			state = SpanState();
		}
		p += span;
	}
	return result;
}

// Characters in begin to end, or in the given order of those, with span markers and without bidi controls.
UnicodeString writeSpans(const StyledText &text, size_t begin, size_t end, SpanState &current, const WideChar *chars = nullptr, const int *order = nullptr)
{
	UnicodeString line;
	for (size_t i = 0; i < end - begin; ++i)
	{
		const size_t index = begin + (order != nullptr ? order[i] : i);
		const WideChar c = chars != nullptr ? chars[i] : text.chars[index];
		if (isBidiControl(c))
		{
			continue;
		}
		appendSpanState(line, current, text.states[index]);
		line.concat(c);
	}
	return line;
}

// Joined letters differ in width from isolated ones, so each run of one span state is shaped before it is measured.
bool shapeArabic(StyledText &text)
{
	StyledText shaped;
	size_t start = 0;
	while (start < text.chars.size())
	{
		size_t end = start + 1;
		while (end < text.chars.size() && text.states[end] == text.states[start])
		{
			++end;
		}
		std::vector<WideChar> run(end - start);
		size_t length = 0;
		if (!Bidi_Shape_Arabic(run.data(), &length, &text.chars[start], end - start))
		{
			return false;
		}
		shaped.chars.insert(shaped.chars.end(), run.begin(), run.begin() + length);
		shaped.states.insert(shaped.states.end(), length, text.states[start]);
		start = end;
	}
	text = shaped;
	return true;
}

// Each line of a paragraph is reordered on its own, so the start of the text stays on the first line.
bool layoutParagraph(UnicodeString &result, SpanState &current, const StyledText &text, size_t begin, size_t end, Int maxWidth,
	const GenOnlineMeasureText &measure)
{
	const WideChar *paragraph = text.chars.data() + begin;
	const size_t length = end - begin;
	int level = 0;
	if (!Bidi_Get_Paragraph_Level(paragraph, length, &level))
	{
		return false;
	}

	std::vector<WideChar> visual(length);
	std::vector<int> order(length);
	size_t lineStart = 0;
	size_t lineEnd = 0;
	size_t wordStart = 0;
	while (true)
	{
		size_t wordEnd = wordStart;
		while (wordEnd < length && paragraph[wordEnd] != L' ')
		{
			++wordEnd;
		}
		bool lineDone = wordEnd >= length;
		if (lineEnd > lineStart && maxWidth > 0)
		{
			SpanState measured;
			if (measure(writeSpans(text, begin + lineStart, begin + wordEnd, measured)) > maxWidth)
			{
				lineDone = true;
				wordEnd = lineEnd;
			}
		}
		if (!lineDone)
		{
			lineEnd = wordEnd;
			wordStart = wordEnd + 1;
			continue;
		}

		// The space a line breaks at is not drawn.
		if (!Bidi_Reorder_Line(visual.data(), order.data(), paragraph, length, lineStart, wordEnd - lineStart, level))
		{
			return false;
		}
		if (lineStart > 0)
		{
			result.concat(L'\n');
		}
		result.concat(writeSpans(text, begin + lineStart, begin + wordEnd, current, visual.data(), order.data()));
		if (wordEnd >= length)
		{
			return true;
		}
		lineStart = wordEnd + 1;
		lineEnd = lineStart;
		wordStart = lineStart;
	}
}

UnicodeString withoutBidiControls(const UnicodeString &text)
{
	UnicodeString result;
	for (Int i = 0; i < text.getLength(); ++i)
	{
		if (!isBidiControl(text.getCharAt(i)))
		{
			result.concat(text.getCharAt(i));
		}
	}
	return result;
}

void appendPart(UnicodeString &line, const UnicodeString &text, Bool isolate)
{
	if (isolate)
	{
		line.concat(FirstStrongIsolate);
	}
	line.concat(GenOnlineStripSpans(text));
	if (isolate)
	{
		line.concat(PopDirectionalIsolate);
	}
}

}

UnicodeString GenOnlineBreakLongWords(GameWindow *list, const UnicodeString &text)
{
	const Int limit = listTextLimit(list);
	if (limit <= 0)
	{
		return text;
	}

	DisplayString *measure = TheDisplayStringManager->newDisplayString();
	measure->setFont(list->winGetFont());
	const UnicodeString result = GenOnlineBreakLongWords(text, limit, [measure](const UnicodeString &piece) { return textWidth(measure, piece); });
	TheDisplayStringManager->freeDisplayString(measure);
	return result;
}

UnicodeString GenOnlineBreakLongWords(const UnicodeString &text, Int maxWidth, const GenOnlineMeasureText &measure)
{
	UnicodeString result;
	UnicodeString piece;
	const Int length = text.getLength();
	const Int markStart = GenOnlineHasTranslatedLineMark(text) ? length - GenOnlineTranslatedLineMark().getLength() : -1;
	Int i = 0;
	while (i < length)
	{
		if (isBreakChar(text.getCharAt(i)))
		{
			result.concat(text.getCharAt(i));
			++i;
			continue;
		}

		Int end = i;
		while (end < length && !isBreakChar(text.getCharAt(end)))
		{
			++end;
		}

		piece.clear();
		for (Int j = i; j < end; ++j)
		{
			// A span marker is never split.
			const Int span = Sentence_Span_Length(text.str() + j);
			if (span > 0)
			{
				for (Int k = 0; k < span; ++k)
				{
					piece.concat(text.getCharAt(j + k));
				}
				j += span - 1;
				continue;
			}
			// The mark of a translated line moves to the next line as a whole.
			if (j == markStart)
			{
				UnicodeString marked = piece;
				marked.concat(GenOnlineTranslatedLineMark());
				if (!piece.isEmpty() && measure(marked) > maxWidth)
				{
					result.concat(piece);
					result.concat(L' ');
					marked = GenOnlineTranslatedLineMark();
				}
				piece = marked;
				break;
			}
			piece.concat(text.getCharAt(j));
			if (piece.getLength() > 1 && measure(piece) > maxWidth)
			{
				piece.removeLastChar();
				result.concat(piece);
				result.concat(L' ');
				piece.clear();
				piece.concat(text.getCharAt(j));
			}
		}
		result.concat(piece);
		i = end;
	}
	return result;
}

UnicodeString GenOnlineStripSpans(const UnicodeString &text)
{
	UnicodeString result;
	for (Int i = 0; i < text.getLength(); ++i)
	{
		const WideChar c = text.getCharAt(i);
		if (c < SENTENCE_SPAN_COLOR || c > SENTENCE_SPAN_CHANNEL + 0xFF)
		{
			result.concat(c);
		}
	}
	return result;
}

Bool GenOnlineHasRtlText(const UnicodeString &text)
{
	for (Int i = 0; i < text.getLength(); ++i)
	{
		if (isRtlChar(text.getCharAt(i)))
		{
			return TRUE;
		}
	}
	return FALSE;
}

Bool GenOnlineIsRtlParagraph(const UnicodeString &text)
{
	int level = 0;
	return GenOnlineHasRtlText(text) && Bidi_Get_Paragraph_Level(text.str(), text.getLength(), &level) && (level & 1) != 0;
}

UnicodeString GenOnlineLayoutRtlText(const UnicodeString &text, Int maxWidth, const GenOnlineMeasureText &measure)
{
	if (!GenOnlineHasRtlText(text))
	{
		return text;
	}

	StyledText styled = readSpans(text);
	if (!shapeArabic(styled))
	{
		return withoutBidiControls(text);
	}

	// A line break starts a new paragraph with its own direction.
	UnicodeString result;
	SpanState current;
	size_t begin = 0;
	while (true)
	{
		size_t end = begin;
		while (end < styled.chars.size() && styled.chars[end] != L'\n')
		{
			++end;
		}
		if (!layoutParagraph(result, current, styled, begin, end, maxWidth, measure))
		{
			return withoutBidiControls(text);
		}
		if (end >= styled.chars.size())
		{
			return result;
		}
		result.concat(L'\n');
		begin = end + 1;
	}
}

UnicodeString GenOnlineChatListText(GameWindow *list, const UnicodeString &text)
{
	const UnicodeString broken = GenOnlineBreakLongWords(list, text);
	if (list == nullptr || !GenOnlineHasRtlText(broken))
	{
		return broken;
	}

	DisplayString *measure = TheDisplayStringManager->newDisplayString();
	measure->setFont(list->winGetFont());
	const UnicodeString result = GenOnlineLayoutRtlText(broken, listTextLimit(list), [measure](const UnicodeString &line) { return textWidth(measure, line); });
	TheDisplayStringManager->freeDisplayString(measure);
	return result;
}

namespace
{

void appendChatName(UnicodeString &line, const GenOnlineChatLineParts &parts, Bool isolate)
{
	if (!parts.role.isEmpty() && GenOnlineServicesManager::Settings.Chat_ShowStaffBadges())
	{
		// The spaces inside the box give its outline room around the label.
		appendSpanStyle(line, SENTENCE_STYLE_SMALL | SENTENCE_STYLE_BOX);
		appendSpanColor(line, parts.roleColor);
		line.concat(L' ');
		appendPart(line, parts.role, isolate);
		line.concat(L' ');
		line.concat((WideChar)SENTENCE_SPAN_RESET);
		line.concat(L' ');
	}
	if (!parts.clan.isEmpty() && GenOnlineServicesManager::Settings.Chat_ShowClanTags())
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(parts.nameColor, &r, &g, &b, &a);
		appendSpanColor(line, GameMakeColor(r / 2, g / 2, b / 2, a));
		appendPart(line, parts.clan, isolate);
		line.concat((WideChar)SENTENCE_SPAN_RESET);
		line.concat(L' ');
	}
	appendSpanStyle(line, SENTENCE_STYLE_BOLD);
	appendSpanColor(line, parts.nameColor);
	appendPart(line, parts.name, isolate);
	line.concat((WideChar)SENTENCE_SPAN_RESET);
	if (!parts.tag.isEmpty())
	{
		appendSpanColor(line, parts.dimColor);
		appendPart(line, parts.tag, isolate);
		line.concat((WideChar)SENTENCE_SPAN_RESET);
	}
}

}

UnicodeString GenOnlineChatLine(const GenOnlineChatLineParts &parts)
{
	const Bool isolate = GenOnlineHasRtlText(parts.scope) || GenOnlineHasRtlText(parts.role) || GenOnlineHasRtlText(parts.clan)
		|| GenOnlineHasRtlText(parts.name) || GenOnlineHasRtlText(parts.tag) || GenOnlineHasRtlText(parts.message);
	UnicodeString line;
	if (!parts.time.isEmpty())
	{
		appendSpanStyle(line, SENTENCE_STYLE_SMALL);
		appendSpanColor(line, parts.dimColor);
		line.concat(GenOnlineStripSpans(parts.time));
		line.concat((WideChar)SENTENCE_SPAN_RESET);
		line.concat(L' ');
	}
	if (!parts.scope.isEmpty())
	{
		appendSpanColor(line, parts.scopeColor);
		line.concat(L'[');
		appendPart(line, parts.scope, isolate);
		line.concat(L"] ");
		line.concat((WideChar)SENTENCE_SPAN_RESET);
	}
	appendChatName(line, parts, isolate);
	if (!parts.action)
	{
		appendSpanColor(line, parts.dimColor);
		line.concat(L':');
		line.concat((WideChar)SENTENCE_SPAN_RESET);
	}
	line.concat(L' ');
	if (parts.deleted)
	{
		appendSpanColor(line, parts.dimColor);
		appendPart(line, GenOnlineDeletedMessageText(), isolate);
		line.concat((WideChar)SENTENCE_SPAN_RESET);
		return line;
	}
	// Player text cannot end with the mark of a translated line.
	std::wstring message = parts.message.str();
	while (!message.empty() && message.back() == 0x00A0)
	{
		message.pop_back();
	}
	appendPart(line, UnicodeString(message.c_str()), isolate);
	return line;
}

UnicodeString GenOnlineDeletedMessageText()
{
	return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOMessageDeleted", L"Message deleted");
}

// Four no-break spaces are wider than the translated icon, stay with the last word when the line wraps and never trim away.
static const WideChar TRANSLATED_MARK[] = { 0x00A0, 0x00A0, 0x00A0, 0x00A0, 0 };
static const Int TRANSLATED_MARK_LENGTH = 4;

UnicodeString GenOnlineTranslatedLineMark()
{
	return UnicodeString(TRANSLATED_MARK);
}

Bool GenOnlineHasTranslatedLineMark(const UnicodeString &text)
{
	const Int length = text.getLength();
	if (length < TRANSLATED_MARK_LENGTH)
	{
		return FALSE;
	}
	return wcscmp(text.str() + length - TRANSLATED_MARK_LENGTH, TRANSLATED_MARK) == 0;
}

void GenOnlineDrawChatTranslatedIcon(Int x, Int y, Int size, Color color)
{
	static const Image *s_icon = nullptr;
	if (s_icon == nullptr && TheMappedImageCollection != nullptr)
	{
		s_icon = TheMappedImageCollection->findImageByName("GOChatTranslated");
	}
	if (s_icon != nullptr && TheDisplay != nullptr && size > 0)
	{
		TheDisplay->drawImage(s_icon, x, y, x + size, y + size, color);
	}
}

void GenOnlineDrawChatListTranslatedIcons(GameWindow *list)
{
	ListboxData *data = list != nullptr ? (ListboxData *)list->winGetUserData() : nullptr;
	GameFont *font = list != nullptr ? list->winGetFont() : nullptr;
	if (data == nullptr || font == nullptr || data->listData == nullptr)
	{
		return;
	}
	Int x, y, width, height;
	list->winGetScreenPosition(&x, &y);
	list->winGetSize(&width, &height);
	const Int top = y + 4;
	const Int bottom = y + height - 1;
	// The icon sits at the right edge of the wrapped text, in the room the mark keeps after the last word of the line.
	const Int size = font->height * 2 / 3;
	const Int iconX = x + GameWindowManager::winScaleLayoutSize(TEXT_X_OFFSET) + listTextLimit(list) - size;
	const Color iconColor = (GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)) & 0x00FFFFFF) | 0x90000000;
	Int rowY = top - data->displayPos;
	for (Int row = 0; row < data->endPos; ++row)
	{
		const Int rowHeight = data->listData[row].height + 1;
		const Int rowTop = rowY;
		rowY += rowHeight;
		// The mark is at the end of the message, so the icon belongs to the last line of a wrapped row.
		const Int lineTop = rowTop + std::max(0, data->listData[row].height - font->height);
		if (lineTop < top || lineTop + font->height > bottom || !GenOnlineHasTranslatedLineMark(GadgetListBoxGetText(list, row, 0)))
		{
			continue;
		}
		// the kit glyph is white and takes the muted colour of the chat at part strength, so it reads as a hint
		GenOnlineDrawChatTranslatedIcon(iconX, lineTop + (font->height - size) / 2, size, iconColor);
	}
}

Bool GenOnlineReplaceChatRow(GameWindow *list, uint32_t key, const UnicodeString &text, Color color)
{
	if (list == nullptr || key == 0)
	{
		return FALSE;
	}
	const Int numEntries = GadgetListBoxGetNumEntries(list);
	for (Int row = 0; row < numEntries; ++row)
	{
		if (reinterpret_cast<uintptr_t>(GadgetListBoxGetItemData(list, row, 0)) == key)
		{
			GadgetListBoxAddEntryText(list, GenOnlineChatListText(list, text), color, row, 0, TRUE);
			return TRUE;
		}
	}
	return FALSE;
}

// The rows one page of older history can add, as many as the messages of the page.
static constexpr Int CHAT_OLDER_PAGE_ROWS = 50;

Bool GenOnlineChatListWantsOlder(GameWindow *list)
{
	if (list == nullptr)
	{
		return FALSE;
	}
	const Int numEntries = GadgetListBoxGetNumEntries(list);
	return numEntries > 0 && GadgetListBoxGetTopVisibleEntry(list) == 0 && GadgetListBoxIsFull(list)
		&& numEntries + CHAT_OLDER_PAGE_ROWS <= GadgetListBoxGetListLength(list);
}

Bool GenOnlineInsertOlderChatRow(GameWindow *list, const UnicodeString &text, Color color, uint32_t key, Int row)
{
	if (list == nullptr || GadgetListBoxGetNumEntries(list) >= GadgetListBoxGetListLength(list))
	{
		return FALSE;
	}
	const Int top = GadgetListBoxGetTopVisibleEntry(list);
	const Int added = GadgetListBoxAddEntryText(list, GenOnlineChatListText(list, text), color, row, 0, FALSE);
	if (added < 0)
	{
		return FALSE;
	}
	GadgetListBoxSetItemData(list, reinterpret_cast<void *>(static_cast<uintptr_t>(key)), added, 0);
	GadgetListBoxSetTopVisibleEntry(list, top + 1);
	return TRUE;
}

UnicodeString GenOnlineChatName(const GenOnlineChatLineParts &parts)
{
	UnicodeString line;
	appendChatName(line, parts, FALSE);
	return line;
}
