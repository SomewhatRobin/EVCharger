#include "persistence.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "json.h"

namespace fs = std::filesystem;
using namespace util;

namespace {

// ------------------------------------------------------------------ file helpers
bool readFile(const fs::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    std::stringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool writeFileAtomic(const fs::path& p, const std::string& content) {
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << content;
        if (!out.good()) return false;
    }
    std::error_code ec;
    fs::rename(tmp, p, ec);
    return !ec;
}

Json loadJson(const fs::path& p, bool& existed) {
    std::string text;
    existed = readFile(p, text);
    if (!existed) return Json();
    try {
        return Json::parse(text);
    } catch (const std::exception& e) {
        throw std::runtime_error(p.filename().string() + ": " + e.what());
    }
}

DateTime timeField(const Json& j, const std::string& key) {
    std::string s = j.getString(key);
    return s.empty() ? 0 : parseIso(s);
}
Json timeJson(DateTime t) { return t == 0 ? Json() : Json(toIso(t)); }

// ------------------------------------------------------------------ users
Json userToJson(const User& u) {
    Json j = Json::object();
    j.set("user_id", u.id()).set("email", u.email()).set("password_hash", u.passwordHash());
    j.set("role", u.role() == UserRole::DRIVER ? "DRIVER" : "ADMINISTRATOR");
    if (const auto* a = dynamic_cast<const Administrator*>(&u)) {
        j.set("admin_level", a->adminLevel).set("license_plate", Json()).set("saved_payment_token", Json());
    } else if (const auto* d = dynamic_cast<const Driver*>(&u)) {
        j.set("admin_level", Json()).set("license_plate", d->licensePlate);
        j.set("saved_payment_token", d->savedPaymentToken.empty() ? Json() : Json(d->savedPaymentToken));
    }
    Json notes = Json::array();
    for (const auto& n : u.pendingNotifications()) notes.push(n);
    j.set("notifications", notes);
    return j;
}

std::unique_ptr<User> userFromJson(const Json& j) {
    std::string id = j.getString("user_id"), email = j.getString("email"), hash = j.getString("password_hash");
    std::string role = upper(j.getString("role"));
    std::unique_ptr<User> u;
    if (role == "ADMINISTRATOR") {
        u = std::make_unique<Administrator>(id, email, hash, j.getString("admin_level", "STATION_MANAGER"));
    } else {
        u = std::make_unique<Driver>(id, email, hash, j.getString("license_plate"), j.getString("saved_payment_token"));
    }
    if (const Json* n = j.find("notifications")) {
        std::vector<std::string> notes;
        for (const auto& item : n->items())
            if (item.isString()) notes.push_back(item.asString());
        u->setNotifications(notes);
    }
    return u;
}

// ------------------------------------------------------------------ stations
Json stationToJson(const ChargingStation& s) {
    Json j = Json::object();
    j.set("station_id", s.stationId).set("location_name", s.locationName).set("status", toString(s.status));
    j.set("tariff_rate_per_kwh", s.tariffRatePerKwh).set("ocpp_supported", s.ocppSupported);
    j.set("power_kw", s.powerKw).set("directions", s.directions);
    j.set("hold_timeout_minutes", s.holdTimeoutMinutes).set("maintenance_note", s.maintenanceNote);
    return j;
}

ChargingStation stationFromJson(const Json& j) {
    ChargingStation s;
    s.stationId = j.getString("station_id");
    s.locationName = j.getString("location_name");
    if (!parseStationStatus(j.getString("status", "AVAILABLE"), s.status)) s.status = StationStatus::AVAILABLE;
    s.tariffRatePerKwh = j.getNumber("tariff_rate_per_kwh", 0.35);
    s.ocppSupported = j.getBool("ocpp_supported", false);
    s.powerKw = j.getNumber("power_kw", 50.0);
    s.directions = j.getString("directions");
    s.holdTimeoutMinutes = j.getInt("hold_timeout_minutes", 0);
    s.maintenanceNote = j.getString("maintenance_note");
    return s;
}

// ------------------------------------------------------------------ queues
Json queueToJson(const ReservationQueue& q) {
    Json j = Json::object();
    j.set("queue_id", q.queueId).set("station_id", q.stationId).set("max_capacity", q.maxCapacity);
    Json entries = Json::array();
    for (const auto& e : q.entries) {
        Json ej = Json::object();
        ej.set("entry_id", e.entryId).set("driver_id", e.driverId).set("position", e.position);
        ej.set("joined_timestamp", toIso(e.joinedTime)).set("timer_expiry", timeJson(e.timerExpiry));
        ej.set("notified_next", e.notifiedNext);
        entries.push(ej);
    }
    j.set("entries", entries);
    return j;
}

// ------------------------------------------------------------------ transactions / sessions
Json transactionToJson(const Transaction& t) {
    Json j = Json::object();
    j.set("transaction_id", t.transactionId).set("session_id", t.sessionId).set("driver_id", t.driverId);
    j.set("station_id", t.stationId).set("start_time", toIso(t.startTime)).set("end_time", toIso(t.endTime));
    j.set("kwh_consumed", t.kwhConsumed).set("total_amount", t.totalAmount);
    j.set("payment_token", t.paymentToken.empty() ? Json() : Json(t.paymentToken));
    j.set("payment_status", toString(t.paymentStatus)).set("wait_minutes", t.waitMinutes);
    return j;
}

Transaction transactionFromJson(const Json& j) {
    Transaction t;
    t.transactionId = j.getString("transaction_id");
    t.sessionId = j.getString("session_id");
    t.driverId = j.getString("driver_id");
    t.stationId = j.getString("station_id");
    t.startTime = timeField(j, "start_time");
    t.endTime = timeField(j, "end_time");
    t.kwhConsumed = j.getNumber("kwh_consumed");
    t.totalAmount = j.getNumber("total_amount");
    t.paymentToken = j.getString("payment_token");
    if (!parsePaymentStatus(j.getString("payment_status", "PENDING"), t.paymentStatus)) t.paymentStatus = PaymentStatus::PENDING;
    t.waitMinutes = j.getInt("wait_minutes", 0);
    return t;
}

Json sessionToJson(const ChargingSession& s) {
    Json j = Json::object();
    j.set("session_id", s.sessionId).set("driver_id", s.driverId).set("station_id", s.stationId);
    j.set("start_time", toIso(s.startTime)).set("start_pct", s.startPct).set("target_pct", s.targetPct);
    j.set("battery_capacity_kwh", s.batteryCapacityKwh).set("kwh_delivered", s.kwhDelivered);
    j.set("power_kw", s.powerKw).set("tariff_rate", s.tariffRate).set("wait_minutes", s.waitMinutes);
    j.set("battery_source", s.batterySource);
    return j;
}

ChargingSession sessionFromJson(const Json& j) {
    ChargingSession s;
    s.sessionId = j.getString("session_id");
    s.driverId = j.getString("driver_id");
    s.stationId = j.getString("station_id");
    s.startTime = timeField(j, "start_time");
    s.startPct = j.getInt("start_pct");
    s.targetPct = j.getInt("target_pct", 80);
    s.batteryCapacityKwh = j.getNumber("battery_capacity_kwh", 60.0);
    s.kwhDelivered = j.getNumber("kwh_delivered");
    s.powerKw = j.getNumber("power_kw", 50.0);
    s.tariffRate = j.getNumber("tariff_rate", 0.35);
    s.waitMinutes = j.getInt("wait_minutes");
    s.batterySource = j.getString("battery_source", "MANUAL");
    return s;
}

// ------------------------------------------------------------------ seed / demo data
void seedUsers(ChargingSystem& sys) {
    sys.users.clear();
    sys.users.push_back(std::make_unique<Administrator>("usr_adm_001", "admin@stemboost.org", sha256("admin123"),
                                                        "STATION_MANAGER"));
    sys.users.push_back(std::make_unique<Driver>("usr_drv_001", "driver1@example.com", sha256("driver123"), "7XYZ894",
                                                 "tok_mock_visa_4321"));
    sys.users.push_back(std::make_unique<Driver>("usr_drv_002", "driver2@example.com", sha256("driver123"), "4DEF7894"));
    sys.users.push_back(std::make_unique<Driver>("usr_drv_003", "driver3@example.com", sha256("driver123"), "6GHI1234"));
    sys.users.push_back(std::make_unique<Driver>("usr_drv_004", "driver4@example.com", sha256("driver123"), "9JKL5521"));
}

void seedStations(ChargingSystem& sys) {
    auto make = [&](const char* id, const char* name, double tariff, bool ocpp, double kw, const char* dir) {
        ChargingStation s;
        s.stationId = id;
        s.locationName = name;
        s.tariffRatePerKwh = tariff;
        s.ocppSupported = ocpp;
        s.powerKw = kw;
        s.directions = dir;
        sys.stations.addStation(s);
    };
    make("stn_01", "North Lot - Spot 1A", 0.35, true, 50, "Enter by the North Gate, turn left; Spot 1A is the first bay on your right.");
    make("stn_02", "North Lot - Spot 1B", 0.35, false, 50, "Enter by the North Gate, turn left; Spot 1B is the second bay on your right.");
    make("stn_03", "North Lot - Spot 1C", 0.35, true, 50, "Enter by the North Gate, turn left; Spot 1C is the third bay on your right.");
    make("stn_04", "South Lot - Spot 2A", 0.42, true, 150, "Enter by the South Gate and follow the green 'Fast Charge' signs to Spot 2A.");
    make("stn_05", "South Lot - Spot 2B", 0.42, false, 150, "Enter by the South Gate and follow the green 'Fast Charge' signs to Spot 2B.");
    make("stn_06", "East Garage - Level 1", 0.30, true, 22, "Use the East Garage ramp, Level 1, first row beside the elevator.");
}

void seedTransactions(ChargingSystem& sys) {
    const DateTime now = Clock::now();
    int n = 9001;
    auto add = [&](const char* driver, const char* station, double daysAgo, int minutes, double kwh, int wait) {
        Transaction t;
        t.transactionId = "tx_" + std::to_string(n);
        t.sessionId = "sess_" + std::to_string(n - 8500);
        ++n;
        t.driverId = driver;
        t.stationId = station;
        t.endTime = now - static_cast<DateTime>(daysAgo * 86400);
        t.startTime = t.endTime - minutes * 60;
        t.kwhConsumed = kwh;
        const ChargingStation* st = sys.stations.findStation(station);
        t.totalAmount = round2(kwh * (st ? st->tariffRatePerKwh : 0.35));
        t.paymentToken = "tok_mock_visa_4321";
        t.paymentStatus = PaymentStatus::COMPLETED;
        t.waitMinutes = wait;
        sys.transactions.push_back(t);
    };
    add("usr_drv_001", "stn_01", 1.2, 30, 24.5, 0);
    add("usr_drv_002", "stn_01", 2.6, 45, 31.0, 12);
    add("usr_drv_003", "stn_02", 3.1, 20, 14.2, 0);
    add("usr_drv_004", "stn_04", 4.4, 25, 48.0, 5);
    add("usr_drv_001", "stn_03", 5.8, 60, 38.6, 0);
    add("usr_drv_002", "stn_01", 12.0, 35, 27.0, 3);  // older than a week: excluded from the weekly report
}

}  // namespace

