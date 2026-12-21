/* rl-achievements, SDK format version 1. Recomp Achievements License 1.0, see LICENSE. */
#include "rl_achievements.h"
/* Events-only build for FZFr. See README.md for changes. */
#include "cJSON.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
typedef HANDLE rl_conn;
#  define RL_NO_CONN INVALID_HANDLE_VALUE
static CRITICAL_SECTION g_lock;
static int g_lock_ready;
static void lock_init(void) { if (!g_lock_ready) { InitializeCriticalSection(&g_lock); g_lock_ready = 1; } }
static void lock(void) { EnterCriticalSection(&g_lock); }
static void unlock(void) { LeaveCriticalSection(&g_lock); }
#else
#  include <errno.h>
#  include <fcntl.h>
#  include <netinet/in.h>
#  include <pthread.h>
#  include <sys/socket.h>
#  include <sys/un.h>
#  include <time.h>
#  include <unistd.h>
typedef int rl_conn;
#  define RL_NO_CONN (-1)
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static void lock_init(void) {}
static void lock(void) { pthread_mutex_lock(&g_lock); }
static void unlock(void) { pthread_mutex_unlock(&g_lock); }
#endif

#define RL_MAX_LINE (256 * 1024)   /* a whole list arrives as one line */
#define RL_MAX_PEEK 256
#define RL_QUEUE_MAX 4096          /* lines kept while the launcher can't be reached */
#define RL_RETRY_MS 2000           /* how often to look for the launcher again */

static struct {
  int ready;            /* rl_ach_init ran */
  rl_conn conn;
  int rules;            /* memory rules loaded */
  int boards;           /* leaderboards loaded */
  int has_rp;           /* a rich presence script is loaded */
  char presence[256];   /* the last presence text sent */
  uint64_t presence_at; /* frame it was last checked */
  rl_ach_read_fn read;
  void* read_ud;
  uint64_t frame;
  int quiet;
  char game[96];
  char version[48];
  char console[16];
  char* inbuf;
  size_t inlen;
  char session[160];    /* rl_ach_set_session (Android) */
  cJSON* natives;       /* native_list entries, sent once connected */
  int natives_dirty;
  int test;             /* Test Mode: RL_ACH_TEST set and no launcher */
  cJSON* test_list;     /* the list Test Mode checks against, when one was given */
  FILE* test_log;
  char addr[160];       /* where the launcher listens (RL_SESSION), to connect again */
  char** queue;         /* lines not yet sent, oldest first: a ring of RL_QUEUE_MAX */
  size_t qhead, qcount;
  size_t qoff;          /* how much of the oldest line already went out */
  uint64_t retry_at;    /* when to look for the launcher again */
} g;
/* g.conn starts as RL_NO_CONN: set in rl_ach_init before any use, and by conn_close. */

/* ---- transport: one JSON object per line ------------------------------- */

#ifndef _WIN32
/* Android: "tcp:<port>:<key>", a port on this device and the key for this start, sent as the
 * first line. Any other address is never connected to. */
static rl_conn tcp_open(const char* spec) {
  struct sockaddr_in sa;
  char* end = NULL;
  const char* key;
  long port = strtol(spec, &end, 10);
  int fd;
  size_t off = 0, n;
  if (!end || *end != ':' || port <= 0 || port > 65535) return RL_NO_CONN;
  key = end + 1;
  n = strlen(key);
  if (n == 0 || n > 128 || strchr(key, '\n')) return RL_NO_CONN;
  fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return RL_NO_CONN;
  memset(&sa, 0, sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_port = htons((unsigned short)port);
  sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(fd, (struct sockaddr*)&sa, sizeof sa) != 0) { close(fd); return RL_NO_CONN; }
  while (off < n) {
    ssize_t w = send(fd, key + off, n - off, MSG_NOSIGNAL);
    if (w > 0) { off += (size_t)w; continue; }
    if (w < 0 && errno == EINTR) continue;
    close(fd);
    return RL_NO_CONN;
  }
  if (send(fd, "\n", 1, MSG_NOSIGNAL) != 1) { close(fd); return RL_NO_CONN; }
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
  return fd;
}
#endif

