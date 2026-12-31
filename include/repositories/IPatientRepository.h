#pragma once
#include "models/Patient.h"
#include <optional>
#include <string>
#include <vector>

class IPatientRepository {
public:
    virtual ~IPatientRepository() = default;

    virtual bool add(const Patient& patient) = 0;
    virtual std::optional<Patient> getById(int userId) const = 0;
    virtual std::optional<Patient> getByEmail(const std::string& email) const = 0;
    virtual std::optional<Patient> getByPhone(const std::string& phone) const = 0;
    virtual std::vector<Patient> getAll() const = 0;
    virtual int nextId() const = 0;
};
