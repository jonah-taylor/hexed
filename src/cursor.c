#include "cursor.h"

#include "utils/swap.h"

void
swapCursToBot(Cursor *curs)
{
    int will_swap;

    will_swap = 0;
    if (curs->vln > curs->ln) {
        will_swap = 1;
    } else if (curs->vln == curs->ln) {
        if (curs->vch > curs->ch) {
            will_swap = 1;
        }
    }

    if (will_swap) {
        SWAP(curs->vln, curs->ln);
        SWAP(curs->vch, curs->ch);
    }
}

void
swapCursToTop(Cursor *curs)
{
    swapCursToBot(curs);
    SWAP(curs->vln, curs->ln);
    SWAP(curs->vch, curs->ch);
}

