#include "models/Doctor.h"
#include "models/DoctorSchedule.h"
#include "models/Speciality.h"
#include "repositories/CsvDoctorRepository.h"
#include "repositories/CsvScheduleRepository.h"
#include "repositories/CsvSpecialityRepository.h"
#include "services/DoctorDiscoveryService.h"
#include "services/SpecialityService.h"
#include "ui/PatientPortal.h"
#include "utils/PasswordHasher.h"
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
              ("clinic_patient_browse_test_" + std::to_string(now) + "_" +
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

SessionUser patientUser() {
    return SessionUser{1, "Ahmed Gad", "ahmed@gmail.com", UserRole::Patient};
}

void testLegacyAndExtendedCsvPersistence() {
    TempDirGuard temp;
    const fs::path specCsv = temp.dir / "specialities.csv";
    {
        std::ofstream out(specCsv, std::ios::binary | std::ios::trunc);
        out << "Id,Name,IsActive\n"
            << "1,Cardiology,true\n";
    }

    CsvSpecialityRepository specRepo(specCsv.string());
    EXPECT_EQ(specRepo.getAll().size(), 1u);
    EXPECT_EQ(specRepo.getById(1)->getDescription(), "");

    SpecialityService specService(specRepo);
    std::string err;
    EXPECT_TRUE(specService.addSpeciality("ENT", "Ear, nose, and throat care.", err));
    EXPECT_TRUE(specService.updateDescription(1, "Heart care", err));
    EXPECT_FALSE(specService.updateDescription(99, "Missing", err));
    EXPECT_CONTAINS(err, "not found");

    CsvSpecialityRepository reloadedSpec(specCsv.string());
    EXPECT_EQ(reloadedSpec.getById(1)->getDescription(), "Heart care");
    EXPECT_EQ(reloadedSpec.getById(2)->getDescription(), "Ear, nose, and throat care.");

    const fs::path docCsv = temp.dir / "doctors.csv";
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");
    {
        std::ofstream out(docCsv, std::ios::binary | std::ios::trunc);
        out << "doctorId,name,speciality,consultationFee,email,phone,passwordHash,active\n"
            << "1,Dr. Legacy,Cardiology,100.00,legacy@clinic.com,01011111111," << hash << ",1\n";
    }

    CsvDoctorRepository docRepo(docCsv.string());
    const auto legacyDoc = docRepo.getById(1);
    EXPECT_TRUE(legacyDoc.has_value());
    EXPECT_EQ(legacyDoc->getRating(), 0.0);
    EXPECT_EQ(legacyDoc->getReviewCount(), 0);

    EXPECT_TRUE(docRepo.add(Doctor(
        2, "Dr. Rated", "Cardiology", 250.0,
        "rated@clinic.com", "01022222222", hash, true, 4.75, 20
    )));
    EXPECT_FALSE(docRepo.add(Doctor(
        3, "Dr. BadRating", "Cardiology", 250.0,
        "bad1@clinic.com", "01033333333", hash, true, 5.5, 10
    )));
    EXPECT_FALSE(docRepo.add(Doctor(
        4, "Dr. BadCount", "Cardiology", 250.0,
        "bad2@clinic.com", "01044444444", hash, true, 4.0, -2
    )));

    CsvDoctorRepository reloadedDoc(docCsv.string());
    EXPECT_EQ(reloadedDoc.getById(1)->getReviewCount(), 0);
    EXPECT_EQ(reloadedDoc.getById(2)->getRating(), 4.75);
    EXPECT_EQ(reloadedDoc.getById(2)->getReviewCount(), 20);

    // Malformed 10-column rows skipped safely.
    const fs::path badCsv = temp.dir / "bad_doctors.csv";
    {
        std::ofstream out(badCsv, std::ios::binary | std::ios::trunc);
        out << "doctorId,name,speciality,consultationFee,email,phone,passwordHash,active,rating,reviewCount\n"
            << "1,Dr. Valid,Cardiology,100.00,v@clinic.com,01011111111," << hash << ",1,4.50,10\n"
            << "2,Dr. Neg,Cardiology,100.00,n@clinic.com,01022222222," << hash << ",1,-0.1,10\n"
            << "3,Dr. High,Cardiology,100.00,h@clinic.com,01033333333," << hash << ",1,5.1,10\n"
            << "4,Dr. Nan,Cardiology,100.00,nan@clinic.com,01044444444," << hash << ",1,nan,10\n"
            << "5,Dr. NegCnt,Cardiology,100.00,c@clinic.com,01055555555," << hash << ",1,4.0,-1\n";
    }
    CsvDoctorRepository badRepo(badCsv.string());
    EXPECT_EQ(badRepo.getAll().size(), 1u);
}

void testDiscoveryCountsAndFiltering() {
    TempDirGuard temp;
    CsvSpecialityRepository specRepo((temp.dir / "specialities.csv").string());
    CsvDoctorRepository docRepo((temp.dir / "doctors.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");

    EXPECT_TRUE(specRepo.add(Speciality(1, "Cardiology", true, "Heart care")));
    EXPECT_TRUE(specRepo.add(Speciality(2, "Dermatology", true, "Skin care")));
    EXPECT_TRUE(specRepo.add(Speciality(3, "OldSpec", false, "Hidden")));

    EXPECT_TRUE(docRepo.add(Doctor(1, "Dr. One", "  cardiology  ", 300.0,
                                   "one@clinic.com", "01011111111", hash, true)));
    EXPECT_TRUE(docRepo.add(Doctor(2, "Dr. Two", "Cardiology", 400.0,
                                   "two@clinic.com", "01022222222", hash, true)));
    EXPECT_TRUE(docRepo.add(Doctor(3, "Dr. Inactive", "Cardiology", 500.0,
                                   "three@clinic.com", "01033333333", hash, false)));
    EXPECT_TRUE(docRepo.add(Doctor(4, "Dr. Hidden", "OldSpec", 300.0,
                                   "four@clinic.com", "01044444444", hash, true)));

    DoctorDiscoveryService service(specRepo, docRepo);
    const auto list = service.getAvailableSpecialities();
    EXPECT_EQ(list.size(), 2u);
    EXPECT_EQ(list[0].name, "Cardiology");
    EXPECT_EQ(list[0].description, "Heart care");
    EXPECT_EQ(list[0].doctorCount, 2);
    EXPECT_EQ(list[1].name, "Dermatology");
    EXPECT_EQ(list[1].doctorCount, 0);

    EXPECT_TRUE(service.getDoctorsBySpecialityId(3).empty());
    EXPECT_TRUE(service.getDoctorsBySpecialityId(99).empty());
}

void testDoctorInfoAndAvailabilityStates() {
    TempDirGuard temp;
    CsvSpecialityRepository specRepo((temp.dir / "specialities.csv").string());
    CsvDoctorRepository docRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository schedRepo((temp.dir / "schedules.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");

    EXPECT_TRUE(specRepo.add(Speciality(1, "Cardiology", true, "Heart care")));
    EXPECT_TRUE(docRepo.add(Doctor(1, "Dr. Sara Ali", "Cardiology", 500.0,
                                   "sara@clinic.com", "01011111111", hash, true, 4.7, 15)));
    EXPECT_TRUE(docRepo.add(Doctor(2, "Dr. Omar", "Cardiology", 350.0,
                                   "omar@clinic.com", "01022222222", hash, true, 5.0, 1)));
    EXPECT_TRUE(docRepo.add(Doctor(3, "Dr. New", "Cardiology", 200.0,
                                   "new@clinic.com", "01033333333", hash, true, 0.0, 0)));
    EXPECT_TRUE(docRepo.add(Doctor(4, "Dr. Inactive", "Cardiology", 600.0,
                                   "off@clinic.com", "01044444444", hash, false, 4.9, 50)));

    EXPECT_TRUE(schedRepo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(2, 1, "Sunday", "10:00", "14:00", 5, false)));
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(3, 1, "Friday", "", "", 0, true)));
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(4, 2, "Friday", "", "", 0, true)));

    DoctorDiscoveryService service(specRepo, docRepo, &schedRepo);
    const auto doctors = service.getDoctorsBySpecialityId(1);
    EXPECT_EQ(doctors.size(), 3u);

    EXPECT_TRUE(doctors[0].isAvailable);
    EXPECT_EQ(doctors[0].workingSchedules.size(), 2u);
    EXPECT_EQ(doctors[0].availabilitySummary,
              "Sunday 10:00-14:00 (max 5), Monday 09:00-17:00 (max 10)");
    EXPECT_EQ(DoctorDiscoveryService::formatRating(doctors[0].rating, doctors[0].reviewCount),
              "4.7/5.0 (15 reviews)");

    EXPECT_FALSE(doctors[1].isAvailable);
    EXPECT_EQ(doctors[1].availabilitySummary, "Unavailable (All days off)");
    EXPECT_EQ(DoctorDiscoveryService::formatRating(doctors[1].rating, doctors[1].reviewCount),
              "5.0/5.0 (1 review)");

    EXPECT_FALSE(doctors[2].isAvailable);
    EXPECT_EQ(doctors[2].availabilitySummary, "No schedule set");
    EXPECT_EQ(DoctorDiscoveryService::formatRating(doctors[2].rating, doctors[2].reviewCount),
              "N/A (0 reviews)");

    DoctorDiscoveryService noScheduleService(specRepo, docRepo, nullptr);
    const auto noSchedDocs = noScheduleService.getDoctorsBySpecialityId(1);
    EXPECT_EQ(noSchedDocs[0].availabilitySummary, "Schedule unavailable");
    EXPECT_FALSE(noSchedDocs[0].isAvailable);
}

