#pragma once
#include "rental.h"
#include <filesystem>
#include <functional>

namespace rental {
/// reject stale sqlite snapshots
class Store {
    std::filesystem::path path_;

public:
    explicit Store(std::filesystem::path path);
    RentalDesk load() const;
    /// bump the revision after commit
    void save(RentalDesk& desk) const;
};

/// share one snapshot across the ui
class Controller {
    std::filesystem::path dir_;
    RentalDesk desk_;
    bool demo_ = false;
    std::filesystem::path path(bool demo) const;

public:
    explicit Controller(const std::filesystem::path& dir);
    const RentalDesk& desk() const { return desk_; }
    bool demo() const { return demo_; }
    void open(bool demo);
    void resetDemo();
    /// edit a copy until the save succeeds
    void change(const std::function<void(RentalDesk&)>& action);
};
} // namespace rental
