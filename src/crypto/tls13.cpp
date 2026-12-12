#include "xys/crypto/tls13.hpp"
#include "xys/crypto/sha256.hpp"
#include "xys/crypto/aes_gcm.hpp"
#include "xys/crypto/x25519.hpp"

namespace xys::crypto {
namespace {
unsigned char tls_inner_scratch[16385]{};
void secure_zero(unsigned char* p,unsigned int n){volatile unsigned char* v=p;while(n--)*v++=0;}
void put16(unsigned char* p,unsigned int v){p[0]=static_cast<unsigned char>(v>>8);p[1]=static_cast<unsigned char>(v);}
void put64(unsigned char* p,unsigned long long v){for(unsigned int i=0;i<8;++i)p[i]=static_cast<unsigned char>(v>>(56u-i*8u));}
bool expand(const unsigned char prk[32],const unsigned char* info,unsigned int info_length,
            unsigned char* output,unsigned int output_length){
    if(!prk||(!info&&info_length)||(!output&&output_length)||output_length>255u*32u)return false;
    unsigned char previous[32]{},block[32]{};
    unsigned int previous_length=0,produced=0;
    for(unsigned int counter=1;produced<output_length;++counter){
        unsigned char input[32+520+1]{};
        if(info_length>520u){secure_zero(previous,32);return false;}
        for(unsigned int i=0;i<previous_length;++i)input[i]=previous[i];
        for(unsigned int i=0;i<info_length;++i)input[previous_length+i]=info[i];
        input[previous_length+info_length]=static_cast<unsigned char>(counter);
        hmac_sha256(prk,32,input,previous_length+info_length+1,block);
        for(unsigned int i=0;i<32;++i)previous[i]=block[i];
        previous_length=32;
        const unsigned int take=(output_length-produced<32u)?output_length-produced:32u;
        for(unsigned int i=0;i<take;++i)output[produced+i]=block[i];
        produced+=take;secure_zero(input,sizeof(input));
    }
    secure_zero(previous,32);secure_zero(block,32);return true;
}
bool label_length(const char* label,unsigned int& length){
    if(!label)return false;length=0;while(label[length]&&length<249u)++length;
    return length>0&&length<249u&&label[length]==0;
}
void make_nonce(const unsigned char iv[12],unsigned long long sequence,unsigned char nonce[12]){
    for(unsigned int i=0;i<12;++i)nonce[i]=iv[i];
    unsigned char seq[8];put64(seq,sequence);
    for(unsigned int i=0;i<8;++i)nonce[4+i]^=seq[i];
}
bool valid_inner_type(unsigned char type){return type==20||type==21||type==22||type==23;}
bool equal_bytes(const unsigned char* a,const unsigned char* b,unsigned int n){
    unsigned int diff=0;for(unsigned int i=0;i<n;++i)diff|=a[i]^b[i];return diff==0;
}
}

bool tls13_hkdf_expand_label(const unsigned char secret[32],const char* label,
 const unsigned char* context,unsigned int context_length,unsigned char* output,unsigned int output_length){
    if(!secret||(!context&&context_length)||(!output&&output_length)||context_length>255u||output_length>65535u||output_length>255u*32u)return false;
    unsigned int label_len=0;if(!label_length(label,label_len))return false;
    if(label_len+6u>255u)return false;
    unsigned char info[520]{};unsigned int p=0;
    put16(info,output_length);p=2;
    info[p++]=static_cast<unsigned char>(label_len+6u);
    static constexpr unsigned char prefix[]={'t','l','s','1','3',' '};
    for(unsigned int i=0;i<6;++i)info[p++]=prefix[i];
    for(unsigned int i=0;i<label_len;++i)info[p++]=static_cast<unsigned char>(label[i]);
    info[p++]=static_cast<unsigned char>(context_length);
    for(unsigned int i=0;i<context_length;++i)info[p++]=context[i];
    const bool ok=expand(secret,info,p,output,output_length);secure_zero(info,sizeof(info));return ok;
}
bool tls13_derive_secret(const unsigned char secret[32],const char* label,
 const unsigned char transcript_hash[32],unsigned char output[32]){
    return tls13_hkdf_expand_label(secret,label,transcript_hash,32,output,32);
}
bool tls13_derive_handshake_keys(const unsigned char early_secret[32],const unsigned char shared_secret[32],
 const unsigned char transcript_hash[32],Tls13HandshakeKeys& keys){
    if(!early_secret||!shared_secret||!transcript_hash)return false;
    static constexpr unsigned char empty_hash[32]={
        0xE3,0xB0,0xC4,0x42,0x98,0xFC,0x1C,0x14,0x9A,0xFB,0xF4,0xC8,0x99,0x6F,0xB9,0x24,
        0x27,0xAE,0x41,0xE4,0x64,0x9B,0x93,0x4C,0xA4,0x95,0x99,0x1B,0x78,0x52,0xB8,0x55
    };
    unsigned char derived[32]{},client_key[16]{},client_iv[12]{},server_key[16]{},server_iv[12]{};
    if(!tls13_derive_secret(early_secret,"derived",empty_hash,derived))return false;
    hmac_sha256(derived,32,shared_secret,32,keys.handshake_secret);
    if(!tls13_derive_secret(keys.handshake_secret,"c hs traffic",transcript_hash,keys.client_handshake_traffic_secret)||
       !tls13_derive_secret(keys.handshake_secret,"s hs traffic",transcript_hash,keys.server_handshake_traffic_secret)||
       !tls13_hkdf_expand_label(keys.client_handshake_traffic_secret,"key",nullptr,0,client_key,16)||
       !tls13_hkdf_expand_label(keys.client_handshake_traffic_secret,"iv",nullptr,0,client_iv,12)||
       !tls13_hkdf_expand_label(keys.server_handshake_traffic_secret,"key",nullptr,0,server_key,16)||
       !tls13_hkdf_expand_label(keys.server_handshake_traffic_secret,"iv",nullptr,0,server_iv,12)){
        secure_zero(derived,32);return false;
    }
    for(unsigned int i=0;i<16;++i){keys.client_key[i]=client_key[i];keys.server_key[i]=server_key[i];}
    for(unsigned int i=0;i<12;++i){keys.client_iv[i]=client_iv[i];keys.server_iv[i]=server_iv[i];}
    secure_zero(derived,32);secure_zero(client_key,16);secure_zero(server_key,16);
    secure_zero(client_iv,12);secure_zero(server_iv,12);return true;
}
bool tls13_finished_verify_data(const unsigned char traffic_secret[32],const unsigned char transcript_hash[32],unsigned char verify_data[32]){
    if(!traffic_secret||!transcript_hash||!verify_data)return false;
    unsigned char finished_key[32]{};
    if(!tls13_hkdf_expand_label(traffic_secret,"finished",nullptr,0,finished_key,32))return false;
    hmac_sha256(finished_key,32,transcript_hash,32,verify_data);secure_zero(finished_key,32);return true;
}
bool tls13_update_traffic_secret(const unsigned char current_secret[32],unsigned char next_secret[32]){
    return tls13_hkdf_expand_label(current_secret,"traffic upd",nullptr,0,next_secret,32);
}
bool tls13_record_seal(const unsigned char key[16],const unsigned char iv[12],unsigned long long sequence,
 unsigned char type,const unsigned char* plaintext,unsigned int plaintext_length,
 unsigned char* record,unsigned int capacity,unsigned int& record_length){
    record_length=0;
    if(!key||!iv||!valid_inner_type(type)||(!plaintext&&plaintext_length)||!record||plaintext_length>16384u)return false;
    const unsigned int inner_length=plaintext_length+1u,encrypted_length=inner_length+16u,total=5u+encrypted_length;
    if(capacity<total)return false;
    record[0]=23;record[1]=3;record[2]=3;put16(record+3,encrypted_length);
    unsigned char nonce[12]{},tag[16]{};
    for(unsigned int i=0;i<plaintext_length;++i)tls_inner_scratch[i]=plaintext[i];
    tls_inner_scratch[plaintext_length]=type;make_nonce(iv,sequence,nonce);
    if(!aes128_gcm_encrypt(key,nonce,record,5,tls_inner_scratch,inner_length,record+5,tag)){
        secure_zero(tls_inner_scratch,sizeof(tls_inner_scratch));return false;
    }
    for(unsigned int i=0;i<16;++i)record[5+inner_length+i]=tag[i];
    record_length=total;secure_zero(tls_inner_scratch,sizeof(tls_inner_scratch));secure_zero(nonce,12);secure_zero(tag,16);return true;
}
bool tls13_record_open(const unsigned char key[16],const unsigned char iv[12],unsigned long long sequence,
 const unsigned char* record,unsigned int record_length,unsigned char* plaintext,unsigned int capacity,
 unsigned int& plaintext_length,unsigned char& content_type){
    plaintext_length=0;content_type=0;
    if(!key||!iv||!record||record_length<22u||record[0]!=23||record[1]!=3||record[2]!=3)return false;
    const unsigned int encrypted_length=(static_cast<unsigned int>(record[3])<<8)|record[4];
    if(encrypted_length+5u!=record_length||encrypted_length<17u||encrypted_length>16384u+17u)return false;
    const unsigned int inner_length=encrypted_length-16u;
    if(capacity<inner_length||(!plaintext&&inner_length))return false;
    unsigned char nonce[12]{};make_nonce(iv,sequence,nonce);
    const bool ok=aes128_gcm_decrypt(key,nonce,record,5,record+5,inner_length,record+5+inner_length,plaintext);
    secure_zero(nonce,12);
    if(!ok){plaintext_length=0;content_type=0;return false;}
    int end=static_cast<int>(inner_length)-1;
    while(end>=0&&plaintext[end]==0)--end;
    if(end<0||!valid_inner_type(plaintext[end])){secure_zero(plaintext,inner_length);return false;}
    content_type=plaintext[end];plaintext_length=static_cast<unsigned int>(end);
    for(unsigned int i=plaintext_length;i<inner_length;++i)plaintext[i]=0;
    return true;
}
static void write_u16(unsigned char*,unsigned int);
static void write_u24(unsigned char*,unsigned int);
bool tls13_self_test(){
    unsigned char key[16]{},iv[12]{},record[64]{},opened[32]{},type=0;
    static constexpr unsigned char message[]={'h','e','l','l','o'};
    unsigned int record_length=0,opened_length=0;
    if(!tls13_record_seal(key,iv,0,23,message,sizeof(message),record,sizeof(record),record_length))return false;
    if(!tls13_record_open(key,iv,0,record,record_length,opened,sizeof(opened),opened_length,type))return false;
    if(type!=23||opened_length!=sizeof(message)||!equal_bytes(opened,message,sizeof(message)))return false;
    record[record_length-1]^=1u;
    if(tls13_record_open(key,iv,0,record,record_length,opened,sizeof(opened),opened_length,type))return false;
    unsigned char secret[32]{},label_output[32]{};
    if(!tls13_hkdf_expand_label(secret,"derived",nullptr,0,label_output,32))return false;
    unsigned char early[32],shared[32],transcript[32],finished[32];
    for(unsigned int i=0;i<32;++i){early[i]=static_cast<unsigned char>(i);shared[i]=static_cast<unsigned char>(i+32);}
    static constexpr unsigned char transcript_expected[32]={0x69,0x1E,0x10,0x1C,0x9E,0x97,0x63,0x25,0x5A,0x33,0xE2,0xDA,0x57,0x3A,0x8A,0x2F,0x95,0xD5,0xAF,0x78,0x15,0x89,0xF6,0xC3,0x0D,0xA2,0x57,0x81,0x18,0x7C,0xF6,0x8D};
    static constexpr unsigned char hs_expected[32]={0x3C,0xBA,0xD2,0x0F,0x79,0x77,0x84,0x78,0x20,0xE9,0x3C,0xC5,0x2B,0xE3,0x41,0xBC,0x86,0x25,0x46,0xBD,0x02,0x74,0x9E,0x19,0xF4,0x8E,0x78,0x81,0x23,0x02,0xFE,0x7D};
    static constexpr unsigned char client_expected[32]={0xF3,0xDC,0xB2,0x4C,0x02,0xF0,0xBD,0x28,0x6F,0xD0,0x1A,0xCE,0x16,0x45,0xDE,0x43,0x6A,0x37,0x5E,0x29,0x07,0xC7,0x3B,0x44,0x26,0x36,0x1E,0x7B,0xE4,0x01,0x89,0x5F};
    static constexpr unsigned char server_expected[32]={0x99,0xF8,0x1B,0x83,0x27,0x0F,0x28,0x66,0x0D,0xD3,0x24,0x56,0x13,0x88,0x93,0xCA,0x8A,0xBF,0x93,0x82,0xD8,0x32,0x70,0x40,0x60,0x8A,0x1A,0xCE,0x53,0x00,0x3B,0xAA};
    static constexpr unsigned char client_key_expected[16]={0x7E,0x34,0xF2,0xCE,0x46,0x83,0x08,0xC4,0xAC,0xE8,0xCD,0x73,0x4F,0x16,0x2A,0x77};
    static constexpr unsigned char client_iv_expected[12]={0xF2,0x55,0x3A,0xF5,0x9A,0xFF,0x98,0xD5,0x37,0x2C,0xB9,0xF0};
    static constexpr unsigned char server_key_expected[16]={0x99,0xF5,0x1E,0x07,0xE0,0x74,0x0A,0xFC,0xB8,0x02,0x03,0x3E,0x02,0x56,0x18,0xF4};
    static constexpr unsigned char server_iv_expected[12]={0x67,0x4D,0xB9,0x73,0x48,0x2F,0x54,0x0C,0xE6,0xD4,0xE5,0xA4};
    static constexpr unsigned char finished_expected[32]={0x4E,0x0F,0xF4,0x3C,0x5E,0x84,0xB2,0x54,0xDC,0xEE,0xB5,0x86,0x69,0x74,0xD0,0xF9,0xFF,0x05,0xCC,0x7F,0xAA,0xE5,0x77,0x8E,0x43,0x37,0x07,0xA5,0xA0,0x35,0x39,0x96};
    sha256(reinterpret_cast<const unsigned char*>("server hello transcript"),23,transcript);
    if(!equal_bytes(transcript,transcript_expected,32))return false;
    Tls13HandshakeKeys keys{};
    if(!tls13_derive_handshake_keys(early,shared,transcript,keys))return false;
    if(!equal_bytes(keys.handshake_secret,hs_expected,32)||!equal_bytes(keys.client_handshake_traffic_secret,client_expected,32)||!equal_bytes(keys.server_handshake_traffic_secret,server_expected,32))return false;
    if(!equal_bytes(keys.client_key,client_key_expected,16)||!equal_bytes(keys.client_iv,client_iv_expected,12)||!equal_bytes(keys.server_key,server_key_expected,16)||!equal_bytes(keys.server_iv,server_iv_expected,12))return false;
    if(!tls13_finished_verify_data(keys.client_handshake_traffic_secret,transcript,finished)||!equal_bytes(finished,finished_expected,32))return false;    Tls13ClientState client_state{};unsigned char random[32],alice_private[32],client_record[1024]{};unsigned int client_record_length=0;
    for(unsigned int i=0;i<32;++i)random[i]=0x11;
    static constexpr unsigned char bob_public[32]={0xDE,0x9E,0xDB,0x7D,0x7B,0x7D,0xC1,0xB4,0xD3,0x5B,0x61,0xC2,0xEC,0xE4,0x35,0x37,0x3F,0x83,0x43,0xC8,0x5B,0x78,0x67,0x4D,0xAD,0xFC,0x7E,0x14,0x6F,0x88,0x2B,0x4F};
    static constexpr unsigned char expected_shared[32]={0x4A,0x5D,0x9D,0x5B,0xA4,0xCE,0x2D,0xE1,0x72,0x8E,0x3B,0xF4,0x80,0x35,0x0F,0x25,0xE0,0x7E,0x21,0xC9,0x47,0xD1,0x9E,0x33,0x76,0xF0,0x9B,0x3C,0x1E,0x16,0x17,0x42};
    static constexpr unsigned char alice_private_test[32]={0x77,0x07,0x6D,0x0A,0x73,0x18,0xA5,0x7D,0x3C,0x16,0xC1,0x72,0x51,0xB2,0x66,0x45,0xDF,0x4C,0x2F,0x87,0xEB,0xC0,0x99,0x2A,0xB1,0x77,0xFB,0xA5,0x1D,0xB9,0x2C,0x2A};
    for(unsigned int i=0;i<32;++i)alice_private[i]=alice_private_test[i];
    if(!tls13_client_build_hello(client_state,"example.com",random,alice_private,client_record,sizeof(client_record),client_record_length))return false;
    if(client_record[0]!=22||client_record[1]!=3||client_record[2]!=1||client_record_length<100)return false;
    bool sni_found=false;static constexpr char hostname[]="example.com";
    for(unsigned int i=0;i+sizeof(hostname)-1<=client_record_length;++i){unsigned int j=0;while(j<sizeof(hostname)-1&&client_record[i+j]==static_cast<unsigned char>(hostname[j]))++j;if(j==sizeof(hostname)-1){sni_found=true;break;}}
    if(!sni_found)return false;
    unsigned char server_hello[128]{};unsigned int q=0;
    server_hello[q++]=2;const unsigned int sh_len_offset=q;q+=3;const unsigned int sh_body=q;
    write_u16(server_hello+q,0x0303);q+=2;for(unsigned int i=0;i<32;++i)server_hello[q++]=0x22;
    server_hello[q++]=0;write_u16(server_hello+q,0x1301);q+=2;server_hello[q++]=0;
    const unsigned int sh_ext_len_offset=q;q+=2;const unsigned int sh_ext_start=q;
    write_u16(server_hello+q,0x002B);q+=2;write_u16(server_hello+q,2);q+=2;write_u16(server_hello+q,0x0304);q+=2;
    write_u16(server_hello+q,0x0033);q+=2;write_u16(server_hello+q,36);q+=2;write_u16(server_hello+q,0x001D);q+=2;write_u16(server_hello+q,32);q+=2;
    for(unsigned int i=0;i<32;++i)server_hello[q++]=bob_public[i];
    write_u16(server_hello+sh_ext_len_offset,q-sh_ext_start);write_u24(server_hello+sh_len_offset,q-sh_body);
    if(!tls13_client_accept_server_hello(client_state,server_hello,q))return false;
    if(!client_state.server_hello_received||!equal_bytes(client_state.shared_secret,expected_shared,32))return false;
    if(tls13_client_accept_server_hello(client_state,server_hello,q))return false;    return true;
}
}

