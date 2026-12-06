#include "cube.h"
#include "damagenumbers.h"

struct damagenumber
{
    playerent *pl;
    int damage;
    int millis;
    bool headshot;
    float offsetx;
    float offsety;
};

static vector<damagenumber> damage_numbers;

void damage_numbers_add(playerent *pl, int damage, bool headshot)
{
    if(!pl || damage <= 0)
        return;

    damagenumber &d = damage_numbers.add();

    d.pl = pl;
    d.damage = damage;
    d.millis = lastmillis;
    d.headshot = headshot;
    d.offsetx = float(rnd(21) - 10);
    d.offsety = float(rnd(8));

    while(damage_numbers.length() > 64)
        damage_numbers.remove(0);
}

static void damage_text(const char *text, float x, float y, float scale, int r, int g, int b, int a)
{
    glPushMatrix();
    glTranslatef(x, y, 0.0f);
    glScalef(scale, scale, 1.0f);
    draw_text(text, 0, 0, r, g, b, a);
    glPopMatrix();
}

void damage_numbers_render()
{
    if(damage_numbers.empty())
        return;

    GLint old_viewport[4];
    glGetIntegerv(GL_VIEWPORT, old_viewport);

    GLdouble model[16];
    GLdouble projection[16];

    glGetDoublev(GL_MODELVIEW_MATRIX, model);
    glGetDoublev(GL_PROJECTION_MATRIX, projection);

    int vpw = old_viewport[2];
    int vph = old_viewport[3];

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, VIRTW, VIRTH, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);

    pushfont("default");

    for(int i = damage_numbers.length() - 1; i >= 0; i--)
    {
        damagenumber &d = damage_numbers[i];

        int age = lastmillis - d.millis;

        if(age >= 900 || !d.pl)
        {
            damage_numbers.remove(i);
            continue;
        }

        vec pos = d.pl->o;
        pos.z += 4.0f;

        GLdouble cx =
            model[0] * pos.x +
            model[4] * pos.y +
            model[8] * pos.z +
            model[12];

        GLdouble cy =
            model[1] * pos.x +
            model[5] * pos.y +
            model[9] * pos.z +
            model[13];

        GLdouble cz =
            model[2] * pos.x +
            model[6] * pos.y +
            model[10] * pos.z +
            model[14];

        GLdouble cw =
            model[3] * pos.x +
            model[7] * pos.y +
            model[11] * pos.z +
            model[15];

        if(cw <= 0.001)
            continue;

        GLdouble ex = cx / cw;
        GLdouble ey = cy / cw;
        GLdouble ez = cz / cw;

        GLdouble sx =
            projection[0] * ex +
            projection[4] * ey +
            projection[8] * ez +
            projection[12];

        GLdouble sy =
            projection[1] * ex +
            projection[5] * ey +
            projection[9] * ez +
            projection[13];

        GLdouble sz =
            projection[2] * ex +
            projection[6] * ey +
            projection[10] * ez +
            projection[14];

        GLdouble sw =
            projection[3] * ex +
            projection[7] * ey +
            projection[11] * ez +
            projection[15];

        if(sw <= 0.001)
            continue;

        sx /= sw;
        sy /= sw;
        sz /= sw;

        if(sz < -1.0 || sz > 1.0)
            continue;

        float x = float((sx + 1.0) * 0.5 * VIRTW);
        float y = float((1.0 - sy) * 0.5 * VIRTH);

        float t = float(age) / 900.0f;
        float rise = t * 38.0f;

        float alpha = 1.0f;

        if(age > 550)
            alpha = 1.0f - float(age - 550) / 350.0f;

        x += d.offsetx;
        y += d.offsety - rise;

        defformatstring(num)("%d", d.damage);

        float scale = d.headshot ? 0.62f : 0.52f;
        float width = float(text_width(num)) * scale;

        x -= width * 0.5f;

        int a = int(255.0f * alpha);

        damage_text(
            num,
            x + 2.0f,
            y + 2.0f,
            scale,
            0,
            0,
            0,
            int(float(a) * 0.9f)
        );

        if(d.headshot)
        {
            damage_text(
                num,
                x,
                y,
                scale,
                255,
                60,
                45,
                a
            );
        }
        else
        {
            damage_text(
                num,
                x,
                y,
                scale,
                255,
                255,
                255,
                a
            );
        }
    }

    popfont();

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();

    glMatrixMode(GL_MODELVIEW);
}