#include "rental.h"
#include "rental_pricing.h"
#include <algorithm> // сорт
#include <ctime> // время
#include <iomanip> // вывод даты в стр
#include <set> // уникальность
#include <sstream> // вывод даты в стр
#include <utility> // мув

namespace rental {
// время в мин с 1970
Minute now() {
    const std::time_t seconds = std::time(nullptr); 
    if (seconds == -1)
        throw Invalid("Не удалось получить текущее время.");
    return seconds / 60;
}

namespace {
std::tm localTime(Minute time) {
    if (time < 0 || time > lastMinute)
        throw Invalid("Дата вне допустимого диапазона.");
    const std::time_t seconds = time * 60;
    std::tm local{}; // структура, кот. заполняется датой
    if (!localtime_r(&seconds, &local))
        throw Invalid("Неверная дата.");
    return local;
}
} // namespace


Minute closingTime(Minute at) { 
    std::tm local = localTime(at);
    local.tm_hour = closingHour;
    local.tm_min = 0;
    local.tm_sec = 0;
    local.tm_isdst = -1; // лето?
    return std::mktime(&local) / 60;
} //закрытие проката

std::string date(Minute time) {
    const std::tm local = localTime(time);
    std::ostringstream result;
    result << std::put_time(&local, "%d.%m.%Y %H:%M");
    return result.str();
}
std::string clean(std::string value) {
    const std::size_t first = value.find_first_not_of(' ');
    if (first == std::string::npos)
        throw Invalid("Заполните все поля.");
    value = value.substr(first, value.find_last_not_of(' ') - first + 1);
    if (value.size() > 200)
        throw Invalid("Слишком длинное значение (до 200 байт).");
    for (unsigned char c : value)
        if (c < 32 || c == 127) // упр символы
            throw Invalid("Недопустимый символ.");
    return value;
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
        throw Invalid("Введите номер");
    return "+7" + digits.substr(1);
}

std::string label(Status status) {
    switch (status) {
    case Status::Active: return "На руках";
    case Status::Overdue: return "Просрочен";
    case Status::Debt: return "К оплате";
    case Status::Closed: return "Закрыт";
    }
    throw Invalid("Неизвестный статус договора.");
}

// конструктор договора
Contract::Contract(int id, Terms terms, Minute start, Minute due, Money rent,
                   std::optional<Minute> returned, std::optional<Minute> paid)
    : id_(id), terms_(std::move(terms)), start_(start), due_(due), rent_(rent),
      returned_(returned), paid_(paid) {
    if (id <= 0 || terms_.fineRate < 1 || terms_.fineRate > 100000 || start < 0 ||
        due <= start || due > lastMinute || due - start > 365 * day ||
        rent < 1 || rent > Money(Contract::maxHours) * 100000)
        throw Invalid("Некорректные условия договора.");
    if (returned && (*returned < start || *returned > lastMinute))
        throw Invalid("Проверьте дату возврата.");
    if (paid && (!returned || *paid < *returned || *paid > lastMinute || *returned <= due))
        throw Invalid("Проверьте оплату штрафа.");
}
Minute Contract::late(Minute at) const {
    const Minute end = returned_.value_or(at);
    return end > due_ ? end - due_ : 0;
}
Money Contract::fine(Minute at) const {
    if (at < 0 || at > lastMinute)
        throw Invalid("Проверьте дату расчёта.");
    const Minute lateMinutes = late(at);
    // часть часа считается целым часом
    const Minute hours = (lateMinutes + 59) / 60;
    return hours * terms_.fineRate;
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

// методы рентал деск
//создать или редактировать - 0- новый(некст)
int RentalDesk::candidate(int id) const {
    if (id)
        return id;
    if (next_ > 1000000)
        throw Conflict("Исчерпан диапазон номеров.");
    return next_;
} //для сущ-id для новой- next

//добавление редактирование клиента
int RentalDesk::client(std::string name, std::string phone, int id) {
    if (id)
        clients_.get(id);
    const int key = candidate(id);
    phone = phoneNumber(clean(phone));
    for (const std::pair<const int, Client>& entry : clients_.rows()) {
        const int otherId = entry.first;
        const Client& client = entry.second;
        if (otherId != key && client.phone == phone)
            throw Conflict("Этот телефон уже зарегистрирован.");
    }
    clients_.rows_[key] = Client{key, clean(name), phone};
    if (!id)
        ++next_;
    return key;
} 
//добавление редактирование инвентаря
int RentalDesk::item(std::string code, std::string name, std::string category,
                     int hourlyRate, int closingRate, int id) {
    if (id)
        items_.get(id);
    if (hourlyRate < 1 || hourlyRate > 100000 || closingRate < 1 || closingRate > 100000)
        throw Invalid("Каждый тариф должен быть от 1 до 100 000 рублей.");
    const int key = candidate(id);
    code = normalizeCode(code);
    for (const std::pair<const int, Item>& entry : items_.rows()) {
        const int otherId = entry.first;
        const Item& item = entry.second;
        if (otherId != key && item.code == code)
            throw Conflict("Инвентарный номер уже занят.");
    }
    items_.rows_[key] = Item{key, code, clean(name), clean(category), hourlyRate, closingRate};
    if (!id)
        ++next_;
    return key;
}
void RentalDesk::removeClient(int id) {
    clients_.get(id);
    if (hasClientHistory(id))
        throw Conflict("У клиента есть история договоров. Удаление недоступно.");
    clients_.rows_.erase(id);
}
void RentalDesk::removeItem(int id) {
    items_.get(id);
    if (hasItemHistory(id))
        throw Conflict("У инвентаря есть история договоров. Удаление недоступно.");
    items_.rows_.erase(id);
}
bool RentalDesk::hasClientHistory(int client) const {
    for (const std::pair<const int, Contract>& entry : contracts_.rows())
        if (entry.second.terms().client == client)
            return true;
    return false;
}
bool RentalDesk::hasItemHistory(int item) const {
    for (const std::pair<const int, Contract>& entry : contracts_.rows())
        if (entry.second.terms().item == item)
            return true;
    return false;
}
int RentalDesk::openContract(int item) const {
    for (const std::pair<const int, Contract>& entry : contracts_.rows())
        if (entry.second.terms().item == item && !entry.second.returned())
            return entry.first;
    return 0;
}

// собрать предварительный расчет
Contract RentalDesk::quote(int client, int item, int hours, Tariff tariff, Minute at) const {
    if (at < 0 || at > lastMinute)
        throw Invalid("Неверная дата выдачи.");
    const Client& person = clients_.get(client);
    const Item& gear = items_.get(item);
    for (const std::pair<const int, Contract>& entry : contracts_.rows()) {
        const Contract& contract = entry.second;
        if (contract.terms().item != item)
            continue;
        if (!contract.returned() || *contract.returned() > at)
            throw Conflict("Инвентарь уже выдан или дата выдачи раньше прошлого возврата.");
    } 

    const RentalPricing& strategy = pricing(tariff);
    const RentalPrice price = strategy.calculate(gear, at, hours);
    Terms terms{client, item, person.name, person.phone, gear.name, gear.code,
                gear.hourlyRate, tariff};
    return Contract(candidate(0), terms, at, price.due, price.amount);
} 

int RentalDesk::issue(int client, int item, int hours, Tariff tariff, Minute at) {
    Contract contract = quote(client, item, hours, tariff, at);
    const int id = contract.id();
    contracts_.rows_.emplace(id, std::move(contract));
    ++next_;
    return id;
}

// ссылка через который можно изменить договор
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

// список по сроку возврата
std::vector<int> RentalDesk::schedule(Minute at, std::optional<Status> status) const {
    std::vector<std::pair<Minute, int>> order;
    for (const std::pair<const int, Contract>& entry : contracts_.rows()) {
        const Contract& contract = entry.second;
        const int id = entry.first;
        if (!status || contract.status(at) == *status)
            order.emplace_back(contract.due(), id);
    }
    std::sort(order.begin(), order.end());
    std::vector<int> ids;
    for (const std::pair<Minute, int>& entry : order)
        ids.push_back(entry.second);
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
// согласованность записей
void RentalDesk::validateHistory() const {
    std::map<int, Minute> lastReturn;
    std::set<int> ids;
    for (const std::pair<const int, Client>& entry : clients_.rows())
        ids.insert(entry.first);
    for (const std::pair<const int, Item>& entry : items_.rows()) {
        const int id = entry.first;
        if (!ids.insert(id).second) 
            throw Invalid("Совпали идентификаторы предмета.");
    }
    for (const std::pair<const int, Contract>& entry : contracts_.rows()) {
        const Contract& contract = entry.second;
        const int id = entry.first;
        const Terms& terms = contract.terms();
        clients_.get(terms.client);
        items_.get(terms.item);
        if (!ids.insert(id).second || terms.client >= id || terms.item >= id)
            throw Invalid("Нарушена нумерация договоров.");
        if (clean(terms.name) != terms.name || phoneNumber(terms.phone) != terms.phone ||
            clean(terms.title) != terms.title || normalizeCode(terms.code) != terms.code)
            throw Invalid("Повреждены данные договора.");
        if (lastReturn[terms.item] > contract.start())
            throw Invalid("Сроки проката одной вещи пересекаются.");
        lastReturn[terms.item] = contract.returned().value_or(lastMinute + 1);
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
    RentalDesk desk;
    const int dmitry = desk.client("Дмитрий Чеботников", "9000000001");
    const int evgeniya = desk.client("Евгения Федорова", "9000000002");
    const int artur = desk.client("Артур Кадимян", "9000000003");
    const int arslan = desk.client("Арслан Миндавлетов", "9000000004");
    const int arseniy = desk.client("Арсений Макаров", "9000000005");
    const int ski = desk.item("001", "Лыжи «Лесные»", "Лыжи", 150, 600);
    const int board = desk.item("002", "Сноуборд «Снежный»", "Сноуборды", 50, 300);
    const int bike = desk.item("003", "Велосипед «Стелс»", "Велосипеды", 200, 800);
    const int skate = desk.item("004", "Коньки «Снежинка»", "Коньки", 100, 400);
    const int sup = desk.item("005", "Сапборд «Волна»", "Водный спорт", 500, 1800);
    desk.item("006", "Лыжи «Ветер»", "Лыжи", 150, 600);
    desk.item("007", "Шлем «Спорт»", "Защита", 50, 200);
    desk.item("008", "Сноуборд «Север»", "Сноуборды", 200, 800);
    desk.item("009", "Велосипед «Вперёд»", "Велосипеды", 180, 700);
    const Minute closing = closingTime(at - 7 * day);
    const int old = desk.issue(evgeniya, bike, 0, Tariff::UntilClosing, closing - 120);
    desk.receive(old, closing + 90);
    desk.settle(old, closing + 95);
    const Minute debtStart = closingTime(at - 4 * day) - 120;
    const int debt = desk.issue(arslan, sup, 2, Tariff::Hourly, debtStart);
    desk.receive(debt, debtStart + 300);

    // сохраняем 135 минут просрочки, даже если начало примера попало после закрытия
    Minute boardStart = at - 255;
    int boardHours = 2;
    const Minute boardClosing = closingTime(boardStart);
    if (boardStart >= boardClosing) {
        const int extraHours = static_cast<int>((boardStart - boardClosing) / 60) + 1;
        boardStart -= extraHours * 60;
        boardHours += extraHours;
    }
    desk.issue(dmitry, board, boardHours, Tariff::Hourly, boardStart);

    const Minute activeStart = std::min(at, closingTime(at) - 1);
    desk.issue(artur, skate, 3, Tariff::Hourly, activeStart);
    desk.issue(arseniy, ski, 4, Tariff::Hourly, activeStart);
    desk.issue(evgeniya, bike, 4, Tariff::Hourly, activeStart);
    return desk;
}

} // namespace rental
