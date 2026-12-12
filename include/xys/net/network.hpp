#pragma once
namespace xys::net {
struct AdapterInfo {
    unsigned short vendor_id, device_id;
    unsigned char bus, device, function;
    unsigned long long mmio_base;
    unsigned char mac[6];
    bool link_up;
    unsigned int ipv4_address, subnet_mask, gateway, dns_server;
};
bool initialize();
const AdapterInfo* adapter();
const char* status();
bool http_get(const char* host,const char* path,char* output,unsigned int capacity,unsigned int& output_length,unsigned short& status_code);
}