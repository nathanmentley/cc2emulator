#include <string.h>

void *memcpy(void *dest, const void *src, size_t n)
{
    volatile unsigned char *d;
    const volatile unsigned char *s;

    d = (volatile unsigned char *)dest;
    s = (const volatile unsigned char *)src;

    while (n != 0) {
        *d++ = *s++;
        --n;
    }

    return dest;
}

void *memset(void *dest, int value, size_t n)
{
    volatile unsigned char *d;
    unsigned char byte;

    d = (volatile unsigned char *)dest;
    byte = (unsigned char)value;

    while (n != 0) {
        *d++ = byte;
        --n;
    }

    return dest;
}

int memcmp(const void *lhs, const void *rhs, size_t n)
{
    const unsigned char *a = (const unsigned char *)lhs;
    const unsigned char *b = (const unsigned char *)rhs;

    while (n != 0) {
        if (*a != *b) {
            return (int)*a - (int)*b;
        }

        ++a;
        ++b;
        --n;
    }

    return 0;
}

size_t strlen(const char *str)
{
    size_t len = 0;

    while (str[len] != '\0') {
        ++len;
    }

    return len;
}

int strcmp(const char *lhs, const char *rhs)
{
    const unsigned char *a = (const unsigned char *)lhs;
    const unsigned char *b = (const unsigned char *)rhs;

    while (*a != '\0' && *a == *b) {
        ++a;
        ++b;
    }

    return (int)*a - (int)*b;
}

char *strcpy(char *dest, const char *src)
{
    char *result = dest;

    while ((*dest++ = *src++) != '\0') {
    }

    return result;
}

char *strncpy(char *dest, const char *src, size_t n)
{
    char *result = dest;

    while (n != 0 && *src != '\0') {
        *dest++ = *src++;
        --n;
    }

    while (n != 0) {
        *dest++ = '\0';
        --n;
    }

    return result;
}

char *strcat(char *dest, const char *src)
{
    char *result = dest;

    while (*dest != '\0') {
        ++dest;
    }

    while ((*dest++ = *src++) != '\0') {
    }

    return result;
}

char *strncat(char *dest, const char *src, size_t n)
{
    char *result = dest;

    while (*dest != '\0') {
        ++dest;
    }

    while (n != 0 && *src != '\0') {
        *dest++ = *src++;
        --n;
    }

    *dest = '\0';

    return result;
}

char *strchr(const char *str, int ch)
{
    char target = (char)ch;

    while (*str != '\0') {
        if (*str == target) {
            return (char *)str;
        }

        ++str;
    }

    if (target == '\0') {
        return (char *)str;
    }

    return NULL;
}

char *strrchr(const char *str, int ch)
{
    const char *result = NULL;
    char target = (char)ch;

    while (*str != '\0') {
        if (*str == target) {
            result = str;
        }

        ++str;
    }

    if (target == '\0') {
        return (char *)str;
    }

    return (char *)result;
}

char *strstr(const char *haystack, const char *needle)
{
    const char *h;
    const char *n;

    if (*needle == '\0') {
        return (char *)haystack;
    }

    while (*haystack != '\0') {
        h = haystack;
        n = needle;

        while (*n != '\0' && *h == *n) {
            ++h;
            ++n;
        }

        if (*n == '\0') {
            return (char *)haystack;
        }

        ++haystack;
    }

    return NULL;
}
