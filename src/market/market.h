#ifndef CRYPTEX_MARKET_H
#define CRYPTEX_MARKET_H

#include "cryptex.h"

int market_init(void);
int market_fetch_prices(void);
void market_display_prices(void);
int market_find_coin(const char *symbol);
int market_refresh(void);

const CoinInfo *market_get_registry(size_t *out_count);

/* Copies the cached coin under lock callers get a stable snapshot. */
int market_get_coin(const char *symbol, Coin *out_coin);
int market_get_usd_price(const char *symbol, Fixed *out_price);
/* Copies the fiat update timestamp into out under lock; returns -1 for non-fiat. */
int market_get_fiat_updated(const char *symbol, char *out, size_t size);

#endif /* CRYPTEX_MARKET_H */
