#include "report.h"
#include <algorithm>
namespace rental {
namespace {
std::string escape(const std::string& s) {
    std::string result;
    for (char c : s) {
        if (c == '<')
            result += "&lt;";
        else if (c == '>')
            result += "&gt;";
        else if (c == '&')
            result += "&amp;";
        else
            result += c;
    }
    return result;
}
class HtmlBuilder final : public ReportBuilder {
public:
    void header(const std::string& title) override {
        out_ << "<!doctype html><html lang='ru'><meta charset='utf-8'><title>" << escape(title)
             << "</title><style>body{font:14px "
                "system-ui;color:#183346;margin:4%}header{color:#057960;font-weight:bold}"
                "table{border-collapse:collapse;font-size:13px}th,td{text-align:left;padding:9px;"
                "border-bottom:1px solid #cedbdc}"
                "th{background:#e5f4ed}p{font-weight:bold} @page{size:landscape} @media "
                "print{body{margin:0}td,th{font-size:9px;padding:4px}}"
                "</style><header>ПРОКАТ / СПОРТ</header><h2>"
             << escape(title) << "</h2><table>";
    }
    void row(const std::vector<std::string>& cells, bool heading) override {
        out_ << "<tr>";
        for (const std::string& s : cells)
            out_ << (heading ? "<th>" : "<td>") << escape(s) << (heading ? "</th>" : "</td>");
        out_ << "</tr>";
    }
    std::string finish(const std::string& totals) override {
        out_ << "</table><p>" << escape(totals) << "</p></html>";
        return out_.str();
    }
};
class CsvBuilder final : public ReportBuilder {
public:
    void header(const std::string&) override { out_ << "\xEF\xBB\xBF"; }
    void row(const std::vector<std::string>& cells, bool) override {
        bool first = true;
        for (const std::string& s : cells) {
            if (!first)
                out_ << ';';
            first = false;
            out_ << '"';
            // escape spreadsheet formulas
            if (!s.empty() && std::string("=+-@").find(s.front()) != std::string::npos)
                out_ << '\'';
            for (char c : s) {
                if (c == '"')
                    out_ << '"';
                out_ << c;
            }
            out_ << '"';
        }
        out_ << "\r\n";
    }
    std::string finish(const std::string&) override { return out_.str(); }
};
} // namespace
std::unique_ptr<ReportBuilder> HtmlReport::makeBuilder() const {
    return std::make_unique<HtmlBuilder>();
}
std::unique_ptr<ReportBuilder> CsvReport::makeBuilder() const {
    return std::make_unique<CsvBuilder>();
}
std::string Report::build(const RentalDesk& d, Minute at, std::optional<int> id) const {
    std::unique_ptr<ReportBuilder> b = makeBuilder();
    b->header((id ? "Договор № " + std::to_string(*id) : "Реестр договоров") + " · " + date(at));
    b->row({"№", "Клиент", "Телефон", "Инвентарь", "Код", "Выдан", "Срок возврата", "Возвращён",
            "Сутки, ₽", "Дней", "Прокат, ₽", "Штраф", "Мин. опоздания", "Штраф, ₽", "Оплата штрафа",
            "Статус"},
           true);
    Money rent = 0, debt = 0, estimate = 0, paid = 0;
    std::vector<int> ids = id ? std::vector<int>{*id} : d.schedule(at);
    for (int key : ids) {
        const Contract& c = d.contracts().get(key);
        const Terms& t = c.terms();
        rent += c.rent();
        if (c.paid())
            paid += c.fine(at);
        if (c.status(at) == Status::Debt)
            debt += c.fine(at);
        if (c.status(at) == Status::Overdue)
            estimate += c.fine(at);
        b->row({std::to_string(key), t.name, t.phone, t.title, t.code, date(c.start()), date(c.due()),
                c.returned() ? date(*c.returned()) : "", std::to_string(t.rate),
                std::to_string(c.days()), std::to_string(c.rent()), c.ruleName(),
                std::to_string(c.late(at)), std::to_string(c.fine(at)), c.paid() ? date(*c.paid()) : "",
                label(c.status(at))},
               false);
    }
    return b->finish("Прокат: " + std::to_string(rent) + " ₽ · Штрафы оплачены: " +
                     std::to_string(paid) + " ₽ · Долг: " + std::to_string(debt) +
                     " ₽ · Предварительные штрафы: " + std::to_string(estimate) + " ₽");
}
} // namespace rental
