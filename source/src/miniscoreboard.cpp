// Native port of the supplied MI mini_scoreboard plugin (clivebublik).
#include "cube.h"
#include "voicechat.h"
#include "miniscoreboard.h"
#include "miniscoreboard_assets.h"
#include <zlib.h>

VARP(miniscoreboard, 0, 1, 1);
VARP(miniscoreboardscale, 50, 100, 150);
VARP(miniscoreboardx, -1000, 0, 1000);
VARP(miniscoreboardy, -1000, 0, 1000);
// 0..8: top-left through bottom-right, in row-major order.
VARP(miniscoreboardalign, 0, 1, 8);

namespace
{
    const miassets::Font *const fonts[] =
    {
        &miassets::regular, &miassets::bold, &miassets::light, &miassets::person
    };
    GLuint textures[5] = {0};

    struct Color
    {
        float r,g,b;
        Color(int rgb) : r(((rgb>>16)&255)/255.0f),g(((rgb>>8)&255)/255.0f),b((rgb&255)/255.0f) {}
    };

    const Color blue(0x80C8FF), red(0xFF6347), white(0xFFFFFF), black(0x000000);

    bool upload(int index, int w, int h, GLenum format, const unsigned char *data, unsigned bytes)
    {
        if(textures[index]) return true;
        const unsigned expected=w*h*(format==GL_RGBA?4:1);
        unsigned char *pixels=new unsigned char[expected];
        uLongf len=expected;
        if(uncompress(pixels,&len,data,bytes)!=Z_OK || len!=expected)
        {
            delete[] pixels;
            return false;
        }
        glGenTextures(1,&textures[index]);
        glBindTexture(GL_TEXTURE_2D,textures[index]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,format,w,h,0,format,GL_UNSIGNED_BYTE,pixels);
        delete[] pixels;
        return textures[index]!=0;
    }

    bool loadassets()
    {
        for(int i=0;i<4;i++)
        {
            const miassets::Font &f=*fonts[i];
            if(!upload(i,f.width,f.height,GL_ALPHA,f.data,f.bytes)) return false;
        }
        return upload(4,miassets::image_width,miassets::image_height,GL_RGBA,
                      miassets::image_data,sizeof(miassets::image_data));
    }

    void tint(Color c,float alpha) { glColor4f(c.r,c.g,c.b,alpha); }

    void quadmi(float x,float y,float w,float h,float u0,float v0,float u1,float v1)
    {
        glTexCoord2f(u0,v0); glVertex2f(x,y);
        glTexCoord2f(u1,v0); glVertex2f(x+w,y);
        glTexCoord2f(u1,v1); glVertex2f(x+w,y+h);
        glTexCoord2f(u0,v1); glVertex2f(x,y+h);
    }

    void rect(float x,float y,float w,float h,Color c,float alpha)
    {
        glDisable(GL_TEXTURE_2D);
        tint(c,alpha);
        glBegin(GL_QUADS);
        glVertex2f(x,y); glVertex2f(x+w,y); glVertex2f(x+w,y+h); glVertex2f(x,y+h);
        glEnd();
    }

    void gradient(float x,float y,float w,float h,Color c,float start,float end)
    {
        glDisable(GL_TEXTURE_2D);
        glBegin(GL_QUADS);
        tint(c,start); glVertex2f(x,y); glVertex2f(x+w,y);
        tint(c,end); glVertex2f(x+w,y+h); glVertex2f(x,y+h);
        glEnd();
    }

