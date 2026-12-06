// client.cpp, mostly network related client game code
// SIKOUT OF MY CODES
#include "cube.h"
#include "bot/bot.h"
#include "voicechat.h"

extern const char *getplayerserial();
extern void setsvar(const char *name, const char *value, bool dofunc);
extern int voice_team_only;
extern char *voice_ptt_bind;

SVAR(player_serial, "");

COMMANDF(serial, "", ()
{
    const char *id = getplayerserial();
    if(!id || !id[0])
    {
        conoutf("\f3Hardware serial unavailable: SMBIOS motherboard/system UUID could not be read.");
        return;
    }
    setsvar("player_serial", id, false);
    conoutf("\f2Your permanent player serial: \f7%s", id);
});

COMMANDF(copyplayerserial, "", ()
{
    const char *id = getplayerserial();
    if(!id || !id[0])
    {
        conoutf("\f3Hardware serial unavailable.");
        return;
    }
    setsvar("player_serial", id, false);
    if(SDL_SetClipboardText(id) == 0)
        conoutf("\f2Player serial copied to clipboard.");
    else
        conoutf("\f3Could not copy player serial: %s", SDL_GetError());
});

COMMANDF(serialmenu, "", ()
{
    void *menu = addmenu("Player Identity", "Player Identity", true);
    menureset(menu);
    menuheader(menu, newstring("PLAYER IDENTITY"), newstring("Hardware-bound player serial"), true);
    menuitemowned(menu, "Show serial in console", "serial", "Print the current hardware serial in the console");
    menuitemowned(menu, "Copy serial to clipboard", "copyplayerserial", "Copy the serial without exposing it in the menu");
    showmenu("Player Identity");
});

COMMANDF(voicechat_mode, "i", (int *mode)
{
    voice_team_only = clamp(*mode, 0, 1);
    conoutf("VoiceChat: mode set to %s", voice_team_only ? "team-only" : "global");
});

COMMANDF(voicechat_toggle_mode, "", ()
{
    voice_team_only = !voice_team_only;
    conoutf("VoiceChat: quick switch -> %s", voice_team_only ? "team-only" : "global");
});

COMMANDF(voicechat_bind, "s", (char *key)
{
    if(!key || !key[0]) return;
    setsvar("voice_ptt_bind", key, false);
    conoutf("VoiceChat: PTT binding set to %s", key);
});

COMMANDF(voicechat_testmic, "i", (int *enabled)
{
    voicechat_set_test_mode(*enabled != 0);
});

COMMANDF(voicechat_setmic, "i", (int *index)
{
    if(!voicechat_set_capture_device(*index))
        conoutf("\f3VoiceChat: could not switch microphone.");
});

COMMANDF(voicechat_listmics, "", ()
{
    const int count = voicechat_capture_device_count();
    conoutf("VoiceChat: %d microphone device(s) detected", count);
    loopi(count)
    {
        const char *name = voicechat_capture_device_name(i);
        conoutf("  [%d] %s%s", i, name ? name : "Unknown", i == voicechat_capture_device_selected() ? " (selected)" : "");
    }
    conoutf("  [-1] System default microphone");
});

COMMANDF(voicechat_status, "", ()
{
    const int selected = voicechat_capture_device_selected();
    const char *device = selected < 0 ? "System default" : voicechat_capture_device_name(selected);
    conoutf("VoiceChat: %s | mode: %s | PTT: %s | test: %s | microphone: %s",
        voicechat_is_initialized() ? "initialized" : "not initialized",
        voice_team_only ? "team-only" : "global",
        voice_ptt_bind && voice_ptt_bind[0] ? voice_ptt_bind : "unbound",
        voicechat_test_mode() ? "on" : "off",
        device ? device : "unavailable");
});

