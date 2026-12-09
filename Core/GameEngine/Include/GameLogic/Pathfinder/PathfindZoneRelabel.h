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

#pragma once

#include <vector>

// Fast exact replacement for ZoneBlock::resolveZones() during a zone rebuild.
//
// resolveZones(src, tgt, eq, size) reads s = eq[src] and t = eq[tgt], picks f = eq[min(s, t)], then scans
// every index below size and sets eq[i] = f wherever eq[i] was s or t. A full map rebuild does thousands of
// these, each scanning thousands of entries. This keeps, for every value, the list of indices that hold it,
// so a merge only rewrites the indices whose value changes. While every tracked index and every value stays
// below the capacity, it writes exactly the same values to exactly the same entries as the scan, so zone
// numbers and equivalences stay identical. All zone tables meet that (their values are below m_maxZone);
// anything outside it is ignored rather than written out of bounds.
//
// Use: build() over the array (or start empty and add() each index as it comes into use), then resolve()
// instead of resolveZones(). Only indices that were built or added take part, which matches resolveZones'
// size bound when exactly the indices below that size are tracked.
template <class Value>
class PathfindZoneRelabel
{
public:
	// Track no index yet; values and indices must stay below capacity.
	void clear(int capacity)
	{
		m_head.assign(capacity, -1);
		m_tail.resize(capacity);
		m_next.resize(capacity);
	}

	// Track index i, which currently holds value eq[i].
	void add(const Value *eq, int i)
	{
		if (i < 0 || i >= capacity())
			return; // outside the precondition above
		const int v = eq[i];
		if (v >= capacity())
			return;
		m_next[i] = -1;
		if (m_head[v] < 0)
			m_head[v] = i;
		else
			m_next[m_tail[v]] = i;
		m_tail[v] = i;
	}

	// Track indices 0..size-1.
	void build(const Value *eq, int size, int capacity)
	{
		clear(capacity);
		for (int i = 0; i < size; ++i)
			add(eq, i);
	}

	void resolve(int srcZone, int targetZone, Value *eq)
	{
		const int s = eq[srcZone];
		const int t = eq[targetZone];
		const int f = (t < s) ? eq[t] : eq[s];
		moveAll(s, f, eq);
		if (t != s)
			moveAll(t, f, eq);
	}

private:
	int capacity() const { return (int)m_head.size(); }

	void moveAll(int from, int to, Value *eq)
	{
		if (from == to || from >= capacity() || to >= capacity() || m_head[from] < 0)
			return;
		for (int i = m_head[from]; i >= 0; i = m_next[i])
			eq[i] = (Value)to;
		if (m_head[to] < 0)
			m_head[to] = m_head[from];
		else
			m_next[m_tail[to]] = m_head[from];
		m_tail[to] = m_tail[from];
		m_head[from] = -1;
	}

	std::vector<int> m_head;
	std::vector<int> m_tail;
	std::vector<int> m_next;
};
