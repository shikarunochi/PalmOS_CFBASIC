/* Basic.c - CF BASIC for TRGpro (Palm OS 3.3, 68k)
 *
 * Runs an integer BASIC program from BASIC.TXT on a CF card
 * (TRGpro Ffs library) if present, otherwise from a Memo Pad
 * .TXT/.BAS files in the BASIC folder of the CF card.
 *
 * This file is also compilable on a host for testing:
 *   cc -DHOST_TEST Basic.c -o basic_test
 * The host version reads a BASIC program from standard input.
 *
 * The Palm version uses no C library and no global variables, so
 * that the compiled code resource is position independent.
 */

#ifdef HOST_TEST
#include <stdio.h>
#include <stdlib.h>
#endif

/* Palm OS trap stubs, implemented in startup.s (host mocks below). */
void palm_erase_screen(void);
void *palm_mem_ptr_new(int size);
void *palm_frm_init_form(int id);
void palm_frm_set_active(void *form);
void palm_frm_draw(void *form);
void *palm_win_get_display(void);
void palm_win_set_draw(void *win);
int palm_frm_get_object_index(void *form, int id);
void *palm_frm_get_object_ptr(void *form, int index);
void palm_frm_set_focus(void *form, int index);
void palm_frm_show_object(void *form, int index);
void palm_frm_hide_object(void *form, int index);
int palm_frm_handle_event(void *form, void *event);
char *palm_fld_get_text_ptr(void *fld);
void palm_fld_set_text_handle(void *fld, void *handle);
void palm_fld_draw(void *fld);
void *palm_mem_handle_new(int size);
int palm_mem_handle_free(void *h);
int palm_snd_do_cmd(void *cmd);
void palm_snd_get_volume(void *alarm, void *sys, void *master);
void palm_snd_set_volume(void *alarm, void *sys, void *master);
int palm_mem_ptr_free(void *p);
void palm_draw_chars(const char *s, int len, int x, int y);
int palm_chars_width(const char *s, int len);
void palm_draw_line(int x1, int y1, int x2, int y2);
void palm_erase_line(int x1, int y1, int x2, int y2);
void palm_gray_line(int x1, int y1, int x2, int y2);
void palm_invert_line(int x1, int y1, int x2, int y2);
void palm_draw_rect(short *r, int corner);
void palm_erase_rect(short *r, int corner);
void palm_invert_rect(short *r, int corner);
void palm_draw_frame(short *r, int frame_type);
void palm_erase_frame(short *r, int frame_type);
void palm_gray_frame(short *r, int frame_type);
void palm_invert_frame(short *r, int frame_type);
void palm_get_event(char *event, int timeout);
int palm_sys_handle_event(char *event);
void *palm_open_memo_db(void);
int palm_num_records(void *db);
void *palm_query_record(void *db, int index);
void *palm_handle_lock(void *h);
int palm_handle_unlock(void *h);
int palm_ptr_size(void *p);
int palm_close_db(void *db);
int palm_sys_lib_find(const char *name, unsigned short *ref);
int palm_sys_lib_load(int type, int creator, unsigned short *ref);
int palm_sys_lib_remove(int ref);
int palm_ffs_lib_open(int ref);
int palm_ffs_lib_close(int ref);
int palm_ffs_open(int ref, const char *path, int flags, int mode);
int palm_ffs_read(int ref, int handle, char *buf, int num);
int palm_ffs_write(int ref, int handle, char *buf, int num);
int palm_ffs_close(int ref, int handle);
int palm_ffs_find_first(int ref, const char *path, int attrib,
                        char *blk);
int palm_ffs_find_next(int ref, char *blk);
int palm_ffs_find_done(int ref, char *blk);

#define PROG_SIZE 32768
#define MAX_VARS 286
#define MAX_FOR 8
#define MAX_GOSUB 16

typedef struct {
    char prog[PROG_SIZE];
    int prog_len;
    int pc;
    int current_line;
    int vars[MAX_VARS];
    int array_pool[1024];
    int array_base[MAX_VARS];
    int array_size[MAX_VARS];
    int array_used;
    int for_var[MAX_FOR];
    int for_limit[MAX_FOR];
    int for_step[MAX_FOR];
    int for_pc[MAX_FOR];
    int for_line[MAX_FOR];
    int for_depth;
    int gosub_pc[MAX_GOSUB];
    int gosub_line[MAX_GOSUB];
    int gosub_depth;
    int jump_pc;
    int has_jump;
    int done;
    int abort;
    int error_line;
    const char *error_msg;
    int out_x;
    int out_y;
    int no_page;
    int graphics_used;
    int stmt_count;
    unsigned int rnd_seed;
    int line_cache_no[256];
    int line_cache_pc[256];
    int line_cache_count;
    int line_cache_built;
    char event[32];
    int data_pc;
    void *form;
    void *fld;
    int fld_idx;
    int play_octave;
    int play_tempo;
    int play_length;
    int play_volume;
    int saved_vols[3];
} State;

static int parse_expr(State *s);
static void exec_statement(State *s);
static void out_str(State *s, const char *text);
static void out_newline(State *s);
static void wait_tap(State *s);
static int find_line(State *s, int target, int *out_pc);

/* ---------- small utilities ---------- */

static inline __attribute__((always_inline)) int is_digit(int c) { return c >= '0' && c <= '9'; }
static inline __attribute__((always_inline)) int is_alpha(int c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}
static inline __attribute__((always_inline)) int is_alnum(int c) { return is_alpha(c) || is_digit(c); }
static inline __attribute__((always_inline)) int to_upper(int c)
{
    if (c >= 'a' && c <= 'z') return c - 'a' + 'A';
    return c;
}

static void set_error(State *s, const char *msg)
{
    if (s && !s->error_msg) {
        s->error_msg = msg;
        s->error_line = s->current_line;
    }
}

/* 32-bit multiply/divide without library calls (68000 has only
 * 16-bit mul/div instructions, and there is no C library here). */
static int mul32(int a, int b)
{
#if defined(__m68k__) && !defined(HOST_TEST)
    if (a >= -32768 && a <= 32767 && b >= -32768 && b <= 32767) {
        asm volatile("muls.w %1,%0" : "+d"(a) : "d"(b));
        return a;
    }
#endif
    {
    unsigned int ua = (unsigned int)a;
    unsigned int ub = (unsigned int)b;
    unsigned int r = 0;
    while (ub) {
        if (ub & 1) r += ua;
        ua <<= 1;
        ub >>= 1;
    }
    return (int)r;
    }
}

static int divmod32(State *s, int a, int b, int want_mod)
{
    unsigned int ua, ub, q, r;
    int i, neg;
    if (b == 0) {
        set_error(s, "DIVISION BY ZERO");
        return 0;
    }
    neg = (a < 0) != (b < 0);
    ua = a < 0 ? 0u - (unsigned int)a : (unsigned int)a;
    ub = b < 0 ? 0u - (unsigned int)b : (unsigned int)b;
#if defined(__m68k__) && !defined(HOST_TEST)
    if (ub <= 65535u && (ua >> 16) < ub) {
        unsigned int qr = ua;
        asm volatile("divu.w %1,%0" : "+d"(qr) : "d"(ub));
        q = qr & 65535u;
        r = qr >> 16;
        if (want_mod)
            return a < 0 ? -(int)r : (int)r;
        return neg ? -(int)q : (int)q;
    }
#endif
    q = 0;
    r = 0;
    for (i = 31; i >= 0; i--) {
        r = (r << 1) | ((ua >> i) & 1u);
        if (r >= ub) {
            r -= ub;
            q |= (1u << i);
        }
    }
    if (want_mod) {
        if (a < 0) return -(int)r;
        return (int)r;
    }
    if (neg) return -(int)q;
    return (int)q;
}

#ifndef HOST_TEST
/* Minimal runtime routines the compiler may call.  There is no
 * C library in the Palm OS code resource. */
void *memset(void *dst, int c, unsigned int n)
{
    volatile unsigned char *p = (volatile unsigned char *)dst;
    while (n) {
        *p++ = (unsigned char)c;
        n--;
    }
    return dst;
}

void *memcpy(void *dst, const void *src, unsigned int n)
{
    volatile unsigned char *d = (volatile unsigned char *)dst;
    const volatile unsigned char *s =
        (const volatile unsigned char *)src;
    while (n) {
        *d++ = *s++;
        n--;
    }
    return dst;
}

void *memmove(void *dst, const void *src, unsigned int n)
{
    volatile unsigned char *d = (volatile unsigned char *)dst;
    const volatile unsigned char *s =
        (const volatile unsigned char *)src;
    if (d < s) {
        while (n) {
            *d++ = *s++;
            n--;
        }
    } else {
        while (n) {
            n--;
            d[n] = s[n];
        }
    }
    return dst;
}

unsigned int strlen(const char *s)
{
    unsigned int n = 0;
    while (s[n]) n++;
    return n;
}

int __mulsi3(int a, int b) { return mul32(a, b); }
int __divsi3(int a, int b) { return divmod32(0, a, b, 0); }
int __modsi3(int a, int b) { return divmod32(0, a, b, 1); }

unsigned int __udivsi3(unsigned int a, unsigned int b)
{
    unsigned int q = 0, r = 0;
    int i;
    if (b == 0) return 0;
    for (i = 31; i >= 0; i--) {
        r = (r << 1) | ((a >> i) & 1u);
        if (r >= b) {
            r -= b;
            q |= (1u << i);
        }
    }
    return q;
}

unsigned int __umodsi3(unsigned int a, unsigned int b)
{
    unsigned int r = 0;
    int i;
    if (b == 0) return 0;
    for (i = 31; i >= 0; i--) {
        r = (r << 1) | ((a >> i) & 1u);
        if (r >= b) r -= b;
    }
    return r;
}
#endif

static int power32(State *s, int a, int b)
{
    int r = 1;
    if (b < 0) return 0;
    if (b > 1000) {
        set_error(s, "EXPONENT TOO LARGE");
        return 0;
    }
    while (b > 0) {
        r = mul32(r, a);
        b--;
    }
    return r;
}

static int isqrt32(State *s, int n)
{
    int lo = 0, hi = 1, mid;
    if (n < 0) {
        set_error(s, "SQR OF NEGATIVE");
        return 0;
    }
    while (hi <= 32768 && mul32(hi, hi) <= n) {
        lo = hi;
        hi <<= 1;
    }
    if (hi > 46341) hi = 46341;
    while (lo + 1 < hi) {
        mid = (lo + hi) >> 1;
        if ((unsigned int)mul32(mid, mid) <= (unsigned int)n)
            lo = mid;
        else
            hi = mid;
    }
    return lo;
}

/* sin(degrees) * 100, for 0..90 degrees. */
static const unsigned char sin_table[91] = {
    0,2,3,5,7,9,10,12,14,16,17,19,21,22,24,26,28,29,31,33,
    34,36,37,39,41,42,44,45,47,48,50,52,53,54,56,57,59,60,62,63,
    64,66,67,68,69,71,72,73,74,75,77,78,79,80,81,82,83,84,85,86,
    87,87,88,89,90,91,91,92,93,93,94,95,95,96,96,97,97,97,98,98,
    98,99,99,99,99,100,100,100,100,100,100
};

static int sin_deg(State *s, int deg)
{
    int d = divmod32(s, deg, 360, 1);
    if (d < 0) d += 360;
    if (d <= 90) return sin_table[d];
    if (d <= 180) return sin_table[180 - d];
    if (d <= 270) return -sin_table[d - 180];
    return -sin_table[360 - d];
}

/* ---------- output ---------- */

static void out_text(State *s, const char *text, int len)
{
    int i = 0;
    while (i < len && !s->abort) {
        int seg = 1;
        int w;
        unsigned char c = (unsigned char)text[i];
        if (c == '\n') {
            out_newline(s);
            i++;
            continue;
        }
        /* Keep a two-byte (Shift_JIS) character together. */
        if (c >= 0x80 && i + 1 < len && text[i + 1] != '\n' &&
            text[i + 1] != 0)
            seg = 2;
        w = palm_chars_width(text + i, seg);
        if (w <= 0) w = 5;
        if (!s->no_page && s->out_y > 143) {
            palm_draw_chars("-- TAP --", 9, 0, 149);
            wait_tap(s);
            if (s->abort) return;
            palm_erase_screen();
            s->out_x = 0;
            s->out_y = 0;
            s->graphics_used = 0;
        }
        if (s->out_x + w > 160) {
            s->out_x = 0;
            s->out_y += 11;
            if (!s->no_page && s->out_y > 143) continue;
        }
        palm_draw_chars(text + i, seg, s->out_x, s->out_y);
        s->out_x += w;
        i += seg;
    }
}

static void out_str(State *s, const char *text)
{
    int len = 0;
    while (text[len]) len++;
    out_text(s, text, len);
}

static void out_newline(State *s)
{
    s->out_x = 0;
    s->out_y += 11;
#ifdef HOST_TEST
    printf("\n");
#endif
}

