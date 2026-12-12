#include "xys/crypto/entropy.hpp"
#include "xys/crypto/sha256.hpp"

namespace xys::crypto {
namespace {
unsigned char drbg_key[32]{};
unsigned char drbg_value[32]{};
bool ready=false;

void hmac_parts(const unsigned char key[32],const unsigned char* a,unsigned int al,
                const unsigned char* b,unsigned int bl,const unsigned char* c,unsigned int cl,
                unsigned char output[32]){
    unsigned char data[128]{};unsigned int n=0;
    for(unsigned int i=0;i<al&&n<sizeof(data);++i)data[n++]=a[i];
    for(unsigned int i=0;i<bl&&n<sizeof(data);++i)data[n++]=b[i];
    for(unsigned int i=0;i<cl&&n<sizeof(data);++i)data[n++]=c[i];
    hmac_sha256(key,32,data,n,output);
    volatile unsigned char* p=data;for(unsigned int i=0;i<sizeof(data);++i)p[i]=0;
}
void update(const unsigned char* provided,unsigned int length){
    unsigned char marker=0,next[32]{};
    hmac_parts(drbg_key,drbg_value,32,&marker,1,provided,length,next);
    for(unsigned int i=0;i<32;++i)drbg_key[i]=next[i];
    hmac_sha256(drbg_key,32,drbg_value,32,next);
    for(unsigned int i=0;i<32;++i)drbg_value[i]=next[i];
    if(provided&&length){
        marker=1;
        hmac_parts(drbg_key,drbg_value,32,&marker,1,provided,length,next);
        for(unsigned int i=0;i<32;++i)drbg_key[i]=next[i];
        hmac_sha256(drbg_key,32,drbg_value,32,next);
        for(unsigned int i=0;i<32;++i)drbg_value[i]=next[i];
    }
    volatile unsigned char* p=next;for(unsigned int i=0;i<32;++i)p[i]=0;
}
}
bool entropy_initialize(const unsigned char seed[32]){
    if(!seed)return false;
    for(unsigned int i=0;i<32;++i){drbg_key[i]=0;drbg_value[i]=1;}
    ready=true;update(seed,32);return true;
}
bool entropy_generate(unsigned char* output,unsigned int length){
    if(!ready||(!output&&length)||length>65536u)return false;
    unsigned int produced=0;unsigned char next[32]{};
    while(produced<length){
        hmac_sha256(drbg_key,32,drbg_value,32,next);
        for(unsigned int i=0;i<32;++i)drbg_value[i]=next[i];
        const unsigned int take=(length-produced<32)?length-produced:32;
        for(unsigned int i=0;i<take;++i)output[produced+i]=next[i];
        produced+=take;
    }
    update(nullptr,0);
    volatile unsigned char* p=next;for(unsigned int i=0;i<32;++i)p[i]=0;
    return true;
}
bool entropy_available(){return ready;}
bool entropy_self_test(){
    unsigned char seed[32],output[32]{};
    for(unsigned int i=0;i<32;++i)seed[i]=static_cast<unsigned char>(i);
    if(!entropy_initialize(seed)||!entropy_generate(output,32))return false;
    static constexpr unsigned char expected[32]={
        0x32,0x26,0x43,0x7D,0xD9,0xF9,0x8B,0x17,0x59,0x1A,0xAD,0x73,0x13,0x83,0x30,0x32,
        0x13,0x43,0x9F,0x64,0xD0,0x29,0xA5,0x76,0x4E,0x84,0xE3,0x62,0x56,0xDD,0xEB,0x79
    };
    unsigned int diff=0;for(unsigned int i=0;i<32;++i)diff|=output[i]^expected[i];
    volatile unsigned char* p=seed;for(unsigned int i=0;i<32;++i)p[i]=0;
    p=output;for(unsigned int i=0;i<32;++i)p[i]=0;
    ready=false;for(unsigned int i=0;i<32;++i){drbg_key[i]=0;drbg_value[i]=0;}
    return diff==0;
}
}