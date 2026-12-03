#include "cli.h"

#include <algorithm>
#include <iostream>

#include "persistence.h"

#ifndef _WIN32
#include <termios.h>
#include <unistd.h>
#endif

using namespace util;
using std::cout;

// ============================================================================ input helpers
std::string CLIController::readLine(const std::string& prompt) {
    cout << prompt << std::flush;
    std::string s;
    if (!std::getline(std::cin, s)) throw EndOfInput();
    return trim(s);
}

std::string CLIController::readSecret(const std::string& prompt) {
#ifndef _WIN32
    if (isatty(STDIN_FILENO)) {
        cout << prompt << std::flush;
        termios oldt{};
        tcgetattr(STDIN_FILENO, &oldt);
        termios newt = oldt;
        newt.c_lflag &= static_cast<tcflag_t>(~ECHO);
        tcsetattr(STDIN_FILENO, TCSANOW, &newt);
        std::string s;
        bool ok = static_cast<bool>(std::getline(std::cin, s));
        tcsetattr(STDIN_FILENO, TCSANOW, &oldt);
        cout << "\n";
        if (!ok) throw EndOfInput();
        return s;
    }
#endif
    return readLine(prompt);  // piped input: nothing to hide
}

int CLIController::readChoice(const std::string& prompt, int lo, int hi) {
    while (true) {
        std::string s = readLine(prompt);
        int v = 0;
        if (parseInt(s, v) && v >= lo && v <= hi) return v;
        cout << "  ! Please enter a number from " << lo << " to " << hi << ".\n";
    }
}

bool CLIController::readYesNo(const std::string& prompt) {
    while (true) {
        std::string s = lower(readLine(prompt + " (y/n): "));
        if (s == "y" || s == "yes") return true;
        if (s == "n" || s == "no") return false;
        cout << "  ! Please answer y or n.\n";
    }
}

std::string CLIController::resolveStationId(const std::string& input) const {
    std::string s = trim(input);
    if (isDigits(s) && s.size() <= 3) {
        char buf[16];
        std::snprintf(buf, sizeof(buf), "stn_%02d", std::stoi(s));
        return buf;
    }
    return s;
}

void CLIController::pause() { readLine("\n  Press Enter to continue..."); }

void CLIController::persist() {
    if (!DataSaver::saveAll(sys_)) cout << "  [warning] Some data could not be saved.\n";
}

// ============================================================================ output helpers
void CLIController::banner(const std::string& title) const {
    const int w = 66;
    cout << "\n+" << std::string(w, '=') << "+\n";
    int padL = (w - static_cast<int>(title.size())) / 2;
    int padR = w - padL - static_cast<int>(title.size());
    cout << "|" << std::string(static_cast<size_t>(std::max(padL, 0)), ' ') << title
         << std::string(static_cast<size_t>(std::max(padR, 0)), ' ') << "|\n";
    cout << "+" << std::string(w, '=') << "+\n";
}

void CLIController::showNotifications() {
    if (!current_) return;
    auto notes = current_->takeNotifications();
    if (notes.empty()) return;
    cout << "\n  *** " << (current_->role() == UserRole::DRIVER ? "ALERTS" : "NOTICES") << " (" << notes.size()
         << ") ***********************************************\n";
    for (const auto& n : notes) {
        cout << "  ! " << n << "\n";
        recentAlerts_.push_back(n);
    }
    cout << "  ***********************************************************\n";
    if (recentAlerts_.size() > 20) recentAlerts_.erase(recentAlerts_.begin(), recentAlerts_.end() - 20);
}

Driver* CLIController::driver() const { return dynamic_cast<Driver*>(current_); }

void CLIController::printStationTable() const {
    cout << "  " << pad("ID", 8) << pad("Location", 24) << pad("Status", 13) << padLeft("$/kWh", 6) << padLeft("kW", 5)
         << padLeft("Queue", 7) << padLeft("OCPP", 6) << "\n";
    cout << "  " << std::string(69, '-') << "\n";
    for (const auto& st : sys_.stations.stations()) {
        const ReservationQueue* q = sys_.stations.findQueue(st.stationId);
        cout << "  " << pad(st.stationId, 8) << pad(st.locationName, 24) << pad(toString(st.status), 13)
             << padLeft(fixed(st.tariffRatePerKwh, 2), 6) << padLeft(fixed(st.powerKw, 0), 5)
             << padLeft(std::to_string(q ? q->size() : 0), 7) << padLeft(st.ocppSupported ? "yes" : "no", 6) << "\n";
    }
}

