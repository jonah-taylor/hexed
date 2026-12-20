#include "tile.h"

#include "utils/list.h"
#include "utils/swap.h"
#include "utils/term.h"
#include "utils/xmem.h"

#include <ctype.h>

Tile*
initTile(Rect rect, Buf *buf)
{
    Tile *tile;
    tile = xmalloc(sizeof(*tile));

    Rect* r = xmalloc(sizeof(Rect));
    *r = rect;

    *tile = (Tile){
        .buf = buf,
        .curs = xcalloc(sizeof(Cursor)),
        .lbkcv = initLBkCv(),
        .rect = r,
    };

    return tile;
}

void
freeTile(Tile *tile)
{
    int i;
    free(tile->rect);
    free(tile->curs);
    for (i = tile->lbkcv->len - 1; i >= 0; i--)
        free(tile->lbkcv->items[i].curs);
    freeLBkCv(tile->lbkcv);
    free(tile);
}

void
saveCursToBkCv(Tile *t)
{
    int i;
    BkCv *oth;
    BkCv bkcv;
    Cursor *c;
    c = xcalloc(sizeof(Cursor));
    *c = *t->curs;

    bkcv = (BkCv){
        .buf = t->buf,
        .curs = c,
    };

    for (i = 0; i < t->lbkcv->len; i++) {
        oth = &t->lbkcv->items[i];
        if (bkcv.buf == oth->buf) {
            free(oth->curs);
            oth->curs = bkcv.curs;
            return;
        }
    }
    lbkcvPush(t->lbkcv, bkcv);
}

Cursor
getCursFromBkCv(Tile *t)
{
    int i;
    BkCv *oth;
    for (i = 0; i < t->lbkcv->len; i++) {
        oth = &t->lbkcv->items[i];
        if (t->buf == oth->buf) {
            return *oth->curs;
        }
    }
    return (Cursor){0};
}

void
rmBkCv(Tile *t, Buf *buf)
{
    int i;
    BkCv *oth;
    for (i = 0; i < t->lbkcv->len; i++) {
        oth = &t->lbkcv->items[i];
        if (buf == oth->buf) {
            free(oth->curs);
            lbkcvRm(t->lbkcv, i);
        }
    }
}

void
updateCurs(Tile *t)
{
    int x, y;
    int ln_len, ch_wid, y_off;
    Rect r;
    int xpadn;
    LLCh *lns;

    lns = t->buf->lns;
    r = fixedFromPercRect(*t->rect);
    xpadn = snprintf(0, 0, "%d", lns->len);
    ln_len = t->curs->ch + 1;

    y = (r.y2 - r.y1) / 2;
    ch_wid = ((r.x2 - 1) - r.x1 - (xpadn + 2));
    if (ln_len == 0 || ch_wid <= 0)
        y_off = 1;
    else
        y_off = ((ln_len + ch_wid - 1) / ch_wid);
    y += y_off;

    x = ln_len - (ch_wid * (y_off - 1));

    t->curs->y = y - 1;
    t->curs->x = (xpadn + 2) + x - 1;

    moveCursTo(
        r.y1 + t->curs->y,
        r.x1 + t->curs->x
    );
}

void
typeChar(Tile *t, char ch)
{
    LCh *ln;

    ln = t->buf->lns->items[t->curs->ln];

    lchIns(ln, t->curs->ch, ch);
    t->buf->saved = false;
    t->curs->ch++;
    t->curs->ideal_ch = t->curs->ch;
}

void
rmLnContents(Tile *t)
{
    mvFullRight(t);
    while (t->curs->ch != 0) {
        typeBksp(t);
    }
}

void
rmLn(Tile *t)
{
    LLCh *lns;
    LCh *ln;

    lns = t->buf->lns;
    ln = lns->items[t->curs->ln];

    if (t->curs->ln == 0 && lns->len == 1) {
        ln->len = 0;
        t->curs->ch = 0;
        return;
    }

    t->buf->saved = false;
    freeLCh(lns->items[t->curs->ln]);
    llchRm(lns, t->curs->ln);

    t->curs->ch = t->curs->ideal_ch;
    mvCursInBounds(t);
}

void
rmLnBeforeCurs(Tile *t)
{
    while (t->curs->ch != 0)
        typeBksp(t);
}

void
rmLnAfterCurs(Tile *t)
{
    LCh *ln;
    ln = t->buf->lns->items[t->curs->ln];
    while (t->curs->ch != ln->len)
        rmNextCh(t);
}

