// SPDX-License-Identifier: AGPL-3.0-or-later
// FTP server: plain FTP while the game runs, so any client (curl, FileZilla,
// WinSCP) reads and writes files. Off by default (sotn.ini ftp_server = 0,
// ftp_port = 5000, the port of the common homebrew FTP servers); the port
// menu row FTP server switches it live.
//
// SECURITY: no password and no TLS. On Switch it serves the whole SD card
// (sdmc:/) with write access; on Linux the game folder. Anyone on the
// network can read, change or delete every file while it runs. Turn it on
// only on a network you trust.
//
// Commands: USER PASS (any), SYST FEAT OPTS PWD CWD CDUP TYPE MODE STRU PASV
// EPSV LIST NLST MLSD MLST RETR STOR APPE REST DELE MKD RMD RNFR RNTO SIZE
// MDTM NOOP ALLO ABOR QUIT (and the X* aliases). PORT and EPRT get 502:
// passive mode only. TYPE A is accepted but sent as binary.
//
// One client at a time: a second gets 421. The server runs on its own thread
// (Switch: priority 0x3B, below the game's 0x2C). Every wait is a poll of at
// most 50 ms, so a stop (menu, sleep, exit) joins quickly. A transfer moves
// 64 KB, then sleeps 1 ms.
//
// Overwriting sotn.nro while the game runs is fine: the NRO is loaded into
// memory whole, the file is not mapped. No special case.
#include "ftp_server.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int g_FtpOn, g_FtpPort; // cheats.c (sotn.ini ftp_server, ftp_port)

#ifdef _WIN32
// ponytail: no winsock port, as the editor server; the PC has its files
// (no address line either: the row is on by default and does nothing here)
int Ftp_Start(const char* root, const char* ip, int port) { return -1; }
void Ftp_Stop(void) {}
void Ftp_Suspend(void) {}
int Ftp_Port(void) { return 0; }
void Ftp_OnFrame(void) {}
void Ftp_RefreshAddress(void) {}
const char* Ftp_Status(void) { return NULL; }
#else
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
int SwitchNx_NetInit(void); // switch_nx.c, shared with the editor server
#define ROOT "sdmc:/"
#define NAP() svcSleepThread(1000000)
#else
#include <pthread.h>
#define NAP() usleep(1000)
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

int Net_HostIp(char* ip, int size); // editor_net.c

#define BUF_SIZE (64 * 1024)
#define POLL_MS 50
#define IDLE_S 600 // a silent control connection closes
#define DATA_S 30  // a stalled data connection gives up
#define PATH_MAX_FTP 1024

static int s_listen = -1, s_port, s_failed;
static int s_retries, s_wait; // after a resume: more tries, s_wait frames apart
static volatile int s_stop;
static char s_root[256]; // no trailing '/': root + "/a/b"
static char s_status[40];
static char s_buf[BUF_SIZE];

// the one session (one client at a time)
static struct {
    int ctl, pasv, quit;
    long long rest;              // REST: for the next command only
    char cwd[PATH_MAX_FTP];      // virtual: "/" is the root
    char from[PATH_MAX_FTP + 256]; // RNFR, real path
    char line[4096];
    int len;
} S;

static void NonBlock(int fd) { fcntl(fd, F_SETFL, O_NONBLOCK); }

// 1: fd is ready (or has an error the next call sees); 0: stop or timeout
static int WaitFd(int fd, short ev, int secs) {
    time_t end = time(NULL) + secs;
    while (!s_stop && time(NULL) <= end) {
        struct pollfd p = {fd, ev, 0};
        int r = poll(&p, 1, POLL_MS);
        if (r > 0) {
            return 1;
        }
        if (r < 0 && errno != EINTR) {
            return 0;
        }
    }
    return 0;
}