void testPatientPortalBrowseFlow() {
    TempDirGuard temp;
    CsvSpecialityRepository specRepo((temp.dir / "specialities.csv").string());
    CsvDoctorRepository docRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository schedRepo((temp.dir / "schedules.csv").string());
    const std::string hash = PasswordHasher::hashPassword("Doctor123!");

    EXPECT_TRUE(specRepo.add(Speciality(1, "Cardiology", true, "Heart and blood vessels.")));
    EXPECT_TRUE(specRepo.add(Speciality(2, "Dermatology", true, "Skin, hair, and nails.")));
    EXPECT_TRUE(specRepo.add(Speciality(3, "InactiveSpec", false, "Must not appear.")));

    EXPECT_TRUE(docRepo.add(Doctor(1, "Dr. Sara Ali", "Cardiology", 500.0,
                                   "sara@clinic.com", "01011111111", hash, true, 4.7, 15)));
    EXPECT_TRUE(docRepo.add(Doctor(2, "Dr. Omar", "Cardiology", 350.0,
                                   "omar@clinic.com", "01022222222", hash, true, 5.0, 1)));
    EXPECT_TRUE(docRepo.add(Doctor(3, "Dr. Inactive", "Cardiology", 450.0,
                                   "inact@clinic.com", "01033333333", hash, false, 4.8, 30)));

    EXPECT_TRUE(schedRepo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(2, 1, "Sunday", "10:00", "14:00", 5, false)));
    EXPECT_TRUE(schedRepo.add(DoctorSchedule(3, 2, "Friday", "", "", 0, true)));

    std::istringstream input(
        "bad\n"  // Invalid dashboard choice
        "1\n"    // Browse Specialities & Doctors
        "9\n"    // Out-of-range speciality
        "abc\n"  // Non-numeric speciality
        "1\n"    // Cardiology (AC2)
        "0\n"    // Back from Cardiology doctor list
        "2\n"    // Dermatology (AC3: No doctors)
        "0\n"    // Back
        "0\n"    // Logout
    );
    std::ostringstream output;

    PatientPortal portal(patientUser(), specRepo, docRepo, &schedRepo, input, output);
    portal.run();

    const std::string out = output.str();
    EXPECT_CONTAINS(out, "Cardiology (2 doctors)");
    EXPECT_CONTAINS(out, "Heart and blood vessels.");
    EXPECT_CONTAINS(out, "Dermatology (0 doctors)");
    EXPECT_CONTAINS(out, "Skin, hair, and nails.");
    EXPECT_NOT_CONTAINS(out, "InactiveSpec");

    EXPECT_CONTAINS(out, "Dr. Sara Ali");
    EXPECT_CONTAINS(out, "500.00 EGP");
    EXPECT_CONTAINS(out, "4.7/5.0 (15 reviews)");
    EXPECT_CONTAINS(out, "Sunday 10:00-14:00 (max 5), Monday 09:00-17:00 (max 10)");

    EXPECT_CONTAINS(out, "Dr. Omar");
    EXPECT_CONTAINS(out, "350.00 EGP");
    EXPECT_CONTAINS(out, "5.0/5.0 (1 review)");
    EXPECT_CONTAINS(out, "Unavailable (All days off)");
    EXPECT_NOT_CONTAINS(out, "Dr. Inactive");

    EXPECT_CONTAINS(out, "No doctors");
    EXPECT_CONTAINS(out, "[INVALID]");
    EXPECT_CONTAINS(out, "Logged out successfully.");
}

