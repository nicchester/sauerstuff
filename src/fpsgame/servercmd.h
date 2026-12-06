// servercmd.h: (modified) admin console commands for the standalone server.
//
// Included at the end of fpsgame/server.cpp, inside namespace server, in standalone
// builds only. Lines arrive from the stdin console or the control FIFO (see
// engine/serverctl.cpp) as plain words, e.g. "kick 3 spamming" or "say hello".
// A line starting with '/' is run as CubeScript, e.g. "/serverdesc \"My server\"".
//
// Players can be named by client number, exact name, or a unique part of a name.

// ---------------------------------------------------------------------------
// helpers

static void creply(const char *fmt, ...) PRINTFARGS(1, 2);
static void creply(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    logoutfv(fmt, args);
    va_end(args);
}

static const char *skipspace(const char *p)
{
    while(*p == ' ' || *p == '\t') p++;
    return p;
}

// reads the next word (or "quoted words") from p; returns false when there are none left
static bool nextword(const char *&p, char *word, size_t len)
{
    p = skipspace(p);
    size_t n = 0;
    if(!*p) { word[0] = '\0'; return false; }
    if(*p == '"')
    {
        for(p++; *p && *p != '"'; p++) if(n + 1 < len) word[n++] = *p;
        if(*p == '"') p++;
    }
    else for(; *p && *p != ' ' && *p != '\t'; p++) if(n + 1 < len) word[n++] = *p;
    word[n] = '\0';
    return true;
}

static bool isnumberstr(const char *s)
{
    if(!*s) return false;
    for(; *s; s++) if(!isdigit(uchar(*s))) return false;
    return true;
}

static bool lookslikeip(const char *s)
{
    bool dot = false;
    for(; *s; s++)
    {
        if(*s == '.') dot = true;
        else if(!isdigit(uchar(*s)) && *s != '/') return false;
    }
    return dot;
}

// case-insensitive substring search (strcasestr is not portable)
static bool containsnocase(const char *haystack, const char *needle)
{
    if(!*needle) return true;
    for(; *haystack; haystack++)
    {
        const char *h = haystack, *n = needle;
        while(*h && *n && tolower(uchar(*h)) == tolower(uchar(*n))) { h++; n++; }
        if(!*n) return true;
    }
    return false;
}

// compares ignoring case, spaces, '-' and '_', so "instactf" matches "insta ctf"
static bool looseequal(const char *a, const char *b)
{
    for(;;)
    {
        while(*a == ' ' || *a == '-' || *a == '_') a++;
        while(*b == ' ' || *b == '-' || *b == '_') b++;
        if(!*a || !*b) return !*a && !*b;
        if(tolower(uchar(*a)) != tolower(uchar(*b))) return false;
        a++; b++;
    }
}

static const char *ipstring(uint ip)
{
    static string buf[2];
    static int idx = 0;
    idx = (idx + 1) % 2;
    union { uchar b[4]; uint i; } conv;
    conv.i = ip;
    formatstring(buf[idx], "%d.%d.%d.%d", conv.b[0], conv.b[1], conv.b[2], conv.b[3]);
    return buf[idx];
}

// "a.b.c.d" or "a.b.c.d/bits"; clearer than ipmask::print's "10" for 10.0.0.0/8
static const char *maskstring(const ipmask &m)
{
    static string buf[2];
    static int idx = 0;
    idx = (idx + 1) % 2;
    uint bits = ENET_NET_TO_HOST_32(m.mask);
    int prefix = 0;
    while(prefix < 32 && (bits & (0x80000000U >> prefix))) prefix++;
    if(prefix >= 32) copystring(buf[idx], ipstring(m.ip));
    else formatstring(buf[idx], "%s/%d", ipstring(m.ip), prefix);
    return buf[idx];
}

static const char *durationstring(llong secs)
{
    static string buf;
    if(secs < 0) secs = 0;
    if(secs >= 86400) formatstring(buf, "%dd %dh", int(secs / 86400), int((secs % 86400) / 3600));
    else if(secs >= 3600) formatstring(buf, "%dh %dm", int(secs / 3600), int((secs % 3600) / 60));
    else if(secs >= 60) formatstring(buf, "%dm", int((secs + 59) / 60));
    else formatstring(buf, "%ds", int(secs));
    return buf;
}

