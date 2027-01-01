#include "services/SpecialityService.h"
#include <algorithm>
#include <cctype>

SpecialityService::SpecialityService(ISpecialityRepository& repo)
    : repo_(repo) {}

std::string SpecialityService::trimText(const std::string& str) {
    std::size_t start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    std::size_t end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

std::string SpecialityService::normalize(const std::string& str) {
    std::string trimmed = trimText(str);
    std::transform(trimmed.begin(), trimmed.end(), trimmed.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return trimmed;
}

bool SpecialityService::isDuplicate(const std::string& normalizedName, int excludeId) const {
    for (const auto& s : repo_.getAll()) {
        if (s.getId() != excludeId && normalize(s.getName()) == normalizedName) {
            return true;
        }
    }
    return false;
}

bool SpecialityService::addSpeciality(const std::string& name, std::string& errorMessage) {
    return addSpeciality(name, "", errorMessage);
}

bool SpecialityService::addSpeciality(
    const std::string& name,
    const std::string& description,
    std::string& errorMessage
) {
    std::string norm = normalize(name);
    if (norm.empty()) {
        errorMessage = "Speciality name cannot be empty.";
        return false;
    }
    if (name.find(',') != std::string::npos) {
        errorMessage = "Speciality name cannot contain commas.";
        return false;
    }
    if (isDuplicate(norm)) {
        errorMessage = "Speciality already exists.";
        return false;
    }

    int newId = repo_.nextId();
    Speciality spec(newId, trimText(name), true, trimText(description));
    if (!repo_.add(spec)) {
        errorMessage = "Failed to save speciality.";
        return false;
    }
    errorMessage.clear();
    return true;
}

bool SpecialityService::renameSpeciality(int id, const std::string& newName, std::string& errorMessage) {
    auto existing = repo_.getById(id);
    if (!existing) {
        errorMessage = "Speciality not found.";
        return false;
    }

    std::string norm = normalize(newName);
    if (norm.empty()) {
        errorMessage = "Speciality name cannot be empty.";
        return false;
    }
    if (newName.find(',') != std::string::npos) {
        errorMessage = "Speciality name cannot contain commas.";
        return false;
    }
    if (isDuplicate(norm, id)) {
        errorMessage = "Another speciality already uses this name.";
        return false;
    }

    existing->setName(trimText(newName));
    if (!repo_.update(*existing)) {
        errorMessage = "Failed to update speciality.";
        return false;
    }
    errorMessage.clear();
    return true;
}

bool SpecialityService::updateDescription(
    int id,
    const std::string& description,
    std::string& errorMessage
) {
    auto existing = repo_.getById(id);
    if (!existing) {
        errorMessage = "Speciality not found.";
        return false;
    }

    existing->setDescription(trimText(description));
    if (!repo_.update(*existing)) {
        errorMessage = "Failed to update speciality description.";
        return false;
    }
    errorMessage.clear();
    return true;
}

bool SpecialityService::deactivateSpeciality(int id, std::string& errorMessage) {
    auto existing = repo_.getById(id);
    if (!existing) {
        errorMessage = "Speciality not found.";
        return false;
    }
    if (!existing->isActive()) {
        errorMessage = "Speciality is already inactive.";
        return false;
    }

    existing->setActive(false);
    if (!repo_.update(*existing)) {
        errorMessage = "Failed to deactivate speciality.";
        return false;
    }
    errorMessage.clear();
    return true;
}

std::vector<Speciality> SpecialityService::getAllSpecialities() const {
    return repo_.getAll();
}

std::vector<Speciality> SpecialityService::getActiveSpecialities() const {
    std::vector<Speciality> active;
    for (const auto& s : repo_.getAll()) {
        if (s.isActive()) active.push_back(s);
    }
    return active;
}