COMMANDF(voicechatdevices, "", ()
{
    const int count = voicechat_capture_device_count();
    void *menu = addmenu("Voice Microphones", "Voice Microphones", true);
    menureset(menu);
    menuheader(menu, newstring("MICROPHONE INPUT"), newstring("Select the input device used by Opus"), true);

    if(count <= 0)
        menuitemowned(menu, "No microphone devices detected", "", "Check Windows microphone permissions and connections");

    loopi(count)
    {
        const char *name = voicechat_capture_device_name(i);
        string label;
        string action;
        int label_len = 0;
        if(name)
        {
            for(const uchar *p = (const uchar *)name; *p && label_len < MAXSTRLEN - 1; ++p)
                if(*p >= 32 && *p != 127)
                    label[label_len++] = (char)*p;
        }
        label[label_len] = '\0';
        if(!label[0]) copystring(label, "Microphone");
        defformatstring(item)("%s%s", i == voicechat_capture_device_selected() ? "[selected] " : "", label);
        formatstring(action)("voicechat_setmic %d; voicechatmenu", i);
        menuitemowned(menu, item, action, "Select this microphone");
    }

    menuitemowned(menu, "System default microphone", "voicechat_setmic -1; voicechatmenu", "Use the Windows default input device");
    menuitemowned(menu, "Back to Voice Chat", "voicechatmenu", "Return to voice settings");
    showmenu("Voice Microphones");
});

COMMANDF(voicechatmenu, "", ()
{
    void *menu = addmenu("Voice Chat", "Voice Chat", true);
    menureset(menu);

    const char *mode = voice_team_only ? "Team-only" : "Global";
    const char *bind = voice_ptt_bind && voice_ptt_bind[0] ? voice_ptt_bind : "Unbound";
    const bool testing = voicechat_test_mode();

    menuheader(menu, newstring("VOICE CHAT"), newstring("Opus voice settings and diagnostics"), true);

    defformatstring(status)("Mode: %s", mode);
    menuitemowned(menu, status, "", "Current voice routing mode");
    menuitemowned(menu, "Use Global", "voicechat_mode 0; voicechatmenu", "Send voice to all players");
    menuitemowned(menu, "Use Team-only", "voicechat_mode 1; voicechatmenu", "Send voice only to teammates");
    menuitemowned(menu, voice_team_only ? "Quick Switch: Global" : "Quick Switch: Team-only", "voicechat_toggle_mode; voicechatmenu", "Instantly switch between global and team voice");

    defformatstring(bindlabel)("PTT key: %s", bind);
    menuitemowned(menu, bindlabel, "", "Current push-to-talk binding");
    menuitemowned(menu, "Bind PTT: Z", "voicechat_bind Z; voicechatmenu", "Use Z as push-to-talk");
    menuitemowned(menu, "Bind PTT: V", "voicechat_bind V; voicechatmenu", "Use V as push-to-talk");
    menuitemowned(menu, "Bind PTT: X", "voicechat_bind X; voicechatmenu", "Use X as push-to-talk");
    menuitemowned(menu, "Bind PTT: CAPSLOCK", "voicechat_bind CAPSLOCK; voicechatmenu", "Use Caps Lock as push-to-talk");

    menuitemowned(menu, testing ? "Stop Test Mic" : "Test Mic (hold PTT)", testing ? "voicechat_testmic 0; voicechatmenu" : "voicechat_testmic 1; voicechatmenu", "Send Opus audio to the server and hear its decoded echo");
    menuitemowned(menu, "Microphone Devices", "voicechatdevices", "List and select connected microphones");
    menuitemowned(menu, "Voice Diagnostics", "voicechat_status; voicechat_listmics", "Print voice status and detected microphone devices");
    showmenu("Voice Chat");
});


#define VOICE_PACKET_MAGIC 0x49525643
#define VOICE_MAX_FRAME 4096
VAR(connected, 1, 0, 0);

ENetHost *clienthost = NULL;
ENetPeer *curpeer = NULL, *connpeer = NULL;
int connmillis = 0, connattempts = 0, discmillis = 0;
SVAR(curdemofile, "n/a");
extern int searchlan;

int getclientnum() { return player1 ? player1->clientnum : -1; }

bool multiplayer(const char *op)
{
    // check not correct on listen server?
    if(curpeer && op) conoutf("%s%s%s not available in multiplayer", *op ? "\"" : "", *op ? op : "operation", *op ? "\"" : "");
    return curpeer!=NULL;
}

bool allowedittoggle()
{
    bool allow = !curpeer || gamemode==1;
    if(!allow) conoutf("editing in multiplayer requires coopedit mode (1)");
    return allow;
}

