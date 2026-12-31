#include "models/Patient.h"
#include "repositories/CsvPatientRepository.h"
#include "repositories/IPatientRepository.h"
#include "services/AuthService.h"
#include "services/IAuthService.h"
#include "services/RegistrationTypes.h"
#include "services/RegistrationValidator.h"
#include "utils/PasswordHasher.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_testsPassed = 0;

void expect(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << "\n";
        std::exit(1);
    }
}

void runTest(const std::string& name, void (*fn)()) {
    fn();
    ++g_testsPassed;
    std::cout << "[PASS] " << name << "\n";
}

class TempCsvFile {
public:
    explicit TempCsvFile(const std::string& tag) {
        static std::atomic<int> counter{0};
        auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        std::string filename = "clinic_service_test_" + tag + "_" +
                               std::to_string(now) + "_" +
                               std::to_string(++counter) + ".csv";
        path_ = std::filesystem::temp_directory_path() / filename;
        cleanup();
    }

    ~TempCsvFile() { cleanup(); }

    std::string str() const { return path_.string(); }

    std::string readAll() const {
        std::ifstream in(path_);
        std::ostringstream oss;
        oss << in.rdbuf();
        return oss.str();
    }

private:
    void cleanup() {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
        std::filesystem::remove(path_.string() + ".tmp", ec);
    }

    std::filesystem::path path_;
};

class FailingPatientRepository : public IPatientRepository {
public:
    bool add(const Patient& /*patient*/) override { return false; }
    std::optional<Patient> getById(int /*userId*/) const override { return std::nullopt; }
    std::optional<Patient> getByEmail(const std::string& /*email*/) const override { return std::nullopt; }
    std::optional<Patient> getByPhone(const std::string& /*phone*/) const override { return std::nullopt; }
    std::vector<Patient> getAll() const override { return {}; }
    int nextId() const override { return 1; }
};

class MinimalLegacyAuthService : public IAuthService {
public:
    std::optional<SessionUser> authenticate(
        const std::string& /*email*/,
        const std::string& /*password*/
    ) override {
        return std::nullopt;
    }

    bool registerPatient(
        const std::string& /*name*/,
        const std::string& /*phone*/,
        const std::string& email,
        const std::string& /*password*/,
        std::string& errorMessage
    ) override {
        if (email == "taken@example.com") {
            errorMessage = "Email already registered.";
            return false;
        }
        return true;
    }

    void logout(int /*userId*/) override {}
};

bool hasFieldError(const std::vector<FieldError>& errors, RegistrationField field) {
    for (const auto& err : errors) {
        if (err.field == field) {
            return true;
        }
    }
    return false;
}

// --- PasswordHasher Tests ---

void testPasswordHasherFormatAndVerify() {
    const std::string secret = "StrongPass1!";
    const std::string hash = PasswordHasher::hashPassword(secret);

    expect(hash.rfind("pbkdf2_sha256$10000$", 0) == 0,
           "Hash should start with pbkdf2_sha256$10000$");
    expect(hash.find(secret) == std::string::npos,
           "Hash must not contain plaintext password");

    // Verify exact 4-part format: pbkdf2_sha256$<iter>$<32-hex>$<64-hex>
    std::size_t p1 = hash.find('$');
    std::size_t p2 = hash.find('$', p1 + 1);
    std::size_t p3 = hash.find('$', p2 + 1);
    expect(p1 != std::string::npos && p2 != std::string::npos && p3 != std::string::npos,
           "Hash must have 4 '$'-delimited fields");
    expect(hash.find('$', p3 + 1) == std::string::npos,
           "Hash must not have extra '$' delimiters");
    expect(p3 - p2 - 1 == 32, "Salt must be 32 hex chars (16 bytes)");
    expect(hash.size() - p3 - 1 == 64, "Derived key must be 64 hex chars (32 bytes)");

    expect(PasswordHasher::verifyPassword(secret, hash),
           "Correct password should verify true");
    expect(!PasswordHasher::verifyPassword("StrongPass1?", hash),
           "Wrong password should verify false");
    expect(!PasswordHasher::verifyPassword("strongpass1!", hash),
           "Password verification must be case-sensitive");
    expect(!PasswordHasher::verifyPassword("", hash),
           "Empty password should verify false");
}

