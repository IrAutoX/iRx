// clientgame.cpp: core game related stuff

#include "cube.h"
#include "bot/bot.h"
#include "discord_presence.h"
#include "killfeed.h"
#include "irxvoice.h"
#include "voicechat.h"
int nextmode = 0;   // nextmode becomes gamemode after next map load
VAR(gamemode, 1, 0, 0);
VARP(modeacronyms, 0, 1, 1);
int killstreak = 0;
int killstreaktime = 0;
flaginfo flaginfos[2];
entitystats_s clentstats;
mapdim_s clmapdims;     // min/max X/Y and delta X/Y and min/max Z

void mode(int *n)
{
    nextmode = *n;
}
COMMAND(mode, "i");

bool intermission = false;
int arenaintermission = 0;
int roundphase = ROUND_WAIT, roundwins[2] = {0, 0}, roundwinner = -1;
static int roundms = 0, roundupdated = 0;
int buypoints = BUY_START_POINTS;
static int buyrevision = 0;
static TeamRound offlineRound;
static bool offlineMatchExpired = false;
static bool jointeamqueued = false, offlineTeamChosen = false;
static int jointeamrequest = -1;
int roundplatebegin = -1;
int devicephase=DEVICE_IDLE, deviceactor=-1, devicepoint=-1, deviceprogress=0, devicetime=0, deviceupdated=0;
bool devicesites=false, deviceheld=false;
vec devicepositions[2];
static int devicenextsend=0;
void resetdevice()
{
    devicephase=DEVICE_IDLE; deviceactor=devicepoint=-1; deviceprogress=devicetime=0;
    devicesites=deviceheld=false; devicenextsend=deviceupdated=0;
}
int devicezone()
{
    if(!m_demolition || !devicesites || !player1 || player1->state!=CS_ALIVE) return -1;
    vec o=player1->o; o.z-=player1->eyeheight;
    int zone=-1; float radius=player1->team==TEAM_RVSF?DEVICE_NEAR:DEVICE_ZONE, best=radius+1;
    loopi(2)
    {
        vec s=devicepositions[i]; float dx=s.x-o.x,dy=s.y-o.y,dist=sqrtf(dx*dx+dy*dy);
        if(dist<=radius && dist<best && fabsf(s.z-o.z)<3) { zone=i; best=dist; }
    }
    return zone;
}
void updatedevice(int enabled,int phase,int actor,int site,int progress,int timer,const vec &a,const vec &b)
{
    if(!m_demolition || enabled<0 || enabled>1 || phase<DEVICE_IDLE || phase>DEVICE_BURST || site<-1 || site>1 || progress<0 || progress>1000 || timer<0 || timer>DEVICE_TIMER_MS) return;
    if(phase==DEVICE_BURST && devicephase!=DEVICE_BURST && site>=0 && enabled)
    {
        vec pos=site?b:a; pos.z+=.6f;
        particle_fireball(PART_FIREBALL,pos); particle_splash(PART_SPARK,90,600,pos);
        audiomgr.playsound(S_FEXPLODE,&pos);
    }
    devicephase=phase; deviceactor=actor; devicepoint=site; deviceprogress=progress;
    devicesites=enabled!=0; devicepositions[0]=a; devicepositions[1]=b; devicetime=timer; deviceupdated=lastmillis;
}
bool devicekey(bool down)
{
    if(!m_demolition) return false;
    if(!down)
    {
        if(deviceheld) addmsg(SV_DEVICEUSE,"rii",0,player1->lifesequence);
        deviceheld=false; return true;
    }
    if(!deviceheld && !menuvisible() && roundphase==ROUND_LIVE && devicezone()>=0)
    {
        bool red=player1->team==TEAM_CLA;
        if((red && devicephase==DEVICE_IDLE) || (!red && player1->team==TEAM_RVSF && devicephase==DEVICE_ARMED && devicezone()==devicepoint))
        {
            deviceheld=true; devicenextsend=0; player1->attacking=false;
        }
    }
    return true;
}
static void updatedeviceinput()
{
    if(!deviceheld) return;
    if(!m_demolition || roundphase!=ROUND_LIVE || player1->state!=CS_ALIVE || devicezone()<0 || menuvisible() ||
       devicephase==DEVICE_DEFUSED || devicephase==DEVICE_BURST || (devicephase==DEVICE_ARMED && player1->team==TEAM_CLA))
    { devicekey(false); return; }
    player1->attacking=false;
    if(lastmillis>=devicenextsend) { addmsg(SV_DEVICEUSE,"rii",1,player1->lifesequence); devicenextsend=lastmillis+150; }
}
bool deviceanim(playerent *d) { return m_demolition && roundphase==ROUND_LIVE && d && d->state==CS_ALIVE && (devicephase==DEVICE_PLANT || devicephase==DEVICE_DISARM) && d->clientnum==deviceactor; }
void renderdevice()
{
    if(!m_demolition || !devicesites) return;
    loopi(2)
    {
        vec pos=devicepositions[i]; pos.z+=.08f;
        rendermodel(i==0?"objective/site_a":"objective/site_b",ANIM_MAPMODEL,0,9,pos,0,0,0,0,0,NULL);
    }
    if(devicepoint>=0 && (devicephase==DEVICE_ARMED || devicephase==DEVICE_DISARM))
    {
        vec pos=devicepositions[devicepoint]; pos.z+=.15f;
        rendermodel("objective/device",ANIM_MAPMODEL,0,2,pos,0,0,0,0,0,NULL);
    }
}

void resetroundstate()
{
    resetdevice();
    closemenu("irx_team");
    jointeamqueued = false; offlineTeamChosen = false; jointeamrequest = -1;
    offlineRound.reset();
    offlineMatchExpired = false;
    roundplatebegin = -1;
    buypoints = BUY_START_POINTS;
    ++buyrevision;
    closemenu("irx_buy");
    roundphase = ROUND_WAIT;
    roundwins[0] = roundwins[1] = roundms = 0;
    roundwinner = -1;
    roundupdated = lastmillis;
}

int roundremaining()
{
    return max(0, roundms - max(0, lastmillis - roundupdated));
}

void updateroundstate(int phase, int a, int b, int remaining, int winner)
{
    if(!m_roundtdm || phase < ROUND_WAIT || phase > ROUND_START ||
        a < 0 || b < 0 || remaining < 0 || remaining > ROUND_DURATION ||
        winner < -1 || winner > 1) return;
    if(roundphase != phase || roundwins[0] != a || roundwins[1] != b) needscoresreorder = true;
    if(phase == ROUND_BREAK && roundphase != ROUND_BREAK)
    {
        closemenu("irx_buy");
        clearbounceents();
        showscores(false);
        if(player1) { player1->attacking = false; player1->weaponchanging = 0; }
        roundplatebegin = lastmillis;
        arenaintermission = lastmillis;
    }
    else if(phase != ROUND_BREAK)
    {
        arenaintermission = 0;
        roundplatebegin = -1;
        if(phase == ROUND_LIVE && roundphase == ROUND_START)
            hudoutf("NEW ROUND - FIGHT!");
    }
    roundphase = phase;
    roundwins[0] = a;
    roundwins[1] = b;
    roundms = remaining;
    roundupdated = lastmillis;
    roundwinner = winner;
}
struct serverstate servstate = { 0 };

playerent *player1 = newplayerent();          // our client
vector<playerent *> players;                  // other clients

int buyseconds()
{
    if(roundphase == ROUND_START) return BUY_WINDOW/1000;
    if(roundphase != ROUND_LIVE) return 0;
    return max(0, BUY_WINDOW - (ROUND_DURATION - roundremaining()) + 999)/1000;
}

static bool canbuy()
{
    return m_roundtdm && !intermission && team_isactive(player1->team) &&
        player1->state == CS_ALIVE && buywindow(roundphase, ROUND_DURATION - roundremaining());
}

void updatebuypoints(int points, int result, int item)
{
    if(!m_roundtdm || points < 0 || points > BUY_MAX_POINTS || result < BUY_SYNC || result > BUY_INVALID) return;
    buypoints = points;
    ++buyrevision;
    if(result == BUY_OK) hudoutf("Purchased %s | %d pts left", buyname(item), points);
    else if(result == BUY_FUNDS) hudoutf("Not enough points");
    else if(result == BUY_CLOSED) { hudoutf("Buy window closed"); closemenu("irx_buy"); }
    else if(result == BUY_FULL) hudoutf("Already equipped or full");
    else if(result == BUY_INVALID) hudoutf("Invalid purchase");
}

void equipboughtweapon(playerent *d, int selected)
{
    if(!d || !valid_weapon(selected) || !d->weapons[selected]) return;
    if(d->weaponsel && d->weaponsel->type == selected) return;
    d->attacking = false;
    d->weaponchanging = 0;
    d->weaponswitch(d->weapons[selected], d == player1);
    d->selectweapon(selected);
    d->nextweaponsel = d->weaponsel;
    // The acquired gun appears immediately and animates up into view.
    d->weaponchanging = max(1, lastmillis - weapon::weaponchangetime/2);
}
static int localpurchase(playerent *d, int item)
{
    int result = purchaseequipment(*d, d->offlineaccount, item);
    if(result == BUY_OK)
    {
        d->setprimary(d->primary);
        if(d == player1) equipboughtweapon(d, d->gunselect);
        else { d->selectweapon(d->gunselect); d->nextweaponsel = d->weaponsel; d->weaponchanging = 0; }
    }
    if(d == player1) updatebuypoints(d->offlineaccount.points, result, item);
    return result;
}

void requestbuy(int item)
{
    if(!canbuy() || !buyprice(item)) { hudoutf("Buy window closed"); return; }
    if(m_botround) localpurchase(player1, item);
    else addmsg(SV_BUY, "rii", item, player1->lifesequence);
}

void buyitem(int *item)
{
    requestbuy(*item);
    intret(-1); // keep panel open after an item is selected
}
COMMAND(buyitem, "i");

static bool __cdecl buyshopkey(void *menu, int code, bool down)
{
    if(!down) return false;
    if(code == SDLK_b) { closemenu("irx_buy"); return true; }
    if(code >= SDLK_1 && code <= SDLK_8)
    {
        int item = code - SDLK_1;
        menuselect(menu,item);
        requestbuy(item);
        return true;
    }
    return false;
}

