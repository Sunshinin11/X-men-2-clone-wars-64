# X-Men 2: Clone Wars para Nintendo 64

> 🚧 **WIP (Work in Progress):** projeto em desenvolvimento.

![Versão](https://img.shields.io/badge/vers%C3%A3o-1.0.1-c8102e) ![Plataforma](https://img.shields.io/badge/plataforma-Nintendo%2064-2b2b2b) ![SDK](https://img.shields.io/badge/SDK-libdragon-e03c31) ![Expansion Pak](https://img.shields.io/badge/Expansion%20Pak-necess%C3%A1rio-b8860b) ![Jogadores](https://img.shields.io/badge/jogadores-1%20a%204-1f6feb) ![FPS](https://img.shields.io/badge/fps-60-2e7d32) ![ROM](https://img.shields.io/badge/ROM-n%C3%A3o%20inclusa-52525b)

[![Listed on PlayPorted](https://playported.com/badge.svg)](https://playported.com/ports/4599-x-men-2-clone-wars/)

🇧🇷 Português | [🇺🇸 English](#english)

Port nativo do clássico do Mega Drive para o Nintendo 64. O código do jogo foi traduzido de 68000 para C/C++, os gráficos são desenhados pelo RDP e o som sai pelo RSP. Agora com até 4 jogadores.

![Seleção com 4 jogadores](docs/media/selecao.png)

| | |
|---|---|
| ![Sibéria com 4 jogadores](docs/media/siberia.png) | ![Avalon](docs/media/lua.png) |
| ![Ruínas](docs/media/templo.png) | ![Selva](docs/media/selva.png) |

## Novidades da v1.0.1

- **Gerador de ROM para Windows:** com um clique, sem instalar nada. O jogo é o mesmo da v1.0.0.

## Novidades da v1.0.0

- **4 jogadores:** cada um com vida e retrato próprios. O jogo original só tinha 2.
- **Mais fluido:** 60 quadros por segundo com 1 ou 2 jogadores e 30 com 3 ou 4, sem perda nos testes com 1, 2 e 4 jogadores nas 23 fases.
- **Ações nos botões C:** dá para andar, pular e segurar a skill ao mesmo tempo.
- **Abertura com o logo da libdragon** (Start pula).

Números medidos no emulador ares, com o tempo do RDP simulado.

![Chefe](docs/media/chefe.png)

## Controles

| Botão | Ação |
|---|---|
| Direcional | Andar |
| C esquerda ou B | Bater |
| C baixo ou A | Pular |
| C direita | Skill |
| Start | Entrar no jogo e pausar |

Para 3 ou 4 jogadores, ligue os controles antes de abrir o jogo. Na primeira fase, cada um entra com Start.

## Gerar a ROM no Windows, com um clique

1. Baixe `X-Men-2-64-ROM-Builder-Windows.zip` na [página de releases](https://github.com/Sunshinin11/X-men-2-clone-wars-64/releases) e extraia tudo em uma pasta.
2. Coloque nela o arquivo do seu cartucho de Mega Drive (USA/Europe, 2 MiB, `.bin` ou `.md`).
3. Clique em **BUILD ROM.bat**. Em um ou dois minutos aparece `X-Men 2 64.z64` na mesma pasta.

Windows 10 ou 11 de 64 bits. Não precisa instalar nada. O pacote não contém a ROM nem arquivos do jogo.

O gerador fica em `tools/windows`.

## Como compilar

Você precisa da sua própria cópia do cartucho (USA/Europe, 2 MiB, SHA-1 `61409e6cf6065ab67d8952b891d8edcf47777193`) e da [libdragon](https://github.com/DragonMinded/libdragon) em Linux ou WSL2.

```bash
git clone --recursive https://github.com/Sunshinin11/x-men-2-clone-wars-64.git
cd x-men-2-clone-wars-64
cp /caminho/da/sua/rom.bin game/xmen2.bin
./build_n64.sh
```

A ROM sai em `xmen2_heavy_60_opt.z64`. Rode no ares ou em um N64 com Expansion Pak e flashcart.

## Créditos

Port de N64: [Sunshinin11](https://github.com/Sunshinin11). Base: [crabsmack/xmen2-pc](https://github.com/crabsmack/xmen2-pc). As licenças estão em [LICENSE](LICENSE) e [NOTICE.md](NOTICE.md); uma das dependências não permite uso comercial. A ROM e os arquivos do jogo não são distribuídos aqui. X-Men pertence aos seus donos.

---

<a id="english"></a>

# X-Men 2: Clone Wars for Nintendo 64

> 🚧 **WIP (Work in Progress):** this project is still in development.

![Version](https://img.shields.io/badge/version-1.0.1-c8102e) ![Platform](https://img.shields.io/badge/platform-Nintendo%2064-2b2b2b) ![SDK](https://img.shields.io/badge/SDK-libdragon-e03c31) ![Expansion Pak](https://img.shields.io/badge/Expansion%20Pak-required-b8860b) ![Players](https://img.shields.io/badge/players-1%20to%204-1f6feb) ![FPS](https://img.shields.io/badge/fps-60-2e7d32) ![ROM](https://img.shields.io/badge/ROM-not%20included-52525b)

Native Nintendo 64 port of the Genesis / Mega Drive classic. The game code was translated from 68000 to C/C++, the RDP draws the graphics and the RSP plays the sound. Now with up to 4 players.

## What's new in v1.0.1

- **ROM builder for Windows:** one click, nothing to install. The game is the same as in v1.0.0.

## What's new in v1.0.0

- **4 players:** each with their own health bar and portrait. The original only had 2.
- **Smoother:** 60 frames per second with 1 or 2 players and 30 with 3 or 4, with no drops in the 1, 2 and 4 player tests across the 23 stages.
- **Actions on the C buttons:** walk, jump and hold the skill at the same time.
- **libdragon logo** at power-on (Start skips it).

Figures measured in the ares emulator with simulated RDP timing.

## Controls

| Button | Action |
|---|---|
| D-pad | Move |
| C-left or B | Attack |
| C-down or A | Jump |
| C-right | Skill |
| Start | Join and pause |

For 3 or 4 players, plug the controllers in before starting the game. In the first stage, each player joins with Start.

## Build the ROM on Windows with one click

1. Download `X-Men-2-64-ROM-Builder-Windows.zip` from the [releases page](https://github.com/Sunshinin11/X-men-2-clone-wars-64/releases) and extract everything to a folder.
2. Put your own Genesis / Mega Drive cartridge file in it (USA/Europe, 2 MiB, `.bin` or `.md`).
3. Run **BUILD ROM.bat**. In a minute or two `X-Men 2 64.z64` shows up in the same folder.

64-bit Windows 10 or 11. Nothing to install. The package contains neither the ROM nor any game files.

The builder lives in `tools/windows`.

## Building

You need your own cartridge dump (USA/Europe, 2 MiB, SHA-1 `61409e6cf6065ab67d8952b891d8edcf47777193`) and [libdragon](https://github.com/DragonMinded/libdragon) on Linux or WSL2.

```bash
git clone --recursive https://github.com/Sunshinin11/x-men-2-clone-wars-64.git
cd x-men-2-clone-wars-64
cp /path/to/your/rom.bin game/xmen2.bin
./build_n64.sh
```

The ROM is written to `xmen2_heavy_60_opt.z64`. Run it in ares or on an N64 with an Expansion Pak and a flashcart.

## Credits

N64 port: [Sunshinin11](https://github.com/Sunshinin11). Based on [crabsmack/xmen2-pc](https://github.com/crabsmack/xmen2-pc). Licenses are in [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md); one dependency does not allow commercial use. The ROM and game files are not distributed here. X-Men belongs to its owners.