#if defined(__ANDROID__)
#  include <jni.h>
/* SDL2's and SDL3's names: whichever the game links, if any. */
extern void* SDL_AndroidGetJNIEnv(void) __attribute__((weak));
extern void* SDL_AndroidGetActivity(void) __attribute__((weak));
extern void* SDL_GetAndroidJNIEnv(void) __attribute__((weak));
extern void* SDL_GetAndroidActivity(void) __attribute__((weak));

/* The RL_SESSION extra of the intent that opened the game, through SDL's activity. */
static void android_session(char* out, size_t size) {
  JNIEnv* env = (JNIEnv*)(SDL_AndroidGetJNIEnv ? SDL_AndroidGetJNIEnv() : SDL_GetAndroidJNIEnv ? SDL_GetAndroidJNIEnv() : NULL);
  jobject act, intent = NULL;
  jclass ac, ic;
  jmethodID get_intent, get_extra;
  jstring name, value = NULL;
  out[0] = 0;
  if (!env) return;
  act = (jobject)(SDL_AndroidGetActivity ? SDL_AndroidGetActivity() : SDL_GetAndroidActivity ? SDL_GetAndroidActivity() : NULL);
  if (!act) return;
  ac = (*env)->GetObjectClass(env, act);
  get_intent = ac ? (*env)->GetMethodID(env, ac, "getIntent", "()Landroid/content/Intent;") : NULL;
  if (get_intent) intent = (*env)->CallObjectMethod(env, act, get_intent);
  if (intent) {
    ic = (*env)->GetObjectClass(env, intent);
    get_extra = ic ? (*env)->GetMethodID(env, ic, "getStringExtra", "(Ljava/lang/String;)Ljava/lang/String;") : NULL;
    name = (*env)->NewStringUTF(env, "RL_SESSION");
    if (get_extra && name) value = (jstring)(*env)->CallObjectMethod(env, intent, get_extra, name);
    if (value) {
      const char* c = (*env)->GetStringUTFChars(env, value, NULL);
      if (c) { snprintf(out, size, "%s", c); (*env)->ReleaseStringUTFChars(env, value, c); }
      (*env)->DeleteLocalRef(env, value);
    }
    if (name) (*env)->DeleteLocalRef(env, name);
    if (ic) (*env)->DeleteLocalRef(env, ic);
    (*env)->DeleteLocalRef(env, intent);
  }
  if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
  if (ac) (*env)->DeleteLocalRef(env, ac);
  (*env)->DeleteLocalRef(env, act);
}
#endif

/* wait: at start, give a busy pipe a moment. Reconnecting never waits: the game keeps running. */
static rl_conn conn_open(const char* name, int wait) {
#ifdef _WIN32
  char path[300];
  if (strncmp(name, "\\\\.\\pipe\\", 9) == 0) snprintf(path, sizeof path, "%s", name);
  else snprintf(path, sizeof path, "\\\\.\\pipe\\%s", name);
  HANDLE h = INVALID_HANDLE_VALUE;
  int tries;
  /* The launcher keeps a spare pipe instance ready; while it swaps, the pipe can be busy. */
  for (tries = 0; tries < (wait ? 4 : 1); tries++) {
    h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE || GetLastError() != ERROR_PIPE_BUSY || !wait) break;
    if (!WaitNamedPipeA(path, 1000)) break;
  }
  if (h != INVALID_HANDLE_VALUE) {
    /* Writes never wait: when the launcher is slow to read, what doesn't fit is sent later,
     * so the game never stalls on a full pipe. */
    DWORD mode = PIPE_READMODE_BYTE | PIPE_NOWAIT;
    SetNamedPipeHandleState(h, &mode, NULL, NULL);
  }
  return h;