void
rmLnBelow(Tile *t)
{
    LLCh *lns;
    lns = t->buf->lns;
    if (t->curs->ln == lns->len - 1)
        return;

    mvDown(t);
    rmLn(t);
    mvUp(t);
}

void
rmLnAbove(Tile *t)
{
    if (t->curs->ln == 0)
        return;

    mvUp(t);
    rmLn(t);
}

int
typeEnter(Tile *t)
{
    LLCh *lns;
    LCh *ln, *nln;
    int i;
    lns = t->buf->lns;

    if (strncmp(t->buf->name,
            BUF_OF_BUFS_NM,
            strlen(BUF_OF_BUFS_NM)) == 0)
        return t->curs->ln + 1;

    t->buf->saved = false;

    llchIns(lns, t->curs->ln + 1, initLCh());
    ln = lns->items[t->curs->ln];
    nln = lns->items[t->curs->ln + 1];

    lchResz(nln, ln->len - t->curs->ch);

    memmove(nln->items, (ln->items + t->curs->ch), ln->len - t->curs->ch);
    ln->len = t->curs->ch;

    for (i = 0; i < ln->len && ln->items[i] == ' '; i++)
        lchIns(nln, 0, ' ');

    if (i == ln->len)
        rmLnContents(t);

    t->curs->ln++;
    t->curs->ch = i;

    return 0;
}

void
typeBksp(Tile *t)
{
    LLCh *lns;
    LCh *ln, *pln;

    if (t->curs->ch == 0 && t->curs->ln == 0)
        return;

    lns = t->buf->lns;
    ln = lns->items[t->curs->ln];
    t->buf->saved = false;

    if (t->curs->ln > 0)
        pln = lns->items[t->curs->ln - 1];

    if (t->curs->ch == 0 && t->curs->ln > 0) {
        t->curs->ch = pln->len;
        t->curs->ln--;
        t->curs->ideal_ch = t->curs->ch;
        lchResz(pln, pln->len + ln->len);
        memmove((pln->items + t->curs->ch), ln->items, ln->len);
        freeLCh(lns->items[t->curs->ln + 1]);
        llchRm(lns, t->curs->ln + 1);
        return;
    }

    if (t->curs->ch > 3
        && strncmp(ln->items + t->curs->ch - 4, "    ", 4) == 0) {
        lchRm(ln, t->curs->ch - 1);
        t->curs->ch--;
        while (t->curs->ch % 4 != 0) {
            lchRm(ln, t->curs->ch - 1);
            t->curs->ch--;
        }
        return;
    }

    lchRm(ln, t->curs->ch - 1);
    t->curs->ch--;
}

void rmAppendAbove(Tile *t)
{
    LLCh *lns;
    LCh *pln, *ln;
    int sv_ch, i;

    lns = t->buf->lns;
    if (lns->len == 1) return;


    mvUp(t);
    mvDown(t);
    ln = lns->items[t->curs->ln];
    sv_ch = t->curs->ch;
    mvUp(t);
    pln = lns->items[t->curs->ln];

    // add contents from prev to curr ln
    mvFullLeft(t);
    if (t->curs->ch != pln->len) {
        if (pln->items[t->curs->ch] == ' ')
            mvFastRight(t);
        lchPush(ln, ' ');
    }

    for (i = t->curs->ch; i < pln->len; i++)
        lchPush(ln, pln->items[i]);

    rmLn(t);

    t->curs->ch = sv_ch;
    t->curs->ideal_ch = t->curs->ch;
}

void rmAppendBelow(Tile *t)
{
    LLCh *lns;
    LCh *ln;
    int sv_ch;

    lns = t->buf->lns;
    ln = lns->items[t->curs->ln];

    sv_ch = t->curs->ch;
    mvDown(t);
    t->curs->ch = 0;
    typeBksp(t);

    ln = lns->items[t->curs->ln];
    while (t->curs->ch < ln->len && ln->items[t->curs->ch] == ' ')
        rmNextCh(t);

    if (t->curs->ch != ln->len)
        typeChar(t, ' ');

    t->curs->ch = sv_ch;
    t->curs->ideal_ch = t->curs->ch;
}

void
typeTab(Tile *t)
{
    LCh *ln;

    ln = t->buf->lns->items[t->curs->ln];
    do {
        lchIns(ln, t->curs->ch, ' ');
        t->curs->ch++;
    } while (t->curs->ch % 4 != 0);
    t->curs->ideal_ch = t->curs->ch;
}

