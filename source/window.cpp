#include "window.h"
#include "dialogs.h"
#include <QApplication>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVariant>
#include <QVBoxLayout>
#include <map>

namespace rental {
namespace {
QString num(qint64 n) {
    return QString::number(n);
}
// Даты и суммы показываем как текст, а сортируем по числовому значению.
class Cell : public QTableWidgetItem {
public:
    explicit Cell(QString value) : QTableWidgetItem(value) { setToolTip(value); }
    Cell(QString value, qint64 key) : Cell(value) { setData(Qt::UserRole + 1, key); }
    bool operator<(const QTableWidgetItem& other) const override {
        QVariant key = data(Qt::UserRole + 1);
        if (key.isValid())
            return key.toLongLong() < other.data(Qt::UserRole + 1).toLongLong();
        return QString::localeAwareCompare(text(), other.text()) < 0;
    }
};
void append(QTableWidget* grid, int id, std::initializer_list<Cell> values) {
    int row = grid->rowCount();
    grid->insertRow(row);
    int column = 0;
    for (const Cell& item : values) {
        Cell* copy = new Cell(item);
        copy->setData(Qt::UserRole, id);
        grid->setItem(row, column++, copy);
    }
}
} // namespace
int Window::View::selected() const {
    QModelIndexList selection = grid->selectionModel()->selectedRows();
    return selection.isEmpty() ? 0 : selection.first().data(Qt::UserRole).toInt();
}

bool Window::View::matches(const QString& value) const {
    return value.contains(search->text().trimmed(), Qt::CaseInsensitive);
}

QPushButton* Window::button(QHBoxLayout* row, const QString& title, const QString& name,
                            std::function<void()> action) {
    QPushButton* button = new QPushButton(title);
    button->setObjectName(name);
    row->addWidget(button);
    connect(button, &QPushButton::clicked, this, [this, action] {
        try {
            action();
        } catch (const std::exception& e) {
            reportError(this, e);
        }
    });
    return button;
}

Window::Window(const std::filesystem::path& dir) : app(dir) {
    setWindowTitle("Пункт проката — спортивный инвентарь");
    resize(1110, 680);
    setMinimumSize(900, 535);
    QWidget* main = new QWidget;
    setCentralWidget(main);
    QVBoxLayout* layout = new QVBoxLayout(main);
    QHBoxLayout* top = new QHBoxLayout;
    databaseLabel = new QLabel;
    top->addWidget(databaseLabel);
    top->addStretch();
    button(top, "Обновить", "reload", [this] {
        app.open(app.demo());
        refresh();
        message->setText("Данные обновлены");
    })->setShortcut(QKeySequence::Refresh);
    reset = button(top, "Восстановить демо", "reset", [this] { changeBase(true, true); });
    mode = button(top, "Открыть демо", "mode", [this] { changeBase(!app.demo(), false); });
    layout->addLayout(top);
    summary = new QLabel;
    layout->addWidget(summary);
    tabs = new QTabWidget;
    tabs->setObjectName("tabs");
    layout->addWidget(tabs, 1);
    setupPage(Contracts, "Договоры",
              {"№", "Клиент", "Инвентарь", "Вернуть до", "Прокат", "Штраф", "Состояние"},
              {"Все договоры", "На руках, включая просрочки", "Без просрочки", "Просрочены", "К оплате",
               "Закрыты", "Штраф оплачен"});
    setupPage(Equipment, "Инвентарь",
              {"Код", "Название", "Категория", "За час", "До закрытия", "Состояние"},
              {"Весь инвентарь", "Свободен", "Выдан"});
    setupPage(People, "Клиенты", {"№", "Имя и фамилия", "Телефон", "Договоров", "На руках", "Долг"},
              {});
    setupActions();
    for (View& view : views)
        connect(view.grid, &QTableWidget::cellDoubleClicked, view.edit, &QPushButton::click);
    message = new QLabel;
    layout->addWidget(message);
    QTimer* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (QApplication::activeModalWidget() || lastUpdate == now())
            return;
        try {
            refresh();
        } catch (const std::exception& e) {
            message->setText(QString::fromUtf8(e.what()));
        }
    });
    timer->start(5000);
    refresh();
}
void Window::setupPage(Page page, const QString& title, const QStringList& columns,
                       const QStringList& filters) {
    QWidget* body = new QWidget;
    tabs->addTab(body, title);
    QVBoxLayout* layout = new QVBoxLayout(body);
    View& view = views[page];
    QHBoxLayout* bar = new QHBoxLayout;
    layout->addLayout(bar);
    view.search = new QLineEdit;
    view.search->setObjectName("search" + num(page));
    view.search->setClearButtonEnabled(true);
    view.search->setPlaceholderText(page == Contracts   ? "Поиск по договору, клиенту или вещи"
                                    : page == Equipment ? "Код, название или категория"
                                                        : "Имя или телефон клиента");
    bar->addWidget(view.search, 1);
    view.filter = new QComboBox;
    view.filter->setObjectName("filter" + num(page));
    view.filter->addItems(filters);
    view.filter->setVisible(!filters.isEmpty());
    bar->addWidget(view.filter);
    if (page == Contracts) {
        historyReset = button(bar, "Снять отбор по клиенту", "clearHistory", [this] {
            clientFilter = 0;
            refresh();
        });
        button(bar, "Новая выдача", "issue", [this] { issueNew(clientFilter); });
    } else {
        button(bar, page == People ? "Добавить клиента" : "Добавить инвентарь", "new" + num(page),
               [this, page] { modify(page, 0); });
    }
    std::function<void()> reload = [this, page] {
        fill(page, now());
        updateActions();
    };
    connect(view.search, &QLineEdit::textChanged, this, reload);
    connect(view.filter, qOverload<int>(&QComboBox::currentIndexChanged), this, reload);
    QTableWidget* grid = new QTableWidget(0, columns.size());
    view.grid = grid;
    grid->setObjectName("table" + num(page));
    grid->setHorizontalHeaderLabels(columns);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid->setSelectionBehavior(QAbstractItemView::SelectRows);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setAlternatingRowColors(true);
    grid->setWordWrap(false);
    grid->verticalHeader()->hide();
    QHeaderView* head = grid->horizontalHeader();
    head->setSectionResizeMode(QHeaderView::ResizeToContents);
    head->setSectionResizeMode(1, QHeaderView::Stretch);
    if (page != People)
        head->setSectionResizeMode(2, QHeaderView::Stretch);
    head->setSortIndicator(page == Contracts ? 3 : 1, Qt::AscendingOrder);
    connect(grid, &QTableWidget::itemSelectionChanged, this, &Window::updateActions);
    layout->addWidget(grid, 1);
    view.note = new QLabel;
    view.note->setTextFormat(Qt::PlainText);
    view.note->setWordWrap(true);
    layout->addWidget(view.note);
    view.actions = new QHBoxLayout;
    layout->addLayout(view.actions);
}
void Window::setupActions() {
    QHBoxLayout* row = views[Contracts].actions;
    views[Contracts].edit = button(row, "Открыть договор", "details", [this] {
        details(this, app.desk(), views[Contracts].selected());
    });
    row->addStretch();
    take = button(row, "Принять возврат", "receive", [this] {
        int id = views[Contracts].selected();
        if (receive(this, app, id)) {
            Money fine = app.desk().contracts().get(id).fine(now());
            showContract(id);
            message->setText("Возврат принят. Штраф " + rub(fine));
        }
    });
    pay = button(row, "Отметить оплату", "pay", [this] {
        int id = views[Contracts].selected();
        Money amount = app.desk().contracts().get(id).fine(now());
        if (!confirm(this, "Отметка об оплате",
                     "Подтвердить получение " + rub(amount) + " по договору № " + num(id) + "?",
                     "Подтвердить"))
            return;
        app.change([&](RentalDesk& desk) { desk.settle(id, now()); });
        showContract(id);
        message->setText("Штраф оплачен");
    });
    for (Page page : {Equipment, People}) {
        QHBoxLayout* actions = views[page].actions;
        views[page].edit = button(actions, "Изменить", "edit" + num(page),
                                [this, page] { modify(page, views[page].selected()); });
        views[page].remove = button(actions, "Удалить", "remove" + num(page), [this, page] {
            int id = views[page].selected();
            std::string name =
                page == People ? app.desk().clients().get(id).name : app.desk().items().get(id).name;
            if (!confirm(this, "Удаление записи", "Удалить «" + text(name) + "»?", "Удалить"))
                return;
            app.change([&](RentalDesk& desk) {
                if (page == People)
                    desk.removeClient(id);
                else
                    desk.removeItem(id);
            });
            refresh();
            message->setText("Запись удалена");
        });
        actions->addStretch();
    }
    QHBoxLayout* equipment = views[Equipment].actions;
    issueItem = button(equipment, "Выдать", "issueItem", [this] {
        int id = views[Equipment].selected();
        int contract = app.desk().openContract(id);
        if (contract)
            showContract(contract);
        else
            issueNew(0, id);
    });
    history = button(views[People].actions, "История договоров", "history", [this] {
        showContract(0, views[People].selected());
    });
    issuePerson = button(views[People].actions, "Новая выдача", "issuePerson",
                         [this] { issueNew(views[People].selected()); });
}
void Window::fill(Page page, Minute at) {
    View& view = views[page];
    QTableWidget* grid = view.grid;
    int previous = view.selected();
    int scroll = grid->verticalScrollBar()->value();
    QSignalBlocker block(grid);
    // На время заполнения отключаем сортировку, иначе строка может сдвинуться.
    grid->setSortingEnabled(false);
    grid->setRowCount(0);
    switch (page) {
    case Contracts: fillContracts(at); break;
    case Equipment: fillEquipment(); break;
    case People: fillPeople(at); break;
    }
    QString note;
    if (page == Contracts && clientFilter)
        note = "История клиента — " + text(app.desk().clients().get(clientFilter).name);
    else if (page == Contracts && app.desk().contracts().rows().empty())
        note = "Для первой выдачи добавьте клиента и инвентарь или откройте демо.";
    if (grid->rowCount() == 0 && (!view.search->text().isEmpty() || view.filter->currentIndex() > 0))
        note = "Совпадений нет.";
    view.note->setText(note);
    view.note->setVisible(!note.isEmpty());
    grid->setSortingEnabled(true);
    select(page, previous);
    grid->verticalScrollBar()->setValue(scroll);
}

