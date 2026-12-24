/* Music Quest / Opcode 8Port/SE parallel-port protocol, reconstructed from
 * MIDIMQ8.386 v1.5. Portable: supply the four callbacks for your platform. */
#ifndef MQ8PSE_H
#define MQ8PSE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { MQ_DATA = 0, MQ_STATUS = 1, MQ_CONTROL = 2 };   /* offsets from LPT base */

#define MQ_PORT_CONTROL   8     /* TX: sysex commands to the interface itself  */
#define MQ_PORT_SYNC      8     /* RX: replies, MTC, footswitch                */
#define MQ_PORT_BROADCAST 0xFF  /* TX: all MIDI OUTs (address used by 8PSEDIAG)*/
/* 0..7 = MIDI IN/OUT 1..8 in both directions */

typedef struct mq8 {
    /* --- you provide --- */
    void    (*out)(void *ctx, int reg, uint8_t v);
    uint8_t (*in)(void *ctx, int reg);
    void    (*settle)(void *ctx, int which);  /* wait for lines to settle      */
    void    (*sleep_ms)(void *ctx, int ms);
    void     *ctx;
    /* --- driver state --- */
    uint8_t ctl;       /* shadow of the control register  */
    uint8_t tx_port;   /* port the interface is routing to */
    uint8_t rx_port;   /* port tag last sent by interface */
    uint8_t bad_tags;  /* consecutive invalid tags: high = nothing connected */
    /* --- optional, NULL if unused --- */
    void (*lock)(void *ctx, int on);        /* disable/restore interrupts     */
    void (*delay)(void *ctx, uint16_t n);   /* busy-wait n short units. If set,
                          settle times are measured at open like the original
                          and settle() is not used. About 0.25 us per unit.  */
    uint16_t units[7];                      /* measured delays, by MQ_T_...   */
} mq8;

/* Values passed to settle(). The original measures these at start-up. */
enum { MQ_T_DATA_HI, MQ_T_DATA_LO, MQ_T_CTL_ON, MQ_T_CTL_OFF, MQ_T_WORST,
       MQ_T_PROBE_DATA, MQ_T_PROBE_CTL };

int  mq8_open(mq8 *m);                    /* reset+detect+start: 1 ok, 0 absent */
void mq8_close(mq8 *m);
void mq8_irq(mq8 *m, int enable);
int  mq8_tx_ready(mq8 *m);
int  mq8_rx_ready(mq8 *m);
int  mq8_write(mq8 *m, uint8_t port, uint8_t byte);  /* 1 ok, 0 timeout        */
int  mq8_read(mq8 *m);                    /* (port<<8)|byte, or -1 if none/tag  */
#ifdef __cplusplus
}
#endif
#endif
