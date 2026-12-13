#include "desk.h"
#include <algorithm>
#include <numeric>
#include <set>
#include <tuple>
#include <unordered_map>
#include <utility>
namespace rental {
namespace {
template <class T, class Predicate> bool contains(const Registry<T>& records, Predicate matches) {
    return std::any_of(records.rows().begin(), records.rows().end(),
                       [&matches](const std::pair<const int, T>& row) { return matches(row.second); });
}
std::string normalizeCode(std::string code) {
    code = clean(std::move(code));
    if (code.size() > 24)
        throw Invalid("Номер длиннее 24 символов.");
    for (char& c : code) {
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
        if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') && c != '-')
            throw Invalid("В номере допустимы латинские буквы, цифры и дефис.");
    }
    return code;
}
} // namespace
int RentalDesk::candidate(int id) const {
    if (id)
        return id;
    if (next_ > 1000000)
        throw Conflict("Исчерпан диапазон номеров.");
    return next_;
}
int RentalDesk::client(std::string name, std::string phone, int id) {
    if (id)
        clients_.get(id);
    Client c{candidate(id), clean(std::move(name)), phoneNumber(clean(std::move(phone)))};
    if (contains(clients_,
                 [&c](const Client& other) { return other.id != c.id && other.phone == c.phone; }))
        throw Conflict("Этот телефон уже зарегистрирован.");
    const int key = c.id;
    clients_.rows_.insert_or_assign(key, std::move(c));
    if (!id)
        ++next_;
    return key;
}
int RentalDesk::item(std::string code, std::string name, std::string category, int rate, int id) {
    const bool service = id && items_.get(id).service;
    if (rate < 1 || rate > 100000)
        throw Invalid("Тариф — от 1 до 100 000 рублей за сутки.");
    Item value{candidate(id),
               normalizeCode(std::move(code)),
               clean(std::move(name)),
               clean(std::move(category)),
               rate,
               service};
    if (contains(items_, [&value](const Item& i) { return i.id != value.id && i.code == value.code; }))
        throw Conflict("Инвентарный номер уже занят.");
    const int key = value.id;
    items_.rows_.insert_or_assign(key, std::move(value));
    if (!id)
        ++next_;
    return key;
}
void RentalDesk::removeClient(int id) {
    clients_.get(id);
    if (contains(contracts_, [id](const Contract& c) { return c.terms().client == id; }))
        throw Conflict("У клиента есть история договоров. Удаление недоступно.");
    clients_.rows_.erase(id);
}
void RentalDesk::removeItem(int id) {
    items_.get(id);
    if (contains(contracts_, [id](const Contract& c) { return c.terms().item == id; }))
        throw Conflict("У инвентаря есть история договоров. Удаление недоступно.");
    items_.rows_.erase(id);
}
bool RentalDesk::busy(int id) const {
    return contains(contracts_,
                    [id](const Contract& c) { return c.terms().item == id && !c.returned(); });
}
void RentalDesk::maintenance(int id, bool enabled) {
    items_.get(id);
    if (busy(id))
        throw Conflict("Сначала оформите возврат.");
    items_.rows_.at(id).service = enabled;
}
Contract RentalDesk::quote(int client, int item, int days, Plan plan, Minute at) const {
    const Client& person = clients_.get(client);
    const Item& gear = items_.get(item);
    if (gear.service)
        throw Conflict("Инвентарь на обслуживании.");
    if (contains(contracts_, [item, at](const Contract& c) {
            return c.terms().item == item && (!c.returned() || *c.returned() > at);
        }))
        throw Conflict("Инвентарь уже выдан или дата выдачи раньше прошлого возврата.");
    return Contract(candidate(0),
                    {client, item, person.name, person.phone, gear.name, gear.code, gear.rate, plan},
                    at, days);
}
int RentalDesk::issue(int client, int item, int days, Plan plan, Minute at) {
    Contract c = quote(client, item, days, plan, at);
    contracts_.rows_.emplace(next_, std::move(c));
    return next_++;
}
Contract& RentalDesk::edit(int id) {
    contracts_.get(id);
    return contracts_.rows_.at(id);
}
void RentalDesk::extend(int id, int days, Minute at) {
    edit(id).extend(days, at);
}
void RentalDesk::receive(int id, Minute at, bool damaged) {
    Contract& c = edit(id);
    Item& gear = items_.rows_.at(c.terms().item);
    c.receive(at);
    gear.service = damaged;
}
void RentalDesk::settle(int id, Minute at) {
    edit(id).settle(at);
}
std::vector<int> RentalDesk::schedule(Minute at, std::optional<Status> status) const {
    // sort by due time, then id
    std::vector<std::tuple<Minute, int>> order;
    for (const auto& [id, contract] : contracts_.rows())
        if (!status || contract.status(at) == *status)
            order.emplace_back(contract.due(), id);
    std::sort(order.begin(), order.end());
    std::vector<int> ids;
    ids.reserve(order.size());
    for (const auto& entry : order)
        ids.push_back(std::get<1>(entry));
    return ids;
}
Summary RentalDesk::summary(Minute at) const {
    Summary result;
    result.available = static_cast<int>(
        std::count_if(items_.rows().begin(), items_.rows().end(),
                      [](const std::pair<const int, Item>& row) { return !row.second.service; }));
    return std::accumulate(contracts_.rows().begin(), contracts_.rows().end(), result,
                           [at](Summary s, const std::pair<const int, Contract>& row) {
                               const Contract& c = row.second;
                               s.rent += c.rent();
                               if (!c.returned()) {
                                   --s.available;
                                   ++s.active;
                               }
                               if (c.status(at) == Status::Overdue) {
                                   ++s.overdue;
                                   s.estimate += c.fine(at);
                               }
                               if (c.status(at) == Status::Debt)
                                   s.debt += c.fine(at);
                               if (c.paid())
                                   s.paid += c.fine(at);
                               return s;
                           });
}
// check closed rentals for overlaps too
void RentalDesk::validateHistory() const {
    std::unordered_map<int, Minute> ends;
    std::set<int> ids;
    for (const std::pair<const int, Client>& row : clients_.rows())
        ids.insert(row.first);
    for (const std::pair<const int, Item>& row : items_.rows()) {
        if (!ids.insert(row.first).second)
            throw Invalid("Совпали идентификаторы.");
    }
    for (const std::pair<const int, Contract>& row : contracts_.rows()) {
        const Contract& c = row.second;
        const Terms& t = c.terms();
        clients_.get(t.client);
        const Item& gear = items_.get(t.item);
        if (!ids.insert(row.first).second || t.client >= row.first || t.item >= row.first ||
            clean(t.name) != t.name || clean(t.title) != t.title || normalizeCode(t.code) != t.code ||
            phoneNumber(t.phone) != t.phone || (gear.service && !c.returned()) ||
            ends[t.item] > c.start())
            throw Invalid("Повреждена история договоров.");
        ends[t.item] = c.returned().value_or(lastMinute + 1);
    }
    if (next_ < 1 || next_ > 1000001 || (!ids.empty() && (*ids.begin() < 1 || *ids.rbegin() >= next_)))
        throw Invalid("Нарушена нумерация записей.");
}
void RentalDesk::resetDemo(Minute at) {
    RentalDesk fresh = demo(at);
    fresh.revision_ = revision_;
    *this = std::move(fresh);
}
RentalDesk RentalDesk::demo(Minute at) {
    if (at < 8 * day || at > lastMinute - 3 * day)
        throw Invalid("Неверная дата демонстрации.");
    RentalDesk d;
    const int a = d.client("Анна Соколова", "9000000001");
    const int b = d.client("Илья Волков", "9000000002");
    const int c = d.client("Мария Лебедева", "9000000003");
    const int e = d.client("Павел Орлов", "9000000004");
    const int f = d.client("Софья Ким", "9000000005");
    const int ski = d.item("SK-018", "Лыжи Fischer 170", "Лыжи", 840);
    const int board = d.item("SB-002", "Сноуборд Burton 154", "Сноуборды", 1200);
    const int bike = d.item("BK-007", "Велосипед Trek Marlin", "Велосипеды", 960);
    const int skate = d.item("IC-014", "Коньки Bauer, 41", "Коньки", 360);
    const int sup = d.item("SP-011", "Сапборд Aqua 10’", "Водный спорт", 1500);
    d.item("SK-020", "Лыжи Atomic 160", "Лыжи", 720);
    d.item("HM-006", "Шлем Giro M", "Защита", 240);
    d.item("SB-009", "Сноуборд Ride 150", "Сноуборды", 1080);
    d.maintenance(d.item("BK-004", "Велосипед Giant Talon", "Велосипеды", 890), true);
    const int old = d.issue(b, bike, 2, Plan::Hourly, at - 8 * day);
    d.receive(old, at - 6 * day + 90);
    d.settle(old, at - 6 * day + 95);
    const int debt = d.issue(e, sup, 1, Plan::Daily, at - 4 * day);
    d.receive(debt, at - 3 * day + 180);
    d.issue(a, board, 2, Plan::Hourly, at - 2 * day - 135);
    d.issue(c, skate, 1, Plan::Daily, at - day + 95);
    d.issue(f, ski, 3, Plan::Hourly, at - day);
    d.issue(b, bike, 1, Plan::Hourly, at - 120);
    return d;
}
} // namespace rental