#else
  struct sockaddr_un sa;
  int fd;
  (void)wait;
  if (strncmp(name, "tcp:", 4) == 0) return tcp_open(name + 4);
  if (strlen(name) >= sizeof sa.sun_path) return RL_NO_CONN;
  fd = socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0) return RL_NO_CONN;
  memset(&sa, 0, sizeof sa);
  sa.sun_family = AF_UNIX;
  strcpy(sa.sun_path, name);
  if (connect(fd, (struct sockaddr*)&sa, sizeof sa) != 0) { close(fd); return RL_NO_CONN; }
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
  return fd;
#endif
}

static uint64_t now_ms(void) {
#ifdef _WIN32
  return (uint64_t)GetTickCount64();
#else
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000);
#endif
}

/* Caller holds the lock (or nothing else runs yet). */
static void conn_close(void) {
  if (g.conn == RL_NO_CONN) return;
#ifdef _WIN32
  CloseHandle(g.conn);
#else
  close(g.conn);
#endif
  g.conn = RL_NO_CONN;
  g.qoff = 0;      /* a line cut off mid-way goes again, whole, on the next connection */
  g.inlen = 0;
}

/* ---- the queue: every line goes through it ------------------------------- */
/* Lines that matter (unlocks, events, leaderboard entries...) wait here while the launcher
 * can't be reached or is slow to read, and go out in order once it can. Live-only lines
 * (progress, presence, memory viewer answers) are simply dropped when there's no connection. */

static void q_push_locked(char* line, int front) {
  if (!g.queue) g.queue = (char**)calloc(RL_QUEUE_MAX, sizeof(char*));
  if (!g.queue || g.qcount == RL_QUEUE_MAX) { free(line); return; }
  if (front) {
    g.qhead = (g.qhead + RL_QUEUE_MAX - 1) % RL_QUEUE_MAX;
    g.queue[g.qhead] = line;
  } else {
    g.queue[(g.qhead + g.qcount) % RL_QUEUE_MAX] = line;
  }
  g.qcount++;
}

static void q_pop_locked(void) {
  free(g.queue[g.qhead]);
  g.queue[g.qhead] = NULL;
  g.qhead = (g.qhead + 1) % RL_QUEUE_MAX;
  g.qcount--;
  g.qoff = 0;
}

static void q_free_locked(void) {
  while (g.qcount) q_pop_locked();
  free(g.queue);
  g.queue = NULL;
  g.qhead = 0;
}

/* JSON plus the newline, as one string the queue owns. */
static char* line_of(const char* json) {
  size_t n = strlen(json);
  char* line = (char*)malloc(n + 2);
  if (!line) return NULL;
  memcpy(line, json, n);
  line[n] = '\n';
  line[n + 1] = 0;
  return line;
}

/* Writes what fits without waiting. Returns bytes written (0 when the pipe is full), -1 when broken. */
static long write_some(const char* p, size_t n) {
#ifdef _WIN32
  DWORD w = 0;
  if (!WriteFile(g.conn, p, (DWORD)n, &w, NULL)) return -1;
  return (long)w;
#else
  ssize_t w = send(g.conn, p, n, MSG_NOSIGNAL);
  if (w >= 0) return (long)w;
  return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? 0 : -1;
#endif
}

/* ---- Test Mode: no launcher, every message written out for the developer ----------- */

static void test_say(const char* fmt, ...) {
  char line[700];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof line, fmt, ap);
  va_end(ap);
  fprintf(stderr, "[Recomp Achievements] %s\n", line);
  if (g.test_log) { fprintf(g.test_log, "%s\n", line); fflush(g.test_log); }
}

