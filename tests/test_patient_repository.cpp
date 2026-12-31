#include "models/Patient.h"
#include "models/User.h"
#include "repositories/CsvPatientRepository.h"
#include "repositories/IPatientRepository.h"
#include "utils/CsvUtils.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int gTestsRun = 0;
int gTestsPassed = 0;

void expect(bool condition, const std::string& expr, const char* file, int line) {
    if (!condition) {
        std::ostringstream oss;
        oss << "Assertion failed: (" << expr << ") at " << file << ":" << line;
        throw std::runtime_error(oss.str());
    }
}

#define EXPECT_TRUE(cond) expect(static_cast<bool>(cond), #cond, __FILE__, __LINE__)
#define EXPECT_FALSE(cond) expect(!static_cast<bool>(cond), "!(" #cond ")", __FILE__, __LINE__)
#define EXPECT_EQ(a, b) expect((a) == (b), #a " == " #b, __FILE__, __LINE__)

struct TempDirGuard {
    fs::path dir;

    TempDirGuard() {
        static std::atomic<unsigned long long> counter{0};
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto seq = ++counter;
        dir = fs::temp_directory_path() /
              ("clinic_repo_test_" + std::to_string(now) + "_" + std::to_string(seq));
        fs::create_directories(dir);
    }

    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }

    TempDirGuard(const TempDirGuard&) = delete;
    TempDirGuard& operator=(const TempDirGuard&) = delete;
};

void writeRawFile(const fs::path& path, const std::string& bytes) {
    if (!path.parent_path().empty()) {
        fs::create_directories(path.parent_path());
    }
    std::ofstream out(path, std::ios::out | std::ios::binary | std::ios::trunc);
    EXPECT_TRUE(out.is_open());
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    EXPECT_TRUE(!out.fail());
}

std::string readRawFile(const fs::path& path) {
    std::ifstream in(path, std::ios::in | std::ios::binary);
    EXPECT_TRUE(in.is_open());
    return std::string(
        (std::istreambuf_iterator<char>(in)),
        std::istreambuf_iterator<char>()
    );
}

void runTest(const std::string& name, void (*fn)()) {
    ++gTestsRun;
    try {
        fn();
        ++gTestsPassed;
        std::cout << "[PASS] " << name << "\n";
    } catch (const std::exception& ex) {
        std::cerr << "[FAIL] " << name << " -> " << ex.what() << "\n";
    } catch (...) {
        std::cerr << "[FAIL] " << name << " -> unknown exception\n";
    }
}

void testUserAndPatientModels() {
    Patient defaultPatient;
    EXPECT_EQ(defaultPatient.getUserId(), 0);
    EXPECT_EQ(defaultPatient.getName(), "");
    EXPECT_EQ(defaultPatient.getEmail(), "");
    EXPECT_EQ(defaultPatient.getPasswordHash(), "");
    EXPECT_EQ(defaultPatient.getPhone(), "");
    EXPECT_EQ(defaultPatient.getDateOfBirth(), "");
    EXPECT_EQ(defaultPatient.getRole(), UserRole::Patient);

    Patient p(7, "Alice Smith", "alice@example.com", "pbkdf2_sha256$10000$aa$bb", "01012345678");
    EXPECT_EQ(p.getUserId(), 7);
    EXPECT_EQ(p.getName(), "Alice Smith");
    EXPECT_EQ(p.getEmail(), "alice@example.com");
    EXPECT_EQ(p.getPasswordHash(), "pbkdf2_sha256$10000$aa$bb");
    EXPECT_EQ(p.getPhone(), "01012345678");
    EXPECT_EQ(p.getDateOfBirth(), "");

    User& asUser = p;
    EXPECT_EQ(asUser.getRole(), UserRole::Patient);
    asUser.setUserId(9);
    asUser.setName("Alice Updated");
    asUser.setEmail("alice.new@example.com");
    asUser.setPasswordHash("newhash");
    asUser.setPhone("+201012345678");
    p.setDateOfBirth("1995-04-12");

    EXPECT_EQ(p.getUserId(), 9);
    EXPECT_EQ(p.getName(), "Alice Updated");
    EXPECT_EQ(p.getEmail(), "alice.new@example.com");
    EXPECT_EQ(p.getPasswordHash(), "newhash");
    EXPECT_EQ(p.getPhone(), "+201012345678");
    EXPECT_EQ(p.getDateOfBirth(), "1995-04-12");
}

