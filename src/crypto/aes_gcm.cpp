#include "xys/crypto/aes_gcm.hpp"

namespace xys::crypto {
namespace {
constexpr unsigned char sbox[256] = {
0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};
unsigned char xtime(unsigned char x){return static_cast<unsigned char>((x<<1)^((x&0x80u)?0x1Bu:0u));}
void add_round_key(unsigned char s[16],const unsigned char* k){for(unsigned int i=0;i<16;++i)s[i]^=k[i];}
void sub_bytes(unsigned char s[16]){for(unsigned int i=0;i<16;++i)s[i]=sbox[s[i]];}
void shift_rows(unsigned char s[16]){
 unsigned char t[16];
 for(unsigned int r=0;r<4;++r)for(unsigned int c=0;c<4;++c)t[r+4*c]=s[r+4*((c+r)&3u)];
 for(unsigned int i=0;i<16;++i)s[i]=t[i];
}
void mix_columns(unsigned char s[16]){
 for(unsigned int c=0;c<4;++c){
  unsigned char* p=s+4*c;const unsigned char a=p[0],b=p[1],d=p[2],e=p[3];
  const unsigned char all=static_cast<unsigned char>(a^b^d^e);
  p[0]^=static_cast<unsigned char>(all^xtime(static_cast<unsigned char>(a^b)));
  p[1]^=static_cast<unsigned char>(all^xtime(static_cast<unsigned char>(b^d)));
  p[2]^=static_cast<unsigned char>(all^xtime(static_cast<unsigned char>(d^e)));
  p[3]^=static_cast<unsigned char>(all^xtime(static_cast<unsigned char>(e^a)));
 }
}
void expand_key(const unsigned char key[16],unsigned char round[176]){
 for(unsigned int i=0;i<16;++i)round[i]=key[i];
 unsigned int generated=16;unsigned char rcon=1,temp[4]{};
 while(generated<176){
  for(unsigned int i=0;i<4;++i)temp[i]=round[generated-4+i];
  if((generated&15u)==0){
   const unsigned char first=temp[0];temp[0]=sbox[temp[1]];temp[1]=sbox[temp[2]];
   temp[2]=sbox[temp[3]];temp[3]=sbox[first];temp[0]^=rcon;rcon=xtime(rcon);
  }
  for(unsigned int i=0;i<4;++i){round[generated]=static_cast<unsigned char>(round[generated-16]^temp[i]);++generated;}
 }
}
void aes_encrypt_block(const unsigned char in[16],unsigned char out[16],const unsigned char round[176]){
 unsigned char s[16];for(unsigned int i=0;i<16;++i)s[i]=in[i];
 add_round_key(s,round);
 for(unsigned int r=1;r<10;++r){sub_bytes(s);shift_rows(s);mix_columns(s);add_round_key(s,round+r*16);}
 sub_bytes(s);shift_rows(s);add_round_key(s,round+160);
 for(unsigned int i=0;i<16;++i)out[i]=s[i];
}
void xor_block(unsigned char a[16],const unsigned char b[16]){for(unsigned int i=0;i<16;++i)a[i]^=b[i];}
void ghash_multiply(unsigned char x[16],const unsigned char h[16]){
 unsigned char z[16]{},v[16];for(unsigned int i=0;i<16;++i)v[i]=h[i];
 for(unsigned int bit=0;bit<128;++bit){
  if((x[bit>>3]>>(7u-(bit&7u)))&1u)xor_block(z,v);
  const bool lsb=(v[15]&1u)!=0;
  for(int i=15;i>=0;--i)v[i]=static_cast<unsigned char>((v[i]>>1)|((i? v[i-1]:0u)<<7));
  if(lsb)v[0]^=0xE1u;
 }
 for(unsigned int i=0;i<16;++i)x[i]=z[i];
}
void ghash_update(unsigned char y[16],const unsigned char h[16],const unsigned char* data,unsigned int length){
 while(length>=16){xor_block(y,data);ghash_multiply(y,h);data+=16;length-=16;}
 if(length){unsigned char last[16]{};for(unsigned int i=0;i<length;++i)last[i]=data[i];xor_block(y,last);ghash_multiply(y,h);}
}
void store_be64(unsigned char* p,unsigned long long n){for(unsigned int i=0;i<8;++i)p[i]=static_cast<unsigned char>(n>>(56u-i*8u));}
void increment_counter(unsigned char counter[16]){
 for(int i=15;i>=12;--i){counter[i]=static_cast<unsigned char>(counter[i]+1u);if(counter[i])break;}
}
bool constant_equal(const unsigned char* a,const unsigned char* b,unsigned int n){
 unsigned int diff=0;for(unsigned int i=0;i<n;++i)diff|=a[i]^b[i];return diff==0;
}
void make_tag(const unsigned char round[176],const unsigned char j0[16],const unsigned char* aad,unsigned int al,
 const unsigned char* cipher,unsigned int cl,unsigned char tag[16]){
 unsigned char zero[16]{},h[16]{},y[16]{},lengths[16]{},mask[16]{};
 aes_encrypt_block(zero,h,round);ghash_update(y,h,aad,al);ghash_update(y,h,cipher,cl);
 store_be64(lengths,static_cast<unsigned long long>(al)*8ull);
 store_be64(lengths+8,static_cast<unsigned long long>(cl)*8ull);
 xor_block(y,lengths);ghash_multiply(y,h);aes_encrypt_block(j0,mask,round);
 for(unsigned int i=0;i<16;++i)tag[i]=static_cast<unsigned char>(y[i]^mask[i]);
}
}
bool aes128_gcm_encrypt(const unsigned char key[16],const unsigned char nonce[12],
 const unsigned char* aad,unsigned int al,const unsigned char* plain,unsigned int pl,
 unsigned char* cipher,unsigned char tag[16]){
 if(!key||!nonce||(!aad&&al)||(!plain&&pl)||(!cipher&&pl)||!tag)return false;
 unsigned char round[176],j0[16]{},counter[16],stream[16];
 expand_key(key,round);for(unsigned int i=0;i<12;++i)j0[i]=nonce[i];j0[15]=1;
 for(unsigned int i=0;i<16;++i)counter[i]=j0[i];
 unsigned int offset=0;
 while(offset<pl){increment_counter(counter);aes_encrypt_block(counter,stream,round);
  const unsigned int take=(pl-offset<16)?pl-offset:16;
  for(unsigned int i=0;i<take;++i)cipher[offset+i]=static_cast<unsigned char>(plain[offset+i]^stream[i]);
  offset+=take;
 }
 make_tag(round,j0,aad,al,cipher,pl,tag);
 return true;
}
bool aes128_gcm_decrypt(const unsigned char key[16],const unsigned char nonce[12],
 const unsigned char* aad,unsigned int al,const unsigned char* cipher,unsigned int cl,
 const unsigned char tag[16],unsigned char* plain){
 if(!key||!nonce||(!aad&&al)||(!cipher&&cl)||(!plain&&cl)||!tag)return false;
 unsigned char round[176],j0[16]{},expected[16],counter[16],stream[16];
 expand_key(key,round);for(unsigned int i=0;i<12;++i)j0[i]=nonce[i];j0[15]=1;
 make_tag(round,j0,aad,al,cipher,cl,expected);
 if(!constant_equal(expected,tag,16)){if(plain)for(unsigned int i=0;i<cl;++i)plain[i]=0;return false;}
 for(unsigned int i=0;i<16;++i)counter[i]=j0[i];
 unsigned int offset=0;
 while(offset<cl){increment_counter(counter);aes_encrypt_block(counter,stream,round);
  const unsigned int take=(cl-offset<16)?cl-offset:16;
  for(unsigned int i=0;i<take;++i)plain[offset+i]=static_cast<unsigned char>(cipher[offset+i]^stream[i]);
  offset+=take;
 }
 return true;
}
bool aes_gcm_self_test(){
 static constexpr unsigned char key[16]{};
 static constexpr unsigned char nonce[12]{};
 static constexpr unsigned char plain[16]{};
 static constexpr unsigned char expected_cipher[16]={0x03,0x88,0xDA,0xCE,0x60,0xB6,0xA3,0x92,0xF3,0x28,0xC2,0xB9,0x71,0xB2,0xFE,0x78};
 static constexpr unsigned char expected_tag[16]={0xAB,0x6E,0x47,0xD4,0x2C,0xEC,0x13,0xBD,0xF5,0x3A,0x67,0xB2,0x12,0x57,0xBD,0xDF};
 unsigned char cipher[16]{},tag[16]{},decoded[16]{};
 if(!aes128_gcm_encrypt(key,nonce,nullptr,0,plain,16,cipher,tag))return false;
 if(!constant_equal(cipher,expected_cipher,16)||!constant_equal(tag,expected_tag,16))return false;
 if(!aes128_gcm_decrypt(key,nonce,nullptr,0,cipher,16,tag,decoded)||!constant_equal(decoded,plain,16))return false;
 tag[0]^=1u;
 if(aes128_gcm_decrypt(key,nonce,nullptr,0,cipher,16,tag,decoded))return false;
 for(unsigned int i=0;i<16;++i)if(decoded[i]!=0)return false;
 return true;
}
}