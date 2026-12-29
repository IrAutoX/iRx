#include "cube.h"
#include "killfeed.h"

struct killfeedentry
{
    string killer;
    string victim;
    int weapon;
    bool special;
    int millis;
};

static vector<killfeedentry> entries;
static Texture *headshottex=NULL;
static Texture *headshottex_hs=NULL;

void killfeed_add(const char *killer,const char *victim,int weapon,bool special)
{
    killfeedentry &e=entries.add();
    copystring(e.killer,killer?killer:"World");
    copystring(e.victim,victim?victim:"Unknown");
    e.weapon=weapon;
    e.special=special;
    e.millis=lastmillis;
    while(entries.length()>3) entries.remove(0);
}

void killfeed_clear()
{
    entries.shrink(0);
}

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

void killfeed_render()
{
    if(!headshottex) headshottex=textureload("packages/misc/hs.png",3);
    if(!headshottex_hs) headshottex_hs=textureload("packages/misc/hs2.png",3);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0,VIRTW,VIRTH,0,-1,1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);

    pushfont("default");

    irx_logo();

    const float ts=0.42f;
    const int boxh=54;
    const int img=42;
    const int gap=7;
    const int maxw=560;
    const int minw=250;
    const int textmax=maxw-img-28;

    int y=VIRTH/2-125;
    int shown=0;

    for(int i=entries.length()-1;i>=0&&shown<3;i--)
    {
        killfeedentry &e=entries[i];
        int age=lastmillis-e.millis;

        if(age>5000)
            continue;

        float alpha=1.0f;
        float slide=0.0f;

        if(age<250)
        {
            float t=float(age)/250.0f;
            alpha=t;
            slide=-30.0f*(1.0f-t);
        }
        else if(age>4000)
            alpha=float(5000-age)/1000.0f;

        int bx=VIRTW-18-maxw+int(slide);
        int by=y;

        const char *weaponname = valid_weapon(e.weapon) ? gunnames[e.weapon] : "unknown";
        defformatstring(display)("%s   %s   %s%s",e.killer,weaponname,e.victim,e.special?"   HEADSHOT":"");

        int tw=int(float(text_width(display))*ts);

        if(tw>textmax)
        {
            int len=strlen(display);
            while(len>6)
            {
                display[len-1]='\0';
                tw=int(float(text_width(display))*ts);
                if(tw<=textmax)
                    break;
                len--;
            }
        }

        int boxw=tw+img+24;

        if(boxw<minw)
            boxw=minw;

        if(boxw>maxw)
            boxw=maxw;

        bx=VIRTW-18-boxw+int(slide);

        glDisable(GL_TEXTURE_2D);

        glColor4f(0.008f,0.01f,0.016f,0.92f*alpha);
        glBegin(GL_QUADS);
        glVertex2f(bx,by);
        glVertex2f(bx+boxw,by);
        glVertex2f(bx+boxw,by+boxh);
        glVertex2f(bx,by+boxh);
        glEnd();

        glColor4f(1.0f,1.0f,1.0f,0.22f*alpha);
        glBegin(GL_LINE_LOOP);
        glVertex2f(bx,by);
        glVertex2f(bx+boxw,by);
        glVertex2f(bx+boxw,by+boxh);
        glVertex2f(bx,by+boxh);
        glEnd();

        glEnable(GL_TEXTURE_2D);

        Texture *killtex=e.special ? headshottex_hs : headshottex;
        if(killtex)
        {
            const int killimg = e.special ? 32 : img;
            const int killoffset = 6 + (img-killimg)/2;
            glColor4f(1,1,1,alpha);
            glBindTexture(GL_TEXTURE_2D,killtex->id);

            glBegin(GL_QUADS);
            glTexCoord2f(0,0);
            glVertex2f(bx+killoffset,by+killoffset);
            glTexCoord2f(1,0);
            glVertex2f(bx+killoffset+killimg,by+killoffset);
            glTexCoord2f(1,1);
            glVertex2f(bx+killoffset+killimg,by+killoffset+killimg);
            glTexCoord2f(0,1);
            glVertex2f(bx+killoffset,by+killoffset+killimg);
            glEnd();
        }

        int tx=bx+img+13;
        int ty=by+22;

        glColor4f(0,0,0,0.85f*alpha);
        ktext(display,tx+2,ty+2,ts,0,0,0,int(255*alpha));

        if(e.special)
            ktext(display,tx,ty,ts,255,205,90,int(255*alpha));
        else
            ktext(display,tx,ty,ts,255,255,255,int(255*alpha));

        if(age<450)
        {
            float t=float(age)/450.0f;

            if(t>1.0f)
                t=1.0f;

            float px=bx+boxw*t;

            glDisable(GL_TEXTURE_2D);
            glColor4f(1,1,1,(1.0f-t)*0.85f*alpha);

            glBegin(GL_QUADS);
            glVertex2f(px,by);
            glVertex2f(px+3,by);
            glVertex2f(px+3,by+boxh);
            glVertex2f(px,by+boxh);
            glEnd();

            glEnable(GL_TEXTURE_2D);
        }

        y+=boxh+gap;
        shown++;
    }

    popfont();

    glColor4f(1,1,1,1);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST);

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();

    glMatrixMode(GL_MODELVIEW);
}