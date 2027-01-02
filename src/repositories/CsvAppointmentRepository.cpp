#include "repositories/CsvAppointmentRepository.h"

#include <fstream>
#include <sstream>

namespace {
constexpr const char* kHeader =
    "appointment_id,schedule_id,doctor_id,patient_id,appointment_date,status,hold_expires_at_epoch";

std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> parts;
    std::stringstream ss(line);
    std::string item;
    while (std::getline(ss, item, ',')) {
        parts.push_back(item);
    }
    return parts;
}
} // namespace

CsvAppointmentRepository::CsvAppointmentRepository(std::string filePath)
    : filePath_(std::move(filePath)) {}

std::vector<Appointment> CsvAppointmentRepository::readAllInternal() const {
    std::vector<Appointment> result;
    std::ifstream in(filePath_);
    if (!in.is_open()) {
        return result;
    }

    std::string line;
    bool isFirstLine = true;
    while (std::getline(in, line)) {
        if (line.empty()) {
            continue;
        }
        if (isFirstLine) {
            isFirstLine = false;
            if (line.rfind("appointment_id,", 0) == 0) {
                continue;
            }
        }

        auto cols = splitCsvLine(line);
        if (cols.size() < 7) {
            continue;
        }

        Appointment appt;
        appt.setAppointmentId(cols[0]);
        appt.setScheduleId(std::stoi(cols[1]));
        appt.setDoctorId(std::stoi(cols[2]));
        appt.setPatientId(std::stoi(cols[3]));
        appt.setAppointmentDate(cols[4]);
        appt.setStatus(cols[5]);
        appt.setHoldExpiresAtEpoch(std::stoll(cols[6]));
        result.push_back(std::move(appt));
    }
    return result;
}

bool CsvAppointmentRepository::writeAllInternal(const std::vector<Appointment>& appointments) const {
    std::ofstream out(filePath_, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }

    out << kHeader << "\n";
    for (const auto& appt : appointments) {
        out << appt.getAppointmentId() << ","
            << appt.getScheduleId() << ","
            << appt.getDoctorId() << ","
            << appt.getPatientId() << ","
            << appt.getAppointmentDate() << ","
            << appt.getStatus() << ","
            << appt.getHoldExpiresAtEpoch() << "\n";
    }
    return out.good();
}

bool CsvAppointmentRepository::add(const Appointment& appointment) {
    auto all = readAllInternal();
    for (const auto& existing : all) {
        if (existing.getAppointmentId() == appointment.getAppointmentId()) {
            return false;
        }
    }
    all.push_back(appointment);
    return writeAllInternal(all);
}

bool CsvAppointmentRepository::update(const Appointment& appointment) {
    auto all = readAllInternal();
    bool found = false;
    for (auto& existing : all) {
        if (existing.getAppointmentId() == appointment.getAppointmentId()) {
            existing = appointment;
            found = true;
            break;
        }
    }
    if (!found) {
        return false;
    }
    return writeAllInternal(all);
}

std::optional<Appointment> CsvAppointmentRepository::findById(const std::string& appointmentId) const {
    auto all = readAllInternal();
    for (const auto& appt : all) {
        if (appt.getAppointmentId() == appointmentId) {
            return appt;
        }
    }
    return std::nullopt;
}

std::vector<Appointment> CsvAppointmentRepository::findAll() const {
    return readAllInternal();
}

std::vector<Appointment> CsvAppointmentRepository::findByScheduleAndDate(
    int scheduleId,
    const std::string& appointmentDate) const {
    std::vector<Appointment> matches;
    for (const auto& appt : readAllInternal()) {
        if (appt.getScheduleId() == scheduleId && appt.getAppointmentDate() == appointmentDate) {
            matches.push_back(appt);
        }
    }
    return matches;
}

std::vector<Appointment> CsvAppointmentRepository::findByPatientId(int patientId) const {
    std::vector<Appointment> matches;
    for (const auto& appt : readAllInternal()) {
        if (appt.getPatientId() == patientId) {
            matches.push_back(appt);
        }
    }
    return matches;
}
