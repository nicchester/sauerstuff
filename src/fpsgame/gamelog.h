// gamelog.h: (modified) game events and status for the server log.
//
// Included from server.cpp inside namespace server, after reminders.h and rugby.h.
// "logevents" (in server.cpp) controls how much is logged; flag events are logged in ctf.h.

static void loggamestart()
{
    if(!logevents || !smapname[0]) return;
    logoutf("game: %s on %s%s", modename(gamemode), smapname, rugbyactive() ? ", rugby on" : "");
}

static void logovertime()
{
    if(logevents) logoutf("game: tied, 2 minutes of overtime");
}

// orders the final scoreboard: flag modes by flags then frags, others by frags
static bool scoreboardbefore(clientinfo *a, clientinfo *b)
{
    if(m_ctf && a->state.flags != b->state.flags) return a->state.flags > b->state.flags;
    if(a->state.frags != b->state.frags) return a->state.frags > b->state.frags;
    return a->clientnum < b->clientnum;
}

static void loggameresult()
{
    if(!logevents || !smapname[0]) return;
    string result;
    if(m_teammode)
    {
        int good = currentteamscore("good"), evil = currentteamscore("evil");
        formatstring(result, "good %d : evil %d, %s", good, evil, good == evil ? "a draw" : (good > evil ? "good wins" : "evil wins"));
    }
    else
    {
        clientinfo *best = NULL;
        bool tied = false;
        loopv(clients)
        {
            clientinfo *ci = clients[i];
            if(ci->state.state == CS_SPECTATOR) continue;
            if(!best || ci->state.frags > best->state.frags) { best = ci; tied = false; }
            else if(ci->state.frags == best->state.frags) tied = true;
        }
        if(!best) copystring(result, "nobody played");
        else if(tied) formatstring(result, "a draw on %d frags", best->state.frags);
        else formatstring(result, "%s wins with %d frags", logname(best), best->state.frags);
    }
    logoutf("game over: %s on %s, %s", modename(gamemode), smapname, result);

    // final scoreboard, players and bots that took part
    vector<clientinfo *> board;
    loopv(clients) if(clients[i]->state.state != CS_SPECTATOR) board.add(clients[i]);
    for(int i = 1; i < board.length(); i++)
        for(int j = i; j > 0 && scoreboardbefore(board[j], board[j-1]); j--) swap(board[j], board[j-1]);
    bool showflags = m_ctf, showpasses = rugbyactive();
    loopv(board)
    {
        clientinfo *ci = board[i];
        string extra = "";
        if(showflags) concformatstring(extra, "  flags %d", ci->state.flags);
        if(showpasses) concformatstring(extra, "  passes %d", ci->state.passes);
        if(ci->state.teamkills) concformatstring(extra, "  teamkills %d", ci->state.teamkills);
        logoutf("  %2d. %-20s %-5s frags %3d  deaths %3d%s", i + 1, logname(ci), m_teammode ? ci->team : "", ci->state.frags, ci->state.deaths, extra);
    }
}

// the game part of the once-a-minute status line in the log (engine/server.cpp)
const char *statusline()
{
    static string line;
    if(!smapname[0]) { copystring(line, "no map"); return line; }
    copystring(line, smapname);
    concformatstring(line, ", %s", modename(gamemode));
    if(m_timed)
    {
        if(interm) concatstring(line, ", intermission");
        else { string t; formatgametime(t, gamelimit - gamemillis); concformatstring(line, ", %s left", t); }
    }
    if(m_teammode || clients.length())
    {
        string scores;
        formatscores(scores);
        concformatstring(line, ", %s", scores);
    }
    int players = 0, spectators = 0, numbots = 0;
    loopv(clients)
    {
        clientinfo *ci = clients[i];
        if(ci->state.aitype != AI_NONE) numbots++;
        else if(ci->state.state == CS_SPECTATOR) spectators++;
        else players++;
    }
    concformatstring(line, ", %d player%s", players, players == 1 ? "" : "s");
    if(spectators) concformatstring(line, " + %d spectator%s", spectators, spectators == 1 ? "" : "s");
    if(numbots) concformatstring(line, " + %d bot%s", numbots, numbots == 1 ? "" : "s");
    concformatstring(line, ", mastermode %s", mastermodename(mastermode));
    if(rugbyactive()) concatstring(line, ", rugby");
    if(gamepaused) concatstring(line, ", paused");
    return line;
}
