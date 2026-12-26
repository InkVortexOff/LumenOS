#ifndef LUMEN_LIB_H
#define LUMEN_LIB_H

#include "types.h"

void *memset(void *dst, int c, size_t n);
void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
size_t strnlen(const char *s, size_t max);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
char *strcpy(char *dst, const char *src);
char *strncpy(char *dst, const char *src, size_t n);
char *strcat(char *dst, const char *src);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strstr(const char *hay, const char *needle);
int atoi(const char *s);
int is_space(int c);
int is_digit(int c);
int is_alpha(int c);
int is_alnum(int c);
int to_lower(int c);
int to_upper(int c);
u32 utf8_decode_cp(const char *s, int *len);
int utf8_encode(u32 cp, char *out);
int utf8_next(const char *s, u32 *cp);
int utf8_prev(const char *s, int pos);

int kvsnprintf(char *buf, size_t n, const char *fmt, va_list ap);
int ksnprintf(char *buf, size_t n, const char *fmt, ...);
u64 parse_u64(const char *s, const char **end);

#endif
