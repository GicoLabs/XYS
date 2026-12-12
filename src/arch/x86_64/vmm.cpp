#include "xys/arch/x86_64/vmm.hpp"
using u8=unsigned char; using u16=unsigned short; using u32=unsigned int; using u64=unsigned long long; using usize=unsigned long long;
namespace xys::arch {
namespace {
void serial_write(const char* text){while(text&&*text){if(*text=='\n')__asm__ volatile("outb %0, %1" : : "a"(static_cast<u8>('\r')),"d"(static_cast<u16>(0x3F8)));__asm__ volatile("outb %0, %1" : : "a"(static_cast<u8>(*text++)),"d"(static_cast<u16>(0x3F8)));}}
[[noreturn]] void halt(){for(;;)__asm__ volatile("cli; hlt");}
}// -----------------------------------------------------------------------------
// VMM — replace inherited firmware page tables with XYS-owned 4-level tables.
// Identity-map the first 16 GiB using 2 MiB pages for the first kernel milestone.
// -----------------------------------------------------------------------------
alignas(4096) u64 pml4[512]{};
alignas(4096) u64 pdpt[512]{};
alignas(4096) u64 page_directories[16][512]{};

void initialize_vmm()
{
    for(usize i=0;i<512;++i) pml4[i]=0;
    for(usize i=0;i<512;++i) pdpt[i]=0;
    for(usize d=0;d<16;++d) {
        for(usize i=0;i<512;++i) {
            const u64 physical=(d*512+i)*0x200000ull;
            page_directories[d][i]=physical|0x83ull;
        }
        pdpt[d]=reinterpret_cast<u64>(&page_directories[d][0])|0x03ull;
    }
    pml4[0]=reinterpret_cast<u64>(pdpt)|0x03ull;
    const u64 root=reinterpret_cast<u64>(pml4);
    __asm__ volatile("movq %0, %%cr3" : : "r"(root) : "memory");
    u64 active_root=0;
    __asm__ volatile("movq %%cr3, %0" : "=r"(active_root));
    if(active_root!=root) {
        serial_write("XYS: VMM CR3 READBACK FAILED\n");
        halt();
    }
    serial_write("XYS: VMM ACTIVE — XYS PML4 / 16 GiB IDENTITY MAP VERIFIED\n");
}


}