#pragma once

namespace NavOpenOrder
{
// A decrease moves the node past strictly greater costs only. Locate the
// insertion point first so every affected link is written at most once.
template<class Node, class Prev, class Next, class Cost>
inline void Decrease(Node *node, Node *&head, Node *&tail, Prev prev, Next next, Cost cost)
{
    Node *oldPrev = prev(node);
    if (!oldPrev || !(cost(node) < cost(oldPrev))) return;

    Node *right = oldPrev;
    while (prev(right) && cost(node) < cost(prev(right)))
        right = prev(right);

    Node *oldNext = next(node);
    next(oldPrev) = oldNext;
    if (oldNext) prev(oldNext) = oldPrev;
    else tail = oldPrev;

    Node *left = prev(right);
    prev(node) = left;
    next(node) = right;
    prev(right) = node;
    if (left) next(left) = node;
    else head = node;
}
}
