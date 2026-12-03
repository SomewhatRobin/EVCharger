# EV Charging Reservation System (C++17 console application)

Implementation of **Topic 1 – EV Charging Reservation System** from the Software Engineering Capstone
document. Drivers locate chargers, reserve/queue, monitor charging and pay; administrators manage stations,
queues and reports. No external libraries or database are required – JSON, SHA-256 and the mock services
are all included.

## Build & run

```bash
make            # builds ./ev_charging and ./tests
make test       # runs the automated test plan (253 checks)
./ev_charging   # data is kept in ./data   (or: ./ev_charging /path/to/dir)
```
Requires g++ 9+ (C++17, `<filesystem>`). On first start the program creates the JSON files with demo data.

### Demo accounts

| Role          | Email                 | Password   | Notes                                   |
|---------------|-----------------------|------------|-----------------------------------------|
| Administrator | admin@stemboost.org   | admin123   |                                         |
| Driver        | driver1@example.com   | driver123  | plate 7XYZ894, saved card (VISA 4321)   |
| Driver        | driver2@example.com   | driver123  | plate 4DEF7894 (same last-4 as driver1 → tests the `-1`/`-2` suffix) |
| Driver        | driver3@example.com   | driver123  | plate 6GHI1234                          |
| Driver        | driver4@example.com   | driver123  | plate 9JKL5521                          |

Test cards (mock gateway): `4111 1111 1111 1111` approved · `4000 0000 0000 0002` declined ·
`5555 5555 5555 4444` Mastercard · `3782 822463 10005` Amex. Any future expiry (MM/YY) and a 3-digit CVC (4 for Amex).

### Try the 10-minute hold timeout
1. Driver 2 starts charging at station 1; Driver 1 joins station 1's queue.
2. Driver 2 finishes & pays → Driver 1's spot is **held** and an alert appears.
3. Log in as admin → *Demo tools* → advance 11 minutes → the hold expires and passes to the next driver.

## Project layout

| File | Contents (UML class / design item) |
|---|---|
| `main.cpp` | Start-up: `DataLoader` → `CLIController` → `DataSaver` |
| `cli.h/.cpp` | `CLIController` – `runMainMenu`, `displayDriverMenu`, `displayAdminMenu` and all screens |
| `models.h/.cpp` | `User`, `Driver`, `Administrator`, `ChargingStationManager`, `ChargingStation`, `ReservationQueue`, `QueueEntry`, `ChargingSession`, `Transaction` |
| `system.h/.cpp` | `ChargingSystem` – every business rule (queues, hold timer, sessions, payment, admin overrides, weekly report) |
| `mocks.h/.cpp` | `MockPaymentGateway`, `MockOCPPSimulator` |
| `persistence.h/.cpp` | `DataLoader` / `DataSaver` + seed data (JSON files) |
| `json.h`, `sha256.h`, `util.h` | Self-contained JSON, SHA-256 and clock/time helpers |
| `tests.cpp` | Test plan: unit → integration → system/boundary |

Persistent files (in the data directory): `users.json`, `stations.json`, `queues.json`, `transactions.json`
as specified in the design, plus two small additions so a restart never loses state: `sessions.json`
(active charging sessions) and `config.json` (global hold timeout).

## Requirements traceability

| Requirement | Where it is implemented |
|---|---|
| FR-1 Station discovery & navigation | Driver menu 1 & 2 (`screenStations`, `screenBestStation`) – status, tariff, queue length, text directions |
| FR-2 / D-2 Battery telematics + manual fallback | `ChargingStation::getBatteryTelem`, `MockOCPPSimulator`, `screenStartCharging` (manual 1–99 %) |
| FR-3 / FR-9 Queue, position, vehicles ahead | `ChargingSystem::joinQueue`, queue status screen |
| FR-3 Notify when next in line | `ChargingSystem::tick` → per-user alert buffer (shown at the next menu, persisted) |
| FR-4 / FR-7 Payment & tokenization | `MockPaymentGateway`, `Transaction::processToken` (charged once), checkout screen, saved-card option |
| FR-5.1/5.2 Admin set unavailable / available | `setStationMaintenance`, `reopenStation` (only unoccupied, unreserved stations) |
| FR-5.3 Admin ejects driver + notification with contact info | `Administrator::ejectDriver` → `ChargingSystem::ejectDriver` |
| FR-5.4 10-minute timeout (global default + per-station override) | `QueueEntry::checkExpired`, `tick`, `setStationTimeout`, `setDefaultTimeout` |
| FR-6 Pre-charge cost & time estimate | `ChargingSession::calculateEstimate / estimatedMinutes` |
| FR-8 Weekly usage, throughput, revenue report | `Administrator::generateWeeklyReport`, `buildWeeklyReport`, export to `reports/` |
| A-1 Anonymized queues (`***-1234`, `-1/-2` suffix) | `ReservationQueue::getAnonymized` |
| A-4 Idle tracking / maintenance flags | report lists unused & maintenance stations; maintenance note on stations |
| NFR-1 Payment data security | only mock tokens are stored; raw card number / CVC are never kept (CVC input is hidden) |
| NFR-2 Account data security | passwords stored as SHA-256 hashes |
| NFR-3 Admin must enter password | separate administrator login; role is checked and failures are generic (3 attempts) |
| Separate driver / admin modes | main menu options 1 and 2; each role has its own menu |

## Design decisions / small deviations from the UML
* `Driver::inputBatteryPercent` returns `bool` (the document shows `void`) so out-of-range input (e.g. -5 %, 110 %) is rejected.
* A driver may hold only one queue place or session at a time. Joining the queue of a free station reserves it (the 10-minute hold starts immediately).
* An **occupied** station cannot be set to maintenance mid-charge; a **reserved** one can (the queue is kept and the hold restarts on reopening).
* Estimates assume a 60 kWh battery and the station's rated power (the vehicle is not modelled further).
* Time can be fast-forwarded (admin *Demo tools* or the driver's charging monitor) so timers and charging can be demonstrated without waiting.
* Passwords use plain SHA-256 as specified in the design; a salted/slow hash (bcrypt/Argon2) is recommended for a real deployment.
