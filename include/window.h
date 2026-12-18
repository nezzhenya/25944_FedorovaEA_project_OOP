#pragma once
#include "storage.h"
#include <QMainWindow>
#include <array>

class QTabWidget;
class QLineEdit;
class QComboBox;
class QTableWidget;
class QPushButton;
class QHBoxLayout;
class QLabel;

namespace rental {
class Window final : public QMainWindow {
    enum Page { Contracts, Equipment, People };
    struct View {
        QLineEdit* search = nullptr;
        QComboBox* filter = nullptr;
        QTableWidget* grid = nullptr;
        QHBoxLayout* actions = nullptr;
        QLabel* note = nullptr;
        int selected() const;
    };
    Controller app;
    std::array<View, 3> views{};
    QTabWidget* tabs = nullptr;
    QLabel *summary = nullptr, *message = nullptr, *clock = nullptr;
    QPushButton *mode = nullptr, *reset = nullptr, *historyReset = nullptr;
    QPushButton *card = nullptr, *take = nullptr, *pay = nullptr;
    QPushButton *issueItem = nullptr, *history = nullptr, *issuePerson = nullptr;
    std::array<QPushButton*, 2> edit{}, remove{};
    int clientFilter = 0;
    Minute lastUpdate = 0;

    QPushButton* button(QHBoxLayout* row, const QString& title, const QString& name,
                        std::function<void()> fn);
    void setupPage(Page page, const QString& title, const QStringList& columns,
                   const QStringList& filters);
    void setupActions();
    void refresh();
    void fill(Page page, Minute at);
    void updateActions();
    void showContract(int id);
    void changeBase(bool demo, bool restore);
    void modify(bool person, int id);
    void issueNew(int client = 0, int item = 0);
    void select(Page page, int id);

public:
    explicit Window(const std::filesystem::path& dir);
};
} // namespace rental
