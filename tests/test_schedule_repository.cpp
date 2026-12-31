#include "models/DoctorSchedule.h"
#include "repositories/CsvScheduleRepository.h"
#include "repositories/IScheduleRepository.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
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

struct TempDirGuard {
    fs::path dir;

    TempDirGuard() {
        static std::atomic<unsigned long long> counter{0};
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = fs::temp_directory_path() /
              ("clinic_schedule_repo_test_" + std::to_string(now) + "_" +
               std::to_string(++counter));
        fs::create_directories(dir);
    }

    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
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

void testEmptyAndMissingRepository() {
    TempDirGuard temp;
    const fs::path missingCsv = temp.dir / "nested" / "schedules.csv";

    ICSVScheduleRepository repo(missingCsv.string());
    IScheduleRepository& iface = repo;

    EXPECT_TRUE(iface.getAll().empty());
    EXPECT_EQ(iface.nextId(), 1);
    EXPECT_FALSE(iface.getById(1).has_value());
    EXPECT_TRUE(iface.getByDoctorId(1).empty());
    EXPECT_FALSE(iface.getByDoctorAndDay(1, "Monday").has_value());
    EXPECT_FALSE(iface.remove(1));
    EXPECT_FALSE(fs::exists(missingCsv));

    const fs::path emptyCsv = temp.dir / "empty.csv";
    writeRawFile(emptyCsv, "");
    CsvScheduleRepository emptyRepo(emptyCsv.string());
    EXPECT_TRUE(emptyRepo.getAll().empty());
    EXPECT_EQ(emptyRepo.nextId(), 1);

    const fs::path headerOnlyCsv = temp.dir / "header_only.csv";
    writeRawFile(headerOnlyCsv, "scheduleId,doctorId,dayOfWeek,startTime,endTime,maxPatients,isOff\n");
    CsvScheduleRepository headerRepo(headerOnlyCsv.string());
    EXPECT_TRUE(headerRepo.getAll().empty());
    EXPECT_EQ(headerRepo.nextId(), 1);
}

void testAddPersistReloadAndCsvFormat() {
    TempDirGuard temp;
    const fs::path csv = temp.dir / "data" / "schedules.csv";
    const fs::path tmpFile = fs::path(csv.string() + ".tmp");

    {
        ICSVScheduleRepository repo(csv.string());
        IScheduleRepository& iface = repo;

        EXPECT_TRUE(iface.add(DoctorSchedule(iface.nextId(), 1, "  monday ", " 09:00 ", " 17:00 ", 10, false)));
        EXPECT_TRUE(iface.add(DoctorSchedule(iface.nextId(), 1, "Friday", "", "", 0, true)));
        EXPECT_EQ(iface.nextId(), 3);
        EXPECT_TRUE(fs::exists(csv));
        EXPECT_FALSE(fs::exists(tmpFile));
    }

    const std::string expectedCsv =
        "scheduleId,doctorId,dayOfWeek,startTime,endTime,maxPatients,isOff\n"
        "1,1,Monday,09:00,17:00,10,false\n"
        "2,1,Friday,,,0,true\n";
    EXPECT_EQ(readRawFile(csv), expectedCsv);

    CsvScheduleRepository reloaded(csv.string());
    const auto all = reloaded.getAll();
    EXPECT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].getScheduleId(), 1);
    EXPECT_EQ(all[0].getDoctorId(), 1);
    EXPECT_EQ(all[0].getDayOfWeek(), "Monday");
    EXPECT_EQ(all[0].getStartTime(), "09:00");
    EXPECT_EQ(all[0].getEndTime(), "17:00");
    EXPECT_EQ(all[0].getMaxPatients(), 10);
    EXPECT_FALSE(all[0].isOff());

    EXPECT_EQ(all[1].getScheduleId(), 2);
    EXPECT_EQ(all[1].getDayOfWeek(), "Friday");
    EXPECT_EQ(all[1].getStartTime(), "");
    EXPECT_EQ(all[1].getEndTime(), "");
    EXPECT_EQ(all[1].getMaxPatients(), 0);
    EXPECT_TRUE(all[1].isOff());
}

