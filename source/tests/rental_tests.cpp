#include "storage.h"
#include "rental_pricing.h"
#include "sqlite.h"
#include <gtest/gtest.h>
#include <random>
#include <sstream>

using namespace rental;

namespace {
const Minute at = closingTime(29000000) - 6 * 60;
// Каждый тест начинает работу с одним клиентом и одной парой лыж.
class Rental : public testing::Test {
protected:
    RentalDesk desk;
    int person = desk.client(" Ольга ", "8 (913) 123-45-67");
    int gear = desk.item("sk-01", "Лыжи", "Зима", 721, 600);
    int issue(int hours = 1, Tariff tariff = Tariff::Hourly) {
        return desk.issue(person, gear, hours, tariff, at);
    }
};
using Catalog = Rental;
using Pricing = Rental;
} // namespace

TEST_F(Catalog, Phone) {
    ASSERT_EQ(desk.clients().get(person).name, "Ольга");
    ASSERT_EQ(desk.clients().get(person).phone, "+79131234567");
    ASSERT_THROW(desk.client("Другой", "9131234567"), Conflict);
    ASSERT_THROW(desk.client("Ошибка", "+49131234567"), Invalid);
    ASSERT_THROW(desk.client("   ", "9000000000"), Invalid);
}
TEST_F(Catalog, Code) {
    ASSERT_EQ(desk.items().get(gear).code, "SK-01");
    ASSERT_THROW(desk.item(" SK-01 ", "Дубль", "Зима", 200, 600), Conflict);
    ASSERT_THROW(desk.item("Лыжи", "Беговые", "Зима", 200, 600), Invalid);
    ASSERT_THROW(desk.item("X", "Беговые", "Зима", 0, 600), Invalid);
    ASSERT_THROW(desk.item("X", "Беговые", "Зима", 100001, 600), Invalid);
    ASSERT_EQ(desk.items().rows().size(), 1);
}
TEST_F(Catalog, Delete) {
    desk.removeClient(person);
    desk.removeItem(gear);
    ASSERT_THROW(desk.clients().get(person), Invalid);
    ASSERT_THROW(desk.items().get(gear), Invalid);
    ASSERT_GT(desk.client("Иван", "9999999999"), gear);
}
TEST_F(Catalog, History) {
    int id = issue();
    desk.receive(id, at);
    ASSERT_THROW(desk.removeClient(person), Conflict);
    ASSERT_THROW(desk.removeItem(gear), Conflict);
    desk.item("XX", "Лыжи 2", "Зима", 123, 600, gear);
    desk.client("Ирина", "9000000000", person);
    const Contract& contract = desk.contracts().get(id);
    ASSERT_TRUE(contract.terms().code == "SK-01" && contract.terms().name == "Ольга" && contract.rent() == 721);
    ASSERT_EQ(desk.contracts().get(issue()).rent(), 123);
}
TEST_F(Rental, Preview) {
    Contract preview = desk.quote(person, gear, 2, Tariff::Hourly, at);
    ASSERT_TRUE(!desk.busy(gear) && desk.contracts().rows().empty());
    ASSERT_TRUE(preview.rent() == 1442 && preview.due() == at + 120);
    ASSERT_EQ(issue(2, Tariff::Hourly), preview.id());
}
TEST_F(Rental, Limits) {
    ASSERT_THROW(issue(0), Invalid);
    ASSERT_THROW(issue(Contract::maxHours + 1), Invalid);
    ASSERT_THROW(issue(1, static_cast<Tariff>(2)), Invalid);
    ASSERT_THROW(desk.quote(person, gear, 1, Tariff::Hourly, lastMinute), Invalid);
    ASSERT_THROW(desk.quote(99, gear, 1, Tariff::Hourly, at), Invalid);
    ASSERT_EQ(desk.contracts().get(issue(Contract::maxHours)).due(), at + 365 * day);
}
TEST_F(Rental, DoubleIssue) {
    issue();
    ASSERT_THROW(issue(), Conflict);
    ASSERT_EQ(desk.summary(at).available, 0);
}

