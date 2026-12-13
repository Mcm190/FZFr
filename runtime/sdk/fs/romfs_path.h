// From MacNativeGames games/totk/runtime/romfs_path.h @ b75be8cf (MIT, Copyright (c) 2026 MacNativeGames
// contributors).
// RomFS path validation shared by the runtime (romfs.c) and its probe (fs_host.c probe_fs).
#pragma once
#include <stddef.h>
#include <string.h>

// A RomFS-relative path: non-empty, no leading '/', no '\', no empty, "." or ".." component.
static inline int romfs_path_valid_relative(const char *path) {
    if (!path || !*path || *path == '/' || strchr(path, '\\')) return 0;
    for (const char *part = path; *part;) {
        const char *end = strchr(part, '/');
        size_t size = end ? (size_t)(end - part) : strlen(part);
        if (!size || (size == 1 && part[0] == '.') || (size == 2 && part[0] == '.' && part[1] == '.')) return 0;
        if (!end) break;
        part = end + 1;
    }
    return 1;
}

enum { ROMFS_PATH_CAP = 1024 };

// "<mount>:/<path>" -> "<path>" in buf (ROMFS_PATH_CAP bytes), or NULL. Repeated separators count as one, as the
// console's path normalization has them: audio stream requests join a mount root and a leading-slash resource
// ("content://Sound/..."), and FAST Fusion opens "rom:/particles//stripe.w3p". Traversal and backslashes are rejected.
static inline const char *romfs_path_relative(const char *mount, const char *path, char *buf) {
    if (!mount || !*mount || !path) return NULL;
    size_t size = strlen(mount), n = 0;
    if (strncmp(path, mount, size) || path[size] != ':' || path[size + 1] != '/') return NULL;
    for (const char *c = path + size + 1; *c; c++) {
        if (*c == '/' && (!n || c[-1] == '/')) continue;   // a leading or repeated one
        if (n + 1 >= ROMFS_PATH_CAP) return NULL;
        buf[n++] = *c;
    }
    buf[n] = 0;
    return romfs_path_valid_relative(buf) ? buf : NULL;
}
