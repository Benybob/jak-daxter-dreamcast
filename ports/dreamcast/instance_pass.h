/* Instanced TIE/shrub pass over a DCI1 package (AI-assisted), ISC.
 *
 * DCI1 (prototype_geometry.py): 'DCI1', prototype count, instance count; then
 * per prototype vertex count, index count, first vertex, first index, material,
 * a 32-byte name; then 24-byte vertices (float xyz meters in the prototype frame,
 * float uv, ARGB8888); u16 indices, three a triangle, padded to 4 bytes; and 52-byte instances (u16
 * prototype, u16 pad, a 3x4 float matrix: rows 0-2 then the translation, meters).
 * world = x row0 + y row1 + z row2 + translation.
 *
 * DCI2 (tie_lods.py) adds TIE's lower LODs: 'DCI2', prototype, geometry and
 * instance counts; the geometry table (DCI1 prototype records); a prototype table
 * of u16 geometry per LOD 0-3 (0xffff none, LOD 0 set) and float near, mid and far
 * planes (meters), and u8 extra geometries per LOD (LOD n draws geometry[n] and
 * the count[n] after it, one per material); then vertices, indices and instances
 * as DCI1. An
 * instance draws LOD n where n counts the planes p with d2 > p*p (d2 the draw
 * rule's squared horizontal distance from the camera target), stepped down to the
 * nearest geometry that exists. A DCI1 package is one LOD a prototype.
 *
 * DCI3 is DCI2 with 16-byte vertices: a quantization record a geometry (float
 * centre x, y, z, scale) after the prototype table, then s16 x, y, z (centre +
 * q * scale), s16 u, v (1/2048), u16 0, ARGB8888.
 *
 * DCI4 (--palette-lighting, AI-assisted, ISC) is DCI3 with the u16 pad a
 * lighting slot. After aligned indices and before the 52-byte instances:
 * 'DCP4', u32 extension bytes, resident bytes, instance count; per prototype
 * u32 slots, palette entries; per geometry u32 palette offset (extension
 * relative), entries, slots, index width (1 if entries<=256, else 2); RGB888
 * u32 palettes (high byte zero); then u32 table offset per instance and
 * 4-byte-aligned deduplicated slot tables. Resident bytes ends the palettes.
 * Cell splitting removes offsets/tables from the package (count=0). Each
 * cells/IX_IZ.dci is 'DCL4', u32 file bytes, record count, reserved zero;
 * 56-byte records (52-byte instance, original-index pad, u32 absolute file
 * table offset), then aligned deduplicated slot tables. Width/length come
 * from the prototype. All indices, slots and ranges are checked before use.
 * Static COLOR_0 RGB only; donor alpha stays per vertex. Unmatched corners
 * use donor RGB; lower LODs transfer the nearest LOD-0 slot, as before.
 * FLY_PALETTE_LIGHTING opts the flythrough into the palette API below;
 * default draws continue using vertex ARGB without allocation. */
#ifndef DC_INSTANCE_PASS_H
#define DC_INSTANCE_PASS_H
#include <stddef.h>
#include <stdint.h>

typedef struct {uint32_t verts,indices,first_vert,first_index,material;char name[32];} dc_instance_proto;
typedef struct {float x,y,z,u,v;uint32_t argb;} dc_instance_vertex;
typedef struct {int16_t x,y,z,u,v;uint16_t pad;uint32_t argb;} dc_instance_cvertex;
typedef struct {uint16_t proto,pad;float m[12];} dc_instance;
typedef struct {uint16_t geometry[4];float plane[3];uint8_t count[4];} dc_instance_lod;
typedef struct {
 const dc_instance_proto *protos;const dc_instance_vertex *verts;const uint16_t *indices;const dc_instance *instances;
 uint32_t proto_count,instance_count,vert_count,index_count,max_proto_verts;
 const dc_instance_lod *lods;uint32_t lod_count; /* DCI2: lods[lod_count] index protos (the geometries); DCI1: NULL */
 const float (*bounds)[4]; /* NULL from open; dc_instance_bounds' spheres, set by the caller to cull */
 const dc_instance_cvertex *cverts;const float (*quant)[4]; /* DCI3 (verts NULL); otherwise NULL */
} dc_instance_package;

typedef struct {uint32_t slots,entries;} dc_instance_palette_proto;
typedef struct {uint32_t offset,entries,slots,width;} dc_instance_palette_geometry;
typedef struct {
 const unsigned char *data;uint32_t size,resident,count,proto_count,geometry_count;
 const dc_instance_palette_proto *protos;
 const dc_instance_palette_geometry *geometries;
 const unsigned char **tables; /* cell owner, in the current record order */
} dc_instance_palette;
/* Validates DCI4 and its palette extension; outputs unchanged on failure. */
const char *dc_instance_palette_open(const void *,size_t,dc_instance_package *,dc_instance_palette *);
const char *dc_instance_palette_table(const dc_instance_palette *,uint32_t proto,const void *,size_t);
/* Lookup arguments belong to a validated package/table kept alive by caller. */
uint32_t dc_instance_palette_colour(const dc_instance_package *,const dc_instance_palette *,
                                  const unsigned char *table,uint32_t geometry,uint32_t vertex);
