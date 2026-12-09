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
#include <list>
#include <vector>

#include "GameLogic/Pathfinder/PathfindOpenHeap.h"

namespace
{
struct Node { unsigned int total; unsigned int soFar; unsigned int seq; int index; bool open; };

// The same rule as PathfindCell::hasHigherPriority.
bool higher(const Node *a, const Node *b)
{
	if (a->total == b->total)
		return a->soFar > b->soFar;
	return a->total < b->total;
}

struct Traits
{
	static bool higherPriority(const Node *a, const Node *b) { return higher(a, b); }
	static unsigned int &seq(Node *n) { return n->seq; }
	static int &index(Node *n) { return n->index; }
};

// The sorted list's insert: after every node the new one does not beat.
void listInsert(std::list<Node *> &l, Node *n)
{
	std::list<Node *>::iterator it = l.begin();
	while (it != l.end() && !higher(n, *it))
		++it;
	l.insert(it, n);
}
}

// The heap must pop in exactly the order of the sorted open list it replaced, ties included.
TEST(PathfindOpenHeap, PopOrderMatchesSortedList)
{
	srand(12345);
	for (int round = 0; round < 200; ++round)
	{
		const int nodes = 50 + rand() % 400;
		const unsigned int costRange = 1 + rand() % 40; // small ranges force many equal priorities
		std::vector<Node> pool(nodes);
		for (int i = 0; i < nodes; ++i) { pool[i].index = -1; pool[i].open = false; }
		PathfindOpenHeap<Node, Traits> heap;
		std::list<Node *> ref;
		for (int step = 0; step < 4000; ++step)
		{
			Node *n = &pool[rand() % nodes];
			const int op = rand() % 10;
			if (op < 5)
			{
				// Open a node, or reopen it at a new cost the way examineNeighboringCells does (remove, set cost, insert).
				if (n->open) { heap.remove(n); ref.remove(n); }
				n->total = rand() % costRange;
				n->soFar = rand() % (n->total + 1);
				heap.push(n);
				listInsert(ref, n);
				n->open = true;
			}
			else if (op < 8 && !ref.empty())
			{
				Node *h = heap.getHead();
				ASSERT_EQ(h, ref.front());
				heap.remove(h);
				ref.pop_front();
				h->open = false;
			}
			else if (n->open)
			{
				heap.remove(n);
				ref.remove(n);
				n->open = false;
				ASSERT_EQ(n->index, -1);
			}
			ASSERT_EQ(heap.size(), (int)ref.size());
			ASSERT_EQ(heap.getHead(), ref.empty() ? nullptr : ref.front());
		}
		while (!ref.empty())
		{
			ASSERT_EQ(heap.getHead(), ref.front());
			heap.remove(heap.getHead());
			ref.pop_front();
		}
		EXPECT_TRUE(heap.empty());
	}
}
