/* The level ELF's text (AI-assisted), ISC. See level_hud.h.
 * GOAL layout: dma-buffer base +4 (less the type word); *font-work* (a
 * structure) small-font-lo-tmpl +80, small-font-hi +96, large-font-lo +112,
 * large-font-hi +128, each an A+D quadword (data, register). */
#include "level_hud.h"
#include <kos.h>
#include <stdio.h>
#include <string.h>

enum {RANGES=128,FONTS=4,TEX0=0x06};
volatile dc_level_hud_metrics_t dc_level_hud_metrics;
static dc_goal_runtime *runtime;
static uint32_t work_symbol,ranges[RANGES][2];
static unsigned range_count;
typedef struct {uint16_t w,h;pvr_ptr_t ptr;pvr_poly_hdr_t hdr __attribute__((aligned(32)));} font_texture;
static font_texture fonts[FONTS];
static unsigned font_count;
static pvr_dr_state_t dr;

static uint32_t rd32(uint32_t at){const void *p=dc_goal_resolve(runtime,at,4);return p?dc_goal_load_word(p):0;}
typedef float (*draw_string_fn)(uint64_t,uint64_t,uint64_t);
static draw_string_fn draw_string_original;
static float draw_string_native(uint64_t str,uint64_t buf,uint64_t context){
  uint32_t work=work_symbol?dc_goal_symbol_value(runtime,work_symbol):0,before=rd32((uint32_t)buf+4u),after;float width;unsigned k;
  unsigned char *w=work?dc_goal_resolve(runtime,work+80u,64u):NULL;
  if(w)for(k=0;k<FONTS;++k){uint32_t q[4]={k+1u,0,TEX0,0};memcpy(w+16u*k,q,16);}
  width=draw_string_original(str,buf,context);
  after=rd32((uint32_t)buf+4u);
  ++dc_level_hud_metrics.strings;
  dc_level_hud_metrics.last_before=before;dc_level_hud_metrics.last_after=after;dc_level_hud_metrics.last_buf=(uint32_t)buf;
  if(after>before && after-before<65536u){
    if(range_count<RANGES){ranges[range_count][0]=before;ranges[range_count][1]=after;++range_count;++dc_level_hud_metrics.ranges;}
    else ++dc_level_hud_metrics.dropped;}
  return width;
}
int dc_level_hud_install(dc_goal_runtime *rt,dc_goal_cache_sync sync){
  static unsigned char code[12]={1,0xd0,0x2b,0x40,9,0,9,0,0,0,0,0};
  dc_goal_code_export function={"dc-native-draw-string",code,12,NULL,0};
  dc_goal_module_result result;uint32_t target=(uint32_t)(uintptr_t)draw_string_native,symbol,old,native;
  enum dc_goal_error prior=rt->error;
  runtime=rt;
  symbol=dc_goal_find(rt,"draw-string");old=symbol?dc_goal_symbol_value(rt,symbol):0;
  work_symbol=dc_goal_find(rt,"*font-work*");
  if(rt->error!=DC_GOAL_OK || !old || !work_symbol){rt->error=prior;return 0;}
  draw_string_original=(draw_string_fn)(uintptr_t)old;
  memcpy(code+8,&target,4);
  if(!dc_goal_load_module(rt,&function,1,sync,NULL,&result))return 0;
  native=dc_goal_symbol_value(rt,dc_goal_find(rt,"dc-native-draw-string"));
  return native && dc_goal_set_symbol(rt,symbol,native);
}

int dc_level_hud_open(const char *path){
  FILE *f=fopen(path,"rb");unsigned char head[8];uint32_t count,palette[16],i;int ok=1;
  if(!f){++dc_level_hud_metrics.load_failures;return 0;}
  if(fread(head,1,8,f)!=8 || memcmp(head,"FNT1",4) || fread(palette,4,16,f)!=16){fclose(f);++dc_level_hud_metrics.load_failures;return 0;}
  memcpy(&count,head+4,4);
  if(count>FONTS)count=FONTS;
  pvr_set_pal_format(PVR_PAL_ARGB8888);
  for(i=0;i<16;++i)pvr_set_pal_entry(i,palette[i]);
  for(i=0;i<count && ok;++i){
    unsigned char e[16];uint32_t offset,bytes;void *buffer;font_texture *t=&fonts[font_count];pvr_poly_cxt_t cxt;
    if(fseek(f,72L+16L*i,SEEK_SET) || fread(e,1,16,f)!=16){ok=0;break;}
    memcpy(&t->w,e,2);memcpy(&t->h,e+2,2);memcpy(&offset,e+4,4);memcpy(&bytes,e+8,4);
    if(t->w<8 || t->h<8 || t->w>1024 || t->h>1024 || bytes!=(uint32_t)t->w*t->h/2u){ok=0;break;}
    if(!(buffer=malloc(bytes)) || fseek(f,(long)offset,SEEK_SET) || fread(buffer,1,bytes,f)!=bytes){free(buffer);ok=0;break;}
    if(!(t->ptr=pvr_mem_malloc(bytes))){free(buffer);ok=0;break;}
    pvr_txr_load(buffer,t->ptr,bytes);free(buffer);
    pvr_poly_cxt_txr(&cxt,PVR_LIST_TR_POLY,PVR_TXRFMT_PAL4BPP|PVR_TXRFMT_4BPP_PAL(0),t->w,t->h,t->ptr,PVR_FILTER_BILINEAR);
    cxt.gen.culling=PVR_CULLING_NONE;cxt.depth.write=PVR_DEPTHWRITE_DISABLE;cxt.depth.comparison=PVR_DEPTHCMP_ALWAYS;
    cxt.txr.env=PVR_TXRENV_MODULATEALPHA;cxt.txr.uv_clamp=PVR_UVCLAMP_UV;
    cxt.blend.src=PVR_BLEND_SRCALPHA;cxt.blend.dst=PVR_BLEND_INVSRCALPHA;
    pvr_poly_compile(&t->hdr,&cxt);
    ++font_count;dc_level_hud_metrics.texture_bytes+=bytes;
  }
  fclose(f);
  dc_level_hud_metrics.textures=font_count;
  if(!ok)++dc_level_hud_metrics.load_failures;
  return ok;
}

