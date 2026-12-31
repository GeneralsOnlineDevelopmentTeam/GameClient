#include <gtest/gtest.h>

#include "GameNetwork/GenOnline/GenOnlineLogFile.h"

#include <algorithm>

#if defined(_WIN32)
TEST(GenOnlineLogFile, SessionHeaderNamesTheMemoryProtections)
{
	const MemoryProtections protections = GetMemoryProtections();
	for (const char* state : { protections.dep, protections.bottomUpAslr, protections.controlFlowGuard })
	{
		EXPECT_TRUE(std::string(state) == "on" || std::string(state) == "off") << state;
	}

	const std::vector<std::string> lines = GetSystemInfoLogLines();
	const std::string expected = std::string("Memory protection: DEP ") + protections.dep + ", bottom-up ASLR " + protections.bottomUpAslr + ", CFG " + protections.controlFlowGuard;
	EXPECT_EQ(1, std::count(lines.begin(), lines.end(), expected));
}

TEST(GenOnlineLogFile, BottomUpAslrIsOnlyEnabledWhenReadableAndOff)
{
	EXPECT_TRUE(ShouldEnableBottomUpAslr(true, false));
	EXPECT_FALSE(ShouldEnableBottomUpAslr(true, true));
	EXPECT_FALSE(ShouldEnableBottomUpAslr(false, false));
	EXPECT_FALSE(ShouldEnableBottomUpAslr(false, true));
}

TEST(GenOnlineLogFile, SessionHeaderNamesTheAslrEnforcement)
{
	const std::vector<std::string> lines = GetSystemInfoLogLines();
	EXPECT_EQ(1, std::count(lines.begin(), lines.end(), "ASLR enforcement: " + BottomUpAslrEnforcementForLog()));
}
#endif
