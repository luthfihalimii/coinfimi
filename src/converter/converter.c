#include "converter.h"

static int is_valid_price(Fixed price) {
    return price > 0 && price != FIXED_INVALID;
}

Fixed convert_currency(Fixed amount, Fixed from_price, Fixed to_price) {
    if (amount <= 0 || amount == FIXED_INVALID ||
        !is_valid_price(from_price) || !is_valid_price(to_price)) {
        return FIXED_INVALID;
    }
    return fixed_mul_div(amount, from_price, to_price);
}

CryptexStatus convert_calculate(Fixed amount, Fixed from_price, Fixed to_price,
                                Fixed *out_result, Fixed *out_rate) {
    if (amount <= 0 || amount == FIXED_INVALID ||
        !is_valid_price(from_price) || !is_valid_price(to_price)) {
        return CRYPTEX_ERR_INVALID_PARAM;
    }
    if (!out_result || !out_rate) {
        return CRYPTEX_ERR_INVALID_PARAM;
    }

    Fixed rate = fixed_mul_div(FIXED_ONE, from_price, to_price);
    Fixed result = convert_currency(amount, from_price, to_price);
    if (rate == FIXED_INVALID || result == FIXED_INVALID) {
        return CRYPTEX_ERR_CALCULATION;
    }

    *out_rate = rate;
    *out_result = result;
    return CRYPTEX_OK;
}