/* One GIF strip's vertices, as the GS has them. */
typedef struct {float x,y,u,v;uint32_t argb;} hud_vertex;
static unsigned glyphs;
static float depth;
static const void *current;
static void emit_strip(const hud_vertex *v,unsigned n,unsigned font){
  unsigned j;
  if(n<3 || !font || font>font_count){if(n>=3)++dc_level_hud_metrics.no_font;return;}
  if(current!=&fonts[font-1u].hdr){uint32_t *out=(uint32_t *)(void *)pvr_dr_target(dr);const uint32_t *in=(const uint32_t *)&fonts[font-1u].hdr;
    for(j=0;j<8;++j)out[j]=in[j];
    pvr_dr_commit(out);current=&fonts[font-1u].hdr;}
  /* GS 512 by 224 (a field) centred on 2048, 2048: the frame is 640 by 480 */
  depth+=1.f/1024.f;
  for(j=0;j<n;++j){pvr_vertex_t *p=pvr_dr_target(dr);
    p->flags=j+1u==n?PVR_CMD_VERTEX_EOL:PVR_CMD_VERTEX;
    p->x=(v[j].x-1792.f)*1.25f;p->y=(v[j].y-1936.f)*(480.f/224.f);p->z=depth;
    p->u=v[j].u;p->v=v[j].v;p->argb=v[j].argb;p->oargb=0;pvr_dr_commit(p);}
  ++glyphs;
}
static int f32(const unsigned char *p,float *out){uint32_t w=dc_goal_load_word(p);memcpy(out,&w,4);return 1;}
/* The GIF packets of one DMA cnt chain: PACKED tags only (draw-string's). */
static void parse(const unsigned char *p,const unsigned char *end){
  unsigned font=0;
  while(p+16<=end){
    uint32_t tag_lo=dc_goal_load_word(p);unsigned qwc=tag_lo&0xffffu,id=(tag_lo>>28)&7u;  /* qwc, id 1 = cnt */
    const unsigned char *q=p+16,*dend=q+16u*qwc;
    if(id!=1u || dend>end){++dc_level_hud_metrics.bad_tags;return;}
    while(q+16<=dend){
      uint32_t g0=dc_goal_load_word(q),g1=dc_goal_load_word(q+4),regs_lo=dc_goal_load_word(q+8),regs_hi=dc_goal_load_word(q+12);
      unsigned nloop=g0&0x7fffu,flg=(g1>>26)&3u,nreg=(g1>>28)&15u,l,r;uint64_t regs=(uint64_t)regs_hi<<32|regs_lo;
      hud_vertex v[8];unsigned n=0;float s=0,t=0,qq=1;uint32_t argb=0;
      q+=16;
      if(!nreg)nreg=16;
      if(flg){++dc_level_hud_metrics.bad_tags;return;}  /* REGLIST or IMAGE: not draw-string's */
      if(q+16u*nloop*nreg>dend){++dc_level_hud_metrics.bad_tags;return;}
      for(l=0;l<nloop;++l,emit_strip(v,n,font),n=0)for(r=0;r<nreg;++r,q+=16){
        unsigned reg=(unsigned)(regs>>(4*r))&15u;
        switch(reg){
        case 0xe:if(q[8]==TEX0)font=dc_goal_load_word(q)&7u;break;  /* A+D */
        case 0x2:f32(q,&s);f32(q+4,&t);f32(q+8,&qq);break;  /* ST */
        case 0x1:{uint32_t cr=dc_goal_load_word(q)&255u,cg=dc_goal_load_word(q+4)&255u,cb=dc_goal_load_word(q+8)&255u,ca=dc_goal_load_word(q+12)&255u;
          cr=cr>127u?255u:cr*2u;cg=cg>127u?255u:cg*2u;cb=cb>127u?255u:cb*2u;ca=ca>127u?255u:ca*2u;  /* 128 full, as the GS */
          argb=ca<<24|cr<<16|cg<<8|cb;break;}
        case 0x4:case 0x5:if(n<8){float x=(float)(dc_goal_load_word(q)&0xffffu)/16.f,y=(float)(dc_goal_load_word(q+4)&0xffffu)/16.f,iq=qq!=0.f?1.f/qq:1.f;
          v[n]=(hud_vertex){x,y,s*iq,t*iq,argb};++n;
          if(x<dc_level_hud_metrics.min_x)dc_level_hud_metrics.min_x=x;
          if(x>dc_level_hud_metrics.max_x)dc_level_hud_metrics.max_x=x;
          if(y<dc_level_hud_metrics.min_y)dc_level_hud_metrics.min_y=y;
          if(y>dc_level_hud_metrics.max_y)dc_level_hud_metrics.max_y=y;}
          break;
        default:break;}
      }
    }
    p=dend;
  }
}
int dc_level_hud_draw(dc_goal_runtime *rt){
  enum dc_goal_error prior=rt->error;unsigned i;uint64_t t0=timer_us_gettime64();
  ++dc_level_hud_metrics.frames;glyphs=0;current=NULL;depth=4096.f;
  dc_level_hud_metrics.min_x=dc_level_hud_metrics.min_y=1e9f;dc_level_hud_metrics.max_x=dc_level_hud_metrics.max_y=-1e9f;
  if(rt==runtime && font_count){
    pvr_dr_init(&dr);
    for(i=0;i<range_count;++i){uint32_t a=ranges[i][0],b=ranges[i][1];const unsigned char *p=dc_goal_resolve(rt,a,b-a);
      if(p && !(a&15u))parse(p,p+(b-a));else ++dc_level_hud_metrics.bad_tags;}
    pvr_dr_finish();
  }
  range_count=0;
  dc_level_hud_metrics.glyphs+=glyphs;dc_level_hud_metrics.last_glyphs=glyphs;
  if(glyphs>dc_level_hud_metrics.max_glyphs)dc_level_hud_metrics.max_glyphs=glyphs;
  dc_level_hud_metrics.draw_us=(uint32_t)(timer_us_gettime64()-t0);
  rt->error=prior;
  return 1;
}

