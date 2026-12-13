#include "contract.h"
#include <algorithm>
#include <array>
#include <utility>
namespace rental {
std::string label(Status s) {
    static constexpr std::array<const char*, 4> names{"На руках", "Просрочен", "К оплате", "Закрыт"};
    return names.at(static_cast<std::size_t>(s));
}
Contract::Contract(int id, Terms t, Minute start, int days, std::optional<Minute> returned,
                   std::optional<Minute> paid)
    : id_(id), terms_(std::move(t)), start_(start), days_(days), returned_(returned), paid_(paid),
      rule_(policy(terms_.plan)) {
    if (days < 1 || days > maxDays)
        throw Invalid("Срок проката — от 1 до 365 суток.");
    if (id <= 0 || terms_.rate < 1 || terms_.rate > 100000 || start < 0 || start > lastMinute ||
        due() > lastMinute)
        throw Invalid("Некорректные условия договора.");
    if (returned && (*returned < start || *returned > lastMinute))
        throw Invalid("Проверьте дату возврата.");
    if (paid && (!returned || *paid < *returned || *paid > lastMinute || *returned <= due()))
        throw Invalid("Проверьте оплату штрафа.");
}
Minute Contract::late(Minute at) const {
    const Minute end = returned_.value_or(at);
    return end > due() ? end - due() : 0;
}
Money Contract::fine(Minute at) const {
    if (at < 0 || at > lastMinute)
        throw Invalid("Проверьте дату расчёта.");
    return rule_->charge(late(at), terms_.rate);
}
Status Contract::status(Minute at) const {
    if (!returned_)
        return at > due() ? Status::Overdue : Status::Active;
    return !paid_ && late(at) > 0 ? Status::Debt : Status::Closed;
}
void Contract::extend(int days, Minute at) {
    if (status(at) != Status::Active || at < start_)
        throw Conflict("Продлить можно только действующий договор без просрочки.");
    if (days < 1 || days > maxDays - days_ || due() + day * days > lastMinute)
        throw Invalid("Добавьте минимум сутки. Общий срок не должен превышать 365 суток.");
    days_ += days;
}
void Contract::receive(Minute at) {
    if (returned_)
        throw Conflict("Инвентарь уже принят.");
    if (at < start_ || at > lastMinute)
        throw Invalid("Проверьте время возврата.");
    returned_ = at;
}
void Contract::settle(Minute at) {
    if (status(at) != Status::Debt)
        throw Conflict("Нет неоплаченного штрафа.");
    if (at < *returned_ || at > lastMinute)
        throw Invalid("Проверьте время оплаты.");
    paid_ = at;
}
std::ostream& operator<<(std::ostream& out, const Contract& c) {
    return out << "№ " << c.id_ << " · " << c.terms_.name << " · " << c.terms_.title << " · до "
               << date(c.due()) << " · " << c.rent() << " ₽";
}
} // namespace rental