static int SendAll(int fd, const char* p, size_t n) {
    while (n > 0) {
        ssize_t k;
        if (!WaitFd(fd, POLLOUT, DATA_S)) {
            return -1;
        }
        k = send(fd, p, n, MSG_NOSIGNAL);
        if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            continue;
        }
        if (k <= 0) {
            return -1;
        }
        p += k;
        n -= (size_t)k;
    }
    return 0;
}

static void Reply(const char* fmt, ...) {
    char b[PATH_MAX_FTP + 256];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(b, sizeof(b) - 2, fmt, ap);
    va_end(ap);
    n = n < 0 ? 0 : n > (int)sizeof(b) - 3 ? (int)sizeof(b) - 3 : n;
    b[n++] = '\r';
    b[n++] = '\n';
    SendAll(S.ctl, b, (size_t)n);
}

// ---- paths -----------------------------------------------------------------
// arg (rooted or relative to the folder) to a virtual path: "." and ".." fold
// lexically, ".." stops at "/", so no path leaves the root. Then the real one.
static int Path(const char* arg, char* virt, char* real) {
    char tmp[PATH_MAX_FTP * 2 + 2], *seg, *save;
    size_t n = 0;
    if (strlen(arg) + strlen(S.cwd) + 2 > sizeof(tmp)) {
        return -1; // never cut: a cut path names another file
    }
    snprintf(tmp, sizeof(tmp), "%s/%s", arg[0] == '/' ? "" : S.cwd, arg);
    virt[0] = 0;
    for (seg = strtok_r(tmp, "/", &save); seg; seg = strtok_r(NULL, "/", &save)) {
        if (!strcmp(seg, ".")) {
            continue;
        }
        if (!strcmp(seg, "..")) {
            char* s = strrchr(virt, '/');
            if (s) {
                *s = 0;
                n = (size_t)(s - virt);
            }
            continue;
        }
        if (n + strlen(seg) + 2 > PATH_MAX_FTP) {
            return -1;
        }
        n += (size_t)snprintf(virt + n, PATH_MAX_FTP - n, "/%s", seg);
    }
    if (!n) {
        strcpy(virt, "/");
    }
    snprintf(real, PATH_MAX_FTP + 256, "%s%s", s_root, virt);
    return 0;
}

#define PATHS                                                                  \
    char virt[PATH_MAX_FTP], real[PATH_MAX_FTP + 256];                         \
    if (Path(arg, virt, real)) {                                               \
        Reply("553 Path too long.");                                           \
        return;                                                                \
    }

// ---- data connection (passive only) ---------------------------------------
static void ClosePasv(void) {
    if (S.pasv >= 0) {
        close(S.pasv);
        S.pasv = -1;
    }
}

