#include <gtest/gtest.h>
#include <algorithm>
#include <vector>
#include "../../src/game/server/nav_open_order.h"

TEST(NavOpenOrder, DecreasePreservesStableOrderAndBothEnds) {
    struct Node { Node *prev, *next; int cost; };
    for (int n = 1; n <= 24; ++n) {
        for (int id = 0; id < n; ++id) {
            for (int value = -1; value <= id / 3; ++value) {
                Node nodes[24];
                std::vector<Node*> expected;
                for (int i = 0; i < n; ++i) {
                    nodes[i] = {i ? nodes+i-1 : nullptr, i+1<n ? nodes+i+1 : nullptr, i/3};
                    expected.push_back(nodes+i);
                }
                Node *head = nodes, *tail = nodes+n-1;
                nodes[id].cost = value;
                auto cost = [](Node *p) { return p->cost; };
                std::stable_sort(expected.begin(), expected.end(),
                    [&](Node *a, Node *b) { return cost(a) < cost(b); });
                NavOpenOrder::Decrease(nodes+id, head, tail,
                    [](Node *p) -> Node*& { return p->prev; },
                    [](Node *p) -> Node*& { return p->next; }, cost);
                ASSERT_EQ(head, expected.front());
                ASSERT_EQ(tail, expected.back());
                for (int i = 0; i < n; ++i) {
                    ASSERT_EQ(expected[i]->prev, i ? expected[i-1] : nullptr);
                    ASSERT_EQ(expected[i]->next, i+1<n ? expected[i+1] : nullptr);
                }
            }
        }
    }
}
