#pragma once

// Gameplay ticks, independent of frame interpolation. Wait for neutral after
// closing so a stick or button used for selection cannot activate an item.
typedef struct {
    int ticks, open, cursor, direction, repeat, draining;
} QuickSelectState;

enum { QS_IDLE, QS_WAIT, QS_TAP, QS_CAPTURE, QS_COMMIT, QS_CANCEL };

// Stable order, so equally ranked items keep their inventory order.
static inline int QuickSelect_Sort(int* slots, int count, const unsigned* rank, int selected) {
    for (int i = 1; i < count; ++i) {
        int key = slots[i], j = i;
        while (j && rank[slots[j - 1] + 1] > rank[key + 1]) {
            slots[j] = slots[j - 1];
            --j;
        }
        slots[j] = key;
    }
    for (int i = 0; i < count; ++i)
        if (slots[i] == selected) return i;
    return 0;
}
static inline int QuickSelect_Step(QuickSelectState* s, int pressed, int held, int cancel,
                                   int direction, int count, int start) {
    if (!s->ticks && !pressed) return QS_IDLE;
    if (cancel || !count) {
        s->draining = s->open || held;
        s->open = s->ticks = 0;
        return QS_CANCEL;
    }
    if (!held) {
        int result = s->open ? QS_COMMIT : QS_TAP;
        s->draining = s->open;
        s->ticks = s->open = 0;
        return result;
    }
    if (!s->open) {
        if (++s->ticks < 5) return QS_WAIT;
        s->open = 1;
        s->cursor = start;
        s->direction = s->repeat = 0;
    }
    if (direction && (direction != s->direction || --s->repeat <= 0)) {
        s->cursor = (s->cursor + direction + count) % count;
        s->repeat = direction == s->direction ? 3 : 8;
    }
    s->direction = direction;
    return QS_CAPTURE;
}
