/* testclient.c: a scripted Sauerbraten client for testing Sauerstuff.

   usage: testclient <server> <port> <name> <cmdfile> [seconds]

   Connects to the server, then runs the commands appended to <cmdfile>, one per line
   (the file is polled, so a test script can keep adding lines while it runs):

     team <name>            switch team
     name <name>            change name
     spawn                  acknowledge the last spawn (sends N_SPAWN with our lifesequence)
     tryspawn               ask to respawn after dying
     pos <x> <y> <z>        send our position (map units)
     take <flag> [version]  try to take a flag; the version defaults to the last one seen
     shoot <cn> <ls> [gun]  fire one direct hit at player <cn>, whose lifesequence is <ls>
                            (default gun: rifle)
     suicide                kill ourselves
     say <text>             chat
     speed <n>              set the game speed in percent (needs admin or master)
     quit                   disconnect and exit

   It prints what it sees, one event per line, prefixed with [name]:

     [A] cn 0                          our client number
     [A] spawnstate ls 1               we (re)spawned with this lifesequence
     [A] servmsg: <text>               a server message; colour codes print as \f
     [A] event TAKEFLAG cn 0 flag 1 version 1
     [A] event DAMAGE target 2 actor 0 damage 100 health 0
     [A] disconnected, reason 3
     [A] finished

   Only the first message of each packet is decoded. The server sends everything the
   tests look at as a packet of its own, so that is enough here and keeps the client
   independent of the other message formats.

   The protocol numbers come from ids.h, which the test runner generates from
   src/fpsgame/game.h so they always match the server being tested. Written in plain
   C89 so old compilers can build it too. */
#include <enet/enet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ids.h"

#define MAXFLAGS 32

static const char *name;
static int mycn = -1, myls = 1;
static int flagversion[MAXFLAGS];

static void putint(unsigned char **p, int n)
{
    if(n < 128 && n > -127) *(*p)++ = (unsigned char)n;
    else if(n < 0x8000 && n >= -0x8000) { *(*p)++ = 0x80; *(*p)++ = n & 0xFF; *(*p)++ = (n >> 8) & 0xFF; }
    else { *(*p)++ = 0x81; *(*p)++ = n & 0xFF; *(*p)++ = (n >> 8) & 0xFF; *(*p)++ = (n >> 16) & 0xFF; *(*p)++ = (n >> 24) & 0xFF; }
}

static void putstr(unsigned char **p, const char *s)
{
    while(*s) putint(p, (unsigned char)*s++);
    putint(p, 0);
}

static int getint(const unsigned char **p, const unsigned char *end)
{
    signed char c;
    int n;
    if(*p >= end) return 0;
    c = (signed char)*(*p)++;
    if(c == -128) { if(*p + 2 > end) return 0; n = (short)((*p)[0] | ((*p)[1] << 8)); *p += 2; return n; }
    if(c == -127) { if(*p + 4 > end) return 0; n = (*p)[0] | ((*p)[1] << 8) | ((*p)[2] << 16) | ((*p)[3] << 24); *p += 4; return n; }
    return c;
}

/* reads a string; colour codes (\f, character 12) are printed as the two characters \f */
static void getstr(const unsigned char **p, const unsigned char *end, char *buf, int len)
{
    int n = 0;
    for(;;)
    {
        int c = getint(p, end);
        if(!c || *p > end) break;
        if(c == 12) { if(n < len - 2) { buf[n++] = '\\'; buf[n++] = 'f'; } }
        else if(n < len - 1 && c >= 32) buf[n++] = (char)c;
    }
    buf[n] = 0;
}

static void sendbuf(ENetPeer *peer, int chan, unsigned char *buf, unsigned char *end)
{
    enet_peer_send(peer, chan, enet_packet_create(buf, end - buf, ENET_PACKET_FLAG_RELIABLE));
}

static void setversion(int flag, int version)
{
    if(flag >= 0 && flag < MAXFLAGS) flagversion[flag] = version;
}

