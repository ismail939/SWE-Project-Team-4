#pragma once

#include "repositories/IDoctorRepository.h"
#include "repositories/IScheduleRepository.h"
#include "repositories/ISpecialityRepository.h"
#include "services/DoctorDiscoveryService.h"
#include "utils/PortalTypes.h"

#include <cstddef>
#include <functional>
#include <iostream>
#include <istream>
#include <ostream>
#include <string>
#include <vector>

struct ReservationSelection {
    int doctorId = 0;
    std::string doctorName;
    std::string speciality;
    double consultationFee = 0.0;
    std::string dayOfWeek;
    std::string startTime;
    std::string endTime;
    int bookedPatients = 0;
    int maxPatients = 0;
    int remainingCapacity = 0;
};

class ReservationService;

class PatientPortal {
public:
    using ReservationCallback = std::function<void(const ReservationSelection&)>;

    PatientPortal(
        const SessionUser& patient,
        ISpecialityRepository& specialityRepository,
        IDoctorRepository& doctorRepository,
        IScheduleRepository* scheduleRepository = nullptr,
        std::istream& in = std::cin,
        std::ostream& out = std::cout,
        DoctorDiscoveryService::BookedCountProvider bookedCountProvider = {},
        ReservationCallback onOpenReservation = {}
    );

    void run();
    void setReservationService(ReservationService* reservationService);

private:
    const SessionUser& patient_;
    std::istream& in_;
    std::ostream& out_;
    DoctorDiscoveryService discoveryService_;
    ReservationCallback onOpenReservation_;
    ReservationService* reservationService_ = nullptr;

    void renderMenu() const;
    void browseSpecialities();
    void displaySpecialities(const std::vector<SpecialitySummary>& specialities) const;
    void browseDoctorsForSpeciality(const SpecialitySummary& speciality);
    void displayDoctorsForSpeciality(
        const SpecialitySummary& speciality,
        const std::vector<DoctorListing>& doctors
    ) const;
    void viewDoctorWeeklySchedule(int doctorId);
    void displayWeeklySchedule(
        const DoctorWeeklySchedule& weekly,
        std::vector<std::size_t>& outBookableDayIndices
    ) const;
    void showReservationConfirmation(int doctorId, const std::string& dayOfWeek);
};