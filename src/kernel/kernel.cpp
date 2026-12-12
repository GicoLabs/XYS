#include "xys/boot/boot_info.hpp"
#include "xys/ui/ui.hpp"
#include "xys/system/system_manager.hpp"
#include "xys/arch/x86_64/descriptors.hpp"
#include "xys/arch/x86_64/vmm.hpp"
#include "xys/memory/pmm.hpp"
#include "xys/firmware/acpi.hpp"
#include "xys/net/network.hpp"
#include "xys/crypto/sha256.hpp"
#include "xys/crypto/aes_gcm.hpp"
#include "xys/crypto/entropy.hpp"
#include "xys/crypto/x25519.hpp"
#include "xys/crypto/tls13.hpp"
using u8=unsigned char;using u16=unsigned short;using u32=unsigned int;using u64=unsigned long long;
namespace {
void serial_out(u16 p,u8 v){__asm__ volatile("outb %0,%1"::"a"(v),"d"(p));}
void serial_write(const char* s){while(s&&*s){if(*s=='\n')serial_out(0x3F8,'\r');serial_out(0x3F8,static_cast<u8>(*s++));}}
void serial_hex(u64 v){static constexpr char d[]="0123456789ABCDEF";serial_write("0x");for(int n=60;n>=0;n-=4){const char c[2]={d[(v>>n)&15],0};serial_write(c);}}
[[noreturn]] void halt(){for(;;)__asm__ volatile("cli; hlt");}
}
extern "C" [[noreturn]] void xys_kernel_main(const xys::boot::BootInfo* info){
 serial_write("\nXYS KERNEL: CONTROL TRANSFERRED\n");
 if(!info||info->magic!=xys::boot::boot_info_magic||info->version!=xys::boot::boot_info_version||info->structure_size!=sizeof(xys::boot::BootInfo)||!info->memory_map||!info->memory_descriptor_size||info->memory_map_size<info->memory_descriptor_size){serial_write("XYS KERNEL: BOOTINFO VALIDATION FAILED\n");halt();}
 serial_write("XYS: BOOTINFO V3 VALIDATED\n");
 if(!xys::crypto::self_test()){serial_write("XYS: CRYPTO SHA256/HMAC/HKDF SELF-TEST FAILED\n");halt();}
 serial_write("XYS: SHA256 + HMAC-SHA256 + HKDF-SHA256 TESTS PASSED\n");
 if(!xys::crypto::aes_gcm_self_test()){serial_write("XYS: AES-128-GCM SELF-TEST FAILED\n");halt();}
 serial_write("XYS: AES-128-GCM ENCRYPT/DECRYPT/AUTH TESTS PASSED\n");
 if(!xys::crypto::x25519_self_test()){serial_write("XYS: X25519 RFC7748 SELF-TEST FAILED\n");halt();}
 serial_write("XYS: X25519 RFC7748 KEY AGREEMENT TESTS PASSED\n");
 if(!xys::crypto::tls13_self_test()){serial_write("XYS: TLS 1.3 RECORD SELF-TEST FAILED\n");halt();}
 serial_write("XYS: TLS 1.3 CLIENTHELLO / SERVERHELLO / KEY SCHEDULE TESTS PASSED\n");
 if(!xys::crypto::entropy_self_test()){serial_write("XYS: HMAC-DRBG SELF-TEST FAILED\n");halt();}
 serial_write("XYS: HMAC-DRBG DETERMINISTIC TEST PASSED\n");
 if((info->reserved0&1u)!=0 && xys::crypto::entropy_initialize(info->entropy_seed)){
  if((info->reserved0&2u)!=0) serial_write("XYS: SECURE ENTROPY SEEDED FROM UEFI RNG\n");
  else serial_write("XYS: SECURE ENTROPY SEEDED FROM CPU RDRAND\n");
 } else serial_write("XYS: SECURE ENTROPY UNAVAILABLE - TLS MUST REMAIN DISABLED\n");
 xys::arch::initialize_descriptors();xys::arch::initialize_vmm();
 if(!xys::memory::initialize(info)){serial_write("XYS: PMM INITIALIZATION FAILED\n");halt();}
 const u64 frame=xys::memory::allocate_frame();
 if(!frame||!xys::memory::free_frame(frame)||xys::memory::free_frame(frame)||xys::memory::free_frame(0)){serial_write("XYS: PMM SELF-TEST FAILED\n");halt();}
 serial_write("XYS: PMM READY — FREE FRAMES ");serial_hex(xys::memory::free_frames());serial_write("\n");
 xys::system::initialize();serial_write("XYS: SYSTEM MANAGER SERVICE REGISTRY INITIALIZED\n");
 xys::firmware::inventory(info->acpi_rsdp);
 if(xys::net::initialize())xys::system::set_state(xys::system::ServiceId::network,xys::system::ServiceState::running);
 else xys::system::set_state(xys::system::ServiceId::network,xys::system::ServiceState::failed);
 xys::ui::start(info);
}