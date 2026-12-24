#include <stdint.h>
#include "syscall.h"
#include "sdk.h"
#ifndef APP_TITLE
#define APP_TITLE "SlopOS App"
#endif
#ifndef APP_KIND
#define APP_KIND 0
#endif
#define BODY_X (win.x+10)
#define BODY_Y (win.y+26)
#define KEY(k) ((k)<0?0:((k)&255))
static gui_window_t win;
static char path[64];
static char editbuf[2048];
static uint32_t editlen,editpos;
#if APP_KIND == 7
static uint8_t snake[8][14];static uint8_t sx=4,sy=4,fx=9,fy=4;static int8_t sdx=1,sdy=0;static uint32_t slen=3;static uint8_t gameover;
static void snake_reset(void){for(uint8_t y=0;y<8;y++)for(uint8_t x=0;x<14;x++)snake[y][x]=0;sx=4;sy=4;fx=9;fy=4;sdx=1;sdy=0;slen=3;gameover=0;snake[4][4]=3;snake[4][3]=2;snake[4][2]=1;}
#endif
#if APP_KIND == 8
static int16_t bird_y=52,bird_velocity;static uint16_t pipe_x=230;static uint8_t bird_dead,bird_score;
#endif
#if APP_KIND == 6
static char tris_status[32]="Your turn (X)";
static uint8_t tris_done;
static uint8_t tris_cursor=4;
#endif
#if APP_KIND == 9
static uint8_t mines[8][8],revealed[8][8];static uint8_t mine_dead;
static uint8_t mine_cursor_x=3,mine_cursor_y=3,mine_won;
static void mines_reset(void){for(uint8_t y=0;y<8;y++)for(uint8_t x=0;x<8;x++){mines[y][x]=0;revealed[y][x]=0;}for(uint8_t i=0;i<8;i++){mines[i][(i*3+1)%8]=1;mines[(i*5+2)%8][i]=1;}mine_dead=0;mine_won=0;mine_cursor_x=3;mine_cursor_y=3;}
static void mines_reveal(void){if(mine_dead||mine_won)return;revealed[mine_cursor_y][mine_cursor_x]=1;if(mines[mine_cursor_y][mine_cursor_x])mine_dead=1;else{uint8_t safe=0,shown=0;for(uint8_t y=0;y<8;y++)for(uint8_t x=0;x<8;x++)if(!mines[y][x]){safe++;shown+=revealed[y][x];}if(shown==safe)mine_won=1;}}
#endif
#if APP_KIND == 1
static uint8_t canvas[252*90];
#endif
static void draw_base(void){gui_restore();gui_window(&win,APP_TITLE);}
static void write_line(uint16_t x,uint16_t y,const char*s){gui_text(x,y,s,GUI_TEXT);}
static int eq(const char*a,const char*b){uint32_t i=0;while(a[i]&&a[i]==b[i])i++;return a[i]==b[i];}
static void load_editor(uint32_t argc,char**argv){path[0]=0;if(argc>1&&argv&&argv[1]){uint32_t i=0;while(argv[1][i]&&i<62){path[i]=argv[1][i];i++;}path[i]=0;}else{const char*p="/home/documents/untitled.txt";uint32_t i=0;while(p[i]){path[i]=p[i];i++;}path[i]=0;}int fd=slopos_call(SYS_FILE_OPEN,(uint32_t)path,FILE_READ,0);if(fd>=0){int n=slopos_call(SYS_FILE_READ,fd,(uint32_t)editbuf,sizeof(editbuf)-1);if(n>0)editlen=n;slopos_call(SYS_FILE_CLOSE,fd,0,0);}editpos=editlen;}
static int save_editor(void){int fd=slopos_call(SYS_FILE_OPEN,(uint32_t)path,FILE_READ|FILE_WRITE|FILE_CREATE|FILE_TRUNCATE,0);if(fd<0)return -1;int n=slopos_call(SYS_FILE_WRITE,fd,(uint32_t)editbuf,editlen);slopos_call(SYS_FILE_CLOSE,fd,0,0);return n==(int)editlen?0:-1;}
static void draw_editor(void){draw_base();gui_text(BODY_X,BODY_Y,path,GUI_MUTED);uint16_t x=BODY_X,y=BODY_Y+12,cx=x,cy=y;for(uint32_t i=0;i<=editlen&&y<win.y+win.h-12;i++){if(i==editpos){cx=x;cy=y;}if(i==editlen)break;char ch=editbuf[i];if(ch=='\n'){x=BODY_X;y+=9;continue;}if(x>win.x+win.w-14){x=BODY_X;y+=9;}if(y<win.y+win.h-12){char s[2]={ch,0};gui_text(x,y,s,GUI_TEXT);x+=6;}}gui_rect(cx,cy,1,7,GUI_TEXT);gui_button(win.x+win.w-66,win.y+win.h-20,54,15,"Save");gui_text(win.x+10,win.y+win.h-11,"arrows move",GUI_MUTED);}
static void draw_terminal(const char*command,const char*output){draw_base();gui_text(BODY_X,BODY_Y,"SlopDex terminal",GUI_TEXT);gui_text(BODY_X,BODY_Y+12,">",GUI_ACCENT);gui_text(BODY_X+9,BODY_Y+12,command,GUI_TEXT);gui_text(BODY_X,BODY_Y+30,output,GUI_TEXT);gui_text(BODY_X,BODY_Y+125,"help  ls  pwd  echo TEXT  cat PATH",GUI_MUTED);}
static void terminal_command(const char*cmd,char*out){out[0]=0;if(eq(cmd,"help")){const char*s="help ls pwd echo cat clear";while(*s)*out++=*s++;*out=0;return;}if(eq(cmd,"pwd")){const char*s="/";while(*s)*out++=*s++;*out=0;return;}if(eq(cmd,"ls")){slopos_dirent_t e;uint32_t n=0;for(uint32_t i=0;i<12;i++){if(slopos_call(SYS_DIR_READ,(uint32_t)"/home",i,(uint32_t)&e)<=0)break;if(n&&n<42)out[n++]=' ';for(uint32_t j=0;e.name[j]&&n<42;j++)out[n++]=e.name[j];}out[n]=0;return;}if(cmd[0]=='e'&&cmd[1]=='c'&&cmd[2]=='h'&&cmd[3]=='o'&&cmd[4]==' '){uint32_t i=0;while(cmd[i+5]&&i<42){out[i]=cmd[i+5];i++;}out[i]=0;return;}if(cmd[0]=='c'&&cmd[1]=='a'&&cmd[2]=='t'&&cmd[3]==' '){int fd=slopos_call(SYS_FILE_OPEN,(uint32_t)(cmd+4),FILE_READ,0);if(fd<0){const char*s="cannot open";while(*s)*out++=*s++;*out=0;return;}int n=slopos_call(SYS_FILE_READ,fd,(uint32_t)out,42);if(n<0)n=0;out[n]=0;slopos_call(SYS_FILE_CLOSE,fd,0,0);return;}const char*s="unknown command";while(*s)*out++=*s++;*out=0;}
static void draw_manager(const char*dir,slopos_dirent_t*entries,uint32_t count){draw_base();gui_text(BODY_X,BODY_Y,dir,GUI_MUTED);gui_button(win.x+win.w-43,BODY_Y-2,36,13,"Up");for(uint32_t i=0;i<count&&i<11;i++){uint16_t y=BODY_Y+14+i*10;gui_rect(BODY_X-2,y-1,258,10,(i&1)?GUI_PANEL:0x17);gui_text(BODY_X+3,y,entries[i].name,entries[i].type?GUI_ACCENT:GUI_TEXT);}}
#if APP_KIND == 6
static void draw_tris(const char*b){draw_base();gui_text(BODY_X,BODY_Y,tris_status,GUI_TEXT);for(uint32_t i=0;i<9;i++){uint16_t x=BODY_X+(i%3)*52,y=BODY_Y+21+(i/3)*30;gui_button(x,y,48,26,(char[]){b[i],0});if(i==tris_cursor){gui_rect(x,y,48,1,GUI_ACCENT);gui_rect(x,y+25,48,1,GUI_ACCENT);gui_rect(x,y,1,26,GUI_ACCENT);gui_rect(x+47,y,1,26,GUI_ACCENT);}}gui_button(BODY_X+188,BODY_Y+117,52,16,"New Game");}
static uint8_t tris_winner(const char*b,char mark){static const uint8_t lines[8][3]={{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};for(uint8_t i=0;i<8;i++)if(b[lines[i][0]]==mark&&b[lines[i][1]]==mark&&b[lines[i][2]]==mark)return 1;return 0;}
static void tris_refresh(const char*b){if(tris_winner(b,'X')){tris_done=1;const char*s="You win!";uint8_t i=0;while(s[i]){tris_status[i]=s[i];i++;}tris_status[i]=0;return;}if(tris_winner(b,'O')){tris_done=1;const char*s="Computer wins";uint8_t i=0;while(s[i]){tris_status[i]=s[i];i++;}tris_status[i]=0;return;}uint8_t open=0;for(uint8_t i=0;i<9;i++)if(b[i]>='1'&&b[i]<='9')open++;if(!open){tris_done=1;const char*s="Draw";uint8_t i=0;while(s[i]){tris_status[i]=s[i];i++;}tris_status[i]=0;}else{const char*s="Your turn (X)";uint8_t i=0;while(s[i]){tris_status[i]=s[i];i++;}tris_status[i]=0;}}
static void tris_place(char*b){if(tris_done||b[tris_cursor]<'1'||b[tris_cursor]>'9')return;b[tris_cursor]='X';tris_refresh(b);if(tris_done)return;uint8_t i=0;while(i<9&&!(b[i]>='1'&&b[i]<='9'))i++;if(i<9){b[i]='O';tris_refresh(b);}}
#endif
#if APP_KIND == 1
static void draw_paint(void){draw_base();gui_text(BODY_X,BODY_Y,"Paint with the mouse; choose Color or Save.",GUI_TEXT);gui_rect(BODY_X,BODY_Y+14,252,90,0x01);for(uint16_t y=0;y<90;y++)for(uint16_t x=0;x<252;x++)if(canvas[y*252+x])gui_pixel(BODY_X+x,BODY_Y+14+y,canvas[y*252+x]);gui_button(BODY_X+4,BODY_Y+108,50,16,"Save");gui_button(BODY_X+60,BODY_Y+108,62,16,"Color");}
static int save_paint(void){uint8_t h[54]={0};uint8_t row[756];uint32_t size=54+sizeof(canvas)*3;h[0]='B';h[1]='M';for(int i=0;i<4;i++){h[2+i]=size>>(8*i);h[18+i]=252u>>(8*i);h[22+i]=90u>>(8*i);h[34+i]=sizeof(row)*90u>>(8*i);}h[10]=54;h[14]=40;h[26]=1;h[28]=24;int fd=slopos_call(SYS_FILE_OPEN,(uint32_t)"/home/pictures/Paint.bmp",FILE_READ|FILE_WRITE|FILE_CREATE|FILE_TRUNCATE,0);if(fd<0)return -1;if(slopos_call(SYS_FILE_WRITE,fd,(uint32_t)h,54)!=54)return -1;for(int y=89;y>=0;y--){for(int x=0;x<252;x++){uint8_t c=canvas[y*252+x];row[x*3]=(c&3)*85;row[x*3+1]=((c>>2)&7)*36;row[x*3+2]=((c>>5)&7)*36;}if(slopos_call(SYS_FILE_WRITE,fd,(uint32_t)row,sizeof(row))!=(int)sizeof(row))return -1;}slopos_call(SYS_FILE_CLOSE,fd,0,0);return 0;}
#endif
#if APP_KIND == 7
static void draw_snake(void){draw_base();gui_text(BODY_X,BODY_Y,"Arrows/WASD move; R restarts",GUI_TEXT);for(uint8_t y=0;y<8;y++)for(uint8_t x=0;x<14;x++){uint16_t px=BODY_X+x*16,py=BODY_Y+18+y*10;uint8_t c=snake[y][x]?0x2F:0x18;if(x==fx&&y==fy)c=0x3C;gui_rect(px,py,14,8,c);}gui_button(BODY_X+5,BODY_Y+103,30,16,"<");gui_button(BODY_X+40,BODY_Y+103,30,16,"UP");gui_button(BODY_X+75,BODY_Y+103,30,16,">");gui_button(BODY_X+40,BODY_Y+120,30,16,"DN");if(gameover)gui_text(BODY_X+120,BODY_Y+109,"Game over",GUI_TEXT);}
#endif
#if APP_KIND == 8
static uint8_t flappy_gap_top(void){return (uint8_t)(16u+((pipe_x/20u)%5u)*5u);}
static void draw_flappy(void){draw_base();gui_text(BODY_X,BODY_Y,"Space/W: flap   R: restart",GUI_TEXT);gui_rect(BODY_X,BODY_Y+18,252,116,0x1F);uint16_t px=BODY_X+pipe_x;uint8_t top=flappy_gap_top();gui_rect(px,BODY_Y+18,14,top,0x2A);gui_rect(px,BODY_Y+18+top+38,14,78-top-38,0x2A);gui_rect(BODY_X+24,BODY_Y+18+bird_y,12,8,bird_dead?0x04:0x3C);gui_button(BODY_X+4,BODY_Y+137,48,18,"Flap");gui_button(BODY_X+60,BODY_Y+137,52,18,"Restart");gui_text(BODY_X+127,BODY_Y+143,"Score:",GUI_TEXT);gui_text(BODY_X+166,BODY_Y+143,(char[]){'0'+(bird_score/10)%10,'0'+bird_score%10,0},GUI_TEXT);if(bird_dead)gui_text(BODY_X+118,BODY_Y+27,"Game over",GUI_TEXT);}
static uint16_t pit_read_count(void){uint8_t lo,hi;__asm__ volatile("outb %0,$0x43"::"a"((uint8_t)0));__asm__ volatile("inb $0x40,%0":"=a"(lo));__asm__ volatile("inb $0x40,%0":"=a"(hi));return (uint16_t)(lo|((uint16_t)hi<<8));}
static void flappy_step_wait(void){uint16_t count=59659;__asm__ volatile("outb %0,$0x43"::"a"((uint8_t)0x34));__asm__ volatile("outb %0,$0x40"::"a"((uint8_t)count));__asm__ volatile("outb %0,$0x40"::"a"((uint8_t)(count>>8)));uint16_t before=pit_read_count();while(before>=count)before=pit_read_count();while(pit_read_count()<=before){}}
static void flappy_reset(void){bird_y=52;bird_velocity=0;pipe_x=230;bird_dead=0;bird_score=0;}
#endif
#if APP_KIND == 9
static void draw_mines(void){draw_base();gui_text(BODY_X,BODY_Y,"Arrows/WASD move; Enter reveals; R resets",GUI_TEXT);for(uint8_t y=0;y<8;y++)for(uint8_t x=0;x<8;x++){uint16_t px=BODY_X+x*22,py=BODY_Y+16+y*15;if(revealed[y][x]){uint8_t c=mines[y][x]?0x04:0x18;gui_rect(px,py,20,13,c);if(mines[y][x])gui_text(px+6,py+4,"*",GUI_WHITE);else{uint8_t near=0;for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){int ax=x+dx,ay=y+dy;if(ax>=0&&ax<8&&ay>=0&&ay<8)near+=mines[ay][ax];}if(near)gui_text(px+6,py+4,(char[]){'0'+near,0},GUI_TEXT);}}else gui_button(px,py,20,13," ");if(x==mine_cursor_x&&y==mine_cursor_y){gui_rect(px,py,20,1,GUI_ACCENT);gui_rect(px,py+12,20,1,GUI_ACCENT);gui_rect(px,py,1,13,GUI_ACCENT);gui_rect(px+19,py,1,13,GUI_ACCENT);}}if(mine_dead)gui_text(BODY_X+188,BODY_Y+28,"Boom - R resets",GUI_TEXT);else if(mine_won)gui_text(BODY_X+188,BODY_Y+28,"You win!",GUI_TEXT);}
#endif
static void draw_game(const char*title,uint32_t score){draw_base();gui_text(BODY_X,BODY_Y,title,GUI_TEXT);gui_text(BODY_X,BODY_Y+14,"Use the arrow buttons or WASD.",GUI_MUTED);gui_text(BODY_X,BODY_Y+28,"Score:",GUI_TEXT);char d[4]={'0'+(score/100)%10,'0'+(score/10)%10,'0'+score%10,0};gui_text(BODY_X+42,BODY_Y+28,d,GUI_TEXT);gui_button(BODY_X+12,BODY_Y+55,35,25,"<");gui_button(BODY_X+57,BODY_Y+55,35,25,"UP");gui_button(BODY_X+102,BODY_Y+55,35,25,">");gui_button(BODY_X+57,BODY_Y+85,35,25,"DN");}
void __attribute__((section(".text.start"))) _start(uint32_t argc,char**argv){gui_start();gui_input_t e={0};int32_t k;uint8_t dirty=1;
#if APP_KIND == 5
load_editor(argc,argv);
#endif
#if APP_KIND == 0
char command[48]={0},output[48]={0};uint32_t clen=0;
#endif
#if APP_KIND == 4
char dir[64]="/home";slopos_dirent_t entries[12];uint32_t count=0;
#endif
#if APP_KIND == 6
char board[9]="123456789";
#endif
#if APP_KIND == 1
uint8_t ink=0x3F;
#endif
uint32_t score=0;
#if APP_KIND == 0
 draw_terminal(command,output);
#elif APP_KIND == 4
 count=0;for(uint32_t i=0;i<12;i++){if(slopos_call(SYS_DIR_READ,(uint32_t)dir,i,(uint32_t)&entries[count])<=0)break;count++;}draw_manager(dir,entries,count);
#elif APP_KIND == 5
 draw_editor();
#elif APP_KIND == 6
 draw_tris(board);
#elif APP_KIND == 1
 draw_paint();
#elif APP_KIND == 7
 snake_reset();draw_snake();
#elif APP_KIND == 8
 draw_flappy();
#elif APP_KIND == 9
 mines_reset();draw_mines();
#else
 draw_game(APP_TITLE,score);
#endif
 gui_cursor(gui_mouse_x,gui_mouse_y);
 for(;;){k=gui_poll(&e);if(k>=0||e.dx||e.dy||e.pressed)dirty=1;if(gui_window_close(&win,&e)){gui_end();return;}gui_window_drag(&win,&e);
#if APP_KIND == 0
 if(KEY(k)=='\r'||KEY(k)=='\n'){terminal_command(command,output);clen=0;command[0]=0;dirty=1;}else if(KEY(k)=='\b'&&clen){command[--clen]=0;dirty=1;}else if(KEY(k)>=32&&KEY(k)<127&&clen<44){command[clen++]=(char)KEY(k);command[clen]=0;dirty=1;}
#elif APP_KIND == 1
 if(gui_hit(BODY_X+60,BODY_Y+108,62,16,&e)){ink=(uint8_t)(ink+17);dirty=1;}if(gui_hit(BODY_X+4,BODY_Y+108,50,16,&e)){(void)save_paint();dirty=1;}if((e.buttons&1u)&&e.x>=BODY_X&&e.x<BODY_X+252&&e.y>=BODY_Y+14&&e.y<BODY_Y+104){uint16_t px=e.x-BODY_X,py=e.y-(BODY_Y+14);canvas[py*252+px]=ink;gui_rect(e.x,e.y,2,2,ink);dirty=0;}
#elif APP_KIND == 4
 if(e.pressed&1u){if(gui_hit(win.x+win.w-43,BODY_Y-2,36,13,&e)){uint32_t n=0;while(dir[n])n++;if(n>5){while(n&&dir[n-1]!='/')n--;if(n>1)n--;dir[n]=0;count=0;for(uint32_t j=0;j<12;j++){if(slopos_call(SYS_DIR_READ,(uint32_t)dir,j,(uint32_t)&entries[count])<=0)break;count++;}dirty=1;}}else if(e.y>=BODY_Y+14&&e.y<BODY_Y+14+count*10){uint32_t ix=(e.y-(BODY_Y+14))/10;if(entries[ix].type){uint32_t n=0;while(dir[n])n++;if(n>1)dir[n++]='/';for(uint32_t j=0;entries[ix].name[j]&&n<62;j++)dir[n++]=entries[ix].name[j];dir[n]=0;count=0;for(uint32_t j=0;j<12;j++){if(slopos_call(SYS_DIR_READ,(uint32_t)dir,j,(uint32_t)&entries[count])<=0)break;count++;}dirty=1;}else{uint32_t n=0;while(dir[n]&&n<62){path[n]=dir[n];n++;}if(n>1)path[n++]='/';for(uint32_t j=0;entries[ix].name[j]&&n<62;j++)path[n++]=entries[ix].name[j];path[n]=0;char*av[2]={(char*)"texteditor",path};int pid=slopos_call(SYS_PROC_EXEC,(uint32_t)"/apps/texteditor",2,(uint32_t)av);if(pid>0)(void)slopos_call(SYS_PROC_WAIT,pid,0,0);dirty=1;}}}
#elif APP_KIND == 5
 if((k>>8)==0x4b&&editpos){editpos--;dirty=1;}else if((k>>8)==0x4d&&editpos<editlen){editpos++;dirty=1;}else if(KEY(k)==19){(void)save_editor();dirty=1;}else if(gui_hit(win.x+win.w-66,win.y+win.h-20,54,15,&e)){(void)save_editor();dirty=1;}else if(KEY(k)=='\b'&&editpos){editpos--;for(uint32_t i=editpos;i+1<editlen;i++)editbuf[i]=editbuf[i+1];editlen--;dirty=1;}else if(KEY(k)=='\r'||KEY(k)=='\n'||(KEY(k)>=32&&KEY(k)<127)){if(editlen<sizeof(editbuf)-1){for(uint32_t i=editlen;i>editpos;i--)editbuf[i]=editbuf[i-1];editbuf[editpos++]=(KEY(k)=='\r'||KEY(k)=='\n')?'\n':(char)KEY(k);editlen++;dirty=1;}}
#elif APP_KIND == 6
 {uint8_t place=0;if(k>=0){uint8_t scan=(uint8_t)(k>>8),ch=(uint8_t)k;if(scan==0x4B||ch=='a'){if(tris_cursor%3)tris_cursor--;}else if(scan==0x4D||ch=='d'){if(tris_cursor%3<2)tris_cursor++;}else if(scan==0x48||ch=='w'){if(tris_cursor>=3)tris_cursor-=3;}else if(scan==0x50||ch=='s'){if(tris_cursor<6)tris_cursor+=3;}else if(ch=='\r'||ch=='\n')place=1;dirty=1;}if(e.pressed&1u){if(gui_hit(BODY_X+188,BODY_Y+117,52,16,&e)){for(uint8_t i=0;i<9;i++)board[i]=(char)('1'+i);tris_done=0;tris_cursor=4;tris_refresh(board);dirty=1;}else for(uint32_t i=0;i<9;i++){uint16_t x=BODY_X+(i%3)*52,y=BODY_Y+21+(i/3)*30;if(e.x>=x&&e.x<x+48&&e.y>=y&&e.y<y+26){tris_cursor=(uint8_t)i;place=1;dirty=1;break;}}}if(place){tris_place(board);dirty=1;}}
#elif APP_KIND == 7
 if(k>=0&&KEY(k)=='r'){snake_reset();dirty=1;}else if(!gameover&&(k>=0||e.pressed)){int8_t ndx=sdx,ndy=sdy;uint8_t scan=k>=0?(uint8_t)(k>>8):0;if(KEY(k)=='w'||scan==0x48)ndy=-1,ndx=0;else if(KEY(k)=='s'||scan==0x50)ndy=1,ndx=0;else if(KEY(k)=='a'||scan==0x4B)ndx=-1,ndy=0;else if(KEY(k)=='d'||scan==0x4D)ndx=1,ndy=0;else if((e.pressed&1u)&&e.y>=BODY_Y+103){if(e.x<BODY_X+38)ndx=-1,ndy=0;else if(e.x<BODY_X+72)ndx=0,ndy=-1;else if(e.x<BODY_X+110)ndx=1,ndy=0;else if(e.y>=BODY_Y+120)ndx=0,ndy=1;}else ndx=sdx,ndy=sdy;if(ndx==-sdx&&ndy==-sdy){ndx=sdx;ndy=sdy;}sdx=ndx;sdy=ndy;int nx=(int)sx+sdx,ny=(int)sy+sdy;if(nx<0||nx>=14||ny<0||ny>=8||snake[ny][nx])gameover=1;else{uint8_t ate=nx==fx&&ny==fy;for(int yy=0;yy<8;yy++)for(int xx=0;xx<14;xx++)if(snake[yy][xx]>0)snake[yy][xx]--;if(ate&&slen<100){slen++;fx=(fx+5)%14;fy=(fy+3)%8;}snake[ny][nx]=(uint8_t)slen;sx=nx;sy=ny;}}
#elif APP_KIND == 8
 if((k>=0&&(KEY(k)==' '||KEY(k)=='w'||(uint8_t)(k>>8)==0x48))||(e.pressed&1u&&gui_hit(BODY_X+4,BODY_Y+137,48,18,&e))){if(!bird_dead)bird_velocity=-6;}if((k>=0&&KEY(k)=='r')||(e.pressed&1u&&gui_hit(BODY_X+60,BODY_Y+137,52,18,&e))){flappy_reset();dirty=1;}
 flappy_step_wait();if(!bird_dead){bird_velocity++;if(bird_velocity>5)bird_velocity=5;bird_y+=bird_velocity;if(pipe_x>3)pipe_x-=3;else{pipe_x=230;if(bird_score<99)bird_score++;}if(bird_y<0){bird_y=0;bird_velocity=0;}if(bird_y>101)bird_dead=1;if(pipe_x<36&&pipe_x+14>24&&(bird_y<flappy_gap_top()||bird_y+8>flappy_gap_top()+38))bird_dead=1;dirty=1;}
#elif APP_KIND == 9
 {uint8_t reveal=0;if(k>=0){uint8_t scan=(uint8_t)(k>>8),ch=(uint8_t)k;if(ch=='r'){mines_reset();dirty=1;}else if(scan==0x4B||ch=='a'){if(mine_cursor_x)mine_cursor_x--;}else if(scan==0x4D||ch=='d'){if(mine_cursor_x<7)mine_cursor_x++;}else if(scan==0x48||ch=='w'){if(mine_cursor_y)mine_cursor_y--;}else if(scan==0x50||ch=='s'){if(mine_cursor_y<7)mine_cursor_y++;}else if(ch=='\r'||ch=='\n'||ch==' ')reveal=1;dirty=1;}if((e.pressed&1u)&&e.x>=BODY_X&&e.x<BODY_X+176&&e.y>=BODY_Y+16&&e.y<BODY_Y+136){mine_cursor_x=(e.x-BODY_X)/22;mine_cursor_y=(e.y-(BODY_Y+16))/15;reveal=1;dirty=1;}if(reveal){mines_reveal();dirty=1;}}
#endif
 if(dirty){
#if APP_KIND == 0
 draw_terminal(command,output);
#elif APP_KIND == 1
 draw_paint();
#elif APP_KIND == 4
 draw_manager(dir,entries,count);
#elif APP_KIND == 5
 draw_editor();
#elif APP_KIND == 6
 draw_tris(board);
#elif APP_KIND == 7
 draw_snake();
#elif APP_KIND == 8
 draw_flappy();
#elif APP_KIND == 9
 draw_mines();
#else
 draw_game(APP_TITLE,score);
#endif
 gui_cursor(gui_mouse_x,gui_mouse_y);dirty=0;
 }
 (void)slopos_call(SYS_YIELD,0,0,0);
 }
}
