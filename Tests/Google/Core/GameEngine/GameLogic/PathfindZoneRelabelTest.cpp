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

#include <gtest/gtest.h>

#include <cstdlib>
#include <vector>

#include "Common/GameDefines.h"
#include "Common/GameType.h"
#include "Lib/BaseType.h"
#include "GameLogic/Pathfinder/ZoneBlock.h"

// PathfindZoneRelabel::resolve must leave the array exactly as ZoneBlock::resolveZones does, for arrays
// that start as the identity (zone labelling) and for arbitrary ones (flattenZones).
TEST(PathfindZoneRelabel, MatchesResolveZones)
{
	srand(777);
	for (int round = 0; round < 3000; ++round)
	{
		const int n = 2 + rand() % 300;
		std::vector<zoneStorageType> a(n), b(n);
		const int kind = round % 3;
		for (int i = 0; i < n; ++i)
		{
			if (kind == 0)
				a[i] = (zoneStorageType)i; // identity, as when the tables are built
			else if (kind == 1)
				a[i] = (zoneStorageType)(rand() % n); // arbitrary
			else
				a[i] = (zoneStorageType)(rand() % (i + 1)); // values below the index, like a flattened array
		}
		b = a;
		PathfindZoneRelabel<zoneStorageType> relabel;
		relabel.build(&b[0], n, n);
		const int merges = rand() % (2 * n);
		for (int m = 0; m < merges; ++m)
		{
			const int s = 1 + rand() % (n - 1), t = 1 + rand() % (n - 1); // zone 0 is the unset flag
			if (a[s] == 0 || a[t] == 0)
				continue;
			ZoneBlock::resolveZones(s, t, &a[0], n);
			relabel.resolve(s, t, &b[0]);
			ASSERT_EQ(a, b);
		}
	}
}

// Zone labelling: the tracked size grows as zones are created, entries above it stay identity.
TEST(PathfindZoneRelabel, MatchesResolveZonesWhileLabelling)
{
	srand(778);
	for (int round = 0; round < 1000; ++round)
	{
		const int cap = 400;
		std::vector<zoneStorageType> a(cap), b(cap);
		for (int i = 0; i < cap; ++i)
			a[i] = b[i] = (zoneStorageType)i;
		PathfindZoneRelabel<zoneStorageType> relabel;
		relabel.clear(cap);
		relabel.add(&b[0], 0);
		int maxZone = 1;
		for (int step = 0; step < 600 && maxZone < cap; ++step)
		{
			if (rand() % 3 == 0)
			{
				relabel.add(&b[0], maxZone);
				++maxZone;
			}
			else if (maxZone > 2)
			{
				const int s = 1 + rand() % (maxZone - 1), t = 1 + rand() % (maxZone - 1);
				ZoneBlock::resolveZones(s, t, &a[0], maxZone);
				relabel.resolve(s, t, &b[0]);
				ASSERT_EQ(a, b);
			}
		}
	}
}
