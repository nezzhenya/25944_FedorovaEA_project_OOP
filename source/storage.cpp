#include "storage.h"
#include "sqlite.h"
#include <utility>

namespace rental {
namespace {
constexpr const char* schema = R"SQL(
CREATE TABLE settings (
    id INTEGER PRIMARY KEY CHECK(id=1),
    next_id INTEGER NOT NULL CHECK(next_id BETWEEN 1 AND 1000001),
    revision INTEGER NOT NULL CHECK(revision BETWEEN 0 AND 2147483647)
) STRICT;
INSERT INTO settings VALUES(1,1,0);
CREATE TABLE clients (
    id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 1000000),
    name TEXT NOT NULL CHECK(length(trim(name))>0),
    phone TEXT NOT NULL UNIQUE CHECK(length(phone)=12)
) STRICT;
CREATE TABLE items (
    id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 1000000),
    code TEXT NOT NULL UNIQUE CHECK(length(code) BETWEEN 1 AND 24),
    name TEXT NOT NULL CHECK(length(trim(name))>0),
    category TEXT NOT NULL CHECK(length(trim(category))>0),
    rate INTEGER NOT NULL CHECK(rate BETWEEN 1 AND 100000),
    service INTEGER NOT NULL CHECK(service IN (0,1))
) STRICT;
CREATE TABLE contracts (
    id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 1000000),
    client_id INTEGER NOT NULL REFERENCES clients(id),
    item_id INTEGER NOT NULL REFERENCES items(id),
    client_name TEXT NOT NULL, phone TEXT NOT NULL,
    item_name TEXT NOT NULL, code TEXT NOT NULL,
    rate INTEGER NOT NULL CHECK(rate BETWEEN 1 AND 100000),
    plan INTEGER NOT NULL CHECK(plan IN (0,1)),
    start_min INTEGER NOT NULL CHECK(start_min BETWEEN 0 AND 68000000),
    days INTEGER NOT NULL CHECK(days BETWEEN 1 AND 365),
    return_min INTEGER CHECK(return_min BETWEEN start_min AND 68000000),
    paid_min INTEGER CHECK(paid_min IS NULL OR
        (return_min IS NOT NULL AND return_min>start_min+days*1440 AND paid_min BETWEEN return_min AND 68000000))
) STRICT;
CREATE UNIQUE INDEX one_open ON contracts(item_id) WHERE return_min IS NULL;
CREATE INDEX history ON contracts(client_id);
PRAGMA application_id=1397772884;
PRAGMA user_version=1;
)SQL";
} // namespace

