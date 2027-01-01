#include <gtest/gtest.h>

#include "GameNetwork/GenOnline/MatchKeys.h"

namespace
{
bool Announce(const MatchKeys& from, MatchKeys& to)
{
	const std::vector<uint8_t> message = from.BuildAnnouncement();
	const char* reason = nullptr;
	bool changed = false;
	return to.OnAnnouncement(from.GetLocalUserID(), message.data(), message.size(), reason, changed);
}

bool ReportStatus(const MatchKeys& from, MatchKeys& to)
{
	const std::vector<uint8_t> message = from.BuildStatus();
	const char* reason = nullptr;
	bool changed = false;
	return to.OnStatus(from.GetLocalUserID(), message.data(), message.size(), reason, changed);
}
}

TEST(GenOnlineMatchKeys, APeerCountsAsKeyedOnceBothSidesHoldTheOtherKey)
{
	MatchKeys one;
	MatchKeys two;
	ASSERT_TRUE(one.BeginLobby(1));
	ASSERT_TRUE(two.BeginLobby(2));
	EXPECT_TRUE(one.GetKeyedPeers().empty());

	ASSERT_TRUE(Announce(two, one));
	EXPECT_TRUE(one.GetKeyedPeers().empty());

	ASSERT_TRUE(ReportStatus(two, one));
	EXPECT_TRUE(one.GetKeyedPeers().empty());

	ASSERT_TRUE(Announce(one, two));
	ASSERT_TRUE(ReportStatus(two, one));
	EXPECT_EQ(one.GetKeyedPeers(), std::vector<int64_t>({ 2 }));
	EXPECT_TRUE(two.GetKeyedPeers().empty());

	ASSERT_TRUE(ReportStatus(one, two));
	EXPECT_EQ(two.GetKeyedPeers(), std::vector<int64_t>({ 1 }));
}

TEST(GenOnlineMatchKeys, ADroppedPeerIsNoLongerKeyed)
{
	MatchKeys one;
	MatchKeys two;
	ASSERT_TRUE(one.BeginLobby(1));
	ASSERT_TRUE(two.BeginLobby(2));
	ASSERT_TRUE(Announce(two, one));
	ASSERT_TRUE(Announce(one, two));
	ASSERT_TRUE(ReportStatus(two, one));
	ASSERT_EQ(one.GetKeyedPeers().size(), 1u);

	one.DropPeer(2);
	EXPECT_TRUE(one.GetKeyedPeers().empty());
}

TEST(GenOnlineMatchKeys, NoPeerIsKeyedWithoutAKeyOfOurOwn)
{
	MatchKeys keys;
	EXPECT_TRUE(keys.GetKeyedPeers().empty());
}
