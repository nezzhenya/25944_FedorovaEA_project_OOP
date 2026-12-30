#include "window.h"
#include "rental_pricing.h"
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <iostream>

namespace {
void require(bool ok, const char* condition) {
    if (!ok) {
        std::cerr << "FAIL " << condition << std::endl;
        std::exit(1);
    }
}
template <class T> T* widget(QWidget* owner, const char* name) {
    T* item = owner->findChild<T*>(name);
    require(item != nullptr, name);
    return item;
}
void click(QWidget* owner, const char* name) {
    QPushButton* b = widget<QPushButton>(owner, name);
    require(b->isEnabled() && b->isVisible(), name);
    b->click();
}
void capture(QWidget* w, const QString& name) {
    QString dir = qEnvironmentVariable("RENTAL_CAPTURE");
    if (!dir.isEmpty())
        require(w->grab().save(dir + "/" + name + ".png"), "capture");
}
void submit(std::function<void(QWidget*)> edit = {}) {
    QTimer::singleShot(0, [edit] {
        QWidget* dialog = QApplication::activeModalWidget();
        require(dialog != nullptr, "open form");
        if (edit)
            edit(dialog);
        click(dialog, "submit");
    });
}
void confirm() {
    QTimer::singleShot(0, [] {
        QMessageBox* question = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        require(question != nullptr, "confirmation");
        for (QAbstractButton* b : question->buttons())
            if (question->buttonRole(b) == QMessageBox::AcceptRole) {
                b->click();
                return;
            }
        require(false, "accept button");
    });
}
} // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QTemporaryDir temp;
    require(temp.isValid(), "temporary directory");
    const std::filesystem::path path = std::filesystem::u8path(temp.path().toStdString());
    rental::Window w(path);
    w.show();
    app.processEvents();
    QTabWidget* tabs = widget<QTabWidget>(&w, "tabs");
    require(tabs->count() == 3, "main tabs");
    QTableWidget* contracts = widget<QTableWidget>(&w, "table0");
    QTableWidget* gear = widget<QTableWidget>(&w, "table1");
    QTableWidget* people = widget<QTableWidget>(&w, "table2");
    QComboBox* filter = widget<QComboBox>(&w, "filter0");
    require(contracts->rowCount() == 0, "empty desk");
    QTimer::singleShot(0, [] {
        QWidget* dlg = QApplication::activeModalWidget();
        require(dlg != nullptr, "first client");
        dlg->close();
    });
    click(&w, "issue");
    require(tabs->currentIndex() == 2 && people->rowCount() == 0, "first issue cancellation");
    click(&w, "mode");
    app.processEvents();
    require(contracts->rowCount() == 6 && gear->rowCount() == 9 && people->rowCount() == 5, "demo");
    contracts->selectRow(3);
    capture(&w, "contracts");
    w.resize(900, 535);
    app.processEvents();
    capture(&w, "compact");
    w.resize(1110, 680);
    app.processEvents();
    QTimer::singleShot(0, [] {
        QWidget* dlg = QApplication::activeModalWidget();
        require(dlg != nullptr, "details");
        capture(dlg, "details");
        dlg->close();
    });
    click(&w, "details");
    filter->setCurrentIndex(3);
    require(contracts->rowCount() == 1 && contracts->item(0, 0)->text() == "17", "overdue");
    contracts->selectRow(0);
    submit();
    click(&w, "receive");
    require(widget<QPushButton>(&w, "pay")->isEnabled(), "unpaid fine");
    confirm();
    click(&w, "pay");
    require(!widget<QPushButton>(&w, "pay")->isEnabled(), "paid");
    tabs->setCurrentIndex(1);
    widget<QLineEdit>(&w, "search1")->setText("002");
    require(gear->rowCount() == 1 && gear->item(0, 5)->text() == "Свободен", "available by code");
    gear->selectRow(0);
    require(widget<QPushButton>(&w, "issueItem")->isEnabled(), "returned item can be issued");
    widget<QLineEdit>(&w, "search1")->clear();
    app.processEvents();
    capture(&w, "inventory");
    tabs->setCurrentIndex(2);
    app.processEvents();
    capture(&w, "people");
    widget<QLineEdit>(&w, "search2")->setText("чеботников");
    require(people->rowCount() == 1, "client filter");
    people->selectRow(0);
    click(&w, "history");
    require(contracts->rowCount() == 1 && contracts->item(0, 0)->text() == "17", "client history");
    click(&w, "clearHistory");
    require(contracts->rowCount() == 6, "clear history");
    confirm();
    click(&w, "reset");
    click(&w, "mode");
    app.processEvents();
    capture(&w, "empty");
    require(contracts->rowCount() == 0, "work isolation");
    tabs->setCurrentIndex(2);
    submit([](QWidget* f) {
        widget<QLineEdit>(f, "name")->setText("Анна Соколова");
        widget<QLineEdit>(f, "phone")->setText("9131234567");
    });
    click(&w, "new2");
    tabs->setCurrentIndex(1);
    submit([](QWidget* f) {
        widget<QLineEdit>(f, "name")->setText("Беговые лыжи");
        widget<QLineEdit>(f, "category")->setText("Лыжи");
        widget<QLineEdit>(f, "code")->setText("L001");
        widget<QSpinBox>(f, "hourlyRate")->setValue(800);
    });
    click(&w, "new1");
    bool issued = false;
    QTimer::singleShot(0, [&] {
        QWidget* f = QApplication::activeModalWidget();
        require(f != nullptr, "issue form");
        QComboBox* tariff = widget<QComboBox>(f, "tariff");
        QSpinBox* hours = widget<QSpinBox>(f, "hours");
        tariff->setCurrentIndex(1);
        require(hours->isHidden(), "fixed tariff hides hours");
        tariff->setCurrentIndex(0);
        require(!hours->isHidden(), "hourly tariff shows hours");
        hours->setValue(2);
        capture(f, "issue");
        const rental::Minute time = rental::now();
        const bool open = time < rental::closingTime(time);
        require(widget<QPushButton>(f, "submit")->isEnabled() == open, "hourly opening hours");
        if (open) {
            click(f, "submit");
            issued = true;
        } else {
            tariff->setCurrentIndex(1);
            require(!widget<QPushButton>(f, "submit")->isEnabled(), "fixed tariff after closing");
            f->close();
        }
    });
    click(&w, "issueItem");
    if (!issued) {
        require(contracts->rowCount() == 0, "no issue after closing");
        return 0;
    }
    require(contracts->rowCount() == 1 && contracts->item(0, 4)->data(Qt::UserRole + 1).toInt() == 1600,
            "issued");
    submit();
    click(&w, "receive");
    click(&w, "reload");
    rental::Controller reopened(path);
    require(reopened.desk().summary(rental::now()).available == 1, "reopened");
    require(reopened.desk().contracts().get(3).rent() == 1600, "rent persisted");
    std::cout << "Qt Widgets scenario passed\n";
}
