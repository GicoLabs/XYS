#include "xys/browser/browser.hpp"
#include "xys/net/network.hpp"

namespace xys::browser {
namespace {
using u32=unsigned int;
using u16=unsigned short;
using u8=unsigned char;
constexpr u8 google_icon[8]={0x3C,0x42,0x81,0x81,0x8F,0x81,0x42,0x3C};
constexpr u8 wiki_icon[8]={0x18,0x3C,0x5A,0x99,0x99,0x5A,0x3C,0x18};
constexpr u8 youtube_icon[8]={0x00,0x7E,0xFF,0xBD,0xBD,0xFF,0x7E,0x00};
constexpr u8 github_icon[8]={0x3C,0x7E,0xDB,0xFF,0xFF,0x7E,0x24,0x66};
constexpr u8 mdn_icon[8]={0x00,0x7E,0x42,0x5A,0x5A,0x42,0x7E,0x00};
constexpr u8 archive_icon[8]={0x7E,0x42,0x5A,0x5A,0x5A,0x42,0x7E,0x00};
constexpr Result catalog[]={
    {"Google","https://www.google.com/","Search engine home page and web discovery.","google.com",google_icon,0xFFFFFF,0x2878D0},
    {"Wikipedia","https://www.wikipedia.org/","Free encyclopedia with articles across many subjects.","wikipedia.org",wiki_icon,0xFFFFFF,0x526B83},
    {"YouTube","https://www.youtube.com/","Video platform with channels, clips and live streams.","youtube.com",youtube_icon,0xFFFFFF,0xD52B2B},
    {"GitHub","https://github.com/","Code hosting, repositories and collaborative development.","github.com",github_icon,0xFFFFFF,0x24292F},
    {"MDN Web Docs","https://developer.mozilla.org/","Documentation for HTML, CSS, JavaScript and web APIs.","developer.mozilla.org",mdn_icon,0xFFFFFF,0x6B4BC3},
    {"Internet Archive","https://archive.org/","Digital library of books, media and archived web pages.","archive.org",archive_icon,0xFFFFFF,0xB34B35}
};
constexpr u32 catalog_size=sizeof(catalog)/sizeof(catalog[0]);
u32 matches[catalog_size]{};
u32 match_count=0;
const Result* opened=nullptr;
bool initialized=false;
bool live_page=false;
char live_body[2048]{};
char live_status[64]="LOCAL CATALOG / LIVE NETWORK OFFLINE";
char lower(char c) { return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c; }
bool contains(const char* text,const char* query) {
    if(!text||!query||!*query) return false;
    for(u32 i=0;text[i];++i) {
        u32 j=0;
        while(query[j]&&text[i+j]&&lower(text[i+j])==lower(query[j])) ++j;
        if(!query[j]) return true;
    }
    return false;
}
}
void initialize() { match_count=0; opened=nullptr; live_page=false; live_body[0]=0; initialized=true; }
unsigned int search(const char* query) {
    if(!initialized) initialize();
    match_count=0; opened=nullptr; live_page=false;
    if(!query||!*query) return 0;
    for(u32 i=0;i<catalog_size;++i) {
        const Result& item=catalog[i];
        if(contains(item.title,query)||contains(item.url,query)||
           contains(item.description,query)||contains(item.domain,query))
            matches[match_count++]=i;
    }
    return match_count;
}
unsigned int result_count() { return match_count; }
const Result* result(unsigned int index) { return index<match_count?&catalog[matches[index]]:nullptr; }
bool open(unsigned int index) {
    const Result* item=result(index);
    if(!item) return false;
    live_page=false;opened=item; return true;
}
bool navigate(const char* url) {
    static char address[256]{};
    static char host[64]{};
    static char path[128]{};
    static constexpr u8 generic_icon[8]={0x7E,0x42,0x5A,0x5A,0x5A,0x42,0x7E,0x00};
    if(!url||!*url) return false;
    u32 i=0;while(url[i]&&i<sizeof(address)-1){address[i]=url[i];++i;}address[i]=0;
    const char* domain=address;
    if(domain[0]=='h'&&domain[1]=='t'&&domain[2]=='t'&&domain[3]=='p'&&domain[4]==':'&&domain[5]=='/'&&domain[6]=='/'){
        domain+=7;
    }else{
        live_page=false;
        return false;
    }
    u32 j=0;while(domain[j]&&domain[j]!='/'&&domain[j]!=':'&&j<sizeof(host)-1){host[j]=domain[j];++j;}host[j]=0;
    if(!host[0])return false;
    if(domain[j]==':')return false;
    const char* route=domain+j;u32 k=0;
    if(!*route)path[k++]='/';
    else while(route[k]&&k<sizeof(path)-1){path[k]=route[k];++k;}
    path[k]=0;
    u32 body_length=0;u16 http_status=0;
    live_body[0]=0;
    if(!xys::net::http_get(host,path,live_body,sizeof(live_body),body_length,http_status)){
        live_page=false;
        return false;
    }
    static Result direct{};
    direct={http_status==200?"LIVE HTTP PAGE":"HTTP RESPONSE",address,
        "REMOTE RESPONSE RECEIVED / BASIC HTTP TEXT CAPTURE",host,
        generic_icon,0xFFFFFF,0x245B45};
    opened=&direct;live_page=true;
    const char* prefix="LIVE HTTP / STATUS ";
    u32 n=0;while(prefix[n]&&n<sizeof(live_status)-1){live_status[n]=prefix[n];++n;}
    if(http_status>=100&&http_status<=599){live_status[n++]=static_cast<char>('0'+http_status/100);live_status[n++]=static_cast<char>('0'+(http_status/10)%10);live_status[n++]=static_cast<char>('0'+http_status%10);}
    live_status[n]=0;
    (void)body_length;
    return true;
}
const Result* current_page() { return opened; }
const char* provider_status() { return live_page?live_status:xys::net::status(); }
const char* page_content() { return live_page?live_body:""; }
}