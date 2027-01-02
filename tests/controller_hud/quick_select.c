#include <assert.h>
#include "soh/Enhancements/controls/QuickSelectState.h"

int main(void) {
    int slots[] = {-1, 0, 1, 2};
    const unsigned recent[] = {3, 0, 1, 3};
    assert(QuickSelect_Sort(slots, 4, recent, -1) == 2);
    assert(slots[0] == 0 && slots[1] == 1 && slots[2] == -1 && slots[3] == 2);
    QuickSelectState s = {0};
    assert(QuickSelect_Step(&s, 0, 1, 0, 0, 3, 0) == QS_IDLE);
    assert(QuickSelect_Step(&s, 1, 1, 0, 0, 3, 0) == QS_WAIT);
    assert(QuickSelect_Step(&s, 0, 0, 0, 0, 3, 0) == QS_TAP);
    assert(!s.open && !s.draining);
    for (int i = 0; i < 4; i++)
        assert(QuickSelect_Step(&s, i == 0, 1, 0, 0, 3, 0) == QS_WAIT);
    assert(QuickSelect_Step(&s, 0, 1, 0, -1, 3, 0) == QS_CAPTURE && s.cursor == 2);
    assert(QuickSelect_Step(&s, 0, 1, 0, -1, 3, 0) == QS_CAPTURE && s.cursor == 2);
    assert(QuickSelect_Step(&s, 0, 1, 0, 1, 3, 0) == QS_CAPTURE && s.cursor == 0);
    assert(QuickSelect_Step(&s, 0, 0, 0, 0, 3, 0) == QS_COMMIT && !s.open && s.draining);
    s = (QuickSelectState){0};
    for (int i = 0; i < 5; i++) QuickSelect_Step(&s, !i, 1, 0, 0, 4, 2);
    assert(s.open && s.cursor == 2);
    assert(QuickSelect_Step(&s, 0, 0, 1, 0, 4, 2) == QS_CANCEL && !s.open && s.draining);
    assert(QuickSelect_Step(&s, 1, 1, 0, 0, 0, 0) == QS_CANCEL);
}
