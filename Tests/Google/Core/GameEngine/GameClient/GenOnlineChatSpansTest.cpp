#include <gtest/gtest.h>
#include <string>
#include <vector>

#include "GameClient/GenOnlineChatWrap.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeGroups.h"
#include "WW3D2/render2dsentence.h"

namespace
{

// One run of text with the colour and style the sentence builder gives it, with -1 for the colour of the line.
struct Span
{
	int color;
	int style;
	std::wstring text;
};

std::vector<Span> ReadSpans(const UnicodeString &line)
{
	std::vector<Span> spans;
	int color = -1;
	int style = 0;
	const WideChar *p = line.str();
	while (*p != 0)
	{
		const int length = Sentence_Span_Length(p);
		if (length == 0)
		{
			if (spans.empty() || spans.back().color != color || spans.back().style != style)
			{
				spans.push_back({ color, style, std::wstring() });
			}
			spans.back().text += *p++;
			continue;
		}
		if (length == 4)
		{
			color = ((p[1] - SENTENCE_SPAN_CHANNEL) << 16) | ((p[2] - SENTENCE_SPAN_CHANNEL) << 8) | (p[3] - SENTENCE_SPAN_CHANNEL);
		}
		else if (length == 2)
		{
			style = p[1] - SENTENCE_SPAN_CHANNEL;
		}
		else
		{
			color = -1;
			style = 0;
		}
		p += length;
	}
	return spans;
}

std::wstring PlainText(const std::vector<Span> &spans)
{
	std::wstring text;
	for (const Span &span : spans)
	{
		text += span.text;
	}
	return text;
}

GenOnlineChatLineParts StaffLine()
{
	GenOnlineChatLineParts parts;
	parts.time = UnicodeString(L"13:35");
	parts.role = UnicodeString(L"STAFF");
	parts.roleColor = GameMakeColor(255, 194, 15, 255);
	parts.name = UnicodeString(L"ArcticDolphin");
	parts.nameColor = GameMakeColor(255, 194, 15, 255);
	parts.dimColor = GameMakeColor(106, 109, 150, 255);
	parts.message = UnicodeString(L"welcome back");
	return parts;
}

}

TEST(GenOnlineChatLine, StylesTimeRoleNameAndColon)
{
	const std::vector<Span> spans = ReadSpans(GenOnlineChatLine(StaffLine()));
	EXPECT_EQ(PlainText(spans), L"13:35  STAFF  ArcticDolphin: welcome back");
	ASSERT_EQ(spans.size(), 7u);
	EXPECT_EQ(spans[0].text, L"13:35");
	EXPECT_EQ(spans[0].color, 0x6A6D96);
	EXPECT_EQ(spans[0].style, SENTENCE_STYLE_SMALL);
	EXPECT_EQ(spans[2].text, L" STAFF ");
	EXPECT_EQ(spans[2].color, 0xFFC20F);
	EXPECT_EQ(spans[2].style, SENTENCE_STYLE_SMALL | SENTENCE_STYLE_BOX);
	EXPECT_EQ(spans[4].text, L"ArcticDolphin");
	EXPECT_EQ(spans[4].style, SENTENCE_STYLE_BOLD);
	EXPECT_EQ(spans[5].text, L":");
	EXPECT_EQ(spans[5].color, 0x6A6D96);
	EXPECT_EQ(spans[5].style, 0);
	EXPECT_EQ(spans[6].text, L" welcome back");
	EXPECT_EQ(spans[6].color, -1);
}

TEST(GenOnlineChatLine, LeavesOutEmptyPartsAndTheColonOfAnAction)
{
	GenOnlineChatLineParts parts;
	parts.name = UnicodeString(L"Name");
	parts.nameColor = GameMakeColor(178, 183, 255, 255);
	parts.action = TRUE;
	parts.message = UnicodeString(L"waves");
	const std::vector<Span> spans = ReadSpans(GenOnlineChatLine(parts));
	EXPECT_EQ(PlainText(spans), L"Name waves");
	ASSERT_EQ(spans.size(), 2u);
	EXPECT_EQ(spans[0].style, SENTENCE_STYLE_BOLD);
	EXPECT_EQ(spans[0].color, 0xB2B7FF);
}

