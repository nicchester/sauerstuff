// serverctl.cpp: (modified) control of the standalone dedicated server.
//
// Only compiled into the standalone server (sauerstuff), never the client.
//
//  - admin console on stdin: POSIX terminals/pipes, Windows console/pipes
//  - control FIFO (-f<path>) so a daemonized server can still be administered (POSIX)
//  - signals: SIGTERM/SIGINT shut down gracefully, SIGHUP reopens the log and reloads bans
//  - daemon mode (-D), pidfile (-P<file>), syslog (-S[ident]), console off (-C)
//  - version and build information (-v)
//
// Everything here sticks to C89/POSIX.1-2001 interfaces (select, sigaction, mkfifo,
// fork/setsid, syslog) so it builds on old Linux, the BSDs, macOS and Solaris.
// No threads are used: input is polled from the main loop between network slices.

#include "engine.h"

#ifdef WIN32
  #include <process.h>
  #define getpid _getpid
#else
  #include <sys/types.h>
  #include <sys/stat.h>
  #include <sys/time.h>
  #include <sys/select.h>
  #include <unistd.h>
  #include <fcntl.h>
  #include <errno.h>
  #include <syslog.h>
#endif
#include <signal.h>

#define SAUERSTUFF_VERSION "0.1.0"
#define SERVER_BASE_VERSION "Cube 2: Sauerbraten (2020 release)"

// ---------------------------------------------------------------------------
// settings from the command line

static bool consoleenabled = true;     // -C turns the stdin console off
static bool consoleinteractive = false; // stdin is a terminal/console
static bool stdoutinteractive = false;  // stdout is a terminal/console
static bool daemonmode = false;         // -D
static bool usesyslog = false;          // -S[ident]
static string syslogident = "sauerstuff";
static string pidfile = "";             // -P<file>
static string fifopath = "";            // -f<path>