static const char *statename(int state)
{
    switch(state)
    {
        case CS_ALIVE: return "alive";
        case CS_DEAD: return "dead";
        case CS_SPAWNING: return "spawning";
        case CS_LAGGED: return "lagged";
        case CS_EDITING: return "editing";
        case CS_SPECTATOR: return "spectator";
        default: return "?";
    }
}

// finds a connected human player by client number, exact name or unique partial name
static clientinfo *findplayer(const char *who)
{
    if(!who[0]) { creply("no player given"); return NULL; }
    if(isnumberstr(who))
    {
        clientinfo *ci = getinfo(atoi(who));
        if(ci && ci->state.aitype != AI_NONE) { creply("client %s is a bot", who); return NULL; }
        if(ci && ci->connected) return ci;
        creply("no player with client number %s", who);
        return NULL;
    }
    vector<clientinfo *> exact, partial;
    loopv(clients)
    {
        clientinfo *ci = clients[i];
        if(!strcasecmp(ci->name, who)) exact.add(ci);
        else if(containsnocase(ci->name, who)) partial.add(ci);
    }
    if(exact.length() == 1) return exact[0];
    if(exact.empty() && partial.length() == 1) return partial[0];
    if(exact.empty() && partial.empty()) { creply("no player matching \"%s\"", who); return NULL; }
    vector<clientinfo *> &matches = exact.length() ? exact : partial;
    creply("\"%s\" matches more than one player, use a client number:", who);
    loopv(matches) creply("  %3d  %s", matches[i]->clientnum, matches[i]->name);
    return NULL;
}

// targets for spec/unspec: one player, or "all"
static void findtargets(const char *who, vector<clientinfo *> &targets)
{
    if(!strcasecmp(who, "all")) { loopv(clients) targets.add(clients[i]); return; }
    clientinfo *ci = findplayer(who);
    if(ci) targets.add(ci);
}

static int findgamemode(const char *name)
{
    if(isnumberstr(name) || (name[0] == '-' && isnumberstr(name + 1)))
    {
        int mode = atoi(name);
        return m_valid(mode) && m_mp(mode) ? mode : INT_MIN;
    }
    static const char * const aliases[][2] =
    {
        { "insta", "instagib" }, { "effic", "efficiency" }, { "tac", "tactics" },
        { "coop", "coop edit" }, { "edit", "coop edit" }, { "team", "teamplay" },
        { "regen", "regen capture" }, { "instateam", "insta team" }
    };
    loopi(int(sizeof(aliases)/sizeof(aliases[0]))) if(!strcasecmp(name, aliases[i][0])) { name = aliases[i][1]; break; }
    loopi(NUMGAMEMODES)
    {
        int mode = i + STARTGAMEMODE;
        if(m_mp(mode) && looseequal(gamemodes[i].name, name)) return mode;
    }
    return INT_MIN;
}

static void listgamemodes()
{
    string buf = "";
    int count = 0;
    loopi(NUMGAMEMODES)
    {
        int mode = i + STARTGAMEMODE;
        if(!m_mp(mode)) continue;
        if(count && count % 6 == 0) { creply("  %s", buf); buf[0] = '\0'; }
        concformatstring(buf, "%s%d=%s", buf[0] ? ", " : "", mode, gamemodes[i].name);
        count++;
    }
    if(buf[0]) creply("  %s", buf);
}

static bool validmapname(const char *name)
{
    if(!name[0] || name[0] == '/' || strstr(name, "..")) return false;
    for(const char *p = name; *p; p++) if(!isalnum(uchar(*p)) && !strchr("_-./", *p)) return false;
    return true;
}

// ---------------------------------------------------------------------------
// bans made from the console: persistent, optionally timed, saved to bans.cfg

struct adminban
{
    ipmask mask;
    llong expire; // unix time, 0 = permanent
    string reason;
};
static vector<adminban> adminbans;
SVAR(bansfile, "bans.cfg");

