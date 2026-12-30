#pragma once
#include "rental.h"

namespace rental {

const int closingHour = 21;
Minute closingTime(Minute at); // в данный день

struct RentalPrice {
    Minute due; // срок возврата
    Money amount; // стоимость аренды
};

// интерфейс стратегий расчёта стоимости и срока проката
class RentalPricing {
public:
    virtual ~RentalPricing() = default;
    virtual RentalPrice calculate(const Item& item, Minute start, int hours) const = 0; // цена и время возврата
};

const RentalPricing& pricing(Tariff tariff); /// выбор стратегии расчета

} // namespace rental
