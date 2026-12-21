#pragma once
#include "storage.h"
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
bool receive(QWidget* owner, Controller& app, int id);
void details(QWidget* owner, const RentalDesk& desk, int id);
} // namespace rental
