# Makefile for Sauerstuff, the portable Sauerbraten dedicated server, and the master server. (modified) The client, its
# precompiled headers and the cube2font tool were removed from this tree.
# Run from the repository root; sources are in src/, object files are written next to them,
# and the binaries are written to bin_unix/ (bin/ or bin64/ for MinGW builds).
CXXFLAGS= -O3 -fomit-frame-pointer -ffast-math
# (modified) language flags kept separate so config.mk can replace them for non-GCC compilers
LANGFLAGS= -Wall -fsigned-char -fno-exceptions -fno-rtti

# (modified) optional local build settings, see config.mk.example
-include config.mk

override CXXFLAGS+= $(LANGFLAGS)

PLATFORM?= $(shell uname -s | tr '[:lower:]' '[:upper:]')

# (modified) GNU make defaults to g++/cc; the BSDs ship clang as c++/cc
ifneq (,$(findstring BSD,$(PLATFORM)))
ifeq ($(origin CXX),default)
 CXX= c++
endif
endif

INCLUDES= -Isrc/shared -Isrc/engine -Isrc/fpsgame -Isrc/enet/include

STRIP=
ifeq (,$(findstring -g,$(CXXFLAGS)))
ifeq (,$(findstring -pg,$(CXXFLAGS)))
 STRIP=strip
endif
endif

ifneq (,$(findstring MINGW,$(PLATFORM)))
# (modified) ENet is built from src/enet with the same toolchain (no prebuilt enet.lib)
WINDRES= windres
ifneq (,$(findstring 64,$(PLATFORM)))
ifneq (,$(findstring CROSS,$(PLATFORM)))
 CXX=x86_64-w64-mingw32-g++
 CC=x86_64-w64-mingw32-gcc
 AR=x86_64-w64-mingw32-ar
 WINDRES=x86_64-w64-mingw32-windres
ifneq (,$(STRIP))
 STRIP=x86_64-w64-mingw32-strip
endif
endif
WINLIB=lib64
WINBIN=bin64
override CXX+= -m64
override CC+= -m64
override WINDRES+= -F pe-x86-64
else
ifneq (,$(findstring CROSS,$(PLATFORM)))
 CXX=i686-w64-mingw32-g++
 CC=i686-w64-mingw32-gcc
 AR=i686-w64-mingw32-ar
 WINDRES=i686-w64-mingw32-windres
ifneq (,$(STRIP))
 STRIP=i686-w64-mingw32-strip
endif
endif
WINLIB=lib
WINBIN=bin
override CXX+= -m32
override CC+= -m32
override WINDRES+= -F pe-i386
endif
STD_LIBS= -static-libgcc -static-libstdc++
else
ifneq (,$(findstring DARWIN,$(PLATFORM)))
ifneq (,$(findstring CROSS,$(PLATFORM)))
 TOOLCHAINTARGET= $(shell osxcross-conf | grep -m1 "TARGET=" | cut -b24-)
 TOOLCHAIN= x86_64-apple-$(TOOLCHAINTARGET)-
 AR= $(TOOLCHAIN)ar
 CXX= $(TOOLCHAIN)clang++
 CC= $(TOOLCHAIN)clang
ifneq (,$(STRIP))
 STRIP= $(TOOLCHAIN)strip
endif
endif
OSXMIN= 10.9
override CC+= -arch x86_64 -mmacosx-version-min=$(OSXMIN)
override CXX+= -arch x86_64 -mmacosx-version-min=$(OSXMIN)
endif
endif

ifneq (,$(findstring MINGW,$(PLATFORM)))
# (modified) zlib1.dll and its import library live in src/lib and src/lib64
SERVER_INCLUDES= -DSTANDALONE $(INCLUDES) -Isrc/include
SERVER_LIBS= $(STD_LIBS) -Lsrc/$(WINLIB) -Lsrc/enet -lzlib1 -lenet -lws2_32 -lwinmm
MASTER_LIBS= $(SERVER_LIBS)
else
SERVER_INCLUDES= -DSTANDALONE $(INCLUDES)
SERVER_LIBS= -Lsrc/enet -lenet -lz
MASTER_LIBS= $(SERVER_LIBS)
endif
# (modified) extra system libraries the server needs on some platforms
# -lrt: clock_gettime() lives in librt on glibc < 2.17 and Solaris 10
ifeq ($(PLATFORM),LINUX)
SERVER_LIBS+= -lrt
endif
ifeq ($(PLATFORM),SUNOS)
NET_LIBS= -lsocket -lnsl
SERVER_LIBS+= $(NET_LIBS) -lrt
endif
ifeq ($(PLATFORM),HAIKU)
NET_LIBS= -lnetwork
SERVER_LIBS+= $(NET_LIBS)
endif
SERVER_LIBS+= $(EXTRA_SERVER_LIBS)
# (modified) STATIC=1 links a fully static server (best with musl, e.g. on Alpine)
ifeq ($(STATIC),1)
SERVER_LDFLAGS+= -static
endif