// ============================================================================ main menu
void CLIController::runMainMenu() {
    while (true) {
        sys_.tick();
        banner("EV CHARGING RESERVATION SYSTEM");
        cout << "  Simulated time: " << fmtDateTime(Clock::now()) << "\n\n"
             << "   1. Driver login\n"
             << "   2. Administrator login\n"
             << "   3. Register a new driver account\n"
             << "   4. Exit\n\n";
        int c = readChoice("  Select option: ", 1, 4);
        switch (c) {
            case 1: loginFlow(UserRole::DRIVER); break;
            case 2: loginFlow(UserRole::ADMINISTRATOR); break;
            case 3: registerFlow(); break;
            case 4:
                persist();
                cout << "\n  Goodbye! All data saved.\n";
                return;
        }
        persist();
    }
}

void CLIController::loginFlow(UserRole role) {
    banner(role == UserRole::DRIVER ? "DRIVER LOGIN" : "ADMINISTRATOR LOGIN");
    std::string email = readLine("  Email: ");
    for (int attempt = 1; attempt <= 3; ++attempt) {
        std::string pw = readSecret("  Password: ");
        User* u = sys_.login(email, pw, role);  // NFR-2/NFR-3: SHA-256 hash comparison
        if (u) {
            current_ = u;
            recentAlerts_.clear();
            cout << "\n  Welcome, " << u->email() << "!\n";
            if (role == UserRole::DRIVER) displayDriverMenu();
            else displayAdminMenu();
            current_ = nullptr;
            return;
        }
        cout << "  ! Invalid email or password (" << attempt << "/3).\n";
    }
    cout << "  Too many failed attempts. Returning to the main menu.\n";
}

void CLIController::registerFlow() {
    banner("REGISTER DRIVER ACCOUNT");
    std::string email = readLine("  Email: ");
    std::string plate = readLine("  License plate (2-8 letters/digits): ");
    std::string pw = readSecret("  Password (min 6 chars): ");
    std::string pw2 = readSecret("  Confirm password: ");
    if (pw != pw2) {
        cout << "  ! Passwords do not match. Account not created.\n";
        return;
    }
    Result r = sys_.registerDriver(email, pw, plate);
    cout << (r.ok ? "  OK: " : "  ! ") << r.message << (r.ok ? " You can now log in.\n" : "\n");
}

// ============================================================================ driver mode
void CLIController::displayDriverMenu() {
    Driver* d = driver();
    if (!d) return;
    while (current_) {
        sys_.tick();
        banner("DRIVER MENU");
        cout << "  Simulated time: " << fmtDateTime(Clock::now()) << "\n";
        current_->showDashboard();
        showNotifications();
        cout << "\n   1. Find stations / availability / directions\n"
             << "   2. Find the best available station for me\n"
             << "   3. Join a queue / reserve a station\n"
             << "   4. My queue status (leave queue)\n"
             << "   5. Start charging (claim my spot)\n"
             << "   6. Charging monitor (progress, finish & pay)\n"
             << "   7. Payments & saved card\n"
             << "   8. Notifications history\n"
             << "   9. Logout\n\n";
        int c = readChoice("  Select option: ", 1, 9);
        switch (c) {
            case 1: screenStations(); break;
            case 2: screenBestStation(); break;
            case 3: screenJoinQueue(); break;
            case 4: screenQueueStatus(); break;
            case 5: screenStartCharging(); break;
            case 6: screenChargingMonitor(); break;
            case 7: screenPayments(); break;
            case 8: screenNotifications(); break;
            case 9:
                cout << "\n  Logged out.\n";
                persist();
                return;
        }
        persist();
    }
}

// ---- FR-1 / FR-9
void CLIController::screenStations() {
    banner("STATION DISCOVERY");
    printStationTable();
    cout << "\n  'Queue' = number of drivers waiting. Enter a station number/ID for directions.\n";
    std::string in = readLine("  Station for directions (Enter to go back): ");
    if (in.empty()) return;
    const ChargingStation* st = sys_.stations.findStation(resolveStationId(in));
    if (!st) {
        cout << "  ! Station '" << in << "' does not exist.\n";
        pause();
        return;
    }
    cout << "\n  Directions to " << st->stationId << " - " << st->locationName << ":\n    " << st->directions << "\n";
    if (st->status == StationStatus::MAINTENANCE) cout << "  Note: this station is under maintenance.\n";
    pause();
}

