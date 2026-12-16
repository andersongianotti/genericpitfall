/*
 * Generic Pitfall - jogo de plataforma lateral inspirado no clássico Atari Pitfall
 * Feito em C puro com Win32 API (sem dependências externas)
 *
 * Compilar (MinGW gcc):
 *   gcc -O2 -o genericpitfall.exe pitfall.c -lgdi32 -luser32 -mwindows
 *
 * Controles:
 *   Seta esquerda/direita ou A/D - mover
 *   Espaco / Seta para cima / W - pular (segure no cipó para balancar)
 *   Esc - sair
 */

#include <windows.h>
#include <math.h>
#include <stdio.h>

#define SCREEN_W 960
#define SCREEN_H 540
#define WORLD_H 540
#define LEVEL_W 6200
#define GRAVITY 0.45f
#define MOVE_SPEED 4.0f
#define JUMP_VEL -12.5f
#define PI_F 3.14159265f

/* ---------- nível ---------- */

typedef struct { float x, y, w, h; int kind; } Platform;
/* kind: 0 = terra (grama em cima), 1 = madeira, 2 = pedra */

typedef struct { float x, yTop, yBottom; } Vine;

typedef struct { float x, y, w, h, xMin, xMax, speed, dir; int type; int alive; } Enemy;
/* type 0 = escorpiao (terra), 1 = jacare (agua) */

typedef struct { float x, y, taken; } Gem;

static Platform platforms[] = {
    /* chão inicial */
    {0,   480, 700, 60, 0},
    /* gap de água 1 com jacaré */
    {780, 480, 620, 60, 0},
    /* plataformas elevadas */
    {1500, 400, 140, 20, 1},
    {1720, 330, 140, 20, 1},
    /* trecho com cipós sobre o abismo */
    {2000, 480, 900, 60, 0},
    /* gap fundo com jacaré */
    {3050, 500, 550, 40, 0},
    {3700, 480, 700, 60, 0},
    /* plataformas de pedra */
    {3800, 380, 160, 24, 2},
    {4100, 300, 160, 24, 2},
    {4400, 380, 160, 24, 2},
    /* cipó até o cofre */
    {4500, 480, 1700, 60, 0},
};
#define NPLAT (sizeof(platforms)/sizeof(platforms[0]))

static Vine vines[] = {
    {2150, 180, 420},
    {2400, 160, 400},
    {2650, 180, 420},
    {3150, 300, 470},   /* cipó sobre o gap fundo */
    {4800, 200, 420},
    {5100, 180, 400},
};
#define NVINES (sizeof(vines)/sizeof(vines[0]))

static Enemy enemies[] = {
    {900,  430, 40, 24, 820,  1120, 1.2f, 1, 1},  /* jacare agua 1 */
    {1850, 376, 36, 22, 1500, 1640, 1.0f, 1, 1},  /* escorpiao plat 1 */
    {3200, 466, 40, 22, 3080, 3520, 1.4f, 1, 1},  /* jacare agua 2 */
    {3950, 346, 36, 22, 3820, 4040, 1.1f, 1, 1},  /* escorpiao pedra */
    {5600, 446, 36, 22, 5400, 5750, 1.3f, 1, 1},  /* escorpiao final */
};
#define NENEMY (sizeof(enemies)/sizeof(enemies[0]))

static Gem gems[] = {
    {200,  430, 0}, {420, 430, 0}, {620, 430, 0},
    {1560, 350, 0}, {1790, 280, 0},
    {2200, 380, 0}, {2470, 300, 0}, {2720, 360, 0},
    {3300, 300, 0},
    {3880, 330, 0}, {4170, 250, 0}, {4470, 330, 0},
    {4850, 350, 0}, {5150, 300, 0}, {5600, 400, 0}, {5900, 400, 0},
};
#define NGEM (sizeof(gems)/sizeof(gems[0]))

#define TREASURE_X 6100.0f
#define TREASURE_Y 400.0f

/* ---------- jogador ---------- */

#define PW 20.0f
#define PH 34.0f

