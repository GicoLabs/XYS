#include "xys/firmware/acpi.hpp"
using u8=unsigned char; using u16=unsigned short; using u32=unsigned int; using u64=unsigned long long; using usize=unsigned long long;
namespace xys::firmware {
namespace {
constexpr u64 framebuffer_limit=0x100000000ull;
void serial_out(u16 port,u8 value){__asm__ volatile("outb %0, %1" : : "a"(value),"d"(port));}
void serial_write(const char* text){while(text&&*text){if(*text=='\n')serial_out(0x3F8,'\r');serial_out(0x3F8,static_cast<u8>(*text++));}}// -----------------------------------------------------------------------------
// ACPI — validate RSDP and root table, then inventory firmware SDTs.
// -----------------------------------------------------------------------------
struct __attribute__((packed)) AcpiRsdp {
    char signature[8];
    u8 checksum;
    char oem_id[6];
    u8 revision;
    u32 rsdt_address;
    u32 length;
    u64 xsdt_address;
    u8 extended_checksum;
    u8 reserved[3];
};
struct __attribute__((packed)) AcpiSdtHeader {
    char signature[4];
    u32 length;
    u8 checksum;
    char oem_id[6];
    char oem_table_id[8];
    u32 oem_revision;
    u32 creator_id;
    u32 creator_revision;
};
bool checksum_valid(const void* data,usize length)
{
    const auto* bytes=static_cast<const u8*>(data);
    u8 sum=0;
    for(usize i=0;i<length;++i) sum=static_cast<u8>(sum+bytes[i]);
    return sum==0;
}
bool signature_is(const char* value,const char* expected)
{
    for(u32 i=0;i<4;++i) if(value[i]!=expected[i]) return false;
    return true;
}
void acpi_inventory(const void* rsdp_pointer)
{
    if(!rsdp_pointer) { serial_write("XYS: ACPI NOT PRESENT\n"); return; }
    const auto* rsdp=static_cast<const AcpiRsdp*>(rsdp_pointer);
    constexpr char expected[8]={'R','S','D',' ','P','T','R',' '};
    for(u32 i=0;i<8;++i) if(rsdp->signature[i]!=expected[i]) {
        serial_write("XYS: ACPI RSDP SIGNATURE INVALID\n"); return;
    }
    if(!checksum_valid(rsdp,20)) {
        serial_write("XYS: ACPI RSDP CHECKSUM INVALID\n"); return;
    }
    const AcpiSdtHeader* root=nullptr;
    bool xsdt=false;
    if(rsdp->revision>=2 && rsdp->length>=sizeof(AcpiRsdp) &&
       checksum_valid(rsdp,rsdp->length) && rsdp->xsdt_address<framebuffer_limit) {
        root=reinterpret_cast<const AcpiSdtHeader*>(rsdp->xsdt_address);
        xsdt=true;
    }
    if(!root && rsdp->rsdt_address!=0)
        root=reinterpret_cast<const AcpiSdtHeader*>(static_cast<u64>(rsdp->rsdt_address));
    if(!root || root->length<sizeof(AcpiSdtHeader) || root->length>1024*1024 ||
       !checksum_valid(root,root->length)) {
        serial_write("XYS: ACPI ROOT TABLE INVALID OR UNMAPPED\n"); return;
    }
    serial_write(xsdt?"XYS: ACPI XSDT VALID\n":"XYS: ACPI RSDT VALID\n");
    const usize entry_size=xsdt?8:4;
    const usize entries=(root->length-sizeof(AcpiSdtHeader))/entry_size;
    const auto* list=reinterpret_cast<const u8*>(root)+sizeof(AcpiSdtHeader);
    for(usize i=0;i<entries;++i) {
        u64 address=0;
        if(xsdt) address=*reinterpret_cast<const u64*>(list+i*entry_size);
        else address=*reinterpret_cast<const u32*>(list+i*entry_size);
        if(address>=framebuffer_limit) continue;
        const auto* table=reinterpret_cast<const AcpiSdtHeader*>(address);
        if(table->length<sizeof(AcpiSdtHeader) || table->length>4*1024*1024 ||
           !checksum_valid(table,table->length)) continue;
        if(signature_is(table->signature,"APIC")) serial_write("XYS: ACPI MADT/APIC FOUND\n");
        else if(signature_is(table->signature,"FACP")) serial_write("XYS: ACPI FADT FOUND\n");
        else if(signature_is(table->signature,"HPET")) serial_write("XYS: ACPI HPET FOUND\n");
        else if(signature_is(table->signature,"MCFG")) serial_write("XYS: ACPI MCFG FOUND\n");
    }
}

}
void inventory(const void* rsdp){acpi_inventory(rsdp);}
}