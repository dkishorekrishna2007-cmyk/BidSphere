#include "PasswordHasher.h"
#include "../exceptions/BidSphereException.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#endif

#include <iomanip>
#include <limits>
#include <sstream>
#include <vector>

namespace bidsphere
{

namespace
{

std::string toHex(const std::vector<unsigned char>& bytes)
{
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (unsigned char b : bytes)
    {
        oss << std::setw(2) << static_cast<unsigned int>(b);
    }
    return oss.str();
}

bool fromHex(const std::string& hex, std::vector<unsigned char>& out)
{
    if (hex.empty() || hex.size() % 2 != 0)
    {
        return false;
    }
    out.clear();
    out.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2)
    {
        auto hexVal = [](char c) -> int
        {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };
        int hi = hexVal(hex[i]);
        int lo = hexVal(hex[i + 1]);
        if (hi < 0 || lo < 0)
        {
            return false;
        }
        out.push_back(static_cast<unsigned char>((hi << 4) | lo));
    }
    return true;
}

std::vector<unsigned char> derivePbkdf2Sha256(const std::string& password,
                                            const std::vector<unsigned char>& salt,
                                            unsigned long iterations,
                                            std::size_t outLen)
{
    std::vector<unsigned char> derived(outLen, 0);
#ifdef _WIN32
    BCRYPT_ALG_HANDLE alg = nullptr;
    NTSTATUS status = BCryptOpenAlgorithmProvider(
        &alg,
        BCRYPT_SHA256_ALGORITHM,
        nullptr,
        BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (!BCRYPT_SUCCESS(status))
    {
        throw AuthException("Failed to initialize CNG SHA-256 algorithm provider.");
    }

    if (password.size() > std::numeric_limits<ULONG>::max() ||
        salt.size() > std::numeric_limits<ULONG>::max() ||
        derived.size() > std::numeric_limits<ULONG>::max())
    {
        BCryptCloseAlgorithmProvider(alg, 0);
        throw AuthException("Password hashing input exceeds Windows CNG limits.");
    }

    status = BCryptDeriveKeyPBKDF2(
        alg,
        password.empty() ? nullptr : reinterpret_cast<PUCHAR>(
            const_cast<char*>(password.data())),
        static_cast<ULONG>(password.size()),
        salt.empty() ? nullptr : const_cast<PUCHAR>(salt.data()),
        static_cast<ULONG>(salt.size()),
        static_cast<ULONGLONG>(iterations),
        derived.data(),
        static_cast<ULONG>(derived.size()),
        0);

    BCryptCloseAlgorithmProvider(alg, 0);
    if (!BCRYPT_SUCCESS(status))
    {
        throw AuthException("PBKDF2 password key derivation failed.");
    }
#else
    if (password.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        salt.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        derived.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        iterations > static_cast<unsigned long>(std::numeric_limits<int>::max()))
    {
        throw AuthException("Password hashing input exceeds OpenSSL limits.");
    }

    const int ok = PKCS5_PBKDF2_HMAC(
        password.data(), static_cast<int>(password.size()),
        salt.data(), static_cast<int>(salt.size()),
        static_cast<int>(iterations), EVP_sha256(),
        static_cast<int>(derived.size()), derived.data());
    if (ok != 1)
    {
        throw AuthException("OpenSSL PBKDF2-HMAC-SHA256 derivation failed.");
    }
#endif
    return derived;
}

bool constantTimeEquals(const std::vector<unsigned char>& a,
                        const std::vector<unsigned char>& b) noexcept
{
    if (a.size() != b.size())
    {
        return false;
    }
    unsigned char diff = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

} // namespace

std::string PasswordHasher::hashPassword(const std::string& plainPassword)
{
    if (plainPassword.empty())
    {
        throw ValidationException("Password cannot be empty.");
    }

    std::vector<unsigned char> salt(SALT_BYTES, 0);
#ifdef _WIN32
    NTSTATUS status = BCryptGenRandom(
        nullptr,
        salt.data(),
        static_cast<ULONG>(salt.size()),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (!BCRYPT_SUCCESS(status))
    {
        throw AuthException("Failed to generate cryptographic random salt.");
    }
#else
    if (RAND_bytes(salt.data(), static_cast<int>(salt.size())) != 1)
    {
        throw AuthException("OpenSSL failed to generate a cryptographic random salt.");
    }
#endif

    auto derived = derivePbkdf2Sha256(plainPassword, salt, DEFAULT_ITERATIONS, HASH_BYTES);

    std::ostringstream oss;
    oss << "pbkdf2_sha256$" << DEFAULT_ITERATIONS << '$'
        << toHex(salt) << '$' << toHex(derived);
    return oss.str();
}

bool PasswordHasher::verifyPassword(const std::string& plainPassword,
                                    const std::string& storedHash)
{
    if (plainPassword.empty() || !isHashedFormat(storedHash))
    {
        return false;
    }

    std::stringstream ss(storedHash);
    std::string scheme;
    std::string iterStr;
    std::string saltHex;
    std::string hashHex;
    if (!std::getline(ss, scheme, '$') ||
        !std::getline(ss, iterStr, '$') ||
        !std::getline(ss, saltHex, '$') ||
        !std::getline(ss, hashHex, '$'))
    {
        return false;
    }

    // Reject additional fields, empty fields and non-decimal iteration values.
    std::string extra;
    if ((ss >> extra) || scheme != "pbkdf2_sha256" || iterStr.empty())
    {
        return false;
    }
    for (unsigned char c : iterStr)
    {
        if (c < '0' || c > '9')
        {
            return false;
        }
    }

    unsigned long iterations = 0;
    try
    {
        std::size_t consumed = 0;
        iterations = std::stoul(iterStr, &consumed);
        if (consumed != iterStr.size() ||
            iterations < MIN_VERIFY_ITERATIONS ||
            iterations > MAX_VERIFY_ITERATIONS)
        {
            return false;
        }
    }
    catch (...)
    {
        return false;
    }

    std::vector<unsigned char> salt;
    std::vector<unsigned char> expectedHash;
    if (!fromHex(saltHex, salt) || !fromHex(hashHex, expectedHash) ||
        salt.size() != SALT_BYTES || expectedHash.size() != HASH_BYTES)
    {
        return false;
    }

    try
    {
        auto actualHash = derivePbkdf2Sha256(
            plainPassword, salt, iterations, HASH_BYTES);
        return constantTimeEquals(actualHash, expectedHash);
    }
    catch (...)
    {
        // Malformed/unsupported stored credentials must fail closed.
        return false;
    }
}

bool PasswordHasher::isHashedFormat(const std::string& candidate) noexcept
{
    return candidate.rfind("pbkdf2_sha256$", 0) == 0;
}

} // namespace bidsphere
