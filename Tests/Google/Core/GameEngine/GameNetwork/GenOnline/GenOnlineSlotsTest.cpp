#include <windows.h>

#include <gtest/gtest.h>

#include "../../Common/FileSystemTestFixture.h"

#include <vector>

#include "Common/GameMemory.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/GameText.h"
#include "GameClient/MapUtil.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GenOnline/GenOnlineSlots.h"
#include "GameNetwork/NetCommandMsg.h"
#include "GameNetwork/NetCommandRef.h"
#include "GameNetwork/NetPacket.h"

#if defined(GENONLINE)
namespace
{

// Restores the network slot count after a test changes it.
class NetworkSlots
{
public:
	explicit NetworkSlots(Int slots) { GenOnlineSetNetworkSlotCount(slots); }
	~NetworkSlots() { GenOnlineSetNetworkSlotCount(GENONLINE_RETAIL_SLOTS); }
};

std::vector<UnsignedByte> packetBytes(SlotMaskType relay)
{
	NetFrameCommandMsg *msg = newInstance(NetFrameCommandMsg);
	msg->setPlayerID(2);
	msg->setID(9);
	msg->setExecutionFrame(100);
	msg->setCommandCount(0);
	NetCommandRef *ref = NEW_NETCOMMANDREF(msg);
	msg->detach();
	ref->setRelay(relay);
	std::vector<UnsignedByte> bytes(ref->getCommand()->getSizeForNetPacket());
	bytes.resize(ref->getCommand()->copyBytesForNetPacket(&bytes[0], *ref));
	deleteInstance(ref);
	return bytes;
}

SlotMaskType readRelay(const std::vector<UnsignedByte> &bytes)
{
	NetCommandRef *ref = NetPacket::ConstructNetCommandMsgFromRawData(&bytes[0], (UnsignedInt)bytes.size());
	EXPECT_NE(ref, nullptr);
	if (ref == nullptr)
		return 0;
	const SlotMaskType relay = ref->getRelay();
	deleteInstance(ref);
	return relay;
}

// Index of the byte after the relay field tag.
size_t relayValueIndex(const std::vector<UnsignedByte> &bytes)
{
	for (size_t i = 0; i < bytes.size(); ++i)
	{
		if (bytes[i] == 'R')
			return i + 1;
	}
	return bytes.size();
}

}

TEST(GenOnlineSlots, WritesAndReadsOneByteMaskInEightSlotGame)
{
	UnsignedByte buf[2] = { 0xAA, 0xAA };
	EXPECT_EQ(GenOnlineWriteSlotMask(buf, 0x00FE, 8), 1u);
	EXPECT_EQ(buf[0], 0xFE);
	EXPECT_EQ(buf[1], 0xAA);
	GenOnlineSlotMask mask = 0;
	EXPECT_EQ(GenOnlineReadSlotMask(mask, buf, 2, 8), 1u);
	EXPECT_EQ(mask, 0x00FE);
}

TEST(GenOnlineSlots, WritesAndReadsTwoByteMaskInTwelveSlotGame)
{
	UnsignedByte buf[2] = { 0, 0 };
	EXPECT_EQ(GenOnlineWriteSlotMask(buf, 0x0F7E, 12), 2u);
	EXPECT_EQ(buf[0], 0x7E);
	EXPECT_EQ(buf[1], 0x0F);
	GenOnlineSlotMask mask = 0;
	EXPECT_EQ(GenOnlineReadSlotMask(mask, buf, 2, 12), 2u);
	EXPECT_EQ(mask, 0x0F7E);
	EXPECT_EQ(GenOnlineReadSlotMask(mask, buf, 1, 12), 1u);
	EXPECT_EQ(mask, 0x007E);
}

TEST(GenOnlineSlots, AllSlotsMaskFollowsSlotCount)
{
	EXPECT_EQ(GenOnlineAllSlotsMaskFor(8), 0x00FF);
	EXPECT_EQ(GenOnlineAllSlotsMaskFor(12), 0x0FFF);
	{
		NetworkSlots slots(12);
		EXPECT_EQ(AllSlotsMask(), 0x0FFF);
	}
	EXPECT_EQ(AllSlotsMask(), 0x00FF);
}

TEST(GenOnlineSlots, MagicFollowsSlotCount)
{
	EXPECT_EQ(GenOnlinePacketMagic(8), 0xF00E);
	EXPECT_EQ(GenOnlinePacketMagic(12), 0xF00F);
	{
		NetworkSlots slots(12);
		EXPECT_EQ(GameMagicNumber(), 0xF00F);
	}
	EXPECT_EQ(GameMagicNumber(), 0xF00E);
}