void Window::fillContracts(Minute at) {
    const View& view = views[Contracts];
    const int filter = view.filter->currentIndex();
    for (const std::pair<const int, Contract>& entry : app.desk().contracts().rows()) {
        const Contract& contract = entry.second;
        const int id = entry.first;
        const Terms& terms = contract.terms();
        if (clientFilter && terms.client != clientFilter)
            continue;
        const Status status = contract.status(at);
        if (filter == 1 && contract.returned())
            continue;
        if (filter == 2 && status != Status::Active)
            continue;
        if (filter == 3 && status != Status::Overdue)
            continue;
        if (filter == 4 && status != Status::Debt)
            continue;
        if (filter == 5 && status != Status::Closed)
            continue;
        if (filter == 6 && !contract.paid())
            continue;

        QString client = text(terms.name + " " + terms.phone);
        QString item = text(terms.code + " " + terms.title);
        if (!view.matches("№" + num(id) + " " + client + " " + item))
            continue;
        Money fine = contract.fine(at);
        append(view.grid, id, {Cell(num(id), id), Cell(text(terms.name)), Cell(text(terms.title)),
                               Cell(text(date(contract.due())), contract.due()),
                               Cell(rub(contract.rent()), contract.rent()),
                               Cell(fine ? rub(fine) : "—", fine), Cell(text(label(status)))});
    }
}

