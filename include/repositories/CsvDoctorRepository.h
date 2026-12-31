#pragma once

#include "repositories/IDoctorRepository.h"
#include <string>

class CsvDoctorRepository : public IDoctorRepository {
public:
    explicit CsvDoctorRepository(std::string filePath = "data/doctors.csv");

    bool add(const Doctor& doctor) override;
    bool update(const Doctor& doctor) override;
    std::optional<Doctor> getById(int doctorId) const override;
    std::vector<Doctor> getAll() const override;
    int nextId() const override;

private:
    std::string filePath_;
};
