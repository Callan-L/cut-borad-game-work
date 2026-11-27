#define UNICODE
#define _UNICODE
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#include <windows.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <wchar.h>
#include <stdio.h>

#ifndef GET_X_LPARAM
#define GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#endif
#ifndef GET_Y_LPARAM
#define GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))
#endif

/* ============================================================
   案板忍者 / Cutting Board Ninja
   纯 C + Win32 GDI，无第三方依赖。
   鼠标按住左键挥动菜刀，切蔬菜得分，切调料扣分。
   ============================================================ */

#define CLIENT_W        900
#define CLIENT_H        640
#define TARGET_SCORE    500
#define GAME_SECONDS    90
#define MAX_LIVES       3
#define MAX_FALL        64
#define MAX_HALF        128
#define MAX_PART        400
#define MAX_TEXT        36
#define MAX_TRAIL       24

typedef struct { float x, y; DWORD t; } TrailPt;
typedef struct { char s[40]; float x, y, life; COLORREF c; } FloatText;

typedef enum {
    VEG_TOMATO = 0,
    VEG_CUCUMBER,
    VEG_CARROT,
    VEG_EGGPLANT,
    VEG_CORN,
    VEG_PEPPER,
    VEG_MUSHROOM,
    VEG_GOLDEN,
    SEA_SALT,
    SEA_CHILI,
    SEA_SOY,
    SEA_VINEGAR,
    SEA_PEPPER
} ObjType;

typedef struct {
    const char *name;
    int score;
    COLORREF c1, c2;
} VegCfg;

typedef struct {
    int active;
    ObjType type;
    int seasoning;
    float x, y, vx, vy, rot, vrot, size;
    int score;
    int cut;
} Falling;

typedef struct {
    int active;
    ObjType type;
    float x, y, vx, vy, rot, vrot, size, life;
    COLORREF c;
} Half;

typedef struct {
    int active;
    float x, y, vx, vy, life, maxLife, r;
    COLORREF c;
} Particle;

/* 分数设定：普通蔬菜 8~20，稀有金菜 50；调料 -15~-25 */
static const VegCfg VEGS[8] = {
    { "番茄",   10, RGB(232, 58, 48),  RGB(150, 26, 22) },
    { "黄瓜",   12, RGB(66, 168, 76),  RGB(28, 104, 40) },
    { "胡萝卜", 15, RGB(246, 142, 34), RGB(188, 78, 10) },
    { "茄子",   18, RGB(126, 66, 152), RGB(72, 30, 96) },
    { "玉米",   20, RGB(250, 204, 62), RGB(218, 150, 20) },
    { "青椒",   14, RGB(62, 168, 72),  RGB(26, 104, 36) },
    { "蘑菇",    8, RGB(216, 196, 170),RGB(150, 124, 104) },
    { "金菜",   50, RGB(255, 214, 70), RGB(228, 158, 18) }
};

static const VegCfg SEAS[5] = {
    { "盐罐", -15, RGB(242, 242, 246), RGB(178, 184, 194) },
    { "辣椒粉", -20, RGB(220, 56, 42), RGB(150, 24, 16) },
    { "酱油", -25, RGB(92, 52, 30),   RGB(44, 24, 14) },
    { "香醋", -20, RGB(182, 122, 62), RGB(110, 70, 30) },
    { "胡椒", -15, RGB(82, 78, 72),   RGB(40, 38, 34) }
};

static HWND     g_hwnd   = NULL;
static int      g_cw     = CLIENT_W;
static int      g_ch     = CLIENT_H;
static HDC      g_memDC  = NULL;
static HBITMAP  g_memBM  = NULL;
static HBITMAP  g_oldBM  = NULL;
static HFONT    g_fTitle = NULL, g_fBig = NULL, g_fMid = NULL, g_fSmall = NULL;

static Falling  g_fall[MAX_FALL];
static Half     g_half[MAX_HALF];
static Particle g_part[MAX_PART];
static FloatText g_texts[MAX_TEXT];
static TrailPt  g_trail[MAX_TRAIL];
static int      g_trailN = 0;

static int      g_score = 0, g_lives = MAX_LIVES, g_state = 0;
static int      g_combo = 0, g_maxCombo = 0, g_cutCount = 0, g_timeLeft = GAME_SECONDS;
static DWORD    g_tickStart = 0, g_tickLast = 0, g_nextSpawn = 0, g_lastCut = 0;
static float    g_wind = 0;
static DWORD    g_windNext = 0;
static POINT    g_mouse = { 450, 320 };
static int      g_mouseDown = 0, g_mouseInside = 0;
static float    g_knifeAngle = 0;
static int      g_flash = 0;

/* ---------------- 工具函数 ---------------- */

static float RandF(float a, float b)
{
    return a + (b - a) * ((float)rand() / (float)RAND_MAX);
}

static int RandI(int a, int b)
{
    return a + rand() % (b - a + 1);
}

static const VegCfg *CfgOf(ObjType t)
{
    if (t <= VEG_GOLDEN) return &VEGS[(int)t];
    return &SEAS[(int)t - (int)SEA_SALT];
}

static void UTF8ToWide(const char *s, wchar_t *out, int cap)
{
    MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
}

static HFONT MakeFont(int height, int weight, const wchar_t *face)
{
    return CreateFontW(height, 0, 0, 0, weight, 0, 0, 0,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, face);
}

static void DrawText8(HDC hdc, const char *s, int x, int y, int w, int h,
                      UINT flags, HFONT font, COLORREF color)
{
    wchar_t buf[128];
    HFONT oldFont;
    RECT rc;
    UTF8ToWide(s, buf, 128);
    oldFont = (HFONT)SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    rc.left = x; rc.top = y; rc.right = x + w; rc.bottom = y + h;
    DrawTextW(hdc, buf, -1, &rc, flags);
    SelectObject(hdc, oldFont);
}

