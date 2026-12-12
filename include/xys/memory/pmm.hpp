#pragma once
#include "xys/boot/boot_info.hpp"
namespace xys::memory {
using u64 = unsigned long long;
bool initialize(const xys::boot::BootInfo* info);
u64 allocate_frame();
bool free_frame(u64 address);
u64 free_frames();
}