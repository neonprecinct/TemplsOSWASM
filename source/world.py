"""Generate the packed guest-visible subset of the system globals from KernelA."""

from pathlib import Path
import re


def compiler_metadata(layouts, constants, head):
    """Pack source table extensions omitted by the compact internal compiler."""
    source = Path("T/Compiler/CInit.HC").read_text("latin1")
    # The runtime already lowers arg_cnt, res_cnt, and type. Read the two
    # additional flags and the trailing name from the same V5.03 initializer.
    rows = re.findall(
        r'\{IS_\w+,\d+,IST_\w+,(TRUE|FALSE),(TRUE|FALSE),0,0,0,"(\w+)"\}',
        source,
    )
    assert len(rows) == constants["IC_ICS_NUM"]
    width = max(len(row[2]) for row in rows) + 1
    head.append(f" U8 cmp_names[IC_ICS_NUM][{width}];")
    name_len = layouts["CInternalType"]["fields"]["name"]["count"]
    head.append(f" U8 cmp_type_names[INTERNAL_TYPES_NUM][{name_len}];")
    gclass = layouts["CHashClass"]
    head.append(
        f" U8 cmp_types[INTERNAL_TYPES_NUM][PTR_STARS_NUM+1][{gclass['size']}];"
    )
    for prefix, typ in [("cc", "CHashClass"), ("ic", "CIntermediateCode")]:
        for name, field in layouts[typ]["fields"].items():
            head.append(f"#define OFF_meta_{prefix}_{name} {field['offset']}")
    head.append(f"#define GUEST_INTERNAL_FLAG {1 << constants['Cf_INTERNAL_TYPE']}")
    extra = [
        f"static const struct {{ U8 fpop,not_const; char name[{width}]; }} guestICMeta[]={{"
    ]
    for fpop, not_const, name in rows:
        extra.append(f' {{{fpop},{not_const},"{name}"}},')
    extra.append("};")
    masks = re.findall(
        r"cmp\.size_arg_mask\[(\d+)\]=(0x[0-9A-F]+);",
        Path("T/Compiler/AsmInit.HC").read_text("latin1"),
    )
    assert [int(i) for i, _ in masks] == [0, 1, 2, 4, 8]
    extra.append("static const U64 guestSizeMasks[9]={")
    extra += [f" [{i}]={mask}ULL," for i, mask in masks]
    extra.append("};")
    return extra


