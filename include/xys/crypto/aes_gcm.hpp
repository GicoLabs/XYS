#pragma once

namespace xys::crypto {

bool aes128_gcm_encrypt(const unsigned char key[16], const unsigned char nonce[12],
                        const unsigned char* aad, unsigned int aad_length,
                        const unsigned char* plaintext, unsigned int plaintext_length,
                        unsigned char* ciphertext, unsigned char tag[16]);

bool aes128_gcm_decrypt(const unsigned char key[16], const unsigned char nonce[12],
                        const unsigned char* aad, unsigned int aad_length,
                        const unsigned char* ciphertext, unsigned int ciphertext_length,
                        const unsigned char tag[16], unsigned char* plaintext);

bool aes_gcm_self_test();

}