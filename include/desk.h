#pragma once
#include "contract.h"
#include <vector>

namespace rental {
struct Summary {
    int available = 0, active = 0, overdue = 0;
    Money rent = 0, paid = 0, debt = 0, estimate = 0;
};
/// manage the rental desk
class RentalDesk {
    friend class Store;
    Registry<Client> clients_;
    Registry<Item> items_;
    Registry<Contract> contracts_;
    int next_ = 1;
    int revision_ = 0;
    int candidate(int id) const;
    Contract& edit(int id);
    void validateHistory() const;

public:
    const Registry<Client>& clients() const { return clients_; }
    const Registry<Item>& items() const { return items_; }
    const Registry<Contract>& contracts() const { return contracts_; }
    int revision() const { return revision_; }
    /// use id 0 for a new client
    int client(std::string name, std::string phone, int id = 0);
    /// add or update an item by id
    int item(std::string code, std::string name, std::string category, int rate, int id = 0);
    /// delete only clients without contracts
    void removeClient(int id);
    /// keep items with rental history
    void removeItem(int id);
    /// return the item before servicing it
    void maintenance(int id, bool enabled);
    bool busy(int item) const;
    /// preview terms without reserving an id
    Contract quote(int client, int item, int days, Plan plan, Minute at) const;
    /// save the original terms at checkout
    int issue(int client, int item, int days, Plan plan, Minute at);
    /// extend an active rental to at most 365 days
    void extend(int id, int days, Minute at);
    /// record the return and flag repairs if needed
    void receive(int id, Minute at, bool damaged = false);
    /// mark the fine paid in full
    void settle(int id, Minute at);
    /// filter by status and sort by due time
    std::vector<int> schedule(Minute at, std::optional<Status> status = {}) const;
    /// sum estimated, due, and paid fines
    Summary summary(Minute at) const;
    /// reset demo data and keep the revision
    void resetDemo(Minute at);
    static RentalDesk demo(Minute at);
};
} // namespace rental
