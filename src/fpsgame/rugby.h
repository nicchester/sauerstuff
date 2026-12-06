// rugby.h: (modified) rugby mode for the flag modes.
//
// Included from server.cpp inside namespace server, after reminders.h.
//
// With "rugby 1" the player carrying a flag passes it to a teammate by hitting them with a
// direct-hit weapon (fist, shotgun, chaingun, rifle or pistol; rocket and grenade splash
// don't count). The hit does no damage. Works in ctf, insta ctf, efficiency ctf and the
// hold modes; protect modes are left alone because their flags work differently.
//
// Everything happens on the server: clients are told the flag was dropped and picked up,
// which unmodified clients already understand, so no client changes are needed. Because
// their client can't show that rugby is on, players are reminded by server messages.

static void rugbychanged();

VARF(rugby, 0, 0, 1, rugbychanged());
VAR(rugbycooldown, 0, 500, 10000); // ms before a flag can be passed straight back to the player who passed it
// C strings need the real colour code \f; in server-init.cfg the same is written ^f
SVAR(rugbypassmsg, "\f2{passer} passed the flag to {receiver}");
SVAR(rugbymsg, "\f6Rugby mode is on:\f7 shoot a teammate to pass them the flag");

static bool rugbymode() { return m_ctf && !m_protect; }

static bool rugbyactive() { return rugby && rugbymode() && smode == &ctfmode && smapname[0]; }

static void sendrugbyreminder(int cn) { sendmessage(rugbymsg, cn); }

// a player joined: remind them, unless the start-of-game reminder is still to come
static void rugbyconnected(clientinfo *ci)
{
    if(rugbyactive() && (remindersdone & 1)) sendrugbyreminder(ci->clientnum);
}

static void rugbychanged()
{
    // also runs while server-init.cfg is read at startup, when nobody is connected
    if(!smapname[0] || !rugbymode() || clients.empty()) return;
    if(rugby) sendrugbyreminder(-1);
    else sendservmsg("Rugby mode is off");
}

// a direct hit from shooter on target; returns true if rugby handled it (no damage is done)
static bool rugbyhit(clientinfo *shooter, clientinfo *target)
{
    if(!rugbyactive() || shooter == target || !isteam(shooter->team, target->team)) return false;
    if(ctfmode.carriedflag(shooter->clientnum) < 0) return false;
    // the carrier never hurts a teammate while rugby is on, even when the pass isn't allowed
    // (e.g. passing straight back within the cooldown), so a spray of pellets can't teamkill
    if(target->state.state == CS_ALIVE && ctfmode.passflag(shooter, target, rugbycooldown))
    {
        shooter->state.passes++;
        sendmessage(rugbypassmsg, -1, shooter, target);
        if(logevents) logoutf("pass: %s passed the flag to %s", logname(shooter), logname(target));
    }
    return true;
}
