#include "models.h"

#include <algorithm>
#include <map>

// ============================================================================ enums
std::string toString(StationStatus s) {
    switch (s) {
        case StationStatus::AVAILABLE: return "AVAILABLE";
        case StationStatus::OCCUPIED: return "OCCUPIED";
        case StationStatus::RESERVED: return "RESERVED";
        case StationStatus::MAINTENANCE: return "MAINTENANCE";
    }
    return "AVAILABLE";
}

bool parseStationStatus(const std::string& text, StationStatus& out) {
    const std::string t = util::upper(text);
    if (t == "AVAILABLE") out = StationStatus::AVAILABLE;
    else if (t == "OCCUPIED") out = StationStatus::OCCUPIED;
    else if (t == "RESERVED") out = StationStatus::RESERVED;
    else if (t == "MAINTENANCE") out = StationStatus::MAINTENANCE;
    else return false;
    return true;
}

// ============================================================================ ReservationQueue
void ReservationQueue::reindex() {
    for (size_t i = 0; i < entries.size(); ++i) entries[i].position = static_cast<int>(i) + 1;
}

int ReservationQueue::positionOf(const std::string& driverID) const {
    for (size_t i = 0; i < entries.size(); ++i)
        if (entries[i].driverId == driverID) return static_cast<int>(i) + 1;
    return 0;
}

bool ReservationQueue::addDriver(const std::string& driverID) {
    if (isFull() || contains(driverID)) return false;
    QueueEntry e;
    e.entryId = "qent_" + std::to_string(entryCounter()++);
    e.driverId = driverID;
    e.joinedTime = Clock::now();
    entries.push_back(e);
    reindex();
    return true;
}

bool ReservationQueue::removeDriver(const std::string& driverID) {
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].driverId == driverID) {
            entries.erase(entries.begin() + static_cast<long>(i));
            reindex();
            return true;
        }
    }
    return false;
}

std::string ReservationQueue::maskPlate(const std::string& plate) {
    std::string digits, alnum;
    for (char c : plate) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            alnum += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            if (std::isdigit(static_cast<unsigned char>(c))) digits += c;
        }
    }
    if (digits.size() >= 4) return digits.substr(digits.size() - 4);
    if (alnum.size() >= 4) return alnum.substr(alnum.size() - 4);
    return alnum.empty() ? "????" : alnum;
}

std::vector<std::string> ReservationQueue::getAnonymized() const {
    std::vector<std::string> tails;
    std::map<std::string, int> counts;
    for (const auto& e : entries) {
        std::string source = plateLookup_ ? plateLookup_(e.driverId) : e.driverId;
        std::string tail = maskPlate(source);
        tails.push_back(tail);
        counts[tail]++;
    }
    std::vector<std::string> out;
    std::map<std::string, int> seen;
    for (const auto& tail : tails) {
        std::string label = "***-" + tail;
        if (counts[tail] > 1) label += "-" + std::to_string(++seen[tail]);  // collision suffix
        out.push_back(label);
    }
    return out;
}

// ============================================================================ ChargingStationManager
void ChargingStationManager::addStation(const ChargingStation& newStation) {
    stations_.push_back(newStation);
    stations_.back().attachOCPP(ocpp_);
    if (ocpp_) ocpp_->registerStation(newStation.stationId, newStation.ocppSupported);
    if (!findQueue(newStation.stationId)) queues_.emplace_back(newStation.stationId);
}

ChargingStation* ChargingStationManager::findStation(const std::string& id) {
    const std::string key = util::lower(id);
    for (auto& s : stations_)
        if (util::lower(s.stationId) == key) return &s;
    return nullptr;
}
const ChargingStation* ChargingStationManager::findStation(const std::string& id) const {
    const std::string key = util::lower(id);
    for (const auto& s : stations_)
        if (util::lower(s.stationId) == key) return &s;
    return nullptr;
}
ReservationQueue* ChargingStationManager::findQueue(const std::string& id) {
    const std::string key = util::lower(id);
    for (auto& q : queues_)
        if (util::lower(q.stationId) == key) return &q;
    return nullptr;
}
const ReservationQueue* ChargingStationManager::findQueue(const std::string& id) const {
    const std::string key = util::lower(id);
    for (const auto& q : queues_)
        if (util::lower(q.stationId) == key) return &q;
    return nullptr;
}

// ============================================================================ ChargingSession
double ChargingSession::remainingKwh() const {
    double rem = energyNeededKwh(targetPct) - kwhDelivered;
    return rem > 0.0 ? rem : 0.0;
}

void ChargingSession::updateProgress(double addedKWh) {
    if (addedKWh <= 0.0) return;
    kwhDelivered += std::min(addedKWh, remainingKwh());  // never charge past the target
}

double ChargingSession::currentPct() const {
    double pct = startPct + kwhDelivered / batteryCapacityKwh * 100.0;
    return pct > 100.0 ? 100.0 : pct;
}

// ============================================================================ Transaction
bool Transaction::processToken(const std::string& token, double amount) {
    if (paymentStatus == PaymentStatus::COMPLETED) return false;  // charged once per transaction
    if (!gateway_ || token.empty()) return false;
    if (std::fabs(amount - totalAmount) > 0.005) return false;     // must match the bill
    PaymentStatus result = gateway_->processCharge(token, amount);
    paymentStatus = result;
    if (result == PaymentStatus::COMPLETED) {
        paymentToken = token;
        return true;
    }
    return false;
}