static const cJSON* test_entry(const char* key, const cJSON* want) {
  const cJSON* a;
  cJSON_ArrayForEach(a, cJSON_GetObjectItemCaseSensitive(g.test_list, "achievements")) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(a, key);
    if (cJSON_IsString(want) && cJSON_IsString(v) && strcmp(v->valuestring, want->valuestring) == 0) return a;
    if (cJSON_IsNumber(want) && cJSON_IsNumber(v) && (uint32_t)v->valuedouble == (uint32_t)want->valuedouble) return a;
  }
  return NULL;
}

static const char* test_title(const cJSON* a) {
  const cJSON* t = cJSON_GetObjectItemCaseSensitive(a, "title");
  return cJSON_IsString(t) ? t->valuestring : "";
}

static void test_print(const cJSON* o) {
  const char* t = cJSON_GetObjectItemCaseSensitive(o, "t")->valuestring;
  const cJSON* id = cJSON_GetObjectItemCaseSensitive(o, "id");
  const cJSON* name = cJSON_GetObjectItemCaseSensitive(o, "name");
  const cJSON* earlier = cJSON_GetObjectItemCaseSensitive(o, "earlier");
  const char* had = cJSON_IsTrue(earlier) ? " (already had it: kept, never Ranked)" : "";
  double n = cJSON_IsNumber(id) ? id->valuedouble : 0;
  if (strcmp(t, "event") == 0 && cJSON_IsString(name)) {
    const cJSON* a = g.test_list ? test_entry("event", name) : NULL;
    if (a) test_say("Unlocked #%u \"%s\" from event \"%s\"%s", (unsigned)cJSON_GetObjectItemCaseSensitive(a, "id")->valuedouble, test_title(a), name->valuestring, had);
    else if (g.test_list) test_say("PROBLEM: event \"%s\" isn't on your list, so it unlocks nothing. Check the spelling.", name->valuestring);
    else test_say("Event \"%s\"%s", name->valuestring, had);
  } else if (strcmp(t, "unlock") == 0) {
    const cJSON* a = g.test_list ? test_entry("id", id) : NULL;
    test_say("Unlocked #%u \"%s\" from a memory rule", (unsigned)n, a ? test_title(a) : "");
  } else if (strcmp(t, "native") == 0) {
    test_say("Native achievement %u%s", (unsigned)n, had);
  } else if (strcmp(t, "progress") == 0) {
    test_say("Progress on #%u: %d of %d", (unsigned)n, (int)cJSON_GetObjectItemCaseSensitive(o, "value")->valuedouble, (int)cJSON_GetObjectItemCaseSensitive(o, "target")->valuedouble);
  } else if (strcmp(t, "lboard") == 0) {
    test_say("Leaderboard #%u: %d", (unsigned)n, (int)cJSON_GetObjectItemCaseSensitive(o, "value")->valuedouble);
  } else if (strcmp(t, "lboard_start") == 0 || strcmp(t, "lboard_cancel") == 0) {
    test_say("Leaderboard #%u %s", (unsigned)n, t[7] == 's' ? "attempt started" : "attempt ended with no result");
  } else if (strcmp(t, "presence") == 0) {
    test_say("Now playing: %s", cJSON_GetObjectItemCaseSensitive(o, "text")->valuestring);
  } else if (strcmp(t, "save_loaded") == 0) {
    test_say("Save loaded: unlocks in the next few seconds count as Casual");
  } else if (strcmp(t, "casual") == 0) {
    test_say("From now on unlocks count as Casual (%s)", cJSON_GetObjectItemCaseSensitive(o, "reason")->valuestring);
  } else if (strcmp(t, "broken") == 0) {
    const cJSON* why = cJSON_GetObjectItemCaseSensitive(o, "why");
    const cJSON* board = cJSON_GetObjectItemCaseSensitive(o, "board");
    test_say("PROBLEM: %s #%u: %s", cJSON_IsNumber(board) ? "leaderboard" : "achievement", (unsigned)(cJSON_IsNumber(board) ? board->valuedouble : n),
             cJSON_IsString(why) ? why->valuestring : "it reads memory this game doesn't have");
  } else if (strcmp(t, "native_list") == 0) {
    test_say("Native list: %d achievements", cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(o, "achievements")));
  }
}

