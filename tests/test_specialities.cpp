#include "models/Speciality.h"
#include "repositories/CsvDoctorRepository.h"
#include "repositories/CsvSpecialityRepository.h"
#include "services/SpecialityService.h"
#include "ui/AdminPortal.h"
#include "ui/SpecialityMenu.h"
#include "utils/PortalTypes.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;

namespace {

int g_tests_run = 0;
int g_tests_passed = 0;

void expect(bool condition, const std::string& description) {
    if (!condition) {
        throw std::runtime_error(description);
    }
}

#define EXPECT_TRUE(cond) expect(static_cast<bool>(cond), "Expected true: " #cond)
#define EXPECT_FALSE(cond) expect(!static_cast<bool>(cond), "Expected false: " #cond)
#define EXPECT_EQ(a, b) expect((a) == (b), "Values differ: " #a " == " #b)
#define EXPECT_CONTAINS(text, needle) \
    expect((text).find(needle) != std::string::npos, \
           std::string("Missing output: ") + (needle))
#define EXPECT_NOT_CONTAINS(text, needle) \
    expect((text).find(needle) == std::string::npos, \
           std::string("Unexpected output: ") + (needle))

struct TempDirGuard {
    fs::path dir;

    TempDirGuard() {
        static std::atomic<unsigned long long> counter{0};
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = fs::temp_directory_path() /
              ("clinic_speciality_test_" + std::to_string(now) + "_" +
               std::to_string(++counter));
        fs::create_directories(dir);
    }

    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

void runTest(const std::string& name, void (*test)()) {
    ++g_tests_run;
    try {
        test();
        ++g_tests_passed;
        std::cout << "[PASS] " << name << "\n";
    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << name << ": " << error.what() << "\n";
    }
}

SessionUser adminUser() {
    return SessionUser{3, "Clinic Admin", "admin@clinic.com", UserRole::Admin};
}

// AC 1-3: Adding a speciality saves it and shows it in the list after reload.
void testAddSpecialityAppearsInListAndPersists() {
    TempDirGuard temp;
    const fs::path csv = temp.dir / "specialities.csv";

    {
        CsvSpecialityRepository repo(csv.string());
        SpecialityService service(repo);
        std::string err = "stale";

        EXPECT_TRUE(service.addSpeciality("  Cardiology  ", err));
        EXPECT_TRUE(err.empty());
        EXPECT_TRUE(service.addSpeciality("Dermatology", err));
        EXPECT_TRUE(err.empty());
    }

    CsvSpecialityRepository reloaded(csv.string());
    SpecialityService service(reloaded);
    const auto all = service.getAllSpecialities();
    EXPECT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].getId(), 1);
    EXPECT_EQ(all[0].getName(), "Cardiology");
    EXPECT_TRUE(all[0].isActive());
    EXPECT_EQ(all[1].getId(), 2);
    EXPECT_EQ(all[1].getName(), "Dermatology");
    EXPECT_TRUE(all[1].isActive());
    EXPECT_EQ(service.getActiveSpecialities().size(), 2u);
}

// AC 10-12: Duplicate speciality name (including case/whitespace variants) fails with error.
void testDuplicateSpecialityRejected() {
    TempDirGuard temp;
    CsvSpecialityRepository repo((temp.dir / "specialities.csv").string());
    SpecialityService service(repo);
    std::string err;

    EXPECT_TRUE(service.addSpeciality("Cardiology", err));

    EXPECT_FALSE(service.addSpeciality("Cardiology", err));
    EXPECT_CONTAINS(err, "already exists");

    EXPECT_FALSE(service.addSpeciality("  cardiology  ", err));
    EXPECT_CONTAINS(err, "already exists");

    EXPECT_FALSE(service.addSpeciality("CARDIOLOGY", err));
    EXPECT_CONTAINS(err, "already exists");

    // Current behavior: inactive speciality name still blocks re-adding.
    EXPECT_TRUE(service.deactivateSpeciality(1, err));
    EXPECT_FALSE(service.addSpeciality("cardiology", err));
    EXPECT_CONTAINS(err, "already exists");

    EXPECT_EQ(service.getAllSpecialities().size(), 1u);
}

