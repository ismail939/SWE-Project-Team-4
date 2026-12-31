#pragma once
#include "repositories/IPatientRepository.h"
#include <string>

class CsvPatientRepository : public IPatientRepository {
public:
    explicit CsvPatientRepository(std::string filePath = "data/patients.csv");

    bool add(const Patient& patient) override;
    std::optional<Patient> getById(int userId) const override;
    std::optional<Patient> getByEmail(const std::string& email) const override;
    std::optional<Patient> getByPhone(const std::string& phone) const override;
    std::vector<Patient> getAll() const override;
    int nextId() const override;

    const std::string& getFilePath() const { return filePath_; }

private:
    std::string filePath_;
};

using CSVPatientRepository = CsvPatientRepository;
