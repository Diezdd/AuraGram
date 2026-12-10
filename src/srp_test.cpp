#include "auragram/auth/srp.hpp"
#include <iostream>
#include <openssl/bn.h>

using namespace auragram::auth;

int main() {
    static const char* kPrimeHex =
        "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74"
        "020BBEA63B139B22514A08798E3404DDEF9519B3CD3A431B302B0A6DF25F1437"
        "4FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7ED"
        "EE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF05"
        "98DA48361C55D39A69163FA8FD24CF5F83655D23DCA3AD961C62F356208552BB"
        "9ED529077096966D670C354E4ABC9804F1746C08CA18217C32905E462E36CE3B"
        "E39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF695581718"
        "3995497CEA956AE515D2261898FA051015728E5A8AACAA68FFFFFFFFFFFFFFFF";
    BIGNUM* bn_p = nullptr;
    BN_hex2bn(&bn_p, kPrimeHex);

    SrpInput input;
    input.algo.salt1 = {1, 2, 3};
    input.algo.salt2 = {4, 5, 6};
    input.algo.g = 2;
    input.algo.p.resize(256);
    BN_bn2binpad(bn_p, input.algo.p.data(), 256);
    BN_free(bn_p);
    input.srp_B.assign(256, 0x11);
    input.srp_id = 12345;
    
    try {
        auto result = SrpCalculator::calculate(input, "my_password");
        std::cout << "A size: " << result.A.size() << "\n";
        std::cout << "M1 size: " << result.M1.size() << "\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
