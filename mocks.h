// mocks.h - Mock Service Classes that stand in for external systems:
//   * MockPaymentGateway  -> replaces a processor such as Stripe (FR-4, FR-7, NFR-1)
//   * MockOCPPSimulator   -> replaces charger hardware speaking OCPP (FR-2, D-2)
#pragma once
#include <map>
#include <random>
#include <string>
#include <vector>

enum class PaymentStatus { PENDING, COMPLETED, DECLINED };

std::string toString(PaymentStatus s);
bool parsePaymentStatus(const std::string& text, PaymentStatus& out);

class MockPaymentGateway {
public:
    explicit MockPaymentGateway(double simulatedFailureRate = 0.0);

    std::vector<std::string> supportedCardTypes;  // "VISA", "MASTERCARD", "AMEX"
    double simulatedFailureRate;                  // 0.0 - 1.0, used to test declined-card flows

    // Validates basic card syntax (digits, Luhn, expiry, CVC) and returns a non-sensitive
    // token such as "tok_mock_visa_4321". Returns "" on failure (see lastError()).
    // The raw card number / CVC are never stored anywhere.
    std::string generatePaymentToken(const std::string& cardNumber, const std::string& expDate,
                                     const std::string& cvc);

    // Simulates an authorization request.
    //  - tokens ending in "_0002" are always declined (like a processor's "declined" test card)
    //  - otherwise declined randomly with probability simulatedFailureRate
    PaymentStatus processCharge(const std::string& paymentToken, double amount);

    const std::string& lastError() const { return lastError_; }

    // "tok_mock_visa_4321" -> "VISA ending in 4321"
    static std::string describeToken(const std::string& token);
    static std::string cardBrand(const std::string& digits);  // "", "VISA", "MASTERCARD", "AMEX"
    static bool luhnValid(const std::string& digits);

private:
    std::string lastError_;
    std::mt19937 rng_;
};

class MockOCPPSimulator {
public:
    std::map<std::string, bool> hardwareRegistry;       // stationID -> supports vehicle telematics
    std::map<std::string, int> simulatedBatteryLevels;  // stationID -> battery % of the plugged-in car

    void registerStation(const std::string& stationID, bool supportsTelematics);
    bool supportsOCPP(const std::string& stationID) const;

    // Returns the simulated battery % (1-100) when the charger supports OCPP and a vehicle is
    // connected; otherwise -1, which tells the CLI to prompt the driver for manual entry.
    int readBatteryPercentage(const std::string& stationID) const;

    // Test/demo helpers that emulate a car being (un)plugged or charging.
    void plugInVehicle(const std::string& stationID, int percent);
    void setBatteryLevel(const std::string& stationID, int percent);
    void unplugVehicle(const std::string& stationID);
};
