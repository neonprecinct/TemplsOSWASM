"""Compile the original fixed-size Talons loops with typed grid parameters.

The general compiler emits checked service calls for each HolyC subscript.
Here the grid size is known, the loops have fixed bounds, and the initial
range checks cover the entire call. Only the original guest file opts in.
"""

import re


def lower(fn, src, save):
    name = "Demo/Games/Talons"
    text = src(name)
    constants = ("MAP_WIDTH", "MAP_HEIGHT", "MAP_SCALE", "WATER_ELEVATION")
    defines = [
        re.search(r"(?m)^#define " + c + r"\s+(\d+)$", text)[0] for c in constants
    ]
    # EDTransform uses a signed 32.32 camera matrix and divides by
    # camera depth. Split it at the divide so a whole face can be clipped
    # in camera space instead of projecting points behind the eye.
    transform = fn(name, "EDTransform")
    camera = transform.split("if (zz>0)", 1)[0].replace(
        "EDTransform", "terrainCamera"
    ).replace("dc->r", "gxMeta(dc)->r")
    projection = transform.split("if (zz>0) {", 1)[1].split("} else", 1)[0]
    projection = projection.replace("dc->", "gxMeta(dc)->")
    scale = re.search(r"(?m)^#define DISPLAY_SCALE\s+(\d+)$", text)[1]
    save("terrainprojection", f"""#define DISPLAY_SCALE {scale}
static {camera}}}
static void terrainScreen(CDC *dc,F64 *x,F64 *y,F64 zz) {{{projection}}}
""")
    vectors = """
typedef struct __attribute__((packed)) { double x,y,z; } TerrainVector;
typedef struct __attribute__((packed)) { I16 v; } TerrainHeight;
typedef TerrainHeight Elevations[MAP_HEIGHT][MAP_WIDTH];
typedef TerrainVector Normals[MAP_HEIGHT][MAP_WIDTH];
static double terrainDot(const TerrainVector *v) {
  return v->x*v->x+v->y*v->y+v->z*v->z;
}
static void terrainUnit(TerrainVector *v) {
  double n=__builtin_sqrt(terrainDot(v));
  if (n) { v->x/=n;v->y/=n;v->z/=n; }
}
static TerrainVector *terrainSub(TerrainVector *out,const TerrainVector *a,const TerrainVector *b) {
  *out=(TerrainVector){a->x-b->x,a->y-b->y,a->z-b->z};
  return out;
}
"""
    functions = [
        fn(name, n) for n in ("InitElevations", "CalcNormals", "TestSameSlope")
    ]
    params = [
        "I16 (*elevations)[MAP_WIDTH]",
        "TerrainVector (*normals)[MAP_WIDTH], const I16 (*elevations)[MAP_WIDTH]",
        "TerrainVector (*normals)[MAP_WIDTH], ",
    ]
    calls = [
        "PortElevate(&elevations[0][0]);",
        "PortNormals(&normals[0][0],&elevations[0][0]);",
        "return PortSlope(&normals[0][0],x,y,w,h);",
    ]
    parts = defines + [vectors]
    replacements = []
    for i, (original, signature, call) in enumerate(zip(functions, params, calls)):
        # Keep source coordinates and the DolDoc binary records unchanged.
        begin = text.index(original) + original.index("{") + 1
        end = text.index(original) + len(original) - 1
        assert len(call) < end - begin and end < 20505
        replacements.append(f'  terrainCall(source+{begin},{end-begin},"{call}");')
        code = "static " + original.replace("(", "(" + signature, 1)
        code = code.replace("CD3", "TerrainVector").replace("D3Unit", "terrainUnit")
        code = code.replace("D3NormSqr", "terrainDot").replace("D3Sub", "terrainSub")
        code = code.replace("RandU32", "RandU32()").replace("RandU16", "RandU16()")
        code = code.replace("U16_MAX", "65535").replace(
            "sizeof(elevations)", "sizeof(Elevations)"
        )
        code = (
            code.replace("U0 InitElevations", "U0 terrainElevate")
            .replace("U0 CalcNormals", "U0 terrainNormals")
            .replace("Bool TestSameSlope", "Bool terrainSlope")
        )
        parts.append(code)
    # MPDrawIt is budgeted by cnts.jiffies even when the browser is too
    # busy to repaint. Every invocation starts with a fresh depth buffer,
    # so neither the previous desktop repaint number nor a small previous
    # pixel count is a reason to omit a panel from this buffer.
    def adapt(start, stop, replacement):
        begin = text.index(start, text.index("U0 MPDrawIt("))
        end = text.index(stop, begin)
        assert len(replacement) + text.count("\n", begin, end) <= end - begin < 20505 - begin
        replacements.append(f'  terrainCall(source+{begin},{end-begin},"{replacement}");')

    adapt("winmgr.updates&65535", ",strip_width", "cnts.jiffies&65535")
    # The refinement adds an inverse-rotated pixel delta to map cell
    # indices. Convert world units to cells as for the initial xx and yy.
    step = defines[constants.index("MAP_SCALE")].split()[-1]
    adapt("    xx+=x3;", "  if (Gs->num&1)", f"xx+=x3/{step}; yy+=y3/{step}; }}")
    # MPDrawIt visits many identical cells. Batch only the strip's grid
    # lookups and duplicate checks, leaving the signed step, polygon draw,
    # sprite walk and original frame deadline in the mounted procedure.
    # The first two words are height and update, followed by at most
    # 1024 panel addresses. Reuse the original no-longer-needed x1h/y1h.
    adapt("xh2,x1h,y1h,", "x1wa,y1wa", "xh2,q[1026],")
    adapt("    x1h=x1wa;", "dc->color=tmpp->color", (
        "q[0]=strip_height;q[1]=update;"
        "dd=PortTerrainStrip(&panels[0][0],x1wa,y1wa,xh,yh,q);"
        "h_on_map=dd>=0;"
        "for(j=0;j<dd && cnts.jiffies<update_jiffy_limit;j++){tmpp=q[j+2];"
    ))
    adapt("} else\n\t    tmpp->cnt++;", "tmpo=tmpp->next_obj;", "")
    adapt("\n\t}\n\th_on_map=TRUE;", "    if (h_on_map)", "}")
    parts.append("""
// Original half-step grid scan, MPDrawIt in Demo/Games/Talons.HC.
// 8-byte Panel* cells and the U16 update at Panel+24 are the V5.03
// packed layouts. No pointer or cached grid survives the call.
static U64 getWorld(U8 *,int);
static void putWorld(U8 *,U64,int);
static I64 terrainStrip(I64 grid,U64 x1h,U64 y1h,U64 xh,U64 yh,I64 row) {
  U8 *base=checked(grid,MAP_WIDTH*MAP_HEIGHT*8,0);
  U8 *q=checked(row,1026*8,1);
  if (!base || !q) return -1;
  U64 height=getWorld(q,8),update=getWorld(q+8,8);
  if (height>1024 || update>65535) { memoryFault=1; return -1; }
  I64 count=-1;
  for (int j=0;j<height;j++,x1h+=xh,y1h+=yh) {
    U64 x1=x1h>>8,y1=y1h>>8;
    if (x1>=MAP_WIDTH || y1>=MAP_HEIGHT) {
      if (count>=0) break;
      continue;
    }
    if (count<0) count=0;
    I64 p=getWorld(base+(y1*MAP_WIDTH+x1)*8,8);
    if (!p) continue;
    U8 *panel=checked(p,48,1);
    if (!panel) return -1;
    if (getWorld(panel+24,2)==update) continue;
    putWorld(panel+24,update,2);
    putWorld(q+(2+count++)*8,p,8);
  }
  return count;
}

static I64 terrainService(I64 id,I64 a,I64 b,I64 c,I64 d,I64 e) {
  if (id==PORT_ELEVATE) {
    U8 *z=checked(a,sizeof(Elevations),1);
    if (z && !(a&1)) terrainElevate((I16 (*)[MAP_WIDTH])z);
    else memoryFault=1;
    return 0;
  }
  if (id==PORT_SLOPE) {
    // Empty rectangles preserve the V5.03 vacuous comparison. Reject
    // overflowing coordinates before any pointer arithmetic in C.
    if ((U64)b>=MAP_WIDTH || (U64)c>=MAP_HEIGHT || d<0 || e<0 ||
        d>=MAP_WIDTH-b || e>=MAP_HEIGHT-c) return 0;
    U8 *n=checked(a,sizeof(Normals),0);
    return n && terrainSlope((TerrainVector (*)[MAP_WIDTH])n,b,c,d,e);
  }
  U8 *n=checked(a,sizeof(Normals),1),*z=checked(b,sizeof(Elevations),0);
  if (!n || !z || (b&1) || (a<b+sizeof(Elevations) && b<a+sizeof(Normals))) {
    memoryFault=1;
    return 0;
  }
  terrainNormals((TerrainVector (*)[MAP_WIDTH])n,(const I16 (*)[MAP_WIDTH])z);
  return 0;
}
""")
    save("terrain", "\n".join(parts + ["#undef " + c for c in constants]))
    save("terraincalls", "\n".join(replacements) + "\n")