bool serverctl_option(const char *opt)
{
    switch(opt[1])
    {
        case 'D': daemonmode = true; return true;
        case 'P': copystring(pidfile, opt+2); return true;
        case 'f': copystring(fifopath, opt+2); return true;
        case 'S': usesyslog = true; if(opt[2]) copystring(syslogident, opt+2); return true;
        case 'C': consoleenabled = false; return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// version information

static const char *platformname()
{
#if defined(__linux__)
    return "Linux";
#elif defined(__sun) && (defined(__SVR4) || defined(__svr4__))
    return "Solaris/illumos";
#elif defined(__FreeBSD__)
    return "FreeBSD";
#elif defined(__OpenBSD__)
    return "OpenBSD";
#elif defined(__NetBSD__)
    return "NetBSD";
#elif defined(__DragonFly__)
    return "DragonFly BSD";
#elif defined(__APPLE__) && defined(__MACH__)
    return "macOS";
#elif defined(_AIX)
    return "AIX";
#elif defined(__hpux)
    return "HP-UX";
#elif defined(__CYGWIN__)
    return "Cygwin";
#elif defined(_WIN32)
    return "Windows";
#elif defined(__unix__) || defined(__unix)
    return "Unix";
#else
    return "unknown";
#endif
}

static const char *archname()
{
#if defined(__x86_64__) || defined(__amd64__) || defined(_M_X64)
    return "x86_64";
#elif defined(__i386__) || defined(__i386) || defined(_M_IX86)
    return "x86";
#elif defined(__aarch64__) || defined(_M_ARM64)
    return "aarch64";
#elif defined(__arm__) || defined(_M_ARM)
    return "arm";
#elif (defined(__sparc__) || defined(__sparc)) && (defined(__arch64__) || defined(__sparcv9))
    return "sparc64";
#elif defined(__sparc__) || defined(__sparc)
    return "sparc";
#elif defined(__powerpc64__) || defined(__ppc64__)
    return "ppc64";
#elif defined(__powerpc__) || defined(__ppc__) || defined(_ARCH_PPC)
    return "ppc";
#elif defined(__s390x__)
    return "s390x";
#elif defined(__mips64)
    return "mips64";
#elif defined(__mips__) || defined(__mips)
    return "mips";
#elif defined(__riscv)
    return "riscv";
#elif defined(__m68k__)
    return "m68k";
#elif defined(__alpha__)
    return "alpha";
#elif defined(__hppa__)
    return "hppa";
#elif defined(__ia64__)
    return "ia64";
#else
    return "unknown";
#endif
}

static const char *compilername()
{
#if defined(__clang__)
    return "clang " __clang_version__;
#elif defined(__GNUC__)
    return "gcc " __VERSION__;
#elif defined(__SUNPRO_CC)
    return "Oracle Developer Studio";
#elif defined(_MSC_VER)
    return "Microsoft Visual C++";
#else
    return "unknown";
#endif
}

void serverctl_printversion()
{
    union { uint i; uchar c[sizeof(uint)]; } endian;
    endian.i = 1;
    printf("Sauerstuff %s\n", SAUERSTUFF_VERSION);
    printf("a portable dedicated server based on %s\n", SERVER_BASE_VERSION);
    printf("platform: %s %s, %d-bit, %s-endian\n", platformname(), archname(), int(sizeof(void *)*8), endian.c[0] ? "little" : "big");
    printf("compiler: %s\n", compilername());
    printf("built:    %s %s\n", __DATE__, __TIME__);
}

void serverctl_printhelp(const char *progname)
{
    // show just the program name, not the path it was started with
    const char *name = progname && *progname ? progname : "sauerstuff";
    for(const char *p = name; *p; p++) if(*p == '/' || *p == '\\') name = p + 1;
    printf("Sauerstuff %s, a portable dedicated server based on %s\n\n", SAUERSTUFF_VERSION, SERVER_BASE_VERSION);
    printf("usage: %s [options]\n\n", name);
    printf("Options take their value directly after the letter, with no space: -j28786\n\n");
    printf("Network and game:\n");
    printf("  -j<port>     port to listen on (default 28785; uses this and the next port)\n");
    printf("  -i<ip>       address to listen on (default: all)\n");
    printf("  -c<n>        maximum number of players\n");
    printf("  -u<rate>     upload rate limit in bytes per second (0 = unlimited)\n");
    printf("  -m<host>     master server; -m on its own: don't register with any master\n");
    printf("  -n<desc>     server description shown in the server browser\n");
    printf("  -y<pass>     password players need to connect\n");
    printf("  -p<pass>     admin password (claim admin in game with /setmaster <pass>)\n");
    printf("  -o<n>        publicserver (default 0):\n");
    printf("               0 = anyone may claim master, any mastermode\n");
    printf("               1 = master needs auth or a password, mastermode open/veto only\n");
    printf("               2 = anyone may claim master, mastermode open/veto/locked\n\n");
    printf("Files:\n");
    printf("  -q<dir>      home directory for files the server writes\n");
    printf("  -k<dir>      extra package directory (searched for maps)\n");
    printf("  -g<file>     log to this file (appended to)\n\n");
    printf("Running the server:\n");
#ifndef WIN32
    printf("  -D           run as a daemon in the background (logs to server.log unless\n");
    printf("               -g or -S is given)\n");
    printf("  -f<path>     accept console commands on a control FIFO at <path>\n");
    printf("  -S[ident]    also log to syslog (facility daemon)\n");
#endif
    printf("  -P<file>     write the process id to <file>\n");
    printf("  -C           don't read console commands from standard input\n");
    printf("  -h, --help   show this help and exit\n");
    printf("  -v, --version  show version and platform information and exit\n\n");
    printf("Settings are read from server-init.cfg in the current directory.\n");
    printf("While the server runs, type \"help\" at its console for the admin commands.\n");
}

// ---------------------------------------------------------------------------
// signals

static volatile sig_atomic_t quitrequests = 0, reloadrequested = 0;
static int quitshandled = 0;

static void requestquit()
{
    // a third request means a graceful shutdown is stuck: give up immediately
    if(++quitrequests >= 3) _exit(EXIT_FAILURE);
}

#ifdef WIN32
static BOOL WINAPI consolectrlhandler(DWORD type)
{
    switch(type)
    {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
            requestquit();
            return TRUE;
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            // the process is killed when this returns, so give the main loop time to shut down
            requestquit();
            Sleep(3000);
            return FALSE;
    }
    return FALSE;
}
#else
static void quitsignal(int sig) { requestquit(); }
static void reloadsignal(int sig) { reloadrequested = 1; }

static void setsignal(int sig, void (*handler)(int))
{
    // sigaction rather than signal(): signal() has one-shot SysV semantics on Solaris
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(sig, &sa, NULL);
}
#endif

// ---------------------------------------------------------------------------
// line assembly for the console and FIFO

struct linereader
{
    char buf[512];
    int len;
    bool overflow;

    linereader() : len(0), overflow(false) { buf[0] = '\0'; }

    void reset() { len = 0; overflow = false; buf[0] = '\0'; }

    // returns true when a complete line is ready in buf
    bool addchar(int c)
    {
        if(c == '\n' || c == '\r')
        {
            if(overflow) { logoutf("console: line too long, ignored"); reset(); return false; }
            buf[len] = '\0';
            return len > 0;
        }
        if(c == '\t') c = ' ';
        if(uchar(c) < 32 || c == 127) return false;
        if(len >= int(sizeof(buf)) - 1) { overflow = true; return false; }
        buf[len++] = char(c);
        return false;
    }
};

static bool suppressmirror = false; // the terminal already shows what was typed

static void runline(char *line, const char *source, bool echo)
{
    // (Windows) PowerShell pipes and Notepad files start with a UTF-8 byte order mark
    if(!strncmp(line, "\xEF\xBB\xBF", 3)) line += 3;
    while(*line == ' ') line++;
    int n = int(strlen(line));
    while(n > 0 && line[n-1] == ' ') line[--n] = '\0';
    if(!*line) return;
    // keep an audit trail of admin commands in the log (an interactive terminal already shows them)
    if(echo)
    {
        suppressmirror = consoleinteractive && !strcmp(source, "console");
        logoutf("%s> %s", source, line);
        suppressmirror = false;
    }
    server::consolecommand(line);
}

static void feedlines(linereader &r, const char *data, int n, const char *source, bool echo)
{
    loopi(n) if(r.addchar(uchar(data[i])))
    {
        string line;
        copystring(line, r.buf, sizeof(line));
        r.reset();
        runline(line, source, echo);
    }
}

static bool echoconsole()
{
    // echo console commands into the log unless the terminal is the only place it goes
    return !consoleinteractive || haslogfile() || usesyslog;
}

// ---------------------------------------------------------------------------
// stdin console

static linereader consoleline;

#ifdef WIN32
enum { CIN_NONE = 0, CIN_CONSOLE, CIN_PIPE, CIN_FILE };
static int cintype = CIN_NONE;
static HANDLE cinhandle = NULL;

static void initconsole()
{
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode;
    stdoutinteractive = out && out != INVALID_HANDLE_VALUE && GetConsoleMode(out, &mode);
    if(stdoutinteractive) SetConsoleOutputCP(CP_UTF8);

    if(!consoleenabled) return;
    cinhandle = GetStdHandle(STD_INPUT_HANDLE);
    if(!cinhandle || cinhandle == INVALID_HANDLE_VALUE) { consoleenabled = false; return; }
    if(GetConsoleMode(cinhandle, &mode))
    {
        // raw key events; we do our own echo and line editing so log output can't block typing
        SetConsoleMode(cinhandle, ENABLE_PROCESSED_INPUT);
        cintype = CIN_CONSOLE;
        consoleinteractive = true;
    }
    else switch(GetFileType(cinhandle))
    {
        case FILE_TYPE_PIPE: cintype = CIN_PIPE; break;
        case FILE_TYPE_DISK: cintype = CIN_FILE; break;
        default: consoleenabled = false; break;
    }
}

static void disableconsole(const char *why)
{
    if(consoleinteractive) logoutf("console: %s, console disabled", why);
    consoleenabled = false;
}

static void pollconsole()
{
    if(!consoleenabled) return;
    switch(cintype)
    {
        case CIN_CONSOLE:
        {
            DWORD num = 0;
            while(consoleenabled && GetNumberOfConsoleInputEvents(cinhandle, &num) && num > 0)
            {
                INPUT_RECORD recs[32];
                DWORD got = 0;
                if(!ReadConsoleInputA(cinhandle, recs, min(num, DWORD(32)), &got) || !got) break;
                loopi(int(got))
                {
                    if(recs[i].EventType != KEY_EVENT || !recs[i].Event.KeyEvent.bKeyDown) continue;
                    int c = uchar(recs[i].Event.KeyEvent.uChar.AsciiChar);
                    loopj(max(int(recs[i].Event.KeyEvent.wRepeatCount), 1))
                    {
                        if(c == '\r')
                        {
                            fputs("\n", stdout);
                            feedlines(consoleline, "\n", 1, "console", echoconsole());
                        }
                        else if(c == '\b')
                        {
                            if(consoleline.len > 0) { consoleline.buf[--consoleline.len] = '\0'; fputs("\b \b", stdout); }
                        }
                        else if(c == 27)
                        {
                            while(consoleline.len > 0) { consoleline.len--; fputs("\b \b", stdout); }
                            consoleline.reset();
                        }
                        else if(c >= 32 && c != 127)
                        {
                            int oldlen = consoleline.len;
                            consoleline.addchar(c);
                            if(consoleline.len > oldlen) fputc(c, stdout);
                        }
                    }
                }
                fflush(stdout);
            }
            break;
        }
        case CIN_PIPE:
        {
            loopi(16)
            {
                DWORD avail = 0;
                if(!PeekNamedPipe(cinhandle, NULL, 0, NULL, &avail, NULL)) { disableconsole("end of input"); break; }
                if(!avail) break;
                char buf[512];
                DWORD got = 0;
                if(!ReadFile(cinhandle, buf, min(avail, DWORD(sizeof(buf))), &got, NULL) || !got) { disableconsole("end of input"); break; }
                feedlines(consoleline, buf, int(got), "console", echoconsole());
            }
            break;
        }
        case CIN_FILE:
        {
            char buf[512];
            DWORD got = 0;
            if(!ReadFile(cinhandle, buf, sizeof(buf), &got, NULL) || !got) { feedlines(consoleline, "\n", 1, "console", true); consoleenabled = false; }
            else feedlines(consoleline, buf, int(got), "console", true);
            break;
        }
    }
}

// keep a half-typed command intact when log output arrives
void serverctl_beginlog()
{
    if(cintype != CIN_CONSOLE || !consoleenabled || !consoleline.len) return;
    fputc('\r', stdout);
    loopi(consoleline.len) fputc(' ', stdout);
    fputc('\r', stdout);
}

void serverctl_endlog()
{
    if(cintype != CIN_CONSOLE || !consoleenabled || !consoleline.len) return;
    fwrite(consoleline.buf, 1, consoleline.len, stdout);
    fflush(stdout);
}

#else // POSIX

static void initconsole()
{
    stdoutinteractive = isatty(STDOUT_FILENO) != 0;
    if(!consoleenabled) return;
    consoleinteractive = isatty(STDIN_FILENO) != 0;
}

static void disableconsole(const char *why)
{
    if(consoleinteractive) logoutf("console: %s, console disabled", why);
    consoleenabled = false;
}

// returns true if fd has data (or EOF) waiting, without blocking
static bool fdreadable(int fd)
{
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(fd, &fds);
    struct timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 0;
    return select(fd + 1, &fds, NULL, NULL, &tv) > 0 && FD_ISSET(fd, &fds);
}

static void pollconsole()
{
    loopi(16)
    {
        if(!consoleenabled || !fdreadable(STDIN_FILENO)) break;
        char buf[512];
        ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));
        if(n > 0) feedlines(consoleline, buf, int(n), "console", echoconsole());
        else if(n == 0)
        {
            // run a final unterminated line, if any, before giving up on stdin
            if(consoleline.len) feedlines(consoleline, "\n", 1, "console", echoconsole());
            disableconsole("end of input");
        }
        else if(errno != EINTR && errno != EAGAIN) disableconsole("input error (running in the background?)");
        else break;
    }
}