static bool sameipmask(const ipmask &a, const ipmask &b) { return a.ip == b.ip && a.mask == b.mask; }

static void saveadminbans()
{
    stream *f = openutf8file(path(bansfile, true), "w");
    if(!f) { creply("could not write %s", bansfile); return; }
    f->printf("// bans made with the server admin console (rewritten automatically on every change)\n");
    f->printf("// format: banip \"ip[/bits]\" \"expiry as unix time, 0 = permanent\" \"reason\"\n\n");
    loopv(adminbans)
    {
        adminban &b = adminbans[i];
        string expire;
        formatstring(expire, "%.0f", double(b.expire));
        f->printf("banip %s %s", escapestring(maskstring(b.mask)), escapestring(expire));
        f->printf(" %s\n", escapestring(b.reason));
    }
    delete f;
}

static bool purgeadminbans()
{
    llong now = llong(time(NULL));
    bool changed = false;
    loopvrev(adminbans) if(adminbans[i].expire && adminbans[i].expire <= now) { adminbans.remove(i); changed = true; }
    return changed;
}

bool checkadminbans(uint ip)
{
    if(purgeadminbans()) saveadminbans();
    loopv(adminbans) if(adminbans[i].mask.check(ip)) return true;
    return false;
}

// disconnects every player now covered by a ban, whatever their privilege
static void enforceadminbans(const char *reason)
{
    loopvrev(clients)
    {
        clientinfo *ci = clients[i];
        if(ci->local || !checkadminbans(getclientip(ci->clientnum))) continue;
        if(reason && reason[0]) sendservmsgf("%s was banned by the server: %s", colorname(ci), reason);
        else sendservmsgf("%s was banned by the server", colorname(ci));
        disconnect_client(ci->clientnum, DISC_IPBAN);
    }
}

static void addadminban(const ipmask &mask, llong expire, const char *reason)
{
    loopv(adminbans) if(sameipmask(adminbans[i].mask, mask))
    {
        adminbans[i].expire = expire;
        copystring(adminbans[i].reason, reason);
        return;
    }
    adminban &b = adminbans.add();
    b.mask = mask;
    b.expire = expire;
    copystring(b.reason, reason);
}

// bans.cfg entries; also usable from server-init.cfg
ICOMMAND(banip, "sss", (char *ip, char *expire, char *reason),
{
    ipmask mask;
    mask.parse(ip);
    if(!mask.mask) { conoutf("banip: refusing to ban everyone (%s)", ip); return; }
    addadminban(mask, llong(strtod(expire, NULL)), reason);
});

void loadadminbans()
{
    adminbans.shrink(0);
    execfile(bansfile, false);
    if(purgeadminbans()) saveadminbans();
}

// ---------------------------------------------------------------------------
// mutes: follow the player's IP until unmuted, expired or the server restarts

struct muteentry
{
    uint ip;
    int expire; // totalmillis, 0 = until unmuted
};
static vector<muteentry> mutes;

static int findmute(uint ip)
{
    loopv(mutes) if(mutes[i].ip == ip) return i;
    return -1;
}

void applymute(clientinfo *ci)
{
    ci->muted = findmute(getclientip(ci->clientnum)) >= 0;
}

bool checkmuted(clientinfo *ci)
{
    if(!ci || !ci->muted) return false;
    uint ip = getclientip(ci->clientnum);
    int idx = findmute(ip);
    if(idx >= 0 && mutes[idx].expire && totalmillis - mutes[idx].expire >= 0) { mutes.remove(idx); idx = -1; }
    if(idx < 0)
    {
        loopv(clients) if(getclientip(clients[i]->clientnum) == ip) clients[i]->muted = false;
        sendf(ci->clientnum, 1, "ris", N_SERVMSG, "you are no longer muted");
        return false;
    }
    sendf(ci->clientnum, 1, "ris", N_SERVMSG, "you are muted and your messages are not delivered");
    return true;
}

// ---------------------------------------------------------------------------
// quitting

bool quitpending = false;

void quitnow(const char *reason)
{
    sendservmsg(reason ? reason : "server is shutting down");
    if(reason) logoutf("%s", reason);
    if(demorecord) enddemorecord();
    shutdownserver(); // never returns
}

