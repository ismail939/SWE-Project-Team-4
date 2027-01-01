#include "repositories/CsvDoctorRepository.h"
#include "services/RegistrationValidator.h"
#include "utils/CsvUtils.h"

#include <algorithm>
#include <cctype>
#include <cmath>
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
        std::size_t pos = 0;
        id = std::stoi(value, &pos);
        return pos == value.size() && id > 0;
    } catch (...) {
        return false;
    }
}

bool parseNonNegativeInt(const std::string& raw, int& outValue) {
    const std::string value = trim(raw);
    if (value.empty()) return false;
    for (unsigned char ch : value) {
        if (!std::isdigit(ch)) return false;
    }
    try {
        std::size_t pos = 0;
        outValue = std::stoi(value, &pos);
        return pos == value.size() && outValue >= 0;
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
        return pos == value.size() && std::isfinite(fee) && fee >= 0.0;
    } catch (...) {
        return false;
    }
}

bool parseRating(const std::string& raw, double& rating) {
    const std::string value = trim(raw);
    if (value.empty()) return false;
    try {
        std::size_t pos = 0;
        rating = std::stod(value, &pos);
        if (pos != value.size() || !std::isfinite(rating) ||
            rating < 0.0 || rating > 5.0) {
            return false;
        }
        if (rating == 0.0) rating = 0.0;
        return true;
    } catch (...) {
        return false;
    }
}

bool isValidDoctor(const Doctor& doctor) {
    return doctor.getDoctorId() > 0 &&
           !trim(doctor.getName()).empty() &&
           !trim(doctor.getSpeciality()).empty() &&
           std::isfinite(doctor.getConsultationFee()) && doctor.getConsultationFee() >= 0.0 &&
           std::isfinite(doctor.getRating()) && doctor.getRating() >= 0.0 && doctor.getRating() <= 5.0 &&
           doctor.getReviewCount() >= 0 &&
           !trim(doctor.getEmail()).empty() &&
           !trim(doctor.getPhone()).empty() &&
           !trim(doctor.getPasswordHash()).empty();
}

bool saveAll(const std::string& filePath, const std::vector<Doctor>& doctors) {
    if (filePath.empty()) return false;
    std::filesystem::path target(filePath);
    std::error_code ec;
    if (std::filesystem::is_directory(target, ec)) return false;

    const std::filesystem::path parentDir = target.parent_path();
    if (!parentDir.empty()) {
        std::filesystem::create_directories(parentDir, ec);
        if (ec) return false;
    }

    const std::filesystem::path temp(filePath + ".tmp");
    {
        std::ofstream out(temp, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out << "doctorId,name,speciality,consultationFee,email,phone,passwordHash,active,rating,reviewCount\n";
        for (const auto& doctor : doctors) {
            std::ostringstream fee;
            fee << std::fixed << std::setprecision(2) << doctor.getConsultationFee();
            std::ostringstream rating;
            rating << std::fixed << std::setprecision(2)
                   << (doctor.getRating() == 0.0 ? 0.0 : doctor.getRating());
            out << CsvUtils::formatRow({
                std::to_string(doctor.getDoctorId()),
                doctor.getName(),
                doctor.getSpeciality(),
                fee.str(),
                doctor.getEmail(),
                doctor.getPhone(),
                doctor.getPasswordHash(),
                doctor.isActive() ? "1" : "0",
                rating.str(),
                std::to_string(doctor.getReviewCount())
            }) << '\n';
        }
        out.flush();
        const bool flushOk = static_cast<bool>(out);
        out.close();
        if (!flushOk || out.fail()) {
            std::error_code removeEc;
            std::filesystem::remove(temp, removeEc);
            return false;
        }
    }
    std::filesystem::rename(temp, target, ec);
    if (ec) {
        std::error_code removeEc;
        std::filesystem::remove(temp, removeEc);
        return false;
    }
    return true;
}

} // namespace

CsvDoctorRepository::CsvDoctorRepository(std::string filePath)
    : filePath_(std::move(filePath)) {}

std::vector<Doctor> CsvDoctorRepository::getAll() const {
    std::vector<Doctor> doctors;
    if (filePath_.empty()) return doctors;

    std::error_code ec;
    if (std::filesystem::is_directory(filePath_, ec)) return doctors;

    std::ifstream in(filePath_, std::ios::in | std::ios::binary);
    if (!in.is_open()) return doctors;

    const auto records = CsvUtils::parseRecords(in);
    for (std::size_t i = 0; i < records.size(); ++i) {
        const auto& row = records[i];
        if (i == 0 && !row.empty() && trim(row[0]) == "doctorId") continue;
        if (row.size() != 4 && row.size() != 8 && row.size() != 10) continue;

        int id = 0;
        double fee = 0.0;
        if (!parseId(row[0], id) || !parseFee(row[3], fee)) continue;

        if (row.size() == 4) {
            doctors.emplace_back(id, row[1], row[2], fee);
        } else if (row.size() == 8) {
            bool active = trim(row[7]) != "0";
            doctors.emplace_back(id, row[1], row[2], fee,
                                 row[4], row[5], row[6], active);
        } else {
            double rating = 0.0;
            int reviewCount = 0;
            if (!parseRating(row[8], rating) || !parseNonNegativeInt(row[9], reviewCount)) {
                continue;
            }
            bool active = trim(row[7]) != "0";
            doctors.emplace_back(id, row[1], row[2], fee,
                                 row[4], row[5], row[6], active,
                                 rating, reviewCount);
        }
    }
    return doctors;
}

std::optional<Doctor> CsvDoctorRepository::getById(int doctorId) const {
    if (doctorId <= 0) return std::nullopt;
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
    if (!isValidDoctor(doctor)) {
        return false;
    }
    auto doctors = getAll();
    const std::string normalizedEmail = RegistrationValidator::normalizeEmail(doctor.getEmail());
    const std::string normalizedPhone = RegistrationValidator::normalizePhone(doctor.getPhone());
    for (const auto& existing : doctors) {
        if (existing.getDoctorId() == doctor.getDoctorId()) return false;
        if (RegistrationValidator::normalizeEmail(existing.getEmail()) == normalizedEmail) return false;
        if (RegistrationValidator::normalizePhone(existing.getPhone()) == normalizedPhone) return false;
    }
    doctors.push_back(doctor);
    return saveAll(filePath_, doctors);
}

bool CsvDoctorRepository::update(const Doctor& doctor) {
    if (!isValidDoctor(doctor)) {
        return false;
    }
    auto doctors = getAll();
    const std::string normalizedEmail = RegistrationValidator::normalizeEmail(doctor.getEmail());
    const std::string normalizedPhone = RegistrationValidator::normalizePhone(doctor.getPhone());
    bool found = false;
    for (auto& existing : doctors) {
        if (existing.getDoctorId() == doctor.getDoctorId()) {
            for (const auto& other : doctors) {
                if (other.getDoctorId() == doctor.getDoctorId()) continue;
                if (RegistrationValidator::normalizeEmail(other.getEmail()) == normalizedEmail) return false;
                if (RegistrationValidator::normalizePhone(other.getPhone()) == normalizedPhone) return false;
            }
            existing = doctor;
            found = true;
            break;
        }
    }
    return found && saveAll(filePath_, doctors);
}