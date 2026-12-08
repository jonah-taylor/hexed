#include "frame.h"

#include "tiler.h"
#include "utils/term.h"
#include "utils/xmem.h"

#include "assert.h"

#define RED 9
#define LTGRAY 247
#define LTRGRAY 253
#define PURPLE 5
#define GREEN 2
#define CYAN 6
#define BLUE 4
#define BLACK 0
#define WHITE 7

static bool cellsEql(const Cell* a, const Cell* b);
static void clearCurrFrame(Frame *frame);

// for drawing tiles onto a frame
static void drawTileOnFrame(Frame *f, Tile *t, Mode m, char *cmd_str);
inline static void setTileCell(Frame *f, Rect *r, int *y, int *x, Cell c);
static void drawNumOnFrame(Frame *f, Tile *t, int fg, int bg, int y, int x, int n);
static void drawLnOnFrame(Frame *f, Tile *t, Mode m, int bg, int y, int x, int ln_i);
static void drawBufNameOnFrame(Frame *f, Tile *t, int fg, int y, int x);
static void drawStrOnFrame(Frame *f, char *str, Tile *t, int y, int x);
static int calcLnWraps(int x1, int x2, int *ln_len, int *xpadn);

Frame*
initFrame()
{
    Frame *frame;

    frame = xmalloc(sizeof(*frame));
    *frame = (Frame){
        .curr = initLLCell(),
        .prev = initLLCell(),
    };
    return frame;
}

void
freeFrame(Frame *frame)
{
    int i;

    assert(frame->curr->len == frame->prev->len);

    for (i = 0; i < frame->curr->len; i++) {
        freeLCell(frame->curr->items[i]);
        freeLCell(frame->prev->items[i]);
    }

    freeLLCell(frame->curr);
    freeLLCell(frame->prev);

    free(frame);
}

void
reszFrame(Frame *frame, Tab tab)
{
    int r;
    int old_row_len;
 
    old_row_len = frame->curr->len;

    if (tab.rows == old_row_len)
    if (old_row_len > 0)
    if (tab.cols == frame->curr->items[0]->len)
        return;

    clearCurrFrame(frame);
    clearPrevFrame(frame);

    for (r = tab.rows; r < frame->curr->len; r++) {
        freeLCell(frame->curr->items[r]);
        freeLCell(frame->prev->items[r]);
    }
    llcResz(frame->curr, tab.rows);
    llcResz(frame->prev, tab.rows);

    for (r = old_row_len; r < frame->curr->len; r++) {
        frame->curr->items[r] = initLCell();
        frame->prev->items[r] = initLCell();
    }

    for (r = 0; r < frame->curr->len; r++) {
        lcResz(frame->curr->items[r], tab.cols);
        lcResz(frame->prev->items[r], tab.cols);
    }
}

void
setFrameCell(Frame *frame, int row, int col, Cell cell)
{
    if (row < 0 || col < 0
        || (int)row >= frame->curr->len
        || (int)col >= frame->curr->items[row]->len)
        return;
    frame->curr->items[row]->items[col] = cell;
}

void
drawFrame(Frame *frame)
{
    int r, c;
    Cell *curr_cell, *prev_cell;

    saveCursPos();
    moveCursTo(0, 0);
    for (r = 0; r < frame->curr->len; r++) {
        for (c = 0; c < frame->curr->items[r]->len; c++) {
            curr_cell = &frame->curr->items[r]->items[c];
            prev_cell = &frame->prev->items[r]->items[c];

            if (cellsEql(curr_cell, prev_cell))
                continue;

            setColors(curr_cell->fg, curr_cell->bg);
            drawStrAtLoc(r, c, curr_cell->str);
        }
    }

    LLCell *tmp = frame->curr;
    frame->curr = frame->prev;
    frame->prev = tmp;

    clearCurrFrame(frame);
    loadCursPos();
}

static bool
cellsEql(const Cell* a, const Cell* b)
{
    return a->fg == b->fg
        && a->bg == b->bg
        && strncmp(a->str, b->str, sizeof(a->str)) == 0;
}

