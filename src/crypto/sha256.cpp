#include "xys/crypto/sha256.hpp"

namespace xys::crypto {
namespace {
constexpr unsigned int K[64] = {
    0x428A2F98u,0x71374491u,0xB5C0FBCFu,0xE9B5DBA5u,
    0x3956C25Bu,0x59F111F1u,0x923F82A4u,0xAB1C5ED5u,
    0xD807AA98u,0x12835B01u,0x243185BEu,0x550C7DC3u,
    0x72BE5D74u,0x80DEB1FEu,0x9BDC06A7u,0xC19BF174u,
    0xE49B69C1u,0xEFBE4786u,0x0FC19DC6u,0x240CA1CCu,
    0x2DE92C6Fu,0x4A7484AAu,0x5CB0A9DCu,0x76F988DAu,
    0x983E5152u,0xA831C66Du,0xB00327C8u,0xBF597FC7u,
    0xC6E00BF3u,0xD5A79147u,0x06CA6351u,0x14292967u,
    0x27B70A85u,0x2E1B2138u,0x4D2C6DFCu,0x53380D13u,
    0x650A7354u,0x766A0ABBu,0x81C2C92Eu,0x92722C85u,
    0xA2BFE8A1u,0xA81A664Bu,0xC24B8B70u,0xC76C51A3u,
    0xD192E819u,0xD6990624u,0xF40E3585u,0x106AA070u,
    0x19A4C116u,0x1E376C08u,0x2748774Cu,0x34B0BCB5u,
    0x391C0CB3u,0x4ED8AA4Au,0x5B9CCA4Fu,0x682E6FF3u,
    0x748F82EEu,0x78A5636Fu,0x84C87814u,0x8CC70208u,
    0x90BEFFFAu,0xA4506CEBu,0xBEF9A3F7u,0xC67178F2u
};
unsigned int rotate_right(unsigned int value, unsigned int count) {
    return (value >> count) | (value << (32u - count));
}
unsigned int load_be32(const unsigned char* p) {
    return (static_cast<unsigned int>(p[0]) << 24) |
           (static_cast<unsigned int>(p[1]) << 16) |
           (static_cast<unsigned int>(p[2]) << 8) |
           static_cast<unsigned int>(p[3]);
}
void store_be32(unsigned char* p, unsigned int value) {
    p[0] = static_cast<unsigned char>(value >> 24);
    p[1] = static_cast<unsigned char>(value >> 16);
    p[2] = static_cast<unsigned char>(value >> 8);
    p[3] = static_cast<unsigned char>(value);
}
void store_be64(unsigned char* p, unsigned long long value) {
    for (unsigned int i = 0; i < 8; ++i)
        p[i] = static_cast<unsigned char>(value >> (56u - i * 8u));
}
void transform(Sha256& context, const unsigned char block[64]) {
    unsigned int w[64]{};
    for (unsigned int i = 0; i < 16; ++i) w[i] = load_be32(block + i * 4u);
    for (unsigned int i = 16; i < 64; ++i) {
        const unsigned int s0 = rotate_right(w[i-15],7) ^ rotate_right(w[i-15],18) ^ (w[i-15] >> 3);
        const unsigned int s1 = rotate_right(w[i-2],17) ^ rotate_right(w[i-2],19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    unsigned int a=context.state[0], b=context.state[1], c=context.state[2], d=context.state[3];
    unsigned int e=context.state[4], f=context.state[5], g=context.state[6], h=context.state[7];
    for (unsigned int i = 0; i < 64; ++i) {
        const unsigned int s1=rotate_right(e,6)^rotate_right(e,11)^rotate_right(e,25);
        const unsigned int ch=(e&f)^(~e&g);
        const unsigned int t1=h+s1+ch+K[i]+w[i];
        const unsigned int s0=rotate_right(a,2)^rotate_right(a,13)^rotate_right(a,22);
        const unsigned int maj=(a&b)^(a&c)^(b&c);
        const unsigned int t2=s0+maj;
        h=g;g=f;f=e;e=d+t1;d=c;c=b;b=a;a=t1+t2;
    }
    context.state[0]+=a;context.state[1]+=b;context.state[2]+=c;context.state[3]+=d;
    context.state[4]+=e;context.state[5]+=f;context.state[6]+=g;context.state[7]+=h;
}
void secure_zero(unsigned char* p, unsigned int n) {
    volatile unsigned char* v = p;
    while (n--) *v++ = 0;
}
bool equals_hex(const unsigned char* actual, const char* expected) {
    static constexpr char digits[] = "0123456789abcdef";
    unsigned int difference = 0;
    for (unsigned int i = 0; i < 32; ++i) {
        difference |= static_cast<unsigned int>(digits[actual[i] >> 4] != expected[i*2]);
        difference |= static_cast<unsigned int>(digits[actual[i] & 15] != expected[i*2+1]);
    }
    return difference == 0;
}
}

void sha256_init(Sha256& c) {
    static constexpr unsigned int initial[8] = {
        0x6A09E667u,0xBB67AE85u,0x3C6EF372u,0xA54FF53Au,
        0x510E527Fu,0x9B05688Cu,0x1F83D9ABu,0x5BE0CD19u
    };
    for (unsigned int i=0;i<8;++i) c.state[i]=initial[i];
    c.bit_count=0;c.block_length=0;
    for (unsigned int i=0;i<64;++i)c.block[i]=0;
}
void sha256_update(Sha256& c, const unsigned char* data, unsigned int length) {
    if (!data || !length) return;
    c.bit_count += static_cast<unsigned long long>(length) * 8ull;
    for (unsigned int i=0;i<length;++i) {
        c.block[c.block_length++]=data[i];
        if (c.block_length==64) { transform(c,c.block);c.block_length=0; }
    }
}
void sha256_final(Sha256& c, unsigned char digest[32]) {
    if (!digest) return;
    const unsigned long long bits=c.bit_count;
    c.block[c.block_length++]=0x80;
    if (c.block_length>56) {
        while(c.block_length<64)c.block[c.block_length++]=0;
        transform(c,c.block);c.block_length=0;
    }
    while(c.block_length<56)c.block[c.block_length++]=0;
    store_be64(c.block+56,bits);
    transform(c,c.block);
    for(unsigned int i=0;i<8;++i)store_be32(digest+i*4u,c.state[i]);
    secure_zero(c.block,64);
    c.block_length=0;c.bit_count=0;
}
void sha256(const unsigned char* data,unsigned int length,unsigned char digest[32]) {
    Sha256 c{};sha256_init(c);sha256_update(c,data,length);sha256_final(c,digest);
}
void hmac_sha256(const unsigned char* key,unsigned int key_length,
                 const unsigned char* data,unsigned int data_length,unsigned char digest[32]) {
    if (!digest) return;
    unsigned char key_block[64]{},inner_hash[32]{},pad[64]{};
    if (key && key_length>64) sha256(key,key_length,key_block);
    else if (key && key_length) for(unsigned int i=0;i<key_length;++i)key_block[i]=key[i];
    for(unsigned int i=0;i<64;++i)pad[i]=static_cast<unsigned char>(key_block[i]^0x36u);
    Sha256 inner{};sha256_init(inner);sha256_update(inner,pad,64);sha256_update(inner,data,data_length);sha256_final(inner,inner_hash);
    for(unsigned int i=0;i<64;++i)pad[i]=static_cast<unsigned char>(key_block[i]^0x5Cu);
    Sha256 outer{};sha256_init(outer);sha256_update(outer,pad,64);sha256_update(outer,inner_hash,32);sha256_final(outer,digest);
    secure_zero(key_block,64);secure_zero(inner_hash,32);secure_zero(pad,64);
}
bool hkdf_sha256(const unsigned char* salt,unsigned int salt_length,
                 const unsigned char* input_key,unsigned int input_key_length,
                 const unsigned char* info,unsigned int info_length,
                 unsigned char* output,unsigned int output_length) {
    if ((!input_key && input_key_length)||(!salt && salt_length)||(!info && info_length)||
        (!output && output_length)||output_length>255u*32u) return false;
    unsigned char zero_salt[32]{},prk[32]{},previous[32]{},block[32]{};
    if (!salt || !salt_length) { salt=zero_salt;salt_length=32; }
    hmac_sha256(salt,salt_length,input_key,input_key_length,prk);
    unsigned int produced=0,previous_length=0;
    for(unsigned int counter=1;produced<output_length;++counter) {
        Sha256 unused{};(void)unused;
        unsigned char input[32+1024+1]{};
        if(info_length>1024){secure_zero(prk,32);return false;}
        for(unsigned int i=0;i<previous_length;++i)input[i]=previous[i];
        for(unsigned int i=0;i<info_length;++i)input[previous_length+i]=info[i];
        input[previous_length+info_length]=static_cast<unsigned char>(counter);
        hmac_sha256(prk,32,input,previous_length+info_length+1,block);
        for(unsigned int i=0;i<32;++i)previous[i]=block[i];
        previous_length=32;
        const unsigned int take=(output_length-produced<32)?output_length-produced:32;
        for(unsigned int i=0;i<take;++i)output[produced+i]=block[i];
        produced+=take;secure_zero(input,sizeof(input));
    }
    secure_zero(zero_salt,32);secure_zero(prk,32);secure_zero(previous,32);secure_zero(block,32);
    return true;
}
bool self_test() {
    static constexpr unsigned char abc[]={'a','b','c'};
    static constexpr char sha_expected[]="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    unsigned char digest[32]{};
    sha256(abc,3,digest);
    if(!equals_hex(digest,sha_expected))return false;
    static constexpr unsigned char hkey[]={'k','e','y'};
    static constexpr char message[]="The quick brown fox jumps over the lazy dog";
    static constexpr char hmac_expected[]="f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8";
    hmac_sha256(hkey,3,reinterpret_cast<const unsigned char*>(message),43,digest);
    if(!equals_hex(digest,hmac_expected))return false;
    unsigned char ikm[22];for(unsigned int i=0;i<22;++i)ikm[i]=0x0B;
    static constexpr unsigned char salt[]={0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C};
    static constexpr unsigned char info[]={0xF0,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9};
    static constexpr char hkdf_expected[]="3cb25f25faacd57a90434f64d0362f2a2d2d0a90cf1a5a4c5db02d56ecc4c5bf34007208d5b887185865";
    unsigned char okm[42]{};
    if(!hkdf_sha256(salt,sizeof(salt),ikm,sizeof(ikm),info,sizeof(info),okm,sizeof(okm)))return false;
    unsigned int difference=0;
    static constexpr char digits[]="0123456789abcdef";
    for(unsigned int i=0;i<42;++i){difference|=static_cast<unsigned int>(digits[okm[i]>>4]!=hkdf_expected[i*2]);difference|=static_cast<unsigned int>(digits[okm[i]&15]!=hkdf_expected[i*2+1]);}
    secure_zero(ikm,sizeof(ikm));secure_zero(okm,sizeof(okm));secure_zero(digest,sizeof(digest));
    return difference==0;
}
}