// a listener on the address the client reached us on, any free port
static void OpenPasv(int extended) {
    struct sockaddr_in a;
    socklen_t n = sizeof(a);
    unsigned ip, port;
    ClosePasv();
    if (getsockname(S.ctl, (struct sockaddr*)&a, &n) == 0) {
        a.sin_port = 0;
        S.pasv = socket(AF_INET, SOCK_STREAM, 0);
    }
    if (S.pasv < 0 || bind(S.pasv, (struct sockaddr*)&a, sizeof(a)) < 0 ||
        listen(S.pasv, 1) < 0 ||
        getsockname(S.pasv, (struct sockaddr*)&a, &n) < 0) {
        ClosePasv();
        Reply("425 Cannot open a passive port.");
        return;
    }
    NonBlock(S.pasv);
    ip = ntohl(a.sin_addr.s_addr);
    port = ntohs(a.sin_port);
    if (extended) {
        Reply("229 Entering Extended Passive Mode (|||%u|)", port);
    } else {
        Reply("227 Entering Passive Mode (%u,%u,%u,%u,%u,%u)", ip >> 24,
              (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, port >> 8,
              port & 255);
    }
}

// after the 150 reply: the client's data connection, or -1
static int AcceptData(void) {
    int fd = -1;
    if (S.pasv >= 0 && WaitFd(S.pasv, POLLIN, DATA_S)) {
        fd = accept(S.pasv, NULL, NULL);
    }
    ClosePasv();
    if (fd >= 0) {
        NonBlock(fd);
    }
    return fd;
}

// ---- listings --------------------------------------------------------------
// mode 0 LIST (ls -l), 1 NLST (names), 2 MLSD/MLST facts
static int Entry(char* out, size_t size, const char* name, const struct stat* st,
                 int mode) {
    struct tm tm;
    char date[20];
    int dir = S_ISDIR(st->st_mode);
    time_t now = time(NULL), t = st->st_mtime;
    gmtime_r(&t, &tm);
    if (mode == 1) {
        return snprintf(out, size, "%s\r\n", name);
    }
    if (mode == 2) {
        strftime(date, sizeof(date), "%Y%m%d%H%M%S", &tm);
        return snprintf(out, size, "type=%s;size=%lld;modify=%s; %s\r\n",
                        dir ? "dir" : "file", (long long)st->st_size, date,
                        name);
    }
    strftime(date, sizeof(date),
             t > now - 180 * 86400 && t < now + 86400 ? "%b %d %H:%M"
                                                      : "%b %d  %Y",
             &tm);
    return snprintf(out, size, "%s 1 sotn sotn %lld %s %s\r\n",
                    dir ? "drwxr-xr-x" : "-rw-r--r--", (long long)st->st_size,
                    date, name);
}

static void List(const char* arg, int mode) {
    struct stat st;
    char line[PATH_MAX_FTP + 128], sub[PATH_MAX_FTP + 512];
    int fd, ok = 1, k;
    size_t used = 0;
    DIR* d = NULL;
    struct dirent* e;
    while (arg[0] == '-') { // "LIST -la": the options of ls, ignored
        arg = strchr(arg, ' ');
        arg = arg ? arg + 1 : "";
    }
    PATHS;
    if (stat(real, &st) != 0 || (S_ISDIR(st.st_mode) && !(d = opendir(real)))) {
        Reply("550 No such file or folder.");
        return;
    }
    Reply("150 Here comes the listing.");
    if ((fd = AcceptData()) < 0) {
        if (d) {
            closedir(d);
        }
        Reply("425 No data connection.");
        return;
    }
    if (!d) { // one file
        used = (size_t)Entry(s_buf, BUF_SIZE, strrchr(virt, '/') + 1, &st, mode);
    }
    while (ok && !s_stop && d && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) {
            continue;
        }
        snprintf(sub, sizeof(sub), "%s%s%s", real,
                 real[strlen(real) - 1] == '/' ? "" : "/", e->d_name);
        if (stat(sub, &st) != 0) {
            continue;
        }
        k = Entry(line, sizeof(line), e->d_name, &st, mode);
        if (k <= 0 || k >= (int)sizeof(line)) {
            continue;
        }
        if (used + (size_t)k > BUF_SIZE) {
            ok = SendAll(fd, s_buf, used) == 0;
            used = 0;
        }
        memcpy(s_buf + used, line, (size_t)k);
        used += (size_t)k;
    }
    if (ok && used) {
        ok = SendAll(fd, s_buf, used) == 0;
    }
    if (d) {
        closedir(d);
    }
    close(fd);
    Reply(ok ? "226 Listing sent." : "426 Listing aborted.");
}

static void Mlst(const char* arg) {
    struct stat st;
    char line[PATH_MAX_FTP + 128];
    PATHS;
    if (stat(real, &st) != 0) {
        Reply("550 No such file or folder.");
        return;
    }
    Entry(line, sizeof(line), virt, &st, 2);
    line[strlen(line) - 2] = 0; // Reply ends the line
    Reply("250-Listing %s\r\n %s\r\n250 End.", virt, line);
}

