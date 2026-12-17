static U32 guestHashTable(void);
static void syncGuestDrive(void);
static void putWorld(U8 *dst, U64 value, int bytes) { memcpy(dst, &value, bytes); }
static U64 getWorld(U8 *src, int bytes) {
  U64 v = 0;
  memcpy(&v, src, bytes);
  return v;
}
static U32 taskPtr(CTask *t) {
  if (t == &program)
    t = sys_focus_task;
  for (int i = 0; i < TASK_SLOTS; i++)
    if (t == tasks + i)
      return (U32)world.tasks[i];
  return 0;
}
// KMathB can also be included and called as HolyC, including on a
// different task. Keep that record authoritative between commands.
// A temporary host task with no guest record uses its private state.
static U64 taskRandomRead(CTask *task) {
  U8 *p=(U8 *)taskPtr(task);
  return p ? getWorld(p+OFF_tasks_rand_seed,8) : task->rand_seed;
}
static U64 taskRandomWrite(CTask *task,U64 value) {
  U8 *p=(U8 *)taskPtr(task);
  if (p) putWorld(p+OFF_tasks_rand_seed,value,8);
  else task->rand_seed=value;
  return value;
}
static Bool taskRandomMode(CTask *task,int bit,int change) {
  U8 *p=(U8 *)taskPtr(task);
  U8 *flags=p ? p+OFF_tasks_task_flags : (U8 *)&task->task_flags;
  U8 mask=1u<<(bit&7);
  flags+=bit>>3;
  Bool old=(*flags&mask)!=0;
  if(change>0)*flags|=mask;
  if(change<0)*flags&=~mask;
  return old;
}
// Guest byte offsets only. Type 1 is the V5.03 page pool. Type 3 is
// storage reserved by this module outside the pool. No physical map.
static void syncLinearMemory(void) {
  U64 bytes = (U64)__builtin_wasm_memory_size(0) << 16;
  if (getWorld(guestMap.mem_mapped_space, 8) == bytes) return;
  U64 lo = (U32)region.arena, end = lo + sizeof region.arena;
  putWorld(guestMap.mem_mapped_space, bytes, 8);
  putWorld(guestMap.mem_page_size, 65536, 8);
  putWorld(guestMap.mem_heap_base, lo, 8);
  putWorld(guestMap.mem_heap_limit, end - 1, 8);
  U64 cut[] = {0, lo, end, bytes};
  for (int i = 0; i < 4; i++) {
    U8 *r = guestMap.ranges[i];
    putWorld(r + OFF_ranges_next, (U32)guestMap.ranges[(i + 1) % 4], 8);
    putWorld(r + OFF_ranges_last, (U32)guestMap.ranges[(i + 3) % 4], 8);
    if (i) {
      putWorld(r + OFF_ranges_type, i == 2 ? 1 : 3, 4);
      putWorld(r + OFF_ranges_base, cut[i - 1], 8);
      putWorld(r + OFF_ranges_size, cut[i] - cut[i - 1], 8);
    }
  }
}
static U8 *guestTask(void) { return (U8 *)taskPtr(Fs); }
static I64 isoRoutine(char *,I64,I64,I64,I64,I64,I64);
// Processor assignments belong to task slots. The packed CTask and CCPU
// records mirror them for HolyC reads and scheduler operations.
static CTask *secondarySeth;
static U8 taskLane[TASK_SLOTS];
static int cpuFor(CTask *t) {
  return t && t!=&program ? taskLane[t-tasks] : 0;
}
static I64 globalGet(int id) {
  if (id == GLOBAL_SELF) {
    U8 *p = guestTask();
    if (p)
      putWorld(p + OFF_tasks_hash_table, guestHashTable(), 8);
    return (U32)p;
  }
  if (id == GLOBAL_COUNT) return sethCount;
  if (id == GLOBAL_CPU || id == GLOBAL_CPUS) {
    int i = id == GLOBAL_CPU ? cpuFor(Fs) : 0;
    putWorld(world.cpus[i] + OFF_cpus_total_jiffies, (I64)clockms(), 8);
    return (U32)world.cpus[i];
  }
  if (id == GLOBAL_ADAM)
    return taskPtr(adam_task);
  if (id == GLOBAL_FOCUS)
    return taskPtr(sys_focus_task);
  if (id == GLOBAL_WINMGR)
    return taskPtr(sys_winmgr_task);
  if ((U32)(id - GLOBAL_START) < ITEMS(guestRecords)) {
    U8 *p = guestRecords[id - GLOBAL_START].address;
    if (id-GLOBAL_START >= CORE_RECORDS)
      for (int i=0; i<ITEMS(appBeatOffsets); i++)
        if (!world.app_beat_init[i] && p==world.app_data+appBeatOffsets[i]) {
          world.app_beat_init[i]=1;
          putWorld(p,isoRoutine("Beat",0,0,0,0,0,0),8);
          break;
        }
    if (p == world.cmp[0])
      putWorld(p + OFF_cmp_compiled_lines, cmp.compiled_lines, 8);
    if ((U32)p - (U32)&guestMap < sizeof guestMap)
      syncLinearMemory();
    if (p == world.winmgr[0])
      putWorld(p + OFF_winmgr_updates, (I64)(clockms()*0.030), 8);
    if (p == world.cnts[0]) {
      // Deliver elapsed jiffies synchronously. No background polling is
      // necessary, even after the tab has been idle for several minutes.
      deliverKernelTick();
    }
    return (U32)p;
  }
  return 0;
}
// Publish the scalar classes and V5.03 intermediate-code descriptors.
// The linked CInit allocates operator arrays on Adam's heap and
// initializes the sentinel in the guest compiler globals.
#include "classview.h"
static void syncWindowFields(CTask *t,int pixels) {
  U8 *p=(U8*)taskPtr(t);
  if(!p)return;
#define DIM(n) putWorld(p + OFF_tasks_##n, t->n, 8)
  DIM(win_left);
  DIM(win_right);
  DIM(win_top);
  DIM(win_bottom);
  DIM(win_width);
  DIM(win_height);
  if(!pixels)return;
  DIM(pix_left);
  DIM(pix_right);
  DIM(pix_top);
  DIM(pix_bottom);
  DIM(pix_width);
  DIM(pix_height);
#undef DIM
}
static void initGuestCompiler(void) {
  U8 *g = world.cmp[0];
  for (int i = 0; i < INTERNAL_TYPES_NUM; i++) {
    U8 *entry = world.internal_types_table[i];
    entry[OFF_internal_types_table_type] = internal_types_table[i].type;
    entry[OFF_internal_types_table_size] = internal_types_table[i].size;
    U8 *name = entry + OFF_internal_types_table_name;
    StrCpy((char *)name, (char *)internal_types_table[i].name);
    // PrsClassNew reserves the next four CHashClass objects for pointer
    // levels. Keep that stride in the guest even on the 32-bit Wasm ABI.
    for (int j = 0; j <= PTR_STARS_NUM; j++) {
      CHashClass *src = &scalarTypes[i][j];
      U8 *dst = world.cmp_types[i][j];
      putWorld(dst + OFF_meta_cc_type, src->type, 4);
      putWorld(dst + OFF_meta_cc_size, src->size, 8);
      dst[OFF_meta_cc_ptr_stars_cnt] = src->ptr_stars_cnt;
      dst[OFF_meta_cc_raw_type] = src->raw_type;
      if (!j) {
        // The source class stores its own copy of the type name.
        memcpy(world.cmp_type_names[i], name, sizeof world.cmp_type_names[i]);
        putWorld(dst + OFF_meta_cc_str, (U32)world.cmp_type_names[i], 8);
        putWorld(dst + OFF_meta_cc_last_in_member_lst,
                 (U32)(dst + OFF_meta_cc_member_lst_and_root), 8);
        putWorld(dst + OFF_meta_cc_flags, GUEST_INTERNAL_FLAG, 2);
        putWorld(g + OFF_cmp_internal_types + src->raw_type * 8, (U32)dst, 8);
      }
    }
  }
  initGuestClasses();
  for (int i = 0; i < IC_ICS_NUM; i++) {
    U8 *p = world.intermediate_code_table[i];
    p[OFF_intermediate_code_table_arg_cnt] = intermediate_code_table[i].arg_cnt;
    p[OFF_intermediate_code_table_res_cnt] = intermediate_code_table[i].res_cnt;
    p[OFF_intermediate_code_table_type] = intermediate_code_table[i].type;
    p[OFF_intermediate_code_table_fpop] = guestICMeta[i].fpop;
    p[OFF_intermediate_code_table_not_const] = guestICMeta[i].not_const;
    memcpy(world.cmp_names[i], guestICMeta[i].name, sizeof world.cmp_names[i]);
    putWorld(p + OFF_intermediate_code_table_name, (U32)world.cmp_names[i], 8);
  }
  memcpy(g + OFF_cmp_size_arg_mask, guestSizeMasks, sizeof guestSizeMasks);
}
// Source CInit allocated these packed operator tables on Adam's heap.
// Bind the narrow expression parser to the same descriptors, omitting
// assignments handled by its enclosing declaration/statement parser.
static int attachCompilerTables(void) {
  static const U32 offset[]={OFF_cmp_binary_ops, OFF_cmp_dual_U16_tokens1,
    OFF_cmp_dual_U16_tokens2, OFF_cmp_dual_U16_tokens3};
  U32 *table[]={cmp.lex_ops, cmp.dual_U16_tokens1, cmp.dual_U16_tokens2, cmp.dual_U16_tokens3};
  const int bytes=LX_TK_TKS_NUM*sizeof(U32);
  _Static_assert(LX_TK_TKS_NUM<=ITEMS(cmp.lex_ops),"operator table capacity");
  for (int i=0; i<ITEMS(table); i++) {
    U64 address=getWorld(world.cmp[0]+offset[i],8);
    if (!address || address>0xffffffffU || MSize((U8 *)(U32)address)!=bytes) return 0;
    memcpy(table[i],(U8 *)(U32)address,bytes);
  }
  for (int i=0; i<LX_TK_TKS_NUM; i++) {
    int op=cmp.lex_ops[i]&65535;
    if (op==IC_ASSIGN || (op>=IC_SHL_EQU && op<=IC_SUB_EQU)) cmp.lex_ops[i]=0;
  }
  initBinaryOps();
  return 1;
}
static void initGuestJobs(U8 *ctrl);
static I64 isoRoutine(char *name, I64 a, I64 b, I64 c, I64 d, I64 e, I64 f);
static void initPageState(void);
static void syncWorld(void) {
  static int init;
  if (!init) {
    init = 1;
    memcpy(world.array_data, sourceArrayData, sizeof sourceArrayData);
    for (int i = 0; i < ITEMS(appSegments); i++)
      memcpy(world.app_data + appSegments[i][0], appPayload + appSegments[i][1], appSegments[i][2]);
    for (int i = 0; i < ITEMS(appPointers); i++)
      putWorld(world.app_data + appPointers[i][0], (U32)(world.app_data + appPointers[i][1]), 8);
    memcpy(world.string_data, sourceStrings, sizeof sourceStrings);
    for (int i = 0; i < ITEMS(stringOffsets); i++)
      putWorld(world.string_ptrs[i], (U32)(world.string_data + stringOffsets[i]), 8);
    memcpy(world.mon_start_days1, mon_start_days1, sizeof mon_start_days1);
    memcpy(world.mon_start_days2, mon_start_days2, sizeof mon_start_days2);
    initPageState(); // ADefine uses KDate and its populated month tables.
    U8 *p = world.music[0];
    putWorld(p + OFF_music_stacatto_factor, realBits(0.9), 8);
    putWorld(p + OFF_music_tempo, realBits(2.5), 8);
    putWorld(p + OFF_music_octave, 4, 8);
    putWorld(p + OFF_music_note_len, realBits(1.0), 8);
    putWorld(p + OFF_music_meter_top, 4, 8);
    putWorld(p + OFF_music_meter_bottom, 4, 8);
    memcpy(p + OFF_music_note_map, "\0\2\3\5\7\10\12", 7);
    putWorld(world.graphics_coords+OFF_gr_text_base,(U32)gxTextBase,8);
    initSpriteHash();
    isoRoutine("GrInit4", 0, 0, 0, 0, 0, 0);
    isoRoutine("MeshClipInit", 0, 0, 0, 0, 0, 0);
    putWorld(world.ode_alloced_factor, realBits(0.75), 8); // Adam/AMathODE.HC
    putWorld(world.winmgr[0]+OFF_winmgr_t,(U32)world.wm_timing,8);
    putWorld(world.winmgr[0] + OFF_winmgr_fps, realBits(30), 8);
    putWorld(world.winmgr[0] + OFF_winmgr_ideal_refresh_tS, realBits(1.0 / 30), 8);
  }
  putWorld(world.cmp[0] + OFF_cmp_compiled_lines, cmp.compiled_lines, 8);
  for (int i=0; i<sethCount; i++) {
    U8 *cpu=world.cpus[i];
    putWorld(cpu + OFF_cpus_addr, (U32)cpu, 8);
    putWorld(cpu + OFF_cpus_num, i, 8);
    putWorld(cpu + OFF_cpus_seth_task, taskPtr(i ? secondarySeth : adam_task), 8);
    putWorld(cpu + OFF_cpus_total_jiffies, (I64)clockms(), 8);
  }
  putWorld(world.text[0] + OFF_text_rows, text.rows, 8);
  putWorld(world.text[0] + OFF_text_cols, text.cols, 8);
  for (int i = 0; i < TASK_SLOTS; i++) {
    CTask *t = tasks + i;
    U8 *p = world.tasks[i];
    putWorld(p + OFF_tasks_addr, (U32)p, 8);
    putWorld(p + OFF_tasks_gs, (U32)world.cpus[cpuFor(t)], 8);
    putWorld(p + OFF_tasks_task_signature, TaskValidate(t) ? GUEST_TASK_SIGNATURE : 0, 4);
    if (TaskValidate(t) && !getWorld(p + OFF_tasks_srv_ctrl, 8))
      initGuestJobs(p + OFF_tasks_srv_ctrl);
    if (TaskValidate(t) && !getWorld(p + OFF_tasks_next_except, 8)) {
      putWorld(p + OFF_tasks_next_except, (U32)(p + OFF_tasks_next_except), 8);
      putWorld(p + OFF_tasks_last_except, (U32)(p + OFF_tasks_next_except), 8);
    }
    if (TaskValidate(t) && !getWorld(p + OFF_tasks_next_ode, 8)) {
      putWorld(p + OFF_tasks_next_ode, (U32)(p + OFF_tasks_next_ode), 8);
      putWorld(p + OFF_tasks_last_ode, (U32)(p + OFF_tasks_next_ode), 8);
    }
    if (TaskValidate(t) && !getWorld(p + OFF_tasks_next_ctrl, 8)) {
      putWorld(p + OFF_tasks_next_ctrl, (U32)(p + OFF_tasks_next_ctrl), 8);
      putWorld(p + OFF_tasks_last_ctrl, (U32)(p + OFF_tasks_next_ctrl), 8);
    }
    if(TaskValidate(t) && !getWorld(p+OFF_tasks_next_cc,8)) {
      putWorld(p+OFF_tasks_next_cc,(U32)(p+OFF_tasks_next_cc),8);
      putWorld(p+OFF_tasks_last_cc,(U32)(p+OFF_tasks_next_cc),8);
    }
    if(TaskValidate(t) && !getWorld(p + OFF_tasks_next_child_task,8)) {
      U32 sentinel=(U32)(p+OFF_tasks_next_child_task-OFF_tasks_next_sibling_task);
      putWorld(p+OFF_tasks_next_child_task,sentinel,8);
      putWorld(p+OFF_tasks_last_child_task,sentinel,8);
    }
    putWorld(p + OFF_tasks_task_num, t->task_num ? t->task_num : i, 8);
    putWorld(p + OFF_tasks_next_task, taskPtr(t->next_task), 8);
    putWorld(p + OFF_tasks_last_task, taskPtr(t->last_task), 8);
    putWorld(p + OFF_tasks_cur_dir, (U32)world.dir[i], 8);
    memcpy(world.dir[i], t->dir, sizeof t->dir);
    memcpy(p + OFF_tasks_task_title, t->task_title, sizeof t->task_title);
    memcpy(p + OFF_tasks_task_name, t->task_name, 31);
    putWorld(p + OFF_tasks_display_flags, (t->display_flags & ~2) | (t->raw_mode ? 0 : 2), 4);
    putWorld(p + OFF_tasks_text_attr, t->text_attr, 1);
    putWorld(p + OFF_tasks_border_attr, t->border_attr, 1);
    putWorld(p + OFF_tasks_title_src, t->title_src, 1);
    putWorld(p + OFF_tasks_border_src, t->border_src, 1);
    putWorld(p + OFF_tasks_win_inhibit, t->win_inhibit, 4);
    syncWindowFields(t,1);
  }
  syncHeapPointers();
  syncGuestDrive();
}
static void commitWorld(void) {
  U8 *p = guestTask();
  if (!p)
    return;
  Fs->text_attr = p[OFF_tasks_text_attr];
  Fs->border_attr = p[OFF_tasks_border_attr];
  Fs->title_src = p[OFF_tasks_title_src];
  Fs->border_src = p[OFF_tasks_border_src];
  Fs->raw_mode = !(p[OFF_tasks_display_flags] & 2);
  // WinMgrTask tests both masks when a user presses a window border.
  U32 borders = WIF_SELF_BORDER | WIF_FOCUS_TASK_BORDER;
  Fs->win_inhibit = (Fs->win_inhibit & ~borders) |
                    (getWorld(p + OFF_tasks_win_inhibit,4) & borders);
  Fs->display_flags = (Fs->display_flags & ~4) | (p[OFF_tasks_display_flags] & 4);
  memcpy(Fs->task_title, p + OFF_tasks_task_title, sizeof Fs->task_title - 1);
  Fs->task_title[sizeof Fs->task_title - 1] = 0;
}
static int guestSilent(void) {
  U8 *p = guestTask();
  return p && p[OFF_tasks_display_flags] & 4;
}