void
unindentLnFront(Tile *t)
{
    int i;
    LCh *ln;

    ln = t->buf->lns->items[t->curs->ln];

    for (i = 0; i < 4; i++) {
        if (ln->items[0] != ' ')
            break;
        lchRm(ln, 0);
        mvLeft(t);
    }
}

void
indentLnFront(Tile *t)
{
    int i;
    LCh *ln;

    ln = t->buf->lns->items[t->curs->ln];

    for (i = 0; i < 4; i++) {
        lchIns(ln, 0, ' ');
        mvRight(t);
    }
}

void
toglCmntLnFront(Tile *t)
{
    LCh *ln;
    int i;

    ln = t->buf->lns->items[t->curs->ln];
    if (ln->len >= 4 && strncmp(ln->items, "//  ", 4) == 0) {
        for (i = 0; i < 4; i++) {
            lchRm(ln, 0);
            mvLeft(t);
        }
    } else {
        for (i = 0; i < 2; i++) {
            lchIns(ln, 0, ' ');
            mvRight(t);
        }
        for (i = 0; i < 2; i++) {
            lchIns(ln, 0, '/');
            mvRight(t);
        }
    }
}

void
mvToFirstKeyLeft(Tile *t, char ch)
{
    LCh *ln;
    ln = t->buf->lns->items[t->curs->ln];
    mvLeft(t);
    while (t->curs->ch > 0 && ln->items[t->curs->ch] != ch)
        mvLeft(t);
}

void
mvToFirstKeyBelow(Tile *t, char ch)
{
    LCh *ln;
    ln = t->buf->lns->items[t->curs->ln];
    while (t->curs->ch < ln->len && ln->items[t->curs->ch] != ch)
        mvLeft(t);
}

void
mvToFirstKeyAbove(Tile *t, char ch)
{
    LCh *ln;
    ln = t->buf->lns->items[t->curs->ln];
    while (t->curs->ch < ln->len && ln->items[t->curs->ch] != ch)
        mvLeft(t);
}

void
mvToFirstKeyRight(Tile *t, char ch)
{
    LCh *ln;
    ln = t->buf->lns->items[t->curs->ln];
    mvRight(t);
    while (t->curs->ch < ln->len && ln->items[t->curs->ch] != ch)
        mvRight(t);
}

void
mvLeft(Tile *t)
{
    t->curs->ch--;
    mvCursInBounds(t);
    t->curs->ideal_ch = t->curs->ch;
}

void
mvDown(Tile *t)
{
    t->curs->ln++;
    t->curs->ch = t->curs->ideal_ch;
    mvCursInBounds(t);
}

void
mvUp(Tile *t)
{
    t->curs->ln--;
    t->curs->ch = t->curs->ideal_ch;
    mvCursInBounds(t);
}

void
mvRight(Tile *t)
{
    t->curs->ch++;
    mvCursInBounds(t);
    t->curs->ideal_ch = t->curs->ch;
}

void
newLnBelow(Tile *t)
{
    LLCh *lns;
    lns = t->buf->lns;

    t->curs->ch = lns->items[t->curs->ln]->len;
    if (typeEnter(t)) return;

    t->buf->saved = false;
}

void
newLnAbove(Tile *t)
{
    LLCh *lns;
    LCh *ln;
    lns = t->buf->lns;

    t->curs->ch = lns->items[t->curs->ln]->len;
    if (typeEnter(t)) return;

    // swap lines
    ln = lns->items[t->curs->ln];
    lns->items[t->curs->ln] = lns->items[t->curs->ln - 1];
    lns->items[t->curs->ln - 1] = ln;

    mvUp(t);
    mvFullRight(t);
}

void
mvFastLeft(Tile *t)
{
    LCh *ln;
    char ch;

    if (t->curs->ch == 0)
        return;

    ln = t->buf->lns->items[t->curs->ln];
    ch = ln->items[t->curs->ch - 1];

    if (isalnum(ch) || ch == '_') { // go to start of alphnum
        while (t->curs->ch > 0) {
            ch = ln->items[t->curs->ch - 1];
            if (!isalnum(ch) && ch != '_')
                break;
            t->curs->ch--;
        }
    } else { // go to end of alphnum
        while (t->curs->ch > 0) {
            ch = ln->items[t->curs->ch - 1];
            if (isalnum(ch) || ch == '_')
                break;
            t->curs->ch--;
        }
    }

    t->curs->ideal_ch = t->curs->ch;
}

void
mvFullLeft(Tile *t)
{
    t->curs->ch = 0;
    t->curs->ideal_ch = t->curs->ch;
}

