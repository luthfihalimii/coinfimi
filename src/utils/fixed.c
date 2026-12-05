#include "fixed.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

__extension__ typedef __int128 fixed_wide;

static int parse_unsigned(const char **cursor, fixed_wide *out) {
    const char *p = *cursor;
    fixed_wide value = 0;
    int digits = 0;

    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (fixed_wide)(*p - '0');
        if (value > (fixed_wide)INT64_MAX / FIXED_SCALE + 1) {
            return -1;
        }
        p++;
        digits++;
    }
    if (digits == 0) {
        return -1;
    }
    *cursor = p;
    *out = value;
    return 0;
}

int fixed_parse(const char *text, Fixed *out) {
    if (!text || !out || *text == '\0') {
        return -1;
    }

    const char *p = text;
    int negative = 0;
    if (*p == '+' || *p == '-') {
        negative = (*p == '-');
        p++;
    }

    fixed_wide whole = 0;
    if (parse_unsigned(&p, &whole) != 0) {
        return -1;
    }

    uint64_t fraction = 0;
    int fraction_digits = 0;
    if (*p == '.') {
        p++;
        while (*p >= '0' && *p <= '9') {
            if (fraction_digits >= 8) {
                return -1;
            }
            fraction = fraction * 10 + (uint64_t)(*p - '0');
            fraction_digits++;
            p++;
        }
        if (fraction_digits == 0) {
            return -1;
        }
        while (fraction_digits < 8) {
            fraction *= 10;
            fraction_digits++;
        }
    }

    if (*p != '\0') {
        return -1;
    }

    fixed_wide magnitude = whole * FIXED_SCALE + (fixed_wide)fraction;
    if (negative) {
        if (magnitude > (fixed_wide)INT64_MAX + 1) {
            return -1;
        }
        *out = (magnitude == (fixed_wide)INT64_MAX + 1) ? INT64_MIN : -(Fixed)magnitude;
    } else {
        if (magnitude > (fixed_wide)INT64_MAX) {
            return -1;
        }
        *out = (Fixed)magnitude;
    }
    return 0;
}

Fixed fixed_from_double(double value) {
    if (!isfinite(value) || value <= 0.0 ||
        value >= (double)INT64_MAX / (double)FIXED_SCALE) {
        return FIXED_INVALID;
    }
    double scaled = round(value * (double)FIXED_SCALE);
    if (scaled >= 0x1p63) {
        return FIXED_INVALID;
    }
    return (Fixed)scaled;
}

void fixed_to_string(Fixed value, char *out, size_t size) {
    fixed_to_precision(value, 8, out, size);
}

void fixed_to_precision(Fixed value, int decimals, char *out, size_t size) {
    if (!out || size == 0) {
        return;
    }
    if (decimals < 0) {
        decimals = 0;
    }
    if (decimals > 8) {
        decimals = 8;
    }

    int negative = value < 0;
    uint64_t magnitude = negative ? (uint64_t)(-(value + 1)) + 1ULL : (uint64_t)value;

    int shift = 8 - decimals;
    uint64_t divisor = 1;
    for (int i = 0; i < shift; i++) {
        divisor *= 10;
    }
    uint64_t rounded = magnitude / divisor;
    if (shift > 0 && magnitude % divisor >= divisor / 2) {
        rounded++;
    }

    /* rounded is in 10^-decimals units; split using the decimal base. */
    uint64_t base = 1;
    for (int i = 0; i < decimals; i++) {
        base *= 10;
    }
    uint64_t whole = rounded / base;
    uint64_t fraction = rounded % base;

    char digits[32];
    char body[64];
    snprintf(digits, sizeof(digits), "%llu", (unsigned long long)whole);
    if (decimals > 0) {
        char frac[24];
        snprintf(frac, sizeof(frac), "%0*llu", decimals, (unsigned long long)fraction);
        snprintf(body, sizeof(body), "%s.%s", digits, frac);
    } else {
        snprintf(body, sizeof(body), "%s", digits);
    }

    int written = snprintf(out, size, "%s%s", negative ? "-" : "", body);
    if (written < 0 || (size_t)written >= size) {
        out[0] = '\0';
    }
}

Fixed fixed_mul_div(Fixed amount, Fixed numerator, Fixed denominator) {
    if (denominator <= 0) {
        return FIXED_INVALID;
    }
    fixed_wide result = ((fixed_wide)amount * (fixed_wide)numerator) / (fixed_wide)denominator;
    if (result > (fixed_wide)INT64_MAX || result < (fixed_wide)INT64_MIN) {
        return FIXED_INVALID;
    }
    return (Fixed)result;
}
