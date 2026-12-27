#include <string.h>
#include <libdragon.h>
#include "video_native.h"
#include "players_n64.hpp"
#include "xmen2_options.h"

extern "C" uint8_t xm_region[0x10000],g_rom[0x200000];
extern "C" uint8_t xm_ram_peek8(uint32_t);
X2PlayerBank x2_bank[2];
bool x2_more_players;
int x2_panel_char[2]={-1,-1};
static int s_running;                              // o jogador 3 ou 4 cujo codigo esta rodando (0: nenhum)
static int s_char[4]={-1,-1,-1,-1};
static int s_panel_made[2];

static const uint32_t HUD_LO=0xFA00,HUD_HI=0xFD00,CHR_MAX=0x80*32,HUD_PAGE=4*1024;
static inline uint32_t ram16(uint32_t a){return xm_ram_peek8(a)<<8|xm_ram_peek8(a+1);}
static inline uint32_t reg16(uint32_t a){return xm_region[a]<<8|xm_region[a+1];}
static inline uint32_t chr_lo(){return ram16(0xC64C)*32;}      // g_P2VramTile
static inline uint32_t chr_size(){uint32_t n=ram16(0xC64A)*32;return n<CHR_MAX?n:CHR_MAX;}   // g_PlayerTiles

extern "C" void plat_p34_enter(int k){s_running=k;}
extern "C" int x2_player_running(){return s_running;}

// posicao no banco do endereco a da VRAM, ou -1 se nao for uma das areas dele
static int32_t place(uint32_t a){
 const uint32_t lo=chr_lo();
 if(a-lo<chr_size())return a-lo;
 if(a>=HUD_LO&&a<HUD_HI)return HUD_PAGE+a-HUD_LO;
 return -1;
}
static uint8_t source8(uint32_t a){
 a&=0xffffff;
 if(a<0x200000)return g_rom[a];
 if(a>=0xff0000)return xm_ram_peek8(a);
 return a>=0xfe0000?xm_region[a&0xffff]:0xff;
}
extern "C" int plat_p34_dma(unsigned long src,unsigned short dest,unsigned short len){
 if(!s_running||!len)return 0;
 const int32_t first=place(dest),last=place(uint32_t(dest)+len-1);
 if(first<0||last<0||last-first!=len-1)return 0;
 auto&bank=x2_bank[s_running-3];
 src&=0xffffff;
 if(src+len<=0x200000)memcpy(bank.tiles+first,g_rom+src,len);
 else for(unsigned i=0;i<len;i++)bank.tiles[first+i]=source8(src+i);
 for(int page=first>>10;page<=last>>10;page++)bank.dirty|=1u<<page;
 return 1;
}
// escrita de uma palavra na VRAM pela porta (video_native.c); 1: era de um tile do jogador que esta rodando
extern "C" int x2_players_vram_word(uint16_t a,uint16_t w){
 if(!s_running)return 0;
 const int32_t at=place(a&0xfffe);if(at<0)return 0;
 auto&bank=x2_bank[s_running-3];
 bank.tiles[at]=(a&1)?w:w>>8;bank.tiles[at+1]=(a&1)?w>>8:w;bank.dirty|=1u<<(at>>10);
 return 1;
}

// Com 3 ou 4 jogadores o painel de cada um e o retrato do personagem na tela de selecao (Tbl_CerebroVdp), com contorno
// preto, em 16 tiles de um sprite de 4x4.
void x2_portrait(int ch,uint8_t*tiles){
 static uint8_t px[32][32];memset(px,0,sizeof px);
 const uint32_t table=0x0608E2,frame=table+0x24+0x14*ch;
 const uint32_t piece=table+(g_rom[frame+0x12]<<8|g_rom[frame+0x13]),art=table+(g_rom[piece+6]<<8|g_rom[piece+7]);
 for(int y=2;y<=31;y++)for(int x=3;x<=28;x++)px[y][x]=1;
 for(int row=0;row<28;row++)for(int col=0;col<24;col++){
  const uint8_t b=g_rom[art+((col>>3)*4+(row>>3))*32+(row&7)*4+(col&7)/2];
  px[3+row][4+col]=(col&1)?b&15:b>>4;
 }
 for(int t=0;t<16;t++)for(int y=0;y<8;y++)for(int x=0;x<8;x+=2)
  tiles[t*32+y*4+x/2]=px[(t&3)*8+y][(t>>2)*8+x]<<4|px[(t&3)*8+y][(t>>2)*8+x+1];
}
extern "C" void plat_hud_char(int k,int ch){if(k>=1&&k<=4)s_char[k-1]=ch;}
// HUD_UpdateHealthBars do jogador k: barra de vida e medidor, nos tiles do painel dele
extern "C" void plat_p34_hud(int k,short health,short charge,int has_meter,unsigned short frame){
 if(k!=3&&k!=4)return;
 auto&bank=x2_bank[k-3];const int ch=s_char[k-1];uint8_t*hud=bank.tiles+HUD_PAGE;
 if(ch>=0&&ch<=6&&s_panel_made[k-3]!=ch+1){x2_portrait(ch,hud);s_panel_made[k-3]=ch+1;bank.dirty|=16;}
 unsigned bars=health<=0?0:((unsigned)(health-1)>>8)+1;
 if(bars>9)bars=9;else if(bars<=2&&(frame&16))bars=0;
 unsigned meter=(unsigned)(uint16_t)charge>>2;if(meter>8)meter=8;if(meter==8&&(frame&8))meter++;
 static int shown[2]={-1,-1};const int now=bars|(has_meter?meter+1:0)<<4;
 if(shown[k-3]==now&&!(bank.dirty&16))return;
 shown[k-3]=now;bank.dirty|=16;
 memcpy(hud+0x200,g_rom+0x15BBF4+bars*0x80,0x80);
 if(has_meter)memcpy(hud+0x280,g_rom+0x15B6F4+meter*0x80,0x80);
}

