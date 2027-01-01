#pragma once

#include "repositories/IScheduleRepository.h"
#include <string>

class CsvScheduleRepository : public IScheduleRepository {
public:
    explicit CsvScheduleRepository(std::string filePath = "data/schedules.csv");

    bool add(const DoctorSchedule& schedule) override;
    bool update(const DoctorSchedule& schedule) override;
    bool remove(int scheduleId) override;
    std::optional<DoctorSchedule> getById(int scheduleId) const override;
    std::vector<DoctorSchedule> getAll() const override;
    int nextId() const override;

    const std::string& getFilePath() const { return filePath_; }

private:
    std::string filePath_;
};

// Compatibility aliases matching the task specification and CsvPatientRepository.h style.
using ICSVScheduleRepository = CsvScheduleRepository;
using CSVScheduleRepository = CsvScheduleRepository;