void CLIController::screenBestStation() {
    banner("BEST AVAILABLE STATION");
    const ChargingStation* best = nullptr;
    // 1) free station with no queue (fastest charger, then cheapest); 2) otherwise the shortest queue.
    for (const auto& st : sys_.stations.stations()) {
        if (st.status != StationStatus::AVAILABLE) continue;
        if (!best || st.powerKw > best->powerKw || (st.powerKw == best->powerKw && st.tariffRatePerKwh < best->tariffRatePerKwh))
            best = &st;
    }
    if (best) {
        cout << "  Available now: " << best->stationId << " - " << best->locationName << "\n"
             << "  Rate: " << money(best->tariffRatePerKwh) << "/kWh   Power: " << fixed(best->powerKw, 0) << " kW\n"
             << "  Directions: " << best->directions << "\n"
             << "  Use 'Start charging' to begin right away.\n";
    } else {
        const ChargingStation* shortest = nullptr;
        int shortestLen = 1 << 30;
        for (const auto& st : sys_.stations.stations()) {
            if (st.status == StationStatus::MAINTENANCE) continue;
            const ReservationQueue* q = sys_.stations.findQueue(st.stationId);
            int len = q ? q->size() : 0;
            if (len < shortestLen) { shortestLen = len; shortest = &st; }
        }
        if (!shortest) {
            cout << "  No stations are currently in service. Please try again later.\n";
        } else {
            cout << "  No station is free right now. Shortest queue: " << shortest->stationId << " - "
                 << shortest->locationName << " (" << shortestLen << " waiting).\n"
                 << "  Directions: " << shortest->directions << "\n"
                 << "  Choose 'Join a queue' to reserve your place.\n";
        }
    }
    pause();
}

// ---- FR-3
void CLIController::screenJoinQueue() {
    Driver* d = driver();
    banner("JOIN A QUEUE / RESERVE");
    printStationTable();
    std::string in = readLine("\n  Station to join (number or ID, Enter to cancel): ");
    if (in.empty()) return;
    Result r = sys_.joinQueue(d->id(), resolveStationId(in));
    cout << "\n  " << (r.ok ? "OK: " : "! ") << r.message << "\n";
    showNotifications();
    pause();
}

void CLIController::screenQueueStatus() {
    Driver* d = driver();
    banner("MY QUEUE STATUS");
    ReservationQueue* q = sys_.queueOfDriver(d->id());
    if (!q) {
        cout << "  You are not in any queue.\n";
        pause();
        return;
    }
    const ChargingStation* st = sys_.stations.findStation(q->stationId);
    const int pos = q->positionOf(d->id());
    cout << "  Station : " << q->stationId << " (" << (st ? st->locationName : "?") << ")\n"
         << "  Position: " << pos << " of " << q->size() << "   (vehicles ahead of you: " << (pos - 1) << ")\n";
    if (pos == 1 && st && st->status == StationStatus::RESERVED) {
        const QueueEntry& e = q->entries.front();
        long left = static_cast<long>(e.timerExpiry - Clock::now());
        cout << "  Hold    : your spot is READY. " << (left / 60) << "m " << (left % 60) << "s left to start charging.\n";
    } else if (pos == 1) {
        cout << "  You're next in line - the spot will be held for you when it frees up.\n";
    }
    cout << "\n  Queue (anonymized license plates):\n";
    auto names = q->getAnonymized();
    for (size_t i = 0; i < names.size(); ++i)
        cout << "    " << (i + 1) << ". " << names[i] << (q->entries[i].driverId == d->id() ? "   <-- you" : "") << "\n";
    cout << "\n   1. Leave this queue\n   2. Back\n";
    if (readChoice("  Select option: ", 1, 2) == 1) {
        Result r = sys_.leaveQueue(d->id());
        cout << "  " << (r.ok ? "OK: " : "! ") << r.message << "\n";
        pause();
    }
}

