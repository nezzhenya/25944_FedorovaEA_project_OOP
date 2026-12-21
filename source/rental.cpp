#include "rental.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <ctime>
#include <functional>
#include <iomanip>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace rental {
Minute now() {
    return std::chrono::duration_cast<std::chrono::minutes>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
std::string date(Minute time) {
    if (time < 0 || time > lastMinute)
        throw Invalid("Дата вне допустимого диапазона.");
    std::time_t seconds = time * 60;
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &seconds))
        throw Invalid("Неверная дата.");
#else
    if (!localtime_r(&seconds, &local))
        throw Invalid("Неверная дата.");
#endif
    std::ostringstream result;
    result << std::put_time(&local, "%d.%m.%Y %H:%M");
    return result.str();
}
std::string clean(std::string s) {
    const std::size_t first = s.find_first_not_of(' ');
    if (first == std::string::npos)
        throw Invalid("Заполните все поля.");
    s = s.substr(first, s.find_last_not_of(' ') - first + 1);
    if (s.size() > 200)
        throw Invalid("Слишком длинное значение (до 200 байт).");
    for (unsigned char c : s)
        if (c < 32 || c == 127)
            throw Invalid("Недопустимый символ.");
    return s;
}
std::string phoneNumber(const std::string& value) {
    std::string digits;
    for (std::size_t i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if (c >= '0' && c <= '9')
            digits += c;
        else if (!(i == 0 && c == '+') && std::string(" ()-").find(c) == std::string::npos)
            throw Invalid("Проверьте символы в номере телефона.");
    }
    if (digits.size() == 10)
        digits = "7" + digits;
    if (digits.size() != 11 || (digits[0] != '7' && digits[0] != '8'))
        throw Invalid("Введите российский номер из 10 или 11 цифр.");
    return "+7" + digits.substr(1);
}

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
    if (id)
        items_.get(id);
    if (rate < 1 || rate > 100000)
        throw Invalid("Тариф — от 1 до 100 000 рублей за сутки.");
    Item value{candidate(id),
               normalizeCode(std::move(code)),
               clean(std::move(name)),
               clean(std::move(category)),
               rate};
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
Contract RentalDesk::quote(int client, int item, int days, Plan plan, Minute at) const {
    const Client& person = clients_.get(client);
    const Item& gear = items_.get(item);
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
void RentalDesk::receive(int id, Minute at) {
    edit(id).receive(at);
}
void RentalDesk::settle(int id, Minute at) {
    edit(id).settle(at);
}
std::vector<int> RentalDesk::schedule(Minute at, std::optional<Status> status) const {
    // sort by due time, then id
    std::vector<std::tuple<Minute, int>> order;
    for (const std::pair<const int, Contract>& entry : contracts_.rows())
        if (!status || entry.second.status(at) == *status)
            order.emplace_back(entry.second.due(), entry.first);
    std::sort(order.begin(), order.end());
    std::vector<int> ids;
    ids.reserve(order.size());
    for (const std::tuple<Minute, int>& entry : order)
        ids.push_back(std::get<1>(entry));
    return ids;
}
Summary RentalDesk::summary(Minute at) const {
    Summary result;
    for (const std::pair<const int, Contract>& entry : contracts_.rows()) {
        const Contract& contract = entry.second;
        if (!contract.returned())
            ++result.active;
        const Status status = contract.status(at);
        if (status == Status::Overdue)
            ++result.overdue;
        if (status == Status::Debt)
            result.debt += contract.fine(at);
    }
    result.available = static_cast<int>(items_.rows().size()) - result.active;
    return result;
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
        items_.get(t.item);
        if (!ids.insert(row.first).second || t.client >= row.first || t.item >= row.first ||
            clean(t.name) != t.name || clean(t.title) != t.title || normalizeCode(t.code) != t.code ||
            phoneNumber(t.phone) != t.phone || ends[t.item] > c.start())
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
    const int dmitry = d.client("Дмитрий Чеботников", "9000000001");
    const int evgeniya = d.client("Евгения Федорова", "9000000002");
    const int artur = d.client("Артур Кадимян", "9000000003");
    const int arslan = d.client("Арслан Миндавлетов", "9000000004");
    const int arseniy = d.client("Арсений Макаров", "9000000005");
    const int ski = d.item("L001", "Лыжи Fischer", "Лыжи", 800);
    const int board = d.item("S002", "Сноуборд Burton", "Сноуборды", 1200);
    const int bike = d.item("V003", "Велосипед Trek Marlin", "Велосипеды", 1000);
    const int skate = d.item("K004", "Коньки Bauer, 41", "Коньки", 400);
    const int sup = d.item("W005", "Сапборд Aqua", "Водный спорт", 1500);
    d.item("L006", "Лыжи Atomic", "Лыжи", 700);
    d.item("Z007", "Шлем Giro", "Защита", 200);
    d.item("S008", "Сноуборд Ride", "Сноуборды", 1100);
    d.item("V009", "Велосипед Giant Talon", "Велосипеды", 900);
    const int old = d.issue(evgeniya, bike, 2, Plan::Hourly, at - 8 * day);
    d.receive(old, at - 6 * day + 90);
    d.settle(old, at - 6 * day + 95);
    const int debt = d.issue(arslan, sup, 1, Plan::Daily, at - 4 * day);
    d.receive(debt, at - 3 * day + 180);
    d.issue(dmitry, board, 2, Plan::Hourly, at - 2 * day - 135);
    d.issue(artur, skate, 1, Plan::Daily, at - day + 95);
    d.issue(arseniy, ski, 3, Plan::Hourly, at - day);
    d.issue(evgeniya, bike, 1, Plan::Hourly, at - 120);
    return d;
}

namespace {
std::string escapeHtml(const std::string& value) {
    std::string result;
    for (char c : value) {
        switch (c) {
        case '&': result += "&amp;"; break;
        case '<': result += "&lt;"; break;
        case '>': result += "&gt;"; break;
        default: result += c;
        }
    }
    return result;
}
} // namespace

std::string contractHtml(const Contract& contract, Minute at) {
    const Terms& terms = contract.terms();
    const std::string title = "Договор № " + std::to_string(contract.id());
    std::ostringstream html;
    html << "<!doctype html><html lang='ru'><head><meta charset='utf-8'><title>" << title
         << "</title><style>body{font:16px sans-serif;max-width:48rem;margin:2rem auto}"
            "th,td{text-align:left;padding:.4rem;border-bottom:1px solid #ccc}</style>"
            "</head><body><h1>" << title << "</h1><table>";
    std::function<void(const char*, const std::string&)> row = [&](const char* key, const std::string& value) {
        html << "<tr><th scope='row'>" << key << "</th><td>" << escapeHtml(value) << "</td></tr>";
    };
    row("Клиент", terms.name);
    row("Телефон", terms.phone);
    row("Инвентарь", terms.title + " · " + terms.code);
    row("Выдан", date(contract.start()));
    row("Вернуть до", date(contract.due()));
    if (contract.returned())
        row("Возвращён", date(*contract.returned()));
    row("Прокат", std::to_string(contract.days()) + " × " + std::to_string(terms.rate) + " ₽ = " +
                       std::to_string(contract.rent()) + " ₽");
    row("Состояние", label(contract.status(at)));
    row("Опоздание", std::to_string(contract.late(at)) + " мин");
    row("Начисление", contract.ruleName());
    row(contract.returned() ? "Штраф" : "Штраф сейчас", std::to_string(contract.fine(at)) + " ₽");
    if (contract.paid())
        row("Штраф оплачен", date(*contract.paid()));
    html << "</table></body></html>";
    return html.str();
}
} // namespace rental
