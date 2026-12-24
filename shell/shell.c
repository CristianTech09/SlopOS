#include <stdint.h>
#include "syscall.h"

#define LINE_SIZE 80
#define SCRIPT_SIZE 2048
#define VARIABLE_COUNT 8
#define VARIABLE_NAME 16
#define VARIABLE_VALUE 64

static char variable_names[VARIABLE_COUNT][VARIABLE_NAME];
static char variable_values[VARIABLE_COUNT][VARIABLE_VALUE];
static char current_directory[64] = "/";

static int equal(const char *a, const char *b) {
    uint32_t i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}
static uint32_t length(const char *s) { uint32_t n = 0; while (s[n]) ++n; return n; }
static void print(const char *s) { (void)slopos_call(SYS_VGA_WRITE, (uint32_t)s, 0x0F, 0); }
static void print_line(const char *s) { print(s); print("\n"); }
static void print_number(uint32_t value) {
    char digits[11];
    uint32_t count = 0;
    do { digits[count++] = (char)('0' + value % 10); value /= 10; } while (value);
    while (count) { char out[2] = {digits[--count], '\0'}; print(out); }
}
static void print_heap_usage(void) {
    slopos_sysinfo_t info;
    if (slopos_call(SYS_SYSINFO, (uint32_t)&info, 0, 0) < 0) {
        print_line("free: system information unavailable");
        return;
    }
    print("Heap: "); print_number(info.heap_used_bytes); print(" bytes used, ");
    print_number(info.heap_total_bytes - info.heap_used_bytes);
    print(" bytes free / "); print_number(info.heap_total_bytes);
    print_line(" bytes total");
}
static int resolve_path(const char *input, char *output) {
    if (!input || !input[0]) return -1;
    uint32_t used = 0;
    if (input[0] == '/') output[used++] = '/';
    else {
        used = length(current_directory);
        if (used > 63) return -1;
        for (uint32_t i = 0; i < used; ++i) output[i] = current_directory[i];
    }
    output[used] = '\0';

    for (uint32_t i = 0; input[i];) {
        while (input[i] == '/') ++i;
        if (!input[i]) break;
        uint32_t start = i;
        while (input[i] && input[i] != '/') ++i;
        uint32_t component_length = i - start;
        if (component_length == 1 && input[start] == '.') continue;
        if (component_length == 2 && input[start] == '.' && input[start + 1] == '.') {
            if (used > 1) {
                while (used > 1 && output[used - 1] != '/') --used;
                if (used > 1) --used;
                output[used] = '\0';
            }
            continue;
        }
        uint32_t separator = used > 1 ? 1u : 0u;
        if (used + separator + component_length > 63) return -1;
        if (separator) output[used++] = '/';
        for (uint32_t j = 0; j < component_length; ++j)
            output[used++] = input[start + j];
        output[used] = '\0';
    }
    return 0;
}
static char *token(char **cursor) {
    while (**cursor == ' ' || **cursor == '\t') ++*cursor;
    if (!**cursor) return 0;
    char *result = *cursor;
    while (**cursor && **cursor != ' ' && **cursor != '\t') ++*cursor;
    if (**cursor) *(*cursor)++ = '\0';
    return result;
}
static void list_directory(const char *path) {
    slopos_dirent_t entry;
    for (uint32_t i = 0; i < 16; ++i) {
        int32_t result = slopos_call(SYS_DIR_READ, (uint32_t)path, i, (uint32_t)&entry);
        if (result <= 0) { if (result < 0) print_line("ls: cannot open directory"); break; }
        print(entry.name); if (entry.type == SLOPOS_ENTRY_DIRECTORY) print("/"); print("\n");
    }
}
static void cat_file(const char *path) {
    int32_t fd = slopos_call(SYS_FILE_OPEN, (uint32_t)path, FILE_READ, 0);
    if (fd < 0) { print_line("cat: cannot open file"); return; }
    char buffer[129];
    for (;;) { int32_t n = slopos_call(SYS_FILE_READ, fd, (uint32_t)buffer, 128); if (n <= 0) break; buffer[n] = 0; print(buffer); }
    (void)slopos_call(SYS_FILE_CLOSE, fd, 0, 0);
}
static void copy_file(const char *source, const char *destination) {
    if (equal(source, destination)) { print_line("cp: source and destination are identical"); return; }
    int32_t in = slopos_call(SYS_FILE_OPEN, (uint32_t)source, FILE_READ, 0);
    if (in < 0) { print_line("cp: cannot open source"); return; }
    int32_t out = slopos_call(SYS_FILE_OPEN, (uint32_t)destination, FILE_READ|FILE_WRITE|FILE_CREATE|FILE_TRUNCATE, 0);
    if (out < 0) { (void)slopos_call(SYS_FILE_CLOSE, in, 0, 0); print_line("cp: cannot create destination"); return; }
    char buffer[128]; int ok = 1;
    for (;;) { int32_t n = slopos_call(SYS_FILE_READ, in, (uint32_t)buffer, sizeof(buffer)); if (n <= 0) break;
        if (slopos_call(SYS_FILE_WRITE, out, (uint32_t)buffer, n) != n) { ok = 0; break; } }
    (void)slopos_call(SYS_FILE_CLOSE, in, 0, 0); (void)slopos_call(SYS_FILE_CLOSE, out, 0, 0);
    if (!ok) print_line("cp: write failed");
}
static void touch_file(const char *path) {
    int32_t fd = slopos_call(SYS_FILE_OPEN, (uint32_t)path, FILE_READ|FILE_WRITE|FILE_CREATE, 0);
    if (fd < 0) print_line("touch: cannot create file"); else (void)slopos_call(SYS_FILE_CLOSE, fd, 0, 0);
}
static int remove_path(const char *path, int recursive) {
    if (equal(path, "/")) { print_line("rm: cannot remove root"); return -1; }
    slopos_dirent_t entry;
    int32_t status = slopos_call(SYS_DIR_READ, (uint32_t)path, 0, (uint32_t)&entry);
    if (status >= 0) {
        if (!recursive) { print_line("rm: is a directory (use -r)"); return -1; }
        while ((status = slopos_call(SYS_DIR_READ, (uint32_t)path, 0, (uint32_t)&entry)) > 0) {
            char child[64]; uint32_t n = length(path);
            for (uint32_t i=0;i<n;i++) child[i]=path[i];
            if (!(n==1 && path[0]=='/')) child[n++]='/';
            for (uint32_t i=0;entry.name[i];i++) { if(n>=63) { print_line("rm: path too long"); return -1; } child[n++]=entry.name[i]; }
            child[n]=0; if (remove_path(child,1)<0) return -1;
        }
        if (status < 0 || slopos_call(SYS_DIR_RMDIR,(uint32_t)path,0,0)<0) { print_line("rm: cannot remove directory"); return -1; }
        return 0;
    }
    if (slopos_call(SYS_FILE_DELETE,(uint32_t)path,0,0)<0) { print_line("rm: cannot remove file"); return -1; }
    return 0;
}
static void run_external(char **argv, uint32_t argc) {
    char path[64];
    char editor_argument[64];
    uint32_t n = length(argv[0]);
    int explicit_path = 0;
    for (uint32_t i = 0; i < n; ++i)
        if (argv[0][i] == '/') explicit_path = 1;
    if (!n || argc > 16) {
        print_line("slopsh: invalid command or too many arguments");
        return;
    }
    if (explicit_path) {
        if (resolve_path(argv[0], path) < 0) {
            print_line("slopsh: executable path is too long or invalid");
            return;
        }
    } else {
        if (n > 26) {
            print_line("slopsh: command name too long");
            return;
        }
        path[0]='/'; path[1]='b'; path[2]='i'; path[3]='n'; path[4]='/';
        for (uint32_t i = 0; i < n; ++i) path[5 + i] = argv[0][i];
        path[5 + n] = '\0';
        /* Bare names search system commands first, then the GUI app directory. */
        int32_t fd = slopos_call(SYS_FILE_OPEN, (uint32_t)path, FILE_READ, 0);
        if (fd >= 0) {
            (void)slopos_call(SYS_FILE_CLOSE, fd, 0, 0);
        } else {
            path[0]='/'; path[1]='a'; path[2]='p'; path[3]='p'; path[4]='s'; path[5]='/';
            for (uint32_t i = 0; i < n; ++i) path[6 + i] = argv[0][i];
            path[6 + n] = '\0';
        }
    }
    const char *command_name = argv[0];
    for (uint32_t i = 0; argv[0][i]; ++i)
        if (argv[0][i] == '/') command_name = argv[0] + i + 1;
    if (argc > 1 && (equal(command_name, "sloptxt") || equal(command_name, "brainfuck") ||
                     equal(command_name, "texteditor"))) {
        if (resolve_path(argv[1], editor_argument) < 0) {
            print_line("slopsh: argument file path is too long or invalid");
            return;
        }
        argv[1] = editor_argument;
    }
    int32_t pid=slopos_call(SYS_PROC_EXEC,(uint32_t)path,argc,(uint32_t)argv);
    if(pid<0) { print("slopsh: cannot execute: "); print_line(argv[0]); return; }
    (void)slopos_call(SYS_PROC_WAIT,pid,0,0);
}
static int set_variable(const char *name, const char *value) {
    uint32_t slot=VARIABLE_COUNT;
    for(uint32_t i=0;i<VARIABLE_COUNT;i++) { if(equal(variable_names[i],name)) {slot=i;break;} if(!variable_names[i][0]&&slot==VARIABLE_COUNT) slot=i; }
    if(slot==VARIABLE_COUNT || !name[0] || length(name)>=VARIABLE_NAME || length(value)>=VARIABLE_VALUE) return -1;
    uint32_t i=0; do {variable_names[slot][i]=name[i];} while(name[i++]);
    i=0; do {variable_values[slot][i]=value[i];} while(value[i++]); return 0;
}
static const char *get_variable(const char *name) { for(uint32_t i=0;i<VARIABLE_COUNT;i++) if(variable_names[i][0]&&equal(variable_names[i],name)) return variable_values[i]; return ""; }
static void expand_variables(const char *input, char *output, uint32_t capacity) {
    uint32_t out=0;
    for(uint32_t i=0;input[i]&&out+1<capacity;) {
        if(input[i]=='$') {
            ++i; char name[VARIABLE_NAME]; uint32_t n=0; int braced=input[i]=='{'; if(braced) ++i;
            while(input[i]&&((input[i]>='A'&&input[i]<='Z')||(input[i]>='a'&&input[i]<='z')||(input[i]>='0'&&input[i]<='9')||input[i]=='_')&&n+1<sizeof(name)) name[n++]=input[i++];
            name[n]=0; if(braced&&input[i]=='}') ++i;
            const char *value=get_variable(name); for(uint32_t j=0;value[j]&&out+1<capacity;j++) output[out++]=value[j];
        } else output[out++]=input[i++];
    }
    output[out]=0;
}
static int file_exists(const char *path) {
    char absolute[64];
    if (resolve_path(path, absolute) < 0) return 0;
    int32_t fd=slopos_call(SYS_FILE_OPEN,(uint32_t)absolute,FILE_READ,0); if(fd>=0) { (void)slopos_call(SYS_FILE_CLOSE,fd,0,0); return 1; }
    slopos_dirent_t entry; return slopos_call(SYS_DIR_READ,(uint32_t)absolute,0,(uint32_t)&entry)>=0;
}
static int condition(char *text) {
    char *p=text; char *left=token(&p); if(!left) return 0;
    if(equal(left,"true")) return 1;
    if(equal(left,"false")) return 0;
    if(equal(left,"exists")) { char *path=token(&p); return path&&file_exists(path); }
    char *op=token(&p); char *right=token(&p);
    return op&&right&&equal(op,"==")&&equal(left,right);
}
static int execute_command(char *line) {
    char *cursor=line; char *argv[16]; uint32_t argc=0;
    while(argc<16&&(argv[argc]=token(&cursor))!=0) ++argc;
    if(!argc) return 0;
    if(equal(argv[0],"echo")) {
        for(uint32_t i=1;i<argc;i++){if(i>1)print(" ");print(argv[i]);}
        print("\n");
    }
    else if(equal(argv[0],"set")) { if(argc<3||set_variable(argv[1],argv[2])<0) print_line("usage: set NAME value"); }
    else if(equal(argv[0],"read")) {
        if(argc!=2) print_line("usage: read NAME"); else { char value[VARIABLE_VALUE]; uint32_t n=0; print("? ");
            while(n+1<sizeof(value)){ int32_t key=slopos_call(SYS_KEY_READ,0,0,0); if(key=='\n'){print("\n");break;} if(key=='\b'){if(n){--n;print("\b");}continue;} if(key>=32&&key<127){value[n++]=(char)key;char c[2]={(char)key,0};print(c);} }
            value[n]=0; if(set_variable(argv[1],value)<0) print_line("read: invalid variable"); }
    }
    else if(equal(argv[0],"help")) print_line("help cd ls cat cp mkdir rm [-r] touch pwd free fetch echo set read if/else/fi reboot shutdown exit");
    else if(equal(argv[0],"cd")) {
        char target[64];
        if (argc > 2) print_line("usage: cd [directory]");
        else if (resolve_path(argc == 1 ? "/" : argv[1], target) < 0)
            print_line("cd: path is too long or invalid");
        else {
            slopos_dirent_t entry;
            if (slopos_call(SYS_DIR_READ, (uint32_t)target, 0, (uint32_t)&entry) < 0)
                print_line("cd: not a directory");
            else {
                uint32_t i = 0;
                do { current_directory[i] = target[i]; } while (target[i++]);
            }
        }
    }
    else if(equal(argv[0],"pwd")) print_line(current_directory);
    else if(equal(argv[0],"free")) print_heap_usage();
    else if(equal(argv[0],"clear")) (void)slopos_call(SYS_VGA_CLEAR,0x07,0,0);
    else if(equal(argv[0],"ls")) {
        char path[64];
        if (resolve_path(argc > 1 ? argv[1] : current_directory, path) < 0)
            print_line("ls: path is too long or invalid");
        else list_directory(path);
    }
    else if(equal(argv[0],"cat")) {
        char path[64];
        if(argc<2) print_line("usage: cat path");
        else if(resolve_path(argv[1],path)<0) print_line("cat: path is too long or invalid");
        else cat_file(path);
    }
    else if(equal(argv[0],"cp")) {
        char source[64], destination[64];
        if(argc<3) print_line("usage: cp source destination");
        else if(resolve_path(argv[1],source)<0||resolve_path(argv[2],destination)<0)
            print_line("cp: path is too long or invalid");
        else copy_file(source,destination);
    }
    else if(equal(argv[0],"mkdir")) {
        char path[64];
        if(argc<2||resolve_path(argv[1],path)<0||slopos_call(SYS_DIR_MKDIR,(uint32_t)path,0,0)<0) print_line("mkdir: failed");
    }
    else if(equal(argv[0],"rm")) {
        char path[64];
        if(argc>2&&equal(argv[1],"-r")) {
            if(resolve_path(argv[2],path)<0) print_line("rm: path is too long or invalid");
            else (void)remove_path(path,1);
        } else if(argc==2) {
            if(resolve_path(argv[1],path)<0) print_line("rm: path is too long or invalid");
            else (void)remove_path(path,0);
        } else print_line("usage: rm [-r] path");
    }
    else if(equal(argv[0],"touch")) {
        char path[64];
        if(argc<2) print_line("usage: touch path");
        else if(resolve_path(argv[1],path)<0) print_line("touch: path is too long or invalid");
        else touch_file(path);
    }
    else if(equal(argv[0],"shutdown")) (void)slopos_call(SYS_SHUTDOWN,0,0,0);
    else if(equal(argv[0],"reboot")) (void)slopos_call(SYS_REBOOT,0,0,0);
    else if(equal(argv[0],"exit")) { (void)slopos_call(SYS_EXIT,0,0,0); return 1; }
    else run_external(argv,argc);
    return 0;
}
static int execute_script(const char *path) {
    int32_t fd=slopos_call(SYS_FILE_OPEN,(uint32_t)path,FILE_READ,0);
    if(fd<0){print("slopsh: cannot open script: ");print_line(path);return -1;}
    static char script[SCRIPT_SIZE]; int32_t total=0;
    while(total<(int32_t)sizeof(script)-1){int32_t n=slopos_call(SYS_FILE_READ,fd,(uint32_t)(script+total),sizeof(script)-1-total);if(n<=0)break;total+=n;}
    (void)slopos_call(SYS_FILE_CLOSE,fd,0,0); script[total]=0;
    int active=1, parent_active[8], condition_value[8]; uint32_t depth=0;
    for(uint32_t start=0;start<(uint32_t)total;) {
        char line[LINE_SIZE],expanded[LINE_SIZE]; uint32_t n=0;
        while(script[start]&&script[start]!='\n'&&n+1<sizeof(line)) line[n++]=script[start++];
        while(script[start]&&script[start]!='\n') ++start;
        if(script[start]=='\n')++start;
        if(n&&line[n-1]=='\r')--n;
        line[n]=0;
        char *p=line; while(*p==' '||*p=='\t')++p; if(!*p||*p=='#')continue;
        if(p[0]=='i'&&p[1]=='f'&&(p[2]==' '||p[2]=='\t')) {
            if(depth>=8){print_line("slopsh: if nesting too deep");return -1;}
            parent_active[depth]=active; condition_value[depth]=0;
            if(active){char condline[LINE_SIZE];expand_variables(p+3,condline,sizeof(condline));condition_value[depth]=condition(condline);}
            active=parent_active[depth]&&condition_value[depth];++depth;continue;
        }
        if(equal(p,"else")){if(!depth){print_line("slopsh: unexpected else");return -1;}active=parent_active[depth-1]&&!condition_value[depth-1];continue;}
        if(equal(p,"fi")){if(!depth){print_line("slopsh: unexpected fi");return -1;}--depth;active=parent_active[depth];continue;}
        if(!active)continue;
        expand_variables(p,expanded,sizeof(expanded));
        char *assign=expanded; while(*assign&&*assign!='='&&*assign!=' '&&*assign!='\t')++assign;
        if(*assign=='='){*assign++=0;while(*assign==' ')++assign;if(set_variable(expanded,assign)<0)print_line("slopsh: invalid assignment");continue;}
        if(execute_command(expanded)) return 0;
    }
    if(depth) print_line("slopsh: missing fi");
    return 0;
}
static void interactive(void) {
    static char line[LINE_SIZE]; print_line("SlopOS slopsh: type help for commands.");
    for(;;){print(current_directory);print(" > ");uint32_t used=0;
        for(;;){int32_t key=slopos_call(SYS_KEY_READ,0,0,0);if(key=='\n'){print("\n");line[used]=0;break;}if(key=='\b'){if(used){--used;print("\b");}continue;}
            if(key>=32&&key<127&&used+1<sizeof(line)){line[used++]=(char)key;char c[2]={(char)key,0};print(c);}}
        if(execute_command(line))return;
    }
}
void __attribute__((section(".text.start"))) _start(uint32_t argc, char **argv) {
    if(argc>1) (void)execute_script(argv[1]); else interactive();
}
