#include "controller.h"
#include <utility>
namespace rental {
Controller::Controller(const std::filesystem::path& dir) : dir_(dir) {
    std::filesystem::create_directories(dir_);
    open(false);
}
std::filesystem::path Controller::path(bool demo) const {
    return dir_ / (demo ? "demo.sqlite" : "rental.sqlite");
}
void Controller::open(bool demo) {
    Store db(path(demo));
    auto fresh = db.load();
    if (demo && !fresh.revision()) {
        fresh = RentalDesk::demo(now());
        db.save(fresh);
    }
    desk_ = std::move(fresh);
    demo_ = demo;
}
void Controller::change(const std::function<void(RentalDesk&)>& action) {
    RentalDesk copy = desk_;
    action(copy);
    Store(path(demo_)).save(copy);
    desk_ = std::move(copy);
}
void Controller::resetDemo() {
    if (!demo_)
        throw Conflict("Восстановление доступно только в демонстрационной базе.");
    change([](RentalDesk& data) { data.resetDemo(now()); });
}
} // namespace rental
