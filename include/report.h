#pragma once
#include "desk.h"
#include <memory>
#include <sstream>
namespace rental {
/// share the build steps across formats
class ReportBuilder {
protected:
    std::ostringstream out_;

public:
    virtual ~ReportBuilder() = default;
    virtual void header(const std::string& title) = 0;
    virtual void row(const std::vector<std::string>& values, bool heading) = 0;
    virtual std::string finish(const std::string& totals) = 0;
};
/// pick the contracts and sum the totals
class Report {
protected:
    virtual std::unique_ptr<ReportBuilder> makeBuilder() const = 0;

public:
    virtual ~Report() = default;
    /// pass an id for a single contract
    std::string build(const RentalDesk&, Minute at, std::optional<int> id = {}) const;
};
class HtmlReport final : public Report {
    std::unique_ptr<ReportBuilder> makeBuilder() const override;
};
class CsvReport final : public Report {
    std::unique_ptr<ReportBuilder> makeBuilder() const override;
};
} // namespace rental
