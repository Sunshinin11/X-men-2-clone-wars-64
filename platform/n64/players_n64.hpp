#pragma once
// Jogadores 3 e 4 no lado do console (a logica e a de game/runtime/players34.cpp; base: platform/native/players.cpp de
// crabsmack/xmen2-pc). Eles rodam como o jogador 2, entao os sprites deles usam os numeros de tile do jogador 2: a area do
// personagem e a do painel ($FA00-$FCFF). O que o codigo deles escreve ali vai para um banco de tiles proprio, e os sprites
// deles sao desenhados a partir desse banco. So existe com 3 ou 4 jogadores (g_opt.players).
#include <stdint.h>
#include "scene.hpp"
#include "sprite_scene.hpp"

struct X2PlayerBank{
 // paginas 0-3: personagem (ate 128 tiles); pagina 4: painel e barras (24 tiles)
 alignas(16) uint8_t tiles[5*1024];
 uint32_t dirty;      // paginas mudadas desde a ultima copia para o RDP
};
extern X2PlayerBank x2_bank[2];
extern bool x2_more_players;                       // 3 ou 4 jogadores
extern int x2_panel_char[2];                       // personagem no painel dos jogadores 1 e 2 (-1: o painel do jogo)
void x2_portrait(int character,uint8_t*tiles);     // retrato do personagem em 4x4 tiles
void x2_players_sprites(const GVDP*v,X2SpriteDesc*list,unsigned&count,unsigned limit);   // todos os sprites, da frente para tras