// ---- FR-2 / FR-6
void CLIController::screenStartCharging() {
    Driver* d = driver();
    banner("START CHARGING");
    if (sys_.sessionOfDriver(d->id())) {
        cout << "  You already have an active session. Use the Charging Monitor.\n";
        pause();
        return;
    }
    std::string sid;
    if (ReservationQueue* q = sys_.queueOfDriver(d->id())) {
        sid = q->stationId;
        cout << "  You are queued at " << sid << ".\n";
    } else {
        printStationTable();
        std::string in = readLine("\n  Station to charge at (number or ID, Enter to cancel): ");
        if (in.empty()) return;
        sid = resolveStationId(in);
    }
    Result can = sys_.canStartSession(d->id(), sid);
    if (!can.ok) {
        cout << "  ! " << can.message << "\n";
        showNotifications();
        pause();
        return;
    }
    const ChargingStation* st = sys_.stations.findStation(sid);

    // --- battery level: OCPP first, manual fallback (D-2 / FR-2)
    int pct = sys_.prepareTelemetry(sid);
    bool fromOcpp = false;
    if (pct >= 1 && pct <= 99) {
        fromOcpp = true;
        cout << "  Battery level read from the charger (OCPP): " << pct << "%\n";
    } else {
        cout << "  This charger cannot read your vehicle's battery. Please enter it manually.\n";
        while (true) {
            std::string in = readLine("  Current battery % (1-99, Enter to cancel): ");
            if (in.empty()) return;
            int v = 0;
            if (parseInt(in, v) && d->inputBatteryPercent(v)) {
                pct = v;
                break;
            }
            cout << "  ! Battery must be a whole number from 1 to 99.\n";
        }
    }

    // --- target
    int target = 80;
    while (true) {
        std::string in = readLine("  Target battery % (" + std::to_string(pct + 1) + "-100, Enter for 80): ");
        if (in.empty()) in = "80";
        if (parseInt(in, target) && target > pct && target <= 100) break;
        cout << "  ! Target must be above " << pct << "% and at most 100%.\n";
    }

    // --- pre-charge estimate (FR-6)
    ChargingSession preview;
    preview.startPct = pct;
    preview.targetPct = target;
    preview.powerKw = st->powerKw;
    preview.tariffRate = st->tariffRatePerKwh;
    cout << "\n  --- Pre-charge estimate (assumes a " << fixed(preview.batteryCapacityKwh, 0) << " kWh battery) ---\n"
         << "  Energy needed : " << fixed(preview.energyNeededKwh(target), 1) << " kWh\n"
         << "  Est. duration : " << preview.estimatedMinutes(target) << " minutes at " << fixed(st->powerKw, 0) << " kW\n"
         << "  Est. cost     : " << money(preview.calculateEstimate(target)) << " (" << money(st->tariffRatePerKwh)
         << "/kWh)\n\n";
    if (!readYesNo("  Start charging now?")) return;

    Result r = sys_.startSession(d->id(), sid, pct, target, fromOcpp);
    cout << "  " << (r.ok ? "OK: " : "! ") << r.message << "\n";
    if (r.ok) cout << "  Use the Charging Monitor to follow progress.\n";
    pause();
}

void CLIController::screenChargingMonitor() {
    Driver* d = driver();
    while (true) {
        sys_.tick();
        ChargingSession* s = sys_.sessionOfDriver(d->id());
        if (!s) {
            cout << "\n  You have no active charging session.\n";
            pause();
            return;
        }
        banner("CHARGING MONITOR");
        showNotifications();
        const double cur = s->currentPct();
        const int filled = static_cast<int>(cur / 5.0);
        const ChargingStation* st = sys_.stations.findStation(s->stationId);
        cout << "  Station   : " << s->stationId << " (" << (st ? st->locationName : "?") << ")\n"
             << "  Battery   : [" << std::string(static_cast<size_t>(filled), '#')
             << std::string(static_cast<size_t>(20 - filled), '.') << "] " << fixed(cur, 0) << "%  (target "
             << s->targetPct << "%, source: " << s->batterySource << ")\n"
             << "  Energy    : " << fixed(s->kwhDelivered, 2) << " kWh delivered\n"
             << "  Cost so far: " << money(s->cost()) << "\n";
        if (s->targetReached()) cout << "  Status    : TARGET REACHED - please finish and pay to free the spot.\n";
        else cout << "  Time left : about " << s->minutesRemaining() << " minutes\n";
        cout << "\n   1. Simulate 10 minutes of charging\n"
             << "   2. Simulate 30 minutes of charging\n"
             << "   3. Simulate a custom number of minutes\n"
             << "   4. Finish charging & pay\n"
             << "   5. Back\n\n";
        int c = readChoice("  Select option: ", 1, 5);
        if (c == 1) sys_.advanceTime(10);
        else if (c == 2) sys_.advanceTime(30);
        else if (c == 3) {
            int m = readChoice("  Minutes (1-600): ", 1, 600);
            sys_.advanceTime(m);
        } else if (c == 4) {
            Result r = sys_.finishSession(d->id());
            cout << "  " << (r.ok ? "OK: " : "! ") << r.message << "\n";
            persist();
            if (r.ok) screenCheckout(r.id);
            return;
        } else {
            return;
        }
        persist();
    }
}

