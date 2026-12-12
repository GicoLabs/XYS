#include "xys/memory/pmm.hpp"
using u8=unsigned char; using u32=unsigned int; using u64=unsigned long long; using usize=unsigned long long;
namespace xys::memory {
namespace {
constexpr u64 page_size=4096;
constexpr u64 page_mask=page_size-1;
constexpr u64 pmm_max_bytes=16ull*1024*1024*1024;
constexpr usize pmm_frame_count=pmm_max_bytes/page_size;
constexpr usize pmm_bitmap_words=pmm_frame_count/64;// -----------------------------------------------------------------------------
// PMM — bitmap allocator. Only UEFI ConventionalMemory pages are released.
// Every other descriptor starts reserved; first MiB remains permanently reserved.
// -----------------------------------------------------------------------------
alignas(64) u64 pmm_bitmap[pmm_bitmap_words];
alignas(64) u64 pmm_managed_bitmap[pmm_bitmap_words];
u64 pmm_total_free=0;

struct UefiMemoryDescriptor {
    u32 type;
    u32 padding;
    u64 physical_start;
    u64 virtual_start;
    u64 number_of_pages;
    u64 attributes;
};
static_assert(sizeof(UefiMemoryDescriptor)==40);

void pmm_set_free(usize frame)
{
    pmm_bitmap[frame/64]&=~(1ull<<(frame%64));
}
void pmm_set_managed(usize frame)
{
    pmm_managed_bitmap[frame/64]|=(1ull<<(frame%64));
}
bool pmm_is_managed(usize frame)
{
    return (pmm_managed_bitmap[frame/64]&(1ull<<(frame%64)))!=0;
}
bool pmm_is_free(usize frame)
{
    return (pmm_bitmap[frame/64]&(1ull<<(frame%64)))==0;
}
bool initialize_pmm(const xys::boot::BootInfo* info)
{
    for(usize i=0;i<pmm_bitmap_words;++i) {
        pmm_bitmap[i]=~0ull;
        pmm_managed_bitmap[i]=0;
    }
    pmm_total_free=0;

    const auto* bytes=static_cast<const u8*>(info->memory_map);
    const usize count=info->memory_map_size/info->memory_descriptor_size;
    for(usize i=0;i<count;++i) {
        const auto* descriptor=reinterpret_cast<const UefiMemoryDescriptor*>(
            bytes+i*info->memory_descriptor_size);
        if(descriptor->type!=7) continue; // EfiConventionalMemory only.
        const u64 first=descriptor->physical_start/page_size;
        const u64 pages=descriptor->number_of_pages;
        if(first>=pmm_frame_count) continue;
        const u64 end=(first+pages>pmm_frame_count)?pmm_frame_count:first+pages;
        for(u64 frame=first;frame<end;++frame) {
            if(frame>=256) {
                pmm_set_managed(static_cast<usize>(frame));
                pmm_set_free(static_cast<usize>(frame));
                ++pmm_total_free;
            }
        }
    }
    return pmm_total_free!=0;
}
u64 pmm_allocate_frame()
{
    for(usize word=0;word<pmm_bitmap_words;++word) {
        const u64 value=pmm_bitmap[word];
        if(value==~0ull) continue;
        for(u32 bit=0;bit<64;++bit) {
            const u64 mask=1ull<<bit;
            if((value&mask)==0) {
                pmm_bitmap[word]=value|mask;
                --pmm_total_free;
                return (static_cast<u64>(word)*64+bit)*page_size;
            }
        }
    }
    return 0;
}
bool pmm_free_frame(u64 address)
{
    if((address&page_mask)!=0 || address>=pmm_max_bytes) return false;
    const usize frame=static_cast<usize>(address/page_size);
    if(!pmm_is_managed(frame) || pmm_is_free(frame)) return false;
    pmm_set_free(frame);
    ++pmm_total_free;
    return true;
}


}
bool initialize(const xys::boot::BootInfo* info){return initialize_pmm(info);}
u64 allocate_frame(){return pmm_allocate_frame();}
bool free_frame(u64 address){return pmm_free_frame(address);}
u64 free_frames(){return pmm_total_free;}
}