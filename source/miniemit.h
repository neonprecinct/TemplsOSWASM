// Bounded output stream for direct scalar Wasm emitters. The HolyC parser
// chooses each instruction and can backtrack to an earlier instruction
// boundary. Only compiler-owned bytes can become an executable Call handle.
static I64 scalarEmit(U64 cursor,I64 opcode,U64 value) {
  static struct {
    CTask *owner;
    U32 base;
    int section, end, budget, marker;
    int depth[513];
    U8 body[512];
  } out;
  if (!opcode) {
    if (!cursor || cursor>0xffffffffU || MSize((U8 *)(U32)cursor)!=sizeof out.body) return 0;
    out.owner=Fs;
    out.base=cursor;
    out.budget=4096;
    out.section=scalarHeader(1,1,0);
    out.marker=numericFaultByte;
    out.end=pos;
    memcpy(out.body,code,pos);
    memset(out.depth,255,sizeof out.depth);
    out.depth[pos]=0;
    return cursor+pos;
  }
  if (out.owner!=Fs || out.budget<=0 || !out.base ||
      MSize((U8 *)out.base)!=sizeof out.body) return 0;
  out.budget--;
  if (opcode==256) {
    if (cursor!=out.base || value!=cursor+out.end || out.depth[out.end]!=-2) return 0;
    out.owner=NULL;
    memcpy(code,out.body,out.end);
    pos=out.end-1;
    scalarEndModule(out.section);
    memcpy((U8 *)out.base,code,pos);
    I64 address=saveModule(pos,RT_I64,0,-1,0);
    ExpressionModule *m=expressionAt(address);
    if (!m) return 0;
    m->faultByte=out.marker;
    return address;
  }
  U64 start=cursor-out.base;
  if (start>=sizeof out.body || start>out.end || out.depth[start]<0) return 0;
  int depth=out.depth[start];
  pos=start;
  switch (opcode) {
  case 0x42:
    numericInt(value);
    depth++;
    break;
  case 0x7c: case 0x7d: case 0x7e: case 0x7f:
    if (depth<2) return 0;
    if (opcode==0x7f) numericDivision(IC_DIV,0);
    else code[pos++]=opcode;
    depth--;
    break;
  case 0x0b:
    // PrsTerm may peek at EOF before pending operators are emitted.
    // Only an end with exactly one result permits finalization.
    code[pos++]=opcode;
    depth=depth==1 ? -2 : -1;
    break;
  default:return 0;
  }
  if (pos>sizeof out.body) return 0;
  if (start<out.end)
    memset(out.depth+start+1,255,(out.end-start)*sizeof out.depth[0]);
  memcpy(out.body+start,code+start,pos-start);
  out.depth[pos]=depth;
  out.end=pos;
  return out.base+pos;
}