namespace xys::crypto {
static void write_u16(unsigned char* p,unsigned int v){p[0]=static_cast<unsigned char>(v>>8);p[1]=static_cast<unsigned char>(v);}
static void write_u24(unsigned char* p,unsigned int v){p[0]=static_cast<unsigned char>(v>>16);p[1]=static_cast<unsigned char>(v>>8);p[2]=static_cast<unsigned char>(v);}
static unsigned int read_u16(const unsigned char* p){return (static_cast<unsigned int>(p[0])<<8)|p[1];}
static unsigned int read_u24(const unsigned char* p){return (static_cast<unsigned int>(p[0])<<16)|(static_cast<unsigned int>(p[1])<<8)|p[2];}
static bool valid_hostname(const char* host,unsigned int& length){
    if(!host)return false;length=0;unsigned int label=0;
    while(host[length]&&length<253u){
        const unsigned char c=static_cast<unsigned char>(host[length]);
        if(c=='.'){if(label==0||host[length-1]=='-')return false;label=0;}
        else if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'){
            if(label==0&&c=='-')return false;
            ++label;if(label>63u)return false;
        }else return false;
        ++length;
    }
    return length>0&&length<=253u&&host[length]==0&&label>0&&host[length-1]!='-';
}

bool tls13_client_build_hello(Tls13ClientState& state,const char* hostname,
 const unsigned char client_random[32],const unsigned char ephemeral_private[32],
 unsigned char* record,unsigned int capacity,unsigned int& record_length){
    record_length=0;unsigned int host_length=0;
    if(!client_random||!ephemeral_private||!record||!valid_hostname(hostname,host_length))return false;
    unsigned char handshake[512]{};unsigned int p=0;
    handshake[p++]=1;const unsigned int handshake_size_offset=p;p+=3;const unsigned int body_start=p;
    write_u16(handshake+p,0x0303);p+=2;
    for(unsigned int i=0;i<32;++i){state.client_random[i]=client_random[i];handshake[p++]=client_random[i];}
    handshake[p++]=0;
    write_u16(handshake+p,2);p+=2;write_u16(handshake+p,0x1301);p+=2;
    handshake[p++]=1;handshake[p++]=0;
    const unsigned int extensions_size_offset=p;p+=2;const unsigned int extensions_start=p;

    write_u16(handshake+p,0x0000);p+=2;const unsigned int sni_size_offset=p;p+=2;const unsigned int sni_start=p;
    write_u16(handshake+p,host_length+3u);p+=2;handshake[p++]=0;write_u16(handshake+p,host_length);p+=2;
    for(unsigned int i=0;i<host_length;++i)handshake[p++]=static_cast<unsigned char>(hostname[i]);
    write_u16(handshake+sni_size_offset,p-sni_start);

    write_u16(handshake+p,0x002B);p+=2;write_u16(handshake+p,3);p+=2;handshake[p++]=2;write_u16(handshake+p,0x0304);p+=2;
    write_u16(handshake+p,0x000A);p+=2;write_u16(handshake+p,4);p+=2;write_u16(handshake+p,2);p+=2;write_u16(handshake+p,0x001D);p+=2;
    write_u16(handshake+p,0x000D);p+=2;write_u16(handshake+p,6);p+=2;write_u16(handshake+p,4);p+=2;write_u16(handshake+p,0x0804);p+=2;write_u16(handshake+p,0x0403);p+=2;

    write_u16(handshake+p,0x0033);p+=2;write_u16(handshake+p,38);p+=2;write_u16(handshake+p,36);p+=2;
    write_u16(handshake+p,0x001D);p+=2;write_u16(handshake+p,32);p+=2;
    for(unsigned int i=0;i<32;++i)state.ephemeral_private[i]=ephemeral_private[i];
    unsigned char base[32]{};base[0]=9;
    if(!x25519(state.ephemeral_public,state.ephemeral_private,base)){secure_zero(handshake,sizeof(handshake));return false;}
    for(unsigned int i=0;i<32;++i)handshake[p++]=state.ephemeral_public[i];

    write_u16(handshake+extensions_size_offset,p-extensions_start);
    write_u24(handshake+handshake_size_offset,p-body_start);
    if(p+5u>capacity){secure_zero(handshake,sizeof(handshake));return false;}
    record[0]=22;record[1]=3;record[2]=1;write_u16(record+3,p);
    for(unsigned int i=0;i<p;++i)record[5+i]=handshake[i];
    record_length=p+5u;sha256_init(state.transcript);sha256_update(state.transcript,handshake,p);
    state.client_hello_sent=true;state.server_hello_received=false;
    secure_zero(handshake,sizeof(handshake));return true;
}

