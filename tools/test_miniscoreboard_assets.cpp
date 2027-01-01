#include "../source/src/miniscoreboard_assets.h"
#include <zlib.h>
#include <cassert>
#include <vector>

int main()
{
    const miassets::Font *fonts[]={&miassets::regular,&miassets::bold,&miassets::light,&miassets::person};
    for(int i=0;i<4;i++)
    {
        const miassets::Font &f=*fonts[i];
        std::vector<unsigned char> data(f.width*f.height);
        uLongf len=data.size();
        assert(uncompress(&data[0],&len,f.data,f.bytes)==Z_OK && len==data.size());
        for(unsigned j=0;j<f.count;j++)
        {
            const miassets::Glyph &g=f.glyphs[j];
            assert(!j || g.code>f.glyphs[j-1].code);
            assert(g.x>=0 && g.y>=0 && g.w>=0 && g.h>=0 && g.x+g.w<=f.width && g.y+g.h<=f.height);
        }
        const char *required=i==3?"0":"0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz:?.-";
        for(const char *p=required;*p;p++)
        {
            bool found=false;
            for(unsigned j=0;j<f.count;j++) if(f.glyphs[j].code==(unsigned char)*p) { found=true; break; }
            assert(found);
        }
    }
    const int w=miassets::image_width,h=miassets::image_height;
    std::vector<unsigned char> rgba(w*h*4);
    uLongf len=rgba.size();
    assert(uncompress(&rgba[0],&len,miassets::image_data,sizeof(miassets::image_data))==Z_OK && len==rgba.size());
    const miassets::Sprite sprites[]={miassets::blue,miassets::red,miassets::background,miassets::muted,miassets::voice1,miassets::voice2,miassets::voice3};
    for(unsigned i=0;i<sizeof(sprites)/sizeof(sprites[0]);i++)
    {
        const miassets::Sprite &s=sprites[i];
        assert(s.x>=0 && s.y>=0 && s.w>0 && s.h>0 && s.x+s.w<=w && s.y+s.h<=h);
        bool hasink=false;
        for(int y=0;y<s.h;y++) for(int x=0;x<s.w;x++) hasink |= rgba[((s.y+y)*w+s.x+x)*4+3]!=0;
        assert(hasink);
        for(unsigned j=0;j<i;j++)
        {
            const miassets::Sprite &t=sprites[j];
            assert(s.x+s.w<=t.x || t.x+t.w<=s.x || s.y+s.h<=t.y || t.y+t.h<=s.y);
        }
    }
}
