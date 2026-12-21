#include "storage.h"
#include "sqlite.h"
#include <gtest/gtest.h>
#include <random>
#include <sstream>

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

TEST(Catalog, Phone) {
    Desk s;
    ASSERT_EQ(s.desk.clients().get(s.person).name, "Ольга");
    ASSERT_EQ(s.desk.clients().get(s.person).phone, "+79131234567");
    ASSERT_THROW(s.desk.client("Другой", "9131234567"), Conflict);
    ASSERT_THROW(s.desk.client("Ошибка", "+49131234567"), Invalid);
    ASSERT_THROW(s.desk.client("   ", "9000000000"), Invalid);
}
TEST(Catalog, Code) {
    Desk s;
    ASSERT_EQ(s.desk.items().get(s.gear).code, "SK-01");
    ASSERT_THROW(s.desk.item(" SK-01 ", "Дубль", "Зима", 200), Conflict);
    ASSERT_THROW(s.desk.item("Лыжи", "Беговые", "Зима", 200), Invalid);
    ASSERT_THROW(s.desk.item("X", "Беговые", "Зима", 0), Invalid);
    ASSERT_THROW(s.desk.item("X", "Беговые", "Зима", 100001), Invalid);
    ASSERT_EQ(s.desk.items().rows().size(), 1);
}
TEST(Catalog, Delete) {
    Desk s;
    s.desk.removeClient(s.person);
    s.desk.removeItem(s.gear);
    ASSERT_THROW(s.desk.clients().get(s.person), Invalid);
    ASSERT_THROW(s.desk.items().get(s.gear), Invalid);
    ASSERT_GT(s.desk.client("Иван", "9999999999"), s.gear);
}
TEST(Catalog, History) {
    Desk s;
    int id = s.issue();
    s.desk.receive(id, at);
    ASSERT_THROW(s.desk.removeClient(s.person), Conflict);
    ASSERT_THROW(s.desk.removeItem(s.gear), Conflict);
    s.desk.item("XX", "Лыжи 2", "Зима", 123, s.gear);
    s.desk.client("Ирина", "9000000000", s.person);
    const Contract& c = s.desk.contracts().get(id);
    ASSERT_TRUE(c.terms().code == "SK-01" && c.terms().name == "Ольга" && c.rent() == 721);
    ASSERT_EQ(s.desk.contracts().get(s.issue()).rent(), 123);
}
TEST(Rental, Preview) {
    Desk s;
    Contract q = s.desk.quote(s.person, s.gear, 2, Plan::Daily, at);
    ASSERT_TRUE(!s.desk.busy(s.gear) && s.desk.contracts().rows().empty());
    ASSERT_TRUE(q.rent() == 1442 && q.due() == at + 2 * day);
    ASSERT_EQ(s.issue(2, Plan::Daily), q.id());
}
TEST(Rental, Limits) {
    Desk s;
    ASSERT_THROW(s.issue(0), Invalid);
    ASSERT_THROW(s.issue(366), Invalid);
    ASSERT_THROW(s.issue(1, static_cast<Plan>(2)), Invalid);
    ASSERT_THROW(s.desk.quote(s.person, s.gear, 1, Plan::Daily, lastMinute), Invalid);
    ASSERT_THROW(s.desk.quote(99, s.gear, 1, Plan::Daily, at), Invalid);
    ASSERT_EQ(s.desk.contracts().get(s.issue(365)).days(), 365);
}
TEST(Rental, DoubleIssue) {
    Desk s;
    s.issue();
    ASSERT_THROW(s.issue(), Conflict);
    ASSERT_EQ(s.desk.summary(at).available, 0);
}