void testLookupsAndUpdates() {
    TempDirGuard temp;
    CsvScheduleRepository repo((temp.dir / "schedules.csv").string());

    EXPECT_TRUE(repo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_TRUE(repo.add(DoctorSchedule(2, 1, "Tuesday", "10:00", "14:00", 5, false)));
    EXPECT_TRUE(repo.add(DoctorSchedule(3, 2, "Monday", "12:00", "18:00", 8, false)));

    EXPECT_EQ(repo.getByDoctorId(1).size(), 2u);
    EXPECT_EQ(repo.getByDoctorId(2).size(), 1u);
    EXPECT_TRUE(repo.getByDoctorId(0).empty());
    EXPECT_TRUE(repo.getByDoctorId(99).empty());

    auto monday = repo.getByDoctorAndDay(1, "  MONDAY ");
    EXPECT_TRUE(monday.has_value());
    EXPECT_EQ(monday->getScheduleId(), 1);
    EXPECT_FALSE(repo.getByDoctorAndDay(1, "Sunday").has_value());
    EXPECT_FALSE(repo.getByDoctorAndDay(0, "Monday").has_value());

    // Reject colliding day with another schedule ID for same doctor.
    EXPECT_FALSE(repo.update(DoctorSchedule(1, 1, "tuesday", "09:00", "15:00", 6, false)));
    // Reject working day with zero capacity.
    EXPECT_FALSE(repo.update(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 0, false)));
    // Reject missing schedule ID.
    EXPECT_FALSE(repo.update(DoctorSchedule(99, 1, "Sunday", "09:00", "12:00", 4, false)));

    // Valid update toggling working day to Off.
    EXPECT_TRUE(repo.update(DoctorSchedule(1, 1, "Monday", "", "", 0, true)));
    auto updated = repo.getById(1);
    EXPECT_TRUE(updated.has_value());
    EXPECT_TRUE(updated->isOff());
    EXPECT_EQ(updated->getMaxPatients(), 0);
}

