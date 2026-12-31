#include "repositories/CsvDoctorRepository.h"
#include "services/RegistrationValidator.h"
#include "utils/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace {

std::string trim(const std::string& value) {
    auto first = std::find_if(value.begin(), value.end(),
                              [](unsigned char ch) { return !std::isspace(ch); });
    if (first == value.end()) return "";
    auto last = std::find_if(value.rbegin(), value.rend(),
                             [](unsigned char ch) { return !std::isspace(ch); }).base();
    return std::string(first, last);
}

bool parseId(const std::string& raw, int& id) {
    const std::string value = trim(raw);
    if (value.empty()) return false;
    for (unsigned char ch : value) {
        if (!std::isdigit(ch)) return false;
    }
    try {
        id = std::stoi(value);
        return id > 0;
    } catch (...) {
        return false;
    }
}

bool parseFee(const std::string& raw, double& fee) {
    const std::string value = trim(raw);
    if (value.empty()) return false;
    try {
        std::size_t pos = 0;
        fee = std::stod(value, &pos);
        return pos == value.size() && fee >= 0.0;
    } catch (...) {
        return false;
    }
}

bool saveAll(const std::string& filePath, const std::vector<Doctor>& doctors) {
    if (filePath.empty()) return false;
    std::filesystem::path target(filePath);
    std::error_code ec;
    std::filesystem::create_directories(target.parent_path(), ec);
    if (ec) return false;

    const std::filesystem::path temp(filePath + ".tmp");
    {
        std::ofstream out(temp, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out << "doctorId,name,speciality,consultationFee,email,phone,passwordHash,active\n";
        for (const auto& doctor : doctors) {
            std::ostringstream fee;
            fee << std::fixed << std::setprecision(2) << doctor.getConsultationFee();
            out << CsvUtils::formatRow({
                std::to_string(doctor.getDoctorId()),
                doctor.getName(),
                doctor.getSpeciality(),
                fee.str(),
                doctor.getEmail(),
                doctor.getPhone(),
                doctor.getPasswordHash(),
                doctor.isActive() ? "1" : "0"
            }) << '\n';
        }
        out.flush();
        if (!out) return false;
    }
    std::filesystem::rename(temp, target, ec);
    if (ec) {
        std::filesystem::remove(temp, ec);
        return false;
    }
    return true;
}

} // namespace

CsvDoctorRepository::CsvDoctorRepository(std::string filePath)
    : filePath_(std::move(filePath)) {}

std::vector<Doctor> CsvDoctorRepository::getAll() const {
    std::vector<Doctor> doctors;
    std::ifstream in(filePath_, std::ios::in | std::ios::binary);
    if (!in.is_open()) return doctors;

    const auto records = CsvUtils::parseRecords(in);
    for (std::size_t i = 0; i < records.size(); ++i) {
        const auto& row = records[i];
        if (i == 0 && !row.empty() && trim(row[0]) == "doctorId") continue;
        if (row.size() != 4 && row.size() != 8) continue;

        int id = 0;
        double fee = 0.0;
        if (parseId(row[0], id) && parseFee(row[3], fee)) {
            if (row.size() == 4) {
                doctors.emplace_back(id, row[1], row[2], fee);
            } else {
                bool active = trim(row[7]) != "0";
                doctors.emplace_back(id, row[1], row[2], fee,
                                    row[4], row[5], row[6], active);
            }
        }
    }
    return doctors;
}

std::optional<Doctor> CsvDoctorRepository::getById(int doctorId) const {
    for (const auto& doctor : getAll()) {
        if (doctor.getDoctorId() == doctorId) return doctor;
    }
    return std::nullopt;
}

int CsvDoctorRepository::nextId() const {
    int maxId = 0;
    for (const auto& doctor : getAll()) {
        maxId = std::max(maxId, doctor.getDoctorId());
    }
    return maxId + 1;
}

bool CsvDoctorRepository::add(const Doctor& doctor) {
    if (doctor.getDoctorId() <= 0 || trim(doctor.getName()).empty() ||
        trim(doctor.getSpeciality()).empty() || doctor.getConsultationFee() < 0.0 ||
        trim(doctor.getEmail()).empty() || trim(doctor.getPhone()).empty() ||
        trim(doctor.getPasswordHash()).empty()) {
        return false;
    }
    auto doctors = getAll();
    if (getById(doctor.getDoctorId()).has_value()) return false;
    for (const auto& existing : doctors) {
        if (RegistrationValidator::normalizeEmail(existing.getEmail()) ==
            RegistrationValidator::normalizeEmail(doctor.getEmail())) return false;
        if (RegistrationValidator::normalizePhone(existing.getPhone()) ==
            RegistrationValidator::normalizePhone(doctor.getPhone())) return false;
    }
    doctors.push_back(doctor);
    return saveAll(filePath_, doctors);
}

bool CsvDoctorRepository::update(const Doctor& doctor) {
    if (doctor.getDoctorId() <= 0 || trim(doctor.getName()).empty() ||
        trim(doctor.getSpeciality()).empty() || doctor.getConsultationFee() < 0.0 ||
        trim(doctor.getEmail()).empty() || trim(doctor.getPhone()).empty() ||
        trim(doctor.getPasswordHash()).empty()) {
        return false;
    }
    auto doctors = getAll();
    bool found = false;
    for (auto& existing : doctors) {
        if (existing.getDoctorId() == doctor.getDoctorId()) {
            for (const auto& other : doctors) {
                if (other.getDoctorId() == doctor.getDoctorId()) continue;
                if (RegistrationValidator::normalizeEmail(other.getEmail()) ==
                    RegistrationValidator::normalizeEmail(doctor.getEmail())) return false;
                if (RegistrationValidator::normalizePhone(other.getPhone()) ==
                    RegistrationValidator::normalizePhone(doctor.getPhone())) return false;
            }
            existing = doctor;
            found = true;
            break;
        }
    }
    return found && saveAll(filePath_, doctors);
}
