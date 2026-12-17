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

typedef struct { float x, yTop, yBottom; } Ladder;
/* escada que desce do chao (y~480) ate o piso da caverna (y~780) */
static Ladder ladders[] = {
    {4880, 430, 800},
    {5350, 430, 800},
    {5740, 430, 800},
};
#define NLADDERS (sizeof(ladders)/sizeof(ladders[0]))

typedef struct { float x, y, w, h, xMin, xMax, speed, dir; int type; int alive; } Enemy;
/* type 0 = escorpiao (terra), 1 = jacare (agua) */

typedef struct { float x, y, taken; } Gem;

static Platform platforms[] = {
    /* chão inicial */
    {0,   480, 620, 60, 0},
    /* lago 1 (gap 620-820) com jacaré */
    {820, 480, 580, 60, 0},
    /* plataformas elevadas */
    {1500, 400, 140, 20, 1},
    {1720, 330, 140, 20, 1},
    /* trecho com cipós sobre o abismo */
    {2000, 480, 900, 60, 0},
    /* grande lago com ilha central e jacarés nas duas margens de água */
    {2900, 480, 280, 60, 0},
    {3180, 500, 260, 40, 0},   /* ilha central do lago */
    {3700, 480, 700, 60, 0},
    /* plataformas de pedra */
    {3800, 380, 160, 24, 2},
    {4100, 300, 160, 24, 2},
    {4400, 380, 160, 24, 2},
    /* cipó até o cofre */
    {4500, 480, 1700, 60, 0},
    /* caverna subterranea (kind 3 = rocha) */
    {4780, 620, 1040, 40, 3},   /* teto */
    {4780, 780, 1040, 60, 3},   /* piso */
    {4760, 600, 40, 240, 3},    /* parede esquerda */
    {5780, 600, 40, 240, 3},    /* parede direita */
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
    {640,  494, 40, 24, 640,  780, 1.2f, 1, 1},  /* jacare lago 1 */
    {1850, 376, 36, 22, 1500, 1640, 1.0f, 1, 1},  /* escorpiao plat 1 */
    {2930, 494, 40, 24, 2930, 3140, 1.3f, 1, 1},  /* jacare lago grande (esq) */
    {3470, 494, 40, 24, 3470, 3660, 1.1f, -1, 1}, /* jacare lago grande (dir) */
    {3950, 346, 36, 22, 3820, 4040, 1.1f, 1, 1},  /* escorpiao pedra */
    {5400, 446, 36, 22, 5400, 5680, 1.3f, 1, 1},  /* escorpiao final */
    {5100, 756, 36, 24, 4950, 5250, 1.2f, 1, 1},  /* escorpiao caverna 1 */
    {5500, 756, 36, 24, 5450, 5680, 1.4f, -1, 1},/* escorpiao caverna 2 */
};
#define NENEMY (sizeof(enemies)/sizeof(enemies[0]))

static Gem gems[] = {
    {200,  430, 0}, {420, 430, 0}, {620, 430, 0},
    {1560, 350, 0}, {1790, 280, 0},
    {2200, 380, 0}, {2470, 300, 0}, {2720, 360, 0},
    {3300, 300, 0},
    {3880, 330, 0}, {4170, 250, 0}, {4470, 330, 0},
    {4850, 350, 0}, {5150, 300, 0}, {5600, 400, 0}, {5900, 400, 0},
    {5300, 742, 0}, {5700, 742, 0},   /* gemas na caverna */
};
#define NGEM (sizeof(gems)/sizeof(gems[0]))

#define TREASURE_X 6100.0f
#define TREASURE_Y 400.0f

/* ---------- jogador ---------- */

#define PW 20.0f
#define PH 34.0f
#define PH_CROUCH 20.0f

typedef struct {
    float x, y, vx, vy;
    int onGround;
    int onVine;
    int crouch;
    int onLadder;
    int riding;          /* indice do jacare que serve de plataforma, -1 = nenhum */
    float h;               /* altura atual (agacha encolhe) */
    float vineX, vineY;    /* ponto de ancoragem do cipó */
    float vineLen, vineAng, vineAngVel;
    float ladderX;         /* posicao x da escada em que esta */
    int facing;
    float animT;
} Player;

static Player player;
static float camX;
static float camY;
#define LEVEL_BOTTOM 1000.0f
static int score, lives, gameState; /* 0=jogando 1=morto 2=venceu 3=gameover */
static int deathTimer, winTimer;
static DWORD startTime;
static int won;

