#include "xys/arch/x86_64/descriptors.hpp"
using u8=unsigned char; using u16=unsigned short; using u32=unsigned int; using u64=unsigned long long; using usize=unsigned long long;
namespace xys::arch {
namespace {
void serial_out(u16 port,u8 value){__asm__ volatile("outb %0, %1" : : "a"(value),"d"(port));}
void serial_write(const char* text){while(text&&*text){if(*text=='\n')serial_out(0x3F8,'\r');serial_out(0x3F8,static_cast<u8>(*text++));}}
void serial_hex(u64 value){static constexpr char digits[]="0123456789ABCDEF";serial_write("0x");for(int shift=60;shift>=0;shift-=4){const char c[2]={digits[(value>>shift)&0xF],0};serial_write(c);}}
[[noreturn]] void halt(){for(;;)__asm__ volatile("cli; hlt");}// -----------------------------------------------------------------------------
// GDT / IDT — kernel-owned descriptor tables and fatal exception diagnostics.
// -----------------------------------------------------------------------------
struct __attribute__((packed)) GdtPointer { u16 limit; u64 base; };
struct __attribute__((packed)) IdtGate {
    u16 offset_low;
    u16 selector;
    u8 ist;
    u8 attributes;
    u16 offset_middle;
    u32 offset_high;
    u32 reserved;
};
struct __attribute__((packed)) IdtPointer { u16 limit; u64 base; };

alignas(16) u64 gdt[3] = {
    0,
    0x00AF9A000000FFFFull,
    0x00CF92000000FFFFull
};
alignas(16) IdtGate idt[256]{};

extern "C" void xys_gdt_load(const GdtPointer*);
extern "C" void xys_idt_load(const IdtPointer*);
extern "C" [[noreturn]] void xys_isr_common();
extern "C" [[noreturn]] void xys_exception_handler(u64 vector,u64 error,u64 instruction);

#define XYS_ISR_NOERR(n) \
extern "C" __attribute__((naked)) void xys_isr_##n() { \
    __asm__ volatile("pushq $0\n pushq $" #n "\n jmp xys_isr_common"); \
}
#define XYS_ISR_ERROR(n) \
extern "C" __attribute__((naked)) void xys_isr_##n() { \
    __asm__ volatile("pushq $" #n "\n jmp xys_isr_common"); \
}
XYS_ISR_NOERR(0)  XYS_ISR_NOERR(1)  XYS_ISR_NOERR(2)  XYS_ISR_NOERR(3)
XYS_ISR_NOERR(4)  XYS_ISR_NOERR(5)  XYS_ISR_NOERR(6)  XYS_ISR_NOERR(7)
XYS_ISR_ERROR(8)  XYS_ISR_NOERR(9) XYS_ISR_ERROR(10) XYS_ISR_ERROR(11)
XYS_ISR_ERROR(12) XYS_ISR_ERROR(13) XYS_ISR_ERROR(14) XYS_ISR_NOERR(15)
XYS_ISR_NOERR(16) XYS_ISR_ERROR(17) XYS_ISR_NOERR(18) XYS_ISR_NOERR(19)
XYS_ISR_NOERR(20) XYS_ISR_ERROR(21) XYS_ISR_NOERR(22) XYS_ISR_NOERR(23)
XYS_ISR_NOERR(24) XYS_ISR_NOERR(25) XYS_ISR_NOERR(26) XYS_ISR_NOERR(27)
XYS_ISR_NOERR(28) XYS_ISR_ERROR(29) XYS_ISR_ERROR(30) XYS_ISR_NOERR(31)
#undef XYS_ISR_NOERR
#undef XYS_ISR_ERROR

extern "C" __attribute__((naked)) void xys_isr_common()
{
    __asm__ volatile(
        "cli\n"
        "movq %rsp, %rax\n"
        "movq 0(%rax), %rcx\n"
        "movq 8(%rax), %rdx\n"
        "movq 16(%rax), %r8\n"
        "andq $-16, %rsp\n"
        "subq $32, %rsp\n"
        "callq xys_exception_handler\n"
        "ud2\n");
}

using Isr = void(*)();
Isr exception_stubs[32] = {
    xys_isr_0,xys_isr_1,xys_isr_2,xys_isr_3,xys_isr_4,xys_isr_5,xys_isr_6,xys_isr_7,
    xys_isr_8,xys_isr_9,xys_isr_10,xys_isr_11,xys_isr_12,xys_isr_13,xys_isr_14,xys_isr_15,
    xys_isr_16,xys_isr_17,xys_isr_18,xys_isr_19,xys_isr_20,xys_isr_21,xys_isr_22,xys_isr_23,
    xys_isr_24,xys_isr_25,xys_isr_26,xys_isr_27,xys_isr_28,xys_isr_29,xys_isr_30,xys_isr_31
};

void idt_set_gate(u8 vector,Isr handler)
{
    const u64 address=reinterpret_cast<u64>(handler);
    idt[vector].offset_low=static_cast<u16>(address);
    idt[vector].selector=0x08;
    idt[vector].ist=0;
    idt[vector].attributes=0x8E;
    idt[vector].offset_middle=static_cast<u16>(address>>16);
    idt[vector].offset_high=static_cast<u32>(address>>32);
    idt[vector].reserved=0;
}
void initialize_gdt()
{
    const GdtPointer pointer{static_cast<u16>(sizeof(gdt)-1),reinterpret_cast<u64>(gdt)};
    xys_gdt_load(&pointer);
    GdtPointer observed{};
    __asm__ volatile("sgdt %0" : "=m"(observed));
    if(observed.base!=pointer.base || observed.limit!=pointer.limit) {
        serial_write("XYS: GDT READBACK MISMATCH\n");
        halt();
    }
    serial_write("XYS: GDT INSTALLED AND VERIFIED\n");
}
void initialize_idt()
{
    for(u32 i=0;i<32;++i) idt_set_gate(static_cast<u8>(i),exception_stubs[i]);
    const IdtPointer pointer{static_cast<u16>(sizeof(idt)-1),reinterpret_cast<u64>(idt)};
    xys_idt_load(&pointer);
    serial_out(0x21,0xFF);
    serial_out(0xA1,0xFF);
    IdtPointer observed{};
    __asm__ volatile("sidt %0" : "=m"(observed));
    if(observed.base!=pointer.base || observed.limit!=pointer.limit) {
        serial_write("XYS: IDT READBACK MISMATCH\n");
        halt();
    }
    serial_write("XYS: IDT INSTALLED AND VERIFIED (32 CPU EXCEPTIONS)\n");
}
extern "C" [[noreturn]] void xys_exception_handler(u64 vector,u64 error,u64 instruction)
{
    serial_write("\nXYS FATAL CPU EXCEPTION vector=");
    serial_hex(vector);
    serial_write(" error=");
    serial_hex(error);
    serial_write(" rip=");
    serial_hex(instruction);
    serial_write("\nSYSTEM HALTED\n");
    halt();
}


}
extern "C" void xys_gdt_load(const GdtPointer* pointer)
{
    __asm__ volatile(
        "lgdt (%0)\n"
        "movw $0x10, %%ax\n"
        "movw %%ax, %%ds\n"
        "movw %%ax, %%es\n"
        "movw %%ax, %%ss\n"
        "pushq $0x08\n"
        "leaq 1f(%%rip), %%rax\n"
        "pushq %%rax\n"
        "lretq\n"
        "1:\n"
        : : "r"(pointer) : "rax","memory");
}
extern "C" void xys_idt_load(const IdtPointer* pointer)
{
    __asm__ volatile("lidt (%0)" : : "r"(pointer) : "memory");
}


void initialize_descriptors(){initialize_gdt();initialize_idt();}
}