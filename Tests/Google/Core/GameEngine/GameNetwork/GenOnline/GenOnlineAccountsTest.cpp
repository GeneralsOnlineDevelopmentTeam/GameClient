#include <gtest/gtest.h>

#include "GameNetwork/GenOnline/CredentialStore.h"
#include "GameNetwork/GenOnline/GenOnlineAccounts.h"
#include "GameNetwork/GenOnline/ServiceEndpointPolicy.h"

using namespace GenOnlineAccounts;

namespace
{
SavedAccount Account(int64_t userId, const std::string& name, int64_t lastUsed, const std::string& token)
{
	SavedAccount account;
	account.userId = userId;
	account.displayName = name;
	account.lastUsed = lastUsed;
	account.refreshToken = token;
	return account;
}

ServerChoice Custom(const std::string& address)
{
	ServerChoice choice;
	choice.mode = "custom";
	choice.address = address;
	return choice;
}
}

TEST(GenOnlineAccounts, HoldsAtMostThreeAccounts)
{
	AccountList list;
	EXPECT_TRUE(CanAdd(list));
	const int first = Upsert(list, Account(1, "One", 100, "t1"), 0);
	Upsert(list, Account(2, "Two", 200, "t2"), 0);
	Upsert(list, Account(3, "Three", 300, "t3"), 0);
	EXPECT_FALSE(CanAdd(list));

	// Past the limit the least recently used account goes.
	const int fourth = Upsert(list, Account(4, "Four", 400, "t4"), 0);
	ASSERT_EQ(list.accounts.size(), MAX_ACCOUNTS);
	EXPECT_EQ(Find(list, first), nullptr);
	ASSERT_NE(Find(list, fourth), nullptr);
	EXPECT_EQ(Find(list, fourth)->displayName, "Four");
}

TEST(GenOnlineAccounts, TheSameUserOnTheSameServerUpdatesItsEntry)
{
	AccountList list;
	const int id = Upsert(list, Account(7, "Old name", 100, "old"), 0);
	EXPECT_EQ(Upsert(list, Account(7, "New name", 200, "new"), 0), id);
	ASSERT_EQ(list.accounts.size(), 1u);
	EXPECT_EQ(list.accounts[0].displayName, "New name");
	EXPECT_EQ(list.accounts[0].refreshToken, "new");

	// The same user on a custom server is another account.
	SavedAccount custom = Account(7, "New name", 300, "custom");
	custom.server = Custom("https://server.example");
	EXPECT_NE(Upsert(list, custom, 0), id);
	EXPECT_EQ(list.accounts.size(), 2u);
}

TEST(GenOnlineAccounts, SigningInAsAnotherSavedUserMergesTheEntries)
{
	AccountList list;
	const int a = Upsert(list, Account(1, "One", 100, "t1"), 0);
	const int b = Upsert(list, Account(2, "Two", 200, "t2"), 0);
	// The login of card a expired and the player signed in again as user 2.
	EXPECT_EQ(Upsert(list, Account(2, "Two", 300, "t2b"), a), a);
	ASSERT_EQ(list.accounts.size(), 1u);
	EXPECT_EQ(Find(list, b), nullptr);
	EXPECT_EQ(Find(list, a)->refreshToken, "t2b");
}

TEST(GenOnlineAccounts, ARemovedDefaultPassesToTheMostRecentAccount)
{
	AccountList list;
	const int a = Upsert(list, Account(1, "One", 100, "t1"), 0);
	const int b = Upsert(list, Account(2, "Two", 300, "t2"), 0);
	const int c = Upsert(list, Account(3, "Three", 200, "t3"), 0);
	SetDefault(list, a);
	ASSERT_EQ(DefaultAccount(list)->id, a);

	Remove(list, a);
	ASSERT_NE(DefaultAccount(list), nullptr);
	EXPECT_EQ(DefaultAccount(list)->id, b);

	Remove(list, c);
	EXPECT_EQ(DefaultAccount(list)->id, b);
	Remove(list, b);
	EXPECT_EQ(DefaultAccount(list), nullptr);
	EXPECT_TRUE(list.accounts.empty());
}

