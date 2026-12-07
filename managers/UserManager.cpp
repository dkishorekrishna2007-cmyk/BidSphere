#include "UserManager.h"
#include "../exceptions/BidSphereException.h"

#include <fstream>
#include <sstream>

namespace bidsphere
{

namespace
{

std::string trimTrailingCr(std::string value)
{
    while (!value.empty() && value.back() == '\r')
    {
        value.pop_back();
    }
    return value;
}

} // namespace

UserManager::UserManager(DatabaseManager* db)
    : nextUserId_(1001),
      db_(db)
{
    if (this->db_ != nullptr)
    {
        this->loadFromDatabase();
    }
}

void UserManager::loadFromDatabase()
{
    if (this->db_ == nullptr)
    {
        return;
    }

    std::lock_guard<std::mutex> lock(this->mutex_);
    auto loaded = this->db_->loadAllUsers();
    this->usersRepo_.clear();
    this->usernameIndex_.clear();

    int maxId = 1000;
    for (const auto& user : loaded)
    {
        this->usersRepo_.add(user->getUserId(), user);
        this->usernameIndex_[user->getUsername()] = user->getUserId();
        if (user->getUserId() > maxId)
        {
            maxId = user->getUserId();
        }
    }
    this->nextUserId_ = maxId + 1;
}

std::shared_ptr<User> UserManager::findUserSharedByIdUnlocked(int userId) const
{
    return this->usersRepo_.findByKey(userId);
}

std::shared_ptr<User> UserManager::registerUserStrict(const std::string& username,
                                                        const std::string& password,
                                                        Role role)
{
    if (username.empty() || password.empty())
    {
        throw ValidationException("Username and password cannot be empty.");
    }
    if (username.find('|') != std::string::npos || username.find(' ') != std::string::npos)
    {
        throw ValidationException("Username cannot contain spaces or '|'.");
    }

    std::lock_guard<std::mutex> lock(this->mutex_);
    if (this->usernameIndex_.find(username) != this->usernameIndex_.end())
    {
        throw AuthException("Username '" + username + "' already exists.");
    }

    int assignedId = this->nextUserId_;
    std::shared_ptr<User> created;
    if (role == Role::BUYER)
    {
        created = std::make_shared<Buyer>(assignedId, username, password);
    }
    else if (role == Role::SELLER)
    {
        created = std::make_shared<Seller>(assignedId, username, password);
    }
    else
    {
        throw ValidationException("Unsupported user role.");
    }

    try
    {
        if (this->db_ != nullptr)
        {
            this->db_->insertUser(*created);
        }
    }
    catch (const PersistenceException&)
    {
        throw; // Propagate persistence failure without mutating in-memory index
    }

    this->usersRepo_.add(assignedId, created);
    this->usernameIndex_[username] = assignedId;
    ++this->nextUserId_;
    return created;
}

bool UserManager::registerUser(const std::string& username,
                               const std::string& password,
                               Role role)
{
    try
    {
        this->registerUserStrict(username, password, role);
        return true;
    }
    catch (const BidSphereException&)
    {
        return false;
    }
}

std::shared_ptr<User> UserManager::authenticate(const std::string& username,
                                                const std::string& password) const
{
    if (username.empty() || password.empty())
    {
        throw AuthException("Username and password are required.");
    }

    std::lock_guard<std::mutex> lock(this->mutex_);
    auto idxIt = this->usernameIndex_.find(username);
    if (idxIt == this->usernameIndex_.end())
    {
        throw AuthException("Invalid username or password.");
    }

    auto user = this->findUserSharedByIdUnlocked(idxIt->second);
    if (!user || !user->checkPassword(password))
    {
        throw AuthException("Invalid username or password.");
    }
    return user;
}

User* UserManager::login(const std::string& username, const std::string& password) const
{
    try
    {
        return this->authenticate(username, password).get();
    }
    catch (const BidSphereException&)
    {
        return nullptr;
    }
}

User* UserManager::findUserById(int userId) const
{
    return this->getUserSharedById(userId).get();
}

User* UserManager::findUserByUsername(const std::string& username) const
{
    return this->getUserSharedByUsername(username).get();
}

std::shared_ptr<User> UserManager::getUserSharedById(int userId) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->findUserSharedByIdUnlocked(userId);
}

std::shared_ptr<User> UserManager::getUserSharedByUsername(const std::string& username) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    auto it = this->usernameIndex_.find(username);
    if (it == this->usernameIndex_.end())
    {
        return nullptr;
    }
    return this->findUserSharedByIdUnlocked(it->second);
}

bool UserManager::usernameExists(const std::string& username) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->usernameIndex_.find(username) != this->usernameIndex_.end();
}

bool UserManager::isBuyer(int userId) const
{
    auto user = this->getUserSharedById(userId);
    return user != nullptr && user->getRole() == Role::BUYER;
}

bool UserManager::isSeller(int userId) const
{
    auto user = this->getUserSharedById(userId);
    return user != nullptr && user->getRole() == Role::SELLER;
}

std::unordered_map<int, std::string> UserManager::getUsernamesByIdMap() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    std::unordered_map<int, std::string> mapping;
    for (const auto& user : this->usersRepo_.getAll())
    {
        mapping[user->getUserId()] = user->getUsername();
    }
    return mapping;
}

std::vector<std::shared_ptr<User>> UserManager::getAllUsers() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    return this->usersRepo_.getAll();
}