void testPasswordHasherUniqueSalts() {
    const std::string secret = "SamePassword9!";
    const std::string h1 = PasswordHasher::hashPassword(secret, 1000);
    const std::string h2 = PasswordHasher::hashPassword(secret, 1000);

    expect(h1 != h2, "Two hashes of the same password must differ due to random salt");
    expect(PasswordHasher::verifyPassword(secret, h1), "First hash verifies");
    expect(PasswordHasher::verifyPassword(secret, h2), "Second hash verifies");
}

void testPasswordHasherKnownVector() {
    // Independently computed PBKDF2-HMAC-SHA256("StrongPass1!", 0x00..0x0f, 1000, 32)
    const std::string reference =
        "pbkdf2_sha256$1000$000102030405060708090a0b0c0d0e0f$"
        "057e2db05c0b7b2060a39a8314b46ce05b2c435c1ed62c49b1f15c46e9e66d45";
    expect(PasswordHasher::verifyPassword("StrongPass1!", reference),
           "PBKDF2-HMAC-SHA256 must match standard reference vector");
    expect(!PasswordHasher::verifyPassword("WrongPass1!", reference),
           "Reference vector must reject wrong password");
}

void testPasswordHasherMalformedHashes() {
    expect(!PasswordHasher::verifyPassword("Pass1!aa", ""), "Empty hash rejected");
    expect(!PasswordHasher::verifyPassword("Pass1!aa", "plaintext"), "Plaintext hash rejected");
    expect(!PasswordHasher::verifyPassword("Pass1!aa", "sha256$1000$000102030405060708090a0b0c0d0e0f$057e2db05c0b7b2060a39a8314b46ce05b2c435c1ed62c49b1f15c46e9e66d45"),
           "Unknown algorithm rejected");
    expect(!PasswordHasher::verifyPassword("Pass1!aa", "pbkdf2_sha256$0$000102030405060708090a0b0c0d0e0f$057e2db05c0b7b2060a39a8314b46ce05b2c435c1ed62c49b1f15c46e9e66d45"),
           "Zero iterations rejected");
    expect(!PasswordHasher::verifyPassword("Pass1!aa", "pbkdf2_sha256$abc$000102030405060708090a0b0c0d0e0f$057e2db05c0b7b2060a39a8314b46ce05b2c435c1ed62c49b1f15c46e9e66d45"),
           "Non-numeric iterations rejected");
    expect(!PasswordHasher::verifyPassword("Pass1!aa", "pbkdf2_sha256$1000$abcd$057e2db05c0b7b2060a39a8314b46ce05b2c435c1ed62c49b1f15c46e9e66d45"),
           "Short salt rejected");
    expect(!PasswordHasher::verifyPassword("Pass1!aa", "pbkdf2_sha256$1000$000102030405060708090a0b0c0d0e0f$zzzz"),
           "Invalid dk rejected");
    expect(!PasswordHasher::verifyPassword("Pass1!aa", "pbkdf2_sha256$1000$000102030405060708090a0b0c0d0e0f$057e2db05c0b7b2060a39a8314b46ce05b2c435c1ed62c49b1f15c46e9e66d45$extra"),
           "Extra delimiter rejected");
}

// --- RegistrationValidator Tests ---

void testNormalizationHelpers() {
    expect(RegistrationValidator::normalizeEmail("  Alice.Smith@Example.COM \t") ==
           "alice.smith@example.com", "Email normalization trims and lowercases");
    expect(RegistrationValidator::normalizePhone(" +20 (10) 1234-5678 ") ==
           "01012345678", "Egyptian +20 phone normalizes to canonical 01X format");
    expect(RegistrationValidator::normalizePhone("0020 15 1234-5678") ==
           "01512345678", "Egyptian 0020 phone normalizes to canonical 01X format");
    expect(RegistrationValidator::normalizePhone("010-1234 5678") ==
           "01012345678", "Egyptian local phone normalization strips dashes and spaces");
    expect(RegistrationValidator::normalizePhone("wrong01012345678@other.com") ==
           "wrong01012345678@other.com",
           "Phone normalization preserves non-separator characters");
}

