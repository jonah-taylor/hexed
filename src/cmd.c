#include "cmd.h"

#include "utils/term.h"
#include "utils/xmem.h"

#include <limits.h>

#define NUM_CAP 100000

CmdGen
*initCmdGen()
{
    CmdGen *cg;
    cg = xcalloc(sizeof(CmdGen));
    cg->raw_input = false;
    return cg;
}

void
freeCmdGen(CmdGen *cg)
{
    free(cg);
}

void
getchForCmd(CmdGen *cg, bool is_typing_mode)
{
    char key;
    Cmd *c;

    key = getch();
    c = &cg->curr;

    // handle number
    if (!is_typing_mode
            && !cg->raw_input
            && key >= '0'
            && key <= '9'
            && c->num < NUM_CAP) {
        c->num *= 10;
        c->num += (key - '0');
        if (c->num >= NUM_CAP)
            c->num = NUM_CAP - 1;
        return;
    }

    // handle special
    if (key == '\x1b') {
        c->keys[c->klen] = key;
        c->klen++;

        c->klen += read(STDIN_FILENO,
            &c->keys[c->klen],
            sizeof(c->keys) - c->klen
        );
        if (c->klen == 1)
            *c = (Cmd){0};
        c->keys[c->klen] = '\0';
        return;
    }

    // handle char
    c->klen++;
    c->keys[c->klen - 1] = key;
    c->keys[c->klen] = '\0';
}

void
shiftKeysLeft(CmdGen *cg, int i)
{
    while (i > 0 && cg->curr.klen > 0) {
        cg->curr.klen--;
        memmove(cg->curr.keys, &cg->curr.keys[1], cg->curr.klen);
        i--;
    }
}

void
usedCmd(CmdGen *cg)
{
    if (cg->curr.num > 0)
        cg->prev = cg->curr;
    cg->curr = (Cmd){0};
    cg->raw_input = false;
}