TEST(Rental, OnTime) {
    Desk s;
    int id = s.issue();
    const Contract& c = s.desk.contracts().get(id);
    ASSERT_EQ(c.status(c.due()), Status::Active);
    s.desk.receive(id, c.due());
    ASSERT_TRUE(c.status(at + day * 4) == Status::Closed && c.fine(at + day * 4) == 0);
    ASSERT_THROW(s.desk.settle(id, c.due()), Conflict);
    ASSERT_THROW(s.desk.receive(id, c.due()), Conflict);
}
TEST(Rental, LatePayment) {
    Desk s;
    int id = s.issue();
    const Contract& c = s.desk.contracts().get(id);
    Minute back = c.due() + 61;
    ASSERT_TRUE(c.status(back) == Status::Overdue && c.fine(back) == 61);
    ASSERT_THROW(s.desk.settle(id, back), Conflict);
    s.desk.receive(id, back);
    ASSERT_TRUE(c.fine(back + day) == 61 && c.status(back) == Status::Debt);
    ASSERT_THROW(s.desk.settle(id, back - 1), Invalid);
    s.desk.settle(id, back + day);
    ASSERT_TRUE(c.status(back + day) == Status::Closed && c.paid() == back + day);
    ASSERT_THROW(s.desk.settle(id, back + day), Conflict);
}
TEST(Rental, Chronology) {
    Desk s;
    int id = s.issue();
    ASSERT_THROW(s.desk.receive(id, at - 1), Invalid);
    s.desk.receive(id, at + 60);
    ASSERT_THROW(s.issue(), Conflict);
    s.desk.issue(s.person, s.gear, 1, Plan::Daily, at + 60);
}
TEST(Policy, Hourly) {
    std::shared_ptr<const FinePolicy> p = policy(Plan::Hourly);
    ASSERT_THROW(p->charge(-1, 721), Invalid);
    ASSERT_THROW(p->charge(lastMinute + 1, 721), Invalid);
    ASSERT_TRUE(p->charge(0, 721) == 0 && p->charge(1, 721) == 31);
    ASSERT_TRUE(p->charge(60, 721) == 31 && p->charge(61, 721) == 61);
    ASSERT_TRUE(p->charge(day, 721) == 721 && p->charge(day + 1, 721) == 752);
}
TEST(Policy, Daily) {
    std::shared_ptr<const FinePolicy> p = policy(Plan::Daily);
    ASSERT_THROW(p->charge(day, 0), Invalid);
    ASSERT_TRUE(p->charge(0, 100000) == 0 && p->charge(1, 100000) == 100000);
    ASSERT_TRUE(p->charge(day, 100000) == 100000 && p->charge(day + 1, 100000) == 200000);
    ASSERT_EQ(p->charge(30000 * day, 100000), 3000000000LL);
}
TEST(Policy, Dispatch) {
    Desk s;
    const Contract a = s.desk.quote(s.person, s.gear, 1, Plan::Hourly, at);
    const Contract b = s.desk.quote(s.person, s.gear, 1, Plan::Daily, at);
    ASSERT_TRUE(a.fine(at + day + 1) == 31 && b.fine(at + day + 1) == 721);
    ASSERT_TRUE(a.ruleName() != b.ruleName() && policy(Plan::Daily) == policy(Plan::Daily));
}
TEST(Rental, Schedule) {
    Desk s;
    int a = s.issue(3);
    int b = s.desk.issue(s.person, s.desk.item("B", "Б", "Зима", 1), 1, Plan::Daily, at);
    int c = s.desk.issue(s.person, s.desk.item("C", "В", "Зима", 1), 1, Plan::Daily, at);
    std::vector<int> ids = s.desk.schedule(at + day + 1);
    ASSERT_TRUE(ids.size() == 3 && ids[0] == b && ids[1] == c && ids[2] == a);
    ASSERT_EQ(s.desk.schedule(at + day + 1, Status::Overdue).size(), 2);
    ASSERT_EQ(s.desk.schedule(at + day + 1, Status::Active).front(), a);
}
TEST(Rental, Totals) {
    RentalDesk d = RentalDesk::demo(at);
    Summary s = d.summary(at);
    ASSERT_TRUE(s.active == 4 && s.available == 5 && s.overdue == 1);
    ASSERT_TRUE(s.debt == 1500 && d.contracts().get(17).fine(at) == 150);
    d.receive(17, at);
    s = d.summary(at);
    ASSERT_TRUE(s.available == 6 && s.debt == 1650 && s.overdue == 0);
}
TEST(Rental, Copy) {
    Desk s;
    int id = s.issue();
    RentalDesk copy = s.desk;
    copy.receive(id, at);
    ASSERT_TRUE(!copy.busy(s.gear) && s.desk.busy(s.gear));
    std::ostringstream stream;
    stream << s.desk.contracts().get(id);
    ASSERT_NE(stream.str().find("Ольга"), std::string::npos);
}
TEST(Clock, Format) {
    std::string d = date(at);
    ASSERT_TRUE(d.size() == 16 && d[2] == '.' && d[5] == '.' && d[10] == ' ' && d[13] == ':');
    ASSERT_THROW(date(-1), Invalid);
    ASSERT_THROW(date(lastMinute + 1), Invalid);
}

