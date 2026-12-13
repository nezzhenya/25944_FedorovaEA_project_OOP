#include "check.h"
#include "report.h"
#include <algorithm>
using namespace rental;
using namespace sample;
SCENARIO(Report, Html) {
    Desk s;
    s.desk.client("<А & Б>", "9131234567", s.person);
    s.issue();
    std::string html = HtmlReport().build(s.desk, at);
    CHECK(html.find("&lt;А &amp; Б&gt;") != std::string::npos);
    CHECK(html.find("Прокат: 721") != std::string::npos);
}
SCENARIO(Report, Csv) {
    Desk s;
    s.desk.client("=A1;\"x\"", "9131234567", s.person);
    s.issue();
    auto csv = CsvReport().build(s.desk, at);
    CHECK(csv.find("\xEF\xBB\xBF") == 0);
    CHECK(csv.find("'=A1;\"\"x\"\"") != std::string::npos);
    CHECK(std::count(csv.begin(), csv.end(), '\n') == 2);
}
SCENARIO(Report, Single) {
    auto d = RentalDesk::demo(at);
    auto html = HtmlReport().build(d, at, 17);
    CHECK(html.find("Анна") != std::string::npos && html.find("Илья") == std::string::npos);
    THROWS(HtmlReport().build(d, at, 99), Invalid);
}
SCENARIO(Report, Empty) {
    RentalDesk d;
    auto csv = CsvReport().build(d, at);
    CHECK(std::count(csv.begin(), csv.end(), '\n') == 1);
    CHECK(HtmlReport().build(d, at).find("Долг: 0") != std::string::npos);
}