void testCsvEscapeAndFormatRow() {
    EXPECT_EQ(CsvUtils::escapeField(""), "");
    EXPECT_EQ(CsvUtils::escapeField("plain"), "plain");
    EXPECT_EQ(CsvUtils::escapeField("Smith, Alice"), "\"Smith, Alice\"");
    EXPECT_EQ(CsvUtils::escapeField("She said \"hi\""), "\"She said \"\"hi\"\"\"");
    EXPECT_EQ(CsvUtils::escapeField("line1\nline2"), "\"line1\nline2\"");
    EXPECT_EQ(CsvUtils::escapeField("line1\r\nline2"), "\"line1\r\nline2\"");
    EXPECT_EQ(CsvUtils::escapeField("a\"b,c\nd"), "\"a\"\"b,c\nd\"");

    EXPECT_EQ(
        CsvUtils::formatRow({"1", "Alice", "a@b.com", "hash", "01012345678", ""}),
        "1,Alice,a@b.com,hash,01012345678,"
    );
    EXPECT_EQ(
        CsvUtils::formatRow({"", "", ""}),
        ",,"
    );
    EXPECT_EQ(
        CsvUtils::formatRow({"2", "Doe, \"Jane\"", "j@b.com", "h", "123", "2000-01-01"}),
        "2,\"Doe, \"\"Jane\"\"\",j@b.com,h,123,2000-01-01"
    );
}

void testCsvParseTrailingEmptyAndLineEndings() {
    {
        std::istringstream in("1,Alice,a@b.com,hash,01012345678,\n2,Bob,b@b.com,h2,01099999999,");
        auto rows = CsvUtils::parseRecords(in);
        EXPECT_EQ(rows.size(), 2u);
        EXPECT_EQ(rows[0].size(), 6u);
        EXPECT_EQ(rows[0][0], "1");
        EXPECT_EQ(rows[0][4], "01012345678");
        EXPECT_EQ(rows[0][5], "");
        EXPECT_EQ(rows[1].size(), 6u);
        EXPECT_EQ(rows[1][0], "2");
        EXPECT_EQ(rows[1][5], "");
    }
    {
        std::istringstream in("a,b,c\r\n1,2,3\r\n\r\n4,5,\r\n");
        auto rows = CsvUtils::parseRecords(in);
        EXPECT_EQ(rows.size(), 3u);
        EXPECT_EQ(rows[0], (std::vector<std::string>{"a", "b", "c"}));
        EXPECT_EQ(rows[1], (std::vector<std::string>{"1", "2", "3"}));
        EXPECT_EQ(rows[2], (std::vector<std::string>{"4", "5", ""}));
    }
}

void testCsvParseQuotesNewlinesBomAndMalformedTail() {
    // UTF-8 BOM + quoted commas, doubled quotes, empty quotes, embedded newlines, blank lines
    const std::string data =
        "\xEF\xBB\xBF"
        "userId,name,email,passwordHash,phone,dateOfBirth\r\n"
        "\r\n"
        "1,\"Doe, \"\"Johnny\"\"\",\"j@example.com\",hash1,01012345678,\"\"\r\n"
        "2,\"Line1\nLine2\r\nLine3\",m@example.com,hash2,01087654321,\"\"\"\"\n"
        "\n\n";
    std::istringstream in(data);
    auto rows = CsvUtils::parseRecords(in);
    EXPECT_EQ(rows.size(), 3u);
    EXPECT_EQ(rows[0][0], "userId");
    EXPECT_EQ(rows[1].size(), 6u);
    EXPECT_EQ(rows[1][1], "Doe, \"Johnny\"");
    EXPECT_EQ(rows[1][5], "");
    EXPECT_EQ(rows[2].size(), 6u);
    EXPECT_EQ(rows[2][1], "Line1\nLine2\r\nLine3");
    EXPECT_EQ(rows[2][5], "\"");

    // Empty and BOM-only streams
    {
        std::istringstream emptyIn("");
        EXPECT_TRUE(CsvUtils::parseRecords(emptyIn).empty());
        std::istringstream bomOnly("\xEF\xBB\xBF\r\n\n");
        EXPECT_TRUE(CsvUtils::parseRecords(bomOnly).empty());
    }

    // Malformed unclosed quote at EOF: prior valid rows preserved, unclosed tail skipped
    {
        std::istringstream malformed(
            "1,Alice,a@b.com,h1,01011111111,\n"
            "2,\"Unclosed quote,still going\n"
            "3,NeverClosed"
        );
        auto parsed = CsvUtils::parseRecords(malformed);
        EXPECT_EQ(parsed.size(), 1u);
        EXPECT_EQ(parsed[0][0], "1");
        EXPECT_EQ(parsed[0][1], "Alice");
    }
}