void testNameValidation() {
    expect(!RegistrationValidator::validateName("Sara Hassan").has_value(), "Normal name valid");
    expect(!RegistrationValidator::validateName("Dr. O'Connor-Al Mansour").has_value(),
           "Hyphen, apostrophe, period valid");
    expect(!RegistrationValidator::validateName("  Al  ").has_value(), "2-char trimmed name valid");

    expect(RegistrationValidator::validateName("").has_value(), "Empty name invalid");
    expect(RegistrationValidator::validateName("   ").has_value(), "Whitespace name invalid");
    expect(RegistrationValidator::validateName("A").has_value(), "1-char name invalid");
    expect(RegistrationValidator::validateName(std::string(101, 'a')).has_value(), ">100-char name invalid");
    expect(RegistrationValidator::validateName("Alice123").has_value(), "Digits in name invalid");
    expect(RegistrationValidator::validateName("Alice@Home").has_value(), "Symbols in name invalid");
    expect(RegistrationValidator::validateName("---...").has_value(), "No letters in name invalid");
}

void testPhoneValidation() {
    // Valid Egyptian mobile numbers (Vodafone 010, Etisalat 011, Orange 012, WE 015)
    expect(!RegistrationValidator::validatePhone("01012345678").has_value(), "010 local Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("011-2233-4455").has_value(), "011 formatted Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("012 3456 7890").has_value(), "012 formatted Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("01598765432").has_value(), "015 local Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("+20 10-1234-5678").has_value(), "+2010 Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("+20 (11) 2233-4455").has_value(), "+2011 Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("+201212345678").has_value(), "+2012 Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("+201512345678").has_value(), "+2015 Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("0020 101 234 5678").has_value(), "002010 Egyptian phone valid");
    expect(!RegistrationValidator::validatePhone("00201598765432").has_value(), "002015 Egyptian phone valid");

    // Non-Egyptian and malformed numbers must be rejected
    expect(RegistrationValidator::validatePhone("").has_value(), "Empty phone invalid");
    expect(RegistrationValidator::validatePhone("   ").has_value(), "Whitespace-only phone invalid");
    expect(RegistrationValidator::validatePhone("(555) 123-4567").has_value(), "US phone rejected");
    expect(RegistrationValidator::validatePhone("+123456789012345").has_value(), "Non-Egyptian international phone rejected");
    expect(RegistrationValidator::validatePhone("+44 7911 123456").has_value(), "UK phone rejected");
    expect(RegistrationValidator::validatePhone("01312345678").has_value(), "Invalid Egyptian prefix 013 rejected");
    expect(RegistrationValidator::validatePhone("01412345678").has_value(), "Invalid Egyptian prefix 014 rejected");
    expect(RegistrationValidator::validatePhone("01612345678").has_value(), "Invalid Egyptian prefix 016 rejected");
    expect(RegistrationValidator::validatePhone("01912345678").has_value(), "Invalid Egyptian prefix 019 rejected");
    expect(RegistrationValidator::validatePhone("02012345678").has_value(), "Non-mobile prefix 020 rejected");
    expect(RegistrationValidator::validatePhone("+2001012345678").has_value(), "Extra trunk 0 after +20 rejected");
    expect(RegistrationValidator::validatePhone("002001012345678").has_value(), "Extra trunk 0 after 0020 rejected");
    expect(RegistrationValidator::validatePhone("201012345678").has_value(), "Missing '+' or '00' before 20 rejected");
    expect(RegistrationValidator::validatePhone("0101234567").has_value(), "10-digit Egyptian phone too short");
    expect(RegistrationValidator::validatePhone("010123456789").has_value(), "12-digit Egyptian phone too long");
    expect(RegistrationValidator::validatePhone("010+12345678").has_value(), "Mid-string '+' invalid");
    expect(RegistrationValidator::validatePhone("010-1234-ABCD").has_value(), "Letters in phone invalid");
}