static void handle(const unsigned char *p, const unsigned char *end, ENetPeer *peer, int *joined)
{
    char msg[1024];
    int type = getint(&p, end);
    switch(type)
    {
        case N_SERVINFO:
            if(*joined) break;
            mycn = getint(&p, end);
            printf("[%s] cn %d\n", name, mycn);
            {
                unsigned char buf[256], *q = buf;
                putint(&q, N_CONNECT); putstr(&q, name); putint(&q, 0); putstr(&q, ""); putstr(&q, ""); putstr(&q, "");
                sendbuf(peer, 1, buf, q);
            }
            *joined = 1;
            break;
        case N_MAPCHANGE:
            memset(flagversion, 0, sizeof(flagversion));
            getstr(&p, end, msg, sizeof(msg));
            printf("[%s] mapchange %s mode %d\n", name, msg, getint(&p, end));
            break;
        case N_SERVMSG:
            getstr(&p, end, msg, sizeof(msg));
            printf("[%s] servmsg: %s\n", name, msg);
            break;
        case N_SPAWNSTATE:
        {
            int cn = getint(&p, end), ls = getint(&p, end);
            if(cn == mycn) { myls = ls; printf("[%s] spawnstate ls %d\n", name, ls); }
            break;
        }
        case N_TAKEFLAG:
        {
            int cn = getint(&p, end), f = getint(&p, end), v = getint(&p, end);
            setversion(f, v);
            printf("[%s] event TAKEFLAG cn %d flag %d version %d\n", name, cn, f, v);
            break;
        }
        case N_DROPFLAG:
        {
            int cn = getint(&p, end), f = getint(&p, end), v = getint(&p, end);
            setversion(f, v);
            printf("[%s] event DROPFLAG cn %d flag %d version %d\n", name, cn, f, v);
            break;
        }
        case N_RETURNFLAG:
        {
            int cn = getint(&p, end), f = getint(&p, end), v = getint(&p, end);
            setversion(f, v);
            printf("[%s] event RETURNFLAG cn %d flag %d version %d\n", name, cn, f, v);
            break;
        }
        case N_RESETFLAG:
        {
            int f = getint(&p, end), v = getint(&p, end);
            setversion(f, v);
            printf("[%s] event RESETFLAG flag %d version %d\n", name, f, v);
            break;
        }
        case N_SCOREFLAG:
        {
            int cn = getint(&p, end), relay = getint(&p, end), relayv = getint(&p, end);
            int goal = getint(&p, end), goalv = getint(&p, end);
            if(relay >= 0) setversion(relay, relayv);
            setversion(goal, goalv);
            printf("[%s] event SCOREFLAG cn %d\n", name, cn);
            break;
        }
        case N_DAMAGE:
        {
            int t = getint(&p, end), a = getint(&p, end), d = getint(&p, end), hp;
            getint(&p, end); /* armour */
            hp = getint(&p, end);
            printf("[%s] event DAMAGE target %d actor %d damage %d health %d\n", name, t, a, d, hp);
            break;
        }
        case N_DIED:
        {
            int t = getint(&p, end), a = getint(&p, end);
            printf("[%s] event DIED target %d actor %d\n", name, t, a);
            break;
        }
    }
    fflush(stdout);
}

