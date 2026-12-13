// The Windows download (tools/build/release.py): one .exe with the setup's files packed behind it. It unpacks them once
// into %LOCALAPPDATA%\FZFr\setup-<version>, showing how far it is, and starts the setup window there; opened again, it
// only starts it. Why files on disk: the setup runs a C compiler and a Python, which read theirs from a folder.
// Layout of the package: release.py windows().
#include <windows.h>
#include <shlobj.h>
#include <stdint.h>
#include <stdio.h>
#include <zstd.h>

#define PART (1u << 20)

typedef struct { uint64_t at, total; uint32_t files, zero; char magic[8]; } Footer;

static WCHAR g_self[32768], g_dir[32768], g_error[1024];
static volatile LONG g_percent;
static HWND g_window;

static int fail(const WCHAR *what, const WCHAR *path) {
    WCHAR why[400] = L"";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, GetLastError(), 0, why, 400, NULL);
    _snwprintf(g_error, 1023, L"%ls\n%ls\n\n%ls", what, path ? path : L"", why);
    return 0;
}

static void make_parents(WCHAR *path, size_t from) {
    for (WCHAR *p = path + from; *p; p++)
        if (*p == L'\\') *p = 0, CreateDirectoryW(path, NULL), *p = L'\\';
}

// ---- the packed stream
typedef struct {
    HANDLE f;
    uint64_t left;          // compressed bytes not read yet
    ZSTD_DStream *z;
    ZSTD_inBuffer in;
    uint8_t *inb;
} Stream;

static int take(Stream *s, void *to, size_t n) {
    ZSTD_outBuffer out = {to, n, 0};
    while (out.pos < n) {
        if (s->in.pos == s->in.size && s->left) {
            DWORD got = 0, want = s->left < PART ? (DWORD)s->left : PART;
            if (!ReadFile(s->f, s->inb, want, &got, NULL) || !got) return 0;
            s->left -= got;
            s->in = (ZSTD_inBuffer){s->inb, got, 0};
        }
        size_t before = out.pos, r = ZSTD_decompressStream(s->z, &out, &s->in);
        if (ZSTD_isError(r)) return 0;
        if (out.pos == before && s->in.pos == s->in.size && !s->left) return 0;
    }
    return 1;
}

static int unpack(const Footer *foot, HANDLE self) {
    Stream s = {.f = self, .z = ZSTD_createDStream(), .inb = malloc(PART)};
    uint8_t *buf = malloc(PART);
    if (!s.z || !s.inb || !buf) return fail(L"Not enough memory.", NULL);
    LARGE_INTEGER at = {.QuadPart = (LONGLONG)foot->at}, size;
    if (!GetFileSizeEx(self, &size) || !SetFilePointerEx(self, at, NULL, FILE_BEGIN)) return fail(L"This file could not be read.", g_self);
    s.left = (uint64_t)size.QuadPart - sizeof(Footer) - foot->at;
    uint64_t done = 0;
    const size_t base = wcslen(g_dir);
    for (uint32_t i = 0; i < foot->files; i++) {
        uint32_t len;
        uint64_t bytes;
        char name[2048];
        static WCHAR path[32768];
        if (!take(&s, &len, 4) || !take(&s, &bytes, 8) || !len || len >= sizeof name || !take(&s, name, len))
            return fail(L"The download is damaged. Download it again.", g_self);
        name[len] = 0;
        wcscpy(path, g_dir);
        path[base] = L'\\';
        if (strstr(name, "..") || strchr(name, ':') ||
            !MultiByteToWideChar(CP_UTF8, 0, name, -1, path + base + 1, (int)(32767 - base - 1)))
            return fail(L"The download is damaged. Download it again.", g_self);
        for (WCHAR *p = path + base; *p; p++) if (*p == L'/') *p = L'\\';
        make_parents(path, base + 1);
        HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f == INVALID_HANDLE_VALUE) return fail(L"This file could not be written:", path);
        for (uint64_t left = bytes; left;) {
            DWORD n = left < PART ? (DWORD)left : PART, wrote = 0;
            if (!take(&s, buf, n)) return CloseHandle(f), fail(L"The download is damaged. Download it again.", g_self);
            if (!WriteFile(f, buf, n, &wrote, NULL) || wrote != n) {
                fail(L"This file could not be written (is the drive full?):", path);
                return CloseHandle(f), 0;
            }
            left -= n, done += n;
            InterlockedExchange(&g_percent, (LONG)(done * 100 / (foot->total ? foot->total : 1)));
        }
        CloseHandle(f);
    }
    ZSTD_freeDStream(s.z), free(s.inb), free(buf);
    return 1;
}