void throttle();

VARF(throttle_interval, 0, 5, 30, throttle());
VARF(throttle_accel,    0, 2, 32, throttle());
VARF(throttle_decel,    0, 2, 32, throttle());

void throttle()
{
    if(!curpeer) return;
    ASSERT(ENET_PEER_PACKET_THROTTLE_SCALE==32);
    enet_peer_throttle_configure(curpeer, throttle_interval*1000, throttle_accel, throttle_decel);
}

string clientpassword = "";
int connectrole = CR_DEFAULT;
bool modprotocol = false;

void abortconnect()
{
    if(!connpeer) return;
    clientpassword[0] = '\0';
    connectrole = CR_DEFAULT;
    if(connpeer->state!=ENET_PEER_STATE_DISCONNECTED) enet_peer_reset(connpeer);
    connpeer = NULL;
}

void connectserv_(const char *servername, int serverport = 0, const char *password = NULL, int role = CR_DEFAULT)
{
    if(serverport <= 0) serverport = CUBE_DEFAULT_SERVER_PORT;
    if(watchingdemo) enddemoplayback();

    if(connpeer)
    {
        conoutf("aborting connection attempt");
        abortconnect();
    }
    connectrole = role;
    copystring(clientpassword, password ? password : "");
    ENetAddress address;
    address.port = serverport;

    if(servername)
    {
        addserver(servername, serverport, 0);
        conoutf("\f2attempting to %sconnect to \f5%s\f4:%d\f2", role==CR_DEFAULT?"":"\f8admin\f2", servername, serverport);
        if(!resolverwait(servername, &address))
        {
            conoutf("\f2could \f3not resolve\f2 server \f5%s\f2", servername);
            clientpassword[0] = '\0';
            connectrole = CR_DEFAULT;
            return;
        }
    }
    else
    {
        conoutf("\f2attempting to connect over \f1LAN\f2");
        address.host = ENET_HOST_BROADCAST;
    }

    if(!clienthost)
        clienthost = enet_host_create(NULL, 2, 3, 0, 0);

    if(clienthost)
    {
        connpeer = enet_host_connect(clienthost, &address, 3, 0);
        enet_host_flush(clienthost);
        connmillis = totalmillis;
        connattempts = 0;
        if(!m_mp(gamemode)) gamemode = GMODE_TEAMDEATHMATCH;
    }
    else
    {
        conoutf("\f2could \f3not connect\f2 to server");
        clientpassword[0] = '\0';
        connectrole = CR_DEFAULT;
    }
}

void connectserv(char *servername, int *serverport, char *password)
{
    modprotocol = false;
    connectserv_(servername, *serverport, password);
}
COMMANDN(connect, connectserv, "sis");

void connectadmin(char *servername, int *serverport, char *password)
{
    modprotocol = false;
    connectserv_(servername, *serverport, password, CR_ADMIN);
}
COMMAND(connectadmin, "sis");

void lanconnect()
{
    modprotocol = false;
    connectserv_(NULL);
}
COMMAND(lanconnect, "");

void modconnectserv(char *servername, int *serverport, char *password)
{
    modprotocol = true;
    connectserv_(servername, *serverport, password);
}
COMMANDN(modconnect, modconnectserv, "sis");

void modconnectadmin(char *servername, int *serverport, char *password)
{
    modprotocol = true;
    connectserv_(servername, *serverport, password, CR_ADMIN);
}
COMMAND(modconnectadmin, "sis");

void modlanconnect()
{
    modprotocol = true;
    connectserv_(NULL);
}
COMMAND(modlanconnect, "");

void disconnect(int onlyclean, int async)
{
    bool cleanup = onlyclean!=0;
    if(curpeer)
    {
        if(!discmillis)
        {
            enet_peer_disconnect(curpeer, DISC_BECAUSE);
            enet_host_flush(clienthost);
            discmillis = totalmillis;
        }
        if(curpeer->state!=ENET_PEER_STATE_DISCONNECTED)
        {
            if(async) return;
            enet_peer_reset(curpeer);
        }
        curpeer = NULL;
        discmillis = 0;
        connected = 0;
        conoutf("disconnected");
        cleanup = true;
    }

    if(cleanup)
    {
        player1->clientnum = -1;
        player1->lifesequence = 0;
        player1->clientrole = CR_DEFAULT;
        lastpm = -1;
        kickallbots();
        loopv(players) zapplayer(players[i]);
        clearvote();
        audiomgr.clearworldsounds(false);
        localdisconnect();
    }
    if(!onlyclean) localconnect();
    exechook(HOOK_SP_MP, "onDisconnect", "%d", -1);
}