// ---- FR-4 / FR-7 / NFR-1
std::string CLIController::collectNewCard(bool offerSave, bool& saved) {
    saved = false;
    cout << "  (Test cards: 4111 1111 1111 1111 = approved, 4000 0000 0000 0002 = declined)\n";
    while (true) {
        std::string number = readLine("  Card number (Enter to cancel): ");
        if (number.empty()) return "";
        std::string exp = readLine("  Expiry (MM/YY): ");
        std::string cvc = readSecret("  CVC: ");
        std::string token = sys_.gateway.generatePaymentToken(number, exp, cvc);  // raw data goes no further
        if (token.empty()) {
            cout << "  ! " << sys_.gateway.lastError() << "\n";
            continue;
        }
        cout << "  Card accepted: " << MockPaymentGateway::describeToken(token) << " (only a secure token is kept)\n";
        if (offerSave && readYesNo("  Save this card for future payments?")) saved = true;
        return token;
    }
}

void CLIController::screenCheckout(const std::string& txId) {
    Driver* d = driver();
    while (true) {
        Transaction* tx = sys_.findTransaction(txId);
        if (!tx || tx->paymentStatus == PaymentStatus::COMPLETED) {
            if (tx) cout << "\n" << sys_.buildReceipt(*tx);
            pause();
            return;
        }
        banner("PAYMENT CHECKOUT");
        cout << "  Transaction : " << tx->transactionId << "  (" << tx->stationId << ")\n"
             << "  Energy      : " << fixed(tx->kwhConsumed, 2) << " kWh\n"
             << "  Amount due  : " << money(tx->totalAmount) << "\n";
        if (tx->paymentStatus == PaymentStatus::DECLINED) cout << "  (previous attempt was declined)\n";
        cout << "\n";
        const bool hasSaved = !d->savedPaymentToken.empty();
        int opt = 1;
        if (hasSaved) cout << "   " << opt++ << ". Pay with saved card (" << MockPaymentGateway::describeToken(d->savedPaymentToken) << ")\n";
        cout << "   " << opt++ << ". Pay with a new card\n";
        cout << "   " << opt << ". Pay later\n\n";
        int c = readChoice("  Select option: ", 1, opt);

        std::string token;
        if (hasSaved && c == 1) token = d->savedPaymentToken;
        else if (c == opt) {
            cout << "  You can pay later from 'Payments & saved card'.\n";
            pause();
            return;
        } else {
            bool save = false;
            token = collectNewCard(true, save);
            if (token.empty()) continue;
            if (save) d->savedPaymentToken = token;
        }
        Result r = sys_.payTransaction(d->id(), txId, token);
        cout << "  " << (r.ok ? "OK: " : "! ") << r.message << "\n";
        persist();
    }
}