// ---- transfers -------------------------------------------------------------
static void Retr(const char* arg, long long rest) {
    FILE* f = NULL;
    struct stat st;
    size_t k;
    int fd, ok = 1;
    PATHS;
    if (stat(real, &st) != 0 || S_ISDIR(st.st_mode) || !(f = fopen(real, "rb")) ||
        (rest && fseeko(f, (off_t)rest, SEEK_SET))) {
        if (f) {
            fclose(f);
        }
        Reply("550 Cannot read the file.");
        return;
    }
    Reply("150 Sending %s.", virt);
    if ((fd = AcceptData()) < 0) {
        fclose(f);
        Reply("425 No data connection.");
        return;
    }
    while (ok && (k = fread(s_buf, 1, BUF_SIZE, f)) > 0) {
        ok = SendAll(fd, s_buf, k) == 0;
        NAP();
    }
    ok = ok && !ferror(f);
    fclose(f);
    close(fd);
    Reply(ok ? "226 Transfer complete." : "426 Transfer aborted.");
}

// STOR: from the start, the old end cut off; after REST: from that offset,
// the rest of the file kept (resume); APPE: at the end
static void Stor(const char* arg, long long rest, int append) {
    FILE* f;
    ssize_t k;
    int fd, ok = 1, written = 1;
    PATHS;
    f = fopen(real, append ? "ab" : rest ? "r+b" : "wb");
    if (!f && rest && !append) {
        f = fopen(real, "wb");
    }
    if (!f || (rest && !append && fseeko(f, (off_t)rest, SEEK_SET))) {
        if (f) {
            fclose(f);
        }
        Reply("550 Cannot write the file.");
        return;
    }
    Reply("150 Receiving %s.", virt);
    if ((fd = AcceptData()) < 0) {
        fclose(f);
        Reply("425 No data connection.");
        return;
    }
    for (;;) {
        if (!WaitFd(fd, POLLIN, DATA_S)) {
            ok = 0;
            break;
        }
        k = recv(fd, s_buf, BUF_SIZE, 0);
        if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            continue;
        }
        if (k <= 0) {
            ok = k == 0;
            break;
        }
        if (fwrite(s_buf, 1, (size_t)k, f) != (size_t)k) {
            written = 0;
            break;
        }
        NAP();
    }
    written = fclose(f) == 0 && written;
    close(fd);
    Reply(!written ? "451 Write error (SD card full?)."
          : ok     ? "226 Transfer complete."
                   : "426 Transfer aborted.");
}

