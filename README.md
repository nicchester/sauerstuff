# Sauerstuff

**Sauerstuff** is a modified dedicated server for [Cube 2: Sauerbraten](http://sauerbraten.org), intended to be highly portable, small and adds a few nice server-side features, such as rugby CTF and an administration console. Sauerstuff strips out all client code, its only dependency is zlib, and even builds on my Sun Ultra 5 under Solaris 8 or the Playstation 2 Linux Kit. 

This grew out of my attempts to get a Sauerbraten server to build and run on a Playstation 2 in a folder called sauer_stuff. Sauerbraten is one of my favourite games and I wanted a tiny server that would run on a potato. I initially commented out as much of the client code as possible while still remaining buildable, made a few fixes to build on a crusty old GCC 2.95, and added a rudimentary implementation of Rugby CTF. I have since used Claude to flesh out the project with a focus on extreme portability, a comprehensive readme, a server administration console, etc. 

All credits are due to the original authors of Sauerbraten, thanks for a great game. 

gl;hf

## Overview

Sauerstuff turns the Sauerbraten dedicated server into a small, portable program for
headless machines: a Raspberry Pi, an old Linux box, a BSD or Solaris server, even an old games console. It adds an admin console, rugby mode and game-time reminders, can run unattended
as a proper Unix daemon, and builds without SDL or OpenGL. The game protocol is unchanged,
so ordinary Sauerbraten clients connect as normal.

This repository contains **only the server**: the game client, the RPG demo and their
build files have been removed. To play, use the official Sauerbraten client.

- [Changes from upstream](#changes-from-upstream)
- [Building](#building)
- [Running the server](#running-the-server)
- [Command and settings reference](#command-and-settings-reference)
- [License](#license)

## Changes from upstream

### Server-only source tree

Everything the dedicated server doesn't compile has been removed:

- **Client code**: the renderer, sound, menus, physics, editing and model code in
  `src/engine`, and the client side of the game in `src/fpsgame` (`client.cpp`, `fps.cpp`,
  `weapon.cpp`, `render.cpp`, the bots' client-side AI, and so on).
- **Client-only shared code**: the OpenGL helpers (`glemu`, `glexts`), `geom.cpp`,
  `zip.cpp`, the precompiled-header stubs and the `cube2font` tool.
- **The RPG demo** (`src/rpggame`), the **Xcode** project, and the client's Visual Studio,
  Code::Blocks and installer files.
- **SDL**: its headers in `src/include` and its import libraries in `src/lib`/`src/lib64`,
  along with the prebuilt `enet.lib` (ENet is now built from `src/enet` on every platform).
- **Client launch scripts** (`sauerbraten.bat`, `sauerbraten_unix`, `rpg.bat`).

What remains is Sauerstuff itself (`sauerstuff`), the master server (`sauer_master`, which keeps
the public server list), ENet, and zlib's headers and Windows DLL. Server builds also skip
the client-only parts of the shared headers: the quaternion and matrix maths in
`shared/geom.h` and the 3D menu interface in `shared/iengine.h`. `src/shared/cube.h` now
stops the build with a clear error if it is compiled without `-DSTANDALONE`. Some files still
contain `#ifndef STANDALONE` blocks of client code; they are never compiled and were left in
place so upstream fixes can still be merged easily.

### Admin console

Sauerstuff reads commands typed into its terminal (or piped to its standard
input). Players can be named by client number, exact name, or any unique part of a name; if
a name matches more than one player, the console lists them and asks for a number.

| Command | What it does |
|---|---|
| `help` | List the commands |
| `status` (`list`) | Map, mode, time left, mastermode, team scores, where each flag is, and each player's number, name, IP, team, privilege, state, ping, frags (plus flags and rugby passes in flag modes) and mute status |
| `say <message>` | Send a message to every player as the server |
| `kick <player> [reason]` | Disconnect a player. Unlike an in-game kick, this does **not** also ban them for 4 hours; use `ban` for that |
| `ban <player\|ip[/bits]> [minutes] [reason]` | Ban an IP address or range (e.g. `10.0.0.0/8`). Permanent unless minutes are given. Anyone connected from a banned address is disconnected, admins included |
| `unban <ip[/bits]\|number>` | Remove a ban, by address or by its number in `bans` |
| `bans` | List console bans, `ipban` lines from config files, in-game kick bans and master-server bans |
| `reloadbans` | Re-read the bans file |
| `mute <player> [minutes]` | Stop a player's chat and team chat reaching anyone. The player is told they are muted. The mute follows their IP for the rest of the session, so reconnecting doesn't lift it |
| `unmute <player>` | Allow a player to chat again |
| `spec <player\|all>` / `unspec <player\|all>` | Move players to or from spectator |
| `map <name> [mode]` | Change map, optionally with a new mode |
| `mode <mode>` | Change mode on the current map. Modes are accepted by number or name, ignoring case and spaces (`instactf`, `insta ctf`, `12`), plus short forms such as `insta`, `effic`, `tac`, `coop` |
| `mastermode <open\|veto\|locked\|private>` (`mm`) | Set who may join and play |
| `pause` / `resume` (`unpause`) | Pause or resume the game |
| `admin <player>` / `master <player>` | Give a player admin or master |
| `unadmin <player>` (`revoke`) | Take admin or master away |
| `quit` (`exit`) | Tell players the server is shutting down, disconnect them cleanly and exit |
| `quitlater` / `cancelquit` | Shut down when the current game ends, after the scoreboard has been shown |
| `rugby [on\|off]` | Show or set [rugby mode](#rugby-mode) |
| `/<cubescript>` | Run any existing server CubeScript command, e.g. `/serverdesc "My server"` |

Details worth knowing:

- **Bans** made with `ban` are saved to `bans.cfg` (name set by `bansfile` in
  `server-init.cfg`), loaded at startup and survive restarts. Timed bans store an absolute
  expiry time, so they also expire correctly across restarts. Upstream's temporary kick bans
  are still cleared whenever the server empties; console bans are not.
- **Pause** from the console stays in effect when no admin is connected. Upstream unpauses
  automatically when the last admin leaves.
- **Mastermode** set from the console stays in effect when masters leave. Upstream resets to
  `open` when nobody holds master. A player with privileges changing the mastermode takes
  over again.
- **quitlater** shuts down immediately if nobody is connected or no timed game is running,
  and also shuts down if every player leaves before the game ends (an empty server's game
  clock doesn't run, so otherwise it would wait forever).
- Console input is UTF-8 and is converted to the game's character set; colour codes typed
  into the console are stripped.
- **Missing map warning**: whenever a map is loaded (from the rotation, a player vote or the
  console) and the server has no usable copy of its `.ogz` file, a `WARNING` line is logged.
  Without its own copy the server takes item, flag and base positions from the first player
  who sends them and can't spot players with modified maps. Coop edit mode never uses the
  server's copy, so it doesn't warn.

### Rugby mode

Rugby mode lets the flag carrier pass the flag to a teammate by shooting them. It works in
`ctf`, `insta ctf`, `efficiency ctf` and the three `hold` modes, and needs no client changes:
the server tells clients the flag was dropped and picked up, which every client already
understands, so they show the flag moving across and play the usual sounds.

- Turn it on with `rugby 1` in `server-init.cfg` (it is off by default), or with the console
  command `rugby on|off` while the server runs.
- Only direct hits pass: fist, shotgun, chaingun, rifle and pistol. Rocket and grenade
  splash don't.
- The pass does no damage, and the carrier never hurts a teammate while rugby is on. A
  teammate who isn't carrying the flag still causes friendly fire as normal.
- A flag can't be passed straight back to the player who passed it for `rugbycooldown`
  milliseconds (default 500), so a spray of shotgun pellets or chaingun fire can't bounce
  it back and forth.
- In hold mode the hold timer keeps running across a pass, so the team scores when the
  flag has been held for 20 seconds, however many times it was passed.
- Every pass is announced to players ("X passed the flag to Y") and written to the log.
  The console's `status` shows each player's flags and passes, and where each flag is.
- Players can't see from their client that rugby is on, so they are reminded by a server
  message when a flag game starts, when they connect, and with each time reminder below.
  `rugby off` while a flag game is running tells players it's off.
- Protect modes are left alone because their flags work differently.

### Game-time reminders

At a quarter, half and three-quarters of a timed game, players get a message such as
"Half time: 5:00 left, good 2 : evil 1". `timereminders 0` turns them off. Overtime doesn't
trigger them again.

### Configurable messages

The rugby and reminder messages are CubeScript settings in `server-init.cfg`, so they can
be reworded or translated, and set to `""` to turn one off. They can use colour codes
written `^f0` to `^f7` (`^f0` green, `^f1` blue, `^f2` yellow, `^f3` red, `^f4` grey, `^f5` magenta,
`^f6` orange, `^f7` white) and these tokens:

| Token | Replaced with |
|---|---|
| `{map}`, `{mode}` | Current map and game mode |
| `{timeleft}`, `{elapsed}` | Game time left or played, as m:ss |
| `{scores}` | Team scores, or who is leading in free-for-all modes |
| `{passer}`, `{receiver}` | The players in a rugby pass |

| Setting | Default |
|---|---|
| `rugbymsg` | `^f6Rugby mode is on:^f7 shoot a teammate to pass them the flag` |
| `rugbypassmsg` | `^f2{passer} passed the flag to {receiver}` |
| `quartertimemsg` | `^f2Quarter time:^f7 {timeleft} left, {scores}` |
| `halftimemsg` | `^f2Half time:^f7 {timeleft} left, {scores}` |
| `threequartertimemsg` | `^f2Three-quarter time:^f7 {timeleft} left, {scores}` |

### Running unattended (Unix)

- **Control FIFO** (`-f<path>`): a named pipe that accepts the same commands as the console,
  so a server in the background can still be administered:
  `echo "kick 3 spamming" > /run/sauerstuff/control`. Replies and an audit line for each
  command go to the log. The FIFO is created with owner-only permissions; an existing path
  owned by another user, or one that isn't a FIFO, is refused.
- **Signals**: `SIGTERM` and `SIGINT` shut down gracefully (players are told and
  disconnected cleanly); a third signal forces an immediate exit if shutdown is stuck.
  `SIGHUP` reopens the log file (for logrotate/newsyslog) and reloads `bans.cfg`.
  `SIGPIPE` is ignored, and reading the terminal from a background job disables the console
  instead of stopping the process.
- **Daemon mode** (`-D`): detaches from the terminal. Without `-g` or `-S` it logs to
  `server.log`.
- **Pidfile** (`-P<file>`), removed again on exit.
- **Syslog** (`-S` or `-S<ident>`): also log to syslog (facility `daemon`), with colour
  codes stripped.
- **Log timestamps**: every log line starts with `[YYYY-MM-DD HH:MM:SS]`; turn off with
  `logtimestamps 0` in `server-init.cfg` when a service manager adds its own.
- **Log files are appended to** instead of overwritten, so restarts keep the history.
- **Game events in the log** (`logevents`, default 2): each line starts with a word that is
  easy to search for, and names players as `name (client number)` without colour codes.

  | Prefix | Logged when | Level |
  |---|---|---|
  | `join:`, `leave:`, `rename:`, `team:` | a player joins (with IP and team), leaves, changes name or team | 1 |
  | `flag:` | a flag is stolen, picked up, dropped, returned, captured or reset; hold-mode scores | 1 |
  | `pass:` | a rugby pass | 1 |
  | `game:`, `game over:` | a game starts (mode, map, rugby), goes to overtime, or ends with the result and a final scoreboard | 1 |
  | `frag:` | a frag, teamkill or suicide, with the weapon | 2 |

  Chat was already logged by upstream (`name: text`, team chat as `name <team>: text`).
  `logevents 1` leaves out frags on a busy server; `logevents 0` turns events off.
- **Status line**: once a minute, while anyone is connected, the log shows the game as well
  as the bandwidth upstream already reported:
  `status: hallo, insta ctf, 1:46 left, good 1 : evil 0, 2 players + 1 spectator, mastermode open, rugby; 3 remote clients, 0.1 send, 0.1 rec (K/sec)`
- When logging to a file from an interactive terminal, output is also shown on the terminal
  so the console stays usable.
- **Console off** (`-C`): ignore standard input. If standard input ends (e.g. `/dev/null`
  under a service manager), the console switches itself off and the server carries on.

### Portability

- **Steady network clock**: the bundled ENet library used `gettimeofday()`, so the game
  clock jumped whenever the system clock was changed. That happens at boot on a Raspberry Pi,
  which has no battery-backed clock and corrects its time over the network after starting.
  It now uses `clock_gettime(CLOCK_MONOTONIC)` and falls back to `gettimeofday()` where that
  isn't available (`src/enet/unix.c`).
- **No SDL or OpenGL in the server**: `src/shared/standalone_check.h` makes a server build
  fail with an error if any SDL or OpenGL header is ever included. The server needs only the
  C/C++ runtime, zlib and the bundled ENet.
- **Makefile**:
  - `-lrt` on Linux (needed for `clock_gettime` on glibc older than 2.17).
  - `-lsocket -lnsl -lrt` on Solaris/illumos, `-lnetwork` on Haiku.
  - `c++` as the default compiler on the BSDs.
  - `STATIC=1` for a fully static binary.
  - An optional `config.mk` for local settings (see `config.mk.example`), so a
    different compiler, flags or library paths don't need Makefile edits.
  - ENet's feature probe runs through `sh`, so it works even if the executable bit is lost
    on checkout, and can be given extra libraries.
- **Windows**: Sauerstuff (`sauerstuff.exe`) is an ordinary console
  program instead of a hidden tray-icon app, so it uses the same console code as Unix.
  A Visual Studio 2022 project builds it (see [Windows](#windows)). Console lines that start
  with a UTF-8 byte order mark (as PowerShell pipes and Notepad files do) are handled.
- **Large-file support on old systems**: `_LARGEFILE_SOURCE` is defined next to
  `_FILE_OFFSET_BITS`, which old glibc and Solaris need before they declare `fseeko()` and
  `ftello()`.
- **`-v` / `--version`** prints the version, platform, CPU architecture, word size, byte
  order and compiler.
- **`-h` / `--help`** (also `-?` and `/?`) lists the command-line options. An unknown option
  now points to `-h`.
- **`.gitattributes`** keeps every text file in Unix (LF) line endings, Windows checkouts
  included (only the Visual Studio and batch files use CRLF), so a tree copied from a
  Windows machine builds as it is. GCC 2.95.2, as on the PlayStation 2, fails on CRLF
  sources: it doesn't see a backslash followed by CR LF as a line continuation.

### Packaging

- `make install-server` (or `make install`): build the server and strip it in `bin_unix/`.
- `make server-dist`: build `dist/out/sauerstuff-<os>-<arch>.tar.gz` with the stripped server,
  `server-init.cfg`, this README, example service files and the map files the server reads.
  Textures, models and sounds are left out because the server never uses them. All 331 maps
  come to about 486 MB, so you can pick some with `DIST_MAPS="complex douze ot"` or leave
  them all out with `DIST_MAPS=none`.
- Example service files in `dist/`:
  - `sauerstuff.service` (systemd)
  - `sauerstuff.init` (SysV init, for older distributions)
  - `sauerstuff.xml` (Solaris/illumos SMF)

## Building

The server needs a C++ compiler, GNU make and zlib. It does not need SDL, OpenGL or X11.
The `Makefile` is in the repository root and all commands below are run from there; the
result is `bin_unix/sauerstuff`. `make` on its own builds the server; `make master` builds
the master server (`bin_unix/sauer_master`) and `make all` builds both.

Object files are written next to the sources in `src`, so run `make clean` before building for a different CPU
architecture in the same tree.

### Linux

| Distribution | Install | Build |
|---|---|---|
| Debian, Ubuntu, Raspberry Pi OS | `sudo apt install build-essential zlib1g-dev` | `make server` |
| Fedora, RHEL, CentOS, Rocky | `sudo yum install gcc-c++ make zlib-devel` | `make server` |
| Alpine | `apk add build-base zlib-dev zlib-static` | `make server STATIC=1` |
| Arch | `sudo pacman -S base-devel zlib` | `make server` |

`make install-server` also strips the binary, which makes it much smaller.

**Raspberry Pi**: building on the Pi itself works as above and takes a few minutes. To build
on a faster machine instead, see the static builds below.

**Very old distributions**: the code is plain C++98 and builds with GCC 4.9, and also with
GCC 2.95 (see below). Build on the old machine itself, or use a static binary (below),
which runs on old and new kernels alike because it depends on no system libraries.

### Very old compilers (e.g. GCC 2.95)

The server is also tested to build with GCC 2.95, the compiler of around 2000–2002 (for example the
PlayStation 2 Linux Kit, Debian 3.0 or Solaris 8 with Sunfreeware's GCC). GCC 2.95 lacks a
few language features the engine relies on, so the headers have a `CUBE_OLDGCC` switch,
turned on automatically for GCC 2.x, that spells those parts differently. Newer compilers
see exactly the same code as before.

- The vector types and CubeScript's `ident` use plain members instead of anonymous structs
  inside unions (the same fields, laid out separately).
- `defformatstring` uses GCC's older `args...` form of variadic macros.
- A few templates GCC 2.95 can't parse or crashes on are written more simply.
- **Local auth keys are not available**: GCC 2.95 crashes compiling the elliptic-curve
  code, so it is left out, and `adduser` lines in `server-init.cfg` log a warning and are
  ignored. Players can still authenticate through the master server (`/auth`), because the
  master server does that cryptography, and admin passwords still work.

Building is the same: `make server`. On a machine with little memory, such as the 32 MB
PlayStation 2, compiling `fpsgame/server.cpp` at `-O3` will swap heavily: put
`CXXFLAGS= -O1 -fomit-frame-pointer` in `config.mk`, or cross-compile with the kit's
toolchain on a PC. On a Linux 2.2 kernel the network clock uses `gettimeofday()`, because
`CLOCK_MONOTONIC` doesn't exist there; the code detects this at run time.

### Static Linux binaries for any CPU (using Docker)

A static binary built against musl is a single file that runs on almost any Linux of the
same CPU type, old or new, with nothing to install. Docker can build one for other CPUs
through emulation. From the repository root:

```sh
# --platform: linux/amd64, linux/386, linux/arm64 (Pi 3/4/5 64-bit),
#             linux/arm/v7 (Pi 2/3/4 32-bit), linux/arm/v6 (Pi Zero/1)
docker run --rm --platform linux/arm64 -v "$PWD:/work" -w /work alpine:3.20 \
    sh -c "apk add --no-cache build-base zlib-dev zlib-static && make clean && make server STATIC=1"
```

The binary is written to `bin_unix/sauerstuff`.

### BSD

zlib is part of the base system. Install GNU make and build with `gmake`:

| System | Install | Build |
|---|---|---|
| FreeBSD | `pkg install gmake` | `gmake server` |
| OpenBSD | `pkg_add gmake` | `gmake server` |
| NetBSD | `pkgin install gmake` | `gmake server` |

### Solaris / OpenSolaris / Illumos

Install GCC and GNU make from the system package repository (Solaris 11, OmniOS,
OpenIndiana) or OpenCSW (Solaris 10), then run `gmake server`. The extra network libraries
are added automatically. If zlib or the compiler live somewhere unusual (e.g. `/opt/csw`),
set `CXX`, `CC` and `LDFLAGS` in `config.mk`.

### macOS

Install the Xcode command line tools (`xcode-select --install`), then `make server`.

### Windows

Windows is supported but is not a primary target for Sauerstuff. zlib for Windows
(`zlib1.dll` and its import library `zdll.lib`) is kept in `src/lib` (32-bit) and
`src/lib64` (64-bit), so nothing else needs downloading.

- **Visual Studio 2022**: open `sauerstuff.sln` in the repository root, pick a configuration
  (Debug/Release, x64/x86) and build. 64-bit builds go to `Build\Release\` and
  `Build\Debug\`, 32-bit builds to `Build\x86\Release\` and `Build\x86\Debug\`, with
  `zlib1.dll` copied alongside. Release
  builds link the C runtime statically, so the exe needs only `zlib1.dll`. Pressing F5 runs
  the server from the repository root with `-m` (no master server registration). From a
  Developer Command Prompt:

  ```bat
  msbuild sauerstuff.sln /p:Configuration=Release /p:Platform=x64
  ```

  The project uses the v143 toolset; newer Visual Studio versions offer to retarget it.
- **MinGW-w64 / MSYS2**: from a "MINGW64" shell, `make server` builds
  `bin64/sauerstuff.exe` and copies `zlib1.dll` next to it.
- **Cross-compiling from Linux**: with `g++-mingw-w64-x86-64` installed,
  `make PLATFORM=MINGW64_CROSS server`.

### Other systems and compilers

Copy `config.mk.example` to `config.mk` and set the compiler, flags and libraries
there. The defaults assume GCC or clang. Keep `-fsigned-char` (or your compiler's
equivalent): the game code assumes `char` is signed, which isn't the default on ARM or
PowerPC.

### What has been tested

| Platform | How | Result |
|---|---|---|
| Linux x86_64, glibc (Debian 12, GCC 12) | native, full console test with protocol test clients | builds without warnings, all commands working |
| Linux x86_64, `-std=gnu++98` | native | builds and runs |
| Raspbian 11, aarch64, gcc 10.2.1 | native | builds and runs |
| Linux 2.2, gcc 2.95, MIPS Little Endian (PS2 Linux Kit) | native | builds and runs |
| Solaris 8, UltraSPARC IIi, gcc 3.4.2 | native | builds and runs |
| Linux x86_64, GCC 4.9 (Debian 8 era) | native | builds and runs |
| Linux i386, GCC 2.95.4, glibc 2.2.5, GNU make 3.79 (Debian 3.0 "Woody", 2002) | static binary run against protocol test clients: rugby, CubeScript, console, CTF and hold | builds (3 harmless upstream warnings) and passes the same tests as GCC 12 |
| Linux x86_64, musl static (Alpine) | native | single 1.8 MB static binary, runs |
| Linux aarch64, musl static | QEMU emulation, x86 client connecting | builds and runs, clients can join and chat |
| Windows x86_64, MinGW cross-compile | run on Windows 11 with commands from a file | builds and runs |
| Windows x64 and x86, Visual Studio 2022 (v143), Debug and Release | run on Windows 11 with commands piped in | builds without warnings, console commands working |


## Testing

`tests/` has automated tests that start a real server and play against it with scripted
clients, so a change can be checked before it goes onto a server people play on:

```sh
make test                        # build the server, then run every test
sh tests/run.sh rugby            # only the tests whose names contain "rugby"
SERVERBIN=path/to/sauerstuff sh tests/run.sh   # test a binary built elsewhere
```

| Test | What it checks |
|---|---|
| `source` | sources, scripts and configs have LF line endings (GCC 2.95.2 can't build CRLF sources) |
| `cli` | `-v`, `-h`, unknown options, that the repository's `server-init.cfg` loads without errors, `quit` |
| `console` | admin console commands: help, status, CubeScript, map changes and the missing-map warning, rugby on/off, say, bans, kick |
| `rugby_ctf` | passing in insta ctf, no damage on a pass, the cooldown, enemies still taking damage, capturing after passes, the rugby reminders, teamkills with rugby off |
| `rugby_hold` | in insta hold, the hold timer carries over a pass |
| `events` | the event log (joins, renames, team changes, flags, passes, frags, suicides, leaving), then a whole game at 10x speed: time reminders, colours, the result and the final scoreboard |

The tests need a Unix-like system, because they type console commands into the server's
control FIFO; on Windows, run them in Docker or WSL. They also need a C and a C++ compiler
and the maps `hallo` and `urban_c` in `packages/base` (tests skip themselves without them).
A full run takes about two minutes, most of it the game played at 10x speed. With
Docker, from the repository root:

```sh
docker run --rm -v "$PWD:/work" -w /work debian:bookworm \
    sh -c "apt-get update -qq && apt-get install -y -qq build-essential zlib1g-dev > /dev/null && make clean && make test"
```

How it fits together:

- `tests/client/testclient.c` is a small scripted game client. It connects, then follows
  commands that the test appends to a file (`team good`, `spawn`, `take 1`,
  `shoot 2 1`, ...) and prints what it sees (server messages, flag events, damage). Its
  protocol numbers are generated at build time from `src/fpsgame/game.h` by
  `tests/client/genids.cpp`, so it always matches the server.
- `tests/lib.sh` has the helpers: start a server, type at its console (`ctl`), drive a
  client (`cmd`), and check results (`expect` waits for a line in the server log or a
  client's output, `expect_not` makes sure one doesn't appear).
- `tests/t_*.sh` are the tests. Each runs its own server in `tests/build/work/<test>/`,
  which keeps the server log, the console FIFO and every client's output for looking into
  a failure. To add a test, copy one of these and run it with `sh tests/run.sh <name>`.

## Running the server

```sh
./sauerstuff [options]
```

Run it from the directory containing `server-init.cfg` (and `packages/` if you have maps).
Server settings live in `server-init.cfg`.

### Options

| Option | Meaning |
|---|---|
| `-h`, `--help` | **(new)** List the options, then exit |
| `-v`, `--version` | Print version and build information, then exit |
| `-j<port>` | Port (default 28785) |
| `-i<ip>` | Address to listen on |
| `-c<n>` | Maximum number of clients |
| `-u<rate>` | Upload rate limit |
| `-m<host>` | Master server; `-m` on its own stops the server registering with any master server |
| `-n<desc>` | Server description |
| `-y<pass>` | Password needed to connect |
| `-p<pass>` | Admin password |
| `-o<n>` | `publicserver` setting |
| `-q<dir>` | Home directory for writing files |
| `-k<dir>` | Extra package directory |
| `-g<file>` | Log to a file (appended to) |
| `-D` | **(new)** Run as a daemon in the background (Unix) |
| `-P<file>` | **(new)** Write a pidfile |
| `-f<path>` | **(new)** Accept console commands on a control FIFO (Unix) |
| `-S[ident]` | **(new)** Also log to syslog (Unix) |
| `-C` | **(new)** Disable the console on standard input |

### Examples

Interactive, in a terminal:

```sh
./sauerstuff
# admin console ready, type "help" for a list of commands
```

As a background daemon, administered through a FIFO:

```sh
./sauerstuff -D -P/tmp/sauerstuff.pid -f/tmp/sauerstuff.ctl -g/var/log/sauerstuff.log
echo "status" > /tmp/sauerstuff.ctl
tail /var/log/sauerstuff.log
kill -HUP  `cat /tmp/sauerstuff.pid`    # reopen the log, reload bans
kill -TERM `cat /tmp/sauerstuff.pid`    # graceful shutdown
```

As a system service: see the comments at the top of `dist/sauerstuff.service` (systemd),
`dist/sauerstuff.init` (SysV init) or `dist/sauerstuff.xml` (Solaris SMF).

Game data (`data`, `packages`) and prebuilt binaries are not included in this repository.
Get them from the official Sauerbraten release at <http://sauerbraten.org>. The server
itself only needs `server-init.cfg` and, optionally, the map files (`packages/**/*.ogz`).

## Command and settings reference

Sauerstuff is controlled in three ways, which all share one set of commands and settings:

- **`server-init.cfg`** is a CubeScript file, read once at startup. Every line is a command,
  or a setting followed by its value: `serverdesc "My server"`, `rugby 1`.
- **The admin console** (the terminal, or the control FIFO) takes the
  [console commands](#admin-console) such as `kick` and `map`. A line starting with `/` is
  run as CubeScript instead, so any setting can be read or changed while the server runs:
  `/maxclients 16`, `/echo $serverdesc`.
- **Command-line options** set some of the same settings at startup; see
  [Options](#options). For example `-n` sets `serverdesc` and `-c` sets `maxclients`.

In CubeScript strings, `^f0` to `^f7` are colour codes (see
[Configurable messages](#configurable-messages)), `^n` is a new line and `^t` a tab.
`//` starts a comment.

### Sauerstuff settings and commands

These are new in Sauerstuff. **Console** marks console commands rather than CubeScript;
everything else can go in `server-init.cfg` or be used with `/` at the console.

| Name | Default | What it does |
|---|---|---|
| `rugby 0\|1` | `0` | [Rugby mode](#rugby-mode) in ctf and hold modes. **Console:** `rugby on\|off` |
| `rugbycooldown <ms>` | `500` | How long before a flag can be passed straight back to the player who passed it |
| `rugbymsg "<text>"` | see [defaults](#configurable-messages) | Reminder that rugby mode is on |
| `rugbypassmsg "<text>"` | see [defaults](#configurable-messages) | Announcement of each pass |
| `timereminders 0\|1` | `1` | Quarter, half and three-quarter time messages |
| `quartertimemsg`, `halftimemsg`, `threequartertimemsg` | see [defaults](#configurable-messages) | The time reminder messages |
| `logevents 0\|1\|2` | `2` | [Game events in the log](#running-unattended-unix): 1 without frags, 2 with frags |
| `logtimestamps 0\|1` | `1` | Date and time at the start of every log line |
| `bansfile "<file>"` | `bans.cfg` | Where the console's `ban` command saves bans |
| `banip "<ip[/bits]>" "<expiry>" "<reason>"` | | One console ban. Written to `bans.cfg` by the console; expiry is a Unix time, `0` for permanent |
| `status`, `say`, `kick`, `ban`, `mute`, `map`, … | | **Console:** see [Admin console](#admin-console) |

### Upstream server settings and commands

Standard Sauerbraten server settings, unchanged in Sauerstuff. `server-init.cfg` has
comments and examples for most of them.

**Identity and access**

| Name | Default | What it does |
|---|---|---|
| `serverdesc "<text>"` | | Name shown in the server browser (`-n`) |
| `servermotd "<text>"` | | Message of the day, sent to each player who joins |
| `serverpass "<pass>"` | | Password needed to connect (`-y`) |
| `adminpass "<pass>"` | | Admin password; players claim admin with `/setmaster <pass>` (`-p`) |
| `publicserver 0\|1\|2` | `0` | 0: anyone may claim master, any mastermode. 1: master needs auth or a password, mastermode open or veto only. 2: anyone may claim master, mastermode open, veto or locked (`-o`) |
| `serverauth "<domain>"` | | Name of this server's own auth domain, for keys added with `adduser` |
| `adduser <name> <domain> <pubkey> [a\|m\|n]` | | Add a player auth key for this server's domain: a = admin, m = master (default), n = none. Not available in GCC 2.95 builds |
| `clearusers` | | Remove all `adduser` keys |
| `ipban "<ip[/bits]>"` | | Ban an address or range from the config file (the console's `ban` is usually easier) |
| `clearipbans` | | Remove all `ipban` bans |

**Network and master server**

| Name | Default | What it does |
|---|---|---|
| `serverip "<ip>"` | all addresses | Address to listen on (`-i`) |
| `serverport <port>` | `28785` | Port to listen on; the next port is used for server-browser queries (`-j`) |
| `maxclients <n>` | `8` | Maximum players, up to 128 (`-c`) |
| `maxdupclients <n>` | `0` | Maximum connections from one IP address; 0 means no limit |
| `serveruprate <bytes/s>` | `0` | Upload limit; 0 means unlimited (`-u`) |
| `updatemaster 0\|1` | `1` | Register with the master server so the server appears in the public list |
| `mastername "<host>"` | `master.sauerbraten.org` | Master server to register with (`-m`) |
| `masterport <port>` | `28787` | Master server port |
| `extinfoip 0\|1` | `0` | Include players' (partial) IP addresses in server-browser detail queries |

**Maps and games**

| Name | Default | What it does |
|---|---|---|
| `maprotationreset` | | Clear the map rotation, before defining a new one |
| `maprotation "<modes>" "<maps>" […]` | | Add maps for the given modes, e.g. `maprotation "?ctf ?protect" $ctfmaps`; `server-init.cfg` has the full rotation |
| `lockmaprotation 0\|1\|2` | `0` | 1: only masters may pick maps outside the rotation. 2: only admins may |
| `overtime 0\|1` | `0` | A tied timed game gets 2 more minutes |
| `modifiedmapspectator 0\|1\|2` | `1` | Make players with modified maps spectate: 1 when the server has its own copy of the map, 2 also by majority vote without one |
| `persistteams 0\|1` | `0` | Keep players' teams across map changes instead of rebalancing |
| `ctftkpenalty 0\|1` | `1` | A player who teamkills the flag carrier can't pick that flag up |
| `regenbluearmour 0\|1` | `1` | Players in regen capture spawn with 25 blue armour |
| `teamkillkickreset` | | Clear the teamkill rules, before defining new ones |
| `teamkillkick "<modes>" <limit> [<minutes>]` | | Kick players who teamkill `<limit>` times in these modes, and ban them for `<minutes>` (30 if omitted, none if negative) |
| `restrictpausegame 0\|1` | `1` | 1: only admins may pause. 0: masters too |
| `restrictgamespeed 0\|1` | `1` | 1: only admins may change the game speed. 0: masters too |
| `serverbotlimit <n>` | `8` | Most bots a master may add (up to 32; admins aren't limited) |
| `serverbotbalance 0\|1` | `1` | Bots balance the teams |

**Demos**

| Name | Default | What it does |
|---|---|---|
| `autorecorddemo 0\|1` | `0` | Record every game |
| `maxdemos <n>` | `5` | Recorded demos kept on the server |
| `maxdemosize <MB>` | `16` | Largest demo in megabytes; recording stops there |
| `restrictdemos 0\|1` | `1` | 1: only admins may record, download or clear demos. 0: masters too |
| `demodir "<dir>"` | `demo` | Directory demos are played back from |
| `seekdemo [-]<m>[:<ss>]` | | During demo playback, jump to a time |

### CubeScript language

These built-in commands work in `server-init.cfg` and at the console after `/`. Most are
only useful for writing config logic, such as the map lists `server-init.cfg` builds.

| Group | Commands |
|---|---|
| Variables and aliases | `alias`, `set`, `getalias`, `local`, `push`, `resetvar`, `printvar`, `getvarmin`, `getvarmax`, `getfvarmin`, `getfvarmax`, `changedvars`, `numargs`, `nodebug`, `dbgalias` |
| Running and control flow | `exec`, `do`, `if`, `?`, `cond`, `case`, `casef`, `cases`, `pushif`, `loop`, `loopwhile`, `while`, `loopconcat`, `loopconcatword`, `result` |
| Output | `echo`, `error` (both write to the server log) |
| Strings | `format`, `concat`, `concatword`, `escape`, `unescape`, `strcmp`, `=s`, `!=s`, `<s`, `>s`, `<=s`, `>=s`, `strstr`, `strlen`, `strcode`, `codestr`, `struni`, `unistr`, `strlower`, `strupper`, `strreplace`, `strsplice`, `substr`, `stripcolors`, `rndstr` |
| Lists | `listlen`, `at`, `sublist`, `listfind`, `indexof`, `listdel`, `listsplice`, `listfilter`, `looplist`, `loopsublist`, `looplistconcat`, `looplistconcatword`, `prettylist`, `sortlist`, `naturalsort`, `append`, `appendword`, `chopstr` |
| Files | `loopfiles`, `findfile` |
| Integer maths | `+`, `-`, `*`, `div`, `mod`, `min`, `max`, `abs`, `rnd` |
| Float maths | `+f`, `-f`, `*f`, `divf`, `modf`, `minf`, `maxf`, `absf`, `floor`, `ceil`, `round`, `sqrt`, `pow`, `exp`, `loge`, `log2`, `log10`, `sin`, `cos`, `tan`, `asin`, `acos`, `atan`, `atan2` |
| Comparison and logic | `=`, `!=`, `<`, `>`, `<=`, `>=` (and `=f`, `!=f`, … for floats), `!`, `&&`, `\|\|` |
| Bitwise | `&`, `\|`, `^`, `~`, `&~`, `\|~`, `^~`, `<<`, `>>` |

The client's commands (key binds, graphics settings, `writecfg`, `sleep` and so on) aren't
part of the server.

## License

The source code in the `src` directory (and the `.cfg` files under the `data` directory)
is licensed under the zlib license, reproduced below. The included ENet networking library
(`src/enet`) is covered by its own MIT-style license; see `src/enet/LICENSE`.

Game media (maps, textures, sounds, models, etc.) is **not** covered by this license and
may have individual copyrights and distribution restrictions.

```
Sauerbraten game engine source code, any release.

Copyright (C) 2001-2020 Wouter van Oortmerssen, Lee Salzman, Mike Dysart, Robert Pointon, and Quinton Reeves

This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
```

## Credits

Original Sauerbraten authors:

- Wouter "Aardappel" van Oortmerssen
- Lee "eihrul" Salzman
- Mike "Gilt" Dysart
- Robert "baby-rabbit" Pointon
- Quinton "Quin" Reeves

Sauerstuff: 

- Nic Chester
