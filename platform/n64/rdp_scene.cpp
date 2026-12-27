#include <libdragon.h>
#include <type_traits>
#include "page_commands.hpp"
#include "sprite_scene.hpp"
#include "operator_masks.hpp"
#include "native_sprites.hpp"

extern "C" void __rdpq_texture_rectangle(uint32_t,uint32_t,uint32_t,uint32_t);
static X2DualBatch batch_b, batch_a;
static X2ComplexBatch complex_batches[2];

#ifdef N64
extern "C" void x2_service_audio();
static inline void service_audio(){x2_service_audio();}
#else
static inline void service_audio(){}
#endif

#if X2_HUD
// x2_dbg (botoes no console): 1 esconde o plano B, 2 esconde o plano A, 4 esconde os sprites, 8 planos no modo copia
#ifndef X2_DBG_INIT
#define X2_DBG_INIT 0
#endif
extern "C" { uint32_t x2_hud_rdp_wait_ticks, x2_hud_gpu_ticks, x2_dbg = X2_DBG_INIT, x2_cnt_rects, x2_cnt_loads; }
// 16 = sem cargas de textura, 32 = sem os preenchimentos de fundo (testes de custo do teste automatico)
#define X2_DBG(bit) (x2_dbg&(bit))
#define X2_CNT(x) (x)
#else
#define X2_DBG(bit) 0
#define X2_CNT(x) ((void)0)
#endif

// RDP em paralelo com a CPU: o quadro e entregue ao RDP sem esperar; a CPU segue para a logica do proximo
// quadro e so espera o RDP quando for mexer de novo nos buffers que ele le. No console o RDP leva ~10 ms por
// quadro (no Ares ~0), e somado a CPU estourava os 16,7 ms do VBlank: o jogo caia para 30 FPS (meia velocidade).
#ifndef X2_RDP_OVERLAP
#define X2_RDP_OVERLAP 1
#endif
#if defined(N64) && X2_RDP_OVERLAP
// Copia da VRAM que o RDP le: a logica do quadro seguinte escreve na VRAM do jogo enquanto o RDP desenha.
static uint8_t rdp_vram[0x10000] __attribute__((aligned(16)));
static uint8_t rdp_bank[2][5*1024] __attribute__((aligned(16)));   // e dos tiles proprios dos jogadores 3 e 4
#define X2_RDP_VRAM(v) (rdp_vram)
#define X2_RDP_BANK(k) (rdp_bank[k])
static volatile bool s_rdp_busy;
extern "C" void x2_service_audio_idle();
static uint32_t s_draw_t0;
extern "C" { volatile bool x2_frame_rdp_done = true; }   // a tela so troca de quadro quando o RDP termina
static void rdp_done_cb(void*){
#if X2_HUD
 x2_hud_gpu_ticks+=TICKS_READ()-s_draw_t0;
#endif
 s_rdp_busy=false;x2_frame_rdp_done=true;
}
static void wait_rdp(){
 if(!s_rdp_busy)return;
#if X2_HUD
 uint32_t t0=TICKS_READ();
#endif
 while(s_rdp_busy)x2_service_audio_idle();
#if X2_HUD
 x2_hud_rdp_wait_ticks+=TICKS_READ()-t0;
#endif
}
static void finish_render(){
 x2_frame_rdp_done=false;s_rdp_busy=true;
 rdpq_detach_cb(rdp_done_cb,nullptr);
 rspq_flush();
}
#else
#define X2_RDP_VRAM(v) ((v)->vram)
#define X2_RDP_BANK(k) (x2_bank[k].tiles)
static void wait_rdp(){}
#if X2_HUD
static void finish_render(){
 uint32_t t0=TICKS_READ();
 rdpq_detach_wait();
 x2_hud_rdp_wait_ticks+=TICKS_READ()-t0;
}
#else
static void finish_render(){
 rdpq_detach_wait();
}
#endif
#endif

static void render_audio(){service_audio();}

#ifndef X2_PLANE_CMD_CACHE
#define X2_PLANE_CMD_CACHE 1
#endif

#if defined(N64) && X2_PRESENT_VBLANKS == 1
#define X2_PLANE_DMA 1
extern "C" void __rdpq_autosync_use(uint32_t);
static constexpr unsigned PLANE_RUNS=2600;   // retangulos de um plano, no maximo (acima disso, o caminho geral)
static uint32_t cached_plane_cmds[2][PLANE_RUNS + 2 * 64 * 2][4] __attribute__((aligned(16)));
// Um pedaco da tela onde a rolagem do plano e uma so. Rolagem uniforme: um pedaco. Por linha: uma faixa para cada trecho de
// linhas com o mesmo valor (as fases usam de 1 a 12). Por coluna: um para cada grupo de colunas de 16 pontos iguais.
struct X2Slice{int16_t x0,x1,y0,y1,hs,vs;};
static constexpr unsigned MAX_SLICES=64;

