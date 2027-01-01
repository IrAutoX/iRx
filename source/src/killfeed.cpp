#include "cube.h"
#include "killfeed.h"
#include "killfeed_atlas.h"
#include <zlib.h>

VARP(killfeedfont, 0, 3, 3);
VARP(killfeedscale, 50, 80, 150);

struct killfeedentry
{
    string killer, victim;
    int weapon, killerteam, victimteam, millis;
    bool headshot, suicide, local;
};
static vector<killfeedentry> entries;

void killfeed_add(const char *killer, const char *victim, int weapon, bool headshot,
                  int killerteam, int victimteam, bool suicide, bool local)
{
    while(entries.length() >= 6) entries.remove(0);
    killfeedentry &e = entries.add();
    copystring(e.killer, killer && *killer ? killer : "?");
    copystring(e.victim, victim && *victim ? victim : "?");
    e.weapon = weapon;
    e.killerteam = killerteam;
    e.victimteam = victimteam;
    e.headshot = headshot && !suicide;
    e.suicide = suicide;
    e.local = local;
    e.millis = totalmillis;
}

void killfeed_clear() { entries.shrink(0); }

struct KFColor
{
    float r,g,b;
    KFColor(int rgb) : r(((rgb>>16)&255)/255.0f), g(((rgb>>8)&255)/255.0f), b((rgb&255)/255.0f) {}
};

static KFColor teamcolor(int team, bool background)
{
    if(team == TEAM_CLA) return KFColor(background ? 0x521B10 : 0xFF6347);
    if(team == TEAM_RVSF) return KFColor(background ? 0x00384D : 0x00BFFF);
    return KFColor(background ? 0x141414 : 0xFFFFFF);
}

static const kfatlas::Atlas *const fonts[] =
{
    &kfatlas::bicubik, &kfatlas::spielarcade, &kfatlas::zvezda, &kfatlas::uncage, &kfatlas::icons
};
static GLuint atlastextures[5] = {0};

void killfeed_cleanup()
{
    glDeleteTextures(5, atlastextures);
    memset(atlastextures, 0, sizeof(atlastextures));
}

static bool loadatlas(int index)
{
    if(atlastextures[index]) return true;
    const kfatlas::Atlas &a = *fonts[index];
    const unsigned size = a.width*a.height;
    unsigned char *pixels = new unsigned char[size];
    uLongf len = size;
    if(uncompress(pixels, &len, a.data, a.bytes) != Z_OK || len != size)
    {
        delete[] pixels;
        return false;
    }
    glGenTextures(1, &atlastextures[index]);
    glBindTexture(GL_TEXTURE_2D, atlastextures[index]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, a.width, a.height, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels);
    delete[] pixels;
    return atlastextures[index] != 0;
}

static const kfatlas::Glyph *findglyph(const kfatlas::Atlas &a, unsigned c)
{
    unsigned lo = 0, hi = a.count;
    while(lo < hi)
    {
        unsigned mid = lo + (hi-lo)/2;
        if(a.glyphs[mid].code < c) lo = mid+1;
        else hi = mid;
    }
    if(lo < a.count && a.glyphs[lo].code == c) return &a.glyphs[lo];
    return 0;
}

// Names are untrusted player strings. Read UTF-8 where valid, otherwise one byte;
// do not interpret engine color commands or let them change team colors.
static unsigned nextcode(const char *&s)
{
    unsigned c = (unsigned char)*s++;
    if(c == 12) { if(*s) ++s; return 0; }
    if(c < 32) return 0;
    int n = c >= 0xF0 && c <= 0xF4 ? 3 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xC2 && c < 0xE0 ? 1 : 0;
    if(!n) return c;
    unsigned v = c & (0x7F >> (n+1));
    for(int i=0;i<n;++i)
    {
        unsigned b = (unsigned char)s[i];
        if((b&0xC0) != 0x80) return c;
        v = (v<<6)|(b&63);
    }
    s += n;
    return v;
}