/* One active draw context, borrowed until unbound (NULL,NULL); no allocation. */
void dc_instance_palette_bind(const dc_instance_package *,const dc_instance_palette *);

/* Validates a whole package in place (4-byte aligned, the caller keeps it alive):
 * sizes add up exactly, every prototype's vertex and index ranges lie inside the
 * arrays, its index count is a multiple of three, every index names one of its
 * own vertices, every instance names a prototype, and every float is finite.
 * Returns NULL and fills out, or a reason with out unchanged. */
const char *dc_instance_package_open(const void *data,size_t size,dc_instance_package *out);

/* lod_bias: the LOD planes are divided by it (0 or 1: the package's own planes). */
/* sized_distance (AI-assisted): when above 0, an instance is also skipped when
 * every LOD-0 geometry's bounding sphere lies wholly past it, horizontally from
 * the target; draw_distance (the origin's) still bounds the cells. */
typedef struct {float tx,ty,tz,yaw,pitch,distance,draw_distance,lod_bias,sized_distance;} dc_instance_camera;
typedef struct {uint32_t instances,drawn_instances,triangles,submitted,near_clipped,culled,invalid,lod_instances[4],
 sphere_culled,back_faces;} dc_instance_stats;

/* The camera of render_world_view.c (dc_render_world_prepare): a point's offset
 * from the target, rotated by yaw and pitch and scaled by DC_RENDER_WORLD_SCALE,
 * pushed distance along view z. basis is three rows of three, then the z offset.
 * Exposed for host tests. */
void dc_instance_view(const dc_instance_camera *,float basis[10]);
void dc_instance_to_view(const float basis[10],const dc_instance_camera *,const float world[3],float view[3]);
/* The geometry (an index into protos) and LOD an instance draws at squared
 * horizontal distance d2; for DCI1 the instance's own prototype at LOD 0. */
uint32_t dc_instance_geometry(const dc_instance_package *,const dc_instance *,float d2,unsigned *lod);
/* Each geometry's bounding sphere in its prototype frame: centre of its vertex
 * bounds and the farthest vertex's distance, out[proto_count] (x, y, z, r).
 * With pkg->bounds pointing at them, the draws skip a geometry whose sphere,
 * under the instance matrix (radius times the largest row length) and the
 * camera, lies wholly behind the near plane or outside one of the viewport's
 * four planes; its triangles still count as visited, the geometry in
 * sphere_culled. */
void dc_instance_bounds(const dc_instance_package *,float (*out)[4]);
/* A vertex of a geometry (k counts from its first) as floats, any format. */
void dc_instance_vertex_get(const dc_instance_package *,uint32_t geometry,uint32_t k,float xyzuv[5],uint32_t *argb);
/* The sphere test itself: centre in view space, radius in view units. */
int dc_instance_sphere_outside(const float centre[3],float radius);
/* As dc_instance_geometry, also giving how many geometries the LOD runs to. */
uint32_t dc_instance_run(const dc_instance_package *,const dc_instance *,float d2,unsigned *lod,unsigned *count);

#ifdef _arch_dreamcast
/* Draws every instance whose translation lies within the camera's draw distance
 * (horizontally, meters) into the open PVR_LIST_OP_POLY list as untextured,
 * double-sided Gouraud triangles in the package's vertex colours: each instance's
 * prototype goes to view space once, then each triangle is clipped to the near
 * plane and viewport by dc_render_clip_viewport and projected as render_base.c
 * does (x=320+390x/z, y=260-390y/z). scratch holds max_proto_verts view-space
 * vertices. Returns 0 on invalid arguments or an invalid clip. */
int dc_instance_draw(const dc_instance_package *,const dc_instance_camera *,float (*scratch)[3],
                     dc_instance_stats *);
/* A material's PVR header and list for the textured draw (header NULL: none);
 * single_sided culls its triangles that face away after projection, as the
 * terrain's base pass does for materials that are not double-sided. */
typedef struct {const void *header;uint32_t list,single_sided;} dc_instance_material;
/* The textured draw: geometries whose material (an index into materials) has a
 * header in this list are drawn with it and their UVs; a geometry whose material
 * has none is drawn untextured in the opaque list. Instance and LOD counts are
 * taken on the PVR_LIST_OP_POLY call only, triangles on every call, so one
 * opaque and one punch-through call count each instance once and each triangle
 * once. Back faces count as culled. */
int dc_instance_draw_list(const dc_instance_package *,const dc_instance_camera *,float (*scratch)[3],
                          dc_instance_stats *,int list,const dc_instance_material *materials,uint32_t material_count);
#endif
#endif
