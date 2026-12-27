#pragma once
#include "operator_masks.hpp"
#include "players_n64.hpp"

// Native CI4 sprite packets. Visibility is resolved into texture alpha once;
// the RDP performs color lookup, rasterization and composition.
struct X2NativeSprites {
 static constexpr unsigned MAX_CELLS=2048;
 alignas(16) uint8_t pixels[65536];
 X2Tile cells[MAX_CELLS];unsigned count=0;
 // direct[i]: 1: the cell samples the game's own pattern in VRAM (flips in the
 // rectangle); 2, 3: a pattern in player 3's or 4's own bank; 0: a resolved packet in pixels[].
 uint8_t direct[MAX_CELLS];unsigned packed=0;
 X2OperatorMasks operators;
 uint8_t row_ids[224][20],row_counts[224];
 static const uint8_t*patterns(const GVDP*v,const X2SpriteDesc&s){return s.bank?x2_bank[s.bank-1].tiles:v->vram;}
 static constexpr unsigned MAX_SPRITES=320;
 void build(GVDP*v){
  static X2SpriteDesc raw[MAX_SPRITES];static uint8_t limits[80][32];
  uint8_t(*allowed)[32]=nullptr;   // nulo: nenhum sprite cortado pelo limite por linha
  unsigned n=0;
  if(x2_more_players)x2_players_sprites(v,raw,n,MAX_SPRITES);   // sem os limites por linha do Mega Drive
  else{
   unsigned xword[80],link=0;
   const unsigned sat=(v->reg[5]&127)<<9;
   for(unsigned step=0;step<80;step++){
    unsigned c=link*8;uint16_t attr=x2_word(v,sat+c+4);
    raw[n]={int16_t((x2_word(v,sat+c+6)&1023)-128),int16_t((((v->sat[c]<<8)|v->sat[c+1])&511)-128),
     uint8_t(((v->sat[c+2]>>2)&3)+1),uint8_t((v->sat[c+2]&3)+1),uint8_t((attr>>13)&3),uint8_t(attr>>15),uint8_t((attr>>11)&1),uint8_t((attr>>12)&1),uint16_t(attr&2047),0};
    xword[n++]=x2_word(v,sat+c+6)&1023;
    link=v->sat[c+3]&127;if(!link||link>=80)break;
   }
   if(over_limits(v,raw,xword,n)){memset(limits,0,sizeof limits);line_limits(v,raw,xword,n,limits);allowed=limits;}
   else v->spr_mask_carry=0;
  }
  const bool effects=(v->reg[12]&8)!=0;
  operators.clear();
  build_direct(v,raw,n,allowed,effects);
  if(effects)build_operators(v,raw,n,allowed);
 }
 // Sombra e brilho: as cores 14 e 15 da paleta 3 de um sprite nao tem cor, so escurecem ou clareiam o que esta embaixo
 // (na paleta de sprites elas sao transparentes). A mascara recebe esses pontos, menos os cobertos por um sprite da frente.
 void build_operators(GVDP*v,const X2SpriteDesc*raw,unsigned n,uint8_t(*allowed)[32]){
  bool both=false;
  for(unsigned i=0;i<n;i++){
   const auto&s=raw[i];if(s.pal!=3)continue;
   const int w=s.hsz*8,h=s.vsz*8;
   if(s.x+w<=0||s.x>=320||s.y+h<=0||s.y>=224)continue;
   static uint16_t front[MAX_SPRITES];int nf=-1;
   const uint8_t*from=patterns(v,s);
   x2_sprite_emit_tiles(s,[&](const X2Tile&t){
    const uint32_t*rows=(const uint32_t*)(from+(t.attr&2047)*32);
    uint32_t some=0;for(int k=0;k<8;k++)some|=rows[k]&(rows[k]<<1)&(rows[k]<<2);
    if(!(some&0x88888888u))return;
    if(nf<0){
     nf=0;
     for(unsigned j=0;j<i;j++){const auto&o=raw[j];if(o.x<s.x+w&&o.x+o.hsz*8>s.x&&o.y<s.y+h&&o.y+o.vsz*8>s.y)front[nf++]=j;}
    }
    for(unsigned dy=0;dy<t.h;dy++)for(unsigned dx=0;dx<t.w;dx++){
     const int x=t.x+dx,y=t.y+dy;
     const unsigned nib=pixel_at(v,s,allowed?allowed[i]:nullptr,x,y);if(nib<14)continue;
     bool owned=false;
     for(int k=0;k<nf&&!owned;k++)owned=colour_at(v,raw[front[k]],allowed?allowed[front[k]]:nullptr,x,y,true)!=0;
     if(owned)continue;
     operators.mask[nib-14][y*320+x]=255;operators.tiles[nib-14][(y/8)*40+x/8]=1;
     operators.used[nib-14]=true;if(operators.used[0]&&operators.used[1])both=true;
    }
   });
  }
  if(both)for(unsigned c=0;c<40*28;c++)if(operators.tiles[0][c]&&operators.tiles[1][c]){
   const unsigned at=(c/40)*8*320+(c%40)*8;
   for(unsigned y=0;y<8;y++)for(unsigned x=0;x<8;x++){
    const unsigned q=at+y*320+x;
    if(operators.mask[0][q]&&operators.mask[1][q]){
     operators.mask[0][q]=operators.mask[1][q]=0;operators.mask[2][q]=255;operators.tiles[2][c]=1;operators.used[2]=true;
    }
   }
  }
 }