TEST(GenOnlineChatLine, DimsTheClanToHalfTheNameColour)
{
	GenOnlineChatLineParts parts = StaffLine();
	parts.time = UnicodeString::TheEmptyString;
	parts.role = UnicodeString::TheEmptyString;
	parts.clan = UnicodeString(L"GO");
	const std::vector<Span> spans = ReadSpans(GenOnlineChatLine(parts));
	EXPECT_EQ(PlainText(spans), L"GO ArcticDolphin: welcome back");
	EXPECT_EQ(spans[0].text, L"GO");
	EXPECT_EQ(spans[0].color, 0x7F6107);
	EXPECT_EQ(spans[0].style, 0);
}

TEST(GenOnlineChatLine, NameForPlayerListsMatchesTheChatLineWithoutTimeOrMessage)
{
	GenOnlineChatLineParts parts = StaffLine();
	parts.clan = UnicodeString(L"GO");
	const std::vector<Span> name = ReadSpans(GenOnlineChatName(parts));
	EXPECT_EQ(PlainText(name), L" STAFF  GO ArcticDolphin");
	const std::vector<Span> line = ReadSpans(GenOnlineChatLine(parts));
	ASSERT_EQ(name.size(), 5u);
	for (size_t i = 0; i < name.size(); ++i)
	{
		EXPECT_EQ(name[i].text, line[i + 2].text);
		EXPECT_EQ(name[i].color, line[i + 2].color);
		EXPECT_EQ(name[i].style, line[i + 2].style);
	}
}

TEST(GenOnlineChatLine, NameForPlayerListsShowsTheTagAfterTheNameInTheDimColour)
{
	GenOnlineChatLineParts parts = StaffLine();
	parts.role = UnicodeString::TheEmptyString;
	parts.tag = UnicodeString(L"#1234");
	const std::vector<Span> name = ReadSpans(GenOnlineChatName(parts));
	EXPECT_EQ(PlainText(name), L"ArcticDolphin#1234");
	ASSERT_EQ(name.size(), 2u);
	EXPECT_EQ(name[1].text, L"#1234");
	EXPECT_EQ(name[1].color, 0x6A6D96);
	EXPECT_EQ(name[1].style, 0);
	EXPECT_EQ(PlainText(ReadSpans(GenOnlineChatLine(parts))), L"13:35 ArcticDolphin#1234: welcome back");
}

static std::wstring AsWide(const std::string &ascii)
{
	return std::wstring(ascii.begin(), ascii.end());
}

TEST(GenOnlineChatLine, ShowsTheClanTagOfAMemberBeforeTheName)
{
	GenOnlineRealtime::Member member;
	member.name = "Echo";
	member.clan = GenOnlineRealtime::ClanRef();
	member.clan->tag = "ABC";
	GenOnlineChatLineParts parts = StaffLine();
	parts.time = UnicodeString::TheEmptyString;
	parts.role = UnicodeString::TheEmptyString;
	parts.clan = UnicodeString(AsWide(GenOnlineRealtime::ClanTagText(member)).c_str());
	EXPECT_EQ(PlainText(ReadSpans(GenOnlineChatLine(parts))), L"ABC ArcticDolphin: welcome back");

	member.clan.reset();
	parts.clan = UnicodeString(AsWide(GenOnlineRealtime::ClanTagText(member)).c_str());
	EXPECT_EQ(PlainText(ReadSpans(GenOnlineChatLine(parts))), L"ArcticDolphin: welcome back");
}