void queueteamselect() { if(m_roundtdm && !watchingdemo) jointeamqueued = true; }
bool teamselectionrequired() { return m_botround ? !offlineTeamChosen : m_networkround && team_isspect(player1->team); }
void confirmteamselect(int team)
{
    if(team_isactive(team) && team == jointeamrequest)
    {
        jointeamrequest = -1;
        if(m_botround) offlineTeamChosen = true;
        closemenu("irx_team");
    }
}
void denyteamselect() { jointeamrequest = -1; }
void requestteamselect(int team)
{
    if(!m_roundtdm || !team_isactive(team)) return;
    if(team == player1->team)
    {
        if(m_botround) offlineTeamChosen = true;
        closemenu("irx_team"); return;
    }
    if(m_botround)
    {
        if(player1->state == CS_ALIVE) deathstate(player1);
        player1->team = team;
        player1->state = CS_DEAD;
        player1->attacking = false;
        player1->nocorpse = true;
        offlineTeamChosen = true;
        closemenu("irx_team");
        addmsg(SV_SWITCHTEAM, "ri", team);
        return;
    }
    if(jointeamrequest >= 0) return;
    jointeamrequest = team;
    addmsg(SV_SWITCHTEAM, "ri", team);
}
static bool __cdecl teamshopkey(void *, int code, bool down)
{
    if(!down) return false;
    if(code == SDLK_m) { if(!teamselectionrequired()) closemenu("irx_team"); return true; }
    if(code == SDLK_1 || code == SDLK_2) { requestteamselect(code == SDLK_1 ? TEAM_CLA : TEAM_RVSF); return true; }
    return false;
}
static void __cdecl refreshteamshop(void *menu, bool init)
{
    if(!init) return;
    menureset(menu);
    menuitemteam(menu, "Crime", TEAM_CLA);
    menuitemteam(menu, "Counter", TEAM_RVSF);
}
bool openteamshop()
{
    if(!m_roundtdm || watchingdemo) return false;
    closemenu("irx_buy");
    addmenu("irx_team", "iRx / SELECT SQUAD", true, refreshteamshop, teamshopkey);
    showmenu("irx_team", true);
    return true;
}
COMMANDF(irxteam, "", () { openteamshop(); });

static void __cdecl refreshbuyshop(void *menu, bool init)
{
    if(!init) return;
    menureset(menu);
    loopi(BUY_NUM)
    {
        defformatstring(line)("%d. %s\n%d pts", i+1, buyname(i), buyprice(i));
        const char *description = i <= BUY_ASSAULT ? "Equip primary weapon with ammunition" :
            (i == BUY_GRENADE ? "Up to two purchases per round" : (i == BUY_ARMOUR ? "Restore body armour to 100" : "Fill primary and pistol reserves"));
        menuitembuy(menu, line, i, description);
    }
}

bool openbuyshop()
{
    if(!m_roundtdm) return false;
    if(!canbuy()) { hudoutf("Buy only after spawn during the purchase window"); return true; }
    addmenu("irx_buy", "iRx / EQUIPMENT TERMINAL", true, refreshbuyshop, buyshopkey);
    showmenu("irx_buy");
    return true;
}
COMMANDF(buymenu, "", (void) { openbuyshop(); });

int lastmillis = 0, totalmillis = 0, skipmillis = 0;
int lasthit = 0;
int curtime = 0;
string clientmap = "";
int spawnpermission = SP_WRONGMAP;
int ispaused = 0;

char *getclientmap() { return clientmap; }

int getclientmode() { return gamemode; }

extern bool sendmapidenttoserver;

void setskin(playerent *pl, int skin, int team)
{
    if(!pl) return;
    pl->setskin(team, skin);
}

bool duplicatename(playerent *d, char *name = NULL)
{
    if(!name) name = d->name;
    if(d!=player1 && !strcmp(name, player1->name) && !watchingdemo) return true;
    if(!strcmp(name, "you")) return true;
    loopv(players) if(players[i] && d!=players[i] && !strcmp(name, players[i]->name)) return true;
    return false;
}

char *colorname(playerent *d, char *name, const char *prefix)
{
    if(!name) name = d->name;
    bool isdname = duplicatename(d, name);
    if(name[0] && !isdname && !getigraph(name + 1)) return name;
    static string cname[4];
    string cnum = "";
    static int num = 0;
    num = (num + 1) % 4;
    if(!name[0] || isdname) formatstring(cnum)(" \f6(%d)", d->clientnum);
    formatstring(cname[num])("%s%s\fs%s\fr", prefix, name, cnum);
    return cname[num];
}

char *colorping(int ping)
{
    static string cping;
    formatstring(cping)("\fs\f%d%d\fr", ping <= 500 ? 0 : ping <= 1000 ? 2 : 3, ping);
    return cping;
}

char *colorpj(int pj)
{
    static string cpj;
    formatstring(cpj)("\fs\f%d%d\fr", pj <= 90 ? 0 : pj <= 170 ? 2 : 3, pj);
    return cpj;
}

const char *highlight(const char *text)
{
    static char result[MAXTRANS + 10];
    const char *marker = getalias("HIGHLIGHT"), *sep = " ,;:!\"'";
    if(!marker || !strstr(text, player1->name)) return text;
    defformatstring(subst)("\fs%s%s\fr", marker, player1->name);
    char *temp = newstring(text);
    char *b, *s = strtok_r(temp, sep, &b), *l = temp, *c, *r = result;
    result[0] = '\0';
    while(s)
    {
        if(!strcmp(s, player1->name))
        {
            if(MAXTRANS - strlen(result) > strlen(subst) + (s - l))
            {
                for(c = l; c < s; c++) *r++ = text[c - temp];
                *r = '\0';
                strcat(r, subst);
            }
            l = s + strlen(s);
        }
        s = strtok_r(NULL, sep, &b);
    }
    if(MAXTRANS - strlen(result) > strlen(text) - (l - temp)) strcat(result, text + (l - temp));
    delete[] temp;
    return *result ? result : text;
}

void ignore(int *cn)
{
    playerent *d = getclient(*cn);
    if(d && d != player1) d->ignored = true;
}
COMMAND(ignore, "i");

void listignored()
{
    string pl;
    pl[0] = '\0';
    loopv(players) if(players[i] && players[i]->ignored) concatformatstring(pl, ", %s", colorname(players[i]));
    if(*pl) conoutf("ignored players: %s", pl + 2);
    else conoutf("no players are ignored");
}
COMMAND(listignored, "");

void clearignored(int *cn)
{
    loopv(players) if(players[i] && (*cn < 0 || *cn == i)) players[i]->ignored = false;
}
COMMAND(clearignored, "i");

void muteplayer(int *cn)
{
    playerent *d = getclient(*cn);
    if(d && d != player1) d->muted = true;
}
COMMAND(muteplayer, "i");

void listmuted()
{
    string pl;
    pl[0] = '\0';
    loopv(players) if(players[i] && players[i]->muted) concatformatstring(pl, ", %s", colorname(players[i]));
    if(*pl) conoutf("muted players: %s", pl + 2);
    else conoutf("no players are muted");
}
COMMAND(listmuted, "");

void clearmuted(char *cn)
{
    loopv(players) if(players[i] && (*cn < 0 || *cn == i)) players[i]->muted = false;
}
COMMAND(clearmuted, "i");

void newname(const char *name)
{
    if(name[0])
    {
        string tmpname;
        filtertext(tmpname, name, FTXT__PLAYERNAME, MAXNAMELEN);
        exechook(HOOK_SP, "onNameChange", "%d \"%s\"", player1->clientnum, tmpname);
        copystring(player1->name, tmpname);//12345678901234//
        if(!player1->name[0]) copystring(player1->name, "unarmed");
        updateclientname(player1);
        addmsg(SV_SWITCHNAME, "rs", player1->name);
    }
    else conoutf("your name is: %s", player1->name);
}
COMMANDN(name, newname, "s");

SVARFF(curname, { curname = exchangestr(curname, player1->name); }, {} );

int teamatoi(const char *name)
{
    return getlistindex(name, teamnames, true, -1);
}

void newteam(char *name)
{
    if(*name)
    {
        int nt = teamatoi(name);
        if(nt == player1->team) return; // same team
        if(!team_isvalid(nt)) { conoutf("\f3\"%s\" is not a valid team name or number", name); return; }
        if(player1->state == CS_EDITING) conoutf("you can't change team while editing");
        else addmsg(SV_SWITCHTEAM, "ri", nt);
    }
    else conoutf("your team is: %s", team_string(player1->team));
}
COMMANDN(team, newteam, "s");

void benchme()
{
    if(team_isactive(player1->team) && servstate.mastermode == MM_MATCH)
        addmsg(SV_SWITCHTEAM, "ri", team_tospec(player1->team));
}
COMMAND(benchme, "");

int _setskin(int s, int t)
{
    setskin(player1, s, t);
    addmsg(SV_SWITCHSKIN, "rii", player1->skin(0), player1->skin(1));
    return player1->skin(t);
}

COMMANDF(skin_cla, "i", (int *s) { intret(_setskin(*s, TEAM_CLA)); });
COMMANDF(skin_rvsf, "i", (int *s) { intret(_setskin(*s, TEAM_RVSF)); });
COMMANDF(skin, "i", (int *s) { intret(_setskin(*s, player1->team)); });

void curmodeattr(char *attr)
{
    if(!strcmp(attr, "team")) { intret(m_teammode); return; }
    else if(!strcmp(attr, "arena")) { intret(m_arena); return; }
    else if(!strcmp(attr, "flag")) { intret(m_flags_); return; }
    else if(!strcmp(attr, "bot")) { intret(m_botmode); return; }
    intret(0);
}
COMMAND(curmodeattr, "s");

COMMANDF(isclient, "i", (int *cn) { intret(getclient(*cn) != NULL ? 1 : 0); } );
COMMANDF(curmastermode, "", (void) { intret(servstate.mastermode); });
COMMANDF(curautoteam, "", (void) { intret(servstate.autoteam); });
COMMANDF(curpausemode, "", (void) { intret(ispaused); });
COMMANDF(curmap, "", (void) { result(behindpath(getclientmap())); });
COMMANDF(curplayers, "", (void) { intret(players.length() + 1); });
VARP(showscoresondeath, 0, 1, 1);
VARP(autoscreenshot, 0, 0, 1);

void stopdemo()
{
    if(watchingdemo) enddemoplayback();
    else conoutf("not playing a demo");
}
COMMAND(stopdemo, "");

// macros for playerinfo() & teaminfo(). Use this to replace pstats_xxx ?
#define ATTR_INT(name, attribute)    if(!strcmp(attr, #name)) { intret(attribute); return; }
#define ATTR_FLOAT(name, attribute)  if(!strcmp(attr, #name)) { floatret(attribute); return; }
#define ATTR_STR(name, attribute)    if(!strcmp(attr, #name)) { result(attribute); return; }