static void out_int(State *s, int v)
{
    int divisor = 1;
    char c;
    if (v == -2147483647 - 1) {
        out_str(s, "-2147483648");
        return;
    }
    if (v < 0) {
        c = '-';
        out_text(s, &c, 1);
        v = -v;
    }
    while (divmod32(s, v, divisor, 0) >= 10)
        divisor = mul32(divisor, 10);
    while (divisor > 0) {
        int digit = divmod32(s, v, divisor, 0);
        c = (char)('0' + digit);
        out_text(s, &c, 1);
        v = divmod32(s, v, divisor, 1);
        divisor = divmod32(s, divisor, 10, 0);
    }
}

/* ---------- events ---------- */

#ifndef HOST_TEST
static int event_type(State *s)
{
    return (((unsigned char)s->event[0]) << 8) |
           (unsigned char)s->event[1];
}

/* Pass event to the system, except silk-screen buttons that
 * need a form (keyboard, menu, find) and would crash us.
 * Home/launch and power still go through. */
static void sys_handle_safe(State *s)
{
    if (event_type(s) == 4) {
        int chr = ((unsigned char)s->event[8] << 8) |
                  (unsigned char)s->event[9];
        if (chr >= 0x0080 && chr != 0x0101 && chr != 0x0102 &&
            chr != 0x0103 && chr != 0x0108 && chr != 0x0109 &&
            chr != 0x010a && chr != 0x010b &&
            !(chr >= 0x0204 && chr <= 0x0207))
            return;
    }
    if (event_type(s) >= 1 && event_type(s) <= 3) {
        int y = (short)(((unsigned char)s->event[6] << 8) |
                        (unsigned char)s->event[7]);
        if (y < 160) return; /* screen taps are ours;
                              * silk area must reach system */
    }
    palm_sys_handle_event(s->event);
}
#endif

static void poll_event(State *s)
{
#ifdef HOST_TEST
    (void)s;
#else
    if (s->abort) return;
    palm_get_event(s->event, 0);
    if (event_type(s) == 22) { /* appStopEvent */
        s->abort = 1;
        return;
    }
    if (event_type(s) == 1) { /* tap screen to break */
        int y = (short)(((unsigned char)s->event[6] << 8) |
                        (unsigned char)s->event[7]);
        if (y < 160) {
            s->error_msg = "BREAK";
            s->error_line = s->current_line;
            return;
        }
    }
    sys_handle_safe(s);
#endif
}

static void wait_tap(State *s)
{
#ifdef HOST_TEST
    (void)s;
#else
    while (!s->abort) {
        int t;
        palm_get_event(s->event, -1);
        t = event_type(s);
        if (t == 22) {
            s->abort = 1;
            return;
        }
        sys_handle_safe(s);
        if (t == 1 || t == 4) return; /* penDown / keyDown */
    }
#endif
}

static void wait_exit(State *s)
{
#ifdef HOST_TEST
    (void)s;
#else
    while (!s->abort) {
        palm_get_event(s->event, -1);
        if (event_type(s) == 22) {
            s->abort = 1;
            return;
        }
        sys_handle_safe(s);
    }
#endif
}

/* ---------- parser helpers ---------- */

static inline __attribute__((always_inline)) int peek(State *s)
{
    if (s->pc >= s->prog_len) return 0;
    return (unsigned char)s->prog[s->pc];
}

static inline __attribute__((always_inline)) void skip_spaces(State *s)
{
    while (s->pc < s->prog_len &&
           (s->prog[s->pc] == ' ' || s->prog[s->pc] == '\t' ||
            s->prog[s->pc] == '\r'))
        s->pc++;
}

static inline __attribute__((always_inline)) int at_line_end(State *s)
{
    skip_spaces(s);
    return s->pc >= s->prog_len || s->prog[s->pc] == '\n';
}

/* Length of keyword at pos, or 0.  Case-insensitive, and the
 * following character must not be alphanumeric. */
static int keyword_at(State *s, int pos, const char *kw)
{
    int i = 0;
    while (kw[i]) {
        int c;
        if (pos + i >= s->prog_len) return 0;
        c = (unsigned char)s->prog[pos + i];
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c != kw[i]) return 0;
        i++;
    }
    if (pos + i < s->prog_len &&
        is_alnum((unsigned char)s->prog[pos + i]))
        return 0;
    return i;
}

static inline __attribute__((always_inline)) int match_keyword(State *s, const char *kw)
{
    int n, c;
    skip_spaces(s);
    if (s->pc >= s->prog_len) return 0;
    c = (unsigned char)s->prog[s->pc];
    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (c != kw[0]) return 0;
    n = keyword_at(s, s->pc, kw);
    if (n) {
        s->pc += n;
        return 1;
    }
    return 0;
}

static int expect_char(State *s, int c)
{
    skip_spaces(s);
    if (peek(s) == c) {
        s->pc++;
        return 1;
    }
    set_error(s, "SYNTAX ERROR");
    return 0;
}

static int parse_var_index(State *s)
{
    int c, idx;
    skip_spaces(s);
    c = peek(s);
    if (!is_alpha(c)) {
        set_error(s, "VARIABLE EXPECTED");
        return 0;
    }
    s->pc++;
    idx = mul32(to_upper(c) - 'A', 11);
    if (is_digit(peek(s))) {
        idx += peek(s) - '0' + 1;
        s->pc++;
    }
    if (is_alnum(peek(s))) {
        set_error(s, "BAD VARIABLE NAME");
        return 0;
    }
    return idx;
}

static int *array_element(State *s, int idx, int index)
{
    if (s->array_base[idx] < 0) {
        set_error(s, "ARRAY NOT DIMENSIONED");
        return &s->vars[0];
    }
    if (index < 0 || index >= s->array_size[idx]) {
        set_error(s, "ARRAY INDEX");
        return &s->vars[0];
    }
    return &s->array_pool[s->array_base[idx] + index];
}

static void dim_array(State *s, int idx, int max_index)
{
    int need, i;
    if (max_index < 0 || max_index > 1023) {
        set_error(s, "ARRAY TOO LARGE");
        return;
    }
    need = max_index + 1;
    if (s->array_base[idx] >= 0 && s->array_size[idx] >= need) {
        for (i = 0; i < need; i++)
            s->array_pool[s->array_base[idx] + i] = 0;
        s->array_size[idx] = need;
        return;
    }
    if (s->array_used + need > 1024) {
        set_error(s, "ARRAY TOO LARGE");
        return;
    }
    s->array_base[idx] = s->array_used;
    s->array_size[idx] = need;
    s->array_used += need;
    for (i = 0; i < need; i++)
        s->array_pool[s->array_base[idx] + i] = 0;
}

/* ---------- expressions ---------- */

static int parse_primary(State *s)
{
    int c, v;
    skip_spaces(s);
    c = peek(s);
    if (is_digit(c)) {
        v = 0;
        while (is_digit(peek(s))) {
            v = mul32(v, 10) + (peek(s) - '0');
            s->pc++;
        }
        return v;
    }
    if (c == '&' && s->pc + 1 < s->prog_len &&
        (s->prog[s->pc + 1] == 'H' || s->prog[s->pc + 1] == 'h')) {
        s->pc += 2;
        v = 0;
        for (;;) {
            int d = peek(s);
            if (d >= '0' && d <= '9') d -= '0';
            else if (d >= 'A' && d <= 'F') d -= 'A' - 10;
            else if (d >= 'a' && d <= 'f') d -= 'a' - 10;
            else break;
            v = mul32(v, 16) + d;
            s->pc++;
        }
        return v;
    }
    if (c == '(') {
        s->pc++;
        v = parse_expr(s);
        expect_char(s, ')');
        return v;
    }
    if (match_keyword(s, "ABS")) {
        expect_char(s, '(');
        v = parse_expr(s);
        expect_char(s, ')');
        return v < 0 ? -v : v;
    }
    if (match_keyword(s, "SGN")) {
        expect_char(s, '(');
        v = parse_expr(s);
        expect_char(s, ')');
        return v > 0 ? 1 : (v < 0 ? -1 : 0);
    }
    if (match_keyword(s, "INT")) {
        expect_char(s, '(');
        v = parse_expr(s);
        expect_char(s, ')');
        return v;
    }
    if (match_keyword(s, "SQR")) {
        expect_char(s, '(');
        v = parse_expr(s);
        expect_char(s, ')');
        return isqrt32(s, v);
    }
    if (match_keyword(s, "SIN")) {
        expect_char(s, '(');
        v = parse_expr(s);
        expect_char(s, ')');
        return sin_deg(s, v);
    }
    if (match_keyword(s, "COS")) {
        expect_char(s, '(');
        v = parse_expr(s);
        expect_char(s, ')');
        return sin_deg(s, v + 90);
    }
    if (match_keyword(s, "RND")) {
        int n;
        expect_char(s, '(');
        n = parse_expr(s);
        expect_char(s, ')');
        if (n <= 0) {
            set_error(s, "RND ARGUMENT");
            return 0;
        }
        s->rnd_seed = (unsigned int)mul32((int)s->rnd_seed, 1103515245) +
                      12345u;
        v = (int)((s->rnd_seed >> 16) & 0x7fffu);
        return divmod32(s, v, n, 1);
    }
    if (is_alpha(c)) {
        int idx = parse_var_index(s);
        skip_spaces(s);
        if (peek(s) == '(') {
            int index;
            s->pc++;
            index = parse_expr(s);
            expect_char(s, ')');
            return *array_element(s, idx, index);
        }
        return s->vars[idx];
    }
    set_error(s, "SYNTAX ERROR");
    if (s->pc < s->prog_len && s->prog[s->pc] != '\n') s->pc++;
    return 0;
}

static int parse_unary(State *s)
{
    skip_spaces(s);
    if (peek(s) == '-') {
        s->pc++;
        return -parse_unary(s);
    }
    if (peek(s) == '+') {
        s->pc++;
        return parse_unary(s);
    }
    if (match_keyword(s, "NOT")) {
        return parse_unary(s) ? 0 : 1;
    }
    return parse_primary(s);
}

static int parse_factor(State *s)
{
    int v = parse_unary(s);
    skip_spaces(s);
    if (peek(s) == '^') {
        s->pc++;
        v = power32(s, v, parse_factor(s));
    }
    return v;
}

static int parse_term(State *s)
{
    int v = parse_factor(s);
    while (!s->error_msg) {
        skip_spaces(s);
        if (peek(s) == '*') {
            s->pc++;
            v = mul32(v, parse_factor(s));
        } else if (peek(s) == '/') {
            s->pc++;
            v = divmod32(s, v, parse_factor(s), 0);
        } else if (match_keyword(s, "MOD")) {
            v = divmod32(s, v, parse_factor(s), 1);
        } else {
            break;
        }
    }
    return v;
}

static int parse_additive(State *s)
{
    int v = parse_term(s);
    while (!s->error_msg) {
        skip_spaces(s);
        if (peek(s) == '+') {
            s->pc++;
            v += parse_term(s);
        } else if (peek(s) == '-') {
            s->pc++;
            v -= parse_term(s);
        } else {
            break;
        }
    }
    return v;
}

static int parse_comparison(State *s)
{
    int v = parse_additive(s);
    int op = 0; /* 1 =  2 <>  3 <  4 >  5 <=  6 >= */
    int w;
    skip_spaces(s);
    if (peek(s) == '=') {
        op = 1;
        s->pc++;
    } else if (peek(s) == '<') {
        s->pc++;
        if (peek(s) == '>') { op = 2; s->pc++; }
        else if (peek(s) == '=') { op = 5; s->pc++; }
        else op = 3;
    } else if (peek(s) == '>') {
        s->pc++;
        if (peek(s) == '=') { op = 6; s->pc++; }
        else op = 4;
    }
    if (!op) return v;
    w = parse_additive(s);
    if (op == 1) return v == w;
    if (op == 2) return v != w;
    if (op == 3) return v < w;
    if (op == 4) return v > w;
    if (op == 5) return v <= w;
    return v >= w;
}

static int parse_and(State *s)
{
    int v = parse_comparison(s);
    while (!s->error_msg && match_keyword(s, "AND")) {
        int w = parse_comparison(s);
        v = (v && w) ? 1 : 0;
    }
    return v;
}

static int parse_expr(State *s)
{
    int v = parse_and(s);
    while (!s->error_msg && match_keyword(s, "OR")) {
        int w = parse_and(s);
        v = (v || w) ? 1 : 0;
    }
    return v;
}

/* ---------- graphics ----------
 * Colour/mode: 0 = erase (white), 1 = draw (black),
 *              2 = gray, 3 = invert.
 * Palm OS 3.3 has no WinDrawPixel (that arrived in 3.5), so a
 * point is drawn as a zero-length line.
 */

static int clamp_coord(int v)
{
    if (v < -200) return -200;
    if (v > 360) return 360;
    return v;
}