bool tls13_client_accept_server_hello(Tls13ClientState& state,const unsigned char* msg,unsigned int length){
    if(!state.client_hello_sent||state.server_hello_received||!msg||length<4u||msg[0]!=2||read_u24(msg+1)!=length-4u)return false;
    unsigned int p=4;
    if(length-p<34u||read_u16(msg+p)!=0x0303)return false;p+=2;
    static constexpr unsigned char hrr_random[32]={0xCF,0x21,0xAD,0x74,0xE5,0x9A,0x61,0x11,0xBE,0x1D,0x8C,0x02,0x1E,0x65,0xB8,0x91,0xC2,0xA2,0x11,0x16,0x7A,0xBB,0x8C,0x5E,0x07,0x9E,0x09,0xE2,0xC8,0xA8,0x33,0x9C};
    if(equal_bytes(msg+p,hrr_random,32))return false;p+=32;
    if(p>=length)return false;const unsigned int sid_length=msg[p++];
    if(sid_length!=0||p+3u>length)return false;
    if(read_u16(msg+p)!=0x1301||msg[p+2]!=0)return false;p+=3;
    if(p+2u>length)return false;const unsigned int extensions_length=read_u16(msg+p);p+=2;
    if(p+extensions_length!=length)return false;
    bool version_seen=false,key_seen=false;unsigned char peer_key[32]{};
    const unsigned int extensions_end=p+extensions_length;
    while(p<extensions_end){
        if(p+4u>extensions_end)return false;
        const unsigned int type=read_u16(msg+p),ext_length=read_u16(msg+p+2);p+=4;
        if(p+ext_length>extensions_end)return false;
        if(type==0x002B){
            if(version_seen||ext_length!=2u||read_u16(msg+p)!=0x0304)return false;
            version_seen=true;
        }else if(type==0x0033){
            if(key_seen||ext_length!=36u||read_u16(msg+p)!=0x001D||read_u16(msg+p+2)!=32u)return false;
            for(unsigned int i=0;i<32;++i)peer_key[i]=msg[p+4+i];
            key_seen=true;
        }
        p+=ext_length;
    }
    if(!version_seen||!key_seen)return false;
    if(!x25519(state.shared_secret,state.ephemeral_private,peer_key))return false;
    unsigned char zero[32]{},early_secret[32]{},transcript_hash[32]{};
    hmac_sha256(zero,32,zero,32,early_secret);
    sha256_update(state.transcript,msg,length);
    Sha256 transcript_copy=state.transcript;sha256_final(transcript_copy,transcript_hash);
    if(!tls13_derive_handshake_keys(early_secret,state.shared_secret,transcript_hash,state.handshake_keys)){
        secure_zero(early_secret,32);secure_zero(transcript_hash,32);return false;
    }
    state.server_hello_received=true;
    secure_zero(early_secret,32);secure_zero(transcript_hash,32);secure_zero(peer_key,32);return true;
}
}