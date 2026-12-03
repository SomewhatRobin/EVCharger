// persistence.h - DataLoader / DataSaver: local flat-file JSON persistence (see "File Storage" design).
//   users.json, stations.json, queues.json, transactions.json   (as specified in the design document)
//   sessions.json (active charging sessions) and config.json     (small additions so state survives restarts)
#pragma once
#include <string>

#include "system.h"

class DataLoader {
public:
    // Reads every JSON file in `dir`. Missing files are created from seed/demo data.
    // Throws std::runtime_error if a file exists but cannot be parsed (we never overwrite bad data).
    static void loadAll(ChargingSystem& sys, const std::string& dir);
};

class DataSaver {
public:
    // Serialises the in-memory state back to JSON (write to temp file, then rename => no half-written files).
    static bool saveAll(const ChargingSystem& sys);
};
