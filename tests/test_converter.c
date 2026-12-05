#include <stdio.h>
#include <assert.h>
#include <string.h>
#include "cryptex.h"
#include "converter/converter.h"

static void test_convert_currency_basic(void) {
    /* 0.5 BTC at $95,000 to ETH at $3,200 -> 14.84375 ETH */
    Fixed result = convert_currency(FIXED_SCALE / 2, 95000 * FIXED_SCALE, 3200 * FIXED_SCALE);
    assert(result == 1484375000LL);

    /* 0.5 BTC at $95,000 to USD ($1 per USD) -> $47,500 */
    result = convert_currency(FIXED_SCALE / 2, 95000 * FIXED_SCALE, FIXED_ONE);
    assert(result == 4750000000000LL);

    /* $1,000 to BTC at $95,000 -> 1000 / 95000 */
    result = convert_currency(1000 * FIXED_SCALE, FIXED_ONE, 95000 * FIXED_SCALE);
    char text[32];
    fixed_to_precision(result, 8, text, sizeof(text));
    assert(strcmp(text, "0.01052631") == 0);
}

static void test_convert_currency_invalid(void) {
    assert(convert_currency(0, 95000 * FIXED_SCALE, 3200 * FIXED_SCALE) == FIXED_INVALID);
    assert(convert_currency(-5 * FIXED_SCALE, 95000 * FIXED_SCALE, 3200 * FIXED_SCALE) == FIXED_INVALID);
    assert(convert_currency(FIXED_ONE, 0, 3200 * FIXED_SCALE) == FIXED_INVALID);
    assert(convert_currency(FIXED_ONE, 95000 * FIXED_SCALE, 0) == FIXED_INVALID);
    assert(convert_currency(FIXED_ONE, FIXED_INVALID, 3200 * FIXED_SCALE) == FIXED_INVALID);
}

static void test_convert_calculate_status(void) {
    Fixed result = 0;
    Fixed rate = 0;

    CryptexStatus status = convert_calculate(FIXED_SCALE / 2, 95000 * FIXED_SCALE,
                                             3200 * FIXED_SCALE, &result, &rate);
    assert(status == CRYPTEX_OK);
    assert(rate == 2968750000LL);
    assert(result == 1484375000LL);

    assert(convert_calculate(FIXED_ONE, 100 * FIXED_SCALE, 50 * FIXED_SCALE, NULL, &rate)
           == CRYPTEX_ERR_INVALID_PARAM);
    assert(convert_calculate(FIXED_ONE, 100 * FIXED_SCALE, 50 * FIXED_SCALE, &result, NULL)
           == CRYPTEX_ERR_INVALID_PARAM);
}

static void test_fixed_parser(void) {
    Fixed value = 0;
    assert(fixed_parse("0.5", &value) == 0 && value == 50000000LL);
    assert(fixed_parse("1", &value) == 0 && value == FIXED_ONE);
    assert(fixed_parse("1.12345678", &value) == 0 && value == 112345678LL);
    assert(fixed_parse("1.123456789", &value) != 0);
    assert(fixed_parse("abc", &value) != 0);
    assert(fixed_parse("", &value) != 0);
    assert(fixed_parse("1e3", &value) != 0);
    assert(fixed_parse("9223372036854775807", &value) != 0);
    assert(fixed_parse("18446744073709551615", &value) != 0);
    assert(fixed_parse("18446744073709551617", &value) != 0);
    assert(fixed_parse("92233720369", &value) != 0);
    assert(fixed_parse("-1.5", &value) == 0 && value == -150000000LL);

    char text[32];
    fixed_to_string(1484375000LL, text, sizeof(text));
    assert(strcmp(text, "14.84375000") == 0);
    fixed_to_precision(1484375000LL, 2, text, sizeof(text));
    assert(strcmp(text, "14.84") == 0);
    fixed_to_precision(1484375000LL, 3, text, sizeof(text));
    assert(strcmp(text, "14.844") == 0);
}

int main(void) {
    printf("[TEST] Running test_converter...\n");
    test_convert_currency_basic();
    test_convert_currency_invalid();
    test_convert_calculate_status();
    test_fixed_parser();
    printf("[TEST] test_converter PASSED.\n");
    return 0;
}
