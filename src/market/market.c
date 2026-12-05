#include "market.h"
#include "api/api_client.h"
#include "utils/config.h"
#include "utils/json_parser.h"
#include "utils/logger.h"
#include "utils/time_utils.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define MARKET_MAX_COINS 20
#define MARKET_ALL SIZE_MAX

static const CoinInfo s_registry[] = {
    {"btc-bitcoin", "Bitcoin", "BTC"},
    {"eth-ethereum", "Ethereum", "ETH"},
    {"usdt-tether", "Tether", "USDT"},
    {"bnb-binance-coin", "BNB", "BNB"},
    {"sol-solana", "Solana", "SOL"},
    {"xrp-xrp", "XRP", "XRP"},
    {"doge-dogecoin", "Dogecoin", "DOGE"},
    {"ada-cardano", "Cardano", "ADA"},
    {"usdc-usd-coin", "USDC", "USDC"},
    {"trx-tron", "TRON", "TRX"},
    {"link-chainlink", "Chainlink", "LINK"},
    {"xlm-stellar", "Stellar", "XLM"},
    {"bch-bitcoin-cash", "Bitcoin Cash", "BCH"},
    {"near-near-protocol", "NEAR", "NEAR"},
    {"uni-uniswap", "Uniswap", "UNI"},
    {"ltc-litecoin", "Litecoin", "LTC"},
    {"sui-sui", "Sui", "SUI"},
    {"avax-avalanche", "Avalanche", "AVAX"},
    {"hbar-hedera-hashgraph", "Hedera", "HBAR"},
    {"zec-zcash", "Zcash", "ZEC"}
};

static const size_t s_registry_count = sizeof(s_registry) / sizeof(s_registry[0]);

typedef struct {
    Coin coins[MARKET_MAX_COINS];
    bool valid[MARKET_MAX_COINS];
    time_t fetched_at[MARKET_MAX_COINS];
    Fixed usd_per_idr;
    Fixed usd_per_eur;
    bool idr_valid;
    bool eur_valid;
    char idr_updated[MAX_TIMESTAMP_LEN];
    char eur_updated[MAX_TIMESTAMP_LEN];
} MarketSnapshot;

static MarketSnapshot s_state;
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static bool s_refreshing;

static void build_endpoint(size_t index, char *out, size_t size) {
    int written = snprintf(out, size, "/tickers/%s?quotes=USD,IDR,EUR",
                           s_registry[index].id);
    if (written < 0 || (size_t)written >= size) {
        out[0] = '\0';
    }
}

static void parse_into(const char *body, size_t index, MarketSnapshot *snapshot) {
    Coin coin;
    if (parse_coin_data(body, "USD", &coin) != 0) {
        log_warn("failed to parse market data for %s", s_registry[index].symbol);
        return;
    }

    snapshot->coins[index] = coin;
    snapshot->valid[index] = true;
    snapshot->fetched_at[index] = time(NULL);

    if (coin.price_usd > 0 && coin.price_idr > 0) {
        Fixed rate = fixed_mul_div(FIXED_ONE, coin.price_usd, coin.price_idr);
        if (rate > 0) {
            snapshot->usd_per_idr = rate;
            snapshot->idr_valid = true;
            snprintf(snapshot->idr_updated, sizeof(snapshot->idr_updated), "%s",
                     coin.last_updated);
        }
    }
    if (coin.price_usd > 0 && coin.price_eur > 0) {
        Fixed rate = fixed_mul_div(FIXED_ONE, coin.price_usd, coin.price_eur);
        if (rate > 0) {
            snapshot->usd_per_eur = rate;
            snapshot->eur_valid = true;
            snprintf(snapshot->eur_updated, sizeof(snapshot->eur_updated), "%s",
                     coin.last_updated);
        }
    }
}

/* Network I/O happens entirely outside s_lock. `next` starts as a copy of the
 * previous snapshot, so failed endpoints keep their last good prices. */