static void
clearCurrFrame(Frame *frame)
{
    int r, c;
    for (r = 0; r < frame->curr->len; r++) {
        for (c = 0; c < frame->curr->items[r]->len; c++) {
            frame->curr->items[r]->items[c] = (Cell){
                .str = " ",
                .fg = -1,
                .bg = -1,
            };
        }
    }
}

void
clearPrevFrame(Frame *frame)
{
    int r, c;
    for (r = 0; r < frame->prev->len; r++) {
        for (c = 0; c < frame->prev->items[r]->len; c++) {
            frame->prev->items[r]->items[c] = (Cell){0};
        }
    }
}

void
drawAllTilesOnFrame(Frame *frame, Tiler *tiler, Mode mode, char *cmd_str)
{
    int i;
    Mode fm;
    for (i = 0; i < tiler->ts_len; i++) {
        fm = mode;
        if (fm == LNHIGHLIGHT || fm == CHHIGHLIGHT)
            if (i != tiler->sel_idx)
                fm = EDITING;
        drawTileOnFrame(frame, tiler->tiles[i], fm, cmd_str);
    }
}

static void
drawTileOnFrame(Frame *f, Tile *t, Mode m, char *cs)
{
    int ln_i, oth_num_fg, x, y;
    int xpadn;
    Rect r;
    LLCh *lns;

    lns = t->buf->lns;
    r = fixedFromPercRect(*t->rect);
    xpadn = snprintf(0, 0, "%d", lns->len);
    oth_num_fg = (m == RESIZING) ? RED : LTGRAY;
    oth_num_fg = (m == CHHIGHLIGHT || m == LNHIGHLIGHT) ? PURPLE : oth_num_fg;

    // draw line at cursor
    y = (r.y2 - r.y1) / 2;
    ln_i = t->curs->ln;
    x = snprintf(0, 0, "%d", ln_i + 1);
    drawNumOnFrame(f, t, BLACK, LTRGRAY, y, x, (ln_i + 1));
    x = xpadn + 2;
    drawLnOnFrame(f, t, m, LTRGRAY, y, x, ln_i);

    // draw lines under cursor
    y = (r.y2 - r.y1) / 2;
    for (ln_i = t->curs->ln + 1; ln_i < lns->len; ln_i++) {
        y += calcLnWraps(r.x1, r.x2, &lns->items[ln_i - 1]->len, &xpadn);
        if (y >= (r.y2 - r.y1) - 1) break;
        x = xpadn;
        drawNumOnFrame(f, t, oth_num_fg, 0, y, x, (ln_i - t->curs->ln));
        x = xpadn + 2;
        drawLnOnFrame(f, t, m, BLACK, y, x, ln_i);
    }
    // ~ filler
    y++;
    for (x = 0; y < (r.y2 - r.y1) - 1; y++)
        setTileCell(f, &r, &y, &x, (Cell){.str = "~", .fg = LTGRAY});

    // draw lines above cursor
    y = (r.y2 - r.y1) / 2;
    for (ln_i = t->curs->ln - 1; ln_i >= 0; ln_i--) {
        y -= calcLnWraps(r.x1, r.x2, &lns->items[ln_i]->len, &xpadn);
        if (y < 0) break;
        x = xpadn;
        drawNumOnFrame(f, t, oth_num_fg, 0, y, x, (t->curs->ln - ln_i));
        x = xpadn + 2;
        drawLnOnFrame(f, t, m, BLACK, y, x, ln_i);
    }

    // ~ filler
    y--;
    for (x = 0; y >= 0; y--)
        setTileCell(f, &r, &y, &x, (Cell){.str = "~", .fg = LTGRAY});

    y = (r.y2 - r.y1) - 1;
    x = (r.x2 - r.x1) - strlen(t->buf->name) - 1;
    drawBufNameOnFrame(f, t, LTGRAY, y, x);

    y = (r.y2 - r.y1) - 1;
    x = 0;
    drawStrOnFrame(f, cs, t, y, x);
}


inline static void
setTileCell(Frame *f, Rect *r, int *y, int *x, Cell c)
{
    if (*x < 0 || *x >= (r->x2 - r->x1) - 1) return;
    if (*y < 0 || *y >= (r->y2 - r->y1)) return;

    setFrameCell(f, (r->y1 + *y), (r->x1 + *x), c);
}