    void sprite(const miassets::Sprite &s,float x,float y,float w,float h,float alpha)
    {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,textures[4]);
        tint(white,alpha);
        glBegin(GL_QUADS);
        quadmi(x,y,w,h,float(s.x)/miassets::image_width,float(s.y)/miassets::image_height,
               float(s.x+s.w)/miassets::image_width,float(s.y+s.h)/miassets::image_height);
        glEnd();
    }

    unsigned codepoint(const char *&s)
    {
        unsigned c=(unsigned char)*s++;
        if(c==12) { if(*s) ++s; return 0; }
        if(c<32) return 0;
        const int n=c>=0xF0 && c<=0xF4?3:c>=0xE0 && c<0xF0?2:c>=0xC2 && c<0xE0?1:0;
        if(!n) return c;
        unsigned v=c&(0x7F>>(n+1));
        for(int i=0;i<n;i++)
        {
            const unsigned b=(unsigned char)s[i];
            if((b&0xC0)!=0x80) return c;
            v=(v<<6)|(b&63);
        }
        s+=n;
        return v;
    }

    const miassets::Glyph *findglyph(const miassets::Font &f,unsigned c)
    {
        unsigned lo=0,hi=f.count;
        while(lo<hi)
        {
            unsigned mid=lo+(hi-lo)/2;
            if(f.glyphs[mid].code<c) lo=mid+1; else hi=mid;
        }
        return lo<f.count && f.glyphs[lo].code==c ? &f.glyphs[lo] : NULL;
    }

    const miassets::Glyph *glyph(const miassets::Font &f,unsigned c)
    {
        if(!c) return NULL;
        const miassets::Glyph *g=findglyph(f,c);
        return g?g:findglyph(f,'?');
    }

    struct Bounds
    {
        float left,right,top,bottom;
        bool ink;
        Bounds():left(0),right(0),top(0),bottom(0),ink(false){}
        float width() const { return right-left; }
    };

    Bounds bounds(int font,const char *s,float px)
    {
        const miassets::Font &f=*fonts[font];
        const float scale=px/f.size;
        Bounds b;
        float pen=0;
        while(*s)
        {
            const miassets::Glyph *g=glyph(f,codepoint(s));
            if(!g) continue;
            if(g->w && g->h)
            {
                b.left=min(b.left,pen+g->left*scale);
                b.right=max(b.right,pen+(g->left+g->w)*scale);
                const float t=g->top*scale,bt=(g->top+g->h)*scale;
                b.top=b.ink?min(b.top,t):t;
                b.bottom=b.ink?max(b.bottom,bt):bt;
                b.ink=true;
            }
            pen+=g->advance64*scale/64;
            b.right=max(b.right,pen);
        }
        return b;
    }

    void label(int font,const char *s,float cx,float cy,float px,float maxwidth,Color c,float alpha)
    {
        const miassets::Font &f=*fonts[font];
        Bounds b=bounds(font,s,px);
        if(b.width()>maxwidth) { px*=maxwidth/b.width(); b=bounds(font,s,px); }
        const float scale=px/f.size;
        float x=cx-b.width()/2-b.left, base=cy-(b.top+b.bottom)/2;
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,textures[font]);
        tint(c,alpha);
        glBegin(GL_QUADS);
        while(*s)
        {
            const miassets::Glyph *g=glyph(f,codepoint(s));
            if(!g) continue;
            if(g->w && g->h)
                quadmi(x+g->left*scale,base+g->top*scale,g->w*scale,g->h*scale,
                       float(g->x)/f.width,float(g->y)/f.height,
                       float(g->x+g->w)/f.width,float(g->y+g->h)/f.height);
            x+=g->advance64*scale/64;
        }
        glEnd();
    }

    void nickname(const char *name,float x,float y,float alpha)
    {
        string shown;
        copystring(shown,name && *name ? name : "?");
        if(bounds(1,shown,10).width()>50)
        {
            // Trim only at codepoint boundaries. Never render an engine color escape.
            const char *s=shown;
            int last=0;
            while(*s)
            {
                codepoint(s);
                const int n=int(s-shown);
                string candidate;
                memcpy(candidate,shown,n);
                candidate[n]=0;
                concatstring(candidate,"...");
                if(bounds(1,candidate,10).width()>50) break;
                last=n;
            }
            shown[last]=0;
            concatstring(shown,"...");
        }
        label(1,shown,x+27,y+7.5f,10,50,white,alpha);
    }

    bool alive(const playerent *p) { return p->state==CS_ALIVE || p->state==CS_LAGGED; }

    bool validplayer(const playerent *p)
    {
        return p && team_isactive(p->team) && p->state!=CS_SPECTATE;
    }

    int rankcmp(playerent **a,playerent **b)
    {
        if(m_flags_ && (*a)->flagscore!=(*b)->flagscore) return (*a)->flagscore>(*b)->flagscore?-1:1;
        if((*a)->frags!=(*b)->frags) return (*a)->frags>(*b)->frags?-1:1;
        if((*a)->deaths!=(*b)->deaths) return (*a)->deaths<(*b)->deaths?-1:1;
        return (*a)->clientnum<(*b)->clientnum?-1:(*a)->clientnum>(*b)->clientnum?1:0;
    }

    void drawplayer(const playerent *p,float x,float y,bool names,bool neutral)
    {
        const float opacity=alive(p)?1.0f:0.3f;
        const bool local=p==player1 && !watchingdemo;
        const Color team=neutral?white:(p->team==TEAM_RVSF?blue:red);
        if(names)
        {
            rect(x,y,54,15,black,0.70f*opacity);
            nickname(p->name,x,y,opacity);
            y+=15;
        }
        rect(x,y,54,54,local?white:team,opacity);
        rect(x+1,y+1,52,52,black,0.85f*opacity);
        sprite(p->team==TEAM_RVSF?miassets::blue:miassets::red,x+1,y+1,52,52,opacity);
        if(p->muted && !local)
        {
            rect(x+1,y+1,52,52,Color(0xE53935),0.33f*opacity);
            sprite(miassets::muted,x+15,y+15,24,24,opacity);
        }
        else if(local?voicechat_is_speaking():voicechat_is_remote_speaking(p->clientnum))
        {
            const int frame=(totalmillis/200)%3;
            sprite(frame==0?miassets::voice1:frame==1?miassets::voice2:miassets::voice3,x+14,y+14,26,26,opacity);
        }
    }

    void drawside(vector<playerent *> &team,float edge,bool left,bool neutral)
    {
        const int count=team.length();
        if(!count) return;
        team.sort(rankcmp);
        const bool grouped=count>10, names=count<8;
        const int visible=min(count,10);
        // Original MI groups alive players before dead in crowded teams.
        vector<playerent *> ordered;
        if(grouped)
        {
            loopv(team) if(alive(team[i])) ordered.add(team[i]);
            loopv(team) if(!alive(team[i])) ordered.add(team[i]);
        }
        else ordered=team;
        const float desired=visible*57.0f+(grouped?17.0f:0.0f);
        const float s=min(1.0f,399.0f/desired);
        glPushMatrix();
        glTranslatef(edge,0,0);
        glScalef(s,s,1);
        for(int i=0;i<visible;i++)
        {
            const float x=left?-55.5f-i*57.0f:1.5f+i*57.0f;
            drawplayer(ordered[i],x,0,names,neutral);
        }
        if(grouped)
        {
            const float x=left?-visible*57.0f-15.5f:visible*57.0f+1.5f;
            rect(x,0,14,54,black,0.7f);
            for(int i=0;i<3;i++) rect(x+6,17+i*9,3,3,white,0.85f);
        }
        glPopMatrix();
    }

    void alivecount(int count,float cx,Color c)
    {
        defformatstring(value)("%d",count);
        label(1,value,cx,83,21,39,c,1.0f);
        label(2,"ALIVE",cx,96,8,39,white,0.85f);
    }

    void centerpanel(int leftscore,int rightscore,int leftalive,int rightalive,bool teammode)
    {
        rect(-42,0,84,34,black,0.70f);
        rect(-42,33,84,1,white,0.25f);
        gradient(-42,34,84,67,black,0.70f,0.0f);
        sprite(miassets::background,-42,0,84,101,0.2f);
        char clocktext[16]="--:--";
        int remaining = -1;
        if(intermission) remaining = 0;
        else if(m_roundtdm && roundphase != ROUND_WAIT) remaining = roundremaining();
        else if(!m_roundtdm && gametimemaximum > 0)
            remaining = max(0, gametimemaximum - gametimecurrent - max(0,lastmillis-lastgametimeupdate));
        if(remaining >= 0)
        {
            const int seconds = (remaining + 999)/1000;
            formatstring(clocktext)("%02d:%02d",seconds/60,seconds%60);
        }
        if(m_roundtdm && roundphase == ROUND_WAIT && !intermission)
            label(2,"WAIT",0,17,19,80,white,1);
        else if(m_roundtdm && roundphase == ROUND_BREAK && !intermission)
        {
            const char *result = roundwinner == TEAM_RVSF ? "BLUE WINS" : roundwinner == TEAM_CLA ? "RED WINS" : "ROUND DRAW";
            label(2,result,0,7,10,80,roundwinner == TEAM_RVSF ? blue : roundwinner == TEAM_CLA ? red : white,1);
            label(1,clocktext,0,22,22,80,white,1);
        }
        else if(m_roundtdm && roundphase == ROUND_START && !intermission)
            label(2,"GET READY",0,17,15,80,white,1);
        else if(m_roundtdm && roundphase == ROUND_LIVE && remaining == 0 && !intermission)
            label(2,"OVERTIME",0,17,16,80,white,1);
        else label(1,clocktext,0,17,26,80,white,1);
        if(teammode)
        {
            gradient(-0.5f,34,1,67,white,0.25f,0);
            defformatstring(l)("%d",leftscore);
            defformatstring(r)("%d",rightscore);
            label(1,l,-21,53,26,39,blue,1);
            label(1,r,21,53,26,39,red,1);
            alivecount(leftalive,-21,blue);
            alivecount(rightalive,21,red);
        }
        else
        {
            label(1,"FFA",0,46,16,80,white,0.9f);
            defformatstring(frags)("%d",leftscore);
            label(1,frags,0,65,21,80,white,1);
            alivecount(leftalive,0,white);
        }
    }
}