void testEmailValidation() {
    expect(!RegistrationValidator::validateEmail("alice@example.com").has_value(), "Simple email valid");
    expect(!RegistrationValidator::validateEmail("  First.Last+clinic_1@sub.domain.co.uk  ").has_value(),
           "Complex email valid");

    expect(RegistrationValidator::validateEmail("").has_value(), "Empty email invalid");
    expect(RegistrationValidator::validateEmail("alice example@test.com").has_value(), "Whitespace in email invalid");
    expect(RegistrationValidator::validateEmail("alice.example.com").has_value(), "Missing '@' invalid");
    expect(RegistrationValidator::validateEmail("a@b@example.com").has_value(), "Multiple '@' invalid");
    expect(RegistrationValidator::validateEmail("@example.com").has_value(), "Empty local invalid");
    expect(RegistrationValidator::validateEmail(".alice@example.com").has_value(), "Leading dot in local invalid");
    expect(RegistrationValidator::validateEmail("alice.@example.com").has_value(), "Trailing dot in local invalid");
    expect(RegistrationValidator::validateEmail("ali..ce@example.com").has_value(), "Double dot in local invalid");
    expect(RegistrationValidator::validateEmail(std::string(65, 'a') + "@example.com").has_value(), "Local >64 invalid");
    expect(RegistrationValidator::validateEmail("alice@localhost").has_value(), "No dot in domain invalid");
    expect(RegistrationValidator::validateEmail("alice@-example.com").has_value(), "Leading hyphen in domain invalid");
    expect(RegistrationValidator::validateEmail("alice@example-.com").has_value(), "Trailing hyphen in domain invalid");
    expect(RegistrationValidator::validateEmail("alice@example..com").has_value(), "Empty domain label invalid");
    expect(RegistrationValidator::validateEmail("alice@example.c").has_value(), "1-char TLD invalid");
    expect(RegistrationValidator::validateEmail("alice@example.123").has_value(), "Numeric TLD invalid");
    expect(RegistrationValidator::validateEmail(std::string(245, 'a') + "@example.com").has_value(), ">254 chars invalid");
}

void testPasswordValidationAndPolicy() {
    PasswordPolicy defaultPolicy;
    expect(!defaultPolicy.describe().empty(), "PasswordPolicy::describe() should be non-empty");
    expect(!RegistrationValidator::validatePassword("StrongPass1!", defaultPolicy).has_value(),
           "Strong password passes default policy");

    expect(RegistrationValidator::validatePassword("", defaultPolicy).has_value(), "Empty password rejected");
    expect(RegistrationValidator::validatePassword("        ", defaultPolicy).has_value(), "Whitespace-only rejected");

    auto weakErr = RegistrationValidator::validatePassword("weak", defaultPolicy);
    expect(weakErr.has_value(), "Weak password rejected");
    expect(weakErr->message.find("weak") == std::string::npos,
           "Error message must never echo plaintext password");
    expect(weakErr->message.find("8") != std::string::npos, "Error mentions min length");
    expect(weakErr->message.find("uppercase") != std::string::npos, "Error mentions uppercase");
    expect(weakErr->message.find("digit") != std::string::npos, "Error mentions digit");
    expect(weakErr->message.find("special") != std::string::npos, "Error mentions special char");

    expect(RegistrationValidator::validatePassword("Strong Pass1!", defaultPolicy).has_value(),
           "Whitespace rejected when allowWhitespace is false");
    expect(RegistrationValidator::validatePassword(std::string(129, 'A') + "a1!", defaultPolicy).has_value(),
           "Password exceeding maxLength rejected");

    PasswordPolicy relaxed;
    relaxed.minLength = 6;
    relaxed.requireUppercase = false;
    relaxed.requireSpecial = false;
    relaxed.allowWhitespace = true;
    expect(!RegistrationValidator::validatePassword("my pass 1", relaxed).has_value(),
           "Custom relaxed policy should accept matching password");
    expect(RegistrationValidator::validatePassword("no digits", relaxed).has_value(),
           "Custom relaxed policy still enforces enabled digit rule");
}

void testValidateAllFieldsInOrder() {
    auto errors = RegistrationValidator::validate("", "123", "bad-email", "short");
    expect(errors.size() == 4, "All 4 invalid fields should be reported");
    expect(errors[0].field == RegistrationField::Name, "Error 0 is Name");
    expect(errors[1].field == RegistrationField::Phone, "Error 1 is Phone");
    expect(errors[2].field == RegistrationField::Email, "Error 2 is Email");
    expect(errors[3].field == RegistrationField::Password, "Error 3 is Password");
}

