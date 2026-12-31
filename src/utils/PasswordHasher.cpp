#include "utils/PasswordHasher.h"

#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace PasswordHasher {
namespace {

constexpr std::size_t SHA256_BLOCK_SIZE = 64;
constexpr std::size_t SHA256_DIGEST_SIZE = 32;
constexpr std::uint32_t MAX_ALLOWED_ITERATIONS = 10000000;

constexpr std::array<std::uint32_t, 64> K = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

inline std::uint32_t rotr(std::uint32_t x, unsigned int n) {
    return (x >> n) | (x << (32u - n));
}

class Sha256 {
public:
    Sha256() { reset(); }

    void reset() {
        state_ = {
            0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
            0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
        };
        totalBytes_ = 0;
        bufferLen_ = 0;
    }

    void update(const std::uint8_t* data, std::size_t len) {
        if (len == 0) {
            return;
        }
        totalBytes_ += len;
        std::size_t offset = 0;

        if (bufferLen_ > 0) {
            std::size_t toCopy = std::min(SHA256_BLOCK_SIZE - bufferLen_, len);
            std::memcpy(buffer_.data() + bufferLen_, data, toCopy);
            bufferLen_ += toCopy;
            offset += toCopy;
            if (bufferLen_ == SHA256_BLOCK_SIZE) {
                compress(buffer_.data());
                bufferLen_ = 0;
            }
        }

        while (offset + SHA256_BLOCK_SIZE <= len) {
            compress(data + offset);
            offset += SHA256_BLOCK_SIZE;
        }

        if (offset < len) {
            std::size_t remaining = len - offset;
            std::memcpy(buffer_.data(), data + offset, remaining);
            bufferLen_ = remaining;
        }
    }

    std::array<std::uint8_t, SHA256_DIGEST_SIZE> finalize() const {
        Sha256 copy = *this;
        std::uint64_t totalBits = copy.totalBytes_ * 8u;

        std::uint8_t padByte = 0x80u;
        copy.update(&padByte, 1);

        std::uint8_t zero = 0x00u;
        while (copy.bufferLen_ != 56) {
            copy.update(&zero, 1);
        }

        std::uint8_t lenBytes[8];
        for (int i = 7; i >= 0; --i) {
            lenBytes[7 - i] = static_cast<std::uint8_t>((totalBits >> (i * 8)) & 0xffu);
        }
        copy.update(lenBytes, 8);

        std::array<std::uint8_t, SHA256_DIGEST_SIZE> digest{};
        for (std::size_t i = 0; i < 8; ++i) {
            digest[i * 4 + 0] = static_cast<std::uint8_t>((copy.state_[i] >> 24) & 0xffu);
            digest[i * 4 + 1] = static_cast<std::uint8_t>((copy.state_[i] >> 16) & 0xffu);
            digest[i * 4 + 2] = static_cast<std::uint8_t>((copy.state_[i] >> 8) & 0xffu);
            digest[i * 4 + 3] = static_cast<std::uint8_t>(copy.state_[i] & 0xffu);
        }
        return digest;
    }

private:
    void compress(const std::uint8_t block[SHA256_BLOCK_SIZE]) {
        std::uint32_t w[64];
        for (std::size_t i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(block[i * 4 + 0]) << 24) |
                   (static_cast<std::uint32_t>(block[i * 4 + 1]) << 16) |
                   (static_cast<std::uint32_t>(block[i * 4 + 2]) << 8) |
                   (static_cast<std::uint32_t>(block[i * 4 + 3]));
        }
        for (std::size_t i = 16; i < 64; ++i) {
            std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        std::uint32_t a = state_[0];
        std::uint32_t b = state_[1];
        std::uint32_t c = state_[2];
        std::uint32_t d = state_[3];
        std::uint32_t e = state_[4];
        std::uint32_t f = state_[5];
        std::uint32_t g = state_[6];
        std::uint32_t h = state_[7];

        for (std::size_t i = 0; i < 64; ++i) {
            std::uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            std::uint32_t ch = (e & f) ^ ((~e) & g);
            std::uint32_t temp1 = h + S1 + ch + K[i] + w[i];
            std::uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            std::uint32_t temp2 = S0 + maj;

            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
        state_[4] += e;
        state_[5] += f;
        state_[6] += g;
        state_[7] += h;
    }

    std::array<std::uint32_t, 8> state_{};
    std::array<std::uint8_t, SHA256_BLOCK_SIZE> buffer_{};
    std::uint64_t totalBytes_ = 0;
    std::size_t bufferLen_ = 0;
};

class HmacSha256 {
public:
    HmacSha256(const std::uint8_t* key, std::size_t keyLen) {
        std::array<std::uint8_t, SHA256_BLOCK_SIZE> keyBlock{};
        if (keyLen > SHA256_BLOCK_SIZE) {
            Sha256 hasher;
            hasher.update(key, keyLen);
            auto hashedKey = hasher.finalize();
            std::memcpy(keyBlock.data(), hashedKey.data(), SHA256_DIGEST_SIZE);
        } else if (keyLen > 0) {
            std::memcpy(keyBlock.data(), key, keyLen);
        }

        std::array<std::uint8_t, SHA256_BLOCK_SIZE> ipad{};
        std::array<std::uint8_t, SHA256_BLOCK_SIZE> opad{};
        for (std::size_t i = 0; i < SHA256_BLOCK_SIZE; ++i) {
            ipad[i] = static_cast<std::uint8_t>(keyBlock[i] ^ 0x36u);
            opad[i] = static_cast<std::uint8_t>(keyBlock[i] ^ 0x5cu);
        }

        innerBase_.update(ipad.data(), ipad.size());
        outerBase_.update(opad.data(), opad.size());
    }

