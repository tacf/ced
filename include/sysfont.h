#ifndef FUI_SYSFONT_H
#define FUI_SYSFONT_H

#include <stdbool.h>
#include <stddef.h>

/* Find a regular sans serif system font. Writes its path to out. */
bool sysfont_find(char *out, size_t cap);

#endif
