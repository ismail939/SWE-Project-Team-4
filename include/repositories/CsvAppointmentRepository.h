#pragma once

#include "repositories/IAppointmentRepository.h"
#include <string>
#include <vector>

class CsvAppointmentRepository : public IAppointmentRepository {
public:
    explicit CsvAppointmentRepository(std::string filePath);

    bool add(const Appointment& appointment) override;
    bool update(const Appointment& appointment) override;
    std::optional<Appointment> findById(const std::string& appointmentId) const override;
    std::vector<Appointment> findAll() const override;
    std::vector<Appointment> findByScheduleAndDate(int scheduleId,
                                                   const std::string& appointmentDate) const override;
    std::vector<Appointment> findByPatientId(int patientId) const override;

private:
    std::string filePath_;

    std::vector<Appointment> readAllInternal() const;
    bool writeAllInternal(const std::vector<Appointment>& appointments) const;
};