static float DistToSegment(float px, float py, float x1, float y1, float x2, float y2)
{
    float dx = x2 - x1, dy = y2 - y1;
    float l2 = dx * dx + dy * dy;
    float t, qx, qy;
    if (l2 < 1e-6f) return sqrtf((px - x1) * (px - x1) + (py - y1) * (py - y1));
    t = ((px - x1) * dx + (py - y1) * dy) / l2;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    qx = x1 + t * dx;
    qy = y1 + t * dy;
    return sqrtf((px - qx) * (px - qx) + (py - qy) * (py - qy));
}

static void PushTransform(HDC hdc, float x, float y, float rot)
{
    XFORM xf;
    float c = cosf(rot), s = sinf(rot);
    xf.eM11 = c;  xf.eM12 = s;
    xf.eM21 = -s; xf.eM22 = c;
    xf.eDx = x;   xf.eDy = y;
    SetGraphicsMode(hdc, GM_ADVANCED);
    SetWorldTransform(hdc, &xf);
}

static void PopTransform(HDC hdc)
{
    XFORM id;
    id.eM11 = 1; id.eM12 = 0; id.eM21 = 0; id.eM22 = 1; id.eDx = 0; id.eDy = 0;
    SetWorldTransform(hdc, &id);
    SetGraphicsMode(hdc, GM_COMPATIBLE);
}

/* ---------------- 游戏逻辑 ---------------- */

static void InitBackBuffer(HWND h)
{
    HDC dc;
    RECT rc;
    GetClientRect(h, &rc);
    g_cw = rc.right;
    g_ch = rc.bottom;

    if (g_oldBM && g_memDC) SelectObject(g_memDC, g_oldBM);
    if (g_memBM) DeleteObject(g_memBM);
    if (g_memDC) DeleteDC(g_memDC);

    dc = GetDC(h);
    g_memDC = CreateCompatibleDC(dc);
    g_memBM = CreateCompatibleBitmap(dc, g_cw, g_ch);
    g_oldBM = (HBITMAP)SelectObject(g_memDC, g_memBM);
    ReleaseDC(h, dc);
}

static void InitGame(void)
{
    memset(g_fall, 0, sizeof(g_fall));
    memset(g_half, 0, sizeof(g_half));
    memset(g_part, 0, sizeof(g_part));
    memset(g_texts, 0, sizeof(g_texts));
    g_trailN = 0;
    g_score = 0;
    g_lives = MAX_LIVES;
    g_state = 0;
    g_combo = 0;
    g_maxCombo = 0;
    g_cutCount = 0;
    g_timeLeft = GAME_SECONDS;
    g_wind = 0;
    g_mouseDown = 0;
    g_flash = 0;
    g_tickStart = GetTickCount();
    g_tickLast = g_tickStart;
    g_nextSpawn = g_tickStart + 500;
    g_lastCut = 0;
    g_windNext = g_tickStart + 2200;
}

static void StartGame(void)
{
    InitGame();
    g_state = 1;
    g_mouseDown = 1;
}

static void AddText(float x, float y, const char *s, COLORREF c)
{
    int i;
    for (i = 0; i < MAX_TEXT; i++) {
        if (g_texts[i].life <= 0) {
            strncpy(g_texts[i].s, s, 39);
            g_texts[i].s[39] = 0;
            g_texts[i].x = x;
            g_texts[i].y = y;
            g_texts[i].life = 1.0f;
            g_texts[i].c = c;
            return;
        }
    }
}

static void AddParticles(float x, float y, COLORREF c, int n, float spd)
{
    int k;
    for (k = 0; k < n; k++) {
        int j;
        float a, s;
        for (j = 0; j < MAX_PART; j++) if (!g_part[j].active) break;
        if (j >= MAX_PART) break;
        a = RandF(0, 2 * M_PI);
        s = RandF(spd * 0.25f, spd);
        g_part[j].active = 1;
        g_part[j].x = x;
        g_part[j].y = y;
        g_part[j].vx = cosf(a) * s;
        g_part[j].vy = sinf(a) * s - 70;
        g_part[j].life = RandF(0.45f, 0.95f);
        g_part[j].maxLife = g_part[j].life;
        g_part[j].r = RandF(3, 6.5f);
        g_part[j].c = c;
    }
}

static void SpawnOne(void)
{
    int i;
    float p, q;
    Falling *f;
    const VegCfg *cfg;

    for (i = 0; i < MAX_FALL; i++) if (!g_fall[i].active) break;
    if (i >= MAX_FALL) return;
    f = &g_fall[i];

    p = (float)rand() / (float)RAND_MAX;
    if (p < 0.27f) {
        f->type = (ObjType)((int)SEA_SALT + rand() % 5);
        f->seasoning = 1;
    } else {
        q = (float)rand() / (float)RAND_MAX;
        f->type = (q < 0.045f) ? VEG_GOLDEN : (ObjType)RandI(0, (int)VEG_GOLDEN - 1);
        f->seasoning = 0;
    }
    cfg = CfgOf(f->type);
    f->score = cfg->score;
    f->size = f->seasoning ? RandF(22, 28) : RandF(24, 32);
    f->x = RandF(f->size + 24, g_cw - f->size - 24);
    f->y = -f->size - RandF(0, 46);
    f->vx = RandF(-48, 48);
    f->vy = RandF(118, 188);
    f->rot = RandF(0, 2 * M_PI);
    f->vrot = RandF(-2.3f, 2.3f);
    f->cut = 0;
    f->active = 1;
}

static void SpawnWave(DWORD now)
{
    int n = 1, i;
    float diff = (float)(GAME_SECONDS - g_timeLeft) / (float)GAME_SECONDS;
    if (rand() % 100 < 35) n = 2;
    if (rand() % 100 < 10) n = 3;
    for (i = 0; i < n; i++) SpawnOne();
    g_nextSpawn = now + (DWORD)(RandF(540, 900) - diff * 190);
}

