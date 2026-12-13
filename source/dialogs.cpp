#include "dialogs.h"
#include "report.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSpinBox>
#include <QVBoxLayout>

namespace rental {
QString rub(Money value) {
    return QLocale(QLocale::Russian).toString(static_cast<qlonglong>(value)) + " ₽";
}
bool confirm(QWidget* owner, const QString& title, const QString& question, const QString& action) {
    QMessageBox box(QMessageBox::Question, title, "", QMessageBox::NoButton, owner);
    box.setTextFormat(Qt::PlainText);
    box.setText(question);
    auto yes = box.addButton(action, QMessageBox::AcceptRole);
    box.setDefaultButton(box.addButton("Отмена", QMessageBox::RejectRole));
    box.exec();
    return box.clickedButton() == yes;
}
void reportError(QWidget* owner, const std::exception& e) {
    QMessageBox message(QMessageBox::Warning, "Пункт проката", "", QMessageBox::Ok, owner);
    message.setTextFormat(Qt::PlainText);
    message.setText(QString::fromUtf8(e.what()));
    message.exec();
}
namespace {
class Form : public QDialog {
    QDialogButtonBox* buttons = new QDialogButtonBox(this);

public:
    QFormLayout* rows = new QFormLayout;
    explicit Form(QWidget* owner, const QString& title) : QDialog(owner) {
        setWindowTitle(title);
        setMinimumWidth(435);
        setWindowFlag(Qt::WindowContextHelpButtonHint, false);
        auto layout = new QVBoxLayout(this);
        layout->setContentsMargins(20, 18, 20, 18);
        layout->setSpacing(20);
        rows->setVerticalSpacing(12);
        rows->setHorizontalSpacing(18);
        rows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        layout->addLayout(rows);
        layout->addWidget(buttons);
    }
    QLineEdit* field(const QString& caption, const std::string& initial = {}) {
        auto edit = new QLineEdit(text(initial), this);
        edit->setMaxLength(90);
        rows->addRow(caption, edit);
        return edit;
    }
    QSpinBox* number(const QString& caption, int max, int value = 1) {
        auto spin = new QSpinBox(this);
        spin->setRange(1, max);
        spin->setValue(value);
        rows->addRow(caption, spin);
        return spin;
    }
    QLabel* line(const QString& label, const QString& value) {
        auto info = new QLabel(this);
        info->setTextFormat(Qt::PlainText);
        info->setWordWrap(true);
        info->setMinimumWidth(335);
        const auto bounds = info->fontMetrics().boundingRect(
            QRect(0, 0, 320, 2000), Qt::TextWrapAnywhere | Qt::TextWordWrap, value);
        info->setMinimumHeight(qMax(bounds.height() + 4, info->fontMetrics().height() + 4));
        info->setTextInteractionFlags(Qt::TextSelectableByMouse);
        info->setText(value);
        auto caption = new QLabel(label, this);
        caption->setMinimumWidth(caption->sizeHint().width());
        rows->addRow(caption, info);
        return info;
    }
    void closeButton(const QString& caption) {
        connect(buttons->addButton(caption, QDialogButtonBox::RejectRole), &QPushButton::clicked, this,
                &QDialog::reject);
    }
    void action(const QString& caption, std::function<void()> callback, bool finish = true) {
        auto button = buttons->addButton(caption, QDialogButtonBox::AcceptRole);
        button->setObjectName("submit");
        button->setDefault(true);
        connect(button, &QPushButton::clicked, this, [this, callback, finish] {
            try {
                callback();
                if (finish)
                    accept();
            } catch (const std::exception& e) {
                reportError(this, e);
            }
        });
    }
    bool save(const QString& caption, std::function<void()> callback) {
        closeButton("Отмена");
        action(caption, callback);
        return exec() == Accepted;
    }
};
} // namespace

int editRecord(QWidget* owner, Controller& app, bool person, int id) {
    int result = 0;
    if (person) {
        Form form(owner, id ? "Карточка клиента" : "Новый клиент");
        Client c = id ? app.desk().clients().get(id) : Client{};
        auto name = form.field("Имя и фамилия", c.name);
        name->setObjectName("name");
        auto phone = form.field("Телефон", c.phone);
        phone->setObjectName("phone");
        phone->setPlaceholderText("+7 913 123-45-67");
        if (form.save("Сохранить", [&] {
                app.change([&](RentalDesk& d) {
                    result = d.client(name->text().toStdString(), phone->text().toStdString(), id);
                });
            }))
            return result;
    } else {
        Form form(owner, id ? "Карточка инвентаря" : "Новый инвентарь");
        Item i = id ? app.desk().items().get(id) : Item{};
        auto code = form.field("Инвентарный номер", i.code);
        code->setObjectName("code");
        code->setMaxLength(24);
        code->setPlaceholderText("SK-001");
        auto name = form.field("Название", i.name);
        name->setObjectName("name");
        auto category = form.field("Категория", i.category);
        category->setObjectName("category");
        auto rate = form.number("Тариф за сутки, ₽", 100000, id ? i.rate : 500);
        if (form.save("Сохранить", [&] {
                app.change([&](RentalDesk& d) {
                    result = d.item(code->text().toStdString(), name->text().toStdString(),
                                    category->text().toStdString(), rate->value(), id);
                });
            }))
            return result;
    }
    return 0;
}

int issue(QWidget* owner, Controller& app, int client, int item) {
    const auto& d = app.desk();
    if (d.clients().rows().empty())
        throw Invalid("Сначала добавьте клиента на вкладке «Клиенты».");
    Form form(owner, "Новая выдача");
    auto people = new QComboBox(&form);
    auto gear = new QComboBox(&form);
    for (const auto& [id, c] : d.clients().rows())
        people->addItem(text(c.name) + "   " + text(c.phone), id);
    for (const auto& [id, i] : d.items().rows())
        if (!i.service && !d.busy(id))
            gear->addItem(text(i.code) + "   " + text(i.name) + "   " + rub(i.rate) + "/сут.", id);
    if (!gear->count())
        throw Invalid("Нет свободного инвентаря. Добавьте вещь или оформите возврат.");
    for (auto box : {people, gear}) {
        box->setMinimumContentsLength(32);
        box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        box->setMaxVisibleItems(16);
    }
    if (client)
        people->setCurrentIndex(people->findData(client));
    if (item)
        gear->setCurrentIndex(gear->findData(item));
    form.rows->addRow("Клиент", people);
    form.rows->addRow("Инвентарь", gear);
    auto days = form.number("Срок в сутках", Contract::maxDays);
    auto policy = new QComboBox(&form);
    policy->addItems({"За начатый час · 1/24 тарифа", "За начатые сутки · полный тариф"});
    form.rows->addRow("Штраф", policy);
    auto due = form.line("Вернуть до", "");
    auto total = form.line("Стоимость проката", "");
    auto priceFont = total->font();
    priceFont.setBold(true);
    total->setFont(priceFont);
    auto plan = [&] { return policy->currentIndex() == 0 ? Plan::Hourly : Plan::Daily; };
    auto update = [&] {
        try {
            auto c = d.quote(people->currentData().toInt(), gear->currentData().toInt(), days->value(),
                             plan(), now());
            due->setText(text(date(c.due())));
            total->setText(rub(c.rent()));
        } catch (const std::exception& e) {
            due->setText("—");
            total->setText(QString::fromUtf8(e.what()));
        }
    };
    for (auto box : {people, gear, policy})
        QObject::connect(box, qOverload<int>(&QComboBox::currentIndexChanged), &form, update);
    QObject::connect(days, qOverload<int>(&QSpinBox::valueChanged), &form, update);
    update();
    int result = 0;
    bool ok = form.save("Выдать", [&] {
        app.change([&](RentalDesk& next) {
            result = next.issue(people->currentData().toInt(), gear->currentData().toInt(),
                                days->value(), plan(), now());
        });
    });
    return ok ? result : 0;
}

bool extend(QWidget* owner, Controller& app, int id) {
    const auto c = app.desk().contracts().get(id);
    Form form(owner, "Продление договора № " + QString::number(id));
    form.line("Инвентарь", text(c.terms().title));
    form.line("Вернуть до", text(date(c.due())));
    auto days = form.number("Добавить суток", Contract::maxDays - c.days());
    auto amount = form.line("Доплата", rub(c.terms().rate));
    QObject::connect(days, qOverload<int>(&QSpinBox::valueChanged), &form,
                     [&](int n) { amount->setText(rub(Money(n) * c.terms().rate)); });
    return form.save("Продлить",
                     [&] { app.change([&](RentalDesk& d) { d.extend(id, days->value(), now()); }); });
}

bool receive(QWidget* owner, Controller& app, int id) {
    const auto c = app.desk().contracts().get(id);
    Form form(owner, "Возврат по договору № " + QString::number(id));
    form.line("Клиент", text(c.terms().name));
    form.line("Инвентарь", text(c.terms().title) + " · " + text(c.terms().code));
    form.line("Срок возврата", text(date(c.due())));
    auto amount = c.fine(now());
    auto value = form.line("Штраф", rub(amount));
    auto damaged = new QCheckBox("Отправить на обслуживание", &form);
    form.rows->addRow(damaged);
    return form.save("Принять возврат", [&] {
        auto time = now();
        if (amount != c.fine(time)) {
            amount = c.fine(time);
            value->setText(rub(amount));
            throw Conflict("Штраф изменился. Проверьте сумму и подтвердите возврат ещё раз.");
        }
        app.change([&](RentalDesk& d) { d.receive(id, time, damaged->isChecked()); });
    });
}
void details(QWidget* owner, const RentalDesk& desk, int id) {
    const auto& c = desk.contracts().get(id);
    const auto& t = c.terms();
    auto at = now();
    Form form(owner, "Договор № " + QString::number(id));
    form.line("Состояние", text(label(c.status(at))));
    form.line("Клиент", text(t.name));
    form.line("Телефон", text(t.phone));
    form.line("Инвентарь", text(t.title) + " · " + text(t.code));
    form.line("Выдан", text(date(c.start())));
    form.line("Вернуть до", text(date(c.due())));
    if (c.returned())
        form.line("Возвращён", text(date(*c.returned())));
    form.line("Прокат", QString::number(c.days()) + " × " + rub(t.rate) + " = " + rub(c.rent()));
    form.line("Опоздание", QString::number(c.late(at)) + " мин");
    form.line("Начисление", text(c.ruleName()));
    form.line(c.returned() ? "Штраф" : "Штраф сейчас", rub(c.fine(at)));
    if (c.paid())
        form.line("Оплачен", text(date(*c.paid())));
    form.closeButton("Закрыть");
    form.action("Сохранить договор", [&] { exportFile(&form, desk, false, id); }, false);
    form.exec();
}
bool exportFile(QWidget* owner, const RentalDesk& desk, bool csv, int id) {
    QFileDialog chooser(owner, "Сохранить отчёт");
    chooser.setAcceptMode(QFileDialog::AcceptSave);
    chooser.setDefaultSuffix(csv ? "csv" : "html");
    chooser.setNameFilter(csv ? "Таблица (*.csv)" : "Документ (*.html)");
    chooser.selectFile(id    ? "contract-" + QString::number(id) + ".html"
                       : csv ? "rentals.csv"
                             : "rentals.html");
    if (!chooser.exec())
        return false;
    auto path = chooser.selectedFiles().first();
    if (!path.endsWith(csv ? ".csv" : ".html", Qt::CaseInsensitive))
        throw Invalid("Сохраните отчёт с предложенным расширением.");
    auto body = csv ? CsvReport().build(desk, now())
                    : HtmlReport().build(desk, now(), id ? std::optional<int>(id) : std::nullopt);
    QSaveFile file(path);
    auto size = static_cast<qint64>(body.size());
    if (!file.open(QIODevice::WriteOnly) || file.write(body.data(), size) != size || !file.commit())
        throw Error("Не удалось записать файл. Проверьте путь и права доступа.");
    return true;
}
} // namespace rental
