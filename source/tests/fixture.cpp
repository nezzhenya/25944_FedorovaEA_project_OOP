#include "desk.h"
#include <gtest/gtest.h>
using namespace rental;
namespace {
class Checkout : public ::testing::Test {
protected:
    RentalDesk desk;
    Minute at = 29000000;
    void SetUp() override { desk = RentalDesk::demo(at); }
};
TEST_F(Checkout, PenaltyStopsAtReturn) {
    auto late = desk.schedule(at, Status::Overdue);
    ASSERT_EQ(late.size(), 1u);
    EXPECT_THROW(desk.extend(late.front(), 1, at), Conflict);
    EXPECT_NO_THROW(desk.receive(late.front(), at));
    EXPECT_EQ(desk.summary(at + day).debt, 1650);
    EXPECT_NO_THROW(desk.settle(late.front(), at + day));
    EXPECT_EQ(desk.summary(at + day).paid, 230);
}
TEST_F(Checkout, RepairDisablesIssue) {
    ASSERT_NO_THROW(desk.receive(17, at, true));
    EXPECT_THROW(desk.issue(1, 7, 1, Plan::Hourly, at), Conflict);
    EXPECT_NO_THROW(desk.maintenance(7, false));
    EXPECT_NO_THROW(desk.issue(1, 7, 1, Plan::Daily, at));
}
TEST(EmptyDesk, StartsWithoutDebts) {
    RentalDesk desk;
    EXPECT_TRUE(desk.schedule(now()).empty());
    EXPECT_EQ(desk.summary(now()).debt, 0);
}
} // namespace
