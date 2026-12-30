#include "storage.h"
#include "sqlite.h"
#include <utility>

namespace rental {
using namespace sql;
namespace {
const char* const schema = R"SQL(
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
    hourly_rate INTEGER NOT NULL CHECK(hourly_rate BETWEEN 1 AND 100000),
    closing_rate INTEGER NOT NULL CHECK(closing_rate BETWEEN 1 AND 100000)
) STRICT;
CREATE TABLE contracts (
    id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 1000000),
    client_id INTEGER NOT NULL REFERENCES clients(id),
    item_id INTEGER NOT NULL REFERENCES items(id),
    client_name TEXT NOT NULL, phone TEXT NOT NULL,
    item_name TEXT NOT NULL, code TEXT NOT NULL,
    rate INTEGER NOT NULL CHECK(rate BETWEEN 1 AND 100000),
    tariff INTEGER NOT NULL CHECK(tariff IN (0,1)),
    start_min INTEGER NOT NULL CHECK(start_min BETWEEN 0 AND 68000000),
    due_min INTEGER NOT NULL CHECK(due_min BETWEEN start_min+1 AND min(start_min+525600,68000000)),
    return_min INTEGER CHECK(return_min BETWEEN start_min AND 68000000),
    paid_min INTEGER CHECK(paid_min IS NULL OR
        (return_min IS NOT NULL AND return_min>due_min AND paid_min BETWEEN return_min AND 68000000)),
    rent INTEGER NOT NULL CHECK(rent BETWEEN 1 AND 876000000)
) STRICT;
CREATE UNIQUE INDEX one_open ON contracts(item_id) WHERE return_min IS NULL;
CREATE INDEX history ON contracts(client_id);
PRAGMA application_id=1397772884;
PRAGMA user_version=3;
)SQL";

// проверка базы
void verify(const Connection& db) {
    if (scalar(db, "PRAGMA application_id") != 1397772884 || scalar(db, "PRAGMA user_version") != 3) //метка базы, версия
        throw StorageError("Это не база проката или версия схемы не поддерживается.");
    Statement check(db, "PRAGMA quick_check");
    if (!check.next() || check.text(0) != "ok" || Statement(db, "PRAGMA foreign_key_check").next())
        throw StorageError("Нарушена целостность базы проката.");
}
} // namespace

// конструктор стор
Store::Store(std::filesystem::path path) : path_(std::move(path)) {
    if (path_.empty() || path_ == ":memory:")
        throw StorageError("Укажите файл базы данных.");
    Connection db(path_.u8string());
    Transaction transaction(db);
    const int application = scalar(db, "PRAGMA application_id");
    const int version = scalar(db, "PRAGMA user_version");
    if (application == 0 && version == 0 && scalar(db, "SELECT count(*) FROM sqlite_master") == 0) {
        db.exec(schema);
    }
    verify(db);
    transaction.commit(); // подтверждение транзакции 
}

