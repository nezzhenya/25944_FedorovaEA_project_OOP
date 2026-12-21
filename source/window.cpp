#include "window.h"
#include "dialogs.h"
#include <QApplication>
#include <QComboBox>
#include <QFont>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QModelIndex>
#include <QPalette>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVariant>
#include <QVBoxLayout>
#include <map>

namespace rental {
namespace {
// add padding to automatically sized cells
class TableSpacing final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        return QStyledItemDelegate::sizeHint(option, index) + QSize(24, 0);
    }
};
QString num(qint64 n) {
    return QString::number(n);
}
/// sort dates and amounts by raw value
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
QLabel* labelFor(const QString& caption) {
    QLabel* l = new QLabel;
    l->setTextFormat(Qt::PlainText);
    l->setText(caption);
    return l;
}
} // namespace
int Window::View::selected() const {
    QModelIndexList selection = grid->selectionModel()->selectedRows();
    return selection.isEmpty() ? 0 : selection.first().data(Qt::UserRole).toInt();
}

QPushButton* Window::button(QHBoxLayout* row, const QString& title, const QString& name,
                            std::function<void()> fn) {
    QPushButton* b = new QPushButton(title);
    b->setObjectName(name);
    b->setMinimumHeight(31);
    b->setMinimumWidth(b->sizeHint().width() + 14);
    row->addWidget(b);
    connect(b, &QPushButton::clicked, this, [this, fn] {
        try {
            fn();
        } catch (const std::exception& e) {
            reportError(this, e);
        }
    });
    return b;
}