void
mvFastRight(Tile *t)
{
    LCh *ln;
    char ch;

    ln = t->buf->lns->items[t->curs->ln];
    ch = ln->items[t->curs->ch];

    if (t->curs->ch + 1 >= ln->len) {
        t->curs->ch = ln->len;
        t->curs->ideal_ch = t->curs->ch;
        return;
    }

    if (isalnum(ch) || ch == '_') { // go to last alphnum
        while (t->curs->ch < ln->len) {
            ch = ln->items[t->curs->ch];
            if (!isalnum(ch) && ch != '_')
                break;
            t->curs->ch++;
        }
    } else { // go to first alphnum
        while (t->curs->ch < ln->len) {
            ch = ln->items[t->curs->ch];
            if (isalnum(ch) || ch == '_')
                break;
            t->curs->ch++;
        }
    }

    t->curs->ideal_ch = t->curs->ch;
}

void
mvFullRight(Tile *t)
{
    t->curs->ch = t->buf->lns->items[t->curs->ln]->len;
    t->curs->ideal_ch = t->curs->ch;
}

void
rmNextCh(Tile *t)
{
    LCh *ln;
    ln = t->buf->lns->items[t->curs->ln];
    if (ln->len == 0 || t->curs->ch == ln->len) return;
    lchRm(ln, t->curs->ch);
    t->buf->saved = false;
}

void
mvCursInBounds(Tile *t)
{
    LLCh *lns;
    lns = t->buf->lns;

    if (t->curs->ln >= lns->len)
        t->curs->ln = lns->len - 1;
    if (t->curs->ln < 0)
        t->curs->ln = 0;

    if (t->curs->ch >= lns->items[t->curs->ln]->len)
        t->curs->ch = lns->items[t->curs->ln]->len;
    if (t->curs->ch < 0)
        t->curs->ch = 0;

    if (t->curs->vln >= lns->len)
        t->curs->vln = lns->len - 1;
    if (t->curs->vln < 0)
        t->curs->vln = 0;

    if (t->curs->vch >= lns->items[t->curs->vln]->len)
        t->curs->vch = lns->items[t->curs->vln]->len;
    if (t->curs->vch < 0)
        t->curs->vch = 0;
}

int
isChHilit(Tile *t, int *ln, int *ch)
{
    int loln, hiln, loch, hich;
    Cursor *curs = t->curs;

    loln = curs->ln;
    loch = curs->ch;
    hiln = curs->ln;
    hich = curs->ch - 1;

    if (curs->vln < curs->ln) {
        loln = curs->vln;
        loch = curs->vch;
    } else if (curs->vln == curs->ln) {
        if (curs->vch <= curs->ch) {
            loln = curs->vln;
            loch = curs->vch;
        } else {
            hiln = curs->vln;
            hich = curs->vch;
        }
    } else {
        hiln = curs->vln;
        hich = curs->vch;
    }

    if (*ln < loln || *ln > hiln)
        return false;
    if (*ln == loln && *ch < loch)
        return false;
    if (*ln == hiln && *ch > hich)
        return false;
    if (curs->ln == loln && curs->ch == loch && *ln == hiln && *ch == hich)
        return false;

    return true;
}

int
isLnHilit(Tile *t, int ln)
{
    int loln, hiln;
    Cursor *curs = t->curs;

    loln = curs->ln;
    hiln = curs->ln;

    if (curs->vln < curs->ln)
        loln = curs->vln;
    else
        hiln = curs->vln;

    return ln >= loln && ln <= hiln;
}

bool
mvToPrevStr(Tile *t, char *str)
{
    LLCh *lns;
    LCh *ln;
    int init_ch, init_ln;
    int slen;
    bool wrapped = false;

    lns = t->buf->lns;
    init_ch = t->curs->ch;
    init_ln = t->curs->ln;
    slen = strlen(str);

    if (slen == 0)
        return true;

    do {
        // next pos
        if (t->curs->ch == 0) {
            if (t->curs->ln == 0) {
                t->curs->ln = lns->len - 1;
                wrapped = true;
            } else
                mvUp(t);
            mvFullRight(t);
        } else {
            mvLeft(t);
        }

        // test eql
        ln = lns->items[t->curs->ln];
        if (ln->len - t->curs->ch >= slen
                && strncmp(ln->items + t->curs->ch, str, slen) == 0)
            return wrapped;
    } while (t->curs->ch != init_ch || t->curs->ln != init_ln);

    return wrapped;
}