// заполняем деск из таблиц
RentalDesk Store::load() const try {
    Connection db(path_.u8string());
    Transaction transaction(db, false);
    verify(db);
    RentalDesk desk;
    //загрузка клиентов и вещей
    Statement clients(db, "SELECT id,name,phone FROM clients");
    while (clients.next()) {
        desk.next_ = clients.number(0);
        int id = desk.client(clients.text(1), clients.text(2));
        const Client& client = desk.clients().get(id);
        if (client.phone != clients.text(2) || client.name != clients.text(1))
            throw StorageError("Некорректная запись клиента.");
    }
    Statement items(db, "SELECT id,code,name,category,hourly_rate,closing_rate FROM items");
    while (items.next()) {
        desk.next_ = items.number(0);
        int id = desk.item(items.text(1), items.text(2), items.text(3), items.number(4), items.number(5));
        const Item& item = desk.items().get(id);
        if (item.code != items.text(1) || item.name != items.text(2) || item.category != items.text(3))
            throw StorageError("Некорректная запись инвентаря.");
    }
    // восстанавл договоры
    Statement rows(db, "SELECT id,client_id,item_id,client_name,phone,item_name,code,rate,tariff,"
                       "start_min,due_min,return_min,paid_min,rent FROM contracts ORDER BY id");
    while (rows.next()) {
        Terms terms{rows.number(1), rows.number(2), rows.text(3),   rows.text(4),
                    rows.text(5), rows.text(6), rows.number(7), static_cast<Tariff>(rows.number(8))};
        int id = rows.number(0);
        Contract contract(id, terms, rows.number(9), rows.number(10), rows.number(13),
                          rows.maybe(11), rows.maybe(12));
        desk.contracts_.rows_.emplace(id, std::move(contract));
    }
    desk.next_ = scalar(db, "SELECT next_id FROM settings WHERE id=1");
    desk.revision_ = scalar(db, "SELECT revision FROM settings WHERE id=1");
    desk.validateHistory();
    transaction.commit();
    return desk;
} catch (const StorageError&) {
    throw;
} catch (const Error& e) {
    throw StorageError(std::string("Ошибка восстановления. ") + e.what());
}

// берет инфу и записывает в бд
void Store::save(RentalDesk& desk) const {
    Connection db(path_.u8string());
    Transaction transaction(db);
    verify(db);
    if (scalar(db, "SELECT revision FROM settings WHERE id=1") != desk.revision_)
        throw Conflict("База изменилась в другом окне. Обновите данные и повторите действие.");
    desk.validateHistory();
    // при ошибке, транзакция отменит все изменения, даже удаление старых строк
    db.exec("DELETE FROM contracts; DELETE FROM clients; DELETE FROM items");
    Statement clients(db, "INSERT INTO clients VALUES(?,?,?)");
    for (const std::pair<const int, Client>& entry : desk.clients().rows()) {
        const Client& client = entry.second;
        const int id = entry.first;
        clients.bind(1, id);
        clients.bind(2, client.name);
        clients.bind(3, client.phone);
        clients.execute();
    }
    Statement items(db, "INSERT INTO items VALUES(?,?,?,?,?,?)");
    for (const std::pair<const int, Item>& entry : desk.items().rows()) {
        const Item& item = entry.second;
        const int id = entry.first;
        items.bind(1, id);
        items.bind(2, item.code);
        items.bind(3, item.name);
        items.bind(4, item.category);
        items.bind(5, item.hourlyRate);
        items.bind(6, item.closingRate);
        items.execute();
    }
    Statement rows(db, "INSERT INTO contracts VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    for (const std::pair<const int, Contract>& entry : desk.contracts().rows()) {
        const Contract& contract = entry.second;
        const int id = entry.first;
        const Terms& terms = contract.terms();
        rows.bind(1, id);
        rows.bind(2, terms.client);
        rows.bind(3, terms.item);
        rows.bind(4, terms.name);
        rows.bind(5, terms.phone);
        rows.bind(6, terms.title);
        rows.bind(7, terms.code);
        rows.bind(8, terms.fineRate);
        rows.bind(9, static_cast<int>(terms.tariff));
        rows.bind(10, contract.start());
        rows.bind(11, contract.due());
        rows.bind(12, contract.returned());
        rows.bind(13, contract.paid());
        rows.bind(14, contract.rent());
        rows.execute();
    }
    Statement version(db, "UPDATE settings SET next_id=?, revision=revision+1 WHERE id=1");
    version.bind(1, desk.next_);
    version.execute();
    transaction.commit();
    ++desk.revision_;
}

// держит текущий деск в памяти, передает данные стору для сохранения
Controller::Controller(const std::filesystem::path& dir) : dir_(dir) {
    std::filesystem::create_directories(dir_); //если нет папки
    open(false);
}
std::filesystem::path Controller::path(bool demo) const {
    return dir_ / (demo ? "demo.sqlite" : "rental.sqlite");
}

// открытие выбранной бд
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

// применяем действие 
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