struct X2CachedPlane {
 const GVDP* video=nullptr;
 uint64_t dependencies=0;   // paginas da VRAM com a tabela do plano
 uint64_t patterns=0;       // paginas com os desenhos dos tiles que ele usa
 uint32_t drawn[64];        // quais desses tiles tinham algum pixel quando a lista foi feita
 uint32_t key=0;
 X2Slice slices[MAX_SLICES];unsigned slice_count=0;
 bool ready=false;          // a lista vale para a tela inteira
 uint16_t off[2]={0,0};
 uint16_t cmd_count[2]={0,0};
 uint16_t rect_count[2]={0,0};
 uint16_t page_count[2]={0,0};
};
static X2CachedPlane plane_cache[2];
static bool batch_ready[2],complex_ready[2];
#endif

#if X2_PLANE_DMA
// So o desenho de tiles mudou (neve, agua, inimigos): a lista de comandos do plano continua valendo, a nao ser que algum
// tile tenha passado de vazio a desenhado ou o contrario.
static void look_page(const GVDP*v,unsigned p){
 uint32_t ask=~x2_pattern_known[p];
 while(ask){unsigned t=__builtin_ctz(ask);ask&=ask-1;x2_tile_look(v,p*32+t);}
}
static bool same_blanks(const GVDP*v,const X2CachedPlane&saved,uint64_t pages){
 while(pages){
  unsigned p=__builtin_ctzll(pages);pages&=pages-1;look_page(v,p);
  if(x2_pattern_drawn[p]!=saved.drawn[p])return false;
 }
 return true;
}
static inline void new_line(void*p){asm volatile("cache 0x0D, 0(%0)"::"r"(p));}   // linha do cache que vai ser escrita inteira
// Os comandos do RDP de um plano com rolagem uniforme, agrupados por prioridade e pagina de texturas. Tres passadas sobre
// dados pequenos e em ordem: junta os tiles iguais vizinhos e conta por grupo, reserva o lugar de cada grupo na lista, e
// escreve cada comando ja no lugar dele. (Antes: lista encadeada percorrida fora de ordem, ~250 ciclos por tile em
// esperas da memoria.)
static unsigned plane_slices(const GVDP*v,unsigned plane,X2Slice*out){
 const unsigned hbase=(v->reg[13]&63)<<10;const int hmode=v->reg[11]&3;
 unsigned count=0;
 int16_t band_x[21],band_vs[20];int bands=0;
 if(v->reg[11]&4)for(int c=0;c<20;c++){
  const int vs=v->vsram[c*2+plane]&1023;
  if(!bands||band_vs[bands-1]!=vs){band_x[bands]=c*16;band_vs[bands++]=vs;}
 }else{band_x[0]=0;band_vs[0]=v->vsram[plane]&1023;bands=1;}
 band_x[bands]=320;
 for(int y=0;y<224;){
  int hs,end=224;
  if(!hmode)hs=x2_word(v,hbase+plane*2)&1023;
  else{
   const int step=hmode==2?8:1;
   hs=x2_word(v,hbase+y*4+plane*2)&1023;
   for(end=y+step;end<224&&(x2_word(v,hbase+end*4+plane*2)&1023)==hs;)end+=step;
  }
  for(int b=0;b<bands;b++){
   if(count==MAX_SLICES)return 0;
   out[count++]={band_x[b],band_x[b+1],int16_t(y),int16_t(end),int16_t(hs),band_vs[b]};
  }
  y=end;
 }
 return count;
}
struct X2Columns{
 uint8_t col[42];uint32_t x14[42],xw14[42],s_field[2][42];int count;
 void set(const X2Slice&s,int wt){
  count=0;
  for(int x=s.x0;x<s.x1;count++){
   const int sx=x-s.hs,fine=sx&7;int w=8-fine;if(w>s.x1-x)w=s.x1-x;
   col[count]=(sx>>3)&(wt-1);x14[count]=uint32_t(x)<<14;xw14[count]=uint32_t(x+w)<<14;
   s_field[0][count]=uint32_t(fine)<<21;s_field[1][count]=uint32_t(7-fine)<<21;x+=w;
  }
 }
};
// Falso: retangulos demais (rolagem diferente em cada linha), e o plano vai pelo caminho geral.
static bool build_plane(const GVDP*v,unsigned plane,X2CachedPlane&saved,uint32_t(*dst)[4]){
 const int wt=x2_tiles(v->reg[16]),ht=x2_tiles(v->reg[16]>>4),tw_shift=wt==128?7:wt==64?6:5;
 const unsigned base=plane?((v->reg[4]&7)<<13):((v->reg[2]&56)<<10);
 struct Run{uint16_t attr;uint8_t c,last;};
 static Run runs[PLANE_RUNS];
 static uint16_t row_end[MAX_SLICES*30];
 static uint16_t size[128];
 static X2Columns cols;
 int rows=0;
 memset(size,0,sizeof size);
 uint64_t tables=0,patterns=0;unsigned n=0;
 for(unsigned k=0;k<saved.slice_count;k++){
  const X2Slice&sl=saved.slices[k];cols.set(sl,wt);
  for(int y=sl.y0;y<sl.y1;){
   const int sy=y+sl.vs;y+=8-(sy&7);
   const unsigned at=(base+2*(((sy>>3)&(ht-1))<<tw_shift))&65535;
   tables|=1ull<<(at>>10);
   const uint16_t*line=(const uint16_t*)(v->vram+at);
   if(n+42>PLANE_RUNS)return false;
   unsigned open=~0u;   // tile da coluna anterior, se este puder ser a continuacao dele
   for(int c=0;c<cols.count;c++){
    const unsigned attr=line[cols.col[c]];
    if(attr==open){runs[n-1].last=c;continue;}
    const unsigned page=(attr&2047)>>5;patterns|=1ull<<page;
    if(x2_tile_blank(v,attr)){open=~0u;continue;}
    runs[n++]={uint16_t(attr),uint8_t(c),uint8_t(c)};size[(attr>>15)*64+page]++;open=attr;
   }
   row_end[rows++]=n;
  }
 }
 static uint16_t next[128];
 unsigned total=0;
 for(unsigned pri=0;pri<2;pri++){
  saved.off[pri]=total;unsigned rects=0,pages=0;
  for(unsigned p=0;p<64;p++){
   const unsigned count=size[pri*64+p];if(!count)continue;
   const uint32_t source=PhysicalAddr(X2_RDP_VRAM(v)+p*1024);
   uint32_t*image=dst[total];new_line(image);
   image[0]=0x27000000u;image[1]=0;image[2]=0x3d000000u|(FMT_I8<<19)|3;image[3]=source;
   uint32_t*load=dst[total+1];new_line(load);
   load[0]=0x26000000u;load[1]=0;load[2]=0x34000000u;load[3]=(TILE6<<24)|(3<<14)|(255<<2);
   next[pri*64+p]=total+2;total+=2+count;rects+=count;pages++;
  }
  saved.cmd_count[pri]=total-saved.off[pri];saved.rect_count[pri]=rects;saved.page_count[pri]=pages;
 }
 static const uint32_t k_step[4]={0x04000400,0xFC000400,0x0400FC00,0xFC00FC00};
 unsigned i=0,r=0;
 for(unsigned k=0;k<saved.slice_count;k++){
  const X2Slice&sl=saved.slices[k];if(k||saved.slice_count>1)cols.set(sl,wt);
  for(int y=sl.y0;y<sl.y1;r++){
   const int fine=(y+sl.vs)&7;int h=8-fine;if(h>sl.y1-y)h=sl.y1-y;
   const uint32_t y2=uint32_t(y)<<2,yh2=uint32_t(y+h)<<2,t_field[2]={uint32_t(fine)<<5,uint32_t(7-fine)<<5};
   for(const unsigned end=row_end[r];i<end;i++){
    const Run run=runs[i];const uint32_t attr=run.attr;
    uint32_t*cmd=dst[next[(attr>>15)*64+((attr&2047)>>5)]++];new_line(cmd);
    cmd[0]=0x24000000u|cols.xw14[run.last]|yh2;
    cmd[1]=(((attr>>13)&3)<<24)|cols.x14[run.c]|y2;
    cmd[2]=cols.s_field[(attr>>11)&1][run.c]|((attr&31)<<8)|t_field[(attr>>12)&1];
    cmd[3]=k_step[(attr>>11)&3];
   }
   y+=h;
  }
 }
 if(total)data_cache_hit_writeback(dst,total*16);
 saved.dependencies=tables;saved.patterns=patterns;
 for(uint64_t left=patterns;left;left&=left-1){unsigned p=__builtin_ctzll(left);look_page(v,p);saved.drawn[p]=x2_pattern_drawn[p];}
 return true;
}
#endif