void playerinfo(int *cn, const char *attr)
{
    if(!*attr || !attr) return;

    int clientnum = *cn; // get player clientnum
    playerent *p = clientnum < 0 ? player1 : getclient(clientnum);
    if(!p)
    {
        if(!m_botmode && multiplayer(NULL)) // bot clientnums are still glitchy, causing this message to sometimes appear in offline/singleplayer when it shouldn't??? -Bukz 2012may
            conoutf("invalid clientnum cn: %d attr: %s", clientnum, attr);
        return;
    }

    if(p == player1)
    {
        ATTR_INT(magcontent, p->weaponsel->mag);
        ATTR_INT(ammo, p->weaponsel->ammo);
        ATTR_INT(primary, p->primary);
        ATTR_INT(curweapon, p->weaponsel->type);
        ATTR_INT(nextprimary, p->nextprimary);
    }

    if(p == player1
        || (team_base(p->team) == team_base(player1->team) && m_teammode)
        || player1->team == TEAM_SPECT
        || m_coop)
    {
        ATTR_INT(health, p->health);
        ATTR_INT(armour, p->armour);
        ATTR_INT(attacking, p->attacking);
        ATTR_INT(scoping, p->scoping);
        ATTR_FLOAT(x, p->o.x);
        ATTR_FLOAT(y, p->o.y);
        ATTR_FLOAT(z, p->o.z);
    }
    ATTR_STR(name, p->name);
    ATTR_INT(team, p->team);
    ATTR_INT(ping, p->ping);
    ATTR_INT(pj, p->plag);
    ATTR_INT(state, p->state);
    ATTR_INT(role, p->clientrole);
    ATTR_INT(frags, p->frags);
    ATTR_INT(flags, p->flagscore);
    ATTR_INT(deaths, p->deaths);
    ATTR_INT(tks, p->tks);
    ATTR_INT(alive, p->state == CS_ALIVE ? 1 : 0);
    ATTR_INT(spect, p->team == TEAM_SPECT || p->spectatemode == SM_FLY ? 1 : 0);
    ATTR_INT(cn, p->clientnum); // only useful to get player1's client number.
    ATTR_INT(skin_cla, p->skin(TEAM_CLA));
    ATTR_INT(skin_rvsf, p->skin(TEAM_RVSF));
    ATTR_INT(skin, p->skin(player1->team));

    string addrstr;
    iptoa(p->address, addrstr);
    ATTR_STR(ip, addrstr);

    conoutf("invalid attribute: %s", attr);
}

void playerinfolocal(const char *attr)
{
    int cn = -1;
    playerinfo(&cn, attr);
}

COMMANDN(player, playerinfo, "is");
COMMANDN(player1, playerinfolocal, "s");

void teaminfo(const char *team, const char *attr)
{
    if(!team || !attr || !m_teammode) return;
    int t = teamatoi(team); // get player clientnum
    if(!team_isactive(t))
    {
        conoutf("invalid team: %s", team);
        return;
    }
    int t_flags = 0;
    int t_frags = 0;
    int t_deaths = 0;

    string teammembers = "";

    loopv(players) if(players[i] && players[i]->team == t)
    {
        t_frags += players[i]->frags;
        t_deaths += players[i]->deaths;
        t_flags += players[i]->flagscore;
        concatformatstring(teammembers, "%d ", players[i]->clientnum);
    }

    loopv(discscores) if(discscores[i].team == t)
    {
        t_frags += discscores[i].frags;
        t_deaths += discscores[i].deaths;
        t_flags += discscores[i].flags;
    }

    if(player1->team == t)
    {
        t_frags += player1->frags;
        t_deaths += player1->deaths;
        t_flags += player1->flagscore;
        concatformatstring(teammembers, "%d ", player1->clientnum);
    }

    ATTR_INT(flags, t_flags);
    ATTR_INT(frags, t_frags);
    ATTR_INT(deaths, t_deaths);
    ATTR_STR(name, team_string(t));
    ATTR_STR(players, teammembers);
    conoutf("invalid attribute: %s", attr);
}

COMMAND(teaminfo, "ss");

