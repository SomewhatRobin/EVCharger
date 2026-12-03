#include "system.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

using namespace util;

namespace {
Result fail(const std::string& msg) {
    Result r;
    r.ok = false;
    r.message = msg;
    return r;
}
Result success(const std::string& msg, const std::string& id = "") {
    Result r;
    r.ok = true;
    r.message = msg;
    r.id = id;
    return r;
}
int numericSuffix(const std::string& id) {
    size_t us = id.find_last_of('_');
    if (us == std::string::npos) return 0;
    std::string tail = id.substr(us + 1);
    return isDigits(tail) && tail.size() < 9 ? std::stoi(tail) : 0;
}
bool validEmail(const std::string& e) {
    size_t at = e.find('@');
    if (at == std::string::npos || at == 0 || at != e.rfind('@')) return false;
    size_t dot = e.find('.', at);
    return dot != std::string::npos && dot > at + 1 && dot + 1 < e.size() && e.find(' ') == std::string::npos;
}
}  // namespace

ChargingSystem::ChargingSystem() : gateway(0.0), stations(&ocpp) {}

// ============================================================================ housekeeping
void ChargingSystem::notify(const std::string& userId, const std::string& message) {
    if (User* u = findUserById(userId)) u->addNotification("[" + fmtClock(Clock::now()) + "] " + message);
}

void ChargingSystem::wireUp() {
    for (auto& u : users) u->attach(this);
    for (auto& tx : transactions) tx.attachGateway(&gateway);

    // Queue plate lookup (A-1 anonymization needs the plate behind each driver id).
    for (auto& q : stations.queues()) {
        q.setPlateLookup([this](const std::string& driverId) -> std::string {
            Driver* d = findDriver(driverId);
            return d ? d->licensePlate : driverId;
        });
        // drop queue entries of accounts that no longer exist
        std::vector<std::string> ghosts;
        for (const auto& e : q.entries)
            if (!findDriver(e.driverId)) ghosts.push_back(e.driverId);
        for (const auto& g : ghosts) q.removeDriver(g);
    }

    // Reconcile station states with active sessions so nothing is stuck after a restart.
    for (auto it = sessions.begin(); it != sessions.end();) {
        if (!stations.findStation(it->stationId)) it = sessions.erase(it);
        else ++it;
    }
    for (auto& st : stations.stations()) {
        ChargingSession* s = sessionAtStation(st.stationId);
        if (s) {
            st.updateStatus(StationStatus::OCCUPIED);
            if (st.ocppSupported) ocpp.setBatteryLevel(st.stationId, static_cast<int>(std::lround(s->currentPct())));
        } else if (st.status == StationStatus::OCCUPIED) {
            st.updateStatus(StationStatus::AVAILABLE);
        }
    }

    // id counters
    int maxSess = 500, maxTx = 9000, maxUser = 0, maxEntry = 100;
    for (const auto& s : sessions) maxSess = std::max(maxSess, numericSuffix(s.sessionId));
    for (const auto& t : transactions) {
        maxTx = std::max(maxTx, numericSuffix(t.transactionId));
        maxSess = std::max(maxSess, numericSuffix(t.sessionId));
    }
    for (const auto& u : users) maxUser = std::max(maxUser, numericSuffix(u->id()));
    for (const auto& q : stations.queues())
        for (const auto& e : q.entries) maxEntry = std::max(maxEntry, numericSuffix(e.entryId));
    nextSessionNum = maxSess + 1;
    nextTxNum = maxTx + 1;
    nextUserNum = maxUser + 1;
    ReservationQueue::entryCounter() = std::max(ReservationQueue::entryCounter(), maxEntry + 1);

    tick();
}

// ============================================================================ accounts
User* ChargingSystem::findUserById(const std::string& id) {
    for (auto& u : users)
        if (u->id() == id) return u.get();
    return nullptr;
}
User* ChargingSystem::findUserByEmail(const std::string& email) {
    const std::string key = lower(trim(email));
    for (auto& u : users)
        if (lower(u->email()) == key) return u.get();
    return nullptr;
}
Driver* ChargingSystem::findDriver(const std::string& id) { return dynamic_cast<Driver*>(findUserById(id)); }