void testEmptyAndMissingRepository() {
    TempDirGuard tmp;
    const fs::path missingCsv = tmp.dir / "nonexistent" / "patients.csv";

    CSVPatientRepository repo(missingCsv.string());
    IPatientRepository& iface = repo;

    EXPECT_TRUE(iface.getAll().empty());
    EXPECT_EQ(iface.nextId(), 1);
    EXPECT_FALSE(iface.getById(1).has_value());
    EXPECT_FALSE(iface.getByEmail("alice@example.com").has_value());
    EXPECT_FALSE(iface.getByPhone("01012345678").has_value());
    EXPECT_FALSE(fs::exists(missingCsv));

    // Empty file
    const fs::path emptyCsv = tmp.dir / "empty.csv";
    writeRawFile(emptyCsv, "");
    CsvPatientRepository emptyRepo(emptyCsv.string());
    EXPECT_TRUE(emptyRepo.getAll().empty());
    EXPECT_EQ(emptyRepo.nextId(), 1);

    // Header-only file
    const fs::path headerOnlyCsv = tmp.dir / "header_only.csv";
    writeRawFile(headerOnlyCsv, "userId,name,email,passwordHash,phone,dateOfBirth\n");
    CsvPatientRepository headerRepo(headerOnlyCsv.string());
    EXPECT_TRUE(headerRepo.getAll().empty());
    EXPECT_EQ(headerRepo.nextId(), 1);
}

void testAddPersistReloadAndAtomicWrite() {
    TempDirGuard tmp;
    const fs::path nestedCsv = tmp.dir / "nested" / "dir" / "patients.csv";
    const fs::path tmpFile = fs::path(nestedCsv.string() + ".tmp");

    {
        CsvPatientRepository repo(nestedCsv.string());
        Patient p1(repo.nextId(), "Alice, \"Al\"", "Alice@Example.com", "pbkdf2_sha256$10000$01$02", "+20 (10) 1234-5678");
        EXPECT_EQ(p1.getUserId(), 1);
        EXPECT_TRUE(repo.add(p1));
        EXPECT_TRUE(fs::exists(nestedCsv));
        EXPECT_FALSE(fs::exists(tmpFile));

        Patient p2(repo.nextId(), "Omar\nHassan", "omar@clinic.org", "pbkdf2_sha256$10000$03$04", "010-9876-5432", "1992-08-15");
        EXPECT_EQ(p2.getUserId(), 2);
        EXPECT_TRUE(repo.add(p2));
        EXPECT_FALSE(fs::exists(tmpFile));
    }

    // Verify file header and LF format
    const std::string raw = readRawFile(nestedCsv);
    EXPECT_TRUE(raw.rfind("userId,name,email,passwordHash,phone,dateOfBirth\n", 0) == 0);

    // Simulate restart with a fresh repository instance
    CsvPatientRepository reloaded(nestedCsv.string());
    const auto all = reloaded.getAll();
    EXPECT_EQ(all.size(), 2u);
    EXPECT_EQ(reloaded.nextId(), 3);

    EXPECT_EQ(all[0].getUserId(), 1);
    EXPECT_EQ(all[0].getName(), "Alice, \"Al\"");
    EXPECT_EQ(all[0].getEmail(), "Alice@Example.com");
    EXPECT_EQ(all[0].getPasswordHash(), "pbkdf2_sha256$10000$01$02");
    EXPECT_EQ(all[0].getPhone(), "+20 (10) 1234-5678");
    EXPECT_EQ(all[0].getDateOfBirth(), "");

    EXPECT_EQ(all[1].getUserId(), 2);
    EXPECT_EQ(all[1].getName(), "Omar\nHassan");
    EXPECT_EQ(all[1].getDateOfBirth(), "1992-08-15");
}