static void DoCut(int x1, int y1, int x2, int y2)
{
    float dx = (float)(x2 - x1), dy = (float)(y2 - y1);
    float len = sqrtf(dx * dx + dy * dy);
    float px, py;
    DWORD now = GetTickCount();
    int i;

    if (len < 2.0f) return;
    px = -dy / len;
    py = dx / len;

    for (i = 0; i < MAX_FALL; i++) {
        Falling *f = &g_fall[i];
        const VegCfg *cfg;
        int gain, mult;
        char buf[48];

        if (!f->active || f->cut) continue;
        if (DistToSegment(f->x, f->y, x1, y1, x2, y2) > f->size) continue;

        f->cut = 1;
        cfg = CfgOf(f->type);

        if (f->seasoning) {
            g_score += cfg->score;
            g_combo = 0;
            sprintf(buf, "%d", cfg->score);
            AddText(f->x, f->y - 24, buf, RGB(255, 72, 60));
            AddParticles(f->x, f->y, RGB(178, 170, 160), 14, 120);
        } else {
            if (now - g_lastCut < 430) g_combo++;
            else g_combo = 1;
            if (g_combo > g_maxCombo) g_maxCombo = g_combo;
            mult = g_combo < 5 ? g_combo : 5;
            gain = cfg->score * mult;
            g_score += gain;
            if (mult > 1) sprintf(buf, "+%d  x%d", gain, mult);
            else sprintf(buf, "+%d", gain);
            AddText(f->x, f->y - 24, buf,
                    f->type == VEG_GOLDEN ? RGB(255, 220, 70) : RGB(255, 252, 220));
            AddParticles(f->x, f->y, cfg->c1, 18, 155);

            /* 切成两半：沿刀刃垂直方向飞开 */
            {
                int s;
                for (s = -1; s <= 1; s += 2) {
                    int j;
                    for (j = 0; j < MAX_HALF; j++) if (!g_half[j].active) break;
                    if (j >= MAX_HALF) break;
                    g_half[j].active = 1;
                    g_half[j].type = f->type;
                    g_half[j].x = f->x;
                    g_half[j].y = f->y;
                    g_half[j].size = f->size;
                    g_half[j].vx = f->vx * 0.4f + px * s * RandF(95, 155);
                    g_half[j].vy = f->vy * 0.3f + py * s * RandF(95, 155) - 55;
                    g_half[j].rot = f->rot;
                    g_half[j].vrot = RandF(-4.5f, 4.5f);
                    g_half[j].life = 1.7f;
                    g_half[j].c = cfg->c1;
                }
            }
        }
        f->active = 0;   /* 原物体消失，由两半/粒子接管画面 */
        g_lastCut = now;
        g_cutCount++;

        if (g_score >= TARGET_SCORE && g_state == 1) {
            g_state = 2;
            g_timeLeft = GAME_SECONDS - (int)((now - g_tickStart) / 1000);
        }
    }
}

static void Update(float dt, DWORD now)
{
    int i;

    if (g_state == 1) {
        int elapsed = (int)((now - g_tickStart) / 1000);
        g_timeLeft = GAME_SECONDS - elapsed;
        if (g_timeLeft <= 0) {
            g_timeLeft = 0;
            g_state = (g_score >= TARGET_SCORE) ? 2 : 3;
        }
    }

    if (now > g_windNext) {
        g_wind = RandF(-38, 38);
        g_windNext = now + (DWORD)RandF(2500, 4800);
    }

    if (g_state == 1 && now > g_nextSpawn) SpawnWave(now);

    if (g_combo > 0 && now - g_lastCut > 780) g_combo = 0;

    for (i = 0; i < MAX_FALL; i++) {
        Falling *f = &g_fall[i];
        if (!f->active) continue;
        f->vy += 72 * dt;
        f->x += (f->vx + g_wind) * dt;
        f->y += f->vy * dt;
        f->rot += f->vrot * dt;

        if (!f->cut && !f->seasoning && f->y > g_ch - 92) {
            f->active = 0;
            g_lives--;
            g_flash = 1;
            AddText(f->x, g_ch - 118, "漏掉了！", RGB(235, 70, 58));
            if (g_lives <= 0) {
                g_lives = 0;
                g_state = 3;
            }
            continue;
        }
        if (f->y > g_ch + 70 || f->x < -80 || f->x > g_cw + 80) f->active = 0;
    }

    for (i = 0; i < MAX_HALF; i++) {
        Half *h = &g_half[i];
        if (!h->active) continue;
        h->vy += 520 * dt;
        h->x += h->vx * dt;
        h->y += h->vy * dt;
        h->rot += h->vrot * dt;
        h->life -= dt;
        if (h->life <= 0 || h->y > g_ch + 60) h->active = 0;
    }

    for (i = 0; i < MAX_PART; i++) {
        Particle *p = &g_part[i];
        if (!p->active) continue;
        p->vy += 430 * dt;
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->life -= dt;
        if (p->life <= 0) p->active = 0;
    }

    for (i = 0; i < MAX_TEXT; i++) {
        if (g_texts[i].life <= 0) continue;
        g_texts[i].y -= 34 * dt;
        g_texts[i].life -= dt;
    }

    while (g_trailN > 0 && now - g_trail[0].t > 250) {
        memmove(g_trail, g_trail + 1, (g_trailN - 1) * sizeof(TrailPt));
        g_trailN--;
    }
    if (g_flash > 0) g_flash--;
}

/* ---------------- 绘制 ---------------- */