// ---------------------------------------------------------------------------
// commands

static void cmd_help(const char *args);

static void cmd_status(const char *args)
{
    string timeleft = "";
    if(m_timed && smapname[0])
    {
        if(interm) copystring(timeleft, ", intermission");
        else
        {
            int secs = max(gamelimit - gamemillis, 0) / 1000;
            formatstring(timeleft, ", %d:%02d left", secs / 60, secs % 60);
        }
    }
    creply("map %s, mode %s%s, mastermode %s%s%s%s%s", smapname[0] ? smapname : "[none]", modename(gamemode), timeleft,
        mastermodename(mastermode), consolemastermode ? " (set by console)" : "",
        rugbyactive() ? ", rugby" : "", gamepaused ? ", PAUSED" : "", quitpending ? ", shutting down after this game" : "");
    if(smapname[0] && m_teammode)
    {
        string scores;
        formatscores(scores);
        creply("scores: %s", scores);
    }
    if(smapname[0] && smode == &ctfmode) loopv(ctfmode.flags)
    {
        ctfservmode::flag &f = ctfmode.flags[i];
        string where;
        if(f.owner >= 0)
        {
            clientinfo *o = getinfo(f.owner);
            formatstring(where, "carried by %s (%d)", o ? o->name : "?", f.owner);
        }
        else if(f.droptime) copystring(where, "dropped");
        else if(m_hold && f.spawnindex < 0) copystring(where, "waiting to spawn");
        else copystring(where, "at base");
        if(m_hold) creply("flag %d: %s", i, where);
        else creply("flag %d (%s): %s", i, ctfflagteam(f.team) ? ctfflagteam(f.team) : "?", where);
    }
    if(clients.empty()) { creply("no players connected"); return; }
    // flag modes also show flags scored, and passes when rugby is on
    bool showflags = m_ctf, showpasses = rugbyactive();
    creply(" cn  %-15s %-15s %-6s %-6s %-9s %5s %5s%s%s", "name", "ip", "team", "priv", "state", "ping", "frags",
        showflags ? " flags" : "", showpasses ? " passes" : "");
    loopv(clients)
    {
        clientinfo *ci = clients[i];
        string extra = "";
        if(showflags) concformatstring(extra, " %5d", ci->state.flags);
        if(showpasses) concformatstring(extra, " %6d", ci->state.passes);
        creply("%3d  %-15s %-15s %-6s %-6s %-9s %5d %5d%s%s", ci->clientnum, ci->name, ipstring(getclientip(ci->clientnum)),
            m_teammode ? ci->team : "-", ci->privilege ? privname(ci->privilege) : "-", statename(ci->state.state),
            ci->ping, ci->state.frags, extra, ci->muted ? "  muted" : "");
    }
    if(bots.length()) creply("%d bot%s", bots.length(), bots.length() == 1 ? "" : "s");
}

static void cmd_say(const char *args)
{
    args = skipspace(args);
    if(!*args) { creply("usage: say <message>"); return; }
    sendservmsgf("\fs\f6server:\fr %s", args);
    creply("server: %s", args);
}

static void cmd_kick(const char *args)
{
    string who;
    if(!nextword(args, who, sizeof(who))) { creply("usage: kick <player> [reason]"); return; }
    clientinfo *ci = findplayer(who);
    if(!ci) return;
    const char *reason = skipspace(args);
    if(*reason) sendservmsgf("server kicked %s because: %s", colorname(ci), reason);
    else sendservmsgf("server kicked %s", colorname(ci));
    disconnect_client(ci->clientnum, DISC_KICK);
}