void trydisconnect()
{
    if(connpeer)
    {
        conoutf("aborting connection attempt");
        abortconnect();
        return;
    }
    if(!curpeer)
    {
        conoutf("not connected");
        return;
    }
    conoutf("attempting to disconnect...");
    disconnect(0, !discmillis);
}
COMMANDN(disconnect, trydisconnect, "");

// core game function: ingame chat

void _toserver(char *text, int msg, int msgt)
{
    bool toteam = text && text[0] == '%' && (m_teammode || team_isspect(player1->team));
    if(!toteam && text[0] == '%' && strlen(text) > 1) text++; // convert team-text to normal-text if no team-mode is active
    if(toteam) text++;
    filtertext(text, text, FTXT__CHAT);
    if(servstate.mastermode == MM_MATCH && servstate.matchteamsize && !team_isactive(player1->team) && !(player1->team == TEAM_SPECT && player1->clientrole == CR_ADMIN)) toteam = true; // spect chat
    if(*text) addmsg(toteam ? msgt : msg, "rs", text);
}

void toserver(char *text)
{
    _toserver(text, SV_TEXT, SV_TEAMTEXT);
}
COMMANDN(say, toserver, "c");

void toserverme(char *text)
{
    _toserver(text, SV_TEXTME, SV_TEAMTEXTME);
}
COMMANDN(me, toserverme, "c");

void pm(char *text)
{
    char *msg;
    int cn = (int) strtol(text, &msg, 10);
    if(msg != text && getclient(cn))
    {
        filtertext(msg, msg, FTXT__CHAT | FTXT_CROPWHITE_LEAD);
        if(*msg) addmsg(SV_TEXTPRIVATE, "ris", cn, msg);
    }
    else conoutf("\f3pm: invalid client number specified");
}
COMMAND(pm, "c");

void echo(char *text)
{
    char *b, *s = strtok_r(text, "\n", &b);
    do
    {
        conoutf("%s", s ? s : "");
        s = strtok_r(NULL, "\n", &b);
    }
    while(s);
}
COMMAND(echo, "c");

VARP(allowhudechos, 0, 1, 1);

void hudecho(char *text)
{
    char *b, *s = strtok_r(text, "\n", &b);
    void (*outf)(const char *s, ...) = allowhudechos ? hudoutf : conoutf;
    do
    {
        outf("%s", s ? s : "");
        s = strtok_r(NULL, "\n", &b);
    }
    while(s);
}
COMMAND(hudecho, "c");

void whereami()
{
    conoutf("you are at (%.2f,%.2f)", player1->o.x, player1->o.y);
}
COMMAND(whereami, "");

void current_version(char *text)
{
    int version = atoi(text);
    if (version && AC_VERSION<version)
    {
        hudoutf("\f3YOUR VERSION OF IrAutoX IS OUTDATED!");
        conoutf("\f3YOU MUST UPDATE IrAutoX\nplease visit \f2http://irautox.ir/irx \f3for more information");
    }
}
COMMAND(current_version, "s");

void cleanupclient()
{
    abortconnect();
    disconnect(1);
    if(clienthost)
    {
        enet_host_destroy(clienthost);
        clienthost = NULL;
    }
}

// collect c2s messages conveniently

vector<uchar> messages;

