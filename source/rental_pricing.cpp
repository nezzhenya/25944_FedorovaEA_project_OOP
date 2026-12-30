#include "rental_pricing.h"

namespace rental {
namespace {

Minute checkedClosingTime(Minute start) {
    const Minute closing = closingTime(start);
    if (start >= closing)
        throw Invalid("Пункт проката уже закрыт.");
    return closing;
}

class HourlyPricing : public RentalPricing {
public:
    RentalPrice calculate(const Item& item, Minute start, int hours) const override {
        checkedClosingTime(start);
        if (hours < 1 || hours > Contract::maxHours)
            throw Invalid("Введите срок от 1 до 8760 часов.");
        const Minute due = start + hours * 60;
        const Money amount = Money(item.hourlyRate) * hours;
        return {due, amount};
    }
};

class UntilClosingPricing final : public RentalPricing {
public:
    RentalPrice calculate(const Item& item, Minute start, int) const override {
        const Minute due = checkedClosingTime(start);
        return {due, item.closingRate};
    }
};

} // namespace

const RentalPricing& pricing(Tariff tariff) {
    static const HourlyPricing hourly; // объект стратегии час
    static const UntilClosingPricing untilClosing; // объект стратегии закрытие
    switch (tariff) {
    case Tariff::Hourly: return hourly;
    case Tariff::UntilClosing: return untilClosing;
    }
    throw Invalid("Неизвестный тариф проката.");
}

std::string label(Tariff tariff) {
    switch (tariff) {
    case Tariff::Hourly: return "Почасовой";
    case Tariff::UntilClosing: return "До закрытия";
    }
    throw Invalid("Неизвестный тариф проката.");
}

} // namespace rental
