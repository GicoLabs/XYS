#include "xys/boot/boot_info.hpp"
#include "xys/system/system_manager.hpp"
#include "xys/browser/browser.hpp"
using u8 = unsigned char;
using u16 = unsigned short;
using u32 = unsigned int;
using i32 = int;
using u64 = unsigned long long;
using usize = unsigned long long;
namespace xys::ui {
namespace {
constexpr u64 framebuffer_limit = 0x100000000ull;
void serial_out(u16 port,u8 value) { __asm__ volatile("outb %0, %1" : : "a"(value),"d"(port)); }
void serial_write(const char* text) {
    while(text && *text) { if(*text=='\n') serial_out(0x3F8,'\r'); serial_out(0x3F8,static_cast<u8>(*text++)); }
}
void serial_hex(u64 value) {
    static constexpr char digits[]="0123456789ABCDEF";
    serial_write("0x");
    for(int shift=60;shift>=0;shift-=4) { const char c[2]={digits[(value>>shift)&0xF],0}; serial_write(c); }
}
// -----------------------------------------------------------------------------
// XYS framebuffer and native green system interface.
// -----------------------------------------------------------------------------
struct Framebuffer {
    volatile u32* pixels;
    u32 width;
    u32 height;
    u32 stride;
    xys::boot::PixelFormat format;
};
Framebuffer screen{};
u32 selected_navigation=0;
u32 selected_top_tab=0;
char console_input[64]{};
char console_message[96]="READY. TYPE HELP FOR COMMANDS.";
u32 console_length=0;
bool keyboard_extended=false;
bool keyboard_shift=false;
struct PanelWindow { const char* title; bool visible; };
PanelWindow panel_windows[3]={{"NAVIGATION",true},{"WORKSPACE",true},{"INSPECTOR",true}};
u32 focused_panel=1;
bool browser_active=false;
bool browser_page=false;
char browser_query[64]{};
u32 browser_query_length=0;
u32 browser_selected=0;

u32 color(u8 r,u8 g,u8 b)
{
    // GOP format names describe byte order in framebuffer memory; x86-64 is little-endian.
    if(screen.format==xys::boot::PixelFormat::rgb_reserved8)
        return (static_cast<u32>(b)<<16)|(static_cast<u32>(g)<<8)|r;
    return (static_cast<u32>(r)<<16)|(static_cast<u32>(g)<<8)|b;
}
void fill_rect(i32 x,i32 y,i32 w,i32 h,u32 value)
{
    if(w<=0 || h<=0) return;
    const i32 x0=x<0?0:x;
    const i32 y0=y<0?0:y;
    const i32 x1=(x+w>static_cast<i32>(screen.width))?static_cast<i32>(screen.width):x+w;
    const i32 y1=(y+h>static_cast<i32>(screen.height))?static_cast<i32>(screen.height):y+h;
    for(i32 py=y0;py<y1;++py) {
        volatile u32* row=screen.pixels+static_cast<usize>(py)*screen.stride;
        for(i32 px=x0;px<x1;++px) row[px]=value;
    }
}
void outline_rect(i32 x,i32 y,i32 w,i32 h,u32 value)
{
    constexpr i32 thickness=3;
    fill_rect(x,y,w,thickness,value); fill_rect(x,y+h-thickness,w,thickness,value);
    fill_rect(x,y,thickness,h,value); fill_rect(x+w-thickness,y,thickness,h,value);
}

constexpr u8 font5x7[36][7]={
{14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
{30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
{17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
{30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
{17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
{30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},
{14,17,17,14,17,17,14},{14,17,17,15,1,1,14}
};
void draw_char(i32 x,i32 y,char c,u32 foreground,u32 background)
{
    constexpr i32 scale=2;
    if(c>='a'&&c<='z') c=static_cast<char>(c-'a'+'A');
    const u8* glyph=nullptr;
    if(c>='A'&&c<='Z') glyph=font5x7[c-'A'];
    else if(c>='0'&&c<='9') glyph=font5x7[26+c-'0'];
    for(u32 row=0;row<7;++row) {
        u8 bits=0;
        if(glyph) bits=glyph[row];
        else if(c=='-') bits=(row==3)?31:0;
        else if(c=='_') bits=(row==6)?31:0;
        else if(c=='.') bits=(row==6)?4:0;
        else if(c==':') bits=(row==2||row==5)?4:0;
        else if(c=='>') bits=(row==2||row==4)?8:4;
        else if(c=='/') bits=static_cast<u8>(1u<<(row%5));
        else if(c=='=') bits=(row==2||row==4)?31:0;
        else if(c=='['||c==']') bits=(row==0||row==6||row==3)?(c=='['?16:1):(c=='['?16:1);
        else if(c==' ') bits=0;
        else bits=(row==0||row==6)?31:17;
        for(u32 col=0;col<5;++col)
            fill_rect(x+static_cast<i32>(col)*scale,y+static_cast<i32>(row)*scale,
                scale,scale,(bits&(1u<<(4-col)))?foreground:background);
    }
}
void draw_text(i32 x,i32 y,const char* text,u32 foreground,u32 background)
{
    while(text&&*text) {
        if(*text=='\n') { y+=20; x=0; ++text; continue; }
        draw_char(x,y,*text++,foreground,background);
        x+=12;
    }
}
void initialize_framebuffer(const xys::boot::BootInfo* info)
{
    if(!info->framebuffer_base || info->framebuffer_base>=framebuffer_limit ||
       info->framebuffer_width<640 || info->framebuffer_height<400 ||
       info->pixels_per_scanline<info->framebuffer_width ||
       (info->pixel_format!=xys::boot::PixelFormat::rgb_reserved8 &&
        info->pixel_format!=xys::boot::PixelFormat::bgr_reserved8)) {
        serial_write("XYS: FRAMEBUFFER MODE UNSUPPORTED\n");
        return;
    }
    const u64 required=static_cast<u64>(info->pixels_per_scanline)*
        info->framebuffer_height*4;
    if(required>info->framebuffer_size ||
       info->framebuffer_base+required>framebuffer_limit) {
        serial_write("XYS: FRAMEBUFFER RANGE INVALID\n");
        return;
    }
    screen={reinterpret_cast<volatile u32*>(info->framebuffer_base),
        info->framebuffer_width,info->framebuffer_height,
        info->pixels_per_scanline,info->pixel_format};
    serial_write("XYS: GOP FRAMEBUFFER READY ");
    serial_hex(screen.width); serial_write(" x "); serial_hex(screen.height); serial_write("\n");
}

void draw_browser_interface();

void draw_xys_interface()
{
    if(!screen.pixels) return;
    if(browser_active) { draw_browser_interface(); return; }
    const u32 bg=color(0,92,42);          // Deep XYS forest green.
    const u32 panel=color(0,58,29);       // Dark green panel field.
    const u32 panel2=color(0,126,58);     // Saturated emerald system bars.
    const u32 border=color(192,192,192);  // Heavy silver-gray outlines.
    const u32 text=color(255,255,255);
    const u32 muted=color(190,226,198);
    const u32 accent=color(150,255,112);
    const i32 w=static_cast<i32>(screen.width);
    const i32 h=static_cast<i32>(screen.height);
    fill_rect(0,0,w,h,bg);

    // Low-contrast 16-pixel construction grid.
    for(i32 x=0;x<w;x+=16) fill_rect(x,0,1,h,color(0,108,49));
    for(i32 y=0;y<h;y+=16) fill_rect(0,y,w,1,color(0,108,49));

    constexpr i32 top_h=34,menu_h=27,status_h=22;
    const i32 body_y=top_h+menu_h;
    const i32 body_h=h-body_y-status_h;
    i32 left_w=0;
    if(panel_windows[0].visible) {
        left_w=w/6;
        if(left_w<176) left_w=176;
        if(left_w>240) left_w=240;
    }
    i32 right_w=0;
    if(panel_windows[2].visible) {
        right_w=w/5;
        if(right_w<190) right_w=190;
        if(right_w>270) right_w=270;
    }
    if(left_w+right_w>w-360) right_w=190;
    const i32 center_x=left_w;
    const i32 center_w=w-left_w-right_w;

    fill_rect(0,0,w,top_h,panel2);
    fill_rect(0,top_h,w,menu_h,panel);
    if(panel_windows[0].visible) fill_rect(0,body_y,left_w,body_h,panel);
    if(panel_windows[2].visible) fill_rect(w-right_w,body_y,right_w,body_h,panel);
    fill_rect(0,h-status_h,w,status_h,panel2);

    fill_rect(0,top_h-3,w,3,border);
    fill_rect(0,body_y-3,w,3,border);
    if(panel_windows[0].visible) fill_rect(left_w,body_y,3,body_h,focused_panel==0?accent:border);
    if(panel_windows[2].visible) fill_rect(w-right_w,body_y,3,body_h,focused_panel==2?accent:border);
    fill_rect(0,h-status_h-3,w,3,border);

    draw_text(12,13,"XYS",accent,panel2);
    draw_text(62,13,"UNIVERSAL SYSTEM MANAGER",text,panel2);
    draw_text(w-174,13,"CORE 01  READY",accent,panel2);
    const i32 tab_x[]={0,90,198,306,w-162};
    const char* tabs[]={"SYSTEM","DEVICES","MEMORY","TOOLS","SETTINGS"};
    for(u32 tab=0;tab<5;++tab) {
        if(tab==selected_top_tab) fill_rect(tab_x[tab]+4,top_h+2,tab==4?154:100,menu_h-4,panel2);
        draw_text(tab_x[tab]+12,40,tabs[tab],tab==selected_top_tab?accent:muted,
            tab==selected_top_tab?panel2:panel);
    }

    if(panel_windows[0].visible) {
        draw_text(12,body_y+12,"NAVIGATION",muted,panel);
        const char* nav[]={"OVERVIEW","KERNEL","MEMORY","DEVICES","STORAGE","XYS SM","DIAGNOSTICS","SETTINGS"};
        for(u32 i=0;i<8;++i) {
            const i32 y=body_y+34+static_cast<i32>(i)*27;
            if(i==selected_navigation) {
                fill_rect(7,y-5,left_w-14,23,panel2);
                fill_rect(7,y-5,3,23,accent);
            }
            draw_text(16,y,nav[i],i==selected_navigation?accent:muted,
                i==selected_navigation?panel2:panel);
        }
    }

    const i32 work_x=center_x+14;
    const i32 work_y=body_y+12;
    const i32 work_w=center_w-28;
    const i32 work_h=body_h-24;
    fill_rect(work_x,work_y,work_w,work_h,bg);
    for(i32 gx=work_x+16;gx<work_x+work_w;gx+=16) fill_rect(gx,work_y+24,1,work_h-25,color(0,108,49));
    for(i32 gy=work_y+24;gy<work_y+work_h;gy+=16) fill_rect(work_x+1,gy,work_w-2,1,color(0,108,49));
    outline_rect(work_x,work_y,work_w,work_h,focused_panel==1?accent:border);
    fill_rect(work_x,work_y,work_w,23,panel2);
    const char* page_titles[]={"SYSTEM OVERVIEW","KERNEL CONTROL","MEMORY MANAGER","DEVICE MANAGER","STORAGE","XYS SYSTEM MANAGER","DIAGNOSTICS","SYSTEM SETTINGS"};
    const char* page_lines[8][6]={
        {"XYS KERNEL INITIALIZED","GDT INSTALLED / RING 0","IDT ONLINE / 32 EXCEPTION VECTORS","PHYSICAL MEMORY MANAGER READY","16 GIB IDENTITY MAP ACTIVE","UEFI + ACPI HANDOFF VALIDATED"},
        {"ARCHITECTURE: X86_64","FREESTANDING C++20 KERNEL","GDT: KERNEL CODE + DATA","IDT: CPU EXCEPTION HANDLERS","SCHEDULER: NOT INITIALIZED","PRIVILEGE TRANSITION: PENDING"},
        {"PHYSICAL MEMORY BITMAP","FRAME SIZE: 4096 BYTES","TRACKED RANGE: 16 GIB","ALLOC/FREE GUARDS ENABLED","VMM: 4-LEVEL PAGING","DYNAMIC MAP: NEXT STAGE"},
        {"FIRMWARE: UEFI","GRAPHICS: GOP FRAMEBUFFER","INPUT: PS/2 SCANCODE POLLING","ACPI TABLES: DISCOVERED","USB HOST: NOT INITIALIZED","PCI ENUMERATION: PENDING"},
        {"BOOT VOLUME: UEFI FAT IMAGE","BLOCK DRIVER: NOT INITIALIZED","FILESYSTEM SERVICE: PENDING","PARTITION DISCOVERY: PENDING","WRITE CACHE: NOT AVAILABLE","STORAGE STACK: NOT INITIALIZED"},
        {"XYS SM SERVICE REGISTRY","KERNEL SERVICE: RUNNING","MEMORY SERVICE: RUNNING","FIRMWARE SERVICE: RUNNING","GRAPHICS SERVICE: RUNNING","INPUT SERVICE: RUNNING"},
        {"BOOT PATH: UEFI -> XYS","PLATFORM: QEMU Q35","FRAMEBUFFER: 1280 X 800","SERIAL DIAGNOSTICS: COM1","EXCEPTION HALT PATH: ARMED","HARDWARE VALIDATION: PENDING"},
        {"DISPLAY MODE: GOP CURRENT","UI SCALE: 2X BITMAP","THEME: XYS FOREST GREEN","PANEL OUTLINE: 3 PX SILVER","KEYBOARD: PS/2 SET 1","PREFERENCES: VOLATILE"}
    };
    draw_text(work_x+9,work_y+8,page_titles[selected_navigation],accent,panel2);
    for(u32 line=0;line<6;++line)
        draw_text(work_x+12,work_y+43+static_cast<i32>(line)*20,page_lines[selected_navigation][line],text,bg);
    draw_text(work_x+12,work_y+work_h-65,console_message,muted,bg);
    const i32 prompt_y=work_y+work_h-28;
    fill_rect(work_x+1,prompt_y-6,work_w-2,24,panel);
    draw_text(work_x+12,prompt_y,"XYS>",accent,panel);
    draw_text(work_x+72,prompt_y,console_input,text,panel);
    fill_rect(work_x+72+static_cast<i32>(console_length)*12,prompt_y,8,14,accent);

    if(panel_windows[2].visible) {
        const i32 side_x=w-right_w;
        draw_text(side_x+12,body_y+12,"SYSTEM INSPECTOR",muted,panel);
        draw_text(side_x+12,body_y+42,"ARCH",accent,panel);
        draw_text(side_x+12,body_y+56,"X86_64",text,panel);
        fill_rect(side_x+10,body_y+75,right_w-20,2,border);
        draw_text(side_x+12,body_y+88,"MEMORY",accent,panel);
        draw_text(side_x+12,body_y+102,"PMM BITMAP",text,panel);
        fill_rect(side_x+10,body_y+121,right_w-20,2,border);
        draw_text(side_x+12,body_y+134,"PAGING",accent,panel);
        draw_text(side_x+12,body_y+148,"4-LEVEL / 2M PAGES",text,panel);
        fill_rect(side_x+10,body_y+167,right_w-20,2,border);
        draw_text(side_x+12,body_y+180,"FIRMWARE",accent,panel);
        draw_text(side_x+12,body_y+194,"UEFI / ACPI",text,panel);
    }
    draw_text(10,h-status_h+4,"XYS DEVELOPMENT ENVIRONMENT",text,panel2);
    draw_text(390,h-status_h+4,"F6 INSPECTOR  F7 NAV  F8 FOCUS",muted,panel2);
    draw_text(w-150,h-status_h+4,"BUILD 0006",accent,panel2);
}


void draw_browser_icon(i32 x,i32 y,const xys::browser::Result* item,i32 scale,
    u32 foreground,u32 background)
{
    if(!item||!item->icon_rows) return;
    const u32 fg=color(static_cast<u8>(item->foreground_rgb>>16),
        static_cast<u8>(item->foreground_rgb>>8),static_cast<u8>(item->foreground_rgb));
    const u32 bg=color(static_cast<u8>(item->background_rgb>>16),
        static_cast<u8>(item->background_rgb>>8),static_cast<u8>(item->background_rgb));
    fill_rect(x,y,8*scale,8*scale,bg);
    for(u32 row=0;row<8;++row)
        for(u32 col=0;col<8;++col)
            if(item->icon_rows[row]&(1u<<(7-col)))
                fill_rect(x+static_cast<i32>(col)*scale,y+static_cast<i32>(row)*scale,
                    scale,scale,fg);
    (void)foreground; (void)background;
}

void draw_browser_body(i32 x,i32 y,i32 max_chars,i32 max_lines,const char* source,u32 foreground,u32 background){
    if(!source||!*source)return;
    char line[128]{};i32 length=0,lines=0;bool tag=false,space=false,skip_block=false;
    for(u32 i=0;source[i]&&lines<max_lines;++i){
        const char c=source[i];
        const bool open_style=c=='<'&&source[i+1]=='s'&&source[i+2]=='t'&&source[i+3]=='y'&&source[i+4]=='l'&&source[i+5]=='e';
        const bool close_style=c=='<'&&source[i+1]=='/'&&source[i+2]=='s'&&source[i+3]=='t'&&source[i+4]=='y'&&source[i+5]=='l'&&source[i+6]=='e';
        const bool open_script=c=='<'&&source[i+1]=='s'&&source[i+2]=='c'&&source[i+3]=='r'&&source[i+4]=='i'&&source[i+5]=='p'&&source[i+6]=='t';
        const bool close_script=c=='<'&&source[i+1]=='/'&&source[i+2]=='s'&&source[i+3]=='c'&&source[i+4]=='r'&&source[i+5]=='i'&&source[i+6]=='p'&&source[i+7]=='t';
        const bool open_head=c=='<'&&source[i+1]=='h'&&source[i+2]=='e'&&source[i+3]=='a'&&source[i+4]=='d';
        const bool close_head=c=='<'&&source[i+1]=='/'&&source[i+2]=='h'&&source[i+3]=='e'&&source[i+4]=='a'&&source[i+5]=='d';
        if(open_style||open_script||open_head){skip_block=true;tag=true;continue;}
        if(close_style||close_script||close_head){skip_block=false;tag=true;continue;}
        if(skip_block){if(tag&&c=='>')tag=false;else if(!tag&&c=='<')tag=true;continue;}
        if(c=='<'){tag=true;continue;}if(c=='>'){tag=false;continue;}if(tag)continue;
        if(c=='\r'||c=='\n'||c=='\t'||c==' '){space=true;if(c=='\n'&&length){line[length]=0;draw_text(x,y+lines*17,line,foreground,background);++lines;length=0;space=false;}continue;}
        if(c<32||c>126)continue;
        if(space&&length){if(length>=max_chars){line[length]=0;draw_text(x,y+lines*17,line,foreground,background);++lines;length=0;if(lines>=max_lines)break;}else line[length++]=' ';space=false;}
        if(length>=max_chars){line[length]=0;draw_text(x,y+lines*17,line,foreground,background);++lines;length=0;if(lines>=max_lines)break;}
        line[length++]=c;
    }
    if(length&&lines<max_lines){line[length]=0;draw_text(x,y+lines*17,line,foreground,background);}
}

void draw_browser_interface()
{
    const u32 bg=color(0,92,42),panel=color(0,58,29),bar=color(0,126,58);
    const u32 border=color(192,192,192),white=color(255,255,255);
    const u32 muted=color(190,226,198),accent=color(150,255,112);
    const i32 w=static_cast<i32>(screen.width),h=static_cast<i32>(screen.height);
    fill_rect(0,0,w,h,bg);
    for(i32 x=0;x<w;x+=16) fill_rect(x,0,1,h,color(0,108,49));
    for(i32 y=0;y<h;y+=16) fill_rect(0,y,w,1,color(0,108,49));
    fill_rect(0,0,w,36,bar);
    fill_rect(0,33,w,3,border);
    draw_text(12,13,"XYS BROWZER",accent,bar);
    draw_text(w-230,13,"PIXEL WEB ENGINE 0.1",white,bar);

    fill_rect(18,48,w-36,34,panel);
    outline_rect(18,48,w-36,34,border);
    draw_text(30,58,browser_page?"PAGE URL":"SEARCH QUERY",muted,panel);
    if(browser_page&&xys::browser::current_page()) draw_text(174,58,xys::browser::current_page()->url,white,panel); else { draw_text(200,58,browser_query,white,panel); fill_rect(200+static_cast<i32>(browser_query_length)*12,57,7,16,accent); }

    fill_rect(18,94,w-36,34,bar);
    draw_text(30,105,browser_page?"PAGE VIEW / PIXEL RASTER":"SEARCH RESULTS / LOCAL INDEX",accent,bar);
    draw_text(18,h-29,xys::browser::provider_status(),muted,bg);
    draw_text(w-300,h-29,"ENTER OPEN/SEARCH  ESC BACK",white,bg);

    if(browser_page) {
        const xys::browser::Result* page=xys::browser::current_page();
        if(!page) {
            draw_text(34,156,"NO PAGE SELECTED",white,bg);
            return;
        }
        const i32 left=34,top=148,content_w=w-68;
        fill_rect(left,top,content_w,h-top-58,panel);
        outline_rect(left,top,content_w,h-top-58,border);
        draw_browser_icon(left+18,top+18,page,6,white,panel);
        draw_text(left+88,top+30,page->title,accent,panel);
        draw_text(left+88,top+55,page->domain,muted,panel);
        fill_rect(left+18,top+82,content_w-36,2,border);
        const char* body=xys::browser::page_content();
        if(body&&*body){
            draw_text(left+20,top+102,"LIVE HTTP RESPONSE / HTML TAGS FILTERED",accent,panel);
            draw_browser_body(left+20,top+132,(content_w-60)/12,22,body,white,panel);
        }else{
            draw_text(left+20,top+102,"LOCAL CATALOG PAGE",accent,panel);
            draw_text(left+20,top+132,page->description,white,panel);
            draw_text(left+20,top+170,"REMOTE PAGE CONTENT IS NOT AVAILABLE FOR THIS ENTRY.",muted,panel);
        }
        draw_text(left+20,h-58,page->url,white,panel);
        return;
    }

    const u32 count=xys::browser::result_count();
    if(!browser_query_length) {
        draw_text(38,160,"TYPE A HOSTNAME OR HTTP://HOST/PATH, THEN PRESS ENTER.",white,bg);
        draw_text(38,190,"HTTP / TCP / DNS NETWORK STACK IS ACTIVE.",muted,bg);
        draw_text(38,220,"LOCAL CATALOG SEARCH REMAINS AVAILABLE BELOW.",muted,bg);
    } else if(!count) {
        draw_text(38,160,"NO MATCHES IN LOCAL CATALOG.",white,bg);
        draw_text(38,190,"THIS IS NOT AN INTERNET SEARCH RESULT.",muted,bg);
    }
    for(u32 i=0;i<count&&i<6;++i) {
        const xys::browser::Result* item=xys::browser::result(i);
        const i32 y=146+static_cast<i32>(i)*96;
        if(i==browser_selected) fill_rect(28,y-7,w-56,84,bar);
        draw_browser_icon(40,y, item,4,white,panel);
        draw_text(86,y+2,item->title,i==browser_selected?accent:white,i==browser_selected?bar:bg);
        draw_text(86,y+25,item->url,white,i==browser_selected?bar:bg);
        draw_text(86,y+48,item->description,muted,i==browser_selected?bar:bg);
        fill_rect(28,y+78,w-56,1,border);
    }
}

void browser_execute()
{
    if(browser_page) { browser_page=false; return; }
    browser_query[browser_query_length]=0;
    if(browser_query[0]=='h'&&browser_query[1]=='t'&&browser_query[2]=='t'&&browser_query[3]=='p'&&xys::browser::navigate(browser_query)) { browser_page=true; return; }
    bool has_dot=false,has_space=false;
    for(u32 i=0;browser_query[i];++i){if(browser_query[i]=='.')has_dot=true;if(browser_query[i]==' ')has_space=true;}
    if(has_dot&&!has_space){
        char url[128]="http://";u32 n=7;
        for(u32 i=0;browser_query[i]&&n<sizeof(url)-1;++i)url[n++]=browser_query[i];
        url[n]=0;
        if(xys::browser::navigate(url)){browser_page=true;return;}
    }
    if(xys::browser::result_count()&&xys::browser::open(browser_selected)) { browser_page=true; return; }
    xys::browser::search(browser_query);
    browser_selected=0;
}

void console_execute()
{
    console_input[console_length]=0;
    for(u32 i=0;i<console_length;++i)
        if(console_input[i]>='A'&&console_input[i]<='Z')
            console_input[i]=static_cast<char>(console_input[i]-'A'+'a');
    if(console_length==0) return;
    if(console_input[0]=='b'&&console_input[1]=='r'&&console_input[2]=='o'&&console_input[3]=='w'&&console_input[4]=='s'&&console_input[5]=='e'&&console_input[6]=='r'&&console_input[7]==0) {
        browser_active=true; browser_page=false; browser_query_length=0; browser_query[0]=0;
        xys::browser::initialize(); console_length=0; console_input[0]=0; return;
    }
    if(console_input[0]=='h'&&console_input[1]=='e'&&console_input[2]=='l'&&console_input[3]=='p'&&console_input[4]==0)
        { const char* s="HELP VERSION MEM KERNEL DEVICES STORAGE SM BROWSER CLEAR"; for(u32 i=0;i<sizeof(console_message)-1&&s[i];++i) console_message[i]=s[i]; console_message[sizeof(console_message)-1]=0; }
    else if(console_input[0]=='c'&&console_input[1]=='l'&&console_input[2]=='e'&&console_input[3]=='a'&&console_input[4]=='r'&&console_input[5]==0)
        { for(u32 i=0;i<sizeof(console_message);++i) console_message[i]=0; }
    else if(console_input[0]=='v'&&console_input[1]=='e'&&console_input[2]=='r'&&console_input[3]=='s'&&console_input[4]=='i'&&console_input[5]=='o'&&console_input[6]=='n'&&console_input[7]==0)
        { const char* s="XYS KERNEL / ABI 2 / X86_64"; for(u32 i=0;i<sizeof(console_message)-1&&s[i];++i) console_message[i]=s[i]; console_message[sizeof(console_message)-1]=0; }
    else if(console_input[0]=='m'&&console_input[1]=='e'&&console_input[2]=='m'&&console_input[3]==0)
        { const char* s="PHYSICAL MEMORY MANAGER / 16 GIB RANGE"; for(u32 i=0;i<sizeof(console_message)-1&&s[i];++i) console_message[i]=s[i]; console_message[sizeof(console_message)-1]=0; selected_navigation=2; selected_top_tab=2; }
    else if(console_input[0]=='k'&&console_input[1]=='e'&&console_input[2]=='r'&&console_input[3]=='n'&&console_input[4]=='e'&&console_input[5]=='l'&&console_input[6]==0) { selected_navigation=1; selected_top_tab=0; }
    else if(console_input[0]=='d'&&console_input[1]=='e'&&console_input[2]=='v'&&console_input[3]=='i'&&console_input[4]=='c'&&console_input[5]=='e'&&console_input[6]=='s'&&console_input[7]==0) { selected_navigation=3; selected_top_tab=1; }
    else if(console_input[0]=='s'&&console_input[1]=='t'&&console_input[2]=='o'&&console_input[3]=='r'&&console_input[4]=='a'&&console_input[5]=='g'&&console_input[6]=='e'&&console_input[7]==0) { selected_navigation=4; selected_top_tab=0; }
    else if(console_input[0]=='s'&&console_input[1]=='m'&&console_input[2]==0) { selected_navigation=5; selected_top_tab=0; const char* s="XYS SM SERVICE MANAGER / FOUNDATION"; for(u32 i=0;i<sizeof(console_message)-1&&s[i];++i) console_message[i]=s[i]; console_message[sizeof(console_message)-1]=0; }
    else if(console_input[0]=='o'&&console_input[1]=='v'&&console_input[2]=='e'&&console_input[3]=='r'&&console_input[4]=='v'&&console_input[5]=='i'&&console_input[6]=='e'&&console_input[7]=='w'&&console_input[8]==0) { selected_navigation=0; selected_top_tab=0; }
    else if(console_input[0]=='d'&&console_input[1]=='i'&&console_input[2]=='a'&&console_input[3]=='g'&&console_input[4]=='n'&&console_input[5]=='o'&&console_input[6]=='s'&&console_input[7]=='t'&&console_input[8]=='i'&&console_input[9]=='c'&&console_input[10]=='s'&&console_input[11]==0) { selected_navigation=6; selected_top_tab=3; }
    else if(console_input[0]=='s'&&console_input[1]=='e'&&console_input[2]=='t'&&console_input[3]=='t'&&console_input[4]=='i'&&console_input[5]=='n'&&console_input[6]=='g'&&console_input[7]=='s'&&console_input[8]==0) { selected_navigation=7; selected_top_tab=4; }
    else { const char* s="UNKNOWN COMMAND. TYPE HELP."; for(u32 i=0;i<sizeof(console_message)-1&&s[i];++i) console_message[i]=s[i]; console_message[sizeof(console_message)-1]=0; }
    console_length=0;
    console_input[0]=0;
}

char keyboard_ascii(u8 code,bool shift)
{
    switch(code) {
    case 0x02:return shift?'!':'1'; case 0x03:return shift?'@':'2';
    case 0x04:return shift?'#':'3'; case 0x05:return shift?'$':'4';
    case 0x06:return shift?'%':'5'; case 0x07:return shift?'^':'6';
    case 0x08:return shift?'&':'7'; case 0x09:return shift?'*':'8';
    case 0x0A:return shift?'(':'9'; case 0x0B:return shift?')':'0';
    case 0x0C:return shift?'_':'-'; case 0x0D:return shift?'+':'=';
    case 0x0E:return static_cast<char>(8); case 0x0F:return static_cast<char>(9);
    case 0x10:return shift?'Q':'q'; case 0x11:return shift?'W':'w';
    case 0x12:return shift?'E':'e'; case 0x13:return shift?'R':'r';
    case 0x14:return shift?'T':'t'; case 0x15:return shift?'Y':'y';
    case 0x16:return shift?'U':'u'; case 0x17:return shift?'I':'i';
    case 0x18:return shift?'O':'o'; case 0x19:return shift?'P':'p';
    case 0x1A:return shift?'{':'['; case 0x1B:return shift?'}':']';
    case 0x1C:return static_cast<char>(13);
    case 0x1E:return shift?'A':'a'; case 0x1F:return shift?'S':'s';
    case 0x20:return shift?'D':'d'; case 0x21:return shift?'F':'f';
    case 0x22:return shift?'G':'g'; case 0x23:return shift?'H':'h';
    case 0x24:return shift?'J':'j'; case 0x25:return shift?'K':'k';
    case 0x26:return shift?'L':'l'; case 0x27:return shift?':':';';
    case 0x28:return static_cast<char>(shift?34:39); case 0x29:return shift?'~':'`';
    case 0x2B:return static_cast<char>(shift?124:92); case 0x2C:return shift?'Z':'z';
    case 0x2D:return shift?'X':'x'; case 0x2E:return shift?'C':'c';
    case 0x2F:return shift?'V':'v'; case 0x30:return shift?'B':'b';
    case 0x31:return shift?'N':'n'; case 0x32:return shift?'M':'m';
    case 0x33:return shift?'<':','; case 0x34:return shift?'>':'.';
    case 0x35:return shift?'?':'/'; case 0x39:return ' ';
    default:return 0;
    }
}

void keyboard_handle(u8 code)
{
    if(code==0xE0) { keyboard_extended=true; return; }
    const bool extended=keyboard_extended;
    keyboard_extended=false;
    if(code&0x80) {
        const u8 released=code&0x7F;
        if(released==0x2A||released==0x36) keyboard_shift=false;
        return;
    }
    if(code==0x2A||code==0x36) { keyboard_shift=true; return; }
    if(browser_active) {
        if(extended) {
            const u32 n=xys::browser::result_count();
            if(!browser_page&&n&&code==0x48) browser_selected=(browser_selected+n-1)%n;
            else if(!browser_page&&n&&code==0x50) browser_selected=(browser_selected+1)%n;
            draw_xys_interface(); return;
        }
        if(code==0x01) { if(browser_page) browser_page=false; else browser_active=false; draw_xys_interface(); return; }
        if(code==0x1C) { browser_execute(); draw_xys_interface(); return; }
        if(!browser_page&&code==0x0E) { if(browser_query_length) browser_query[--browser_query_length]=0; xys::browser::search(""); browser_selected=0; }
        else if(!browser_page) {
            const char input=keyboard_ascii(code,keyboard_shift);
            if(input>=32&&input<=126&&browser_query_length<sizeof(browser_query)-1) {
                browser_query[browser_query_length++]=input; browser_query[browser_query_length]=0;
                xys::browser::search(""); browser_selected=0;
            }
        }
        draw_xys_interface(); return;
    }
    if(code==0x44) { browser_active=true; browser_page=false; browser_query_length=0; browser_query[0]=0; xys::browser::initialize(); draw_xys_interface(); return; }
    if(extended) {
        if(code==0x48) {
            selected_navigation=(selected_navigation+7)%8;
            selected_top_tab=selected_navigation==3?1:(selected_navigation==2?2:(selected_navigation==6?3:(selected_navigation==7?4:0)));
        } else if(code==0x50) {
            selected_navigation=(selected_navigation+1)%8;
            selected_top_tab=selected_navigation==3?1:(selected_navigation==2?2:(selected_navigation==6?3:(selected_navigation==7?4:0)));
        } else if(code==0x4B) {
            selected_top_tab=(selected_top_tab+4)%5;
            selected_navigation=selected_top_tab==1?3:(selected_top_tab==2?2:(selected_top_tab==3?6:(selected_top_tab==4?7:0)));
        } else if(code==0x4D) {
            selected_top_tab=(selected_top_tab+1)%5;
            selected_navigation=selected_top_tab==1?3:(selected_top_tab==2?2:(selected_top_tab==3?6:(selected_top_tab==4?7:0)));
        }
        draw_xys_interface(); return;
    }
    if(code==0x40) {
        panel_windows[2].visible=!panel_windows[2].visible;
        if(!panel_windows[2].visible&&focused_panel==2) focused_panel=1;
        draw_xys_interface(); return;
    }
    if(code==0x41) {
        panel_windows[0].visible=!panel_windows[0].visible;
        if(!panel_windows[0].visible&&focused_panel==0) focused_panel=1;
        draw_xys_interface(); return;
    }
    if(code==0x42) {
        for(u32 step=1;step<=3;++step) {
            const u32 candidate=(focused_panel+step)%3;
            if(candidate==1||panel_windows[candidate].visible) { focused_panel=candidate; break; }
        }
        draw_xys_interface(); return;
    }
    if(code>=0x3B&&code<=0x3F) {
        selected_top_tab=code-0x3B;
        if(selected_top_tab==0) selected_navigation=0;
        else if(selected_top_tab==1) selected_navigation=3;
        else if(selected_top_tab==2) selected_navigation=2;
        else if(selected_top_tab==3) selected_navigation=6;
        else selected_navigation=7;
        draw_xys_interface(); return;
    }
    const char c=keyboard_ascii(code,keyboard_shift);
    if(c==8) { if(console_length) console_input[--console_length]=0; }
    else if(c==13) console_execute();
    else if(c==9) selected_top_tab=(selected_top_tab+1)%5;
    else if(c>=32&&c<=126&&console_length<sizeof(console_input)-1) {
        console_input[console_length++]=c; console_input[console_length]=0;
    }
    draw_xys_interface();
}

void keyboard_poll()
{
    const u8 status=[](){u8 value; __asm__ volatile("inb %1, %0":"=a"(value):"Nd"(static_cast<u16>(0x64))); return value;}();
    if(status&1) {
        u8 code=0;
        __asm__ volatile("inb %1, %0":"=a"(code):"Nd"(static_cast<u16>(0x60)));
        keyboard_handle(code);
    }
}
}

[[noreturn]] void start(const xys::boot::BootInfo* info)
{
    initialize_framebuffer(info);
    xys::browser::initialize();
    xys::system::set_state(xys::system::ServiceId::browser,xys::system::ServiceState::running);
    xys::system::set_state(xys::system::ServiceId::graphics,
        screen.pixels?xys::system::ServiceState::running:xys::system::ServiceState::failed);
    xys::system::set_state(xys::system::ServiceId::input,xys::system::ServiceState::running);
    draw_xys_interface();
    if(screen.pixels) serial_write("XYS: PIXEL-PRECISE GREEN SYSTEM INTERFACE RENDERED\n");
    else serial_write("XYS: GRAPHICAL INTERFACE SKIPPED — NO SUPPORTED GOP MODE\n");
    serial_write("XYS: PS/2 KEYBOARD POLLING ACTIVE\n");
    serial_write("XYS: INTERACTIVE CONSOLE READY — TYPE HELP\n");
    serial_write("XYS: BROWZER HTTP READY — F10 TO OPEN — LIVE NETWORK ACTIVE\n");
    for(;;) { keyboard_poll(); __asm__ volatile("pause"); }
}
}