static char* hello_line(void);

/* The connection broke or never came up: look for the launcher again, at most every
 * RL_RETRY_MS. A new connection starts with hello, so the launcher sends the list again. */
static void reconnect_locked(void) {
  char* hello;
  uint64_t t;
  if (!g.addr[0] || g.conn != RL_NO_CONN) return;
  t = now_ms();
  if (t < g.retry_at) return;
  g.retry_at = t + RL_RETRY_MS;
  g.conn = conn_open(g.addr, 0);
  if (g.conn == RL_NO_CONN) return;
  g.qoff = 0;
  g.inlen = 0;
  g.presence[0] = 0;               /* tell the new connection what the player is doing */
  hello = hello_line();
  if (hello) q_push_locked(hello, 1);
  g.natives_dirty = g.natives != NULL;
}

/* Sends what's waiting, oldest first, as far as the connection takes it right now. */
static void flush_locked(void) {
  reconnect_locked();
  while (g.conn != RL_NO_CONN && g.qcount) {
    const char* line = g.queue[g.qhead];
    size_t n = strlen(line);
    long w = write_some(line + g.qoff, n - g.qoff);
    if (w < 0) { conn_close(); return; }   /* kept: it goes again after the reconnect */
    g.qoff += (size_t)w;
    if (g.qoff < n) return;                /* the launcher hasn't read yet: the rest later */
    q_pop_locked();
  }
}

/* Lines worth keeping until the launcher has them. */
static int kept(const char* type) {
  static const char* live_only[] = { "progress", "presence", "mem", "lboard_start", "lboard_cancel", "list_ok", NULL };
  int i;
  for (i = 0; live_only[i]; i++) if (strcmp(type, live_only[i]) == 0) return 0;
  return 1;
}

/* Queues one line and sends what it can; never waits, never stalls the game. */
static void send_obj(cJSON* o) {
  const cJSON* t = cJSON_GetObjectItemCaseSensitive(o, "t");
  int keep = cJSON_IsString(t) ? kept(t->valuestring) : 0;
  char* s;
  char* line;
  if (g.test) { test_print(o); cJSON_Delete(o); return; }
  if (!g.addr[0]) { cJSON_Delete(o); return; }   /* not started from RecompLauncher */
  s = cJSON_PrintUnformatted(o);
  cJSON_Delete(o);
  if (!s) return;
  line = line_of(s);
  free(s);
  if (!line) return;
  lock();
  if (keep || g.conn != RL_NO_CONN) q_push_locked(line, 0);
  else free(line);
  flush_locked();
  unlock();
}

static cJSON* msg(const char* type) {
  cJSON* o = cJSON_CreateObject();
  cJSON_AddStringToObject(o, "t", type);
  return o;
}

/* Reads what has arrived without waiting. Returns bytes read, 0 for none, -1 when closed. */
static int conn_read(char* buf, int cap) {
#ifdef _WIN32
  DWORD avail = 0, got = 0;
  if (!PeekNamedPipe(g.conn, NULL, 0, NULL, &avail, NULL)) return -1;
  if (avail == 0) return 0;
  if (avail > (DWORD)cap) avail = (DWORD)cap;
  if (!ReadFile(g.conn, buf, avail, &got, NULL)) return -1;
  return (int)got;
#else
  ssize_t r = recv(g.conn, buf, (size_t)cap, 0);
  if (r > 0) return (int)r;
  if (r == 0) return -1;
  return (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) ? 0 : -1;
#endif
}

/* ---- messages from the launcher ----------------------------------------- */