static const kfatlas::Glyph *glyph(const kfatlas::Atlas &a, unsigned c)
{
    if(!c) return 0;
    const kfatlas::Glyph *g = findglyph(a,c);
    return g ? g : findglyph(a,'?');
}

// Measure actual bitmap extents as well as pen advances, including negative
// bearings and italic overhang. These exact bounds drive the panel layout.
struct KFTextBounds
{
    float left, right, top, bottom;
    bool ink;
    KFTextBounds() : left(0), right(0), top(0), bottom(0), ink(false) {}
    float width() const { return right-left; }
};

static KFTextBounds textbounds(int font, const char *s, float px)
{
    const kfatlas::Atlas &a = *fonts[font];
    const float scale = px/a.size;
    KFTextBounds b;
    float pen=0;
    while(*s)
    {
        const kfatlas::Glyph *g=glyph(a,nextcode(s));
        if(!g) continue;
        if(g->w && g->h)
        {
            b.left=min(b.left,pen+g->left*scale);
            b.right=max(b.right,pen+(g->left+g->w)*scale);
            const float top=g->top*scale, bottom=(g->top+g->h)*scale;
            b.top=b.ink?min(b.top,top):top;
            b.bottom=b.ink?max(b.bottom,bottom):bottom;
            b.ink=true;
        }
        pen+=g->advance64*scale/64.0f;
        b.right=max(b.right,pen);
    }
    return b;
}

static void glyphquad(const kfatlas::Atlas &a, const kfatlas::Glyph &g,
                      float x,float y,float w,float h)
{
    if(!g.w || !g.h) return;
    const float u0=float(g.x)/a.width, v0=float(g.y)/a.height;
    const float u1=float(g.x+g.w)/a.width, v1=float(g.y+g.h)/a.height;
    glTexCoord2f(u0,v0); glVertex2f(x,y);
    glTexCoord2f(u1,v0); glVertex2f(x+w,y);
    glTexCoord2f(u1,v1); glVertex2f(x+w,y+h);
    glTexCoord2f(u0,v1); glVertex2f(x,y+h);
}

static void atlastext(int font, const char *s, float x, float center, float px, KFColor color, float alpha)
{
    const kfatlas::Atlas &a = *fonts[font];
    const float scale = px/a.size;
    const KFTextBounds b=textbounds(font,s,px);
    const float base=center-(b.top+b.bottom)*0.5f;
    x-=b.left;
    glBindTexture(GL_TEXTURE_2D, atlastextures[font]);
    glColor4f(color.r,color.g,color.b,alpha);
    glBegin(GL_QUADS);
    while(*s)
    {
        const kfatlas::Glyph *g = glyph(a,nextcode(s));
        if(!g) continue;
        glyphquad(a,*g,x+g->left*scale,base+g->top*scale,g->w*scale,g->h*scale);
        x += g->advance64*scale/64.0f;
    }
    glEnd();
}

static void shadowtext(int font, const char *s, float x, float y, float px, KFColor color, float alpha)
{
    atlastext(font,s,x+1,y+1,px,KFColor(0x1F1F1F),alpha*0.85f);
    atlastext(font,s,x,y,px,color,alpha);
}

// Icons are images, not letters. Fit their trimmed ink into the designated
// slot without using font baselines, advances or transparent side bearings.
struct KFIcon
{
    const kfatlas::Glyph *g;
    float w,h;
    KFIcon() : g(NULL), w(0), h(0) {}
    KFIcon(const char *s,float maxw,float maxh) : g(glyph(*fonts[4],(unsigned char)*s)), w(0), h(0)
    {
        if(!g || !g->w || !g->h) return;
        const float scale=min(maxw/g->w,maxh/g->h);
        w=g->w*scale;
        h=g->h*scale;
    }
};