Window::Window(const std::filesystem::path& dir) : app(dir) {
    setWindowTitle("Пункт проката — спортивный инвентарь");
    resize(1110, 680);
    setMinimumSize(900, 535);
    QWidget* main = new QWidget;
    setCentralWidget(main);
    QPalette colors = main->palette();
    if (colors.color(QPalette::Window).lightness() > 145) {
        colors.setColor(QPalette::Window, QColor(235, 239, 247));
        colors.setColor(QPalette::WindowText, QColor(25, 38, 63));
        colors.setColor(QPalette::Text, QColor(25, 38, 63));
        colors.setColor(QPalette::AlternateBase, QColor(245, 248, 252));
        colors.setColor(QPalette::Highlight, QColor(37, 87, 153));
        colors.setColor(QPalette::HighlightedText, Qt::white);
        main->setPalette(colors);
        main->setAutoFillBackground(true);
    }
    QVBoxLayout* layout = new QVBoxLayout(main);
    layout->setContentsMargins(22, 16, 22, 12);
    layout->setSpacing(13);
    QHBoxLayout* top = new QHBoxLayout;
    QLabel* title = labelFor("Прокат спортивного инвентаря");
    QFont font = title->font();
    font.setPointSize(18);
    font.setWeight(QFont::DemiBold);
    title->setFont(font);
    top->addWidget(title);
    top->addStretch();
    button(top, "Обновить", "reload", [this] {
        app.open(app.demo());
        refresh();
        message->setText("Данные обновлены");
    })->setShortcut(QKeySequence::Refresh);
    reset = button(top, "Восстановить демо", "reset", [this] { changeBase(true, true); });
    mode = button(top, "Открыть демо", "mode", [this] { changeBase(!app.demo(), false); });
    layout->addLayout(top);
    summary = labelFor("");
    summary->setObjectName("summary");
    layout->addWidget(summary);
    tabs = new QTabWidget;
    tabs->setObjectName("tabs");
    layout->addWidget(tabs, 1);
    setupPage(Contracts, "Договоры",
              {"№", "Клиент", "Инвентарь", "Вернуть до", "Прокат", "Штраф", "Состояние"},
              {"Все договоры", "На руках, включая просрочки", "Без просрочки", "Просрочены", "К оплате",
               "Закрыты", "Штраф оплачен"});
    setupPage(Equipment, "Инвентарь",
              {"Код", "Название", "Категория", "За сутки", "Состояние", "Договор"},
              {"Весь инвентарь", "Свободен", "Выдан"});
    setupPage(People, "Клиенты", {"№", "Имя и фамилия", "Телефон", "Договоров", "На руках", "Долг"},
              {});
    setupActions();
    QHBoxLayout* bottom = new QHBoxLayout;
    message = labelFor("Изменения сохраняются автоматически");
    message->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    bottom->addWidget(message, 1);
    clock = labelFor("");
    bottom->addWidget(clock);
    message->setFont(views[Contracts].note->font());
    clock->setFont(views[Contracts].note->font());
    layout->addLayout(bottom);
    connect(tabs, &QTabWidget::currentChanged, this, [this] { updateActions(); });
    QTimer* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
        if (!QApplication::activeModalWidget() && lastUpdate != now()) {
            try {
                refresh();
            } catch (const std::exception& e) {
                message->setText(QString::fromUtf8(e.what()));
            }
        }
    });
    timer->start(5000);
    refresh();
}
void Window::setupPage(Page page, const QString& title, const QStringList& columns,
                       const QStringList& filters) {
    QWidget* body = new QWidget;
    tabs->addTab(body, "  " + title + "  ");
    QVBoxLayout* layout = new QVBoxLayout(body);
    layout->setContentsMargins(14, 15, 14, 13);
    layout->setSpacing(12);
    View& view = views[page];
    QHBoxLayout* bar = new QHBoxLayout;
    layout->addLayout(bar);
    view.search = new QLineEdit;
    view.search->setObjectName("search" + num(page));
    view.search->setClearButtonEnabled(true);
    view.search->setPlaceholderText(page == Contracts   ? "Поиск по договору, клиенту или вещи"
                                    : page == Equipment ? "Код, название или категория"
                                                        : "Имя или телефон клиента");
    view.search->setMinimumHeight(29);
    bar->addWidget(view.search, 1);
    view.filter = new QComboBox;
    view.filter->setObjectName("filter" + num(page));
    view.filter->addItems(filters);
    view.filter->setMinimumHeight(29);
    if (filters.isEmpty())
        view.filter->hide();
    bar->addWidget(view.filter);
    if (page == Contracts) {
        historyReset = button(bar, "Снять отбор по клиенту", "clearHistory", [this] {
            clientFilter = 0;
            refresh();
        });
        button(bar, "Новая выдача", "issue", [this] { issueNew(clientFilter); });
    } else {
        button(bar, page == People ? "Добавить клиента" : "Добавить инвентарь", "new" + num(page),
               [this, page] { modify(page == People, 0); });
    }
    std::function<void()> reload = [this, page] {
        fill(page, now());
        updateActions();
    };
    connect(view.search, &QLineEdit::textChanged, this, reload);
    connect(view.filter, qOverload<int>(&QComboBox::currentIndexChanged), this, reload);
    QTableWidget* g = view.grid = new QTableWidget(0, columns.size());
    g->setObjectName("table" + num(page));
    g->setItemDelegate(new TableSpacing(g));
    g->setHorizontalHeaderLabels(columns);
    g->setEditTriggers(QAbstractItemView::NoEditTriggers);
    g->setSelectionBehavior(QAbstractItemView::SelectRows);
    g->setSelectionMode(QAbstractItemView::SingleSelection);
    g->setAlternatingRowColors(true);
    g->setShowGrid(false);
    g->setWordWrap(false);
    g->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    g->verticalHeader()->hide();
    g->verticalHeader()->setDefaultSectionSize(34);
    QHeaderView* head = g->horizontalHeader();
    head->setMinimumHeight(32);
    head->setMinimumSectionSize(53);
    head->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    head->setSectionResizeMode(QHeaderView::ResizeToContents);
    head->setSectionResizeMode(1, QHeaderView::Stretch);
    if (page == Contracts)
        head->setSectionResizeMode(2, QHeaderView::Stretch);
    if (page == Equipment)
        head->setSectionResizeMode(2, QHeaderView::Stretch);
    g->sortItems(page == Contracts ? 3 : 1, Qt::AscendingOrder);
    g->setSortingEnabled(true);
    connect(g, &QTableWidget::itemSelectionChanged, this, [this] { updateActions(); });
    connect(g, &QTableWidget::cellDoubleClicked, this, [this, page] {
        int id = views[page].selected();
        if (!id)
            return;
        if (page == Contracts)
            card->click();
        else
            edit[page - 1]->click();
    });
    layout->addWidget(g, 1);
    view.note = labelFor("");
    view.note->setWordWrap(true);
    QFont noteFont = view.note->font();
    if (noteFont.pointSize() > 9)
        noteFont.setPointSize(noteFont.pointSize() - 1);
    view.note->setFont(noteFont);
    layout->addWidget(view.note);
    view.actions = new QHBoxLayout;
    layout->addLayout(view.actions);
}
void Window::setupActions() {
    QHBoxLayout* row = views[Contracts].actions;
    card = button(row, "Открыть договор", "details",
                  [this] { details(this, app.desk(), views[Contracts].selected()); });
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
        app.change([&](RentalDesk& d) { d.settle(id, now()); });
        showContract(id);
        message->setText("Штраф оплачен");
    });
    for (Page page : {Equipment, People}) {
        QHBoxLayout* actions = views[page].actions;
        edit[page - 1] = button(actions, "Изменить", "edit" + num(page),
                                [this, page] { modify(page == People, views[page].selected()); });
        remove[page - 1] = button(actions, "Удалить", "remove" + num(page), [this, page] {
            int id = views[page].selected();
            std::string name =
                page == People ? app.desk().clients().get(id).name : app.desk().items().get(id).name;
            if (!confirm(this, "Удаление записи", "Удалить «" + text(name) + "»?", "Удалить"))
                return;
            app.change([&](RentalDesk& d) {
                if (page == People)
                    d.removeClient(id);
                else
                    d.removeItem(id);
            });
            refresh();
            message->setText("Запись удалена");
        });
        actions->addStretch();
    }
    QHBoxLayout* equipment = views[Equipment].actions;
    issueItem = button(equipment, "Выдать", "issueItem", [this] {
        int id = views[Equipment].selected();
        for (const std::pair<const int, Contract>& entry : app.desk().contracts().rows())
            if (entry.second.terms().item == id && !entry.second.returned()) {
                showContract(entry.first);
                return;
            }
        issueNew(0, id);
    });
    history = button(views[People].actions, "История договоров", "history", [this] {
        int person = views[People].selected();
        showContract(0);
        clientFilter = person;
        refresh();
    });
    issuePerson = button(views[People].actions, "Новая выдача", "issuePerson",
                         [this] { issueNew(views[People].selected()); });
}
void Window::fill(Page page, Minute at) {
    View& view = views[page];
    QTableWidget* g = view.grid;
    int previous = view.selected();
    int scroll = g->verticalScrollBar()->value();
    QSignalBlocker block(g);
    g->setSortingEnabled(false);
    g->setRowCount(0);
    const RentalDesk& d = app.desk();
    int filter = view.filter ? view.filter->currentIndex() : 0;
    std::function<bool(const QString&)> match = [&](const QString& s) {
        return s.contains(view.search->text().trimmed(), Qt::CaseInsensitive);
    };
    QString note;
    if (page == Contracts) {
        for (int id : d.schedule(at)) {
            const Contract& c = d.contracts().get(id);
            const Terms& t = c.terms();
            Status status = c.status(at);
            if (clientFilter && t.client != clientFilter)
                continue;
            if (filter == 1 && c.returned())
                continue;
            if (filter >= 2 && filter <= 5 && static_cast<int>(status) != filter - 2)
                continue;
            if (filter == 6 && !c.paid())
                continue;
            if (!match("№" + num(id) + " " +
                       text(t.name + " " + t.phone + " " + t.code + " " + t.title)))
                continue;
            append(g, id,
                   {Cell(num(id), id), Cell(text(t.name)), Cell(text(t.title)),
                    Cell(text(date(c.due())), c.due()), Cell(rub(c.rent()), c.rent()),
                    Cell(c.fine(at) ? rub(c.fine(at)) : "—", c.fine(at)), Cell(text(label(status)))});
            if (status == Status::Overdue || status == Status::Debt) {
                QTableWidgetItem* cell = g->item(g->rowCount() - 1, 6);
                if (g->palette().color(QPalette::Base).lightness() > 145)
                    cell->setForeground(status == Status::Overdue ? QColor(167, 45, 38)
                                                                  : QColor(128, 78, 10));
            }
        }
        note =
            "Выберите договор для возврата или отметки об оплате. Двойной щелчок открывает карточку.";
        if (clientFilter)
            note = "История клиента — " + text(d.clients().get(clientFilter).name);
        if (d.contracts().rows().empty() && !clientFilter)
            note = "Для первой выдачи добавьте клиента и инвентарь на соседних вкладках или откройте "
                   "демо.";
    } else if (page == Equipment) {
        std::map<int, int> issued;
        for (const std::pair<const int, Contract>& entry : d.contracts().rows())
            if (!entry.second.returned())
                issued[entry.second.terms().item] = entry.first;
        for (const std::pair<const int, Item>& entry : d.items().rows()) {
            const int id = entry.first;
            const Item& i = entry.second;
            int k = issued[id];
            int state = k ? 2 : 1;
            if ((filter && state != filter) || !match(text(i.name + " " + i.code + " " + i.category)))
                continue;
            append(g, id,
                   {Cell(text(i.code)), Cell(text(i.name)), Cell(text(i.category)),
                    Cell(rub(i.rate), i.rate),
                    Cell(k ? "Выдан" : "Свободен"),
                    Cell(k ? "№ " + num(k) : "—", k)});
        }
        note = "Изменение тарифа действует только для новых договоров.";
    } else if (page == People) {
        struct Stats {
            int count = 0, active = 0;
            Money debt = 0;
        };
        std::map<int, Stats> stats;
        for (const std::pair<const int, Contract>& entry : d.contracts().rows()) {
            const Contract& c = entry.second;
            Stats& s = stats[c.terms().client];
            ++s.count;
            if (!c.returned())
                ++s.active;
            if (c.status(at) == Status::Debt)
                s.debt += c.fine(at);
        }
        for (const std::pair<const int, Client>& entry : d.clients().rows()) {
            const int id = entry.first;
            const Client& c = entry.second;
            if (!match(text(c.name + " " + c.phone)))
                continue;
            Stats s = stats[id];
            append(g, id,
                   {Cell(num(id), id), Cell(text(c.name)), Cell(text(c.phone)),
                    Cell(num(s.count), s.count), Cell(num(s.active), s.active),
                    Cell(rub(s.debt), s.debt)});
        }
        note = "История включает закрытые договоры. Удалять можно только клиентов без договоров.";
    }
    if (page == Contracts && !clientFilter && !d.contracts().rows().empty() && !filter &&
        view.search->text().isEmpty())
        note = "Двойной щелчок открывает договор. Штраф за просрочку фиксируется при возврате.";
    if (!g->rowCount() && view.search && (!view.search->text().isEmpty() || filter > 0))
        note = "Совпадений нет. Измените поиск или фильтр.";
    view.note->setText(note);
    if (page == Contracts) {
        const int col = 3;
        QHeaderView* head = g->horizontalHeader();
        head->setSectionResizeMode(col, QHeaderView::Fixed);
        int width = g->fontMetrics().horizontalAdvance("00.00.0000 00:00");
        g->setColumnWidth(col, width + 26);
    }
    g->setSortingEnabled(true);
    select(page, previous);
    g->verticalScrollBar()->setValue(scroll);
}
void Window::select(Page page, int id) {
    QTableWidget* g = views[page].grid;
    for (int i = 0; i < g->rowCount(); ++i) {
        QTableWidgetItem* first = g->item(i, 0);
        if (first->data(Qt::UserRole).toInt() == id) {
            g->setCurrentCell(i, 0);
            g->selectRow(i);
            g->scrollToItem(first);
            return;
        }
    }
}
void Window::refresh() {
    const RentalDesk& d = app.desk();
    Minute at = now();
    Summary s = d.summary(at);
    if (clientFilter && !d.clients().rows().count(clientFilter))
        clientFilter = 0;
    mode->setText(app.demo() ? "К рабочей базе" : "Открыть демо");
    reset->setVisible(app.demo());
    historyReset->setVisible(clientFilter != 0);
    if (!app.demo() && d.clients().rows().empty() && d.items().rows().empty())
        message->setText("Открыта рабочая база");
    summary->setText("Свободно " + num(s.available) + " из " + num(d.items().rows().size()) +
                     "      На руках " + num(s.active) + "      Просрочено " + num(s.overdue) +
                     "      К оплате " + rub(s.debt));
    clock->setText(QString(app.demo() ? "Демонстрационная база" : "Рабочая база") + "     " +
                   text(date(at)));
    lastUpdate = at;
    for (Page page : {Contracts, Equipment, People})
        fill(page, at);
    updateActions();
}
void Window::updateActions() {
    const RentalDesk& d = app.desk();
    int id = views[Contracts].selected();
    card->setEnabled(id);
    const Contract* c = id ? &d.contracts().get(id) : nullptr;
    take->setEnabled(c && !c->returned());
    pay->setEnabled(c && c->status(now()) == Status::Debt);
    int item = views[Equipment].selected(), client = views[People].selected();
    bool busy = item && d.busy(item);
    issueItem->setEnabled(item);
    issueItem->setText(busy ? "Открыть договор" : "Выдать");
    issuePerson->setEnabled(client);
    history->setEnabled(client);
    bool itemUsed = false, personUsed = false;
    for (const std::pair<const int, Contract>& entry : d.contracts().rows()) {
        const Contract& contract = entry.second;
        itemUsed |= contract.terms().item == item;
        personUsed |= contract.terms().client == client;
    }
    edit[0]->setEnabled(item);
    edit[1]->setEnabled(client);
    remove[0]->setEnabled(item && !itemUsed);
    remove[1]->setEnabled(client && !personUsed);
}
void Window::showContract(int id) {
    clientFilter = 0;
    View& v = views[Contracts];
    QSignalBlocker search(v.search), filter(v.filter);
    v.search->clear();
    v.filter->setCurrentIndex(0);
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
    for (View& v : views)
        if (v.search) {
            QSignalBlocker search(v.search), filter(v.filter), grid(v.grid);
            v.search->clear();
            v.filter->setCurrentIndex(0);
            v.grid->clearSelection();
        }
    showContract(0);
    message->setText(demo ? "Учебные данные. Рабочая база хранится отдельно." : "Открыта рабочая база");
}
void Window::modify(bool person, int id) {
    int saved = editRecord(this, app, person, id);
    if (!saved)
        return;
    Page page = person ? People : Equipment;
    views[page].search->clear();
    views[page].filter->setCurrentIndex(0);
    refresh();
    select(page, saved);
    message->setText("Запись сохранена");
}
void Window::issueNew(int client, int item) {
    if (app.desk().clients().rows().empty()) {
        tabs->setCurrentIndex(People);
        modify(true, 0);
        if (app.desk().clients().rows().empty())
            return;
        client = views[People].selected();
    }
    if (app.desk().items().rows().empty()) {
        tabs->setCurrentIndex(Equipment);
        modify(false, 0);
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