static void DrawBoard(HDC hdc)
{
    RECT rc;
    HBRUSH base, wood;
    HPEN pen, oldPen;
    HBRUSH oldBrush;
    int i;

    rc.left = 0; rc.top = 0; rc.right = g_cw; rc.bottom = g_ch;
    base = CreateSolidBrush(RGB(82, 54, 34));
    FillRect(hdc, &rc, base);
    DeleteObject(base);

    wood = CreateSolidBrush(RGB(198, 154, 100));
    oldBrush = (HBRUSH)SelectObject(hdc, wood);
    RoundRect(hdc, 12, 12, g_cw - 12, g_ch - 12, 26, 26);
    SelectObject(hdc, oldBrush);
    DeleteObject(wood);

    pen = CreatePen(PS_SOLID, 2, RGB(174, 126, 74));
    oldPen = (HPEN)SelectObject(hdc, pen);
    for (i = 96; i < g_ch - 70; i += 104) {
        MoveToEx(hdc, 22, i, NULL);
        LineTo(hdc, g_cw - 22, i);
    }
    for (i = 0; i < 20; i++) {
        int x = 40 + (i * 157) % (g_cw - 80);
        int y = 42 + (i * 91) % (g_ch - 130);
        Arc(hdc, x - 65, y - 16, x + 65, y + 16, x - 58, y, x + 58, y);
    }
    SelectObject(hdc, oldPen);
    DeleteObject(pen);

    pen = CreatePen(PS_SOLID, 6, RGB(122, 78, 42));
    oldPen = (HPEN)SelectObject(hdc, pen);
    oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    RoundRect(hdc, 12, 12, g_cw - 12, g_ch - 12, 26, 26);
    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);

    /* 案板左上角的挂孔 */
    oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    pen = CreatePen(PS_SOLID, 4, RGB(122, 78, 42));
    oldPen = (HPEN)SelectObject(hdc, pen);
    Ellipse(hdc, 34, 34, 62, 62);
    SelectObject(hdc, oldPen);
    SelectObject(hdc, oldBrush);
    DeleteObject(pen);
}

static void DrawHeart(HDC hdc, int x, int y, int full)
{
    HBRUSH br = CreateSolidBrush(full ? RGB(228, 54, 62) : RGB(150, 130, 110));
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(110, 60, 45));
    HBRUSH ob = (HBRUSH)SelectObject(hdc, br);
    HPEN op = (HPEN)SelectObject(hdc, pen);
    POINT p[3];
    Ellipse(hdc, x - 7, y - 7, x + 1, y + 1);
    Ellipse(hdc, x + 1, y - 7, x + 9, y + 1);
    p[0].x = x - 7; p[0].y = y - 2;
    p[1].x = x + 9; p[1].y = y - 2;
    p[2].x = x + 1; p[2].y = y + 9;
    Polygon(hdc, p, 3);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

static void DrawHUD(HDC hdc, DWORD now)
{
    char buf[96];
    HBRUSH panel;
    HPEN pen, op;
    HBRUSH ob;
    int i;

    panel = CreateSolidBrush(g_flash > 0 ? RGB(255, 226, 220) : RGB(246, 228, 194));
    ob = (HBRUSH)SelectObject(hdc, panel);
    RoundRect(hdc, 18, 16, g_cw - 18, 86, 16, 16);
    SelectObject(hdc, ob);
    DeleteObject(panel);

    pen = CreatePen(PS_SOLID, 3, RGB(126, 82, 44));
    op = (HPEN)SelectObject(hdc, pen);
    ob = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    RoundRect(hdc, 18, 16, g_cw - 18, 86, 16, 16);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(pen);

    sprintf(buf, "得分  %d", g_score);
    DrawText8(hdc, buf, 36, 24, 170, 34, DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(90, 48, 28));
    sprintf(buf, "目标  %d", TARGET_SCORE);
    DrawText8(hdc, buf, 206, 24, 150, 34, DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(90, 48, 28));
    sprintf(buf, "时间  %d s", g_timeLeft);
    DrawText8(hdc, buf, 360, 24, 140, 34, DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(90, 48, 28));

    DrawText8(hdc, "生命", 510, 24, 54, 34, DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(90, 48, 28));
    for (i = 0; i < MAX_LIVES; i++) DrawHeart(hdc, 570 + i * 24, 42, i < g_lives);

    sprintf(buf, "连击 x%d", g_combo > 0 ? g_combo : 0);
    DrawText8(hdc, buf, 654, 24, 190, 34, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
              g_fMid, g_combo >= 3 ? RGB(220, 70, 40) : RGB(90, 48, 28));

    /* 进度条 */
    {
        int bx = 36, by = 66, bw = 430, bh = 12;
        int prog;
        HBRUSH track = CreateSolidBrush(RGB(196, 166, 126));
        HBRUSH fill = CreateSolidBrush(g_score >= TARGET_SCORE ? RGB(240, 130, 40) : RGB(90, 160, 80));
        RECT r;
        r.left = bx; r.top = by; r.right = bx + bw; r.bottom = by + bh;
        FillRect(hdc, &r, track);
        prog = (int)((float)bw * ((float)g_score / (float)TARGET_SCORE));
        if (prog < 0) prog = 0;
        if (prog > bw) prog = bw;
        r.right = bx + prog;
        FillRect(hdc, &r, fill);
        DeleteObject(track);
        DeleteObject(fill);
        pen = CreatePen(PS_SOLID, 1, RGB(122, 82, 44));
        op = (HPEN)SelectObject(hdc, pen);
        ob = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Rectangle(hdc, bx, by, bx + bw, by + bh);
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(pen);
    }

    DrawText8(hdc, "蔬菜 +8~+20  ·  金菜 +50  ·  调料 -15~-25  ·  连续挥刀有倍率",
              520, 66, 360, 18, DT_LEFT | DT_VCENTER | DT_SINGLELINE, g_fSmall, RGB(120, 78, 44));

    (void)now;
}

