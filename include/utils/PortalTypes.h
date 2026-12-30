#pragma once
#include <string>

enum class UserRole {
    Patient,
    Doctor,
    Admin
};

struct SessionUser {
    int userId = 0;
    std::string name;
    std::string email;
    UserRole role = UserRole::Patient;
};

inline std::string toString(UserRole role) {
    switch (role) {
        case UserRole::Patient: return "Patient Portal";
        case UserRole::Doctor:  return "Doctor Portal";
        case UserRole::Admin:   return "Admin Portal";
    }
    return "Unknown Portal";
}