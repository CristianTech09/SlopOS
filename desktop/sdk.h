#ifndef SLOPDEX_SDK_H
#define SLOPDEX_SDK_H
#include <stdint.h>
#include "syscall.h"

#define GUI_BG 0x19u
#define GUI_WINDOW 0x07u
#define GUI_TITLE 0x09u
#define GUI_PANEL 0x18u
#define GUI_TEXT 0x0Fu
#define GUI_MUTED 0x08u
#define GUI_ACCENT 0x2Fu
#define GUI_WHITE 0x3Fu

typedef struct { int16_t x, y, dx, dy; uint8_t buttons; uint8_t pressed; } gui_input_t;
typedef struct { uint16_t x,y,w,h; uint8_t open; } gui_window_t;
static const uint8_t gui_font[96][5] = {
#include "font5x7.inc"
};
static uint16_t gui_mouse_x=160,gui_mouse_y=100;
static uint8_t gui_mouse_buttons;
static uint8_t gui_dragging;
static uint8_t *gui_backbuffer;
static inline void gui_rect(uint16_t x,uint16_t y,uint16_t w,uint16_t h,uint8_t c){volatile uint8_t*fb=(volatile uint8_t*)0xA0000;if(x>=320||y>=200)return;if(w>320-x)w=320-x;if(h>200-y)h=200-y;for(uint16_t yy=y;yy<y+h;yy++)for(uint16_t xx=x;xx<x+w;xx++)fb[yy*320+xx]=c;}
static inline void gui_pixel(uint16_t x,uint16_t y,uint8_t c){if(x<320&&y<200)((volatile uint8_t*)0xA0000)[y*320+x]=c;}
static inline void gui_text(uint16_t x,uint16_t y,const char*s,uint8_t c){for(;*s;s++,x+=6){uint8_t ch=(uint8_t)*s;if(ch<32||ch>127)continue;for(uint32_t a=0;a<5;a++)for(uint32_t b=0;b<7;b++)if(gui_font[ch-32][a]&(1u<<b))gui_pixel(x+a,y+b,c);}}
static inline void gui_button(uint16_t x,uint16_t y,uint16_t w,uint16_t h,const char*label){gui_rect(x,y,w,h,GUI_TITLE);gui_rect(x+1,y+1,w-2,h-2,GUI_PANEL);gui_text(x+5,y+(h-7)/2,label,GUI_TEXT);}
static inline void gui_window(gui_window_t*w,const char*title){if(!w->open){w->x=16;w->y=15;w->w=288;w->h=165;w->open=1;}gui_rect(w->x+2,w->y+2,w->w,w->h,0x00);gui_rect(w->x,w->y,w->w,w->h,GUI_WINDOW);gui_rect(w->x+1,w->y+1,w->w-2,18,GUI_TITLE);gui_text(w->x+7,w->y+7,title,GUI_WHITE);gui_button(w->x+w->w-18,w->y+2,15,14,"X");gui_rect(w->x+2,w->y+20,w->w-4,w->h-23,GUI_PANEL);}
static inline int gui_poll(gui_input_t*in){slopos_mouse_event_t m;int32_t has=slopos_call(SYS_MOUSE_READ,(uint32_t)&m,0,0);uint8_t press=0;if(has>0){int32_t nx=(int32_t)gui_mouse_x+m.dx,ny=(int32_t)gui_mouse_y+m.dy;if(nx<0)nx=0;if(nx>319)nx=319;if(ny<0)ny=0;if(ny>199)ny=199;gui_mouse_x=(uint16_t)nx;gui_mouse_y=(uint16_t)ny;press=(uint8_t)(m.buttons&~gui_mouse_buttons);gui_mouse_buttons=m.buttons;}int32_t key=slopos_call(SYS_KEY_POLL,0,0,0);in->x=gui_mouse_x;in->y=gui_mouse_y;in->dx=has>0?m.dx:0;in->dy=has>0?m.dy:0;in->buttons=gui_mouse_buttons;in->pressed=press;return key;}
static inline int gui_hit(uint16_t x,uint16_t y,uint16_t w,uint16_t h,const gui_input_t*e){return e->pressed&1u&&e->x>=x&&e->x<x+w&&e->y>=y&&e->y<y+h;}
static inline int gui_window_close(gui_window_t*w,const gui_input_t*e){return gui_hit(w->x+w->w-18,w->y+2,15,14,e);}
static inline void gui_window_drag(gui_window_t*w,const gui_input_t*e){if(e->pressed&1u&&e->x>=w->x&&e->x<w->x+w->w&&e->y>=w->y&&e->y<w->y+19)gui_dragging=1;if(!(e->buttons&1u))gui_dragging=0;if(gui_dragging){int x=(int)w->x+e->dx,y=(int)w->y+e->dy;if(x<0)x=0;if(x>320-(int)w->w)x=320-w->w;if(y<0)y=0;if(y>180-(int)w->h)y=180-w->h;w->x=x;w->y=y;}}
static inline void gui_cursor(uint16_t x,uint16_t y){for(uint16_t i=0;i<8;i++){gui_pixel(x,y+i,0);if(i<6)gui_pixel(x+i,y,0);if(i<6)gui_pixel(x+1,y+i,GUI_WHITE);}}
static inline void gui_start(void){(void)slopos_call(SYS_VIDEO_SET,SLOPOS_VIDEO_FRAMEBUFFER,0,0);gui_backbuffer=(uint8_t*)slopos_call(SYS_MEM_ALLOC,SLOPOS_FB_PIXELS,0,0);if(gui_backbuffer)(void)slopos_call(SYS_FB_CAPTURE,(uint32_t)gui_backbuffer,0,0);}
static inline void gui_restore(void){if(gui_backbuffer)(void)slopos_call(SYS_FB_PASTE,(uint32_t)gui_backbuffer,0,0);}
static inline void gui_end(void){if(gui_backbuffer){(void)slopos_call(SYS_MEM_FREE,(uint32_t)gui_backbuffer,0,0);gui_backbuffer=0;}}
#endif