void CLIController::screenPayments() {
    Driver* d = driver();
    while (true) {
        banner("PAYMENTS & SAVED CARD");
        cout << "  Saved card: "
             << (d->savedPaymentToken.empty() ? std::string("none") : MockPaymentGateway::describeToken(d->savedPaymentToken))
             << "\n";
        auto owed = sys_.outstandingFor(d->id());
        cout << "  Outstanding payments: " << owed.size() << "\n\n"
             << "   1. Pay an outstanding balance\n"
             << "   2. View payment history / receipts\n"
             << "   3. Save a new card\n"
             << "   4. Remove saved card\n"
             << "   5. Back\n\n";
        int c = readChoice("  Select option: ", 1, 5);
        if (c == 1) {
            if (owed.empty()) {
                cout << "  Nothing to pay.\n";
                continue;
            }
            for (size_t i = 0; i < owed.size(); ++i)
                cout << "   " << (i + 1) << ". " << owed[i]->transactionId << "  " << money(owed[i]->totalAmount) << "  ("
                     << owed[i]->stationId << ", " << fmtDateTime(owed[i]->endTime) << ")\n";
            int pick = readChoice("  Which one? ", 1, static_cast<int>(owed.size()));
            screenCheckout(owed[static_cast<size_t>(pick - 1)]->transactionId);
        } else if (c == 2) {
            bool any = false;
            for (const auto& t : sys_.transactions) {
                if (t.driverId != d->id() || t.paymentStatus != PaymentStatus::COMPLETED) continue;
                any = true;
                cout << "\n" << sys_.buildReceipt(t);
            }
            if (!any) cout << "  No completed payments yet.\n";
            pause();
        } else if (c == 3) {
            bool dummy = false;
            std::string token = collectNewCard(false, dummy);
            if (!token.empty()) {
                d->savedPaymentToken = token;
                cout << "  OK: card saved (token only).\n";
            }
        } else if (c == 4) {
            if (d->savedPaymentToken.empty()) cout << "  No saved card.\n";
            else if (readYesNo("  Remove the saved card?")) {
                d->savedPaymentToken.clear();
                cout << "  OK: saved card removed.\n";
            }
        } else {
            return;
        }
        persist();
    }
}

void CLIController::screenNotifications() {
    banner("NOTIFICATIONS HISTORY");
    if (recentAlerts_.empty()) cout << "  No alerts this session.\n";
    for (const auto& a : recentAlerts_) cout << "  - " << a << "\n";
    pause();
}

// ============================================================================ administrator mode
void CLIController::displayAdminMenu() {
    while (current_) {
        sys_.tick();
        banner("ADMINISTRATOR MENU");
        cout << "  Simulated time: " << fmtDateTime(Clock::now()) << "\n";
        current_->showDashboard();
        showNotifications();
        cout << "\n   1. Station status dashboard\n"
             << "   2. Station overrides (maintenance / reopen / hold timeouts)\n"
             << "   3. Queue management (view / eject drivers)\n"
             << "   4. Weekly analytics report\n"
             << "   5. Demo tools (advance simulated clock)\n"
             << "   6. Logout\n\n";
        int c = readChoice("  Select option: ", 1, 6);
        switch (c) {
            case 1: screenAdminStations(); break;
            case 2: screenAdminOverrides(); break;
            case 3: screenAdminQueues(); break;
            case 4: screenAdminReport(); break;
            case 5: screenAdminDemoTools(); break;
            case 6:
                cout << "\n  Logged out.\n";
                persist();
                return;
        }
        persist();
    }
}

void CLIController::screenAdminStations() {
    banner("STATION STATUS DASHBOARD");
    cout << "  " << pad("ID", 8) << pad("Location", 22) << pad("Status", 13) << pad("In use by", 14) << padLeft("Batt", 5)
         << padLeft("Queue", 7) << padLeft("Hold", 6) << "\n  " << std::string(75, '-') << "\n";
    for (const auto& st : sys_.stations.stations()) {
        std::string who = "-", batt = "-";
        if (ChargingSession* s = sys_.sessionAtStation(st.stationId)) {
            who = "***-" + ReservationQueue::maskPlate(sys_.findDriver(s->driverId) ? sys_.findDriver(s->driverId)->licensePlate : "");
            batt = fixed(s->currentPct(), 0) + "%";
        }
        const ReservationQueue* q = sys_.stations.findQueue(st.stationId);
        cout << "  " << pad(st.stationId, 8) << pad(st.locationName, 22) << pad(toString(st.status), 13) << pad(who, 14)
             << padLeft(batt, 5) << padLeft(std::to_string(q ? q->size() : 0), 7)
             << padLeft(std::to_string(sys_.holdMinutesFor(st)) + "m", 6) << "\n";
        if (st.status == StationStatus::MAINTENANCE && !st.maintenanceNote.empty())
            cout << "          note: " << st.maintenanceNote << "\n";
    }
    cout << "\n  Global default hold timeout: " << sys_.defaultTimeoutMinutes << " minutes.\n";
    pause();
}