TEST_F(Rental, OnTime) {
    int id = issue();
    const Contract& contract = desk.contracts().get(id);
    ASSERT_EQ(contract.status(contract.due()), Status::Active);
    desk.receive(id, contract.due());
    ASSERT_TRUE(contract.status(at + day * 4) == Status::Closed && contract.fine(at + day * 4) == 0);
    ASSERT_THROW(desk.settle(id, contract.due()), Conflict);
    ASSERT_THROW(desk.receive(id, contract.due()), Conflict);
}
TEST_F(Rental, LatePayment) {
    int id = issue();
    const Contract& contract = desk.contracts().get(id);
    Minute back = contract.due() + 61;
    ASSERT_TRUE(contract.status(back) == Status::Overdue && contract.fine(back) == 1442);
    ASSERT_THROW(desk.settle(id, back), Conflict);
    desk.receive(id, back);
    ASSERT_TRUE(contract.fine(back + day) == 1442 && contract.status(back) == Status::Debt);
    ASSERT_THROW(desk.settle(id, back - 1), Invalid);
    desk.settle(id, back + day);
    ASSERT_TRUE(contract.status(back + day) == Status::Closed && contract.paid() == back + day);
    ASSERT_THROW(desk.settle(id, back + day), Conflict);
}
TEST_F(Rental, Chronology) {
    int id = issue();
    ASSERT_THROW(desk.receive(id, at - 1), Invalid);
    desk.receive(id, at + 60);
    ASSERT_THROW(issue(), Conflict);
    desk.issue(person, gear, 1, Tariff::Hourly, at + 60);
}
TEST_F(Pricing, UntilClosing) {
    const Minute closing = closingTime(at);
    const Minute start = closing - 145;
    const Contract hourly = desk.quote(person, gear, 2, Tariff::Hourly, start);
    const Contract fixed = desk.quote(person, gear, 0, Tariff::UntilClosing, start);
    ASSERT_EQ(hourly.rent(), 1442);
    ASSERT_EQ(hourly.due(), start + 120);
    ASSERT_EQ(fixed.rent(), 600);
    ASSERT_EQ(fixed.due(), closing);
    ASSERT_EQ(date(closing).substr(11), "21:00");
    ASSERT_EQ(fixed.fine(closing), 0);
    ASSERT_EQ(fixed.fine(closing + 61), 1442);
    ASSERT_THROW(desk.quote(person, gear, 0, Tariff::UntilClosing, closing), Invalid);
    ASSERT_THROW(desk.quote(person, gear, 0, Tariff::UntilClosing, closing + 1), Invalid);
    ASSERT_EQ(desk.quote(person, gear, 1, Tariff::Hourly, closing - 1).due(), closing + 59);
    ASSERT_THROW(desk.issue(person, gear, 1, Tariff::Hourly, closing), Invalid);
    ASSERT_THROW(desk.issue(person, gear, 1, Tariff::Hourly, closing + 1), Invalid);
    ASSERT_TRUE(desk.contracts().rows().empty());
}
TEST_F(Rental, Schedule) {
    int a = issue(3);
    int skis = desk.item("B", "Лыжи", "Зима", 100, 600);
    int skates = desk.item("C", "Коньки", "Зима", 100, 600);
    int b = desk.issue(person, skis, 1, Tariff::Hourly, at);
    int c = desk.issue(person, skates, 1, Tariff::Hourly, at);
    std::vector<int> ids = desk.schedule(at + 61);
    ASSERT_EQ(ids, (std::vector<int>{b, c, a}));
    ASSERT_EQ(desk.schedule(at + 61, Status::Overdue).size(), 2);
    ASSERT_EQ(desk.schedule(at + 61, Status::Active), std::vector<int>{a});
}
TEST_F(Rental, Totals) {
    desk = RentalDesk::demo(at);
    Summary totals = desk.summary(at);
    ASSERT_TRUE(totals.active == 4 && totals.available == 5 && totals.overdue == 1);
    ASSERT_TRUE(totals.debt == 1500 && desk.contracts().get(17).fine(at) == 150);
    desk.receive(17, at);
    totals = desk.summary(at);
    ASSERT_TRUE(totals.available == 6 && totals.debt == 1650 && totals.overdue == 0);
    const Minute overnight = closingTime(at) + 5 * 60;
    desk = RentalDesk::demo(overnight);
    ASSERT_EQ(desk.summary(overnight).overdue, 1);
    ASSERT_EQ(desk.contracts().get(17).fine(overnight), 150);
}
TEST_F(Rental, Copy) {
    int id = issue();
    RentalDesk copy = desk;
    copy.receive(id, at);
    ASSERT_TRUE(!copy.busy(gear) && desk.busy(gear));
    std::ostringstream stream;
    stream << desk.contracts().get(id);
    ASSERT_NE(stream.str().find("Ольга"), std::string::npos);
}
TEST(Clock, Format) {
    std::string d = date(at);
    ASSERT_TRUE(d.size() == 16 && d[2] == '.' && d[5] == '.' && d[10] == ' ' && d[13] == ':');
    ASSERT_THROW(date(-1), Invalid);
    ASSERT_THROW(date(lastMinute + 1), Invalid);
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

class Storage : public Rental {
protected:
    Temp t;
};
} // namespace