static void DrawPot(HDC hdc, DWORD now)
{
    int cx = g_cw / 2;
    int base = g_ch - 44;
    int fireOn = (g_score >= TARGET_SCORE || g_state == 2);
    HBRUSH br, ob;
    HPEN pen, op;
    int i;

    /* 灶台 */
    br = CreateSolidBrush(RGB(74, 74, 78));
    ob = (HBRUSH)SelectObject(hdc, br);
    Rectangle(hdc, cx - 140, base - 12, cx + 140, g_ch - 8);
    SelectObject(hdc, ob);
    DeleteObject(br);

    if (fireOn) {
        HBRUSH f1 = CreateSolidBrush(RGB(255, 92, 28));
        HBRUSH f2 = CreateSolidBrush(RGB(255, 172, 38));
        HBRUSH f3 = CreateSolidBrush(RGB(255, 240, 120));
        HBRUSH saved = (HBRUSH)SelectObject(hdc, f1);
        for (i = -3; i <= 3; i++) {
            POINT p[3];
            float ph = 20 + 26 * (float)fabs(sin(now / 160.0 + i * 1.3));
            int fx = cx + i * 21;
            p[0].x = fx - 12; p[0].y = base - 10;
            p[1].x = fx + 12; p[1].y = base - 10;
            p[2].x = fx + (int)(6 * sin(now / 220.0 + i)); p[2].y = base - 10 - (int)ph;
            SelectObject(hdc, i % 2 ? f2 : f1);
            Polygon(hdc, p, 3);
            {
                POINT q[3];
                q[0].x = fx - 6; q[0].y = base - 10;
                q[1].x = fx + 6; q[1].y = base - 10;
                q[2].x = fx; q[2].y = base - 12 - (int)(ph * 0.62f);
                SelectObject(hdc, f3);
                Polygon(hdc, q, 3);
            }
        }
        SelectObject(hdc, saved);
        DeleteObject(f1); DeleteObject(f2); DeleteObject(f3);
    } else {
        br = CreateSolidBrush(RGB(104, 72, 48));
        ob = (HBRUSH)SelectObject(hdc, br);
        Rectangle(hdc, cx - 66, base - 22, cx + 66, base - 8);
        SelectObject(hdc, ob);
        DeleteObject(br);
        pen = CreatePen(PS_SOLID, 2, RGB(70, 46, 30));
        op = (HPEN)SelectObject(hdc, pen);
        for (i = -2; i <= 2; i++) {
            MoveToEx(hdc, cx + i * 24 - 12, base - 20, NULL);
            LineTo(hdc, cx + i * 24 + 12, base - 10);
        }
        SelectObject(hdc, op);
        DeleteObject(pen);
    }

    /* 锅体 */
    br = CreateSolidBrush(RGB(46, 49, 54));
    ob = (HBRUSH)SelectObject(hdc, br);
    pen = CreatePen(PS_SOLID, 3, RGB(24, 26, 30));
    op = (HPEN)SelectObject(hdc, pen);
    Ellipse(hdc, cx - 112, base - 62, cx + 112, base + 8);
    Ellipse(hdc, cx - 120, base - 70, cx + 120, base - 48);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);

    /* 锅把手 */
    pen = CreatePen(PS_SOLID, 7, RGB(32, 34, 38));
    op = (HPEN)SelectObject(hdc, pen);
    Arc(hdc, cx - 158, base - 58, cx - 104, base - 20, cx - 150, base - 42, cx - 110, base - 30);
    Arc(hdc, cx + 104, base - 58, cx + 158, base - 20, cx + 110, base - 30, cx + 150, base - 42);
    SelectObject(hdc, op);
    DeleteObject(pen);

    if (fireOn) {
        DrawText8(hdc, "火已点燃 · 出锅！", cx - 110, base - 54, 220, 24,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fSmall, RGB(255, 236, 160));
        /* 蒸汽 */
        pen = CreatePen(PS_SOLID, 3, RGB(245, 245, 235));
        op = (HPEN)SelectObject(hdc, pen);
        for (i = -1; i <= 1; i++) {
            int sx = cx + i * 46;
            int off = (int)(10 * sin(now / 300.0 + i));
            Arc(hdc, sx - 16 + off, base - 112, sx + 16 + off, base - 76,
                sx - 14 + off, base - 84, sx + 14 + off, base - 96);
        }
        SelectObject(hdc, op);
        DeleteObject(pen);
    } else {
        DrawText8(hdc, "达标后灶火点燃", cx - 90, base - 60, 180, 22,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fSmall, RGB(232, 214, 180));
    }
}

