#ifndef CRYPTEX_FIXED_H
#define CRYPTEX_FIXED_H

#include <stddef.h>
#include <stdint.h>

/* Money is stored as scaled integer: 1 unit = 1/100000000 of a currency. */
#define FIXED_SCALE 100000000LL
#define FIXED_ONE FIXED_SCALE

typedef int64_t Fixed;
#define FIXED_INVALID INT64_MIN

/* Strict decimal parser: optional sign, digits, optional dot + at most 8 digits.
 * Rejects overflow, trailing characters and empty input. */
int fixed_parse(const char *text, Fixed *out);

/* Converts a JSON number (already parsed as double by cJSON) to fixed-point.
 * Returns FIXED_INVALID for non-finite, non-positive or out-of-range values. */
Fixed fixed_from_double(double value);

/* Exact decimal output, always 8 fractional digits. */
void fixed_to_string(Fixed value, char *out, size_t size);

/* Rounded output with a chosen number of fractional digits (0-8). */
void fixed_to_precision(Fixed value, int decimals, char *out, size_t size);

/* amount * numerator / denominator, computed in 128-bit intermediate.
 * Returns FIXED_INVALID on overflow or non-positive denominator. */
Fixed fixed_mul_div(Fixed amount, Fixed numerator, Fixed denominator);

#endif /* CRYPTEX_FIXED_H */