Result ChargingSystem::registerDriver(const std::string& emailIn, const std::string& password,
                                      const std::string& plateIn) {
    const std::string email = lower(trim(emailIn));
    if (!validEmail(email)) return fail("Please enter a valid email address.");
    if (findUserByEmail(email)) return fail("An account with that email already exists.");
    if (password.size() < 6) return fail("Password must be at least 6 characters.");

    std::string plate;
    for (char c : plateIn)
        if (std::isalnum(static_cast<unsigned char>(c))) plate += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (plate.size() < 2 || plate.size() > 8) return fail("License plate must be 2-8 letters/digits.");

    char idbuf[32];
    std::snprintf(idbuf, sizeof(idbuf), "usr_drv_%03d", nextUserNum++);
    auto d = std::make_unique<Driver>(idbuf, email, sha256(password), plate);  // NFR-2: store hash only
    d->attach(this);
    std::string id = d->id();
    users.push_back(std::move(d));
    return success("Account created.", id);
}

User* ChargingSystem::login(const std::string& email, const std::string& password, UserRole expectedRole) {
    User* u = findUserByEmail(email);
    if (!u || u->role() != expectedRole) return nullptr;
    return u->authenticate(password) ? u : nullptr;
}

// ============================================================================ queue + reservations
int ChargingSystem::holdMinutesFor(const ChargingStation& st) const {
    return st.holdTimeoutMinutes > 0 ? st.holdTimeoutMinutes : defaultTimeoutMinutes;
}

ReservationQueue* ChargingSystem::queueOfDriver(const std::string& driverId) {
    for (auto& q : stations.queues())
        if (q.contains(driverId)) return &q;
    return nullptr;
}

ChargingSession* ChargingSystem::sessionOfDriver(const std::string& driverId) {
    for (auto& s : sessions)
        if (s.driverId == driverId) return &s;
    return nullptr;
}
ChargingSession* ChargingSystem::sessionAtStation(const std::string& stationId) {
    const std::string key = lower(stationId);
    for (auto& s : sessions)
        if (lower(s.stationId) == key) return &s;
    return nullptr;
}

void ChargingSystem::promoteHead(ChargingStation& st, ReservationQueue& q) {
    QueueEntry& head = q.entries.front();
    const int mins = holdMinutesFor(st);
    head.timerExpiry = Clock::now() + static_cast<DateTime>(mins) * 60;
    head.notifiedNext = true;
    st.updateStatus(StationStatus::RESERVED);
    notify(head.driverId, "Your spot is ready! " + st.stationId + " (" + st.locationName +
                              ") is held for you. Start charging within " + std::to_string(mins) + " minutes (by " +
                              fmtClock(head.timerExpiry) + ") or the hold expires.");
}

// Removes a driver and, if they were holding a reserved spot, frees that spot.
bool ChargingSystem::removeFromQueue(ReservationQueue& q, const std::string& driverId) {
    const bool wasHead = q.positionOf(driverId) == 1;
    if (!q.removeDriver(driverId)) return false;
    ChargingStation* st = stations.findStation(q.stationId);
    if (st && wasHead && st->status == StationStatus::RESERVED) st->updateStatus(StationStatus::AVAILABLE);
    return true;
}

void ChargingSystem::tick() {
    const DateTime now = Clock::now();
    for (auto& q : stations.queues()) {
        ChargingStation* st = stations.findStation(q.stationId);
        if (!st) continue;

        // 1. FR-5.4: expire an unclaimed hold and pass the spot on.
        if (st->status == StationStatus::RESERVED && !q.empty() && q.entries.front().checkExpired(now)) {
            const QueueEntry expired = q.entries.front();
            q.removeDriver(expired.driverId);
            st->updateStatus(StationStatus::AVAILABLE);
            notify(expired.driverId, "Your reservation at " + st->stationId + " expired after " +
                                         std::to_string(holdMinutesFor(*st)) +
                                         " minutes without starting a session and was released to the next driver.");
        }
        // 2. Inconsistent states
        if (st->status == StationStatus::RESERVED && q.empty()) st->updateStatus(StationStatus::AVAILABLE);
        if (st->status == StationStatus::RESERVED && !q.empty() && q.entries.front().timerExpiry == 0)
            q.entries.front().timerExpiry = now + static_cast<DateTime>(holdMinutesFor(*st)) * 60;

        // 3. Free station + waiting driver => start the hold window for the head of the queue.
        if (st->status == StationStatus::AVAILABLE && !q.empty()) promoteHead(*st, q);

        // 4. "You're next" alert while the station is still busy (FR: notify when next in line).
        if (st->status == StationStatus::OCCUPIED && !q.empty() && !q.entries.front().notifiedNext) {
            q.entries.front().notifiedNext = true;
            notify(q.entries.front().driverId,
                   "You're next in line at " + st->stationId + " (" + st->locationName +
                       "). The spot will be held for you for " + std::to_string(holdMinutesFor(*st)) +
                       " minutes as soon as it frees up.");
        }
    }
}

