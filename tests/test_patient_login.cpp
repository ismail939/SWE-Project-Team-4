#include "repositories/CsvPatientRepository.h"
#include "services/AuthService.h"
#include "services/IAuthService.h"
#include "ui/HomeController.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>

namespace {

int g_testsPassed = 0;

void check(bool condition, const std::string& description) {
    if (!condition) {
        std::cerr << "[FAIL] " << description << "\n";
        assert(condition);
    }
}

bool contains(const std::string& haystack, const std::string& needle) {
    return haystack.find(needle) != std::string::npos;
}

class TempCsvFile {
public:
    explicit TempCsvFile(const std::string& tag) {
        static std::atomic<int> counter{0};
        auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        std::string filename = "clinic_login_test_" + tag + "_" +
                               std::to_string(now) + "_" +
                               std::to_string(++counter) + ".csv";
        path_ = std::filesystem::temp_directory_path() / filename;
        cleanup();
    }

    ~TempCsvFile() { cleanup(); }

    std::string str() const { return path_.string(); }

private:
    void cleanup() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
        std::filesystem::remove(path_.string() + ".tmp", ec);
    }

    std::filesystem::path path_;
};

class StreamRedirectGuard {
public:
    StreamRedirectGuard(std::istream& newIn, std::ostream& newOut)
        : oldIn_(std::cin.rdbuf(newIn.rdbuf())),
          oldOut_(std::cout.rdbuf(newOut.rdbuf())) {
        std::cin.clear();
    }

    ~StreamRedirectGuard() {
        std::cin.rdbuf(oldIn_);
        std::cout.rdbuf(oldOut_);
        std::cin.clear();
    }

private:
    std::streambuf* oldIn_;
    std::streambuf* oldOut_;
};

class CountingAuthService : public IAuthService {
public:
    explicit CountingAuthService(IAuthService& inner) : inner_(inner) {}

    int authenticateCalls = 0;

    std::optional<SessionUser> authenticate(
        const std::string& emailOrPhone,
        const std::string& password
    ) override {
        ++authenticateCalls;
        return inner_.authenticate(emailOrPhone, password);
    }

    bool registerPatient(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password,
        std::string& errorMessage
    ) override {
        return inner_.registerPatient(name, phone, email, password, errorMessage);
    }

    RegistrationResult registerPatientDetailed(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password
    ) override {
        return inner_.registerPatientDetailed(name, phone, email, password);
    }

    PasswordPolicy getPasswordPolicy() const override {
        return inner_.getPasswordPolicy();
    }

    void logout(int userId) override {
        inner_.logout(userId);
    }

private:
    IAuthService& inner_;
};

// AC1 + FR-005 + FR-006: Valid email or Egyptian phone + password opens patient dashboard with name
void testValidLoginByEmailAndPhoneOpensDashboardWithName() {
    TempCsvFile csv("valid_login");
    CsvPatientRepository repo(csv.str());
    AuthService auth(repo);

    auto reg = auth.registerPatientDetailed(
        "Mona Khaled", "01012345678", "mona@example.com", "StrongPass1!"
    );
    check(reg.success, "Seed patient registration should succeed");

    // 1. Login by email (mixed case)
    {
        bool dashboardOpened = false;
        std::string dashboardName;
        PortalHandlers handlers;
        handlers.openPatientPortal = [&](const SessionUser& user) {
            dashboardOpened = true;
            dashboardName = user.name;
            std::cout << "Patient Dashboard - Welcome, " << user.name << "\n";
        };

        std::istringstream in(
            "1\n"                  // Patient Portal
            "2\n"                  // Login
            "MONA@EXAMPLE.COM\n"   // Email
            "StrongPass1!\n"       // Password
            "0\n"                  // Exit
        );
        std::ostringstream out;
        {
            StreamRedirectGuard guard(in, out);
            HomeController home(auth, handlers);
            home.run();
        }

        const std::string output = out.str();
        check(dashboardOpened, "Dashboard must open on valid email login");
        check(dashboardName == "Mona Khaled", "Dashboard receives authenticated patient name");
        check(contains(output, "Email or phone (or '0' to cancel):"),
              "Login prompt must accept email or phone");
        check(contains(output, "Patient Dashboard - Welcome, Mona Khaled"),
              "Patient dashboard must display patient's name");
        check(!contains(output, "StrongPass1!"), "Password must never be echoed");
    }

    // 2. Login by Egyptian phone (local, +20, and 0020)
    for (const char* phoneRaw : {"01012345678", "+20 10-1234-5678", "00201012345678"}) {
        const std::string phoneInput(phoneRaw);
        bool dashboardOpened = false;
        std::string dashboardName;
        PortalHandlers handlers;
        handlers.openPatientPortal = [&](const SessionUser& user) {
            dashboardOpened = true;
            dashboardName = user.name;
        };

        std::istringstream in("1\n2\n" + phoneInput + "\nStrongPass1!\n0\n");
        std::ostringstream out;
        {
            StreamRedirectGuard guard(in, out);
            HomeController home(auth, handlers);
            home.run();
        }

        check(dashboardOpened, "Dashboard must open on valid Egyptian phone login: " + phoneInput);
        check(dashboardName == "Mona Khaled", "Authenticated patient name matches on phone login");
    }

    ++g_testsPassed;
}