void testLookupsNormalizationAndNextId() {
    TempDirGuard tmp;
    const fs::path csv = tmp.dir / "patients.csv";
    CsvPatientRepository repo(csv.string());

    EXPECT_TRUE(repo.add(Patient(1, "Sara", "  Sara.Hassan@Example.COM ", "h1", "+20 (10) 1234-5678")));
    EXPECT_TRUE(repo.add(Patient(5, "Kareem", "kareem@clinic.eg", "h2", "010-5555-6666", "1988-03-20")));
    EXPECT_TRUE(repo.add(Patient(3, "Mona", "mona@clinic.eg", "h3", "(012) 345 6789")));

    EXPECT_EQ(repo.nextId(), 6);

    // getById
    auto byId = repo.getById(5);
    EXPECT_TRUE(byId.has_value());
    EXPECT_EQ(byId->getName(), "Kareem");
    EXPECT_EQ(byId->getDateOfBirth(), "1988-03-20");
    EXPECT_FALSE(repo.getById(2).has_value());
    EXPECT_FALSE(repo.getById(0).has_value());
    EXPECT_FALSE(repo.getById(-1).has_value());

    // getByEmail: trimmed, case-insensitive, empty -> nullopt
    auto byEmail = repo.getByEmail("  sara.hassan@example.com\t");
    EXPECT_TRUE(byEmail.has_value());
    EXPECT_EQ(byEmail->getUserId(), 1);
    EXPECT_FALSE(repo.getByEmail("").has_value());
    EXPECT_FALSE(repo.getByEmail("   \t ").has_value());
    EXPECT_FALSE(repo.getByEmail("unknown@example.com").has_value());

    // getByPhone: trimmed, strips spaces, -, (), canonicalizes Egyptian +20/0020 to 01X
    auto byPhone1 = repo.getByPhone("+201012345678");
    EXPECT_TRUE(byPhone1.has_value());
    EXPECT_EQ(byPhone1->getUserId(), 1);
    auto byPhone1Local = repo.getByPhone("01012345678");
    EXPECT_TRUE(byPhone1Local.has_value());
    EXPECT_EQ(byPhone1Local->getUserId(), 1);
    auto byPhone1Intl = repo.getByPhone("0020 101 234 5678");
    EXPECT_TRUE(byPhone1Intl.has_value());
    EXPECT_EQ(byPhone1Intl->getUserId(), 1);
    EXPECT_FALSE(repo.getByPhone("201012345678").has_value()); // missing '+' or '00' does not match

    auto byPhone2 = repo.getByPhone("  (010) 5555 6666 ");
    EXPECT_TRUE(byPhone2.has_value());
    EXPECT_EQ(byPhone2->getUserId(), 5);
    auto byPhone2Intl = repo.getByPhone("+20 10-5555-6666");
    EXPECT_TRUE(byPhone2Intl.has_value());
    EXPECT_EQ(byPhone2Intl->getUserId(), 5);

    auto byPhone3 = repo.getByPhone("012-345-6789");
    EXPECT_TRUE(byPhone3.has_value());
    EXPECT_EQ(byPhone3->getUserId(), 3);

    EXPECT_FALSE(repo.getByPhone("").has_value());
    EXPECT_FALSE(repo.getByPhone("  - ()  ").has_value());
    EXPECT_FALSE(repo.getByPhone("01100000000").has_value());
}

