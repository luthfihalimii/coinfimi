/* Deterministic mutation-based fuzz driver for the JSON parser.
 * No libFuzzer needed: the same seed always produces the same corpus. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cryptex.h"
#include "utils/json_parser.h"

#define FUZZ_ITERATIONS 20000
#define FUZZ_BUFFER_SIZE 4096

static const char *const SEEDS[] = {
    "{\"id\":\"btc-bitcoin\",\"name\":\"Bitcoin\",\"symbol\":\"BTC\","
    "\"last_updated\":\"2026-11-04T04:00:16Z\","
    "\"quotes\":{\"USD\":{\"price\":76400.65773097219,"
    "\"percent_change_24h\":-0.55,\"market_cap\":1536243186271},"
    "\"IDR\":{\"price\":1600000},\"EUR\":{\"price\":90000}}",
    "{\"id\":\"x\",\"name\":\"X\",\"symbol\":\"X\",\"quotes\":{\"USD\":{\"price\":1}}}",
    "{\"quotes\":{\"USD\":{\"price\":0,\"nested\":[1,2,3]}}}",
    "[{\"price\":1},{\"price\":2}]",
    "{\"id\":null,\"name\":\"\",\"symbol\":\"USD\",\"quotes\":null}",
    ""
};

static uint32_t s_state = 0xC0FFEEu;

static uint32_t next_random(void) {
    s_state = s_state * 1664525u + 1013904223u;
    return s_state >> 8;
}

static void check(const char *input, const char *currency) {
    Coin coin;
    memset(&coin, 0, sizeof(coin));
    if (parse_coin_data(input, currency, &coin) == 0) {
        assert(coin.price_usd > 0);
    }
}

static void mutate(char *buffer, size_t length) {
    int mutations = 1 + (int)(next_random() % 6);
    for (int i = 0; i < mutations && length > 0; i++) {
        size_t position = next_random() % length;
        switch (next_random() % 3) {
            case 0:
                buffer[position] = (char)(next_random() & 0xFF);
                break;
            case 1:
                if (length + 1 < FUZZ_BUFFER_SIZE) {
                    memmove(buffer + position + 1, buffer + position, length - position + 1);
                    buffer[position] = (char)(next_random() & 0xFF);
                    length++;
                }
                break;
            default:
                buffer[position] = '\0';
                length = position;
                break;
        }
    }
    buffer[length] = '\0';
}

int main(void) {
    printf("[FUZZ] Running deterministic JSON parser fuzzer...\n");
    char buffer[FUZZ_BUFFER_SIZE];
    const size_t seed_count = sizeof(SEEDS) / sizeof(SEEDS[0]);
    const char *const currencies[] = {"USD", "IDR", "EUR", "UNKNOWN"};

    for (int iteration = 0; iteration < FUZZ_ITERATIONS; iteration++) {
        const char *seed = SEEDS[next_random() % seed_count];
        size_t length = strlen(seed);
        if (length >= sizeof(buffer)) {
            continue;
        }
        memcpy(buffer, seed, length + 1);
        mutate(buffer, length);
        check(buffer, currencies[next_random() % 4]);
    }

    for (int iteration = 0; iteration < 2000; iteration++) {
        size_t length = next_random() % 256;
        for (size_t i = 0; i < length; i++) {
            buffer[i] = (char)(next_random() & 0xFF);
        }
        buffer[length] = '\0';
        check(buffer, "USD");
    }

    printf("[FUZZ] test_fuzz_json_parser PASSED.\n");
    return 0;
}