// AC2 + FR-007: Invalid credentials show generic error without revealing which failed, stay on login page
void testInvalidCredentialsGenericErrorAndStayOnLoginPage() {
    TempCsvFile csv("invalid_creds");
    CsvPatientRepository repo(csv.str());
    AuthService auth(repo);

    check(auth.registerPatientDetailed(
        "Mona Khaled", "01012345678", "mona@example.com", "StrongPass1!"
    ).success, "Seed registration succeeds");

    bool dashboardOpened = false;
    PortalHandlers handlers;
    handlers.openPatientPortal = [&](const SessionUser&) {
        dashboardOpened = true;
    };

    // Attempt 1: unknown email; Attempt 2: existing email + wrong password;
    // Attempt 3: valid email + valid password (proves user stayed on login page and can recover!)
    std::istringstream in(
        "1\n"                    // Patient Portal
        "2\n"                    // Login
        "nobody@example.com\n"   // Unknown email
        "StrongPass1!\n"
        "mona@example.com\n"     // Valid email, wrong password
        "WrongPass9!\n"
        "mona@example.com\n"     // Valid credentials on 3rd attempt
        "StrongPass1!\n"
        "0\n"                    // Exit
    );
    std::ostringstream out;
    {
        StreamRedirectGuard guard(in, out);
        HomeController home(auth, handlers);
        home.run();
    }

    const std::string output = out.str();
    check(dashboardOpened, "Staying on login page after invalid attempts allows successful retry");
    check(contains(output, "Invalid credentials. Please check your email/phone and password. Attempts left: 2"),
          "Generic error shown on unknown email");
    check(contains(output, "Invalid credentials. Please check your email/phone and password. Attempts left: 1"),
          "Identical generic error shown on wrong password");
    check(!contains(output, "not found"), "Error must not reveal that account does not exist");
    check(!contains(output, "wrong password"), "Error must not reveal that password was specifically wrong");
    check(!contains(output, "WrongPass9!"), "Wrong password must never be echoed");

    ++g_testsPassed;
}

// AC3 + FR-008: Empty email/phone or password prevents submission, highlights empty field(s), does NOT burn attempts
void testEmptyFieldsPreventSubmissionHighlightFieldAndPreserveAttempts() {
    TempCsvFile csv("empty_fields");
    CsvPatientRepository repo(csv.str());
    AuthService realAuth(repo);
    CountingAuthService countingAuth(realAuth);

    check(realAuth.registerPatientDetailed(
        "Mona Khaled", "01012345678", "mona@example.com", "StrongPass1!"
    ).success, "Seed registration succeeds");

    bool dashboardOpened = false;
    PortalHandlers handlers;
    handlers.openPatientPortal = [&](const SessionUser&) {
        dashboardOpened = true;
    };

    // 4 empty-field submissions (> MAX_LOGIN_ATTEMPTS=3!), followed by a valid login:
    // proves empty submissions NEVER call authenticate() and NEVER burn login attempts!
    std::istringstream in(
        "1\n"                  // Patient Portal
        "2\n"                  // Login
        "\n"                   // 1) Empty email/phone, non-empty password
        "StrongPass1!\n"
        "mona@example.com\n"   // 2) Non-empty email/phone, empty password
        "\n"
        "   \n"                // 3) Whitespace email/phone, empty password
        "\n"
        "\n"                   // 4) Both empty
        "\n"
        "01012345678\n"        // 5) Valid phone + password (still succeeds!)
        "StrongPass1!\n"
        "0\n"                  // Exit
    );
    std::ostringstream out;
    {
        StreamRedirectGuard guard(in, out);
        HomeController home(countingAuth, handlers);
        home.run();
    }

    const std::string output = out.str();
    check(countingAuth.authenticateCalls == 1,
          "authenticate() must NOT be called for any empty-field submission");
    check(dashboardOpened,
          "Empty-field errors must not burn login attempts, so valid login still succeeds");
    check(contains(output, "[INVALID] Email/Phone: Email or phone number is required."),
          "Missing Email/Phone field must be highlighted");
    check(contains(output, "[INVALID] Password: Password is required."),
          "Missing Password field must be highlighted");
    check(!contains(output, "Too many failed attempts"),
          "Empty-field retries must not trigger lockout");

    ++g_testsPassed;
}

} // namespace

int main() {
    testValidLoginByEmailAndPhoneOpensDashboardWithName();
    testInvalidCredentialsGenericErrorAndStayOnLoginPage();
    testEmptyFieldsPreventSubmissionHighlightFieldAndPreserveAttempts();

    std::cout << "All " << g_testsPassed << " patient login (FR-005 / FR-008) tests passed!\n";
    return 0;
}
