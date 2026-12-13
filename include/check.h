#pragma once
#include "desk.h"
#include <stdexcept>
#include <string>
#include <vector>

#ifdef RENTAL_WITH_GTEST
#include <gtest/gtest.h>
#define SCENARIO(group, name) TEST(group, name)
#define CHECK(expr) ASSERT_TRUE(expr)
#define THROWS(expr, type) EXPECT_THROW(expr, type)
#else
namespace checks {
struct Case {
    const char* name;
    void (*run)();
};
inline std::vector<Case>& all() {
    static std::vector<Case> tests;
    return tests;
}
struct Register {
    Register(const char* name, void (*run)()) { all().push_back({name, run}); }
};
inline void require(bool ok, const char* expr, int line) {
    if (!ok)
        throw std::runtime_error(std::string(expr) + " (строка " + std::to_string(line) + ")");
}
} // namespace checks
#define SCENARIO(group, name)                                                                          \
    static void group##_##name();                                                                      \
    static checks::Register reg_##group##_##name(#group "." #name, group##_##name);                    \
    static void group##_##name()
#define CHECK(expr) checks::require(static_cast<bool>(expr), #expr, __LINE__)
#define THROWS(expr, type)                                                                             \
    do {                                                                                               \
        bool caught = false;                                                                           \
        try {                                                                                          \
            (void)(expr);                                                                              \
        } catch (const type&) {                                                                        \
            caught = true;                                                                             \
        }                                                                                              \
        checks::require(caught, "Ожидалось " #type ": " #expr, __LINE__);                              \
    } while (false)
#endif

namespace sample {
constexpr rental::Minute at = 29000000;
struct Desk {
    rental::RentalDesk desk;
    int person = desk.client(" Ольга ", "8 (913) 123-45-67");
    int gear = desk.item("sk-01", "Лыжи", "Зима", 721);
    int issue(int days = 1, rental::Plan rule = rental::Plan::Hourly) {
        return desk.issue(person, gear, days, rule, at);
    }
};
} // namespace sample