static void cmd_ban(const char *args)
{
    string target, word;
    if(!nextword(args, target, sizeof(target))) { creply("usage: ban <player|ip[/bits]> [minutes] [reason]"); return; }
    ipmask mask;
    const char *desc;
    if(lookslikeip(target))
    {
        mask.parse(target);
        desc = NULL;
    }
    else
    {
        clientinfo *ci = findplayer(target);
        if(!ci) return;
        mask.ip = getclientip(ci->clientnum);
        mask.mask = 0xFFFFFFFFU;
        desc = ci->name;
    }
    if(!mask.mask || !mask.ip) { creply("refusing to ban everyone (%s)", target); return; }

    int minutes = 0;
    const char *rest = args;
    if(nextword(rest, word, sizeof(word)) && isnumberstr(word)) { minutes = atoi(word); args = rest; }
    const char *reason = skipspace(args);

    addadminban(mask, minutes > 0 ? llong(time(NULL)) + llong(minutes) * 60 : 0, reason);
    saveadminbans();
    const char *ip = maskstring(mask);
    string who;
    if(desc) formatstring(who, "%s (%s)", desc, ip);
    else copystring(who, ip);
    if(minutes > 0) creply("banned %s for %s%s%s", who, durationstring(llong(minutes) * 60), *reason ? ": " : "", reason);
    else creply("banned %s permanently%s%s", who, *reason ? ": " : "", reason);
    enforceadminbans(reason);
}

static void cmd_unban(const char *args)
{
    string target;
    if(!nextword(args, target, sizeof(target))) { creply("usage: unban <ip[/bits]|number from \"bans\">"); return; }
    if(isnumberstr(target))
    {
        int idx = atoi(target) - 1;
        if(!adminbans.inrange(idx)) { creply("no console ban numbered %s, see \"bans\"", target); return; }
        string ip;
        copystring(ip, maskstring(adminbans[idx].mask));
        adminbans.remove(idx);
        saveadminbans();
        creply("unbanned %s", ip);
        return;
    }
    ipmask mask;
    mask.parse(target);
    bool found = false;
    loopvrev(adminbans) if(sameipmask(adminbans[i].mask, mask)) { adminbans.remove(i); found = true; }
    if(found) saveadminbans();
    if(ipbans.remove(mask)) { found = true; creply("note: %s was banned by an \"ipban\" line in a config file, it will return on restart unless removed there", target); }
    loopvrev(bannedips) if(mask.check(bannedips[i].ip)) { bannedips.remove(i); found = true; }
    if(found) creply("unbanned %s", target);
    else creply("no ban matches %s, see \"bans\"", target);
}

static void cmd_bans(const char *args)
{
    if(purgeadminbans()) saveadminbans();
    llong now = llong(time(NULL));
    if(adminbans.empty()) creply("no console bans (saved in %s)", bansfile);
    else creply("console bans (saved in %s):", bansfile);
    loopv(adminbans)
    {
        adminban &b = adminbans[i];
        creply("  %2d  %-18s %-16s %s", i + 1, maskstring(b.mask), b.expire ? durationstring(b.expire - now) : "permanent", b.reason);
    }
    if(ipbans.bans.length())
    {
        creply("config file bans (\"ipban\" lines):");
        loopv(ipbans.bans) creply("      %s", maskstring(ipbans.bans[i]));
    }
    if(bannedips.length())
    {
        creply("temporary bans from in-game kicks (cleared when the server empties):");
        loopv(bannedips) creply("      %-18s %s", ipstring(bannedips[i].ip), durationstring((bannedips[i].expire - totalmillis) / 1000));
    }
    if(gbans.bans.length()) creply("%d ban%s from the master server", gbans.bans.length(), gbans.bans.length() == 1 ? "" : "s");
}

static void cmd_reloadbans(const char *args)
{
    loadadminbans();
    creply("loaded %d console ban%s from %s", adminbans.length(), adminbans.length() == 1 ? "" : "s", bansfile);
    enforceadminbans(NULL);
}

static void cmd_mute(const char *args)
{
    string who, word;
    if(!nextword(args, who, sizeof(who))) { creply("usage: mute <player> [minutes]"); return; }
    clientinfo *ci = findplayer(who);
    if(!ci) return;
    int minutes = nextword(args, word, sizeof(word)) && isnumberstr(word) ? atoi(word) : 0;
    uint ip = getclientip(ci->clientnum);
    int idx = findmute(ip);
    muteentry &m = idx >= 0 ? mutes[idx] : mutes.add();
    m.ip = ip;
    m.expire = minutes > 0 ? max(totalmillis + minutes * 60000, 1) : 0;
    ci->muted = true;
    sendf(ci->clientnum, 1, "ris", N_SERVMSG, "you have been muted by the server");
    if(minutes > 0) creply("muted %s for %s", ci->name, durationstring(llong(minutes) * 60));
    else creply("muted %s until unmuted or the server restarts", ci->name);
}

