#include <stdlib.h>
#include <ctype.h>
#include <limits.h>

static unsigned int rand_state = 1;

/* Absolute values */

int abs(int value)
{
    return value < 0 ? -value : value;
}

long labs(long value)
{
    return value < 0L ? -value : value;
}

/* String conversion */

int atoi(const char *str)
{
    return (int)strtol(str, 0, 10);
}

long atol(const char *str)
{
    return strtol(str, 0, 10);
}

static int digit_value(int ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }

    if (ch >= 'a' && ch <= 'z') {
        return ch - 'a' + 10;
    }

    if (ch >= 'A' && ch <= 'Z') {
        return ch - 'A' + 10;
    }

    return -1;
}

unsigned long strtoul(
    const char *str,
    char **endptr,
    int base)
{
    const char *p = str;
    unsigned long value = 0;
    unsigned long cutoff;
    unsigned long cutlim;
    int negative = 0;
    int digit;
    int any = 0;
    int overflow = 0;

    while (isspace((unsigned char)*p)) {
        ++p;
    }

    if (*p == '-') {
        negative = 1;
        ++p;
    } else if (*p == '+') {
        ++p;
    }

    if (base != 0 && (base < 2 || base > 36)) {
        if (endptr != 0) {
            *endptr = (char *)str;
        }
        return 0;
    }

    if ((base == 0 || base == 16) &&
        p[0] == '0' &&
        (p[1] == 'x' || p[1] == 'X')) {
        if (digit_value(p[2]) >= 0 &&
            digit_value(p[2]) < 16) {
            p += 2;
            base = 16;
        }
    }

    if (base == 0) {
        if (*p == '0') {
            base = 8;
        } else {
            base = 10;
        }
    }

    cutoff = ULONG_MAX / (unsigned long)base;
    cutlim = ULONG_MAX % (unsigned long)base;

    while (1) {
        digit = digit_value((unsigned char)*p);

        if (digit < 0 || digit >= base) {
            break;
        }

        any = 1;

        if (value > cutoff ||
            (value == cutoff &&
             (unsigned long)digit > cutlim)) {
            overflow = 1;
        } else if (!overflow) {
            value = value * (unsigned long)base +
                    (unsigned long)digit;
        }

        ++p;
    }

    if (endptr != 0) {
        *endptr = (char *)(any ? p : str);
    }

    if (!any) {
        return 0;
    }

    if (overflow) {
        return ULONG_MAX;
    }

    if (negative) {
        return 0UL - value;
    }

    return value;
}

long strtol(
    const char *str,
    char **endptr,
    int base)
{
    const char *p = str;
    unsigned long value;
    unsigned long limit;
    int negative = 0;
    int digit;
    int any = 0;
    int overflow = 0;
    unsigned long cutoff;
    unsigned long cutlim;

    while (isspace((unsigned char)*p)) {
        ++p;
    }

    if (*p == '-') {
        negative = 1;
        ++p;
    } else if (*p == '+') {
        ++p;
    }

    if (base != 0 && (base < 2 || base > 36)) {
        if (endptr != 0) {
            *endptr = (char *)str;
        }
        return 0L;
    }

    if ((base == 0 || base == 16) &&
        p[0] == '0' &&
        (p[1] == 'x' || p[1] == 'X')) {
        if (digit_value(p[2]) >= 0 &&
            digit_value(p[2]) < 16) {
            p += 2;
            base = 16;
        }
    }

    if (base == 0) {
        base = (*p == '0') ? 8 : 10;
    }

    limit = negative
        ? (unsigned long)(-(LONG_MIN + 1L)) + 1UL
        : (unsigned long)LONG_MAX;

    cutoff = limit / (unsigned long)base;
    cutlim = limit % (unsigned long)base;

    value = 0;

    while (1) {
        digit = digit_value((unsigned char)*p);

        if (digit < 0 || digit >= base) {
            break;
        }

        any = 1;

        if (value > cutoff ||
            (value == cutoff &&
             (unsigned long)digit > cutlim)) {
            overflow = 1;
        } else if (!overflow) {
            value = value * (unsigned long)base +
                    (unsigned long)digit;
        }

        ++p;
    }

    if (endptr != 0) {
        *endptr = (char *)(any ? p : str);
    }

    if (!any) {
        return 0L;
    }

    if (overflow) {
        return negative ? LONG_MIN : LONG_MAX;
    }

    if (negative) {
        if (value == limit) {
            return LONG_MIN;
        }

        return -(long)value;
    }

    return (long)value;
}

/* Pseudorandom numbers */

void srand(unsigned int seed)
{
    rand_state = seed;
}

int rand(void)
{
    rand_state = rand_state * 25173U + 13849U;

    return rand_state & RAND_MAX;
}