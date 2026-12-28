# Standard C Library (subset)

Provided by `lib/*.c` and headers in `include/`.

## ctype.h
`isalnum, isalpha, iscntrl, isdigit, isgraph, islower, isprint, ispunct, isspace, isupper, isxdigit, tolower, toupper`

## stdlib.h
`abs, labs, atoi, atol, strtol, strtoul, rand, srand, memcpy, memset`

## string.h
`strlen, strcpy, strncpy, strcat, strncat, strcmp, strchr, strrchr, strstr, memcmp, memcpy, memset`

## stdio.h / stdint.h / stddef.h / limits.h / stdbool.h
Standard definitions as available in `include/`.

## Example
```c
#include <string.h>
#include <stdlib.h>
int main(void){ char buf[16]; strcpy(buf, "hi"); return strlen(buf); }
```
