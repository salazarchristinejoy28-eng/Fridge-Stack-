#include "raylib.h"

#include <stdio.h>

#include <stdlib.h>

#include <string.h>

#include <math.h>

#include <time.h>




/* ---------------- Arial font ---------------- */
static Font gFont;
static int gFontOk = 0;

static void loadArial(void)
{
    const char *paths[] = {
        "arial.ttf",                                                   /* next to the game */
        "C:/Windows/Fonts/arial.ttf",                                  /* Windows */
        "/System/Library/Fonts/Supplemental/Arial.ttf",                /* macOS */
        "/Library/Fonts/Arial.ttf",                                    /* macOS */
        "/usr/share/fonts/truetype/msttcorefonts/Arial.ttf",           /* Linux (MS fonts) */
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf" /* Linux, Arial-compatible */
    };
    int i;
    for (i = 0; i < (int)(sizeof paths / sizeof paths[0]); i++)
    {
        if (FileExists(paths[i]))
        {
            gFont = LoadFontEx(paths[i], 64, NULL, 0);
            if (gFont.texture.id != 0)
            {
                SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
                gFontOk = 1;
                return;
            }
        }
    }
    gFont = GetFontDefault(); /* fallback if Arial isn't found */
}

static void ArialDrawText(const char *t, int x, int y, int size, Color c)
{
    if (!gFontOk)
    {
        DrawText(t, x, y, size, c);
        return;
    }
    DrawTextEx(gFont, t, (Vector2){(float)x, (float)y}, (float)size, 0.0f, c);
}

static int ArialMeasureText(const char *t, int size)
{
    if (!gFontOk)
        return MeasureText(t, size);
    return (int)(MeasureTextEx(gFont, t, (float)size, 0.0f).x + 0.5f);
}

#define DrawText ArialDrawText
#define MeasureText ArialMeasureText

#define SCREEN_W 900

#define SCREEN_H 680

#define NUM_SHELVES 4

#define CAP 6

#define ISZ 52.0f /* item size in pixels */



/* ---------------- game data ---------------- */

static const char *shelfName[NUM_SHELVES] = {"Milk", "Vegetables", "Eggs", "Sodas & juice"};

enum

{

    MILK,

    CARROT,

    BROCCOLI,

    EGGS,

    SODA,

    JUICE

};

static const char *foodName[6] = {"Milk", "Carrot", "Broccoli", "Eggs", "Soda", "Juice"};

static const int foodShelf[6] = {0, 1, 1, 2, 3, 3};

static const int shelfFoods[NUM_SHELVES][2] = {{MILK, MILK}, {CARROT, BROCCOLI}, {EGGS, EGGS}, {SODA, JUICE}};



typedef struct

{

    int food;

    int bad;

    int day;

} Item;



typedef struct

{

    Item shelf[NUM_SHELVES][CAP];

    int n[NUM_SHELVES];

    Item counter[CAP];

    int cn;

    int bin;

} Fridge;



typedef struct

{

    int active;

    int kind; /* 0 = pop to bin, 1 = pop to counter, 2 = push to shelf */

    int shelf;

    Item it;

    Vector2 from, to;

    float t;

} Fly;



static Fridge fridge, startFridge;

static int sel = 0, moves = 0, par = 0, level = 1, done = 0;

static char msg[160] = "Click a shelf, then use POP, PUSH, PEEK or ISEMPTY.";

static int msgBad = 0;

static float peekTimer = 0.0f;

static Fly fly;



/* ---------------- colors ---------------- */

static Color C(int r, int g, int b)

{

    Color c = {(unsigned char)r, (unsigned char)g, (unsigned char)b, 255};

    return c;

}

#define INK C(43, 58, 74)



static Color tint(Color c, int bad)

{ /* make expired food look sickly green */

    if (!bad)

        return c;

    return C((c.r * 45 + 95 * 55) / 100, (c.g * 45 + 125 * 55) / 100, (c.b * 45 + 40 * 55) / 100);

}

/* ---------------- food images ---------------- */
static Texture2D foodTex[6];

static void loadFoodImages(void)
{
    const char *files[6] = {"milk.png", "carrot.png", "broccoli.png", "eggs.png", "soda.png", "juice.png"};
    int i;
    for (i = 0; i < 6; i++)
        if (FileExists(files[i]))
        {
            foodTex[i] = LoadTexture(files[i]);
            SetTextureFilter(foodTex[i], TEXTURE_FILTER_BILINEAR);
        }
}