static int fetch_snapshot(const MarketSnapshot *previous, MarketSnapshot *next,
                          size_t only_index) {
    *next = *previous;
    int failures = 0;

    if (only_index != MARKET_ALL) {
        char endpoint[96];
        build_endpoint(only_index, endpoint, sizeof(endpoint));
        char *body = api_get(endpoint);
        if (!body) {
            return -1;
        }
        parse_into(body, only_index, next);
        free(body);
        return next->valid[only_index] ? 0 : -1;
    }

    char endpoint_buffers[MARKET_MAX_COINS][96];
    const char *endpoints[MARKET_MAX_COINS];
    char *bodies[MARKET_MAX_COINS];
    size_t count = (s_registry_count <= MARKET_MAX_COINS) ? s_registry_count : MARKET_MAX_COINS;

    for (size_t i = 0; i < count; i++) {
        build_endpoint(i, endpoint_buffers[i], sizeof(endpoint_buffers[i]));
        endpoints[i] = endpoint_buffers[i];
        bodies[i] = NULL;
    }

    CryptexStatus status = api_get_many(endpoints, count, bodies);
    for (size_t i = 0; i < count; i++) {
        if (bodies[i]) {
            parse_into(bodies[i], i, next);
            free(bodies[i]);
        } else {
            failures++;
        }
    }
    if (status != CRYPTEX_OK) {
        log_warn("market fetch completed with %d failures", failures);
    }
    return failures;
}

static int fetch_into_state(size_t only_index) {
    MarketSnapshot previous;
    MarketSnapshot next;
    pthread_mutex_lock(&s_lock);
    previous = s_state;
    pthread_mutex_unlock(&s_lock);

    int failures = fetch_snapshot(&previous, &next, only_index);
    if (only_index == MARKET_ALL || next.valid[only_index]) {
        pthread_mutex_lock(&s_lock);
        s_state = next;
        pthread_mutex_unlock(&s_lock);
    }
    return failures;
}

static void *refresh_thread(void *argument) {
    (void)argument;
    (void)fetch_into_state(MARKET_ALL);
    pthread_mutex_lock(&s_lock);
    s_refreshing = false;
    pthread_mutex_unlock(&s_lock);
    return NULL;
}

/* stale-while-revalidate: readers get stale data immediately and exactly one
 * detached thread refreshes the snapshot without blocking them. */
static void revalidate_if_stale(size_t index) {
    long ttl = config_get()->cache_ttl_seconds;
    pthread_mutex_lock(&s_lock);
    bool start = s_state.valid[index] && ttl > 0 &&
                 time(NULL) - s_state.fetched_at[index] >= ttl && !s_refreshing;
    if (start) {
        s_refreshing = true;
    }
    pthread_mutex_unlock(&s_lock);
    if (!start) {
        return;
    }

    pthread_t thread;
    if (pthread_create(&thread, NULL, refresh_thread, NULL) != 0) {
        pthread_mutex_lock(&s_lock);
        s_refreshing = false;
        pthread_mutex_unlock(&s_lock);
        log_warn("could not start background market revalidation");
        return;
    }
    pthread_detach(thread);
    log_debug("cache stale for %s, revalidating in background", s_registry[index].symbol);
}

static int ensure_coin(size_t index) {
    pthread_mutex_lock(&s_lock);
    bool valid = s_state.valid[index];
    pthread_mutex_unlock(&s_lock);
    if (valid) {
        return 0;
    }
    return (fetch_into_state(index) == 0) ? 0 : -1;
}

int market_init(void) {
    pthread_mutex_lock(&s_lock);
    memset(&s_state, 0, sizeof(s_state));
    s_refreshing = false;
    pthread_mutex_unlock(&s_lock);
    return 0;
}

const CoinInfo *market_get_registry(size_t *out_count) {
    if (out_count) {
        *out_count = s_registry_count;
    }
    return s_registry;
}

int market_find_coin(const char *symbol) {
    if (!symbol) {
        return -1;
    }
    for (size_t i = 0; i < s_registry_count; i++) {
        if (strcasecmp(s_registry[i].symbol, symbol) == 0) {
            return (int)i;
        }
    }
    return -1;
}

int market_fetch_prices(void) {
    return (fetch_into_state(MARKET_ALL) == 0) ? 0 : -1;
}

int market_get_coin(const char *symbol, Coin *out_coin) {
    int index = market_find_coin(symbol);
    if (index < 0 || !out_coin) {
        return -1;
    }
    if (ensure_coin((size_t)index) != 0) {
        return -1;
    }
    revalidate_if_stale((size_t)index);

    pthread_mutex_lock(&s_lock);
    *out_coin = s_state.coins[index];
    pthread_mutex_unlock(&s_lock);
    return 0;
}