typedef struct {
    float x, y, vx, vy;
    int onGround;
    int onVine;
    float vineX, vineY;      /* ponto de ancoragem do cipó */
    float vineLen, vineAng, vineAngVel;
    int facing;
    float animT;
} Player;

static Player player;
static float camX;
static int score, lives, gameState; /* 0=jogando 1=morto 2=venceu 3=gameover */
static int deathTimer, winTimer;
static DWORD startTime;
static int won;

static void resetPlayer(void) {
    player.x = 60; player.y = 480 - PH;
    player.vx = player.vy = 0;
    player.onGround = 0;
    player.onVine = 0;
    player.facing = 1;
    player.animT = 0;
    camX = 0;
}

static void killPlayer(void) {
    if (gameState != 0) return;
    lives--;
    gameState = 1;
    deathTimer = 0;
    player.onVine = 0;
}

static int overlap(float ax, float ay, float aw, float ah,
                   float bx, float by, float bw, float bh) {
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

/* ---------- física ---------- */

static void updatePlayer(void) {
    int left  = (GetAsyncKeyState(VK_LEFT)  || GetAsyncKeyState('A')) ? 1 : 0;
    int right = (GetAsyncKeyState(VK_RIGHT) || GetAsyncKeyState('D')) ? 1 : 0;
    int jump  = (GetAsyncKeyState(VK_SPACE) || GetAsyncKeyState(VK_UP) || GetAsyncKeyState('W')) ? 1 : 0;

    if (player.onVine) {
        /* pêndulo no cipó */
        float torque = (right - left) * 0.35f;
        player.vineAngVel += (GRAVITY / player.vineLen) * sinf(player.vineAng) * 0.9f;
        player.vineAngVel += torque;
        player.vineAngVel *= 0.995f; /* atrito */
        player.vineAng += player.vineAngVel;
        if (player.vineAng > 1.2f)  { player.vineAng = 1.2f;  player.vineAngVel *= -0.4f; }
        if (player.vineAng < -1.2f) { player.vineAng = -1.2f; player.vineAngVel *= -0.4f; }

        player.x = player.vineX + player.vineLen * sinf(player.vineAng) - PW / 2;
        player.y = player.vineY + player.vineLen * cosf(player.vineAng) - PH / 2;

        if (jump) {
            /* solta com impulso */
            player.vx = player.vineLen * cosf(player.vineAng) * player.vineAngVel;
            player.vy = player.vineLen * sinf(player.vineAng) * player.vineAngVel - 4.0f;
            player.onVine = 0;
        } else if (!jump && player.vineAngVel == 0.0f) {
            /* parado pendurado */
        }
        if (!jump && fabsf(player.vineAngVel) < 0.001f) {
            /* mantém pendurado */
        }
        /* desce do cipó se chegar no chão */
        if (player.y + PH >= WORLD_H - 80 && player.vineY > 400) {
            player.onVine = 0;
            player.y = WORLD_H - 80 - PH;
            player.vy = 0;
        }
    } else {
        /* movimento horizontal */
        player.vx = (right - left) * MOVE_SPEED;
        if (left) player.facing = -1;
        if (right) player.facing = 1;

        /* pular */
        if (jump && player.onGround) {
            player.vy = JUMP_VEL;
            player.onGround = 0;
        }

        player.vy += GRAVITY;
        if (player.vy > 14.0f) player.vy = 14.0f;

        /* tentar agarrar cipó */
        if (jump) {
            for (int i = 0; i < NVINES; i++) {
                Vine *v = &vines[i];
                float pcx = player.x + PW / 2;
                if (fabsf(pcx - v->x) < 16 && player.y + PH / 2 > v->yTop && player.y < v->yBottom) {
                    player.onVine = 1;
                    player.vineX = v->x;
                    player.vineY = v->yTop;
                    float dx = pcx - v->x;
                    float dy = (player.y + PH / 2) - v->yTop;
                    player.vineLen = sqrtf(dx * dx + dy * dy);
                    if (player.vineLen < 20) player.vineLen = 20;
                    if (player.vineLen > 300) player.vineLen = 300;
                    player.vineAng = atan2f(dx, dy);
                    player.vineAngVel = 0;
                    player.vx = player.vy = 0;
                    break;
                }
            }
        }

        /* mover X + colisão */
        player.x += player.vx;
        if (player.x < 0) player.x = 0;
        if (player.x > LEVEL_W - PW) player.x = LEVEL_W - PW;
        for (unsigned i = 0; i < NPLAT; i++) {
            Platform *p = &platforms[i];
            if (overlap(player.x, player.y, PW, PH, p->x, p->y, p->w, p->h)) {
                if (player.vx > 0) player.x = p->x - PW;
                else if (player.vx < 0) player.x = p->x + p->w;
            }
        }

        /* mover Y + colisão */
        int wasGround = player.onGround;
        player.onGround = 0;
        player.y += player.vy;
        for (unsigned i = 0; i < NPLAT; i++) {
            Platform *p = &platforms[i];
            if (overlap(player.x, player.y, PW, PH, p->x, p->y, p->w, p->h)) {
                if (player.vy > 0) {
                    player.y = p->y - PH;
                    player.vy = 0;
                    player.onGround = 1;
                } else if (player.vy < 0) {
                    player.y = p->y + p->h;
                    player.vy = 0;
                }
            }
        }
        /* caiu no "abismo" (fora das plataformas, abaixo do nível) */
        if (player.y > WORLD_H + 100) killPlayer();
        (void)wasGround;
    }

    player.animT += fabsf(player.vx) * 0.05f + (player.onGround ? 0 : 0.02f);

    /* câmera */
    float target = player.x + PW / 2 - SCREEN_W / 2;
    if (target < 0) target = 0;
    if (target > LEVEL_W - SCREEN_W) target = LEVEL_W - SCREEN_W;
    camX += (target - camX) * 0.15f;
}

static void updateEnemies(void) {
    for (unsigned i = 0; i < NENEMY; i++) {
        Enemy *e = &enemies[i];
        if (!e->alive) continue;
        e->x += e->dir * e->speed;
        if (e->x < e->xMin) { e->x = e->xMin; e->dir = 1; }
        if (e->x + e->w > e->xMax) { e->x = e->xMax - e->w; e->dir = -1; }
        /* colisão com jogador */
        if (overlap(player.x, player.y, PW, PH, e->x, e->y, e->w, e->h)) {
            killPlayer();
        }
    }
    /* gemas */
    for (unsigned i = 0; i < NGEM; i++) {
        if (!gems[i].taken && overlap(player.x, player.y, PW, PH,
                                   gems[i].x, gems[i].y, 16, 16)) {
            gems[i].taken = 1;
            score += 100;
        }
    }
    /* tesouro */
    if (overlap(player.x, player.y, PW, PH, TREASURE_X - 30, TREASURE_Y - 30, 60, 60)) {
        if (!won) {
            won = 1;
            gameState = 2;
            winTimer = 0;
            score += 1000;
        }
    }
}

static void gameLogic(void) {
    if (gameState == 0) {
        updatePlayer();
        updateEnemies();
    } else if (gameState == 1) {
        deathTimer++;
        if (deathTimer > 90) {
            if (lives <= 0) gameState = 3;
            else { resetPlayer(); gameState = 0; }
        }
    } else if (gameState == 2) {
        winTimer++;
        if (winTimer > 300 && GetAsyncKeyState(VK_RETURN)) {
            /* reinicia */
            for (unsigned i = 0; i < NGEM; i++) gems[i].taken = 0;
            for (unsigned i = 0; i < NENEMY; i++) enemies[i].alive = 1;
            score = 0; lives = 3; won = 0;
            resetPlayer();
            gameState = 0;
            startTime = GetTickCount();
        }
    } else if (gameState == 3) {
        if (GetAsyncKeyState(VK_RETURN)) {
            for (unsigned i = 0; i < NGEM; i++) gems[i].taken = 0;
            for (unsigned i = 0; i < NENEMY; i++) enemies[i].alive = 1;
            score = 0; lives = 3; won = 0;
            resetPlayer();
            gameState = 0;
            startTime = GetTickCount();
        }
    }
    if (GetAsyncKeyState(VK_ESCAPE)) {
        PostQuitMessage(0);
    }
}

/* ---------- desenho ---------- */

static void rect(HDC hdc, int x, int y, int w, int h, COLORREF c) {
    HBRUSH b = CreateSolidBrush(c);
    RECT r = { x, y, x + w, y + h };
    FillRect(hdc, &r, b);
    DeleteObject(b);
}

static void drawBackground(HDC hdc, int cam) {
    /* céu em faixas */
    for (int y = 0; y < WORLD_H; y += 20) {
        int t = y * 100 / WORLD_H;
        int r = 100 + t / 3, g = 160 + t / 4, b = 220 - t / 5;
        if (r > 255) r = 255; if (g > 255) g = 255;
        rect(hdc, 0, y, SCREEN_W, 20, RGB(r, g, b));
    }
    /* árvores ao fundo (parallax) */
    for (int i = -1; i < 12; i++) {
        int tx = i * 220 - (cam / 2) % 220;
        int ty = 480 - ((i * 37) % 60);
        rect(hdc, tx, ty - 120, 14, 120, RGB(30, 90, 40));       /* tronco */
        rect(hdc, tx - 25, ty - 160, 64, 60, RGB(20, 110, 45));   /* copa */
        rect(hdc, tx - 10, ty - 180, 44, 40, RGB(25, 130, 50));
    }
    /* chão distante */
    rect(hdc, 0, 480, SCREEN_W, WORLD_H - 480, RGB(60, 140, 60));
}

static void drawPlatforms(HDC hdc, int cam) {
    for (unsigned i = 0; i < NPLAT; i++) {
        Platform *p = &platforms[i];
        int x = (int)(p->x - cam), y = (int)p->y;
        if (x + p->w < 0 || x > SCREEN_W) continue;
        if (p->kind == 0) {
            /* terra: grama + terra */
            rect(hdc, x, y, (int)p->w, 10, RGB(50, 160, 60));
            rect(hdc, x, y + 10, (int)p->w, (int)p->h - 10, RGB(110, 75, 45));
            rect(hdc, x, y + (int)p->h - 8, (int)p->w, 8, RGB(80, 55, 35));
        } else if (p->kind == 1) {
            /* madeira */
            rect(hdc, x, y, (int)p->w, (int)p->h, RGB(140, 95, 50));
            rect(hdc, x, y, (int)p->w, 5, RGB(170, 120, 65));
        } else {
            /* pedra */
            rect(hdc, x, y, (int)p->w, (int)p->h, RGB(110, 110, 115));
            rect(hdc, x, y, (int)p->w, 5, RGB(140, 140, 145));
        }
    }
}

static void drawWater(HDC hdc, int cam) {
    /* água nos gaps (regiões baixas entre plataformas) */
    int waterY = 510;
    rect(hdc, 0, waterY, SCREEN_W, WORLD_H - waterY, RGB(30, 90, 180));
    /* ondulação simples */
    for (int x = 0; x < SCREEN_W; x += 24) {
        int wx = x - (cam % 24);
        rect(hdc, wx, waterY + ((x / 24) % 2) * 4, 16, 4, RGB(60, 140, 220));
    }
}

static void drawVines(HDC hdc, int cam) {
    for (unsigned i = 0; i < NVINES; i++) {
        Vine *v = &vines[i];
        int x = (int)(v->x - cam);
        if (x < -10 || x > SCREEN_W + 10) continue;
        rect(hdc, x - 3, (int)v->yTop, 6, (int)(v->yBottom - v->yTop), RGB(60, 130, 50));
        rect(hdc, x - 1, (int)v->yTop, 2, (int)(v->yBottom - v->yTop), RGB(90, 170, 70));
        /* folhas */
        rect(hdc, x - 8, (int)v->yTop + 20, 8, 6, RGB(40, 120, 50));
        rect(hdc, x + 2, (int)v->yTop + 60, 8, 6, RGB(40, 120, 50));
    }
}

static void drawGems(HDC hdc, int cam) {
    for (unsigned i = 0; i < NGEM; i++) {
        if (gems[i].taken) continue;
        int x = (int)(gems[i].x - cam), y = (int)gems[i].y;
        if (x < -20 || x > SCREEN_W + 20) continue;
        int bob = (int)(sin((float)GetTickCount() * 0.005f + i) * 3);
        /* losango */
        rect(hdc, x + 4, y + bob, 8, 8, RGB(0, 220, 220));
        rect(hdc, x + 6, y + bob + 2, 4, 4, RGB(180, 255, 255));
    }
}

static void drawTreasure(HDC hdc, int cam) {
    int x = (int)(TREASURE_X - cam), y = (int)TREASURE_Y;
    if (x < -80 || x > SCREEN_W + 80) return;
    /* baú */
    rect(hdc, x, y, 60, 40, RGB(120, 70, 30));
    rect(hdc, x, y - 10, 60, 12, RGB(90, 50, 20));
    rect(hdc, x + 26, y + 12, 8, 10, RGB(240, 200, 60));
    rect(hdc, x + 28, y + 14, 4, 6, RGB(255, 240, 150));
    /* brilho */
    rect(hdc, x + 10, y - 20 + (int)(sin((float)GetTickCount() * 0.004f) * 3), 6, 6, RGB(255, 230, 100));
    rect(hdc, x + 44, y - 14 - (int)(sin((float)GetTickCount() * 0.004f) * 3), 6, 6, RGB(255, 230, 100));
}

static void drawEnemy(HDC hdc, Enemy *e, int cam) {
    int x = (int)(e->x - cam), y = (int)e->y;
    if (x < -60 || x > SCREEN_W + 60) return;
    if (e->type == 1) {
        /* jacaré */
        rect(hdc, x, y + 8, (int)e->w, (int)e->h - 8, RGB(50, 110, 60));
        rect(hdc, x + (int)e->w - 14, y, 16, 12, RGB(50, 110, 60));
        rect(hdc, x + (int)e->w - 10, y + 2, 4, 4, RGB(255, 60, 60)); /* olho */
        rect(hdc, x + 4, y + 12, (int)e->w - 8, 4, RGB(35, 80, 45));
    } else {
        /* escorpião */
        rect(hdc, x, y + (int)e->h - 10, (int)e->w, 10, RGB(140, 40, 160));
        rect(hdc, x + (int)e->w - 12, y, 12, 14, RGB(160, 50, 180));
        rect(hdc, x + (int)e->w - 14, y - 8, 6, 10, RGB(160, 50, 180)); /* ferrão */
        rect(hdc, x + (int)e->w - 16, y - 10, 4, 4, RGB(255, 80, 80));
        /* patas */
        rect(hdc, x + 4, y + (int)e->h - 6, 4, 6, RGB(100, 30, 120));
        rect(hdc, x + (int)e->w - 10, y + (int)e->h - 6, 4, 6, RGB(100, 30, 120));
    }
}

static void drawPlayer(HDC hdc, int cam) {
    int x = (int)(player.x - cam), y = (int)player.y;
    int legSwing = (int)(sin(player.animT * 6.0f) * 4);
    /* pernas */
    rect(hdc, x + 4, y + PH - 10 + (player.onGround ? legSwing : 0), 5, 10 - (player.onGround ? legSwing : 0), RGB(60, 60, 160));
    rect(hdc, x + 11, y + PH - 10 - (player.onGround ? legSwing : 0), 5, 10 + (player.onGround ? legSwing : 0), RGB(60, 60, 160));
    /* corpo */
    rect(hdc, x + 2, y + 10, PW - 4, PH - 22, RGB(200, 60, 50));
    /* braços */
    rect(hdc, x - 2, y + 12, 4, 12, RGB(200, 140, 100));
    rect(hdc, x + PW - 2, y + 12, 4, 12, RGB(200, 140, 100));
    /* cabeça */
    rect(hdc, x + 3, y, PW - 6, 12, RGB(220, 170, 130));
    /* olho */
    rect(hdc, x + (player.facing > 0 ? PW - 9 : 4), y + 4, 4, 4, RGB(20, 20, 20));
    /* chapéu de safari */
    rect(hdc, x + 1, y - 4, PW - 2, 5, RGB(170, 130, 70));
    rect(hdc, x + 3, y - 8, PW - 6, 5, RGB(190, 150, 85));
}

static void drawHUD(HDC hdc) {
    /* placar */
    rect(hdc, 10, 10, 200, 24, RGB(0, 0, 0));
    char buf[64];
    sprintf(buf, "PONTOS: %d", score);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    TextOutA(hdc, 18, 14, buf, (int)strlen(buf));
    sprintf(buf, "TEMPO: %u s", (GetTickCount() - startTime) / 1000);
    TextOutA(hdc, 110, 14, buf, (int)strlen(buf));

    /* vidas */
    for (int i = 0; i < 3; i++) {
        COLORREF c = i < lives ? RGB(255, 60, 60) : RGB(90, 30, 30);
        rect(hdc, 10 + i * 26, 40, 18, 18, c);
    }

    /* mensagens */
    if (gameState == 1) {
        rect(hdc, SCREEN_W / 2 - 150, SCREEN_H / 2 - 30, 300, 60, RGB(0, 0, 0));
        TextOutA(hdc, SCREEN_W / 2 - 60, SCREEN_H / 2 - 20, "VOCE MORREU!", 14);
    } else if (gameState == 2) {
        rect(hdc, SCREEN_W / 2 - 200, SCREEN_H / 2 - 60, 400, 120, RGB(0, 0, 0));
        TextOutA(hdc, SCREEN_W / 2 - 80, SCREEN_H / 2 - 45, "TESOURO ENCONTRADO!", 23);
        sprintf(buf, "PONTUACAO FINAL: %d", score);
        TextOutA(hdc, SCREEN_W / 2 - 110, SCREEN_H / 2 - 10, buf, (int)strlen(buf));
        TextOutA(hdc, SCREEN_W / 2 - 90, SCREEN_H / 2 + 15, "ENTER p/ jogar de novo", 27);
    } else if (gameState == 3) {
        rect(hdc, SCREEN_W / 2 - 150, SCREEN_H / 2 - 40, 300, 80, RGB(0, 0, 0));
        TextOutA(hdc, SCREEN_W / 2 - 70, SCREEN_H / 2 - 25, "FIM DE JOGO", 13);
        sprintf(buf, "PONTOS: %d", score);
        TextOutA(hdc, SCREEN_W / 2 - 55, SCREEN_H / 2 + 0, buf, (int)strlen(buf));
        TextOutA(hdc, SCREEN_W / 2 - 90, SCREEN_H / 2 + 20, "ENTER p/ reiniciar", 21);
    }
}

/* ---------- loop ---------- */

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            HDC mem = CreateCompatibleDC(hdc);
            HBITMAP bmp = CreateCompatibleBitmap(hdc, SCREEN_W, SCREEN_H);
            SelectObject(mem, bmp);

            int cam = (int)camX;
            drawBackground(mem, cam);
            drawWater(mem, cam);
            drawPlatforms(mem, cam);
            drawVines(mem, cam);
            drawGems(mem, cam);
            drawTreasure(mem, cam);
            for (unsigned i = 0; i < NENEMY; i++) drawEnemy(mem, &enemies[i], cam);
            drawPlayer(mem, cam);
            drawHUD(mem);

            BitBlt(hdc, 0, 0, SCREEN_W, SCREEN_H, mem, 0, 0, SRCCOPY);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) PostQuitMessage(0);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "GenericPitfallClass";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassA(&wc);

    HWND hwnd = CreateWindowExA(0, "GenericPitfallClass", "Generic Pitfall",
        WS_OVERLAPPEDWINDOW & ~WS_THICKFRAME & ~WS_MAXIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, SCREEN_W + 16, SCREEN_H + 40,
        NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, nShow);

    score = 0; lives = 3; won = 0;
    gameState = 0;
    resetPlayer();
    startTime = GetTickCount();

    MSG msg;
    DWORD last = GetTickCount();
    while (1) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) return 0;
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        DWORD now = GetTickCount();
        /* passo fixo ~60fps */
        if (now - last >= 16) {
            last = now;
            gameLogic();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        Sleep(1);
    }
    return 0;
}