static void drawicon(const KFIcon &icon,float x,float cy,float alpha)
{
    if(!icon.g || !icon.w || !icon.h) return;
    glBindTexture(GL_TEXTURE_2D,atlastextures[4]);
    glBegin(GL_QUADS);
    glColor4f(0.08f,0.08f,0.08f,alpha*0.85f);
    glyphquad(*fonts[4],*icon.g,x+1,cy-icon.h/2+1,icon.w,icon.h);
    glColor4f(1,1,1,alpha);
    glyphquad(*fonts[4],*icon.g,x,cy-icon.h/2,icon.w,icon.h);
    glEnd();
}

// Rounded horizontal gradient, using the supplied panel's colors.
static void gradientvertex(float x,float y,float l,float w,KFColor a,KFColor b,float alpha)
{
    float t = clamp((x-l)/w,0.0f,1.0f);
    glColor4f(a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t,alpha);
    glVertex2f(x,y);
}

static void panel(float x,float y,float w,float h,float r,KFColor a,KFColor b,float alpha)
{
    glBegin(GL_TRIANGLE_FAN);
    gradientvertex(x+w/2,y+h/2,x,w,a,b,alpha);
    for(int i=0;i<4;i++)
    {
        float cx = (i==0 || i==3) ? x+w-r : x+r;
        float cy = i<2 ? y+h-r : y+r;
        for(int j=0;j<=6;j++)
        {
            float angle=(i*90+j*15)*3.14159265359f/180.0f;
            gradientvertex(cx+r*cosf(angle),cy+r*sinf(angle),x,w,a,b,alpha);
        }
    }
    gradientvertex(x+w,y+h-r,x,w,a,b,alpha);
    glEnd();
}

static const char *weaponicon(int weapon)
{
    // One supplied category glyph for every native engine weapon.
    // The kill feed intentionally renders silhouettes only, not weapon names.
    switch(weapon)
    {
        case GUN_KNIFE: return "j";
        case GUN_PISTOL: return "y";
        case GUN_CARBINE: return "n";
        case GUN_SHOTGUN: return "k";
        case GUN_SUBGUN: return "x";
        case GUN_SNIPER: return "r";
        case GUN_ASSAULT: return "b";
        case GUN_GRENADE: return "h";
        case GUN_AKIMBO: return "s";
        default: return "C";
    }
}

static void uirect(float x,float y,float w,float h,int rgb,float alpha=1)
{
    KFColor c(rgb);
    glDisable(GL_TEXTURE_2D);
    glColor4f(c.r,c.g,c.b,alpha);
    glBegin(GL_QUADS);
    glVertex2f(x,y); glVertex2f(x+w,y); glVertex2f(x+w,y+h); glVertex2f(x,y+h);
    glEnd();
    glEnable(GL_TEXTURE_2D);
}

static void uitext(const char *s,float x,float y,float px,int color=0xE2E9ED,bool center=false,float alpha=1)
{
    // One cached typeface for all native equipment and round UI.
    if(center) x-=textbounds(3,s,px).width()/2;
    atlastext(3,s,x,y,px,KFColor(color),alpha);
}

void irxui_preload()
{
    glPushAttrib(GL_TEXTURE_BIT);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    loadatlas(3);
    loadatlas(4);
    glPopClientAttrib();
    glPopAttrib();
}

static bool roundplatevisible()
{
    return m_roundtdm && !intermission && player1 && roundphase==ROUND_BREAK && roundplatebegin>=0;
}

