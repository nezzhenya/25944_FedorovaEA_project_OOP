#pragma once
#include <cstdint>
#include <map>
#include <ostream>
#include <stdexcept>
#include <string>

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
    bool service;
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
} // namespace rental