static void draw_line_mode(State *s, int x1, int y1, int x2, int y2,
                           int mode)
{
    s->graphics_used = 1;
    x1 = clamp_coord(x1);
    y1 = clamp_coord(y1);
    x2 = clamp_coord(x2);
    y2 = clamp_coord(y2);
    if (mode == 0)
        palm_erase_line(x1, y1, x2, y2);
    else if (mode == 2)
        palm_gray_line(x1, y1, x2, y2);
    else if (mode == 3)
        palm_invert_line(x1, y1, x2, y2);
    else
        palm_draw_line(x1, y1, x2, y2);
}

static void pset_mode(State *s, int x, int y, int mode)
{
    if (x < 0 || x > 159 || y < 0 || y > 159) return;
    draw_line_mode(s, x, y, x, y, mode);
}

static void rect_mode(State *s, int x, int y, int w, int h, int mode,
                      int filled)
{
    short r[4];
    s->graphics_used = 1;
    r[0] = (short)clamp_coord(x);
    r[1] = (short)clamp_coord(y);
    r[2] = (short)clamp_coord(w);
    r[3] = (short)clamp_coord(h);
    if (filled) {
        if (mode == 0)
            palm_erase_rect(r, 0);
        else if (mode == 3)
            palm_invert_rect(r, 0);
        else
            palm_draw_rect(r, 0);
    } else {
        if (mode == 0)
            palm_erase_frame(r, 0);
        else if (mode == 2)
            palm_gray_frame(r, 0);
        else if (mode == 3)
            palm_invert_frame(r, 0);
        else
            palm_draw_frame(r, 0);
    }
}

static void parse_point(State *s, int *x, int *y)
{
    int paren = 0;
    skip_spaces(s);
    if (peek(s) == '(') {
        paren = 1;
        s->pc++;
    }
    *x = parse_expr(s);
    expect_char(s, ',');
    *y = parse_expr(s);
    if (paren) expect_char(s, ')');
}

/* Optional ",colour" after a graphics statement. */
static int parse_opt_colour(State *s, int fallback)
{
    skip_spaces(s);
    if (peek(s) == ',') {
        s->pc++;
        skip_spaces(s);
        if (at_line_end(s) || peek(s) == ',') return fallback;
        return parse_expr(s);
    }
    return fallback;
}

static void stmt_pset(State *s, int fallback_mode)
{
    int x, y, mode;
    parse_point(s, &x, &y);
    mode = parse_opt_colour(s, fallback_mode);
    if (!s->error_msg) pset_mode(s, x, y, mode);
}

static void stmt_line(State *s)
{
    int x1, y1, x2, y2, mode = 1, box = 0, filled = 0;
    parse_point(s, &x1, &y1);
    skip_spaces(s);
    if (peek(s) == '-' || peek(s) == ',') {
        s->pc++;
        parse_point(s, &x2, &y2);
    } else {
        set_error(s, "LINE SYNTAX");
        return;
    }
    /* Optional ,colour and ,B / ,BF in either order. */
    while (!s->error_msg) {
        int c;
        skip_spaces(s);
        if (peek(s) != ',') break;
        s->pc++;
        skip_spaces(s);
        c = peek(s);
        if (to_upper(c) == 'B' &&
            (!is_alnum((unsigned char)s->prog[s->pc + 1]) ||
             (to_upper((unsigned char)s->prog[s->pc + 1]) == 'F' &&
              !is_alnum((unsigned char)s->prog[s->pc + 2])))) {
            s->pc++;
            box = 1;
            if (to_upper(peek(s)) == 'F') {
                filled = 1;
                s->pc++;
            }
        } else if (c == ',' || at_line_end(s)) {
            /* Empty colour field, as in LINE (...)-(...),,B.
             * The loop will consume the next comma. */
        } else {
            mode = parse_expr(s);
        }
    }
    if (s->error_msg) return;
    if (box) {
        int x = x1 < x2 ? x1 : x2;
        int y = y1 < y2 ? y1 : y2;
        int w = (x1 > x2 ? x1 - x2 : x2 - x1) + 1;
        int h = (y1 > y2 ? y1 - y2 : y2 - y1) + 1;
        rect_mode(s, x, y, w, h, mode, filled);
    } else {
        draw_line_mode(s, x1, y1, x2, y2, mode);
    }
}

static void stmt_circle(State *s)
{
    int cx, cy, r, mode, x, y, err;
    parse_point(s, &cx, &cy);
    expect_char(s, ',');
    r = parse_expr(s);
    mode = parse_opt_colour(s, 1);
    if (s->error_msg) return;
    if (r < 0) {
        set_error(s, "CIRCLE RADIUS");
        return;
    }
    if (r > 500) r = 500;
    x = r;
    y = 0;
    err = 1 - r;
    while (x >= y && !s->abort) {
        pset_mode(s, cx + x, cy + y, mode);
        pset_mode(s, cx - x, cy + y, mode);
        pset_mode(s, cx + x, cy - y, mode);
        pset_mode(s, cx - x, cy - y, mode);
        pset_mode(s, cx + y, cy + x, mode);
        pset_mode(s, cx - y, cy + x, mode);
        pset_mode(s, cx + y, cy - x, mode);
        pset_mode(s, cx - y, cy - x, mode);
        y++;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            x--;
            err += 2 * (y - x) + 1;
        }
    }
}

/* ---------- PRINT / TEXT ---------- */

/* Prints items separated by ; or , .  Returns 1 if a newline
 * should follow (no trailing separator). */
static int print_items(State *s)
{
    int newline = 1;
    if (at_line_end(s)) return 1;
    while (!s->error_msg && !s->abort) {
        skip_spaces(s);
        if (peek(s) == '"') {
            int start;
            s->pc++;
            start = s->pc;
            while (s->pc < s->prog_len && s->prog[s->pc] != '"' &&
                   s->prog[s->pc] != '\n')
                s->pc++;
            out_text(s, s->prog + start, s->pc - start);
            if (peek(s) == '"') s->pc++;
        } else if (keyword_at(s, s->pc, "CHR")) {
            int v;
            char ch;
            s->pc += 3;
            if (peek(s) == '$') s->pc++;
            expect_char(s, '(');
            v = parse_expr(s);
            expect_char(s, ')');
            if (!s->error_msg) {
                ch = (char)(v & 255);
                out_text(s, &ch, 1);
            }
        } else if (keyword_at(s, s->pc, "ELSE")) {
            break;
        } else {
            int v = parse_expr(s);
            if (!s->error_msg) out_int(s, v);
        }
        skip_spaces(s);
        if (peek(s) == ';') {
            s->pc++;
            newline = 0;
            if (at_line_end(s) || peek(s) == ':' ||
                keyword_at(s, s->pc, "ELSE")) break;
            continue;
        }
        if (peek(s) == ',') {
            s->pc++;
            out_str(s, "   ");
            newline = 0;
            if (at_line_end(s) || peek(s) == ':' ||
                keyword_at(s, s->pc, "ELSE")) break;
            continue;
        }
        newline = 1;
        break;
    }
    return newline;
}

/* ---------- program scanning ---------- */

static int next_line_pc(State *s, int pos)
{
    while (pos < s->prog_len && s->prog[pos] != '\n') pos++;
    if (pos < s->prog_len) pos++;
    return pos;
}

/* Parse an optional line number at pos.  Returns the position
 * after it; *line_no is -1 when there is no number. */
static int scan_line_number(State *s, int pos, int *line_no)
{
    int v = 0, any = 0;
    while (pos < s->prog_len &&
           (s->prog[pos] == ' ' || s->prog[pos] == '\t' ||
            s->prog[pos] == '\r'))
        pos++;
    while (pos < s->prog_len && is_digit((unsigned char)s->prog[pos])) {
        v = mul32(v, 10) + (s->prog[pos] - '0');
        pos++;
        any = 1;
    }
    *line_no = any ? v : -1;
    return pos;
}

static int find_line(State *s, int target, int *out_pc)
{
    int i;
    if (!s->line_cache_built) {
        int pos = 0;
        s->line_cache_count = 0;
        while (pos < s->prog_len &&
               s->line_cache_count < 256) {
            int line_no;
            scan_line_number(s, pos, &line_no);
            if (line_no >= 0) {
                s->line_cache_no[s->line_cache_count] = line_no;
                s->line_cache_pc[s->line_cache_count] = pos;
                s->line_cache_count++;
            }
            pos = next_line_pc(s, pos);
        }
        s->line_cache_built = 1;
    }
    for (i = 0; i < s->line_cache_count; i++) {
        if (s->line_cache_no[i] == target) {
            *out_pc = s->line_cache_pc[i];
            return 1;
        }
    }
    return 0;
}

/* After a FOR whose condition is already false: skip to just
 * after the matching NEXT. */
static void skip_to_after_next(State *s)
{
    int depth = 1;
    int pos = s->pc;
    int in_str = 0;
    int seg_start = 0;
    while (pos < s->prog_len) {
        char c = s->prog[pos];
        if (c == '"') in_str = !in_str;
        if (!in_str && (c == ':' || c == '\n')) {
            seg_start = 1;
            pos++;
            continue;
        }
        if (!in_str && seg_start &&
            c != ' ' && c != '\t' && c != '\n') {
            seg_start = 0;
            if (keyword_at(s, pos, "FOR")) {
                depth++;
            } else if (keyword_at(s, pos, "NEXT")) {
                depth--;
                if (depth == 0) {
                    while (pos < s->prog_len &&
                           s->prog[pos] != ':' &&
                           s->prog[pos] != '\n')
                        pos++;
                    if (pos < s->prog_len && s->prog[pos] == ':')
                        pos++;
                    s->pc = pos;
                    s->has_jump = 1;
                    s->jump_pc = pos;
                    return;
                }
            }
        }
        pos++;
    }
    set_error(s, "FOR WITHOUT NEXT");
}

static void jump_to_line(State *s, int target)
{
    int pos;
    if (find_line(s, target, &pos)) {
        s->jump_pc = pos;
        s->has_jump = 1;
    } else {
        set_error(s, "NO SUCH LINE");
    }
}

/* ---------- statements ---------- */


/* Next integer from DATA statements, scanning from data_pc. */
static int next_data_value(State *s, int *out)
{
    int pos = s->data_pc;
    if (pos < 0) {
        /* Find the first DATA statement. */
        pos = 0;
        while (pos < s->prog_len) {
            int p = pos;
            while (p < s->prog_len &&
                   (s->prog[p] == ' ' || s->prog[p] == '\t'))
                p++;
            while (p < s->prog_len &&
                   is_digit((unsigned char)s->prog[p]))
                p++;
            while (p < s->prog_len &&
                   (s->prog[p] == ' ' || s->prog[p] == '\t'))
                p++;
            if (keyword_at(s, p, "DATA")) {
                pos = p + 4;
                break;
            }
            while (pos < s->prog_len && s->prog[pos] != '\n') pos++;
            if (pos < s->prog_len) pos++;
        }
        if (pos >= s->prog_len) return 0;
    }
    for (;;) {
        int c;
        while (pos < s->prog_len &&
               (s->prog[pos] == ' ' || s->prog[pos] == '\t' ||
                s->prog[pos] == '\r' || s->prog[pos] == ','))
            pos++;
        if (pos >= s->prog_len) return 0;
        c = (unsigned char)s->prog[pos];
        if (is_digit(c) ||
            (c == '-' && pos + 1 < s->prog_len &&
             is_digit((unsigned char)s->prog[pos + 1]))) {
            int sign = 1, v = 0;
            if (c == '-') {
                sign = -1;
                pos++;
            }
            while (pos < s->prog_len &&
                   is_digit((unsigned char)s->prog[pos])) {
                v = mul32(v, 10) + (s->prog[pos] - '0');
                pos++;
            }
            s->data_pc = pos;
            *out = sign < 0 ? -v : v;
            return 1;
        }
        /* Advance to the next line and look for DATA. */
        while (pos < s->prog_len && s->prog[pos] != '\n') pos++;
        if (pos < s->prog_len) pos++;
        {
            int p = pos;
            while (p < s->prog_len &&
                   (s->prog[p] == ' ' || s->prog[p] == '\t'))
                p++;
            while (p < s->prog_len &&
                   is_digit((unsigned char)s->prog[p]))
                p++;
            while (p < s->prog_len &&
                   (s->prog[p] == ' ' || s->prog[p] == '\t'))
                p++;
            if (keyword_at(s, p, "DATA")) {
                pos = p + 4;
            } else {
                pos = p;
                /* Not DATA: skip this line on next iteration by
                 * moving to its end. */
                while (pos < s->prog_len && s->prog[pos] != '\n')
                    pos++;
            }
        }
    }
}


static void play_tone(State *s, int freq, int dur)
{
#ifdef HOST_TEST
    (void)s; (void)freq; (void)dur;
#else
    char cmd[10];
    int amp = s->play_volume * 4;
    if (amp > 64) amp = 64;
    cmd[0] = 1;
    cmd[1] = 0;
    cmd[2] = (char)(freq >> 24);
    cmd[3] = (char)(freq >> 16);
    cmd[4] = (char)(freq >> 8);
    cmd[5] = (char)freq;
    cmd[6] = (char)(dur >> 8);
    cmd[7] = (char)dur;
    cmd[8] = (char)(amp >> 8);
    cmd[9] = (char)amp;
    palm_snd_do_cmd(cmd);
#endif
}