const char *currentserver(int i) // [client version]
{
    static string curSRVinfo;
    // using the curpeer directly we can get the info of our currently connected server
    string r;
    r[0] = '\0';
    if(curpeer)
    {
        switch(i)
        {
            case 1: // IP
            {
                uchar *ip = (uchar *)&curpeer->address.host;
                formatstring(r)("%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
                break;
            }
            case 2: // HOST
            {
                char hn[1024];
                formatstring(r)("%s", (enet_address_get_host(&curpeer->address, hn, sizeof(hn))==0) ? hn : "unknown");
                break;
            }
            case 3: // PORT
            {
                formatstring(r)("%d", curpeer->address.port);
                break;
            }
            case 4: // STATE
            {
                const char *statenames[] =
                {
                    "disconnected",
                    "connecting",
                    "acknowledging connect",
                    "connection pending",
                    "connection succeeded",
                    "connected",
                    "disconnect later",
                    "disconnecting",
                    "acknowledging disconnect",
                    "zombie"
                };
                if(curpeer->state>=0 && curpeer->state<int(sizeof(statenames)/sizeof(statenames[0])))
                    copystring(r, statenames[curpeer->state]);
                break; // 5 == Connected (compare ../enet/include/enet/enet.h +165)
            }
            // CAUTION: the following are only filled if the serverbrowser was used or the scoreboard shown
            // SERVERNAME
            case 5: { serverinfo *si = getconnectedserverinfo(); if(si) copystring(r, si->name); break; }
            // DESCRIPTION (3)
            case 6: { serverinfo *si = getconnectedserverinfo(); if(si) copystring(r, si->sdesc); break; }
            case 7: { serverinfo *si = getconnectedserverinfo(); if(si) copystring(r, si->description); break; }
            // CAUTION: the following is only the last full-description _seen_ in the serverbrowser!
            case 8: { serverinfo *si = getconnectedserverinfo(); if(si) copystring(r, si->full); break; }
            // just IP & PORT as default response - always available, no lookup-delay either
             default:
            {
                uchar *ip = (uchar *)&curpeer->address.host;
                formatstring(r)("%d.%d.%d.%d %d", ip[0], ip[1], ip[2], ip[3], curpeer->address.port);
                break;
            }
        }
    }
    copystring(curSRVinfo, r);
    return curSRVinfo;
}

COMMANDF(curserver, "i", (int *i) { result(currentserver(*i)); });

COMMANDF(getmode, "i", (int *acr) { result(modestr(gamemode, *acr != 0)); });
bool IsDiscordInGame()
{
    if(curpeer && curpeer->state == ENET_PEER_STATE_CONNECTED)
        return true;

    return false;
}
void deathstate(playerent *pl)
{
    pl->state = CS_DEAD;
    pl->spectatemode = SM_DEATHCAM;
    pl->lastdeath = pl->lastpain = lastmillis;
    pl->move = pl->strafe = 0;
    pl->pitch = pl->roll = pl->movroll = pl->effroll = 0;
    pl->attacking = false;
    if(pl->weaponsel) pl->weaponsel->onownerdies();
    pl->weaponchanging = 0;
    pl->nextweaponsel = pl->weaponsel;

    if(pl==player1)
    {
        if(showscoresondeath) showscores(true);
        setscope(false);
        if(editmode) toggleedit(true);
        if(pl->team == TEAM_SPECT) spectatemode(SM_FLY);
        else if(team_isspect(pl->team)) spectatemode(SM_FOLLOW1ST);
        if(pl->spectatemode == SM_DEATHCAM) addmsg(SV_SPECTCN, "ri", (player1->followplayercn = FPCN_DEATHCAM));
    }
    else pl->resetinterp();
}

void spawnstate(playerent *d)              // reset player state not persistent accross spawns
{
    d->respawn();
    d->spawnstate(gamemode);
    if(d==player1)
    {
        setscope(false);
    }
    if(d->deaths==0) d->resetstats();
}

playerent *newplayerent()                 // create a new blank player
{
    playerent *d = new playerent;
    d->lastupdate = totalmillis;
    setskin(d, rnd(6));
    weapon::equipplayer(d); // flowtron : avoid overwriting d->spawnstate(gamemode) stuff from the following line (this used to be called afterwards)
    spawnstate(d);
    return d;
}

botent *newbotent()                 // create a new blank player
{
    botent *d = new botent;
    d->lastupdate = totalmillis;
    setskin(d, rnd(6));
    weapon::equipplayer(d);
    spawnstate(d); // move like above
    int nextcn = 0;
    bool lukin = true;
    while(lukin)
    {
        bool used = nextcn==getclientnum();
        loopv(players) if(!used && players[i]) if(players[i]->clientnum==nextcn) used = true;
        if(!used) lukin = false; else nextcn++;
    }
    loopv(players) if(i!=getclientnum() && !players[i])
    {
        players[i] = d;
        d->clientnum = nextcn;
        return d;
    }
    if(players.length()==getclientnum()) players.add(NULL);
    d->clientnum = nextcn;
    players.add(d);
    return d;
}

void freebotent(botent *d)
{
    loopv(players) if(players[i]==d)
    {
        DELETEP(players[i]);
        players.remove(i);
    }
}

VAR(lastpm, 1, -1, 0);
void zapplayer(playerent *&d)
{
    if(d && d->clientnum == lastpm) lastpm = -1;
    if(d == (playerent *)camera1) resetcamera();
    DELETEP(d);
}

void movelocalplayer()
{
    if((deviceheld || ispaused || (m_roundtdm && roundphase != ROUND_LIVE)) && player1->state == CS_ALIVE) return;
    if(!player1->allowmove())
    {
        if(lastmillis-player1->lastpain<2000)
        {
            player1->move = player1->strafe = 0;
            moveplayer(player1, 10, false);
        }
    }
    else if(!intermission)
    {
        moveplayer(player1, 10, true);
        checkitems(player1);
    }
}

// use physics to extrapolate player position
VARP(smoothmove, 0, 75, 100);
VARP(smoothdist, 0, 8, 16);

void predictplayer(playerent *d, bool move)
{
    d->o = d->newpos;
    d->o.z += d->eyeheight;
    d->yaw = d->newyaw;
    d->pitch = d->newpitch;
    if(move)
    {
        moveplayer(d, 1, false);
        d->newpos = d->o;
        d->newpos.z -= d->eyeheight;
    }
    float k = 1.0f - float(lastmillis - d->smoothmillis)/smoothmove;
    if(k>0)
    {
        d->o.add(vec(d->deltapos).mul(k));
        d->yaw += d->deltayaw*k;
        if(d->yaw<0) d->yaw += 360;
        else if(d->yaw>=360) d->yaw -= 360;
        d->pitch += d->deltapitch*k;
    }
}

void moveotherplayers()
{
    loopv(players) if(players[i] && players[i]->type==ENT_PLAYER)
    {
        playerent *d = players[i];
        const int lagtime = totalmillis-d->lastupdate;
        if(!lagtime || intermission || ispaused) continue;
        else if(lagtime>1000 && d->state==CS_ALIVE)
        {
            d->state = CS_LAGGED;
            continue;
        }
        if(d->state==CS_ALIVE || d->state==CS_EDITING)
        {
            if(smoothmove && d->smoothmillis>0) predictplayer(d, true);
            else moveplayer(d, 1, false);
        }
        else if(d->state==CS_DEAD && lastmillis-d->lastpain<2000) moveplayer(d, 1, true);
    }
}


bool showhudtimer(int maxsecs, int startmillis, const char *msg, bool flash)
{
    static string str = "";
    static int tickstart = 0, curticks = -1, maxticks = -1;
    int nextticks = (lastmillis - startmillis) / 200;
    if(tickstart!=startmillis || maxticks != 5*maxsecs)
    {
        tickstart = startmillis;
        maxticks = 5*maxsecs;
        curticks = -1;
        copystring(str, "\f3");
    }
    if(curticks >= maxticks) return false;
    nextticks = min(nextticks, maxticks);
    while(curticks < nextticks)
    {
        if(++curticks%5) concatstring(str, ".");
        else
        {
            defformatstring(sec)("%d", maxsecs - (curticks/5));
            concatstring(str, sec);
        }
    }
    if(nextticks < maxticks) hudeditf(HUDMSG_TIMER|HUDMSG_OVERWRITE, "%s", flash ? str : str+2);
    else hudeditf(HUDMSG_TIMER, "%s", msg);
    return true;
}

int lastspawnattempt = 0;

void showrespawntimer()
{
    if(intermission || ispaused || spawnpermission > SP_OK_NUM) return;
    if(m_roundtdm) return; // the authoritative countdown and result are in the round HUD
    if(m_arena)
    {
        if(!arenaintermission) return;
        showhudtimer(5, arenaintermission, "FIGHT!", lastspawnattempt >= arenaintermission && lastmillis < lastspawnattempt+100);
    }
    else if(player1->state==CS_DEAD && m_flags_ && (!player1->isspectating() || player1->spectatemode==SM_DEATHCAM))
    {
        int secs = 5;
        showhudtimer(secs, player1->lastdeath, "READY!", lastspawnattempt >= arenaintermission && lastmillis < lastspawnattempt+100);
    }
}

struct scriptsleep { int wait, millis; char *cmd; bool persist; };
vector<scriptsleep> sleeps;
sl_semaphore *sleepssemaphore = new sl_semaphore(1, NULL);    // guard the sleeps-vector with a semaphore, so we can add sleeps from other threads

void addsleep(int msec, const char *cmd, bool persist)
{
    sleepssemaphore->wait();
    scriptsleep &s = sleeps.add();
    s.wait = max(msec, 1);
    s.millis = lastmillis;
    s.cmd = newstring(cmd);
    s.persist = persist;
    sleepssemaphore->post();
}

void addsleep_(int *msec, char *cmd, int *persist)
{
    addsleep(*msec, cmd, *persist != 0);
}
COMMANDN(sleep, addsleep_, "isi");

void resetsleep(bool force)
{
    sleepssemaphore->wait();
    loopvrev(sleeps) if(!sleeps[i].persist || force)
    {
        DELSTRING(sleeps[i].cmd);
        sleeps.remove(i);
    }
    sleepssemaphore->post();
}

COMMANDF(resetsleeps, "", (void) { resetsleep(true); });

static void offlineroundcheck();

void updateworld(int curtime, int lastmillis)        // main game update loop
{
    // process command sleeps
    sleepssemaphore->wait();
    loopv(sleeps)
    {
        if(lastmillis - sleeps[i].millis >= sleeps[i].wait)
        {
            char *cmd = sleeps[i].cmd;
            sleeps[i].cmd = NULL;
            sleeps.remove(i--);
            sleepssemaphore->post();
            execute(cmd);
            delete[] cmd;
            sleepssemaphore->wait();
        }
    }
    sleepssemaphore->post();

    syncentchanges();
    physicsframe();
    if(!m_roundtdm || roundphase == ROUND_LIVE || roundphase == ROUND_START) checkweaponstate();
    updatedeviceinput();
    if(!deviceheld && getclientnum()>=0 && (!m_roundtdm || roundphase == ROUND_LIVE)) shoot(player1, worldpos);     // only shoot when connected to server
    if(!m_roundtdm || roundphase == ROUND_LIVE) movebounceents();
    moveotherplayers();
    gets2c();
    extern bool localwrongmap;
    if(jointeamqueued && m_roundtdm && !watchingdemo && (m_botround || (multiplayer(NULL) && !localwrongmap)))
    {
        jointeamqueued = false;
        if(teamselectionrequired()) openteamshop();
    }
    if(m_roundtdm && !canbuy()) closemenu("irx_buy");
    showrespawntimer();

    // Added by Rick: let bots think
    if(m_botmode) BotManager.Think();
    if(m_botround) offlineroundcheck();

    movelocalplayer();
    voicechat_update();
    c2sinfo(player1);   // do this last, to reduce the effective frame lag
}

#define SECURESPAWNDIST 15
int spawncycle = -1;
int fixspawn = 2;

// returns -1 for a free place, else dist to the nearest enemy
float nearestenemy(vec place, int team)
{
    float nearestenemydist = -1;
    loopv(players)
    {
        playerent *other = players[i];
        if(!other || isteam(team, other->team)) continue;
        float dist = place.dist(other->o);
        if(dist < nearestenemydist || nearestenemydist == -1) nearestenemydist = dist;
    }
    if(nearestenemydist >= SECURESPAWNDIST || nearestenemydist < 0) return -1;
    else return nearestenemydist;
}

void gotoplayerstart(playerent *d, entity *e)
{
    d->o.x = e->x;
    d->o.y = e->y;
    d->o.z = e->z;
    d->yaw = float(e->attr1) / ENTSCALE10;
    d->pitch = 0;
    d->roll = d->movroll = d->effroll = 0;
}

void findplayerstart(playerent *d, bool mapcenter, int arenaspawn)
{
    int r = fixspawn-->0 ? 4 : rnd(10)+1;
    entity *e = NULL;
    if(!mapcenter)
    {
        int type = m_teammode ? team_base(d->team) : 100;
        if(m_arena && arenaspawn >= 0)
        {
            int x = -1;
            loopi(arenaspawn + 1) x = findentity(PLAYERSTART, x+1, type);
            if(x >= 0) e = &ents[x];
        }
        else if((m_teammode || m_arena) && !m_ktf) // ktf uses ffa spawns
        {
            loopi(r) spawncycle = findentity(PLAYERSTART, spawncycle+1, type);
            if(spawncycle >= 0) e = &ents[spawncycle];
        }
        else
        {
            float bestdist = -1;

            loopi(r)
            {
                spawncycle = clentstats.hasffaspawns ? findentity(PLAYERSTART, spawncycle+1, 100) : findentity(PLAYERSTART, spawncycle+1); // if not enough ffa-spawns are available, use all
                if(spawncycle < 0) continue;
                float dist = nearestenemy(vec(ents[spawncycle].x, ents[spawncycle].y, ents[spawncycle].z), d->team);
                if(!e || dist < 0 || (bestdist >= 0 && dist > bestdist)) { e = &ents[spawncycle]; bestdist = dist; }
            }
        }
    }

    if(e)
    {
        gotoplayerstart(d, e);
    }
    else
    {
        d->o.x = d->o.y = (float)ssize/2;
        d->o.z = 4;
    }
    entinmap(d);
    exechook(HOOK_SP, "onSpawn", "%d", d->clientnum);
}

void spawnplayer(playerent *d)
{
    d->respawn();
    d->spawnstate(gamemode);
    d->state = (d==player1 && editmode) ? CS_EDITING : CS_ALIVE;
    findplayerstart(d);
}

// Bot matches use the same elimination timing and buy account rules, but all
// participants live in this process, so no network spawn acknowledgement is needed.
static void publishoffline()
{
    updateroundstate(offlineRound.phase, offlineRound.wins[0], offlineRound.wins[1],
        offlineRound.remaining(lastmillis), offlineRound.winner);
}
static void offlineparticipant(playerent *d, int *present, int *alive)
{
    if(!d || !team_isactive(d->team)) return;
    ++present[d->team];
    if(d->state == CS_ALIVE) ++alive[d->team];
}
static void offlineroundcheck()
{
    if(!m_botround || !offlineTeamChosen || !team_isactive(player1->team) || intermission || editmode || ispaused) return;
    TeamRound &r = offlineRound;
    const int now = lastmillis;
    int present[2] = {0,0}, alive[2] = {0,0};
    offlineparticipant(player1, present, alive);
    loopv(bots) offlineparticipant(bots[i], present, alive);
    if(r.phase == ROUND_LIVE)
    {
        if(r.resolve(now, alive[0], alive[1]))
        {
            loopi(bots.length()+1)
            {
                playerent *d = i ? static_cast<playerent *>(bots[i-1]) : player1;
                if(d && team_isactive(d->team))
                    d->offlineaccount.credit(r.winner < 0 ? BUY_DRAW_REWARD : (d->team == r.winner ? BUY_WIN_REWARD : BUY_LOSS_REWARD));
            }
            updatebuypoints(player1->offlineaccount.points, BUY_SYNC, -1);
            player1->attacking = false;
            publishoffline();
        }
    }
    else if(r.phase == ROUND_START)
    {
        if(r.ready(now, 0, alive[0], alive[1])) { r.fight(now); publishoffline(); }
        else if(now >= r.deadline) { r.wait(now + ROUND_DELAY); publishoffline(); }
    }
    else if(now >= r.deadline)
    {
        if(offlineMatchExpired)
        {
            intermission = true;
            showscores(true);
            player1->attacking = false;
            return;
        }
        // If a solo player added only friendly bots, provide one opponent.
        if((!present[0] || !present[1]) && present[0]+present[1] >= 2)
        {
            int from = present[0] ? 0 : 1;
            loopv(bots) if(bots[i] && bots[i]->team == from)
            {
                bots[i]->team = from ^ 1;
                --present[from]; ++present[from ^ 1]; break;
            }
        }
        if(r.canStart(now, now+1, present[0], present[1]))
        {
            bool completed = r.phase == ROUND_BREAK;
            r.begin(now);
            clearbounceents();
            closemenu("irx_buy");
            RoundCarry owncarry;
            owncarry.capture(*player1, player1->state == CS_ALIVE && completed);
            vector<RoundCarry> carry;
            loopv(bots)
            {
                RoundCarry &c = carry.add();
                if(bots[i]) c.capture(*bots[i], bots[i]->state == CS_ALIVE && completed);
            }
            // Retire the entire old roster before selecting any new spawn.
            if(team_isactive(player1->team)) player1->state = CS_DEAD;
            loopv(bots) if(bots[i]) bots[i]->state = CS_DEAD;
            spawncycle = -1;
            if(team_isactive(player1->team))
            {
                showscores(false); setscope(false); lasthit = 0;
                spawnplayer(player1); ++player1->lifesequence;
                owncarry.restore(*player1);
                player1->setprimary(player1->primary); player1->selectweapon(player1->gunselect);
                player1->nextweaponsel = player1->weaponsel;
                player1->offlineaccount.round();
            }
            loopv(bots) if(bots[i] && bots[i]->pBot && team_isactive(bots[i]->team))
            {
                botent *d = bots[i];
                d->pBot->Spawn(); ++d->lifesequence; d->offlineaccount.round();
                carry[i].restore(*d); d->setprimary(d->primary); d->selectweapon(d->gunselect);
                d->nextweaponsel = d->weaponsel;
                // Bots purchase only when they did not retain a usable primary.
                if(d->primary == GUN_PISTOL)
                {
                    int preferred = rnd(5);
                    if(localpurchase(d, preferred) != BUY_OK) localpurchase(d, BUY_SHOTGUN);
                }
                if(d->offlineaccount.points >= buyprice(BUY_ARMOUR)) localpurchase(d, BUY_ARMOUR);
                if(d->offlineaccount.points >= 500) localpurchase(d, BUY_GRENADE);
                d->selectweapon(d->primary); d->nextweaponsel = d->weaponsel;
            }
            updatebuypoints(player1->offlineaccount.points, BUY_SYNC, -1);
            publishoffline();
        }
        else if(r.phase == ROUND_BREAK) { r.wait(); publishoffline(); }
    }
    // Round state is published at each transition above. Re-publishing it every
    // frame needlessly refreshes HUD state and adds work during round changes.
}

void respawnself()
{
    if(m_botround)
    {
        if(!offlineTeamChosen) queueteamselect();
        return;
    }
    // Round participants are spawned by the server, not by the attack key.
    if(m_roundtdm && team_isactive(player1->team)) return;
    if( m_mp(gamemode) ) addmsg(SV_TRYSPAWN, "r");
    else
    {
        if(team_isspect(player1->team))
        {
            addmsg(SV_SWITCHTEAM, "ri", m_teammode ? teamatoi(BotManager.GetBotTeam()) : rnd(2));
        }
        showscores(false);
        setscope(false);
        lasthit = 0;
        spawnplayer(player1);
        player1->lifesequence++;
        player1->weaponswitch(player1->primweap);
        player1->weaponchanging -= player1->weapons[player1->gunselect]->weaponchangetime/2; // 2011jan16:ft: for a little no-shoot after spawn
    }
}

inline const char * spawn_message()
{
    if (spawnpermission == SP_WRONGMAP)
    {
        // Don't use "/n" within these messages. If you do, the words won't align to the middle of the screen.
        if (securemapcheck(getclientmap()))
        return "3The server will NOT allow spawning or getmap!";   // Also see client.cpp which has a conoutf message
        else return "3You must be on the correct map to spawn. Type /getmap to download it.";
    }
    else if (m_coop) return "3Type /getmap or send a map and vote for it to start co-op edit.";
    else if (multiplayer(NULL)) return "4Sabor Bash. \f2Feshar Nakhor Azizam!";
    else return ""; // theres no waiting for permission in sp
    // Despite its many glaring (and occasionally fatal) inaccuracies, IrAutoX itself has outsold the
    // Encyclopedia Galactica because it is slightly cheaper, and because it has the words "Don't Panic"
    // in large, friendly letters.
}

int waiting_permission = 0;

bool tryrespawn()
{
    if(spawnpermission > SP_OK_NUM)
    {
        hudeditf(HUDMSG_TIMER, "\f%s", spawn_message());
    }
    else if(player1->state==CS_DEAD || player1->state==CS_SPECTATE)
    {
        if(team_isspect(player1->team))
        {
            respawnself();
            return true;
        }
        else
        {
            int respawnmillis = player1->lastdeath + (m_arena ? 0 : (m_flags_ ? 5000 : 2000));
            if(lastmillis>respawnmillis)
            {
                player1->attacking = false;
                if(m_arena)
                {
                    if(!arenaintermission) hudeditf(HUDMSG_TIMER, "Ta Round Badi Sabor Bashid...");
                    else lastspawnattempt = lastmillis;
                    return false;
                }
                if (lastmillis > waiting_permission)
                {
                    waiting_permission = lastmillis + 1000;
                    respawnself();
                }
                else hudeditf(HUDMSG_TIMER, "\f%s", spawn_message());
                return true;
            }
            else lastspawnattempt = lastmillis;
        }
    }
    return false;
}

VARP(hitsound, 0, 0, 2);

// client kill messages
void setkillmessage(const char *gun, bool gib, const char *message)
{
    int guni = getlistindex(gun, gunnames, true, -1);
    if(!valid_weapon(guni))
    {
        conoutf("invalid gun specified");
    }
    else
    {
        defformatstring(aname)("%smessage_%s", gib ? "gib" : "frag", gunnames[guni]);
        if(*message) alias(aname, message);
        const char *res = getalias(aname);
        result(res ? res : killmessages[gib ? 1 : 0][guni]);
    }
}

COMMANDF(fragmessage, "ss", (const char *gun, const char *message) { setkillmessage(gun, false, message); });
COMMANDF(gibmessage, "ss", (const char *gun, const char *message) { setkillmessage(gun, true, message); });

const char *killmessage(int gun, bool gib = false)
{
    if(valid_weapon(gun))
    {
        defformatstring(aname)("%smessage_%s", gib ? "gib" : "frag", gunnames[gun]);
        const char *res = getalias(aname);
        return res ? res : killmessages[gib ? 1 : 0][gun];
    }
    return "";
}

COMMANDF(burstshots, "si", (char *gun, int *shots)
{
    int guni = getlistindex(gun, gunnames, true, -1);
    if(guni >= 0 && guns[guni].isauto)
    {
        if(*shots >= 0) burstshotssettings[guni] = min(*shots, (guns[guni].magsize-1));
        else intret(burstshotssettings[guni]);
    }
    else conoutf("invalid gun specified");
});
#include "damagenumbers.h"
// damage arriving from the network, monsters, yourself, all ends up here.
void dodamage(int damage, playerent *pl, playerent *actor, int gun, bool gib, bool local)
{
    if(pl->state != CS_ALIVE || intermission || ispaused || (m_botround && roundphase != ROUND_LIVE)) return;
    bool lethal = local && damage == INT_MAX;
    if(lethal) damage = max(1,pl->health); // bound particles and HUD values before lethal health application

    pl->lastpain = lastmillis;

    playerent *h = player1->isspectating() &&
        player1->followplayercn >= 0 &&
        (player1->spectatemode == SM_FOLLOW1ST ||
         player1->spectatemode == SM_FOLLOW3RD ||
         player1->spectatemode == SM_FOLLOW3RD_TRANSPARENT)
        ? getclient(player1->followplayercn)
        : NULL;

    if(!h) h = player1;

    exechook(
        HOOK_SP,
        "onHit",
        "%d %d %d %d %d",
        actor->clientnum,
        pl->clientnum,
        damage,
        gun,
        gib ? 1 : 0
    );

    if(actor == h && pl != actor)
    {
        if((hitsound == 1 || (hitsound && h != player1)) && lasthit != lastmillis)
            audiomgr.playsound(S_HITSOUND, SP_HIGHEST);

        lasthit = lastmillis;
    }

    if(pl != player1)
    {
        damageeffect(damage, pl);
        audiomgr.playsound(S_PAIN1 + rnd(5), pl);
    }

    if(local)
        damage = pl->dodamage(lethal ? INT_MAX : damage, gun);
    else if(actor == player1)
        return;

    if(actor == h && pl != actor && damage > 0)
        damage_numbers_add(pl, damage, gun == GUN_SNIPER && gib);

    if(pl == h)
    {
        if(pl != actor)
            updatedmgindicator(pl, actor->o);

        damageblend(damage, pl);
        pl->damageroll(damage);
    }

    if(pl->health <= 0)
    {
        if(local)
            dokill(pl, actor, gib, gun >= 0 ? gun : actor->weaponsel->type);
    }
    else if(pl == player1)
    {
        audiomgr.playsound(S_PAIN6, SP_HIGH);
    }
    else
    {
        audiomgr.playsound(S_PAIN1 + rnd(5), pl);
    }
}

void dokill(playerent *pl, playerent *act, bool gib, int gun)
{
    if(pl->state!=CS_ALIVE || intermission) return;

    static int hsLocal = -2, hsLight = -2, hsHeavy = -2;
    bool headshot = gib && gun != GUN_KNIFE;
    if(headshot)
    {
        if(hsLocal == -2) hsLocal = audiomgr.addsound("player/hs.ogg", 100, 0, false, gamesounds, true, 0);
        if(hsLight == -2) hsLight = audiomgr.addsound("player/hs2.ogg", 100, 0, false, gamesounds, true, 40);
        if(hsHeavy == -2) hsHeavy = audiomgr.addsound("player/hs1.ogg", 100, 0, false, gamesounds, true, 40);
        int nearby = (gun == GUN_SHOTGUN || gun == GUN_SNIPER || gun == GUN_ASSAULT || gun == GUN_CARBINE) ? hsHeavy : hsLight;
        if(nearby >= 0 && act && act != player1) audiomgr.playsound(nearby, act, SP_HIGH);
        if(act == player1 && hsLocal >= 0) audiomgr.playsound(hsLocal, SP_HIGH);
    }

    exechook(HOOK_SP, "onKill", "%d %d %d %d", act->clientnum, pl->clientnum, gun, gib ? 1 : 0);

    if(act == player1 && pl != act)
    {
        if(lastmillis - killstreaktime > 5000) killstreak = 0;

        killstreak++;
        killstreaktime = lastmillis;

        switch(killstreak)
        {
            case 2:
                hudoutf("\f3DOUBLE KILL!");
                audiomgr.playsound(S_DUB, SP_HIGH);
                break;

            case 3:
                hudoutf("\f3TRIPLE KILL!");
                audiomgr.playsound(S_TRIPLEKILL, SP_HIGH);
                break;

            case 4:
                hudoutf("\f3MULTI KILL!");
                audiomgr.playsound(S_MULTIKILL, SP_HIGH);
                break;

            case 5:
                hudoutf("\f3MONSTER KILL!");
                audiomgr.playsound(S_MONSTERKILL, SP_HIGH);
                break;

            case 6:
                hudoutf("\f3UNSTOPPABLE!");
                audiomgr.playsound(S_UNSTOPPABLE, SP_HIGH);
                break;

            case 7:
                hudoutf("\f3GODLIKE!");
                audiomgr.playsound(S_GODLIKE, SP_HIGH);
                break;

            case 8:
                hudoutf("\f3THE FATHER OF KILLERS!");
                audiomgr.playsound(S_GODLIKE, SP_HIGH);
                break;
        }
    }
    else if(pl == player1)
    {
        killstreak = 0;
        killstreaktime = lastmillis;
    }

    const char *pname = pl == player1 ? "you" : colorname(pl);
    const char *aname = act == player1 ? "you" : colorname(act);
    const char *death = killmessage(gun, gib);
    void (*outf)(const char *s, ...) = (pl == player1 || act == player1) ? hudoutf : conoutf;

    if(pl==act)
    {
        outf("\f2%s suicided%s", pname, pl==player1 ? "!" : "");
    }
    else if(isteam(pl->team, act->team))
    {
        if(pl==player1) outf("\f2you were %s by teammate %s", death, aname);
        else outf("%s%s %s teammate %s", act==player1 ? "\f3" : "\f2", aname, death, pname);
    }
    else
    {
        if(pl==player1) outf("\f2you were %s by %s", death, aname);
        else outf("\f2%s %s %s", aname, death, pname);
    }

    killfeed_add(
        act->name,
        pl->name,
        gun,
        headshot && gun != GUN_GRENADE && pl != act,
        m_teammode ? act->team : TEAM_SPECT,
        m_teammode ? pl->team : TEAM_SPECT,
        pl == act,
        act == player1
    );

    if(pl == act || isteam(pl->team, act->team))
    {
        if(pl != act) act->tks++;
        if(!m_mp(gamemode)) act->frags--;
    }
    else if(!m_mp(gamemode))
    {
        if(m_botround)
        {
            act->offlineaccount.credit(BUY_KILL_REWARD);
            if(act == player1) updatebuypoints(act->offlineaccount.points, BUY_SYNC, -1);
        }
        act->frags += (gib && gun != GUN_GRENADE && gun != GUN_SHOTGUN) ? 2 : 1;
    }

    if(gib)
    {
        if(pl!=act && gun == GUN_SNIPER)
            audiomgr.playsound(S_HEADSHOT, SP_LOW);

        addgib(pl);
    }

    deathstate(pl);
    pl->deaths++;

    audiomgr.playsound(rnd(2) ? S_DIE1 : S_DIE2, pl);
}

void pstat_weap(int *cn)
{
    string weapstring = "";
    playerent *pl = getclient(*cn);
    if(pl) loopi(NUMGUNS) concatformatstring(weapstring, "%s%d %d", strlen(weapstring) ? " " : "", pl->pstatshots[i], pl->pstatdamage[i]);
    result(weapstring);
}

COMMAND(pstat_weap, "i");

VAR(minutesremaining, 1, 0, 0);
VAR(gametimecurrent, 1, 0, 0);
VAR(gametimemaximum, 1, 0, 0);
VAR(lastgametimeupdate, 1, 0, 0);

void silenttimeupdate(int milliscur, int millismax)
{
    lastgametimeupdate = lastmillis;
    gametimecurrent = milliscur;
    gametimemaximum = millismax;
    minutesremaining = (gametimemaximum - gametimecurrent + 60000 - 1) / 60000;
}

void timeupdate(int milliscur, int millismax)
{
    if (ispaused) return;
    static int lastgametimedisplay = 0;

    silenttimeupdate(milliscur, millismax);
    int lastdisplay = lastmillis - lastgametimedisplay;
    if(lastdisplay >= 0 && lastdisplay <= 1000) return; // avoid double-output
    lastgametimedisplay = lastmillis;

    if(!minutesremaining)
    {
        if(m_botround) { offlineMatchExpired = true; return; }
        intermission = true;
        extern bool needsautoscreenshot;
        if(autoscreenshot) needsautoscreenshot = true;
        player1->attacking = false;
        conoutf("intermission:");
        conoutf("game has ended!");
        consolescores();
        showscores(true);
        exechook(HOOK_SP_MP, "start_intermission", "");
    }
    else
    {
        extern int gametimedisplay; // only output to console if no hud-clock with game time is being shown
        int sec = 60 - ( (gametimecurrent + ( lastmillis - lastgametimeupdate ) ) / 1000) % 60;
        if(minutesremaining==1)
        {
            audiomgr.musicsuggest(M_LASTMINUTE1 + rnd(2), 70*1000, true);
            hudoutf("%s1 minute left!", sec==60 ? "" : "less than ");
            exechook(HOOK_SP_MP, "onLastMin", "");
        }
        else if(!gametimedisplay) conoutf("time remaining: %d minutes", minutesremaining);
        else clientlogf("time remaining: %d minutes", minutesremaining);
    }
}

playerent *newclient(int cn)   // ensure valid entity
{
    if(cn<0 || cn>=MAXCLIENTS)
    {
        neterr("clientnum");
        return NULL;
    }
    while(cn>=players.length()) players.add(NULL);
    playerent *d = players[cn];
    if(d) return d;
    d = newplayerent();
    players[cn] = d;
    d->clientnum = cn;
    return d;
}

playerent *getclient(int cn)   // ensure valid entity
{
    if(cn == player1->clientnum) return player1;
    return players.inrange(cn) ? players[cn] : NULL;
}
void initclient()
{
    newname("unarmed");
    player1->team = TEAM_SPECT;

    voicechat_init();
}
entity flagdummies[2] = // in case the map does not provide flags
{
    entity(-1, -1, -1, CTF_FLAG, 0, 0, 0, 0),
    entity(-1, -1, -1, CTF_FLAG, 0, 1, 0, 0)
};

void initflag(int i)
{
    flaginfo &f = flaginfos[i];
    f.flagent = &flagdummies[i];
    f.pos = vec(f.flagent->x, f.flagent->y, f.flagent->z);
    f.ack = true;
    f.actor = NULL;
    f.actor_cn = -1;
    f.team = i;
    f.state = m_ktf ? CTFF_IDLE : CTFF_INBASE;
}

void zapplayerflags(playerent *p)
{
    loopi(2) if(flaginfos[i].state==CTFF_STOLEN && flaginfos[i].actor==p) initflag(i);
}

void preparectf(bool cleanonly=false)
{
    loopi(2) initflag(i);
    if(!cleanonly)
    {
        loopv(ents)
        {
            entity &e = ents[i];
            if(e.type==CTF_FLAG)
            {
                e.spawned = true;
                if(e.attr2>=2) { conoutf("\f3invalid ctf-flag entity (%d)", i); e.attr2 = 0; }
                flaginfo &f = flaginfos[e.attr2];
                f.flagent = &e;
                f.pos.x = (float) e.x;
                f.pos.y = (float) e.y;
                f.pos.z = (float) e.z;
            }
        }
    }
}

struct gmdesc { int mode; char *desc; };
vector<gmdesc> gmdescs;

void gamemodedesc(int *modenr, char *desc)
{
    if(!desc) return;
    struct gmdesc &gd = gmdescs.add();
    gd.mode = *modenr;
    gd.desc = newstring(desc);
}

COMMAND(gamemodedesc, "is");

void resetmap(bool mrproper)
{
    resetsleep();
    resetzones();
    clearminimap();
    cleardynlights();
    reseteditor();
    changedents.setsize(0);
    deleted_ents.setsize(0);
    particlereset();
    setmapinfo("", "");
    if(mrproper)
    {
        audiomgr.clearworldsounds();
        setvar("gamespeed", 100);
        setvar("paused", 0);
        setvar("fog", DEFAULT_FOG);
        setvar("fogcolour", DEFAULT_FOGCOLOUR);
        setvar("shadowyaw", DEFAULT_SHADOWYAW);
    }
}

int suicided = -1;

VARP(showmodedescriptions, 0, 1, 1);

void startmap(const char *name, bool reset, bool norespawn)   // called just after a map load
{
    extern bool canceldownloads;
    canceldownloads = false;
    copystring(clientmap, name);

    if(norespawn) return;

    killfeed_clear();
    sendmapidenttoserver = true;
    if(m_botmode) BotManager.BeginMap(name);
    else kickallbots();
    showmipstats = false;
    clearbounceents();
    preparectf(!m_flags_);
    suicided = -1;
    spawncycle = -1;
    lasthit = 0;
    if(m_valid(gamemode) && !m_mp(gamemode)) respawnself();
    else findplayerstart(player1);
	editingsettingsshowminimal = true; // 1st edittoggle shows edithideentmask(!=0); turned off health pickups last session 2 months ago? now you remember!

    if(!reset) return;

    player1->startmap();
    loopv(players) if(players[i]) players[i]->startmap();
    if(editmode) toggleedit(true);
    intermission = false;
    showscores(false);
    closemenu("Download demo");    // close and reset demo list, because it may be no longer accurate, since a new game has started
    extern void *downloaddemomenu;
    menureset(downloaddemomenu);
    needscoresreorder = true;
    minutesremaining = -1;
    lastgametimeupdate = 0;
    arenaintermission = 0;
    resetroundstate();
    if(m_botround)
    {
        player1->state = CS_SPECTATE;
        player1->team = TEAM_SPECT;
        player1->nocorpse = true;
        queueteamselect();
    }
    ispaused = 0;
    bool noflags = (m_ctf || m_ktf) && !clentstats.hasflags;
    if(*clientmap) conoutf("game mode is \"%s\"%s", modestr(gamemode, modeacronyms > 0), noflags ? " - \f2but there are no flag bases on this map" : "");

    if(showmodedescriptions && (multiplayer(NULL) || m_botmode))
    {
        loopv(gmdescs) if(gmdescs[i].mode == gamemode) conoutf("\f1%s", gmdescs[i].desc);
    }

    // execute mapstart event once
    const char *mapstartonce = getalias("mapstartonce");
    if(mapstartonce && mapstartonce[0])
    {
        addsleep(0, mapstartonce); // do this as a sleep to make sure map changes don't recurse inside a welcome packet
        // BTW: in v1.0.4 sleep 1 was required to make it work on initial mapload [flowtron:2010jun25]
        alias("mapstartonce", "");
    }
    // execute mapstart event
    const char *mapstartalways = getalias("mapstartalways");
    if(mapstartalways && mapstartalways[0])
    {
        addsleep(0, mapstartalways);
    }
}

void suicide()
{
    if(player1->state == CS_ALIVE && suicided!=player1->lifesequence && !ispaused)
    {
        addmsg(SV_SUICIDE, "r");
        suicided = player1->lifesequence;
    }
}

COMMAND(suicide, "");

// console and audio feedback

void flagmsg(int flag, int message, int actor, int flagtime)
{
    static int musicplaying = -1;
    playerent *act = getclient(actor);
    if(actor != getclientnum() && !act && message != FM_RESET) return;
    bool own = flag == team_base(player1->team);
    bool neutral = team_isspect(player1->team);
    bool firstperson = actor == getclientnum();
    bool teammate = !act ? true : isteam(player1->team, act->team);
    bool firstpersondrop = false;
    defformatstring(ownerstr)("the %s", teamnames[flag]);
    const char *teamstr = m_ktf ? "the" : neutral ? ownerstr : own ? "your" : "the enemy";
    const char *flagteam = (m_ktf && !neutral) ? (teammate ? "your teammate " : "your enemy ") : "";

    exechook(HOOK_SP, "onFlag", "%d %d %d", message, actor, flag);

    switch(message)
    {
        case FM_PICKUP:
            audiomgr.playsound(S_FLAGPICKUP, SP_HIGHEST);
            if(firstperson)
            {
                hudoutf("\f2you have the %sflag", m_ctf ? "enemy " : "");
                audiomgr.musicsuggest(M_FLAGGRAB, m_ctf ? 90*1000 : 900*1000, true);
                musicplaying = flag;
            }
            else hudoutf("\f2%s%s has %s flag", flagteam, colorname(act), teamstr);
            break;

        case FM_LOST:
        case FM_DROP:
        {
            const char *droplost = message == FM_LOST ? "lost" : "dropped";
            audiomgr.playsound(S_FLAGDROP, SP_HIGHEST);
            if(firstperson)
            {
                hudoutf("\f2you %s the flag", droplost);
                firstpersondrop = true;
            }
            else hudoutf("\f2%s %s %s flag", colorname(act), droplost, teamstr);
            break;
        }
        case FM_RETURN:
            audiomgr.playsound(S_FLAGRETURN, SP_HIGHEST);
            if(firstperson) hudoutf("\f2you returned your flag");
            else hudoutf("\f2%s returned %s flag", colorname(act), teamstr);
            break;

        case FM_SCORE:
            audiomgr.playsound(S_FLAGSCORE, SP_HIGHEST);
            if(firstperson)
            {
                hudoutf("\f2you scored");
                if(m_ctf) firstpersondrop = true;
            }
            else hudoutf("\f2%s scored for %s", colorname(act), neutral ? teamnames[act->team] : teammate ? "your team" : "the enemy team");
            break;

        case FM_KTFSCORE:
        {
            audiomgr.playsound(S_KTFSCORE, SP_HIGHEST);
            const char *ta = firstperson ? "you have" : colorname(act);
            const char *tb = firstperson ? "" : " has";
            const char *tc = firstperson ? "" : flagteam;
            int m = flagtime / 60;
            if(m)
                hudoutf("\f2%s%s%s Parcham Ro Baray %d min %d s Negah Dasht", tc, ta, tb, m, flagtime % 60);
            else
                hudoutf("\f2%s%s%s Parcham Ro Baray %d s Negah Dasht", tc, ta, tb, flagtime);
            break;
        }
        case FM_SCOREFAIL: // sound?
            hudoutf("\f2%s failed to score (own team flag not taken)", firstperson ? "you" : colorname(act));
            break;

        case FM_RESET:
            audiomgr.playsound(S_FLAGRETURN, SP_HIGHEST);
            hudoutf("the server reset the flag");
            firstpersondrop = true;
            break;
    }
    if(firstpersondrop && flag == musicplaying)
    {
        audiomgr.musicfadeout(M_FLAGGRAB);
        musicplaying = -1;
    }
}

void dropflag() { tryflagdrop(true); }
COMMAND(dropflag, "");

char *votestring(int type, const char *arg1, const char *arg2, const char *arg3)
{
    const char *msgs[] = { "kick player %s, reason: %s", "ban player %s, reason: %s", "remove all bans", "set mastermode to %s", "%s autoteam", "force player %s to team %s", "give admin to player %s", "load map %s in mode %s%s%s", "%s demo recording for the next match", "stop demo recording", "clear all demos", "set server description to '%s'", "shuffle teams", "%s the game" };
    const char *msg = msgs[type];
    char *out = newstring(MAXSTRLEN);
    out[MAXSTRLEN] = '\0';
    switch(type)
    {
        case SA_KICK:
        case SA_BAN:
        case SA_FORCETEAM:
        case SA_GIVEADMIN:
        {
            int cn = atoi(arg1);
            playerent *p = getclient(cn);
            if(!p) break;
            if (type == SA_KICK || type == SA_BAN)
            {
                string reason = "";
                if(m_teammode) formatstring(reason)("%s (%d tk%s, ping %d)", arg2, p->tks, p->tks == 1 ? "" : "s", p->ping);
                else formatstring(reason)("%s (ping %d)", arg2, p->ping);
                formatstring(out)(msg, colorname(p), reason);
            }
            else if(type == SA_FORCETEAM)
            {
                int team = atoi(arg2);
                formatstring(out)(msg, colorname(p), team_isvalid(team) ? teamnames[team] : "");
            }
            else formatstring(out)(msg, colorname(p));
            break;
        }
        case SA_MASTERMODE:
            formatstring(out)(msg, mmfullname(atoi(arg1)));
            break;
        case SA_AUTOTEAM:
        case SA_RECORDDEMO:
            formatstring(out)(msg, atoi(arg1) == 0 ? "disable" : "enable");
            break;
        case SA_MAP:
        {
            int n = atoi(arg2);
            string timestr = "";
            if(arg3 && arg3[0])
            {
                int time = atoi(arg3);
                if(time > 0 && time != defaultgamelimit(n)) formatstring(timestr)(" for %d minute%s", time, time == 1 ? "" : "s");
            }

            if ( n >= GMODE_NUM )
            {
                formatstring(out)(msg, arg1, modestr(n-GMODE_NUM, modeacronyms > 0)," (in the next game)", timestr);
            }
            else
            {
                formatstring(out)(msg, arg1, modestr(n, modeacronyms > 0), "", timestr);
            }
            break;
        }
        case SA_SERVERDESC:
            formatstring(out)(msg, arg1);
            break;
        case SA_PAUSE:
            formatstring(out)(msg, atoi(arg1) == 1 ? "pause" : "resume");
            break;
        default:
            formatstring(out)(msg, arg1, arg2);
            break;
    }
    return out;
}

votedisplayinfo *newvotedisplayinfo(playerent *owner, int type, const char *arg1, const char *arg2, const char *arg3)
{
    if(type < 0 || type >= SA_NUM) return NULL;
    votedisplayinfo *v = new votedisplayinfo();
    v->owner = owner;
    v->type = type;
    v->millis = totalmillis + (30+10)*1000;
    char *votedesc = votestring(type, arg1, arg2, arg3);
    copystring(v->desc, votedesc);
    DELETEA(votedesc);
    return v;
}

votedisplayinfo *curvote = NULL, *calledvote = NULL;

void callvote(int type, const char *arg1, const char *arg2, const char *arg3)
{
    if(calledvote) return;
    votedisplayinfo *v = newvotedisplayinfo(player1, type, arg1, arg2, arg3);
    if(v)
    {
        calledvote = v;
        packetbuf p(MAXTRANS, ENET_PACKET_FLAG_RELIABLE);
        putint(p, SV_CALLVOTE);
        putint(p, v->type);
        switch(v->type)
        {
            case SA_KICK:
            case SA_BAN:
                putint(p, atoi(arg1));
                sendstring(arg2, p);
                break;
            case SA_MAP:
                sendstring(arg1, p);
                putint(p, atoi(arg2));
                putint(p, atoi(arg3));
                break;
            case SA_SERVERDESC:
                sendstring(arg1, p);
                break;
            case SA_STOPDEMO:
                // compatibility
                break;
            case SA_REMBANS:
            case SA_SHUFFLETEAMS:
                break;
            case SA_FORCETEAM:
                putint(p, atoi(arg1));
                putint(p, atoi(arg2));
                break;
            case SA_PAUSE:
                putint(p, atoi(arg1));
                break;
            default:
                putint(p, atoi(arg1));
                break;
        }
        sendpackettoserv(1, p.finalize());
        exechook(HOOK_SP_MP, "onCallVote", "%d %d [%s] [%s]", type, player1->clientnum, arg1, arg2);
    }
    else conoutf("\f3invalid vote");
}

void scallvote(int *type, const char *arg1, const char *arg2)
{
    if(type && inmainloop)
    {
        int t = *type;
        switch (t)
        {
            case SA_MAP:
            {
                //FIXME: this stupid conversion of ints to strings and back should
                //  really be replaced with a saner method
                defformatstring(m)("%d", nextmode);
                callvote(t, arg1, m, arg2);
                break;
            }
            case SA_PAUSE:
            {
                if (!arg1 || !isdigit(arg1[0]) || !multiplayer(NULL))
                {
                    if(!multiplayer(NULL))
                        conoutf("\f3pause is not available in singleplayer.");
                    else if (arg1 && !isdigit(arg1[0])) conoutf("\f3invalid vote");
                    break;
                }
                callvote(t, arg1, arg2);
                break;
            }
            case SA_KICK:
            case SA_BAN:
            {
                if (!arg1 || !isdigit(arg1[0]) || !arg2 || strlen(arg2) <= 3 || !multiplayer(NULL))
                {
                    if(!multiplayer(NULL))
                        conoutf("\f3%s is not available in singleplayer.", t == SA_BAN ? "Ban" : "Kick");
                    else if(arg1 && !isdigit(arg1[0])) conoutf("\f3invalid vote");
                    else conoutf("\f3invalid reason");
                    break;
                }
            }
            case SA_FORCETEAM:
            {
                int team = atoi(arg2);
                if(team < 0) arg2 = (team == 0) ? "RVSF" : "CLA";
                // fall through
            }
            default:
                callvote(t, arg1, arg2);
        }
    }
}

int vote(int v)
{
    if(!curvote || v < 0 || v >= VOTE_NUM) return 0;
    if(curvote->localplayervoted) { conoutf("\f3you voted already"); return 0; }
    packetbuf p(MAXTRANS, ENET_PACKET_FLAG_RELIABLE);
    putint(p, SV_VOTE);
    putint(p, v);
    sendpackettoserv(1, p.finalize());
    if(!curvote) return 0;
    curvote->stats[v]++;
    curvote->localplayervoted = true;
    return 1;
}

VAR(votepending, 1, 0, 0);

void displayvote(votedisplayinfo *v)
{
    if(!v) return;
    DELETEP(curvote);
    curvote = v;
    conoutf("%s Yek Vote Ejad Kard: %s", v->owner ? colorname(v->owner) : "", curvote->desc);
    audiomgr.playsound(S_CALLVOTE, SP_HIGHEST);
    curvote->localplayervoted = false;
    votepending = 1;
}

void callvotesuc()
{
    if(!calledvote) return;
    displayvote(calledvote);
    calledvote = NULL;
    vote(VOTE_YES); // not automatically done by callvote to keep a clear sequence
}

void callvoteerr(int e)
{
    if(e < 0 || e >= VOTEE_NUM) return;
    conoutf("\f3Vote Ejad Nmiseh!: %s", voteerrorstr(e));
    DELETEP(calledvote);
}

void votecount(int v) { if(curvote && v >= 0 && v < VOTE_NUM) curvote->stats[v]++; }
void voteresult(int v)
{
    if(curvote && v >= 0 && v < VOTE_NUM)
    {
        curvote->result = v;
        curvote->millis = totalmillis + 5000;
        conoutf("vote %s", v == VOTE_YES ? "passed" : "failed");
        if(multiplayer(NULL)) audiomgr.playsound(v == VOTE_YES ? S_VOTEPASS : S_VOTEFAIL, SP_HIGH);
        exechook(HOOK_SP_MP, "onVoteEnd", "");
        votepending = 0;
    }
}

void clearvote() { DELETEP(curvote); DELETEP(calledvote); }

const char *modestrings[] =
{
    "tdm", "coop", "dm", "lms", "ts", "ctf", "pf", "btdm", "bdm", "lss",
    "osok", "tosok", "bosok", "htf", "tktf", "ktf", "tpf", "tlss", "bpf", "blss", "btsurv", "btosok", "demolition"
};

void setnext(char *mode, char *map)
{
    if(!multiplayer(NULL)) { //RR 10/12/12 - Is this the action we want?
        conoutf("You cannot use setnext in singleplayer.");
        return;
    }
    if(!mode || !map) return;
    loopi(GMODE_NUM)
    {
        switch(i)
        {
            case GMODE_COOPEDIT:
            case GMODE_BOTTEAMDEATHMATCH:
            case GMODE_BOTDEATHMATCH:
            case GMODE_BOTONESHOTONEKILL:
            case GMODE_BOTLSS:
            case GMODE_BOTPISTOLFRENZY:
            case GMODE_BOTTEAMONESHOTONKILL:
                continue;
        }
        if(!strcmp(mode, modestrings[i]))
        {
            nextmode=i+GMODE_NUM;
            string nm = ""; itoa(nm, nextmode);
            callvote(SA_MAP, map, nm, "0");
            break;
        }
    }
}
COMMAND(setnext, "ss");

void gonext(int *arg1)
{
    if(calledvote || !multiplayer(NULL)) return;
    packetbuf p(MAXTRANS, ENET_PACKET_FLAG_RELIABLE);
    putint(p, SV_CALLVOTE);
    putint(p, SA_MAP);
    sendstring("+1", p);
    putint(p, *arg1);
    putint(p, -1);
    sendpackettoserv(1, p.finalize());
}
COMMAND(gonext, "i");

COMMANDN(callvote, scallvote, "iss"); //fixme,ah
COMMANDF(vote, "i", (int *v) { vote(*v); });

void cmd_pause(int* arg1)
{
    if(*arg1 != 0 && *arg1 != 1) return;
    if(servstate.mastermode != MM_MATCH && servstate.mastermode != MM_PRIVATE)
    {
        conoutf("You may only pause the game in mastermode private or match.");
        return;
    }
    defformatstring(m)("%d", *arg1);
    callvote(SA_PAUSE, m, "-1", "0");
}
COMMANDN(pause, cmd_pause, "i");

void cleanplayervotes(playerent *p)
{
    if(calledvote && calledvote->owner==p) calledvote->owner = NULL;
    if(curvote && curvote->owner==p) curvote->owner = NULL;
}

void whois(int *cn)
{
    string tmp;
    loopv(players) if(players[i] && players[i]->type == ENT_PLAYER && (*cn == -1 || players[i]->clientnum == *cn))
    {
        playerent *p = players[i];
        conoutf("WHOIS client %d:\tname %s , IP %s , %d teamkill%s", p->clientnum, colorname(p), iptoa(p->address, tmp), p->tks, p->tks == 1 ? "" : "s"); // full IP
    }
}
COMMAND(whois, "i");

void getvita(int *cn)
{
    addmsg(SV_GETVITA, "ri", *cn);
}
COMMAND(getvita, "i");


void findcn(char *name)
{
    loopv(players) if(players[i] && !strcmp(name, players[i]->name))
    {
        intret(players[i]->clientnum);
        return;
    }
    if(!strcmp(name, player1->name)) { intret(player1->clientnum); return; }
    intret(-1);
}
COMMAND(findcn, "s");

int sessionid = 0;

void setadmin(int *claim, char *password)
{
    if(!*claim && (player1->clientrole))
    {
        conoutf("Shoma Admin Shodid :)");
        addmsg(SV_SETADMIN, "ri", 0);
    }
    else if(*claim != 0 && *password)
        addmsg(SV_SETADMIN, "ris", *claim, genpwdhash(player1->name, password, sessionid));
    else if(*claim != 0)
        addmsg(SV_SETADMIN, "ri", *claim);
}
COMMAND(setadmin, "is");

static vector<mline> mlines;

void *kickmenu = NULL, *banmenu = NULL, *forceteammenu = NULL, *giveadminmenu = NULL;

void refreshsopmenu(void *menu, bool init)
{
    menureset(menu);
    mlines.shrink(0);
    mlines.reserve(players.length());
    loopv(players) if(players[i])
    {
        mline &m = mlines.add();
        copystring(m.name, colorname(players[i]));
        string kbr;
        if(getalias("_kickbanreason")!=NULL) formatstring(kbr)(" [ %s ]", getalias("_kickbanreason")); // leading space!
        formatstring(m.cmd)("%s %d%s", menu==kickmenu ? "kick" : (menu==banmenu ? "ban" : (menu==forceteammenu ? "forceteam" : "giveadmin")), i, (menu==kickmenu||menu==banmenu)?(strlen(kbr)>8?kbr:" NONE"):""); // 8==3 + "format-extra-chars"
        menuitemmanual(menu, m.name, m.cmd);
    }
}

extern bool watchingdemo;
VARP(spectatepersistent,0,1,1);

// rotate through all spec-able players
playerent *updatefollowplayer(int shiftdirection)
{
    playerent *f = players.inrange(player1->followplayercn) ? players[player1->followplayercn] : NULL; // last spectated player

    // collect spec-able players
    int omit_team = m_teammode && !watchingdemo && player1->team != TEAM_SPECT ? team_opposite(team_base(player1->team)) : TEAM_NUM; // don't spect enemy team in team mode
    bool stayondeadplayers = spectatepersistent || !m_arena;
    vector<playerent *> available;
    loopv(players) if(players[i])
    {
        if(team_group(players[i]->team) == omit_team) continue; // if not team SPECT and not watchingdemo and teammode: don't spectate enemy team
        if((players[i]->state == CS_DEAD || players[i]->isspectating()) && (!stayondeadplayers || players[i] != f)) continue; // don't spect dead players, but in some cases stay on them
        available.add(players[i]);
    }
    if(available.length() < 1) return NULL;

    // rotate
    int oldidx = f ? available.find(f) : 0;
    if(oldidx < 0) oldidx = 0;
    int idx = ((oldidx + shiftdirection) % available.length() + available.length()) % available.length();

    if(player1->followplayercn != available[idx]->clientnum) addmsg(SV_SPECTCN, "ri", available[idx]->clientnum);
    player1->followplayercn = available[idx]->clientnum;
    return players[player1->followplayercn];
}

void spectate()
{
    if(m_demo || editmode) return;
    if(!team_isspect(player1->team)) addmsg(SV_SWITCHTEAM, "ri", TEAM_SPECT);
    else tryrespawn();
}
COMMAND(spectate, "");

void setfollowplayer(int cn)
{
    // silently ignores invalid player-cn value passed
    if(players.inrange(cn) && players[cn] && !m_botmode)
    {
        if(!(m_teammode && player1->team != TEAM_SPECT && !watchingdemo && team_base(players[cn]->team) != team_base(player1->team)))
        {
            if(player1->followplayercn != cn) addmsg(SV_SPECTCN, "ri", (player1->followplayercn = cn));
            if(player1->spectatemode == SM_FLY) player1->spectatemode = SM_FOLLOW1ST;
        }
    }
}
COMMANDF(setfollowplayer, "i", (int *cn) { setfollowplayer(*cn); });

// SM_OVERVIEW shows all players and their activity - could be used unfairly, possible TODO: allow restricting access by server config and votes
bool smoverviewflyforbidden()
{
    return (player1->team != TEAM_SPECT && !watchingdemo);
}

// set new spect mode
void spectatemode(int mode)
{
    if((player1->state != CS_DEAD && player1->state != CS_SPECTATE && !team_isspect(player1->team)) || (!m_teammode && !team_isspect(player1->team) && servstate.mastermode == MM_MATCH)) return;  // during ffa matches only SPECTATORS can spectate
    if(mode == player1->spectatemode) return;
    if((mode == SM_OVERVIEW || mode == SM_FLY) && smoverviewflyforbidden()) return;
    showscores(false);
    switch(mode)
    {
        case SM_DEATHCAM:
        case SM_FOLLOW1ST:
        case SM_FOLLOW3RD:
        case SM_FOLLOW3RD_TRANSPARENT:
        {
            if(players.length() && updatefollowplayer()) break;
            else if (smoverviewflyforbidden()) mode = SM_DEATHCAM;
            else mode = SM_FLY;
        }
        case SM_FLY:
        {
            if(player1->spectatemode != SM_FLY)
            {
                playerent *f = getclient(player1->followplayercn);
                if(f)
                {
                    player1->o = f->o;
                    player1->yaw = f->yaw;
                    player1->pitch = 0.0f;
                    player1->resetinterp();
                    physent d = *player1;
                    d.radius = d.eyeheight = d.maxeyeheight = d.aboveeye = 0.1;
                    if(collide(&d, false)) // need air around
                    {
                        int x = findentity(PLAYERSTART,rnd(ents.length()));
                        if(x>=0)
                        {
                            gotoplayerstart(player1, &ents[x]);
                            player1->o.z = S((int)player1->o.x, (int)player1->o.y)->floor + player1->maxeyeheight;
                            entinmap(player1);
                        }
                        else
                        {
                            spectatemode(SM_OVERVIEW); // fail-safe
                        }
                    }
                }
                else entinmap(player1); // or drop 'em at a random place
                addmsg(SV_SPECTCN, "ri", (player1->followplayercn = FPCN_FLY));
            }
            break;
        }
        case SM_OVERVIEW:
            addmsg(SV_SPECTCN, "ri", (player1->followplayercn = FPCN_OVERVIEW));
            break;
        default: break;
    }
    player1->spectatemode = mode;
}
COMMANDF(spectatemode, "i", (int *mode) { spectatemode(*mode); });

void togglespect() // cycle through all spectating modes
{
    int mode;
    if(player1->spectatemode==SM_NONE) mode = SM_FOLLOW1ST; // start with 1st person spect
    else mode = SM_FOLLOW1ST + ((player1->spectatemode - SM_FOLLOW1ST + 1) % ((smoverviewflyforbidden() ? SM_FLY : SM_NUM/*SM_OVERVIEW*/)-SM_FOLLOW1ST)); // replace SM_OVERVIEW by SM_NUM to enable overview mode
    spectatemode(mode);
}
COMMAND(togglespect, "");

void changefollowplayer(int *shift)
{
    updatefollowplayer(*shift);
}
COMMAND(changefollowplayer, "i");

void spectatecn()
{
    int spectcn = -1;
    if(player1->isspectating() && player1->spectatemode >= SM_FOLLOW1ST && player1->spectatemode <= SM_FOLLOW3RD_TRANSPARENT)
        spectcn = player1->followplayercn;
    intret(spectcn);
}
COMMAND(spectatecn, "");

void serverextension(char *ext, char *args)
{
    if(!ext || !ext[0]) return;
    size_t n = args ? strlen(args)+1 : 0;
    if(n>0) addmsg(SV_EXTENSION, "rsis", ext, n, args);
    else addmsg(SV_EXTENSION, "rsi", ext, n);
}
COMMAND(serverextension, "ss");