void testRejectInvalidAndDuplicateUserIdAndIoFailure() {
    TempDirGuard tmp;
    const fs::path csv = tmp.dir / "patients.csv";
    CsvPatientRepository repo(csv.string());

    // Reject userId <= 0
    EXPECT_FALSE(repo.add(Patient(0, "Zero", "z@e.com", "h", "01000000000")));
    EXPECT_FALSE(repo.add(Patient(-5, "Neg", "n@e.com", "h", "01000000001")));
    EXPECT_TRUE(repo.getAll().empty());

    // Valid add, then duplicate userId rejected
    EXPECT_TRUE(repo.add(Patient(1, "First", "first@e.com", "h1", "01011111111")));
    EXPECT_FALSE(repo.add(Patient(1, "Duplicate", "dup@e.com", "h2", "01022222222")));
    auto found = repo.getById(1);
    EXPECT_TRUE(found.has_value());
    EXPECT_EQ(found->getName(), "First");
    EXPECT_EQ(repo.getAll().size(), 1u);

    // Empty path I/O failure
    CsvPatientRepository emptyPathRepo("");
    EXPECT_FALSE(emptyPathRepo.add(Patient(1, "A", "a@b.com", "h", "01011111111")));

    // Target path is a directory
    CsvPatientRepository dirRepo(tmp.dir.string());
    EXPECT_FALSE(dirRepo.add(Patient(1, "A", "a@b.com", "h", "01011111111")));

    // Parent path is an existing regular file
    const fs::path regularFile = tmp.dir / "not_a_dir";
    writeRawFile(regularFile, "blocker");
    CsvPatientRepository blockedParentRepo((regularFile / "patients.csv").string());
    EXPECT_FALSE(blockedParentRepo.add(Patient(1, "A", "a@b.com", "h", "01011111111")));
}

void testMalformedCsvRowsSkippedSafely() {
    TempDirGuard tmp;
    const fs::path csv = tmp.dir / "malformed.csv";
    writeRawFile(
        csv,
        "\xEF\xBB\xBF"
        "userId,name,email,passwordHash,phone,dateOfBirth\r\n"
        "1,Valid One,one@example.com,h1,01011111111,\r\n"
        "badId,Bad User,bad@example.com,h2,01022222222,\r\n"
        "0,Zero Id,zero@example.com,h3,01033333333,\r\n"
        "-4,Neg Id,neg@example.com,h4,01044444444,\r\n"
        "12abc,Partial Int,p@example.com,h5,01055555555,\r\n"
        "99999999999999999999,Overflow Id,o@example.com,h6,01066666666,\r\n"
        "2,Too Few,Columns\r\n"
        "3,Too,Many,Columns,Here,Extra,Field\r\n"
        "\r\n"
        "10,\"Valid, Two\",two@example.com,h7,01077777777,1999-12-31\r\n"
        "11,\"Unclosed quote tail,broken\r\n"
    );

    CsvPatientRepository repo(csv.string());
    const auto all = repo.getAll();
    EXPECT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].getUserId(), 1);
    EXPECT_EQ(all[0].getName(), "Valid One");
    EXPECT_EQ(all[0].getDateOfBirth(), "");
    EXPECT_EQ(all[1].getUserId(), 10);
    EXPECT_EQ(all[1].getName(), "Valid, Two");
    EXPECT_EQ(all[1].getDateOfBirth(), "1999-12-31");
    EXPECT_EQ(repo.nextId(), 11);
}

} // namespace

int main() {
    runTest("User and Patient models", testUserAndPatientModels);
    runTest("CsvUtils escapeField and formatRow", testCsvEscapeAndFormatRow);
    runTest("CsvUtils parseRecords trailing empty fields and line endings", testCsvParseTrailingEmptyAndLineEndings);
    runTest("CsvUtils parseRecords quotes, newlines, BOM, and malformed tail", testCsvParseQuotesNewlinesBomAndMalformedTail);
    runTest("CsvPatientRepository empty and missing files", testEmptyAndMissingRepository);
    runTest("CsvPatientRepository add, persist, reload, and atomic write", testAddPersistReloadAndAtomicWrite);
    runTest("CsvPatientRepository lookups, normalization, and nextId", testLookupsNormalizationAndNextId);
    runTest("CsvPatientRepository invalid/duplicate userId and I/O failures", testRejectInvalidAndDuplicateUserIdAndIoFailure);
    runTest("CsvPatientRepository malformed CSV rows skipped safely", testMalformedCsvRowsSkippedSafely);

    std::cout << "\nPassed " << gTestsPassed << "/" << gTestsRun << " test suites.\n";
    return (gTestsPassed == gTestsRun) ? 0 : 1;
}