// Called inside the killfeed's 2D pass, never allocates a separate projection or texture.
void irxroundplate_render()
{
    if(!roundplatevisible() || !loadatlas(3)) return;
    float alpha=min(clamp((lastmillis-roundplatebegin)/220.0f,0.0f,1.0f),
                    clamp(roundremaining()/220.0f,0.0f,1.0f));
    if(alpha<=0) return;
    float u=VIRTH/900.0f, w=min(VIRTW*0.68f,520*u), x=(VIRTW-w)/2, y=VIRTH*0.13f;
    bool draw=roundwinner<0, won=roundwinner==player1->team;
    int accent=draw?0xB9C1C3:roundwinner==TEAM_CLA?0xDA745C:0x64BCD5;
    const char *title=draw?"ROUND DRAW":!team_isactive(player1->team)?"ROUND COMPLETE":won?"ROUND WON":"ROUND LOST";
    uirect(x,y,w,106*u,0x101C25,alpha*.96f);
    uirect(x,y,w,3*u,accent,alpha);
    uitext(title,VIRTW/2,y+26*u,25*u,accent,true,alpha);
    uitext(draw?"Both squads eliminated":roundwinner==TEAM_CLA?"CRIME SECURES THE ROUND":"COUNTER SECURES THE ROUND",VIRTW/2,y+54*u,15*u,0xE2E9ED,true,alpha);
    defformatstring(score)("COUNTER  %d    /    %d  CRIME",roundwins[TEAM_RVSF],roundwins[TEAM_CLA]);
    uitext(score,VIRTW/2,y+84*u,17*u,0xE2E9ED,true,alpha);
}

static int uigun(int item)
{
    return item>=BUY_CARBINE && item<=BUY_GRENADE ? GUN_CARBINE+item : -1;
}

// Draw the installed game asset, not a screenshot or a substitute weapon.
// Restrict the depth clear to the preview and restore the HUD matrices and GL state.
static bool uipreview(const char *name,int skin,float x,float y,float w,float h,bool human)
{
    model *m=loadmodel(name);
    if(!m || screenw<1 || screenh<1 || w<=0 || h<=0) return false;
    int vx=int(x*screenw/VIRTW), vy=int((VIRTH-y-h)*screenh/VIRTH);
    int vw=max(1,int(w*screenw/VIRTW)), vh=max(1,int(h*screenh/VIRTH));
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glViewport(vx,vy,vw,vh);
    glEnable(GL_SCISSOR_TEST); glScissor(vx,vy,vw,vh);
    glDepthMask(GL_TRUE); glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glEnable(GL_TEXTURE_2D);
    float aspect=float(vw)/vh;
    float extent=max(0.5f,human ? max(m->zradius*.62f,m->radius/max(aspect,.1f)*.60f) : max(m->zradius,m->radius/max(aspect,.1f))*.98f);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(-extent*aspect,extent*aspect,-extent,extent,-extent*8,extent*8);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glRotatef(-90,1,0,0);
    glColor4f(1,1,1,1);
    m->startrender();
    m->setskin(skin);
    m->render((human?ANIM_IDLE:ANIM_MAPMODEL)|ANIM_START|ANIM_NOINTERP,0,100,0,vec(0,0,human?-m->zradius*.48f:0),0,human?15:6,0,NULL);
    m->endrender();
    glPopMatrix(); glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(GL_MODELVIEW);
    glPopClientAttrib(); glPopAttrib();
    return true;
}