bool
mvToNextStr(Tile *t, char *str)
{
    LLCh *lns;
    LCh *ln;
    int init_ch, init_ln;
    int slen;
    bool wrapped = false;

    lns = t->buf->lns;
    init_ch = t->curs->ch;
    init_ln = t->curs->ln;
    slen = strlen(str);

    if (slen == 0)
        return true;

    do {
        // next pos
        ln = t->buf->lns->items[t->curs->ln];
        if (t->curs->ch == ln->len) {
            if (t->curs->ln == lns->len - 1) {
                wrapped = true;
                t->curs->ln = 0;
            } else
                mvDown(t);
            t->curs->ch = 0;
        } else {
            mvRight(t);
        }

        // test eql
        ln = t->buf->lns->items[t->curs->ln];
        if (ln->len - t->curs->ch >= slen
                && strncmp(ln->items + t->curs->ch, str, slen) == 0) {
            return wrapped;
        }
    } while (t->curs->ch != init_ch || t->curs->ln != init_ln);

    return wrapped;
}

char*
strFromHL(Tile *t, Mode m)
{
    int ln_i, ch_i, prev_ln;
    LLCh *lns;
    LCh *strmkr;
    char* ret_str;
    Cursor scurs;

    strmkr = initLCh();
    lns = t->buf->lns;
    scurs = *t->curs;

    prev_ln = -1;

    if (m == CHHIGHLIGHT || m == LNHIGHLIGHT) {
        for (ln_i = 0; ln_i < lns->len; ln_i++) {
            for (ch_i = 0; ch_i < lns->items[ln_i]->len; ch_i++) {
                if ((m == CHHIGHLIGHT && isChHilit(t, &ln_i, &ch_i))
                        || (m == LNHIGHLIGHT && isLnHilit(t, ln_i))) {
                    lchPush(strmkr, lns->items[ln_i]->items[ch_i]);
                }
            }
            if (ln_i > prev_ln && isLnHilit(t, ln_i)) {
                lchPush(strmkr, '\n');
                prev_ln = ln_i;
            }
        }
        lchPop(strmkr); // remove last '\n'
    } else {
        if (t->curs->ch != lns->items[t->curs->ln]->len)
            lchPush(strmkr, lns->items[t->curs->ln]->items[t->curs->ch]);
    }
    lchPush(strmkr, '\0');
    *t->curs = scurs;

    ret_str = strmkr->items;
    free(strmkr);

    return ret_str;
}

void
rmLnIfSpaces(Tile *t)
{
    int i, sv_ideal_ch;
    LCh *ln;

    sv_ideal_ch = t->curs->ideal_ch;
    ln = t->buf->lns->items[t->curs->ln];

    for (i = 0; i < ln->len && ln->items[i] == ' '; i++) {}

    if (i == ln->len)
        rmLnContents(t);
    t->curs->ideal_ch = sv_ideal_ch;
}

void
gotoStartOfBlock(Tile *t, char s_ch, char e_ch)
{
    LLCh *lns;
    LCh *ln;
    char ch;
    int stack;
    bool first_mv;

    first_mv = true;
    lns = t->buf->lns;
    stack = 0;
    for (; t->curs->ln >= 0; t->curs->ln--) {
        ln = lns->items[t->curs->ln];

        for (; t->curs->ch >= 0; t->curs->ch--) {
            if (t->curs->ch >= ln->len)
                continue;

            ch = ln->items[t->curs->ch];

            if (!first_mv) {
                if (ch == e_ch)
                    stack++;
                else if (ch == s_ch) {
                    if (stack == 0) {
                        mvRight(t);
                        return;
                    }
                    stack--;
                }
            } else
                first_mv = false;
        }
        if (t->curs->ln > 0)
            t->curs->ch = lns->items[t->curs->ln - 1]->len - 1;
    }
}

void
gotoEndOfBlock(Tile *t, char s_ch, char e_ch)
{
    LLCh *lns;
    LCh *ln;
    char ch;
    int stack;
    bool first_mv;

    first_mv = true;
    lns = t->buf->lns;
    stack = 0;
    for (; t->curs->ln < lns->len; t->curs->ln++) {
        ln = lns->items[t->curs->ln];

        for (; t->curs->ch < ln->len; t->curs->ch++) {
            if (t->curs->ch >= ln->len)
                continue;
            ch = ln->items[t->curs->ch];

            if (!first_mv) {
                if (ch == s_ch)
                    stack++;
                else if (ch == e_ch) {
                    if (stack == 0)
                        return;
                    stack--;
                }
            } else
                first_mv = false;
        }
        if (t->curs->ln < lns->len - 1)
            t->curs->ch = 0;
    }
}