// AC 4-6: Editing a speciality persists the new name and validates conflicts/missing IDs.
void testEditSpecialitySavesNewName() {
    TempDirGuard temp;
    const fs::path csv = temp.dir / "specialities.csv";
    CsvSpecialityRepository repo(csv.string());
    SpecialityService service(repo);
    std::string err;

    EXPECT_TRUE(service.addSpeciality("Cardiology", err));
    EXPECT_TRUE(service.addSpeciality("Dermatology", err));

    EXPECT_TRUE(service.renameSpeciality(1, "  Heart Care  ", err));
    EXPECT_TRUE(err.empty());

    // Changing casing of the same speciality is allowed.
    EXPECT_TRUE(service.renameSpeciality(1, "heart care", err));

    // Renaming to another speciality's name is rejected.
    EXPECT_FALSE(service.renameSpeciality(1, "DERMATOLOGY", err));
    EXPECT_FALSE(err.empty());

    // Invalid IDs and empty names are rejected.
    EXPECT_FALSE(service.renameSpeciality(99, "Pediatrics", err));
    EXPECT_FALSE(err.empty());
    EXPECT_FALSE(service.renameSpeciality(1, "   ", err));
    EXPECT_FALSE(err.empty());

    CsvSpecialityRepository reloaded(csv.string());
    EXPECT_EQ(reloaded.getById(1)->getName(), "heart care");
    EXPECT_EQ(reloaded.getById(2)->getName(), "Dermatology");
}

// AC 7-9: Deactivated speciality stays in admin list but is hidden from patients.
void testDeactivateSpecialityHiddenFromPatients() {
    TempDirGuard temp;
    const fs::path csv = temp.dir / "specialities.csv";
    CsvSpecialityRepository repo(csv.string());
    SpecialityService service(repo);
    std::string err;

    EXPECT_TRUE(service.addSpeciality("Cardiology", err));
    EXPECT_TRUE(service.addSpeciality("Neurology", err));

    EXPECT_TRUE(service.deactivateSpeciality(1, err));
    EXPECT_TRUE(err.empty());

    // Already inactive & non-existent IDs fail cleanly.
    EXPECT_FALSE(service.deactivateSpeciality(1, err));
    EXPECT_CONTAINS(err, "already inactive");
    EXPECT_FALSE(service.deactivateSpeciality(42, err));
    EXPECT_CONTAINS(err, "not found");

    CsvSpecialityRepository reloaded(csv.string());
    SpecialityService reloadedService(reloaded);
    EXPECT_EQ(reloadedService.getAllSpecialities().size(), 2u);
    EXPECT_FALSE(reloaded.getById(1)->isActive());
    EXPECT_EQ(reloadedService.getActiveSpecialities().size(), 1u);
    EXPECT_EQ(reloadedService.getActiveSpecialities()[0].getName(), "Neurology");

    std::istringstream in;
    std::ostringstream out;
    SpecialityMenu menu(reloadedService, in, out);
    menu.showPatientBrowse();
    EXPECT_CONTAINS(out.str(), "Neurology");
    EXPECT_NOT_CONTAINS(out.str(), "Cardiology");
}