TEST(GenOnlineSlots, ReplayMagicFollowsSlotCount)
{
	EXPECT_STREQ(GenOnlineReplayMagic(8), "GENREP");
	EXPECT_STREQ(GenOnlineReplayMagic(12), "GENR12");
	EXPECT_EQ(GenOnlineReplaySlots("GENREP"), 8);
	EXPECT_EQ(GenOnlineReplaySlots("GENR12"), 12);
	EXPECT_EQ(GenOnlineReplaySlots("GENR10"), 0);
}

// A lobby list entry and a lobby state both size the game from the slots the service lists.
TEST(GenOnlineSlots, LobbySlotCountFollowsListedSlots)
{
	EXPECT_EQ(GENONLINE_MAX_SLOTS, GenOnlineSlotCountForListedSlots(12));
	EXPECT_EQ(GENONLINE_RETAIL_SLOTS, GenOnlineSlotCountForListedSlots(8));
	EXPECT_EQ(GENONLINE_RETAIL_SLOTS, GenOnlineSlotCountForListedSlots(0));
}

TEST(GenOnlineSlots, UnknownSlotCountFallsBackToEight)
{
	NetworkSlots slots(10);
	EXPECT_EQ(GenOnlineNetworkSlotCount(), 8);
}

TEST(GenOnlineSlots, MapSelectListsMapsUpToSlotCount)
{
	EXPECT_TRUE(GenOnlineMapFitsSlots(2, 8));
	EXPECT_TRUE(GenOnlineMapFitsSlots(8, 8));
	EXPECT_FALSE(GenOnlineMapFitsSlots(9, 8));
	EXPECT_FALSE(GenOnlineMapFitsSlots(12, 8));
	EXPECT_TRUE(GenOnlineMapFitsSlots(12, 12));
	EXPECT_TRUE(GenOnlineMapFitsSlots(6, 12));
	EXPECT_FALSE(GenOnlineMapFitsSlots(13, 12));
}

TEST(GenOnlineSlots, LayoutNameFollowsSlotCount)
{
	char name[64];
	ASSERT_TRUE(GenOnlineSlotLayoutName(name, sizeof(name), "Menus/ScoreScreen.wnd", 8));
	EXPECT_STREQ(name, "Menus/ScoreScreen.wnd");
	ASSERT_TRUE(GenOnlineSlotLayoutName(name, sizeof(name), "Menus/ScoreScreen.wnd", 12));
	EXPECT_STREQ(name, "Menus/ScoreScreen12.wnd");
	ASSERT_TRUE(GenOnlineSlotLayoutName(name, sizeof(name), "Diplomacy.wnd", 12));
	EXPECT_STREQ(name, "Diplomacy12.wnd");
	EXPECT_FALSE(GenOnlineSlotLayoutName(name, 8, "Diplomacy.wnd", 12));
}

TEST(GenOnlineSlots, LayoutSlotCountFollowsFileName)
{
	EXPECT_EQ(GenOnlineLayoutSlotCount("Menus/SkirmishGameOptionsMenu.wnd"), 8);
	EXPECT_EQ(GenOnlineLayoutSlotCount("Menus/SkirmishGameOptionsMenu12.wnd"), 12);
	EXPECT_EQ(GenOnlineLayoutSlotCount("Window\\Menus\\LanGameOptionsMenu12.wnd"), 12);
	EXPECT_EQ(GenOnlineLayoutSlotCount("2.wnd"), 8);
}

TEST(GenOnlineSlots, RelayKeepsRetailByteInEightSlotGame)
{
	const std::vector<UnsignedByte> bytes = packetBytes(0x00FB);
	const size_t at = relayValueIndex(bytes);
	ASSERT_LT(at + 1, bytes.size());
	EXPECT_EQ(bytes[at], 0xFB);
	EXPECT_EQ(bytes[at + 1], 'P');
	EXPECT_EQ(readRelay(bytes), 0x00FB);
}

TEST(GenOnlineSlots, RelayTakesTwoBytesInTwelveSlotGame)
{
	NetworkSlots slots(12);
	const std::vector<UnsignedByte> eight = [] { NetworkSlots retail(8); return packetBytes(0x00FB); }();
	GenOnlineSetNetworkSlotCount(12);
	const std::vector<UnsignedByte> bytes = packetBytes(0x0BFB);
	EXPECT_EQ(bytes.size(), eight.size() + 1);
	const size_t at = relayValueIndex(bytes);
	ASSERT_LT(at + 2, bytes.size());
	EXPECT_EQ(bytes[at], 0xFB);
	EXPECT_EQ(bytes[at + 1], 0x0B);
	EXPECT_EQ(bytes[at + 2], 'P');
	EXPECT_EQ(readRelay(bytes), 0x0BFB);
}

