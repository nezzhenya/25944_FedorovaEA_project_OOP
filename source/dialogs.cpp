#include "dialogs.h"
#include "rental_pricing.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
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
    QPushButton* yes = box.addButton(action, QMessageBox::AcceptRole);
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
        QVBoxLayout* layout = new QVBoxLayout(this);
        rows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        layout->addLayout(rows);
        layout->addWidget(buttons);
    }
    QLineEdit* field(const QString& caption, const QString& name, const std::string& initial) {
        QLineEdit* edit = new QLineEdit(text(initial), this);
        edit->setObjectName(name);
        edit->setMaxLength(90);
        rows->addRow(caption, edit);
        return edit;
    }
    QSpinBox* number(const QString& caption, const QString& name, int max, int value = 1) {
        QSpinBox* spin = new QSpinBox(this);
        spin->setObjectName(name);
        spin->setRange(1, max);
        spin->setValue(value);
        rows->addRow(caption, spin);
        return spin;
    }
    QLabel* line(const QString& label, const QString& value) {
        QLabel* info = new QLabel(this);
        info->setTextFormat(Qt::PlainText);
        info->setWordWrap(true);
        info->setText(value);
        rows->addRow(label, info);
        return info;
    }
    void closeButton(const QString& caption) {
        connect(buttons->addButton(caption, QDialogButtonBox::RejectRole), &QPushButton::clicked, this,
                &QDialog::reject);
    }
    QPushButton* saveButton(const QString& caption, Controller& app,
                            std::function<void(RentalDesk&)> change) {
        closeButton("Отмена");
        QPushButton* button = buttons->addButton(caption, QDialogButtonBox::AcceptRole);
        button->setObjectName("submit");
        button->setDefault(true);
        connect(button, &QPushButton::clicked, this, [this, &app, change] {
            try {
                app.change(change);
                accept();
            } catch (const std::exception& e) {
                reportError(this, e);
            }
        });
        return button;
    }
    bool save(const QString& caption, Controller& app, std::function<void(RentalDesk&)> change) {
        saveButton(caption, app, change);
        return exec() == Accepted;
    }
};
} // namespace

int editClient(QWidget* owner, Controller& app, int id) {
    int result = 0;
    Form form(owner, id ? "Карточка клиента" : "Новый клиент");
    Client client = id ? app.desk().clients().get(id) : Client{};
    QLineEdit* name = form.field("Имя и фамилия", "name", client.name);
    QLineEdit* phone = form.field("Телефон", "phone", client.phone);
    phone->setPlaceholderText("+7 913 123-45-67");
    bool saved = form.save("Сохранить", app, [&](RentalDesk& desk) {
        result = desk.client(name->text().toStdString(), phone->text().toStdString(), id);
    });
    return saved ? result : 0;
}

int editItem(QWidget* owner, Controller& app, int id) {
    int result = 0;
    Form form(owner, id ? "Карточка инвентаря" : "Новый инвентарь");
    Item item = id ? app.desk().items().get(id) : Item{};
    QLineEdit* code = form.field("Инвентарный номер", "code", item.code);
    code->setMaxLength(24);
    code->setPlaceholderText("001");
    QLineEdit* name = form.field("Название", "name", item.name);
    QLineEdit* category = form.field("Категория", "category", item.category);
    QSpinBox* hourlyRate = form.number("За час, ₽", "hourlyRate", 100000, id ? item.hourlyRate : 150);
    QSpinBox* closingRate = form.number("До закрытия, ₽", "closingRate", 100000, id ? item.closingRate : 600);
    bool saved = form.save("Сохранить", app, [&](RentalDesk& desk) {
        result = desk.item(code->text().toStdString(), name->text().toStdString(),
                           category->text().toStdString(), hourlyRate->value(), closingRate->value(), id);
    });
    return saved ? result : 0;
}