// ---- the window: a title and a bar
static LRESULT CALLBACK window(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == WM_CLOSE) return 0;   // closing half way would leave a broken folder; it takes seconds
    if (m == WM_TIMER) return InvalidateRect(w, NULL, FALSE), 0;
    if (m == WM_ERASEBKGND) return 1;
    if (m != WM_PAINT) return DefWindowProcW(w, m, a, b);
    PAINTSTRUCT ps;
    HDC screen = BeginPaint(w, &ps), dc = CreateCompatibleDC(screen);
    RECT r;
    GetClientRect(w, &r);
    HBITMAP bmp = CreateCompatibleBitmap(screen, r.right, r.bottom), was = SelectObject(dc, bmp);
    HBRUSH back = CreateSolidBrush(RGB(13, 16, 28)), rail = CreateSolidBrush(RGB(38, 44, 66)), bar = CreateSolidBrush(RGB(255, 122, 26));
    FillRect(dc, &r, back);
    int u = r.bottom / 12, x = u * 2;
    HFONT font = CreateFontW(-u * 2, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HFONT had = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT), SetTextColor(dc, RGB(236, 241, 252));
    RECT t = {x, u * 2, r.right - x, u * 6};
    DrawTextW(dc, L"Getting FZFr ready\x2026", -1, &t, DT_SINGLELINE | DT_LEFT | DT_VCENTER);
    RECT whole = {x, u * 8, r.right - x, u * 9}, part = whole;
    part.right = part.left + (whole.right - whole.left) * g_percent / 100;
    FillRect(dc, &whole, rail), FillRect(dc, &part, bar);
    BitBlt(screen, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, had), SelectObject(dc, was);
    DeleteObject(font), DeleteObject(back), DeleteObject(rail), DeleteObject(bar), DeleteObject(bmp), DeleteDC(dc);
    EndPaint(w, &ps);
    return 0;
}

static Footer g_foot;
static HANDLE g_file;

static DWORD WINAPI work(void *arg) {
    (void)arg;
    return (DWORD)unpack(&g_foot, g_file);
}

static void open_window(HINSTANCE inst) {
    SetProcessDPIAware();
    WNDCLASSW c = {.lpfnWndProc = window, .hInstance = inst, .lpszClassName = L"FZFrUnpack",
                   .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW), .hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1))};
    RegisterClassW(&c);
    int dpi = GetDeviceCaps(GetDC(NULL), LOGPIXELSX), cx = 460 * dpi / 96, cy = 170 * dpi / 96;
    g_window = CreateWindowW(L"FZFrUnpack", L"FZFr", WS_CAPTION | WS_SYSMENU, (GetSystemMetrics(SM_CXSCREEN) - cx) / 2,
                             (GetSystemMetrics(SM_CYSCREEN) - cy) / 2, cx, cy, NULL, NULL, inst, NULL);
    SetTimer(g_window, 1, 100, NULL);
    ShowWindow(g_window, SW_SHOW);
}

static int start_setup(void) {
    static WCHAR exe[32768], cmd[32768];
    _snwprintf(exe, 32767, L"%ls\\FZFr.exe", g_dir);
    _snwprintf(cmd, 32767, L"\"%ls\"", exe);
    STARTUPINFOW si = {.cb = sizeof si};
    PROCESS_INFORMATION pi;
    AllowSetForegroundWindow(ASFW_ANY);
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, g_dir, &si, &pi)) return fail(L"The setup could not be started:", exe);
    CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
    return 1;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR args, int show) {
    (void)prev, (void)args, (void)show;
    static WCHAR mark[32768], stamp[64];
    WCHAR *local = NULL;
    GetModuleFileNameW(NULL, g_self, 32767);
    g_file = CreateFileW(g_self, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    LARGE_INTEGER size = {0}, end;
    DWORD got = 0;
    int ok = g_file != INVALID_HANDLE_VALUE && GetFileSizeEx(g_file, &size) && size.QuadPart > (LONGLONG)sizeof g_foot;
    end.QuadPart = size.QuadPart - (LONGLONG)sizeof g_foot;
    ok = ok && SetFilePointerEx(g_file, end, NULL, FILE_BEGIN) && ReadFile(g_file, &g_foot, sizeof g_foot, &got, NULL) &&
         got == sizeof g_foot && !memcmp(g_foot.magic, "FZFRPACK", 8);
    if (!ok) fail(L"The download is damaged. Download it again.", g_self);
    if (ok && FAILED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, KF_FLAG_CREATE, NULL, &local)))
        ok = fail(L"The user's application folder was not found.", NULL);
    if (ok) {
        _snwprintf(g_dir, 32767, L"%ls\\FZFr\\setup-" VERSION, local);
        _snwprintf(mark, 32767, L"%ls\\unpacked", g_dir);
        _snwprintf(stamp, 63, L"%llu %llu", (unsigned long long)size.QuadPart, (unsigned long long)g_foot.total);
        WCHAR had[64] = L"";
        HANDLE m = CreateFileW(mark, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (m != INVALID_HANDLE_VALUE) ReadFile(m, had, sizeof had - sizeof *had, &got, NULL), CloseHandle(m);
        if (wcscmp(had, stamp)) {
            make_parents(g_dir, 3), CreateDirectoryW(g_dir, NULL), DeleteFileW(mark);
            open_window(inst);
            HANDLE t = CreateThread(NULL, 0, work, NULL, 0, NULL);
            MSG msg;
            while (MsgWaitForMultipleObjects(1, &t, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0)
                while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) TranslateMessage(&msg), DispatchMessageW(&msg);
            DWORD r = 0;
            GetExitCodeThread(t, &r);
            ok = (int)r;
            if (ok) {
                m = CreateFileW(mark, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
                if (m != INVALID_HANDLE_VALUE) WriteFile(m, stamp, (DWORD)(wcslen(stamp) * sizeof *stamp), &got, NULL), CloseHandle(m);
            }
        }
        ok = ok && start_setup();
        if (g_window) DestroyWindow(g_window);
    }
    if (!ok) MessageBoxW(NULL, g_error, L"FZFr", MB_ICONERROR);
    return ok ? 0 : 1;
}
