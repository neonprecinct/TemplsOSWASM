"""Expose the lowered V5.03 lexer's public state through HolyC's packed ABI."""

import json
from layouts import extract_layouts


def lexerapi_generate():
    lays, constants = extract_layouts()
    lines = []
    for tag, key in (
        ("PS", "CPrsStk"),
        ("COC", "CCodeCtrl"),
        ("CC", "CCmpCtrl"),
        ("LF", "CLexFile"),
        ("HTC", "CLexHashTableContext"),
        ("FUN", "CHashFun"),
        ("CM", "CCodeMisc"),
        ("ARG", "CICArg"),
    ):
        lines.append(f'#define LA_{tag}_SIZE {lays[key]["size"]}')
        lines.extend(
            f'#define LA_{tag}_{name} {field["offset"]}'
            for name, field in lays[key]["fields"].items()
        )
    lines.extend(
        f"#define LA_{key} {value}ULL"
        for key, value in constants.items()
        if key.startswith("CCF_")
    )
    lines.append(f"#define LA_IC_SIZE {lays['CIntermediateCode']['size']}")

    for key in ("CMT_LABEL", "CMT_STR_CONST", "CMT_JMP_TABLE", "MLF_DFT_AVAILABLE", "MLF_LASTCLASS", "MLF_STATIC", "MDF_IMM", "MDF_REG", "MDF_STK", "MDF_SIB", "ICf_DONT_PUSH_FLOAT0", "ICF_CODE_FINAL", "IC_BODY_SIZE", "ICF_USE_INT", "ICF_USE_F64", "ICF_USE_UNSIGNED", "ICF_BY_VAL", "ICF_LOCK", "ICF_RES_NOT_USED", "CMP_TEMPLATE_SQR", "ICF_ALT_TEMPLATE", "ICF_PUSH_CMP", "ICF_POP_CMP", "CMPF_PRS_SEMICOLON", "INVALID_PTR"):
        lines.append(f"#define LA_{key} {constants[key]}ULL")
    # Keep the V5.03 scan loop and the single-character putback. Replace the
    # growable byte queue with scratch storage capped at the input arena size.
    body = fn("Compiler/Lex", "LexFirstRem")
    body = body.replace("LexFirstRem(", "laFirstRem(").replace(
        "U8 *marker,I64 _len=NULL", "char *marker,I64 *_len"
    )
    body = body.replace(
        "CQueVectU8 *tmpv=QueVectU8New;",
        "U8 *tmpv=MAlloc(65536,NULL); if(!tmpv)return NULL;",
    )
    body = body.replace("QueVectU8Put(tmpv,len++,i);", "tmpv[len++]=i;")
    body = body.replace(
        "Bts(&cc->flags,CCf_USE_LAST_U16);", "cc->flags|=CCF_USE_LAST_U16;"
    )
    body = body.replace(
        "MAlloc(len+1);", "MAlloc(len+1,NULL); if(!res){Free(tmpv);return NULL;}"
    )
    body = body.replace("QueVectU8Get(tmpv,i)", "tmpv[i]").replace(
        "QueVectU8Del(tmpv)", "Free(tmpv)"
    )
    save("lexerapi", "\n".join(lines) + "\nstatic " + body + "\n")
    Path("lexerapi-ports.json").write_text(
        json.dumps({"Compiler/Lex": "LexFirstRem"}, indent=2) + "\n"
    )


lexerapi_generate()
