#pragma once
#include "policy.h"
#include <optional>

namespace rental {
/// keep the original rental details
struct Terms {
    int client, item;
    std::string name, phone, title, code;
    int rate;
    Plan plan;
};

enum class Status { Active, Overdue, Debt, Closed };
std::string label(Status status);

/// one contract per item
class Contract {
    friend class RentalDesk;
    friend class Store;
    int id_;
    Terms terms_;
    Minute start_;
    int days_;
    std::optional<Minute> returned_, paid_;
    std::shared_ptr<const FinePolicy> rule_;
    Contract(int id, Terms terms, Minute start, int days, std::optional<Minute> returned = {},
             std::optional<Minute> paid = {});
    void extend(int days, Minute at);
    void receive(Minute at);
    void settle(Minute at);

public:
    static constexpr int maxDays = 365;
    int id() const { return id_; }
    const Terms& terms() const { return terms_; }
    int days() const { return days_; }
    Minute start() const { return start_; }
    Minute due() const { return start_ + day * days_; }
    std::optional<Minute> returned() const { return returned_; }
    std::optional<Minute> paid() const { return paid_; }
    Money rent() const { return Money(terms_.rate) * days_; }
    /// freeze the fine at return
    Minute late(Minute at) const;
    Money fine(Minute at) const;
    Status status(Minute at) const;
    std::string ruleName() const { return rule_->label(); }
    friend std::ostream& operator<<(std::ostream&, const Contract&);
};
} // namespace rental