Result ChargingSystem::joinQueue(const std::string& driverId, const std::string& stationId) {
    tick();
    Driver* d = findDriver(driverId);
    if (!d) return fail("Unknown driver account.");
    ChargingStation* st = stations.findStation(stationId);
    if (!st) return fail("Station '" + stationId + "' does not exist.");
    if (st->status == StationStatus::MAINTENANCE)
        return fail("Station " + st->stationId + " is under maintenance and cannot accept reservations or queue entries.");
    if (sessionOfDriver(driverId)) return fail("You are currently charging. Finish your session before joining a queue.");
    if (ReservationQueue* existing = queueOfDriver(driverId))
        return fail("You are already in the queue at " + existing->stationId + ". Leave it first to join another.");
    ReservationQueue* q = stations.findQueue(st->stationId);
    if (!q) return fail("No queue exists for that station.");
    if (q->isFull())
        return fail("The queue for " + st->stationId + " is full (" + std::to_string(q->maxCapacity) + " drivers max).");

    q->addDriver(driverId);
    tick();  // may immediately start the hold window if the station is free

    const int pos = q->positionOf(driverId);
    std::ostringstream msg;
    msg << "You joined the queue for " << st->stationId << " (" << st->locationName << ").\n";
    if (pos == 1 && st->status == StationStatus::RESERVED) {
        msg << "  Position 1 - the spot is held for you now. Start charging within " << holdMinutesFor(*st)
            << " minutes.";
    } else if (pos == 1) {
        msg << "  Position 1 - you're next in line. Vehicles waiting ahead of you: 0.";
    } else {
        msg << "  Your position: " << pos << ". Vehicles waiting ahead of you: " << (pos - 1) << ".";
    }
    return success(msg.str());
}

Result ChargingSystem::leaveQueue(const std::string& driverId) {
    ReservationQueue* q = queueOfDriver(driverId);
    if (!q) return fail("You are not in any queue.");
    const std::string sid = q->stationId;
    removeFromQueue(*q, driverId);
    tick();
    return success("You left the queue for " + sid + ".");
}

void ChargingSystem::advanceTime(int minutes) {
    if (minutes <= 0) return;
    Clock::advanceSeconds(static_cast<long>(minutes) * 60);
    for (auto& s : sessions) {
        const bool before = s.targetReached();
        s.updateProgress(s.powerKw * minutes / 60.0);
        if (ocpp.supportsOCPP(s.stationId))
            ocpp.setBatteryLevel(s.stationId, static_cast<int>(std::lround(s.currentPct())));
        if (!before && s.targetReached())
            notify(s.driverId, "Your vehicle reached its " + std::to_string(s.targetPct) + "% target at " +
                                   s.stationId + ". Please finish your session and pay so the spot can be freed.");
    }
    tick();
}

// ============================================================================ charging
Result ChargingSystem::canStartSession(const std::string& driverId, const std::string& stationId) {
    tick();
    if (!findDriver(driverId)) return fail("Unknown driver account.");
    ChargingStation* st = stations.findStation(stationId);
    if (!st) return fail("Station '" + stationId + "' does not exist.");
    if (sessionOfDriver(driverId)) return fail("You already have an active charging session.");

    ReservationQueue* q = stations.findQueue(st->stationId);
    ReservationQueue* mine = queueOfDriver(driverId);
    if (mine && mine != q)
        return fail("You are queued at " + mine->stationId + ". Leave that queue before charging elsewhere.");

    switch (st->status) {
        case StationStatus::MAINTENANCE: return fail("Station " + st->stationId + " is under maintenance.");
        case StationStatus::OCCUPIED:
            return fail("Station " + st->stationId + " is in use. Join its queue to be notified when it frees up.");
        case StationStatus::RESERVED:
            if (!q || q->empty() || q->entries.front().driverId != driverId)
                return fail("Station " + st->stationId + " is reserved for another driver. Join its queue instead.");
            return success("Reserved spot ready.");
        case StationStatus::AVAILABLE:
            if (q && !q->empty()) return fail("Other drivers are queued for this station.");
            return success("Station available.");
    }
    return fail("Station unavailable.");
}

