// models.h - Domain classes from the UML class diagram:
//   User <|-- Driver, Administrator
//   ChargingStationManager 1 --> * ChargingStation
//   ReservationQueue 1 *-- 0..* QueueEntry   (composition)
//   ChargingSession, Transaction
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "mocks.h"
#include "sha256.h"
#include "util.h"

class ChargingSystem;  // business-logic facade (system.h)

// ============================================================================ enums
enum class UserRole { DRIVER, ADMINISTRATOR };
enum class StationStatus { AVAILABLE, OCCUPIED, RESERVED, MAINTENANCE };

std::string toString(StationStatus s);
bool parseStationStatus(const std::string& text, StationStatus& out);

// ============================================================================ Users
class User {
public:
    User(std::string id, std::string email, std::string passwordHash, UserRole role)
        : id_(std::move(id)), email_(std::move(email)), passwordHash_(std::move(passwordHash)), role_(role) {}
    virtual ~User() = default;

    // NFR-2: only the SHA-256 hash is ever stored; compare hashes, never plain text.
    bool authenticate(const std::string& inputPassword) const { return sha256(inputPassword) == passwordHash_; }
    virtual void showDashboard() const = 0;

    const std::string& id() const { return id_; }
    const std::string& email() const { return email_; }
    const std::string& passwordHash() const { return passwordHash_; }
    UserRole role() const { return role_; }

    void attach(ChargingSystem* sys) { sys_ = sys; }

    // "Console alert buffer": pushed to the user, displayed the next time they are at a menu.
    void addNotification(const std::string& msg) { notifications_.push_back(msg); }
    std::vector<std::string> takeNotifications() {
        std::vector<std::string> out;
        out.swap(notifications_);
        return out;
    }
    const std::vector<std::string>& pendingNotifications() const { return notifications_; }
    void setNotifications(std::vector<std::string> n) { notifications_ = std::move(n); }

protected:
    std::string id_, email_, passwordHash_;
    UserRole role_;
    ChargingSystem* sys_ = nullptr;
    std::vector<std::string> notifications_;
};

class Driver : public User {
public:
    Driver(std::string id, std::string email, std::string passwordHash, std::string licensePlate,
           std::string savedPaymentToken = "")
        : User(std::move(id), std::move(email), std::move(passwordHash), UserRole::DRIVER),
          licensePlate(std::move(licensePlate)), savedPaymentToken(std::move(savedPaymentToken)) {}

    std::string licensePlate;
    std::string savedPaymentToken;  // tokenized card only - never raw card data (NFR-1, FR-7)
    int manualBatteryPct = -1;      // last manually entered battery % (FR-2 fallback)

    bool joinQueue(const std::string& stationID);
    // Manual battery entry (1-99%). Returns false (and stores nothing) when out of bounds.
    bool inputBatteryPercent(int percentage);
    void showDashboard() const override;
};

class Administrator : public User {
public:
    Administrator(std::string id, std::string email, std::string passwordHash, std::string adminLevel)
        : User(std::move(id), std::move(email), std::move(passwordHash), UserRole::ADMINISTRATOR),
          adminLevel(std::move(adminLevel)) {}

    std::string adminLevel;  // e.g. STATION_MANAGER

    bool toggleStationStatus(const std::string& stationID, StationStatus newStatus);
    bool ejectDriver(const std::string& driverID);
    void generateWeeklyReport();
    void showDashboard() const override;
};

// ============================================================================ Queue
struct QueueEntry {
    std::string entryId;
    std::string driverId;
    int position = 0;
    DateTime joinedTime = 0;
    DateTime timerExpiry = 0;  // 0 = hold window has not started yet
    bool notifiedNext = false;

    // FR-5.4: true once the hold window has strictly elapsed (t > timerExpiry).
    bool checkExpired(DateTime currentTime) const { return timerExpiry != 0 && currentTime > timerExpiry; }
};

class ReservationQueue {
public:
    ReservationQueue() = default;
    ReservationQueue(const std::string& stationId, int capacity = 10)
        : queueId("q_" + stationId), stationId(stationId), maxCapacity(capacity) {}

    std::string queueId;
    std::string stationId;
    int maxCapacity = 10;
    std::vector<QueueEntry> entries;  // composition: the queue owns its entries (FIFO order)

    bool addDriver(const std::string& driverID);     // false if full or already queued
    bool removeDriver(const std::string& driverID);  // false if not present
    bool contains(const std::string& driverID) const { return positionOf(driverID) > 0; }
    int positionOf(const std::string& driverID) const;  // 1-based, 0 if absent
    int size() const { return static_cast<int>(entries.size()); }
    bool empty() const { return entries.empty(); }
    bool isFull() const { return size() >= maxCapacity; }

