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

static void ktext(const char *s,int x,int y,float scale,int r,int g,int b,int a)
{
    glPushMatrix();
    glTranslatef(float(x),float(y),0);
    glScalef(scale,scale,1);
    draw_text(s,0,0,r,g,b,a);
    glPopMatrix();
}

static void irx_logo()
{
    const float scale=1.0f;
    const char *a="i";
    const char *b="R";
    const char *c="x";

    int iw=text_width(a);
    int rw=text_width(b);
    int cw=text_width(c);
    int w=iw+rw+cw;

    int pad=12;
    int x=(VIRTW-w)/2;
    int y=22;
    int h=42;

    int phase=lastmillis%3000;
    float flash=0.0f;

    if(phase<550)
    {
        float t=float(phase)/550.0f;
        flash=1.0f-t;
    }

    glDisable(GL_TEXTURE_2D);

    glColor4f(0.005f,0.008f,0.012f,0.94f);
    glBegin(GL_QUADS);
    glVertex2f(x-pad,y-pad);
    glVertex2f(x+w+pad,y-pad);
    glVertex2f(x+w+pad,y+h+pad);
    glVertex2f(x-pad,y+h+pad);
    glEnd();

    glColor4f(1.0f,1.0f,1.0f,0.35f+flash*0.5f);
    glLineWidth(2.0f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x-pad,y-pad);
    glVertex2f(x+w+pad,y-pad);
    glVertex2f(x+w+pad,y+h+pad);
    glVertex2f(x-pad,y+h+pad);
    glEnd();
    glLineWidth(1.0f);

    glEnable(GL_TEXTURE_2D);

    ktext(a,x,y,scale,20+int(flash*35.0f),205+int(flash*40.0f),65+int(flash*120.0f),255);
    ktext(b,x+iw,y,scale,255,255,255,255);
    ktext(c,x+iw+rw,y,scale,255,55+int(flash*100.0f),55+int(flash*100.0f),255);

    if(phase<550)
    {
        float t=float(phase)/550.0f;
        float e=1.0f-t;
        float sx=float(x)-80.0f+(float(w)+160.0f)*t;

        float clipL=float(x-pad);
        float clipR=float(x+w+pad);
        float clipT=float(y-pad);
        float clipB=float(y+h+pad);

        glEnable(GL_SCISSOR_TEST);

        int sy=VIRTH-int(clipB);
        int sh=int(clipB-clipT);

        if(sy<0) sy=0;
        if(sh<0) sh=0;

        glScissor(int(clipL),sy,int(clipR-clipL),sh);

        glDisable(GL_TEXTURE_2D);

        glColor4f(1.0f,1.0f,1.0f,0.07f*e);
        glBegin(GL_QUADS);
        glVertex2f(sx,y-10);
        glVertex2f(sx+30,y-10);
        glVertex2f(sx+72,y+h+10);
        glVertex2f(sx+42,y+h+10);
        glEnd();

        glColor4f(1.0f,1.0f,1.0f,0.9f*e);
        glBegin(GL_QUADS);
        glVertex2f(sx+27,y-6);
        glVertex2f(sx+32,y-6);
        glVertex2f(sx+9,y+h+6);
        glVertex2f(sx+4,y+h+6);
        glEnd();

        if(t<0.65f)
        {
            float le=1.0f-t/0.65f;

            glColor4f(0.4f,0.95f,1.0f,0.75f*le);
            glBegin(GL_LINES);

            glVertex2f(x-5,y+10);
            glVertex2f(x+8,y+20);
            glVertex2f(x+8,y+20);
            glVertex2f(x+2,y+30);

            glVertex2f(x+w+5,y+8);
            glVertex2f(x+w-8,y+19);
            glVertex2f(x+w-8,y+19);
            glVertex2f(x+w+2,y+31);

            glEnd();
        }

        glEnable(GL_TEXTURE_2D);
        glDisable(GL_SCISSOR_TEST);
    }
}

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

void killfeed_render()
{
    while(entries.length() && unsigned(totalmillis-entries[0].millis)>=6000u) entries.remove(0);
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

    // Keep the existing, independent iRx branding.
    pushfont("default");
    irx_logo();
    popfont();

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
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(previousmatrix);
    glPopClientAttrib();
    glPopAttrib();
}
