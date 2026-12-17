typedef struct __attribute__((packed)) {
U32 final_u32_attr;
I16 left_margin;
I16 right_margin;
I16 indent;
U16 page_len;
U16 header;
U16 footer;
I8 shifted_x;
I8 shifted_y;
U8 state;
U8 comment_depth;
U8 paren_depth;
U8 brace_depth;
U8 cur_text_attr;
U8 dft_text_attr;
} GDocSettings;
_Static_assert(sizeof(GDocSettings)==24,"CDocSettings");
_Static_assert(__builtin_offsetof(GDocSettings,final_u32_attr)==0,"CDocSettings.final_u32_attr");
_Static_assert(__builtin_offsetof(GDocSettings,left_margin)==4,"CDocSettings.left_margin");
_Static_assert(__builtin_offsetof(GDocSettings,right_margin)==6,"CDocSettings.right_margin");
_Static_assert(__builtin_offsetof(GDocSettings,indent)==8,"CDocSettings.indent");
_Static_assert(__builtin_offsetof(GDocSettings,page_len)==10,"CDocSettings.page_len");
_Static_assert(__builtin_offsetof(GDocSettings,header)==12,"CDocSettings.header");
_Static_assert(__builtin_offsetof(GDocSettings,footer)==14,"CDocSettings.footer");
_Static_assert(__builtin_offsetof(GDocSettings,shifted_x)==16,"CDocSettings.shifted_x");
_Static_assert(__builtin_offsetof(GDocSettings,shifted_y)==17,"CDocSettings.shifted_y");
_Static_assert(__builtin_offsetof(GDocSettings,state)==18,"CDocSettings.state");
_Static_assert(__builtin_offsetof(GDocSettings,comment_depth)==19,"CDocSettings.comment_depth");
_Static_assert(__builtin_offsetof(GDocSettings,paren_depth)==20,"CDocSettings.paren_depth");
_Static_assert(__builtin_offsetof(GDocSettings,brace_depth)==21,"CDocSettings.brace_depth");
_Static_assert(__builtin_offsetof(GDocSettings,cur_text_attr)==22,"CDocSettings.cur_text_attr");
_Static_assert(__builtin_offsetof(GDocSettings,dft_text_attr)==23,"CDocSettings.dft_text_attr");
typedef struct __attribute__((packed)) {
I64 next;
I64 last;
I64 tag;
union {U8 type_u8; U32 type;};
I32 page_line_num;
I64 de_flags;
I32 x;
I32 y;
U32 min_col;
U32 max_col;
GDocSettings settings;
I64 user_data;
} GDocEntryBase;
_Static_assert(sizeof(GDocEntryBase)==88,"CDocEntryBase");
_Static_assert(__builtin_offsetof(GDocEntryBase,next)==0,"CDocEntryBase.next");
_Static_assert(__builtin_offsetof(GDocEntryBase,last)==8,"CDocEntryBase.last");
_Static_assert(__builtin_offsetof(GDocEntryBase,tag)==16,"CDocEntryBase.tag");
_Static_assert(__builtin_offsetof(GDocEntryBase,type_u8)==24,"CDocEntryBase.type_u8");
_Static_assert(__builtin_offsetof(GDocEntryBase,type)==24,"CDocEntryBase.type");
_Static_assert(__builtin_offsetof(GDocEntryBase,page_line_num)==28,"CDocEntryBase.page_line_num");
_Static_assert(__builtin_offsetof(GDocEntryBase,de_flags)==32,"CDocEntryBase.de_flags");
_Static_assert(__builtin_offsetof(GDocEntryBase,x)==40,"CDocEntryBase.x");
_Static_assert(__builtin_offsetof(GDocEntryBase,y)==44,"CDocEntryBase.y");
_Static_assert(__builtin_offsetof(GDocEntryBase,min_col)==48,"CDocEntryBase.min_col");
_Static_assert(__builtin_offsetof(GDocEntryBase,max_col)==52,"CDocEntryBase.max_col");
_Static_assert(__builtin_offsetof(GDocEntryBase,settings)==56,"CDocEntryBase.settings");
_Static_assert(__builtin_offsetof(GDocEntryBase,user_data)==80,"CDocEntryBase.user_data");
typedef struct __attribute__((packed)) {
I64 next;
I64 last;
I64 tag;
union {U8 type_u8; U32 type;};
I32 page_line_num;
I64 de_flags;
I32 x;
I32 y;
U32 min_col;
U32 max_col;
GDocSettings settings;
I64 user_data;
I64 attr;
I64 left_macro;
I64 cursor_y_offset;
I64 right_macro;
I64 tag_cb;
I64 define_str;
I64 aux_str;
I64 bin_ptr_link;
I64 html_link;
I64 my_fmt_data;
I64 hex_ed_width;
I32 scroll_len;
I32 len;
I32 bin_num;
U8 raw_type;
U8 pad[3];
I64 bin_data;
I64 data;
} GDocEntry;
_Static_assert(sizeof(GDocEntry)==208,"CDocEntry");
_Static_assert(__builtin_offsetof(GDocEntry,next)==0,"CDocEntry.next");
_Static_assert(__builtin_offsetof(GDocEntry,last)==8,"CDocEntry.last");
_Static_assert(__builtin_offsetof(GDocEntry,tag)==16,"CDocEntry.tag");
_Static_assert(__builtin_offsetof(GDocEntry,type_u8)==24,"CDocEntry.type_u8");
_Static_assert(__builtin_offsetof(GDocEntry,type)==24,"CDocEntry.type");
_Static_assert(__builtin_offsetof(GDocEntry,page_line_num)==28,"CDocEntry.page_line_num");
_Static_assert(__builtin_offsetof(GDocEntry,de_flags)==32,"CDocEntry.de_flags");
_Static_assert(__builtin_offsetof(GDocEntry,x)==40,"CDocEntry.x");
_Static_assert(__builtin_offsetof(GDocEntry,y)==44,"CDocEntry.y");
_Static_assert(__builtin_offsetof(GDocEntry,min_col)==48,"CDocEntry.min_col");
_Static_assert(__builtin_offsetof(GDocEntry,max_col)==52,"CDocEntry.max_col");
_Static_assert(__builtin_offsetof(GDocEntry,settings)==56,"CDocEntry.settings");
_Static_assert(__builtin_offsetof(GDocEntry,user_data)==80,"CDocEntry.user_data");
_Static_assert(__builtin_offsetof(GDocEntry,attr)==88,"CDocEntry.attr");
_Static_assert(__builtin_offsetof(GDocEntry,left_macro)==96,"CDocEntry.left_macro");
_Static_assert(__builtin_offsetof(GDocEntry,cursor_y_offset)==104,"CDocEntry.cursor_y_offset");
_Static_assert(__builtin_offsetof(GDocEntry,right_macro)==112,"CDocEntry.right_macro");
_Static_assert(__builtin_offsetof(GDocEntry,tag_cb)==120,"CDocEntry.tag_cb");
_Static_assert(__builtin_offsetof(GDocEntry,define_str)==128,"CDocEntry.define_str");
_Static_assert(__builtin_offsetof(GDocEntry,aux_str)==136,"CDocEntry.aux_str");
_Static_assert(__builtin_offsetof(GDocEntry,bin_ptr_link)==144,"CDocEntry.bin_ptr_link");
_Static_assert(__builtin_offsetof(GDocEntry,html_link)==152,"CDocEntry.html_link");
_Static_assert(__builtin_offsetof(GDocEntry,my_fmt_data)==160,"CDocEntry.my_fmt_data");
_Static_assert(__builtin_offsetof(GDocEntry,hex_ed_width)==168,"CDocEntry.hex_ed_width");
_Static_assert(__builtin_offsetof(GDocEntry,scroll_len)==176,"CDocEntry.scroll_len");
_Static_assert(__builtin_offsetof(GDocEntry,len)==180,"CDocEntry.len");
_Static_assert(__builtin_offsetof(GDocEntry,bin_num)==184,"CDocEntry.bin_num");
_Static_assert(__builtin_offsetof(GDocEntry,raw_type)==188,"CDocEntry.raw_type");
_Static_assert(__builtin_offsetof(GDocEntry,pad)==189,"CDocEntry.pad");
_Static_assert(__builtin_offsetof(GDocEntry,bin_data)==192,"CDocEntry.bin_data");
_Static_assert(__builtin_offsetof(GDocEntry,data)==200,"CDocEntry.data");
typedef struct __attribute__((packed)) {
I64 dirc;
U8 name[256];
} GEdFileName;
_Static_assert(sizeof(GEdFileName)==264,"CEdFileName");
_Static_assert(__builtin_offsetof(GEdFileName,dirc)==0,"CEdFileName.dirc");
_Static_assert(__builtin_offsetof(GEdFileName,name)==8,"CEdFileName.name");
typedef struct __attribute__((packed)) {
U8 find_text[144];
U8 replace_text[144];
U8 replace;
U8 scan_fwd;
U8 scan_sel_text;
U8 match_case;
U8 whole_labels;
U8 local_var;
U8 pmt;
U8 pad;
I64 filter_lines;
} GEdFindText;
_Static_assert(sizeof(GEdFindText)==304,"CEdFindText");
_Static_assert(__builtin_offsetof(GEdFindText,find_text)==0,"CEdFindText.find_text");
_Static_assert(__builtin_offsetof(GEdFindText,replace_text)==144,"CEdFindText.replace_text");
_Static_assert(__builtin_offsetof(GEdFindText,replace)==288,"CEdFindText.replace");
_Static_assert(__builtin_offsetof(GEdFindText,scan_fwd)==289,"CEdFindText.scan_fwd");
_Static_assert(__builtin_offsetof(GEdFindText,scan_sel_text)==290,"CEdFindText.scan_sel_text");
_Static_assert(__builtin_offsetof(GEdFindText,match_case)==291,"CEdFindText.match_case");
_Static_assert(__builtin_offsetof(GEdFindText,whole_labels)==292,"CEdFindText.whole_labels");
_Static_assert(__builtin_offsetof(GEdFindText,local_var)==293,"CEdFindText.local_var");
_Static_assert(__builtin_offsetof(GEdFindText,pmt)==294,"CEdFindText.pmt");
_Static_assert(__builtin_offsetof(GEdFindText,pad)==295,"CEdFindText.pad");
_Static_assert(__builtin_offsetof(GEdFindText,filter_lines)==296,"CEdFindText.filter_lines");
typedef struct __attribute__((packed)) {
I64 next;
I64 last;
I32 tmp_use_cnt;
I32 renum_num;
I64 tag;
U32 num;
U32 flags;
U32 size;
U32 use_cnt;
I64 data;
} GDocBin;
_Static_assert(sizeof(GDocBin)==56,"CDocBin");
_Static_assert(__builtin_offsetof(GDocBin,next)==0,"CDocBin.next");
_Static_assert(__builtin_offsetof(GDocBin,last)==8,"CDocBin.last");
_Static_assert(__builtin_offsetof(GDocBin,tmp_use_cnt)==16,"CDocBin.tmp_use_cnt");
_Static_assert(__builtin_offsetof(GDocBin,renum_num)==20,"CDocBin.renum_num");
_Static_assert(__builtin_offsetof(GDocBin,tag)==24,"CDocBin.tag");
_Static_assert(__builtin_offsetof(GDocBin,num)==32,"CDocBin.num");
_Static_assert(__builtin_offsetof(GDocBin,flags)==36,"CDocBin.flags");
_Static_assert(__builtin_offsetof(GDocBin,size)==40,"CDocBin.size");
_Static_assert(__builtin_offsetof(GDocBin,use_cnt)==44,"CDocBin.use_cnt");
_Static_assert(__builtin_offsetof(GDocBin,data)==48,"CDocBin.data");
typedef struct __attribute__((packed)) {
I64 next;
I64 last;
I64 size;
I64 doc_flags;
I64 time_stamp;
I64 body;
} GDocUndo;
_Static_assert(sizeof(GDocUndo)==48,"CDocUndo");
_Static_assert(__builtin_offsetof(GDocUndo,next)==0,"CDocUndo.next");
_Static_assert(__builtin_offsetof(GDocUndo,last)==8,"CDocUndo.last");
_Static_assert(__builtin_offsetof(GDocUndo,size)==16,"CDocUndo.size");
_Static_assert(__builtin_offsetof(GDocUndo,doc_flags)==24,"CDocUndo.doc_flags");
_Static_assert(__builtin_offsetof(GDocUndo,time_stamp)==32,"CDocUndo.time_stamp");
_Static_assert(__builtin_offsetof(GDocUndo,body)==40,"CDocUndo.body");
typedef struct __attribute__((packed)) {
GDocEntryBase head;
I64 flags;
I64 locked_flags;
I64 cur_entry;
I64 old_cur_entry;
I32 cur_col;
I32 old_cur_col;
I32 line_start_col;
I32 top_line_num;
I32 dollar_buf_size;
I32 dollar_buf_ptr;
I64 dollar_buf;
I64 win_task;
I64 mem_task;
I64 owning_task;
I32 page_line_num;
I32 undo_cnt;
I32 x;
I32 y;
I32 min_x;
I32 max_x;
I32 min_y;
I32 max_y;
I64 line;
I64 col;
I64 best_d;
I64 old_win_top;
I64 old_win_bottom;
I64 old_win_left;
I64 old_win_right;
I64 cmd_U8;
U32 doc_signature;
U32 cur_bin_num;
I64 max_entries;
I64 updates_cnt;
I64 find_replace;
GEdFileName filename;
I64 file_attr;
I64 left_click_link;
I64 right_click_link;
I64 user_put_data;
I64 user_put_key;
I64 user_put_s;
I64 parent_doc;
U64 desc;
GDocBin bin_head;
GDocSettings settings_head;
GDocUndo undo_head;
I64 user_data;
} GDoc;
_Static_assert(sizeof(GDoc)==768,"CDoc");
_Static_assert(__builtin_offsetof(GDoc,head)==0,"CDoc.head");
_Static_assert(__builtin_offsetof(GDoc,flags)==88,"CDoc.flags");
_Static_assert(__builtin_offsetof(GDoc,locked_flags)==96,"CDoc.locked_flags");
_Static_assert(__builtin_offsetof(GDoc,cur_entry)==104,"CDoc.cur_entry");
_Static_assert(__builtin_offsetof(GDoc,old_cur_entry)==112,"CDoc.old_cur_entry");
_Static_assert(__builtin_offsetof(GDoc,cur_col)==120,"CDoc.cur_col");
_Static_assert(__builtin_offsetof(GDoc,old_cur_col)==124,"CDoc.old_cur_col");
_Static_assert(__builtin_offsetof(GDoc,line_start_col)==128,"CDoc.line_start_col");
_Static_assert(__builtin_offsetof(GDoc,top_line_num)==132,"CDoc.top_line_num");
_Static_assert(__builtin_offsetof(GDoc,dollar_buf_size)==136,"CDoc.dollar_buf_size");
_Static_assert(__builtin_offsetof(GDoc,dollar_buf_ptr)==140,"CDoc.dollar_buf_ptr");
_Static_assert(__builtin_offsetof(GDoc,dollar_buf)==144,"CDoc.dollar_buf");
_Static_assert(__builtin_offsetof(GDoc,win_task)==152,"CDoc.win_task");
_Static_assert(__builtin_offsetof(GDoc,mem_task)==160,"CDoc.mem_task");
_Static_assert(__builtin_offsetof(GDoc,owning_task)==168,"CDoc.owning_task");
_Static_assert(__builtin_offsetof(GDoc,page_line_num)==176,"CDoc.page_line_num");
_Static_assert(__builtin_offsetof(GDoc,undo_cnt)==180,"CDoc.undo_cnt");
_Static_assert(__builtin_offsetof(GDoc,x)==184,"CDoc.x");
_Static_assert(__builtin_offsetof(GDoc,y)==188,"CDoc.y");
_Static_assert(__builtin_offsetof(GDoc,min_x)==192,"CDoc.min_x");
_Static_assert(__builtin_offsetof(GDoc,max_x)==196,"CDoc.max_x");
_Static_assert(__builtin_offsetof(GDoc,min_y)==200,"CDoc.min_y");
_Static_assert(__builtin_offsetof(GDoc,max_y)==204,"CDoc.max_y");
_Static_assert(__builtin_offsetof(GDoc,line)==208,"CDoc.line");
_Static_assert(__builtin_offsetof(GDoc,col)==216,"CDoc.col");
_Static_assert(__builtin_offsetof(GDoc,best_d)==224,"CDoc.best_d");
_Static_assert(__builtin_offsetof(GDoc,old_win_top)==232,"CDoc.old_win_top");
_Static_assert(__builtin_offsetof(GDoc,old_win_bottom)==240,"CDoc.old_win_bottom");
_Static_assert(__builtin_offsetof(GDoc,old_win_left)==248,"CDoc.old_win_left");
_Static_assert(__builtin_offsetof(GDoc,old_win_right)==256,"CDoc.old_win_right");
_Static_assert(__builtin_offsetof(GDoc,cmd_U8)==264,"CDoc.cmd_U8");
_Static_assert(__builtin_offsetof(GDoc,doc_signature)==272,"CDoc.doc_signature");
_Static_assert(__builtin_offsetof(GDoc,cur_bin_num)==276,"CDoc.cur_bin_num");
_Static_assert(__builtin_offsetof(GDoc,max_entries)==280,"CDoc.max_entries");
_Static_assert(__builtin_offsetof(GDoc,updates_cnt)==288,"CDoc.updates_cnt");
_Static_assert(__builtin_offsetof(GDoc,find_replace)==296,"CDoc.find_replace");
_Static_assert(__builtin_offsetof(GDoc,filename)==304,"CDoc.filename");
_Static_assert(__builtin_offsetof(GDoc,file_attr)==568,"CDoc.file_attr");
_Static_assert(__builtin_offsetof(GDoc,left_click_link)==576,"CDoc.left_click_link");
_Static_assert(__builtin_offsetof(GDoc,right_click_link)==584,"CDoc.right_click_link");
_Static_assert(__builtin_offsetof(GDoc,user_put_data)==592,"CDoc.user_put_data");
_Static_assert(__builtin_offsetof(GDoc,user_put_key)==600,"CDoc.user_put_key");
_Static_assert(__builtin_offsetof(GDoc,user_put_s)==608,"CDoc.user_put_s");
_Static_assert(__builtin_offsetof(GDoc,parent_doc)==616,"CDoc.parent_doc");
_Static_assert(__builtin_offsetof(GDoc,desc)==624,"CDoc.desc");
_Static_assert(__builtin_offsetof(GDoc,bin_head)==632,"CDoc.bin_head");
_Static_assert(__builtin_offsetof(GDoc,settings_head)==688,"CDoc.settings_head");
_Static_assert(__builtin_offsetof(GDoc,undo_head)==712,"CDoc.undo_head");
_Static_assert(__builtin_offsetof(GDoc,user_data)==760,"CDoc.user_data");
#ifndef DOC_SIGNATURE_VAL
#define DOC_SIGNATURE_VAL 1399025476LL
#endif
#ifndef DOClf_LOCKED
#define DOClf_LOCKED 0LL
#endif
#ifndef RECALCF_HAS_CURSOR
#define RECALCF_HAS_CURSOR 256LL
#endif
#ifndef DOCSS_NORMAL
#define DOCSS_NORMAL 0LL
#endif
#ifndef DOCSS_CPP_Z_COMMENT
#define DOCSS_CPP_Z_COMMENT 4LL
#endif
#ifndef DOC_ATTR_DFT_TEXT
#define DOC_ATTR_DFT_TEXT 240LL
#endif
#ifndef I64_MAX
#define I64_MAX 9223372036854775807LL
#endif
#ifndef CH_SPACE
#define CH_SPACE 32LL
#endif
#ifndef DOCF_BREAK_UNLOCKED
#define DOCF_BREAK_UNLOCKED 4194304LL
#endif
#ifndef DOCF_ALLOW_UNDO
#define DOCF_ALLOW_UNDO 16384LL
#endif
#ifndef DOCF_FORM
#define DOCF_FORM 512LL
#endif
#ifndef DOCF_PLAIN_TEXT
#define DOCF_PLAIN_TEXT 1LL
#endif
#ifndef DOCF_PLAIN_TEXT_TABS
#define DOCF_PLAIN_TEXT_TABS 2LL
#endif
#ifndef DOCF_DBL_DOLLARS
#define DOCF_DBL_DOLLARS 32LL
#endif
#ifndef DOCF_IN_DOLLAR
#define DOCF_IN_DOLLAR 8589934592LL
#endif
#ifndef DOCF_CARRIAGE_RETURN
#define DOCF_CARRIAGE_RETURN 16LL
#endif
#ifndef DOCF_NO_CURSOR
#define DOCF_NO_CURSOR 8LL
#endif
#ifndef DOCF_COLOR_NAMES
#define DOCF_COLOR_NAMES 64LL
#endif
#ifndef DOCEG_DONT_EDIT
#define DOCEG_DONT_EDIT 4294984732LL
#endif
#ifndef DOCF_HIDE_CURSOR
#define DOCF_HIDE_CURSOR 2048LL
#endif
#ifndef DOCF_DONT_HIGHLIGHT_CURSOR
#define DOCF_DONT_HIGHLIGHT_CURSOR 4096LL
#endif
#ifndef DOCF_NO_SCROLL_BARS
#define DOCF_NO_SCROLL_BARS 8192LL
#endif