static void stmt_play(State *s)
{
    static const short freq4[12] = {
        261, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494
    };
    skip_spaces(s);
    if (s->pc >= s->prog_len || s->prog[s->pc] != '"') {
        set_error(s, "PLAY NEEDS STRING");
        return;
    }
    s->pc++;
    while (s->pc < s->prog_len && s->prog[s->pc] != '"' &&
           s->prog[s->pc] != '\n') {
        int c = (unsigned char)s->prog[s->pc++];
        int semi = -1;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c == ' ' || c == ',') continue;
        if (c == 'O' || c == 'T' || c == 'L' || c == 'V') {
            int v = 0;
            while (s->pc < s->prog_len &&
                   s->prog[s->pc] >= '0' && s->prog[s->pc] <= '9')
                v = v * 10 + (s->prog[s->pc++] - '0');
            if (c == 'O' && v >= 1 && v <= 8) s->play_octave = v;
            if (c == 'T' && v >= 30 && v <= 300) s->play_tempo = v;
            if (c == 'L' && v >= 1 && v <= 64) s->play_length = v;
            if (c == 'V' && v >= 0 && v <= 15) s->play_volume = v;
            continue;
        }
        if (c == '>') { if (s->play_octave < 8) s->play_octave++; continue; }
        if (c == '<') { if (s->play_octave > 1) s->play_octave--; continue; }
        if (c == 'C') semi = 0;
        else if (c == 'D') semi = 2;
        else if (c == 'E') semi = 4;
        else if (c == 'F') semi = 5;
        else if (c == 'G') semi = 7;
        else if (c == 'A') semi = 9;
        else if (c == 'B') semi = 11;
        else if (c != 'R') continue;
        if (semi >= 0 && s->pc < s->prog_len) {
            int d = s->prog[s->pc];
            if (d == '#' || d == '+') { semi++; s->pc++; }
            else if (d == '-') { semi--; s->pc++; }
        }
        {
            int len = s->play_length;
            int v = 0;
            int dur;
            while (s->pc < s->prog_len &&
                   s->prog[s->pc] >= '0' && s->prog[s->pc] <= '9')
                v = v * 10 + (s->prog[s->pc++] - '0');
            if (v > 0) len = v;
            dur = divmod32(s, 240000, s->play_tempo * len, 0);
            if (s->pc < s->prog_len && s->prog[s->pc] == '.') {
                dur += dur / 2;
                s->pc++;
            }
            if (semi >= 0) {
                int oct = s->play_octave;
                int f;
                while (semi < 0) { semi += 12; oct--; }
                while (semi > 11) { semi -= 12; oct++; }
                f = freq4[semi];
                while (oct > 4) { f *= 2; oct--; }
                while (oct < 4) { f /= 2; oct++; }
                play_tone(s, f, dur);
            } else {
#ifdef HOST_TEST
                (void)dur;
#else
                palm_get_event(s->event, dur / 10 > 0 ? dur / 10 : 1);
                if (event_type(s) == 22) s->abort = 1;
#endif
            }
            if (s->abort) return;
        }
    }
    if (s->pc < s->prog_len && s->prog[s->pc] == '"') s->pc++;
}

static void exec_statement(State *s)
{
    skip_spaces(s);
    if (at_line_end(s) || s->error_msg || s->abort) return;

    if (match_keyword(s, "REM")) {
        s->pc = next_line_pc(s, s->pc);
        if (s->pc > 0) s->pc--; /* run loop steps over the newline */
        return;
    }
    if (match_keyword(s, "PRINT")) {
        if (print_items(s)) out_newline(s);
        return;
    }
    if (peek(s) == '?') { /* ? as PRINT abbreviation */
        s->pc++;
        if (print_items(s)) out_newline(s);
        return;
    }
    if (match_keyword(s, "TEXT")) {
        int x = parse_expr(s);
        int y, old_x, old_y, old_no_page;
        expect_char(s, ',');
        y = parse_expr(s);
        expect_char(s, ',');
        old_x = s->out_x;
        old_y = s->out_y;
        old_no_page = s->no_page;
        s->out_x = x;
        s->out_y = y;
        s->no_page = 1;
        print_items(s);
        s->out_x = old_x;
        s->out_y = old_y;
        s->no_page = old_no_page;
        return;
    }
    if (match_keyword(s, "CLS")) {
        palm_erase_screen();
        s->out_x = 0;
        s->out_y = 0;
        s->graphics_used = 0;
        return;
    }
    if (match_keyword(s, "PSET")) {
        stmt_pset(s, 1);
        return;
    }
    if (match_keyword(s, "PRESET")) {
        stmt_pset(s, 0);
        return;
    }
    if (match_keyword(s, "LINE")) {
        stmt_line(s);
        return;
    }
    if (match_keyword(s, "CIRCLE")) {
        stmt_circle(s);
        return;
    }
    if (match_keyword(s, "PAUSE")) {
        int ms = parse_expr(s);
#ifdef HOST_TEST
        (void)ms;
#else
        int ticks = divmod32(s, ms, 10, 0);
        if (ticks < 1) ticks = 1;
        palm_get_event(s->event, ticks);
        if (event_type(s) == 22) {
            s->abort = 1;
            return;
        }
        sys_handle_safe(s);
#endif
        return;
    }
    if (match_keyword(s, "PLAY")) {
        stmt_play(s);
        return;
    }
    if (match_keyword(s, "WAIT")) {
        wait_tap(s);
        return;
    }
    if (match_keyword(s, "FOR")) {
        int idx, start, limit, step = 1;
        idx = parse_var_index(s);
        expect_char(s, '=');
        start = parse_expr(s);
        if (!match_keyword(s, "TO")) {
            set_error(s, "FOR WITHOUT TO");
            return;
        }
        limit = parse_expr(s);
        if (match_keyword(s, "STEP")) step = parse_expr(s);
        if (s->error_msg) return;
        if (step == 0) {
            set_error(s, "STEP ZERO");
            return;
        }
        s->vars[idx] = start;
        if ((step > 0 && start > limit) ||
            (step < 0 && start < limit)) {
            skip_to_after_next(s);
            return;
        }
        if (s->for_depth >= MAX_FOR) {
            set_error(s, "FOR NESTED TOO DEEP");
            return;
        }
        s->for_var[s->for_depth] = idx;
        s->for_limit[s->for_depth] = limit;
        s->for_step[s->for_depth] = step;
        {
            int p = s->pc;
            while (p < s->prog_len &&
                   (s->prog[p] == ' ' || s->prog[p] == '\t')) p++;
            s->for_pc[s->for_depth] =
                (p < s->prog_len && s->prog[p] == ':')
                    ? p + 1 : next_line_pc(s, s->pc);
        }
        s->for_line[s->for_depth] = s->current_line;
        s->for_depth++;
        return;
    }
    if (match_keyword(s, "NEXT")) {
        int i, idx = -1;
        skip_spaces(s);
        if (is_alpha(peek(s))) idx = parse_var_index(s);
        if (s->for_depth == 0) {
            set_error(s, "NEXT WITHOUT FOR");
            return;
        }
        i = s->for_depth - 1;
        if (idx >= 0) {
            while (i >= 0 && s->for_var[i] != idx) i--;
            if (i < 0) {
                set_error(s, "NEXT WITHOUT FOR");
                return;
            }
        }
        idx = s->for_var[i];
        s->vars[idx] += s->for_step[i];
        if ((s->for_step[i] > 0 && s->vars[idx] <= s->for_limit[i]) ||
            (s->for_step[i] < 0 && s->vars[idx] >= s->for_limit[i])) {
            s->for_depth = i + 1;
            s->jump_pc = s->for_pc[i];
            s->has_jump = 1;
        } else {
            s->for_depth = i;
        }
        return;
    }
    if (match_keyword(s, "IF")) {
        int cond = parse_expr(s);
        match_keyword(s, "THEN");
        if (s->error_msg) return;
        if (cond) {
            skip_spaces(s);
            if (is_digit(peek(s))) {
                jump_to_line(s, parse_expr(s));
            } else {
                exec_statement(s);
            }
        } else {
            /* Look for ELSE on the same line, outside strings. */
            int pos = s->pc;
            int in_str = 0;
            while (pos < s->prog_len && s->prog[pos] != '\n') {
                char c = s->prog[pos];
                if (c == '"') in_str = !in_str;
                if (!in_str && keyword_at(s, pos, "ELSE") &&
                    (pos == s->pc || s->prog[pos - 1] == ' ' ||
                     s->prog[pos - 1] == '\t')) {
                    s->pc = pos + 4;
                    skip_spaces(s);
                    if (is_digit(peek(s))) {
                        jump_to_line(s, parse_expr(s));
                    } else {
                        exec_statement(s);
                    }
                    return;
                }
                pos++;
            }
            s->pc = pos;
        }
        return;
    }
    if (match_keyword(s, "GOTO")) {
        jump_to_line(s, parse_expr(s));
        return;
    }
    if (match_keyword(s, "GOSUB")) {
        int target = parse_expr(s);
        if (s->error_msg) return;
        if (s->gosub_depth >= MAX_GOSUB) {
            set_error(s, "GOSUB NESTED TOO DEEP");
            return;
        }
        s->gosub_pc[s->gosub_depth] = next_line_pc(s, s->pc);
        s->gosub_line[s->gosub_depth] = s->current_line;
        s->gosub_depth++;
        jump_to_line(s, target);
        if (s->error_msg) s->gosub_depth--;
        return;
    }
    if (match_keyword(s, "RETURN")) {
        if (s->gosub_depth == 0) {
            set_error(s, "RETURN WITHOUT GOSUB");
            return;
        }
        s->gosub_depth--;
        s->jump_pc = s->gosub_pc[s->gosub_depth];
        s->has_jump = 1;
        return;
    }
    if (match_keyword(s, "END") || match_keyword(s, "STOP")) {
        s->done = 1;
        return;
    }
    if (match_keyword(s, "DATA")) {
        s->pc = next_line_pc(s, s->pc);
        if (s->pc > 0) s->pc--;
        return;
    }
    if (match_keyword(s, "RESTORE")) {
        s->data_pc = -1;
        return;
    }
    if (match_keyword(s, "READ")) {
        for (;;) {
            int idx, v;
            idx = parse_var_index(s);
            if (s->error_msg) return;
            if (!next_data_value(s, &v)) {
                set_error(s, "OUT OF DATA");
                return;
            }
            if (peek(s) == '(') {
                int elem;
                s->pc++;
                elem = parse_expr(s);
                expect_char(s, ')');
                if (s->error_msg) return;
                if (s->array_base[idx] < 0 || elem < 0 ||
                    elem >= s->array_size[idx]) {
                    set_error(s, "BAD SUBSCRIPT");
                    return;
                }
                s->array_pool[s->array_base[idx] + elem] = v;
            } else {
                s->vars[idx] = v;
            }
            skip_spaces(s);
            if (peek(s) != ',') break;
            s->pc++;
        }
        return;
    }
    if (match_keyword(s, "INPUT")) {
        set_error(s, "INPUT NOT SUPPORTED");
        return;
    }
    if (match_keyword(s, "DIM")) {
        while (!s->error_msg) {
            int idx = parse_var_index(s);
            int size;
            expect_char(s, '(');
            size = parse_expr(s);
            expect_char(s, ')');
            if (!s->error_msg) dim_array(s, idx, size);
            skip_spaces(s);
            if (peek(s) != ',') break;
            s->pc++;
        }
        return;
    }
    match_keyword(s, "LET");
    if (is_alpha(peek(s))) {
        int idx = parse_var_index(s);
        skip_spaces(s);
        if (peek(s) == '(') {
            int index, value;
            s->pc++;
            index = parse_expr(s);
            expect_char(s, ')');
            expect_char(s, '=');
            value = parse_expr(s);
            if (!s->error_msg) *array_element(s, idx, index) = value;
            return;
        }
        expect_char(s, '=');
        if (!s->error_msg) s->vars[idx] = parse_expr(s);
        return;
    }
    set_error(s, "SYNTAX ERROR");
}

static void init_state(State *s)
{
    int i;
    s->prog[0] = 0;
    s->prog_len = 0;
    s->pc = 0;
    s->current_line = 0;
    for (i = 0; i < MAX_VARS; i++) {
        s->vars[i] = 0;
        s->array_base[i] = -1;
        s->array_size[i] = 0;
    }
    s->array_used = 0;
    s->for_depth = 0;
    s->gosub_depth = 0;
    s->jump_pc = 0;
    s->has_jump = 0;
    s->done = 0;
    s->abort = 0;
    s->error_line = 0;
    s->error_msg = 0;
    s->out_x = 0;
    s->out_y = 0;
    s->no_page = 0;
    s->graphics_used = 0;
    s->stmt_count = 0;
    s->rnd_seed = 2026u;
    s->line_cache_count = 0;
    s->line_cache_built = 0;
    s->data_pc = -1;
    s->play_octave = 4;
    s->play_tempo = 120;
    s->play_length = 4;
    s->play_volume = 10;
}