void addmsg(int type, const char *fmt, ...)
{
    static uchar buf[MAXTRANS];
    ucharbuf p(buf, MAXTRANS);
    putint(p, type);
    int numi = 1, nums = 0;
    bool reliable = false;
    if(fmt)
    {
        va_list args;
        va_start(args, fmt);
        while(*fmt) switch(*fmt++)
        {
            case 'r': reliable = true; break;
            case 'v':
            {
                int n = va_arg(args, int);
                int *v = va_arg(args, int *);
                loopi(n) putint(p, v[i]);
                numi += n;
                break;
            }

            case 'i':
            {
                int n = isdigit(*fmt) ? *fmt++-'0' : 1;
                loopi(n) putint(p, va_arg(args, int));
                numi += n;
                break;
            }
            case 'a':
            {
                int n = isdigit(*fmt) ? *fmt++-'0' : 1;
                loopi(n) putaint(p, va_arg(args, int));
                numi += n;
                break;
            }
            case 's':
            {
                const char *t = va_arg(args, const char *);
                sendstring(t, p); 
                nums++; 
                break;
            }
        }
        va_end(args);
    }
    int num = nums?0:numi, msgsize = msgsizelookup(type);
    if(msgsize && num!=msgsize) { fatal("inconsistent msg size for %d (%d != %d)", type, num, msgsize); }
    int len = p.length();
    messages.add(len&0xFF);
    messages.add((len>>8)|(reliable ? 0x80 : 0));
    loopi(len) messages.add(buf[i]);
}

static int lastupdate = -1000, lastping = 0;
bool sendmapidenttoserver = false;

void sendpackettoserv(int chan, ENetPacket *packet)
{
    if(curpeer) enet_peer_send(curpeer, chan, packet);
    else localclienttoserver(chan, packet);
}

void c2skeepalive()
{
    if(clienthost && (curpeer || connpeer)) enet_host_service(clienthost, NULL, 0);
}

extern string masterpwd;
bool sv_pos = true;

void c2sinfo(playerent *d)                  // send update to the server
{
    if(d->clientnum<0) return;              // we haven't had a welcome message from the server yet
    if(totalmillis-lastupdate<40) return;    // don't update faster than 25fps

    if(d->state==CS_ALIVE || d->state==CS_EDITING)
    {
        ASSERT(!(d->crouching && d->onladder)); // onladder is never set while crouching - and we're going to rely on it ;)
        ASSERT(!(d->move < -1 || d->move > 1 || d->strafe < -1 || d->strafe > 1));
        packetbuf q(100);
        int cn = d->clientnum,
            x = (int)(d->o.x*DMF + 0.5f),          // quantize coordinates to 1/16th of a cube, between 1 and 3 bytes
            y = (int)(d->o.y*DMF + 0.5f),
            z = (int)floorf((d->o.z - d->eyeheight)*DMF + 0.5f),
            zsign = z < 0 ? 1 : 0,
            ya = encodeyaw(d->yaw),
            pi = encodepitch(d->pitch),
            dx = (int)floorf(d->vel.x*DVELF + 0.5f),
            dy = (int)floorf(d->vel.y*DVELF + 0.5f),
            dz = (int)floorf(d->vel.z*DVELF + 0.5f);
        int f = (d->strafe + 4 + d->move * 3 + (d->onladder ? 9 : 0) + (d->crouching ? 18 : 0))     // pack 6 bit into 5 with ternary logic :)
                 | (((int)d->scoping)<<5) | ((d->lifesequence&1)<<6) | (((int)d->onfloor)<<7) | (((int)d->jumpd)<<8) | (((int)(dx||dy||dz))<<9) | (zsign << 10);  // number of used bits: FLAGBITS
        int usefactor = sfactor < 7 ? 7 : sfactor;
        if(zsign) z = -z;
        if(cn >= 0 && cn < 32 &&
            usefactor <= 7 + 3 &&       // map size 7..10
            !((x | y) & ~((1 << (usefactor + 4)) - 1)) &&
            z >= -2047 && z <= 2047 &&
            dx >= -8 && dx <= 7 &&
            dy >= -8 && dy <= 7 &&
            dz >= -8 && dz <= 7)
        { // compact POS packet
            bitbuf<packetbuf> b(q);
            putint(q, SV_POSC + usefactor - 7);
            b.putbits(5, cn);
            b.putbits(usefactor + 4, x);
            b.putbits(usefactor + 4, y);
            b.putbits(YAWBITS, ya);
            b.putbits(PITCHBITS, pi);
            b.putbits(FLAGBITS, f);
            if(f & (1 << 9)) // hasvel
            {
                b.putbits(4, dx + 8);
                b.putbits(4, dy + 8);
                b.putbits(4, dz + 8);
            }
            int s = (b.rembits() - 1 + 8) % 8; // z is encoded with 3..10 bits minimum (fitted to byte boundaries), or full 11 bits if necessary
            if(s < 3) s += 8;
            if(z >= (1 << s)) s = 11;
            b.putbits(1, s == 11 ? 1 : 0);
            b.putbits(s, z);
        }
        else
        { // classic POS packet
            putint(q, SV_POS);
            putint(q, d->clientnum);
            putuint(q, x);
            putuint(q, y);
            putuint(q, z);
            putuintn(q, (ya << (uint64_t)(FLAGBITS + PITCHBITS)) | (pi << FLAGBITS) | f, (YAWBITS + PITCHBITS + FLAGBITS + 7) / 8);
            if(f & (1<<9))
            {
                putint(q, dx);
                putint(q, dy);
                putint(q, dz);
            }
        }
        sendpackettoserv(0, q.finalize());
        d->jumpd = false;
    }

    if(sendmapidenttoserver || messages.length() || totalmillis-lastping>250)
    {
        packetbuf p(MAXTRANS);

        if(sendmapidenttoserver) // new map
        {
            p.reliable();
            putint(p, SV_MAPIDENT);
            putint(p, maploaded);
            putint(p, hdr.maprevision);
            sendmapidenttoserver = false;
        }
        int i = 0;
        while(i < messages.length()) // send messages collected during the previous frames
        {
            int len = messages[i] | ((messages[i+1]&0x7F)<<8);
            if(p.remaining() < len) break;
            if(messages[i+1]&0x80) p.reliable();
            p.put(&messages[i+2], len);
            i += 2 + len;
        }
        messages.remove(0, i);
        if(totalmillis-lastping>250)
        {
            putint(p, SV_PING);
            putint(p, totalmillis);
            lastping = totalmillis;
        }
        if(p.length()) sendpackettoserv(1, p.finalize());
    }

    if(clienthost) enet_host_flush(clienthost);
    lastupdate = totalmillis;
}

