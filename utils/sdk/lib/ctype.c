#include <ctype.h>

int isalnum(int ch)
{
    return isalpha(ch) || isdigit(ch);
}

int isalpha(int ch)
{
    return (ch >= 'A' && ch <= 'Z') ||
           (ch >= 'a' && ch <= 'z');
}

int iscntrl(int ch)
{
    return (ch >= 0 && ch < 32) || ch == 127;
}

int isdigit(int ch)
{
    return ch >= '0' && ch <= '9';
}

int isgraph(int ch)
{
    return ch >= 33 && ch <= 126;
}

int islower(int ch)
{
    return ch >= 'a' && ch <= 'z';
}

int isprint(int ch)
{
    return ch >= 32 && ch <= 126;
}

int ispunct(int ch)
{
    return isgraph(ch) && !isalnum(ch);
}

int isspace(int ch)
{
    return ch == ' ' ||
           ch == '\t' ||
           ch == '\n' ||
           ch == '\v' ||
           ch == '\f' ||
           ch == '\r';
}

int isupper(int ch)
{
    return ch >= 'A' && ch <= 'Z';
}

int isxdigit(int ch)
{
    return isdigit(ch) ||
           (ch >= 'A' && ch <= 'F') ||
           (ch >= 'a' && ch <= 'f');
}

int tolower(int ch)
{
    if (isupper(ch)) {
        return ch + ('a' - 'A');
    }

    return ch;
}

int toupper(int ch)
{
    if (islower(ch)) {
        return ch - ('a' - 'A');
    }

    return ch;
}