static void drawFoodImage(Item it, float x, float y, float sz)
{
    static const Color bg[6] = {{230, 240, 247, 255}, {244, 162, 89, 255}, {124, 194, 122, 255},
                                {243, 227, 195, 255}, {229, 115, 115, 255}, {255, 183, 77, 255}};
    Texture2D t = foodTex[it.food];
    Rectangle tile = {x + 4, y + 4, sz - 8, sz - 8};
    Rectangle src = {0, 0, (float)t.width, (float)t.height};
    Rectangle dst = {x + 8, y + 8, sz - 16, sz - 16};
    Color b = bg[it.food];
    DrawRectangleRounded(tile, 0.2f, 6, it.bad ? tint(b, 1) : b);
    DrawRectangleLinesEx(tile, 2, INK);
    DrawTexturePro(t, src, dst, (Vector2){0, 0}, 0, it.bad ? C(190, 230, 150) : WHITE);
}


/* ---------------- game logic ---------------- */

static void say(const char *t, int bad)

{

    snprintf(msg, sizeof msg, "%s", t);

    msgBad = bad;

}



static int expiredLeft(const Fridge *f)

{

    int s, i, c = 0;

    for (s = 0; s < NUM_SHELVES; s++)

        for (i = 0; i < f->n[s]; i++)

            if (f->shelf[s][i].bad)

                c++;

    return c;

}



/* fewest moves possible: pop to the deepest expired item, push fresh ones back */

static int parOf(const Fridge *f)

{

    int s, i, p = 0;

    for (s = 0; s < NUM_SHELVES; s++)

    {

        int deepest = -1, e = 0, k;

        for (i = 0; i < f->n[s]; i++)

            if (f->shelf[s][i].bad)

            {

                deepest = i;

                break;

            }

        if (deepest < 0)

            continue;

        k = f->n[s] - deepest;

        for (i = deepest; i < f->n[s]; i++)

            if (f->shelf[s][i].bad)

                e++;

        p += k + (k - e);

    }

    return p;

}



static void buildLevel(int L)

{

    int per = 2 + L;

    if (per > 5)

        per = 5;

    int E = L;

    if (E > 5)

        E = 5;

    int tries = 0;

    do

    {

        int s, i, e, total = 0, slots[NUM_SHELVES * CAP][2];

        memset(&fridge, 0, sizeof fridge);

        for (s = 0; s < NUM_SHELVES; s++)

        {

            for (i = 0; i < per; i++)

            {

                Item *it = &fridge.shelf[s][i];

                it->food = shelfFoods[s][rand() % 2];

                it->bad = 0;

                it->day = 20 + rand() % 11;

                slots[total][0] = s;

                slots[total][1] = i;

                total++;

            }

            fridge.n[s] = per;

        }

        for (e = 0; e < E; e++)

        {

            int pick = rand() % total;

            Item *it = &fridge.shelf[slots[pick][0]][slots[pick][1]];

            it->bad = 1;

            it->day = 2 + rand() % 13;

            slots[pick][0] = slots[total - 1][0];

            slots[pick][1] = slots[total - 1][1];

            total--;

        }

        tries++;

    } while (parOf(&fridge) < E + 2 && tries < 60);

    startFridge = fridge;

    par = parOf(&fridge);

    moves = 0;

    done = 0;

    fly.active = 0;

    say("Click a shelf, then use POP, PUSH, PEEK or ISEMPTY.", 0);

}



/* ---------------- layout ---------------- */

static Rectangle shelfRect(int s)

{

    Rectangle r = {62, (float)(140 + 116 * s), 408, 106};

    return r;

}

static Vector2 shelfSlot(int s, int i)

{

    Rectangle r = shelfRect(s);

    Vector2 v = {r.x + 14 + i * 46, r.y + r.height - 10 - ISZ};

    return v;

}

static Rectangle counterRect(void)

{

    Rectangle r = {550, 216, 246, 100};

    return r;

}

static Rectangle binRect(void)

{

    Rectangle r = {806, 216, 74, 100};

    return r;

}

static Vector2 counterSlot(int i)

{

    Rectangle r = counterRect();

    Vector2 v = {r.x + 8 + i * 36, r.y + r.height - 12 - ISZ};

    return v;

}



/* ---------------- drawing: food ---------------- */

static void drawFood(Item it, float x, float y, float sz)

