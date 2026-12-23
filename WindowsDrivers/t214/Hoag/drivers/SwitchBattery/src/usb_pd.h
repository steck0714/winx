/* BQ24193 input-current codes. Lite limits and port reserve come from
 * Switchroot's Vali power tree and bm92txx.c. All arguments use mV/mA. */
#ifndef SWITCH_USB_PD_H
#define SWITCH_USB_PD_H

enum {
    SwBatErista,
    SwBatLite,
    SwBatIowa,
    SwBatAula
};

/* The common B01 tree sets Iowa/Aula to 2 A/2 A/1.5 A/1.2 A at
 * 5/9/12/15 V. Vali overrides those limits; retain its own table below. */
static inline int SwBatUsesMarikoPd(unsigned board)
{
    return board == SwBatLite || board == SwBatIowa || board == SwBatAula;
}

static inline int SwBatBoardMatches(unsigned board, unsigned hidrev, unsigned odm4)
{
    if (board == SwBatErista)
        return (hidrev & 0xfff0u) == 0x2110u && (odm4 & 0xf0104u) == 4u;
    if ((hidrev & 0xfff0u) != 0x2120u) return 0;
    return (board == SwBatLite && (odm4 & 0xf0104u) == 0x20000u) ||
           (board == SwBatIowa && (odm4 & 0xf0104u) == 0x10000u) ||
           (board == SwBatAula && (odm4 & 0xf0104u) == 0x40000u);
}

static inline unsigned SwBatCurrentCode(unsigned board, unsigned mv, unsigned advertised, unsigned operating,
                                        unsigned *actual)
{
    static const unsigned bq[] = {100, 150, 500, 900, 1200, 1500, 2000, 3000};
    unsigned limit = 500;
    if (SwBatUsesMarikoPd(board) && mv && advertised) {
        unsigned reserve = mv > 5000 ? 4500000u / mv : 2500000u / mv;
        unsigned budget = advertised;
        if (operating && operating < budget)
            budget = operating;
        if (mv == 5000)
            limit = 2000;
        else if (mv == 9000)
            limit = board == SwBatLite ? 1500 : 2000;
        else if (mv == 12000)
            limit = board == SwBatLite ? 1200 : 1500;
        else if (mv == 15000)
            limit = board == SwBatLite ? 900 : 1200;
        if (!operating || mv > 15000)
            limit = 500;
        budget = budget > reserve ? budget - reserve : 0;
        if (budget < limit)
            limit = budget;
    } else if (board == SwBatErista && mv) {
        if (mv <= 9500)
            limit = 2000;
        else if (mv <= 12500)
            limit = 1500;
        else if (mv <= 15500)
            limit = 1200;
        if (advertised && advertised < limit)
            limit = advertised;
    }
    if (SwBatUsesMarikoPd(board) && limit < bq[0]) {
        *actual = 0;
        return 0x80; /* HIZ: the port reserve consumes the input budget. */
    }
    unsigned code = (sizeof(bq) / sizeof(bq[0])) - 1;
    while (code && bq[code] > limit)
        --code;
    *actual = bq[code];
    return code;
}
#endif
