// reminders.h: (modified) configurable server messages and game-time reminders.
//
// Included from server.cpp inside namespace server, before changemap().
//
// Messages are CubeScript strings set in server-init.cfg, so they can use colour codes
// written ^f0-^f7 there (0 green, 1 blue, 2 yellow, 3 red, 4 grey, 5 magenta, 6 orange,
// 7 white). The defaults below are C strings, so they use the real code \f instead.
// These tokens are replaced when a message is sent:
//
//   {map}       current map            {mode}      current game mode
//   {timeleft}  game time left (m:ss)  {elapsed}   game time played (m:ss)
//   {scores}    team scores, or the leader in free-for-all modes
//   {passer}    rugby: player who passed the flag
//   {receiver}  rugby: player who received it
//
// Setting a message to "" turns that message off.

VAR(timereminders, 0, 1, 1);
SVAR(quartertimemsg, "\f2Quarter time:\f7 {timeleft} left, {scores}");
SVAR(halftimemsg, "\f2Half time:\f7 {timeleft} left, {scores}");
SVAR(threequartertimemsg, "\f2Three-quarter time:\f7 {timeleft} left, {scores}");

static void formatgametime(char *buf, int millis)
{
    int secs = max(millis, 0) / 1000;
    nformatstring(buf, MAXSTRLEN, "%d:%02d", secs / 60, secs % 60);
}

static int currentteamscore(const char *team)
{
    if(smode && smode->hidefrags()) return smode->getteamscore(team);
    teaminfo *t = teaminfos.access(team);
    return t ? t->frags : 0;
}

static void formatscores(char *buf)
{
    if(m_teammode)
    {
        nformatstring(buf, MAXSTRLEN, "good %d : evil %d", currentteamscore("good"), currentteamscore("evil"));
        return;
    }
    clientinfo *best = NULL;
    bool tied = false;
    loopv(clients)
    {
        clientinfo *ci = clients[i];
        if(ci->state.state == CS_SPECTATOR) continue;
        if(!best || ci->state.frags > best->state.frags) { best = ci; tied = false; }
        else if(ci->state.frags == best->state.frags) tied = true;
    }
    if(!best) copystring(buf, "no scores yet", MAXSTRLEN);
    else if(tied) nformatstring(buf, MAXSTRLEN, "tied on %d frags", best->state.frags);
    else nformatstring(buf, MAXSTRLEN, "%s leads with %d frags", colorname(best), best->state.frags);
}

// expands the {tokens} in a configured message; unknown tokens are left as they are
static void expandmessage(char *out, const char *tmpl, clientinfo *passer = NULL, clientinfo *receiver = NULL)
{
    out[0] = '\0';
    for(const char *s = tmpl; *s;)
    {
        if(*s == '{')
        {
            const char *end = strchr(s, '}');
            if(end && end - s < 32)
            {
                string key, val;
                copystring(key, s + 1, end - s);
                val[0] = '\0';
                bool known = true;
                if(!strcmp(key, "map")) copystring(val, smapname);
                else if(!strcmp(key, "mode")) copystring(val, modename(gamemode));
                else if(!strcmp(key, "timeleft")) formatgametime(val, gamelimit - gamemillis);
                else if(!strcmp(key, "elapsed")) formatgametime(val, gamemillis);
                else if(!strcmp(key, "scores")) formatscores(val);
                else if(!strcmp(key, "passer") && passer) copystring(val, colorname(passer));
                else if(!strcmp(key, "receiver") && receiver) copystring(val, colorname(receiver));
                else known = false;
                if(known)
                {
                    concatstring(out, val, MAXSTRLEN);
                    s = end + 1;
                    continue;
                }
            }
        }
        size_t len = strlen(out);
        if(len + 1 >= MAXSTRLEN) break;
        out[len] = *s++;
        out[len + 1] = '\0';
    }
}

static void sendmessage(const char *tmpl, int cn = -1, clientinfo *passer = NULL, clientinfo *receiver = NULL)
{
    if(!tmpl[0]) return;
    string msg;
    expandmessage(msg, tmpl, passer, receiver);
    if(msg[0]) sendf(cn, 1, "ris", N_SERVMSG, msg);
}

// rugby.h provides these; the reminders mention rugby when it is on
static bool rugbyactive();
static void sendrugbyreminder(int cn);

static int reminderbase = 0;   // game length the reminders are measured against (fixed, so overtime doesn't retrigger them)
static int remindersdone = 0;  // bit 0: start-of-game rugby reminder, bits 1-3: quarter, half, three-quarter time

static const int STARTREMINDERDELAY = 3000; // give players a moment to load the map first

static void resetreminders()
{
    reminderbase = gamelimit;
    remindersdone = 0;
}

// called every server frame while the game clock runs
static void checkreminders()
{
    if(!smapname[0] || m_demo || interm) return;
    if(!(remindersdone & 1) && gamemillis >= STARTREMINDERDELAY)
    {
        remindersdone |= 1;
        if(rugbyactive()) sendrugbyreminder(-1);
    }
    if(!m_timed || reminderbase <= 0) return;
    static const char * const *messages[3] = { &quartertimemsg, &halftimemsg, &threequartertimemsg };
    loopi(3)
    {
        int bit = 2 << i;
        if(remindersdone & bit) continue;
        if(gamemillis < reminderbase / 4 * (i + 1)) break;
        remindersdone |= bit;
        if(!timereminders) continue;
        sendmessage(*messages[i]);
        if(rugbyactive()) sendrugbyreminder(-1);
        break; // at most one reminder per frame
    }
}