static unsigned rngState = 999331;
static unsigned rnd(void) {
    rngState = rngState * 1103515245u + 12345u;
    return (rngState >> 16) & 0x7FFF;
}

static int overlap(float ax, float ay, float aw, float ah,
                   float bx, float by, float bw, float bh);
static void killPlayer(void);

/* ---------- perigos: troncos rolando e passarinhos ---------- */

typedef struct { float x, y, w, h, vx; int type, alive; } Hazard;
/* type 0 = tronco rolando no chao, 1 = passaro voando */

static Hazard hazards[64];
static int logTimer = 200, birdTimer = 150;

/* topo do chao (plataformas kind 0) na posicao x; -1 se for gap/agua */
static float groundTopAt(float x) {
    float top = -1;
    for (unsigned i = 0; i < NPLAT; i++) {
        Platform *p = &platforms[i];
        if (p->kind == 0 && x >= p->x + 20 && x <= p->x + p->w - 20) {
            if (top < 0 || p->y < top) top = p->y;
        }
    }
    return top;
}

static void spawnHazard(int type) {
    for (int i = 0; i < 64; i++) {
        if (hazards[i].alive) continue;
        Hazard *hz = &hazards[i];
        hz->alive = 1;
        hz->type = type;
        hz->x = camX + SCREEN_W + 60 + (rnd() % 200);
        if (hz->x > LEVEL_W - 100) hz->x = LEVEL_W - 100;
        if (type == 0) {
            /* tronco: so nasce se tiver chao embaixo */
            float gy = groundTopAt(hz->x);
            if (gy < 0) { hz->alive = 0; return; }
            hz->w = 55; hz->h = 22;
            hz->y = gy - hz->h;
            hz->vx = -(3.2f + (rnd() % 18) / 10.0f); /* rola p/ esquerda */
        } else if (type == 1) {
            /* passaro: voa baixo, na altura da cabeca */
            hz->w = 26; hz->h = 14;
            hz->y = 415 + (rnd() % 35);  /* 415..449: em pe pega, agachado passa */
            hz->vx = -(4.0f + (rnd() % 30) / 10.0f);
        } else {
            /* morcego: so na caverna, altura de cabeca do piso (780) */
            hz->w = 24; hz->h = 12;
            hz->y = 736 + (rnd() % 10);  /* fundo 748..757: em pe pega, agachado passa */
            hz->vx = -(3.0f + (rnd() % 25) / 10.0f);
        }
        return;
    }
}

static void updateHazards(void) {
    /* spawna troncos/passaros so na superficie */
    if (camY < 150) {
        if (--logTimer <= 0) {
            logTimer = 260 + (rnd() % 220);
            spawnHazard(0);
        }
        if (--birdTimer <= 0) {
            birdTimer = 320 + (rnd() % 300);
            spawnHazard(1);
        }
    }
    /* morcegos: so quando o jogador esta na caverna */
    static int batTimer = 120;
    if (camY > 150 && --batTimer <= 0) {
        batTimer = 200 + (rnd() % 200);
        /* nasce dentro da caverna (x 4950..5750) */
        for (int i = 0; i < 64; i++) {
            if (hazards[i].alive) continue;
            Hazard *hz = &hazards[i];
            hz->alive = 1; hz->type = 2;
            hz->x = 5000 + (rnd() % 700);
            hz->w = 24; hz->h = 12;
            hz->y = 736 + (rnd() % 10);  /* fundo 748..757: em pe pega, agachado passa */
            hz->vx = -(3.0f + (rnd() % 25) / 10.0f);
            break;
        }
    }
    for (int i = 0; i < 64; i++) {
        Hazard *hz = &hazards[i];
        if (!hz->alive) continue;
        hz->x += hz->vx;
        if (hz->x < camX - 140) { hz->alive = 0; continue; }
        /* colisao com o jogador */
        if (overlap(player.x, player.y, PW, player.h, hz->x, hz->y, hz->w, hz->h)) {
            killPlayer();
        }
    }
}

