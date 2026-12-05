#ifndef CRYPTEX_CONVERTER_H
#define CRYPTEX_CONVERTER_H

#include "cryptex.h"

/* Fixed-point conversion: amount * from_price / to_price.
 * Returns FIXED_INVALID on invalid input or overflow. */
Fixed convert_currency(Fixed amount, Fixed from_price, Fixed to_price);

/* Status-based conversion; also returns the exchange rate (from_price / to_price). */
CryptexStatus convert_calculate(Fixed amount, Fixed from_price, Fixed to_price,
                                Fixed *out_result, Fixed *out_rate);

#endif /* CRYPTEX_CONVERTER_H */
