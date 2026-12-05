#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cryptex.h"
#include "api/api_client.h"
#include "converter/converter.h"
#include "market/market.h"

static void test_api_get_success(void) {
    char *body = api_get("/tickers/btc-bitcoin");
    assert(body != NULL);
    assert(strstr(body, "btc-bitcoin") != NULL);
    free(body);
}

static void test_api_get_not_found(void) {
    char *body = api_get("/tickers/not-a-real-coin-xyz");
    assert(body == NULL);
}

static void test_market_fiat_rates(void) {
    Fixed usd_price = 0;
    Fixed idr_price = 0;
    Fixed eur_price = 0;

    assert(market_get_usd_price("USD", &usd_price) == 0);
    assert(usd_price == FIXED_ONE);

    assert(market_get_usd_price("IDR", &idr_price) == 0);
    assert(idr_price > 0 && idr_price < FIXED_ONE / 100);

    assert(market_get_usd_price("EUR", &eur_price) == 0);
    assert(eur_price > FIXED_ONE / 2 && eur_price < 2 * FIXED_ONE);

    char idr_updated[MAX_TIMESTAMP_LEN] = "";
    char eur_updated[MAX_TIMESTAMP_LEN] = "";
    assert(market_get_fiat_updated("IDR", idr_updated, sizeof(idr_updated)) == 0);
    assert(idr_updated[0] != '\0');
    assert(market_get_fiat_updated("EUR", eur_updated, sizeof(eur_updated)) == 0);
    assert(eur_updated[0] != '\0');
    assert(market_get_fiat_updated("USD", idr_updated, sizeof(idr_updated)) == -1);

    Fixed result = 0;
    Fixed rate = 0;
    assert(convert_calculate(FIXED_ONE, FIXED_ONE, idr_price, &result, &rate) == CRYPTEX_OK);
    assert(result > 1000 * FIXED_SCALE);

    assert(convert_calculate(100000 * FIXED_SCALE, idr_price, FIXED_ONE, &result, &rate) == CRYPTEX_OK);
    assert(result > 0 && result < 100000 * FIXED_SCALE);
}

static void test_api_get_connection_failure(void) {
    assert(setenv("https_proxy", "http://127.0.0.1:1", 1) == 0);
    assert(setenv("HTTPS_PROXY", "http://127.0.0.1:1", 1) == 0);
    assert(unsetenv("no_proxy") == 0);
    assert(unsetenv("NO_PROXY") == 0);

    char *body = api_get("/tickers/btc-bitcoin");
    assert(body == NULL);

    unsetenv("https_proxy");
    unsetenv("HTTPS_PROXY");
}

static void test_market_fetch_coin(void) {
    Coin coin;
    memset(&coin, 0, sizeof(coin));
    assert(market_get_coin("BTC", &coin) == 0);
    assert(strcmp(coin.symbol, "BTC") == 0);
    assert(coin.price_usd > 0);
    assert(coin.last_updated[0] != '\0');
}

static void test_market_conversion(void) {
    Coin btc;
    Coin eth;
    memset(&btc, 0, sizeof(btc));
    memset(&eth, 0, sizeof(eth));
    assert(market_get_coin("BTC", &btc) == 0);
    assert(market_get_coin("ETH", &eth) == 0);

    Fixed result = 0;
    Fixed rate = 0;

    assert(convert_calculate(FIXED_SCALE / 2, btc.price_usd, eth.price_usd, &result, &rate) == CRYPTEX_OK);
    assert(result == fixed_mul_div(FIXED_SCALE / 2, btc.price_usd, eth.price_usd));

    assert(convert_calculate(FIXED_SCALE / 2, btc.price_usd, FIXED_ONE, &result, &rate) == CRYPTEX_OK);
    assert(result == fixed_mul_div(FIXED_SCALE / 2, btc.price_usd, FIXED_ONE));
}

int main(void) {
    assert(api_client_init() == CRYPTEX_OK);

    test_api_get_success();
    test_api_get_not_found();
    test_market_fetch_coin();
    test_market_conversion();
    test_market_fiat_rates();
    test_api_get_connection_failure();

    api_client_cleanup();
    printf("[TEST] test_api_client PASSED.\n");
    return 0;
}
