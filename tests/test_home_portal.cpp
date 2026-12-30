#include "services/IAuthService.h"
#include "ui/HomeController.h"
#include <iostream>
#include <optional>
#include <string>
#include <vector>

class MockAuthService : public IAuthService {
    struct Account {
        SessionUser user;
        std::string phone;
        std::string password; // Plain text ONLY in this local mock.
    };

    std::vector<Account> accounts_ = {
        {{1, "Sara Hassan",   "sara@example.com", UserRole::Patient}, "01012345678", "demo1234"},
        {{2, "Dr. Ahmed Ali", "ahmed@clinic.com", UserRole::Doctor},  "01022222222", "doc1234"},
        {{3, "Clinic Admin",  "admin@clinic.com", UserRole::Admin},   "01033333333", "admin1234"}
    };
    int nextId_ = 4;

public:
    std::optional<SessionUser> authenticate(
        const std::string& email,
        const std::string& password
    ) override {
        for (const auto& acc : accounts_) {
            if (acc.user.email == email && acc.password == password) {
                return acc.user;
            }
        }
        return std::nullopt;
    }

    bool registerPatient(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password,
        std::string& errorMessage
    ) override {
        for (const auto& acc : accounts_) {
            if (acc.user.email == email) {
                errorMessage = "Email already registered.";
                return false;
            }
        }
        accounts_.push_back({{nextId_++, name, email, UserRole::Patient}, phone, password});
        return true;
    }

    void logout(int /*userId*/) override {}
};

int main() {
    MockAuthService auth;

    PortalHandlers handlers;
    handlers.openPatientPortal = [](const SessionUser& u) {
        std::cout << "[Patient Portal Stub] Logged in as " << u.name << "\n";
    };
    handlers.openDoctorPortal = [](const SessionUser& u) {
        std::cout << "[Doctor Portal Stub] Logged in as " << u.name << "\n";
    };
    handlers.openAdminPortal = [](const SessionUser& u) {
        std::cout << "[Admin Portal Stub] Logged in as " << u.name << "\n";
    };

    HomeController home(auth, handlers);
    home.run();
    return 0;
}