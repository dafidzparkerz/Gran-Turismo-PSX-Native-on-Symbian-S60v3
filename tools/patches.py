# changes to the game's source, applied to a copy (build/gsrc). P: path -> [(old, new[, count])]
SKIP={'start','crt_start','crt/libgcc2','crt/_exit','GTMAIN/crt_strcpy','GTMAIN/crt_strcmp','GTMAIN/crt_strlen','GTMAIN/crt_strrchr','GTOS/matrix_shift_left','GTMENU/matrix_shift_left','GTMAIN/gtmain_matrix_shift_left'}
P={
 'src/GTOS/draw_car_badge.c':[('    "g_gtos_course_movie_ids_normal_west = g_gtos_course_movie_ids_normal_west\\n"\n',''),('    "g_gtos_course_movie_ids_hifi_west = g_gtos_course_movie_ids_hifi_west\\n"\n','')],
 'include/psx_hw.h':[('#define PSX_SCRATCHPAD_ADDR     0x1f800000','#define PSX_SCRATCHPAD_ADDR     ((unsigned)g_scratch)'),('#define GPU_STATUS_ADDR         0x1f801814','#define GPU_STATUS_ADDR         hw_gpustat()'),('#define RCNT2_COUNT_ADDR        0x1f801120','#define RCNT2_COUNT_ADDR        hw_rcnt2()'),('#define RCNT2_TARGET_ADDR       0x1f801128','#define RCNT2_TARGET_ADDR       hw_rcnt2target()'),
  ('#define SPU_REG_BASE            0x1f801c00','#define SPU_REG_BASE            ((unsigned)g_spureg)'),('#define SPU_REVERB_REG_BASE     0x1f801dc0','#define SPU_REVERB_REG_BASE     ((unsigned)(g_spureg + 0xe0))')],
 'include/gt_sound.h':[('0x1f801c00','((unsigned)g_spureg)'),('0x1f801dc0','((unsigned)(g_spureg + 0xe0))')],
 'src/GTMAIN/wheel_contact.h':[('0x1f800004','((unsigned)g_scratch + 4)')],
 'src/common/heap_init_region.c':[('(((unsigned int)(end + 15)) & ~15) | 0x80000000','(unsigned)g_arena'),('((g_boot_saved_sp - g_crt_heap_buf) & ~15) | 0x80000000','start + g_arenaSize')],
 # one program starts the next: no loading, no copy on the stack
 'src/BOOT/start_program.c':[('    crt_memcpy(code, exec_image, sizeof(code));\n    ((ExecImage *)code)((u_long *)src, program_stack);','    hle_next("gtos.exe"); hle_exec();')],
 'src/BOOT/main.c':[('load_buf = end;','load_buf = g_arena;')],
 'src/GTOS/exec_boot_image.c':[('    crt_memcpy(trampoline, exec_image, sizeof(trampoline));\n    return ((ExecImage *)trampoline)(image, (u_long)k_gtos_exe_chain_stack_top);','    hle_exec(); return 0;')],
 'src/GTOS/stop_system.c':[('image = (int)cd_load_file_retry(exe_names[program], g_gtos_us_shared_scratch_buf, 0, 0);','hle_next(exe_names[program]); image = 0;')],
 'src/GTMENU/exec_overlay_image.c':[('    crt_memcpy(stub, exec_image, sizeof(stub));\n    return ((ExecImage *)stub)((u_long *)image, g_gtmenu_exec_stack_top);','    hle_exec(); return 0;')],
 'src/GTMENU/gtmenu_exit_to_exe_west.c':[('image = (int)cd_load_file_retry(exe, 0, 0, 0);','hle_next(exe); image = 0;')],
 'src/GTMAIN/exec_overlay_from_stack.c':[('    crt_memcpy(code, exec_image, sizeof(code));\n    return ((ExecImage *)code)((u_long *)exe, (u_long)k_gtmain_exec_stack_top);','    hle_exec(); return 0;')],
 'src/GTMAIN/gtmain_shutdown.c':[('cd_load_file_retry((char *)next_exe, g_gtmain_replay_ghost_header_tail + GTMAIN_EXEC_STAGING_OFF, 0, 0);','hle_next(next_exe);')],
 'src/GTEND/psx_exe_launch.c':[('    crt_memcpy(code, exec_image, sizeof(code));\n    return ((ExecImage *)code)((u_long *)image, k_gtend_exec_stack_addr);','    hle_exec(); return 0;')],
 'src/GTEND/exec_gtos.c':[('image = cd_file_load_retry((int)"gtos.exe", 0, 0, 0);','hle_next("gtos.exe"); image = 0;')],
 # waiting loops
 # a race: wait first, then look at the keys, draw and show the picture at once (hle_race, gpu_showNow). The original waits between building the lists and drawing, and shows a picture when the next one is ready.
 # A picture that would be late is not even built
 'src/GTMAIN/frame_loop.c':[('int run_frame_loop(FrameLoop *loop)\n{','extern void draw_race_frame(void);\nint run_frame_loop(FrameLoop *loop)\n{\n    int race = loop->draw == draw_race_frame && !loop->wait_vblank && !loop->no_ot, skip = 0;'),
  ('        begin = loop->begin;','        if (race) { skip = hle_race(disp->vsync); *ticks = 0; }\n        begin = loop->begin;'),
  ('        if (draw != 0) {','        if (draw != 0 && !skip) {'),
  ('interval = disp->vsync;','hle_poll(); interval = race ? 0 : loop->wait_vblank ? disp->vsync : hle_pace(*ticks, disp->vsync);'),
  ('            video_draw_ot_alias(1);\n','            video_draw_ot_alias(1);\n            if (race && !skip) gpu_showNow();\n'),
  ('    DrawSync(0);\n    vsync_list_remove','    hle_race(0); hle_pace(0, 0); DrawSync(0);\n    vsync_list_remove'),('while (*ticks < interval) {','while (*ticks < interval) { hle_wait();'),('while (*ticks == 0) {','while (*ticks == 0) { hle_wait();')],
 'src/BOOT/disp_ctrl.c':[('while (*vblanks < vsync) {','while (*vblanks < vsync) { hle_wait();')],
 'src/GTOS/frame_loop.c':[('while (*vsyncs < vsync_wait) {','while (*vsyncs < vsync_wait) { hle_wait();')],
 # arguments taken from the stack by hand
 'src/sound/spu_reverb_mode.c':[('    ap = &mode + 1;','    { __builtin_va_list t_; __builtin_va_start(t_, mode); ap = *(int **)&t_; }')],
 # drive states that waiting loops look at
 'src/GTMAIN/cd_read.c':[('return (unsigned char)(*(unsigned char *)&g_gtmain_cd_active_cmd_state == GTMAIN_CD_CMD_IDLE);','hle_poll(); return (unsigned char)(*(unsigned char *)&g_gtmain_cd_active_cmd_state == GTMAIN_CD_CMD_IDLE);')],
 'src/GTMENU/cd_status.c':[('return (unsigned char)(*(unsigned char *)&g_gtmenu_cd_active_op == 0);','hle_poll(); return (unsigned char)(*(unsigned char *)&g_gtmenu_cd_active_op == 0);')],
 'src/BOOT/cd_file_query.c':[('return (unsigned char)(*(unsigned char *)&g_boot_cd_io_state == 0);','hle_poll(); return (unsigned char)(*(unsigned char *)&g_boot_cd_io_state == 0);')],
 'src/GTEND/dir_cached_lba.c':[('return g_gtend_cd_cmd_state == 0;','hle_poll(); return g_gtend_cd_cmd_state == 0;')],
 'src/GTOS/cd_find_file.c':[('return (unsigned char)(*(unsigned char *)&cd_pending_cmd == 0);','hle_poll(); return (unsigned char)(*(unsigned char *)&cd_pending_cmd == 0);')],
 'src/GTOS/title_load_graphics.c':[('} while (g_gtos_still_slices_remaining != 0);','hle_wait(); } while (g_gtos_still_slices_remaining != 0);')],
 'src/common/gtzip_decompress.c':[('PSX_LWR(w, src, 0);','w = src[0];'),('PSX_LWL(w, src, 2);','w |= src[0] << 8 | src[1] << 16;')],
 'src/GTMAIN/car_aero_pose.c':[('if (phys->drive_mode == DRIVE_RACE || phys->pit_stop_timer != 0) {','if (!g_autoDrive && (phys->drive_mode == DRIVE_RACE || phys->pit_stop_timer != 0)) {')],
 # the end of a table is a null pointer, and address 0 was readable: no name there
 'src/GTMENU/gtmenu_strcasecmp.c':[('    char c1, c2;\n','    char c1, c2;\n\n    if (!str1) str1 = ""; if (!str2) str2 = "";')],
 # no car yet: callers read address 0 (no caller tests for it); an empty car instead
 'src/GTMENU/item_list.c':[('        return 0;\n    }\n    return base + slot_index * 96;','        static int none[24]; crt_memset(none, 0, sizeof none); return none;\n    }\n    return base + slot_index * 96;')],
 # copied the console's first 2 KB (address 0) over the names
 'src/GTMENU/cursor_history_set.c':[('crt_memcpy((int)g_gtmenu_page_img_cache_names, 0, 0x880);','crt_memset(g_gtmenu_page_img_cache_names, 0, 0x880);')],
 # where the instruments begin in the list: what comes before is drawn smaller if the player wants it (gpu.c)
 'src/GTMAIN/ot_draw.c':[('    last_tag = gtmain_ot_last_tag(pool_index);\n    DrawOTag(last_tag);','    { extern struct OtNode g_gtmain_ot_node_prio2_hud; extern unsigned s_lowEnd; struct OtNode *p; for (p = g_ot_pool_state.head; p && p != &g_gtmain_ot_node_prio2_hud; p = p->next) ; s_lowEnd = p ? (unsigned)(p->ot[pool_index] + p->len - 1) : 0;\n    last_tag = gtmain_ot_last_tag(pool_index);\n    DrawOTag(last_tag); s_lowEnd = 0; }'),('#include "ot_last_tag.h"','#include "ordering_table.h"\n#include "ot_last_tag.h"')],
 # test only: a race with two views (0 on the phone)
 'src/GTMAIN/race_buffers.c':[('    g_gtmain_split_screen_flag = SPLIT_NONE;','    { extern int g_testSplit; g_gtmain_split_screen_flag = g_testSplit; }')],
 # the file has 26 pictures; the original went on into whatever lay behind it
 'src/GTMENU/menu_icons.c':[('for (i = 0; i < MENU_SYS_ICON_COUNT; i++) {','for (i = 0; i < MENU_SYS_ICON_COUNT - 1; i++) {')],
 'src/GTMENU/selection_bar.c':[('(bar_pulse_step * 2.5)','(bar_pulse_step * 5 / 2)')],
 # value the original leaves in $v0: the pointer of the last primitive, or the flag that hides the map; never 0
 'src/GTMAIN/race_result_headings.c':[('    draw_course_map((unsigned int *)ot, 16, 144);','    draw_course_map((unsigned int *)ot, 16, 144); return 1;')],
 'src/GTMAIN/crt_sprintf.c':[('    char *ap = (char *)&fmt + sizeof(fmt);\n','    char *ap; { __builtin_va_list t_; __builtin_va_start(t_, fmt); ap = *(char **)&t_; }\n')],
}
try:
    from dbg import D
except ImportError:D={}
def apply(path,t,used):
    if path in P:
        used.add(path)
        for r in P[path]:
            n=t.count(r[0])
            if n!=(r[2] if len(r)>2 else 1):raise SystemExit('%s: found %d times: %s'%(path,n,r[0][:80]))
            t=t.replace(r[0],r[1])
    for r in D.get(path,[]):
        if r[0] not in t:raise SystemExit('dbg: '+path)
        t=t.replace(r[0],r[1],1)
    return t