void serverctl_beginlog() {}
void serverctl_endlog() {}

#endif

bool serverctl_mirrorstdout()
{
    return stdoutinteractive && !daemonmode && !suppressmirror;
}

// ---------------------------------------------------------------------------
// control FIFO (POSIX only)

#ifndef WIN32
static int fifofd = -1, fifokeepalive = -1;
static bool fifocreated = false;
static linereader fifoline;

static void setcloexec(int fd)
{
    int flags = fcntl(fd, F_GETFD);
    if(flags >= 0) fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}

static void openfifo()
{
    struct stat st;
    if(lstat(fifopath, &st) == 0)
    {
        if(!S_ISFIFO(st.st_mode)) { logoutf("control fifo: %s exists and is not a FIFO, not using it", fifopath); return; }
        if(st.st_uid != geteuid()) { logoutf("control fifo: %s is owned by another user, not using it", fifopath); return; }
        if(st.st_mode & (S_IRWXG | S_IRWXO))
        {
            if(chmod(fifopath, S_IRUSR | S_IWUSR)) { logoutf("control fifo: %s is accessible to other users and could not be restricted, not using it", fifopath); return; }
            logoutf("control fifo: restricted permissions on %s to its owner", fifopath);
        }
    }
    else
    {
        if(mkfifo(fifopath, S_IRUSR | S_IWUSR)) { logoutf("control fifo: could not create %s: %s", fifopath, strerror(errno)); return; }
        fifocreated = true;
    }
    fifofd = open(fifopath, O_RDONLY | O_NONBLOCK);
    if(fifofd < 0) { logoutf("control fifo: could not open %s: %s", fifopath, strerror(errno)); return; }
    // hold a write end open ourselves, so the FIFO never reports end-of-file between writers
    fifokeepalive = open(fifopath, O_WRONLY | O_NONBLOCK);
    setcloexec(fifofd);
    if(fifokeepalive >= 0) setcloexec(fifokeepalive);
    logoutf("control fifo: accepting commands on %s", fifopath);
}