TEST(GenOnlineAccounts, OrdersByLastUse)
{
	AccountList list;
	Upsert(list, Account(1, "One", 100, "t1"), 0);
	Upsert(list, Account(2, "Two", 300, "t2"), 0);
	Upsert(list, Account(3, "Three", 200, "t3"), 0);
	const std::vector<const SavedAccount*> ordered = Ordered(list);
	ASSERT_EQ(ordered.size(), 3u);
	EXPECT_EQ(ordered[0]->displayName, "Two");
	EXPECT_EQ(ordered[1]->displayName, "Three");
	EXPECT_EQ(ordered[2]->displayName, "One");
}

TEST(GenOnlineAccounts, RoundTripsThroughJson)
{
	AccountList list;
	SavedAccount custom = Account(2, "Two", 200, "t2");
	custom.server = Custom("https://server.example:8443");
	custom.permissionTicket = "ticket";
	Upsert(list, Account(1, "One", 100, "t1"), 0);
	SetDefault(list, Upsert(list, custom, 0));

	const AccountList read = FromJson(ToJson(list));
	ASSERT_EQ(read.accounts.size(), 2u);
	ASSERT_NE(DefaultAccount(read), nullptr);
	EXPECT_EQ(DefaultAccount(read)->displayName, "Two");
	EXPECT_EQ(DefaultAccount(read)->server, Custom("https://server.example:8443"));
	EXPECT_EQ(DefaultAccount(read)->permissionTicket, "ticket");
	EXPECT_EQ(DefaultAccount(read)->refreshToken, "t2");
}

TEST(GenOnlineAccounts, ReadingDropsBrokenEntries)
{
	const AccountList read = FromJson(R"({"default":9,"accounts":[{"id":1,"user_id":0,"refresh_token":"","server_mode":"automatic"},)"
		R"({"id":2,"user_id":2,"refresh_token":"t","server_mode":"other"},{"id":3,"user_id":3,"refresh_token":"t","server_mode":"automatic"},)"
		R"({"id":3,"user_id":4,"refresh_token":"t","server_mode":"automatic"},{"id":5,"user_id":5,"refresh_token":"t","server_mode":"automatic"},)"
		R"({"id":6,"user_id":6,"refresh_token":"t","server_mode":"automatic"}]})");
	ASSERT_EQ(read.accounts.size(), MAX_ACCOUNTS);
	EXPECT_NE(read.accounts[0].id, read.accounts[1].id);
	EXPECT_EQ(read.defaultId, 0);
	EXPECT_TRUE(FromJson("not json").accounts.empty());
}

TEST(GenOnlineAccounts, ChangingTheServerDropsTheLoginButKeepsTheAccount)
{
	AccountList list;
	SavedAccount account = Account(1, "One", 100, "t1");
	account.permissionTicket = "ticket";
	const int id = Upsert(list, account, 0);
	SetDefault(list, id);

	EXPECT_FALSE(ChangeServer(list, id, ServerChoice()));
	EXPECT_EQ(Find(list, id)->refreshToken, "t1");
	ASSERT_TRUE(ChangeServer(list, id, Custom("https://server.example")));
	EXPECT_EQ(Find(list, id)->server, Custom("https://server.example"));
	EXPECT_TRUE(Find(list, id)->refreshToken.empty());
	EXPECT_TRUE(Find(list, id)->permissionTicket.empty());
	EXPECT_FALSE(ChangeServer(list, 99, ServerChoice()));

	const AccountList read = FromJson(ToJson(list));
	ASSERT_EQ(read.accounts.size(), 1u);
	EXPECT_EQ(DefaultAccount(read)->displayName, "One");
	EXPECT_EQ(DefaultAccount(read)->server, Custom("https://server.example"));
}

