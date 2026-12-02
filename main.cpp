// main.cpp - EV Charging Reservation System (console application)
// Usage: ./ev_charging [data_directory]      (default: ./data)
#include <iostream>

#include "cli.h"
#include "persistence.h"
#include "system.h"

int main(int argc, char** argv) {
    const std::string dataDir = (argc > 1) ? argv[1] : "data";

    ChargingSystem system;
    try {
        DataLoader::loadAll(system, dataDir);  // hydrate in-memory objects from the JSON files
    } catch (const std::exception& e) {
        std::cerr << "Failed to load data from '" << dataDir << "': " << e.what() << "\n"
                  << "Fix or remove the offending file and start again (your data was NOT overwritten).\n";
        return 2;
    }

    CLIController cli(system);
    try {
        cli.runMainMenu();
    } catch (const EndOfInput&) {
        std::cout << "\n  Input closed - saving and exiting.\n";
    }
    DataSaver::saveAll(system);  // serialise state back to disk on shutdown
    return 0;
}
