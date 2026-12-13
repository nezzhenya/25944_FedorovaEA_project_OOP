#include "policy.h"
namespace rental {
namespace {
void validate(Minute late, int rate) {
    if (late < 0 || late > lastMinute || rate < 1 || rate > 100000)
        throw Invalid("Неверный тариф или период просрочки.");
}
class Hourly final : public FinePolicy {
public:
    Money charge(Minute late, int rate) const override {
        validate(late, rate);
        // round the total once
        return (((late + 59) / 60) * rate + 23) / 24;
    }
    std::string label() const override { return "По часам"; }
};
class Daily final : public FinePolicy {
public:
    Money charge(Minute late, int rate) const override {
        validate(late, rate);
        return ((late + day - 1) / day) * rate;
    }
    std::string label() const override { return "По суткам"; }
};
} // namespace
std::shared_ptr<const FinePolicy> policy(Plan plan) {
    static const std::shared_ptr<const FinePolicy> byHour = std::make_shared<Hourly>();
    static const std::shared_ptr<const FinePolicy> byDay = std::make_shared<Daily>();
    if (plan == Plan::Hourly)
        return byHour;
    if (plan == Plan::Daily)
        return byDay;
    throw Invalid("Неизвестный способ начисления штрафа.");
}
} // namespace rental