SERVER_OBJS= \
	src/shared/crypto-standalone.o \
	src/shared/stream-standalone.o \
	src/shared/tools-standalone.o \
	src/engine/command-standalone.o \
	src/engine/server-standalone.o \
	src/engine/serverctl-standalone.o \
	src/engine/worldio-standalone.o \
	src/fpsgame/entities-standalone.o \
	src/fpsgame/server-standalone.o

MASTER_OBJS= \
	src/shared/crypto-standalone.o \
	src/shared/stream-standalone.o \
	src/shared/tools-standalone.o \
	src/engine/command-standalone.o \
	src/engine/master-standalone.o

SERVER_MASTER_OBJS= $(SERVER_OBJS) $(filter-out $(SERVER_OBJS),$(MASTER_OBJS))

# (modified) where the Unix binaries go
UNIXBIN= bin_unix

default: server

all: server master

# (modified) build the server and run the tests in tests/ (needs a Unix-like system, see tests/run.sh)
test: server
	sh tests/run.sh

clean:
	-$(RM) $(SERVER_MASTER_OBJS) $(UNIXBIN)/sauerstuff $(UNIXBIN)/sauer_master src/vcpp/mingw.res
	-$(RM) -r tests/build
	-$(MAKE) -C src/enet clean # (modified) a library left from another CPU architecture would be linked otherwise

%-standalone.o: %.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

$(SERVER_MASTER_OBJS): CXXFLAGS += $(SERVER_INCLUDES)

ifneq (,$(findstring MINGW,$(PLATFORM)))
server: libenet $(SERVER_OBJS)
	mkdir -p $(WINBIN)
	$(WINDRES) -I src/vcpp -i src/vcpp/mingw.rc -J rc -o src/vcpp/mingw.res -O coff
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(SERVER_LDFLAGS) -o $(WINBIN)/sauerstuff.exe src/vcpp/mingw.res $(SERVER_OBJS) $(SERVER_LIBS)
	cp src/$(WINLIB)/zlib1.dll $(WINBIN)/

master: libenet $(MASTER_OBJS)
	mkdir -p $(WINBIN)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $(WINBIN)/sauer_master.exe $(MASTER_OBJS) $(MASTER_LIBS)
	cp src/$(WINLIB)/zlib1.dll $(WINBIN)/

install: server
else
server:	libenet $(SERVER_OBJS)
	mkdir -p $(UNIXBIN)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $(SERVER_LDFLAGS) -o $(UNIXBIN)/sauerstuff $(SERVER_OBJS) $(SERVER_LIBS)

master: libenet $(MASTER_OBJS)
	mkdir -p $(UNIXBIN)
	$(CXX) $(CXXFLAGS) $(LDFLAGS) -o $(UNIXBIN)/sauer_master $(MASTER_OBJS) $(MASTER_LIBS)

# (modified) server-only targets: these never need SDL or OpenGL installed
# "make install-server" builds the server and strips it in place
install: install-server

install-server: server
ifneq (,$(STRIP))
	$(STRIP) $(UNIXBIN)/sauerstuff
endif

server-dist: server
	sh dist/make-server-dist.sh $(UNIXBIN)/sauerstuff
endif

src/enet/libenet.a:
	$(MAKE) -C src/enet CC='$(CC)' AR='$(AR)' CHECK_LIBS='$(NET_LIBS)'
libenet: src/enet/libenet.a

.PHONY: default all test clean server master install install-server server-dist libenet depend

depend:
	makedepend -a -o-standalone.o -Y -DSTANDALONE -Isrc/shared -Isrc/engine -Isrc/fpsgame $(SERVER_MASTER_OBJS:-standalone.o=.cpp)

# DO NOT DELETE

src/shared/crypto-standalone.o: src/shared/crypto.cpp src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h
src/shared/stream-standalone.o: src/shared/stream.cpp src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h
src/shared/tools-standalone.o: src/shared/tools.cpp src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h
src/engine/command-standalone.o: src/engine/command.cpp src/engine/engine.h src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h src/engine/world.h
src/engine/server-standalone.o: src/engine/server.cpp src/engine/engine.h src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h src/engine/world.h
src/engine/serverctl-standalone.o: src/engine/serverctl.cpp src/engine/engine.h src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h src/engine/world.h
src/engine/worldio-standalone.o: src/engine/worldio.cpp src/engine/engine.h src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h src/engine/world.h
src/fpsgame/entities-standalone.o: src/fpsgame/entities.cpp src/fpsgame/game.h src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h src/fpsgame/ai.h
src/fpsgame/server-standalone.o: src/fpsgame/server.cpp src/fpsgame/game.h src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h src/fpsgame/ai.h src/fpsgame/capture.h src/fpsgame/ctf.h src/fpsgame/collect.h src/fpsgame/extinfo.h src/fpsgame/aiman.h src/fpsgame/servercmd.h src/fpsgame/reminders.h src/fpsgame/rugby.h src/fpsgame/gamelog.h
src/engine/master-standalone.o: src/engine/master.cpp src/shared/cube.h src/shared/tools.h src/shared/geom.h src/shared/ents.h src/shared/command.h src/shared/iengine.h src/shared/igame.h src/shared/standalone_check.h
