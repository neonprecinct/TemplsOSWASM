"""Build V5.03 cursor masks from the same command list used by DocInit."""

from pathlib import Path
import re


def cursor_masks():
    # Fold DocInit's constant command masks at build time. Form traversal
    # excludes ordinary text even though TX has the TAG default.
    init = Path("T/Adam/DolDoc/DocInit.HC").read_text("latin1")
    commands = init.split('DefineLstLoad("ST_DOC_CMDS",')[1].split(");")[0]
    codes = re.findall(r"([A-Z]+)\\0", commands)
    defaults = init.split("  cc=CmpCtrlNew(")[1].split(",CCF_DONT_FREE_BUF")[0]
    tags = {
        cmd.split("+")[0]
        for cmd in "".join(re.findall(r'"([^"]+)"', defaults)).split(";")
        if "T" in cmd.split("+")[1:]
    }
    form = sum(
        1 << i
        for i, cmd in enumerate(codes)
        if cmd in tags and cmd != "TX" or cmd == "HX"
    )
    invis = init.split("doldoc.type_flags_nontag_invis[0]=", 1)[1].split(";", 1)[0]
    return form, invis
