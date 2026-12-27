#pragma once
#include "sprite_scene.hpp"
#include <string.h>

// Alpha-only material selections prepared with native sprite packets.
// 0 = highlight, 1 = shadow, 2 = both operators (normal material).
struct X2OperatorMasks {
 alignas(16) uint8_t mask[3][320*224];
 uint8_t tiles[3][40*28];
 bool used[3];
 bool any(unsigned which)const{return used[which];}
 // Limpa so os pedacos usados no quadro anterior
 void clear(){
  for(unsigned w=0;w<3;w++)if(used[w]){
   for(unsigned c=0;c<40*28;c++)if(tiles[w][c]){
    uint8_t*at=mask[w]+(c/40)*8*320+(c%40)*8;
    for(unsigned y=0;y<8;y++)memset(at+y*320,0,8);
   }
   memset(tiles[w],0,sizeof tiles[w]);used[w]=false;
  }
 }
};
