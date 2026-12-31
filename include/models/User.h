#pragma once
#include "utils/PortalTypes.h"
#include <string>
#include <utility>

class User {
public:
    User() = default;
    User(int userId, std::string name, std::string email,
         std::string passwordHash, std::string phone)
        : userId_(userId),
          name_(std::move(name)),
          email_(std::move(email)),
          passwordHash_(std::move(passwordHash)),
          phone_(std::move(phone)) {}

    User(const User&) = default;
    User& operator=(const User&) = default;
    User(User&&) = default;
    User& operator=(User&&) = default;
    virtual ~User() = default;

    virtual UserRole getRole() const = 0;

    int getUserId() const { return userId_; }
    const std::string& getName() const { return name_; }
    const std::string& getEmail() const { return email_; }
    const std::string& getPasswordHash() const { return passwordHash_; }
    const std::string& getPhone() const { return phone_; }

    void setUserId(int userId) { userId_ = userId; }
    void setName(std::string name) { name_ = std::move(name); }
    void setEmail(std::string email) { email_ = std::move(email); }
    void setPasswordHash(std::string passwordHash) { passwordHash_ = std::move(passwordHash); }
    void setPhone(std::string phone) { phone_ = std::move(phone); }

protected:
    int userId_ = 0;
    std::string name_;
    std::string email_;
    std::string passwordHash_;
    std::string phone_;
};
