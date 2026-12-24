/* 8Port/SE to USB-MIDI bridge for 5 V ATmega32U4 boards:
 * Arduino Micro, Arduino Leonardo, or a 5 V / 16 MHz Pro Micro.
 * Wiring and first test: see BRIDGE.md. */
#include <PluggableUSB.h>
#include <util/delay_basic.h>
#include "bridge.h"
#include "usbdesc.h"

#if !defined(__AVR_ATmega32U4__) || F_CPU != 16000000L
#error "Select a 5 V, 16 MHz ATmega32U4 board (Arduino Micro or Leonardo)"
#endif

/* ---------- pins: same numbers on all three boards ----------
 * Arduino      2   3   4   5   6   7   8   9    data D0..D7 = DB25 pins 2..9
 * AVR port    PD1 PD0 PD4 PC6 PD7 PE6 PB4 PB5
 * Arduino 10 = PB6  STROBE   DB25 1       A1 = PF6  BUSY    DB25 11
 * Arduino  0 = PD2  AUTOFD   DB25 14      A2 = PF5  PE      DB25 12
 * Arduino  1 = PD3  INIT     DB25 16      A3 = PF4  ERROR   DB25 15
 * Arduino A0 = PF7  SELIN    DB25 17                                    */

static void set(volatile uint8_t &port, uint8_t mask, uint8_t v)
{
    uint8_t s = SREG; cli();
    port = (port & ~mask) | v;
    SREG = s;
}

static void lpt_out(void *, int reg, uint8_t v)
{
    if (reg == MQ_DATA) {
        uint8_t d = 0;
        if (v & 0x01) d |= _BV(1);
        if (v & 0x02) d |= _BV(0);
        if (v & 0x04) d |= _BV(4);
        if (v & 0x10) d |= _BV(7);
        set(PORTD, _BV(0) | _BV(1) | _BV(4) | _BV(7), d);
        set(PORTC, _BV(6), v & 0x08 ? _BV(6) : 0);
        set(PORTE, _BV(6), v & 0x20 ? _BV(6) : 0);
        set(PORTB, _BV(4) | _BV(5), (v & 0xC0) >> 2);
    } else {                      /* STROBE, AUTOFD and SELIN are inverted at the pin */
        set(PORTD, _BV(2) | _BV(3), (v & 0x02 ? 0 : _BV(2)) | (v & 0x04 ? _BV(3) : 0));
        set(PORTF, _BV(7), v & 0x08 ? 0 : _BV(7));
        set(PORTB, _BV(6), v & 0x01 ? 0 : _BV(6));
    }
}

static uint8_t lpt_in(void *, int)
{
    uint8_t f = PINF;             /* BUSY is inverted at the pin */
    return (f & _BV(6) ? 0 : 0x80) | (f & _BV(5) ? 0x20 : 0) | (f & _BV(4) ? 0x08 : 0);
}

static void lpt_begin()
{
    lpt_out(0, MQ_DATA, 0xFF);    /* set levels before driving the pins */
    lpt_out(0, MQ_CONTROL, 0x0C);
    DDRD |= _BV(0) | _BV(1) | _BV(2) | _BV(3) | _BV(4) | _BV(7);
    DDRC |= _BV(6);
    DDRE |= _BV(6);
    DDRB |= _BV(4) | _BV(5) | _BV(6);
    DDRF = (DDRF | _BV(7)) & ~(_BV(4) | _BV(5) | _BV(6));
    PORTF |= _BV(4) | _BV(5) | _BV(6);     /* pull-ups: "not connected" is detectable */
}

static void lock(void *, int on)
{
    static uint8_t saved;
    if (on) { uint8_t s = SREG; cli(); saved = s; } else SREG = saved;
}

/* 0.25 us per unit, plus 1 us that a PC gets for free from its slow printer port. */
static void wait_units(void *, uint16_t n) { _delay_loop_2(n + 4); }
static void sleep_ms(void *, int ms)       { delay(ms); }

/* ---------- USB ---------- */
static void put(const uint8_t *d, uint8_t n) { USB_SendControl(0, d, n); }

