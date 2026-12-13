// The optional third-party libraries downloaded when the settings pick them (libs_fetch.h). Players had to find these
// DLLs and copy them beside FZFr.exe by hand (#788, #803); none ships in the package, as NVIDIA's licence forbids
// distributing DLSS's files on their own, so each is downloaded directly from its official source and checked against
// the size and sha256 pinned in tools/prepare/libs.tsv.
//
// Downloaded natively without needing setup/ or Python beside the built game: WinHTTP (loaded dynamically from
// winhttp.dll) on Windows, curl/wget on Linux, with streaming SHA-256 verification and atomic .part -> rename.
#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include "ui/launcher/launcher_proc.h"
#endif

#include "ui/launcher/libs_fetch.h"

extern "C" {
#include "cfg.h"
#include "platform/platform.h"
#include "sha256.h"
#ifdef _WIN32
#include "utf16.h"
#endif
void rt_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
}

namespace {

struct LibSpec {
    const char *feature;
    const char *file;
    long long size;
    const char *sha256;
    const char *url;
};

// Keep in sync with tools/prepare/libs.tsv.
#ifdef _WIN32
static const LibSpec kLibs[] = {
    {"dlss", "nvngx_dlss.dll", 58956912ll,
     "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e",
     "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/rel/nvngx_dlss.dll"},
    {"dlssg", "nvngx_dlssg.dll", 7506544ll,
     "8d59d49b36410dd6b62fef2503a5871d347415bd85d943fa0848563a95dd50c7",
     "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Windows_x86_64/rel/nvngx_dlssg.dll"},
    {"fsr3", "amd_fidelityfx_loader_vk.dll", 39184ll,
     "38a56a01fb3565c0757d9f5c1e4e69de4b65e5f2e5769b323b200dc1f142bab9",
     "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/signedbin/amd_fidelityfx_loader_vk.dll"},
    {"fsr3", "amd_fidelityfx_upscaler_vk.dll", 36135696ll,
     "4a7e895af6e0b615d40a84d59eb8c2b1054ad91cdd0c739567940270d51bdab7",
     "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/signedbin/amd_fidelityfx_upscaler_vk.dll"},
    {"fsr3fg", "amd_fidelityfx_framegeneration_vk.dll", 36806928ll,
     "d002dabff8c5e71eaa715fc99438cd4dc81230262a7897b16bc402efec3498b4",
     "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/Kits/FidelityFX/signedbin/amd_fidelityfx_framegeneration_vk.dll"},
    {"renhdrum", "renhdrum.dll", 823808ll,
     "c6859c17ad0f9f689ffa00028ab0066454d199c25a98e3fb68f136d1d0049669",
     "https://github.com/trzz1214/RenHDrum/releases/download/v0.5.0/renhdrum.dll"},
};
#else
static const LibSpec kLibs[] = {
    {"dlss", "libnvidia-ngx-dlss.so.310.9.16", 59481944ll,
     "30982c937afed85c96b8d313323de9a650a2eec6de1bb0f714b21750f4ce98f6",
     "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Linux_x86_64/rel/libnvidia-ngx-dlss.so.310.9.16"},
    {"dlssg", "libnvidia-ngx-dlssg.so.310.9.16", 7391232ll,
     "574839cae01c835de4d5845c36ca9cf75361f8160bd52397142c36a24e29e6f7",
     "https://raw.githubusercontent.com/NVIDIA/DLSS/v310.9.16/lib/Linux_x86_64/rel/libnvidia-ngx-dlssg.so.310.9.16"},
};
#endif

static SDL_Mutex *g_lock;
static LibsState g_state;
static char g_pending[64];   // asked for while a fetch ran: started when it ends

struct Job {
    char features[64];
    char dest[PLAT_PATH_MAX];
};

static bool has_feature(const char *csv, const char *feat) {
    size_t flen = strlen(feat);
    const char *p = csv;
    while (*p) {
        const char *c = strchr(p, ',');
        size_t len = c ? (size_t)(c - p) : strlen(p);
        if (len == flen && !memcmp(p, feat, flen)) return true;
        if (!c) break;
        p = c + 1;
    }
    return false;
}

static void hex_sha256(const uint8_t digest[32], char out[65]) {
    static const char hex[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) out[i * 2] = hex[digest[i] >> 4], out[i * 2 + 1] = hex[digest[i] & 15];
    out[64] = 0;
}

static void update_done(long long done) {
    SDL_LockMutex(g_lock);
    g_state.done = done;
    SDL_UnlockMutex(g_lock);
}

#ifdef _WIN32
struct WinHttpApi {
    decltype(&WinHttpOpen) open;
    decltype(&WinHttpSetTimeouts) set_timeouts;
    decltype(&WinHttpCrackUrl) crack_url;
    decltype(&WinHttpConnect) connect;
    decltype(&WinHttpOpenRequest) open_request;
    decltype(&WinHttpSetOption) set_option;
    decltype(&WinHttpSendRequest) send_request;
    decltype(&WinHttpReceiveResponse) receive_response;
    decltype(&WinHttpQueryHeaders) query_headers;
    decltype(&WinHttpReadData) read_data;
    decltype(&WinHttpCloseHandle) close_handle;
};

static bool load_winhttp(WinHttpApi *api) {
    static WinHttpApi cached = {};
    static int tried = 0, ok = 0;
    if (!tried) {
        tried = 1;
        HMODULE m = LoadLibraryW(L"winhttp.dll");
        if (m) {
            auto sym = [m](const char *name) -> void * { return (void *)GetProcAddress(m, name); };
            cached.open = (decltype(&WinHttpOpen))sym("WinHttpOpen");
            cached.set_timeouts = (decltype(&WinHttpSetTimeouts))sym("WinHttpSetTimeouts");
            cached.crack_url = (decltype(&WinHttpCrackUrl))sym("WinHttpCrackUrl");
            cached.connect = (decltype(&WinHttpConnect))sym("WinHttpConnect");
            cached.open_request = (decltype(&WinHttpOpenRequest))sym("WinHttpOpenRequest");
            cached.set_option = (decltype(&WinHttpSetOption))sym("WinHttpSetOption");
            cached.send_request = (decltype(&WinHttpSendRequest))sym("WinHttpSendRequest");
            cached.receive_response = (decltype(&WinHttpReceiveResponse))sym("WinHttpReceiveResponse");
            cached.query_headers = (decltype(&WinHttpQueryHeaders))sym("WinHttpQueryHeaders");
            cached.read_data = (decltype(&WinHttpReadData))sym("WinHttpReadData");
            cached.close_handle = (decltype(&WinHttpCloseHandle))sym("WinHttpCloseHandle");
            ok = cached.open && cached.crack_url && cached.connect && cached.open_request && cached.send_request &&
                 cached.receive_response && cached.query_headers && cached.read_data && cached.close_handle;
        }
    }
    if (ok) *api = cached;
    return ok != 0;
}

static bool download_once(const LibSpec *lib, const char *part_path, long long base_done, long long *out_got,
                          uint8_t out_sha[32], char *err, size_t err_cap) {
    WinHttpApi w = {};
    if (!load_winhttp(&w)) {
        snprintf(err, err_cap, "winhttp.dll unavailable");
        return false;
    }
    uint16_t url16[1024];
    utf8_to_utf16(lib->url, url16, sizeof url16 / sizeof *url16);
    wchar_t host[256] = {}, path[768] = {}, extra[256] = {};
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host, uc.dwHostNameLength = (DWORD)(sizeof host / sizeof *host);
    uc.lpszUrlPath = path, uc.dwUrlPathLength = (DWORD)(sizeof path / sizeof *path);
    uc.lpszExtraInfo = extra, uc.dwExtraInfoLength = (DWORD)(sizeof extra / sizeof *extra);
    if (!w.crack_url((LPCWSTR)url16, 0, 0, &uc)) {
        snprintf(err, err_cap, "invalid URL");
        return false;
    }
    wchar_t target[1024];
    _snwprintf(target, sizeof target / sizeof *target, L"%ls%ls", path, extra);
    target[sizeof target / sizeof *target - 1] = 0;

    HINTERNET session = w.open(L"fzfr-launcher", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                               WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        session = w.open(L"fzfr-launcher", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                         WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        snprintf(err, err_cap, "WinHttpOpen failed (%lu)", (unsigned long)GetLastError());
        return false;
    }
    if (w.set_timeouts) w.set_timeouts(session, 30000, 30000, 60000, 60000);
    HINTERNET conn = w.connect(session, host, uc.nPort, 0);
    DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET req = conn ? w.open_request(conn, L"GET", target, nullptr, WINHTTP_NO_REFERER,
                                          WINHTTP_DEFAULT_ACCEPT_TYPES, flags)
                         : nullptr;
    if (req && w.set_option) {
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        w.set_option(req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy);
    }
    bool ok = req && w.send_request(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
              w.receive_response(req, nullptr);
    DWORD status = 0, slen = sizeof status;
    if (ok && (!w.query_headers(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                                &status, &slen, WINHTTP_NO_HEADER_INDEX) ||
               status != 200)) {
        snprintf(err, err_cap, "HTTP %lu", (unsigned long)status);
        ok = false;
    } else if (!ok) {
        snprintf(err, err_cap, "network error (%lu)", (unsigned long)GetLastError());
    }

    PlatAppend *f = ok ? plat_append_open(part_path) : nullptr;
    if (ok && !f) {
        snprintf(err, err_cap, "cannot write %s", lib->file);
        ok = false;
    }
    Sha256 sha;
    sha256_init(&sha);
    long long got = 0;
    uint8_t *buf = ok ? (uint8_t *)malloc(65536) : nullptr;
    if (ok && !buf) {
        snprintf(err, err_cap, "out of memory");
        ok = false;
    }
    while (ok) {
        DWORD n = 0;
        if (!w.read_data(req, buf, 65536, &n)) {
            snprintf(err, err_cap, "read error (%lu)", (unsigned long)GetLastError());
            ok = false;
            break;
        }
        if (n == 0) break;
        if (got + (long long)n > lib->size) {
            got += (long long)n;
            break;
        }
        if (!plat_append_write(f, buf, n)) {
            snprintf(err, err_cap, "disk write error");
            ok = false;
            break;
        }
        sha256_update(&sha, buf, n);
        got += (long long)n;
        update_done(base_done + got);
    }
    free(buf);
    if (f) {
        if (ok) plat_append_sync(f);
        plat_append_close(f);
    }
    if (req) w.close_handle(req);
    if (conn) w.close_handle(conn);
    w.close_handle(session);
    if (ok) {
        sha256_final(&sha, out_sha);
        *out_got = got;
    }
    return ok;
}
#else
static bool download_once(const LibSpec *lib, const char *part_path, long long base_done, long long *out_got,
                          uint8_t out_sha[32], char *err, size_t err_cap) {
    const char *curl_args[] = {"curl", "-fsSL", "--connect-timeout", "30", "--max-time", "300",
                               "--user-agent", "fzfr-launcher", lib->url, nullptr};
    const char *wget_args[] = {"wget", "-qO-", "-T", "30", "-U", "fzfr-launcher", lib->url, nullptr};
    SDL_Process *p = proc_spawn(curl_args, true);
    if (!p) p = proc_spawn(wget_args, true);
    if (!p) {
        snprintf(err, err_cap, "curl/wget unavailable: %s", SDL_GetError());
        return false;
    }
    PlatAppend *f = plat_append_open(part_path);
    if (!f) {
        SDL_KillProcess(p, true);
        SDL_DestroyProcess(p);
        snprintf(err, err_cap, "cannot write %s", lib->file);
        return false;
    }
    uint8_t *buf = (uint8_t *)malloc(65536);
    if (!buf) {
        plat_append_close(f);
        SDL_KillProcess(p, true);
        SDL_DestroyProcess(p);
        snprintf(err, err_cap, "out of memory");
        return false;
    }
    SDL_IOStream *out = SDL_GetProcessOutput(p);
    Sha256 sha;
    sha256_init(&sha);
    long long got = 0;
    bool ok = true;
    for (;;) {
        size_t n = SDL_ReadIO(out, buf, 65536);
        if (n == 0) {
            if (SDL_GetIOStatus(out) != SDL_IO_STATUS_NOT_READY) break;
            SDL_Delay(10);
            continue;
        }
        if (got + (long long)n > lib->size) {
            got += (long long)n;
            SDL_KillProcess(p, true);
            break;
        }
        if (!plat_append_write(f, buf, n)) {
            snprintf(err, err_cap, "disk write error");
            ok = false;
            SDL_KillProcess(p, true);
            break;
        }
        sha256_update(&sha, buf, n);
        got += (long long)n;
        update_done(base_done + got);
    }
    free(buf);
    int code = -1;
    proc_wait(p, true, &code);
    SDL_DestroyProcess(p);
    if (ok) plat_append_sync(f);
    plat_append_close(f);
    if (ok && code != 0) {
        snprintf(err, err_cap, "download failed (exit %d)", code);
        return false;
    }
    if (ok) {
        sha256_final(&sha, out_sha);
        *out_got = got;
    }
    return ok;
}
#endif

static bool fetch_one(const LibSpec *lib, const char *dest, long long base_done, char *err, size_t err_cap) {
    char dst[PLAT_PATH_MAX + 128], part[PLAT_PATH_MAX + 140];
    snprintf(dst, sizeof dst, "%s/%s", dest, lib->file);
    snprintf(part, sizeof part, "%s/%s.part", dest, lib->file);
    plat_file_mkdir_p(dest);
    for (int attempt = 0; attempt < 3; attempt++) {
        long long got = 0;
        uint8_t digest[32] = {};
        err[0] = 0;
        if (!download_once(lib, part, base_done, &got, digest, err, err_cap)) {
            plat_file_delete(part);
            if (attempt + 1 < 3) {
                update_done(base_done);
                SDL_Delay(1000);
                continue;
            }
            return false;
        }
        char hex[65];
        hex_sha256(digest, hex);
        if (got != lib->size || strcmp(hex, lib->sha256) != 0) {
            plat_file_delete(part);
            snprintf(err, err_cap, "%s came damaged (%lld of %lld bytes or sha256 mismatch): try again", lib->file, got,
                     lib->size);
            return false;
        }
        if (!plat_file_replace(part, dst)) {
            plat_file_delete(part);
            snprintf(err, err_cap, "cannot install %s", lib->file);
            return false;
        }
        rt_log("libs: ready %s", lib->file);
        return true;
    }
    return false;
}

static void start_locked(const char *features);

static int SDLCALL worker(void *arg) {
    Job *job = (Job *)arg;
    const LibSpec *todo[sizeof kLibs / sizeof *kLibs];
    int n_todo = 0;
    long long total = 0;
    for (size_t i = 0; i < sizeof kLibs / sizeof *kLibs; i++) {
        if (!has_feature(job->features, kLibs[i].feature)) continue;
        char path[PLAT_PATH_MAX + 128];
        snprintf(path, sizeof path, "%s/%s", job->dest, kLibs[i].file);
        if (plat_file_exists(path)) continue;
        todo[n_todo++] = &kLibs[i];
        total += kLibs[i].size;
    }
    SDL_LockMutex(g_lock);
    g_state.total = total;
    SDL_UnlockMutex(g_lock);

    long long done = 0;
    char err[256] = {};
    bool ok = true;
    for (int i = 0; i < n_todo; i++) {
        rt_log("libs: fetching %s (%lld bytes)", todo[i]->file, todo[i]->size);
        if (!fetch_one(todo[i], job->dest, done, err, sizeof err)) {
            ok = false;
            rt_log("libs: error fetching %s: %s", todo[i]->file, err);
            break;
        }
        done += todo[i]->size;
        SDL_LockMutex(g_lock);
        g_state.done = done;
        g_state.fetched++;
        SDL_UnlockMutex(g_lock);
    }
    free(job);

    SDL_LockMutex(g_lock);
    g_state.running = 0;
    g_state.finished = ok ? 1 : -1;
    if (!ok) snprintf(g_state.error, sizeof g_state.error, "%s", err[0] ? err : "download failed");
    if (g_pending[0]) {
        char next[sizeof g_pending];
        snprintf(next, sizeof next, "%s", g_pending);
        g_pending[0] = 0;
        start_locked(next);
    }
    SDL_UnlockMutex(g_lock);
    return 0;
}

static void fail_locked(const char *why) {
    g_state.running = 0, g_state.finished = -1;
    snprintf(g_state.error, sizeof g_state.error, "%s", why);
    rt_log("libs: cannot download %s: %s", g_state.features, why);
}

static void start_locked(const char *features) {
    snprintf(g_state.features, sizeof g_state.features, "%s", features);
    g_state.running = 1, g_state.finished = 0, g_state.done = g_state.total = 0, g_state.fetched = 0;
    g_state.error[0] = 0;

    Job *job = (Job *)calloc(1, sizeof *job);
    if (!job) return fail_locked("out of memory");
    snprintf(job->features, sizeof job->features, "%s", features);
#ifdef _WIN32
    char *cut = plat_exe_path(job->dest, sizeof job->dest) ? plat_last_sep(job->dest) : nullptr;
    if (!cut) {
        free(job);
        return fail_locked("no program folder");
    }
    *cut = 0;
#else
    snprintf(job->dest, sizeof job->dest, "%s", cfg_game_dir());
#endif
    SDL_Thread *t = SDL_CreateThread(worker, "libs-fetch", job);
    if (!t) {
        free(job);
        return fail_locked(SDL_GetError());
    }
    SDL_DetachThread(t);
}

}   // namespace

void libs_fetch_start(const char *features) {
    if (!g_lock) g_lock = SDL_CreateMutex();
    SDL_LockMutex(g_lock);
    if (g_state.running) snprintf(g_pending, sizeof g_pending, "%s", features);
    else start_locked(features);
    SDL_UnlockMutex(g_lock);
}

LibsState libs_state(void) {
    if (!g_lock) return g_state;
    SDL_LockMutex(g_lock);
    LibsState s = g_state;
    SDL_UnlockMutex(g_lock);
    return s;
}
