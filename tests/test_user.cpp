#include "../managers/UserManager.h"
#include "TestSupport.h"

#include <cstdio>
#include <fstream>
#include <iostream>

using namespace bidsphere;

int main()
{
    std::cout << "====================================\n";
    std::cout << "   BIDSPHERE USER MANAGEMENT TEST\n";
    std::cout << "====================================\n\n";

    UserManager manager;

    // Register Buyer 1
    REQUIRE(manager.registerUser("dhanush", "1234", Role::BUYER));

    // Register Seller 1
    REQUIRE(manager.registerUser("seller1", "abcd", Role::SELLER));

    // Register Buyer 2
    REQUIRE(manager.registerUser("rahul", "5678", Role::BUYER));

    // Duplicate username must fail
    REQUIRE(!manager.registerUser("dhanush", "9999", Role::BUYER));

    // Valid login
    User* user = manager.login("dhanush", "1234");
    REQUIRE(user != nullptr);
    REQUIRE(user->getUsername() == "dhanush");
    REQUIRE(user->getUserId() == 1001);
    REQUIRE(user->getPasswordHash().rfind("pbkdf2_sha256$", 0) == 0);

    // Wrong password rejected
    REQUIRE(manager.login("dhanush", "wrong") == nullptr);

    // Find by ID & Username
    User* found = manager.findUserById(1001);
    REQUIRE(found != nullptr && found->getUsername() == "dhanush");

    User* foundName = manager.findUserByUsername("seller1");
    REQUIRE(foundName != nullptr && foundName->getUserId() == 1002);

    // Role checks
    REQUIRE(manager.isBuyer(1001));
    REQUIRE(!manager.isSeller(1001));
    REQUIRE(manager.isSeller(1002));
    REQUIRE(!manager.isBuyer(1002));

    // Flat-file save & reload (no plaintext password saved)
    const std::string testFile = "test_users_compat.txt";
    manager.saveUsers(testFile);

    {
        std::ifstream inspect(testFile);
        std::string content((std::istreambuf_iterator<char>(inspect)),
                            std::istreambuf_iterator<char>());
        REQUIRE(content.find("|1234|") == std::string::npos);
        REQUIRE(content.find("pbkdf2_sha256$") != std::string::npos);
    }

    UserManager newManager;
    REQUIRE(newManager.loadUsers(testFile));

    User* loadedUser = newManager.login("dhanush", "1234");
    REQUIRE(loadedUser != nullptr);
    REQUIRE(loadedUser->getUserId() == 1001);

    // Next user ID resumes at 1004
    REQUIRE(newManager.registerUser("newuser", "9999", Role::BUYER));
    User* newUser = newManager.findUserByUsername("newuser");
    REQUIRE(newUser != nullptr && newUser->getUserId() == 1004);

    // Legacy 4-field import compatibility (transparently hashes legacy entries)
    const std::string legacyFile = "test_legacy_users.txt";
    {
        std::ofstream legacyOut(legacyFile);
        legacyOut << "1010|legacybuyer|oldpass|BUYER\r\n"
                  << "1011|legacyseller|sellpass|SELLER\n";
    }
    UserManager legacyMgr;
    REQUIRE(legacyMgr.loadUsers(legacyFile));
    REQUIRE(legacyMgr.login("legacybuyer", "oldpass") != nullptr);
    REQUIRE(legacyMgr.isSeller(1011));

    std::remove(testFile.c_str());
    std::remove(legacyFile.c_str());

    std::cout << "All UserManager compatibility tests PASSED.\n";
    return 0;
}
