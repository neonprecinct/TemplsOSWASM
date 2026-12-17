"""Mounted V5.03 exception queues and task-local software events."""


def register(ports, items, source_body):
    def mounted(path, raw):
        # Keep the original file on disk and all public functions at their
        # source lines. Machine frame access has no Wasm implementation.
        assert raw.startswith("asm {\n")
        lines = raw.splitlines(keepends=True)
        assert len(lines) == raw.count("\n")
        if path == "Kernel/KExcept.HC":
            end = raw.index("_extern _TEST_EXCEPT")
            first = raw[:end].count("\n")
            lines[:first] = ["\n"] * first
            # Test/Take are typed lexical transfers. Save uses a checked
            # Wasm caller snapshot in the existing eight-word payload.
            assert raw.count("_extern ")==3 and raw.count("U0 SaveExceptRegs(CExcept *t);")==1
            for i, line in enumerate(lines):
                if line.startswith("_extern "):
                    lines[i] = "import " + line.split(" ", 2)[2]
            # Wasm exception transfers have lexical targets. The old
            # private stack layout is unused. Keep both #exe options.
            start = raw.index("class CTryStk")
            stop = raw.index("U0 SysTry(")
            first = raw[:start].count("\n")
            last = raw[:stop].count("\n")
            lines[first:last] = ["\n"] * (last-first)
        else:
            first = raw[:raw.index("U8 *IntEntryGet(")].count("\n")
            lines[:first] = ["\n"] * first
        for f in items:
            if f.path != path or f.kind != "HolyC":
                continue
            first = f.line-1
            last = first + f.head.count("\n") + f.body.count("\n") + 2
            assert "".join(lines[first:last]) == f.head+"\n"+f.body+"\n", f.name
            head = f.head.removeprefix("interrupt ")
            if f.name in ("IntsInit","IntNop","IntInit1","IntInit2"):
                # The linked kernel installed the reserved handlers once.
                # An include must not replace any of them.
                source = "extern " + head + ";"
            else:
                body = source_body(f)
                if f.name == "IntEntrySet":
                    # PortKernelHook belongs to boot alone. The browser also
                    # checks owner, callback arity, lifetime and slot bounds.
                    body = body.replace("{PortKernelHook(irq,fp);return NULL;}", "return NULL;")
                if f.name == "SysUntry":
                    body = body.replace("return;\n  QueRem(", "return;QueRem(")
                source = head + "\n" + body
            padding = last-first-source.count("\n")
            assert padding >= 1, (f.name, padding)
            lines[first:last] = (source+"\n"*padding).splitlines(keepends=True)
        text = "".join(lines)
        assert text.count("\n") == raw.count("\n")
        for token in ("PortKernelHook", "dev.idt", "OutU8(", "asm {", "GetRBP", "SetRBP"):
            assert token not in text
        return text

    for path in ("Kernel/KExcept.HC", "Kernel/KInts.HC"):
        ports[path] = lambda raw, path=path: mounted(path,raw)
