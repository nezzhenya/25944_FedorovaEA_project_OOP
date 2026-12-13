#pragma once
#include "desk.h"
#include <filesystem>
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
} // namespace rental
