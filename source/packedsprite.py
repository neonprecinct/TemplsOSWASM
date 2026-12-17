"""Publish Sprite's terminal image after its original DolDoc insertion."""


def adapt(raw):
    # The live terminal retains pixels beside the editable CDoc entries.
    # Evaluate the mounted HolyC SpriteExtents and Sprite3 against a private
    # indexed CDC. The host only retains the finished, transparent picture.
    old="""  if (doc=DocPut)
    return DocSprite(doc,elems,fmt);"""
    assert raw.count(old)==1
    present="""if (doc=DocPut) {
        if (!PortFrame(5,elems))return NULL;
        CDocEntry *entry=DocSprite(doc,elems,fmt);
        if (!entry)return NULL;
        if (*elems==SPT_BITMAP && PortFrame(7,elems))return entry;
        I64 left=0,top=0;
        SpriteExtents(elems,&left,,&top);
        left=-ClampI64(left,-16384,0);
        top=-ClampI64(top,-16384,0);
        CDC *surface=DCNew(GR_WIDTH,GR_HEIGHT);
        if (surface) {
          DCFill(surface);
          Sprite3(surface,left,top,0,elems);
          PortFrame(6,surface->body,left|(top<<16));
          DCDel(surface);
        }
        return entry;
      }"""
    code=raw.replace(old,"  "+" ".join(present.split())+"\n")
    assert code.count("\n")==raw.count("\n")
    return code
