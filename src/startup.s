; startup.s - MemoBASIC for TRGpro (Palm OS 3.3, DragonBall EZ / 68k)
; Startup code plus Palm OS trap stubs for the C interpreter in
; Basic.c.  C arguments are 4-byte stack slots; Palm OS arguments
; are packed (16-bit values take 2 bytes).  Each stub converts.
; Pointer results come back in A0 and are moved to D0 for C.
; Palm OS treats D2 and A2 as scratch registers, while the C
; compiler treats them as callee-saved, so each stub saves them.
; The C code is compiled with -ffixed-a5 so that A5 always holds
; the Palm OS globals pointer.
    .text
    .globl _start
_start:
    .short 0x0000
    .short 0x0001
    link.w %a6, #-16
; SysAppStartup(&appInfoP, &prevGlobalsP, &globalsP)
    lea (-12,%a6), %a0
    move.l %a0, -(%sp)
    lea (-8,%a6), %a0
    move.l %a0, -(%sp)
    lea (-4,%a6), %a0
    move.l %a0, -(%sp)
    trap #15
    .short 0xA08F
    lea (12,%sp), %sp
    cmpi.w #0, %d0
    bne return_zero
; Only handle sysAppLaunchCmdNormalLaunch (cmd == 0).
    move.l (-4,%a6), %a0
    cmpi.w #0, (%a0)
    bne exit_app
    bsr.w basic_main
exit_app:
; SysAppExit(appInfoP, prevGlobalsP, globalsP)
    move.l (-12,%a6), -(%sp)
    move.l (-8,%a6), -(%sp)
    move.l (-4,%a6), -(%sp)
    trap #15
    .short 0xA090
    lea (12,%sp), %sp
return_zero:
    moveq #0, %d0
    unlk %a6
    rts

; void palm_erase_screen(void)  -- WinEraseRectangle(&rect, 0)
    .globl palm_erase_screen
palm_erase_screen:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w #0, -(%sp)
    lea (screen_rect,%pc), %a0
    move.l %a0, -(%sp)
    trap #15
    .short 0xA219
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_draw_chars(const char *s, int len, int x, int y)
; WinDrawChars(s, len, x, y)
    .globl palm_draw_chars