int ChargingSystem::prepareTelemetry(const std::string& stationId) {
    ChargingStation* st = stations.findStation(stationId);
    if (!st || !st->ocppSupported) return -1;
    if (ocpp.readBatteryPercentage(st->stationId) == -1) {
        // Emulate a car being connected with a random state of charge (10-60%).
        static std::mt19937 rng(std::random_device{}());
        ocpp.plugInVehicle(st->stationId, std::uniform_int_distribution<int>(10, 60)(rng));
    }
    return st->getBatteryTelem();
}

Result ChargingSystem::startSession(const std::string& driverId, const std::string& stationId, int currentPct,
                                    int targetPct, bool fromOcpp) {
    Result can = canStartSession(driverId, stationId);
    if (!can.ok) return can;
    if (currentPct < 1 || currentPct > 99) return fail("Current battery must be between 1% and 99%.");
    if (targetPct <= currentPct || targetPct > 100)
        return fail("Target battery must be higher than the current level and at most 100%.");

    ChargingStation* st = stations.findStation(stationId);
    ReservationQueue* q = stations.findQueue(st->stationId);

    ChargingSession s;
    s.sessionId = "sess_" + std::to_string(nextSessionNum++);
    s.driverId = driverId;
    s.stationId = st->stationId;
    s.startTime = Clock::now();
    s.startPct = currentPct;
    s.targetPct = targetPct;
    s.powerKw = st->powerKw;
    s.tariffRate = st->tariffRatePerKwh;
    s.batterySource = fromOcpp ? "OCPP" : "MANUAL";
    if (q && q->contains(driverId)) {
        const QueueEntry& e = q->entries[static_cast<size_t>(q->positionOf(driverId) - 1)];
        s.waitMinutes = static_cast<int>((Clock::now() - e.joinedTime + 30) / 60);
        q->removeDriver(driverId);
    }
    sessions.push_back(s);
    st->updateStatus(StationStatus::OCCUPIED);
    if (st->ocppSupported) ocpp.setBatteryLevel(st->stationId, currentPct);
    tick();  // next driver in line gets a "you're next" alert
    return success("Charging started.", s.sessionId);
}

Result ChargingSystem::finishSession(const std::string& driverId) {
    ChargingSession* s = sessionOfDriver(driverId);
    if (!s) return fail("You have no active charging session.");

    Transaction tx;
    tx.transactionId = "tx_" + std::to_string(nextTxNum++);
    tx.sessionId = s->sessionId;
    tx.driverId = s->driverId;
    tx.stationId = s->stationId;
    tx.startTime = s->startTime;
    tx.endTime = Clock::now();
    tx.kwhConsumed = std::round(s->kwhDelivered * 1000.0) / 1000.0;
    tx.totalAmount = round2(tx.kwhConsumed * s->tariffRate);
    tx.waitMinutes = s->waitMinutes;
    tx.attachGateway(&gateway);
    if (tx.totalAmount <= 0.0) tx.paymentStatus = PaymentStatus::COMPLETED;  // nothing to bill
    const std::string stationId = s->stationId;
    const std::string txId = tx.transactionId;
    transactions.push_back(tx);

    sessions.erase(std::remove_if(sessions.begin(), sessions.end(),
                                  [&](const ChargingSession& x) { return x.driverId == driverId; }),
                   sessions.end());
    ocpp.unplugVehicle(stationId);
    if (ChargingStation* st = stations.findStation(stationId))
        if (st->status == StationStatus::OCCUPIED) st->updateStatus(StationStatus::AVAILABLE);
    tick();  // station is free again: promote the next driver in line
    return success("Charging session ended.", txId);
}

// ============================================================================ payment
Transaction* ChargingSystem::findTransaction(const std::string& id) {
    for (auto& t : transactions)
        if (t.transactionId == id) return &t;
    return nullptr;
}

std::vector<Transaction*> ChargingSystem::outstandingFor(const std::string& driverId) {
    std::vector<Transaction*> out;
    for (auto& t : transactions)
        if (t.driverId == driverId && t.paymentStatus != PaymentStatus::COMPLETED) out.push_back(&t);
    return out;
}

