#pragma once
namespace xys::browser {
struct Result {
    const char* title;
    const char* url;
    const char* description;
    const char* domain;
    const unsigned char* icon_rows;
    unsigned int foreground_rgb;
    unsigned int background_rgb;
};
void initialize();
unsigned int search(const char* query);
unsigned int result_count();
const Result* result(unsigned int index);
bool open(unsigned int index);
bool navigate(const char* url);
const Result* current_page();
const char* provider_status();
const char* page_content();
}