int getbuildtype()
{
    return (isbigendian() ? 0x80 : 0 )|(adler((unsigned char *)guns, sizeof(guns)) % 31 << 8)|
        #ifdef WIN32
            0x40 |
        #endif
        #ifdef __APPLE__
            0x20 |
        #endif
        #ifdef _DEBUG
            0x08 |
        #endif
        #ifdef __GNUC__
            0x04 |
        #endif
            0;
}

void sendintro()
{
    packetbuf p(MAXTRANS, ENET_PACKET_FLAG_RELIABLE);
    putint(p, SV_CONNECT);
    putint(p, AC_VERSION);
    putint(p, getbuildtype());
    sendstring(player1->name, p);
    sendstring(genpwdhash(player1->name, clientpassword, sessionid), p);
    sendstring(!lang || strlen(lang) != 2 ? "" : lang, p);
    putint(p, connectrole);
    clientpassword[0] = '\0';
    connectrole = CR_DEFAULT;
    putint(p, player1->nextprimweap->type);
    loopi(2) putint(p, player1->skin(i));
    putint(p, player1->maxroll);
    putint(p, player1->maxrolleffect);
    putint(p, player1->ffov);
    putint(p, player1->scopefov);
    sendstring(getplayerserial(), p);
    sendpackettoserv(1, p.finalize());
}