// --- AuthService Tests ---

void testRegisterSuccessPersistenceAndAuthenticate() {
    TempCsvFile csv("register_success");
    const std::string rawPassword = "MySecret#2026";
    int createdId = 0;

    {
        CsvPatientRepository repo(csv.str());
        AuthenticationService auth(repo); // Also verifies AuthenticationService alias

        RegistrationResult res = auth.registerPatientDetailed(
            "  Nadia Mansour  ",
            "010-1234-5678",
            "  Nadia.Mansour@Clinic.ORG ",
            rawPassword
        );
        expect(res.success, "Valid registration should succeed");
        expect(res.userId == 1, "First patient should receive userId 1");
        expect(res.fieldErrors.empty(), "No field errors on success");
        expect(res.message.find("Nadia Mansour") != std::string::npos,
               "Confirmation message should contain patient name");
        createdId = res.userId;

        auto stored = repo.getById(createdId);
        expect(stored.has_value(), "Stored patient should be retrievable by ID");
        expect(stored->getName() == "Nadia Mansour", "Stored name is trimmed");
        expect(stored->getEmail() == "nadia.mansour@clinic.org", "Stored email is normalized");
        expect(stored->getPhone() == "01012345678", "Stored phone is normalized");
        expect(stored->getPasswordHash() != rawPassword, "Password must be hashed");
        expect(stored->getPasswordHash().rfind("pbkdf2_sha256$", 0) == 0,
               "Stored hash uses pbkdf2_sha256 format");
    }

    // Verify plaintext password is NOT stored anywhere in the CSV file (NFR-006/NFR-008)
    const std::string csvContents = csv.readAll();
    expect(!csvContents.empty(), "CSV file should be persisted");
    expect(csvContents.find(rawPassword) == std::string::npos,
           "CSV file must never contain plaintext password");

    // Simulate restart with fresh repo and service instances (NFR-010)
    {
        CsvPatientRepository repo(csv.str());
        AuthService auth(repo);

        // Authenticate by email (different casing & whitespace)
        auto sEmail = auth.authenticate("  NADIA.MANSOUR@clinic.org ", rawPassword);
        expect(sEmail.has_value(), "Authenticate by email should succeed after restart");
        expect(sEmail->userId == createdId, "Session userId matches");
        expect(sEmail->name == "Nadia Mansour", "Session name matches");
        expect(sEmail->email == "nadia.mansour@clinic.org", "Session email matches");
        expect(sEmail->role == UserRole::Patient, "Session role is Patient");

        // Authenticate by phone (local, +20, and 0020 Egyptian formats)
        auto sPhone = auth.authenticate("(010) 1234-5678", rawPassword);
        expect(sPhone.has_value(), "Authenticate by local phone should succeed after restart");
        expect(sPhone->userId == createdId, "Phone auth returns same userId");

        auto sPhonePlus20 = auth.authenticate("+20 10-1234-5678", rawPassword);
        expect(sPhonePlus20.has_value(), "Authenticate by +20 Egyptian phone should succeed");
        expect(sPhonePlus20->userId == createdId, "+20 phone auth returns same userId");

        auto sPhone0020 = auth.authenticate("0020 101 234 5678", rawPassword);
        expect(sPhone0020.has_value(), "Authenticate by 0020 Egyptian phone should succeed");
        expect(sPhone0020->userId == createdId, "0020 phone auth returns same userId");

        // Wrong password, unknown account, and non-phone identifier containing registered digits
        expect(!auth.authenticate("nadia.mansour@clinic.org", "WrongPass1!").has_value(),
               "Wrong password rejected");
        expect(!auth.authenticate("unknown@clinic.org", rawPassword).has_value(),
               "Unknown identifier rejected");
        expect(!auth.authenticate("wrong01012345678@other.com", rawPassword).has_value(),
               "Wrong email containing registered phone digits must not authenticate");
        expect(!auth.authenticate("abc01012345678", rawPassword).has_value(),
               "Non-phone identifier with embedded phone digits must not authenticate");
        expect(!auth.authenticate("", rawPassword).has_value(),
               "Empty identifier rejected");

        auth.logout(createdId);
    }
}

