#pragma once
#include "controller.h"
#include <QString>
class QWidget;

namespace rental {
inline QString text(const std::string& value) {
    return QString::fromStdString(value);
}
QString rub(Money amount);
bool confirm(QWidget* owner, const QString& title, const QString& question, const QString& action);
void reportError(QWidget* owner, const std::exception& error);
/// return the saved id, or 0 on cancel
int editRecord(QWidget* owner, Controller& app, bool person, int id);
int issue(QWidget* owner, Controller& app, int client = 0, int item = 0);
bool extend(QWidget* owner, Controller& app, int id);
bool receive(QWidget* owner, Controller& app, int id);
void details(QWidget* owner, const RentalDesk& desk, int id);
bool exportFile(QWidget* owner, const RentalDesk& desk, bool csv, int id = 0);
} // namespace rental