Result ChargingSystem::payTransaction(const std::string& driverId, const std::string& txId, const std::string& token) {
    Transaction* tx = findTransaction(txId);
    if (!tx || tx->driverId != driverId) return fail("Transaction not found.");
    if (tx->paymentStatus == PaymentStatus::COMPLETED)
        return fail("Transaction " + txId + " is already paid. You will not be charged twice.");
    if (!tx->processToken(token, tx->totalAmount))
        return fail("Payment was declined by the card processor. No money was taken.");
    return success("Payment of " + money(tx->totalAmount) + " approved.", txId);
}

std::string ChargingSystem::buildReceipt(const Transaction& tx) const {
    std::ostringstream o;
    const ChargingStation* st = stations.findStation(tx.stationId);
    o << "  +------------------------------------------------+\n"
      << "  |               DIGITAL RECEIPT                  |\n"
      << "  +------------------------------------------------+\n"
      << "    Transaction : " << tx.transactionId << "\n"
      << "    Session     : " << tx.sessionId << "\n"
      << "    Station     : " << tx.stationId << (st ? " (" + st->locationName + ")" : "") << "\n"
      << "    Start       : " << fmtDateTime(tx.startTime) << "\n"
      << "    End         : " << fmtDateTime(tx.endTime) << "\n"
      << "    Energy      : " << fixed(tx.kwhConsumed, 2) << " kWh\n"
      << "    Total       : " << money(tx.totalAmount) << "\n"
      << "    Paid with   : "
      << (tx.paymentToken.empty() ? std::string("n/a") : MockPaymentGateway::describeToken(tx.paymentToken)) << "\n"
      << "    Status      : " << toString(tx.paymentStatus) << "\n"
      << "  +------------------------------------------------+\n";
    return o.str();
}

// ============================================================================ admin
Result ChargingSystem::setStationMaintenance(const std::string& stationId, const std::string& note) {
    tick();
    ChargingStation* st = stations.findStation(stationId);
    if (!st) return fail("Station '" + stationId + "' does not exist.");
    if (st->status == StationStatus::MAINTENANCE) return fail("Station " + st->stationId + " is already in maintenance.");
    if (st->status == StationStatus::OCCUPIED)
        return fail("Station " + st->stationId + " is charging a vehicle. Wait for the session to end first.");

    if (st->status == StationStatus::RESERVED) {
        ReservationQueue* q = stations.findQueue(st->stationId);
        if (q && !q->empty()) {
            q->entries.front().timerExpiry = 0;      // hold is cancelled, place in line is kept
            q->entries.front().notifiedNext = false;
            notify(q->entries.front().driverId,
                   "Station " + st->stationId + " was taken offline for maintenance. Your place in the queue is kept "
                   "and you'll be notified when it reopens.");
        }
    }
    st->updateStatus(StationStatus::MAINTENANCE);
    st->maintenanceNote = trim(note);
    return success("Station " + st->stationId + " is now in MAINTENANCE and blocked from new reservations.");
}

Result ChargingSystem::reopenStation(const std::string& stationId) {
    ChargingStation* st = stations.findStation(stationId);
    if (!st) return fail("Station '" + stationId + "' does not exist.");
    if (st->status != StationStatus::MAINTENANCE)
        return fail("Only unoccupied, unreserved stations in maintenance can be reopened (" + st->stationId +
                    " is " + toString(st->status) + ").");
    if (sessionAtStation(st->stationId)) return fail("Station " + st->stationId + " still has an active session.");
    st->updateStatus(StationStatus::AVAILABLE);
    st->maintenanceNote.clear();
    tick();  // a waiting driver (if any) now gets the hold
    return success("Station " + st->stationId + " is AVAILABLE again.");
}

Result ChargingSystem::ejectDriver(const std::string& adminId, const std::string& driverId) {
    User* admin = findUserById(adminId);
    if (!admin || admin->role() != UserRole::ADMINISTRATOR) return fail("Administrator privileges required.");
    ReservationQueue* q = queueOfDriver(driverId);
    if (!q) return fail("That driver is not in any queue.");
    const std::string sid = q->stationId;
    removeFromQueue(*q, driverId);
    // FR-5.3: automated notification + admin contact information.
    notify(driverId, "You were removed from the queue at " + sid + " by an administrator. "
                     "Please contact the administrator at " + admin->email() + " for assistance.");
    tick();
    return success("Driver removed from the queue at " + sid + " and notified.");
}

