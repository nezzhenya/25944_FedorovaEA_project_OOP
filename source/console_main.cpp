#include "report.h"
#include "store.h"
#include <fstream>
#include <iostream>
#ifdef _WIN32
#include <windows.h>
#endif
int main(int argc, char** argv) try {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    using namespace rental;
    const Minute at = now();
    if (argc > 2)
        throw Invalid("Укажите один путь к демонстрационной базе.");
    const Store store(argc == 2 ? std::filesystem::path(argv[1]) : "example.sqlite");
    RentalDesk desk = store.load();
    if (!desk.revision()) {
        desk = RentalDesk::demo(at);
        store.save(desk);
        desk = store.load();
    }
    for (int id : desk.schedule(at)) {
        const Contract& c = desk.contracts().get(id);
        std::cout << c << " · " << label(c.status(at)) << " · штраф " << c.fine(at) << " ₽\n";
    }
    // try the return without saving
    for (int id : desk.schedule(at, Status::Overdue)) {
        desk.receive(id, at);
        std::cout << "Принят возврат № " << id << ", к оплате " << desk.contracts().get(id).fine(at)
                  << " ₽\n";
        desk.settle(id, at);
        std::cout << "После оплаты: " << label(desk.contracts().get(id).status(at)) << "\n";
        break;
    }
    std::cout << "Свободно после пробного возврата: " << desk.summary(at).available << "\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
