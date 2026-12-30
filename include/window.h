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
// наследуем готовое гл. окно
class Window final : public QMainWindow {
    enum Page { Contracts, Equipment, People }; // вкладки, ниже элементы 1ой
    struct View {
        QLineEdit* search = nullptr;
        QComboBox* filter = nullptr;
        QTableWidget* grid = nullptr;
        QHBoxLayout* actions = nullptr;
        QLabel* note = nullptr;
        QPushButton *edit = nullptr, *remove = nullptr;
        int selected() const; //возвращает ID записи
        bool matches(const QString& value) const; //есть ли текст в поле поиска value
    };
    Controller app; // получение данных
    std::array<View, 3> views{};
    QTabWidget* tabs = nullptr;
    QLabel *summary = nullptr, *message = nullptr, *databaseLabel = nullptr;
    QPushButton *mode = nullptr, *reset = nullptr, *historyReset = nullptr;
    QPushButton *take = nullptr, *pay = nullptr;
    QPushButton *issueItem = nullptr, *history = nullptr, *issuePerson = nullptr;
    int clientFilter = 0;
    Minute lastUpdate = 0;

    // создание интерфейса
    QPushButton* button(QHBoxLayout* row, const QString& title, const QString& name,
                        std::function<void()> fn); // указатель на кнопку
    void setupPage(Page page, const QString& title, const QStringList& columns,
                   const QStringList& filters); // вкладка
    void setupActions(); //кнопки
    void refresh(); // обновление окна
    void fill(Page page, Minute at); //выбор стр заполнения и вызов филлконтр/эквип/пипл
    void fillContracts(Minute at);
    void fillEquipment();
    void fillPeople(Minute at);
    void updateActions(); // какие можно нажать кнопки
    void showContract(int id, int client = 0); // вкладка конкретного клиента
    void changeBase(bool demo, bool restore); // переключение бд/ демо
    void modify(Page page, int id); // форма редактир
    void issueNew(int client = 0, int item = 0); // форма выдачи
    void select(Page page, int id); // выделение строки

public:
    Window(const std::filesystem::path& dir); //конструктор 
};
} // namespace rental
