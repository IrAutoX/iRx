#include "../source/src/killfeed_atlas.h"
#include <zlib.h>
#include <cassert>
#include <vector>
#include <cstring>

int main()
{
    const kfatlas::Atlas *fonts[] = {&kfatlas::bicubik,&kfatlas::spielarcade,&kfatlas::uncage,&kfatlas::zvezda,&kfatlas::icons};
    for(unsigned i=0;i<5;i++)
    {
        const kfatlas::Atlas &a=*fonts[i];
        std::vector<unsigned char> pixels(a.width*a.height);
        uLongf len=pixels.size();
        assert(uncompress(&pixels[0],&len,a.data,a.bytes)==Z_OK && len==pixels.size());
        for(unsigned j=0;j<a.count;j++)
        {
            const kfatlas::Glyph &g=a.glyphs[j];
            assert(!j || g.code>a.glyphs[j-1].code);
            assert(g.x>=0 && g.y>=0 && g.w>=0 && g.h>=0 && g.x+g.w<=a.width && g.y+g.h<=a.height);
            if(g.w && g.h)
            {
                bool left=false,right=false,top=false,bottom=false;
                for(int y=0;y<g.h;y++)
                {
                    left |= pixels[(g.y+y)*a.width+g.x]!=0;
                    right |= pixels[(g.y+y)*a.width+g.x+g.w-1]!=0;
                }
                for(int x=0;x<g.w;x++)
                {
                    top |= pixels[g.y*a.width+g.x+x]!=0;
                    bottom |= pixels[(g.y+g.h-1)*a.width+g.x+x]!=0;
                }
                assert(left && right && top && bottom);
            }
        }
        const char *required=i==4?"jy nkxrbhsCD!#$%":"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789?";
        for(const char *p=required;*p;p++)
        {
            if(*p==' ') continue;
            bool found=false;
            for(unsigned j=0;j<a.count;j++) if(a.glyphs[j].code==(unsigned char)*p) { found=true; break; }
            assert(found);
        }
    }
}