    std::array<std::uint8_t, SHA256_DIGEST_SIZE> compute(
        const std::uint8_t* msg,
        std::size_t msgLen
    ) const {
        Sha256 inner = innerBase_;
        inner.update(msg, msgLen);
        auto innerDigest = inner.finalize();

        Sha256 outer = outerBase_;
        outer.update(innerDigest.data(), innerDigest.size());
        return outer.finalize();
    }

private:
    Sha256 innerBase_;
    Sha256 outerBase_;
};

std::vector<std::uint8_t> pbkdf2HmacSha256(
    const std::string& password,
    const std::vector<std::uint8_t>& salt,
    std::uint32_t iterations,
    std::size_t dkLen
) {
    HmacSha256 hmac(
        reinterpret_cast<const std::uint8_t*>(password.data()),
        password.size()
    );

    std::vector<std::uint8_t> dk;
    dk.reserve(dkLen);

    std::vector<std::uint8_t> saltBlock(salt.size() + 4);
    if (!salt.empty()) {
        std::memcpy(saltBlock.data(), salt.data(), salt.size());
    }

    std::uint32_t blockIndex = 1;
    while (dk.size() < dkLen) {
        saltBlock[salt.size() + 0] = static_cast<std::uint8_t>((blockIndex >> 24) & 0xffu);
        saltBlock[salt.size() + 1] = static_cast<std::uint8_t>((blockIndex >> 16) & 0xffu);
        saltBlock[salt.size() + 2] = static_cast<std::uint8_t>((blockIndex >> 8) & 0xffu);
        saltBlock[salt.size() + 3] = static_cast<std::uint8_t>(blockIndex & 0xffu);

        auto u = hmac.compute(saltBlock.data(), saltBlock.size());
        auto t = u;

        for (std::uint32_t iter = 1; iter < iterations; ++iter) {
            u = hmac.compute(u.data(), u.size());
            for (std::size_t j = 0; j < SHA256_DIGEST_SIZE; ++j) {
                t[j] ^= u[j];
            }
        }

        std::size_t toCopy = std::min(SHA256_DIGEST_SIZE, dkLen - dk.size());
        dk.insert(dk.end(), t.begin(), t.begin() + static_cast<std::ptrdiff_t>(toCopy));
        ++blockIndex;
    }

    return dk;
}

std::string toHex(const std::vector<std::uint8_t>& bytes) {
    static constexpr char HEX_DIGITS[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (std::uint8_t b : bytes) {
        out.push_back(HEX_DIGITS[(b >> 4) & 0x0fu]);
        out.push_back(HEX_DIGITS[b & 0x0fu]);
    }
    return out;
}

int hexCharToInt(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool fromHex(const std::string& hex, std::vector<std::uint8_t>& out) {
    if (hex.empty() || (hex.size() % 2 != 0)) {
        return false;
    }
    out.clear();
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        int hi = hexCharToInt(hex[i]);
        int lo = hexCharToInt(hex[i + 1]);
        if (hi < 0 || lo < 0) {
            out.clear();
            return false;
        }
        out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
    }
    return true;
}

bool constantTimeEquals(
    const std::vector<std::uint8_t>& a,
    const std::vector<std::uint8_t>& b
) {
    if (a.size() != b.size()) {
        return false;
    }
    std::uint8_t diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<std::uint8_t>(a[i] ^ b[i]);
    }
    return diff == 0;
}

std::vector<std::uint8_t> generateRandomSalt(std::size_t numBytes) {
    std::vector<std::uint8_t> salt(numBytes);
    std::random_device rd;
    std::size_t i = 0;
    while (i < numBytes) {
        std::uint32_t rnd = rd();
        for (int b = 0; b < 4 && i < numBytes; ++b, ++i) {
            salt[i] = static_cast<std::uint8_t>((rnd >> (b * 8)) & 0xffu);
        }
    }
    return salt;
}

bool parseUint32Strict(const std::string& s, std::uint32_t& out) {
    if (s.empty() || s.size() > 10) {
        return false;
    }
    std::uint64_t val = 0;
    for (char c : s) {
        if (c < '0' || c > '9') {
            return false;
        }
        val = val * 10u + static_cast<std::uint64_t>(c - '0');
        if (val > MAX_ALLOWED_ITERATIONS) {
            return false;
        }
    }
    if (val == 0) {
        return false;
    }
    out = static_cast<std::uint32_t>(val);
    return true;
}

} // namespace

std::string hashPassword(
    const std::string& plaintextPassword,
    std::uint32_t iterations
) {
    if (iterations == 0) {
        iterations = DEFAULT_ITERATIONS;
    }
    std::vector<std::uint8_t> salt = generateRandomSalt(SALT_BYTES);
    std::vector<std::uint8_t> dk = pbkdf2HmacSha256(
        plaintextPassword, salt, iterations, KEY_BYTES
    );

    return "pbkdf2_sha256$" + std::to_string(iterations) + "$" +
           toHex(salt) + "$" + toHex(dk);
}

bool verifyPassword(
    const std::string& plaintextPassword,
    const std::string& storedHash
) {
    const std::size_t p1 = storedHash.find('$');
    if (p1 == std::string::npos) return false;
    const std::size_t p2 = storedHash.find('$', p1 + 1);
    if (p2 == std::string::npos) return false;
    const std::size_t p3 = storedHash.find('$', p2 + 1);
    if (p3 == std::string::npos) return false;
    if (storedHash.find('$', p3 + 1) != std::string::npos) return false;

    const std::string algorithm = storedHash.substr(0, p1);
    if (algorithm != "pbkdf2_sha256") {
        return false;
    }

    const std::string iterStr = storedHash.substr(p1 + 1, p2 - p1 - 1);
    std::uint32_t iterations = 0;
    if (!parseUint32Strict(iterStr, iterations)) {
        return false;
    }

    const std::string saltHex = storedHash.substr(p2 + 1, p3 - p2 - 1);
    const std::string dkHex = storedHash.substr(p3 + 1);
    if (saltHex.size() != SALT_BYTES * 2 || dkHex.size() != KEY_BYTES * 2) {
        return false;
    }

    std::vector<std::uint8_t> salt;
    std::vector<std::uint8_t> expectedDk;
    if (!fromHex(saltHex, salt) || !fromHex(dkHex, expectedDk)) {
        return false;
    }

    std::vector<std::uint8_t> computedDk = pbkdf2HmacSha256(
        plaintextPassword, salt, iterations, expectedDk.size()
    );

    return constantTimeEquals(computedDk, expectedDk);
}

} // namespace PasswordHasher