static float pointerx=.5f,pointery=.5f;
int irxpanel_hover(bool team)
{
    float u=min(VIRTH/900.0f,VIRTW/1080.0f),w=920*u,h=710*u,p=24*u;
    float x=(VIRTW-w)/2,y=(VIRTH-h)/2,mx=pointerx*VIRTW,my=pointery*VIRTH;
    if(team)
    {
        float cw=(w-3*p)/2;
        loopi(2) { float cx=x+p+i*(cw+p); if(mx>=cx && mx<cx+cw && my>=y+86*u && my<y+614*u) return i; }
    }
    else if(mx>=x+p && mx<x+p+320*u && my>=y+105*u && my<y+105*u+64*u*BUY_NUM)
        return int((my-y-105*u)/(64*u));
    return -1;
}
int irxpanel_motion(bool team,int dx,int dy)
{
    pointerx=clamp(pointerx+float(dx)/max(1,screenw),0.0f,1.0f);
    pointery=clamp(pointery+float(dy)/max(1,screenh),0.0f,1.0f);
    return irxpanel_hover(team);
}
void irxpanel_render(bool team,int selected)
{
    GLint previousmatrix; glGetIntegerv(GL_MATRIX_MODE,&previousmatrix);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0,VIRTW,VIRTH,0,-1,1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    if(glActiveTexture_) glActiveTexture_(GL_TEXTURE0);
    glDisable(GL_DEPTH_TEST); glDisable(GL_SCISSOR_TEST); glDisable(GL_CULL_FACE); glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D); glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE); glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    if(loadatlas(3) && loadatlas(4))
    {
        float u=min(VIRTH/900.0f,VIRTW/1080.0f);
        float w=920*u,h=710*u,x=(VIRTW-w)/2,y=(VIRTH-h)/2,p=24*u;
        uirect(0,0,VIRTW,VIRTH,0x070D13,.48f);
        uirect(x,y,w,h,0x171B1C,.98f);
        uirect(x,y,w,5*u,0xB9AA87);
        uitext(team?"CHOOSE TEAM":"BUY EQUIPMENT",x+p,y+36*u,27*u);
        uitext("iRx",x+w-78*u,y+36*u,21*u,0xB9AA87);
        if(team)
        {
            loopi(2)
            {
                float cw=(w-3*p)/2,cx=x+p+i*(cw+p),cy=y+86*u;
                int accent=i==0?0xD97758:0x65C0D6;
                uirect(cx,cy,cw,528*u,selected==i?0x323838:0x222728);
                uirect(cx,cy,cw,4*u,accent);
                uitext(i==0?"CRIME":"COUNTER",cx+18*u,cy+35*u,23*u,accent);
                Texture *tex=textureload(i==0?"packages/models/playermodels/CLA/01.jpg":"packages/models/playermodels/RVSF/01.jpg");
                bool shown=uipreview(i==0?"playermodels/crime":"playermodels",tex?-(int)tex->id:0,cx+14*u,cy+65*u,cw-28*u,380*u,true);
                if(!shown) uitext("MODEL UNAVAILABLE",cx+cw/2,cy+245*u,15*u,0xA7BEC7,true);
                uitext(selected==i?"ENTER / CLICK TO JOIN":"JOIN TEAM",cx+cw/2,cy+487*u,19*u,accent,true);
            }
            uitext("1 / 2   SELECT TEAM     |     ARROWS + ENTER",x+p,y+h-35*u,17*u,0xA7BEC7);
        }
        else
        {
            defformatstring(balance)("%d POINTS     /     %ds LEFT",buypoints,buyseconds());
            uitext(balance,x+p,y+70*u,18*u,0xD5B480);
            float row=64*u, listw=320*u, sy=y+105*u;
            loopi(BUY_NUM)
            {
                float ry=sy+i*row;
                bool active=i==selected;
                uirect(x+p,ry,listw,row-5*u,active?0x404039:0x242927);
                if(active) uirect(x+p,ry,4*u,row-5*u,0xCDBA91);
                defformatstring(label)("%d  %s",i+1,buyname(i));
                uitext(label,x+p+13*u,ry+19*u,19*u);
                defformatstring(price)("%d pts",buyprice(i));
                uitext(price,x+p+13*u,ry+40*u,15*u,buyprice(i)<=buypoints?0xD5B480:0xE18175);
                int gun=uigun(i);
                if(gun>=0) { KFIcon icon(weaponicon(gun),96*u,35*u); drawicon(icon,x+p+listw-15*u-icon.w,ry+28*u,1); }
            }
            selected=clamp(selected,0,BUY_NUM-1);
            float rx=x+listw+2*p,rw=w-listw-3*p,ry=sy;
            uirect(rx,ry,rw,320*u,0x111515);
            int gun=uigun(selected);
            if(gun>=0)
            {
                defformatstring(path)("weapons/%s/world",guns[gun].modelname);
                bool shown=uipreview(gun==GUN_GRENADE?"weapons/grenade/static":path,0,rx+12*u,ry+12*u,rw-24*u,296*u,false);
                if(!shown) { KFIcon icon(weaponicon(gun),rw-42*u,180*u); drawicon(icon,rx+(rw-icon.w)/2,ry+160*u,1); }
            }
            else uitext(selected==BUY_ARMOUR?"BODY ARMOUR":"AMMUNITION",rx+rw/2,ry+160*u,24*u,0xA7BEC7,true);
            uitext(buyname(selected),rx,ry+353*u,26*u);
            defformatstring(price)("%d POINTS",buyprice(selected));
            uitext(price,rx,ry+385*u,18*u,0xD5B480);
            if(gun>=0)
            {
                defformatstring(details)("DAMAGE %d    /    MAGAZINE %d",guns[gun].damage,guns[gun].magsize);
                uitext(details,rx,ry+421*u,17*u,0xA7BEC7);
                uitext(gun==GUN_GRENADE?"Up to two purchases per round":"Equips immediately with ammunition",rx,ry+455*u,16*u,0xA7BEC7);
            }
            else uitext(selected==BUY_ARMOUR?"Restores protection to 100":"Refills primary and pistol reserves",rx,ry+421*u,17*u,0xA7BEC7);
            uitext("1-8 / ENTER   BUY",x+p,y+h-35*u,17*u,0xA7BEC7);
            uitext("B / ESC   CLOSE",rx,y+h-35*u,17*u,0xA7BEC7);
        }
        float mx=pointerx*VIRTW,my=pointery*VIRTH;
        uirect(mx-5*u,my-5*u,10*u,10*u,0xD5B480);
        uirect(mx-2*u,my-2*u,4*u,4*u,0x171B1C);
    }
    glMatrixMode(GL_MODELVIEW); glPopMatrix(); glMatrixMode(GL_PROJECTION); glPopMatrix(); glMatrixMode(previousmatrix);
    glPopClientAttrib(); glPopAttrib();
}