// ============================================================================ DataLoader
void DataLoader::loadAll(ChargingSystem& sys, const std::string& dir) {
    sys.dataDir = dir;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) throw std::runtime_error("Cannot create data directory '" + dir + "': " + ec.message());
    const fs::path base(dir);

    sys.users.clear();
    sys.stations.clear();
    sys.sessions.clear();
    sys.transactions.clear();

    bool existed = false;

    // config.json
    Json cfg = loadJson(base / "config.json", existed);
    if (existed) sys.defaultTimeoutMinutes = std::max(1, cfg.getInt("default_reservation_timeout_minutes", 10));

    // users.json
    Json users = loadJson(base / "users.json", existed);
    if (existed) {
        for (const auto& item : users.items()) sys.users.push_back(userFromJson(item));
    } else {
        seedUsers(sys);
    }

    // stations.json (creates one empty queue per station)
    Json stations = loadJson(base / "stations.json", existed);
    if (existed) {
        for (const auto& item : stations.items()) sys.stations.addStation(stationFromJson(item));
    } else {
        seedStations(sys);
    }

    // queues.json
    Json queues = loadJson(base / "queues.json", existed);
    if (existed) {
        for (const auto& qj : queues.items()) {
            ReservationQueue* q = sys.stations.findQueue(qj.getString("station_id"));
            if (!q) continue;  // queue for a station that no longer exists
            q->maxCapacity = std::max(1, qj.getInt("max_capacity", 10));
            q->entries.clear();
            if (const Json* entries = qj.find("entries")) {
                for (const auto& ej : entries->items()) {
                    QueueEntry e;
                    e.entryId = ej.getString("entry_id");
                    e.driverId = ej.getString("driver_id");
                    e.position = ej.getInt("position");
                    e.joinedTime = timeField(ej, "joined_timestamp");
                    e.timerExpiry = timeField(ej, "timer_expiry");
                    e.notifiedNext = ej.getBool("notified_next", false);
                    q->entries.push_back(e);
                }
            }
            for (size_t i = 0; i < q->entries.size(); ++i) q->entries[i].position = static_cast<int>(i) + 1;
        }
    }

    // transactions.json
    Json txs = loadJson(base / "transactions.json", existed);
    if (existed) {
        for (const auto& item : txs.items()) sys.transactions.push_back(transactionFromJson(item));
    } else {
        seedTransactions(sys);
    }

    // sessions.json
    Json sess = loadJson(base / "sessions.json", existed);
    if (existed)
        for (const auto& item : sess.items()) sys.sessions.push_back(sessionFromJson(item));

    sys.wireUp();
    DataSaver::saveAll(sys);  // materialise seed data on first run
}