static void run_basic(State *s)
{
    s->pc = 0;
    while (!s->done && !s->error_msg && !s->abort) {
        int line_no, after;
        /* Skip blank lines. */
        while (s->pc < s->prog_len &&
               (s->prog[s->pc] == '\n' || s->prog[s->pc] == '\r' ||
                s->prog[s->pc] == ' ' || s->prog[s->pc] == '\t'))
            s->pc++;
        if (s->pc >= s->prog_len) break;
        after = scan_line_number(s, s->pc, &line_no);
        s->current_line = line_no >= 0 ? line_no : 0;
        s->pc = after;
        {
            int line_end = next_line_pc(s, s->pc);
            for (;;) {
                s->has_jump = 0;
                exec_statement(s);
                if (s->error_msg || s->abort || s->done) break;
                if (s->has_jump) {
                    if (s->jump_pc >= after &&
                        s->jump_pc < line_end) {
                        s->pc = s->jump_pc;
                        continue;
                    }
                    s->pc = s->jump_pc;
                    break;
                }
                skip_spaces(s);
                if (s->pc < s->prog_len && s->prog[s->pc] == ':') {
                    s->pc++;
                    continue;
                }
                s->pc = next_line_pc(s, s->pc);
                break;
            }
        }
        s->stmt_count++;
        if (s->stmt_count >= 100) {
            s->stmt_count = 0;
            poll_event(s);
        }
    }
}

/* ---------- CF card loading (TRGpro Ffs library) ---------- */

#define CF_MAX_FILES 32
#define CF_PAGE 12

static int cf_open_lib(unsigned short *ref)
{
    *ref = 0;
    if (palm_sys_lib_find("Ffs.lib", ref) != 0) {
        /* 'libr', 'FfsL' */
        if (palm_sys_lib_load(0x6c696272, 0x4666734c, ref) != 0)
            return 0;
    }
    return palm_ffs_lib_open(*ref) == 0;
}

static void cf_close_lib(unsigned short ref)
{
    if (palm_ffs_lib_close(ref) == 0)
        palm_sys_lib_remove(ref);
}

/* Read an already-open CF file into the program buffer. */
static int cf_read_handle(State *s, unsigned short ref, int handle)
{
    int total = 0, off;
    while (total < PROG_SIZE - 1) {
        int want = PROG_SIZE - 1 - total;
        int n;
        if (want > 1024) want = 1024;
        n = palm_ffs_read(ref, handle, s->prog + total, want);
        if (n <= 0) break;
        total += n;
    }
    palm_ffs_close(ref, handle);
    if (total <= 0) return 0;
    s->prog[total] = 0;
    off = 0;
    if (total >= 3 && (unsigned char)s->prog[0] == 0xef &&
        (unsigned char)s->prog[1] == 0xbb &&
        (unsigned char)s->prog[2] == 0xbf)
        off = 3;
    s->prog_len = total;
    return total > 0;
}

static int cf_name_cmp(const char *a, const char *b)
{
    int i;
    for (i = 0; i < 13; i++) {
        int ca = to_upper((unsigned char)a[i]);
        int cb = to_upper((unsigned char)b[i]);
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
    }
    return 0;
}

/* Collect *.TXT / *.BAS names in the BASIC folder.
 * ffblk layout: reserved[21], attrib, ftime, fdate, fsize,
 * name[13] at offset 30, longname[256] at offset 43. */
static int cf_list_files(unsigned short ref, const char *prefix,
                         char names[][13], int count)
{
    const char *exts[2];
    int e;
    exts[0] = "*.TXT";
    exts[1] = "*.BAS";
    for (e = 0; e < 2; e++) {
        char pattern[24];
        int blk_words[80]; /* ffblk must be word aligned */
        char *blk = (char *)blk_words;
        int i = 0, j, err;
        while (prefix[i]) {
            pattern[i] = prefix[i];
            i++;
        }
        for (j = 0; exts[e][j]; j++) pattern[i++] = exts[e][j];
        pattern[i] = 0;
        /* FA_ALL = 0x8000: match any attribute, filter here. */
        err = palm_ffs_find_first(ref, pattern, -32768, blk);
        while (err == 0) {
            int attrib = (unsigned char)blk[21];
            if (!(attrib & 0x18) && count < CF_MAX_FILES) {
                int dup = 0;
                for (j = 0; j < count; j++)
                    if (cf_name_cmp(names[j], blk + 30) == 0)
                        dup = 1;
                if (!dup) {
                    for (j = 0; j < 13; j++)
                        ((volatile char *)names[count])[j] =
                            ((volatile char *)blk)[30 + j];
                    names[count][12] = 0;
                    count++;
                }
            }
            err = palm_ffs_find_next(ref, blk);
        }
        palm_ffs_find_done(ref, blk);
    }
    return count;
}



/* Built-in software keyboard. Edits buf in place.
 * Returns new length; *enter is 1 when ENT was tapped. */
static int cf_keyboard_edit(State *s, char *buf, int len, int max,
                            int *enter)
{
#ifdef HOST_TEST
    (void)s; (void)buf; (void)max; *enter = 0;
    return len;
#else
    const char *rows =
        "1234567890QWERTYUIOPASDFGHJKL;ZXCVBNM,.=";
    *enter = 0;
    for (;;) {
        int type, x, y, r, c;
        palm_erase_screen();
        palm_draw_chars(buf, len, 2, 2);
        {
            short cr[4];
            cr[0] = (short)(2 + palm_chars_width(buf, len));
            cr[1] = 2; cr[2] = 5; cr[3] = 10;
            palm_invert_rect(cr, 0);
        }
        for (r = 0; r < 4; r++)
            for (c = 0; c < 10; c++)
                palm_draw_chars(rows + r * 10 + c, 1, 4 + c * 16,
                                24 + r * 18);
        palm_draw_chars("[BS]", 4, 4, 100);
        palm_draw_chars("[SPACE]", 7, 44, 100);
        palm_draw_chars("[ENT]", 5, 104, 100);
        {
            const char *sym = "+-*/()<>\"$&[]#?'";
            int k;
            for (k = 0; k < 11; k++)
                palm_draw_chars(sym + k, 1, 4 + k * 14, 118);
            for (k = 11; k < 16; k++)
                palm_draw_chars(sym + k, 1, 4 + (k - 11) * 14, 136);
        }
        palm_draw_chars("[CLOSE]", 7, 104, 136);
        palm_get_event(s->event, -1);
        type = event_type(s);
        if (type == 22) { s->abort = 1; return len; }
        if (type != 1) { sys_handle_safe(s); continue; }
        x = (short)(((unsigned char)s->event[4] << 8) |
                    (unsigned char)s->event[5]);
        y = (short)(((unsigned char)s->event[6] << 8) |
                    (unsigned char)s->event[7]);
        if (y >= 20 && y < 92 && x < 160) {
            r = (y - 20) / 18;
            c = x / 16;
            if (r < 4 && c < 10 && len < max)
                buf[len++] = rows[r * 10 + c];
            continue;
        }
        if (y >= 114 && y < 150) {
            const char *sym = "+-*/()<>\"$&[]#?'";
            if (y >= 132 && x >= 100) return len; /* CLOSE */
            c = x / 14;
            if (y >= 132) c += 11;
            if (c < 16 && len < max)
                buf[len++] = sym[c];
            continue;
        }
        if (y >= 96 && y < 116) {
            if (x < 40) { if (len > 0) len--; }
            else if (x < 100) { if (len < max) buf[len++] = ' '; }
            else { *enter = 1; return len; }
            continue;
        }
    }
#endif
}

/* Direct mode: type one line, run it immediately.
 * Variables and arrays keep their values between lines. */

/* Uppercase BASIC keywords in place; strings and REM comments
 * keep their original case. */
static void normalize_keywords(char *buf, int len)
{
    static const char kws[] =
        "ABS AND CIRCLE CHR CLS COS DATA DIM ELSE END FOR GOSUB GOTO "
        "IF INPUT INT LET LINE MOD NEXT NOT OR PAUSE PRESET PRINT "
        "PLAY PSET READ REM RESTORE RETURN RND SGN SIN SQR STEP STOP "
        "TEXT THEN TO WAIT ";
    int i = 0;
    while (i < len) {
        int c = (unsigned char)buf[i];
        if (c == '"') {
            i++;
            while (i < len && buf[i] != '"') i++;
            if (i < len) i++;
            continue;
        }
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            int j = i;
            int k = 0;
            while (j < len) {
                int d = (unsigned char)buf[j];
                if (!((d >= 'A' && d <= 'Z') || (d >= 'a' && d <= 'z') ||
                      (d >= '0' && d <= '9')))
                    break;
                j++;
            }
            while (kws[k]) {
                int m = 0;
                while (kws[k + m] && kws[k + m] != ' ') {
                    int d;
                    if (i + m >= j) break;
                    d = (unsigned char)buf[i + m];
                    if (d >= 'a' && d <= 'z') d -= 'a' - 'A';
                    if (d != kws[k + m]) break;
                    m++;
                }
                if (kws[k + m] == ' ' && i + m == j) {
                    int n;
                    for (n = i; n < j; n++)
                        if (buf[n] >= 'a' && buf[n] <= 'z')
                            buf[n] -= 'a' - 'A';
                    if (j - i == 3 && buf[i] == 'R' && buf[i + 1] == 'E' &&
                        buf[i + 2] == 'M')
                        return; /* comment: keep as typed */
                    break;
                }
                while (kws[k] && kws[k] != ' ') k++;
                if (kws[k] == ' ') k++;
            }
            i = j;
            continue;
        }
        i++;
    }
}


/* Edit buf in the form field, where Graffiti Japanese input and
 * the system keyboard work. Returns new length, or -1 on cancel. */
static int cf_field_edit(State *s, char *buf, int len, int max)
{
#ifdef HOST_TEST
    (void)s; (void)buf; (void)max;
    return len;
#else
    void *handle;
    char *p;
    int result = -1;
    if (!s->form || !s->fld) return -1;
    handle = palm_mem_handle_new(512);
    if (!handle) return -1;
    p = (char *)palm_handle_lock(handle);
    {
        int i;
        for (i = 0; i < len && i < 500; i++) p[i] = buf[i];
        p[i] = 0;
    }
    palm_handle_unlock(handle);
    palm_fld_set_text_handle(s->fld, handle);
    palm_erase_screen();
    palm_draw_chars("JP INPUT (GRAFFITI)", 19, 2, 0);
    palm_draw_chars("[ OK ]", 6, 8, 140);
    palm_draw_chars("[ CANCEL ]", 10, 90, 140);
    palm_frm_show_object(s->form, s->fld_idx);
    palm_frm_set_focus(s->form, s->fld_idx);
    for (;;) {
        int type, x, y;
        palm_get_event(s->event, -1);
        type = event_type(s);
        if (type == 22) { s->abort = 1; break; }
        if (type == 1) {
            x = (short)(((unsigned char)s->event[4] << 8) |
                        (unsigned char)s->event[5]);
            y = (short)(((unsigned char)s->event[6] << 8) |
                        (unsigned char)s->event[7]);
            if (y >= 132 && y < 160) {
                if (x < 80) {
                    p = palm_fld_get_text_ptr(s->fld);
                    result = 0;
                    if (p) {
                        while (p[result] && result < max) {
                            buf[result] = p[result];
                            result++;
                        }
                        while (result > 0 &&
                               (buf[result - 1] == '\n' ||
                                buf[result - 1] == '\r'))
                            result--;
                    }
                }
                break;
            }
        }
        sys_handle_safe(s);
        palm_frm_handle_event(s->form, s->event);
    }
    palm_frm_hide_object(s->form, s->fld_idx);
    palm_fld_set_text_handle(s->fld, 0);
    palm_mem_handle_free(handle);
    palm_erase_screen();
    return result;
#endif
}