static void DrawVegShape(HDC hdc, ObjType t, int s, const VegCfg *cfg)
{
    HBRUSH outer = CreateSolidBrush(cfg->c1);
    HBRUSH inner = CreateSolidBrush(cfg->c2);
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 245));
    HBRUSH leaf = CreateSolidBrush(RGB(58, 132, 52));
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 255, 240));
    HBRUSH ob = (HBRUSH)SelectObject(hdc, outer);
    HPEN op = (HPEN)SelectObject(hdc, pen);
    POINT pts[3];
    int k;

    switch (t) {
    case VEG_TOMATO:
        Ellipse(hdc, -s, -s, s, s);
        SelectObject(hdc, leaf);
        for (k = 0; k < 5; k++) {
            float a = k * 2 * M_PI / 5;
            Ellipse(hdc, (int)(cosf(a) * 7) - 5, (int)(sinf(a) * 7) - s - 5,
                    (int)(cosf(a) * 7) + 5, (int)(sinf(a) * 7) - s + 5);
        }
        SelectObject(hdc, white);
        Ellipse(hdc, -s + 4, -s + 5, -s + 13, -s + 13);
        break;
    case VEG_CUCUMBER:
        Ellipse(hdc, -s / 2 - 5, -s, s / 2 + 5, s);
        SelectObject(hdc, inner);
        for (k = -1; k <= 1; k++) Ellipse(hdc, k * 8 - 3, -s + 5, k * 8 + 3, s - 5);
        break;
    case VEG_CARROT:
        pts[0].x = -s / 2; pts[0].y = -s / 2;
        pts[1].x = s / 2;  pts[1].y = -s / 2;
        pts[2].x = 0;      pts[2].y = s + 6;
        Polygon(hdc, pts, 3);
        SelectObject(hdc, leaf);
        for (k = -1; k <= 1; k++) {
            Ellipse(hdc, k * 8 - 4, -s - 12, k * 8 + 4, -s / 2 + 2);
        }
        break;
    case VEG_EGGPLANT:
        Ellipse(hdc, -s * 3 / 4, -s / 2, s * 3 / 4, s);
        SelectObject(hdc, leaf);
        Ellipse(hdc, -s / 2, -s - 4, s / 2, -s / 2 + 6);
        Rectangle(hdc, -3, -s - 12, 3, -s / 2);
        break;
    case VEG_CORN:
        Ellipse(hdc, -s / 2 - 3, -s, s / 2 + 3, s);
        SelectObject(hdc, inner);
        for (k = -2; k <= 2; k++) {
            Ellipse(hdc, k * 6 - 3, -s + 4, k * 6 + 3, s - 4);
        }
        SelectObject(hdc, leaf);
        Ellipse(hdc, -s / 2 - 10, 2, -s / 2 + 2, s + 6);
        Ellipse(hdc, s / 2 - 2, 2, s / 2 + 10, s + 6);
        break;
    case VEG_PEPPER:
        Ellipse(hdc, -s * 3 / 4, -s / 3, 0, s);
        Ellipse(hdc, 0, -s / 3, s * 3 / 4, s);
        Ellipse(hdc, -s / 2, -s * 2 / 3, s / 2, s / 2);
        SelectObject(hdc, leaf);
        Rectangle(hdc, -3, -s - 10, 3, -s / 3);
        break;
    case VEG_MUSHROOM:
        Ellipse(hdc, -s, -s, s, s / 3);
        SelectObject(hdc, inner);
        Ellipse(hdc, -s / 3, 0, s / 3, s);
        SelectObject(hdc, white);
        Ellipse(hdc, -s / 2, -s + 4, -s / 4, -s / 2);
        break;
    case VEG_GOLDEN:
        Ellipse(hdc, -s, -s, s, s);
        SelectObject(hdc, white);
        pts[0].x = 0; pts[0].y = -s - 8;
        pts[1].x = -5; pts[1].y = -s + 4;
        pts[2].x = 5; pts[2].y = -s + 4;
        Polygon(hdc, pts, 3);
        pts[0].x = -s - 8; pts[0].y = 0;
        pts[1].x = -s + 4; pts[1].y = -5;
        pts[2].x = -s + 4; pts[2].y = 5;
        Polygon(hdc, pts, 3);
        break;
    default:
        Ellipse(hdc, -s, -s, s, s);
        break;
    }

    SelectObject(hdc, op);
    SelectObject(hdc, ob);
    DeleteObject(outer);
    DeleteObject(inner);
    DeleteObject(white);
    DeleteObject(leaf);
    DeleteObject(pen);
}

static void DrawSeasoning(HDC hdc, int s, const VegCfg *cfg, int penalty)
{
    HBRUSH body = CreateSolidBrush(cfg->c1);
    HBRUSH cap = CreateSolidBrush(cfg->c2);
    HBRUSH label = CreateSolidBrush(RGB(250, 248, 240));
    HBRUSH red = CreateSolidBrush(RGB(228, 46, 46));
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(150, 30, 30));
    HBRUSH ob = (HBRUSH)SelectObject(hdc, body);
    HPEN op = (HPEN)SelectObject(hdc, pen);

    Rectangle(hdc, -s / 2, -s, s / 2, s);
    SelectObject(hdc, cap);
    Rectangle(hdc, -s / 2 - 2, -s - 7, s / 2 + 2, -s);
    SelectObject(hdc, label);
    RoundRect(hdc, -s / 2 + 2, -s / 3, s / 2 - 2, s / 3, 4, 4);
    SelectObject(hdc, red);
    Rectangle(hdc, -6, -2, 6, 2);              /* 减号 */
    Rectangle(hdc, -2, -6, 2, 6);

    SelectObject(hdc, op);
    SelectObject(hdc, ob);
    DeleteObject(body);
    DeleteObject(cap);
    DeleteObject(label);
    DeleteObject(red);
    DeleteObject(pen);
    (void)penalty;
}

static void DrawFalling(HDC hdc, Falling *f)
{
    const VegCfg *cfg = CfgOf(f->type);
    int s = (int)f->size;
    PushTransform(hdc, f->x, f->y, f->rot);
    if (f->seasoning) DrawSeasoning(hdc, s, cfg, cfg->score);
    else DrawVegShape(hdc, f->type, s, cfg);
    PopTransform(hdc);

    if (f->seasoning) {
        HPEN p = CreatePen(PS_DASH, 2, RGB(220, 40, 40));
        HPEN op = (HPEN)SelectObject(hdc, p);
        HBRUSH ob = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
        Ellipse(hdc, f->x - s - 4, f->y - s - 4, f->x + s + 4, f->y + s + 4);
        SelectObject(hdc, ob);
        SelectObject(hdc, op);
        DeleteObject(p);
    }
}

static void DrawHalfShape(HDC hdc, Half *h)
{
    int s = (int)h->size;
    int hh = s * 2 / 3;
    HBRUSH outer = CreateSolidBrush(h->c);
    HBRUSH flesh = CreateSolidBrush(RGB(255, 236, 196));
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(255, 252, 235));
    HBRUSH ob, op_brush;
    HPEN op;

    PushTransform(hdc, h->x, h->y, h->rot);
    ob = (HBRUSH)SelectObject(hdc, outer);
    op = (HPEN)SelectObject(hdc, pen);
    Ellipse(hdc, -s, -hh, s, hh);
    op_brush = (HBRUSH)SelectObject(hdc, flesh);
    Ellipse(hdc, -s + 4, -hh + 4, s - 4, hh - 4);
    MoveToEx(hdc, -s, -hh, NULL);
    LineTo(hdc, -s, hh);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(outer);
    DeleteObject(flesh);
    DeleteObject(pen);
    (void)op_brush;
    PopTransform(hdc);
}

