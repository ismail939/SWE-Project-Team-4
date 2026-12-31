#pragma once
#include "models/Speciality.h"
#include <optional>
#include <vector>

class ISpecialityRepository {
public:
    virtual ~ISpecialityRepository() = default;
    virtual std::vector<Speciality> getAll() const = 0;
    virtual std::optional<Speciality> getById(int id) const = 0;
    virtual int nextId() const = 0;
    virtual bool add(const Speciality& speciality) = 0;
    virtual bool update(const Speciality& speciality) = 0;
};