TEST(GenOnlineChatLine, TagsTheInGameScopeBeforeTheName)
{
	GenOnlineChatLineParts parts;
	parts.scope = UnicodeString(L"All");
	parts.scopeColor = GameMakeColor(255, 194, 15, 255);
	parts.name = UnicodeString(L"Name");
	parts.nameColor = GameMakeColor(0, 0, 255, 255);
	parts.message = UnicodeString(L"gg");
	const std::vector<Span> spans = ReadSpans(GenOnlineChatLine(parts));
	EXPECT_EQ(PlainText(spans), L"[All] Name: gg");
	EXPECT_EQ(spans[0].color, 0xFFC20F);
	EXPECT_EQ(spans[1].color, 0x0000FF);
}

TEST(GenOnlineChatLine, StripsMarkersFromUserText)
{
	std::wstring injected = L"a";
	injected += (wchar_t)SENTENCE_SPAN_STYLE;
	injected += (wchar_t)(SENTENCE_SPAN_CHANNEL + SENTENCE_STYLE_BOX);
	injected += (wchar_t)SENTENCE_SPAN_COLOR;
	injected += (wchar_t)(SENTENCE_SPAN_CHANNEL + 255);
	injected += (wchar_t)(SENTENCE_SPAN_CHANNEL);
	injected += (wchar_t)(SENTENCE_SPAN_CHANNEL);
	injected += (wchar_t)SENTENCE_SPAN_RESET;
	injected += L"b";
	GenOnlineChatLineParts parts;
	parts.name = UnicodeString(injected.c_str());
	parts.message = UnicodeString(injected.c_str());
	const std::vector<Span> spans = ReadSpans(GenOnlineChatLine(parts));
	EXPECT_EQ(PlainText(spans), L"ab: ab");
	for (const Span &span : spans)
	{
		EXPECT_EQ(span.style & SENTENCE_STYLE_BOX, 0);
	}
}

TEST(GenOnlineChatLine, SkipsAMarkerWithoutChannels)
{
	const WideChar cut[] = { SENTENCE_SPAN_COLOR, SENTENCE_SPAN_CHANNEL, L'x', 0 };
	EXPECT_EQ(Sentence_Span_Length(cut), 1);
	const WideChar end[] = { SENTENCE_SPAN_COLOR, 0 };
	EXPECT_EQ(Sentence_Span_Length(end), 1);
	const WideChar style[] = { SENTENCE_SPAN_STYLE, L'x', 0 };
	EXPECT_EQ(Sentence_Span_Length(style), 1);
	const WideChar plain[] = { L'x', 0 };
	EXPECT_EQ(Sentence_Span_Length(plain), 0);
}

TEST(GenOnlineChatLine, PlayerTextCannotEndWithTheTranslatedMark)
{
	GenOnlineChatLineParts parts;
	parts.name = UnicodeString(L"a");
	parts.message = UnicodeString(L"hi\u00A0\u00A0\u00A0\u00A0");
	const UnicodeString line = GenOnlineChatLine(parts);
	EXPECT_FALSE(GenOnlineHasTranslatedLineMark(line));
	UnicodeString translated = line;
	translated.concat(GenOnlineTranslatedLineMark());
	EXPECT_TRUE(GenOnlineHasTranslatedLineMark(translated));
	EXPECT_FALSE(GenOnlineHasTranslatedLineMark(UnicodeString(L"\u00A0")));
}

TEST(GenOnlineChatLine, BreakingALongWordKeepsTheTranslatedMarkWhole)
{
	const auto measure = [](const UnicodeString &text) { return text.getLength(); };
	const std::wstring mark = GenOnlineTranslatedLineMark().str();
	const auto broken = [&](const std::wstring &text) { return std::wstring(GenOnlineBreakLongWords(UnicodeString((text + mark).c_str()), 10, measure).str()); };
	EXPECT_EQ(broken(L"hi abcdef"), L"hi abcdef" + mark);
	EXPECT_EQ(broken(L"hi abcdefgh"), L"hi abcdefgh " + mark);
	EXPECT_EQ(broken(L"abcdefghijklm"), L"abcdefghij klm" + mark);
	EXPECT_EQ(broken(L"hi "), L"hi " + mark);
}
