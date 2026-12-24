#include "bridge.h"
#include <string.h>

/* Storing a program can take the interface several seconds, during which it may
 * refuse data. Reconnecting resets it, so wait well beyond that. */
#define LOST_MS   15000UL
#define RETRY_MS  2000UL
#define BAD_TAGS  200      /* unplugged inputs read as endless invalid tags */

static uint8_t q_used(bridge *b) { return (uint8_t)(b->q_head - b->q_tail); }

static void emit(bridge *b, uint8_t cable, uint8_t cin, const uint8_t *d, uint8_t n)
{
    uint8_t *e = b->q[b->q_head++ % EVQ];     /* caller guarantees space */
    e[0] = (uint8_t)(cable << 4 | cin);
    for (uint8_t i = 0; i < 3; i++) e[i + 1] = i < n ? d[i] : 0;
}

static uint8_t msg_len(uint8_t s)
{
    if (s < 0xF0) return (s & 0xE0) == 0xC0 ? 2 : 3;
    return s == 0xF2 ? 3 : (s == 0xF1 || s == 0xF3) ? 2 : 1;
}

/* Raw MIDI byte from the interface -> USB-MIDI events (at most 2 per byte). */
static void midi_in(bridge *b, uint8_t cable, uint8_t v)
{
    midi_parser *p = &b->p[cable];

    if (v >= 0xF8) { emit(b, cable, 0xF, &v, 1); return; }   /* real time: anywhere */

    if (p->sysex) {
        uint8_t end = v & 0x80;                 /* F7, or a status cutting it short */
        p->buf[p->n++] = end ? 0xF7 : v;
        if (end)            { emit(b, cable, 4 + p->n, p->buf, p->n); p->n = p->sysex = 0; }
        else if (p->n == 3) { emit(b, cable, 4, p->buf, 3); p->n = 0; }
        if (!end || v == 0xF7) return;
    }
    if (v == 0xF7) return;
    if (v & 0x80) {
        p->status = 0; p->n = 0;
        if (v == 0xF0)      { p->sysex = 1; p->buf[0] = v; p->n = 1; }
        else if (v == 0xF6) emit(b, cable, 5, &v, 1);
        else if (v != 0xF4 && v != 0xF5) p->status = v;
        return;
    }
    if (!p->status) return;                     /* stray data */
    p->buf[0] = p->status;
    p->buf[1 + p->n++] = v;
    if (p->n + 1 == msg_len(p->status)) {
        uint8_t len = p->n + 1;
        emit(b, cable, p->status < 0xF0 ? p->status >> 4 : len, p->buf, len);
        p->n = 0;                               /* keep status: running status */
        if (p->status >= 0xF0) p->status = 0;
    }
}

/* Fetch the next USB event into b->tx. */
static void midi_out(bridge *b)
{
    static const uint8_t len[16] = { 0,0,2,3, 3,1,2,3, 3,3,3,3, 2,2,3,1 };
    uint8_t ev[4], cable;
    if (!b->usb_read(ev)) return;
    cable = ev[0] >> 4;
    if (cable >= N_OUT || !b->online) return;   /* discard */
    b->tx_port = cable == 9 ? MQ_PORT_BROADCAST : cable;
    memcpy(b->tx, ev + 1, 3);
    b->tx_n = len[ev[0] & 15]; b->tx_i = 0;
    b->t_ready = b->now_ms();
}

static void flush_usb(bridge *b)
{
    while (q_used(b)) {
        if (b->usb_write(b->q[b->q_tail % EVQ]) == 0) return;
        b->q_tail++;                            /* sent, or no host: drop */
    }
}

static void go_offline(bridge *b)
{
    b->online = 0; b->tx_n = b->tx_i = 0;
    memset(b->p, 0, sizeof b->p);
    b->t_retry = b->now_ms();
}

static void try_open(bridge *b)
{
    b->online = (uint8_t)mq8_open(b->m);
    b->t_retry = b->now_ms();
}

void bridge_init(bridge *b)
{
    b->q_head = b->q_tail = 0;
    go_offline(b);
    try_open(b);
}

void bridge_poll(bridge *b)
{
    flush_usb(b);
    if (!b->online) {
        midi_out(b);
        if (b->now_ms() - b->t_retry >= RETRY_MS) try_open(b);
        return;
    }
    if (q_used(b) <= EVQ - 2 && mq8_rx_ready(b->m)) {
        int r = mq8_read(b->m);
        if (r >= 0 && (r >> 8) < N_IN) {
            if ((r >> 8) == MQ_PORT_SYNC && b->on_sync) b->on_sync((uint8_t)r);
            midi_in(b, (uint8_t)(r >> 8), (uint8_t)r);
        }
        if (b->m->bad_tags >= BAD_TAGS) { go_offline(b); return; }
    }
    if (b->tx_i >= b->tx_n) midi_out(b);
    if (b->tx_i < b->tx_n) {
        if (mq8_tx_ready(b->m) && mq8_write(b->m, b->tx_port, b->tx[b->tx_i])) {
            b->tx_i++;
            b->t_ready = b->now_ms();
        } else if (b->now_ms() - b->t_ready >= LOST_MS) go_offline(b);
    }
}

int bridge_ram_test(bridge *b)
{
    static const uint8_t msg[] = { 0xF0, 0x00, 0x00, 0x37, 0x02, 0x14, 0x00, 0xF7 };
    if (!b->online || b->tx_i < b->tx_n) return 0;
    for (uint8_t i = 0; i < sizeof msg; i++)
        if (!mq8_write(b->m, MQ_PORT_CONTROL, msg[i])) return 0;
    return 1;
}