/* runs one line from the command file; returns 0 for "quit" */
static int runcommand(const char *line, ENetPeer *peer, enet_uint32 start)
{
    unsigned char buf[600], *q = buf;
    char arg[512];
    int a, b, c;
    if(sscanf(line, "team %63s", arg) == 1) { putint(&q, N_SWITCHTEAM); putstr(&q, arg); }
    else if(sscanf(line, "name %15s", arg) == 1) { putint(&q, N_SWITCHNAME); putstr(&q, arg); }
    else if(!strncmp(line, "spawn", 5)) { putint(&q, N_SPAWN); putint(&q, myls); putint(&q, GUN_RIFLE); }
    else if(!strncmp(line, "tryspawn", 8)) putint(&q, N_TRYSPAWN);
    else if(!strncmp(line, "suicide", 7)) putint(&q, N_SUICIDE);
    else if(!strncmp(line, "say ", 4))
    {
        strncpy(arg, line + 4, sizeof(arg) - 1);
        arg[sizeof(arg) - 1] = 0;
        arg[strcspn(arg, "\r\n")] = 0;
        putint(&q, N_TEXT); putstr(&q, arg);
    }
    else if(sscanf(line, "pos %d %d %d", &a, &b, &c) == 3)
    {
        int v[3], k;
        v[0] = a * DMF; v[1] = b * DMF; v[2] = c * DMF;
        putint(&q, N_POS); putint(&q, mycn); *q++ = 0; putint(&q, 0);
        for(k = 0; k < 3; k++) { *q++ = v[k] & 0xFF; *q++ = (v[k] >> 8) & 0xFF; }
        *q++ = 0; *q++ = 0; *q++ = 0;   /* yaw, pitch, roll */
        *q++ = 0;                       /* velocity magnitude */
        *q++ = 0; *q++ = 0;             /* velocity direction */
        sendbuf(peer, 0, buf, q);
        return 1;
    }
    else if(sscanf(line, "take %d", &a) == 1)
    {
        b = a >= 0 && a < MAXFLAGS ? flagversion[a] : 0;
        sscanf(line, "take %*d %d", &b);
        putint(&q, N_TAKEFLAG); putint(&q, a); putint(&q, b);
    }
    else if(sscanf(line, "shoot %d %d", &a, &b) == 2)
    {
        int gun = GUN_RIFLE;
        sscanf(line, "shoot %*d %*d %d", &gun);
        putint(&q, N_SHOOT); putint(&q, (int)(enet_time_get() - start)); putint(&q, gun);
        putint(&q, 512*DMF); putint(&q, 512*DMF); putint(&q, 520*DMF);   /* from */
        putint(&q, 530*DMF); putint(&q, 512*DMF); putint(&q, 520*DMF);   /* to */
        putint(&q, 1);                                                  /* one hit */
        putint(&q, a); putint(&q, b); putint(&q, 18*DMF); putint(&q, 1);
        putint(&q, DNF); putint(&q, 0); putint(&q, 0);
    }
    else if(sscanf(line, "speed %d", &a) == 1) { putint(&q, N_GAMESPEED); putint(&q, a); }
    else if(!strncmp(line, "quit", 4)) return 0;
    else
    {
        arg[0] = 0;
        sscanf(line, "%63[^\r\n]", arg);
        if(arg[0]) printf("[%s] unknown command: %s\n", name, arg);
        return 1;
    }
    sendbuf(peer, 1, buf, q);
    return 1;
}

int main(int argc, char **argv)
{
    ENetAddress dst;
    ENetHost *h;
    ENetPeer *peer;
    enet_uint32 start, limit;
    int joined = 0, running = 1;
    long done = 0;

    if(argc < 5) { fprintf(stderr, "usage: %s <server> <port> <name> <cmdfile> [seconds]\n", argv[0]); return 1; }
    name = argv[3];
    limit = (enet_uint32)(argc > 5 ? atoi(argv[5]) : 600) * 1000;
    if(enet_initialize() < 0) { fprintf(stderr, "enet_initialize failed\n"); return 1; }
    enet_address_set_host(&dst, argv[1]);
    dst.port = (enet_uint16)atoi(argv[2]);
    h = enet_host_create(NULL, 1, 3, 0, 0);
    if(!h) { fprintf(stderr, "enet_host_create failed\n"); return 1; }
    peer = enet_host_connect(h, &dst, 3, 0);
    start = enet_time_get();
    while(running && enet_time_get() - start < limit)
    {
        ENetEvent ev;
        FILE *f;
        char line[600];
        long n = 0;
        while(enet_host_service(h, &ev, 20) > 0)
        {
            if(ev.type == ENET_EVENT_TYPE_DISCONNECT) { printf("[%s] disconnected, reason %u\n", name, ev.data); fflush(stdout); return 0; }
            if(ev.type != ENET_EVENT_TYPE_RECEIVE) continue;
            handle(ev.packet->data, ev.packet->data + ev.packet->dataLength, peer, &joined);
            enet_packet_destroy(ev.packet);
        }
        if(!joined) continue;
        f = fopen(argv[4], "r");
        if(!f) continue;
        while(running && fgets(line, sizeof(line), f))
        {
            if(n++ < done) continue;
            done = n;
            running = runcommand(line, peer, start);
        }
        fclose(f);
    }
    printf("[%s] finished\n", name);
    fflush(stdout);
    enet_peer_disconnect(peer, 0);
    enet_host_flush(h);
    return 0;
}
