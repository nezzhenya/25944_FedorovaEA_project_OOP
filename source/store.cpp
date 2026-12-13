#include "store.h"
#include "schema.h"
#include "sqlite.h"
#include <utility>
namespace rental {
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
    Statement items(db, "SELECT id,code,name,category,rate,service FROM items");
    while (items.next()) {
        d.next_ = items.number(0);
        int id = d.item(items.text(1), items.text(2), items.text(3), items.number(4));
        Item& i = d.items_.rows_.at(id);
        if (i.code != items.text(1) || i.name != items.text(2) || i.category != items.text(3))
            throw StorageError("Некорректная запись инвентаря.");
        i.service = items.number(5) != 0;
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
    Statement items(db, "INSERT INTO items VALUES(?,?,?,?,?,?)");
    for (const std::pair<const int, Item>& row : d.items_.rows()) {
        const Item& i = row.second;
        items.bind(1, i.id);
        items.bind(2, i.code);
        items.bind(3, i.name);
        items.bind(4, i.category);
        items.bind(5, i.rate);
        items.bind(6, i.service);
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
} // namespace rental
