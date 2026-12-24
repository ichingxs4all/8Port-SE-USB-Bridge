/* Live wire check: touch a pin at the far end of the cable to ground; this names the line that went low.
 * Use it with the cable unplugged from the 8Port/SE. Any key stops it. */
static void wire_check()
{
    static const Line st[] = { {A1,11,"BUSY"}, {A2,12,"PAPER END"}, {A3,15,"ERROR"} };
    uint16_t was = 0;
    for (uint8_t i = 0; i < NLINES; i++) pinMode(LINES[i].pin, INPUT_PULLUP);
    Serial.println(F("Wire check: touch cable pins to ground one at a time. Any key stops."));
    while (!Serial.available()) {
        uint16_t low = 0;
        for (uint8_t i = 0; i < NLINES + 3; i++) if (!digitalRead(i < NLINES ? LINES[i].pin : st[i - NLINES].pin)) low |= 1 << i;
        delay(15);
        for (uint8_t i = 0; i < NLINES + 3; i++) {
            const Line &l = i < NLINES ? LINES[i] : st[i - NLINES];
            uint8_t now = low >> i & 1;
            if (now == (was >> i & 1) || now != !digitalRead(l.pin)) continue;
            was ^= 1 << i;
            Serial.print(now ? F("LOW   ") : F("open  ")); Serial.print(l.name);
            Serial.print(F(" (DB25 ")); Serial.print(l.db25); Serial.println(')');
        }
    }
    Serial.read();
    lpt_begin(); bridge_init(&br);
    Serial.println(F("End of wire check."));
}
