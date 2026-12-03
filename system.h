// system.h - ChargingSystem: the application's business-logic facade.
// The CLI (cli.cpp) only talks to this class; all rules from the requirements live here.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "mocks.h"
#include "models.h"

struct Result {
    bool ok = false;
    std::string message;
    std::string id;  // optional payload (e.g. new transaction id)
};

class ChargingSystem {
public:
    ChargingSystem();
    ChargingSystem(const ChargingSystem&) = delete;
    ChargingSystem& operator=(const ChargingSystem&) = delete;

    // ------------------------------------------------------------ state (persisted by DataSaver)
    std::string dataDir = "data";
    std::vector<std::unique_ptr<User>> users;
    MockPaymentGateway gateway;
    MockOCPPSimulator ocpp;
    ChargingStationManager stations;
    std::vector<ChargingSession> sessions;  // active sessions only
    std::vector<Transaction> transactions;
    int defaultTimeoutMinutes = 10;  // FR-5.4 global default

    // id counters (initialised from the loaded data)
    int nextSessionNum = 501;
    int nextTxNum = 9001;
    int nextUserNum = 1;

    // ------------------------------------------------------------ accounts (NFR-2, NFR-3)
    User* findUserById(const std::string& id);
    User* findUserByEmail(const std::string& email);
    Driver* findDriver(const std::string& id);
    Result registerDriver(const std::string& email, const std::string& password, const std::string& plate);
    User* login(const std::string& email, const std::string& password, UserRole expectedRole);

    // ------------------------------------------------------------ queue + reservations (FR-3, FR-5.4, FR-9)
    Result joinQueue(const std::string& driverId, const std::string& stationId);
    Result leaveQueue(const std::string& driverId);
    ReservationQueue* queueOfDriver(const std::string& driverId);
    int holdMinutesFor(const ChargingStation& st) const;
    void tick();                      // expire holds, promote queue heads, send "you're next" alerts
    void advanceTime(int minutes);    // simulated time passing (charging progresses, holds age)

    // ------------------------------------------------------------ charging (FR-2, FR-6)
    ChargingSession* sessionOfDriver(const std::string& driverId);
    ChargingSession* sessionAtStation(const std::string& stationId);
    Result canStartSession(const std::string& driverId, const std::string& stationId);
    int prepareTelemetry(const std::string& stationId);  // OCPP reading, or -1 => manual entry
    Result startSession(const std::string& driverId, const std::string& stationId, int currentPct, int targetPct,
                        bool fromOcpp);
    Result finishSession(const std::string& driverId);  // ends charging, creates the Transaction

    // ------------------------------------------------------------ payment (FR-4, FR-7)
    Transaction* findTransaction(const std::string& id);
    Result payTransaction(const std::string& driverId, const std::string& txId, const std::string& token);
    std::string buildReceipt(const Transaction& tx) const;
    std::vector<Transaction*> outstandingFor(const std::string& driverId);

    // ------------------------------------------------------------ admin (FR-5.x, FR-8, A-4)
    Result setStationMaintenance(const std::string& stationId, const std::string& note);
    Result reopenStation(const std::string& stationId);
    Result ejectDriver(const std::string& adminId, const std::string& driverId);
    Result setStationTimeout(const std::string& stationId, int minutes);  // 0 => back to default
    Result setDefaultTimeout(int minutes);
    std::string buildWeeklyReport() const;
    Result exportWeeklyReport();

    // ------------------------------------------------------------ housekeeping
    void wireUp();  // attach users/mocks/lookups and reconcile station states after loading
    void notify(const std::string& userId, const std::string& message);

private:
    void promoteHead(ChargingStation& st, ReservationQueue& q);
    bool removeFromQueue(ReservationQueue& q, const std::string& driverId);  // frees a held spot if needed
};