{

    float u = sz / 64.0f;

    int b = it.bad;

    if (foodTex[it.food].id != 0)
        drawFoodImage(it, x, y, sz);
    else
        switch (it.food)

    {

    case MILK:

        DrawRectangle((int)(x + 22 * u), (int)(y + 9 * u), (int)(20 * u), (int)(15 * u), tint(C(223, 233, 239), b));

        DrawRectangle((int)(x + 26 * u), (int)(y + 4 * u), (int)(12 * u), (int)(6 * u), tint(C(59, 130, 214), b));

        DrawRectangle((int)(x + 17 * u), (int)(y + 24 * u), (int)(30 * u), (int)(35 * u), tint(C(240, 246, 250), b));

        DrawRectangle((int)(x + 17 * u), (int)(y + 34 * u), (int)(30 * u), (int)(14 * u), tint(C(59, 130, 214), b));

        DrawCircle((int)(x + 32 * u), (int)(y + 41 * u), 4.5f * u, tint(C(255, 255, 255), b));

        DrawRectangleLinesEx((Rectangle){x + 17 * u, y + 24 * u, 30 * u, 35 * u}, 2, INK);

        break;

    case CARROT:

        DrawLineEx((Vector2){x + 32 * u, y + 20 * u}, (Vector2){x + 24 * u, y + 4 * u}, 4 * u, tint(C(67, 160, 71), b));

        DrawLineEx((Vector2){x + 32 * u, y + 20 * u}, (Vector2){x + 32 * u, y + 2 * u}, 4 * u, tint(C(67, 160, 71), b));

        DrawLineEx((Vector2){x + 32 * u, y + 20 * u}, (Vector2){x + 40 * u, y + 4 * u}, 4 * u, tint(C(67, 160, 71), b));

        DrawTriangle((Vector2){x + 16 * u, y + 18 * u}, (Vector2){x + 32 * u, y + 61 * u}, (Vector2){x + 48 * u, y + 18 * u}, tint(C(244, 120, 30), b));

        DrawLineEx((Vector2){x + 26 * u, y + 30 * u}, (Vector2){x + 32 * u, y + 30 * u}, 2 * u, tint(C(190, 80, 10), b));

        DrawLineEx((Vector2){x + 28 * u, y + 42 * u}, (Vector2){x + 34 * u, y + 42 * u}, 2 * u, tint(C(190, 80, 10), b));

        break;

    case BROCCOLI:

        DrawRectangle((int)(x + 26 * u), (int)(y + 36 * u), (int)(12 * u), (int)(23 * u), tint(C(156, 204, 79), b));

        DrawCircle((int)(x + 18 * u), (int)(y + 31 * u), 10 * u, tint(C(47, 154, 64), b));

        DrawCircle((int)(x + 46 * u), (int)(y + 31 * u), 10 * u, tint(C(47, 154, 64), b));

        DrawCircle((int)(x + 32 * u), (int)(y + 22 * u), 13 * u, tint(C(47, 154, 64), b));

        DrawCircle((int)(x + 25 * u), (int)(y + 38 * u), 9 * u, tint(C(47, 154, 64), b));

        DrawCircle((int)(x + 39 * u), (int)(y + 38 * u), 9 * u, tint(C(47, 154, 64), b));

        DrawCircle((int)(x + 28 * u), (int)(y + 17 * u), 4 * u, tint(C(108, 201, 119), b));

        DrawCircle((int)(x + 44 * u), (int)(y + 27 * u), 3 * u, tint(C(108, 201, 119), b));

        break;

    case EGGS:

        DrawRectangle((int)(x + 6 * u), (int)(y + 44 * u), (int)(52 * u), (int)(15 * u), tint(C(194, 177, 159), b));

        DrawEllipse((int)(x + 32 * u), (int)(y + 32 * u), 9 * u, 12 * u, tint(C(246, 235, 210), b));

        DrawEllipse((int)(x + 17 * u), (int)(y + 37 * u), 9 * u, 12 * u, tint(C(246, 235, 210), b));

        DrawEllipse((int)(x + 47 * u), (int)(y + 37 * u), 9 * u, 12 * u, tint(C(246, 235, 210), b));

        DrawEllipse((int)(x + 14 * u), (int)(y + 33 * u), 2 * u, 4 * u, tint(C(255, 255, 255), b));

        break;

    case SODA:

        DrawRectangleRounded((Rectangle){x + 19 * u, y + 9 * u, 26 * u, 50 * u}, 0.25f, 6, tint(C(209, 40, 29), b));

        DrawRectangle((int)(x + 19 * u), (int)(y + 30 * u), (int)(26 * u), (int)(12 * u), tint(C(255, 255, 255), b));

        DrawRectangle((int)(x + 21 * u), (int)(y + 5 * u), (int)(22 * u), (int)(6 * u), tint(C(190, 200, 207), b));

        DrawRectangle((int)(x + 23 * u), (int)(y + 14 * u), (int)(3 * u), (int)(34 * u), Fade(C(255, 255, 255), 0.5f));

        break;

    case JUICE:

        DrawRectangle((int)(x + 40 * u), (int)(y + 3 * u), (int)(4 * u), (int)(13 * u), tint(C(229, 57, 53), b));

        DrawRectangle((int)(x + 40 * u), (int)(y + 3 * u), (int)(12 * u), (int)(4 * u), tint(C(229, 57, 53), b));

        DrawRectangle((int)(x + 13 * u), (int)(y + 14 * u), (int)(38 * u), (int)(45 * u), tint(C(255, 138, 0), b));

        DrawRectangle((int)(x + 13 * u), (int)(y + 14 * u), (int)(38 * u), (int)(6 * u), Fade(C(255, 255, 255), 0.5f));

        DrawCircle((int)(x + 32 * u), (int)(y + 40 * u), 11 * u, tint(C(255, 152, 0), b));

        DrawCircle((int)(x + 32 * u), (int)(y + 40 * u), 8 * u, tint(C(255, 210, 122), b));

        break;

    }

    if (b)

    { /* flies, stink and EXP tag */

        float tm = (float)GetTime();

        DrawCircle((int)(x + 26 * u + cosf(tm * 6.0f) * 16 * u), (int)(y + 10 * u + sinf(tm * 7.0f) * 8 * u), 2.5f, C(25, 25, 25));

        DrawCircle((int)(x + 36 * u + cosf(tm * 5.0f + 2) * 14 * u), (int)(y + 16 * u + sinf(tm * 8.0f) * 8 * u), 2.5f, C(25, 25, 25));

        DrawText("~", (int)(x + 46 * u), (int)(y - 6 - fmodf(tm * 14.0f, 10.0f)), 18, C(95, 160, 42));

        DrawRectangle((int)x, (int)(y + sz - 12), 26, 12, C(214, 57, 47));

        DrawText("EXP", (int)x + 2, (int)(y + sz - 11), 10, C(255, 255, 255));

    }

}



