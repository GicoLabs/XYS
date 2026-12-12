#pragma once
namespace xys::system {
using u32 = unsigned int;
enum class ServiceId : u32 { kernel, memory, firmware, graphics, input, browser, network, count };
enum class ServiceState : u32 { stopped, starting, running, failed };
struct ServiceInfo { const char* name; ServiceState state; u32 generation; };
void initialize();
bool set_state(ServiceId id, ServiceState state);
const ServiceInfo* get(ServiceId id);
const ServiceInfo* all();
u32 count();
const char* state_name(ServiceState state);
}