// ---- commands --------------------------------------------------------------
static void Command(char* line) {
    char* arg = strchr(line, ' ');
    char *c = line, virt[PATH_MAX_FTP], real[PATH_MAX_FTP + 256];
    struct stat st;
    struct tm tm;
    long long rest = S.rest;
    S.rest = 0;
    if (arg) {
        *arg++ = 0;
    } else {
        arg = line + strlen(line);
    }
    for (; *c; c++) {
        *c = (*c >= 'a' && *c <= 'z') ? *c - 32 : *c;
    }
    c = line;
#define IS(name) (!strcmp(c, name))
    if (IS("USER")) {
        Reply("331 Any password.");
    } else if (IS("PASS")) {
        Reply("230 Logged in.");
    } else if (IS("SYST")) {
        Reply("215 UNIX Type: L8");
    } else if (IS("FEAT")) {
        Reply("211-Features:\r\n EPSV\r\n MDTM\r\n MLST type*;size*;modify*;\r\n"
              " PASV\r\n REST STREAM\r\n SIZE\r\n UTF8\r\n211 End");
    } else if (IS("OPTS")) {
        Reply("200 OK.");
    } else if (IS("PWD") || IS("XPWD")) {
        Reply("257 \"%s\" is the current folder.", S.cwd);
    } else if (IS("CWD") || IS("XCWD") || IS("CDUP") || IS("XCUP")) {
        if (Path(IS("CWD") || IS("XCWD") ? arg : "..", virt, real) == 0 &&
            stat(real, &st) == 0 && S_ISDIR(st.st_mode)) {
            strcpy(S.cwd, virt);
            Reply("250 Folder %s.", virt);
        } else {
            Reply("550 No such folder.");
        }
    } else if (IS("TYPE")) {
        Reply("200 Type set (always binary).");
    } else if (IS("MODE") || IS("STRU")) {
        int ok = (arg[0] | 32) == (IS("MODE") ? 's' : 'f');
        Reply(ok ? "200 OK." : "504 Only stream mode and file structure.");
    } else if (IS("PASV")) {
        OpenPasv(0);
    } else if (IS("EPSV")) {
        if ((arg[0] | 32) == 'a') { // EPSV ALL
            Reply("200 OK.");
        } else {
            OpenPasv(1);
        }
    } else if (IS("PORT") || IS("EPRT")) {
        Reply("502 Active mode is not supported: use passive mode.");
    } else if (IS("LIST") || IS("NLST") || IS("MLSD")) {
        List(arg, IS("LIST") ? 0 : IS("NLST") ? 1 : 2);
    } else if (IS("MLST")) {
        Mlst(arg);
    } else if (IS("RETR")) {
        Retr(arg, rest);
    } else if (IS("STOR") || IS("APPE")) {
        Stor(arg, rest, IS("APPE"));
    } else if (IS("REST")) {
        S.rest = strtoll(arg, NULL, 10);
        S.rest = S.rest < 0 ? 0 : S.rest;
        Reply("350 Restarting at %lld.", S.rest);
    } else if (IS("DELE") || IS("MKD") || IS("XMKD") || IS("RMD") ||
               IS("XRMD") || IS("RNFR") || IS("RNTO") || IS("SIZE") ||
               IS("MDTM")) {
        int r;
        if (Path(arg, virt, real)) {
            Reply("553 Path too long.");
        } else if (IS("DELE")) {
            r = unlink(real);
            Reply(r ? "550 Cannot delete." : "250 Deleted.");
        } else if (IS("MKD") || IS("XMKD")) {
            if (mkdir(real, 0777)) {
                Reply("550 Cannot create the folder.");
            } else {
                Reply("257 \"%s\" created.", virt);
            }
        } else if (IS("RMD") || IS("XRMD")) {
            r = rmdir(real);
            Reply(r ? "550 Cannot remove the folder." : "250 Removed.");
        } else if (IS("RNFR")) {
            if (stat(real, &st) == 0) {
                snprintf(S.from, sizeof(S.from), "%s", real);
                Reply("350 Ready for RNTO.");
            } else {
                Reply("550 No such file or folder.");
            }
        } else if (IS("RNTO")) {
            if (!S.from[0]) {
                Reply("503 RNFR first.");
            } else {
                r = rename(S.from, real);
                Reply(r ? "550 Cannot rename." : "250 Renamed.");
            }
        } else if (stat(real, &st) != 0 || S_ISDIR(st.st_mode)) {
            Reply("550 No such file.");
        } else if (IS("SIZE")) {
            Reply("213 %lld", (long long)st.st_size);
        } else { // MDTM
            char date[20];
            time_t t = st.st_mtime;
            gmtime_r(&t, &tm);
            strftime(date, sizeof(date), "%Y%m%d%H%M%S", &tm);
            Reply("213 %s", date);
        }
        if (!IS("RNFR")) {
            S.from[0] = 0;
        }
    } else if (IS("NOOP")) {
        Reply("200 OK.");
    } else if (IS("ALLO")) {
        Reply("202 No storage allocation needed.");
    } else if (IS("ABOR")) {
        Reply("226 No transfer to abort.");
    } else if (IS("QUIT")) {
        Reply("221 Goodbye.");
        S.quit = 1;
    } else {
        Reply("502 %s is not implemented.", c);
    }
#undef IS
}

