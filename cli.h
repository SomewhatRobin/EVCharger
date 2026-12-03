// cli.h - CLIController: all console menus. Contains no business rules; it only calls ChargingSystem.
#pragma once
#include <string>
#include <vector>

#include "system.h"

// Thrown when stdin closes (Ctrl-D / end of a piped script) so the program can save and exit cleanly.
struct EndOfInput {};

class CLIController {
public:
    explicit CLIController(ChargingSystem& sys) : sys_(sys) {}

    void runMainMenu();       // login / register / exit
    void displayDriverMenu(); // driver mode loop
    void displayAdminMenu();  // administrator mode loop

private:
    ChargingSystem& sys_;
    User* current_ = nullptr;
    std::vector<std::string> recentAlerts_;  // alerts already shown this login (for the Notifications screen)

    // ---- input helpers
    std::string readLine(const std::string& prompt);
    std::string readSecret(const std::string& prompt);  // no echo on a real terminal
    int readChoice(const std::string& prompt, int lo, int hi);
    bool readYesNo(const std::string& prompt);
    std::string resolveStationId(const std::string& input) const;  // "1" -> "stn_01"
    void pause();
    void persist();

    // ---- shared output helpers
    void banner(const std::string& title) const;
    void showNotifications();
    void printStationTable() const;
    Driver* driver() const;

    // ---- main menu
    void loginFlow(UserRole role);
    void registerFlow();

    // ---- driver screens
    void screenStations();
    void screenBestStation();
    void screenJoinQueue();
    void screenQueueStatus();
    void screenStartCharging();
    void screenChargingMonitor();
    void screenCheckout(const std::string& txId);
    void screenPayments();
    void screenNotifications();
    std::string collectNewCard(bool offerSave, bool& saved);

    // ---- admin screens
    void screenAdminStations();
    void screenAdminOverrides();
    void screenAdminQueues();
    void screenAdminReport();
    void screenAdminDemoTools();
};