void Window::fillEquipment() {
    const View& view = views[Equipment];
    const int filter = view.filter->currentIndex();
    for (const std::pair<const int, Item>& entry : app.desk().items().rows()) {
        const Item& item = entry.second;
        const int id = entry.first;
        bool busy = app.desk().busy(id);
        if ((filter == 1 && busy) || (filter == 2 && !busy))
            continue;
        if (!view.matches(text(item.name + " " + item.code + " " + item.category)))
            continue;
        append(view.grid, id, {Cell(text(item.code)), Cell(text(item.name)), Cell(text(item.category)),
                               Cell(rub(item.hourlyRate), item.hourlyRate),
                               Cell(rub(item.closingRate), item.closingRate),
                               Cell(busy ? "Выдан" : "Свободен")});
    }
}

void Window::fillPeople(Minute at) {
    const View& view = views[People];
    struct Stats {
        int count = 0, active = 0;
        Money debt = 0;
    };
    std::map<int, Stats> stats;
    for (const std::pair<const int, Contract>& entry : app.desk().contracts().rows()) {
        const Contract& contract = entry.second;
        Stats& totals = stats[contract.terms().client];
        ++totals.count;
        if (!contract.returned())
            ++totals.active;
        if (contract.status(at) == Status::Debt)
            totals.debt += contract.fine(at);
    }
    for (const std::pair<const int, Client>& entry : app.desk().clients().rows()) {
        const Client& client = entry.second;
        const int id = entry.first;
        if (!view.matches(text(client.name + " " + client.phone)))
            continue;
        const Stats& totals = stats[id];
        append(view.grid, id, {Cell(num(id), id), Cell(text(client.name)), Cell(text(client.phone)),
                               Cell(num(totals.count), totals.count), Cell(num(totals.active), totals.active),
                               Cell(rub(totals.debt), totals.debt)});
    }
}
void Window::select(Page page, int id) {
    QTableWidget* grid = views[page].grid;
    for (int i = 0; i < grid->rowCount(); ++i) {
        QTableWidgetItem* first = grid->item(i, 0);
        if (first->data(Qt::UserRole).toInt() == id) {
            grid->setCurrentCell(i, 0);
            grid->selectRow(i);
            grid->scrollToItem(first);
            return;
        }
    }
}
void Window::refresh() {
    const RentalDesk& desk = app.desk();
    Minute at = now();
    Summary totals = desk.summary(at);
    if (clientFilter && !desk.clients().rows().count(clientFilter))
        clientFilter = 0;
    mode->setText(app.demo() ? "К рабочей базе" : "Открыть демо");
    reset->setVisible(app.demo());
    historyReset->setVisible(clientFilter != 0);
    summary->setText("Свободно " + num(totals.available) + " из " + num(desk.items().rows().size()) +
                     "      На руках " + num(totals.active) + "      Просрочено " + num(totals.overdue) +
                     "      К оплате " + rub(totals.debt));
    databaseLabel->setText(app.demo() ? "Демонстрационная база" : "Рабочая база");
    lastUpdate = at;
    for (Page page : {Contracts, Equipment, People})
        fill(page, at);
    updateActions();
}
void Window::updateActions() {
    const RentalDesk& desk = app.desk();
    int id = views[Contracts].selected();
    views[Contracts].edit->setEnabled(id);
    const Contract* contract = id ? &desk.contracts().get(id) : nullptr;
    take->setEnabled(contract && !contract->returned());
    pay->setEnabled(contract && contract->status(now()) == Status::Debt);
    int item = views[Equipment].selected(), client = views[People].selected();
    bool busy = item && desk.busy(item);
    issueItem->setEnabled(item);
    issueItem->setText(busy ? "Открыть договор" : "Выдать");
    issuePerson->setEnabled(client);
    history->setEnabled(client);
    views[Equipment].edit->setEnabled(item);
    views[People].edit->setEnabled(client);
    views[Equipment].remove->setEnabled(item && !desk.hasItemHistory(item));
    views[People].remove->setEnabled(client && !desk.hasClientHistory(client));
}
void Window::showContract(int id, int client) {
    clientFilter = client;
    View& view = views[Contracts];
    QSignalBlocker search(view.search), filter(view.filter);
    view.search->clear();
    view.filter->setCurrentIndex(0);
    refresh();
    tabs->setCurrentIndex(Contracts);
    select(Contracts, id);
}
void Window::changeBase(bool demo, bool restore) {
    if (restore) {
        if (!confirm(this, "Восстановление демо",
                     "Заменить изменения в демонстрационной базе исходными примерами? Рабочие данные "
                     "сохранятся.",
                     "Восстановить"))
            return;
        app.resetDemo();
    } else
        app.open(demo);
    for (View& view : views) {
        QSignalBlocker search(view.search), filter(view.filter), grid(view.grid);
        view.search->clear();
        view.filter->setCurrentIndex(0);
        view.grid->clearSelection();
    }
    showContract(0);
    message->setText(demo ? "Учебные данные. Рабочая база хранится отдельно." : "Открыта рабочая база");
}
void Window::modify(Page page, int id) {
    int saved = page == People ? editClient(this, app, id) : editItem(this, app, id);
    if (!saved)
        return;
    views[page].search->clear();
    views[page].filter->setCurrentIndex(0);
    refresh();
    select(page, saved);
    message->setText("Запись сохранена");
}
void Window::issueNew(int client, int item) {
    if (app.desk().clients().rows().empty()) {
        tabs->setCurrentIndex(People);
        modify(People, 0);
        if (app.desk().clients().rows().empty())
            return;
        client = views[People].selected();
    }
    if (app.desk().items().rows().empty()) {
        tabs->setCurrentIndex(Equipment);
        modify(Equipment, 0);
        if (app.desk().items().rows().empty())
            return;
        item = views[Equipment].selected();
    }
    int id = issue(this, app, client, item);
    if (id) {
        showContract(id);
        message->setText("Оформлен договор № " + num(id));
    }
}
} // namespace rental