int issue(QWidget* owner, Controller& app, int client, int item) {
    const RentalDesk& desk = app.desk();
    Form form(owner, "Новая выдача");
    QComboBox* people = new QComboBox(&form);
    QComboBox* gear = new QComboBox(&form);
    for (const std::pair<const int, Client>& entry : desk.clients().rows())
        people->addItem(text(entry.second.name + "   " + entry.second.phone), entry.first);
    for (const std::pair<const int, Item>& entry : desk.items().rows()) {
        const Item& equipment = entry.second;
        const int id = entry.first;
        if (!desk.busy(id))
            gear->addItem(text(equipment.code + "   " + equipment.name), id);
    }
    if (!gear->count())
        throw Invalid("Нет свободного инвентаря. Добавьте вещь или оформите возврат.");
    for (QComboBox* box : {people, gear}) {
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
    QComboBox* tariff = new QComboBox(&form);
    tariff->setObjectName("tariff");
    tariff->addItems({text(label(Tariff::Hourly)),
                      QString("До закрытия (%1:00)").arg(closingHour)});
    form.rows->addRow("Тариф", tariff);
    QSpinBox* hours = form.number("Часов проката", "hours", Contract::maxHours);
    QLabel* due = form.line("Вернуть до", "");
    QLabel* total = form.line("Стоимость", "");
    std::function<Tariff()> selectedTariff = [&] {
        return tariff->currentIndex() == 0 ? Tariff::Hourly : Tariff::UntilClosing;
    };

    int result = 0;
    QPushButton* submit = form.saveButton("Выдать", app, [&](RentalDesk& next) {
        result = next.issue(people->currentData().toInt(), gear->currentData().toInt(),
                            hours->value(), selectedTariff(), now());
    });
    std::function<void()> update = [&] {
        const bool hourly = selectedTariff() == Tariff::Hourly;
        hours->setVisible(hourly);
        form.rows->labelForField(hours)->setVisible(hourly);
        try {
            const Contract quote = desk.quote(people->currentData().toInt(), gear->currentData().toInt(),
                                              hours->value(), selectedTariff(), now());
            due->setText(text(date(quote.due())));
            total->setText(rub(quote.rent()));
            submit->setEnabled(true);
        } catch (const Error& e) {
            due->setText("—");
            total->setText(QString::fromUtf8(e.what()));
            submit->setEnabled(false);
        }
    };
    for (QComboBox* box : {people, gear, tariff})
        QObject::connect(box, qOverload<int>(&QComboBox::currentIndexChanged), &form, update);
    QObject::connect(hours, qOverload<int>(&QSpinBox::valueChanged), &form, update);
    update();
    return form.exec() == QDialog::Accepted ? result : 0;
}

bool receive(QWidget* owner, Controller& app, int id) {
    const Contract contract = app.desk().contracts().get(id);
    Form form(owner, "Возврат по договору № " + QString::number(id));
    form.line("Клиент", text(contract.terms().name));
    form.line("Инвентарь", text(contract.terms().title) + " · " + text(contract.terms().code));
    form.line("Срок возврата", text(date(contract.due())));
    Money amount = contract.fine(now());
    QLabel* value = form.line("Штраф", rub(amount));
    return form.save("Принять возврат", app, [&](RentalDesk& desk) {
        Minute time = now();
        const Money currentFine = contract.fine(time);
        if (amount != currentFine) {
            amount = currentFine;
            value->setText(rub(amount));
            throw Conflict("Штраф изменился. Проверьте сумму и подтвердите возврат ещё раз.");
        }
        desk.receive(id, time);
    });
}
void details(QWidget* owner, const RentalDesk& desk, int id) {
    const Contract& contract = desk.contracts().get(id);
    const Terms& terms = contract.terms();
    Minute at = now();
    Form form(owner, "Договор № " + QString::number(id));
    form.line("Состояние", text(label(contract.status(at))));
    form.line("Клиент", text(terms.name));
    form.line("Телефон", text(terms.phone));
    form.line("Инвентарь", text(terms.title) + " · " + text(terms.code));
    form.line("Выдан", text(date(contract.start())));
    form.line("Вернуть до", text(date(contract.due())));
    if (contract.returned())
        form.line("Возвращён", text(date(*contract.returned())));
    form.line("Тариф", text(label(terms.tariff)));
    form.line("Стоимость проката", rub(contract.rent()));
    form.line("Опоздание", QString::number(contract.late(at)) + " мин");
    form.line("Штраф за час", rub(terms.fineRate));
    form.line(contract.returned() ? "Штраф" : "Штраф сейчас", rub(contract.fine(at)));
    if (contract.paid())
        form.line("Оплачен", text(date(*contract.paid())));
    form.closeButton("Закрыть");
    form.exec();
}
} // namespace rental