static void devicehud()
{
    if(!m_demolition || !loadatlas(3)) return;
    float u=VIRTH/900.0f,x=VIRTW/2,y=VIRTH*.085f;
    const char *line=!devicesites?"NO OBJECTIVE SITES ON THIS MAP":devicephase==DEVICE_DEFUSED?"DEVICE DISARMED":devicephase==DEVICE_BURST?"SITE DESTROYED":
        devicephase==DEVICE_ARMED || devicephase==DEVICE_DISARM?"DEVICE ACTIVE":player1->team==TEAM_CLA?"REACH SITE A OR B  -  HOLD E":"DEFEND THE SITES  -  HOLD E TO DISARM";
    uirect(x-260*u,y-18*u,520*u,60*u,0x151A1B,.9f);
    uitext(line,x,y,18*u,0xE2E9ED,true);
    if(devicephase==DEVICE_ARMED || devicephase==DEVICE_DISARM)
    {
        defformatstring(t)("SITE %c   %02ds",devicepoint==0?'A':'B',max(0,devicetime-(lastmillis-deviceupdated)+999)/1000);
        uitext(t,x,y+25*u,22*u,0xDE9A65,true);
    }
    else if(devicesites && roundphase==ROUND_LIVE && devicezone()>=0 && player1->team==TEAM_CLA)
        uitext("HOLD E TO PLANT",x,y+25*u,18*u,0xDE9A65,true);
    if(devicephase==DEVICE_PLANT || devicephase==DEVICE_DISARM)
    {
        int duration=devicephase==DEVICE_PLANT?DEVICE_PLANT_MS:DEVICE_DISARM_MS;
        int progress=clamp(deviceprogress+1000*max(0,lastmillis-deviceupdated)/duration,0,1000);
        uirect(x-160*u,y+48*u,320*u,7*u,0x404547);
        uirect(x-160*u,y+48*u,320*u*progress/1000,7*u,0xCDBA91);
        uitext(devicephase==DEVICE_PLANT?"PLANTING":"DISARMING",x,y+70*u,16*u,0xE2E9ED,true);
    }
    if(devicesites && roundphase==ROUND_LIVE)
    {
        vec o=player1->o;
        defformatstring(dist)("A %dm     B %dm",int(o.dist(devicepositions[0])),int(o.dist(devicepositions[1])));
        uitext(dist,x,y+90*u,16*u,0xCDBA91,true);
    }
}
void killfeed_render()
{
    while(entries.length() && unsigned(totalmillis-entries[0].millis)>=6000u) entries.remove(0);
    if(!entries.length() && !roundplatevisible() && !m_demolition) return;
    GLint previousmatrix;
    glGetIntegerv(GL_MATRIX_MODE,&previousmatrix);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0,VIRTW,VIRTH,0,-1,1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    if(glActiveTexture_) glActiveTexture_(GL_TEXTURE0);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);

    const int font = killfeedfont;
    if(entries.length() && loadatlas(font) && loadatlas(4))
    {
        // Original iRx anchor: right side, centered vertically above the
        // crosshair area. Keep it independent of the minimap and UI scale.
        const float u = min(VIRTH/1800.0f*killfeedscale/80.0f, VIRTW/720.0f);
        const float pad=15*u, gap=10*u, height=70*u;
        const float margin=18.0f;
        const float maxwidth=min(740*u,VIRTW*0.78f);
        float y=VIRTH/2-125;
        int shown=0;
        // Match the old HUD's three visible rows, newest at the top.
        for(int i=entries.length()-1;i>=0 && shown<3;--i)
        {
            const killfeedentry &e=entries[i];
            unsigned age=unsigned(totalmillis-e.millis);
            if(age>=6000) continue;
            const float alpha=min(1.0f,age/200.0f)*min(1.0f,(6000-age)/200.0f);
            const float slide=1.0f-min(1.0f,age/300.0f);
            const float ty=y+8*u*slide*slide*slide;
            const char *killer=e.suicide ? "" : e.killer;
            const KFIcon weapon(e.suicide ? "C" : weaponicon(e.weapon),116*u,42*u);
            const KFIcon hs=e.headshot ? KFIcon("D",42*u,42*u) : KFIcon();
            float namepx=39*u;
            const KFTextBounds k=textbounds(font,killer,namepx), v=textbounds(font,e.victim,namepx);
            float kw=k.width(), vw=v.width();
            const float fixed=2*pad+weapon.w+hs.w+gap*(1+(*killer?1:0)+(e.headshot?1:0));
            const float available=max(1.0f,maxwidth-fixed);
            const float nameheight=max(k.bottom-k.top,v.bottom-v.top);
            const float fitwidth=kw+vw>available ? available/(kw+vw) : 1.0f;
            const float fitheight=nameheight>height-2*pad ? (height-2*pad)/nameheight : 1.0f;
            const float namescale=min(fitwidth,fitheight);
            kw*=namescale; vw*=namescale; namepx*=namescale;
            const float contentw=fixed+kw+vw;
            const float w=max(260*u,contentw);
            const float x=VIRTW-margin-w, cy=ty+height/2;
            KFColor ka=teamcolor(e.killerteam,false), va=teamcolor(e.victimteam,false);
            KFColor kb=teamcolor(e.killerteam,true), vb=teamcolor(e.victimteam,true);
            glDisable(GL_TEXTURE_2D);
            if(e.local)
            {
                panel(x,ty,w,height,5*u,ka,va,alpha);
                panel(x+2*u,ty+2*u,w-4*u,height-4*u,3*u,kb,vb,alpha);
            }
            else panel(x,ty,w,height,5*u,kb,vb,alpha);
            glEnable(GL_TEXTURE_2D);
            float tx=x+pad+(w-contentw)*0.5f;
            if(*killer) { shadowtext(font,killer,tx,cy,namepx,ka,alpha); tx+=kw+gap; }
            drawicon(weapon,tx,cy,alpha);
            tx+=weapon.w+gap;
            if(e.headshot) { drawicon(hs,tx,cy,alpha); tx+=hs.w+gap; }
            shadowtext(font,e.victim,tx,cy,namepx,va,alpha);
            y+=height+7*u;
            ++shown;
        }
    }
    devicehud();
    irxroundplate_render();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(previousmatrix);
    glPopClientAttrib();
    glPopAttrib();
}
