/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2027 The Generals Online Team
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

// FILE: GenOnlineDepthSort.h
// Author: Ronin, January 2027

#pragma once

#include <bit>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

// Returns the items ordered by their float z, smallest first. Items with the same z keep their order.
// The result stays valid until the next call with the same item type.
template <class Item>
Item *GenOnlineDepthSort(const Item *items, unsigned count)
{
	struct Entry
	{
		uint32_t key;
		unsigned index;
	};
	constexpr unsigned kBits = 11;
	constexpr unsigned kBuckets = 1u << kBits;
	constexpr unsigned kPasses = 3;

	static std::vector<Item> sorted;
	static std::vector<Entry> entries;
	static std::vector<Entry> spare;
	static unsigned starts[kPasses][kBuckets];

	if (sorted.size() < count)
	{
		sorted.resize(count);
		entries.resize(count);
		spare.resize(count);
	}
	for (unsigned pass = 0; pass < kPasses; ++pass)
	{
		for (unsigned bucket = 0; bucket < kBuckets; ++bucket)
		{
			starts[pass][bucket] = 0;
		}
	}

	for (unsigned i = 0; i < count; ++i)
	{
		// Flipping the bits this way makes the integer order match the float order. A z that is not a number counts as 0.
		const uint32_t bits = std::bit_cast<uint32_t>(std::isfinite(items[i].z) ? items[i].z : 0.0f);
		const uint32_t key = (bits & 0x80000000u) != 0 ? ~bits : (bits | 0x80000000u);
		entries[i].key = key;
		entries[i].index = i;
		++starts[0][key & (kBuckets - 1)];
		++starts[1][(key >> kBits) & (kBuckets - 1)];
		++starts[2][key >> (2 * kBits)];
	}

	Entry *from = entries.data();
	Entry *to = spare.data();
	for (unsigned pass = 0; pass < kPasses; ++pass)
	{
		unsigned *start = starts[pass];
		unsigned sum = 0;
		for (unsigned bucket = 0; bucket < kBuckets; ++bucket)
		{
			const unsigned size = start[bucket];
			start[bucket] = sum;
			sum += size;
		}
		const unsigned shift = pass * kBits;
		for (unsigned i = 0; i < count; ++i)
		{
			to[start[(from[i].key >> shift) & (kBuckets - 1)]++] = from[i];
		}
		std::swap(from, to);
	}

	for (unsigned i = 0; i < count; ++i)
	{
		sorted[i] = items[from[i].index];
	}
	return sorted.data();
}