using namespace sql;
namespace {
void verify(const Connection& db) {
    if (scalar(db, "PRAGMA application_id") != 1397772884 || scalar(db, "PRAGMA user_version") != 1)
        throw StorageError("Это не база проката или версия схемы не поддерживается.");
    Statement check(db, "PRAGMA quick_check");
    if (!check.next() || check.text(0) != "ok" || Statement(db, "PRAGMA foreign_key_check").next())
        throw StorageError("Нарушена целостность базы проката.");
}
} // namespace
Store::Store(std::filesystem::path path) : path_(std::move(path)) {
    if (path_.empty() || path_ == ":memory:")
        throw StorageError("Укажите файл базы данных.");
    Connection db(path_.u8string());
    Transaction tx(db);
    if (scalar(db, "PRAGMA application_id") == 0 && scalar(db, "PRAGMA user_version") == 0 &&
        scalar(db, "SELECT count(*) FROM sqlite_master") == 0)
        db.exec(schema);
    verify(db);
    tx.commit();
}
RentalDesk Store::load() const try {
    Connection db(path_.u8string());
    Transaction tx(db, false);
    verify(db);
    RentalDesk d;
    Statement clients(db, "SELECT id,name,phone FROM clients");
    while (clients.next()) {
        d.next_ = clients.number(0);
        int id = d.client(clients.text(1), clients.text(2));
        if (d.clients_.get(id).phone != clients.text(2) || d.clients_.get(id).name != clients.text(1))
            throw StorageError("Некорректная запись клиента.");
    }
    Statement items(db, "SELECT id,code,name,category,rate FROM items");
    while (items.next()) {
        d.next_ = items.number(0);
        int id = d.item(items.text(1), items.text(2), items.text(3), items.number(4));
        const Item& i = d.items_.rows_.at(id);
        if (i.code != items.text(1) || i.name != items.text(2) || i.category != items.text(3))
            throw StorageError("Некорректная запись инвентаря.");
    }
    Statement rows(db, "SELECT id,client_id,item_id,client_name,phone,item_name,code,rate,plan,"
                       "start_min,days,return_min,paid_min FROM contracts ORDER BY id");
    while (rows.next()) {
        Terms terms{rows.number(1), rows.number(2), rows.text(3),   rows.text(4),
                    rows.text(5),   rows.text(6),   rows.number(7), static_cast<Plan>(rows.number(8))};
        int id = rows.number(0);
        d.contracts_.rows_.emplace(id, Contract(id, std::move(terms), rows.number(9), rows.number(10),
                                                rows.maybe(11), rows.maybe(12)));
    }
    d.next_ = scalar(db, "SELECT next_id FROM settings WHERE id=1");
    d.revision_ = scalar(db, "SELECT revision FROM settings WHERE id=1");
    d.validateHistory();
    tx.commit();
    return d;
} catch (const StorageError&) {
    throw;
} catch (const Error& e) {
    throw StorageError(std::string("Ошибка восстановления. ") + e.what());
}
void Store::save(RentalDesk& d) const {
    Connection db(path_.u8string());
    Transaction tx(db);
    verify(db);
    if (scalar(db, "SELECT revision FROM settings WHERE id=1") != d.revision_)
        throw Conflict("База изменилась в другом окне. Обновите данные и повторите действие.");
    d.validateHistory();
    // replace the snapshot in one transaction
    db.exec("DELETE FROM contracts; DELETE FROM clients; DELETE FROM items");
    Statement clients(db, "INSERT INTO clients VALUES(?,?,?)");
    for (const std::pair<const int, Client>& row : d.clients_.rows()) {
        clients.bind(1, row.first);
        clients.bind(2, row.second.name);
        clients.bind(3, row.second.phone);
        clients.execute();
    }
    // Keep the retired service column at zero for existing version 1 databases.
    Statement items(db, "INSERT INTO items VALUES(?,?,?,?,?,0)");
    for (const std::pair<const int, Item>& row : d.items_.rows()) {
        const Item& i = row.second;
        items.bind(1, i.id);
        items.bind(2, i.code);
        items.bind(3, i.name);
        items.bind(4, i.category);
        items.bind(5, i.rate);
        items.execute();
    }
    Statement rows(db, "INSERT INTO contracts VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)");
    for (const std::pair<const int, Contract>& row : d.contracts_.rows()) {
        const Contract& c = row.second;
        const Terms& t = c.terms();
        rows.bind(1, c.id());
        rows.bind(2, t.client);
        rows.bind(3, t.item);
        rows.bind(4, t.name);
        rows.bind(5, t.phone);
        rows.bind(6, t.title);
        rows.bind(7, t.code);
        rows.bind(8, t.rate);
        rows.bind(9, static_cast<int>(t.plan));
        rows.bind(10, c.start());
        rows.bind(11, c.days());
        rows.bind(12, c.returned());
        rows.bind(13, c.paid());
        rows.execute();
    }
    Statement version(db, "UPDATE settings SET next_id=?, revision=revision+1 WHERE id=1");
    version.bind(1, d.next_);
    version.execute();
    tx.commit();
    ++d.revision_;
}

Controller::Controller(const std::filesystem::path& dir) : dir_(dir) {
    std::filesystem::create_directories(dir_);
    open(false);
}
std::filesystem::path Controller::path(bool demo) const {
    return dir_ / (demo ? "demo.sqlite" : "rental.sqlite");
}
void Controller::open(bool demo) {
    Store db(path(demo));
    RentalDesk fresh = db.load();
    if (demo && !fresh.revision()) {
        fresh = RentalDesk::demo(now());
        db.save(fresh);
    }
    desk_ = std::move(fresh);
    demo_ = demo;
}
void Controller::change(const std::function<void(RentalDesk&)>& action) {
    RentalDesk copy = desk_;
    action(copy);
    Store(path(demo_)).save(copy);
    desk_ = std::move(copy);
}
void Controller::resetDemo() {
    if (!demo_)
        throw Conflict("Восстановление доступно только в демонстрационной базе.");
    change([](RentalDesk& data) { data.resetDemo(now()); });
}
} // namespace rental
