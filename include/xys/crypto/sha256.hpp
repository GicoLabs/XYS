#pragma once

namespace xys::crypto {

struct Sha256 {
    unsigned int state[8];
    unsigned long long bit_count;
    unsigned char block[64];
    unsigned int block_length;
};

void sha256_init(Sha256& context);
void sha256_update(Sha256& context, const unsigned char* data, unsigned int length);
void sha256_final(Sha256& context, unsigned char digest[32]);
void sha256(const unsigned char* data, unsigned int length, unsigned char digest[32]);

void hmac_sha256(const unsigned char* key, unsigned int key_length,
                 const unsigned char* data, unsigned int data_length,
                 unsigned char digest[32]);

bool hkdf_sha256(const unsigned char* salt, unsigned int salt_length,
                 const unsigned char* input_key, unsigned int input_key_length,
                 const unsigned char* info, unsigned int info_length,
                 unsigned char* output, unsigned int output_length);

bool self_test();

}