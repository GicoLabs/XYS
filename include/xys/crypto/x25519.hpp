#pragma once

namespace xys::crypto {

bool x25519(unsigned char shared_secret[32],
            const unsigned char private_scalar[32],
            const unsigned char peer_public_u[32]);

bool x25519_self_test();

}