Result ChargingSystem::setStationTimeout(const std::string& stationId, int minutes) {
    ChargingStation* st = stations.findStation(stationId);
    if (!st) return fail("Station '" + stationId + "' does not exist.");
    if (minutes < 0 || minutes > 120) return fail("Timeout must be 0 (use default) or 1-120 minutes.");
    st->holdTimeoutMinutes = minutes;
    return success(minutes == 0 ? "Station " + st->stationId + " now uses the global default (" +
                                      std::to_string(defaultTimeoutMinutes) + " min)."
                                : "Station " + st->stationId + " hold timeout set to " + std::to_string(minutes) + " min.");
}

Result ChargingSystem::setDefaultTimeout(int minutes) {
    if (minutes < 1 || minutes > 120) return fail("Timeout must be 1-120 minutes.");
    defaultTimeoutMinutes = minutes;
    return success("Global reservation timeout set to " + std::to_string(minutes) + " minutes.");
}

// ---------------------------------------------------------------- FR-8 weekly analytics
std::string ChargingSystem::buildWeeklyReport() const {
    const DateTime now = Clock::now();
    const DateTime windowStart = now - 7 * 24 * 3600;

    struct Agg {
        int sessions = 0;
        double kwh = 0.0, revenue = 0.0;
        long minutes = 0;
        int longest = 0, shortest = 0;
    };
    std::map<std::string, Agg> per;
    int total = 0, queuedDrivers = 0;
    double totalKwh = 0.0, totalRevenue = 0.0;
    long waitSum = 0;

    for (const auto& tx : transactions) {
        if (tx.paymentStatus != PaymentStatus::COMPLETED || tx.endTime < windowStart) continue;
        const int dur = static_cast<int>((tx.endTime - tx.startTime + 30) / 60);
        Agg& a = per[tx.stationId];
        a.sessions++;
        a.kwh += tx.kwhConsumed;
        a.revenue += tx.totalAmount;
        a.minutes += dur;
        a.longest = std::max(a.longest, dur);
        a.shortest = (a.sessions == 1) ? dur : std::min(a.shortest, dur);
        total++;
        totalKwh += tx.kwhConsumed;
        totalRevenue += tx.totalAmount;
        waitSum += tx.waitMinutes;
        if (tx.waitMinutes > 0) queuedDrivers++;
    }

    std::ostringstream o;
    const std::string bar(78, '=');
    o << bar << "\n"
      << "  WEEKLY STATION USAGE REPORT\n"
      << "  Period: " << fmtDateTime(windowStart) << "  ->  " << fmtDateTime(now) << "\n"
      << bar << "\n"
      << "  Total sessions .................. " << total << "\n"
      << "  Energy consumption .............. " << fixed(totalKwh, 1) << " kWh\n"
      << "  Total revenue ................... " << money(totalRevenue) << "\n"
      << "  Average wait before charging .... " << (total ? fixed(static_cast<double>(waitSum) / total, 1) : "0.0")
      << " min\n"
      << "  Queue throughput ................ " << queuedDrivers << " driver(s) served after queuing\n"
      << std::string(78, '-') << "\n"
      << "  " << pad("Station", 8) << pad("Location", 24) << padLeft("Sess", 5) << padLeft("kWh", 8)
      << padLeft("Revenue", 10) << padLeft("Avg", 6) << padLeft("Max", 6) << padLeft("Min", 6) << padLeft("Util", 7)
      << "\n";

    std::vector<std::string> unused;
    for (const auto& st : stations.stations()) {
        auto it = per.find(st.stationId);
        if (it == per.end() || it->second.sessions == 0) {
            unused.push_back(st.stationId);
            o << "  " << pad(st.stationId, 8) << pad(st.locationName, 24) << padLeft("0", 5) << padLeft("-", 8)
              << padLeft("-", 10) << padLeft("-", 6) << padLeft("-", 6) << padLeft("-", 6) << padLeft("0%", 7) << "\n";
            continue;
        }
        const Agg& a = it->second;
        const double util = 100.0 * a.minutes / (7.0 * 24 * 60);
        o << "  " << pad(st.stationId, 8) << pad(st.locationName, 24) << padLeft(std::to_string(a.sessions), 5)
          << padLeft(fixed(a.kwh, 1), 8) << padLeft(money(a.revenue), 10)
          << padLeft(std::to_string(a.minutes / a.sessions) + "m", 6) << padLeft(std::to_string(a.longest) + "m", 6)
          << padLeft(std::to_string(a.shortest) + "m", 6) << padLeft(fixed(util, 1) + "%", 7) << "\n";
    }
    o << std::string(78, '-') << "\n";
    o << "  Avg/Max/Min = average, longest and shortest session length. Util = share of the week in use.\n";
    if (!unused.empty()) {
        o << "  Unused this week (idle-station flag, A-4): ";
        for (size_t i = 0; i < unused.size(); ++i) o << (i ? ", " : "") << unused[i];
        o << "\n";
    }
    std::vector<std::string> flagged;
    for (const auto& st : stations.stations())
        if (st.status == StationStatus::MAINTENANCE) flagged.push_back(st.stationId);
    if (!flagged.empty()) {
        o << "  Currently in maintenance: ";
        for (size_t i = 0; i < flagged.size(); ++i) o << (i ? ", " : "") << flagged[i];
        o << "\n";
    }
    o << bar << "\n";
    return o.str();
}

