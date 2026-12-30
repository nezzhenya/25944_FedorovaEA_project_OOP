#pragma once
#include "rental.h"
#include <filesystem> // для пути к файлу
#include <functional> 

namespace rental {
/// Проверяем версию данных перед записью в SQLite.
class Store {
    std::filesystem::path path_; // путь к файлу базы

public:
    Store(std::filesystem::path path); 
    RentalDesk load() const; // читает бд и возвр заполненный деск
    void save(RentalDesk& desk) const;  // сохранение, конст - путь
};

// контроллер связывает окно с данными проката
class Controller {
    std::filesystem::path dir_; // папка с бд
    RentalDesk desk_; // данные проката в памяти
    bool demo_ = false; 
    std::filesystem::path path(bool demo) const; // сбор нужного пути

public:
    Controller(const std::filesystem::path& dir);
    const RentalDesk& desk() const { return desk_; }
    bool demo() const { return demo_; }
    void open(bool demo);
    void resetDemo();
    // работаем с копией, чтобы при ошибке сохранения исходные данные остались
    void change(const std::function<void(RentalDesk&)>& action);
};
} // namespace rental