static void
drawLnOnFrame(Frame *f, Tile *t, Mode m, int dbg, int y, int x, int ln_i)
{
    int ch_i, xpadn, fg, bg;
    Rect r;
    LLCh *lns;
    char ch;

    r = fixedFromPercRect(*t->rect);
    r.y2--;

    lns = t->buf->lns;
    xpadn = x;

    // draw each line char
    for (ch_i = 0; ch_i < lns->items[ln_i]->len; ch_i++) {
        fg = 0;
        bg = dbg;
        if ((m == CHHIGHLIGHT && isChHilit(t, &ln_i, &ch_i))
                || (m == LNHIGHLIGHT && isLnHilit(t, ln_i))) {
            fg = WHITE;
            bg = BLUE;
        }
        ch = lns->items[ln_i]->items[ch_i];
        if (ch == ' ')
            if (ch_i % 4 == 0
                    && ch_i + 3 < lns->items[ln_i]->len
                    && strncmp(lns->items[ln_i]->items + ch_i, "    ", 4) == 0)
                setTileCell(f, &r, &y, &x,
                        (Cell){.str = {(char)0xE2, (char)0x94, (char)0x82, 0},
                        .fg = ((fg == WHITE) ? WHITE : LTGRAY), .bg = bg});
            else
                setTileCell(f, &r, &y, &x,
                        (Cell){.str = {(char)0xC2, (char)0xB7, 0, 0},
                        .fg = ((fg == WHITE) ? WHITE : LTGRAY), .bg = bg});
        else
            setTileCell(f, &r, &y, &x, (Cell){.str = {ch, '\0'}, .fg = fg, .bg = bg});

        x++;

        // wrap at tile width
        if (r.x1 + x == r.x2 - 1) {
            x = xpadn;
            y++;
        }
    }
    if ((m == CHHIGHLIGHT && isChHilit(t, &ln_i, &ch_i))
            || (m == LNHIGHLIGHT
                && isLnHilit(t, ln_i)
                && ln_i + 1 < lns->len
                && isLnHilit(t, ln_i + 1))) {
        setTileCell(f, &r, &y, &x,
                (Cell){.str = {(char)0xE2, (char)0x86, (char)0xB5, 0},
                .fg = WHITE, .bg = BLUE});
    }
}

static void
drawNumOnFrame(Frame *f, Tile *t, int fg, int bg, int y, int x, int num)
{
    Rect r;
    char ch;

    r = fixedFromPercRect(*t->rect);

    while (num > 0) {
        ch = ('0' + (num % 10));
        setTileCell(f, &r, &y, &x,
            (Cell){
                .str = {ch,'\0'},
                .fg = fg,
                .bg = bg,
            });
        num /= 10;
        x--;
    }
}

static void
drawBufNameOnFrame(Frame *f, Tile *t, int fg, int y, int x)
{
    char ch, *str;
    int ch_i;
    Rect r;

    r = fixedFromPercRect(*t->rect);

    str = t->buf->name;
    for (ch_i = 0; ch_i < (int)strlen(str); ch_i++) {
        ch = str[ch_i];
        setTileCell(f, &r, &y, &x, (Cell){.str = {ch, '\0'}, .fg = fg});
        x++;
    }
}

static void
drawStrOnFrame(Frame *f, char *str, Tile *t, int y, int x)
{
    int ch_i;
    Rect r;

    r = fixedFromPercRect(*t->rect);

    for (ch_i = 0; ch_i < (int)strlen(str); ch_i++) {
        setTileCell(f, &r, &y, &x, (Cell){.str = {str[ch_i], '\0'}});
        x++;
    }
}

static int
calcLnWraps(int x1, int x2, int *ln_len, int *xpadn)
{
    int ch_wid;
    ch_wid = ((x2 - 1) - x1 - (*xpadn + 2));
    if (*ln_len == 0 || ch_wid <= 0)
        return 1;
    else
        return ((*ln_len + ch_wid - 1) / ch_wid);
}