static void cmd_unmute(const char *args)
{
    string who;
    if(!nextword(args, who, sizeof(who))) { creply("usage: unmute <player>"); return; }
    clientinfo *ci = findplayer(who);
    if(!ci) return;
    uint ip = getclientip(ci->clientnum);
    int idx = findmute(ip);
    if(idx >= 0) mutes.remove(idx);
    if(!ci->muted && idx < 0) { creply("%s is not muted", ci->name); return; }
    loopv(clients) if(getclientip(clients[i]->clientnum) == ip) clients[i]->muted = false;
    sendf(ci->clientnum, 1, "ris", N_SERVMSG, "you are no longer muted");
    creply("unmuted %s", ci->name);
}

static void cmd_spec(const char *args)
{
    string who;
    if(!nextword(args, who, sizeof(who))) { creply("usage: spec <player|all>"); return; }
    vector<clientinfo *> targets;
    findtargets(who, targets);
    int n = 0;
    loopv(targets) if(targets[i]->state.state != CS_SPECTATOR) { forcespectator(targets[i]); n++; }
    creply("moved %d player%s to spectator", n, n == 1 ? "" : "s");
}

static void cmd_unspec(const char *args)
{
    string who;
    if(!nextword(args, who, sizeof(who))) { creply("usage: unspec <player|all>"); return; }
    vector<clientinfo *> targets;
    findtargets(who, targets);
    int n = 0;
    loopv(targets)
    {
        clientinfo *ci = targets[i];
        if(ci->state.state != CS_SPECTATOR) continue;
        if(shouldspectate(ci)) { creply("%s must stay a spectator: their copy of the map is modified", ci->name); continue; }
        unspectate(ci);
        n++;
    }
    creply("returned %d player%s to the game", n, n == 1 ? "" : "s");
}

static void cmd_map(const char *args)
{
    string name, modestr;
    if(!nextword(args, name, sizeof(name))) { creply("usage: map <name> [mode]   (current: %s on %s)", modename(gamemode), smapname[0] ? smapname : "[none]"); return; }
    int mode = gamemode;
    if(nextword(args, modestr, sizeof(modestr)))
    {
        mode = findgamemode(modestr);
        if(mode == INT_MIN) { creply("unknown game mode \"%s\", modes are:", modestr); listgamemodes(); return; }
    }
    if(!m_mp(mode)) mode = 0;
    if(!validmapname(name)) { creply("invalid map name \"%s\"", name); return; }
    stopdemo();
    sendservmsgf("server changed to %s on map %s", modename(mode), name);
    changemap(name, mode);
    creply("changed to %s on %s", modename(mode), name);
    // a missing server copy of the map is reported by loaditems(), whoever changed the map
}

static void cmd_mode(const char *args)
{
    string modestr;
    if(!nextword(args, modestr, sizeof(modestr))) { creply("usage: mode <mode>   (current: %s), modes are:", modename(gamemode)); listgamemodes(); return; }
    int mode = findgamemode(modestr);
    if(mode == INT_MIN) { creply("unknown game mode \"%s\", modes are:", modestr); listgamemodes(); return; }
    if(!smapname[0] && !m_check(mode, M_EDIT)) { creply("no map is loaded yet, use: map <name> %s", modestr); return; }
    stopdemo();
    sendservmsgf("server changed to %s on map %s", modename(mode), smapname[0] ? smapname : "[new map]");
    changemap(smapname, mode);
    creply("changed to %s on %s", modename(mode), smapname[0] ? smapname : "[new map]");
}