static void drawShelfItems(int s)

{

    int i;

    for (i = 0; i < fridge.n[s]; i++)

    {

        int hidden = fly.active && fly.kind != 2 && fly.shelf == s && i == fridge.n[s] - 1;

        Vector2 p;

        float sz = ISZ;

        if (hidden)

            continue;

        p = shelfSlot(s, i);

        if (s == sel && i == fridge.n[s] - 1 && peekTimer > 0)

            sz = ISZ * (1.0f + 0.3f * sinf(peekTimer * 12.0f));

        drawFood(fridge.shelf[s][i], p.x - (sz - ISZ) / 2, p.y - (sz - ISZ) / 2, sz);

        if (i == fridge.n[s] - 1)

        { /* red arrow on the front item */

            float cx = p.x + ISZ / 2;

            DrawTriangle((Vector2){cx - 7, p.y - 16}, (Vector2){cx, p.y - 5}, (Vector2){cx + 7, p.y - 16}, C(214, 57, 47));

        }

    }

}



/* ---------------- drawing: scene ---------------- */

static void drawFridge(int smelly)

{

    int s, i;

    float tm = (float)GetTime();

    Color mint = C(162, 223, 198), mintDark = C(124, 196, 168);

/* body */

    DrawRectangleRounded((Rectangle){40, 24, 480, 98}, 0.25f, 10, mint);

    DrawRectangle(40, 120, 480, 504, mintDark);

    DrawRectangle(46, 120, 468, 498, mint);

    DrawRectangleLinesEx((Rectangle){40, 120, 480, 504}, 3, INK);

    DrawRectangle(40, 118, 480, 6, INK);

    DrawRectangle(60, 28, 150, 12, Fade(C(255, 255, 255), 0.35f));

/* freezer frost */

    DrawCircleGradient((Vector2){52, 118}, 70, Fade(C(255, 255, 255), 0.95f), Fade(C(255, 255, 255), 0));

    DrawCircleGradient((Vector2){500, 40}, 56, Fade(C(255, 255, 255), 0.85f), Fade(C(255, 255, 255), 0));

    DrawCircleGradient((Vector2){300, 120}, 80, Fade(C(235, 250, 255), 0.8f), Fade(C(235, 250, 255), 0));

/* freezer details */

    DrawRectangleRounded((Rectangle){62, 40, 96, 26}, 0.3f, 6, C(235, 242, 245));

    DrawText("Frostline", 72, 46, 16, INK);

    DrawCircle(84, 94, 14, C(190, 203, 210));

    DrawLineEx((Vector2){84, 94}, (Vector2){84, 84}, 3, C(214, 57, 47));

    DrawRectangle(110, 82, 96, 26, C(14, 26, 20));

    DrawText(smelly ? "SMELLY" : "4 C", 118, 86, 18, smelly ? C(255, 107, 94) : C(93, 255, 157));

    for (i = 0; i < 3; i++)

    { /* twinkling snowflakes */

        float a = 0.4f + 0.6f * fabsf(sinf(tm * 2.0f + i * 1.7f));

        DrawText("*", 270 + i * 60, 50 + (i % 2) * 36, 24, Fade(C(255, 255, 255), a));

    }

    DrawRectangleRounded((Rectangle){488, 40, 16, 62}, 0.5f, 6, C(205, 217, 223));

    DrawRectangleRounded((Rectangle){488, 150, 16, 140}, 0.5f, 6, C(205, 217, 223));

/* inside */

    DrawRectangle(58, 134, 414, 476, C(58, 70, 80));

    DrawRectangleGradientV(64, 140, 402, 464, C(250, 253, 255), C(214, 232, 240));

    DrawCircleGradient((Vector2){265, 140}, 120, Fade(C(255, 250, 200), 0.9f), Fade(C(255, 250, 200), 0));

    DrawRectangle(200, 140, 130, 8, C(255, 251, 224));

    for (i = 0; i < 15; i++)

    { /* icicles */

        float w = 402.0f / 15, len = 12 + (float)((i * 7) % 5) * 5;

        DrawTriangle((Vector2){64 + i * w, 140}, (Vector2){64 + i * w + w / 2, 140 + len}, (Vector2){64 + (i + 1) * w, 140}, C(200, 232, 245));

    }

/* shelves */

    for (s = 0; s < NUM_SHELVES; s++)

    {

        Rectangle r = shelfRect(s);

        if (s == sel)

        {

            DrawRectangle((int)r.x, (int)r.y, (int)r.width, (int)r.height, Fade(C(255, 214, 90), 0.28f));

            DrawRectangleLinesEx(r, 3, C(227, 162, 26));

        }

        DrawRectangle((int)r.x, (int)(r.y + r.height - 8), (int)r.width, 8, C(169, 216, 228));

        DrawRectangle((int)r.x, (int)(r.y + r.height - 8), (int)r.width, 3, C(244, 253, 255));

        DrawRectangle((int)r.x + 8, (int)r.y + 4, MeasureText(shelfName[s], 14) + 10, 18, C(255, 255, 255));

        DrawText(shelfName[s], (int)r.x + 13, (int)r.y + 6, 14, INK);

        DrawText("front >", (int)(r.x + r.width - 56), (int)r.y + 6, 12, C(90, 105, 118));

        drawShelfItems(s);

    }

/* frost in the inside corners */

    DrawCircleGradient((Vector2){64, 604}, 60, Fade(C(255, 255, 255), 0.9f), Fade(C(255, 255, 255), 0));

    DrawCircleGradient((Vector2){466, 604}, 60, Fade(C(255, 255, 255), 0.9f), Fade(C(255, 255, 255), 0));

/* feet */

    DrawRectangle(70, 624, 34, 10, INK);

    DrawRectangle(456, 624, 34, 10, INK);

}



