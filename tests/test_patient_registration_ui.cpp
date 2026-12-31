#include "services/IAuthService.h"
#include "services/RegistrationTypes.h"
#include "services/RegistrationValidator.h"
#include "ui/HomeController.h"
#include "ui/PatientRegistrationForm.h"
#include "utils/InputUtils.h"
#include <cassert>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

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

class FakeAuthService : public IAuthService {
public:
    struct Account {
        int userId = 0;
        std::string name;
        std::string phone;
        std::string normalizedPhone;
        std::string email;
        std::string normalizedEmail;
        std::string password;
    };

    explicit FakeAuthService(PasswordPolicy policy = PasswordPolicy{})
        : policy_(policy) {}

    std::vector<Account> accounts;
    int registerDetailedCalls = 0;
    std::string lastName;
    std::string lastPhone;
    std::string lastEmail;
    std::string lastPassword;
    bool forceGenericFailure = false;
    std::string forcedFailureMessage = "Storage failure.";
    bool omitUserIdInResult = false;

    std::optional<SessionUser> authenticate(
        const std::string& identifier,
        const std::string& password
    ) override {
        const std::string normEmail = RegistrationValidator::normalizeEmail(identifier);
        const std::string normPhone = RegistrationValidator::normalizePhone(identifier);
        for (const auto& acc : accounts) {
            if ((acc.normalizedEmail == normEmail || acc.normalizedPhone == normPhone) &&
                acc.password == password) {
                return SessionUser{acc.userId, acc.name, acc.normalizedEmail, UserRole::Patient};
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
        RegistrationResult res = registerPatientDetailed(name, phone, email, password);
        if (!res.success) {
            errorMessage = res.message;
        }
        return res.success;
    }

    RegistrationResult registerPatientDetailed(
        const std::string& name,
        const std::string& phone,
        const std::string& email,
        const std::string& password
    ) override {
        ++registerDetailedCalls;
        lastName = name;
        lastPhone = phone;
        lastEmail = email;
        lastPassword = password;

        RegistrationResult res;
        if (forceGenericFailure) {
            res.success = false;
            res.message = forcedFailureMessage;
            return res;
        }

        const std::string normEmail = RegistrationValidator::normalizeEmail(email);
        const std::string normPhone = RegistrationValidator::normalizePhone(phone);

        bool duplicateEmail = false;
        bool duplicatePhone = false;
        for (const auto& acc : accounts) {
            if (acc.normalizedEmail == normEmail) {
                duplicateEmail = true;
            }
            if (acc.normalizedPhone == normPhone) {
                duplicatePhone = true;
            }
        }

        if (duplicateEmail) {
            res.fieldErrors.push_back({RegistrationField::Email, "Email address is already registered."});
        }
        if (duplicatePhone) {
            res.fieldErrors.push_back({RegistrationField::Phone, "Phone number is already registered."});
        }
        if (!res.fieldErrors.empty()) {
            res.success = false;
            res.message = "An account with the provided contact details already exists.";
            return res;
        }

        const int assignedId = nextId_++;
        accounts.push_back({
            assignedId,
            name,
            phone,
            normPhone,
            email,
            normEmail,
            password
        });

        res.success = true;
        res.userId = omitUserIdInResult ? 0 : assignedId;
        res.message = "Account created successfully for " + name + ".";
        return res;
    }

    PasswordPolicy getPasswordPolicy() const override {
        return policy_;
    }

    void logout(int /*userId*/) override {}

private:
    PasswordPolicy policy_;
    int nextId_ = 1;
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

void testValidRegistrationAndConfirmation() {
    FakeAuthService auth;
    std::istringstream in(
        "  Sara Hassan  \n"
        "  +20 101-234-5678  \n"
        "  Sara.Hassan@Example.com  \n"
        "StrongPass1!\n"
        "StrongPass1!\n"
    );
    std::ostringstream out;

    PatientRegistrationForm form(auth, in, out);
    const bool ok = form.run();
    const std::string output = out.str();

    check(ok, "Valid registration should return true");
    check(auth.registerDetailedCalls == 1, "AuthService should be called once");
    check(auth.accounts.size() == 1, "Exactly one account should be created");
    check(auth.lastName == "Sara Hassan", "Name should be trimmed");
    check(auth.lastPhone == "+20 101-234-5678", "Phone should be trimmed");
    check(auth.lastEmail == "Sara.Hassan@Example.com", "Email should be trimmed");
    check(auth.lastPassword == "StrongPass1!", "Password should remain raw");

    check(contains(output, "--- Patient Registration ---"), "Should print form header");
    check(contains(output, "Password rules: " + auth.getPasswordPolicy().describe()),
          "Should display configured password policy");
    check(contains(output, "Registration successful! Account created for Sara Hassan (ID: 1). Please log in to continue."),
          "Should print clear confirmation with user ID");
    check(!contains(output, "StrongPass1!"), "Plaintext password must never be echoed");
    check(!contains(output, "\033[2J"), "Non-interactive stream must not emit ANSI clear codes");

    ++g_testsPassed;
}

void testValidRegistrationWithoutUserId() {
    FakeAuthService auth;
    auth.omitUserIdInResult = true;
    std::istringstream in(
        "Omar Ali\n"
        "01512345678\n"
        "omar@example.com\n"
        "SecurePass9@\n"
        "SecurePass9@\n"
    );
    std::ostringstream out;

    PatientRegistrationForm form(auth, in, out);
    const bool ok = form.run();
    const std::string output = out.str();

    check(ok, "Valid registration without userId should still return true");
    check(contains(output, "Registration successful! Account created for Omar Ali. Please log in to continue."),
          "Should print confirmation without ID clause when userId == 0");
    check(!contains(output, "(ID:"), "Should omit ID clause when userId == 0");

    ++g_testsPassed;
}

void testImmediatePerFieldRejectionBeforeNextPrompt() {
    // 1. Invalid name rejected immediately BEFORE Phone prompt appears
    {
        FakeAuthService auth;
        std::istringstream in("\nA\n0\n");
        std::ostringstream out;

        const bool ok = PatientRegistrationForm(auth, in, out).run();
        const std::string output = out.str();

        check(!ok, "Cancelling after invalid name should return false");
        check(auth.registerDetailedCalls == 0, "AuthService must not be called");
        check(contains(output, "[INVALID] Full Name:"), "Invalid name must be highlighted immediately");
        check(!contains(output, "Phone (Egyptian"), "Must not advance to Phone prompt while name is invalid");
    }

    // 2. Non-Egyptian phone rejected immediately BEFORE Email prompt appears
    {
        FakeAuthService auth;
        std::istringstream in(
            "Sara Hassan\n"
            "(555) 123-4567\n"  // US number (non-Egyptian)
            "01312345678\n"     // Invalid Egyptian prefix 013
            "0\n"               // Cancel at Phone prompt
        );
        std::ostringstream out;

        const bool ok = PatientRegistrationForm(auth, in, out).run();
        const std::string output = out.str();

        check(!ok, "Cancelling after invalid phones should return false");
        check(auth.registerDetailedCalls == 0, "AuthService must not be called");
        check(contains(output, "[INVALID] Phone Number:"), "Non-Egyptian phone must be highlighted immediately");
        check(!contains(output, "Email (or '0' to cancel):"),
              "Must not advance to Email prompt while phone is invalid");
    }

    // 3. Invalid email rejected immediately BEFORE Password prompt appears
    {
        FakeAuthService auth;
        std::istringstream in(
            "Sara Hassan\n"
            "01012345678\n"
            "not-an-email\n"
            "0\n"               // Cancel at Email prompt
        );
        std::ostringstream out;

        const bool ok = PatientRegistrationForm(auth, in, out).run();
        const std::string output = out.str();

        check(!ok, "Cancelling after invalid email should return false");
        check(auth.registerDetailedCalls == 0, "AuthService must not be called");
        check(contains(output, "[INVALID] Email Address:"), "Invalid email must be highlighted immediately");
        check(!contains(output, "Password (or '0' to cancel):"),
              "Must not advance to Password prompt while email is invalid");
    }

    // 4. Invalid password rejected immediately, never echoed, and allows cancelling at Password prompt
    {
        FakeAuthService auth;
        std::istringstream in(
            "Sara Hassan\n"
            "01012345678\n"
            "sara@example.com\n"
            "weaksecret\n"
            " StrongPass1! \n"
            "0\n"               // Cancel at Password prompt
        );
        std::ostringstream out;

        const bool ok = PatientRegistrationForm(auth, in, out).run();
        const std::string output = out.str();

        check(!ok, "Cancelling after invalid passwords should return false");
        check(auth.registerDetailedCalls == 0, "AuthService must not be called");
        check(contains(output, "[INVALID] Password:"), "Invalid password must be highlighted immediately");
        check(!contains(output, "weaksecret"), "Weak password must never be echoed");
        check(!contains(output, "StrongPass1!"), "Password with whitespace must never be echoed");
    }

    ++g_testsPassed;
}

void testPerFieldReentryRecoveryCompletesRegistration() {
    FakeAuthService auth;
    std::istringstream in(
        "\n"                    // Empty name -> rejected immediately
        "Nadia123\n"            // Digits in name -> rejected immediately
        "Nadia Karim\n"         // Valid name
        "+1 555 123 4567\n"     // Non-Egyptian phone -> rejected immediately
        "01412345678\n"         // Invalid Egyptian prefix -> rejected immediately
        "0020 12 3456 7890\n"   // Valid Egyptian 0020 mobile
        "bad-email\n"           // Invalid email -> rejected immediately
        "nadia@example.com\n"   // Valid email
        "weak\n"                // Invalid password -> rejected immediately
        "MySecretPass9!\n"      // Valid password
        "WrongConfirm9!\n"      // Mismatched confirm password -> rejected immediately
        "MySecretPass9!\n"      // Matching confirm password
    );
    std::ostringstream out;

    const bool ok = PatientRegistrationForm(auth, in, out).run();
    const std::string output = out.str();

    check(ok, "Registration should succeed after re-entering valid values for each field");
    check(auth.registerDetailedCalls == 1, "AuthService called once after all fields validate");
    check(auth.accounts.size() == 1, "Exactly one account created");
    check(auth.lastName == "Nadia Karim", "Recovered name saved");
    check(auth.lastPhone == "0020 12 3456 7890", "Recovered Egyptian phone saved");
    check(auth.lastEmail == "nadia@example.com", "Recovered email saved");
    check(auth.lastPassword == "MySecretPass9!", "Recovered password saved");

    // Verify ordering: each invalid error occurs BEFORE the next field's prompt
    const std::size_t nameErrPos = output.find("[INVALID] Full Name:");
    const std::size_t phonePromptPos = output.find("Phone (Egyptian");
    const std::size_t phoneErrPos = output.find("[INVALID] Phone Number:");
    const std::size_t emailPromptPos = output.find("Email (or '0' to cancel):");
    const std::size_t emailErrPos = output.find("[INVALID] Email Address:");
    const std::size_t passPromptPos = output.find("Password (or '0' to cancel):");
    const std::size_t passErrPos = output.find("[INVALID] Password:");
    const std::size_t confirmPromptPos = output.find("Confirm password (or '0' to cancel):");
    const std::size_t confirmErrPos = output.find("[INVALID] Confirm Password: Passwords do not match.");

    check(nameErrPos != std::string::npos && phonePromptPos != std::string::npos &&
          nameErrPos < phonePromptPos, "Name error must appear before Phone prompt");
    check(phoneErrPos != std::string::npos && emailPromptPos != std::string::npos &&
          phoneErrPos < emailPromptPos, "Phone error must appear before Email prompt");
    check(emailErrPos != std::string::npos && passPromptPos != std::string::npos &&
          emailErrPos < passPromptPos, "Email error must appear before Password prompt");
    check(passErrPos != std::string::npos && confirmPromptPos != std::string::npos &&
          passErrPos > passPromptPos && passErrPos < confirmPromptPos,
          "Password error must appear after Password prompt and before Confirm Password prompt");
    check(confirmErrPos != std::string::npos && confirmErrPos > confirmPromptPos,
          "Confirm password mismatch must appear after Confirm Password prompt");

    check(contains(output, "Registration successful! Account created for Nadia Karim (ID: 1)."),
          "Confirmation printed after successful recovery");
    check(!contains(output, "weak"), "Weak password never echoed");
    check(!contains(output, "WrongConfirm9!"), "Mismatched confirm password never echoed");
    check(!contains(output, "MySecretPass9!"), "Valid password never echoed");

    ++g_testsPassed;
}

void testConfirmPasswordEmptyMismatchAndCancel() {
    // Empty and mismatched confirm password rejected without echoing, then cancel with '0'
    {
        FakeAuthService auth;
        std::istringstream in(
            "Sara Hassan\n"
            "01012345678\n"
            "sara@example.com\n"
            "StrongPass1!\n"
            "\n"
            "DifferentPass1!\n"
            "0\n"
        );
        std::ostringstream out;
        const bool ok = PatientRegistrationForm(auth, in, out).run();
        const std::string output = out.str();

        check(!ok, "Cancelling at confirm password returns false");
        check(auth.registerDetailedCalls == 0, "Service must not be called when confirm password cancelled");
        check(contains(output, "[INVALID] Confirm Password: Please re-enter your password to confirm."),
              "Empty confirm password highlighted");
        check(contains(output, "[INVALID] Confirm Password: Passwords do not match."),
              "Mismatched confirm password highlighted");
        check(!contains(output, "StrongPass1!"), "Password never echoed");
        check(!contains(output, "DifferentPass1!"), "Confirm password never echoed");
    }

    // EOF at confirm password exits cleanly
    {
        FakeAuthService auth;
        std::istringstream in("Sara Hassan\n01012345678\nsara@example.com\nStrongPass1!\n");
        std::ostringstream out;
        check(!PatientRegistrationForm(auth, in, out).run(), "EOF at confirm password returns false cleanly");
        check(auth.registerDetailedCalls == 0, "Service not called on confirm password EOF");
    }

    ++g_testsPassed;
}

void testDuplicateEmailRejectedAndHighlighted() {
    FakeAuthService auth;
    {
        std::istringstream in1("Sara Hassan\n01012345678\nsara@example.com\nStrongPass1!\nStrongPass1!\n");
        std::ostringstream out1;
        check(PatientRegistrationForm(auth, in1, out1).run(), "Initial registration should succeed");
    }

    std::istringstream in2("Sara Duplicate\n01199998888\nSARA@EXAMPLE.COM\nAnotherPass2#\nAnotherPass2#\n");
    std::ostringstream out2;
    const bool ok = PatientRegistrationForm(auth, in2, out2).run();
    const std::string output = out2.str();

    check(!ok, "Duplicate email registration must fail");
    check(auth.accounts.size() == 1, "No duplicate account should be created");
    check(contains(output, "Registration failed:"), "Should print registration failure message");
    check(contains(output, "[INVALID] Email Address: Email address is already registered."),
          "Should highlight duplicate email field");
    check(!contains(output, "AnotherPass2#"), "Plaintext password must never be echoed on duplicate failure");

    ++g_testsPassed;
}

void testDuplicateEgyptianPhoneAcrossFormatsRejected() {
    FakeAuthService auth;
    {
        std::istringstream in1("Sara Hassan\n01012345678\nsara@example.com\nStrongPass1!\nStrongPass1!\n");
        std::ostringstream out1;
        check(PatientRegistrationForm(auth, in1, out1).run(), "Initial registration should succeed");
    }

    // Attempt with +20 format of the exact same Egyptian phone number
    std::istringstream in2("Mona Adel\n+20 10-1234-5678\nmona@example.com\nAnotherPass2#\nAnotherPass2#\n");
    std::ostringstream out2;
    const bool ok = PatientRegistrationForm(auth, in2, out2).run();
    const std::string output = out2.str();

    check(!ok, "Duplicate phone in +20 format must fail");
    check(auth.accounts.size() == 1, "No duplicate account should be created");
    check(contains(output, "Registration failed:"), "Should print registration failure message");
    check(contains(output, "[INVALID] Phone Number: Phone number is already registered."),
          "Should highlight duplicate phone field");
    check(!contains(output, "AnotherPass2#"), "Plaintext password must never be echoed");

    ++g_testsPassed;
}

void testDuplicateEmailAndPhoneBothHighlighted() {
    FakeAuthService auth;
    {
        std::istringstream in1("Sara Hassan\n01012345678\nsara@example.com\nStrongPass1!\nStrongPass1!\n");
        std::ostringstream out1;
        check(PatientRegistrationForm(auth, in1, out1).run(), "Initial registration should succeed");
    }

    std::istringstream in2("Sara Two\n0020 10 1234 5678\nsara@example.com\nAnotherPass2#\nAnotherPass2#\n");
    std::ostringstream out2;
    const bool ok = PatientRegistrationForm(auth, in2, out2).run();
    const std::string output = out2.str();

    check(!ok, "Duplicate email and phone registration must fail");
    check(auth.accounts.size() == 1, "No duplicate account should be created");
    check(contains(output, "[INVALID] Email Address:"), "Should highlight Email Address");
    check(contains(output, "[INVALID] Phone Number:"), "Should highlight Phone Number");

    ++g_testsPassed;
}

void testCustomPasswordPolicyDisplayedAndEnforcedWithReentry() {
    PasswordPolicy customPolicy;
    customPolicy.minLength = 12;
    customPolicy.requireSpecial = false;

    FakeAuthService auth(customPolicy);

    std::istringstream in(
        "Ali Mansour\n"
        "01012345678\n"
        "ali@example.com\n"
        "Short123A\n"       // Too short for custom minLength=12 -> rejected immediately
        "LongEnough123\n"   // Meets custom policy -> succeeds!
        "LongEnough123\n"   // Confirm password
    );
    std::ostringstream out;
    const bool ok = PatientRegistrationForm(auth, in, out).run();
    const std::string output = out.str();

    check(ok, "Password satisfying custom policy on retry should succeed");
    check(auth.registerDetailedCalls == 1, "Service called once after valid password entered");
    check(contains(output, "Password rules: " + customPolicy.describe()),
          "Should display custom policy description");
    check(contains(output, "[INVALID] Password:"), "Should highlight Password on first attempt");
    check(!contains(output, "Short123A"), "Invalid password must not be echoed");
    check(!contains(output, "LongEnough123"), "Valid password must not be echoed");

    ++g_testsPassed;
}

void testCancellationAndEofAndCrlfHandling() {
    // 1. Cancel with '0' at Name
    {
        FakeAuthService auth;
        std::istringstream in("0\n");
        std::ostringstream out;
        check(!PatientRegistrationForm(auth, in, out).run(), "Entering '0' should cancel and return false");
        check(auth.registerDetailedCalls == 0, "Service should not be called on cancel");
    }

    // 2. Cancel with padded ' 0 ' at Name
    {
        FakeAuthService auth;
        std::istringstream in("  0  \n");
        std::ostringstream out;
        check(!PatientRegistrationForm(auth, in, out).run(), "Entering padded '0' should cancel and return false");
        check(auth.registerDetailedCalls == 0, "Service should not be called on padded cancel");
    }

    // 3. Immediate EOF
    {
        FakeAuthService auth;
        std::istringstream in("");
        std::ostringstream out;
        check(!PatientRegistrationForm(auth, in, out).run(), "Immediate EOF should return false cleanly");
        check(auth.registerDetailedCalls == 0, "Service should not be called on immediate EOF");
    }

    // 4. EOF after invalid field (must exit cleanly without infinite loop)
    {
        FakeAuthService auth;
        std::istringstream in("\n");
        std::ostringstream out;
        check(!PatientRegistrationForm(auth, in, out).run(), "EOF after invalid name must return false cleanly");
        check(auth.registerDetailedCalls == 0, "Service should not be called on EOF");
        check(contains(out.str(), "[INVALID] Full Name:"), "Should highlight invalid name before EOF exit");
    }

    // 5. Mid-form EOF (after valid name and phone)
    {
        FakeAuthService auth;
        std::istringstream in("Sara Hassan\n01012345678\n");
        std::ostringstream out;
        check(!PatientRegistrationForm(auth, in, out).run(), "Mid-form EOF should return false cleanly");
        check(auth.registerDetailedCalls == 0, "Service should not be called on mid-form EOF");
    }

    // 6. CRLF line endings stripped cleanly including password
    {
        FakeAuthService auth;
        std::istringstream in(
            "Layla Noor\r\n"
            "01055556666\r\n"
            "layla@example.com\r\n"
            "ValidPass1!\r\n"
            "ValidPass1!\r\n"
        );
        std::ostringstream out;
        check(PatientRegistrationForm(auth, in, out).run(), "CRLF input should succeed");
        check(auth.lastPassword == "ValidPass1!", "Trailing \\r should be stripped from password");
    }

    ++g_testsPassed;
}

void testGenericServiceFailureWithoutFieldErrors() {
    FakeAuthService auth;
    auth.forceGenericFailure = true;
    auth.forcedFailureMessage = "Could not persist patient record.";

    std::istringstream in("Hana Adel\n01012345678\nhana@example.com\nStrongPass1!\nStrongPass1!\n");
    std::ostringstream out;
    const bool ok = PatientRegistrationForm(auth, in, out).run();
    const std::string output = out.str();

    check(!ok, "Generic service failure should return false");
    check(contains(output, "Registration failed: Could not persist patient record."),
          "Should display service failure message");

    ++g_testsPassed;
}

void testHomeControllerIntegrationRegisterRetryAndLogin() {
    FakeAuthService auth;
    bool portalOpened = false;
    SessionUser openedUser;

    PortalHandlers handlers;
    handlers.openPatientPortal = [&](const SessionUser& user) {
        portalOpened = true;
        openedUser = user;
    };

    // Flow:
    // 1 (Patient Portal) -> 1 (Register: immediate per-field errors then valid retries)
    // -> 2 (Login) -> 0 (Exit)
    std::istringstream scriptedIn(
        "1\n"                    // Select Patient Portal
        "1\n"                    // Select Register
        "\n"                     // Invalid empty name -> re-enter
        "Youssef Tarek\n"        // Valid name
        "5551234567\n"           // Non-Egyptian phone -> re-enter
        "01087654321\n"          // Valid Egyptian phone
        "bad-email\n"            // Invalid email -> re-enter
        "youssef@example.com\n"  // Valid email
        "short\n"                // Invalid password -> re-enter
        "ClinicPass1!\n"         // Valid password
        "ClinicPass1!\n"         // Confirm password
        "2\n"                    // Select Login
        "youssef@example.com\n"  // Email
        "ClinicPass1!\n"         // Password
        "0\n"                    // Exit HomeController
    );
    std::ostringstream capturedOut;

    {
        StreamRedirectGuard guard(scriptedIn, capturedOut);
        HomeController home(auth, handlers);
        home.run();
    }

    const std::string output = capturedOut.str();
    check(auth.accounts.size() == 1, "Valid registration after retries should create one account");
    check(portalOpened, "Patient should be able to log in after registering via HomeController");
    check(openedUser.name == "Youssef Tarek", "Logged-in user name should match registered name");
    check(openedUser.email == "youssef@example.com", "Logged-in user email should match registered email");
    check(contains(output, "[INVALID] Full Name:"), "Invalid name highlighted immediately");
    check(contains(output, "[INVALID] Phone Number:"), "Non-Egyptian phone highlighted immediately");
    check(contains(output, "[INVALID] Email Address:"), "Invalid email highlighted immediately");
    check(contains(output, "[INVALID] Password:"), "Invalid password highlighted immediately");
    check(contains(output, "Registration successful! Account created for Youssef Tarek (ID: 1). Please log in to continue."),
          "Valid registration in HomeController should show confirmation");
    check(!contains(output, "ClinicPass1!"), "Password must never be echoed through HomeController");
    check(!contains(output, "\033[2J"), "Redirected stream must not contain ANSI escape codes");

    ++g_testsPassed;
}

void testInputUtilsNonInteractiveHelpers() {
    // 1. readPassword preserves whitespace and strips CRLF without echoing password
    {
        std::istringstream in("  SecretPass 1! \r\n");
        std::ostringstream out;
        auto result = InputUtils::readPassword("Password: ", in, out);
        check(result.has_value(), "readPassword should read a valid password line");
        check(*result == "  SecretPass 1! ", "readPassword must preserve whitespace and strip trailing \\r");
        check(out.str() == "Password: ", "readPassword should print only the prompt on non-TTY stream");
        check(!contains(out.str(), "SecretPass"), "readPassword must never echo password");
    }

    // 2. readPassword returns std::nullopt on EOF
    {
        std::istringstream in("");
        std::ostringstream out;
        auto result = InputUtils::readPassword("Password: ", in, out);
        check(!result.has_value(), "readPassword should return std::nullopt on EOF");
    }

    // 3. clearConsole and pauseForContinue are safe no-ops on non-interactive streams
    {
        std::istringstream in("remaining-line\n");
        std::ostringstream out;
        check(!InputUtils::clearConsole(out), "clearConsole must return false on ostringstream");
        check(out.str().empty(), "clearConsole must not write escape codes to ostringstream");

        InputUtils::pauseForContinue("\nPress Enter to continue...", in, out);
        check(out.str().empty(), "pauseForContinue must not print prompt on non-interactive streams");
        std::string nextLine;
        check(static_cast<bool>(std::getline(in, nextLine)) && nextLine == "remaining-line",
              "pauseForContinue must not consume scripted input on non-interactive streams");
    }

    ++g_testsPassed;
}

} // namespace

int main() {
    testValidRegistrationAndConfirmation();
    testValidRegistrationWithoutUserId();
    testImmediatePerFieldRejectionBeforeNextPrompt();
    testPerFieldReentryRecoveryCompletesRegistration();
    testConfirmPasswordEmptyMismatchAndCancel();
    testDuplicateEmailRejectedAndHighlighted();
    testDuplicateEgyptianPhoneAcrossFormatsRejected();
    testDuplicateEmailAndPhoneBothHighlighted();
    testCustomPasswordPolicyDisplayedAndEnforcedWithReentry();
    testCancellationAndEofAndCrlfHandling();
    testGenericServiceFailureWithoutFieldErrors();
    testHomeControllerIntegrationRegisterRetryAndLogin();
    testInputUtilsNonInteractiveHelpers();

    std::cout << "All " << g_testsPassed << " patient registration UI tests passed.\n";
    return 0;
}