static void resetPlayer(void) {
    player.x = 60; player.y = 480 - PH;
    player.vx = player.vy = 0;
    player.onGround = 0;
    player.onVine = 0;
    player.crouch = 0;
    player.onLadder = 0;
    player.riding = -1;
    player.h = PH;
    player.facing = 1;
    player.animT = 0;
    camX = 0;
    camY = 0;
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
    int down  = (GetAsyncKeyState(VK_DOWN)) ? 1 : 0;
    int up    = (GetAsyncKeyState(VK_UP) || GetAsyncKeyState('W')) ? 1 : 0;

    /* agachar: so no chao; pular levanta */
    if (!player.onVine && !player.onLadder) {
        if (jump && player.onGround) player.crouch = 0;
        else if (down && player.onGround && player.vy >= 0) player.crouch = 1;
        else if (!down) player.crouch = 0;
        player.h = player.crouch ? PH_CROUCH : PH;
    }

    if (player.onLadder) {
        /* escada: sobe/desce livre, sem gravidade */
        float vy = (down ? 3.0f : 0.0f) - (up ? 3.0f : 0.0f);
        player.y += vy;
        /* gruda no eixo da escada */
        player.x += (player.ladderX - PW / 2 - player.x) * 0.3f;
        if (jump) {
            /* pula para fora */
            player.onLadder = 0;
            player.vy = -9.0f;
            player.vx = (right - left) * MOVE_SPEED;
        } else if (player.y + player.h <= 480.0f && vy < 0) {
            /* chegou na superficie */
            player.y = 480.0f - player.h;
            player.onLadder = 0;
            player.onGround = 1;
            player.vy = 0;
        } else if (player.y >= 780.0f - player.h && vy > 0) {
            /* chegou no piso da caverna */
            player.y = 780.0f - player.h;
            player.onLadder = 0;
            player.onGround = 1;
            player.vy = 0;
        }
        player.animT += 0.08f;
    } else if (player.onVine) {
        /* pêndulo no cipó */
        float torque = (right - left) * 0.35f;
        player.vineAngVel += (GRAVITY / player.vineLen) * sinf(player.vineAng) * 0.9f;
        player.vineAngVel += torque;
        player.vineAngVel *= 0.995f; /* atrito */
        player.vineAng += player.vineAngVel;
        if (player.vineAng > 1.2f)  { player.vineAng = 1.2f;  player.vineAngVel *= -0.4f; }
        if (player.vineAng < -1.2f) { player.vineAng = -1.2f; player.vineAngVel *= -0.4f; }

        player.x = player.vineX + player.vineLen * sinf(player.vineAng) - PW / 2;
        player.y = player.vineY + player.vineLen * cosf(player.vineAng) - player.h / 2;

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
        if (player.y + player.h >= WORLD_H - 80 && player.vineY > 400) {
            player.onVine = 0;
            player.y = WORLD_H - 80 - player.h;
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
            player.riding = -1;
        }

        player.vy += GRAVITY;
        if (player.vy > 14.0f) player.vy = 14.0f;

        /* tentar agarrar escada (sobe/desce com setas) */
        if (up || down) {
            for (unsigned i = 0; i < NLADDERS; i++) {
                Ladder *l = &ladders[i];
                float pcx = player.x + PW / 2;
                if (fabsf(pcx - l->x) < 20 && player.y + player.h / 2 > l->yTop && player.y < l->yBottom) {
                    player.onLadder = 1;
                    player.ladderX = l->x;
                    player.vx = player.vy = 0;
                    /* limpa perigos perto da escada para nao morrer ao descer/sair */
                    for (int hi = 0; hi < 64; hi++) {
                        Hazard *hz = &hazards[hi];
                        if (hz->alive && hz->type != 2 && fabsf(hz->x - pcx) < 130)
                            hz->alive = 0;
                    }
                    break;
                }
            }
        }

        /* tentar agarrar cipó */
        if (jump && !player.onLadder) {
            for (int i = 0; i < NVINES; i++) {
                Vine *v = &vines[i];
                float pcx = player.x + PW / 2;
                if (fabsf(pcx - v->x) < 16 && player.y + player.h / 2 > v->yTop && player.y < v->yBottom) {
                    player.onVine = 1;
                    player.vineX = v->x;
                    player.vineY = v->yTop;
                    float dx = pcx - v->x;
                    float dy = (player.y + player.h / 2) - v->yTop;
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
            if (overlap(player.x, player.y, PW, player.h, p->x, p->y, p->w, p->h)) {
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
            if (overlap(player.x, player.y, PW, player.h, p->x, p->y, p->w, p->h)) {
                if (player.vy > 0) {
                    player.y = p->y - player.h;
                    player.vy = 0;
                    player.onGround = 1;
                } else if (player.vy < 0) {
                    player.y = p->y + p->h;
                    player.vy = 0;
                }
            }
        }
        /* jacare em agua funciona como plataforma quando o jogador esta em cima */
        if (player.riding >= 0) {
            Enemy *r = &enemies[player.riding];
            float feet = player.y + player.h;
            int over = (player.x + PW > r->x && player.x < r->x + r->w);
            if (player.vy >= 0 && over && feet <= r->y + 10 && feet >= r->y - 8) {
                player.y = r->y - player.h;
                player.vy = 0;
                player.onGround = 1;
            } else {
                player.riding = -1; /* saiu da borda ou pulou */
            }
        }
        /* caiu no "abismo" (fora das plataformas, abaixo do nível) */
        if (player.y > LEVEL_BOTTOM + 50) killPlayer();
        (void)wasGround;
    }

    player.animT += fabsf(player.vx) * 0.05f + (player.onGround ? 0 : 0.02f);

    /* câmera */
    float target = player.x + PW / 2 - SCREEN_W / 2;
    if (target < 0) target = 0;
    if (target > LEVEL_W - SCREEN_W) target = LEVEL_W - SCREEN_W;
    camX += (target - camX) * 0.15f;

    /* câmera vertical: so desce quando o jogador esta embaixo (caverna) */
    float targetY = 0;
    if (player.y + player.h > 520) {
        targetY = player.y + player.h / 2 - SCREEN_H * 0.6f;
        if (targetY < 0) targetY = 0;
        if (targetY > LEVEL_BOTTOM - SCREEN_H) targetY = LEVEL_BOTTOM - SCREEN_H;
    }
    camY += (targetY - camY) * 0.15f;
}

static void updateEnemies(void) {
    for (unsigned i = 0; i < NENEMY; i++) {
        Enemy *e = &enemies[i];
        if (!e->alive) continue;
        float oldX = e->x;
        e->x += e->dir * e->speed;
        if (e->x < e->xMin) { e->x = e->xMin; e->dir = 1; }
        if (e->x + e->w > e->xMax) { e->x = e->xMax - e->w; e->dir = -1; }
        /* jogador em cima do jacare e carregado junto */
        if (player.riding == (int)(e - enemies)) player.x += e->x - oldX;
        /* colisão com jogador: jacare pode ser montado (pousar em cima) */
        if (overlap(player.x, player.y, PW, player.h, e->x, e->y, e->w, e->h)) {
            if (e->type == 1 && player.vy > 0 &&
                player.y + player.h <= e->y + e->h - 4) {
                /* pousou em cima: vira plataforma */
                player.y = e->y - player.h;
                player.vy = 0;
                player.onGround = 1;
                player.riding = (int)(e - enemies);
            } else {
                killPlayer();
            }
        }
    }
    /* gemas */
    for (unsigned i = 0; i < NGEM; i++) {
        if (!gems[i].taken && overlap(player.x, player.y, PW, player.h,
                                   gems[i].x, gems[i].y, 16, 16)) {
            gems[i].taken = 1;
            score += 100;
        }
    }
    /* tesouro */
    if (overlap(player.x, player.y, PW, player.h, TREASURE_X - 30, TREASURE_Y - 30, 60, 60)) {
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
        updateHazards();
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
            for (int i = 0; i < 64; i++) hazards[i].alive = 0;
            logTimer = 200; birdTimer = 150;
            score = 0; lives = 3; won = 0;
            resetPlayer();
            gameState = 0;
            startTime = GetTickCount();
        }
    } else if (gameState == 3) {
        if (GetAsyncKeyState(VK_RETURN)) {
            for (unsigned i = 0; i < NGEM; i++) gems[i].taken = 0;
            for (unsigned i = 0; i < NENEMY; i++) enemies[i].alive = 1;
            for (int i = 0; i < 64; i++) hazards[i].alive = 0;
            logTimer = 200; birdTimer = 150;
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
    int cy = (int)camY;

    /* fundo da caverna: escuro */
    if (cy > 180) {
        for (int y = 0; y < SCREEN_H; y += 20) {
            int t = y * 100 / SCREEN_H;
            rect(hdc, 0, y, SCREEN_W, 20, RGB(15 + t / 8, 10 + t / 10, 18 + t / 8));
        }
        /* texturas de rocha */
        for (int i = 0; i < 40; i++) {
            unsigned h = (unsigned)(i * 2654435761u + (unsigned)cam * 97u + (unsigned)cy * 13u);
            int rx = (int)((h % 900) - (cam % 60));
            int ry = (int)((h >> 8) % 500) - cy + 40;
            if (rx < -20 || rx > SCREEN_W + 20 || ry < -20 || ry > SCREEN_H + 20) continue;
            rect(hdc, rx, ry, 14 + (h % 20), 10 + ((h >> 4) % 14), RGB(35, 30, 40));
        }
        return;
    }

    /* céu em faixas */
    for (int y = 0; y < SCREEN_H; y += 20) {
        int t = y * 100 / WORLD_H;
        int r = 100 + t / 3, g = 160 + t / 4, b = 220 - t / 5;
        if (r > 255) r = 255; if (g > 255) g = 255;
        rect(hdc, 0, y, SCREEN_W, 20, RGB(r, g, b));
    }
    /* árvores ao fundo (parallax) */
    for (int i = -1; i < 12; i++) {
        int tx = i * 220 - (cam / 2) % 220;
        int ty = 480 - ((i * 37) % 60) - cy;
        rect(hdc, tx, ty - 120, 14, 120, RGB(30, 90, 40));       /* tronco */
        rect(hdc, tx - 25, ty - 160, 64, 60, RGB(20, 110, 45));   /* copa */
        rect(hdc, tx - 10, ty - 180, 44, 40, RGB(25, 130, 50));
    }
    /* chão distante */
    rect(hdc, 0, 480 - cy, SCREEN_W, WORLD_H - 480 + cy, RGB(60, 140, 60));
}

/* faixa de terra entre a superficie e a caverna (estilo Pitfall: da pra ver o piso de cima) */
static void drawSoil(HDC hdc, int cam) {
    int cy = (int)camY;
    if (cy < 60) return;
    int x1 = (int)(4760 - cam), x2 = (int)(5820 - cam);
    int y1 = (int)(540 - cy), y2 = (int)(620 - cy);
    if (x2 < 0 || x1 > SCREEN_W || y2 < 0 || y1 > SCREEN_H) return;
    if (x1 < 0) x1 = 0; if (x2 > SCREEN_W) x2 = SCREEN_W;
    if (y1 < 0) y1 = 0; if (y2 > SCREEN_H) y2 = SCREEN_H;
    rect(hdc, x1, y1, x2 - x1, y2 - y1, RGB(72, 52, 36));
    rect(hdc, x1, y2 - 6, x2 - x1, 6, RGB(52, 38, 26));
}

static void drawPlatforms(HDC hdc, int cam) {
    int cy = (int)camY;
    for (unsigned i = 0; i < NPLAT; i++) {
        Platform *p = &platforms[i];
        int x = (int)(p->x - cam), y = (int)(p->y - cy);
        if (x + p->w < 0 || x > SCREEN_W || y + p->h < 0 || y > SCREEN_H) continue;
        if (p->kind == 0) {
            /* terra: grama + terra */
            rect(hdc, x, y, (int)p->w, 10, RGB(50, 160, 60));
            rect(hdc, x, y + 10, (int)p->w, (int)p->h - 10, RGB(110, 75, 45));
            rect(hdc, x, y + (int)p->h - 8, (int)p->w, 8, RGB(80, 55, 35));
        } else if (p->kind == 1) {
            /* madeira */
            rect(hdc, x, y, (int)p->w, (int)p->h, RGB(140, 95, 50));
            rect(hdc, x, y, (int)p->w, 5, RGB(170, 120, 65));
        } else if (p->kind == 3) {
            /* rocha da caverna */
            rect(hdc, x, y, (int)p->w, (int)p->h, RGB(45, 40, 50));
            rect(hdc, x, y, (int)p->w, 6, RGB(65, 58, 70));
        } else {
            /* pedra */
            rect(hdc, x, y, (int)p->w, (int)p->h, RGB(110, 110, 115));
            rect(hdc, x, y, (int)p->w, 5, RGB(140, 140, 145));
        }
    }
}

static void drawLadders(HDC hdc, int cam) {
    int cy = (int)camY;
    for (unsigned i = 0; i < NLADDERS; i++) {
        Ladder *l = &ladders[i];
        int x = (int)(l->x - cam);
        if (x < -20 || x > SCREEN_W + 20) continue;
        int y1 = (int)(l->yTop - cy), y2 = (int)(l->yBottom - cy);
        /* entrada escura no chao: parece um buraco com a escada descendo */
        rect(hdc, x - 15, (int)(470 - cy), 30, 78, RGB(12, 9, 7));
        rect(hdc, x - 15, (int)(470 - cy), 30, 10, RGB(20, 15, 11));
        /* trilhos mais grossos e claros */
        rect(hdc, x - 7, y1, 5, y2 - y1, RGB(165, 115, 60));
        rect(hdc, x + 2, y1, 5, y2 - y1, RGB(165, 115, 60));
        /* degraus */
        for (int y = y1; y < y2; y += 16)
            rect(hdc, x - 7, y, 14, 5, RGB(195, 145, 75));
    }
}

static void drawWater(HDC hdc, int cam) {
    if (camY > 150) return; /* agua so na superficie */
    int cy = (int)camY;
    /* água nos gaps (regiões baixas entre plataformas) */
    int waterY = 510 - cy;
    rect(hdc, 0, waterY, SCREEN_W, WORLD_H - 510 + cy, RGB(30, 90, 180));
    /* ondulação simples */
    for (int x = 0; x < SCREEN_W; x += 24) {
        int wx = x - (cam % 24);
        rect(hdc, wx, waterY + ((x / 24) % 2) * 4, 16, 4, RGB(60, 140, 220));
    }
}

static void drawVines(HDC hdc, int cam) {
    int cy = (int)camY;
    for (unsigned i = 0; i < NVINES; i++) {
        Vine *v = &vines[i];
        int x = (int)(v->x - cam);
        if (x < -10 || x > SCREEN_W + 10) continue;
        rect(hdc, x - 3, (int)(v->yTop - cy), 6, (int)(v->yBottom - v->yTop), RGB(60, 130, 50));
        rect(hdc, x - 1, (int)(v->yTop - cy), 2, (int)(v->yBottom - v->yTop), RGB(90, 170, 70));
        /* folhas */
        rect(hdc, x - 8, (int)(v->yTop - cy) + 20, 8, 6, RGB(40, 120, 50));
        rect(hdc, x + 2, (int)(v->yTop - cy) + 60, 8, 6, RGB(40, 120, 50));
    }
}

static void drawGems(HDC hdc, int cam) {
    for (unsigned i = 0; i < NGEM; i++) {
        if (gems[i].taken) continue;
        int x = (int)(gems[i].x - cam), y = (int)(gems[i].y - camY);
        if (x < -20 || x > SCREEN_W + 20 || y < -20 || y > SCREEN_H + 20) continue;
        int bob = (int)(sin((float)GetTickCount() * 0.005f + i) * 3);
        /* losango */
        rect(hdc, x + 4, y + bob, 8, 8, RGB(0, 220, 220));
        rect(hdc, x + 6, y + bob + 2, 4, 4, RGB(180, 255, 255));
    }
}

static void drawTreasure(HDC hdc, int cam) {
    int x = (int)(TREASURE_X - cam), y = (int)(TREASURE_Y - camY);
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
    int x = (int)(e->x - cam), y = (int)(e->y - camY);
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
    int x = (int)(player.x - cam), y = (int)(player.y - camY);
    float h = player.h;
    int bottom = y + (int)h;
    int legSwing = (int)(sin(player.animT * 6.0f) * 4);
    int legH = (int)(h * 0.32f);
    int bodyH = (int)(h * 0.40f);
    int headH = h - legH - bodyH;
    int bodyTop = bottom - legH - bodyH;
    int headTop = bottom - legH - bodyH - headH;

    if (!player.crouch) {
        /* pernas */
        rect(hdc, x + 4, bottom - legH + (player.onGround ? legSwing : 0), 5, legH - (player.onGround ? legSwing : 0), RGB(60, 60, 160));
        rect(hdc, x + 11, bottom - legH - (player.onGround ? legSwing : 0), 5, legH + (player.onGround ? legSwing : 0), RGB(60, 60, 160));
    } else {
        /* agachado: pernas dobradas */
        rect(hdc, x + 3, bottom - legH + 6, 7, legH - 6, RGB(60, 60, 160));
        rect(hdc, x + 10, bottom - legH + 6, 7, legH - 6, RGB(60, 60, 160));
    }
    /* corpo */
    rect(hdc, x + 2, bodyTop, PW - 4, bodyH, RGB(200, 60, 50));
    /* bracos */
    rect(hdc, x - 2, bodyTop + 2, 4, bodyH - 4, RGB(200, 140, 100));
    rect(hdc, x + PW - 2, bodyTop + 2, 4, bodyH - 4, RGB(200, 140, 100));
    /* cabeca */
    rect(hdc, x + 3, headTop, PW - 6, headH, RGB(220, 170, 130));
    /* olho */
    rect(hdc, x + (player.facing > 0 ? PW - 9 : 4), headTop + 4, 4, 4, RGB(20, 20, 20));
    /* chapeu de safari */
    rect(hdc, x + 1, headTop - 4, PW - 2, 5, RGB(170, 130, 70));
    rect(hdc, x + 3, headTop - 8, PW - 6, 5, RGB(190, 150, 85));
}

static void drawHazards(HDC hdc, int cam) {
    for (int i = 0; i < 64; i++) {
        Hazard *hz = &hazards[i];
        if (!hz->alive) continue;
        int x = (int)(hz->x - cam), y = (int)(hz->y - camY);
        /* so desenha o que pertence a camada visivel (superficie x caverna) */
        if (hz->type == 2) { if (camY < 100) continue; }
        else if (camY > 150) continue;
        if (x < -80 || x > SCREEN_W + 80 || y < -40 || y > SCREEN_H + 40) continue;
        if (hz->type == 0) {
            /* tronco rolando: corpo + pontas + */
            rect(hdc, x, y + 4, (int)hz->w, hz->h - 8, RGB(120, 75, 35));
            rect(hdc, x, y, (int)hz->w, 6, RGB(150, 100, 55));
            rect(hdc, x, y + hz->h - 6, (int)hz->w, 6, RGB(150, 100, 55));
            /* anéis */
            rect(hdc, x + 10, y + 2, 4, hz->h - 4, RGB(90, 55, 25));
            rect(hdc, x + 30, y + 2, 4, hz->h - 4, RGB(90, 55, 25));
        } else if (hz->type == 1) {
            /* passaro: corpo + asas batendo + bico */
            int flap = (int)(sin((float)GetTickCount() * 0.02f + hz->x) * 6);
            rect(hdc, x + 6, y + 4, hz->w - 12, hz->h - 8, RGB(60, 90, 160));       /* corpo */
            rect(hdc, x + hz->w - 8, y + 2, 10, 8, RGB(240, 180, 60));            /* bico/face */
            rect(hdc, x + 2, y - 2 - flap, 12, 6, RGB(80, 120, 190));             /* asa cima */
            rect(hdc, x + 2, y + hz->h - 4 + flap, 12, 6, RGB(80, 120, 190));     /* asa baixo */
            rect(hdc, x + 2, y + 2, 6, 4, RGB(30, 30, 40));                        /* olho */
        } else if (hz->type == 2) {
            /* morcego: roxo escuro, asas grandes */
            int flap = (int)(sin((float)GetTickCount() * 0.025f + hz->x) * 7);
            rect(hdc, x + 4, y + 4, hz->w - 8, hz->h - 8, RGB(70, 40, 110));       /* corpo */
            rect(hdc, x, y - 4 - flap, 16, 8, RGB(50, 30, 90));                    /* asa esq */
            rect(hdc, x + hz->w - 16, y - 4 - flap, 16, 8, RGB(50, 30, 90));       /* asa dir */
            rect(hdc, x + 8, y + 2, 6, 6, RGB(230, 200, 255));                     /* cara */
            rect(hdc, x + 2, y + 2, 4, 3, RGB(255, 80, 200));                      /* olho */
        }
    }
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

    /* controles */
    SetTextColor(hdc, RGB(255, 255, 255));
    TextOutA(hdc, 10, SCREEN_H - 20, "A/D anda | ESPACO pula | SETA BAIXO abaixa", 44);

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
            drawSoil(mem, cam);
            drawPlatforms(mem, cam);
            drawLadders(mem, cam);
            drawVines(mem, cam);
            drawGems(mem, cam);
            drawTreasure(mem, cam);
            for (unsigned i = 0; i < NENEMY; i++) drawEnemy(mem, &enemies[i], cam);
            drawHazards(mem, cam);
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
