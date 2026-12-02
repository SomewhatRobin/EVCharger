// tests.cpp - Automated tests following the 3-level Test Plan Strategy from the design document:
//   1. Unit tests          (ReservationQueueTest, ChargingSessionTest, UserAuthTest)
//   2. Integration tests   (MockPaymentIntegrationTest, MockOCPPIntegrationTest, StatePersistenceTest)
//   3. System & boundary   (E2E Scenario 1 - driver journey, E2E Scenario 2 - admin, edge cases)
// Build & run:  make test
#include <filesystem>
#include <fstream>
#include <iostream>

#include "json.h"
#include "persistence.h"
#include "system.h"

namespace fs = std::filesystem;
using namespace util;

static int g_pass = 0, g_fail = 0;
static std::string g_section;

#define CHECK(cond)                                                                              \
    do {                                                                                         \
        if (cond) {                                                                              \
            ++g_pass;                                                                            \
        } else {                                                                                 \
            ++g_fail;                                                                            \
            std::cerr << "  FAIL [" << g_section << "] line " << __LINE__ << ": " #cond << "\n"; \
        }                                                                                        \
    } while (0)

static void section(const std::string& name) {
    g_section = name;
    std::cout << "  - " << name << "\n";
}

static const DateTime T0 = parseIso("2026-11-30T12:00:00Z");

// Fresh system (seed data) in its own temp directory, clock frozen at T0.
struct Env {
    ChargingSystem sys;
    std::string dir;
    explicit Env(const std::string& name) {
        Clock::freeze(T0);
        fs::path p = fs::temp_directory_path() / ("evcs_test_" + name);
        fs::remove_all(p);
        dir = p.string();
        DataLoader::loadAll(sys, dir);
    }
    ~Env() { fs::remove_all(dir); }
    bool hasNote(const std::string& userId, const std::string& needle) {
        User* u = sys.findUserById(userId);
        if (!u) return false;
        for (const auto& n : u->pendingNotifications())
            if (n.find(needle) != std::string::npos) return true;
        return false;
    }
};

static const char* D1 = "usr_drv_001";  // plate 7XYZ894, saved card
static const char* D2 = "usr_drv_002";  // plate 4DEF7894 (same last-4 digits as D1)
static const char* D3 = "usr_drv_003";  // plate 6GHI1234
static const char* ADM = "usr_adm_001";

