/* Raw signal capture: type e in the serial monitor. Status bytes: 80 = BUSY pin low, 20 = PAPER END high, 08 = ERROR high. */
static uint8_t cap[240];

static void hex2(uint8_t v) { if (v < 16) Serial.print('0'); Serial.print(v, HEX); }

static uint8_t stat_at(uint8_t c, uint8_t d)
{
    lpt_out(0, MQ_CONTROL, c); lpt_out(0, MQ_DATA, d); delayMicroseconds(50);
    return lpt_in(0, 0);
}

/* Status for each D1:D0 value, with AUTOFD off and on */
static void raw_table(const __FlashStringHelper *when, uint8_t c)
{
    Serial.print(when);
    for (uint8_t a = 0; a < 2; a++) {
        Serial.print(a ? F("  AUTOFD on:") : F("  AUTOFD off:"));
        for (uint8_t d = 0; d < 4; d++) { Serial.print(' '); hex2(stat_at(c | (a ? 2 : 0), 0xFC | d)); }
    }
    Serial.println();
    lpt_out(0, MQ_CONTROL, c); lpt_out(0, MQ_DATA, 0xFF);
}

/* Which single data line changes any status bit, compared with all high / all low */
static void raw_lines(uint8_t c)
{
    Serial.print(F("One line low, D0-D7:"));
    for (uint8_t i = 0; i < 8; i++) { Serial.print(' '); hex2(stat_at(c, ~(1 << i))); }
    Serial.print(F("   one line high:"));
    for (uint8_t i = 0; i < 8; i++) { Serial.print(' '); hex2(stat_at(c, 1 << i)); }
    Serial.println();
}

/* One byte by hand; sample status about every 0.3 us from the strobe on */
static void raw_send(uint8_t base, uint8_t v)
{
    lpt_out(0, MQ_DATA, v | 0xAA); lpt_out(0, MQ_DATA, v); delayMicroseconds(3);
    uint8_t before = lpt_in(0, 0), s = SREG;
    cli();
    lpt_out(0, MQ_CONTROL, base | 1);
    for (uint8_t i = 0; i < 12; i++) cap[i] = PINF;
    lpt_out(0, MQ_CONTROL, base);
    for (uint8_t i = 12; i < 240; i++) cap[i] = PINF;
    SREG = s;
    lpt_out(0, MQ_CONTROL, 0x0C); lpt_out(0, MQ_DATA, 0xFF);
    Serial.print(base & 8 ? F("  byte ") : F("  port ")); hex2(v); Serial.print(F(" before ")); hex2(before); Serial.print(':');
    uint8_t last = 0xFF, k = 0;
    for (uint8_t i = 0; i < 240 && k < 12; i++) {
        uint8_t f = cap[i], st = (f & _BV(6) ? 0 : 0x80) | (f & _BV(5) ? 0x20 : 0) | (f & _BV(4) ? 8 : 0);
        if (st != last) { Serial.print(' '); hex2(st); Serial.print('@'); Serial.print(i); last = st; k++; }
    }
    delay(2); Serial.print(F(" after ")); hex2(lpt_in(0, 0)); Serial.println();
}

/* Read handshakes without waiting for ERROR; prints the four raw status bytes */
static void raw_read(uint8_t n)
{
    while (n--) {
        uint8_t i0 = stat_at(0x0C, 0xFF), a = stat_at(0x0E, 0xFF), b = stat_at(0x0E, 0xFD), c = stat_at(0x0E, 0xFC), d = stat_at(0x0E, 0xFE);
        lpt_out(0, MQ_CONTROL, 0x0C); lpt_out(0, MQ_DATA, 0xFF); delayMicroseconds(300);
        Serial.print(F("  read: idle ")); hex2(i0); Serial.print(F(" nibbles ")); hex2(a); Serial.print(' '); hex2(b); Serial.print(' '); hex2(c); Serial.print(' '); hex2(d); Serial.println();
    }
}

static void raw()
{
    lpt_out(0, MQ_CONTROL, 0); lpt_out(0, MQ_DATA, 0); delay(100);
    lpt_out(0, MQ_CONTROL, 0); delay(100);
    raw_table(F("In reset, D1:D0=0..3"), 0); raw_lines(0);
    lpt_out(0, MQ_DATA, 0xFF); lpt_out(0, MQ_CONTROL, 0x0C); delay(100);
    Serial.print(F("After reset: ")); hex2(lpt_in(0, 0)); delay(500); Serial.print(F(", 0.5 s later: ")); hex2(lpt_in(0, 0)); Serial.println();
    raw_table(F("Running, D1:D0=0..3"), 0x0C); raw_lines(0x0C);
    raw_read(3);
    static const uint8_t q[] = { 0xF0, 0, 0, 0x37, 2, 0x66, 0xF7 };
    Serial.println(F("Program number query:"));
    raw_send(0x04, 8);
    for (uint8_t i = 0; i < 7; i++) raw_send(0x0C, q[i]);
    raw_read(14);
    bridge_init(&br);
    Serial.println(F("End of capture."));
}