// Plano pelo caminho geral, linha por linha (janela, ou rolagem diferente em cada linha)
static void complex_plane(const GVDP*v,unsigned plane){
 auto&b=complex_batches[plane];b.reset();
 x2_plane_dual(v,plane,[&](const X2Tile&t){if(!x2_tile_blank(v,t.attr))b.add(0,t);},
                      [&](const X2Tile&t){if(!x2_tile_blank(v,t.attr))b.add(1,t);});
#if X2_PLANE_DMA
 complex_ready[plane]=true;
#endif
}

static void prepare_planes(GVDP*v,uint64_t dirty){
#if !X2_PLANE_DMA
 (void)dirty;
#endif
 for(unsigned plane=0;plane<2;plane++){
  if(!gvdp_display_enabled(v)){
#if X2_PLANE_DMA
   if((plane_cache[plane].dependencies|plane_cache[plane].patterns)&dirty)plane_cache[plane].video=nullptr;
#endif
   continue;
  }
#if X2_PLANE_DMA
  auto&saved=plane_cache[plane];
  batch_ready[plane]=complex_ready[plane]=false;   // (as listas do caminho com corte, da sombra e do brilho, so sao feitas se usadas)
  static X2Slice now[MAX_SLICES];
  const unsigned count=!plane&&x2_window_visible(v)?0:plane_slices(v,plane,now);
  if(count){
   const uint32_t key=(plane?v->reg[4]&7:(v->reg[2]&56)>>3)|(uint32_t(v->reg[16])<<8);
   if(saved.video==v&&saved.key==key&&saved.slice_count==count&&!memcmp(saved.slices,now,count*sizeof now[0])&&
      !(saved.dependencies&dirty)&&same_blanks(v,saved,saved.patterns&dirty))continue;
   saved.key=key;saved.slice_count=count;memcpy(saved.slices,now,count*sizeof now[0]);
   if(build_plane(v,plane,saved,cached_plane_cmds[plane])){saved.video=v;saved.ready=true;continue;}
  }
  saved.video=nullptr;saved.ready=false;
  complex_plane(v,plane);
#else
  auto& batch=plane?batch_b:batch_a;
  if(x2_plane_grid(v,plane)){
   batch.init(true);
   x2_plane_batch(v,plane,batch);
  }else complex_plane(v,plane);
#endif
 }
}