void UserManager::depositBuyerCredits(int buyerId, const Money& amount)
{
    std::shared_ptr<User> user;
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        user = this->findUserSharedByIdUnlocked(buyerId);
    }

    auto buyer = std::dynamic_pointer_cast<Buyer>(user);
    if (!buyer)
    {
        throw AuthException("Only valid buyers can deposit simulated credits.");
    }

    // Hold the per-user state lock across the in-memory update and SQLite write.
    // This serializes deposits against bids, refunds and background settlement.
    std::lock_guard<std::recursive_mutex> stateLock(buyer->stateMutex_);
    const Money previousBalance = buyer->simulatedBalance_;
    buyer->depositSimulatedCredits(amount);
    try
    {
        if (this->db_ != nullptr)
        {
            this->db_->updateUserState(*buyer);
        }
    }
    catch (...)
    {
        buyer->simulatedBalance_ = previousBalance;
        throw;
    }
}

void UserManager::persistUserUpdate(const User& user)
{
    if (this->db_ != nullptr)
    {
        std::lock_guard<std::recursive_mutex> stateLock(user.stateMutex_);
        this->db_->updateUserState(user);
    }
}

void UserManager::saveUsers(const std::string& filename) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    std::ofstream file(filename);
    if (!file.is_open())
    {
        throw PersistenceException("Failed to open user export file: " + filename);
    }

    auto allUsers = this->usersRepo_.getAll();
    for (const auto& user : allUsers)
    {
        file << user->serialize() << '\n';
    }
    if (!file.good())
    {
        throw PersistenceException("Write error while saving users to: " + filename);
    }
}

void UserManager::loadUsersStrict(const std::string& filename)
{
    std::ifstream file(filename);
    if (!file.is_open())
    {
        throw PersistenceException("Failed to open user import file: " + filename);
    }

    Repository<int, User> stagedRepo;
    std::unordered_map<std::string, int> stagedIndex;
    int highestId = 1000;

    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(file, line))
    {
        ++lineNumber;
        line = trimTrailingCr(std::move(line));
        if (line.empty())
        {
            continue;
        }

        std::stringstream ss(line);
        std::vector<std::string> fields;
        std::string token;
        while (std::getline(ss, token, '|'))
        {
            fields.push_back(token);
        }

        if (fields.size() < 4)
        {
            throw PersistenceException("Malformed user record at line " +
                                       std::to_string(lineNumber));
        }

        int id = 0;
        try
        {
            std::size_t consumed = 0;
            id = std::stoi(fields[0], &consumed);
            if (consumed != fields[0].size() || id <= 0)
            {
                throw ValidationException("Invalid user ID");
            }
        }
        catch (const std::exception&)
        {
            throw PersistenceException("Invalid numeric user ID at line " +
                                       std::to_string(lineNumber));
        }

        const std::string& username = fields[1];
        const std::string& passwordOrHash = fields[2];
        const std::string& roleString = fields[3];

        if (username.empty() || passwordOrHash.empty())
        {
            throw PersistenceException("Empty username or password at line " +
                                       std::to_string(lineNumber));
        }
        if (stagedRepo.contains(id) || stagedIndex.find(username) != stagedIndex.end())
        {
            throw PersistenceException("Duplicate user ID or username at line " +
                                       std::to_string(lineNumber));
        }

        std::shared_ptr<User> parsedUser;
        if (roleString == "BUYER")
        {
            Money balance(100000);
            int bidsCount = 0;
            if (fields.size() >= 6)
            {
                try
                {
                    balance = Money(std::stoll(fields[4]));
                    bidsCount = std::stoi(fields[5]);
                }
                catch (const std::exception&)
                {
                    throw PersistenceException("Invalid buyer numeric fields at line " +
                                               std::to_string(lineNumber));
                }
            }
            parsedUser = std::make_shared<Buyer>(
                id, username, passwordOrHash, balance, bidsCount);
        }
        else if (roleString == "SELLER")
        {
            int listingsCount = 0;
            Money sales(0);
            if (fields.size() >= 6)
            {
                try
                {
                    listingsCount = std::stoi(fields[4]);
                    sales = Money(std::stoll(fields[5]));
                }
                catch (const std::exception&)
                {
                    throw PersistenceException("Invalid seller numeric fields at line " +
                                               std::to_string(lineNumber));
                }
            }
            parsedUser = std::make_shared<Seller>(
                id, username, passwordOrHash, listingsCount, sales);
        }
        else
        {
            throw PersistenceException("Unknown role '" + roleString + "' at line " +
                                       std::to_string(lineNumber));
        }

        stagedRepo.add(id, parsedUser);
        stagedIndex[username] = id;
        if (id > highestId)
        {
            highestId = id;
        }
    }

    // Commit staged state atomically (strong exception guarantee)
    if (this->db_ != nullptr)
    {
        std::vector<std::shared_ptr<User>> usersToInsert;
        {
            std::lock_guard<std::mutex> lock(this->mutex_);
            for (const auto& user : stagedRepo.getAll())
            {
                const bool idExists = this->usersRepo_.contains(user->getUserId());
                const bool usernameExists =
                    this->usernameIndex_.find(user->getUsername()) != this->usernameIndex_.end();
                if (!idExists && !usernameExists)
                {
                    usersToInsert.push_back(user);
                }
            }

            // A single SQLite transaction prevents a malformed/conflicting row from
            // leaving only part of the import in the active database.
            this->db_->insertUsersAtomically(usersToInsert);
        }
        this->loadFromDatabase();
    }
    else
    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        this->usersRepo_ = std::move(stagedRepo);
        this->usernameIndex_ = std::move(stagedIndex);
        this->nextUserId_ = highestId + 1;
    }
}

bool UserManager::loadUsers(const std::string& filename)
{
    try
    {
        this->loadUsersStrict(filename);
        return true;
    }
    catch (const BidSphereException&)
    {
        return false;
    }
}

} // namespace bidsphere