void CLIController::screenAdminOverrides() {
    while (true) {
        banner("STATION OVERRIDE CONTROLS");
        printStationTable();
        cout << "\n   1. Set a station to MAINTENANCE (unavailable)\n"
             << "   2. Reopen a station (set AVAILABLE)\n"
             << "   3. Set a station's reservation hold timeout\n"
             << "   4. Set the global reservation hold timeout\n"
             << "   5. Back\n\n";
        int c = readChoice("  Select option: ", 1, 5);
        if (c == 5) return;
        if (c == 4) {
            int m = readChoice("  New global timeout in minutes (1-120): ", 1, 120);
            Result r = sys_.setDefaultTimeout(m);
            cout << "  " << (r.ok ? "OK: " : "! ") << r.message << "\n";
            persist();
            continue;
        }
        std::string sid = resolveStationId(readLine("  Station number/ID (Enter to cancel): "));
        if (sid.empty()) continue;
        Result r;
        if (c == 1) {
            std::string note = readLine("  Reason / fault note (optional): ");
            r = sys_.setStationMaintenance(sid, note);
        } else if (c == 2) {
            r = sys_.reopenStation(sid);
        } else {
            int m = readChoice("  Timeout minutes (0 = use global default, max 120): ", 0, 120);
            r = sys_.setStationTimeout(sid, m);
        }
        cout << "  " << (r.ok ? "OK: " : "! ") << r.message << "\n";
        persist();
    }
}

void CLIController::screenAdminQueues() {
    auto* admin = dynamic_cast<Administrator*>(current_);
    while (true) {
        banner("QUEUE MANAGEMENT");
        bool any = false;
        for (const auto& q : sys_.stations.queues()) {
            if (q.empty()) continue;
            any = true;
            const ChargingStation* st = sys_.stations.findStation(q.stationId);
            cout << "  " << q.stationId << " - " << (st ? st->locationName : "?") << " [" << (st ? toString(st->status) : "?")
                 << "], " << q.size() << " waiting\n";
            auto names = q.getAnonymized();
            for (size_t i = 0; i < names.size(); ++i) {
                cout << "     " << (i + 1) << ". " << names[i];
                if (i == 0 && st && st->status == StationStatus::RESERVED) {
                    long left = static_cast<long>(q.entries[0].timerExpiry - Clock::now());
                    cout << "   (hold: " << std::max(0L, left / 60) << "m " << std::max(0L, left % 60) << "s left)";
                }
                cout << "\n";
            }
        }
        if (!any) cout << "  All queues are empty.\n";
        cout << "\n   1. Eject a driver from a queue\n   2. Back\n\n";
        if (readChoice("  Select option: ", 1, 2) == 2) return;
        if (!any) continue;

        std::string sid = resolveStationId(readLine("  Station number/ID: "));
        ReservationQueue* q = sys_.stations.findQueue(sid);
        if (!q || q->empty()) {
            cout << "  ! No queue entries at '" << sid << "'.\n";
            continue;
        }
        int pos = readChoice("  Queue position to remove (1-" + std::to_string(q->size()) + "): ", 1, q->size());
        const std::string driverId = q->entries[static_cast<size_t>(pos - 1)].driverId;
        const std::string label = q->getAnonymized()[static_cast<size_t>(pos - 1)];
        if (!readYesNo("  Remove " + label + " from the queue at " + q->stationId + "?")) continue;
        bool ok = admin && admin->ejectDriver(driverId);
        cout << "  " << (ok ? "OK: driver removed; an automated alert with your contact details was sent.\n"
                            : "! Could not remove that driver.\n");
        persist();
    }
}

void CLIController::screenAdminReport() {
    auto* admin = dynamic_cast<Administrator*>(current_);
    banner("WEEKLY ANALYTICS");
    if (admin) admin->generateWeeklyReport();
    if (readYesNo("\n  Export this report to a text file?")) {
        Result r = sys_.exportWeeklyReport();
        cout << "  " << (r.ok ? "OK: " : "! ") << r.message << "\n";
    }
    pause();
}

void CLIController::screenAdminDemoTools() {
    banner("DEMO TOOLS");
    cout << "  Fast-forward the simulated clock to test hold expiry and charging progress.\n"
         << "  Active sessions keep charging while time passes.\n\n";
    int m = readChoice("  Minutes to advance (1-1440): ", 1, 1440);
    sys_.advanceTime(m);
    cout << "  Clock is now " << fmtDateTime(Clock::now()) << ".\n";
    showNotifications();
    pause();
}