void testDuplicateEmailAndPhoneRejection() {
    TempCsvFile csv("duplicates");
    CsvPatientRepository repo(csv.str());
    AuthService auth(repo);

    auto first = auth.registerPatientDetailed(
        "Omar Adel", "01011112222", "omar@example.com", "ValidPass1!"
    );
    expect(first.success, "Initial registration succeeds");
    expect(repo.getAll().size() == 1, "Repository has 1 patient");

    // Duplicate email only (case-insensitive)
    auto dupEmail = auth.registerPatientDetailed(
        "Another Person", "01099998888", "OMAR@EXAMPLE.COM", "ValidPass2!"
    );
    expect(!dupEmail.success, "Duplicate email must be rejected");
    expect(dupEmail.fieldErrors.size() == 1, "Exactly 1 field error for duplicate email");
    expect(hasFieldError(dupEmail.fieldErrors, RegistrationField::Email),
           "Duplicate email reports Email field error");
    expect(repo.getAll().size() == 1, "No duplicate account persisted");

    // Duplicate phone only (different formatting & international +20 / 0020 equivalents)
    auto dupPhone = auth.registerPatientDetailed(
        "Another Person", "010-1111 2222", "other@example.com", "ValidPass2!"
    );
    expect(!dupPhone.success, "Duplicate phone must be rejected");
    expect(dupPhone.fieldErrors.size() == 1, "Exactly 1 field error for duplicate phone");
    expect(hasFieldError(dupPhone.fieldErrors, RegistrationField::Phone),
           "Duplicate phone reports Phone field error");
    expect(repo.getAll().size() == 1, "No duplicate account persisted");

    auto dupPhonePlus20 = auth.registerPatientDetailed(
        "Another Person", "+20 101-111-2222", "other2@example.com", "ValidPass2!"
    );
    expect(!dupPhonePlus20.success, "Duplicate +20 Egyptian phone must be rejected");
    expect(hasFieldError(dupPhonePlus20.fieldErrors, RegistrationField::Phone),
           "Duplicate +20 phone reports Phone field error");
    expect(repo.getAll().size() == 1, "No duplicate account persisted for +20 equivalent");

    auto dupPhone0020 = auth.registerPatientDetailed(
        "Another Person", "00201011112222", "other3@example.com", "ValidPass2!"
    );
    expect(!dupPhone0020.success, "Duplicate 0020 Egyptian phone must be rejected");
    expect(hasFieldError(dupPhone0020.fieldErrors, RegistrationField::Phone),
           "Duplicate 0020 phone reports Phone field error");
    expect(repo.getAll().size() == 1, "No duplicate account persisted for 0020 equivalent");

    // Both email AND phone collide simultaneously (FR-003)
    auto dupBoth = auth.registerPatientDetailed(
        "Another Person", "(010) 1111-2222", "Omar@Example.com", "ValidPass2!"
    );
    expect(!dupBoth.success, "Duplicate email+phone must be rejected");
    expect(dupBoth.fieldErrors.size() == 2, "Both Phone and Email errors must be reported");
    expect(hasFieldError(dupBoth.fieldErrors, RegistrationField::Phone),
           "Both-collision reports Phone error");
    expect(hasFieldError(dupBoth.fieldErrors, RegistrationField::Email),
           "Both-collision reports Email error");
    expect(repo.getAll().size() == 1, "No duplicate account persisted on double collision");
}

void testServerSideValidationAndCustomPolicy() {
    TempCsvFile csv("server_validation");
    CsvPatientRepository repo(csv.str());

    PasswordPolicy customPolicy;
    customPolicy.minLength = 12;
    customPolicy.requireSpecial = true;

    AuthService auth(repo, customPolicy);
    expect(auth.getPasswordPolicy().minLength == 12,
           "getPasswordPolicy returns configured policy");

    auto invalid = auth.registerPatientDetailed("A", "123", "not-an-email", "Short1!");
    expect(!invalid.success, "Server-side validation rejects invalid inputs");
    expect(invalid.fieldErrors.size() == 4, "All 4 invalid fields returned");
    expect(repo.getAll().empty(), "No account persisted when validation fails");

    auto tooShortForCustom = auth.registerPatientDetailed(
        "Laila Karim", "01055556666", "laila@example.com", "Strong1!"
    );
    expect(!tooShortForCustom.success, "8-char password rejected under 12-char custom policy");
    expect(tooShortForCustom.fieldErrors.size() == 1 &&
           tooShortForCustom.fieldErrors[0].field == RegistrationField::Password,
           "Only password field error reported");

    auto validCustom = auth.registerPatientDetailed(
        "Laila Karim", "01055556666", "laila@example.com", "VeryStrong123!"
    );
    expect(validCustom.success, "Password meeting custom policy succeeds");
    expect(repo.getAll().size() == 1, "Exactly 1 patient persisted");
}