void testDeletePreservesCsvFormat() {
    TempDirGuard temp;
    const fs::path csv = temp.dir / "schedules.csv";
    CsvScheduleRepository repo(csv.string());

    EXPECT_TRUE(repo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_TRUE(repo.add(DoctorSchedule(2, 1, "Tuesday", "10:00", "14:00", 5, false)));
    EXPECT_TRUE(repo.add(DoctorSchedule(3, 1, "Friday", "", "", 0, true)));

    EXPECT_FALSE(repo.remove(0));
    EXPECT_FALSE(repo.remove(-1));
    EXPECT_FALSE(repo.remove(42));

    EXPECT_TRUE(repo.remove(2));
    EXPECT_FALSE(repo.remove(2));
    EXPECT_FALSE(repo.getById(2).has_value());

    const std::string afterMiddleDelete =
        "scheduleId,doctorId,dayOfWeek,startTime,endTime,maxPatients,isOff\n"
        "1,1,Monday,09:00,17:00,10,false\n"
        "3,1,Friday,,,0,true\n";
    EXPECT_EQ(readRawFile(csv), afterMiddleDelete);

    EXPECT_TRUE(repo.remove(1));
    EXPECT_TRUE(repo.remove(3));
    EXPECT_EQ(
        readRawFile(csv),
        "scheduleId,doctorId,dayOfWeek,startTime,endTime,maxPatients,isOff\n"
    );
    EXPECT_EQ(repo.nextId(), 1);
}

void testValidationAndDuplicates() {
    TempDirGuard temp;
    CsvScheduleRepository repo((temp.dir / "schedules.csv").string());

    // Invalid IDs and day names.
    EXPECT_FALSE(repo.add(DoctorSchedule(0, 1, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(-1, 1, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 0, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, -2, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "", "09:00", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Funday", "09:00", "17:00", 10, false)));

    // Working-day capacity and hour validation.
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 0, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", -3, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Monday", "", "", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Monday", "9:00", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Monday", "24:00", "25:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Monday", "09:60", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Monday", "17:00", "09:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Monday", "09:00", "09:00", 10, false)));

    // Off-day validation.
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Friday", "", "", -1, true)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Friday", "09:00", "", 0, true)));
    EXPECT_FALSE(repo.add(DoctorSchedule(1, 1, "Friday", "25:00", "26:00", 0, true)));
    EXPECT_TRUE(repo.add(DoctorSchedule(1, 1, "Friday", "09:00", "17:00", 10, true)));

    // Duplicate ID and duplicate (doctorId, dayOfWeek).
    EXPECT_TRUE(repo.add(DoctorSchedule(2, 1, "Monday", "09:00", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(2, 2, "Sunday", "09:00", "17:00", 10, false)));
    EXPECT_FALSE(repo.add(DoctorSchedule(3, 1, "MONDAY", "12:00", "15:00", 5, false)));

    // Same day for a different doctor is allowed.
    EXPECT_TRUE(repo.add(DoctorSchedule(3, 2, "Monday", "12:00", "15:00", 5, false)));
}

void testMalformedCsvAndIoFailures() {
    TempDirGuard temp;
    const fs::path csv = temp.dir / "malformed.csv";
    writeRawFile(
        csv,
        "\xEF\xBB\xBF"
        "scheduleId,doctorId,dayOfWeek,startTime,endTime,maxPatients,isOff\r\n"
        "1,1,sunday,08:00,12:00,6,0\r\n"
        "2,1,Friday,,,0,TRUE\r\n"
        "bad,1,Monday,09:00,17:00,10,false\r\n"
        "3,0,Monday,09:00,17:00,10,false\r\n"
        "4,1,NotADay,09:00,17:00,10,false\r\n"
        "5,1,Monday,17:00,09:00,10,false\r\n"
        "6,1,Monday,09:00,17:00,0,false\r\n"
        "7,1,Monday,09:00,17:00,-2,true\r\n"
        "8,1,Monday,09:00,17:00,10,maybe\r\n"
        "9,1,TooFew\r\n"
        "10,1,\"Unclosed quote tail\r\n"
    );

    CsvScheduleRepository repo(csv.string());
    const auto all = repo.getAll();
    EXPECT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].getScheduleId(), 1);
    EXPECT_EQ(all[0].getDayOfWeek(), "Sunday");
    EXPECT_FALSE(all[0].isOff());
    EXPECT_EQ(all[1].getScheduleId(), 2);
    EXPECT_EQ(all[1].getDayOfWeek(), "Friday");
    EXPECT_TRUE(all[1].isOff());
    EXPECT_EQ(repo.nextId(), 3);

    CsvScheduleRepository emptyPathRepo("");
    EXPECT_FALSE(emptyPathRepo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 10, false)));

    CsvScheduleRepository dirRepo(temp.dir.string());
    EXPECT_FALSE(dirRepo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 10, false)));

    const fs::path blocker = temp.dir / "not_a_dir";
    writeRawFile(blocker, "file");
    CsvScheduleRepository blockedParentRepo((blocker / "schedules.csv").string());
    EXPECT_FALSE(blockedParentRepo.add(DoctorSchedule(1, 1, "Monday", "09:00", "17:00", 10, false)));
}

} // namespace

int main() {
    runTest("Schedule repository empty and missing files", testEmptyAndMissingRepository);
    runTest("Schedule repository add, persist, reload, and CSV format", testAddPersistReloadAndCsvFormat);
    runTest("Schedule repository lookups and updates", testLookupsAndUpdates);
    runTest("Schedule repository delete preserves CSV format", testDeletePreservesCsvFormat);
    runTest("Schedule repository validation and duplicates", testValidationAndDuplicates);
    runTest("Schedule repository malformed CSV and I/O failures", testMalformedCsvAndIoFailures);

    std::cout << "\nPassed " << g_tests_passed << "/" << g_tests_run << " schedule repository test suites.\n";
    return (g_tests_passed == g_tests_run) ? 0 : 1;
}
