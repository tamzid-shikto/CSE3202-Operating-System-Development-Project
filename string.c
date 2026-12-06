/* string.c - String utility implementations */
#include "string.h"

size_t strlen(const char* str) {
    size_t len = 0;
    while (str[len]) {
        len++;
    }
    return len;
}

int strcmp(const char* str1, const char* str2) {
    while (*str1 && (*str1 == *str2)) {
        str1++;
        str2++;
    }
    return *(unsigned char*)str1 - *(unsigned char*)str2;
}

char* strcpy(char* dest, const char* src) {
    char* original_dest = dest;
    while ((*dest++ = *src++));
    return original_dest;
}

char *str(int n) {
    static char s[12];
    int i = 11, neg = n < 0;

    if (neg) n = -n;
    do { s[--i] = '0' + n % 10; } while (n /= 10);
    if (neg) s[--i] = '-';

    return s + i;
}

char *argv(char *cmd, int index) {
    static char word[32];
    int len = 0;

    while (1) {
        while (*cmd == ' ') cmd++;                  /* skip spaces */
        if (*cmd == '\0') { word[0] = '\0'; return word; }   /* no such word */
        if (index-- == 0) break;                    /* found the wanted word */
        while (*cmd && *cmd != ' ') cmd++;          /* skip this word */
    }

    while (*cmd && *cmd != ' ' && len < 31)
        word[len++] = *cmd++;
    word[len] = '\0';
    return word;
}