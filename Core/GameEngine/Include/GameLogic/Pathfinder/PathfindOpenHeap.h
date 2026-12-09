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

// Binary min heap for the pathfinder's A* open list.
//
// The open list was a linked list kept sorted by inserting each cell after every cell it does not
// beat on priority. Its pop order is therefore "highest priority first, and among equal priority
// the one inserted first". Keying the heap on (priority, insertion sequence) gives exactly that order,
// so searches visit the same cells in the same order and logic stays CRC identical.
// Insert and remove are O(log n) instead of O(n).
//
// Traits supplies higherPriority(a, b), seq(node) and index(node); index is the node's slot, -1 when not in the heap.
template <class Node, class Traits>
class PathfindOpenHeap
{
public:
	PathfindOpenHeap() : m_seq(0), m_generation(0) {}

	// Forgets the nodes without touching them, like the old list's reset.
	void reset() { m_heap.clear(); m_seq = 0; ++m_generation; }

	bool empty() const { return m_heap.empty(); }
	int size() const { return (int)m_heap.size(); }
	Node *getHead() const { return m_heap.empty() ? nullptr : m_heap[0]; }
	Node *at(int i) const { return m_heap[i]; }

	// Changes whenever the heap is reset or a node goes into an empty heap, so at least once per search.
	unsigned int getGeneration() const { return m_generation; }

	void push(Node *n)
	{
		if (m_heap.empty())
			++m_generation;
		Traits::seq(n) = m_seq++;
		m_heap.push_back(n);
		Traits::index(n) = (int)m_heap.size() - 1;
		siftUp((int)m_heap.size() - 1);
	}

	void remove(Node *n)
	{
		const int i = Traits::index(n);
		if (i < 0 || i >= (int)m_heap.size() || m_heap[i] != n)
			return;
		Traits::index(n) = -1;
		Node *last = m_heap.back();
		m_heap.pop_back();
		if (i == (int)m_heap.size())
			return;
		place(i, last);
		if (i > 0 && less(m_heap[i], m_heap[(i - 1) / 2]))
			siftUp(i);
		else
			siftDown(i);
	}

	static bool less(Node *a, Node *b)
	{
		if (Traits::higherPriority(a, b))
			return true;
		if (Traits::higherPriority(b, a))
			return false;
		return Traits::seq(a) < Traits::seq(b);
	}

private:
	void place(int i, Node *n) { m_heap[i] = n; Traits::index(n) = i; }

	void siftUp(int i)
	{
		Node *n = m_heap[i];
		while (i > 0)
		{
			const int p = (i - 1) / 2;
			if (!less(n, m_heap[p]))
				break;
			place(i, m_heap[p]);
			i = p;
		}
		place(i, n);
	}

	void siftDown(int i)
	{
		const int count = (int)m_heap.size();
		Node *n = m_heap[i];
		for (;;)
		{
			int c = 2 * i + 1;
			if (c >= count)
				break;
			if (c + 1 < count && less(m_heap[c + 1], m_heap[c]))
				++c;
			if (!less(m_heap[c], n))
				break;
			place(i, m_heap[c]);
			i = c;
		}
		place(i, n);
	}

	std::vector<Node *> m_heap;
	unsigned int m_seq;
	unsigned int m_generation;
};
