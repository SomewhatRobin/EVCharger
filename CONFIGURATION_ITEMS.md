# Configuration Items (working document)

| ID | Configuration Item | Type | Version | Owner role | Notes |
|----|--------------------|------|---------|------------|-------|
| CI-01 | Software Engineering Capstone Project (requirements, design, test plan) | Document | Sprint 2 | A / B | Source of all requirements |
| CI-02 | `models.h`, `models.cpp` | Source | 1.0 | C | UML domain classes |
| CI-03 | `system.h`, `system.cpp` | Source | 1.0 | C | Business rules |
| CI-04 | `mocks.h`, `mocks.cpp` | Source | 1.0 | C | Mock payment gateway + OCPP simulator |
| CI-05 | `persistence.h`, `persistence.cpp` | Source | 1.0 | C | DataLoader / DataSaver, seed data |
| CI-06 | `cli.h`, `cli.cpp`, `main.cpp` | Source | 1.0 | C | Console UI |
| CI-07 | `json.h`, `sha256.h`, `util.h` | Source | 1.0 | C | Helpers (no third-party code) |
| CI-08 | `tests.cpp` | Test | 1.0 | D | 253 automated checks (unit / integration / system / boundary) |
| CI-09 | `Makefile` | Build | 1.0 | C | `make`, `make test` |
| CI-10 | `users.json`, `stations.json`, `queues.json`, `transactions.json` | Data | schema 1 | C | Persistent state defined in the design |
| CI-11 | `sessions.json`, `config.json` | Data | schema 1 | C | Additions: active sessions, global hold timeout |
| CI-12 | `README.md` | Document | 1.0 | D | Build/run guide + requirements traceability |

Change control: any change to a CI is made on a branch, must keep `make test` green, and must be re-listed here with a new version number.