void gets2c()           // get updates from the server
{
    ENetEvent event;
    if(!clienthost || (!curpeer && !connpeer)) return;
    if(connpeer && totalmillis/3000 > connmillis/3000)
    {
        conoutf("Dar Hal Connect Dadan Beh Server...");
        connmillis = totalmillis;
        ++connattempts;
        if(connattempts > 3)
        {
            conoutf("\f3Beh Server Nmiseh Connect Dad!");
            abortconnect();
            return;
        }
    }
    while(clienthost!=NULL && enet_host_service(clienthost, &event, 0)>0)
    switch(event.type)
    {
        case ENET_EVENT_TYPE_CONNECT:
            disconnect(1);
            curpeer = connpeer;
            connpeer = NULL;
            connected = 1;
            conoutf("Connect Shodi Beh Server");
            exechook(HOOK_SP_MP, "onConnect", "%d", -1);
            throttle();
            if(editmode) toggleedit(true);
            break;

case ENET_EVENT_TYPE_RECEIVE:
{
    extern packetqueue pktlogger;
    pktlogger.queue(event.packet);

    bool is_voice = false;

    if(event.channelID == 1 && event.packet->dataLength >= 8)
    {
        const uchar *data = (const uchar *)event.packet->data;

        int magic =
            (int(data[0]) << 24) |
            (int(data[1]) << 16) |
            (int(data[2]) << 8) |
            int(data[3]);

        if(magic == VOICE_PACKET_MAGIC)
        {
            int sender = int(data[4]);
            int voice_flags = int(data[5]);
            int voice_mode = voice_flags & 0x01;
            bool voice_test = (voice_flags & 0x80) != 0;
            int len = int(data[6]) | (int(data[7]) << 8);

            if(sender >= 0 &&
               sender < 256 &&
               (voice_flags & 0x7E) == 0 &&
               (sender != getclientnum() || voice_test) &&
               len > 0 &&
               len <= VOICE_MAX_FRAME &&
               event.packet->dataLength == 8 + len)
            {
                voicechat_receive(
                    sender,
                    data + 8,
                    len
                );

                is_voice = true;
            }
        }
    }

    if(!is_voice)
    {
        if(discmillis)
            conoutf("Dar Hal Talash Baray Disconnect...");
        else
            servertoclient(
                event.channelID,
                event.packet->data,
                (int)event.packet->dataLength
            );
    }

    break;
}

        case ENET_EVENT_TYPE_DISCONNECT:
        {
            if(event.peer==connpeer)
            {
                conoutf("\f3Nmiseh Beh Server Connect Dad!");
                abortconnect();
            }
            else
            {
                if(!discmillis || event.data) conoutf("\f3Nett Ghat Shod , disconnecting (%s) ...", disc_reason(event.data));
                disconnect();
            }
            return;
        }

        default:
            break;
    }
}

// sendmap/getmap commands, should be replaced by more intuitive map downloading

vector<char *> securemaps;

COMMANDF(resetsecuremaps, "", () { securemaps.deletearrays(); });
COMMANDF(securemap, "s", (char *map) { if(map) securemaps.add(newstring(map)); });

bool securemapcheck(const char *map, bool msg)
{
    if(strstr(map, "maps/")==map || strstr(map, "maps\\")==map) map += strlen("maps/");
    loopv(securemaps) if(!strcmp(securemaps[i], map))
    {
        if(msg)
        {
            conoutf("\f3Map \f4%s\f3 In Map Ghabel Edit Nmibashad.", map);
            if(curpeer)
            {
                conoutf("\f3Agar In Error Ra Daryaft Kardid Hatman Noskeh Shoma Ya Server Ghadimi Mimashad");
                conoutf("\f3Shoma Mitavanid Noskeh Jadid Ra Az \f1http://irautox.ir/irx Daryaft Konid");
            }
        }
        return true;
    }
    return false;
}

void sendmap(char *mapname)
{
    if(!*mapname) mapname = getclientmap();
    if(securemapcheck(mapname)) return;
    if(gamemode == GMODE_COOPEDIT && !strcmp(getclientmap(), mapname)) save_world(mapname, true, false); // skip optimisations, don't add undos

    int mapsize, cfgsize, cfgsizegz, revision;
    uchar *mapdata = readmap(path(mapname), &mapsize, &revision);
    if(!mapdata) return;
    uchar *cfgdata = readmcfggz(path(mapname), &cfgsize, &cfgsizegz);
    if(!cfgdata) { cfgsize = 0; cfgsizegz = 0; }

    packetbuf p(MAXTRANS + mapsize + cfgsizegz, ENET_PACKET_FLAG_RELIABLE);

    putint(p, SV_SENDMAP);
    sendstring(mapname, p);
    putint(p, mapsize);
    putint(p, cfgsize);
    putint(p, cfgsizegz);
    putint(p, revision);
    if(MAXMAPSENDSIZE - p.length() < mapsize + cfgsizegz || cfgsize > MAXCFGFILESIZE)
    {
        conoutf("map %s Por Hajm Ast", mapname);
        delete[] mapdata;
        if(cfgsize) delete[] cfgdata;
        return;
    }
    p.put(mapdata, mapsize);
    delete[] mapdata;
    if(cfgsizegz)
    {
        p.put(cfgdata, cfgsizegz);
        delete[] cfgdata;
    }

    sendpackettoserv(2, p.finalize());
    conoutf("Ferstadan Map %s Beh Server...", mapname);
}
COMMAND(sendmap, "s");

