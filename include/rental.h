#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace rental {
using Minute = std::int64_t;
using Money = std::int64_t; // whole rubles
constexpr Minute day = 1440;
constexpr Minute lastMinute = 68000000; // upper limit near 2099

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};
struct Invalid : Error {
    using Error::Error;
};
struct Conflict : Error {
    using Error::Error;
};
struct StorageError : Error {
    using Error::Error;
};

/// store epoch minutes and display local time
Minute now();
std::string date(Minute time);
std::string clean(std::string value);
std::string phoneNumber(const std::string& value);

struct Client {
    int id;
    std::string name, phone;
};
struct Item {
    int id;
    std::string code, name, category;
    int rate;
};

/// shared lookup for all three registries
template <class T> class Registry {
    std::map<int, T> rows_;
    friend class RentalDesk;
    friend class Store;

public:
    const T& get(int id) const {
        typename std::map<int, T>::const_iterator pos = rows_.find(id);
        if (pos == rows_.end())
            throw Invalid("Запись не найдена. Обновите данные.");
        return pos->second;
    }
    const std::map<int, T>& rows() const noexcept { return rows_; }
};

enum class Plan { Hourly, Daily };

/// use overdue minutes and the daily rate
class FinePolicy {
public:
    virtual ~FinePolicy() = default;
    virtual Money charge(Minute late, int rate) const = 0;
    virtual std::string label() const = 0;
};
/// share one rule per plan
std::shared_ptr<const FinePolicy> policy(Plan plan);

/// keep the original rental details
struct Terms {
    int client, item;
    std::string name, phone, title, code;
    int rate;
    Plan plan;
};

enum class Status { Active, Overdue, Debt, Closed };
std::string label(Status status);

/// one contract per item
class Contract {
    friend class RentalDesk;
    friend class Store;
    int id_;
    Terms terms_;
    Minute start_;
    int days_;
    std::optional<Minute> returned_, paid_;
    std::shared_ptr<const FinePolicy> rule_;
    Contract(int id, Terms terms, Minute start, int days, std::optional<Minute> returned = {},
             std::optional<Minute> paid = {});
    void receive(Minute at);
    void settle(Minute at);

public:
    static constexpr int maxDays = 365;
    int id() const { return id_; }
    const Terms& terms() const { return terms_; }
    int days() const { return days_; }
    Minute start() const { return start_; }
    Minute due() const { return start_ + day * days_; }
    std::optional<Minute> returned() const { return returned_; }
    std::optional<Minute> paid() const { return paid_; }
    Money rent() const { return Money(terms_.rate) * days_; }
    /// freeze the fine at return
    Minute late(Minute at) const;
    Money fine(Minute at) const;
    Status status(Minute at) const;
    std::string ruleName() const { return rule_->label(); }
    friend std::ostream& operator<<(std::ostream&, const Contract&);
};

struct Summary {
    int available = 0, active = 0, overdue = 0;
    Money debt = 0;
};
/// manage the rental desk
class RentalDesk {
    friend class Store;
    Registry<Client> clients_;
    Registry<Item> items_;
    Registry<Contract> contracts_;
    int next_ = 1;
    int revision_ = 0;
    int candidate(int id) const;
    Contract& edit(int id);
    void validateHistory() const;

public:
    const Registry<Client>& clients() const { return clients_; }
    const Registry<Item>& items() const { return items_; }
    const Registry<Contract>& contracts() const { return contracts_; }
    int revision() const { return revision_; }
    /// use id 0 for a new client
    int client(std::string name, std::string phone, int id = 0);
    /// add or update an item by id
    int item(std::string code, std::string name, std::string category, int rate, int id = 0);
    /// delete only clients without contracts
    void removeClient(int id);
    /// keep items with rental history
    void removeItem(int id);
    bool busy(int item) const;
    /// preview terms without reserving an id
    Contract quote(int client, int item, int days, Plan plan, Minute at) const;
    /// save the original terms at checkout
    int issue(int client, int item, int days, Plan plan, Minute at);
    void receive(int id, Minute at);
    /// mark the fine paid in full
    void settle(int id, Minute at);
    /// filter by status and sort by due time
    std::vector<int> schedule(Minute at, std::optional<Status> status = {}) const;
    Summary summary(Minute at) const;
    /// reset demo data and keep the revision
    void resetDemo(Minute at);
    static RentalDesk demo(Minute at);
};

std::string contractHtml(const Contract& contract, Minute at);
} // namespace rental
