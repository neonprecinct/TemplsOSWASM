"""Compile V5.03's sample home directory from its own mounted sources."""

import re
import distrojobs

BASE = "Demo/AcctExample/"
KEYS = BASE+"HomeKeyPlugIns.HC"
MISC = BASE+"TOS/TOSMisc.HC"


def endpoints(raw):
    # The public ISO omits a terminator between consecutive declarations.
    # The definitions themselves are in supplemental files, not the CD.
    end = "\nextern U0 GodWordBatch("
    assert raw.count(end) == 1
    return raw.replace(end, ";"+end).replace("\nextern ", "\nimport ")


def startup(raw):
    # Reloading the example must not erase user screenshots.
    cleanup='DelTree("::/Tmp/ScrnShots");'
    assert raw.count(cleanup)==1
    return raw.replace(cleanup,'if (!IsDir("::/Tmp/ScrnShots"))')


def account(raw):
    # This copy of MakeHome lives outside /Home. Its private ~/ includes
    # refer to siblings of this example. Retain the other absolute paths.
    assert raw.count('#include "~/') == 5
    return raw.replace('#include "~/', '#include "/'+BASE)


def register(ports, items, source_body):
    def mounted(path, raw):
        lines = raw.split("\n")
        for f in items:
            if f.kind != "HolyC" or f.path != path:
                continue
            original = f.head+"\n"+f.body
            start = f.line-1
            stop = start+original.count("\n")+1
            block = "\n".join(lines[start:stop])
            assert block.startswith(original), f.name
            tail = block[len(original):]
            assert not tail or tail == " "+f.name+";", f.name
            if f.name in ("DistroPrep","DelScrnShots"):
                # The host-side archive filters stage the copy in a new
                # data image. Audio recording writes a fresh AU file. Neither
                # should expose the old drive cleanup helpers at the prompt.
                lines[start:stop] = [""]*(stop-start)
                continue
            head = f.head
            if path == distrojobs.TOS and f.name in distrojobs.PREP:
                head = head.replace("U0 ", "U8 *", 1)
            body = source_body(f)
            if body == f.body and head == f.head:
                continue
            extra = body.count("\n")-f.body.count("\n")
            if extra > 0:
                body = re.sub(r"(?<=[;{}])\n[ \t]*", " ", body, count=extra)
            content = (head+"\n"+body).split("\n")
            pad = stop-start-len(content)
            assert pad>=0, (f.name,pad)
            lines[start:stop] = content+[""]*pad
            lines[stop-1] += tail
        if path == MISC:
            assert not lines[1]
            lines[1] = "#define TOS_MISC_LOADED 1"
        if path == KEYS:
            # The example's frame-grabber shortcuts use the recorder
            # defined by TOSMisc. MakeTOS has already included it in a
            # complete MakeHome. A detached include needs the recorder too.
            lines[:3] = ["#ifndef TOS_MISC_LOADED", '#include "/'+MISC+'"', "#endif"]
        return "\n".join(lines)

    ports[BASE+"HomeSys.HC"] = startup
    ports[BASE+"MakeHome.HC"] = account
    ports[BASE+"TOS/TOSExt.HC"] = endpoints
    for path in (KEYS, MISC, distrojobs.TOS, BASE+"TOS/TOSCfg.HC"):
        ports[path] = lambda raw, path=path: mounted(path,raw)


def map_loader(text):
    # MapFileLoad serves both the example and the default Home startup.
    # V5.03 maps hold a DolDoc LK table followed by binary debug records.
    # Import only the textual file links for this task's unbound symbols.
    # Preserve existing Wasm source links and leave the binary suffix alone.
    begin=text.index("ptr=tmph->src_link;")
    end=text.index("doc_e->aux_str=NULL;",begin)
    drive=text[begin:end].strip().replace("if (ptr[0]", "if (ptr && ptr[0]")
    lookup="HashSingleTableFind(st,Fs->hash_table,HTG_SRC_SYM)"
    assert lookup in text and "MStrUtil(doc_e->tag,SUF_REM_TRAILING)" in text
    return r'''{
  U8 *st,*ptr,*name=ExtDft(filename,"MAP.Z"),*body,*line,*link,*stop,*tail;
  CHashSrcSym *tmph;
  body=FileRead(name);
  Free(name);
  if (!body) return;
  line=body;
  while (line && *line) {
    if (stop=StrFirstOcc(line,"\n")) *stop++=0;
    if (!StrNCmp(line,"$$LK,\"",5) && (link=StrMatch("\",A=\"FL:",line+5))) {
      *link=0;
      link+=5;
      if ((tail=StrFirstOcc(link,"\"")) && tail>link+3) {
        *tail=0;
        st=MStrUtil(line+5,SUF_REM_TRAILING);
        if (st && *st && (tmph='''+lookup+r''') &&
              MSize(tmph)>=sizeof(CHashSrcSym) && !tmph->src_link) {
          tmph->src_link=StrNew(link);
          '''+drive+'''
        }
        Free(st);
      }
    }
    line=stop;
  }
  Free(body);
}'''
