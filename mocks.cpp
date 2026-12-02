#include "mocks.h"

#include <ctime>

#include "util.h"

// ---------------------------------------------------------------- PaymentStatus
std::string toString(PaymentStatus s) {
    switch (s) {
        case PaymentStatus::PENDING: return "PENDING";
        case PaymentStatus::COMPLETED: return "COMPLETED";
        case PaymentStatus::DECLINED: return "DECLINED";
    }
    return "PENDING";
}

bool parsePaymentStatus(const std::string& text, PaymentStatus& out) {
    const std::string t = util::upper(text);
    if (t == "PENDING") out = PaymentStatus::PENDING;
    else if (t == "COMPLETED") out = PaymentStatus::COMPLETED;
    else if (t == "DECLINED") out = PaymentStatus::DECLINED;
    else return false;
    return true;
}

// ---------------------------------------------------------------- MockPaymentGateway
MockPaymentGateway::MockPaymentGateway(double rate)
    : supportedCardTypes{"VISA", "MASTERCARD", "AMEX"}, simulatedFailureRate(rate), rng_(std::random_device{}()) {}

bool MockPaymentGateway::luhnValid(const std::string& digits) {
    int sum = 0;
    bool dbl = false;
    for (int i = static_cast<int>(digits.size()) - 1; i >= 0; --i) {
        int d = digits[static_cast<size_t>(i)] - '0';
        if (dbl) {
            d *= 2;
            if (d > 9) d -= 9;
        }
        sum += d;
        dbl = !dbl;
    }
    return sum % 10 == 0;
}

std::string MockPaymentGateway::cardBrand(const std::string& digits) {
    if (digits.empty()) return "";
    if (digits[0] == '4') return "VISA";
    if (digits.size() >= 2) {
        int p2 = (digits[0] - '0') * 10 + (digits[1] - '0');
        if (p2 == 34 || p2 == 37) return "AMEX";
        if (p2 >= 51 && p2 <= 55) return "MASTERCARD";
        if (p2 >= 22 && p2 <= 27) return "MASTERCARD";
    }
    return "";
}

std::string MockPaymentGateway::generatePaymentToken(const std::string& cardNumber, const std::string& expDate,
                                                     const std::string& cvc) {
    lastError_.clear();

    // --- card number: strip spaces/dashes, then digits only
    std::string digits;
    for (char c : cardNumber) {
        if (c == ' ' || c == '-') continue;
        if (!std::isdigit(static_cast<unsigned char>(c))) {
            lastError_ = "Card number may only contain digits.";
            return "";
        }
        digits += c;
    }
    if (digits.size() < 13 || digits.size() > 19) {
        lastError_ = "Card number must contain 13-19 digits.";
        return "";
    }
    if (!luhnValid(digits)) {
        lastError_ = "Card number failed validation check.";
        return "";
    }
    const std::string brand = cardBrand(digits);
    bool supported = false;
    for (const auto& t : supportedCardTypes)
        if (t == brand) supported = true;
    if (brand.empty() || !supported) {
        lastError_ = "Unsupported card type (accepted: VISA, MASTERCARD, AMEX).";
        return "";
    }

    // --- expiry MM/YY
    int mm = 0, yy = 0;
    if (expDate.size() != 5 || expDate[2] != '/' || !util::isDigits(expDate.substr(0, 2)) ||
        !util::isDigits(expDate.substr(3, 2))) {
        lastError_ = "Expiry date must be in MM/YY format.";
        return "";
    }
    mm = std::stoi(expDate.substr(0, 2));
    yy = 2000 + std::stoi(expDate.substr(3, 2));
    if (mm < 1 || mm > 12) {
        lastError_ = "Expiry month must be 01-12.";
        return "";
    }
    DateTime nowT = Clock::now();
    std::tm* nowTm = std::gmtime(&nowT);
    int curYear = nowTm->tm_year + 1900, curMonth = nowTm->tm_mon + 1;
    if (yy < curYear || (yy == curYear && mm < curMonth)) {
        lastError_ = "This card has expired.";
        return "";
    }

    // --- CVC
    const size_t cvcLen = (brand == "AMEX") ? 4 : 3;
    if (cvc.size() != cvcLen || !util::isDigits(cvc)) {
        lastError_ = "CVC must be " + std::to_string(cvcLen) + " digits.";
        return "";
    }

    return "tok_mock_" + util::lower(brand) + "_" + digits.substr(digits.size() - 4);
}

PaymentStatus MockPaymentGateway::processCharge(const std::string& paymentToken, double amount) {
    if (paymentToken.rfind("tok_mock_", 0) != 0) return PaymentStatus::DECLINED;  // not one of our tokens
    if (amount <= 0.0) return PaymentStatus::DECLINED;
    const std::string suffix = "_0002";
    if (paymentToken.size() >= suffix.size() &&
        paymentToken.compare(paymentToken.size() - suffix.size(), suffix.size(), suffix) == 0)
        return PaymentStatus::DECLINED;
    if (simulatedFailureRate > 0.0) {
        std::uniform_real_distribution<double> dist(0.0, 1.0);
        if (dist(rng_) < simulatedFailureRate) return PaymentStatus::DECLINED;
    }
    return PaymentStatus::COMPLETED;
}

std::string MockPaymentGateway::describeToken(const std::string& token) {
    // tok_mock_<brand>_<last4>
    const std::string prefix = "tok_mock_";
    if (token.rfind(prefix, 0) != 0) return "saved card";
    std::string rest = token.substr(prefix.size());
    size_t us = rest.find('_');
    if (us == std::string::npos) return "saved card";
    return util::upper(rest.substr(0, us)) + " ending in " + rest.substr(us + 1);
}

// ---------------------------------------------------------------- MockOCPPSimulator
void MockOCPPSimulator::registerStation(const std::string& id, bool supports) { hardwareRegistry[id] = supports; }

bool MockOCPPSimulator::supportsOCPP(const std::string& id) const {
    auto it = hardwareRegistry.find(id);
    return it != hardwareRegistry.end() && it->second;
}

int MockOCPPSimulator::readBatteryPercentage(const std::string& id) const {
    if (!supportsOCPP(id)) return -1;
    auto it = simulatedBatteryLevels.find(id);
    if (it == simulatedBatteryLevels.end()) return -1;
    return it->second;
}

void MockOCPPSimulator::plugInVehicle(const std::string& id, int percent) { setBatteryLevel(id, percent); }

void MockOCPPSimulator::setBatteryLevel(const std::string& id, int percent) {
    if (percent < 1) percent = 1;
    if (percent > 100) percent = 100;
    simulatedBatteryLevels[id] = percent;
}

void MockOCPPSimulator::unplugVehicle(const std::string& id) { simulatedBatteryLevels.erase(id); }
