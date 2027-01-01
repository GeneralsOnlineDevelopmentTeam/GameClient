#include <gtest/gtest.h>

#include "GameNetwork/GenOnline/GenOnlineQRCode.h"

TEST(GenOnlineQRCode, EncodesAVerificationAddress)
{
	const GenOnlineQRCode::Matrix qr = GenOnlineQRCode::Encode("https://login.generals.online/device?user_code=WDJB-MJHT");
	// 56 bytes at medium error correction need version 4, 33 modules a side.
	ASSERT_EQ(qr.size, 33);
	ASSERT_EQ(qr.dark.size(), 33u * 33u);
	// The finder patterns: a dark ring with a light ring inside around a dark core, in three corners.
	for (int corner = 0; corner < 3; ++corner)
	{
		const int left = corner == 1 ? qr.size - 7 : 0;
		const int top = corner == 2 ? qr.size - 7 : 0;
		EXPECT_TRUE(qr.IsDark(left, top));
		EXPECT_TRUE(qr.IsDark(left + 6, top + 6));
		EXPECT_FALSE(qr.IsDark(left + 1, top + 1));
		EXPECT_TRUE(qr.IsDark(left + 3, top + 3));
	}
	EXPECT_FALSE(qr.IsDark(-1, 0));
	EXPECT_FALSE(qr.IsDark(qr.size, 0));
}

TEST(GenOnlineQRCode, TheSameTextGivesTheSameCode)
{
	const GenOnlineQRCode::Matrix first = GenOnlineQRCode::Encode("https://login.generals.online/device");
	const GenOnlineQRCode::Matrix second = GenOnlineQRCode::Encode("https://login.generals.online/device");
	EXPECT_EQ(first.size, second.size);
	EXPECT_EQ(first.dark, second.dark);
}

TEST(GenOnlineQRCode, TextTooLongForAQRCodeGivesNone)
{
	EXPECT_EQ(GenOnlineQRCode::Encode(std::string(4000, 'a')).size, 0);
}
