#include "sqlite.h"
#include "check.h"
#include "controller.h"
#include "report.h"
#include <random>
using namespace rental;
using namespace sample;
namespace {
namespace fs = std::filesystem;
struct Temp {
    fs::path path;
    Temp() {
        std::random_device random;
        path = fs::temp_directory_path() / ("rental-" + std::to_string(random()));
        if (!fs::create_directory(path))
            throw Error("Нет временной папки");
    }
    fs::path db() const { return path / u8"прокат.sqlite"; }
    ~Temp() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    void sql(const char* query) { sql::Connection(db().u8string()).exec(query); }
};
} // namespace
SCENARIO(Storage, RoundTrip) {
    Temp t;
    Store db(t.db());
    CHECK(db.load().revision() == 0);
    auto d = RentalDesk::demo(at);
    db.save(d);
    auto copy = Store(t.db()).load();
    CHECK(copy.revision() == 1);
    CHECK(copy.items().get(14).service);
    CHECK(CsvReport().build(d, at) == CsvReport().build(copy, at));
    CHECK(copy.client("Тест", "9131234567") == 21);
}
SCENARIO(Storage, Rollback) {
    Temp t;
    Store db(t.db());
    Desk s;
    db.save(s.desk);
    t.sql("CREATE TRIGGER reject BEFORE INSERT ON contracts BEGIN SELECT RAISE(ABORT,'stop'); END");
    s.issue();
    THROWS(db.save(s.desk), StorageError);
    auto restored = db.load();
    CHECK(restored.revision() == 1 && s.desk.revision() == 1);
    CHECK(restored.contracts().rows().empty() && restored.items().get(s.gear).rate == 721);
    t.sql("DROP TRIGGER reject");
    db.save(s.desk);
    CHECK(db.load().revision() == 2);
}
SCENARIO(Storage, Conflict) {
    Temp t;
    Store db(t.db());
    auto a = db.load(), b = db.load();
    a.client("Первый", "9131111111");
    db.save(a);
    b.client("Второй", "9132222222");
    THROWS(db.save(b), Conflict);
    CHECK(db.load().clients().get(1).name == "Первый");
}
SCENARIO(Storage, ForeignFile) {
    Temp t;
    t.sql("CREATE TABLE other(id INTEGER); INSERT INTO other VALUES(42);");
    THROWS(Store(t.db()), StorageError);
    CHECK(sql::scalar(sql::Connection(t.db().u8string()), "SELECT id FROM other") == 42);
}
SCENARIO(Storage, History) {
    Temp t;
    Store db(t.db());
    auto d = RentalDesk::demo(at);
    db.save(d);
    t.sql("UPDATE contracts SET start_min=start_min-10000 WHERE id=20");
    THROWS(db.load(), StorageError);
}
SCENARIO(Storage, ForeignKey) {
    Temp t;
    Store db(t.db());
    auto d = RentalDesk::demo(at);
    db.save(d);
    THROWS(t.sql("DELETE FROM clients WHERE id=1"), StorageError);
    t.sql("PRAGMA foreign_keys=OFF; DELETE FROM clients WHERE id=1");
    THROWS(db.load(), StorageError);
}
SCENARIO(Storage, UniqueOpen) {
    Temp t;
    Store db(t.db());
    auto d = RentalDesk::demo(at);
    db.save(d);
    THROWS(t.sql("UPDATE contracts SET return_min=NULL,paid_min=NULL WHERE id=15"), StorageError);
    CHECK(db.load().contracts().get(15).paid().has_value());
}
SCENARIO(Storage, Snapshot) {
    Temp t;
    Store db(t.db());
    Desk s;
    int id = s.issue();
    s.desk.client("О'Коннор", "9000000000", s.person);
    s.desk.item("ZZ", "Обновлено", "Зима", 900, s.gear);
    db.save(s.desk);
    auto d = db.load();
    CHECK(d.clients().get(s.person).name == "О'Коннор");
    CHECK(d.contracts().get(id).terms().name == "Ольга" && d.contracts().get(id).rent() == 721);
}
SCENARIO(Controller, FullCycle) {
    Temp t;
    Controller c(t.path);
    c.change([](RentalDesk& d) { d.client("Лена", "9131234567"); });
    c.change([](RentalDesk& d) { d.item("X", "Шлем", "Защита", 100); });
    c.change([](RentalDesk& d) { d.issue(1, 2, 2, Plan::Hourly, at); });
    c.change([](RentalDesk& d) { d.extend(3, 1, at); });
    c.change([](RentalDesk& d) { d.receive(3, at, true); });
    c.change([](RentalDesk& d) { d.maintenance(2, false); });
    Controller next(t.path);
    CHECK(next.desk().summary(at).rent == 300 && next.desk().summary(at).available == 1);
    CHECK(next.desk().contracts().get(3).status(at) == Status::Closed);
}
SCENARIO(Controller, DemoIsolation) {
    Temp t;
    Controller c(t.path);
    THROWS(c.resetDemo(), Conflict);
    c.open(true);
    c.change([](RentalDesk& d) { d.settle(16, now()); });
    CHECK(c.desk().summary(now()).debt == 0);
    c.resetDemo();
    CHECK(c.desk().summary(now()).debt == 1500);
    c.open(false);
    CHECK(c.desk().contracts().rows().empty());
}
SCENARIO(Controller, Errors) {
    Temp t;
    Controller c(t.path);
    THROWS(c.change([](RentalDesk& d) {
        d.client("Оля", "9131234567");
        d.removeItem(9);
    }),
           Invalid);
    CHECK(c.desk().clients().rows().empty());
    CHECK(Controller(t.path).desk().clients().rows().empty());
}
SCENARIO(Controller, StaleWindow) {
    Temp t;
    Controller a(t.path), b(t.path);
    a.change([](RentalDesk& d) { d.client("Аня", "9231234567"); });
    THROWS(b.change([](RentalDesk& d) { d.client("Саша", "9231234568"); }), Conflict);
    CHECK(b.desk().clients().rows().empty());
    b.open(false);
    CHECK(b.desk().clients().get(1).name == "Аня");
}
SCENARIO(Controller, Export) {
    Temp t;
    Controller c(t.path);
    c.open(true);
    auto html = HtmlReport().build(c.desk(), now(), 17);
    CHECK(html.find("Анна") != std::string::npos && html.find("Илья") == std::string::npos);
    CHECK(CsvReport().build(c.desk(), now()).find("Илья") != std::string::npos);
}