void testLegacyRegisterPatientAndBackwardsCompat() {
    TempCsvFile csv("legacy_api");
    CsvPatientRepository repo(csv.str());
    AuthService auth(repo);

    std::string err = "stale";
    bool ok = auth.registerPatient(
        "Youssef Nabil", "01122334455", "youssef@example.com", "ClinicPass1!", err
    );
    expect(ok, "Legacy registerPatient succeeds on valid input");
    expect(err.empty(), "errorMessage cleared on success");

    bool fail = auth.registerPatient(
        "Youssef Nabil", "01122334455", "youssef@example.com", "ClinicPass1!", err
    );
    expect(!fail, "Legacy registerPatient rejects duplicate");
    expect(!err.empty(), "errorMessage populated on failure");

    // Verify IAuthService default registerPatientDetailed works for minimal mocks
    MinimalLegacyAuthService legacyMock;
    IAuthService& iface = legacyMock;
    auto mockOk = iface.registerPatientDetailed("Test", "01012345678", "new@example.com", "Pass1!aa");
    expect(mockOk.success, "Default IAuthService::registerPatientDetailed delegates on success");
    auto mockFail = iface.registerPatientDetailed("Test", "01012345678", "taken@example.com", "Pass1!aa");
    expect(!mockFail.success && mockFail.message == "Email already registered.",
           "Default IAuthService::registerPatientDetailed delegates error message");
}

void testRepositoryPersistenceFailure() {
    FailingPatientRepository failingRepo;
    AuthService auth(failingRepo);

    auto res = auth.registerPatientDetailed(
        "Mona Tarek", "01234567890", "mona@example.com", "SecurePass1!"
    );
    expect(!res.success, "Registration fails cleanly when repository.add() returns false");
    expect(res.userId == 0, "userId remains 0 on persistence failure");
    expect(!res.message.empty(), "Failure message is provided");
}

} // namespace

int main() {
    runTest("PasswordHasher format and verify", testPasswordHasherFormatAndVerify);
    runTest("PasswordHasher unique random salts", testPasswordHasherUniqueSalts);
    runTest("PasswordHasher PBKDF2-HMAC-SHA256 reference vector", testPasswordHasherKnownVector);
    runTest("PasswordHasher rejects malformed hashes", testPasswordHasherMalformedHashes);
    runTest("RegistrationValidator normalization helpers", testNormalizationHelpers);
    runTest("RegistrationValidator name validation", testNameValidation);
    runTest("RegistrationValidator phone validation", testPhoneValidation);
    runTest("RegistrationValidator email validation", testEmailValidation);
    runTest("RegistrationValidator password & configurable policy", testPasswordValidationAndPolicy);
    runTest("RegistrationValidator reports all 4 fields in order", testValidateAllFieldsInOrder);
    runTest("AuthService register, CSV persistence, no plaintext, auth by email/phone",
            testRegisterSuccessPersistenceAndAuthenticate);
    runTest("AuthService rejects duplicate email, phone, and both simultaneously",
            testDuplicateEmailAndPhoneRejection);
    runTest("AuthService enforces server-side validation and custom PasswordPolicy",
            testServerSideValidationAndCustomPolicy);
    runTest("AuthService legacy registerPatient & IAuthService backwards compatibility",
            testLegacyRegisterPatientAndBackwardsCompat);
    runTest("AuthService handles repository persistence failure cleanly",
            testRepositoryPersistenceFailure);

    std::cout << "\nAll " << g_testsPassed << " service & validation tests passed!\n";
    return 0;
}