    // A-1: "***-1234"; duplicates inside the queue get "-1", "-2", ... appended.
    std::vector<std::string> getAnonymized() const;
    void setPlateLookup(std::function<std::string(const std::string&)> f) { plateLookup_ = std::move(f); }

    // Last 4 digits of the plate (falls back to last 4 characters when < 4 digits exist).
    static std::string maskPlate(const std::string& plate);
    static int& entryCounter() { static int c = 101; return c; }

private:
    void reindex();
    std::function<std::string(const std::string&)> plateLookup_;
};

// ============================================================================ Stations
class ChargingStation {
public:
    std::string stationId;
    std::string locationName;
    std::string directions;  // text directions used by "direct me to a station" (FR-1)
    std::string maintenanceNote;
    StationStatus status = StationStatus::AVAILABLE;
    double tariffRatePerKwh = 0.35;
    double powerKw = 50.0;
    bool ocppSupported = false;
    int holdTimeoutMinutes = 0;  // 0 = use the global default (per-station override, FR-5.4)

    void updateStatus(StationStatus s) { status = s; }
    void attachOCPP(MockOCPPSimulator* sim) { ocpp_ = sim; }

    // FR-2 / D-2: battery % from the charger via OCPP, or -1 => driver must enter it manually.
    int getBatteryTelem() const {
        if (!ocppSupported || !ocpp_) return -1;
        return ocpp_->readBatteryPercentage(stationId);
    }

private:
    MockOCPPSimulator* ocpp_ = nullptr;
};

class ChargingStationManager {
public:
    explicit ChargingStationManager(MockOCPPSimulator* sim = nullptr) : ocpp_(sim) {}

    void addStation(const ChargingStation& newStation);  // also creates its (empty) queue
    ChargingStation* findStation(const std::string& stationID);
    const ChargingStation* findStation(const std::string& stationID) const;
    ReservationQueue* findQueue(const std::string& stationID);
    const ReservationQueue* findQueue(const std::string& stationID) const;
    std::vector<ChargingStation>& stations() { return stations_; }
    const std::vector<ChargingStation>& stations() const { return stations_; }
    std::vector<ReservationQueue>& queues() { return queues_; }
    const std::vector<ReservationQueue>& queues() const { return queues_; }
    void clear() { stations_.clear(); queues_.clear(); }

private:
    MockOCPPSimulator* ocpp_;
    std::vector<ChargingStation> stations_;
    std::vector<ReservationQueue> queues_;
};

// ============================================================================ Session / Transaction
class ChargingSession {
public:
    std::string sessionId, driverId, stationId;
    std::string batterySource = "MANUAL";  // "OCPP" or "MANUAL"
    DateTime startTime = 0;
    int startPct = 0;
    int targetPct = 80;
    double batteryCapacityKwh = 60.0;
    double kwhDelivered = 0.0;
    double powerKw = 50.0;
    double tariffRate = 0.35;
    int waitMinutes = 0;

    // ---- FR-6: pre-charge estimates (computed from startPct -> target) ----
    double energyNeededKwh(int target) const { return (target - startPct) / 100.0 * batteryCapacityKwh; }
    double calculateEstimate(int targetPct) const { return util::round2(energyNeededKwh(targetPct) * tariffRate); }
    int estimatedMinutes(int target) const {
        return static_cast<int>(std::ceil(energyNeededKwh(target) / powerKw * 60.0 - 1e-9));
    }

    // ---- live progress ----
    void updateProgress(double addedKWh);  // clamps at the target
    double remainingKwh() const;
    bool targetReached() const { return remainingKwh() <= 1e-9; }
    double currentPct() const;
    double cost() const { return util::round2(kwhDelivered * tariffRate); }
    int minutesRemaining() const { return static_cast<int>(std::ceil(remainingKwh() / powerKw * 60.0 - 1e-9)); }
};

class Transaction {
public:
    std::string transactionId, sessionId, driverId, stationId, paymentToken;
    DateTime startTime = 0, endTime = 0;
    double kwhConsumed = 0.0;
    double totalAmount = 0.0;
    PaymentStatus paymentStatus = PaymentStatus::PENDING;
    int waitMinutes = 0;

    void attachGateway(MockPaymentGateway* gw) { gateway_ = gw; }

    // FR-4/FR-7: charges the token once. Returns false if already paid (no double charge),
    // if the amount does not match the bill, or if the gateway declines.
    bool processToken(const std::string& token, double amount);

private:
    MockPaymentGateway* gateway_ = nullptr;
};
