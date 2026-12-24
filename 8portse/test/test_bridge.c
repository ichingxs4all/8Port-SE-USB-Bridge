/* Bridge against a simulated 8Port/SE and USB host.
 * cc -I.. test_bridge.c ../bridge.c ../mq8pse.c -o t && ./t */
#include "bridge.h"
#include "usbdesc.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#undef assert
#define assert(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define MAX 400000
/* --- simulated interface --- */
static uint8_t D, C; static int present, resets, port_sel = -1; static uint32_t ms, busy_until;
static uint16_t rxq[MAX]; static int rh, rt_, rtag; static int gap;      /* port<<8|byte */
static uint16_t wire[MAX]; static int wn; static uint8_t echo_ram;
static void dev_send(int p, int b) { rxq[rh++] = (uint16_t)(p << 8 | b); assert(rh < MAX); }
static void out(void *x, int r, uint8_t v)
{
    (void)x; if (r == 0) { D = v; return; }
    uint8_t old = C; C = v; if (!present) return;
    if ((old & 4) && !(v & 4)) { resets++; port_sel = -1; rtag = -1; rt_ = rh; }
    if (!(v & 4)) return;
    if ((v & 1) && !(old & 1)) {
        if (!(v & 8)) port_sel = D;
        else if (port_sel >= 0) { assert(wn < MAX); wire[wn++] = (uint16_t)(port_sel << 8 | D); gap = rand() % 4;
            static const uint8_t ram[8] = {0xF0,0,0,0x37,2,0x14,0,0xF7};
            if (echo_ram && wn >= 8) { int i; for (i = 0; i < 8 && wire[wn-8+i] == (8 << 8 | ram[i]); i++) ;
                static const uint8_t rep[] = {0xF0,0,0,0x37,2,0x1F,0,0x14,7,0xF,0xF7};
                if (i == 8) for (i = 0; i < 11; i++) dev_send(8, rep[i]); } }
    }
    if ((old & 2) && !(v & 2) && rt_ < rh) { if (rtag != rxq[rt_] >> 8) rtag = rxq[rt_] >> 8; else rt_++; }
}
static uint8_t in(void *x, int r)
{
    (void)x; (void)r;
    if (!present) return 0x28;                           /* pull-ups */
    if (!(C & 4)) return (D & 1) || (C & 2) ? 0 : 0x80;
    if ((C & 2) && rt_ < rh) {
        int tag = rtag != rxq[rt_] >> 8, b = tag ? rxq[rt_] >> 8 : rxq[rt_] & 255;
        static const int hi[4] = {1,2,3,4}, lo[4] = {7,0,6,5};
        return (uint8_t)((tag ? 0 : 0x80) | (b >> hi[D & 3] & 1) << 5 | (b >> lo[D & 3] & 1) << 3);
    }
    uint8_t s = rt_ < rh ? 0x08 : 0x80;
    if (gap) gap--; else if (ms >= busy_until) s |= 0x20;
    return s;
}
static void delay_(void *x, uint16_t n) { (void)x; (void)n; }
static void sleep_(void *x, int n) { (void)x; ms += (uint32_t)n; }
/* --- simulated host --- */
static uint8_t hq[MAX][4]; static int hh, ht; static uint8_t got[MAX][4]; static int gn, stall;
static int ur(uint8_t e[4]) { if (ht == hh) return 0; memcpy(e, hq[ht++], 4); return 1; }
static int uw(const uint8_t e[4]) { if (stall) return 0; assert(gn < MAX); memcpy(got[gn++], e, 4); return 1; }
static uint32_t now(void) { return ms; }
static uint8_t syn[64]; static int sn; static void onsync(uint8_t v) { if (sn < 64) syn[sn++] = v; }
static mq8 m; static bridge b;
static void run(int n) { while (n--) bridge_poll(&b); }
static void drain(void) { int g = 0; while ((ht < hh || b.tx_i < b.tx_n || rt_ < rh || b.q_head != b.q_tail) && g++ < 9000000) bridge_poll(&b); run(50); assert(g < 9000000); }
static const int L[16] = {0,0,2,3,3,1,2,3,3,3,3,3,2,2,3,1};
static uint16_t exp_[MAX]; static int en;
static void host(int cab, int cin, int a, int x, int y)
{
    uint8_t e[4] = {(uint8_t)(cab << 4 | cin), (uint8_t)a, (uint8_t)x, (uint8_t)y}; memcpy(hq[hh++], e, 4);
    int p = cab == 9 ? 255 : cab; if (cab < 10) for (int i = 0; i < L[cin]; i++) exp_[en++] = (uint16_t)(p << 8 | e[1 + i]);
}
static int blen; static uint8_t desc[1024]; static void dput(const uint8_t *d, uint8_t n) { memcpy(desc + blen, d, n); blen += n; }

