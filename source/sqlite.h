#pragma once
#include "rental.h"
#include <limits>
#include <memory>
#include <optional>
#include <sqlite3.h>
namespace rental::sql {
// база(откр/закр), команды
class Connection {
    std::unique_ptr<sqlite3, decltype(&sqlite3_close_v2)> db_{nullptr, sqlite3_close_v2};

public:
    explicit Connection(const std::string& path) {
        sqlite3* ptr = nullptr;
        int rc =
            sqlite3_open_v2(path.c_str(), &ptr, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
        db_.reset(ptr);
        if (rc != SQLITE_OK)
            throw StorageError("Не удалось открыть базу проката.");
        sqlite3_busy_timeout(ptr, 3000);
        exec("PRAGMA foreign_keys=ON; PRAGMA trusted_schema=OFF");
    }
    sqlite3* get() const { return db_.get(); }
    void check(int rc) const {
        if (rc != SQLITE_OK)
            throw StorageError(std::string("Ошибка SQLite. ") + sqlite3_errmsg(get()));
    }
    void exec(const char* sql) const { check(sqlite3_exec(get(), sql, nullptr, nullptr, nullptr)); }
};
// подтверждение изменений и откат, если ошибка
class Transaction {
    const Connection& db_;
    bool active_ = true;

public:
    explicit Transaction(const Connection& db, bool write = true) : db_(db) {
        db_.exec(write ? "BEGIN IMMEDIATE" : "BEGIN");
    }
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    ~Transaction() {
        if (active_)
            sqlite3_exec(db_.get(), "ROLLBACK", nullptr, nullptr, nullptr);
    }
    void commit() {
        db_.exec("COMMIT");
        active_ = false;
    }
};

// запрос и чтение результата по строкам
class Statement {
    const Connection& db_;
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> stmt_{nullptr, sqlite3_finalize};

public:
    Statement(const Connection& db, const char* query) : db_(db) {
        sqlite3_stmt* p = nullptr;
        int rc = sqlite3_prepare_v2(db.get(), query, -1, &p, nullptr);
        stmt_.reset(p);
        db.check(rc);
    }
    bool next() {
        int rc = sqlite3_step(stmt_.get());
        if (rc == SQLITE_ROW)
            return true;
        if (rc != SQLITE_DONE)
            db_.check(rc);
        return false;
    }
    void bind(int i, Minute n) { db_.check(sqlite3_bind_int64(stmt_.get(), i, n)); }
    void bind(int i, const std::string& s) {
        db_.check(sqlite3_bind_text(stmt_.get(), i, s.c_str(), -1, SQLITE_TRANSIENT));
    }
    void bind(int i, std::optional<Minute> n) {
        if (n)
            bind(i, *n);
        else
            db_.check(sqlite3_bind_null(stmt_.get(), i));
    }
    void execute() {
        if (next())
            throw StorageError("Неожиданный результат операции.");
        db_.check(sqlite3_reset(stmt_.get()));
        db_.check(sqlite3_clear_bindings(stmt_.get()));
    }
    int number(int i) const {
        const sqlite3_int64 n = sqlite3_column_int64(stmt_.get(), i);
        if (sqlite3_column_type(stmt_.get(), i) != SQLITE_INTEGER ||
            n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max())
            throw StorageError("Неверное целое число в базе.");
        return static_cast<int>(n);
    }
    std::optional<Minute> maybe(int i) const {
        if (sqlite3_column_type(stmt_.get(), i) == SQLITE_NULL)
            return {};
        return number(i);
    }
    std::string text(int i) const {
        const unsigned char* s = sqlite3_column_text(stmt_.get(), i);
        if (!s)
            throw StorageError("Пустое поле в базе.");
        return std::string(reinterpret_cast<const char*>(s), sqlite3_column_bytes(stmt_.get(), i));
    }
};
inline int scalar(const Connection& db, const char* query) {
    Statement q(db, query);
    if (!q.next())
        throw StorageError("Нет служебной записи.");
    return q.number(0);
}
} // namespace rental::sql
