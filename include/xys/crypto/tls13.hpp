#pragma once
#include "xys/crypto/sha256.hpp"

namespace xys::crypto {

struct Tls13HandshakeKeys {
    unsigned char handshake_secret[32];
    unsigned char client_handshake_traffic_secret[32];
    unsigned char server_handshake_traffic_secret[32];
    unsigned char client_key[16];
    unsigned char client_iv[12];
    unsigned char server_key[16];
    unsigned char server_iv[12];
};

struct Tls13ClientState {
    unsigned char client_random[32];
    unsigned char ephemeral_private[32];
    unsigned char ephemeral_public[32];
    unsigned char shared_secret[32];
    Sha256 transcript;
    Tls13HandshakeKeys handshake_keys;
    bool client_hello_sent;
    bool server_hello_received;
};

bool tls13_hkdf_expand_label(const unsigned char secret[32], const char* label,
                             const unsigned char* context, unsigned int context_length,
                             unsigned char* output, unsigned int output_length);
bool tls13_derive_secret(const unsigned char secret[32], const char* label,
                         const unsigned char transcript_hash[32], unsigned char output[32]);
bool tls13_derive_handshake_keys(const unsigned char early_secret[32],
                                 const unsigned char shared_secret[32],
                                 const unsigned char transcript_hash[32],
                                 Tls13HandshakeKeys& keys);
bool tls13_finished_verify_data(const unsigned char traffic_secret[32],
                                const unsigned char transcript_hash[32],
                                unsigned char verify_data[32]);
bool tls13_update_traffic_secret(const unsigned char current_secret[32],
                                 unsigned char next_secret[32]);

bool tls13_client_build_hello(Tls13ClientState& state, const char* hostname,
                              const unsigned char client_random[32],
                              const unsigned char ephemeral_private[32],
                              unsigned char* record, unsigned int capacity,
                              unsigned int& record_length);
bool tls13_client_accept_server_hello(Tls13ClientState& state,
                                      const unsigned char* handshake,
                                      unsigned int handshake_length);

bool tls13_record_seal(const unsigned char key[16], const unsigned char iv[12],
                       unsigned long long sequence, unsigned char content_type,
                       const unsigned char* plaintext, unsigned int plaintext_length,
                       unsigned char* record, unsigned int record_capacity,
                       unsigned int& record_length);
bool tls13_record_open(const unsigned char key[16], const unsigned char iv[12],
                       unsigned long long sequence, const unsigned char* record,
                       unsigned int record_length, unsigned char* plaintext,
                       unsigned int plaintext_capacity, unsigned int& plaintext_length,
                       unsigned char& content_type);
bool tls13_self_test();

}