static void cf_direct_mode(State *s)
{
#ifdef HOST_TEST
    (void)s;
#else
    char line[128];
    int len = 0;
    init_state(s);
    palm_erase_screen();
    s->out_x = 0;
    s->out_y = 0;
    out_str(s, "DIRECT MODE");
    out_newline(s);
    out_str(s, ">");
    palm_draw_chars("[JP]", 4, 30, 149);
    palm_draw_chars("[KEY]", 5, 70, 149);
    palm_draw_chars("[EXIT]", 6, 124, 149);
    for (;;) {
        int type, chr, i;
        palm_get_event(s->event, -1);
        type = event_type(s);
        if (type == 22) { s->abort = 1; return; }
        if (type == 1) {
            int x = (short)(((unsigned char)s->event[4] << 8) |
                            (unsigned char)s->event[5]);
            int y = (short)(((unsigned char)s->event[6] << 8) |
                            (unsigned char)s->event[7]);
            if (y >= 144 && y < 160 && x >= 110) return;
            if (y >= 144 && y < 160 && x >= 20 && x < 60) {
                int n = cf_field_edit(s, line, len, 120);
                if (s->abort) return;
                if (n >= 0) len = n;
                palm_erase_screen();
                s->out_x = 0;
                s->out_y = 0;
                out_str(s, "DIRECT MODE");
                out_newline(s);
                out_str(s, ">");
                palm_draw_chars(line, len, s->out_x, s->out_y);
                s->out_x += palm_chars_width(line, len);
                palm_draw_chars("[JP]", 4, 30, 149);
                palm_draw_chars("[KEY]", 5, 70, 149);
                palm_draw_chars("[EXIT]", 6, 124, 149);
                continue;
            }
            if (y >= 144 && y < 160 && x >= 60 && x < 110) {
                int enter = 0;
                len = cf_keyboard_edit(s, line, len, 120, &enter);
                if (s->abort) return;
                palm_erase_screen();
                s->out_x = 0;
                s->out_y = 0;
                out_str(s, "DIRECT MODE");
                out_newline(s);
                out_str(s, ">");
                palm_draw_chars(line, len, s->out_x, s->out_y);
                s->out_x += palm_chars_width(line, len);
                palm_draw_chars("[KEY]", 5, 70, 149);
                palm_draw_chars("[EXIT]", 6, 124, 149);
                if (enter) {
                    /* fall through to execute below */
                    chr = 13;
                    goto direct_exec;
                }
            }
            continue;
        }
        if (type != 4) { sys_handle_safe(s); continue; }
        chr = ((unsigned char)s->event[8] << 8) |
              (unsigned char)s->event[9];
        if (chr >= 0x80) { sys_handle_safe(s); continue; }
        if (chr == 10 || chr == 13) {
            int saved_y;
        direct_exec:
            normalize_keywords(line, len);
            out_newline(s);
            line[len] = 0;
            if (len > 0) {
                for (i = 0; i < len; i++) s->prog[i] = line[i];
                s->prog[len] = '\n';
                s->prog[len + 1] = 0;
                s->prog_len = len + 1;
                s->done = 0;
                s->error_msg = 0;
                s->for_depth = 0;
                s->gosub_depth = 0;
                s->data_pc = -1;
                s->line_cache_built = 0;
                run_basic(s);
                if (s->error_msg && !s->abort) {
                    /* Bare expression: retry as PRINT. */
                    const char *pre = "PRINT ";
                    int p = 0;
                    while (pre[p]) { s->prog[p] = pre[p]; p++; }
                    for (i = 0; i < len; i++) s->prog[p + i] = line[i];
                    s->prog[p + len] = '\n';
                    s->prog[p + len + 1] = 0;
                    s->prog_len = p + len + 1;
                    s->done = 0;
                    s->error_msg = 0;
                    s->for_depth = 0;
                    s->gosub_depth = 0;
                    s->line_cache_built = 0;
                    run_basic(s);
                }
                if (s->abort) return;
                if (s->error_msg) {
                    out_str(s, "ERROR: ");
                    out_str(s, s->error_msg);
                    out_newline(s);
                }
            }
            len = 0;
            if (s->out_y > 132) {
                palm_erase_screen();
                s->out_x = 0;
                s->out_y = 0;
            }
            saved_y = s->out_y;
            out_str(s, ">");
            s->out_y = saved_y;
            palm_draw_chars("[KEY]", 5, 70, 149);
            palm_draw_chars("[EXIT]", 6, 124, 149);
            continue;
        }
        if (chr == 8) {
            if (len > 0) {
                len--;
                /* Erase and redraw the input line. */
                {
                    short r[4];
                    r[0] = 0; r[1] = (short)s->out_y;
                    r[2] = 160; r[3] = 11;
                    palm_erase_rect(r, 0);
                }
                s->out_x = 0;
                out_str(s, ">");
                {
                    int keep_y = s->out_y;
                    palm_draw_chars(line, len, s->out_x, s->out_y);
                    s->out_x += palm_chars_width(line, len);
                    s->out_y = keep_y;
                }
            }
            continue;
        }
        if (chr >= 32 && chr < 127 && len < 120) {
            char c = (char)chr;
            line[len++] = c;
            palm_draw_chars(&c, 1, s->out_x, s->out_y);
            s->out_x += palm_chars_width(&c, 1);
            if (s->out_x > 154) {
                s->out_x = 0;
                s->out_y += 11;
            }
        }
    }
#endif
}

static void cf_draw_list(State *s, char names[][13], int count,
                         int page)
{
    int i, start = page * CF_PAGE;
    palm_erase_screen();
    s->out_x = 2;
    s->out_y = 0;
    s->no_page = 1;
    out_str(s, "CF BASIC v38");
    for (i = 0; i < CF_PAGE && start + i < count + 1; i++) {
        s->out_x = 8;
        s->out_y = 16 + i * 11;
        out_int(s, start + i + 1);
        out_str(s, ". ");
        if (start + i < count)
            out_str(s, names[start + i]);
        else
            out_str(s, "[Run Memo Program]");
    }
    s->out_x = 2;
    s->out_y = 149;
    if (count + 1 > CF_PAGE) {
        palm_draw_chars("[PREV]", 6, 8, 149);
        palm_draw_chars("[NEXT]", 6, 120, 149);
    }
    palm_draw_chars("[DIRECT]", 8, 62, 149);
    s->no_page = 0;
}

/* Show the BASIC folder list and wait for a tap.
 * Returns the chosen index, or -1 on app stop. */
static int cf_select_file(State *s, char names[][13], int count)
{
#ifdef HOST_TEST
    (void)s;
    (void)names;
    (void)count;
    (void)cf_draw_list;
    return -1;
#else
    int page = 0;
    int pages = (count + 1 + CF_PAGE - 1) / CF_PAGE;
    cf_draw_list(s, names, count, page);
    for (;;) {
        int type, x, y;
        palm_get_event(s->event, -1);
        type = event_type(s);
        if (type == 22) { /* appStopEvent */
            s->abort = 1;
            return -1;
        }
        if (type == 1) { /* penDownEvent */
            x = (short)(((unsigned char)s->event[4] << 8) |
                        (unsigned char)s->event[5]);
            y = (short)(((unsigned char)s->event[6] << 8) |
                        (unsigned char)s->event[7]);
            if (y >= 144 && y < 160) {
                if (x >= 53 && x < 107) return -2;
                if (pages > 1) {
                    if (x < 53) page = (page + pages - 1) % pages;
                    else page = (page + 1) % pages;
                    cf_draw_list(s, names, count, page);
                }
                continue;
            }
            if (y >= 16 && y < 16 + CF_PAGE * 11) {
                int idx = page * CF_PAGE + (y - 16) / 11;
                if (idx < count) return idx;
                if (idx == count) return -3; /* memo */
            }
            continue;
        }
        if (type == 4) { /* keyDownEvent: page up/down keys */
            int chr = ((unsigned char)s->event[8] << 8) |
                      (unsigned char)s->event[9];
            if ((chr & 255) == 0x0b || (chr & 255) == 0x1e) { /* up */
                page = (page + pages - 1) % pages;
                cf_draw_list(s, names, count, page);
                continue;
            }
            if ((chr & 255) == 0x0c || (chr & 255) == 0x1f) { /* down */
                page = (page + 1) % pages;
                cf_draw_list(s, names, count, page);
                continue;
            }
        }
        sys_handle_safe(s);
    }
#endif
}

/* Write the whole program back to its CF file. */
static int cf_save_program(State *s, unsigned short ref,
                           const char *path)
{
    int handle, done = 0;
    /* O_WRONLY | O_CREAT | O_TRUNC, mode S_IREAD|S_IWRITE */
    handle = palm_ffs_open(ref, path, 0x301, 384);
    if (handle < 0) return 0;
    while (done < s->prog_len) {
        int want = s->prog_len - done;
        int n;
        if (want > 1024) want = 1024;
        n = palm_ffs_write(ref, handle, s->prog + done, want);
        if (n <= 0) break;
        done += n;
    }
    palm_ffs_close(ref, handle);
    return done == s->prog_len;
}

/* Replace prog[start..end) with text[0..len). */
static int cf_replace_range(State *s, int start, int end,
                            const char *text, int len)
{
    int old_len = end - start;
    int delta = len - old_len;
    int i;
    if (s->prog_len + delta >= PROG_SIZE) return 0;
    if (delta > 0) {
        for (i = s->prog_len - 1; i >= end; i--)
            s->prog[i + delta] = s->prog[i];
    } else if (delta < 0) {
        for (i = end; i < s->prog_len; i++)
            s->prog[i + delta] = s->prog[i];
    }
    for (i = 0; i < len; i++) s->prog[start + i] = text[i];
    s->prog_len += delta;
    s->prog[s->prog_len] = 0;
    s->line_cache_built = 0;
    s->line_cache_count = 0;
    return 1;
}

/* Edit one source line. line_start is its offset in prog. */
static void cf_edit_line(State *s, unsigned short ref,
                         const char *path, int line_start)
{
#ifdef HOST_TEST
    (void)s;
    (void)ref;
    (void)path;
    (void)line_start;
#else
    char edit[256];
    int start = line_start, end, len, cursor, i;
    while (start > 0 && s->prog[start - 1] != '\n') start--;
    end = start;
    while (end < s->prog_len && s->prog[end] != '\n') end++;
    len = end - start;
    while (len > 0 && s->prog[start + len - 1] == '\r') len--;
    if (len > 250) len = 250;
    for (i = 0; i < len; i++) edit[i] = s->prog[start + i];
    edit[len] = 0;
    cursor = len;
    for (;;) {
        int type, x, y, pos, row;
        palm_erase_screen();
        s->out_x = 2;
        s->out_y = 0;
        s->no_page = 1;
        out_str(s, "EDIT LINE");
        /* Wrapped text, 30 chars per row. */
        for (pos = 0, row = 0; pos <= len; pos += 30, row++) {
            int n = len - pos;
            if (n > 30) n = 30;
            if (n > 0)
                palm_draw_chars(edit + pos, n, 2, 20 + row * 11);
            if (pos + 30 > len) break;
        }
        /* Cursor. */
        {
            short r[4];
            int crow = cursor / 30;
            int ccol = cursor % 30;
            int cx = 2 + palm_chars_width(edit + crow * 30, ccol);
            r[0] = (short)cx;
            r[1] = (short)(20 + crow * 11);
            r[2] = 5;
            r[3] = 10;
            palm_invert_rect(r, 0);
        }
        s->out_x = 2;
        s->out_y = 118;
        out_str(s, "[ SAVE ]    [ CANCEL ]");
        s->out_x = 2;
        s->out_y = 136;
        out_str(s, "[ INS LINE ] [ DEL LINE ]");
        s->out_x = 2;
        s->out_y = 151;
        out_str(s, "[ KEY ] [ JP ] GRAFFITI");
        s->no_page = 0;
        palm_get_event(s->event, -1);
        type = event_type(s);
        if (type == 22) {
            s->abort = 1;
            return;
        }
        if (type == 1) {
            x = (short)(((unsigned char)s->event[4] << 8) |
                        (unsigned char)s->event[5]);
            y = (short)(((unsigned char)s->event[6] << 8) |
                        (unsigned char)s->event[7]);
            if (y >= 114 && y < 132) {
                if (x < 56) { /* SAVE */
                    normalize_keywords(edit, len);
                    if (cf_replace_range(s, start,
                                         start + (end - start -
                                                  ((end > start &&
                                                    s->prog[end - 1] == '\r')
                                                       ? 1 : 0)),
                                         edit, len))
                        cf_save_program(s, ref, path);
                    return;
                }
                return; /* CANCEL */
            }
            if (y >= 132 && y < 150) {
                if (x < 66) { /* INS LINE: blank line after */
                    int at = end;
                    if (at < s->prog_len && s->prog[at] == '\n')
                        at++;
                    if (cf_replace_range(s, at, at, "\n", 1))
                        cf_save_program(s, ref, path);
                    return;
                }
                /* DEL LINE */
                {
                    int del_end = end;
                    if (del_end < s->prog_len &&
                        s->prog[del_end] == '\n')
                        del_end++;
                    if (cf_replace_range(s, start, del_end, "", 0))
                        cf_save_program(s, ref, path);
                    return;
                }
            }
            if (y >= 150 && y < 160 && x >= 60 && x < 105) {
                int n = cf_field_edit(s, edit, len, 250);
                if (s->abort) return;
                if (n >= 0) { len = n; edit[len] = 0; cursor = len; }
                continue;
            }
            if (y >= 150 && y < 160 && x < 60) {
                int enter = 0;
                len = cf_keyboard_edit(s, edit, len, 250, &enter);
                edit[len] = 0;
                cursor = len;
                if (s->abort) return;
                continue;
            }
            if (y >= 20 && y < 110) {
                int crow = (y - 20) / 11;
                int base = crow * 30;
                int j, w = 2;
                if (base > len) base = len;
                cursor = base;
                for (j = base; j < len && j < base + 30; j++) {
                    int cw = palm_chars_width(edit + j, 1);
                    if (x < w + cw / 2) break;
                    w += cw;
                    cursor = j + 1;
                }
            }
            continue;
        }
        if (type == 4) {
            int chr = ((unsigned char)s->event[8] << 8) |
                      (unsigned char)s->event[9];
            if (chr >= 0x80) {
                sys_handle_safe(s);
                continue;
            } else if (chr == 8) { /* backspace */
                if (cursor > 0) {
                    for (i = cursor - 1; i < len - 1; i++)
                        edit[i] = edit[i + 1];
                    len--;
                    cursor--;
                    edit[len] = 0;
                }
            } else if (chr == 0x7f) { /* delete */
                if (cursor < len) {
                    for (i = cursor; i < len - 1; i++)
                        edit[i] = edit[i + 1];
                    len--;
                    edit[len] = 0;
                }
            } else if (chr == 0x1c) {
                if (cursor > 0) cursor--;
            } else if (chr == 0x1d) {
                if (cursor < len) cursor++;
            } else if (chr == 10 || chr == 13) {
                if (cf_replace_range(s, start, end, edit, len))
                    cf_save_program(s, ref, path);
                return;
            } else if (chr == 27) {
                return;
            } else if (chr >= 32 && chr < 127 && len < 250) {
                for (i = len; i > cursor; i--)
                    edit[i] = edit[i - 1];
                edit[cursor] = (char)chr;
                len++;
                cursor++;
                edit[len] = 0;
            }
            continue;
        }
        sys_handle_safe(s);
    }
#endif
}

