#include "xys/crypto/x25519.hpp"

namespace xys::crypto {
namespace {
using u64=unsigned long long;
using u128=unsigned __int128;
constexpr u64 MASK51=(1ull<<51)-1ull;
struct Field { u64 v[5]; };

u64 load64(const unsigned char* p){
    u64 value=0;for(unsigned int i=0;i<8;++i)value|=static_cast<u64>(p[i])<<(8u*i);return value;
}
void store64(unsigned char* p,u64 value){for(unsigned int i=0;i<8;++i)p[i]=static_cast<unsigned char>(value>>(8u*i));}
Field zero(){return {{0,0,0,0,0}};}
Field one(){return {{1,0,0,0,0}};}
Field from_bytes(const unsigned char s[32]){
    Field h{};
    h.v[0]=load64(s)&MASK51;
    h.v[1]=(load64(s+6)>>3)&MASK51;
    h.v[2]=(load64(s+12)>>6)&MASK51;
    h.v[3]=(load64(s+19)>>1)&MASK51;
    h.v[4]=(load64(s+24)>>12)&MASK51;
    return h;
}
void carry(Field& h){
    u64 c=h.v[0]>>51;h.v[0]&=MASK51;h.v[1]+=c;
    c=h.v[1]>>51;h.v[1]&=MASK51;h.v[2]+=c;
    c=h.v[2]>>51;h.v[2]&=MASK51;h.v[3]+=c;
    c=h.v[3]>>51;h.v[3]&=MASK51;h.v[4]+=c;
    c=h.v[4]>>51;h.v[4]&=MASK51;h.v[0]+=c*19u;
    c=h.v[0]>>51;h.v[0]&=MASK51;h.v[1]+=c;
}
Field add(const Field& a,const Field& b){
    Field h{};for(unsigned int i=0;i<5;++i)h.v[i]=a.v[i]+b.v[i];carry(h);return h;
}
Field sub(const Field& a,const Field& b){
    Field h{};
    h.v[0]=a.v[0]+2u*(MASK51-18u)-b.v[0];
    for(unsigned int i=1;i<5;++i)h.v[i]=a.v[i]+2u*MASK51-b.v[i];
    carry(h);return h;
}
Field mul(const Field& f,const Field& g){
    const u128 h0=static_cast<u128>(f.v[0])*g.v[0]+19u*(static_cast<u128>(f.v[1])*g.v[4]+static_cast<u128>(f.v[2])*g.v[3]+static_cast<u128>(f.v[3])*g.v[2]+static_cast<u128>(f.v[4])*g.v[1]);
    const u128 h1=static_cast<u128>(f.v[0])*g.v[1]+static_cast<u128>(f.v[1])*g.v[0]+19u*(static_cast<u128>(f.v[2])*g.v[4]+static_cast<u128>(f.v[3])*g.v[3]+static_cast<u128>(f.v[4])*g.v[2]);
    const u128 h2=static_cast<u128>(f.v[0])*g.v[2]+static_cast<u128>(f.v[1])*g.v[1]+static_cast<u128>(f.v[2])*g.v[0]+19u*(static_cast<u128>(f.v[3])*g.v[4]+static_cast<u128>(f.v[4])*g.v[3]);
    const u128 h3=static_cast<u128>(f.v[0])*g.v[3]+static_cast<u128>(f.v[1])*g.v[2]+static_cast<u128>(f.v[2])*g.v[1]+static_cast<u128>(f.v[3])*g.v[0]+19u*static_cast<u128>(f.v[4])*g.v[4];
    const u128 h4=static_cast<u128>(f.v[0])*g.v[4]+static_cast<u128>(f.v[1])*g.v[3]+static_cast<u128>(f.v[2])*g.v[2]+static_cast<u128>(f.v[3])*g.v[1]+static_cast<u128>(f.v[4])*g.v[0];
    u128 t0=h0,t1=h1,t2=h2,t3=h3,t4=h4;
    u64 c=static_cast<u64>(t0>>51);t0&=MASK51;t1+=c;
    c=static_cast<u64>(t1>>51);t1&=MASK51;t2+=c;
    c=static_cast<u64>(t2>>51);t2&=MASK51;t3+=c;
    c=static_cast<u64>(t3>>51);t3&=MASK51;t4+=c;
    c=static_cast<u64>(t4>>51);t4&=MASK51;t0+=static_cast<u128>(c)*19u;
    c=static_cast<u64>(t0>>51);t0&=MASK51;t1+=c;
    Field out{{static_cast<u64>(t0),static_cast<u64>(t1),static_cast<u64>(t2),static_cast<u64>(t3),static_cast<u64>(t4)}};
    carry(out);return out;
}
Field square(const Field& a){return mul(a,a);}
Field multiply_small(const Field& a,u64 n){ return mul(a,Field{{n,0,0,0,0}}); }
void conditional_swap(Field& a,Field& b,unsigned int swap){
    const u64 mask=0ull-static_cast<u64>(swap);
    for(unsigned int i=0;i<5;++i){const u64 x=mask&(a.v[i]^b.v[i]);a.v[i]^=x;b.v[i]^=x;}
}
void to_bytes(unsigned char out[32],Field h){
    carry(h);carry(h);carry(h);
    Field g=h;
    g.v[0]+=19u;
    u64 c=g.v[0]>>51;g.v[0]&=MASK51;
    for(unsigned int i=1;i<5;++i){g.v[i]+=c;c=g.v[i]>>51;g.v[i]&=MASK51;}
    const u64 mask=0ull-c;
    for(unsigned int i=0;i<5;++i)h.v[i]=(h.v[i]&~mask)|(g.v[i]&mask);
    const u64 q0=h.v[0]|(h.v[1]<<51);
    const u64 q1=(h.v[1]>>13)|(h.v[2]<<38);
    const u64 q2=(h.v[2]>>26)|(h.v[3]<<25);
    const u64 q3=(h.v[3]>>39)|(h.v[4]<<12);
    store64(out,q0);store64(out+8,q1);store64(out+16,q2);store64(out+24,q3);
}
Field invert(const Field& z){
    static constexpr unsigned char exponent[32]={
        0xEB,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
        0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
        0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,
        0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x7F
    };
    Field result=one();
    for(int bit=254;bit>=0;--bit){
        result=square(result);
        if((exponent[static_cast<unsigned int>(bit)>>3]>>(bit&7))&1u)result=mul(result,z);
    }
    return result;
}
bool all_zero(const unsigned char p[32]){
    unsigned int value=0;for(unsigned int i=0;i<32;++i)value|=p[i];return value==0;
}
bool equal_hex(const unsigned char actual[32],const char* expected){
    static constexpr char digits[]="0123456789abcdef";unsigned int diff=0;
    for(unsigned int i=0;i<32;++i){diff|=static_cast<unsigned int>(digits[actual[i]>>4]!=expected[i*2]);diff|=static_cast<unsigned int>(digits[actual[i]&15]!=expected[i*2+1]);}
    return diff==0;
}
void from_hex(unsigned char out[32],const char* text){
    auto nibble=[](char c)->unsigned char{return static_cast<unsigned char>(c>='0'&&c<='9'?c-'0':c-'a'+10);};
    for(unsigned int i=0;i<32;++i)out[i]=static_cast<unsigned char>((nibble(text[i*2])<<4)|nibble(text[i*2+1]));
}
}
bool x25519(unsigned char output[32],const unsigned char scalar[32],const unsigned char point[32]){
    if(!output||!scalar||!point)return false;
    unsigned char k[32];for(unsigned int i=0;i<32;++i)k[i]=scalar[i];
    k[0]&=248u;k[31]&=127u;k[31]|=64u;
    unsigned char u_bytes[32];for(unsigned int i=0;i<32;++i)u_bytes[i]=point[i];u_bytes[31]&=127u;
    const Field x1=from_bytes(u_bytes);
    Field x2=one(),z2=zero(),x3=x1,z3=one();
    unsigned int swap=0;
    for(int pos=254;pos>=0;--pos){
        const unsigned int bit=(k[static_cast<unsigned int>(pos)>>3]>>(pos&7))&1u;
        swap^=bit;conditional_swap(x2,x3,swap);conditional_swap(z2,z3,swap);swap=bit;
        const Field a=add(x2,z2),aa=square(a),b=sub(x2,z2),bb=square(b),e=sub(aa,bb);
        const Field c=add(x3,z3),d=sub(x3,z3),da=mul(d,a),cb=mul(c,b);
        const Field da_cb=add(da,cb),da_m_cb=sub(da,cb);
        x3=square(da_cb);z3=mul(x1,square(da_m_cb));
        x2=mul(aa,bb);z2=mul(e,add(aa,multiply_small(e,121665u)));
    }
    conditional_swap(x2,x3,swap);conditional_swap(z2,z3,swap);
    const Field result=mul(x2,invert(z2));
    to_bytes(output,result);
    volatile unsigned char* secret=k;for(unsigned int i=0;i<32;++i)secret[i]=0;
    secret=u_bytes;for(unsigned int i=0;i<32;++i)secret[i]=0;
    return !all_zero(output);
}
bool x25519_self_test(){
    unsigned char alice_private[32],bob_private[32],alice_public[32],bob_public[32],base[32]{},shared[32]{};
    from_hex(alice_private,"77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    from_hex(bob_private,"5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    base[0]=9;
    if(!x25519(alice_public,alice_private,base)||!equal_hex(alice_public,"8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a"))return false;
    if(!x25519(bob_public,bob_private,base)||!equal_hex(bob_public,"de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f"))return false;
    if(!x25519(shared,alice_private,bob_public)||!equal_hex(shared,"4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742"))return false;
    return true;
}
}