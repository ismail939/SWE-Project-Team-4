#pragma once
#include "models/User.h"
#include <string>
#include <utility>

class Patient : public User {
public:
    Patient() = default;
    Patient(int userId, std::string name, std::string email,
            std::string passwordHash, std::string phone,
            std::string dateOfBirth = "")
        : User(userId, std::move(name), std::move(email),
               std::move(passwordHash), std::move(phone)),
          dateOfBirth_(std::move(dateOfBirth)) {}

    UserRole getRole() const override { return UserRole::Patient; }

    const std::string& getDateOfBirth() const { return dateOfBirth_; }
    void setDateOfBirth(std::string dateOfBirth) { dateOfBirth_ = std::move(dateOfBirth); }

private:
    std::string dateOfBirth_; // optional; empty "" on FR-001 registration
};
