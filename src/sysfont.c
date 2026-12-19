#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "sysfont.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#define popen _popen
#define pclose _pclose
#ifndef S_ISREG
#define S_ISREG(m) (((m) & S_IFMT) == S_IFREG)
#endif
#endif

/* Existing regular file with a supported font extension */
static bool usable(const char *p) {
    const char *dot = strrchr(p, '.');
    const char *sep = strrchr(p, '/');
    if (!dot || (sep && dot < sep)) {
        return false;
    }
    char ext[5] = { 0 };
    size_t n = strlen(dot);
    if (n != 4) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        ext[i] = (char) tolower((unsigned char) dot[i]);
    }
    if (strcmp(ext, ".ttf") && strcmp(ext, ".otf") && strcmp(ext, ".ttc")) {
        return false;
    }
    struct stat st;
    return stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

static bool copy(char *out, size_t cap, const char *p) {
    size_t n = strlen(p);
    if (n + 1 > cap) {
        return false;
    }
    memcpy(out, p, n + 1);
    return true;
}

#if !defined(_WIN32) && !defined(__APPLE__)
/* Ask fc-match for the default sans serif face */
static bool fontconfig(char *out, size_t cap) {
    FILE *f = popen("fc-match --format=%{file} sans-serif:style=Regular 2>/dev/null", "r");
    if (!f) {
        return false;
    }
    char buf[4096];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    pclose(f);
    buf[n] = 0;
    while (n > 0 && isspace((unsigned char) buf[n - 1])) {
        buf[--n] = 0;
    }
    char *p = buf;
    while (isspace((unsigned char) *p)) {
        p++;
    }
    return usable(p) && copy(out, cap, p);
}
#endif

bool sysfont_find(char *out, size_t cap) {
    if (!out || !cap) {
        return false;
    }
#if defined(_WIN32)
    const char *win = getenv("WINDIR");
    char dir[1024];
    snprintf(dir, sizeof dir, "%s\\Fonts", win && *win ? win : "C:\\Windows");
    static const char *const names[] = { "segoeui.ttf", "arial.ttf", "tahoma.ttf" };
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        char p[1200];
        snprintf(p, sizeof p, "%s\\%s", dir, names[i]);
        if (usable(p) && copy(out, cap, p)) {
            return true;
        }
    }
#elif defined(__APPLE__)
    static const char *const paths[] = {
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/Helvetica.ttc",
        "/Library/Fonts/Arial.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
    };
    for (size_t i = 0; i < sizeof paths / sizeof *paths; i++) {
        if (usable(paths[i]) && copy(out, cap, paths[i])) {
            return true;
        }
    }
#else
    if (fontconfig(out, cap)) {
        return true;
    }
    static const char *const dirs[] = { "/usr/share/fonts", "/usr/local/share/fonts", "/usr/X11R6/lib/X11/fonts" };
    static const char *const names[] = {
        "noto/NotoSans-Regular.ttf",
        "truetype/noto/NotoSans-Regular.ttf",
        "google-noto/NotoSans-Regular.ttf",
        "TTF/DejaVuSans.ttf",
        "truetype/dejavu/DejaVuSans.ttf",
        "dejavu/DejaVuSans.ttf",
        "liberation/LiberationSans-Regular.ttf",
        "truetype/liberation/LiberationSans-Regular.ttf",
        "TTF/LiberationSans-Regular.ttf",
    };
    for (size_t d = 0; d < sizeof dirs / sizeof *dirs; d++) {
        for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
            char p[512];
            snprintf(p, sizeof p, "%s/%s", dirs[d], names[i]);
            if (usable(p) && copy(out, cap, p)) {
                return true;
            }
        }
    }
#endif
    return false;
}
