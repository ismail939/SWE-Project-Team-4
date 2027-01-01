#pragma once

#include <string>
#include <utility>

class Doctor {
public:
    Doctor() = default;
    Doctor(int doctorId, std::string name, std::string speciality, double consultationFee)
        : doctorId_(doctorId),
          name_(std::move(name)),
          speciality_(std::move(speciality)),
          consultationFee_(consultationFee) {}
    Doctor(int doctorId, std::string name, std::string speciality,
           double consultationFee, std::string email, std::string phone,
           std::string passwordHash, bool active = true,
           double rating = 0.0, int reviewCount = 0)
        : doctorId_(doctorId),
          name_(std::move(name)),
          speciality_(std::move(speciality)),
          consultationFee_(consultationFee),
          email_(std::move(email)),
          phone_(std::move(phone)),
          passwordHash_(std::move(passwordHash)),
          active_(active),
          rating_(rating),
          reviewCount_(reviewCount) {}

    int getDoctorId() const { return doctorId_; }
    const std::string& getName() const { return name_; }
    const std::string& getSpeciality() const { return speciality_; }
    const std::string& getSpecialty() const { return speciality_; }
    double getConsultationFee() const { return consultationFee_; }
    const std::string& getEmail() const { return email_; }
    const std::string& getPhone() const { return phone_; }
    const std::string& getPasswordHash() const { return passwordHash_; }
    bool isActive() const { return active_; }
    double getRating() const { return rating_; }
    int getReviewCount() const { return reviewCount_; }

    void setName(std::string name) { name_ = std::move(name); }
    void setSpeciality(std::string speciality) { speciality_ = std::move(speciality); }
    void setSpecialty(std::string speciality) { setSpeciality(std::move(speciality)); }
    void setConsultationFee(double consultationFee) { consultationFee_ = consultationFee; }
    void setEmail(std::string email) { email_ = std::move(email); }
    void setPhone(std::string phone) { phone_ = std::move(phone); }
    void setPasswordHash(std::string passwordHash) { passwordHash_ = std::move(passwordHash); }
    void setActive(bool active) { active_ = active; }
    void deactivate() { active_ = false; }
    void activate() { active_ = true; }
    void setRating(double rating) { rating_ = rating; }
    void setReviewCount(int reviewCount) { reviewCount_ = reviewCount; }

private:
    int doctorId_ = 0;
    std::string name_;
    std::string speciality_;
    double consultationFee_ = 0.0;
    std::string email_;
    std::string phone_;
    std::string passwordHash_;
    bool active_ = true;
    double rating_ = 0.0;
    int reviewCount_ = 0;
};