void getmap(char *name, char *callback)
{
    if((!name || !*name)
        || (curpeer && !strcmp(name, getclientmap())) )
    {
        conoutf("Dar Hal Daryaft Map Az Server...");
        packetbuf p(10, ENET_PACKET_FLAG_RELIABLE);
        putint(p, SV_RECVMAP);
        sendpackettoserv(2, p.finalize());
    }
    else
    {
        requirepackage(PCK_MAP, name);
        if(downloadpackages(false))
        {
            if(callback && *callback) execute(callback);
            conoutf("map %s Ba Movafaghit Load Shod", name);
        }
        else conoutf("\f3map download Nashod");
    }
}
COMMAND(getmap, "ss");

void deleteservermap(char *mapname)
{
    const char *name = behindpath(mapname);
    if(!*name || securemapcheck(name)) return;
    addmsg(SV_REMOVEMAP, "rs", name);
}
COMMAND(deleteservermap, "s");

string demosubpath;
void getdemo(int *idx, char *dsp)
{
    if(!multiplayer(NULL))
    {
        conoutf("\f3Getting demo from server is not available in singleplayer");
        return;
    }
    if(dsp && dsp[0]) formatstring(demosubpath)("%s/", dsp);
    else copystring(demosubpath, "");
    if(*idx<=0) conoutf("getting demo...");
    else conoutf("getting demo %d...", *idx);
    addmsg(SV_GETDEMO, "ri", *idx);
}
COMMAND(getdemo, "is");

void listdemos()
{
    if(!multiplayer(NULL))
    {
        conoutf("\f3Listing demos from server is not available in singleplayer");
        return;
    }
    conoutf("listing demos...");
    addmsg(SV_LISTDEMOS, "r");
}
COMMAND(listdemos, "");

void shiftgametime(int newmillis)
{
    if(!watchingdemo) { conoutf("You have to be watching a demo to change game time"); return; }

    newmillis = max(0, newmillis);
    if(newmillis > gametimemaximum) { conoutf("Invalid time specified"); return; }

    int gamemillis = gametimecurrent + (lastmillis - lastgametimeupdate);
    if(newmillis < gamemillis)
    {
        // if rewinding
        if(!curdemofile || !curdemofile[0]) return;
        watchingdemo = false;
        callvote(SA_MAP, curdemofile, "-1", "0");
        skipmillis = newmillis;
    }
    else
    {
        skipmillis = newmillis - gamemillis;
    }
}

void setminutesremaining(char *minutes)
{
    if(*minutes) shiftgametime(gametimemaximum - ATOI(minutes) * 60000);
}
COMMANDN(setmr, setminutesremaining, "s");

void rewinddemo(char *seconds)
{
    int gamemillis = gametimecurrent+(lastmillis-lastgametimeupdate);
    if(*seconds) shiftgametime(gamemillis - ATOI(seconds) * 1000);
}
COMMANDN(rewind, rewinddemo, "s");


COMMANDF(watchingdemo, "", () { intret(watchingdemo); });

COMMANDF(systime, "", () { result(numtime()); });
COMMANDF(timestamp, "", () { result(timestring(true, "%Y %m %d %H %M %S")); });
COMMANDF(datestring, "", () { result(timestring(true, "%c")); });

COMMANDF(timestring, "", ()
{
    const char *res = timestring(true, "%H:%M:%S");
    result(res[0] == '0' ? res + 1 : res);
});

COMMANDF(millis, "", () { intret(totalmillis); });

COMMANDN(setclipboardtext, SDL_SetClipboardText, "s");