static void handle_line(const char* line) {
  cJSON* m = cJSON_Parse(line);
  const cJSON* t;
  if (!m) return;
  t = cJSON_GetObjectItemCaseSensitive(m, "t");
  if (cJSON_IsString(t)) {
    if (strcmp(t->valuestring, "list") == 0) {
      cJSON* o = msg("list_ok");
      cJSON_AddNumberToObject(o, "rules", 0);
      cJSON_AddNumberToObject(o, "boards", g.boards);
      cJSON_AddBoolToObject(o, "presence", g.has_rp);
      send_obj(o);
    } else if (strcmp(t->valuestring, "quiet") == 0) {
      g.quiet = 1;
    } else if (strcmp(t->valuestring, "peek") == 0 && g.read) {
      /* The launcher's dev tools: read a little memory for the memory viewer. */
      const cJSON* ad = cJSON_GetObjectItemCaseSensitive(m, "address");
      const cJSON* sz = cJSON_GetObjectItemCaseSensitive(m, "size");
      const cJSON* sq = cJSON_GetObjectItemCaseSensitive(m, "seq");
      uint8_t buf[RL_MAX_PEEK];
      char hex[RL_MAX_PEEK * 2 + 1];
      uint32_t n = cJSON_IsNumber(sz) ? (uint32_t)sz->valuedouble : 16, got, i;
      if (n > RL_MAX_PEEK) n = RL_MAX_PEEK;
      got = cJSON_IsNumber(ad) ? g.read((uint32_t)ad->valuedouble, buf, n, g.read_ud) : 0;
      for (i = 0; i < got; i++) sprintf(hex + i * 2, "%02x", buf[i]);
      hex[got * 2] = 0;
      {
        cJSON* o = msg("mem");
        if (cJSON_IsNumber(sq)) cJSON_AddNumberToObject(o, "seq", sq->valuedouble);
        cJSON_AddStringToObject(o, "hex", hex);
        send_obj(o);
      }
    }
  }
  cJSON_Delete(m);
}

static void pump(void) {
  char chunk[8192];
  int r;
  if (!g.inbuf || g.conn == RL_NO_CONN) return;
  for (;;) {
    lock();
    r = g.conn == RL_NO_CONN ? -1 : conn_read(chunk, (int)sizeof chunk);
    if (r < 0) conn_close();
    unlock();
    if (r <= 0) return;
    if (g.inlen + (size_t)r > RL_MAX_LINE) { g.inlen = 0; continue; } /* oversized: drop it */
    memcpy(g.inbuf + g.inlen, chunk, (size_t)r);
    g.inlen += (size_t)r;
    for (;;) {
      char* nl = memchr(g.inbuf, '\n', g.inlen);
      size_t len;
      if (!nl) break;
      *nl = 0;
      len = (size_t)(nl - g.inbuf) + 1;
      handle_line(g.inbuf);
      memmove(g.inbuf, g.inbuf + len, g.inlen - len);
      g.inlen -= len;
    }
  }
}

static char* hello_line(void) {
  cJSON* o = msg("hello");
  char* s;
  char* line;
  cJSON_AddNumberToObject(o, "sdk", RL_ACH_SDK_VERSION);
  cJSON_AddStringToObject(o, "console", g.console);
  cJSON_AddBoolToObject(o, "memory", g.read != NULL);
  if (g.game[0]) cJSON_AddStringToObject(o, "game", g.game);
  if (g.version[0]) cJSON_AddStringToObject(o, "version", g.version);
  s = cJSON_PrintUnformatted(o);
  cJSON_Delete(o);
  if (!s) return NULL;
  line = line_of(s);
  free(s);
  return line;
}

static void send_natives(void) {
  cJSON* o;
  if (!g.natives_dirty || !g.natives || (g.conn == RL_NO_CONN && !g.test)) return;
  o = msg("native_list");
  cJSON_AddItemToObject(o, "achievements", cJSON_Duplicate(g.natives, 1));
  send_obj(o);
  g.natives_dirty = 0;
}

/* RL_ACH_TEST set and no launcher: Test Mode. RL_ACH_TEST names the list file to check against
 * (or is 1 for none), RL_ACH_TEST_LOG where to write (default rl_achievements_test.log). */