static void drawButtonRaw(Rectangle r, const char *label, Color col, int hover, int enabled)

{

    int tw = MeasureText(label, 24);

    float off = hover && enabled ? 2.0f : 0.0f;

    if (!enabled)

        col = C(150, 160, 168);

    DrawRectangleRounded((Rectangle){r.x, r.y + 5, r.width, r.height}, 0.3f, 8, INK);

    DrawRectangleRounded((Rectangle){r.x, r.y + off, r.width, r.height}, 0.3f, 8, col);

    DrawRectangleLinesEx((Rectangle){r.x, r.y + off, r.width, r.height}, 2, INK);

    DrawText(label, (int)(r.x + (r.width - tw) / 2), (int)(r.y + off + (r.height - 24) / 2), 24, C(255, 255, 255));

}

static int button(Rectangle r, const char *label, Color col, int enabled)

{

    int hover = CheckCollisionPointRec(GetMousePosition(), r);

    drawButtonRaw(r, label, col, hover, enabled);

    return enabled && hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

}



static void drawWrapped(const char *text, int x, int y, int maxW, int size, Color col)

{

    char line[160] = "", word[64];

    const char *p = text;

    int n, ly = y;

    while (*p)

    {

        n = 0;

        while (*p && *p != ' ' && n < 63)

            word[n++] = *p++;

        word[n] = 0;

        while (*p == ' ')

            p++;

        {

            char test[200];

            snprintf(test, sizeof test, "%s%s%s", line, line[0] ? " " : "", word);

            if (MeasureText(test, size) > maxW && line[0])

            {

                DrawText(line, x, ly, size, col);

                ly += size + 4;

                snprintf(line, sizeof line, "%s", word);

            }

            else

                snprintf(line, sizeof line, "%s", test);

        }

    }

    if (line[0])

        DrawText(line, x, ly, size, col);

}



static void drawStar(float cx, float cy, float r, int on)

