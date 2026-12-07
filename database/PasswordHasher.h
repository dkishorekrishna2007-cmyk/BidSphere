#ifndef PASSWORD_HASHER_H
#define PASSWORD_HASHER_H

#include <string>

namespace bidsphere
{

/**
 * Cryptographic password hashing utility backed by Windows CNG PBKDF2-HMAC-SHA256.
 * Never uses std::hash or plaintext storage.
 */
class PasswordHasher
{
public:
    static constexpr unsigned long DEFAULT_ITERATIONS = 100000;
    static constexpr unsigned long MIN_VERIFY_ITERATIONS = 10000;
    static constexpr unsigned long MAX_VERIFY_ITERATIONS = 2000000;
    static constexpr std::size_t SALT_BYTES = 16;
    static constexpr std::size_t HASH_BYTES = 32;

    static std::string hashPassword(const std::string& plainPassword);
    static bool verifyPassword(const std::string& plainPassword,
                               const std::string& storedHash);
    static bool isHashedFormat(const std::string& candidate) noexcept;
};

} // namespace bidsphere

#endif
