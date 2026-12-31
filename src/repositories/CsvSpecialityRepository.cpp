#include "repositories/CsvSpecialityRepository.h"
#include "utils/CsvUtils.h"
#include <fstream>
#include <algorithm>

CsvSpecialityRepository::CsvSpecialityRepository(std::string filePath)
    : filePath_(std::move(filePath)) {}

std::vector<Speciality> CsvSpecialityRepository::getAll() const {
    std::vector<Speciality> result;
    std::ifstream file(filePath_);
    if (!file) return result;

    const auto rows = CsvUtils::parseRecords(file);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (i == 0 && rows[i].size() >= 1 && rows[i][0] == "Id") continue;
        if (rows[i].size() < 3) continue;
        int id = std::stoi(rows[i][0]);
        std::string name = rows[i][1];
        bool active = (rows[i][2] == "true" || rows[i][2] == "1");
        result.emplace_back(id, name, active);
    }
    return result;
}

std::optional<Speciality> CsvSpecialityRepository::getById(int id) const {
    for (const auto& s : getAll()) {
        if (s.getId() == id) return s;
    }
    return std::nullopt;
}

int CsvSpecialityRepository::nextId() const {
    int maxId = 0;
    for (const auto& s : getAll()) {
        if (s.getId() > maxId) maxId = s.getId();
    }
    return maxId + 1;
}

bool CsvSpecialityRepository::add(const Speciality& speciality) {
    auto all = getAll();
    all.push_back(speciality);
    return saveAll(all);
}

bool CsvSpecialityRepository::update(const Speciality& speciality) {
    auto all = getAll();
    bool found = false;
    for (auto& s : all) {
        if (s.getId() == speciality.getId()) {
            s = speciality;
            found = true;
            break;
        }
    }
    return found && saveAll(all);
}

bool CsvSpecialityRepository::saveAll(const std::vector<Speciality>& items) const {
    std::ofstream file(filePath_, std::ios::trunc);
    if (!file) return false;

    file << "Id,Name,IsActive\n";
    for (const auto& s : items) {
        file << s.getId() << "," << s.getName() << ","
             << (s.isActive() ? "true" : "false") << "\n";
    }
    return true;
}