{

    DrawPoly((Vector2){cx, cy}, 5, r, -90, on ? C(240, 180, 30) : C(190, 196, 200));

    DrawPoly((Vector2){cx, cy}, 5, r * 0.55f, -90, on ? C(255, 214, 90) : C(214, 218, 221));

}



/* ---------------- actions ---------------- */

static void startFly(int kind, int shelf, Item it, Vector2 from, Vector2 to)

{

    fly.active = 1;

    fly.kind = kind;

    fly.shelf = shelf;

    fly.it = it;

    fly.from = from;

    fly.to = to;

    fly.t = 0;

}



static void doPop(void)

{

    int top;

    Item it;

    if (fridge.n[sel] == 0)

    {

        say("The shelf is empty! (underflow)", 1);

        return;

    }

    top = fridge.n[sel] - 1;

    it = fridge.shelf[sel][top];

    if (!it.bad && fridge.cn >= CAP)

    {

        say("The counter is full! Put something back first. (overflow)", 1);

        return;

    }

    moves++;

    if (it.bad)

    {

        Rectangle b = binRect();

        say("Expired! Thrown in the bin.", 0);

        startFly(0, sel, it, shelfSlot(sel, top), (Vector2){b.x + b.width / 2 - ISZ / 2, b.y + 30});

    }

    else

    {

        snprintf(msg, sizeof msg, "%s moved to the counter.", foodName[it.food]);

        msgBad = 0;

        startFly(1, sel, it, shelfSlot(sel, top), counterSlot(fridge.cn));

    }

}



static void doPush(void)

{

    Item it;

    if (fridge.cn == 0)

    {

        say("The counter is empty. POP something first.", 1);

        return;

    }

    it = fridge.counter[fridge.cn - 1];

    if (foodShelf[it.food] != sel)

    {

        moves++;

        snprintf(msg, sizeof msg, "%s belongs on the %s shelf. Wrong shelf, +1 move.", foodName[it.food], shelfName[foodShelf[it.food]]);

        msgBad = 1;

        return;

    }

    if (fridge.n[sel] >= CAP)

    {

        say("The shelf is full! (overflow)", 1);

        return;

    }

    moves++;

    snprintf(msg, sizeof msg, "%s put back on the %s shelf.", foodName[it.food], shelfName[sel]);

    msgBad = 0;

    startFly(2, sel, it, counterSlot(fridge.cn - 1), shelfSlot(sel, fridge.n[sel]));

}



static void doPeek(void)

{

    Item *it;

    if (fridge.n[sel] == 0)

    {

        say("Nothing to peek at. The shelf is empty.", 1);

        return;

    }

    it = &fridge.shelf[sel][fridge.n[sel] - 1];

    snprintf(msg, sizeof msg, "Front item: %s, use by Nov %d. %s", foodName[it->food], it->day, it->bad ? "EXPIRED!" : "Still fresh.");

    msgBad = it->bad;

    peekTimer = 0.8f;

}



static void doIsEmpty(void)

{

    if (fridge.n[sel] == 0)

        snprintf(msg, sizeof msg, "Yes, the %s shelf is empty.", shelfName[sel]);

    else

        snprintf(msg, sizeof msg, "No, the %s shelf has %d item(s).", shelfName[sel], fridge.n[sel]);

    msgBad = 0;

}



static void finishFly(void)

{

    if (fly.kind == 0)

    {

        fridge.n[fly.shelf]--;

        fridge.bin++;

    }

    else if (fly.kind == 1)

    {

        fridge.n[fly.shelf]--;

        fridge.counter[fridge.cn++] = fly.it;

    }

    else

    {

        fridge.cn--;

        fridge.shelf[fly.shelf][fridge.n[fly.shelf]++] = fly.it;

    }

    fly.active = 0;

    if (expiredLeft(&fridge) == 0 && fridge.cn == 0)

    {

        done = 1;

        say("Fridge cleaned!", 0);

    }

}



/* ---------------- main ---------------- */

int main(void)