int main(void)
{
    srand(7);
    m.out = out; m.in = in; m.delay = delay_; m.sleep_ms = sleep_;
    b.m = &m; b.usb_read = ur; b.usb_write = uw; b.now_ms = now; b.on_sync = onsync;

    /* absent, then plugged in */
    present = 0; bridge_init(&b); assert(!b.online); host(0, 9, 0x90, 60, 100); run(100); assert(ht == hh); en = 0;
    present = 1; ms += 2100; run(5); assert(b.online); assert(wn == 7); printf("connects when plugged in\n");

    /* host -> wire on all 10 cables, invalid cables ignored */
    wn = 0;
    for (int i = 0; i < 20000; i++) {
        int cin = 2 + rand() % 14, cab = rand() % 11;
        host(cab, cin, rand() & 255, rand() & 127, rand() & 127);
    }
    drain(); assert(wn == en && !memcmp(wire, exp_, (size_t)en * 2)); printf("host to interface: %d bytes correct, broadcast on FF\n", wn);

    /* interface -> host: random messages, running status, real time mixed in, host stalling, plus traffic the other way */
    static uint8_t want[9][MAX/4], rtw[9][MAX/8], have[9][MAX/4], rth[9][MAX/8]; int wl[9] = {0}, rl[9] = {0}, hl[9] = {0}, gl[9] = {0}, rs[9] = {0};
    struct { uint8_t d[64]; int n, i; } cur[9]; memset(cur, 0, sizeof cur);
    wn = en = 0; gn = 0; int sent = 0;
    while (sent < 60000) {
        int p = rand() % 9;
        if (cur[p].i == cur[p].n) {
            uint8_t *d = cur[p].d; int n = 0, k = rand() % 12, drop = 0;
            if (k < 8) { int s = 0x80 + (rand() % 7) * 16 + rand() % 2; int len = (s & 0xE0) == 0xC0 ? 2 : 3; d[n++] = (uint8_t)s; while (n < len) d[n++] = rand() & 127; drop = rs[p] == s && rand() % 2; rs[p] = s; }
            else { rs[p] = 0;
              if (k == 8) { d[n++] = 0xF1; d[n++] = rand() & 127; } else if (k == 9) { d[n++] = 0xF2; d[n++] = 1; d[n++] = 2; } else if (k == 10) d[n++] = 0xF6;
              else { d[n++] = 0xF0; for (int j = rand() % 40; j--;) d[n++] = rand() & 127; d[n++] = 0xF7; } }
            memcpy(want[p] + wl[p], d, (size_t)n); wl[p] += n; cur[p].n = n; cur[p].i = drop;
        }
        for (int j = 1 + rand() % 3; j-- && cur[p].i < cur[p].n; sent++) {
            if (rand() % 10 == 0) { rtw[p][rl[p]++] = 0xF8 + rand() % 8; dev_send(p, rtw[p][rl[p]-1]); }
            dev_send(p, cur[p].d[cur[p].i++]);
        }
        if (rand() % 4 == 0) host(rand() % 10, 9, 0x90, rand() & 127, rand() & 127);
    }
    for (int p = 0; p < 9; p++) while (cur[p].i < cur[p].n) dev_send(p, cur[p].d[cur[p].i++]);
    while (rt_ < rh) { stall = rand() % 3 == 0; run(rand() % 400); } stall = 0; drain();
    for (int i = 0; i < gn; i++) { int p = got[i][0] >> 4, c = got[i][0] & 15; assert(p < 9 && c >= 2);
        if (c == 15) rth[p][gl[p]++] = got[i][1]; else { if (c > 7 || c == 2 || c == 3) assert(c < 8 ? got[i][1] >= 0xF1 : got[i][1] >> 4 == c); memcpy(have[p] + hl[p], got[i] + 1, (size_t)L[c]); hl[p] += L[c]; } }
    for (int p = 0; p < 9; p++) { assert(hl[p] == wl[p] && !memcmp(have[p], want[p], (size_t)wl[p])); assert(gl[p] == rl[p] && !memcmp(rth[p], rtw[p], (size_t)rl[p])); }
    assert(wn == en && !memcmp(wire, exp_, (size_t)en * 2)); printf("interface to host: %d bytes on 9 ports correct, with %d bytes going out at the same time\n", rh, wn);

    /* long command must not cause a reset; a dead unit must */
    int r0 = resets; wn = en = 0; busy_until = ms + 10000; host(8, 9, 0x90, 1, 2);
    for (int i = 0; i < 9900; i++) { ms++; run(1); } assert(resets == r0 && b.online); ms += 200; drain(); assert(wn == 3 && resets == r0);
    host(0, 9, 0x90, 1, 2); busy_until = ms + 100000; for (int i = 0; i < 15100 && b.online; i++) { ms++; run(1); } assert(!b.online); busy_until = 0; ms += 2100; run(5); assert(b.online);
    present = 0; run(1000); assert(!b.online); present = 1; ms += 2100; run(5); assert(b.online); printf("10 s busy: no reset. 15 s stuck or unplugged: reconnects\n");

    /* RAM test */
    echo_ram = 1; sn = 0; assert(bridge_ram_test(&b)); drain(); static const uint8_t rep[] = {0xF0,0,0,0x37,2,0x1F,0,0x14,7,0xF,0xF7}; assert(sn == 11 && !memcmp(syn, rep, 11)); printf("RAM test reply seen\n");

    /* descriptors */
    usb_midi_desc(dput, 2, 4, 5); int o = 0, ms_at = -1, nin = 0, nout = 0, neps = 0; uint8_t ids[256] = {0};
    while (o < blen) { uint8_t *d = desc + o; assert(d[0] >= 2 && o + d[0] <= blen);
        if (d[1] == 0x24 && d[2] == 1 && d[0] == 7) { ms_at = o; assert(o + (d[5] | d[6] << 8) == blen); }
        if (ms_at >= 0 && d[1] == 0x24 && o > ms_at) { assert(!ids[d[4]] && d[4]); ids[d[4]] = d[3] | d[2] << 4; char nb[20]; assert(usb_midi_name(d[d[0]-1], nb));
            if (d[2] == 2) { assert(d[0] == 6); nin++; } else { assert(d[0] == 9 && ids[d[6]] == (0x20 | (3 - d[3]))); nout++; } }
        if (d[1] == 5) { neps++; assert(d[2] == (neps == 1 ? 4 : 0x85) && d[4] == 64); }
        if (d[1] == 0x25) { assert(d[0] == 4 + d[3]); for (int i = 0; i < d[3]; i++) assert(ids[d[4+i]] == (neps == 1 ? 0x21 : 0x31)); }
        o += d[0]; }
    assert(nin == 19 && nout == 19 && neps == 2); printf("USB descriptors valid (%d bytes): ", blen);
    char nb[20]; for (int i = 0; i < 10; i++) printf("%s, ", usb_midi_name((uint8_t)(STR_OUT + i), nb)); for (int i = 0; i < 9; i++) printf("%s%s", usb_midi_name((uint8_t)(STR_IN + i), nb), i < 8 ? ", " : "\nALL PASSED\n");
}
