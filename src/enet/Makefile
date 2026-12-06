CFLAGS=-O3 -fomit-frame-pointer
# Modified: run the probe through sh (the executable bit can be lost on checkout)
# and pass extra libraries (e.g. -lsocket -lnsl on Solaris) to the link probes.
override CFLAGS:= $(CFLAGS) -Iinclude $(shell CHECK_LIBS='$(CHECK_LIBS)' sh ./check_cflags.sh $(CC) $(CFLAGS))

OBJS= \
	callbacks.o \
	compress.o \
	host.o \
	list.o \
	packet.o \
	peer.o \
	protocol.o \
	unix.o \
	win32.o

libenet.a: $(OBJS)
	$(AR) rcs $@ $(OBJS)

default: libenet.a

clean:
	-$(RM) libenet.a $(OBJS)
	 