TEST(GenOnlineAccounts, ARejectedLoginKeepsTheAccountAndItsServer)
{
	AccountList list;
	SavedAccount account = Account(1, "One", 100, "t1");
	account.permissionTicket = "ticket";
	account.server = Custom("https://server.example");
	const int id = Upsert(list, account, 0);
	const int other = Upsert(list, Account(2, "Two", 200, "t2"), 0);
	SetDefault(list, id);
	DropLogin(list, id);
	DropLogin(list, 99);

	const AccountList read = FromJson(ToJson(list));
	ASSERT_NE(DefaultAccount(read), nullptr);
	EXPECT_EQ(DefaultAccount(read)->id, id);
	EXPECT_EQ(DefaultAccount(read)->server, Custom("https://server.example"));
	EXPECT_TRUE(DefaultAccount(read)->refreshToken.empty());
	EXPECT_TRUE(DefaultAccount(read)->permissionTicket.empty());
	EXPECT_EQ(Find(read, other)->refreshToken, "t2");
}

TEST(GenOnlineAccounts, ACarriedOverLoginSurvivesAChangeOfServerBeforeItsFirstSignIn)
{
	AccountList list;
	const int id = Upsert(list, Account(0, "", 100, "t1"), 0);
	SetDefault(list, id);
	ASSERT_TRUE(ChangeServer(list, id, Custom("https://server.example")));

	const AccountList read = FromJson(ToJson(list));
	ASSERT_NE(DefaultAccount(read), nullptr);
	EXPECT_EQ(DefaultAccount(read)->server, Custom("https://server.example"));
}

TEST(GenOnlineAccounts, TheHighestIdLeavesRoomForAnotherAccount)
{
	AccountList list = FromJson(R"({"default":0,"accounts":[{"id":2147483647,"user_id":1,"refresh_token":"t","server_mode":"automatic"},)"
		R"({"id":0,"user_id":2,"refresh_token":"t","server_mode":"automatic"}]})");
	ASSERT_EQ(list.accounts.size(), 2u);
	EXPECT_EQ(list.accounts[1].id, 1);
	EXPECT_EQ(Upsert(list, Account(3, "Three", 300, "t3"), 0), 2);
}

TEST(GenOnlineAccounts, ALateTokenReplacesOnlyTheTokenItWasIssuedFor)
{
	AccountList list;
	const int a = Upsert(list, Account(1, "One", 100, "t1"), 0);
	const int b = Upsert(list, Account(2, "Two", 200, ""), 0);
	EXPECT_TRUE(ReplaceRefreshToken(list, "t1", "t1b"));
	EXPECT_EQ(Find(list, a)->refreshToken, "t1b");
	EXPECT_FALSE(ReplaceRefreshToken(list, "t1", "t1c"));
	EXPECT_FALSE(ReplaceRefreshToken(list, "", "x"));
	EXPECT_TRUE(Find(list, b)->refreshToken.empty());
}

TEST(GenOnlineAccounts, DaysCountByLocalMidnight)
{
	const auto at = [](int year, int month, int day, int hour)
	{
		std::tm time = {};
		time.tm_year = year - 1900;
		time.tm_mon = month - 1;
		time.tm_mday = day;
		time.tm_hour = hour;
		return time;
	};
	EXPECT_EQ(CalendarDaysBetween(at(2026, 12, 30, 23), at(2026, 12, 31, 1)), 1);
	EXPECT_EQ(CalendarDaysBetween(at(2026, 12, 31, 1), at(2026, 12, 31, 23)), 0);
	EXPECT_EQ(CalendarDaysBetween(at(2026, 12, 31, 12), at(2027, 1, 2, 1)), 2);
	EXPECT_LT(CalendarDaysBetween(at(2027, 1, 1, 1), at(2026, 12, 31, 23)), 0);
}

TEST(GenOnlineAccounts, AnAutomaticAccountKeepsNoServerAddress)
{
	SavedAccount account = Account(1, "One", 100, "t1");
	account.server.address = "https://api.mirror.example";
	AccountList list;
	Upsert(list, account, 0);
	EXPECT_TRUE(FromJson(ToJson(list)).accounts[0].server.address.empty());
}

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace
{
std::string& StorePath()
{
	static std::string path;
	return path;
}

std::string ProvideStorePath()
{
	return StorePath();
}

class GenOnlineAccountStoreTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		char folder[MAX_PATH] = {};
		GetTempPathA(MAX_PATH, folder);
		StorePath() = std::string(folder) + "genonline_account_store_test_" + std::to_string(GetCurrentProcessId()) + ".json";
		DeleteFiles();
		ServiceConnection::ConfigureCredentialStore(&ProvideStorePath);
	}

	void TearDown() override
	{
		DeleteFiles();
		ServiceConnection::ConfigureCredentialStore(nullptr);
	}

	static void DeleteFiles()
	{
		DeleteFileA(StorePath().c_str());
		DeleteFileA((StorePath() + ".tmp").c_str());
		DeleteFileA((StorePath() + ".lock").c_str());
	}
};
}

