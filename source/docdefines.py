"""Publish V5.03 document definitions that have meaning in the page."""

from pathlib import Path
import re

UNIT = "Adam/ADefine.HC"


def adapt(f, body):
    if f.path != UNIT or f.name != "LoadDocDefines":
        return body
    # Preserve the V5.03 version, age, source-line count, historical
    # minimum requirement, live heap and mapped spans, and timer rate.
    # The shared view is the real Mem32 arena. There is no physical
    # kernel or startup vector.
    names = ("OS_NAME_VERSION", "TEMPLEOS_AGE", "TEMPLEOS_LOC",
             "MEM_HEAP_BASE", "MEM_HEAP_LIMIT", "MEM_MIN_MEG",
             "UNCACHED_ALIAS", "MAPPED_SPACE_END", "JIFFY_HZ")
    lines = [re.search(r'DefinePrint\("DD_' + name + r'",[^;]*\);', body)[0]
             for name in names]
    return "{\n  " + "\n  ".join(lines) + "\n}"


def unit(quote):
    # An explicit #include repeats the ISO's call in the caller's task.
    # Use this route only for the exact mounted file, like the other units.
    data = Path("T", UNIT).read_bytes().decode("latin1")
    action = re.search(r"(?m)^LoadDocDefines;$", data)[0]
    fields = ("", "", "T:/"+UNIT, "T:/"+UNIT+".Z", data, action)
    with Path("sysunits.inc").open("a") as out:
        out.write("{" + ",".join(map(quote, fields)) + f",{len(data)},0,0,1" + "},\n")
