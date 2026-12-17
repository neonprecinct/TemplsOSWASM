"""Recompile the portable KMisc routines against the live page clock and sound output."""

def mounted(raw, items, source_body):
    # The caller must use the same suspension paths and sound owner as the
    # scheduler. Keep those private services in the linked kernel.
    for f in items:
        if f.path!="Kernel/KMisc.HC" or f.kind!="HolyC":
            continue
        before=f.head+"\n"+f.body
        assert raw.count(before)==1, f.name
        if f.name in ("Sleep","SleepUntil","Snd"):
            after="extern "+f.head+";"
        else:
            body=source_body(f)
            if f.name=="IntCore0TimerHndlr":
                body=body.replace("  if (n==1) {\n", "  if (n==1) {")
            after=f.head+"\n"+body
            if f.name=="Busy":
                after=after.replace(chr(230)+"S","us")
        gap=before.count("\n")-after.count("\n")
        assert gap>=0, f.name
        raw=raw.replace(before, after+"\n"*gap)
    return raw
