#pragma once
#include "repositories/ISpecialityRepository.h"
#include <string>

class CsvSpecialityRepository : public ISpecialityRepository {
public:
    explicit CsvSpecialityRepository(std::string filePath = "data/specialities.csv");

    std::vector<Speciality> getAll() const override;
    std::optional<Speciality> getById(int id) const override;
    int nextId() const override;
    bool add(const Speciality& speciality) override;
    bool update(const Speciality& speciality) override;

private:
    std::string filePath_;
    bool saveAll(const std::vector<Speciality>& items) const;
};