palm_draw_chars:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (26,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    move.w (22,%sp), -(%sp)
    move.l (18,%sp), -(%sp)
    trap #15
    .short 0xA220
    lea (10,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_chars_width(const char *s, int len)
; FntCharsWidth(s, len) -> Int16
    .globl palm_chars_width
palm_chars_width:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA16B
    lea (6,%sp), %sp
    ext.l %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; Line stubs: void palm_X_line(int x1, int y1, int x2, int y2)
; WinDrawLine / WinEraseLine / WinDrawGrayLine / WinInvertLine
    .globl palm_draw_line
palm_draw_line:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (26,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    move.w (22,%sp), -(%sp)
    move.w (20,%sp), -(%sp)
    trap #15
    .short 0xA213
    lea (8,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
    .globl palm_erase_line
palm_erase_line:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (26,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    move.w (22,%sp), -(%sp)
    move.w (20,%sp), -(%sp)
    trap #15
    .short 0xA215
    lea (8,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
    .globl palm_gray_line
palm_gray_line:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (26,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    move.w (22,%sp), -(%sp)
    move.w (20,%sp), -(%sp)
    trap #15
    .short 0xA214
    lea (8,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
    .globl palm_invert_line
palm_invert_line:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (26,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    move.w (22,%sp), -(%sp)
    move.w (20,%sp), -(%sp)
    trap #15
    .short 0xA216
    lea (8,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; Rectangle stubs: void palm_X_rect(short *r, int corner)
; WinDrawRectangle / WinEraseRectangle / WinInvertRectangle
    .globl palm_draw_rect
palm_draw_rect:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA218
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
    .globl palm_erase_rect
palm_erase_rect:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA219
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
    .globl palm_invert_rect
palm_invert_rect:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA21A
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; Frame stubs: void palm_X_frame(short *r, int frame_type)
; WinDrawRectangleFrame / WinEraseRectangleFrame /
; WinDrawGrayRectangleFrame / WinInvertRectangleFrame
    .globl palm_draw_frame
palm_draw_frame:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA21B
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
    .globl palm_erase_frame
palm_erase_frame:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA21D
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
    .globl palm_gray_frame
palm_gray_frame:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA21C
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
    .globl palm_invert_frame
palm_invert_frame:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA21E
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_get_event(char *event, int timeout)
; EvtGetEvent(event, timeout)
    .globl palm_get_event
palm_get_event:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (16,%sp), -(%sp)
    move.l (16,%sp), -(%sp)
    trap #15
    .short 0xA11D
    lea (8,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_sys_handle_event(char *event)
; SysHandleEvent(event) -> Boolean
    .globl palm_sys_handle_event
palm_sys_handle_event:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA0A9
    lea (4,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_open_memo_db(void)
; DmOpenDatabaseByTypeCreator('DATA', 'memo', dmModeReadOnly)
    .globl palm_open_memo_db
palm_open_memo_db:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w #1, -(%sp)
    move.l #0x6d656d6f, -(%sp)
    move.l #0x44415441, -(%sp)
    trap #15
    .short 0xA075
    lea (10,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_num_records(void *db)  -- DmNumRecords(db) -> UInt16
    .globl palm_num_records
palm_num_records:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA04F
    lea (4,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_query_record(void *db, int index)
; DmQueryRecord(db, index) -> MemHandle
    .globl palm_query_record
palm_query_record:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA05B
    lea (6,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_handle_lock(void *h)  -- MemHandleLock(h)
    .globl palm_handle_lock
palm_handle_lock:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA021
    lea (4,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_handle_unlock(void *h)  -- MemHandleUnlock(h) -> Err
    .globl palm_handle_unlock
palm_handle_unlock:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA022
    lea (4,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ptr_size(void *p)  -- MemPtrSize(p) -> UInt32
    .globl palm_ptr_size
palm_ptr_size:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA016
    lea (4,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_close_db(void *db)  -- DmCloseDatabase(db) -> Err
    .globl palm_close_db
palm_close_db:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA04A
    lea (4,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; ---- TRGpro Ffs library (CF card FAT files) ----
; Library name "Ffs.lib", type 'libr', creator 'FfsL'.
; Library traps: Open 0xA801, Close 0xA802, custom base
; 0xA805; FfsOpen is custom+5, FfsClose custom+6,
; FfsRead custom+7 (order from ffslib.h).

; int palm_sys_lib_find(const char *name, unsigned short *ref)
    .globl palm_sys_lib_find
palm_sys_lib_find:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (16,%sp), -(%sp)
    move.l (16,%sp), -(%sp)
    trap #15
    .short 0xA0BA
    lea (8,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_sys_lib_load(int type, int creator, unsigned short *ref)
    .globl palm_sys_lib_load
palm_sys_lib_load:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (20,%sp), -(%sp)
    move.l (20,%sp), -(%sp)
    move.l (20,%sp), -(%sp)
    trap #15
    .short 0xA2AC
    lea (12,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_sys_lib_remove(int ref)
    .globl palm_sys_lib_remove
palm_sys_lib_remove:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (14,%sp), -(%sp)
    trap #15
    .short 0xA0B8
    lea (2,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_lib_open(int ref)  -- FfsLibOpen
    .globl palm_ffs_lib_open
palm_ffs_lib_open:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (14,%sp), -(%sp)
    trap #15
    .short 0xA801
    lea (2,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_lib_close(int ref)  -- FfsLibClose
    .globl palm_ffs_lib_close
palm_ffs_lib_close:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (14,%sp), -(%sp)
    trap #15
    .short 0xA802
    lea (2,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_open(int ref, const char *path, int flags, int mode)
    .globl palm_ffs_open
palm_ffs_open:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (26,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    move.l (20,%sp), -(%sp)
    move.w (22,%sp), -(%sp)
    trap #15
    .short 0xA80A
    lea (10,%sp), %sp
    ext.l %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_read(int ref, int handle, char *buf, int num)
    .globl palm_ffs_read
palm_ffs_read:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (26,%sp), -(%sp)
    move.l (22,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    move.w (22,%sp), -(%sp)
    trap #15
    .short 0xA80C
    lea (10,%sp), %sp
    ext.l %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_close(int ref, int handle)
    .globl palm_ffs_close
palm_ffs_close:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.w (16,%sp), -(%sp)
    trap #15
    .short 0xA80B
    lea (4,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_find_first(int ref, const char *path, int attrib,
;                         char *blk)  -- FfsFindfirst
    .globl palm_ffs_find_first
palm_ffs_find_first:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (24,%sp), -(%sp)
    move.w (26,%sp), -(%sp)
    move.l (22,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    trap #15
    .short 0xA807
    lea (12,%sp), %sp
    ext.l %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_find_next(int ref, char *blk)  -- FfsFindnext
    .globl palm_ffs_find_next
palm_ffs_find_next:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (16,%sp), -(%sp)
    move.w (18,%sp), -(%sp)
    trap #15
    .short 0xA808
    lea (6,%sp), %sp
    ext.l %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_find_done(int ref, char *blk)  -- FfsFinddone
    .globl palm_ffs_find_done
palm_ffs_find_done:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (16,%sp), -(%sp)
    move.w (18,%sp), -(%sp)
    trap #15
    .short 0xA809
    lea (6,%sp), %sp
    ext.l %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_ffs_write(int ref, int handle, char *buf, int num)
    .globl palm_ffs_write
palm_ffs_write:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (26,%sp), -(%sp)
    move.l (22,%sp), -(%sp)
    move.w (24,%sp), -(%sp)
    move.w (22,%sp), -(%sp)
    trap #15
    .short 0xA80D
    lea (10,%sp), %sp
    ext.l %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_mem_ptr_new(int size)
    .globl palm_mem_ptr_new
palm_mem_ptr_new:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA013
    lea (4,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_mem_ptr_free(void *p)
    .globl palm_mem_ptr_free
palm_mem_ptr_free:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA012
    lea (4,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

screen_rect:
    .short 0, 0, 160, 160

; UInt32 palm_key_set_mask(UInt32 mask)  KeySetMask
    .globl palm_key_set_mask
palm_key_set_mask:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA2CF
    lea (4,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_frm_new_form(int id,int x,int y,int w,int h)
; FrmNewForm(id,x,y,w,h,modal=0,defaultBtn=0,help=0,menu=0)
    .globl palm_frm_new_form
palm_frm_new_form:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w #0, -(%sp)
    move.w #0, -(%sp)
    move.w #0, -(%sp)
    move.w #0, -(%sp)
    move.w (38,%sp), -(%sp)
    move.w (36,%sp), -(%sp)
    move.w (34,%sp), -(%sp)
    move.w (32,%sp), -(%sp)
    move.w (30,%sp), -(%sp)
    trap #15
    .short 0xA32B
    lea (18,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_frm_set_active(void *form) FrmSetActiveForm
    .globl palm_frm_set_active
palm_frm_set_active:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA174
    lea (4,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_frm_draw(void *form) FrmDrawForm
    .globl palm_frm_draw
palm_frm_draw:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA171
    lea (4,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_fld_new_field(void *form,int id,int x,int y,int w,int h)
; FldNewField(form,id,x,y,w,h,font=0,maxChars=100,editable=1,
;  underlined=0,singleLine=1,dynamicSize=0,justification=0,
;  autoShift=0,hasScrollBar=0,numeric=0)
    .globl palm_fld_new_field
palm_fld_new_field:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w #0, -(%sp)
    move.w #0, -(%sp)
    move.w #0, -(%sp)
    move.w #0, -(%sp)
    move.w #1, -(%sp)
    move.w #0, -(%sp)
    move.w #1, -(%sp)
    move.l #100, -(%sp)
    move.w #0, -(%sp)
    move.w (56,%sp), -(%sp)
    move.w (54,%sp), -(%sp)
    move.w (52,%sp), -(%sp)
    move.w (50,%sp), -(%sp)
    move.w (48,%sp), -(%sp)
    move.l (44,%sp), -(%sp)
    trap #15
    .short 0xA32D
    lea (36,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_win_get_display(void) WinGetDisplayWindow
    .globl palm_win_get_display
palm_win_get_display:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    trap #15
    .short 0xA200
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_win_set_draw(void *win) WinSetDrawWindow
    .globl palm_win_set_draw
palm_win_set_draw:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA1FD
    lea (4,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_frm_handle_event(void *form, void *event) FrmHandleEvent
    .globl palm_frm_handle_event
palm_frm_handle_event:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (16,%sp), -(%sp)
    move.l (16,%sp), -(%sp)
    trap #15
    .short 0xA17A
    lea (8,%sp), %sp
    and.l #255, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_frm_init_form(int id) FrmInitForm
    .globl palm_frm_init_form
palm_frm_init_form:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (14,%sp), -(%sp)
    trap #15
    .short 0xA16F
    lea (2,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_frm_set_focus(void *form, int index) FrmSetFocus
    .globl palm_frm_set_focus
palm_frm_set_focus:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA179
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_frm_get_object_index(void *form, int id)
    .globl palm_frm_get_object_index
palm_frm_get_object_index:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA180
    lea (6,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; char *palm_fld_get_text_ptr(void *field) FldGetTextPtr
    .globl palm_fld_get_text_ptr
palm_fld_get_text_ptr:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA139
    lea (4,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_frm_get_object_ptr(void *form, int index)
    .globl palm_frm_get_object_ptr
palm_frm_get_object_ptr:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA183
    lea (6,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_frm_show_object(void *form, int index)
    .globl palm_frm_show_object
palm_frm_show_object:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA185
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_frm_hide_object(void *form, int index)
    .globl palm_frm_hide_object
palm_frm_hide_object:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w (18,%sp), -(%sp)
    move.l (14,%sp), -(%sp)
    trap #15
    .short 0xA184
    lea (6,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_fld_set_text_handle(void *fld, void *handle)
    .globl palm_fld_set_text_handle
palm_fld_set_text_handle:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (16,%sp), -(%sp)
    move.l (16,%sp), -(%sp)
    trap #15
    .short 0xA158
    lea (8,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_fld_draw(void *fld) FldDrawField
    .globl palm_fld_draw
palm_fld_draw:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA135
    lea (4,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void *palm_mem_handle_new(int size) MemHandleNew
    .globl palm_mem_handle_new
palm_mem_handle_new:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA01E
    lea (4,%sp), %sp
    move.l %a0, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_mem_handle_free(void *h) MemHandleFree
    .globl palm_mem_handle_free
palm_mem_handle_free:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (12,%sp), -(%sp)
    trap #15
    .short 0xA02B
    lea (4,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; int palm_snd_do_cmd(void *cmd) SndDoCmd(0,cmd,0)
    .globl palm_snd_do_cmd
palm_snd_do_cmd:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.w #0, -(%sp)
    move.l (14,%sp), -(%sp)
    move.l #0, -(%sp)
    trap #15
    .short 0xA233
    lea (10,%sp), %sp
    and.l #65535, %d0
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_snd_get_volume(void *alarm, void *sys, void *master)
    .globl palm_snd_get_volume
palm_snd_get_volume:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (20,%sp), -(%sp)
    move.l (20,%sp), -(%sp)
    move.l (20,%sp), -(%sp)
    trap #15
    .short 0xA232
    lea (12,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts

; void palm_snd_set_volume(void *alarm, void *sys, void *master)
    .globl palm_snd_set_volume
palm_snd_set_volume:
    move.l %a2, -(%sp)
    move.l %d2, -(%sp)
    move.l (20,%sp), -(%sp)
    move.l (20,%sp), -(%sp)
    move.l (20,%sp), -(%sp)
    trap #15
    .short 0xA231
    lea (12,%sp), %sp
    move.l (%sp)+, %d2
    move.l (%sp)+, %a2
    rts
