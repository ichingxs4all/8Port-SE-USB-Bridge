#include "mq8pse.h"

/* Control register bits (as written; STROBE/AUTOFD/SELECTIN invert at the pin) */
#define C_STROBE 0x01   /* pin 1  : TX latch                                  */
#define C_AUTOFD 0x02   /* pin 14 : RX nibble-read handshake                  */
#define C_INIT   0x04   /* pin 16 : 0 = hold interface in reset               */
#define C_SELIN  0x08   /* pin 17 : 1 = byte is data, 0 = byte is port number */
#define C_IRQEN  0x10
/* Status register bits */
#define S_NORXD  0x80   /* 0 = a received byte is waiting                     */
#define S_TXRDY  0x20   /* 1 = interface can take a byte                      */
#define S_RXRDY  0x08   /* 1 = receive data ready                             */

#define TX_POLLS 4000

static void   o(mq8 *m, int r, uint8_t v) { m->out(m->ctx, r, v); }
static uint8_t st(mq8 *m)                 { return m->in(m->ctx, MQ_STATUS); }
static void   lock(mq8 *m, int on)        { if (m->lock) m->lock(m->ctx, on); }
static void   t(mq8 *m, int w)
{
    if (m->delay) m->delay(m->ctx, m->units[w]); else m->settle(m->ctx, w);
}

int mq8_tx_ready(mq8 *m) { return !!(st(m) & S_TXRDY); }
int mq8_rx_ready(mq8 *m) { return (st(m) & (S_NORXD | S_RXRDY)) == S_RXRDY; }

static int wait_tx(mq8 *m)
{
    for (int i = 0; i < TX_POLLS; i++) if (mq8_tx_ready(m)) return 1;
    return 0;
}

/* Put v on the data lines. The original always writes v|0xAA first, so the
 * lines change in two steps (presumably to limit crosstalk). */
static void put(mq8 *m, uint8_t v) { o(m, MQ_DATA, v | 0xAA); o(m, MQ_DATA, v); }
static void idle(mq8 *m, uint8_t v)
{
    o(m, MQ_DATA, v | 0xAA); o(m, MQ_DATA, 0xFF); t(m, MQ_T_WORST);
}

/* Each half runs with interrupts disabled, as in the original. */
int mq8_write(mq8 *m, uint8_t port, uint8_t byte)
{
    if (port != m->tx_port) {
        uint8_t c = m->ctl & (uint8_t)~C_SELIN;
        if (!wait_tx(m)) return 0;
        lock(m, 1);
        o(m, MQ_CONTROL, c);
        put(m, port);                      t(m, MQ_T_WORST);
        o(m, MQ_CONTROL, c | C_STROBE);    t(m, MQ_T_CTL_ON);
        m->tx_port = port;
        o(m, MQ_CONTROL, m->ctl);
        idle(m, port);
        lock(m, 0);
    }
    if (!wait_tx(m)) return 0;
    lock(m, 1);
    put(m, byte);                              t(m, MQ_T_DATA_HI);
    o(m, MQ_CONTROL, m->ctl | C_STROBE);       t(m, MQ_T_CTL_ON);
    o(m, MQ_CONTROL, m->ctl);
    idle(m, byte);
    lock(m, 0);
    return 1;
}

/* D1:D0 select which two bits appear on status bits 5 and 3. */
int mq8_read(mq8 *m)
{
    uint8_t s0, s1, s2, s3, v;
    lock(m, 1);
    if (!mq8_rx_ready(m)) { lock(m, 0); return -1; }

    o(m, MQ_CONTROL, m->ctl | C_AUTOFD); t(m, MQ_T_CTL_ON);  s0 = st(m); /* D=FF */
    o(m, MQ_DATA, 0xFD);                 t(m, MQ_T_DATA_LO); s1 = st(m);
    o(m, MQ_DATA, 0xFC);                 t(m, MQ_T_DATA_LO); s2 = st(m);
    o(m, MQ_DATA, 0xFE);                 t(m, MQ_T_DATA_HI); s3 = st(m);
    o(m, MQ_CONTROL, m->ctl);
    o(m, MQ_DATA, 0xFF);                 t(m, MQ_T_CTL_OFF);
    lock(m, 0);

#define B(s, bit, to) ((((s) >> (bit)) & 1) << (to))
    v = (uint8_t)(B(s0,3,5) | B(s0,5,4) | B(s1,3,0) | B(s1,5,2) |
                  B(s2,3,7) | B(s2,5,1) | B(s3,3,6) | B(s3,5,3));
#undef B
    if (!(s0 & 0x80)) {                  /* not MIDI data: a source-port tag */
        if (v <= 8) { m->rx_port = v; m->bad_tags = 0; }
        else if (m->bad_tags < 255) m->bad_tags++;
        return -1;
    }
    m->bad_tags = 0;
    return (m->rx_port << 8) | v;
}

void mq8_irq(mq8 *m, int en)
{
    lock(m, 1);
    m->ctl = en ? (m->ctl | C_IRQEN) : (m->ctl & (uint8_t)~C_IRQEN);
    o(m, MQ_CONTROL, m->ctl);
    lock(m, 0);
}

static void strobe_pulse(mq8 *m)
{
    o(m, MQ_CONTROL, m->ctl | C_STROBE); t(m, MQ_T_PROBE_CTL);
    o(m, MQ_CONTROL, m->ctl);            t(m, MQ_T_PROBE_CTL);
}