static void pollfifo()
{
    if(fifofd < 0) return;
    loopi(16)
    {
        char buf[512];
        ssize_t n = read(fifofd, buf, sizeof(buf));
        if(n > 0) feedlines(fifoline, buf, int(n), "fifo", true);
        else break;
    }
}

static void closefifo()
{
    if(fifokeepalive >= 0) { close(fifokeepalive); fifokeepalive = -1; }
    if(fifofd >= 0) { close(fifofd); fifofd = -1; }
    if(fifocreated) { unlink(fifopath); fifocreated = false; }
}
#endif

// ---------------------------------------------------------------------------
// syslog

void serverctl_syslog(const char *msg)
{
#ifndef WIN32
    if(!usesyslog) return;
    // strip colour codes and convert from the game's character set to UTF-8
    char plain[512];
    filtertext(plain, msg, true, true, sizeof(plain)-1);
    uchar utf8[1024];
    size_t len = encodeutf8(utf8, sizeof(utf8)-1, (const uchar *)plain, strlen(plain));
    utf8[len] = '\0';
    syslog(LOG_INFO, "%s", (const char *)utf8);
#endif
}

// ---------------------------------------------------------------------------
// daemon mode and pidfile

#ifndef WIN32
static void daemonize()
{
    if(!haslogfile() && !usesyslog)
    {
        setlogfile("server.log");
        logoutf("daemon mode: no -g or -S given, logging to server.log");
    }
    fflush(NULL);
    pid_t pid = fork();
    if(pid < 0) fatal("daemon mode: fork failed: %s", strerror(errno));
    if(pid > 0) _exit(EXIT_SUCCESS);
    setsid();
    // fork again so the daemon can never reacquire a controlling terminal
    pid = fork();
    if(pid < 0) fatal("daemon mode: second fork failed: %s", strerror(errno));
    if(pid > 0) _exit(EXIT_SUCCESS);
    int fd = open("/dev/null", O_RDWR);
    if(fd >= 0)
    {
        dup2(fd, STDIN_FILENO);
        dup2(fd, STDOUT_FILENO);
        dup2(fd, STDERR_FILENO);
        if(fd > STDERR_FILENO) close(fd);
    }
}
#endif

