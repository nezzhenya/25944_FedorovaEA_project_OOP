#include "dialogs.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QRect>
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
        layout->setContentsMargins(20, 18, 20, 18);
        layout->setSpacing(20);
        rows->setVerticalSpacing(12);
        rows->setHorizontalSpacing(18);
        rows->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        layout->addLayout(rows);
        layout->addWidget(buttons);
    }
    QLineEdit* field(const QString& caption, const std::string& initial = {}) {
        QLineEdit* edit = new QLineEdit(text(initial), this);
        edit->setMaxLength(90);
        rows->addRow(caption, edit);
        return edit;
    }
    QSpinBox* number(const QString& caption, int max, int value = 1) {
        QSpinBox* spin = new QSpinBox(this);
        spin->setRange(1, max);
        spin->setValue(value);
        rows->addRow(caption, spin);
        return spin;
    }
    QLabel* line(const QString& label, const QString& value) {
        QLabel* info = new QLabel(this);
        info->setTextFormat(Qt::PlainText);
        info->setWordWrap(true);
        info->setMinimumWidth(335);
        const QRect bounds = info->fontMetrics().boundingRect(
            QRect(0, 0, 320, 2000), Qt::TextWrapAnywhere | Qt::TextWordWrap, value);
        info->setMinimumHeight(qMax(bounds.height() + 4, info->fontMetrics().height() + 4));
        info->setTextInteractionFlags(Qt::TextSelectableByMouse);
        info->setText(value);
        QLabel* caption = new QLabel(label, this);
        caption->setMinimumWidth(caption->sizeHint().width());
        rows->addRow(caption, info);
        return info;
    }
    void closeButton(const QString& caption) {
        connect(buttons->addButton(caption, QDialogButtonBox::RejectRole), &QPushButton::clicked, this,
                &QDialog::reject);
    }
    void action(const QString& caption, std::function<void()> callback, bool finish = true) {
        QPushButton* button = buttons->addButton(caption, QDialogButtonBox::AcceptRole);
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
        QLineEdit* name = form.field("Имя и фамилия", c.name);
        name->setObjectName("name");
        QLineEdit* phone = form.field("Телефон", c.phone);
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
        QLineEdit* code = form.field("Инвентарный номер", i.code);
        code->setObjectName("code");
        code->setMaxLength(24);
        code->setPlaceholderText("L001");
        QLineEdit* name = form.field("Название", i.name);
        name->setObjectName("name");
        QLineEdit* category = form.field("Категория", i.category);
        category->setObjectName("category");
        QSpinBox* rate = form.number("Тариф за сутки, ₽", 100000, id ? i.rate : 500);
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
    const RentalDesk& d = app.desk();
    if (d.clients().rows().empty())
        throw Invalid("Сначала добавьте клиента на вкладке «Клиенты».");
    Form form(owner, "Новая выдача");
    QComboBox* people = new QComboBox(&form);
    QComboBox* gear = new QComboBox(&form);
    for (const std::pair<const int, Client>& entry : d.clients().rows()) {
        const Client& c = entry.second;
        people->addItem(text(c.name) + "   " + text(c.phone), entry.first);
    }
    for (const std::pair<const int, Item>& entry : d.items().rows()) {
        const int id = entry.first;
        const Item& i = entry.second;
        if (!d.busy(id))
            gear->addItem(text(i.code) + "   " + text(i.name) + "   " + rub(i.rate) + "/сут.", id);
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
    QSpinBox* days = form.number("Срок в сутках", Contract::maxDays);
    QComboBox* policy = new QComboBox(&form);
    policy->addItems({"За начатый час · 1/24 тарифа", "За начатые сутки · полный тариф"});
    form.rows->addRow("Штраф", policy);
    QLabel* due = form.line("Вернуть до", "");
    QLabel* total = form.line("Стоимость проката", "");
    QFont priceFont = total->font();
    priceFont.setBold(true);
    total->setFont(priceFont);
    std::function<Plan()> plan = [&] { return policy->currentIndex() == 0 ? Plan::Hourly : Plan::Daily; };
    std::function<void()> update = [&] {
        try {
            Contract c = d.quote(people->currentData().toInt(), gear->currentData().toInt(), days->value(),
                             plan(), now());
            due->setText(text(date(c.due())));
            total->setText(rub(c.rent()));
        } catch (const std::exception& e) {
            due->setText("—");
            total->setText(QString::fromUtf8(e.what()));
        }
    };
    for (QComboBox* box : {people, gear, policy})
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

bool receive(QWidget* owner, Controller& app, int id) {
    const Contract c = app.desk().contracts().get(id);
    Form form(owner, "Возврат по договору № " + QString::number(id));
    form.line("Клиент", text(c.terms().name));
    form.line("Инвентарь", text(c.terms().title) + " · " + text(c.terms().code));
    form.line("Срок возврата", text(date(c.due())));
    Money amount = c.fine(now());
    QLabel* value = form.line("Штраф", rub(amount));
    return form.save("Принять возврат", [&] {
        Minute time = now();
        if (amount != c.fine(time)) {
            amount = c.fine(time);
            value->setText(rub(amount));
            throw Conflict("Штраф изменился. Проверьте сумму и подтвердите возврат ещё раз.");
        }
        app.change([&](RentalDesk& d) { d.receive(id, time); });
    });
}
namespace {
void saveContract(QWidget* owner, const Contract& contract) {
    QFileDialog chooser(owner, "Сохранить договор");
    chooser.setAcceptMode(QFileDialog::AcceptSave);
    chooser.setDefaultSuffix("html");
    chooser.setNameFilter("Документ (*.html)");
    chooser.selectFile("contract-" + QString::number(contract.id()) + ".html");
    if (!chooser.exec())
        return;
    QString path = chooser.selectedFiles().first();
    if (!path.endsWith(".html", Qt::CaseInsensitive))
        throw Invalid("Сохраните договор с расширением .html.");
    const std::string body = contractHtml(contract, now());
    QSaveFile file(path);
    qint64 size = static_cast<qint64>(body.size());
    if (!file.open(QIODevice::WriteOnly) || file.write(body.data(), size) != size || !file.commit())
        throw Error("Не удалось записать файл. Проверьте путь и права доступа.");
}
} // namespace

void details(QWidget* owner, const RentalDesk& desk, int id) {
    const Contract& c = desk.contracts().get(id);
    const Terms& t = c.terms();
    Minute at = now();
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
    form.action("Сохранить HTML", [&] { saveContract(&form, c); }, false);
    form.exec();
}
} // namespace rental