int market_get_usd_price(const char *symbol, Fixed *out_price) {
    if (!symbol || !out_price) {
        return -1;
    }
    if (strcasecmp(symbol, "USD") == 0) {
        *out_price = FIXED_ONE;
        return 0;
    }

    if (strcasecmp(symbol, "IDR") == 0 || strcasecmp(symbol, "EUR") == 0) {
        bool is_idr = (strcasecmp(symbol, "IDR") == 0);
        pthread_mutex_lock(&s_lock);
        bool valid = is_idr ? s_state.idr_valid : s_state.eur_valid;
        pthread_mutex_unlock(&s_lock);

        if (!valid && fetch_into_state(0) != 0) {
            return -1;
        }
        revalidate_if_stale(0);

        pthread_mutex_lock(&s_lock);
        Fixed rate = is_idr ? s_state.usd_per_idr : s_state.usd_per_eur;
        bool rate_valid = is_idr ? s_state.idr_valid : s_state.eur_valid;
        pthread_mutex_unlock(&s_lock);
        if (!rate_valid || rate <= 0) {
            return -1;
        }
        *out_price = rate;
        return 0;
    }

    int index = market_find_coin(symbol);
    if (index < 0 || ensure_coin((size_t)index) != 0) {
        return -1;
    }
    revalidate_if_stale((size_t)index);

    pthread_mutex_lock(&s_lock);
    *out_price = s_state.coins[index].price_usd;
    pthread_mutex_unlock(&s_lock);
    return 0;
}

int market_get_fiat_updated(const char *symbol, char *out, size_t size) {
    if (!symbol || !out || size == 0) {
        return -1;
    }
    pthread_mutex_lock(&s_lock);
    if (strcasecmp(symbol, "IDR") == 0) {
        snprintf(out, size, "%s", s_state.idr_updated);
        pthread_mutex_unlock(&s_lock);
        return 0;
    }
    if (strcasecmp(symbol, "EUR") == 0) {
        snprintf(out, size, "%s", s_state.eur_updated);
        pthread_mutex_unlock(&s_lock);
        return 0;
    }
    pthread_mutex_unlock(&s_lock);
    return -1;
}

int market_refresh(void) {
    return market_fetch_prices();
}

void market_display_prices(void) {
    const char *separator = "-------------------------------------------------------------------------------";

    printf("%s\n", separator);
    printf(" %-6s %-12s %12s %9s %14s %-20s\n",
           "SYMBOL", "NAME", "PRICE USD", "24H", "MARKET CAP", "UPDATED");
    printf("%s\n", separator);

    for (size_t i = 0; i < s_registry_count; i++) {
        Coin coin;
        bool valid;
        pthread_mutex_lock(&s_lock);
        coin = s_state.coins[i];
        valid = s_state.valid[i];
        pthread_mutex_unlock(&s_lock);

        if (!valid) {
            printf(" %-6s %-12s %12s %9s %14s %-20s\n",
                   s_registry[i].symbol, s_registry[i].name,
                   "N/A", "N/A", "N/A", "N/A");
            continue;
        }

        char price[48];
        char change[16];
        char market_cap[32];
        char updated[MAX_TIMESTAMP_LEN];

        fixed_to_precision(coin.price_usd, 2, price, sizeof(price));
        snprintf(change, sizeof(change), "%+.2f%%", coin.percent_change_24h);
        if (coin.market_cap > 0.0) {
            snprintf(market_cap, sizeof(market_cap), "$%.0f", coin.market_cap);
        } else {
            snprintf(market_cap, sizeof(market_cap), "N/A");
        }

        if (coin.last_updated[0] != '\0') {
            format_wib_time(coin.last_updated, false, updated, sizeof(updated));
        } else {
            snprintf(updated, sizeof(updated), "N/A");
        }

        printf(" %-6s %-12s %12s %9s %14s %-20s\n",
               coin.symbol, s_registry[i].name, price,
               change, market_cap, updated);
    }

    printf("%s\n", separator);
    printf(" Source: CoinPaprika | Prices are informational, not trading prices.\n");
}
