#pragma once

#include "models/Doctor.h"
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <vector>

class IDoctorRepository {
public:
    virtual ~IDoctorRepository() = default;
    virtual bool add(const Doctor& doctor) = 0;
    virtual bool update(const Doctor& doctor) = 0;
    virtual std::optional<Doctor> getById(int doctorId) const = 0;
    virtual std::vector<Doctor> getAll() const = 0;
    virtual int nextId() const = 0;
    virtual std::vector<Doctor> getActive() const {
        std::vector<Doctor> active;
        for (const auto& doctor : getAll()) {
            if (doctor.isActive()) active.push_back(doctor);
        }
        return active;
    }
    virtual std::vector<Doctor> getBySpeciality(const std::string& speciality) const {
        std::vector<Doctor> matches;
        std::string target = speciality;
        std::transform(target.begin(), target.end(), target.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        for (const auto& doctor : getAll()) {
            std::string doctorSpeciality = doctor.getSpeciality();
            std::transform(doctorSpeciality.begin(), doctorSpeciality.end(),
                           doctorSpeciality.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (doctor.isActive() &&
                doctorSpeciality == target) {
                matches.push_back(doctor);
            }
        }
        return matches;
    }
    virtual std::vector<Doctor> getBySpecialty(const std::string& speciality) const {
        return getBySpeciality(speciality);
    }
};