// ============================================================================ 1. UNIT
static void unitTests() {
    std::cout << "[1] Unit tests\n";

    section("UserAuthTest: SHA-256 + credentials");
    CHECK(sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    {
        Env e("auth");
        User* admin = e.sys.findUserById(ADM);
        CHECK(admin && admin->authenticate("admin123"));
        CHECK(admin && !admin->authenticate("wrong"));
        CHECK(admin && admin->passwordHash() != "admin123");           // never plain text
        CHECK(e.sys.login("admin@stemboost.org", "admin123", UserRole::ADMINISTRATOR) != nullptr);
        CHECK(e.sys.login("ADMIN@stemboost.org", "admin123", UserRole::ADMINISTRATOR) != nullptr);  // email case-insensitive
        CHECK(e.sys.login("admin@stemboost.org", "admin123", UserRole::DRIVER) == nullptr);          // role check
        CHECK(e.sys.login("driver1@example.com", "driver123", UserRole::ADMINISTRATOR) == nullptr);
        CHECK(e.sys.login("admin@stemboost.org", "nope", UserRole::ADMINISTRATOR) == nullptr);
        CHECK(e.sys.login("ghost@example.com", "x", UserRole::DRIVER) == nullptr);

        Result r = e.sys.registerDriver("New@Example.com", "secret1", "abc-123");
        CHECK(r.ok);
        Driver* nd = e.sys.findDriver(r.id);
        CHECK(nd && nd->licensePlate == "ABC123" && nd->passwordHash() == sha256("secret1"));
        CHECK(!e.sys.registerDriver("new@example.com", "secret1", "ZZZ999").ok);     // duplicate email
        CHECK(!e.sys.registerDriver("bad-email", "secret1", "ZZZ999").ok);
        CHECK(!e.sys.registerDriver("ok@example.com", "123", "ZZZ999").ok);          // short password
        CHECK(!e.sys.registerDriver("ok@example.com", "secret1", "X").ok);           // bad plate
    }

    section("ReservationQueueTest: FIFO, capacity, removal");
    {
        Clock::freeze(T0);
        ReservationQueue q("stn_x", 3);
        CHECK(q.addDriver("a") && q.addDriver("b") && q.addDriver("c"));
        CHECK(!q.addDriver("d"));      // full
        CHECK(!q.addDriver("a"));      // duplicate
        CHECK(q.entries[0].driverId == "a" && q.entries[2].driverId == "c");   // FIFO
        CHECK(q.positionOf("b") == 2);
        CHECK(q.removeDriver("a"));
        CHECK(q.positionOf("b") == 1 && q.positionOf("c") == 2);                // positions re-numbered
        CHECK(!q.removeDriver("zzz"));
        CHECK(q.addDriver("d"));
    }

    section("ReservationQueueTest: anonymization (A-1)");
    {
        CHECK(ReservationQueue::maskPlate("7XYZ894") == "7894");
        CHECK(ReservationQueue::maskPlate("abc-1234") == "1234");
        CHECK(ReservationQueue::maskPlate("AB12") == "AB12");     // fewer than 4 digits -> last 4 chars
        ReservationQueue q("stn_x", 10);
        q.setPlateLookup([](const std::string& id) {
            if (id == "a") return std::string("7XYZ894");
            if (id == "b") return std::string("4DEF7894");
            if (id == "c") return std::string("6GHI1234");
            return std::string("1AAA7894");
        });
        q.addDriver("a"); q.addDriver("c"); q.addDriver("b"); q.addDriver("d");
        auto names = q.getAnonymized();
        CHECK(names.size() == 4);
        CHECK(names[0] == "***-7894-1");
        CHECK(names[1] == "***-1234");          // unique -> no suffix
        CHECK(names[2] == "***-7894-2");
        CHECK(names[3] == "***-7894-3");
    }

    section("ReservationQueueTest: 10-minute expiry check (FR-5.4)");
    {
        QueueEntry e;
        e.timerExpiry = T0 + 600;
        CHECK(!e.checkExpired(T0 + 599));   // t = 9m59s -> holds
        CHECK(!e.checkExpired(T0 + 600));   // exactly 10m00s -> still holds
        CHECK(e.checkExpired(T0 + 601));    // t = 10m01s -> expired
        QueueEntry none;
        CHECK(!none.checkExpired(T0 + 99999));  // timer not started
    }

    section("ChargingSessionTest: estimate math + progress (FR-6)");
    {
        ChargingSession s;
        s.startPct = 20; s.batteryCapacityKwh = 60; s.powerKw = 50; s.tariffRate = 0.35;
        CHECK(std::fabs(s.energyNeededKwh(80) - 36.0) < 1e-9);
        CHECK(std::fabs(s.calculateEstimate(80) - 12.60) < 1e-9);
        CHECK(s.estimatedMinutes(80) == 44);          // 43.2 min rounded up
        s.targetPct = 80;
        s.updateProgress(10.0);
        CHECK(std::fabs(s.kwhDelivered - 10.0) < 1e-9);
        CHECK(std::fabs(s.currentPct() - (20 + 10.0 / 60 * 100)) < 1e-9);
        CHECK(!s.targetReached());
        s.updateProgress(100.0);                      // clamps at the target
        CHECK(std::fabs(s.kwhDelivered - 36.0) < 1e-9);
        CHECK(s.targetReached() && std::fabs(s.currentPct() - 80.0) < 1e-9);
        s.updateProgress(-5.0);                       // ignored
        CHECK(std::fabs(s.kwhDelivered - 36.0) < 1e-9);
        CHECK(std::fabs(s.cost() - 12.60) < 1e-9);
    }
}

// ============================================================================ 2. INTEGRATION
static void integrationTests() {
    std::cout << "[2] Integration tests\n";

    section("MockPaymentIntegrationTest: tokens, approve, decline");
    {
        Clock::freeze(T0);
        MockPaymentGateway gw;
        std::string tok = gw.generatePaymentToken("4111 1111 1111 1111", "12/30", "123");
        CHECK(tok == "tok_mock_visa_1111");
        CHECK(tok.find("4111 1111") == std::string::npos);                    // no raw card data
        CHECK(gw.generatePaymentToken("5555555555554444", "12/30", "123") == "tok_mock_mastercard_4444");
        CHECK(gw.generatePaymentToken("378282246310005", "12/30", "1234") == "tok_mock_amex_0005");
        CHECK(gw.generatePaymentToken("4111111111111112", "12/30", "123").empty());   // Luhn
        CHECK(gw.generatePaymentToken("4111-1111-1111-1111", "01/20", "123").empty()); // expired
        CHECK(gw.generatePaymentToken("4111111111111111", "13/30", "123").empty());    // bad month
        CHECK(gw.generatePaymentToken("4111111111111111", "12/30", "12").empty());     // bad CVC
        CHECK(gw.generatePaymentToken("abcd", "12/30", "123").empty());
        CHECK(gw.generatePaymentToken("6011111111111117", "12/30", "123").empty());    // unsupported brand
        CHECK(!gw.lastError().empty());
        CHECK(gw.processCharge(tok, 10.0) == PaymentStatus::COMPLETED);
        std::string bad = gw.generatePaymentToken("4000000000000002", "12/30", "123");
        CHECK(gw.processCharge(bad, 10.0) == PaymentStatus::DECLINED);
        CHECK(gw.processCharge("not_a_token", 10.0) == PaymentStatus::DECLINED);
        CHECK(gw.processCharge(tok, 0.0) == PaymentStatus::DECLINED);
        MockPaymentGateway flaky(1.0);
        CHECK(flaky.processCharge(tok, 10.0) == PaymentStatus::DECLINED);
        CHECK(MockPaymentGateway::describeToken("tok_mock_visa_4321") == "VISA ending in 4321");

        Transaction t;
        t.attachGateway(&gw);
        t.totalAmount = 8.58;
        CHECK(!t.processToken(tok, 9.99));                 // amount must match the bill
        CHECK(t.processToken(bad, 8.58) == false && t.paymentStatus == PaymentStatus::DECLINED);
        CHECK(t.processToken(tok, 8.58) && t.paymentStatus == PaymentStatus::COMPLETED);
        CHECK(!t.processToken(tok, 8.58));                 // charged only once per transaction
    }

    section("MockOCPPIntegrationTest: telemetry + manual fallback");
    {
        Env e("ocpp");
        CHECK(e.sys.ocpp.supportsOCPP("stn_01") && !e.sys.ocpp.supportsOCPP("stn_02"));
        CHECK(e.sys.stations.findStation("stn_02")->getBatteryTelem() == -1);
        CHECK(e.sys.prepareTelemetry("stn_02") == -1);                 // unsupported -> prompt driver
        int pct = e.sys.prepareTelemetry("stn_01");
        CHECK(pct >= 10 && pct <= 60);                                 // simulated car plugged in
        CHECK(e.sys.prepareTelemetry("stn_01") == pct);                // stable reading
        e.sys.ocpp.setBatteryLevel("stn_01", 25);
        CHECK(e.sys.stations.findStation("stn_01")->getBatteryTelem() == 25);
        e.sys.ocpp.unplugVehicle("stn_01");
        CHECK(e.sys.ocpp.readBatteryPercentage("stn_01") == -1);       // no car -> fallback
        // manual fallback path: station without OCPP, driver enters percentage
        Driver* d = e.sys.findDriver(D1);
        CHECK(d->inputBatteryPercent(35) && d->manualBatteryPct == 35);
        Result r = e.sys.startSession(D1, "stn_02", d->manualBatteryPct, 80, false);
        CHECK(r.ok);
        CHECK(e.sys.sessionOfDriver(D1)->batterySource == "MANUAL");
    }

    section("StatePersistenceTest: JSON round-trip across restarts");
    {
        Env e("persist");
        e.sys.ocpp.setBatteryLevel("stn_01", 30);
        CHECK(e.sys.startSession(D1, "stn_01", 30, 80, true).ok);
        CHECK(e.sys.joinQueue(D2, "stn_01").ok);
        CHECK(e.sys.joinQueue(D3, "stn_01").ok);
        e.sys.advanceTime(10);                                         // charging progresses 8.33 kWh
        CHECK(e.sys.setStationTimeout("stn_03", 7).ok);
        CHECK(e.sys.setDefaultTimeout(12).ok);
        CHECK(e.sys.setStationMaintenance("stn_06", "cracked cable").ok);
        e.sys.findDriver(D3)->savedPaymentToken = "tok_mock_mastercard_4444";
        CHECK(DataSaver::saveAll(e.sys));

        for (const char* f : {"users.json", "stations.json", "queues.json", "transactions.json", "sessions.json", "config.json"})
            CHECK(fs::exists(fs::path(e.dir) / f));

        ChargingSystem s2;
        DataLoader::loadAll(s2, e.dir);
        CHECK(s2.users.size() == e.sys.users.size());
        CHECK(s2.stations.stations().size() == 6);
        CHECK(s2.defaultTimeoutMinutes == 12);
        CHECK(s2.stations.findStation("stn_03")->holdTimeoutMinutes == 7);
        CHECK(s2.stations.findStation("stn_06")->status == StationStatus::MAINTENANCE);
        CHECK(s2.stations.findStation("stn_06")->maintenanceNote == "cracked cable");
        CHECK(s2.stations.findStation("stn_01")->status == StationStatus::OCCUPIED);
        ReservationQueue* q = s2.stations.findQueue("stn_01");
        CHECK(q && q->size() == 2 && q->entries[0].driverId == D2 && q->entries[1].driverId == D3);
        CHECK(q->entries[1].position == 2);
        ChargingSession* s = s2.sessionOfDriver(D1);
        CHECK(s && s->startPct == 30 && s->targetPct == 80 && std::fabs(s->kwhDelivered - 50.0 * 10 / 60.0) < 1e-6);
        CHECK(s2.findDriver(D3)->savedPaymentToken == "tok_mock_mastercard_4444");
        CHECK(s2.findDriver(D1)->licensePlate == "7XYZ894");
        CHECK(s2.transactions.size() == e.sys.transactions.size());
        CHECK(s2.findUserById(ADM)->authenticate("admin123"));
        // notifications (queued "you're next" alert for D2) survive a restart
        CHECK(s2.findUserById(D2)->pendingNotifications().size() == 1);
        // queue still anonymizes after reload
        auto names = q->getAnonymized();
        CHECK(names.size() == 2 && names[0] == "***-7894" && names[1] == "***-1234");
        // new ids continue after the stored ones (no collisions)
        CHECK(s2.nextTxNum > 9006 - 1);
    }

    section("StatePersistenceTest: corrupt file is rejected, not overwritten");
    {
        Env e("corrupt");
        std::string path = (fs::path(e.dir) / "stations.json").string();
        { std::ofstream(path) << "[ { not valid json "; }
        ChargingSystem s2;
        bool threw = false;
        try { DataLoader::loadAll(s2, e.dir); } catch (const std::exception&) { threw = true; }
        CHECK(threw);
        std::ifstream in(path);
        std::string content((std::istreambuf_iterator<char>(in)), {});
        CHECK(content.find("not valid json") != std::string::npos);    // untouched
    }
}

// ============================================================================ 3. SYSTEM & BOUNDARY
static void systemTests() {
    std::cout << "[3] System & boundary tests\n";

    section("E2E Scenario 1: driver journey");
    {
        Env e("e2e1");
        User* u = e.sys.login("driver1@example.com", "driver123", UserRole::DRIVER);   // Login
        CHECK(u != nullptr);
        CHECK(e.sys.stations.findStation("stn_01")->status == StationStatus::AVAILABLE);       // Search stations
        // someone else is charging at stn_01, so driver1 joins the queue
        e.sys.ocpp.setBatteryLevel("stn_01", 40);
        CHECK(e.sys.startSession(D3, "stn_01", 40, 60, true).ok);
        Result jr = e.sys.joinQueue(D1, "stn_01");                                             // Join queue
        CHECK(jr.ok && jr.message.find("Position 1") != std::string::npos);
        CHECK(e.hasNote(D1, "next in line"));
        CHECK(!e.sys.canStartSession(D1, "stn_01").ok);                                        // not free yet
        e.sys.advanceTime(60);                                                                 // other driver charges
        CHECK(e.hasNote(D3, "reached"));
        CHECK(e.sys.finishSession(D3).ok);                                                     // spot frees up
        CHECK(e.sys.stations.findStation("stn_01")->status == StationStatus::RESERVED);        // held for D1
        CHECK(e.hasNote(D1, "Your spot is ready"));
        CHECK(e.sys.canStartSession(D1, "stn_01").ok);                                         // Claim ready spot
        CHECK(!e.sys.canStartSession(D2, "stn_01").ok);                                        // others locked out
        int pct = e.sys.prepareTelemetry("stn_01");
        CHECK(pct >= 10 && pct <= 60);
        ChargingSession preview; preview.startPct = pct; preview.powerKw = 50; preview.tariffRate = 0.35;
        CHECK(preview.calculateEstimate(80) > 0);                                              // Pre-charge estimate
        CHECK(e.sys.startSession(D1, "stn_01", pct, 80, true).ok);                             // Charge
        CHECK(e.sys.stations.findQueue("stn_01")->empty());
        e.sys.advanceTime(120);
        ChargingSession* s = e.sys.sessionOfDriver(D1);
        CHECK(s && s->targetReached());
        const double expectedKwh = (80 - pct) / 100.0 * 60.0;
        Result fr = e.sys.finishSession(D1);
        CHECK(fr.ok);
        Transaction* tx = e.sys.findTransaction(fr.id);
        CHECK(tx && std::fabs(tx->kwhConsumed - expectedKwh) < 0.001);
        CHECK(tx && std::fabs(tx->totalAmount - round2(expectedKwh * 0.35)) < 0.0051);
        CHECK(tx && tx->paymentStatus == PaymentStatus::PENDING);
        Driver* d = e.sys.findDriver(D1);
        Result pr = e.sys.payTransaction(D1, fr.id, d->savedPaymentToken);                      // Pay via token
        CHECK(pr.ok && tx->paymentStatus == PaymentStatus::COMPLETED);
        CHECK(!e.sys.payTransaction(D1, fr.id, d->savedPaymentToken).ok);                       // no double charge
        std::string receipt = e.sys.buildReceipt(*tx);                                          // Receipt
        CHECK(receipt.find(fr.id) != std::string::npos && receipt.find("COMPLETED") != std::string::npos);
        CHECK(receipt.find("VISA ending in 4321") != std::string::npos);
        CHECK(e.sys.stations.findStation("stn_01")->status == StationStatus::AVAILABLE);
        CHECK(!e.sys.payTransaction(D2, fr.id, "tok_mock_visa_4321").ok);                       // not someone else's bill
        // declined card keeps the bill open; a retry with a good card succeeds
        CHECK(e.sys.startSession(D2, "stn_02", 50, 70, false).ok);
        e.sys.advanceTime(30);
        Result fr2 = e.sys.finishSession(D2);
        CHECK(!e.sys.payTransaction(D2, fr2.id, "tok_mock_visa_0002").ok);
        CHECK(e.sys.findTransaction(fr2.id)->paymentStatus == PaymentStatus::DECLINED);
        CHECK(e.sys.outstandingFor(D2).size() == 1);
        CHECK(e.sys.payTransaction(D2, fr2.id, "tok_mock_visa_1111").ok);
        CHECK(e.sys.outstandingFor(D2).empty());
    }

    section("E2E Scenario 2: admin ejection, maintenance, report");
    {
        Env e("e2e2");
        CHECK(e.sys.login("admin@stemboost.org", "admin123", UserRole::ADMINISTRATOR) != nullptr);
        auto* admin = dynamic_cast<Administrator*>(e.sys.findUserById(ADM));
        e.sys.ocpp.setBatteryLevel("stn_01", 20);
        CHECK(e.sys.startSession(D3, "stn_01", 20, 80, true).ok);
        CHECK(e.sys.joinQueue(D1, "stn_01").ok);
        CHECK(e.sys.joinQueue(D2, "stn_01").ok);
        auto anon = e.sys.stations.findQueue("stn_01")->getAnonymized();                        // Inspect queue
        CHECK(anon.size() == 2 && anon[0] == "***-7894-1" && anon[1] == "***-7894-2");
        e.sys.findUserById(D2)->takeNotifications();

        CHECK(!e.sys.ejectDriver(D1, D2).ok);                                                   // a driver can't eject
        CHECK(admin->ejectDriver(D2));                                                          // Eject driver
        CHECK(e.hasNote(D2, "removed from the queue"));                                         // alert buffer
        CHECK(e.hasNote(D2, "admin@stemboost.org"));                                            // contact info
        CHECK(e.sys.stations.findQueue("stn_01")->size() == 1);
        CHECK(e.sys.queueOfDriver(D2) == nullptr);
        CHECK(!admin->ejectDriver(D2));                                                         // not queued any more

        // eject the driver holding a reserved spot -> next driver is promoted
        CHECK(e.sys.finishSession(D3).ok);
        CHECK(e.sys.stations.findStation("stn_01")->status == StationStatus::RESERVED);
        CHECK(e.sys.joinQueue(D2, "stn_01").ok);
        CHECK(admin->ejectDriver(D1));
        CHECK(e.sys.stations.findQueue("stn_01")->entries.front().driverId == D2);
        CHECK(e.sys.stations.findStation("stn_01")->status == StationStatus::RESERVED);
        CHECK(e.hasNote(D2, "Your spot is ready"));

        // maintenance
        CHECK(e.sys.setStationMaintenance("stn_01", "x").ok);                                    // reserved stations may be taken offline
        CHECK(e.sys.stations.findStation("stn_01")->status == StationStatus::MAINTENANCE);
        CHECK(e.sys.stations.findQueue("stn_01")->size() == 1);                                  // place kept
        CHECK(e.sys.stations.findQueue("stn_01")->entries.front().timerExpiry == 0);             // hold cancelled
        CHECK(!e.sys.joinQueue(D3, "stn_01").ok);                                                // blocked (acceptance #5)
        CHECK(!e.sys.canStartSession(D2, "stn_01").ok);
        CHECK(e.sys.setStationMaintenance("stn_05", "faulty connector").ok);
        CHECK(!e.sys.joinQueue(D3, "stn_05").ok);
        CHECK(!e.sys.setStationMaintenance("stn_05", "again").ok);
        CHECK(!e.sys.reopenStation("stn_02").ok);                                                // only maintenance stations reopen
        CHECK(e.sys.reopenStation("stn_05").ok);
        CHECK(e.sys.stations.findStation("stn_05")->status == StationStatus::AVAILABLE);
        CHECK(e.sys.reopenStation("stn_01").ok);                                                 // queue head gets a fresh hold
        CHECK(e.sys.stations.findStation("stn_01")->status == StationStatus::RESERVED);
        // an occupied station cannot be pulled offline mid-charge
        CHECK(e.sys.startSession(D3, "stn_02", 40, 60, false).ok);
        CHECK(!e.sys.setStationMaintenance("stn_02", "x").ok);

        // weekly report (FR-8)
        std::string rep = e.sys.buildWeeklyReport();
        CHECK(rep.find("WEEKLY STATION USAGE REPORT") != std::string::npos);
        CHECK(rep.find("Total sessions .................. 6") != std::string::npos);          // 5 seeded + 1 new
        CHECK(rep.find("Unused this week") != std::string::npos && rep.find("stn_06") != std::string::npos);
        Result ex = e.sys.exportWeeklyReport();
        CHECK(ex.ok && fs::exists(ex.id));
    }

    section("Boundary: queue capacity");
    {
        Env e("cap");
        e.sys.stations.findQueue("stn_02")->maxCapacity = 2;
        e.sys.ocpp.setBatteryLevel("stn_02", 50);
        CHECK(e.sys.startSession(D3, "stn_02", 50, 60, false).ok);
        CHECK(e.sys.joinQueue(D1, "stn_02").ok);
        CHECK(e.sys.joinQueue(D2, "stn_02").ok);
        Result r = e.sys.joinQueue("usr_drv_004", "stn_02");
        CHECK(!r.ok && r.message.find("full") != std::string::npos);
        CHECK(!e.sys.joinQueue(D1, "stn_03").ok);                       // already queued elsewhere
        CHECK(e.sys.leaveQueue(D1).ok);
        CHECK(!e.sys.leaveQueue(D1).ok);
        CHECK(e.sys.joinQueue("usr_drv_004", "stn_02").ok);             // space again
    }

    section("Boundary: 10-minute hold timer (t=9m59s vs 10m01s)");
    {
        Env e("timer");
        CHECK(e.sys.startSession(D3, "stn_02", 40, 90, false).ok);
        CHECK(e.sys.joinQueue(D1, "stn_02").ok);
        CHECK(e.sys.joinQueue(D2, "stn_02").ok);
        CHECK(e.sys.finishSession(D3).ok);                              // D1 gets the hold now
        QueueEntry& head = e.sys.stations.findQueue("stn_02")->entries.front();
        CHECK(head.driverId == D1 && head.timerExpiry == Clock::now() + 600);
        CHECK(e.sys.stations.findStation("stn_02")->status == StationStatus::RESERVED);
        e.sys.findUserById(D1)->takeNotifications();

        Clock::advanceSeconds(599);                                     // 9m59s
        e.sys.tick();
        CHECK(e.sys.stations.findQueue("stn_02")->entries.front().driverId == D1);
        CHECK(e.sys.stations.findStation("stn_02")->status == StationStatus::RESERVED);
        Clock::advanceSeconds(2);                                       // 10m01s
        e.sys.tick();
        CHECK(e.sys.queueOfDriver(D1) == nullptr);                      // hold cancelled
        CHECK(e.hasNote(D1, "expired"));
        ReservationQueue* q = e.sys.stations.findQueue("stn_02");
        CHECK(q->size() == 1 && q->entries.front().driverId == D2);     // passed to the next driver
        CHECK(e.sys.stations.findStation("stn_02")->status == StationStatus::RESERVED);
        CHECK(q->entries.front().timerExpiry == Clock::now() + 600);    // fresh 10-minute window
        CHECK(e.hasNote(D2, "Your spot is ready"));
        // when nobody is left the station returns to AVAILABLE
        Clock::advanceSeconds(601);
        e.sys.tick();
        CHECK(e.sys.stations.findStation("stn_02")->status == StationStatus::AVAILABLE);
        CHECK(e.sys.stations.findQueue("stn_02")->empty());
    }

    section("Boundary: per-station / global timeout overrides");
    {
        Env e("timeout");
        CHECK(e.sys.setStationTimeout("stn_02", 5).ok);
        CHECK(!e.sys.setStationTimeout("stn_02", 500).ok);
        CHECK(!e.sys.setStationTimeout("stn_99", 5).ok);
        CHECK(!e.sys.setDefaultTimeout(0).ok);
        CHECK(e.sys.joinQueue(D1, "stn_02").ok);                        // free station -> hold starts immediately
        CHECK(e.sys.stations.findQueue("stn_02")->entries.front().timerExpiry == Clock::now() + 5 * 60);
        CHECK(e.sys.setDefaultTimeout(15).ok);
        CHECK(e.sys.joinQueue(D2, "stn_03").ok);
        CHECK(e.sys.stations.findQueue("stn_03")->entries.front().timerExpiry == Clock::now() + 15 * 60);
        CHECK(e.sys.setStationTimeout("stn_02", 0).ok);
        CHECK(e.sys.holdMinutesFor(*e.sys.stations.findStation("stn_02")) == 15);
    }

    section("Boundary: out-of-bounds battery input");
    {
        Env e("batt");
        Driver* d = e.sys.findDriver(D1);
        CHECK(!d->inputBatteryPercent(-5));
        CHECK(!d->inputBatteryPercent(0));
        CHECK(!d->inputBatteryPercent(100));
        CHECK(!d->inputBatteryPercent(110));
        CHECK(d->manualBatteryPct == -1);                               // nothing stored
        CHECK(d->inputBatteryPercent(1) && d->inputBatteryPercent(99));
        CHECK(!e.sys.startSession(D1, "stn_02", 110, 120, false).ok);
        CHECK(!e.sys.startSession(D1, "stn_02", -5, 80, false).ok);
        CHECK(!e.sys.startSession(D1, "stn_02", 60, 60, false).ok);     // target must exceed current
        CHECK(!e.sys.startSession(D1, "stn_02", 60, 101, false).ok);
        CHECK(e.sys.sessions.empty());
        CHECK(e.sys.stations.findStation("stn_02")->status == StationStatus::AVAILABLE);
    }

    section("Boundary: non-existent station IDs and illegal actions");
    {
        Env e("badid");
        CHECK(!e.sys.joinQueue(D1, "stn_99").ok);
        CHECK(!e.sys.joinQueue(D1, "").ok);
        CHECK(!e.sys.canStartSession(D1, "nope").ok);
        CHECK(!e.sys.startSession(D1, "nope", 20, 80, false).ok);
        CHECK(!e.sys.setStationMaintenance("stn_99", "").ok);
        CHECK(!e.sys.reopenStation("stn_99").ok);
        CHECK(!e.sys.joinQueue("ghost", "stn_01").ok);                  // unknown driver
        CHECK(!e.sys.finishSession(D1).ok);                             // nothing to finish
        CHECK(e.sys.joinQueue(D1, "STN_01").ok);                        // IDs are case-insensitive
        CHECK(!e.sys.joinQueue(D1, "stn_02").ok);                       // already queued
        // driver 1 holds stn_01; walk-up by another driver must be refused
        CHECK(!e.sys.canStartSession(D2, "stn_01").ok);
        // a queued driver may not start elsewhere
        CHECK(!e.sys.canStartSession(D1, "stn_02").ok);
        CHECK(e.sys.startSession(D1, "stn_01", 20, 80, false).ok);
        CHECK(!e.sys.joinQueue(D1, "stn_02").ok);                       // cannot queue while charging
        CHECK(!e.sys.startSession(D1, "stn_02", 20, 80, false).ok);     // one session at a time
        Driver* d = e.sys.findDriver(D2);
        CHECK(!d->joinQueue("stn_99") && d->joinQueue("stn_01"));       // Driver::joinQueue wrapper
    }

    section("System: charging with zero energy is not billed; restart keeps sessions");
    {
        Env e("zero");
        CHECK(e.sys.startSession(D1, "stn_02", 50, 80, false).ok);
        Result fr = e.sys.finishSession(D1);
        CHECK(fr.ok && e.sys.findTransaction(fr.id)->paymentStatus == PaymentStatus::COMPLETED);
        CHECK(e.sys.findTransaction(fr.id)->totalAmount == 0.0);
        CHECK(e.sys.startSession(D1, "stn_01", 50, 80, false).ok);
        e.sys.advanceTime(15);
        DataSaver::saveAll(e.sys);
        ChargingSystem s2;
        DataLoader::loadAll(s2, e.dir);
        CHECK(s2.stations.findStation("stn_01")->status == StationStatus::OCCUPIED);
        CHECK(s2.sessionOfDriver(D1) && s2.sessionOfDriver(D1)->kwhDelivered > 12.0);
        // stale OCCUPIED station with no session is repaired on load
        s2.sessions.clear();
        s2.wireUp();
        CHECK(s2.stations.findStation("stn_01")->status == StationStatus::AVAILABLE);
    }
}

int main() {
    std::cout << "EV Charging Reservation System - test suite\n";
    unitTests();
    integrationTests();
    systemTests();
    Clock::unfreeze();
    std::cout << "\nResult: " << g_pass << " checks passed, " << g_fail << " failed.\n";
    return g_fail == 0 ? 0 : 1;
}
