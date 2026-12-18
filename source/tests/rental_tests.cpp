#include "storage.h"
#include "sqlite.h"
#include <iostream>
#include <random>
#include <sstream>

namespace checks {
struct Case {
    const char* name;
    void (*run)();
};
inline std::vector<Case>& all() {
    static std::vector<Case> tests;
    return tests;
}
struct Register {
    Register(const char* name, void (*run)()) { all().push_back({name, run}); }
};
inline void require(bool ok, const char* expr, int line) {
    if (!ok)
        throw std::runtime_error(std::string(expr) + " (строка " + std::to_string(line) + ")");
}
} // namespace checks
#define SCENARIO(group, name)                                                                          \
    static void group##_##name();                                                                      \
    static checks::Register reg_##group##_##name(#group "." #name, group##_##name);                    \
    static void group##_##name()
#define CHECK(expr) checks::require(static_cast<bool>(expr), #expr, __LINE__)
#define THROWS(expr, type)                                                                             \
    do {                                                                                               \
        bool caught = false;                                                                           \
        try {                                                                                          \
            (void)(expr);                                                                              \
        } catch (const type&) {                                                                        \
            caught = true;                                                                             \
        }                                                                                              \
        checks::require(caught, "Ожидалось " #type ": " #expr, __LINE__);                              \
    } while (false)

namespace sample {
constexpr rental::Minute at = 29000000;
struct Desk {
    rental::RentalDesk desk;
    int person = desk.client(" Ольга ", "8 (913) 123-45-67");
    int gear = desk.item("sk-01", "Лыжи", "Зима", 721);
    int issue(int days = 1, rental::Plan rule = rental::Plan::Hourly) {
        return desk.issue(person, gear, days, rule, at);
    }
};
} // namespace sample

using namespace rental;
using namespace sample;

SCENARIO(Catalog, Phone) {
    Desk s;
    CHECK(s.desk.clients().get(s.person).name == "Ольга");
    CHECK(s.desk.clients().get(s.person).phone == "+79131234567");
    THROWS(s.desk.client("Другой", "9131234567"), Conflict);
    THROWS(s.desk.client("Ошибка", "+49131234567"), Invalid);
    THROWS(s.desk.client("   ", "9000000000"), Invalid);
}
SCENARIO(Catalog, Code) {
    Desk s;
    CHECK(s.desk.items().get(s.gear).code == "SK-01");
    THROWS(s.desk.item(" SK-01 ", "Дубль", "Зима", 200), Conflict);
    THROWS(s.desk.item("Лыжи", "Беговые", "Зима", 200), Invalid);
    THROWS(s.desk.item("X", "Беговые", "Зима", 0), Invalid);
    THROWS(s.desk.item("X", "Беговые", "Зима", 100001), Invalid);
    CHECK(s.desk.items().rows().size() == 1);
}
SCENARIO(Catalog, Delete) {
    Desk s;
    s.desk.removeClient(s.person);
    s.desk.removeItem(s.gear);
    THROWS(s.desk.clients().get(s.person), Invalid);
    THROWS(s.desk.items().get(s.gear), Invalid);
    CHECK(s.desk.client("Иван", "9999999999") > s.gear);
}
SCENARIO(Catalog, History) {
    Desk s;
    int id = s.issue();
    s.desk.receive(id, at);
    THROWS(s.desk.removeClient(s.person), Conflict);
    THROWS(s.desk.removeItem(s.gear), Conflict);
    s.desk.item("XX", "Лыжи 2", "Зима", 123, s.gear);
    s.desk.client("Ирина", "9000000000", s.person);
    const auto& c = s.desk.contracts().get(id);
    CHECK(c.terms().code == "SK-01" && c.terms().name == "Ольга" && c.rent() == 721);
    CHECK(s.desk.contracts().get(s.issue()).rent() == 123);
}
SCENARIO(Rental, Preview) {
    Desk s;
    auto q = s.desk.quote(s.person, s.gear, 2, Plan::Daily, at);
    CHECK(!s.desk.busy(s.gear) && s.desk.contracts().rows().empty());
    CHECK(q.rent() == 1442 && q.due() == at + 2 * day);
    CHECK(s.issue(2, Plan::Daily) == q.id());
}
SCENARIO(Rental, Limits) {
    Desk s;
    THROWS(s.issue(0), Invalid);
    THROWS(s.issue(366), Invalid);
    THROWS(s.issue(1, static_cast<Plan>(2)), Invalid);
    THROWS(s.desk.quote(s.person, s.gear, 1, Plan::Daily, lastMinute), Invalid);
    THROWS(s.desk.quote(99, s.gear, 1, Plan::Daily, at), Invalid);
    CHECK(s.desk.contracts().get(s.issue(365)).days() == 365);
}
SCENARIO(Rental, DoubleIssue) {
    Desk s;
    s.issue();
    THROWS(s.issue(), Conflict);
    CHECK(s.desk.summary(at).available == 0);
}

SCENARIO(Rental, OnTime) {
    Desk s;
    int id = s.issue();
    auto& c = s.desk.contracts().get(id);
    CHECK(c.status(c.due()) == Status::Active);
    s.desk.receive(id, c.due());
    CHECK(c.status(at + day * 4) == Status::Closed && c.fine(at + day * 4) == 0);
    THROWS(s.desk.settle(id, c.due()), Conflict);
    THROWS(s.desk.receive(id, c.due()), Conflict);
}
SCENARIO(Rental, LatePayment) {
    Desk s;
    int id = s.issue();
    auto& c = s.desk.contracts().get(id);
    Minute back = c.due() + 61;
    CHECK(c.status(back) == Status::Overdue && c.fine(back) == 61);
    THROWS(s.desk.settle(id, back), Conflict);
    s.desk.receive(id, back);
    CHECK(c.fine(back + day) == 61 && c.status(back) == Status::Debt);
    THROWS(s.desk.settle(id, back - 1), Invalid);
    s.desk.settle(id, back + day);
    CHECK(c.status(back + day) == Status::Closed && c.paid() == back + day);
    THROWS(s.desk.settle(id, back + day), Conflict);
}
SCENARIO(Rental, Chronology) {
    Desk s;
    int id = s.issue();
    THROWS(s.desk.receive(id, at - 1), Invalid);
    s.desk.receive(id, at + 60);
    THROWS(s.issue(), Conflict);
    s.desk.issue(s.person, s.gear, 1, Plan::Daily, at + 60);
}
SCENARIO(Policy, Hourly) {
    auto p = policy(Plan::Hourly);
    THROWS(p->charge(-1, 721), Invalid);
    THROWS(p->charge(lastMinute + 1, 721), Invalid);
    CHECK(p->charge(0, 721) == 0 && p->charge(1, 721) == 31);
    CHECK(p->charge(60, 721) == 31 && p->charge(61, 721) == 61);
    CHECK(p->charge(day, 721) == 721 && p->charge(day + 1, 721) == 752);
}
SCENARIO(Policy, Daily) {
    auto p = policy(Plan::Daily);
    THROWS(p->charge(day, 0), Invalid);
    CHECK(p->charge(0, 100000) == 0 && p->charge(1, 100000) == 100000);
    CHECK(p->charge(day, 100000) == 100000 && p->charge(day + 1, 100000) == 200000);
    CHECK(p->charge(30000 * day, 100000) == 3000000000LL);
}
SCENARIO(Policy, Dispatch) {
    Desk s;
    const auto a = s.desk.quote(s.person, s.gear, 1, Plan::Hourly, at);
    const auto b = s.desk.quote(s.person, s.gear, 1, Plan::Daily, at);
    CHECK(a.fine(at + day + 1) == 31 && b.fine(at + day + 1) == 721);
    CHECK(a.ruleName() != b.ruleName() && policy(Plan::Daily) == policy(Plan::Daily));
}
SCENARIO(Rental, Schedule) {
    Desk s;
    int a = s.issue(3);
    int b = s.desk.issue(s.person, s.desk.item("B", "Б", "Зима", 1), 1, Plan::Daily, at);
    int c = s.desk.issue(s.person, s.desk.item("C", "В", "Зима", 1), 1, Plan::Daily, at);
    auto ids = s.desk.schedule(at + day + 1);
    CHECK(ids.size() == 3 && ids[0] == b && ids[1] == c && ids[2] == a);
    CHECK(s.desk.schedule(at + day + 1, Status::Overdue).size() == 2);
    CHECK(s.desk.schedule(at + day + 1, Status::Active).front() == a);
}
SCENARIO(Rental, Totals) {
    auto d = RentalDesk::demo(at);
    Summary s = d.summary(at);
    CHECK(s.active == 4 && s.available == 5 && s.overdue == 1);
    CHECK(s.debt == 1500 && d.contracts().get(17).fine(at) == 150);
    d.receive(17, at);
    s = d.summary(at);
    CHECK(s.available == 6 && s.debt == 1650 && s.overdue == 0);
}
SCENARIO(Rental, Copy) {
    Desk s;
    int id = s.issue();
    auto copy = s.desk;
    copy.receive(id, at);
    CHECK(!copy.busy(s.gear) && s.desk.busy(s.gear));
    std::ostringstream stream;
    stream << s.desk.contracts().get(id);
    CHECK(stream.str().find("Ольга") != std::string::npos);
}
SCENARIO(Clock, Format) {
    auto d = date(at);
    CHECK(d.size() == 16 && d[2] == '.' && d[5] == '.' && d[10] == ' ' && d[13] == ':');
    THROWS(date(-1), Invalid);
    THROWS(date(lastMinute + 1), Invalid);
}

SCENARIO(Contract, Html) {
    Desk s;
    s.desk.client("<А & Б>", "9131234567", s.person);
    const auto& contract = s.desk.contracts().get(s.issue());
    auto html = contractHtml(contract, at);
    CHECK(html.find("&lt;А &amp; Б&gt;") != std::string::npos);
    CHECK(html.find("1 × 721 ₽ = 721 ₽") != std::string::npos);

    auto demo = RentalDesk::demo(at);
    html = contractHtml(demo.contracts().get(17), at);
    CHECK(html.find("Дмитрий Чеботников") != std::string::npos);
    CHECK(html.find("Евгения Федорова") == std::string::npos);
}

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
    t.sql("UPDATE items SET service=1 WHERE id=14");
    auto copy = Store(t.db()).load();
    CHECK(copy.revision() == 1);
    CHECK(copy.items().get(14).code == "V009" && copy.summary(at).available == 5);
    const int id = 17;
    CHECK(contractHtml(d.contracts().get(id), at) == contractHtml(copy.contracts().get(id), at));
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
    c.change([](RentalDesk& d) { d.receive(3, at); });
    Controller next(t.path);
    CHECK(next.desk().contracts().get(3).rent() == 200 && next.desk().summary(at).available == 1);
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

int main(int argc, char** argv) {
    int total = 0, failed = 0;
    for (const auto& test : checks::all()) {
        if (argc > 1 && std::string(argv[1]) != test.name)
            continue;
        ++total;
        try {
            test.run();
            std::cout << "OK  " << test.name << '\n';
        } catch (const std::exception& e) {
            ++failed;
            std::cerr << "FAIL " << test.name << " " << e.what() << '\n';
        }
    }
    std::cout << total - failed << "/" << total << " passed\n";
    return failed || !total ? 1 : 0;
}
