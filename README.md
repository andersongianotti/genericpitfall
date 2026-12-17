# Generic Pitfall

Um jogo de plataforma lateral inspirado no clássico **Pitfall** (Atari, 1982), feito em **C puro** usando apenas a API do Windows (Win32) — sem nenhuma biblioteca externa.

Você é um explorador na selva: corra, pule, balance nos cipós, desvie de jacarés e escorpiões, colete gemas e encontre o tesouro no final da fase.

## Como jogar

| Tecla | Ação |
|---|---|
| `←` / `→` ou `A` / `D` | Mover |
| `Espaço`, `↑` ou `W` | Pular — perto de um cipó, agarra e balança |
| `↓` (seta para baixo) | Agachar — desvie de passarinhos e morcegos |
| `Esc` | Sair |
| `Enter` | Reiniciar (telas de fim de jogo / vitória) |

### Perigos

- **Troncos rolando** atravessam o chão — pule por cima deles
- **Passarinhos** voam baixo em sua direção — **agache** (`↓`) para passar embaixo
- **Morcegos** na caverna voam na sua direção — **agache** para passar embaixo
- Troncos, pássaros, morcegos, escorpiões e jacarés (se você encostar neles) custam uma vida

### Jacarés e lagos

- Os **jacarés só vivem na água** dos lagos
- Pouse **em cima** de um jacaré caindo de cima para montá-lo — ele vira uma plataforma que se move
- Use os jacarés como **ponte** para atravessar os lagos (o lago grande tem uma ilha no meio)
- Ande até a borda do jacaré e **pule** para a margem ou para a ilha — se andar para fora, você cai na água

### A caverna

- No meio do nível existem **escadas** descendo para uma caverna subterrânea
- Suba e desça pela escada normalmente (use `↑`/`↓` ou `W`/`S`)
- Dentro da caverna: **escorpiões** para pular e **morcegos** para agachar
- De baixo da terra você consegue **ver o piso da superfície** acima, como no Pitfall original
- O fundo da tela apaga ao entrar — use a escada para voltar à superfície

### Dicas

- Os **cipós** ficam sobre abismos e gaps fundos: pule na direção deles para agarrar e use `←`/`→` para balançar, `Espaço` para soltar com impulso.
- **Jacarés** só nadam nos lagos — monte neles para atravessar a água; **escorpiões** andam nas plataformas — encostar custa uma vida.
- Cada gema vale **100 pontos**, o tesouro no final vale **1000**.
- Você tem **3 vidas**.

## Como compilar

Precisa apenas de um compilador C para Windows (MinGW gcc, WinLibs, MSYS2 etc.).

### Opção 1 — linha de comando (MinGW)

```bash
gcc -O2 -o genericpitfall.exe pitfall.c -lgdi32 -luser32 -mwindows -lm
```

### Opção 2 — Baixar o executável pronto

O GitHub Actions compila o jogo a cada push e publica o `.exe` em **Releases**. Baixe `genericpitfall.exe` e execute — não precisa instalar nada.

### Opção 3 — Qualquer IDE

Crie um projeto C, adicione `pitfall.c` e compile como aplicação Windows (subsystem Windows). Bibliotecas necessárias: `gdi32` e `user32`.

## Estrutura do código

Tudo em um único arquivo: `pitfall.c`

- **Nível**: plataformas, cipós, inimigos e gemas definidos em arrays no topo do arquivo — fácil de editar e expandir
- **Física**: gravidade, pulo, colisão AABB e pêndulo dos cipós
- **Render**: desenho direto com GDI (retângulos), sem assets externos

## Requisitos

- Windows (qualquer versão moderna)
- Nenhuma dependência em runtime — o `.exe` é standalone
