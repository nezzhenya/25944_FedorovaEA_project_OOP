#pragma once
#include <cstdint>
#include <map>
#include <optional> // время возврата
#include <ostream>
#include <stdexcept> // наследование ошибок
#include <string> // имена, номера и тд
#include <vector> 

namespace rental {
using Minute = std::int64_t;
using Money = std::int64_t; // целые рубли
const Minute day = 1440; // минуты в сутках
const Minute lastMinute = 68000000; // верхняя граница дат

// конструкторы от еррор
struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};
// неверные данные
struct Invalid : Error {
    using Error::Error;
};
// операция запрещена(вещь выдана)
struct Conflict : Error {
    using Error::Error;
};
// ошибки с бд
struct StorageError : Error {
    using Error::Error;
};

Minute now();
std::string date(Minute time); 
std::string clean(std::string value); // проверка и -пробелы
std::string phoneNumber(const std::string& value); // форматирование номера

// 1 клиент
struct Client {
    int id;
    std::string name, phone;
};
// 1 предмет инвентаря
struct Item {
    int id;
    std::string code, name, category;
    int hourlyRate, closingRate; // тариф час/до закрыт(хранит обе)
};
// шаблон словаря для клиентов, инвентаря и договоров
template <class T> class Registry {
    std::map<int, T> rows_; // пары ключ-знач
    friend class RentalDesk;
    friend class Store;

public:
    // чтение 1 записи
    const T& get(int id) const {
        typename std::map<int, T>::const_iterator pos = rows_.find(id);
        if (pos == rows_.end())
            throw Invalid("Запись не найдена. Обновите данные.");
        return pos->second;
    } 
    const std::map<int, T>& rows() const noexcept { return rows_; } // конст таблица вся
};

// перечисление значений тарифов
enum class Tariff { Hourly = 0, UntilClosing = 1 };
std::string label(Tariff tariff);

// данные для договора
struct Terms {
    int client, item;
    std::string name, phone, title, code;
    int fineRate; /// ставка штрафа
    Tariff tariff;
};

// статус договора
enum class Status { Active, Overdue, Debt, Closed };
std::string label(Status status); //перегрузка функций

// договор(на 1 предмет)
class Contract {
    friend class RentalDesk;
    friend class Store; // восстанавливает договор из бд
    int id_;
    Terms terms_;
    Minute start_, due_; // выдача, возврат
    Money rent_; //
    std::optional<Minute> returned_, paid_;
    Contract(int id, Terms terms, Minute start, Minute due, Money rent, std::optional<Minute> returned = {},
             std::optional<Minute> paid = {});
    void receive(Minute at); //запись возврата
    void settle(Minute at); //запись оплаты штрафа

public:
    inline static const int maxHours = 365 * 24;
    int id() const { return id_; }
    const Terms& terms() const { return terms_; }
    Minute start() const { return start_; }
    Minute due() const { return due_; }
    std::optional<Minute> returned() const { return returned_; }
    std::optional<Minute> paid() const { return paid_; }
    Money rent() const { return rent_; }
    Minute late(Minute at) const; // минут просрочки
    Money fine(Minute at) const; //штраф
    Status status(Minute at) const; //состояние договора
    friend std::ostream& operator<<(std::ostream&, const Contract&); //поток << договор
};

// сводка краткая
struct Summary {
    int available = 0, active = 0, overdue = 0;
    Money debt = 0;
};
// учет клиентов, инвентаря и договоров
class RentalDesk {
    friend class Store;
    Registry<Client> clients_; // справочник клиентов
    Registry<Item> items_; // справочник инвентаря
    Registry<Contract> contracts_; // справочник договоров
    int next_ = 1; // след номер новой записи
    int revision_ = 0; // версия данных 
    int candidate(int id) const; // если id=0 next
    Contract& edit(int id); //изменение договора
    void validateHistory() const; //проверка пересечений выдачи

public:
    const Registry<Client>& clients() const { return clients_; }
    const Registry<Item>& items() const { return items_; }
    const Registry<Contract>& contracts() const { return contracts_; }
    int revision() const { return revision_; }
    /// Для новой записи id равен нулю, для редактирования передаём её номер.
    int client(std::string name, std::string phone, int id = 0); // работа с записью клиента
    int item(std::string code, std::string name, std::string category,
             int hourlyRate, int closingRate, int id = 0); // работа с записью предмета
    //если нет договоров:
    void removeClient(int id); 
    void removeItem(int id);
    //если есть хотя бы 1 договор
    bool hasClientHistory(int client) const;
    bool hasItemHistory(int item) const;

    int openContract(int item) const; 
    bool busy(int item) const { return openContract(item) != 0; }

    // предварительный расчет без записи договора
    Contract quote(int client, int item, int hours, Tariff tariff, Minute at) const;
    // выдача по предварительному расчету -> №договор
    int issue(int client, int item, int hours, Tariff tariff, Minute at);
    void receive(int id, Minute at); // время возврата
    void settle(int id, Minute at); // оплата штрафа
    // сортировка по сроку возврата, затем по номеру договора
    std::vector<int> schedule(Minute at, std::optional<Status> status = {}) const;
    Summary summary(Minute at) const;
    void resetDemo(Minute at);
    static RentalDesk demo(Minute at);
};

} // namespace rental