 // Alguma linha passa do limite do Mega Drive (20 sprites ou 320 pontos), ou ha um sprite de mascara (x = 0)? Quase
 // nunca: ai nao e preciso olhar linha por linha de cada sprite.
 static bool over_limits(const GVDP*v,const X2SpriteDesc*raw,const unsigned*xword,unsigned n){
  if(v->spr_mask_carry)return true;
  static int16_t width[225];static int8_t amount[225];
  memset(width,0,sizeof width);memset(amount,0,sizeof amount);
  for(unsigned i=0;i<n;i++){
   if(!(xword[i]&511))return true;
   int first=raw[i].y,last=first+raw[i].vsz*8;if(first<0)first=0;if(last>224)last=224;if(first>=last)continue;
   const int w=raw[i].hsz*8;width[first]+=w;width[last]-=w;amount[first]++;amount[last]--;
  }
  int w=0,c=0;
  for(int y=0;y<224;y++){w+=width[y];c+=amount[y];if(w>=320||c>20)return true;}
  return false;
 }
 void line_limits(GVDP*v,const X2SpriteDesc*raw,const unsigned*xword,unsigned n,uint8_t(*allowed)[32]){
  bool carry=v->spr_mask_carry!=0;
  memset(row_counts,0,sizeof row_counts);
  for(unsigned i=0;i<n;i++){
   int first=raw[i].y<0?0:raw[i].y,last=raw[i].y+raw[i].vsz*8;if(last>224)last=224;
   for(int y=first;y<last;y++)if(row_counts[y]<20)row_ids[y][row_counts[y]++]=i;
  }
  for(int y=0;y<224;y++){
   unsigned pixels_used=0;bool seen=carry,masked=false;carry=false;
   for(unsigned entry=0;entry<row_counts[y];entry++){
    unsigned i=row_ids[y][entry];auto&s=raw[i];int row=y-s.y;
    if(xword[i]&511)seen=true;else if(seen)masked=true;
    unsigned width=s.hsz*8;
    unsigned available=pixels_used<320?320-pixels_used:0;
    unsigned visible=width<available?width:(available&~7u);
    pixels_used+=width;
    if(!masked&&s.x+int(width)>0&&s.x<320)allowed[i][row]=visible;
    if(pixels_used>=320){carry=true;break;}
   }
  }
  v->spr_mask_carry=carry;
 }
 // Pattern nibble of sprite s at screen (x,y), honouring its line budget.
 static unsigned pixel_at(const GVDP*v,const X2SpriteDesc&s,const uint8_t*allow,int x,int y){
  int lx=x-s.x,ly=y-s.y;
  if(lx<0||ly<0||lx>=s.hsz*8||ly>=s.vsz*8||(allow&&unsigned(lx)>=allow[ly]))return 0;
  int cx=lx>>3,cy=ly>>3;if(s.hf)cx=s.hsz-1-cx;if(s.vf)cy=s.vsz-1-cy;
  unsigned px=lx&7,py=ly&7;if(s.hf)px=7-px;if(s.vf)py=7-py;
  unsigned a=((s.tile+cx*s.vsz+cy)&2047)*32+py*4+px/2;
  return (patterns(v,s)[a]>>((px&1)?0:4))&15;
 }
 // O mesmo, sem os pontos de sombra e brilho
 static unsigned colour_at(const GVDP*v,const X2SpriteDesc&s,const uint8_t*allow,int x,int y,bool effects){
  const unsigned nib=pixel_at(v,s,allow,x,y);
  return effects&&s.pal==3&&nib>=14?0:nib;
 }
 // The RDP's back-to-front order already gives the
 // first SAT sprite the pixel. Two cases still need per-pixel work: a sprite cut
 // by the line budget or masking, and a high-priority sprite that lies behind an
 // earlier low-priority one (the earlier one must still own those pixels).
 // Everything else draws straight from the game's patterns.
 void build_direct(GVDP*v,const X2SpriteDesc*raw,unsigned n,uint8_t(*allowed)[32],bool effects){
  count=0;packed=0;
  for(unsigned i=0;i<n;i++){
   const auto&s=raw[i];int w=s.hsz*8,h=s.vsz*8;
   if(s.x+w<=0||s.x>=320||s.y+h<=0||s.y>=224)continue;
   bool cut=false;
   int r0=s.y<0?-s.y:0,r1=s.y+h>224?224-s.y:h;
   if(allowed)for(int r=r0;r<r1;r++)if(allowed[i][r]<w){cut=true;break;}
   static uint16_t under[MAX_SPRITES];unsigned nu=0;
   if(s.pri)for(unsigned j=0;j<i;j++){
    const auto&o=raw[j];
    if(o.pri||o.x>=s.x+w||o.x+o.hsz*8<=s.x||o.y>=s.y+h||o.y+o.vsz*8<=s.y)continue;
    under[nu++]=j;
   }
   if(!cut&&!nu){
    x2_sprite_emit_tiles(s,[&](const X2Tile&t){assert(count<MAX_CELLS);cells[count]=t;direct[count]=1+s.bank;count++;});
    continue;
   }
   x2_sprite_emit_tiles(s,[&](const X2Tile&t){
    assert(count<MAX_CELLS&&packed<2048);uint8_t*dst=pixels+packed*32;memset(dst,0,32);bool any=false;
    for(unsigned dy=0;dy<t.h;dy++)for(unsigned dx=0;dx<t.w;dx++){
     int x=t.x+dx,y=t.y+dy;
     unsigned nib=colour_at(v,s,allowed?allowed[i]:nullptr,x,y,effects);if(!nib)continue;
     bool owned=false;
     for(unsigned k=0;k<nu&&!owned;k++)owned=colour_at(v,raw[under[k]],allowed?allowed[under[k]]:nullptr,x,y,effects)!=0;
     if(owned)continue;
     dst[dy*4+dx/2]|=nib<<((dx&1)?0:4);any=true;
    }
    if(any){cells[count]={t.x,t.y,t.w,t.h,0,0,uint16_t((t.attr&0xe000)|packed)};direct[count]=0;count++;packed++;}
   });
  }
 }
};