TEST(Contract, Html) {
    Desk s;
    s.desk.client("<А & Б>", "9131234567", s.person);
    const Contract& contract = s.desk.contracts().get(s.issue());
    std::string html = contractHtml(contract, at);
    ASSERT_NE(html.find("&lt;А &amp; Б&gt;"), std::string::npos);
    ASSERT_NE(html.find("1 × 721 ₽ = 721 ₽"), std::string::npos);

    RentalDesk demo = RentalDesk::demo(at);
    html = contractHtml(demo.contracts().get(17), at);
    ASSERT_NE(html.find("Дмитрий Чеботников"), std::string::npos);
    ASSERT_EQ(html.find("Евгения Федорова"), std::string::npos);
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

class Storage : public testing::Test {
protected:
    Temp t;
};
} // namespace

TEST_F(Storage, RoundTrip) {
    Store db(t.db());
    ASSERT_EQ(db.load().revision(), 0);
    RentalDesk d = RentalDesk::demo(at);
    db.save(d);
    t.sql("UPDATE items SET service=1 WHERE id=14");
    RentalDesk copy = Store(t.db()).load();
    ASSERT_EQ(copy.revision(), 1);
    ASSERT_TRUE(copy.items().get(14).code == "V009" && copy.summary(at).available == 5);
    const int id = 17;
    ASSERT_EQ(contractHtml(d.contracts().get(id), at), contractHtml(copy.contracts().get(id), at));
    ASSERT_EQ(copy.client("Тест", "9131234567"), 21);
}
TEST_F(Storage, Rollback) {
    Store db(t.db());
    Desk s;
    db.save(s.desk);
    t.sql("CREATE TRIGGER reject BEFORE INSERT ON contracts BEGIN SELECT RAISE(ABORT,'stop'); END");
    s.issue();
    ASSERT_THROW(db.save(s.desk), StorageError);
    RentalDesk restored = db.load();
    ASSERT_TRUE(restored.revision() == 1 && s.desk.revision() == 1);
    ASSERT_TRUE(restored.contracts().rows().empty() && restored.items().get(s.gear).rate == 721);
    t.sql("DROP TRIGGER reject");
    db.save(s.desk);
    ASSERT_EQ(db.load().revision(), 2);
}
TEST_F(Storage, Conflict) {
    Store db(t.db());
    RentalDesk a = db.load(), b = db.load();
    a.client("Первый", "9131111111");
    db.save(a);
    b.client("Второй", "9132222222");
    ASSERT_THROW(db.save(b), Conflict);
    ASSERT_EQ(db.load().clients().get(1).name, "Первый");
}
TEST_F(Storage, ForeignFile) {
    t.sql("CREATE TABLE other(id INTEGER); INSERT INTO other VALUES(42);");
    ASSERT_THROW(Store(t.db()), StorageError);
    ASSERT_EQ(sql::scalar(sql::Connection(t.db().u8string()), "SELECT id FROM other"), 42);
}
TEST_F(Storage, History) {
    Store db(t.db());
    RentalDesk d = RentalDesk::demo(at);
    db.save(d);
    t.sql("UPDATE contracts SET start_min=start_min-10000 WHERE id=20");
    ASSERT_THROW(db.load(), StorageError);
}
TEST_F(Storage, ForeignKey) {
    Store db(t.db());
    RentalDesk d = RentalDesk::demo(at);
    db.save(d);
    ASSERT_THROW(t.sql("DELETE FROM clients WHERE id=1"), StorageError);
    t.sql("PRAGMA foreign_keys=OFF; DELETE FROM clients WHERE id=1");
    ASSERT_THROW(db.load(), StorageError);
}
TEST_F(Storage, UniqueOpen) {
    Store db(t.db());
    RentalDesk d = RentalDesk::demo(at);
    db.save(d);
    ASSERT_THROW(t.sql("UPDATE contracts SET return_min=NULL,paid_min=NULL WHERE id=15"), StorageError);
    ASSERT_TRUE(db.load().contracts().get(15).paid().has_value());
}
TEST_F(Storage, Snapshot) {
    Store db(t.db());
    Desk s;
    int id = s.issue();
    s.desk.client("О'Коннор", "9000000000", s.person);
    s.desk.item("ZZ", "Обновлено", "Зима", 900, s.gear);
    db.save(s.desk);
    RentalDesk d = db.load();
    ASSERT_EQ(d.clients().get(s.person).name, "О'Коннор");
    ASSERT_TRUE(d.contracts().get(id).terms().name == "Ольга" && d.contracts().get(id).rent() == 721);
}
TEST(Controller, FullCycle) {
    Temp t;
    Controller c(t.path);
    c.change([](RentalDesk& d) { d.client("Лена", "9131234567"); });
    c.change([](RentalDesk& d) { d.item("X", "Шлем", "Защита", 100); });
    c.change([](RentalDesk& d) { d.issue(1, 2, 2, Plan::Hourly, at); });
    c.change([](RentalDesk& d) { d.receive(3, at); });
    Controller next(t.path);
    ASSERT_TRUE(next.desk().contracts().get(3).rent() == 200 && next.desk().summary(at).available == 1);
    ASSERT_EQ(next.desk().contracts().get(3).status(at), Status::Closed);
}
TEST(Controller, DemoIsolation) {
    Temp t;
    Controller c(t.path);
    ASSERT_THROW(c.resetDemo(), Conflict);
    c.open(true);
    c.change([](RentalDesk& d) { d.settle(16, now()); });
    ASSERT_EQ(c.desk().summary(now()).debt, 0);
    c.resetDemo();
    ASSERT_EQ(c.desk().summary(now()).debt, 1500);
    c.open(false);
    ASSERT_TRUE(c.desk().contracts().rows().empty());
}
TEST(Controller, Errors) {
    Temp t;
    Controller c(t.path);
    ASSERT_THROW(c.change([](RentalDesk& d) {
        d.client("Оля", "9131234567");
        d.removeItem(9);
    }),
           Invalid);
    ASSERT_TRUE(c.desk().clients().rows().empty());
    ASSERT_TRUE(Controller(t.path).desk().clients().rows().empty());
}
TEST(Controller, StaleWindow) {
    Temp t;
    Controller a(t.path), b(t.path);
    a.change([](RentalDesk& d) { d.client("Аня", "9231234567"); });
    ASSERT_THROW(b.change([](RentalDesk& d) { d.client("Саша", "9231234568"); }), Conflict);
    ASSERT_TRUE(b.desk().clients().rows().empty());
    b.open(false);
    ASSERT_EQ(b.desk().clients().get(1).name, "Аня");
}