static void DrawTrail(HDC hdc, DWORD now)
{
    int i;
    for (i = 1; i < g_trailN; i++) {
        int age = (int)(now - g_trail[i].t);
        int w;
        HPEN p, op;
        if (age < 0 || age > 250) continue;
        w = (int)(11.0f * (1.0f - age / 250.0f)) + 2;
        p = CreatePen(PS_SOLID, w, RGB(255, 255, 250));
        op = (HPEN)SelectObject(hdc, p);
        MoveToEx(hdc, (int)g_trail[i - 1].x, (int)g_trail[i - 1].y, NULL);
        LineTo(hdc, (int)g_trail[i].x, (int)g_trail[i].y);
        SelectObject(hdc, op);
        DeleteObject(p);
    }
}

static void DrawKnife(HDC hdc)
{
    HBRUSH blade = CreateSolidBrush(RGB(222, 230, 238));
    HBRUSH handle = CreateSolidBrush(RGB(94, 52, 30));
    HBRUSH shine = CreateSolidBrush(RGB(250, 252, 255));
    HPEN pen = CreatePen(PS_SOLID, 2, RGB(120, 132, 142));
    HBRUSH ob;
    HPEN op;
    POINT p[5];

    PushTransform(hdc, (float)g_mouse.x, (float)g_mouse.y, g_knifeAngle);
    ob = (HBRUSH)SelectObject(hdc, handle);
    op = (HPEN)SelectObject(hdc, pen);
    Rectangle(hdc, -36, -8, -4, 8);
    SelectObject(hdc, blade);
    p[0].x = -4;  p[0].y = -11;
    p[1].x = 36;  p[1].y = -12;
    p[2].x = 52;  p[2].y = 0;
    p[3].x = 36;  p[3].y = 12;
    p[4].x = -4;  p[4].y = 11;
    Polygon(hdc, p, 5);
    SelectObject(hdc, shine);
    Rectangle(hdc, 2, -9, 34, -6);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(blade);
    DeleteObject(handle);
    DeleteObject(shine);
    DeleteObject(pen);
    PopTransform(hdc);
}

static void DrawOverlay(HDC hdc)
{
    HBRUSH panel;
    HPEN pen, op;
    HBRUSH ob;
    char buf[96];
    int x = g_cw / 2 - 270, y = g_ch / 2 - 110;

    if (g_state == 1) return;

    ob = (HBRUSH)SelectObject(hdc, GetStockObject(NULL_BRUSH));
    panel = CreateSolidBrush(RGB(250, 238, 212));
    pen = CreatePen(PS_SOLID, 5, RGB(132, 84, 44));
    op = (HPEN)SelectObject(hdc, pen);
    RoundRect(hdc, x, y, x + 540, y + 220, 22, 22);
    SelectObject(hdc, panel);
    RoundRect(hdc, x + 2, y + 2, x + 538, y + 218, 20, 20);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(panel);
    DeleteObject(pen);

    if (g_state == 0) {
        DrawText8(hdc, "案板忍者 · 切菜大作战", x + 30, y + 24, 480, 52,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fTitle, RGB(108, 52, 28));
        DrawText8(hdc, "按住鼠标左键挥动菜刀，切中蔬菜得分，切到调料扣分。",
                  x + 30, y + 82, 480, 30, DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(88, 58, 38));
        DrawText8(hdc, "90 秒内拿到 500 分，底部锅里就会点火出锅！",
                  x + 30, y + 116, 480, 30, DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(178, 74, 34));
        DrawText8(hdc, "漏掉 3 个蔬菜就失败  ·  连续挥刀最高 5 倍连击",
                  x + 30, y + 150, 480, 28, DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fSmall, RGB(120, 80, 50));
        DrawText8(hdc, "点击画面或按空格开始", x + 30, y + 182, 480, 28,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(40, 130, 60));
    } else if (g_state == 2) {
        DrawText8(hdc, "通关！灶火已点燃", x + 30, y + 26, 480, 56,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fTitle, RGB(210, 82, 26));
        sprintf(buf, "本局得分 %d  ·  用时 %d 秒", g_score,
                (int)((GetTickCount() - g_tickStart) / 1000));
        DrawText8(hdc, buf, x + 30, y + 92, 480, 32,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(90, 52, 30));
        sprintf(buf, "最高连击 x%d  ·  共切中 %d 次", g_maxCombo, g_cutCount);
        DrawText8(hdc, buf, x + 30, y + 130, 480, 30,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(90, 52, 30));
        DrawText8(hdc, "按 R 或点击画面再来一局", x + 30, y + 172, 480, 30,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(40, 130, 60));
    } else {
        DrawText8(hdc, "游戏结束", x + 30, y + 26, 480, 56,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fTitle, RGB(168, 46, 42));
        sprintf(buf, "最终得分 %d / %d", g_score, TARGET_SCORE);
        DrawText8(hdc, buf, x + 30, y + 92, 480, 32,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(90, 52, 30));
        DrawText8(hdc, g_lives <= 0 ? "蔬菜漏得太多啦，再练练刀工！" : "时间到，火还没烧起来！",
                  x + 30, y + 130, 480, 30,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(120, 78, 50));
        DrawText8(hdc, "按 R 或点击画面重新挑战", x + 30, y + 172, 480, 30,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fMid, RGB(40, 130, 60));
    }
}