static int test_mode_start(void) {
  const char* path = getenv("RL_ACH_TEST");
  const char* log = getenv("RL_ACH_TEST_LOG");
  if (!path || !*path || strcmp(path, "0") == 0) return 0;
  g.test = 1;
  g.test_log = fopen(log && *log ? log : "rl_achievements_test.log", "w");
  test_say("Test Mode: no launcher, every unlock is written here (console \"%s\", %s)", g.console, g.read ? "reads memory" : "no memory reader");
  if (strcmp(path, "1") != 0) {
    FILE* f = fopen(path, "rb");
    char* text = NULL;
    long size = 0;
    if (f && fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && size < 4 * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0) {
      text = (char*)malloc((size_t)size + 1);
      if (text && fread(text, 1, (size_t)size, f) == (size_t)size) text[size] = 0;
      else { free(text); text = NULL; }
    }
    if (f) fclose(f);
    g.test_list = text ? cJSON_Parse(text) : NULL;
    free(text);
    if (!g.test_list) test_say("PROBLEM: couldn't read the list at %s (missing, or not valid JSON)", path);
    else {
      int rules = 0;
      test_say("List: %d achievements, memory rules running: %d, leaderboards: %d", cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(g.test_list, "achievements")), rules, g.boards);
    }
  }
  send_natives();
  return 1;
}

void rl_ach_set_session(const char* session) {
  snprintf(g.session, sizeof g.session, "%s", session ? session : "");
}

void rl_ach_set_info(const char* game_id, const char* version) {
  snprintf(g.game, sizeof g.game, "%s", game_id ? game_id : "");
  snprintf(g.version, sizeof g.version, "%s", version ? version : "");
}

int rl_ach_init(const char* console, rl_ach_read_fn read, void* ud) {
  const char* session = g.session[0] ? g.session : getenv("RL_SESSION");
#if defined(__ANDROID__)
  if (!session || !*session) { android_session(g.session, sizeof g.session); session = g.session; }
#endif
  lock_init();
  if (g.ready) return g.conn != RL_NO_CONN;
  g.conn = RL_NO_CONN;
  g.ready = 1;
  g.read = read;
  g.read_ud = ud;
  snprintf(g.console, sizeof g.console, "%s", console ? console : "");
  if ((!session || !*session) && test_mode_start()) return 0;
  if (!session || !*session) return 0;
  g.inbuf = (char*)malloc(RL_MAX_LINE);
  if (!g.inbuf) return 0;
  snprintf(g.addr, sizeof g.addr, "%s", session);
  lock();
  g.conn = conn_open(g.addr, 1);
  if (g.conn == RL_NO_CONN) {
    /* Not there yet: unlocks wait in the queue and the library keeps looking. */
    g.retry_at = now_ms() + RL_RETRY_MS;
  } else {
    char* hello = hello_line();
    if (hello) q_push_locked(hello, 1);
    flush_locked();
  }
  unlock();
  if (g.conn == RL_NO_CONN) return 0;
  send_natives();
  return 1;
}

void rl_ach_frame(void) {
  if (!g.ready) return;
  g.frame++;
  pump();
  lock();
  flush_locked();   /* what waited for a slow or lost launcher, and looking for it again */
  unlock();
  send_natives();

}

void rl_ach_lboard(uint32_t id, int32_t value) {
  cJSON* o;
  if (!g.ready) return;
  o = msg("lboard");
  cJSON_AddNumberToObject(o, "id", id);
  cJSON_AddNumberToObject(o, "value", value);
  cJSON_AddNumberToObject(o, "frame", (double)g.frame);
  send_obj(o);
}

void rl_ach_presence(const char* text) {
  cJSON* o;
  if (!g.ready || !text) return;
  if (strncmp(text, g.presence, sizeof g.presence - 1) == 0) return;
  strncpy(g.presence, text, sizeof g.presence - 1);
  g.presence[sizeof g.presence - 1] = 0;
  o = msg("presence");
  cJSON_AddStringToObject(o, "text", g.presence);
  send_obj(o);
}