// ============================================================================ DataSaver
bool DataSaver::saveAll(const ChargingSystem& sys) {
    const fs::path base(sys.dataDir);
    std::error_code ec;
    fs::create_directories(base, ec);

    bool ok = true;
    auto save = [&](const char* name, const Json& j) {
        if (!writeFileAtomic(base / name, j.dump(2))) {
            std::cerr << "  [warning] could not save " << (base / name).string() << "\n";
            ok = false;
        }
    };

    Json users = Json::array();
    for (const auto& u : sys.users) users.push(userToJson(*u));
    save("users.json", users);

    Json stations = Json::array();
    for (const auto& s : sys.stations.stations()) stations.push(stationToJson(s));
    save("stations.json", stations);

    Json queues = Json::array();
    for (const auto& q : sys.stations.queues()) queues.push(queueToJson(q));
    save("queues.json", queues);

    Json txs = Json::array();
    for (const auto& t : sys.transactions) txs.push(transactionToJson(t));
    save("transactions.json", txs);

    Json sess = Json::array();
    for (const auto& s : sys.sessions) sess.push(sessionToJson(s));
    save("sessions.json", sess);

    Json cfg = Json::object();
    cfg.set("default_reservation_timeout_minutes", sys.defaultTimeoutMinutes);
    save("config.json", cfg);
    return ok;
}