void testEmptySpecialitiesAndEofSafety() {
    TempDirGuard temp;
    CsvSpecialityRepository specRepo((temp.dir / "specialities.csv").string());
    CsvDoctorRepository docRepo((temp.dir / "doctors.csv").string());
    CsvScheduleRepository schedRepo((temp.dir / "schedules.csv").string());

    {
        std::istringstream input("1\n0\n");
        std::ostringstream output;
        PatientPortal portal(patientUser(), specRepo, docRepo, &schedRepo, input, output);
        portal.run();
        EXPECT_CONTAINS(output.str(), "No specialities available.");
    }

    EXPECT_TRUE(specRepo.add(Speciality(1, "InactiveOnly", false, "Hidden")));
    {
        std::istringstream input("1\n0\n");
        std::ostringstream output;
        PatientPortal portal(patientUser(), specRepo, docRepo, &schedRepo, input, output);
        portal.run();
        EXPECT_CONTAINS(output.str(), "No specialities available.");
    }

    {
        std::istringstream eofIn("");
        std::ostringstream eofOut;
        PatientPortal portal(patientUser(), specRepo, docRepo, &schedRepo, eofIn, eofOut);
        portal.run();
    }

    EXPECT_TRUE(specRepo.add(Speciality(2, "Pediatrics", true, "Child care.")));
    {
        std::istringstream eofIn("1\n");
        std::ostringstream eofOut;
        PatientPortal portal(patientUser(), specRepo, docRepo, &schedRepo, eofIn, eofOut);
        portal.run();
    }
}

} // namespace

int main() {
    runTest("Legacy & extended CSV persistence (description, rating, reviewCount)",
            testLegacyAndExtendedCsvPersistence);
    runTest("Discovery counts, case-insensitive matching, and inactive filtering",
            testDiscoveryCountsAndFiltering);
    runTest("Doctor listing info and schedule availability states",
            testDoctorInfoAndAvailabilityStates);
    runTest("PatientPortal end-to-end browse flow (AC1, AC2, AC3)",
            testPatientPortalBrowseFlow);
    runTest("Empty specialities and EOF safety",
            testEmptySpecialitiesAndEofSafety);

    std::cout << "\nPassed " << g_tests_passed << "/" << g_tests_run
              << " patient browse test suites.\n";
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