namespace
{

// The map path of the options string goes through the file systems, so the fixture sets them up on a scratch folder.
class GenOnlineGameInfoString : public FileSystemTestFixture
{
protected:
	void SetUp() override
	{
		FileSystemTestFixture::SetUp();
		if (TheGlobalData == nullptr)
			TheWritableGlobalData = m_ownGlobalData = NEW GlobalData;
		if (TheMapCache == nullptr)
			TheMapCache = m_ownMapCache = NEW MapCache;
		if (TheGameState == nullptr)
			TheGameState = m_ownGameState = NEW GameState;
		// Slot states take their names from the strings, an empty string table names them as missing.
		if (TheGameText == nullptr)
			TheGameText = m_ownGameText = CreateGameTextInterface();
		// The parser checks colours and armies against these, empty they leave only random values.
		if (TheMultiplayerSettings == nullptr)
			TheMultiplayerSettings = m_ownMultiplayerSettings = NEW MultiplayerSettings;
		if (ThePlayerTemplateStore == nullptr)
			ThePlayerTemplateStore = m_ownPlayerTemplateStore = NEW PlayerTemplateStore;
	}

	void TearDown() override
	{
		if (m_ownPlayerTemplateStore != nullptr)
		{
			delete m_ownPlayerTemplateStore;
			ThePlayerTemplateStore = nullptr;
		}
		if (m_ownMultiplayerSettings != nullptr)
		{
			delete m_ownMultiplayerSettings;
			TheMultiplayerSettings = nullptr;
		}
		if (m_ownGameText != nullptr)
		{
			delete m_ownGameText;
			TheGameText = nullptr;
		}
		if (m_ownGameState != nullptr)
		{
			delete m_ownGameState;
			TheGameState = nullptr;
		}
		if (m_ownMapCache != nullptr)
		{
			delete m_ownMapCache;
			TheMapCache = nullptr;
		}
		if (m_ownGlobalData != nullptr)
		{
			delete m_ownGlobalData;
			TheWritableGlobalData = nullptr;
		}
		FileSystemTestFixture::TearDown();
	}

	static void fill(GameInfo &game, Int slots)
	{
		game.reset();
		game.setSlotCount(slots);
		game.setMap("Maps\\Alpine Assault\\Alpine Assault.map");
		game.setSeed(1234);
		for (Int i = 0; i < slots; ++i)
		{
			GameSlot slot;
			slot.setState(SLOT_OPEN);
			game.setSlot(i, slot);
		}
		GameSlot human;
		human.setState(SLOT_PLAYER, L"Alice", 0x0A000001);
		game.setSlot(0, human);
		GameSlot ai;
		ai.setState(SLOT_EASY_AI);
		game.setSlot(slots - 1, ai);
	}

	// Adds colours the way the INI does, those from wideFrom on are marked for 12 slot games only.
	static void addColors(Int count, Int wideFrom)
	{
		for (Int i = 0; i < count; ++i)
		{
			char name[16];
			snprintf(name, sizeof(name), "Color%d", i);
			TheMultiplayerSettings->newMultiplayerColorDefinition(AsciiString(name))->setWideSlotsOnly(i >= wideFrom);
		}
	}

	static AsciiString slotList(const AsciiString &options)
	{
		const char *list = strstr(options.str(), ";S=");
		return list ? AsciiString(list) : AsciiString::TheEmptyString;
	}

	GlobalData *m_ownGlobalData = nullptr;
	MapCache *m_ownMapCache = nullptr;
	GameState *m_ownGameState = nullptr;
	GameTextInterface *m_ownGameText = nullptr;
	MultiplayerSettings *m_ownMultiplayerSettings = nullptr;
	PlayerTemplateStore *m_ownPlayerTemplateStore = nullptr;
};

}

TEST_F(GenOnlineGameInfoString, ShownSlotsGrowOnlyWhenASlotPastEightIsUsed)
{
	SkirmishGameInfo game;
	fill(game, 12);
	GameSlot closed;
	closed.setState(SLOT_CLOSED);
	for (Int i = GENONLINE_RETAIL_SLOTS; i < 12; ++i)
		game.setSlot(i, closed);
	EXPECT_EQ(GenOnlineShownSlotCount(&game), 8);

	GameSlot open;
	open.setState(SLOT_OPEN);
	game.setSlot(9, open);
	EXPECT_EQ(GenOnlineShownSlotCount(&game), 12);

	SkirmishGameInfo retail;
	fill(retail, 8);
	EXPECT_EQ(GenOnlineShownSlotCount(&retail), 8);
	EXPECT_EQ(GenOnlineShownSlotCount(nullptr), 8);
}

TEST_F(GenOnlineGameInfoString, ColorsPastEightStaySelectableWhileASlotHoldsOne)
{
	addColors(12, 8);
	SkirmishGameInfo game;
	fill(game, 12);
	GameSlot closed;
	closed.setState(SLOT_CLOSED);
	for (Int i = GENONLINE_RETAIL_SLOTS; i < 12; ++i)
		game.setSlot(i, closed);
	EXPECT_EQ(GenOnlineColorCount(&game), 8);

	game.getSlot(0)->setColor(10);
	EXPECT_EQ(GenOnlineColorCount(&game), 12);
}

