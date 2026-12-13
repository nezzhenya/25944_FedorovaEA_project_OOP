#include "window.h"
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
    auto item = owner->findChild<T*>(name);
    require(item != nullptr, name);
    return item;
}
void click(QWidget* owner, const char* name) {
    auto b = widget<QPushButton>(owner, name);
    require(b->isEnabled() && b->isVisible(), name);
    b->click();
}
void capture(QWidget* w, const QString& name) {
    auto dir = qEnvironmentVariable("RENTAL_CAPTURE");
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
        auto question = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        require(question != nullptr, "confirmation");
        for (auto b : question->buttons())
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
    const auto path = std::filesystem::u8path(temp.path().toStdString());
    rental::Window w(path);
    w.show();
    app.processEvents();
    auto tabs = widget<QTabWidget>(&w, "tabs");
    auto contracts = widget<QTableWidget>(&w, "table0");
    auto gear = widget<QTableWidget>(&w, "table1");
    auto people = widget<QTableWidget>(&w, "table2");
    auto filter = widget<QComboBox>(&w, "filter0");
    require(contracts->rowCount() == 0, "empty desk");
    QTimer::singleShot(0, [] {
        auto dlg = QApplication::activeModalWidget();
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
        auto dlg = QApplication::activeModalWidget();
        require(dlg != nullptr, "details");
        capture(dlg, "details");
        dlg->close();
    });
    click(&w, "details");
    filter->setCurrentIndex(3);
    require(contracts->rowCount() == 1 && contracts->item(0, 0)->text() == "17", "overdue");
    contracts->selectRow(0);
    require(!widget<QPushButton>(&w, "extend")->isEnabled(), "cannot extend overdue");
    submit();
    click(&w, "receive");
    require(widget<QPushButton>(&w, "pay")->isEnabled(), "unpaid fine");
    confirm();
    click(&w, "pay");
    require(!widget<QPushButton>(&w, "pay")->isEnabled(), "paid");
    tabs->setCurrentIndex(1);
    widget<QLineEdit>(&w, "search1")->setText("sb-002");
    require(gear->rowCount() == 1 && gear->item(0, 4)->text() == "Свободен", "available by code");
    gear->selectRow(0);
    confirm();
    click(&w, "repair");
    require(!widget<QPushButton>(&w, "issueItem")->isEnabled(), "service blocks issue");
    confirm();
    click(&w, "repair");
    widget<QLineEdit>(&w, "search1")->clear();
    app.processEvents();
    capture(&w, "inventory");
    tabs->setCurrentIndex(2);
    app.processEvents();
    capture(&w, "people");
    widget<QLineEdit>(&w, "search2")->setText("соколова");
    require(people->rowCount() == 1, "client filter");
    people->selectRow(0);
    click(&w, "history");
    require(contracts->rowCount() == 1 && contracts->item(0, 0)->text() == "17", "client history");
    click(&w, "clearHistory");
    require(contracts->rowCount() == 6, "clear history");
    tabs->setCurrentIndex(3);
    app.processEvents();
    capture(&w, "reports");
    require(widget<QTableWidget>(&w, "table3")->rowCount() == 8, "summary");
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
        widget<QLineEdit>(f, "code")->setText("SK-001");
        f->findChild<QSpinBox*>()->setValue(720);
    });
    click(&w, "new1");
    submit([](QWidget* f) {
        f->findChild<QSpinBox*>()->setValue(2);
        capture(f, "issue");
    });
    click(&w, "issueItem");
    require(contracts->rowCount() == 1 && contracts->item(0, 4)->data(Qt::UserRole + 1).toInt() == 1440,
            "issued");
    submit();
    click(&w, "extend");
    require(contracts->item(0, 4)->data(Qt::UserRole + 1).toInt() == 2160, "extension");
    submit();
    click(&w, "receive");
    click(&w, "reload");
    rental::Controller reopened(path);
    require(reopened.desk().summary(rental::now()).available == 1, "reopened");
    require(reopened.desk().summary(rental::now()).rent == 2160, "rent persisted");
    std::cout << "Qt Widgets scenario passed\n";
}
