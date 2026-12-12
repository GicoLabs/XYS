#include "xys/system/system_manager.hpp"
namespace xys::system {
namespace {
ServiceInfo services[static_cast<u32>(ServiceId::count)] = {
    {"KERNEL",ServiceState::stopped,0},{"MEMORY",ServiceState::stopped,0},
    {"FIRMWARE",ServiceState::stopped,0},{"GRAPHICS",ServiceState::stopped,0},
    {"INPUT",ServiceState::stopped,0},{"BROWZER",ServiceState::stopped,0},
    {"NETWORK",ServiceState::stopped,0}
};
}
void initialize() {
    for(u32 i=0;i<count();++i){services[i].state=ServiceState::stopped;services[i].generation=0;}
    set_state(ServiceId::kernel,ServiceState::running);
    set_state(ServiceId::memory,ServiceState::running);
    set_state(ServiceId::firmware,ServiceState::running);
}
bool set_state(ServiceId id,ServiceState state){const u32 i=static_cast<u32>(id);if(i>=count())return false;services[i].state=state;++services[i].generation;return true;}
const ServiceInfo* get(ServiceId id){const u32 i=static_cast<u32>(id);return i<count()?&services[i]:nullptr;}
const ServiceInfo* all(){return services;}
u32 count(){return static_cast<u32>(ServiceId::count);}
const char* state_name(ServiceState s){switch(s){case ServiceState::stopped:return "STOPPED";case ServiceState::starting:return "STARTING";case ServiceState::running:return "RUNNING";case ServiceState::failed:return "FAILED";}return "UNKNOWN";}
}