/* Show the loaded program source, one page at a time.
 * Tap NEXT/PREV or use up/down keys; tap BACK to return. */
static void cf_show_source(State *s, const char *name,
                           unsigned short ref, const char *path,
                           int editable)
{
#ifdef HOST_TEST
    (void)s;
    (void)name;
    (void)ref;
    (void)path;
    (void)editable;
#else
    /* Display rows: offsets into prog, wrapped to fit. */
    short rows[512];
    int nrows = 0, pos = 0, page = 0, pages;
    while (pos < s->prog_len && nrows < 512) {
        int start = pos, w = 0;
        rows[nrows++] = (short)pos;
        while (pos < s->prog_len && s->prog[pos] != '\n') {
            int seg = ((unsigned char)s->prog[pos] >= 0x80 &&
                       pos + 1 < s->prog_len &&
                       s->prog[pos + 1] != '\n') ? 2 : 1;
            int cw = palm_chars_width(s->prog + pos, seg);
            if (w + cw > 156 && pos > start) break;
            w += cw;
            pos += seg;
        }
        if (pos < s->prog_len && s->prog[pos] == '\n') pos++;
    }
    if (nrows == 0) {
        rows[0] = 0;
        nrows = 1;
    }
    for (;;) {
        int i, start;
        /* Recompute rows in case a line was edited. */
        nrows = 0;
        pos = 0;
        while (pos < s->prog_len && nrows < 512) {
            int rstart = pos, w = 0;
            rows[nrows++] = (short)pos;
            while (pos < s->prog_len && s->prog[pos] != '\n') {
                int seg = ((unsigned char)s->prog[pos] >= 0x80 &&
                           pos + 1 < s->prog_len &&
                           s->prog[pos + 1] != '\n') ? 2 : 1;
                int cw = palm_chars_width(s->prog + pos, seg);
                if (w + cw > 156 && pos > rstart) break;
                w += cw;
                pos += seg;
            }
            if (pos < s->prog_len && s->prog[pos] == '\n') pos++;
        }
        if (nrows == 0) {
            rows[0] = 0;
            nrows = 1;
        }
        pages = (nrows + CF_PAGE - 1) / CF_PAGE;
        if (page >= pages) page = pages - 1;
        start = page * CF_PAGE;
        palm_erase_screen();
        s->out_x = 2;
        s->out_y = 0;
        s->no_page = 1;
        out_str(s, name);
        out_str(s, "  ");
        out_int(s, page + 1);
        out_str(s, "/");
        out_int(s, pages);
        for (i = 0; i < CF_PAGE && start + i < nrows; i++) {
            int p = rows[start + i];
            int end = (start + i + 1 < nrows)
                          ? rows[start + i + 1]
                          : s->prog_len;
            while (end > p && (s->prog[end - 1] == '\n' ||
                               s->prog[end - 1] == '\r'))
                end--;
            s->out_x = 2;
            s->out_y = 16 + i * 11;
            if (end > p)
                palm_draw_chars(s->prog + p, end - p, 2,
                                16 + i * 11);
        }
        s->out_x = 2;
        s->out_y = 149;
        palm_draw_chars("[PREV]", 6, 8, 149);
        palm_draw_chars("[BACK]", 6, 64, 149);
        palm_draw_chars("[NEXT]", 6, 120, 149);
        s->no_page = 0;
        for (;;) {
            int type, x, y;
            palm_get_event(s->event, -1);
            type = event_type(s);
            if (type == 22) {
                s->abort = 1;
                return;
            }
            if (type == 1) {
                x = (short)(((unsigned char)s->event[4] << 8) |
                            (unsigned char)s->event[5]);
                y = (short)(((unsigned char)s->event[6] << 8) |
                            (unsigned char)s->event[7]);
                if (editable && y >= 16 && y < 146) {
                    int idx = page * CF_PAGE + (y - 16) / 11;
                    if (idx < nrows) {
                        cf_edit_line(s, ref, path, rows[idx]);
                        if (s->abort) return;
                        break;
                    }
                    continue;
                }
                if (y >= 144 && y < 160) {
                    if (x < 53) {
                        page = (page + pages - 1) % pages;
                        break;
                    }
                    if (x < 107) return;
                    page = (page + 1) % pages;
                    break;
                }
                continue;
            }
            if (type == 4) {
                int chr = ((unsigned char)s->event[8] << 8) |
                          (unsigned char)s->event[9];
                if ((chr & 255) == 0x0b || (chr & 255) == 0x1e) { /* up */
                    page = (page + pages - 1) % pages;
                    break;
                }
                if ((chr & 255) == 0x0c || (chr & 255) == 0x1f) { /* down */
                    page = (page + 1) % pages;
                    break;
                }
            }
            sys_handle_safe(s);
        }
    }
#endif
}

/* File detail menu: RUN / LIST / BACK.
 * Returns 1 = run, 0 = back to list, -1 = exit. */
static int cf_file_menu(State *s, const char *name)
{
#ifdef HOST_TEST
    (void)s;
    (void)name;
    return 1;
#else
    palm_erase_screen();
    s->out_x = 2;
    s->out_y = 0;
    s->no_page = 1;
    out_str(s, name);
    s->out_x = 20;
    s->out_y = 30;
    out_str(s, "[ RUN ]");
    s->out_x = 20;
    s->out_y = 60;
    out_str(s, "[ LIST ]");
    s->out_x = 20;
    s->out_y = 90;
    out_str(s, "[ EDIT ]");
    s->out_x = 20;
    s->out_y = 120;
    out_str(s, "[ BACK ]");
    s->no_page = 0;
    for (;;) {
        int type, y;
        palm_get_event(s->event, -1);
        type = event_type(s);
        if (type == 22) {
            s->abort = 1;
            return -1;
        }
        if (type == 1) {
            y = (short)(((unsigned char)s->event[6] << 8) |
                        (unsigned char)s->event[7]);
            if (y >= 26 && y < 48) return 1;
            if (y >= 56 && y < 78) return 2;
            if (y >= 86 && y < 108) return 3;
            if (y >= 116 && y < 138) return 0;
            continue;
        }
        sys_handle_safe(s);
    }
#endif
}

/* Load a program from the CF card.
 * 1. If a BASIC folder holds .TXT/.BAS files, list them and
 *    let the user tap one.
 * 2. Otherwise try BASIC.TXT in the root.
 * Returns 1 = loaded, 0 = nothing on CF, -1 = user exited.
 * Sets *from_list when the program came from the list. */

/* Load the first Memo Pad memo whose first line is BASIC
 * (or REM BASIC).  Returns 1 when loaded. */
static int load_memo_program(State *s)
{
#ifdef HOST_TEST
    (void)s;
    return 0;
#else
    void *db = palm_open_memo_db();
    int n, i, loaded = 0;
    if (!db) return 0;
    n = palm_num_records(db);
    for (i = 0; i < n && !loaded; i++) {
        void *h = palm_query_record(db, i);
        char *text;
        int size, pos, len;
        if (!h) continue;
        text = (char *)palm_handle_lock(h);
        if (!text) continue;
        size = palm_ptr_size(text);
        /* First line must be BASIC or REM BASIC. */
        pos = 0;
        while (pos < size && (text[pos] == ' ' ||
               text[pos] == '\t')) pos++;
        if (pos + 3 <= size &&
            (text[pos] == 'R' || text[pos] == 'r') &&
            (text[pos+1] == 'E' || text[pos+1] == 'e') &&
            (text[pos+2] == 'M' || text[pos+2] == 'm')) {
            pos += 3;
            while (pos < size && (text[pos] == ' ' ||
                   text[pos] == '\t')) pos++;
        }
        if (pos + 5 <= size &&
            (text[pos] == 'B' || text[pos] == 'b') &&
            (text[pos+1] == 'A' || text[pos+1] == 'a') &&
            (text[pos+2] == 'S' || text[pos+2] == 's') &&
            (text[pos+3] == 'I' || text[pos+3] == 'i') &&
            (text[pos+4] == 'C' || text[pos+4] == 'c') &&
            (pos + 5 >= size || text[pos+5] == '\n' ||
             text[pos+5] == '\r' || text[pos+5] == ' ' ||
             text[pos+5] == '\t' || text[pos+5] == 0)) {
            while (pos < size && text[pos] != '\n') pos++;
            if (pos < size) pos++;
            len = size - pos;
            while (len > 0 && text[pos + len - 1] == 0) len--;
            if (len >= PROG_SIZE) len = PROG_SIZE - 1;
            {
                int j;
                for (j = 0; j < len; j++)
                    s->prog[j] = text[pos + j];
            }
            s->prog[len] = 0;
            s->prog_len = len;
            loaded = 1;
        }
        palm_handle_unlock(h);
    }
    palm_close_db(db);
    return loaded;
#endif
}

static void show_no_memo(State *s)
{
#ifdef HOST_TEST
    (void)s;
#else
    palm_erase_screen();
    s->no_page = 1;
    s->out_x = 2;
    s->out_y = 60;
    out_str(s, "NO BASIC MEMO");
    s->out_x = 2;
    s->out_y = 80;
    out_str(s, "TAP: BACK");
    s->no_page = 0;
    wait_tap(s);
#endif
}

static int load_cf_program(State *s, int *from_list)
{
    unsigned short ref;
    char names[CF_MAX_FILES][13];
    int count, i, handle, loaded = 0;
    const char *paths[4];
    *from_list = 0;
    if (!cf_open_lib(&ref)) {
        /* No CF: memo and direct mode only. */
        for (;;) {
            int sel = cf_select_file(s, names, 0);
            if (sel == -2) {
                cf_direct_mode(s);
                if (s->abort) return -1;
                init_state(s);
                continue;
            }
            if (sel == -3) {
                if (load_memo_program(s)) {
                    *from_list = 1;
                    return 1;
                }
                if (s->abort) return -1;
                show_no_memo(s);
                if (s->abort) return -1;
                continue;
            }
            return -1;
        }
    }
    count = cf_list_files(ref, "A:\\BASIC\\", names, 0);
    if (count == 0)
        count = cf_list_files(ref, "\\BASIC\\", names, 0);
    if (count > 0) {
        int sel;
        /* Sort by name. */
        for (i = 0; i < count; i++) {
            int j;
            for (j = i + 1; j < count; j++) {
                if (cf_name_cmp(names[j], names[i]) < 0) {
                    char tmp[13];
                    int k;
                    for (k = 0; k < 13; k++) tmp[k] = names[i][k];
                    for (k = 0; k < 13; k++) names[i][k] = names[j][k];
                    for (k = 0; k < 13; k++) names[j][k] = tmp[k];
                }
            }
        }
        for (;;) {
            char path[32];
            const char *pre = "A:\\BASIC\\";
            int p = 0, j, menu;
            sel = cf_select_file(s, names, count);
            if (sel == -2) {
                cf_direct_mode(s);
                if (s->abort) {
                    cf_close_lib(ref);
                    return -1;
                }
                init_state(s);
                continue;
            }
            if (sel == -3) {
                if (load_memo_program(s)) {
                    *from_list = 1;
                    cf_close_lib(ref);
                    return 1;
                }
                if (s->abort) {
                    cf_close_lib(ref);
                    return -1;
                }
                show_no_memo(s);
                if (s->abort) {
                    cf_close_lib(ref);
                    return -1;
                }
                continue;
            }
            if (sel < 0) {
                cf_close_lib(ref);
                return -1;
            }
            while (pre[p]) {
                path[p] = pre[p];
                p++;
            }
            for (j = 0; names[sel][j] && p < 30; j++)
                path[p++] = names[sel][j];
            path[p] = 0;
            handle = palm_ffs_open(ref, path, 0, 0);
            if (handle < 0) {
                path[0] = '\\';
                for (j = 0; path[j + 2]; j++) path[j + 1] = path[j + 2];
                path[j + 1] = 0;
                handle = palm_ffs_open(ref, path, 0, 0);
            }
            if (handle < 0) continue;
            loaded = cf_read_handle(s, ref, handle);
            if (!loaded) continue;
            for (;;) {
                menu = cf_file_menu(s, names[sel]);
                if (menu == 2 || menu == 3) {
                    cf_show_source(s, names[sel], ref, path,
                                   menu == 3);
                    if (s->abort) {
                        cf_close_lib(ref);
                        return -1;
                    }
                    continue;
                }
                break;
            }
            if (menu < 0) {
                cf_close_lib(ref);
                return -1;
            }
            if (menu == 0) continue; /* back to file list */
            *from_list = 1;
            cf_close_lib(ref);
            return 1;
        }
    }
    paths[0] = "A:\\BASIC.TXT";
    paths[1] = "\\BASIC.TXT";
    paths[2] = "BASIC.TXT";
    paths[3] = "A:BASIC.TXT";
    handle = -1;
    for (i = 0; i < 4 && handle < 0; i++)
        handle = palm_ffs_open(ref, paths[i], 0, 0); /* O_RDONLY */
    if (handle >= 0) loaded = cf_read_handle(s, ref, handle);
    cf_close_lib(ref);
    return loaded ? 1 : 0;
}