/* The screen fade (AI-assisted). settings.gc writes the PCRTC's merge alpha,
 * pmode alp = 255 (1 - a) with a = bg-a-force when it is not zero, else bg-a,
 * over the background colour (bg-r, g, b): the PS2's video output shows
 * alp of the frame and the rest of that colour, text and HUD included (the
 * blackout of loads, deaths and warps). Here a full-screen quad of that colour
 * at alpha a, deeper in front than any text (4096 up) or sprite (2048 up).
 * setting-control: current (setting-data) at +16, bg-r +96, bg-a +108,
 * bg-a-force +116; less the basic's type word. */
volatile uint32_t dc_level_fade_frames,dc_level_fade_last;
int dc_level_fade_draw(dc_goal_runtime *rt){
  static uint32_t symbol;static pvr_poly_hdr_t hdr;static int compiled;
  uint32_t sc;const float *f;float a,r,g,b;
  if(!symbol)symbol=dc_goal_find(rt,"*setting-control*");
  sc=symbol?dc_goal_symbol_value(rt,symbol):0;
  if(!sc || sc==rt->s7 || (sc&3u) || !(f=dc_goal_resolve(rt,sc+12u+96u,24u)))return 1;
  r=f[0];g=f[1];b=f[2];a=f[5]!=0.f?f[5]:f[3];
  if(!(a>1.f/512.f))return 1;  /* also NaN */
  if(a>1.f)a=1.f;
  r=r>0.f?(r<1.f?r:1.f):0.f;g=g>0.f?(g<1.f?g:1.f):0.f;b=b>0.f?(b<1.f?b:1.f):0.f;
  if(!compiled){pvr_poly_cxt_t cxt;
    pvr_poly_cxt_col(&cxt,PVR_LIST_TR_POLY);
    cxt.gen.culling=PVR_CULLING_NONE;cxt.depth.write=PVR_DEPTHWRITE_DISABLE;cxt.depth.comparison=PVR_DEPTHCMP_ALWAYS;
    pvr_poly_compile(&hdr,&cxt);compiled=1;}
  {static const float xy[4][2]={{0,0},{640,0},{0,480},{640,480}};unsigned j;
   uint32_t argb=(uint32_t)(a*255.f+.5f)<<24|(uint32_t)(r*255.f+.5f)<<16|(uint32_t)(g*255.f+.5f)<<8|(uint32_t)(b*255.f+.5f);
   pvr_prim(&hdr,sizeof hdr);
   for(j=0;j<4;++j){pvr_vertex_t v={j==3?PVR_CMD_VERTEX_EOL:PVR_CMD_VERTEX,xy[j][0],xy[j][1],65536.f,0,0,argb,0};pvr_prim(&v,sizeof v);}
   dc_level_fade_last=argb;}
  ++dc_level_fade_frames;
  return 1;
}