static void Render(DWORD now)
{
    HDC hdc;
    int i;

    if (!g_memDC || !g_hwnd) return;
    hdc = GetDC(g_hwnd);
    if (!hdc) return;

    DrawBoard(g_memDC);
    DrawHUD(g_memDC, now);
    DrawPot(g_memDC, now);

    for (i = 0; i < MAX_HALF; i++) if (g_half[i].active) DrawHalfShape(g_memDC, &g_half[i]);

    for (i = 0; i < MAX_PART; i++) {
        Particle *p = &g_part[i];
        HBRUSH br;
        HBRUSH ob;
        if (!p->active) continue;
        br = CreateSolidBrush(p->c);
        ob = (HBRUSH)SelectObject(g_memDC, br);
        Ellipse(g_memDC, (int)(p->x - p->r), (int)(p->y - p->r),
                (int)(p->x + p->r), (int)(p->y + p->r));
        SelectObject(g_memDC, ob);
        DeleteObject(br);
    }

    for (i = 0; i < MAX_FALL; i++) if (g_fall[i].active) DrawFalling(g_memDC, &g_fall[i]);

    for (i = 0; i < MAX_TEXT; i++) {
        if (g_texts[i].life <= 0) continue;
        DrawText8(g_memDC, g_texts[i].s, (int)g_texts[i].x - 70, (int)g_texts[i].y - 16,
                  140, 30, DT_CENTER | DT_VCENTER | DT_SINGLELINE, g_fBig, g_texts[i].c);
    }

    DrawTrail(g_memDC, now);
    DrawKnife(g_memDC);
    DrawOverlay(g_memDC);

    BitBlt(hdc, 0, 0, g_cw, g_ch, g_memDC, 0, 0, SRCCOPY);
    ReleaseDC(g_hwnd, hdc);
}

/* ---------------- 窗口与消息循环 ---------------- */

static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g_hwnd = h;
        InitBackBuffer(h);
        InitGame();
        return 0;

    case WM_SIZE:
        InitBackBuffer(h);
        InvalidateRect(h, NULL, FALSE);
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            SetCursor(NULL);
            return TRUE;
        }
        break;

    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp);
        int y = GET_Y_LPARAM(lp);
        int dx = x - g_mouse.x;
        int dy = y - g_mouse.y;
        g_mouseInside = 1;
        if (dx || dy) g_knifeAngle = atan2((float)dy, (float)dx);
        if (g_mouseDown && g_state == 1) {
            if (dx * dx + dy * dy > 4) DoCut(g_mouse.x, g_mouse.y, x, y);
            if (g_trailN < MAX_TRAIL) {
                g_trail[g_trailN].x = (float)x;
                g_trail[g_trailN].y = (float)y;
                g_trail[g_trailN].t = GetTickCount();
                g_trailN++;
            } else {
                memmove(g_trail, g_trail + 1, (MAX_TRAIL - 1) * sizeof(TrailPt));
                g_trail[MAX_TRAIL - 1].x = (float)x;
                g_trail[MAX_TRAIL - 1].y = (float)y;
                g_trail[MAX_TRAIL - 1].t = GetTickCount();
            }
        }
        g_mouse.x = x;
        g_mouse.y = y;
        return 0;
    }

    case WM_LBUTTONDOWN:
        g_mouse.x = GET_X_LPARAM(lp);
        g_mouse.y = GET_Y_LPARAM(lp);
        g_mouseInside = 1;
        if (g_state == 0 || g_state == 2 || g_state == 3) StartGame();
        else g_mouseDown = 1;
        return 0;

    case WM_LBUTTONUP:
        g_mouseDown = 0;
        return 0;

    case WM_KEYDOWN:
        if (wp == 'R' || wp == 'r') StartGame();
        else if (wp == VK_SPACE) { if (g_state == 0) StartGame(); }
        else if (wp == VK_ESCAPE) DestroyWindow(h);
        return 0;

    case WM_DESTROY:
        if (g_oldBM && g_memDC) SelectObject(g_memDC, g_oldBM);
        if (g_memBM) DeleteObject(g_memBM);
        if (g_memDC) DeleteDC(g_memDC);
        if (g_fTitle) DeleteObject(g_fTitle);
        if (g_fBig) DeleteObject(g_fBig);
        if (g_fMid) DeleteObject(g_fMid);
        if (g_fSmall) DeleteObject(g_fSmall);
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProcW(h, msg, wp, lp);
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nCmdShow)
{
    WNDCLASSW wc;
    RECT rc;
    HWND hwnd;
    MSG msg;

    (void)hPrev; (void)lpCmd;
    srand((unsigned int)time(NULL));

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(NULL_BRUSH);
    wc.lpszClassName = L"CutBoardNinjaClass";

    if (!RegisterClassW(&wc)) {
        MessageBoxW(NULL, L"窗口类注册失败", L"案板忍者", MB_ICONERROR);
        return 1;
    }

    g_fTitle = MakeFont(42, FW_BOLD, L"Microsoft YaHei");
    g_fBig   = MakeFont(24, FW_BOLD, L"Microsoft YaHei");
    g_fMid   = MakeFont(19, FW_BOLD, L"Microsoft YaHei");
    g_fSmall = MakeFont(14, FW_NORMAL, L"Microsoft YaHei");

    rc.left = 0; rc.top = 0; rc.right = CLIENT_W; rc.bottom = CLIENT_H;
    AdjustWindowRect(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);

    hwnd = CreateWindowW(L"CutBoardNinjaClass", L"案板忍者 · 切菜大作战",
                         WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                         CW_USEDEFAULT, CW_USEDEFAULT,
                         rc.right - rc.left, rc.bottom - rc.top,
                         NULL, NULL, hInst, NULL);
    if (!hwnd) {
        MessageBoxW(NULL, L"窗口创建失败", L"案板忍者", MB_ICONERROR);
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    memset(&msg, 0, sizeof(msg));
    while (msg.message != WM_QUIT) {
        DWORD now;
        float dt;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) break;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (msg.message == WM_QUIT) break;

        now = GetTickCount();
        dt = (now - g_tickLast) / 1000.0f;
        if (dt > 0.05f) dt = 0.05f;
        if (dt < 0) dt = 0;
        g_tickLast = now;

        Update(dt, now);
        Render(now);
        Sleep(8);
    }

    return 0;
}