Result ChargingSystem::exportWeeklyReport() {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path dir = fs::path(dataDir) / "reports";
    fs::create_directories(dir, ec);
    fs::path file = dir / ("weekly_report_" + fmtDate(Clock::now()) + ".txt");
    std::ofstream out(file);
    if (!out) return fail("Could not write " + file.string());
    out << buildWeeklyReport();
    return success("Report exported to " + file.string(), file.string());
}

// ============================================================================ User subclass methods
bool Driver::joinQueue(const std::string& stationID) { return sys_ && sys_->joinQueue(id_, stationID).ok; }

bool Driver::inputBatteryPercent(int percentage) {
    if (percentage < 1 || percentage > 99) return false;  // FR-2 manual entry bounds
    manualBatteryPct = percentage;
    return true;
}

void Driver::showDashboard() const {
    std::cout << "  Driver : " << email_ << "   Plate: " << licensePlate << "\n";
    if (!sys_) return;
    if (ChargingSession* s = sys_->sessionOfDriver(id_)) {
        std::cout << "  Status : CHARGING at " << s->stationId << " (" << fixed(s->currentPct(), 0) << "% -> "
                  << s->targetPct << "%)\n";
    } else if (ReservationQueue* q = sys_->queueOfDriver(id_)) {
        std::cout << "  Status : IN QUEUE at " << q->stationId << ", position " << q->positionOf(id_) << "\n";
    } else {
        std::cout << "  Status : idle\n";
    }
    std::cout << "  Saved card: "
              << (savedPaymentToken.empty() ? std::string("none") : MockPaymentGateway::describeToken(savedPaymentToken))
              << "\n";
}

bool Administrator::toggleStationStatus(const std::string& stationID, StationStatus newStatus) {
    if (!sys_) return false;
    if (newStatus == StationStatus::MAINTENANCE) return sys_->setStationMaintenance(stationID, "").ok;
    if (newStatus == StationStatus::AVAILABLE) return sys_->reopenStation(stationID).ok;
    return false;  // OCCUPIED / RESERVED are system-controlled states, not admin overrides
}

bool Administrator::ejectDriver(const std::string& driverID) { return sys_ && sys_->ejectDriver(id_, driverID).ok; }

void Administrator::generateWeeklyReport() {
    if (sys_) std::cout << sys_->buildWeeklyReport();
}

void Administrator::showDashboard() const {
    std::cout << "  Administrator : " << email_ << "   Level: " << adminLevel << "\n";
    if (!sys_) return;
    int avail = 0, occ = 0, res = 0, maint = 0, queued = 0;
    for (const auto& st : sys_->stations.stations()) {
        switch (st.status) {
            case StationStatus::AVAILABLE: avail++; break;
            case StationStatus::OCCUPIED: occ++; break;
            case StationStatus::RESERVED: res++; break;
            case StationStatus::MAINTENANCE: maint++; break;
        }
    }
    for (const auto& q : sys_->stations.queues()) queued += q.size();
    std::cout << "  Stations: " << avail << " available, " << occ << " occupied, " << res << " reserved, " << maint
              << " maintenance   |   Drivers queued: " << queued << "\n";
}
