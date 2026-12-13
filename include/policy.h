#pragma once
#include "types.h"
#include <memory>
namespace rental {
enum class Plan { Hourly, Daily };

/// use overdue minutes and the daily rate
class FinePolicy {
public:
    virtual ~FinePolicy() = default;
    virtual Money charge(Minute late, int rate) const = 0;
    virtual std::string label() const = 0;
};
/// share one rule per plan
std::shared_ptr<const FinePolicy> policy(Plan plan);
} // namespace rental
