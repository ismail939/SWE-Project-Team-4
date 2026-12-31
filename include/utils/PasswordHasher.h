#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace PasswordHasher {

inline constexpr std::uint32_t DEFAULT_ITERATIONS = 10000;
inline constexpr std::size_t SALT_BYTES = 16;
inline constexpr std::size_t KEY_BYTES = 32;

// Hashes plaintextPassword using PBKDF2-HMAC-SHA256 with a random 16-byte salt.
// Output format: pbkdf2_sha256$<iterations>$<32-hex-salt>$<64-hex-dk>
std::string hashPassword(
    const std::string& plaintextPassword,
    std::uint32_t iterations = DEFAULT_ITERATIONS
);

// Verifies plaintextPassword against a stored PBKDF2-HMAC-SHA256 hash using
// constant-time comparison. Returns false on mismatch or malformed hash.
bool verifyPassword(
    const std::string& plaintextPassword,
    const std::string& storedHash
);

} // namespace PasswordHasher
