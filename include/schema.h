#pragma once
namespace rental {
constexpr const char* schema = R"SQL(
CREATE TABLE settings (
    id INTEGER PRIMARY KEY CHECK(id=1),
    next_id INTEGER NOT NULL CHECK(next_id BETWEEN 1 AND 1000001),
    revision INTEGER NOT NULL CHECK(revision BETWEEN 0 AND 2147483647)
) STRICT;
INSERT INTO settings VALUES(1,1,0);
CREATE TABLE clients (
    id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 1000000),
    name TEXT NOT NULL CHECK(length(trim(name))>0),
    phone TEXT NOT NULL UNIQUE CHECK(length(phone)=12)
) STRICT;
CREATE TABLE items (
    id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 1000000),
    code TEXT NOT NULL UNIQUE CHECK(length(code) BETWEEN 1 AND 24),
    name TEXT NOT NULL CHECK(length(trim(name))>0),
    category TEXT NOT NULL CHECK(length(trim(category))>0),
    rate INTEGER NOT NULL CHECK(rate BETWEEN 1 AND 100000),
    service INTEGER NOT NULL CHECK(service IN (0,1))
) STRICT;
CREATE TABLE contracts (
    id INTEGER PRIMARY KEY CHECK(id BETWEEN 1 AND 1000000),
    client_id INTEGER NOT NULL REFERENCES clients(id),
    item_id INTEGER NOT NULL REFERENCES items(id),
    client_name TEXT NOT NULL, phone TEXT NOT NULL,
    item_name TEXT NOT NULL, code TEXT NOT NULL,
    rate INTEGER NOT NULL CHECK(rate BETWEEN 1 AND 100000),
    plan INTEGER NOT NULL CHECK(plan IN (0,1)),
    start_min INTEGER NOT NULL CHECK(start_min BETWEEN 0 AND 68000000),
    days INTEGER NOT NULL CHECK(days BETWEEN 1 AND 365),
    return_min INTEGER CHECK(return_min BETWEEN start_min AND 68000000),
    paid_min INTEGER CHECK(paid_min IS NULL OR
        (return_min IS NOT NULL AND return_min>start_min+days*1440 AND paid_min BETWEEN return_min AND 68000000))
) STRICT;
CREATE UNIQUE INDEX one_open ON contracts(item_id) WHERE return_min IS NULL;
CREATE INDEX history ON contracts(client_id);
PRAGMA application_id=1397772884;
PRAGMA user_version=1;
)SQL";
}
