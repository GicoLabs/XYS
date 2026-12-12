#include "xys/boot/boot_info.hpp"

using u8 = unsigned char;
using u16 = unsigned short;
using u32 = unsigned int;
using u64 = unsigned long long;
using usize = unsigned long long;
using EFI_STATUS = usize;
using EFI_HANDLE = void*;
using CHAR16 = char16_t;

struct EFI_GUID { u32 a; u16 b; u16 c; u8 d[8]; };
struct EFI_TABLE_HEADER { u64 signature; u32 revision; u32 header_size; u32 crc32; u32 reserved; };
struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    void* reset;
    EFI_STATUS (*output_string)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL*, const CHAR16*);
};
struct EFI_GRAPHICS_OUTPUT_MODE_INFORMATION {
    u32 version;
    u32 horizontal_resolution;
    u32 vertical_resolution;
    u32 pixel_format;
    u32 pixel_information[4];
    u32 pixels_per_scan_line;
};
struct EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE {
    u32 max_mode;
    u32 mode;
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION* info;
    usize size_of_info;
    u64 framebuffer_base;
    usize framebuffer_size;
};
struct EFI_GRAPHICS_OUTPUT_PROTOCOL {
    void* query_mode;
    void* set_mode;
    void* blt;
    EFI_GRAPHICS_OUTPUT_PROTOCOL_MODE* mode;
};
struct EFI_CONFIGURATION_TABLE { EFI_GUID vendor_guid; void* vendor_table; };

using EFI_GET_MEMORY_MAP = EFI_STATUS (*)(usize*, void*, usize*, usize*, u32*);
using EFI_ALLOCATE_POOL = EFI_STATUS (*)(u32, usize, void**);
using EFI_EXIT_BOOT_SERVICES = EFI_STATUS (*)(EFI_HANDLE, usize);
using EFI_LOCATE_PROTOCOL = EFI_STATUS (*)(EFI_GUID*, void*, void**);
using EFI_RNG_GET_RNG = EFI_STATUS (*)(void*, EFI_GUID*, usize, u8*);
struct EFI_RNG_PROTOCOL { void* get_info; EFI_RNG_GET_RNG get_rng; };

struct EFI_BOOT_SERVICES {
    EFI_TABLE_HEADER header;
    void* raise_tpl;
    void* restore_tpl;
    void* allocate_pages;
    void* free_pages;
    EFI_GET_MEMORY_MAP get_memory_map;
    EFI_ALLOCATE_POOL allocate_pool;
    void* free_pool;
    void* create_event;
    void* set_timer;
    void* wait_for_event;
    void* signal_event;
    void* close_event;
    void* check_event;
    void* install_protocol_interface;
    void* reinstall_protocol_interface;
    void* uninstall_protocol_interface;
    void* handle_protocol;
    void* reserved;
    void* register_protocol_notify;
    void* locate_handle;
    void* locate_device_path;
    void* install_configuration_table;
    void* load_image;
    void* start_image;
    void* exit;
    void* unload_image;
    EFI_EXIT_BOOT_SERVICES exit_boot_services;
    void* get_next_monotonic_count;
    void* stall;
    void* set_watchdog_timer;
    void* connect_controller;
    void* disconnect_controller;
    void* open_protocol;
    void* close_protocol;
    void* open_protocol_information;
    void* protocols_per_handle;
    void* locate_handle_buffer;
    EFI_LOCATE_PROTOCOL locate_protocol;
};

struct EFI_SYSTEM_TABLE {
    EFI_TABLE_HEADER header;
    CHAR16* firmware_vendor;
    u32 firmware_revision;
    EFI_HANDLE console_in_handle;
    void* con_in;
    EFI_HANDLE console_out_handle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL* con_out;
    EFI_HANDLE standard_error_handle;
    void* std_err;
    void* runtime_services;
    EFI_BOOT_SERVICES* boot_services;
    usize number_of_table_entries;
    EFI_CONFIGURATION_TABLE* configuration_table;
};