TEST_F(GenOnlineAccountStoreTest, ASingleSavedLoginCarriesOverAsTheDefaultAccount)
{
	ASSERT_TRUE(ServiceConnection::SaveRefreshToken("go|genonline_zerohour", "old-token"));
	ASSERT_TRUE(ServiceConnection::SavePermissionTicket("go|genonline_zerohour", "old-ticket"));

	const AccountList list = Load("genonline_zerohour", ServerChoice());
	ASSERT_EQ(list.accounts.size(), 1u);
	ASSERT_NE(DefaultAccount(list), nullptr);
	EXPECT_EQ(DefaultAccount(list)->refreshToken, "old-token");
	EXPECT_EQ(DefaultAccount(list)->permissionTicket, "old-ticket");
	EXPECT_EQ(DefaultAccount(list)->userId, 0);
	EXPECT_EQ(DefaultAccount(list)->server, ServerChoice());

	std::string value;
	EXPECT_FALSE(ServiceConnection::LoadRefreshToken("go|genonline_zerohour", value));
	EXPECT_FALSE(ServiceConnection::LoadPermissionTicket("go|genonline_zerohour", value));
	// The carried over list is saved, so a second load reads it instead of moving anything.
	EXPECT_EQ(Load("genonline_zerohour", ServerChoice()).accounts.size(), 1u);
}

TEST_F(GenOnlineAccountStoreTest, TheSharedLoginOfAnOlderClientCarriesOverToo)
{
	ASSERT_TRUE(ServiceConnection::SaveRefreshToken("custom:https://server.example", "shared-token"));

	const AccountList list = Load("genonline_generals", Custom("https://server.example"));
	ASSERT_EQ(list.accounts.size(), 1u);
	EXPECT_EQ(list.accounts[0].refreshToken, "shared-token");
	EXPECT_EQ(list.accounts[0].server, Custom("https://server.example"));
	// The other game starts without it.
	EXPECT_TRUE(Load("genonline_zerohour", Custom("https://server.example")).accounts.empty());
}

TEST_F(GenOnlineAccountStoreTest, EachGameKeepsItsOwnAccounts)
{
	AccountList zeroHour;
	SetDefault(zeroHour, Upsert(zeroHour, Account(1, "One", 100, "zh"), 0));
	ASSERT_TRUE(Save("genonline_zerohour", zeroHour));
	AccountList generals;
	Upsert(generals, Account(1, "One", 100, "gen"), 0);
	ASSERT_TRUE(Save("genonline_generals", generals));

	EXPECT_EQ(Load("genonline_zerohour", ServerChoice()).accounts[0].refreshToken, "zh");
	EXPECT_EQ(Load("genonline_generals", ServerChoice()).accounts[0].refreshToken, "gen");
}

TEST_F(GenOnlineAccountStoreTest, RemovingTheLastAccountDoesNotBringTheOldLoginBack)
{
	ASSERT_TRUE(ServiceConnection::SaveRefreshToken("go|genonline_zerohour", "old-token"));
	AccountList list = Load("genonline_zerohour", ServerChoice());
	ASSERT_EQ(list.accounts.size(), 1u);
	Remove(list, list.accounts[0].id);
	ASSERT_TRUE(Save("genonline_zerohour", list));
	ASSERT_TRUE(ServiceConnection::SaveRefreshToken("go|genonline_zerohour", "stale-token"));

	EXPECT_TRUE(Load("genonline_zerohour", ServerChoice()).accounts.empty());
}
#endif
