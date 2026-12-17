"""Synchronous, byte-matched V5.03 demos for the OSTestSuite peer."""

FILES = {"ClassMeta": "::/Demo/ClassMeta"}
EVIDENCE = {
    "ClassMeta": ["age:44 default:38", "color: default:4", "rank:3 default:3 Admiral",
                  "age:22 default:38 percentile: 54.20", "rank:2 default:5",
                  "serial_num: 55555 default:123456"]
}


TIMED = {"AsmAndC3":("::/Demo/Asm/AsmAndC3",[31]*3), "Balloon":("::/Demo/Graphics/Balloon",[40]*50), "MiniGrLib":("::/Demo/Lectures/MiniGrLib",[1500])}
TIMED.update({
    "PanText":("::/Demo/Graphics/PanText",[30]*62),
    "Primes":("::/Demo/MultiCore/Primes",[1]*64),
    "Palindrome":("::/Demo/MultiCore/Palindrome",[1]*60),
    "Magicpairs":("::/Demo/MagicPairs",[1]*245)
})
EVIDENCE.update({
    "Primes":["PrimeRange:100 PrimeCnt:25","PrimeRange:1,000,000 PrimeCnt:78,498","999907 999917 999931"],
    "Palindrome":["CPU00 Len:11 AMASAWASAMA","CPU00 Len:13 NOMANEVENAMON","Time:"],
    "Magicpairs":["48:75","573560:817479","Found:16 Time:"]
})
FILES.update({name:data[0] for name,data in TIMED.items()})
EVIDENCE["AsmAndC3"] = ["Meaning of life:42"]


def extra_file(label, path):
    return FILES.get(label) == path


def file_launch(launch):
    # The prompt's packedProgramInclude sends the entire directive to
    # ExePutS2 for packed metadata and callbacks. Do the same here, after
    # the parent's PortOriginal check, inside the child compiler context.
    return r'''    if(!StrCmp(name,"::/Demo/ClassMeta"))
      XTalkWait(task,"ExePutS2(\"#include \\\"%s\\\";\");\n",name);
    else
  ''' + launch
