/* PVR vertices written straight to the store queues (AI-assisted), ISC.
 * Needs <kos.h>. The caller has a list open. */
#ifndef DC_SQ_VERTEX_H
#define DC_SQ_VERTEX_H
/* One vertex to the store queue (AI-assisted): on the SH-4, eight
 * pre-decrement stores from the entry's end and its flush, where GCC built
 * each float field's address with a move and an add. */
static inline __attribute__((always_inline)) void sq_vertex(uint32_t sq,uint32_t flags,float x,float y,float z,float u,float v,uint32_t argb){
#if defined(__SH4__)||defined(__SH4_SINGLE__)||defined(__SH4_SINGLE_ONLY__)
 uint32_t *e=(uint32_t *)(sq+32u);
 __asm__ volatile("mov.l %1,@-%0\n\tmov.l %2,@-%0\n\tfmov.s %3,@-%0\n\tfmov.s %4,@-%0\n\tfmov.s %5,@-%0\n\tfmov.s %6,@-%0\n\tfmov.s %7,@-%0\n\tmov.l %8,@-%0\n\tpref @%0"
  :"+&r"(e):"r"(0u),"r"(argb),"f"(v),"f"(u),"f"(z),"f"(y),"f"(x),"r"(flags):"memory");
#else
 pvr_vertex_t *pv=(pvr_vertex_t *)sq;
 pv->flags=flags;pv->x=x;pv->y=y;pv->z=z;pv->u=u;pv->v=v;pv->argb=argb;pv->oargb=0;pvr_dr_commit(pv);
#endif
}
/* The same at a queue address that only goes up (AI-assisted): e is the end of
 * the vertex's 32 bytes and comes back as the next one's. Bit 5 still picks the
 * queue, and the caller keeps a batch inside the TA's 8 MB of address. */
static inline __attribute__((always_inline)) uint32_t sq_vertex_next(uint32_t e,uint32_t flags,float x,float y,float z,float u,float v,uint32_t argb){
#if defined(__SH4__)||defined(__SH4_SINGLE__)||defined(__SH4_SINGLE_ONLY__)
 __asm__ volatile("mov.l %1,@-%0\n\tmov.l %2,@-%0\n\tfmov.s %3,@-%0\n\tfmov.s %4,@-%0\n\tfmov.s %5,@-%0\n\tfmov.s %6,@-%0\n\tfmov.s %7,@-%0\n\tmov.l %8,@-%0\n\tpref @%0\n\tadd #64,%0"
  :"+&r"(e):"r"(0u),"r"(argb),"f"(v),"f"(u),"f"(z),"f"(y),"f"(x),"r"(flags):"memory");
 return e;
#else
 sq_vertex(e-32u,flags,x,y,z,u,v,argb);return e+32u;
#endif
}
#endif