static void add(X2SpriteDesc*list,unsigned&count,unsigned limit,unsigned y,unsigned size,unsigned attr,unsigned x,int bank){
 if(count>=limit)return;
 X2SpriteDesc d={int16_t(int(x&511)-128),int16_t(int(y&511)-128),uint8_t(((size>>2)&3)+1),uint8_t((size&3)+1),uint8_t((attr>>13)&3),
  uint8_t((attr>>15)&1),uint8_t((attr>>11)&1),uint8_t((attr>>12)&1),uint16_t(attr&2047),0};
 if(d.x>=320||d.y>=224||d.x+d.hsz*8<=0||d.y+d.vsz*8<=0)return;
 if(bank){
  const int32_t at=place(uint32_t(d.tile)*32);
  if(at>=0){d.tile=at>>5;d.bank=bank;}
 }
 list[count++]=d;
}
// A tabela principal tem 160 lugares com 3 ou 4 jogadores (na regiao, $1000), e cada um dos dois tem a sua ($0400, $0700).
// Os paineis vao na frente de tudo; depois a tabela principal e as dos jogadores 3 e 4.
void x2_players_sprites(const GVDP*v,X2SpriteDesc*list,unsigned&count,unsigned limit){
 count=0;
 const bool shown=xm_ram_peek8(0xC942)&&!reg16(0x0284);   // so com uma fase rodando, fora da tela de selecao
 auto own=[&](bool hud){
  for(int k=3;k<=g_opt.players&&k<=4&&shown;k++){
   const uint8_t*table=xm_region+0x0400+0x300*(k-3);
   if(reg16(0x0200+40*(k-3)+36)==0x51)continue;   // nada escrito neste quadro
   for(unsigned n=0,i=0;n<80;n++){
    const uint8_t*e=table+8*i;const unsigned attr=e[4]<<8|e[5],tile=attr&2047;
    if((tile>=0x7D0&&tile<0x7E8)==hud)add(list,count,limit,e[0]<<8|e[1],e[2],attr,e[6]<<8|e[7],k-2);
    i=e[3]&127;if(!i||i>=80)break;
   }
  }
 };
 own(true);
 const unsigned sat=(v->reg[5]&127)<<9;
 bool panel[2]={};
 for(unsigned n=0,i=0;n<160;n++){
  const uint8_t*e=xm_region+0x1000+8*i;
  unsigned y,size,attr,x,link;
  if(i<80){const uint8_t*s=v->sat+8*i;y=s[0]<<8|s[1];size=s[2];link=s[3];attr=x2_word(v,sat+8*i+4);x=x2_word(v,sat+8*i+6);}
  else{y=e[0]<<8|e[1];size=e[2];link=e[3];attr=e[4]<<8|e[5];x=e[6]<<8|e[7];}
  if((y&511)==0x132&&(size&15)==15){if((attr&2047)==0x7E8)panel[0]=true;if((attr&2047)==0x7D0)panel[1]=true;}
  add(list,count,limit,y,size,attr,x,0);
  i=link;if(!i||i>=160)break;
 }
 own(false);
 for(int p=0;p<2;p++)x2_panel_char[p]=panel[p]&&s_char[p]>=0&&s_char[p]<=6?s_char[p]:-1;
}