/* With the interface held in reset, status bits 7 and 3 follow D0 and AUTOFD. */
static int detect(mq8 *m)
{
    int ok = 0;
    o(m, MQ_DATA, 1); t(m, MQ_T_PROBE_DATA);
    if ((st(m) & 0x88) == 0x00) {
        o(m, MQ_DATA, 0); t(m, MQ_T_PROBE_DATA);
        if ((st(m) & 0x88) == 0x80) {
            o(m, MQ_CONTROL, m->ctl | C_AUTOFD); t(m, MQ_T_PROBE_CTL);
            ok = !(st(m) & 0x80);
        }
    }
    o(m, MQ_DATA, 0);         t(m, MQ_T_PROBE_DATA);
    o(m, MQ_CONTROL, m->ctl); t(m, MQ_T_PROBE_CTL);
    return ok;
}

/* Settle-time measurement. In reset, status bit 7 = NOT (D0 OR AUTOFD), so we can
 * change either line and search for the shortest delay that reads back right. */
static int sample(mq8 *m, int w, uint16_t n)          /* 1 = read back too early */
{
    int isctl = (w == MQ_T_CTL_ON || w == MQ_T_CTL_OFF);
    int high  = (w == MQ_T_DATA_HI || w == MQ_T_CTL_ON);
    int reg   = isctl ? MQ_CONTROL : MQ_DATA;
    uint8_t on  = isctl ? (m->ctl | C_AUTOFD) : 0xFF;
    uint8_t off = isctl ? (m->ctl & (uint8_t)~C_AUTOFD) : 0xFE;
    uint8_t s;
    o(m, reg, high ? off : on);
    m->delay(m->ctx, m->units[isctl ? MQ_T_PROBE_CTL : MQ_T_PROBE_DATA]);
    lock(m, 1);
    o(m, reg, high ? on : off);
    m->delay(m->ctx, n);
    s = st(m);
    lock(m, 0);
    return high ? !!(s & 0x80) : !(s & 0x80);
}

static void measure(mq8 *m, int w)
{
    uint16_t lo = 1, hi = 0x400, n = 0x80;
    if (w == MQ_T_CTL_ON || w == MQ_T_CTL_OFF) {
        o(m, MQ_DATA, 0xFE); m->delay(m->ctx, m->units[MQ_T_PROBE_DATA]);
    }
    for (;;) {
        if (sample(m, w, n)) n = lo = n + 1; else hi = n;
        if (lo >= hi) break;
        n = (lo + hi) / 2;
    }
    for (int i = 0; i < 10; i++) n += sample(m, w, n);
    m->units[w] = n;
}

static void calibrate(mq8 *m)
{
    uint16_t *u = m->units;
    measure(m, MQ_T_DATA_HI);  measure(m, MQ_T_DATA_LO);
    measure(m, MQ_T_CTL_OFF);  measure(m, MQ_T_CTL_ON);
    u[MQ_T_DATA_HI] = u[MQ_T_DATA_LO] = 2 * (u[MQ_T_DATA_HI] + u[MQ_T_DATA_LO]) + 1;
    u[MQ_T_CTL_OFF] = 2 * u[MQ_T_CTL_OFF] + 3;
    u[MQ_T_CTL_ON]  = 5 * u[MQ_T_CTL_ON] / 2 + 2;
    u[MQ_T_WORST] = u[0];
    for (int i = 1; i < 4; i++) if (u[i] > u[MQ_T_WORST]) u[MQ_T_WORST] = u[i];
    o(m, MQ_DATA, 0xFF); o(m, MQ_CONTROL, m->ctl); t(m, MQ_T_WORST);
}

static int reset(mq8 *m)
{
    int ok;
    m->bad_tags = 0;
    m->units[MQ_T_PROBE_DATA] = 0x100; m->units[MQ_T_PROBE_CTL] = 0x400;
    m->rx_port = m->tx_port = 0xF7;       /* "unknown": forces a port select */
    m->ctl = C_INIT | C_SELIN;
    o(m, MQ_CONTROL, m->ctl); m->sleep_ms(m->ctx, 50);
    strobe_pulse(m);          m->sleep_ms(m->ctx, 50);
    m->ctl = 0;                           /* INIT low: reset */
    o(m, MQ_CONTROL, m->ctl);
    o(m, MQ_DATA, 0);         m->sleep_ms(m->ctx, 100);
    strobe_pulse(m);
    ok = detect(m);
    if (ok) { if (m->delay) calibrate(m); o(m, MQ_DATA, 0xFF); }
    m->ctl |= C_INIT | C_SELIN;           /* release reset */
    o(m, MQ_CONTROL, m->ctl); m->sleep_ms(m->ctx, 100);
    return ok;
}

static int mode(mq8 *m, uint8_t cmd)
{
    const uint8_t msg[] = { 0xF0, 0x00, 0x00, 0x37, 0x02, cmd, 0xF7 };
    for (unsigned i = 0; i < sizeof msg; i++)
        if (!mq8_write(m, MQ_PORT_CONTROL, msg[i])) return 0;
    return 1;
}

int mq8_open(mq8 *m) { return reset(m) && mode(m, 0x6E); }

void mq8_close(mq8 *m)
{
    mq8_irq(m, 0);
    if (mode(m, 0x6F)) m->sleep_ms(m->ctx, 50);
    reset(m);
    o(m, MQ_DATA, 0);
}