{

    InitWindow(SCREEN_W, SCREEN_H, "Fridge Rush - Stack Puzzle");

    SetTargetFPS(60);
    loadArial();
    loadFoodImages();

    srand((unsigned)time(NULL));

    buildLevel(level);



    while (!WindowShouldClose())

    {

        float dt = GetFrameTime();

        int s, i, left, canAct;

        Vector2 mouse = GetMousePosition();



        /* ----- update -----  */

        if (peekTimer > 0)

            peekTimer -= dt;

        if (fly.active)

        {

            fly.t += dt / 0.6f;

            if (fly.t >= 1.0f)

                finishFly();

        }

        canAct = !fly.active && !done;

        if (canAct)

        {

            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))

                for (s = 0; s < NUM_SHELVES; s++)

                    if (CheckCollisionPointRec(mouse, shelfRect(s)))

                        sel = s;

            if (IsKeyPressed(KEY_ONE))

                sel = 0;

            if (IsKeyPressed(KEY_TWO))

                sel = 1;

            if (IsKeyPressed(KEY_THREE))

                sel = 2;

            if (IsKeyPressed(KEY_FOUR))

                sel = 3;

            if (IsKeyPressed(KEY_Q))

                doPop();

            if (IsKeyPressed(KEY_W))

                doPush();

            if (IsKeyPressed(KEY_E))

                doPeek();

            if (IsKeyPressed(KEY_R))

                doIsEmpty();

        }

        left = expiredLeft(&fridge);



        /* ----- draw -----  */

        BeginDrawing();

        ClearBackground(C(246, 239, 227));

        DrawRectangle(0, 634, SCREEN_W, 46, C(201, 167, 121));

        DrawRectangle(0, 634, SCREEN_W, 3, C(150, 120, 80));

        DrawEllipse(280, 636, 250, 14, Fade(C(0, 0, 0), 0.25f));

        drawFridge(left > 0);

        for (i = 0; i < 2; i++)

        { /* cold mist on the floor */

            float drift = sinf((float)GetTime() * (0.8f + i * 0.4f)) * 30;

            DrawEllipse((int)(170 + i * 200 + drift), 628, 90, 14, Fade(C(225, 247, 255), 0.55f));

        }



        /* HUD  */

        {

            char buf[32];

            Rectangle h[3] = {{550, 24, 100, 56}, {660, 24, 110, 56}, {780, 24, 100, 56}};

            const char *lab[3] = {"Level", "Moves", "Par"};

            int val[3];

            val[0] = level;

            val[1] = moves;

            val[2] = par;

            for (i = 0; i < 3; i++)

            {

                DrawRectangleRounded((Rectangle){h[i].x, h[i].y + 3, h[i].width, h[i].height}, 0.25f, 8, INK);

                DrawRectangleRounded(h[i], 0.25f, 8, C(255, 253, 246));

                DrawText(lab[i], (int)h[i].x + 10, (int)h[i].y + 8, 14, C(92, 107, 120));

                snprintf(buf, sizeof buf, "%d", val[i]);

                DrawText(buf, (int)h[i].x + 10, (int)h[i].y + 26, 26, INK);

            }

        }

        /* mission  */

        DrawRectangleRounded((Rectangle){550, 99, 330, 64}, 0.15f, 8, INK);

        DrawRectangleRounded((Rectangle){550, 96, 330, 64}, 0.15f, 8, C(255, 253, 246));

        DrawText("MISSION", 562, 102, 12, C(92, 107, 120));

        {

            char m[160];

            if (left)

                snprintf(m, sizeof m, "Throw away the %d expired item%s, then put every fresh item back.", left, left > 1 ? "s" : "");

            else if (fridge.cn)

                snprintf(m, sizeof m, "Put the fresh food on the counter back on its shelf.");

            else

                snprintf(m, sizeof m, "All clean!");

            drawWrapped(m, 562, 118, 306, 16, C(214, 57, 47));

        }

        {

            char n[96];

            snprintf(n, sizeof n, "Working on: %s shelf (%d of %d)", shelfName[sel], fridge.n[sel], CAP);

            DrawText(n, 550, 172, 16, C(92, 107, 120));

        }



        /* counter + bin  */

        {

            Rectangle cr = counterRect(), br = binRect();

            int hide = fly.active && fly.kind == 2;

            DrawText("Counter (temporary stack)", (int)cr.x, (int)cr.y - 18, 14, C(92, 107, 120));

            DrawRectangle((int)cr.x, (int)cr.y, (int)cr.width, (int)cr.height, C(220, 182, 126));

            for (i = 0; i < 11; i++)

                DrawRectangle((int)cr.x + i * 24, (int)cr.y, 2, (int)cr.height, C(204, 164, 106));

            DrawRectangle((int)cr.x, (int)(cr.y + cr.height - 10), (int)cr.width, 10, C(169, 122, 66));

            DrawRectangleLinesEx(cr, 3, INK);

            DrawText("front >", (int)(cr.x + cr.width - 56), (int)cr.y + 6, 12, C(90, 70, 40));

            for (i = 0; i < fridge.cn; i++)

            {

                Vector2 p;

                if (hide && i == fridge.cn - 1)

                    continue;

                p = counterSlot(i);

                drawFood(fridge.counter[i], p.x, p.y, ISZ);

                if (i == fridge.cn - 1)

                {

                    float cx = p.x + ISZ / 2;

                    DrawTriangle((Vector2){cx - 7, p.y - 16}, (Vector2){cx, p.y - 5}, (Vector2){cx + 7, p.y - 16}, C(214, 57, 47));

                }

            }

            DrawText("Bin", (int)br.x + 24, (int)br.y - 18, 14, C(92, 107, 120));

            DrawRectangleRounded(br, 0.15f, 8, C(255, 253, 246));

            DrawRectangleLinesEx(br, 3, INK);

            DrawRectangle((int)br.x + 14, (int)br.y + 22, 46, 8, C(170, 185, 193));

            DrawRectangle((int)br.x + 22, (int)br.y + 14, 30, 8, C(170, 185, 193));

            DrawRectangle((int)br.x + 18, (int)br.y + 30, 38, 52, C(143, 163, 173));

            for (i = 0; i < 3; i++)

                DrawRectangle((int)br.x + 28 + i * 9, (int)br.y + 36, 3, 40, C(110, 128, 138));

            {

                char b[16];

                snprintf(b, sizeof b, "%d", fridge.bin);

                DrawCircle((int)(br.x + br.width - 4), (int)br.y + 4, 13, C(214, 57, 47));

                DrawText(b, (int)(br.x + br.width - 4) - MeasureText(b, 16) / 2, (int)br.y - 4, 16, C(255, 255, 255));

            }

        }



        /* buttons  */

        if (button((Rectangle){550, 336, 160, 48}, "POP (Q)", C(37, 64, 92), canAct))

            doPop();

        if (button((Rectangle){720, 336, 160, 48}, "PUSH (W)", C(214, 57, 47), canAct))

            doPush();

        if (button((Rectangle){550, 396, 160, 48}, "PEEK (E)", C(31, 138, 138), canAct))

            doPeek();

        if (button((Rectangle){720, 396, 160, 48}, "ISEMPTY (R)", C(227, 162, 26), canAct))

            doIsEmpty();

        if (button((Rectangle){550, 456, 330, 40}, "Restart level", C(110, 125, 138), !fly.active))

        {

            fridge = startFridge;

            moves = 0;

            done = 0;

            fly.active = 0;

            say("Level restarted.", 0);

        }



        /* message box  */

        DrawRectangleRounded((Rectangle){550, 515, 330, 100}, 0.12f, 8, INK);

        DrawRectangleRounded((Rectangle){550, 512, 330, 100}, 0.12f, 8, C(255, 253, 246));

        drawWrapped(msg, 562, 524, 306, 18, msgBad ? C(179, 38, 30) : C(22, 121, 79));

        DrawText("Keys: 1-4 shelf, Q pop, W push, E peek, R isempty", 550, 628, 13, C(92, 107, 120));



        /* flying item (drawn on top)  */

        if (fly.active)

        {

            float e = fly.t < 0 ? 0 : (fly.t > 1 ? 1 : fly.t);

            float ease = e * e * (3 - 2 * e);

            float x = fly.from.x + (fly.to.x - fly.from.x) * ease;

            float y = fly.from.y + (fly.to.y - fly.from.y) * ease - sinf(3.14159f * ease) * 70.0f;

            float sz = ISZ * (1.0f + 0.3f * sinf(3.14159f * ease));

            if (fly.kind == 0)

                sz *= (1.0f - 0.55f * ease);

            drawFood(fly.it, x - (sz - ISZ) / 2, y - (sz - ISZ) / 2, sz);

        }



        /* win overlay  */

        if (done)

        {

            int st = moves <= par ? 3 : (moves <= par + 2 ? 2 : 1);

            char b[96];

            DrawRectangle(0, 0, SCREEN_W, SCREEN_H, Fade(C(0, 0, 0), 0.55f));

            DrawRectangleRounded((Rectangle){200, 206, 500, 270}, 0.1f, 10, INK);

            DrawRectangleRounded((Rectangle){200, 200, 500, 270}, 0.1f, 10, C(255, 253, 246));

            DrawText("FRIDGE CLEANED!", 450 - MeasureText("FRIDGE CLEANED!", 36) / 2, 218, 36, C(214, 57, 47));

            for (i = 0; i < 3; i++)

                drawStar(380 + i * 70, 300, 28, i < st);

            snprintf(b, sizeof b, "%d moves (par %d)", moves, par);

            DrawText(b, 450 - MeasureText(b, 22) / 2, 345, 22, INK);

            drawWrapped("Last in, first out: everything in front of the expired food had to come out first.", 230, 378, 440, 16, C(92, 107, 120));

            if (button((Rectangle){300, 418, 300, 40}, "NEXT LEVEL (Enter)", C(214, 57, 47), 1) || IsKeyPressed(KEY_ENTER))

            {

                level++;

                buildLevel(level);

            }

        }

        EndDrawing();

    }

    if (gFontOk)
        UnloadFont(gFont);
    CloseWindow();

    return 0;

}