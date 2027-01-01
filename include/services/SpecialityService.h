#pragma once
#include "repositories/ISpecialityRepository.h"
#include <string>
#include <vector>

class SpecialityService {
public:
    explicit SpecialityService(ISpecialityRepository& repo);

    bool addSpeciality(const std::string& name, std::string& errorMessage);
    bool addSpeciality(const std::string& name, const std::string& description, std::string& errorMessage);
    bool renameSpeciality(int id, const std::string& newName, std::string& errorMessage);
    bool updateDescription(int id, const std::string& description, std::string& errorMessage);
    bool deactivateSpeciality(int id, std::string& errorMessage);

    std::vector<Speciality> getAllSpecialities() const;
    std::vector<Speciality> getActiveSpecialities() const;

private:
    ISpecialityRepository& repo_;
    static std::string trimText(const std::string& str);
    static std::string normalize(const std::string& str);
    bool isDuplicate(const std::string& normalizedName, int excludeId = -1) const;
};