static void cmd_mastermode(const char *args)
{
    string modestr;
    if(!nextword(args, modestr, sizeof(modestr)))
    {
        creply("mastermode is %s%s; usage: mastermode <open|veto|locked|private|0-3>", mastermodename(mastermode), consolemastermode ? " (set by console)" : "");
        return;
    }
    int mm = INT_MIN;
    if(isnumberstr(modestr)) mm = atoi(modestr);
    else for(int i = MM_OPEN; i <= MM_PRIVATE; i++) if(!strcasecmp(modestr, mastermodename(i))) mm = i;
    if(mm < MM_OPEN || mm > MM_PRIVATE) { creply("unknown mastermode \"%s\", use open, veto, locked or private", modestr); return; }
    setmastermode(mm);
    consolemastermode = mm != MM_OPEN;
    sendservmsgf("server set mastermode to %s", mastermodename(mm));
    creply("mastermode is now %s", mastermodename(mm));
}

static void cmd_pause(const char *args)
{
    if(gamepaused) { creply("the game is already paused"); return; }
    pausegame(true);
    consolepaused = true;
    sendservmsg("server paused the game");
    creply("game paused, \"resume\" to continue");
}

static void cmd_resume(const char *args)
{
    if(!gamepaused) { creply("the game is not paused"); return; }
    pausegame(false);
    sendservmsg("server resumed the game");
    creply("game resumed");
}

static void setprivilege(const char *args, int priv)
{
    string who;
    if(!nextword(args, who, sizeof(who))) { creply("usage: %s <player>", priv == PRIV_ADMIN ? "admin" : (priv == PRIV_MASTER ? "master" : "unadmin")); return; }
    clientinfo *ci = findplayer(who);
    if(!ci) return;
    string msg;
    if(priv == PRIV_NONE)
    {
        if(!ci->privilege) { creply("%s has no privileges", ci->name); return; }
        formatstring(msg, "server revoked %s from %s", privname(ci->privilege), colorname(ci));
        revokemaster(ci);
    }
    else
    {
        if(ci->privilege == priv) { creply("%s is already %s", ci->name, privname(priv)); return; }
        ci->privilege = priv;
        formatstring(msg, "server made %s %s", colorname(ci), privname(priv));
    }
    sendmasterupdate(msg);
    creply("%s", msg);
}

static void cmd_admin(const char *args) { setprivilege(args, PRIV_ADMIN); }
static void cmd_master(const char *args) { setprivilege(args, PRIV_MASTER); }
static void cmd_unadmin(const char *args) { setprivilege(args, PRIV_NONE); }

static void cmd_quit(const char *args)
{
    quitnow("server is shutting down");
}

static void cmd_quitlater(const char *args)
{
    if(quitpending) { creply("already shutting down at the end of this game, \"cancelquit\" to cancel"); return; }
    if(!numclients(-1, false, true)) { creply("no players connected, shutting down now"); quitnow(NULL); }
    if(!m_timed || !smapname[0] || interm < 0) { creply("no timed game in progress, shutting down now"); quitnow("server is shutting down"); }
    quitpending = true;
    sendservmsg("the server will shut down when this game ends");
    creply("the server will shut down when this game ends (\"cancelquit\" to cancel)");
}

static void cmd_cancelquit(const char *args)
{
    if(!quitpending) { creply("no shutdown is scheduled"); return; }
    quitpending = false;
    sendservmsg("server shutdown cancelled");
    creply("shutdown cancelled");
}

static void cmd_rugby(const char *args)
{
    string arg;
    if(nextword(args, arg, sizeof(arg)))
    {
        int on = -1;
        if(!strcasecmp(arg, "on") || !strcmp(arg, "1")) on = 1;
        else if(!strcasecmp(arg, "off") || !strcmp(arg, "0")) on = 0;
        if(on < 0) { creply("usage: rugby [on|off]"); return; }
        if(on != rugby) { rugby = on; rugbychanged(); }
    }
    if(!rugby) creply("rugby mode is off");
    else if(rugbyactive()) creply("rugby mode is on");
    else creply("rugby mode is on (takes effect in ctf and hold modes)");
}

struct consolecmd
{
    const char *name, *alias, *usage, *help;
    void (*fn)(const char *args);
};

