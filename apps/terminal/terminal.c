#include <stdint.h>
#include "syscall.h"
#include "sdk.h"
static gui_window_t win;
static slopos_vty_snapshot_t screen,previous;
static uint8_t have_previous;
static int32_t terminal_id=-1,shell_pid=-1;
static void draw_terminal(void){
    static const uint8_t colors[16]={0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A,0x0A};
    gui_restore();gui_window(&win,"SlopDex Terminal - SlopSh VTY");gui_text(win.x+8,win.y+23,"Real SlopSh session",GUI_MUTED);gui_rect(win.x+7,win.y+34,274,121,0x00);
    uint16_t cursor_row=screen.cursor/80u;
    uint16_t first=cursor_row>=15u?(uint16_t)(cursor_row-14u):0u;
    if(first>10u)first=10u;
    for(uint16_t row=0;row<15;row++)for(uint16_t col=0;col<44;col++){uint16_t cell=screen.cells[(first+row)*80u+col];uint8_t ch=(uint8_t)cell,attr=(uint8_t)(cell>>8);if(ch<32||ch>126)continue;gui_text(win.x+10+col*6,win.y+38+row*8,(char[]){(char)ch,0},colors[attr&15]);}
    if(cursor_row>=first&&cursor_row<first+15u){uint16_t row=cursor_row-first,col=screen.cursor%80u;if(col<44)gui_rect(win.x+10+col*6,win.y+46+row*8,5,1,GUI_WHITE);}
    if(shell_pid<0) gui_button(win.x+win.w-90,win.y+win.h-20,78,15,"Start Shell");
    gui_cursor(gui_mouse_x,gui_mouse_y);
}
static int32_t start_shell(void){char*args[1]={(char*)"slopsh"};shell_pid=slopos_call(SYS_PROC_EXEC,(uint32_t)"/bin/slopsh",1,(uint32_t)args);have_previous=0;return shell_pid;}
void __attribute__((section(".text.start"))) _start(uint32_t argc,char**argv){(void)argc;(void)argv;gui_start();terminal_id=slopos_call(SYS_VTY_CREATE,0,0,0);if(terminal_id<0){gui_text(25,35,"No virtual terminals available",GUI_TEXT);gui_end();return;}start_shell();gui_input_t e={0};for(;;){int32_t gui_child=shell_pid>=0?slopos_call(SYS_PROC_GUI_CHILD,shell_pid,0,0):0;int32_t key=-1;if(gui_child){e.x=gui_mouse_x;e.y=gui_mouse_y;e.dx=0;e.dy=0;e.buttons=0;e.pressed=0;}else key=gui_poll(&e);if(gui_window_close(&win,&e)){if(shell_pid>=0){(void)slopos_call(SYS_VTY_KEY,terminal_id,'e',0);(void)slopos_call(SYS_VTY_KEY,terminal_id,'x',0);(void)slopos_call(SYS_VTY_KEY,terminal_id,'i',0);(void)slopos_call(SYS_VTY_KEY,terminal_id,'t',0);(void)slopos_call(SYS_VTY_KEY,terminal_id,'\r',0);(void)slopos_call(SYS_PROC_WAIT,shell_pid,0,0);}slopos_call(SYS_VTY_CLOSE,terminal_id,0,0);gui_end();return;}gui_window_drag(&win,&e);if(key>=0&&shell_pid>=0)(void)slopos_call(SYS_VTY_KEY,terminal_id,(uint32_t)key,0);if(shell_pid<0&&gui_hit(win.x+win.w-90,win.y+win.h-20,78,15,&e))start_shell();if(shell_pid>=0){int32_t state=slopos_call(SYS_PROC_POLL,shell_pid,0,0);if(state==0)shell_pid=-1;}if(slopos_call(SYS_VTY_READ,terminal_id,(uint32_t)&screen,0)==0){uint8_t changed=!have_previous||screen.cursor!=previous.cursor;for(uint32_t i=0;!changed&&i<2000;i++)if(screen.cells[i]!=previous.cells[i])changed=1;if(changed||e.dx||e.dy){draw_terminal();previous=screen;have_previous=1;}}if(e.dx||e.dy)draw_terminal();(void)slopos_call(SYS_YIELD,0,0,0);}}