TEST_F(Storage, RoundTrip) {
    Store db(t.db());
    ASSERT_EQ(db.load().revision(), 0);
    desk = RentalDesk::demo(at);
    db.save(desk);
    RentalDesk copy = Store(t.db()).load();
    ASSERT_EQ(copy.revision(), 1);
    ASSERT_TRUE(copy.items().get(14).code == "009" && copy.summary(at).available == 5);
    const int id = 15;
    const Contract& original = desk.contracts().get(id);
    const Contract& loaded = copy.contracts().get(id);
    ASSERT_EQ(loaded.id(), original.id());
    ASSERT_EQ(loaded.terms().client, original.terms().client);
    ASSERT_EQ(loaded.terms().item, original.terms().item);
    ASSERT_EQ(loaded.terms().name, original.terms().name);
    ASSERT_EQ(loaded.terms().phone, original.terms().phone);
    ASSERT_EQ(loaded.terms().title, original.terms().title);
    ASSERT_EQ(loaded.terms().code, original.terms().code);
    ASSERT_EQ(loaded.terms().fineRate, original.terms().fineRate);
    ASSERT_EQ(loaded.terms().tariff, Tariff::UntilClosing);
    ASSERT_EQ(loaded.start(), original.start());
    ASSERT_EQ(loaded.due(), original.due());
    ASSERT_EQ(loaded.rent(), original.rent());
    ASSERT_EQ(loaded.returned(), original.returned());
    ASSERT_EQ(loaded.paid(), original.paid());
    ASSERT_EQ(loaded.fine(at), original.fine(at));
    ASSERT_EQ(loaded.status(at), original.status(at));
    ASSERT_EQ(copy.client("Тест", "9131234567"), 21);
}
TEST_F(Storage, Rollback) {
    Store db(t.db());
    db.save(desk);
    t.sql("CREATE TRIGGER reject BEFORE INSERT ON contracts BEGIN SELECT RAISE(ABORT,'stop'); END");
    issue();
    ASSERT_THROW(db.save(desk), StorageError);
    RentalDesk restored = db.load();
    ASSERT_TRUE(restored.revision() == 1 && desk.revision() == 1);
    ASSERT_TRUE(restored.contracts().rows().empty() && restored.items().get(gear).hourlyRate == 721);
    t.sql("DROP TRIGGER reject");
    db.save(desk);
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
    int id = issue();
    desk.client("О'Коннор", "9000000000", person);
    desk.item("ZZ", "Обновлено", "Зима", 900, 600, gear);
    db.save(desk);
    RentalDesk d = db.load();
    ASSERT_EQ(d.clients().get(person).name, "О'Коннор");
    ASSERT_TRUE(d.contracts().get(id).terms().name == "Ольга" && d.contracts().get(id).rent() == 721);
}
TEST(Controller, FullCycle) {
    Temp t;
    Controller c(t.path);
    c.change([](RentalDesk& d) { d.client("Лена", "9131234567"); });
    c.change([](RentalDesk& d) { d.item("X", "Шлем", "Защита", 100, 600); });
    c.change([](RentalDesk& d) { d.issue(1, 2, 2, Tariff::Hourly, at); });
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