static void print_line(State *s, const char *text)
{
    out_str(s, text);
    out_newline(s);
}

static void show_no_program(State *s)
{
    print_line(s, "CF BASIC");
    out_newline(s);
    print_line(s, "No program found on CF.");
    out_newline(s);
    print_line(s, "Put .TXT files in the");
    print_line(s, "BASIC folder on the CF");
    print_line(s, "card, or BASIC.TXT in");
    print_line(s, "the root folder.");
    out_newline(s);
    print_line(s, "HOME: EXIT");
}

static void show_result(State *s, int from_list)
{
    short r[4];
    if (s->abort) return;
    if (s->graphics_used) {
        /* Keep the picture; report in a strip at the bottom. */
        r[0] = 0;
        r[1] = 148;
        r[2] = 160;
        r[3] = 12;
        palm_erase_rect(r, 0);
        s->no_page = 1;
        s->out_x = 2;
        s->out_y = 149;
    } else {
        out_newline(s);
    }
    if (s->error_msg) {
        out_str(s, "ERROR");
        if (s->error_line > 0) {
            out_str(s, " IN ");
            out_int(s, s->error_line);
        }
        out_str(s, ": ");
        out_str(s, s->error_msg);
    } else {
        out_str(s, "DONE");
    }
    if (!s->graphics_used) {
        out_newline(s);
        out_str(s, from_list ? "TAP: FILES  HOME: EXIT"
                             : "HOME: EXIT");
    } else if (from_list) {
        out_str(s, "  TAP:FILES");
    }
    s->no_page = 0;
}

/* Wait for a tap (return 1) or app stop (return 0). */
static int wait_tap_or_exit(State *s)
{
#ifdef HOST_TEST
    (void)s;
    return 0;
#else
    while (!s->abort) {
        palm_get_event(s->event, -1);
        if (event_type(s) == 22) {
            s->abort = 1;
            return 0;
        }
        if (event_type(s) == 1) return 1; /* penDown */
        sys_handle_safe(s);
    }
    return 0;
#endif
}

int basic_main(void)
{
    State *s = (State *)palm_mem_ptr_new((int)sizeof(State));
    if (!s) {
        palm_erase_screen();
        palm_draw_chars("OUT OF MEMORY", 13, 2, 0);
        return 0;
    }
    init_state(s);
#ifndef HOST_TEST
    {
        /* Mute system click sounds while we run. */
        unsigned short vols[3] = {0, 0, 0};
        palm_snd_get_volume(&vols[0], &vols[1], &vols[2]);
        s->saved_vols[0] = vols[0];
        s->saved_vols[1] = vols[1];
        s->saved_vols[2] = vols[2];
        vols[1] = 0;
        palm_snd_set_volume(&vols[0], &vols[1], &vols[2]);
    }
    {
        /* A form must exist or the silk keyboard button
         * crashes the Japanese input system. */
        s->form = palm_frm_init_form(1000);
        if (s->form) {
            s->fld_idx = palm_frm_get_object_index(s->form, 1001);
            s->fld = palm_frm_get_object_ptr(s->form, s->fld_idx);
            palm_frm_set_active(s->form);
            palm_frm_draw(s->form);
            palm_win_set_draw(palm_win_get_display());
        }
    }
#endif
#ifdef EARLY_EXIT
    palm_erase_screen();
    palm_draw_chars("CF BASIC START OK", 17, 2, 0);
    if (s->rnd_seed == 999999u) {
        int fl = 0;
        if (load_cf_program(s, &fl) > 0) run_basic(s);
    }
    wait_exit(s);
    palm_mem_ptr_free(s);
    return 0;
#endif
    for (;;) {
        int from_list = 0;
        int cf;
        s->abort = 0;
        s->done = 0;
        s->error_msg = 0;
        s->graphics_used = 0;
        palm_erase_screen();
        cf = load_cf_program(s, &from_list);
        if (cf < 0) break; /* user pressed Home in the list */
        if (cf > 0) {
            run_basic(s);
            show_result(s, from_list);
            if (from_list && !s->abort) {
                if (wait_tap_or_exit(s)) {
                    init_state(s);
                    continue;
                }
            }
        } else {
            /* No CF card or no program: direct mode only. */
            cf_direct_mode(s);
        }
        break;
    }
    wait_exit(s);
#ifndef HOST_TEST
    {
        unsigned short vols[3];
        vols[0] = (unsigned short)s->saved_vols[0];
        vols[1] = (unsigned short)s->saved_vols[1];
        vols[2] = (unsigned short)s->saved_vols[2];
        palm_snd_set_volume(&vols[0], &vols[1], &vols[2]);
    }
#endif
    palm_mem_ptr_free(s);
    return 0;
}

#ifdef HOST_TEST
/* ---------- host test mocks ---------- */

void palm_erase_screen(void) { printf("[CLS]\n"); }
void *palm_mem_ptr_new(int size) { (void)size; return 0; }
void *palm_frm_init_form(int id) { (void)id; return 0; }
void palm_frm_set_active(void *form) { (void)form; }
void palm_frm_draw(void *form) { (void)form; }
void *palm_win_get_display(void) { return 0; }
void palm_win_set_draw(void *win) { (void)win; }
int palm_frm_get_object_index(void *form, int id)
{ (void)form; (void)id; return 0; }
void *palm_frm_get_object_ptr(void *form, int index)
{ (void)form; (void)index; return 0; }
void palm_frm_set_focus(void *form, int index)
{ (void)form; (void)index; }
void palm_frm_show_object(void *form, int index)
{ (void)form; (void)index; }
void palm_frm_hide_object(void *form, int index)
{ (void)form; (void)index; }
int palm_frm_handle_event(void *form, void *event)
{ (void)form; (void)event; return 0; }
char *palm_fld_get_text_ptr(void *fld) { (void)fld; return 0; }
void palm_fld_set_text_handle(void *fld, void *handle)
{ (void)fld; (void)handle; }
void palm_fld_draw(void *fld) { (void)fld; }
void *palm_mem_handle_new(int size) { (void)size; return 0; }
int palm_mem_handle_free(void *h) { (void)h; return 0; }
int palm_snd_do_cmd(void *cmd) { (void)cmd; return 0; }
void palm_snd_get_volume(void *a, void *b, void *c)
{ (void)a; (void)b; (void)c; }
void palm_snd_set_volume(void *a, void *b, void *c)
{ (void)a; (void)b; (void)c; }
int palm_mem_ptr_free(void *p) { (void)p; return 0; }
void palm_draw_chars(const char *s, int len, int x, int y)
{
    (void)x;
    (void)y;
    fwrite(s, 1, (size_t)len, stdout);
}
int palm_chars_width(const char *s, int len)
{
    (void)s;
    return len * 5;
}
void palm_draw_line(int x1, int y1, int x2, int y2)
{
    printf("[LINE %d,%d-%d,%d]\n", x1, y1, x2, y2);
}
void palm_erase_line(int x1, int y1, int x2, int y2)
{
    printf("[ERASE LINE %d,%d-%d,%d]\n", x1, y1, x2, y2);
}
void palm_gray_line(int x1, int y1, int x2, int y2)
{
    printf("[GRAY LINE %d,%d-%d,%d]\n", x1, y1, x2, y2);
}
void palm_invert_line(int x1, int y1, int x2, int y2)
{
    printf("[INVERT LINE %d,%d-%d,%d]\n", x1, y1, x2, y2);
}
void palm_draw_rect(short *r, int corner)
{
    (void)corner;
    printf("[RECT %d,%d %dx%d]\n", r[0], r[1], r[2], r[3]);
}
void palm_erase_rect(short *r, int corner)
{
    (void)corner;
    printf("[ERASE RECT %d,%d %dx%d]\n", r[0], r[1], r[2], r[3]);
}
void palm_invert_rect(short *r, int corner)
{
    (void)corner;
    printf("[INVERT RECT %d,%d %dx%d]\n", r[0], r[1], r[2], r[3]);
}
void palm_draw_frame(short *r, int frame_type)
{
    (void)frame_type;
    printf("[FRAME %d,%d %dx%d]\n", r[0], r[1], r[2], r[3]);
}
void palm_erase_frame(short *r, int frame_type)
{
    (void)frame_type;
    printf("[ERASE FRAME %d,%d %dx%d]\n", r[0], r[1], r[2], r[3]);
}
void palm_gray_frame(short *r, int frame_type)
{
    (void)frame_type;
    printf("[GRAY FRAME %d,%d %dx%d]\n", r[0], r[1], r[2], r[3]);
}
void palm_invert_frame(short *r, int frame_type)
{
    (void)frame_type;
    printf("[INVERT FRAME %d,%d %dx%d]\n", r[0], r[1], r[2], r[3]);
}
void palm_get_event(char *event, int timeout)
{
    (void)timeout;
    event[0] = 0;
    event[1] = 22;
}
int palm_sys_handle_event(char *event)
{
    (void)event;
    return 0;
}
void *palm_open_memo_db(void) { return 0; }
int palm_num_records(void *db)
{
    (void)db;
    return 0;
}
void *palm_query_record(void *db, int index)
{
    (void)db;
    (void)index;
    return 0;
}
void *palm_handle_lock(void *h)
{
    (void)h;
    return 0;
}
int palm_handle_unlock(void *h)
{
    (void)h;
    return 0;
}
int palm_ptr_size(void *p)
{
    (void)p;
    return 0;
}
int palm_close_db(void *db)
{
    (void)db;
    return 0;
}
int palm_sys_lib_find(const char *name, unsigned short *ref)
{
    (void)name;
    (void)ref;
    return 1;
}
int palm_sys_lib_load(int type, int creator, unsigned short *ref)
{
    (void)type;
    (void)creator;
    (void)ref;
    return 1;
}
int palm_sys_lib_remove(int ref) { (void)ref; return 0; }
int palm_ffs_lib_open(int ref) { (void)ref; return 1; }
int palm_ffs_lib_close(int ref) { (void)ref; return 0; }
int palm_ffs_open(int ref, const char *path, int flags, int mode)
{
    (void)ref;
    (void)path;
    (void)flags;
    (void)mode;
    return -1;
}
int palm_ffs_read(int ref, int handle, char *buf, int num)
{
    (void)ref;
    (void)handle;
    (void)buf;
    (void)num;
    return -1;
}
int palm_ffs_close(int ref, int handle)
{
    (void)ref;
    (void)handle;
    return 0;
}
int palm_ffs_write(int ref, int handle, char *buf, int num)
{
    (void)ref;
    (void)handle;
    (void)buf;
    (void)num;
    return -1;
}

int palm_ffs_find_first(int ref, const char *path, int attrib,
                        char *blk)
{
    (void)ref;
    (void)path;
    (void)attrib;
    (void)blk;
    return -1;
}
int palm_ffs_find_next(int ref, char *blk)
{
    (void)ref;
    (void)blk;
    return -1;
}
int palm_ffs_find_done(int ref, char *blk)
{
    (void)ref;
    (void)blk;
    return 0;
}

int main(void)
{
    static State s;
    size_t n;
    init_state(&s);
    n = fread(s.prog, 1, PROG_SIZE - 1, stdin);
    s.prog[n] = 0;
    s.prog_len = (int)n;
    run_basic(&s);
    printf("\n");
    show_result(&s, 0);
    printf("\n");
    return s.error_msg ? 1 : 0;
}
#endif