class UsbMidi : public PluggableUSBModule {
    uint8_t types[2] = { EP_TYPE_BULK_OUT, EP_TYPE_BULK_IN };
public:
    UsbMidi() : PluggableUSBModule(2, 2, types) { PluggableUSB().plug(this); }
    bool configured() { return USBDevice.configured() && !USBDevice.isSuspended(); }
    int  read(uint8_t ev[4])
    {
        return USB_Available(pluggedEndpoint) >= 4 && USB_Recv(pluggedEndpoint, ev, 4) == 4;
    }
    int  write(const uint8_t ev[4])
    {
        if (!configured()) return -1;
        if (USB_SendSpace(pluggedEndpoint + 1) < 4) return 0;
        return USB_Send(pluggedEndpoint + 1, ev, 4) == 4 ? 1 : -1;
    }
    void flush()
    {
        uint8_t s = SREG; cli();
        USB_Flush(pluggedEndpoint + 1);
        SREG = s;
    }
protected:
    bool setup(USBSetup &) { return false; }
    int getInterface(uint8_t *count)
    {
        *count += 2;
        usb_midi_desc(put, pluggedInterface, pluggedEndpoint, pluggedEndpoint + 1);
        return 1;
    }
    int getDescriptor(USBSetup &s)
    {
        char buf[20];
        const char *n = s.wValueH == 3 ? usb_midi_name(s.wValueL, buf) : 0;
        if (!n) return 0;
        uint8_t head[2] = { (uint8_t)(2 + 2 * strlen(n)), 3 };
        put(head, 2);
        for (; *n; n++) { uint8_t c[2] = { (uint8_t)*n, 0 }; put(c, 2); }
        return 1;
    }
    uint8_t getShortName(char *name) { memcpy(name, "8PSE", 4); return 4; }
};
static UsbMidi usb;
static bool dirty;

static int usb_read(uint8_t ev[4]) { return usb.read(ev); }
static int usb_write(const uint8_t ev[4])
{
    int r = usb.write(ev);
    if (r > 0) dirty = true;
    return r;
}
static uint32_t now_ms() { return millis(); }

/* ---------- main ---------- */
static mq8 port;
static bridge br;
static bool tracing;

static void on_sync(uint8_t v)
{
    if (!tracing) return;
    if (v < 16) Serial.print('0');
    Serial.print(v, HEX); Serial.print(' ');
    if (v == 0xF7) { Serial.println(); tracing = false; }
}

static void print_status()
{
    if (!br.online) { Serial.println(F("8Port/SE not found. Retrying every 2 seconds.")); return; }
    Serial.print(F("8Port/SE connected. Delays (0.25 us units):"));
    for (uint8_t i = 0; i < 5; i++) { Serial.print(' '); Serial.print(port.units[i]); }
    Serial.println(F("\r\nType t for the RAM test."));
}

void setup()
{
    pinMode(LED_BUILTIN, OUTPUT);
    lpt_begin();
    port.out = lpt_out; port.in = lpt_in; port.lock = lock;
    port.delay = wait_units; port.sleep_ms = sleep_ms;
    br.m = &port; br.usb_read = usb_read; br.usb_write = usb_write;
    br.now_ms = now_ms; br.on_sync = on_sync;
    Serial.begin(115200);
    bridge_init(&br);
}

void loop()
{
    static uint8_t was = 0xFF;
    bridge_poll(&br);
    if (dirty && br.q_head == br.q_tail) { usb.flush(); dirty = false; }
    if (br.online != was) {
        was = br.online;
        digitalWrite(LED_BUILTIN, was);
        print_status();
    }
    if (Serial.available()) {
        int key = Serial.read();
        if (key == 'd') diag();
        else if (key == 'e') raw();
        else if (key == 'c') wire_check();
        else if (key == 't') {
            tracing = true;
            Serial.println(bridge_ram_test(&br) ? F("RAM test sent. Reply:") : F("Could not send the test."));
        } else print_status();
    }
}