// a second client while one is connected
static void Refuse(void) {
    static const char busy[] = "421 One client at a time: try again later.\r\n";
    int fd = accept(s_listen, NULL, NULL);
    if (fd >= 0) {
        send(fd, busy, sizeof(busy) - 1, MSG_NOSIGNAL);
        close(fd);
    }
}

static void Session(int fd) {
    time_t idle = time(NULL);
    char* nl;
    ssize_t k;
    memset(&S, 0, sizeof(S));
    S.ctl = fd;
    S.pasv = -1;
    strcpy(S.cwd, "/");
    NonBlock(fd);
    Reply("220 sotn FTP server: no password.");
    while (!s_stop && !S.quit) {
        struct pollfd p[2] = {{fd, POLLIN, 0}, {s_listen, POLLIN, 0}};
        if (poll(p, 2, POLL_MS) < 0 && errno != EINTR) {
            break;
        }
        if (p[1].revents & POLLIN) {
            Refuse();
        }
        if (!(p[0].revents & (POLLIN | POLLHUP | POLLERR))) {
            if (time(NULL) - idle > IDLE_S) {
                Reply("421 Idle too long.");
                break;
            }
            continue;
        }
        k = recv(fd, S.line + S.len, sizeof(S.line) - 1 - (size_t)S.len, 0);
        if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) {
            continue;
        }
        if (k <= 0) {
            break;
        }
        idle = time(NULL);
        S.len += (int)k;
        while (!S.quit && (nl = memchr(S.line, '\n', (size_t)S.len))) {
            int used = (int)(nl - S.line) + 1;
            *nl = 0;
            if (nl > S.line && nl[-1] == '\r') {
                nl[-1] = 0;
            }
            if (S.line[0]) {
                Command(S.line);
            }
            S.len -= used;
            memmove(S.line, S.line + used, (size_t)S.len);
        }
        if (S.len >= (int)sizeof(S.line) - 1) {
            Reply("500 Line too long.");
            S.len = 0;
        }
    }
    ClosePasv();
    close(fd);
}

static void Worker(void* arg) {
    (void)arg;
    while (!s_stop) {
        struct pollfd p = {s_listen, POLLIN, 0};
        int fd;
        if (poll(&p, 1, POLL_MS) <= 0) {
            continue;
        }
        if ((fd = accept(s_listen, NULL, NULL)) >= 0) {
            Session(fd);
        }
    }
}

#ifdef __SWITCH__
static Thread s_thread;
static int ThreadStart(void) {
    // 0x3B: the lowest priority the NRO may use, below the game thread (0x2C)
    Result rc = threadCreate(&s_thread, Worker, NULL, NULL, 0x10000, 0x3B, -2);
    if (R_FAILED(rc)) {
        rc = threadCreate(&s_thread, Worker, NULL, NULL, 0x10000, 0x2C, -2);
    }
    if (R_SUCCEEDED(rc) && R_FAILED(rc = threadStart(&s_thread))) {
        threadClose(&s_thread);
    }
    return R_FAILED(rc) ? -1 : 0;
}
static void ThreadJoin(void) {
    threadWaitForExit(&s_thread);
    threadClose(&s_thread);
}
#else
static pthread_t s_thread;
static void* WorkerP(void* arg) {
    Worker(arg);
    return NULL;
}
static int ThreadStart(void) {
    return pthread_create(&s_thread, NULL, WorkerP, NULL) ? -1 : 0;
}
static void ThreadJoin(void) { pthread_join(s_thread, NULL); }
#endif

