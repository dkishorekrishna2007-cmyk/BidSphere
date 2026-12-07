#ifndef USER_MANAGER_H
#define USER_MANAGER_H

#include "../database/DatabaseManager.h"
#include "../models/User.h"
#include "../templates/Repository.h"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace bidsphere
{

/**
 * Thread-safe user management service backed by Repository<int, User>
 * and optional SQLite3 persistence + backward-compatible flat-file import/export.
 */
class UserManager
{
private:
    mutable std::mutex mutex_;
    Repository<int, User> usersRepo_;
    std::unordered_map<std::string, int> usernameIndex_;
    int nextUserId_;
    DatabaseManager* db_;

    std::shared_ptr<User> findUserSharedByIdUnlocked(int userId) const;

public:
    explicit UserManager(DatabaseManager* db = nullptr);

    void loadFromDatabase();

    // Preserved legacy-friendly API + strict exception-throwing variants
    bool registerUser(const std::string& username,
                      const std::string& password,
                      Role role);
    std::shared_ptr<User> registerUserStrict(const std::string& username,
                                             const std::string& password,
                                             Role role);

    User* login(const std::string& username, const std::string& password) const;
    std::shared_ptr<User> authenticate(const std::string& username,
                                       const std::string& password) const;

    User* findUserById(int userId) const;
    User* findUserByUsername(const std::string& username) const;
    std::shared_ptr<User> getUserSharedById(int userId) const;
    std::shared_ptr<User> getUserSharedByUsername(const std::string& username) const;

    bool usernameExists(const std::string& username) const;
    bool isBuyer(int userId) const;
    bool isSeller(int userId) const;

    std::unordered_map<int, std::string> getUsernamesByIdMap() const;
    std::vector<std::shared_ptr<User>> getAllUsers() const;

    void depositBuyerCredits(int buyerId, const Money& amount);
    void persistUserUpdate(const User& user);

    // Flat-file export/import preserved for backward compatibility
    void saveUsers(const std::string& filename) const;
    bool loadUsers(const std::string& filename);
    void loadUsersStrict(const std::string& filename);
};

} // namespace bidsphere

#endif