void miniscoreboard_cleanup()
{
    glDeleteTextures(5,textures);
    memset(textures,0,sizeof(textures));
}

void miniscoreboard_render()
{
    if(!miniscoreboard || !player1 || editmode || menuvisible() || !getclientmap()[0] || VIRTW<=20) return;

    vector<playerent *> left,right,roster;
    if(!watchingdemo && validplayer(player1)) roster.add(player1);
    loopv(players) if(players[i]!=player1 && validplayer(players[i])) roster.add(players[i]);
    int leftalive=0,rightalive=0,leftscore=0,rightscore=0;
    const bool teams=m_teammode;
    if(teams)
    {
        int scores[4];
        calcteamscores(scores);
        const int off=m_flags_?0:2;
        leftscore=scores[TEAM_RVSF+off]; rightscore=scores[TEAM_CLA+off];
        loopv(roster)
        {
            playerent *p=roster[i];
            if(p->team==TEAM_RVSF) { left.add(p); if(alive(p)) ++leftalive; }
            else { right.add(p); if(alive(p)) ++rightalive; }
        }
    }
    else
    {
        // No fabricated red/blue team scores in free-for-all modes.
        if(roster.length()) roster.sort(rankcmp);
        leftscore=watchingdemo?0:player1->frags;
        loopv(roster)
        {
            if(alive(roster[i])) ++leftalive;
            if(i%2) right.add(roster[i]); else left.add(roster[i]);
        }
    }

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
    if(glActiveTexture_) glActiveTexture_(GL_TEXTURE0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    if(loadassets())
    {
        const float scale=min(VIRTH*0.97f/988.0f*miniscoreboardscale/100.0f,(VIRTW-20)/988.0f);
        const float w=988*scale,h=101*scale;
        float x=miniscoreboardalign%3==0?10+w/2:miniscoreboardalign%3==1?VIRTW/2.0f:VIRTW-10-w/2;
        float y=miniscoreboardalign/3==0?10*scale:miniscoreboardalign/3==1?(VIRTH-h)/2:VIRTH-h-10*scale;
        x=clamp(x+miniscoreboardx*scale,w/2,VIRTW-w/2);
        y=clamp(y+miniscoreboardy*scale,0.0f,VIRTH-h);
        glTranslatef(x,y,0);
        glScalef(scale,scale,1);
        centerpanel(leftscore,rightscore,leftalive,rightalive,teams);
        drawside(left,-43.5f,true,!teams);
        drawside(right,43.5f,false,!teams);
    }
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(previousmatrix);
    glPopClientAttrib();
    glPopAttrib();
}