TEST_F(GenOnlineGameInfoString, ColorCountAfterCloseIgnoresOpenSlots)
{
	addColors(12, 8);
	SkirmishGameInfo game;
	fill(game, 12);
	GameSlot closed;
	closed.setState(SLOT_CLOSED);
	for (Int i = GENONLINE_RETAIL_SLOTS; i < 12; ++i)
		game.setSlot(i, closed);
	GameSlot open;
	open.setState(SLOT_OPEN);
	game.setSlot(9, open);
	EXPECT_EQ(GenOnlineColorCount(&game), 12);
	EXPECT_EQ(GenOnlineColorCount(&game, TRUE), 8);
}

TEST_F(GenOnlineGameInfoString, ModColorsPastEightStayOfferedInEightSlotGame)
{
	addColors(14, 10);
	SkirmishGameInfo game;
	fill(game, 12);
	GameSlot closed;
	closed.setState(SLOT_CLOSED);
	for (Int i = GENONLINE_RETAIL_SLOTS; i < 12; ++i)
		game.setSlot(i, closed);
	EXPECT_EQ(GenOnlineColorCount(&game), 10);
	EXPECT_EQ(GenOnlineColorCount(&game, TRUE), 10);

	game.getSlot(0)->setColor(12);
	EXPECT_EQ(GenOnlineColorCount(&game), 14);
}

TEST_F(GenOnlineGameInfoString, ColorsWithoutTheWideMarkAllStayOffered)
{
	addColors(6, 6);
	SkirmishGameInfo game;
	fill(game, 8);
	EXPECT_EQ(GenOnlineColorCount(&game), 6);
}

TEST_F(GenOnlineGameInfoString, EightSlotStringKeepsRetailSlotList)
{
	SkirmishGameInfo game;
	fill(game, 8);
	const AsciiString options = GameInfoToAsciiString(&game);
	EXPECT_STREQ(slotList(options).str(), ";S=HAlice,A000001,0,TT,-1,-1,-1,-1,1:O:O:O:O:O:O:CE,-1,-1,-1,-1:;");

	SkirmishGameInfo parsed;
	parsed.setSlotCount(12);
	ASSERT_TRUE(ParseAsciiStringToGameInfo(&parsed, options));
	EXPECT_EQ(parsed.getSlotCount(), 8);
	EXPECT_TRUE(parsed.getSlot(7)->isAI());
	EXPECT_EQ(parsed.getSlot(8)->getState(), SLOT_CLOSED);
	EXPECT_STREQ(GameInfoToAsciiString(&parsed).str(), options.str());
}

TEST_F(GenOnlineGameInfoString, TwelveSlotStringRoundTrips)
{
	SkirmishGameInfo game;
	fill(game, 12);
	const AsciiString options = GameInfoToAsciiString(&game);
	EXPECT_STREQ(slotList(options).str(), ";S=HAlice,A000001,0,TT,-1,-1,-1,-1,1:O:O:O:O:O:O:O:O:O:O:CE,-1,-1,-1,-1:;");

	SkirmishGameInfo parsed;
	ASSERT_TRUE(ParseAsciiStringToGameInfo(&parsed, options));
	EXPECT_EQ(parsed.getSlotCount(), 12);
	EXPECT_TRUE(parsed.getSlot(11)->isAI());
	EXPECT_STREQ(GameInfoToAsciiString(&parsed).str(), options.str());
}

// The LAN packet holds the options of eight players with long names, twelve players never fit.
TEST_F(GenOnlineGameInfoString, LanOptionsFitEightPlayersButNotTwelve)
{
	SkirmishGameInfo game;
	fill(game, 12);
	for (Int i = 0; i < 12; ++i)
	{
		GameSlot human;
		UnicodeString name;
		name.format(L"LongPlayer%02d", i);
		human.setState(SLOT_PLAYER, name, 0x0A000001 + i);
		game.setSlot(i, human);
		if (i < 8)
			EXPECT_TRUE(GenOnlineLanOptionsFit(&game)) << "players " << i + 1;
	}
	EXPECT_FALSE(GenOnlineLanOptionsFit(&game));
}

TEST_F(GenOnlineGameInfoString, SlotListOfOtherLengthIsRefused)
{
	SkirmishGameInfo game;
	fill(game, 8);
	AsciiString options = GameInfoToAsciiString(&game);
	AsciiString nine = options;
	nine.removeLastChar();
	nine.concat("O:;");
	SkirmishGameInfo parsed;
	EXPECT_FALSE(ParseAsciiStringToGameInfo(&parsed, nine));
}
#endif