void testValidationAndMalformedCsvHandling() {
    TempDirGuard temp;
    const fs::path csv = temp.dir / "specialities.csv";

    {
        std::ofstream out(csv, std::ios::binary | std::ios::trunc);
        out << "Id,Name,IsActive\r\n"
            << "1,Cardiology,true\r\n"
            << "bad,WrongId,true\r\n"
            << "0,ZeroId,true\r\n"
            << "-2,NegId,true\r\n"
            << "2,,true\r\n"
            << "3,BadBool,maybe\r\n"
            << "4,TooFew\r\n"
            << "5,Too,Many,Cols\r\n"
            << "6,\"ENT, Head & Neck\",1\r\n"
            << "7,Pediatrics,0\r\n"
            << "8,Oncology,FALSE\r\n";
    }

    CsvSpecialityRepository repo(csv.string());
    const auto all = repo.getAll();
    EXPECT_EQ(all.size(), 4u);
    EXPECT_EQ(all[0].getId(), 1);
    EXPECT_TRUE(all[0].isActive());
    EXPECT_EQ(all[1].getId(), 6);
    EXPECT_EQ(all[1].getName(), "ENT, Head & Neck");
    EXPECT_TRUE(all[1].isActive());
    EXPECT_EQ(all[2].getId(), 7);
    EXPECT_FALSE(all[2].isActive());
    EXPECT_EQ(all[3].getId(), 8);
    EXPECT_FALSE(all[3].isActive());
    EXPECT_EQ(repo.nextId(), 9);

    // Duplicate ID rejected by repository.
    EXPECT_FALSE(repo.add(Speciality(1, "DuplicateId", true)));

    // Empty and comma names rejected by service.
    SpecialityService service(repo);
    std::string err;
    EXPECT_FALSE(service.addSpeciality("", err));
    EXPECT_FALSE(service.addSpeciality("   ", err));
    EXPECT_FALSE(service.addSpeciality("A,B", err));

    // Directory target fails safely.
    CsvSpecialityRepository dirRepo(temp.dir.string());
    EXPECT_FALSE(dirRepo.add(Speciality(1, "Cardiology", true)));
}

// End-to-end console flow through AdminPortal option 5 + strict ID + EOF safety.
void testAdminPortalManageSpecialitiesFlowAndEof() {
    TempDirGuard temp;
    CsvDoctorRepository doctorRepo((temp.dir / "doctors.csv").string());
    CsvSpecialityRepository specialityRepo((temp.dir / "specialities.csv").string());

    std::istringstream input(
        "5\n"            // Manage specialities
        "2\nCardiology\n"
        "2\ncardiology\n"
        "2\nDermatology\n"
        "1\n"            // View all
        "3\n1\nHeart Care\n"
        "4\n2\n"         // Deactivate Dermatology
        "1\n"            // View all updated
        "3\n1abc\n"      // Non-strict numeric ID must be rejected
        "0\n"            // Back to Admin Portal
        "0\n"            // Logout
    );
    std::ostringstream output;

    AdminPortal portal(doctorRepo, adminUser(), input, output, &specialityRepo);
    portal.run();

    const std::string out = output.str();
    EXPECT_CONTAINS(out, "Added successfully.");
    EXPECT_CONTAINS(out, "Error: Speciality already exists.");
    EXPECT_CONTAINS(out, "Renamed successfully.");
    EXPECT_CONTAINS(out, "Deactivated successfully.");
    EXPECT_CONTAINS(out, "1. Heart Care [Active]");
    EXPECT_CONTAINS(out, "2. Dermatology [Inactive]");
    EXPECT_CONTAINS(out, "Invalid ID.");

    // Verify patient browse sees only Heart Care.
    SpecialityService service(specialityRepo);
    std::istringstream patientIn;
    std::ostringstream patientOut;
    SpecialityMenu patientMenu(service, patientIn, patientOut);
    patientMenu.showPatientBrowse();
    EXPECT_CONTAINS(patientOut.str(), "Heart Care");
    EXPECT_NOT_CONTAINS(patientOut.str(), "Dermatology");

    // EOF inside SpecialityMenu must exit cleanly (no infinite loop).
    std::istringstream eofIn("");
    std::ostringstream eofOut;
    SpecialityMenu eofMenu(service, eofIn, eofOut);
    eofMenu.showAdminMenu();
}

} // namespace

int main() {
    runTest("Add speciality appears in list and persists", testAddSpecialityAppearsInListAndPersists);
    runTest("Duplicate speciality rejected (case-insensitive & inactive)", testDuplicateSpecialityRejected);
    runTest("Edit speciality saves new name and rejects conflicts", testEditSpecialitySavesNewName);
    runTest("Deactivate speciality hides it from patients", testDeactivateSpecialityHiddenFromPatients);
    runTest("Service validation and malformed CSV handling", testValidationAndMalformedCsvHandling);
    runTest("AdminPortal manage specialities flow and EOF safety", testAdminPortalManageSpecialitiesFlowAndEof);

    std::cout << "\nPassed " << g_tests_passed << "/" << g_tests_run << " speciality test suites.\n";
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}