def emit(layouts, constants, ids, apps, cases):
    records = {
        "cmp": "CCmpGlbls",
        "uasm": "CUAsmGlbls",
        "doldoc": "CDolDocGlbls",
        "intermediate_code_table": "CIntermediateStruct",
        "internal_types_table": "CInternalType",
        "tasks": "CTask",
        "cpus": "CCPU",
        "semas": "CSema",
        "sys_progresses": "CProgress",
        "text": "CTextGlbls",
        "music": "CMusicGlbls",
        "cnts": "CCntsGlbls",
        "kbd": "CKbdStateGlbls",
        "scrncast": "CScrnCastGlbls",
        "god":"CGodGlbls",
        "ac":"CAutoCompleteGlbls",
        "acd":"CAutoCompleteDictGlbls",
        "keydev":"CKeyDevGlbls",
        "sys_clip_vertex_head":"CMeshEdVertex",
        "sys_clip_tri_head":"CMeshEdTri",
        "ms":"CMsStateGlbls",
        "ms_grid":"CGridGlbls",
        "ms_hard":"CMsHardStateGlbls",
        "ms_hard_last":"CMsHardStateGlbls",
        "ms_last":"CMsStateGlbls",
        "old_ms":"CMsStateGlbls",
        "sys_macro_head":"CJob",
        "winmgr": "CWinMgrGlbls",
        "dbg": "CDbgGlbls",
        "pageClock": "CDateStruct",
        "blkdev": "CBlkDevGlbls",
        "heap_views": "CHeapCtrl",
        "pool_view": "CBlkPool",
        "guest_drvs": "CDrv",
        "guest_bds": "CBlkDev",
    }
    n = {
        "internal_types_table": constants["INTERNAL_TYPES_NUM"],
        "intermediate_code_table": constants["IC_ICS_NUM"],
        "tasks": "TASK_SLOTS",
        "cpus": "SETH_CPUS",
        "heap_views": "HEAP_SLOTS",
        "guest_drvs": 26,
        "guest_bds": 26,
        "semas": constants["SEMA_SEMAS_NUM"],
        "sys_progresses": constants["PROGRESS_BARS_NUM"],
    }
    head = [
        f"#define GUEST_TASK_SIGNATURE {constants['TASK_SIGNATURE_VAL']}U",
        f"#define OFF_job_next_done {layouts['CJobCtrl']['fields']['next_done']['offset']}",
        f"#define OFF_job_ctrl_flags {layouts['CJobCtrl']['fields']['flags']['offset']}",
        f"#define OFF_job_master {layouts['CJob']['fields']['master_task']['offset']}",
        f"#define OFF_job_flags {layouts['CJob']['fields']['flags']['offset']}",
        f"#define JOB_BUSY_MASK (1ULL<<{constants['JOBCf_LOCKED']})",
        f"#define JOB_AUTO_FREE_MASK (1ULL<<{constants['JOBf_FREE_ON_COMPLETE']})",
        f"#define OFF_job_code {layouts['CJob']['fields']['job_code']['offset']}",
        f"#define JOB_FIRST_EXEC {constants['JOBT_EXE_STR']}",
        f"#define JOB_ITEM_SIZE {layouts['CJob']['size']}",
        "typedef struct {",
    ]
    for name, fld in layouts["CFile"]["fields"].items():
        head.append(f"#define OFF_file_{name} {fld['offset']}")
    head.append(f"#define GUEST_FILE_SIZE {layouts['CFile']['size']}")
    head.append(f"#define GUEST_HEAPLOG_ACTIVE {constants['SEMA_HEAPLOG_ACTIVE']}")
    ctrl = layouts["CCtrl"]
    head.append(f"#define GX_CTRL_SIZE {ctrl['size']}")
    for name in ("next", "type", "state", "flags", "win_task", "update_derived_vals", "left_click", "right_click", "wheel_chg", "draw_it", "left", "right", "top", "bottom"):
        head.append(f"#define GX_CTRL_{name} {ctrl['fields'][name]['offset']}")
    scroll = layouts["CWinScroll"]
    head.append(f"#define GX_SCROLL_SIZE {scroll['size']}")
    for name in ("min", "pos", "max"):
        head.append(f"#define GX_SCROLL_{name} {scroll['fields'][name]['offset']}")
    for name in ("CTRLF_SHOW", "CTRLF_CAPTURE_LEFT_MS", "CTRLF_CAPTURE_RIGHT_MS", "CTRLF_BORDER", "CTRLT_WIN_HSCROLL",
                 "CTRLT_WIN_VSCROLL", "WIF_SELF_GRAB_SCROLL", "DISPLAYf_NO_BORDER"):
        head.append(f"#define GX_{name} {constants[name]}")
    refs = []
    # The five V5.03 system extern slots hold checked Wasm callback
    # handles. Keep their original numbering in KernelA.HH.
    ext_names = ("WIN_TO_TOP", "WIN_FOCUS", "HEAPLOG_MALLOC", "HEAPLOG_FREE", "DBG_RESUME")
    assert len(ext_names) == constants["EXT_EXTS_NUM"]
    for name in ext_names:
        head.append(f"#define SYS_EXT_{name} {constants['EXT_'+name]}")
    head.append(f" U8 extern_slots[{len(ext_names)}][8];")
    refs.append(f'{{"ext",{ids["I64"]},{len(ext_names)},world.extern_slots[0]}},')
    for key, typ in records.items():
        record = layouts[typ]
        head.append(f" U8 {key}[{n.get(key,1)}][{record['size']}];")
        for name, f in record["fields"].items():
            head.append(f"#define OFF_{key}_{name} {f['offset']}")
        if key not in ("tasks", "cpus", "guest_drvs", "guest_bds", "heap_views", "pool_view"):
            name = "sys_semas" if key == "semas" else key
            refs.append(f'{{"{name}",{ids[typ]},{n.get(key,0)},&world.{key}[0][0]}},')
    head.append(f' U8 wm_timing[{layouts["CWinMgrTimingGlbls"]["size"]}];')
    head.append(' U8 sys_cur_submenu_entry[8];')
    refs.append(f'{{"sys_cur_submenu_entry",{ids["CMenuEntry"]}+PTR,0,world.sys_cur_submenu_entry}},')
    for typ in ("CMenu","CMenuEntry"):
        rec = layouts[typ]
        head.append(f'#define PM_SIZE_{typ} {rec["size"]}')
        for name, f in rec["fields"].items():
            head.append(f'#define PM_{typ}_{name} {f["offset"]}')
    # Adam/WallPaper.HC's packed globals, browser time sample and the IB
    # sprite referenced by both TermBttnNew and DrawTermBttn.
    import appglobals
    button = appglobals.attachments("Adam/WallPaper.HC")[1]
    head.append(f' U8 wall[8], wallData[{layouts["CWallPaperGlbls"]["size"]}];')
    head.append(f' U8 pageKey[19], pageFree[8], pageTerm[{len(button)}];')
    refs.append(f'{{"wall",{ids["CWallPaperGlbls"]}+PTR,0,world.wall}},')
    refs.append(f'{{"pageKey",{ids["U8"]},19,world.pageKey}},')
    refs.append(f'{{"pageFree",{ids["I64"]},0,world.pageFree}},')
    refs.append(f'{{"pageTerm",{ids["U8"]},{len(button)},world.pageTerm}},')
    for name in ("sys_code_bp","sys_data_bp"):
        head.append(f" U8 {name}[8];")
        refs.append(f'{{"{name}",{ids["CBlkPool"]}+PTR,0,world.{name}}},')
    # Publish the text-layer members at their packed CGrGlbls positions.
    # Other drawing fields use the browser device context.
    head.append(" U8 ac_line[512], ac_token[256];")
    gr = layouts["CGrGlbls"]
    head.append(f" U8 graphics_coords[{gr['size']}];")
    for name in ("pan_text_x", "pan_text_y", "hide_row", "hide_col", "scrn_zoom", "sx", "sy", "continuous_scroll"):
        field = gr["fields"][name]
        head.append(f"#define OFF_gr_{name} {field['offset']}")
        refs.append(f'{{"gr.{name}",{ids[field["type"]]},0,world.graphics_coords+{field["offset"]}}},')
    head.append(f"#define GX_PEN_COUNT {constants['GR_PEN_BRUSHES_NUM']}")
    for name in ("to_8_bits", "to_8_colors", "scrn_zoom_tables", "pen_brushes",
                 "collision_pen_brushes", "even_pen_brushes", "odd_pen_brushes"):
        field = gr["fields"][name]
        typ = ids[field["type"].removesuffix("*")]
        head.append(f"#define OFF_gr_{name} {field['offset']}")
        refs.append(f'{{"gr.{name}",{typ}+PTR,{field["count"]},world.graphics_coords+{field["offset"]}}},')
    n = constants["GR_PEN_BRUSHES_NUM"]
    for name in ("circle_lo", "circle_hi"):
        field = gr["fields"][name]
        assert field["type"]=="I8" and field["count"]==n*n
        head.append(f"#define OFF_gr_{name} {field['offset']}")
        refs.append('{"gr.%s",%d,%d,world.graphics_coords+%d,NULL,0,{2,{{%d,%d},{%d,1}}}},'
                    % (name,ids["I8"],n*n,field["offset"],n,n,n))
    # Global and inline sprite references in Adam/AMouse.HC point at
    # DolDoc resources kept byte-for-byte in the packed guest memory.
    hands = appglobals.attachments("Adam/AMouse.HC")
    offset = gr["fields"]["empty_sprite"]["offset"]
    head.append(f"#define OFF_gr_empty_sprite {offset}")
    refs.append(f'{{"gr.empty_sprite",{ids["U8"]}+PTR,0,world.graphics_coords+{offset}}},')
    for k, data in sorted(hands.items()):
        head.append(f" U8 grabImage{k}[{len(data)}];")
        refs.append(f'{{"grabImage{k}",{ids["U8"]},{len(data)},world.grabImage{k},"Adam/AMouse.HC"}},')
    # Single-click coordinates must survive a release and the timeout.
    head.append(f' U8 single_ms[{layouts["CD3I64"]["size"]}];')
    refs.append(f'{{"single_ms",{ids["CD3I64"]},0,world.single_ms,"Adam/WinMgr.HC"}},')
    from sysimage import callback_field

    for name in ("fp_final_scrn_update", "fp_draw_ms", "fp_draw_grab_ms", "fp_wall_paper"):
        field = gr["fields"][name]
        kind = callback_field(field, 0)
        assert kind
        head.append(f"#define OFF_gr_{name} {field['offset']}")
        refs.append(f'{{"gr.{name}",{kind},0,world.graphics_coords+{field["offset"]}}},')
        if name=="fp_wall_paper":
            # MakeGr also declares its own packed gr during a mounted
            # compile. Keep the callback shared with later display ticks.
            refs.append(f'{{"pageWallpaperHook",{kind},0,world.graphics_coords+{field["offset"]}}},')
    # Kernel/KGlbls.HC exports one-argument hooks installed by MakeDoc and CtrlsA.
    # The callback ABI represents a CDoc* result as an I64 address.
    hooks=Path("T/Kernel/KGlbls.HC").read_text("latin1")
    for name,result,arg in (("fp_getstr2","U8*","I64"), ("fp_doc_put","I64","CTask *"),
                            ("fp_update_ctrls","U0","CTask *")):
        kind=callback_field({"callback":(result,[arg]), "type":"U8*"},0)
        assert kind
        decl=re.search(r"\(\*"+name+r"\)\(([^)]*)\);",hooks)[1]
        if "=" in decl:
            assert decl.split("=")[1] in ("0","NULL")
            kind+=0x1000 # CB_ZERO_STEP in callbacks.h
        head.append(f" U8 {name}[8];")
        refs.append(f'{{"{name}",{kind},0,world.{name}}},')
    # The Adam-loaded wallpaper saves the previous callback for restoration.
    kind = callback_field(gr["fields"]["fp_wall_paper"], 0)
    head.append(" U8 old_wall_paper[8];")
    refs.append(f'{{"old_wall_paper",{kind},0,world.old_wall_paper}},')
    # FileMgr.HC saves the previous final callback in a function pointer
    # with the same packed HolyC signature as gr.fp_final_scrn_update.
    kind = callback_field(gr["fields"]["fp_final_scrn_update"], 0)
    head.append(" U8 fm_ms_str[8], fp_old_final_scrn_update[8];")
    refs.append(f'{{"fm_ms_str",{ids["U8"]}+PTR,0,world.fm_ms_str}},')
    refs.append(f'{{"fp_old_final_scrn_update",{kind},0,world.fp_old_final_scrn_update}},')
    screen_bits = gr["fields"]["win_uncovered_bitmap"]["offset"]
    head.append(f"#define OFF_gr_win_uncovered_bitmap {screen_bits}")
    head.append(" U8 sys_task_being_scrn_updated[8];")
    head.append(f' U8 saved_scroll[{layouts["CD3I64"]["size"]}];')
    refs.append(f'{{"gr.win_uncovered_bitmap",{ids["U8"]}+PTR,0,world.graphics_coords+{screen_bits}}},')
    refs.append(f'{{"sys_task_being_scrn_updated",{ids["CTask"]}+PTR,0,world.sys_task_being_scrn_updated}},')
    text_base = gr["fields"]["text_base"]["offset"]
    head.append(f"#define OFF_gr_text_base {text_base}")
    refs.append(f'{{"gr.text_base",{ids["U32"]}+PTR,0,world.graphics_coords+{text_base}}},')
    sprite_hash = gr["fields"]["sprite_hash"]["offset"]
    head.append(f"#define OFF_gr_sprite_hash {sprite_hash}")
    head.append(f"#define GX_SPHT_ELEM_CODE {constants['SPHT_ELEM_CODE']}")
    refs.append(f'{{"gr.sprite_hash",{ids["CHashTable"]}+PTR,0,world.graphics_coords+{sprite_hash}}},')
    # LexAttachDoc points at this zero word for non-text entries.
    assert re.search(r"\bU32\s+lex_zeros\s*=\s*0;", Path("T/Compiler/Lex.HC").read_text("latin1"))
    head.append(" U8 lex_zeros[4];")
    refs.append(f'{{"lex_zeros",{ids["U32"]},0,world.lex_zeros}},')
    extra = compiler_metadata(layouts, constants, head)
    extra.append("static const U8 termButton[]={" + ",".join(map(str, button)) + "};")
    for k, data in sorted(hands.items()):
        extra.append(f"static const U8 grabImage{k}[]={{" + ",".join(map(str,data)) + "};")
    import classview
    extra += classview.emit(layouts, constants, head, cases)
    # Keep public data at guest offsets, separate from the C runtime's own tables.
    for table in ("mon_start_days1", "mon_start_days2"):
        head.append(f" U8 {table}[24];")
        refs.append(f'{{"{table}",{ids["U16"]},12,world.{table}}},')
    import gueststate
    gueststate.globals_for_page(head,refs,ids,constants,layouts)
    import globalarrays

    extra += globalarrays.emit(head, refs, ids)
    import globalstrings

    extra += globalstrings.emit(head, refs, ids)
    head.append(" U8 ode_alloced_factor[8];")
    refs.append(f'{{"ode_alloced_factor",{ids["F64"]},0,world.ode_alloced_factor}},')
    head.append(" U8 local_time_offset[8];")
    refs.append(f'{{"local_time_offset",{ids["CDate"]},0,world.local_time_offset}},')
    # Detached from GuestWorld so ordinary HolyC writes and bulk copies
    # cannot modify the allocator bounds or the range list it reports.
    # The guest owns a queue of CPCIDev descriptions. Nothing in the page
    # populates it from physical hardware or an invented list of devices.
    head.append(f' U8 pci_head[{layouts["CPCIDev"]["size"]}];')
    refs.append(f'{{"port_pci_head",{ids["CPCIDev"]},0,world.pci_head}},')
    head.append(f'#define OFF_opcode_ins {layouts["CHashOpcode"]["fields"]["ins"]["offset"]}')
    head.append(f'#define OFF_inst_modifier {layouts["CInst"]["fields"]["opcode_modifier"]["offset"]}')
    ranges = layouts["CMemRange"]
    head.append(f' U8 mem32_head[{ranges["size"]}];')
    refs.append(f'{{"port_mem32_head",{ids["CMemRange"]},0,world.mem32_head}},')
    for name, field in ranges["fields"].items():
        head.append(f'#define OFF_ranges_{name} {field["offset"]}')
    refs.append(f'{{"port_mem_head",{ids["CMemRange"]},0,guestMap.ranges[0]}},')
    for name in ("mem_mapped_space", "mem_heap_base", "mem_heap_limit", "mem_page_size"):
        typ = str(ids["U64"]) if name == "mem_page_size" else f'{ids["U8"]}+PTR'
        refs.append(f'{{"{name}",{typ},0,guestMap.{name}}},')
    for field in ("mem64_ptr","uncached_alias"):
        refs.append(f'{{"port_{field}",{ids["U8"]}+PTR,0,guestMap.{field}}},')
    extra += apps.emit(head, refs)
    head += [
        " U8 drive_home[256];",
        " U8 dir[TASK_SLOTS][256];",
        "} GuestWorld;",
        "static struct {",
        f' U8 ranges[4][{ranges["size"]}];',
        " U8 mem_mapped_space[8],mem_heap_base[8],mem_heap_limit[8],mem_page_size[8];",
        " U8 mem64_ptr[8],uncached_alias[8];",
        "} guestMap;",
        "static GuestWorld world __attribute__((aligned(8)));",
        "static const struct {const char *name;int type,count;U8 *address;const char *file;int owner;ArrayShape shape;U8 grid[2];} guestRecords[]={",
        *refs,
        "};",
        f'#define TASK_POINTER {65536+ids["CTask"]}',
    ]
    head += extra
    Path("world.inc").write_text("\n".join(head) + "\n")
