/* Wiring self-test: type d in the serial monitor. Only sends queries; changes no stored settings. */
struct Line { uint8_t pin, db25; const char *name; };
static const Line LINES[] = {
    {2,2,"D0"},{3,3,"D1"},{4,4,"D2"},{5,5,"D3"},{6,6,"D4"},{7,7,"D5"},{8,8,"D6"},{9,9,"D7"},
    {10,1,"STROBE"},{0,14,"AUTOFD"},{A0,17,"SELECT IN"},{1,16,"INIT"} };
#define NLINES 12

static void show(uint8_t i) { const Line &l = LINES[i]; Serial.print(l.name); Serial.print(F(" (DB25 ")); Serial.print(l.db25); Serial.print(')'); }

/* Let go of a line after driving it, and time how long it keeps its level. 255 = kept it. */
static uint8_t release_time(uint8_t pin, uint8_t level)
{
    uint8_t n = 0;
    pinMode(pin, OUTPUT); digitalWrite(pin, level); delayMicroseconds(50);
    pinMode(pin, INPUT);  digitalWrite(pin, LOW);              /* no pull-up */
    while (n < 255 && digitalRead(pin) == level) n++;
    return n;
}

static void diag_wires()
{
    lpt_out(0, MQ_CONTROL, 0); lpt_out(0, MQ_DATA, 0); delay(100);    /* hold in reset */
    Serial.println(F("Released lines: time to rise / time to fall (255 = stays)"));
    for (uint8_t i = 0; i < NLINES; i++) {
        uint8_t up = release_time(LINES[i].pin, LOW), down = release_time(LINES[i].pin, HIGH);
        lpt_begin(); lpt_out(0, MQ_CONTROL, 0); lpt_out(0, MQ_DATA, 0); delay(2);
        Serial.print(F("  ")); show(i); Serial.print(F(": ")); Serial.print(up); Serial.print(F(" / ")); Serial.println(down);
    }
    uint8_t bad = 0;
    for (uint8_t i = 0; i < NLINES; i++) {
        for (uint8_t j = 0; j < NLINES; j++) pinMode(LINES[j].pin, INPUT_PULLUP);
        delayMicroseconds(200);
        uint16_t hi = 0, lo = 0;
        for (uint8_t j = 0; j < NLINES; j++) if (digitalRead(LINES[j].pin)) hi |= 1 << j;
        digitalWrite(LINES[i].pin, LOW); pinMode(LINES[i].pin, OUTPUT); delayMicroseconds(200);
        for (uint8_t j = 0; j < NLINES; j++) if (digitalRead(LINES[j].pin)) lo |= 1 << j;
        for (uint8_t j = 0; j < NLINES; j++) {
            if (j != i && (hi >> j & 1) && !(lo >> j & 1)) { Serial.print(F("  SHORT: ")); show(i); Serial.print(F(" pulls down ")); show(j); Serial.println(); bad++; }
        }
        if (!(hi >> i & 1)) { Serial.print(F("  HELD LOW: ")); show(i); Serial.println(); bad++; }
    }
    if (!bad) Serial.println(F("  No shorts between lines."));
    lpt_begin();
}

static void diag_status(const __FlashStringHelper *when)
{
    static const uint8_t p[] = { A1, A2, A3 };
    Serial.print(when);
    for (uint8_t i = 0; i < 3; i++) {
        pinMode(p[i], INPUT); delay(2); uint8_t a = digitalRead(p[i]);
        pinMode(p[i], INPUT_PULLUP); delay(2); uint8_t b = digitalRead(p[i]);
        Serial.print(i == 0 ? F(" BUSY=") : i == 1 ? F(" PE=") : F(" ERROR="));
        Serial.print(a); Serial.print('/'); Serial.print(b);
    }
    Serial.println(F("  (pull-up off/on)"));
}

static void diag_query(uint8_t cmd, bool zero)
{
    uint8_t msg[8] = { 0xF0, 0, 0, 0x37, 2, cmd, 0, 0xF7 }, n = 8;
    if (!zero) { msg[6] = 0xF7; n = 7; }
    uint16_t fell[8], rose[8]; uint8_t ok[8];
    for (uint8_t i = 0; i < n; i++) {
        ok[i] = mq8_write(&port, MQ_PORT_CONTROL, msg[i]);
        uint16_t k = 0; fell[i] = rose[i] = 0xFFFF;
        uint32_t t0 = micros();
        while (micros() - t0 < 3000) {
            uint8_t r = mq8_tx_ready(&port); k = micros() - t0;
            if (!r && fell[i] == 0xFFFF) fell[i] = k;
            if (r && fell[i] != 0xFFFF) { rose[i] = k; break; }
        }
    }
    Serial.print(F("Query ")); Serial.print(cmd, HEX); Serial.print(F(": PAPER END busy from/to us:"));
    for (uint8_t i = 0; i < n; i++) {
        Serial.print(ok[i] ? F(" ") : F(" TIMEOUT "));
        if (fell[i] == 0xFFFF) Serial.print(F("never")); else { Serial.print(fell[i]); Serial.print('-'); if (rose[i] == 0xFFFF) Serial.print('?'); else Serial.print(rose[i]); }
    }
    Serial.println();
    uint8_t seen = 0; uint16_t polls = 0; uint32_t t0 = millis();
    while (millis() - t0 < 1500 && seen < 40) {
        if (!mq8_rx_ready(&port)) continue;
        polls++; seen++;
        uint8_t bad = port.bad_tags; int r = mq8_read(&port);
        if (r >= 0) { Serial.print(F("  port ")); Serial.print(r >> 8, HEX); Serial.print(F(" byte ")); Serial.println(r & 255, HEX); }
        else { Serial.print(F("  tag ")); if (port.bad_tags > bad) Serial.println(F("INVALID")); else Serial.println(port.rx_port, HEX); }
    }
    if (!polls) Serial.println(F("  nothing received"));
}

static void diag()
{
    diag_wires();
    lpt_out(0, MQ_CONTROL, 0); delay(100);
    diag_status(F("In reset:"));
    uint8_t ok = mq8_open(&port);
    Serial.println(ok ? F("Start-up: OK") : F("Start-up: FAILED"));
    diag_status(F("Running: "));
    if (ok) { diag_query(0x66, false); diag_query(0x16, true); diag_query(0x15, true);
        Serial.println(F("Same with 20x longer delays:"));
        for (uint8_t i = 0; i < 5; i++) port.units[i] *= 20;
        port.tx_port = 0xF7;
        diag_query(0x66, false); diag_query(0x16, true); }
    bridge_init(&br);
    Serial.println(F("End of self-test."));
}
