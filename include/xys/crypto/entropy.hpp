#pragma once

namespace xys::crypto {

bool entropy_initialize(const unsigned char seed[32]);
bool entropy_generate(unsigned char* output, unsigned int length);
bool entropy_available();
bool entropy_self_test();

}