static const consolecmd consolecmds[] =
{
    { "help",       "?",      "",                                "list commands",                                     cmd_help },
    { "status",     "list",   "",                                "show the map, mode and connected players",          cmd_status },
    { "say",        NULL,     "<message>",                       "send a message to all players as the server",       cmd_say },
    { "kick",       NULL,     "<player> [reason]",               "disconnect a player",                               cmd_kick },
    { "ban",        NULL,     "<player|ip[/bits]> [minutes] [reason]", "ban an IP or range, permanently unless minutes given", cmd_ban },
    { "unban",      NULL,     "<ip[/bits]|number>",              "remove a ban (numbers come from \"bans\")",         cmd_unban },
    { "bans",       NULL,     "",                                "list bans",                                         cmd_bans },
    { "reloadbans", NULL,     "",                                "reload the bans file",                              cmd_reloadbans },
    { "mute",       NULL,     "<player> [minutes]",              "stop a player's chat reaching anyone",              cmd_mute },
    { "unmute",     NULL,     "<player>",                        "allow a player to chat again",                      cmd_unmute },
    { "spec",       NULL,     "<player|all>",                    "move players to spectator",                         cmd_spec },
    { "unspec",     NULL,     "<player|all>",                    "return spectators to the game",                     cmd_unspec },
    { "map",        NULL,     "<name> [mode]",                   "change map, optionally with a new mode",            cmd_map },
    { "mode",       NULL,     "<mode>",                          "change mode on the current map",                    cmd_mode },
    { "mastermode", "mm",     "<open|veto|locked|private>",      "set who may join and play",                         cmd_mastermode },
    { "pause",      NULL,     "",                                "pause the game (stays paused until resumed)",       cmd_pause },
    { "resume",     "unpause", "",                               "resume a paused game",                              cmd_resume },
    { "admin",      NULL,     "<player>",                        "give a player admin",                               cmd_admin },
    { "master",     NULL,     "<player>",                        "give a player master",                              cmd_master },
    { "unadmin",    "revoke", "<player>",                        "take admin or master away from a player",           cmd_unadmin },
    { "rugby",      NULL,     "[on|off]",                        "show or set rugby mode (pass the flag by shooting a teammate)", cmd_rugby },
    { "quit",       "exit",   "",                                "shut the server down now",                          cmd_quit },
    { "quitlater",  NULL,     "",                                "shut down when the current game ends",              cmd_quitlater },
    { "cancelquit", NULL,     "",                                "cancel a pending quitlater",                        cmd_cancelquit },
};

static void cmd_help(const char *args)
{
    creply("admin console commands (players: client number, name or part of a name):");
    loopi(int(sizeof(consolecmds)/sizeof(consolecmds[0])))
    {
        const consolecmd &c = consolecmds[i];
        defformatstring(syntax, "%s%s%s", c.name, c.usage[0] ? " " : "", c.usage);
        creply("  %-45s %s", syntax, c.help);
    }
    creply("  %-45s %s", "/<cubescript>", "run a CubeScript command, e.g. /serverdesc \"My server\"");
}

void consolecommand(const char *line)
{
    // console input is UTF-8; the game uses its own 8-bit character set
    uchar decoded[MAXSTRLEN*2];
    size_t len = decodeutf8(decoded, sizeof(decoded)-1, (const uchar *)line, strlen(line));
    decoded[len] = '\0';
    char text[MAXSTRLEN*2];
    filtertext(text, (const char *)decoded, true, true, sizeof(text)-1);

    const char *p = skipspace(text);
    if(!*p) return;
    if(*p == '/')
    {
        char *result = executestr(p + 1);
        if(result)
        {
            if(*result) creply("%s", result);
            delete[] result;
        }
        return;
    }
    string name;
    nextword(p, name, sizeof(name));
    loopi(int(sizeof(consolecmds)/sizeof(consolecmds[0])))
    {
        const consolecmd &c = consolecmds[i];
        if(!strcasecmp(name, c.name) || (c.alias && !strcasecmp(name, c.alias))) { c.fn(p); return; }
    }
    creply("unknown command \"%s\", type \"help\" for a list", name);
}
