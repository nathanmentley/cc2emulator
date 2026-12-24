#ifndef CC2_STDLIB_H
#define CC2_STDLIB_H

#include <stddef.h>

/* Absolute values */
int abs(int value);
long labs(long value);

/* String conversion */
int atoi(const char *str);
long atol(const char *str);

long strtol(const char *str, char **endptr, int base);
unsigned long strtoul(const char *str, char **endptr, int base);

/* Pseudorandom numbers */
#define RAND_MAX 32767

int rand(void);
void srand(unsigned int seed);

#endif