namespace {
constexpr u32 efi_loader_data = 2;
constexpr usize memory_map_capacity = 128 * 1024;
constexpr EFI_GUID gop_guid{0x9042a9de,0x23dc,0x4a38,{0x96,0xfb,0x7a,0xde,0xd0,0x80,0x51,0x6a}};
constexpr EFI_GUID acpi20_guid{0x8868e871,0xe4f1,0x11d3,{0xbc,0x22,0x00,0x80,0xc7,0x3c,0x88,0x81}};
constexpr EFI_GUID acpi10_guid{0xeb9d2d30,0x2d88,0x11d3,{0x9a,0x16,0x00,0x90,0x27,0x3f,0xc1,0x4d}};
constexpr EFI_GUID rng_guid{0x3152bca5,0xeade,0x433d,{0x86,0x2e,0xc0,0x1c,0xdc,0x29,0x1f,0x44}};

void serial_out(u16 port, u8 value)
{
    __asm__ volatile("outb %0, %1" : : "a"(value), "d"(port));
}
void serial_init()
{
    serial_out(0x3F9,0); serial_out(0x3FB,0x80);
    serial_out(0x3F8,1); serial_out(0x3F9,0);
    serial_out(0x3FB,3); serial_out(0x3FA,0xC7); serial_out(0x3FC,0x0B);
}
void serial_write(const char* text)
{
    while (text && *text) {
        if (*text == '\n') serial_out(0x3F8,'\r');
        serial_out(0x3F8,static_cast<u8>(*text++));
    }
}
void firmware_write(EFI_SYSTEM_TABLE* system,const CHAR16* text)
{
    if(system && system->con_out && system->con_out->output_string)
        system->con_out->output_string(system->con_out,text);
}
[[noreturn]] void stop_on_error(const char* message)
{
    serial_write("XYS BOOT ERROR: "); serial_write(message); serial_write("\n");
    for(;;) __asm__ volatile("cli; hlt");
}
bool guid_equal(const EFI_GUID& a,const EFI_GUID& b)
{
    const auto* x=reinterpret_cast<const u8*>(&a);
    const auto* y=reinterpret_cast<const u8*>(&b);
    for(usize i=0;i<sizeof(EFI_GUID);++i) if(x[i]!=y[i]) return false;
    return true;
}
bool fill_rdrand_seed(u8* output,usize length) {
    u32 eax=1,ebx=0,ecx=0,edx=0;
    __asm__ volatile("cpuid" : "+a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "c"(0));
    if((ecx&(1u<<30))==0)return false;
    usize offset=0;
    while(offset<length){
        u32 value=0;u8 success=0;bool generated=false;
        for(u32 retry=0;retry<10;++retry){
            __asm__ volatile("rdrand %0; setc %1" : "=r"(value), "=qm"(success));
            if(success){generated=true;break;}
        }
        if(!generated)return false;
        for(u32 byte=0;byte<4 && offset<length;++byte)output[offset++]=static_cast<u8>(value>>(byte*8));
    }
    return true;
}
void* find_acpi_rsdp(EFI_SYSTEM_TABLE* system)
{
    void* fallback=nullptr;
    for(usize i=0;i<system->number_of_table_entries;++i) {
        const auto& entry=system->configuration_table[i];
        if(guid_equal(entry.vendor_guid,acpi20_guid)) return entry.vendor_table;
        if(guid_equal(entry.vendor_guid,acpi10_guid)) fallback=entry.vendor_table;
    }
    return fallback;
}
}

extern "C" [[noreturn]] void xys_kernel_main(const xys::boot::BootInfo* info);

extern "C" EFI_STATUS efi_main(EFI_HANDLE image_handle,EFI_SYSTEM_TABLE* system)
{
    if(!system || !system->boot_services) return 1;
    firmware_write(system,u"XYS SYSTEM FIRMWARE ENTRY\r\n");
    firmware_write(system,u"Collecting GOP and ACPI handoff...\r\n");
    serial_init();
    serial_write("\nXYS: UEFI ENTRY REACHED\n");

    auto* boot=system->boot_services;
    if(!boot->allocate_pool || !boot->get_memory_map || !boot->exit_boot_services ||
       !boot->locate_protocol) stop_on_error("required UEFI service unavailable");

    xys::boot::BootInfo info{};
    info.magic=xys::boot::boot_info_magic;
    info.version=xys::boot::boot_info_version;
    info.structure_size=sizeof(info);
    info.firmware_system_table_revision=system->header.revision;

    void* gop_interface=nullptr;
    EFI_GUID gop=gop_guid;
    if(boot->locate_protocol(&gop,nullptr,&gop_interface)==0 && gop_interface) {
        auto* graphics=static_cast<EFI_GRAPHICS_OUTPUT_PROTOCOL*>(gop_interface);
        if(graphics->mode && graphics->mode->info) {
            const auto* mode=graphics->mode->info;
            info.framebuffer_base=graphics->mode->framebuffer_base;
            info.framebuffer_size=graphics->mode->framebuffer_size;
            info.framebuffer_width=mode->horizontal_resolution;
            info.framebuffer_height=mode->vertical_resolution;
            info.pixels_per_scanline=mode->pixels_per_scan_line;
            info.pixel_format=static_cast<xys::boot::PixelFormat>(mode->pixel_format);
        }
    }
    info.acpi_rsdp=find_acpi_rsdp(system);
    void* rng_interface=nullptr;
    EFI_GUID rng_protocol=rng_guid;
    if(boot->locate_protocol(&rng_protocol,nullptr,&rng_interface)==0 && rng_interface) {
        auto* rng=static_cast<EFI_RNG_PROTOCOL*>(rng_interface);
        if(rng->get_rng && rng->get_rng(rng,nullptr,sizeof(info.entropy_seed),info.entropy_seed)==0) {
            info.reserved0|=3u;
            serial_write("XYS: UEFI RNG 256-BIT SEED CAPTURED\n");
        }
    }
    if((info.reserved0&1u)==0 && fill_rdrand_seed(info.entropy_seed,sizeof(info.entropy_seed))) {
        info.reserved0|=1u;serial_write("XYS: CPU RDRAND 256-BIT SEED CAPTURED\n");
    }
    if((info.reserved0&1u)==0) serial_write("XYS: SECURE ENTROPY SOURCE UNAVAILABLE\n");
    if(info.framebuffer_base) serial_write("XYS: GOP FRAMEBUFFER DISCOVERED\n");
    else serial_write("XYS: GOP FRAMEBUFFER UNAVAILABLE\n");
    if(info.acpi_rsdp) serial_write("XYS: ACPI RSDP DISCOVERED\n");
    else serial_write("XYS: ACPI RSDP UNAVAILABLE\n");

    void* memory_map=nullptr;
    EFI_STATUS status=boot->allocate_pool(efi_loader_data,memory_map_capacity,&memory_map);
    if(status || !memory_map) stop_on_error("memory-map buffer allocation failed");

    usize map_size=memory_map_capacity,map_key=0,descriptor_size=0;
    u32 descriptor_version=0;
    status=boot->get_memory_map(&map_size,memory_map,&map_key,&descriptor_size,&descriptor_version);
    if(status || !descriptor_size || map_size>memory_map_capacity)
        stop_on_error("GetMemoryMap failed or map geometry invalid");

    info.memory_map=memory_map;
    info.memory_map_size=map_size;
    info.memory_descriptor_size=descriptor_size;
    info.memory_descriptor_version=descriptor_version;

    status=boot->exit_boot_services(image_handle,map_key);
    if(status) {
        map_size=memory_map_capacity;
        status=boot->get_memory_map(&map_size,memory_map,&map_key,&descriptor_size,&descriptor_version);
        if(status || !descriptor_size || map_size>memory_map_capacity)
            stop_on_error("memory-map refresh failed");
        info.memory_map_size=map_size;
        info.memory_descriptor_size=descriptor_size;
        info.memory_descriptor_version=descriptor_version;
        status=boot->exit_boot_services(image_handle,map_key);
        if(status) stop_on_error("ExitBootServices retry failed");
    }

    xys_kernel_main(&info);
}