void rl_ach_native(uint32_t id) {
  cJSON* o;
  if (!g.ready) return;
  o = msg("native");
  cJSON_AddNumberToObject(o, "id", id);
  cJSON_AddNumberToObject(o, "frame", (double)g.frame);
  send_obj(o);
}

void rl_ach_native_define(uint32_t id, const char* title, const char* description, uint32_t gamerscore) {
  cJSON* a;
  lock_init();
  if (!g.natives) g.natives = cJSON_CreateArray();
  if (!g.natives) return;
  a = cJSON_CreateObject();
  cJSON_AddNumberToObject(a, "id", id);
  cJSON_AddStringToObject(a, "title", title ? title : "");
  cJSON_AddStringToObject(a, "description", description ? description : "");
  cJSON_AddNumberToObject(a, "gamerscore", gamerscore);
  cJSON_AddItemToArray(g.natives, a);
  g.natives_dirty = 1;
  if (g.ready) send_natives();
}

void rl_ach_native_earlier(uint32_t id) {
  cJSON* o;
  if (!g.ready) return;
  o = msg("native");
  cJSON_AddNumberToObject(o, "id", id);
  cJSON_AddBoolToObject(o, "earlier", 1);
  send_obj(o);
}

void rl_ach_event(const char* name) {
  cJSON* o;
  if (!g.ready || !name) return;
  o = msg("event");
  cJSON_AddStringToObject(o, "name", name);
  cJSON_AddNumberToObject(o, "frame", (double)g.frame);
  send_obj(o);
}

void rl_ach_event_earlier(const char* name) {
  cJSON* o;
  if (!g.ready || !name) return;
  o = msg("event");
  cJSON_AddStringToObject(o, "name", name);
  cJSON_AddBoolToObject(o, "earlier", 1);
  cJSON_AddNumberToObject(o, "frame", (double)g.frame);
  send_obj(o);
}

void rl_ach_save_loaded(void) {
  cJSON* o;
  if (!g.ready) return;
  o = msg("save_loaded");
  cJSON_AddNumberToObject(o, "frame", (double)g.frame);
  send_obj(o);
}

void rl_ach_casual(const char* reason) {
  cJSON* o;
  if (!g.ready) return;
  o = msg("casual");
  cJSON_AddStringToObject(o, "reason", reason ? reason : "");
  send_obj(o);
}

int rl_ach_quiet_toasts(void) { return g.quiet; }
int rl_ach_connected(void) { return g.ready && g.addr[0] && g.conn != RL_NO_CONN; }

void rl_ach_shutdown(void) {
  uint64_t until = now_ms() + 250;
  lock_init();
  lock();
  if (!g.ready) g.conn = RL_NO_CONN;   /* never started: nothing of ours to close */
  /* Give what's still waiting a last moment to go out, then let go. */
  for (;;) {
    flush_locked();
    if (!g.qcount || g.conn == RL_NO_CONN || now_ms() >= until) break;
    unlock();
#ifdef _WIN32
    Sleep(5);
#else
    { struct timespec ts = { 0, 5000000 }; nanosleep(&ts, NULL); }
#endif
    lock();
  }
  conn_close();
  q_free_locked();
  g.addr[0] = 0;
  g.retry_at = 0;
  unlock();
  free(g.inbuf);
  g.inbuf = NULL;
  cJSON_Delete(g.natives);
  g.natives = NULL;
  if (g.test) test_say("Test Mode: game closed");
  cJSON_Delete(g.test_list);
  g.test_list = NULL;
  if (g.test_log) fclose(g.test_log);
  g.test_log = NULL;
  g.test = 0;
  g.natives_dirty = 0;
  g.inlen = 0;
  g.ready = 0;
  g.rules = 0;
}
