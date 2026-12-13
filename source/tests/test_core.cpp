#include "check.h"
#include <sstream>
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
    THROWS(s.desk.maintenance(s.gear, true), Conflict);
    CHECK(s.desk.summary(at).available == 0);
}
SCENARIO(Rental, Repair) {
    Desk s;
    s.desk.receive(s.issue(), at, true);
    CHECK(!s.desk.busy(s.gear) && s.desk.items().get(s.gear).service);
    THROWS(s.issue(), Conflict);
    s.desk.maintenance(s.gear, false);
    CHECK(s.desk.summary(at).available == 1);
    s.issue();
}
SCENARIO(Rental, Extend) {
    Desk s;
    int id = s.issue();
    s.desk.extend(id, 1, at + day);
    auto& c = s.desk.contracts().get(id);
    THROWS(s.desk.extend(id, 364, at + day), Invalid);
    THROWS(s.desk.extend(id, 0, at + day), Invalid);
    THROWS(s.desk.extend(id, 1, at + 2 * day + 1), Conflict);
    CHECK(c.days() == 2 && c.rent() == 1442);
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
    THROWS(s.desk.extend(id, 1, c.due()), Conflict);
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
    CHECK(c.status(back + day) == Status::Closed && s.desk.summary(back + day).paid == 61);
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
    CHECK(s.active == 4 && s.available == 4 && s.overdue == 1);
    CHECK(s.debt == 1500 && s.paid == 80 && s.estimate == 150 && s.rent == 9660);
    d.receive(17, at);
    s = d.summary(at);
    CHECK(s.available == 5 && s.debt == 1650 && !s.estimate);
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
