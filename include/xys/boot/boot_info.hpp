#pragma once

namespace xys::boot {
using u32 = unsigned int;
using u64 = unsigned long long;
using usize = unsigned long long;

inline constexpr u64 boot_info_magic = 0x585953424F4F5432ull;
inline constexpr u32 boot_info_version = 3;

enum class PixelFormat : u32 {
    rgb_reserved8 = 0,
    bgr_reserved8 = 1,
    bit_mask = 2,
    blt_only = 3
};

struct BootInfo {
    u64 magic;
    u32 version;
    u32 structure_size;

    const void* memory_map;
    usize memory_map_size;
    usize memory_descriptor_size;
    u32 memory_descriptor_version;
    u32 reserved0;

    u64 framebuffer_base;
    u64 framebuffer_size;
    u32 framebuffer_width;
    u32 framebuffer_height;
    u32 pixels_per_scanline;
    PixelFormat pixel_format;

    const void* acpi_rsdp;
    u64 firmware_system_table_revision;

    unsigned char entropy_seed[32];
};

static_assert(sizeof(BootInfo) == 128);
}