static long pidowner = 0;

static void writepidfile()
{
    if(!pidfile[0]) return;
    FILE *f = fopen(pidfile, "w");
    if(!f) { logoutf("pidfile: could not write %s", pidfile); pidfile[0] = '\0'; return; }
    fprintf(f, "%ld\n", (long)getpid());
    fclose(f);
    pidowner = (long)getpid();
}

static void serverctl_cleanup()
{
    if(pidfile[0] && pidowner == (long)getpid()) remove(pidfile);
#ifndef WIN32
    closefifo();
    if(usesyslog) closelog();
#endif
}

// ---------------------------------------------------------------------------

void serverctl_init()
{
#ifdef WIN32
    if(daemonmode) { logoutf("daemon mode (-D) is not supported on Windows, ignoring"); daemonmode = false; }
    if(fifopath[0]) { logoutf("control fifo (-f) is not supported on Windows, ignoring"); fifopath[0] = '\0'; }
    if(usesyslog) { logoutf("syslog (-S) is not supported on Windows, ignoring"); usesyslog = false; }
    SetConsoleCtrlHandler(consolectrlhandler, TRUE);
#else
    if(usesyslog) openlog(syslogident, LOG_PID, LOG_DAEMON);
    if(daemonmode)
    {
        daemonize();
        consoleenabled = false;
    }
    setsignal(SIGINT, quitsignal);
    setsignal(SIGTERM, quitsignal);
    setsignal(SIGHUP, reloadsignal);
    setsignal(SIGPIPE, SIG_IGN);
    // reading the terminal from a background job must fail, not stop the server
    setsignal(SIGTTIN, SIG_IGN);
    setsignal(SIGTTOU, SIG_IGN);
#endif
    initconsole();
    writepidfile();
    atexit(serverctl_cleanup);
#ifndef WIN32
    if(fifopath[0]) openfifo();
#endif
    if(consoleenabled && consoleinteractive) logoutf("admin console ready, type \"help\" for a list of commands");
}

void serverctl_update()
{
    if(quitrequests > quitshandled)
    {
        quitshandled = quitrequests;
        logoutf("shutdown requested by signal");
        server::consolecommand("quit");
    }
    if(reloadrequested)
    {
        reloadrequested = 0;
        reopenlogfile();
        logoutf("SIGHUP: reopened log file");
        server::consolecommand("reloadbans");
    }
    pollconsole();
#ifndef WIN32
    pollfifo();
#endif
}
