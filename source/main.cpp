#include "window.h"
#include <QApplication>
#include <QDir>
#include <QLocale>
#include <QMessageBox>
#include <QStandardPaths>

int main(int argc, char** argv) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
#endif
    QApplication app(argc, argv);
    app.setApplicationName("SportRental");
    app.setApplicationDisplayName("Пункт проката");
    QLocale::setDefault(QLocale(QLocale::Russian, QLocale::Russia));
    try {
        QString folder = qEnvironmentVariable("RENTAL_DATA_DIR");
        if (folder.isEmpty())
            folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (folder.isEmpty())
            throw rental::StorageError("Не найдена папка для базы.");
        rental::Window window(std::filesystem::u8path(folder.toUtf8().toStdString()));
        window.show();
        return app.exec();
    } catch (const std::exception& e) {
        QMessageBox::critical(nullptr, "Не удалось открыть прокат", QString::fromUtf8(e.what()));
        return 1;
    }
}