static uint16_t material_tlut[5][2][2][64] __attribute__((aligned(16)));
static X2NativeSprites native_sprites;

static bool draw_scene(surface_t*fb,GVDP*v,const uint16_t*pal,unsigned material,int clip_x0=0,int clip_y0=0,int clip_x1=320,int clip_y1=224,bool last=true){
 if(material<2)wait_rdp();
 if(!gvdp_display_enabled(v)){
  rdpq_attach(fb,NULL);
  rdpq_set_mode_fill(RGBA32(0,0,0,255));
  rdpq_fill_rectangle(0,0,320,240);
  finish_render();
  return true;
 }
 if(!x2_scene_can(v))return false;

 rdpq_attach(fb,NULL);
 rdpq_set_scissor(clip_x0,clip_y0,clip_x1,(clip_x0==0&&clip_y0==0&&clip_x1==320&&clip_y1==224)?240:clip_y1);
 rdpq_set_mode_fill(RGBA32(0,0,0,255));
 // so a faixa abaixo da area do jogo (224..240): o resto e coberto pela cor de fundo logo abaixo
 if(!X2_DBG(32))rdpq_fill_rectangle(0,224,320,240);
 unsigned bg=pal[(v->reg[7]&63)+((material==1||material==3)?64:0)];
 rdpq_set_mode_fill(RGBA32((uint8_t)(((bg>>11)&31)*255/31),(uint8_t)(((bg>>6)&31)*255/31),(uint8_t)(((bg>>1)&31)*255/31),255));
 if(!X2_DBG(32))rdpq_fill_rectangle(0,0,320,224);
 rdpq_set_mode_standard();
 rdpq_mode_filter(FILTER_POINT);
 rdpq_mode_dithering(DITHER_NONE_NONE);
 rdpq_mode_combiner(RDPQ_COMBINER_TEX);
 rdpq_mode_alphacompare(1);
 rdpq_mode_tlut(TLUT_RGBA16);

 const uint16_t* active_palette = nullptr;
 auto set_material=[&](unsigned priority,unsigned sprite){
  uint16_t* palette = material_tlut[material][priority][sprite];
  if (palette == active_palette) return;
  rdpq_tex_upload_tlut(palette,0,64);
  active_palette = palette;
 };
 set_material(0,0);
#if X2_PLANE_DMA
 rdpq_set_tile(TILE6,FMT_I8,0,8,nullptr);
 for(unsigned p=0;p<4;p++){
  rdpq_tileparms_t tile={};
  tile.palette=p;
  tile.s.mask=3;
  rdpq_set_tile((rdpq_tile_t)p,FMT_CI4,0,8,&tile);
  rdpq_set_tile_size((rdpq_tile_t)p,0,0,8,256);
 }
#endif
 static int cur_tmem_page = -1;
 const uint8_t*texture_base=X2_RDP_VRAM(v);

 auto upload=[&](unsigned page){
  X2_CNT(x2_cnt_loads++);
  if(X2_DBG(16)){cur_tmem_page=(int)page;return;}   // teste: sem cargas de textura (imagem errada, so mede o custo)
#if X2_PLANE_DMA
  rdpq_set_texture_image_raw(0,PhysicalAddr(texture_base+page*1024),FMT_I8,4,256);
  rdpq_load_tile(TILE6,0,0,4,256);
#else
  surface_t tex=surface_make((void*)(texture_base+page*1024),FMT_CI4,8,256,4);
  rdpq_texparms_t parms={};parms.s.repeats=REPEAT_INFINITE;rdpq_tex_multi_begin();rdpq_tex_upload(TILE0,&tex,&parms);
  for(int p=1;p<4;p++){parms.palette=p;rdpq_tex_reuse((rdpq_tile_t)p,&parms);}rdpq_tex_multi_end();
#endif
  cur_tmem_page = (int)page;
 };
 static const uint32_t k_step[4] = { 0x04000400, 0xFC000400, 0x0400FC00, 0xFC00FC00 };
 const bool full_scene=clip_x0==0&&clip_y0==0&&clip_x1==320&&clip_y1==224;

 auto draw=[&](const X2Tile&t){
  if(t.x+t.w<=clip_x0||t.x>=clip_x1||t.y+t.h<=clip_y0||t.y>=clip_y1)return;
  X2RectWords r=x2_rect_words(t);__rdpq_texture_rectangle(r.w[0],r.w[1],r.w[2],r.w[3]);
  X2_CNT(x2_cnt_rects++);
 };
 auto draw_spr_tile=[&](const X2Tile&t,int bank){
  if(t.x+t.w<=clip_x0||t.x>=clip_x1||t.y+t.h<=clip_y0||t.y>=clip_y1)return;
  int p = (t.attr & 2047) >> 5;
  int key = p + 64 * bank;
  if(key != cur_tmem_page){
   texture_base = bank==1 ? X2_RDP_VRAM(v) : bank==0 ? native_sprites.pixels : X2_RDP_BANK(bank-2);
   upload(p); cur_tmem_page = key;
  }
  draw(t);
 };

#if X2_HUD && X2_PLANE_DMA
 // Planos no modo copia do RDP (4 pixels por ciclo): tiles sem espelho horizontal numa passada em COPY,
 // os espelhados (o COPY nao aceita dsdx negativo) numa segunda passada no modo normal.
 auto std_mode=[&](){
  rdpq_set_mode_standard();rdpq_mode_filter(FILTER_POINT);rdpq_mode_dithering(DITHER_NONE_NONE);
  rdpq_mode_combiner(RDPQ_COMBINER_TEX);rdpq_mode_alphacompare(1);rdpq_mode_tlut(TLUT_RGBA16);
 };
 auto plane_copy=[&](int pri,X2DualBatch& compact){
  for(int pass=0;pass<2;pass++){
   if(pass==0){rdpq_set_mode_copy(true);rdpq_mode_tlut(TLUT_RGBA16);}else std_mode();
   uint64_t mask=compact.active_mask[pri];
   while(mask){
    unsigned p=__builtin_ctzll(mask);
    bool page_loaded=false;
    for(unsigned i=compact.head[pri][p];i!=X2DualBatch::END;i=compact.nodes[i].next){
     const auto& n=compact.nodes[i];
     if(((n.attr&2048)!=0)!=(pass==1))continue;
     X2ColData cd=compact.col_data[n.c];
     cd.xw14=compact.col_data[n.last_col].xw14;
     const auto& rd=compact.row_data[n.r];
     if(cd.xw14<=unsigned(clip_x0)*16384||cd.x14>=unsigned(clip_x1)*16384||
        rd.yh2<=unsigned(clip_y0)*4||rd.y2>=unsigned(clip_y1)*4)continue;
     if(!page_loaded){upload(p);page_loaded=true;}
     unsigned pal_idx=((uint32_t)n.attr>>13)&3;
     int s=(n.attr&2048)?(7-cd.sx):cd.sx;
     int srow=(n.attr&4096)?(7-rd.sy):rd.sy;
     int texy=((n.attr&31)<<3)+srow;
     __rdpq_texture_rectangle(cd.xw14|rd.yh2,(pal_idx<<24)|cd.x14|rd.y2,
                              ((uint32_t)s<<21)|((uint32_t)texy<<5),k_step[(n.attr>>11)&3]);
    }
    mask&=mask-1;
   }
  }
 };
#endif

 auto plane=[&](int which,int pri,X2DualBatch& compact){
  texture_base=X2_RDP_VRAM(v);cur_tmem_page=-1;
#if X2_HUD
  if(x2_dbg&(which?1:2))return;
#endif
  set_material(pri,0);
#if X2_PLANE_DMA
  if(x2_plane_grid(v,which)||plane_cache[which].ready){
#else
  if(x2_plane_grid(v,which)){
#endif
#if X2_HUD && X2_PLANE_DMA
   if((x2_dbg&8)&&x2_plane_grid(v,which)){
    if(!batch_ready[which]){compact.init(true);x2_plane_batch(v,which,compact);batch_ready[which]=true;}
    plane_copy(pri,compact);return;
   }
#endif
#if X2_PLANE_DMA && X2_PLANE_CMD_CACHE
   if(full_scene||plane_cache[which].ready){   // (recorte: o do RDP)
    const auto& saved = plane_cache[which];
    unsigned cnt = saved.cmd_count[pri];
    X2_CNT((x2_cnt_rects+=saved.rect_count[pri],x2_cnt_loads+=saved.page_count[pri]));
#if X2_HUD
    if(cnt&&X2_DBG(16)){   // teste: mesma lista sem as cargas de textura (2 comandos por pagina)
     static uint32_t only_rects[X2DualBatch::CAPACITY + 2 * 64 * 2][4] __attribute__((aligned(16)));
     unsigned n=0;const auto* src=cached_plane_cmds[which]+saved.off[pri];
     for(unsigned k=0;k<cnt;k++){uint32_t op=src[k][0]>>24;if(op==0x27||op==0x26)continue;memcpy(only_rects[n++],src[k],16);}
     data_cache_hit_writeback(only_rects,n*16);
     __rdpq_autosync_use(AUTOSYNC_PIPE|AUTOSYNC_TILES|AUTOSYNC_TMEMS);
     if(n)rdpq_exec(only_rects,n*16);
     cnt=0;
    }
#endif
    if(cnt){
     __rdpq_autosync_use(AUTOSYNC_PIPE|AUTOSYNC_TILES|AUTOSYNC_TMEMS);
     rdpq_exec(cached_plane_cmds[which] + saved.off[pri], cnt * sizeof(cached_plane_cmds[0][0]));
    }
   }else{
    if(!batch_ready[which]){compact.init(true);x2_plane_batch(v,which,compact);batch_ready[which]=true;}
    uint64_t mask = compact.active_mask[pri];
    while(mask){
     unsigned p = __builtin_ctzll(mask);
     bool page_loaded = false;
     for(unsigned i = compact.head[pri][p]; i != X2DualBatch::END; i = compact.nodes[i].next){
      const auto& n = compact.nodes[i];
      X2ColData cd = compact.col_data[n.c];
      cd.xw14 = compact.col_data[n.last_col].xw14;
      const auto& rd = compact.row_data[n.r];
      if(cd.xw14<=unsigned(clip_x0)*16384||cd.x14>=unsigned(clip_x1)*16384||
         rd.yh2<=unsigned(clip_y0)*4||rd.y2>=unsigned(clip_y1)*4)continue;
      if(!page_loaded){
       upload(p);
       page_loaded = true;
      }
      unsigned pal_idx = ((uint32_t)n.attr >> 13) & 3;
      int s = (n.attr & 2048) ? (7 - cd.sx) : cd.sx;
      int srow = (n.attr & 4096) ? (7 - rd.sy) : rd.sy;
      int texy = ((n.attr & 31) << 3) + srow;
      __rdpq_texture_rectangle(cd.xw14 | rd.yh2, (pal_idx << 24) | cd.x14 | rd.y2,
                               ((uint32_t)s << 21) | ((uint32_t)texy << 5), k_step[(n.attr >> 11) & 3]);
     }
     mask &= mask - 1;
    }
   }
   return;
#endif
  }
#if X2_PLANE_DMA
  if(!complex_ready[which])complex_plane(v,which);
#endif
  complex_batches[which].flush(pri,upload,draw);
 };

 // 1. Draw Plane B Priority 0
 plane(1,0,batch_b);
 // 2. Draw Plane A Priority 0
 plane(0,0,batch_a);render_audio();

 // 3. Draw Sprites Priority 0
 set_material(0,1);
 texture_base=native_sprites.pixels;cur_tmem_page=-1;
#if X2_HUD
 if(!(x2_dbg&4))
#endif
 for(int i=int(native_sprites.count)-1; i>=0; i--){
  if(!(native_sprites.cells[i].attr&0x8000))draw_spr_tile(native_sprites.cells[i],native_sprites.direct[i]);
 }
 render_audio();

 // 4. Draw Plane B Priority 1
 plane(1,1,batch_b);
 // 5. Draw Plane A Priority 1
 plane(0,1,batch_a);render_audio();

 // 6. Draw Sprites Priority 1
 set_material(1,1);
 texture_base=native_sprites.pixels;cur_tmem_page=-1;
#if X2_HUD
 if(!(x2_dbg&4))
#endif
 for(int i=int(native_sprites.count)-1; i>=0; i--){
  if(native_sprites.cells[i].attr&0x8000)draw_spr_tile(native_sprites.cells[i],native_sprites.direct[i]);
 }

 if(last)finish_render();else rdpq_detach();   // sombra e brilho: as outras passadas seguem na mesma fila do RDP
 return true;
}

#if defined(N64) && X2_RDP_OVERLAP
// Com 3 ou 4 jogadores: os tiles deles para a copia que o RDP le, e o painel dos jogadores 1 e 2 vira o retrato do
// personagem, so nessa copia (o jogo continua vendo os tiles dele na VRAM).
static int panel_drawn[2]={-1,-1};
static const uint16_t panel_tile[2]={0x7E8,0x7D0};
static void copy_players(){
 for(int k=0;k<2;k++)for(uint32_t left=x2_bank[k].dirty;left;left&=left-1){
  const unsigned page=__builtin_ctz(left)*1024;
  memcpy(rdp_bank[k]+page,x2_bank[k].tiles+page,1024);data_cache_hit_writeback(rdp_bank[k]+page,1024);
 }
 x2_bank[0].dirty=x2_bank[1].dirty=0;
 // a pagina do painel volta a ser a do jogo quando ele some, e e refeita quando a pagina muda
 const uint64_t page=1ull<<63;   // (tiles 0x7E0-0x7FF; 0x7D0-0x7DF na 62)
 for(int p=0;p<2;p++)if(panel_drawn[p]>=0&&(panel_drawn[p]!=x2_panel_char[p]||(x2_video_dirty_pages&(page|page>>1)))){
  x2_video_dirty_pages|=page|page>>1;panel_drawn[0]=panel_drawn[1]=-1;
 }
}
static void draw_panels(){
 for(int p=0;p<2;p++)if(x2_panel_char[p]!=panel_drawn[p]&&x2_panel_char[p]>=0){
  uint8_t*at=rdp_vram+panel_tile[p]*32;
  static uint8_t made[2][512];static int made_char[2]={-1,-1};   // a pagina muda quase todo quadro; o desenho, nao
  if(made_char[p]!=x2_panel_char[p]){x2_portrait(x2_panel_char[p],made[p]);made_char[p]=x2_panel_char[p];}
  memcpy(at,made[p],512);data_cache_hit_writeback(at,512);
  panel_drawn[p]=x2_panel_char[p];
 }
}
#endif

// Parte de CPU do quadro (paletas, sprites, lista dos planos, copia da VRAM). Separada do desenho para rodar
// antes da troca de tela: assim o RDP comeca a desenhar logo no VBlank, em vez de esperar esta preparacao.
static bool s_prepared;
extern "C" void x2_rdp_prepare(GVDP*v,const uint16_t*pal){
 wait_rdp();   // o RDP do quadro anterior ainda le paletas, sprites, comandos em cache e a copia da VRAM
 bool effects=(v->reg[12]&8)!=0;
 static uint16_t previous_palette[192];static bool palette_valid=false,previous_effects=false;
 if(!palette_valid||previous_effects!=effects||memcmp(previous_palette,pal,sizeof previous_palette)){
  for(unsigned m=0;m<5;m++)for(unsigned priority=0;priority<2;priority++)for(unsigned sprite=0;sprite<2;sprite++){
   unsigned brightness=m==1?(priority?0:64):m==2?(priority?128:0):m==3?64:0;
   for(unsigned i=0;i<64;i++){
    bool visible=i<64&&(i&15);
    if(effects&&sprite&&(i==62||i==63))visible=false;
    material_tlut[m][priority][sprite][i]=visible?pal[i+brightness]:0;
   }
  }
  data_cache_hit_writeback(material_tlut,sizeof material_tlut);
  memcpy(previous_palette,pal,sizeof previous_palette);previous_effects=effects;palette_valid=true;
 }
 if(gvdp_display_enabled(v)){native_sprites.build(v);}
 else native_sprites.count=0;
 if(native_sprites.packed)data_cache_hit_writeback(native_sprites.pixels,native_sprites.packed*32);

#if defined(N64) && X2_RDP_OVERLAP
 if(x2_more_players)copy_players();
 const uint64_t dirty_pages=x2_video_dirty_pages;
 uint64_t dirty=dirty_pages;
 while(dirty){unsigned page=__builtin_ctzll(dirty);memcpy(rdp_vram+page*1024,v->vram+page*1024,1024);data_cache_hit_writeback(rdp_vram+page*1024,1024);dirty&=dirty-1;}
 x2_video_dirty_pages=0;
#elif defined(N64)
 const uint64_t dirty_pages=x2_video_dirty_pages;
 uint64_t dirty=dirty_pages;
 while(dirty){unsigned page=__builtin_ctzll(dirty);data_cache_hit_writeback(v->vram+page*1024,1024);dirty&=dirty-1;}
 x2_video_dirty_pages=0;
#else
 const uint64_t dirty_pages=~uint64_t(0);
 data_cache_hit_writeback(v->vram,sizeof v->vram);
#endif
#if defined(N64) && X2_RDP_OVERLAP
 if(x2_more_players)draw_panels();
#endif
 prepare_planes(v,dirty_pages);
 render_audio();
 s_prepared=true;
}

// Desenha o quadro preparado. Sem x2_rdp_prepare antes, prepara aqui mesmo.
extern "C" bool x2_rdp_draw(surface_t*fb,GVDP*v,const uint16_t*pal){
 if(!s_prepared)x2_rdp_prepare(v,pal);
 s_prepared=false;
#if defined(N64) && X2_RDP_OVERLAP
 s_draw_t0=TICKS_READ();
#endif
 const bool effects=(v->reg[12]&8)!=0;
 auto&operators=native_sprites.operators;
 int last=-1;
 if(effects&&gvdp_display_enabled(v))for(int which=0;which<3;which++)if(operators.any(which))last=which;
 if(!draw_scene(fb,v,pal,effects?1:0,0,0,320,224,last<0))return false;
 if(last<0)return true;
 static surface_t alternate=surface_alloc(FMT_RGBA16,320,240);
 for(int which=0;which<=last;which++){
  if(!operators.any(which))continue;
  int x0=40,y0=28,x1=0,y1=0;
  for(int y=0;y<28;y++)for(int x=0;x<40;x++)if(operators.tiles[which][y*40+x]){
   if(x<x0)x0=x;
   if(y<y0)y0=y;
   if(x>=x1)x1=x+1;
   if(y>=y1)y1=y+1;
  }
  draw_scene(&alternate,v,pal,which==0?2:which==1?3:4,x0*8,y0*8,x1*8,y1*8,false);
  data_cache_hit_writeback(operators.mask[which]+y0*8*320,(y1-y0)*8*320);
  surface_t mask=surface_make(operators.mask[which],FMT_IA8,320,224,320);
  rdpq_attach(fb,NULL);
  rdpq_set_mode_standard();rdpq_mode_filter(FILTER_POINT);rdpq_mode_dithering(DITHER_NONE_NONE);
  rdpq_mode_tlut(TLUT_NONE);rdpq_mode_alphacompare(1);
  rdpq_mode_combiner(RDPQ_COMBINER2((0,0,0,TEX0),(0,0,0,TEX1),(0,0,0,COMBINED),(0,0,0,COMBINED)));
  for(int y=y0;y<y1;y++)for(int x=x0;x<x1;){
   if(!operators.tiles[which][y*40+x]){x++;continue;}
   int end=x+1;while(end<x1&&end<x+8&&operators.tiles[which][y*40+end])end++;
   const int w=(end-x)*8;
   surface_t color=surface_make_sub(&alternate,x*8,y*8,w,8);
   surface_t alpha=surface_make_sub(&mask,x*8,y*8,w,8);
   rdpq_tex_multi_begin();rdpq_tex_upload(TILE0,&color,NULL);rdpq_tex_upload(TILE1,&alpha,NULL);rdpq_tex_multi_end();
   rdpq_texture_rectangle(TILE0,x*8,y*8,x*8+w,y*8+8,0,0);
   x=end;
  }
  if(which==last)finish_render();else rdpq_detach();
 }
 return true;
}