int Ftp_Start(const char* root, const char* ip, int port) {
    struct sockaddr_in a;
    socklen_t n = sizeof(a);
    size_t len = strlen(root);
    int one = 1;
    if (s_listen >= 0) {
        return 0;
    }
#ifdef __SWITCH__
    if (SwitchNx_NetInit() != 0) {
        snprintf(s_status, sizeof(s_status), "FTP: NO NETWORK (SOCKETS)");
        return -1;
    }
#endif
    while (len > 0 && root[len - 1] == '/') {
        len--;
    }
    snprintf(s_root, sizeof(s_root), "%.*s", (int)len, root);
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = ip ? inet_addr(ip) : htonl(INADDR_ANY);
    s_listen = socket(AF_INET, SOCK_STREAM, 0);
    if (s_listen >= 0) {
        setsockopt(s_listen, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    }
    if (s_listen < 0 || bind(s_listen, (struct sockaddr*)&a, sizeof(a)) < 0 ||
        listen(s_listen, 1) < 0 ||
        getsockname(s_listen, (struct sockaddr*)&a, &n) < 0) {
        // another FTP server (sys-ftpd, ftpd) may own the port: give up
        fprintf(stderr, "[ftp] port %d: %s: not started\n", port,
                strerror(errno));
        if (s_listen >= 0) {
            close(s_listen);
        }
        s_listen = -1;
        snprintf(s_status, sizeof(s_status), "FTP: PORT %d IN USE", port);
        return -1;
    }
    NonBlock(s_listen);
    s_port = ntohs(a.sin_port);
    s_stop = 0;
    if (ThreadStart() != 0) {
        fprintf(stderr, "[ftp] no thread: not started\n");
        close(s_listen);
        s_listen = -1;
        snprintf(s_status, sizeof(s_status), "FTP: NO THREAD");
        return -1;
    }
    Ftp_RefreshAddress();
    fprintf(stderr, "[ftp] listening port %d, root %s/: %s\n", s_port,
            s_root, s_status);
    return 0;
}

void Ftp_Stop(void) {
    if (s_listen < 0) {
        return;
    }
    s_stop = 1;
    ThreadJoin(); // the session closes its own sockets
    close(s_listen);
    s_listen = -1;
    s_status[0] = 0;
    fprintf(stderr, "[ftp] stopped\n");
}

int Ftp_Port(void) { return s_listen >= 0 ? s_port : 0; }

void Ftp_RefreshAddress(void) {
    char ip[16];
    if (s_listen < 0) {
        return;
    }
    if (Net_HostIp(ip, sizeof(ip))) {
        snprintf(s_status, sizeof(s_status), "FTP: NO NETWORK");
    } else {
        snprintf(s_status, sizeof(s_status), "FTP://%s:%d/", ip, s_port);
    }
}

const char* Ftp_Status(void) {
    if (!g_FtpOn) {
        return NULL;
    }
    return s_status[0] ? s_status : "FTP: STARTING";
}

// HOME, sleep (editor_net.c Editor_Suspend): stop now; after the resume the
// network may need a few seconds, so the start gets 8 tries, 1 s apart.
void Ftp_Suspend(void) {
    Ftp_Stop();
    s_failed = 0;
    s_retries = 8;
    s_wait = 0;
}

// A failed start (port in use) stays failed until the row is switched off
// and on again: no retry loop against another server's port (only the few
// tries after a resume).
void Ftp_OnFrame(void) {
#ifndef __SWITCH__
    static char root[256];
#endif
    int r;
    if (s_listen >= 0 && (!g_FtpOn || s_port != g_FtpPort)) {
        Ftp_Stop();
    }
    if (!g_FtpOn) {
        s_failed = s_retries = s_wait = 0;
        s_status[0] = 0;
        return;
    }
    if (s_listen >= 0 || s_failed || (s_wait > 0 && s_wait--)) {
        return;
    }
#ifdef __SWITCH__
    r = Ftp_Start(ROOT, NULL, g_FtpPort);
#else
    if (!root[0] && !getcwd(root, sizeof(root))) {
        strcpy(root, "."); // the game folder
    }
    r = Ftp_Start(root, NULL, g_FtpPort);
#endif
    if (r == 0) {
        s_retries = 0;
    } else if (s_retries > 0) {
        s_retries--;
        s_wait = 60; // frames
    } else {
        s_failed = 1;
    }
}
#endif
