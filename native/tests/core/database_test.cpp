// core::Database: pragmas, migrations, transactions, deferred events.
#include <doctest/doctest.h>

#include <thread>

#include "core_data_support.hpp"
#include "shiba/core/database.hpp"

using namespace shiba;
using namespace shiba::core;

TEST_CASE("database: opens in WAL mode with the app schema") {
  test::ScratchDir dir("db-open");
  auto db = test::openTestDb(dir.path);
  REQUIRE(db);
  db->read([&] {
    auto st = db->prepare("PRAGMA journal_mode");
    REQUIRE(st.step());
    CHECK(st.str(0) == "wal");
  });
  db->read([&] {
    auto st = db->prepare("PRAGMA foreign_keys");
    REQUIRE(st.step());
    CHECK(st.i64(0) == 1);
  });
  db->read([&] {
    auto st = db->prepare("PRAGMA synchronous");
    REQUIRE(st.step());
    CHECK(st.i64(0) == 1);  // NORMAL
  });
  CHECK(db->schemaVersion() == static_cast<int>(schemaMigrations().back().version));
  // Re-opening applies nothing new.
  db.reset();
  auto again = test::openTestDb(dir.path);
  REQUIRE(again);
  CHECK(again->appliedMigrations().size() == schemaMigrations().size());
}

TEST_CASE("database: migrations apply in version order, once") {
  test::ScratchDir dir("db-migrate");
  Database::Options o;
  o.runSchemaMigrations = false;
  auto db = Database::open(dir.path / "m.db", o);
  REQUIRE(db);
  std::vector<Migration> list = {
      {2, "add b", "INSERT INTO log (v) VALUES ('two');"},
      {1, "create", "CREATE TABLE log (seq INTEGER PRIMARY KEY, v TEXT); INSERT INTO log (v) VALUES ('one');"},
  };
  std::string err;
  REQUIRE(db->migrate(list, &err));
  CHECK(db->schemaVersion() == 2);
  list.push_back({3, "three", "INSERT INTO log (v) VALUES ('three');"});
  REQUIRE(db->migrate(list, &err));
  std::vector<std::string> order;
  db->read([&] {
    auto st = db->prepare("SELECT v FROM log ORDER BY seq");
    while (st.step()) order.push_back(st.str(0));
  });
  CHECK(order == std::vector<std::string>{"one", "two", "three"});

  // A failing migration rolls back and is not recorded.
  list.push_back({4, "bad", "INSERT INTO log (v) VALUES ('four'); THIS IS NOT SQL;"});
  CHECK_FALSE(db->migrate(list, &err));
  CHECK(err.find("migration 4") != std::string::npos);
  CHECK(db->schemaVersion() == 3);
  int64_t rows = 0;
  db->read([&] {
    auto st = db->prepare("SELECT COUNT(*) FROM log");
    st.step();
    rows = st.i64(0);
  });
  CHECK(rows == 3);

  // Duplicate versions are rejected.
  CHECK_FALSE(db->migrate({{5, "a", "SELECT 1;"}, {5, "b", "SELECT 1;"}}, &err));
}

TEST_CASE("database: transactions roll back on error and publish only after commit") {
  test::ScratchDir dir("db-tx");
  auto db = test::openTestDb(dir.path);
  REQUIRE(db);
  test::EventCapture cap("test:topic");

  bool seenDuringTx = true;
  CHECK(db->transaction([&] {
    db->exec("INSERT INTO kv (key, value) VALUES ('a', '1')");
    db->notify("test:topic", 1);
    db->notify("test:topic", 1);  // merged
    seenDuringTx = cap.count() > 0;
  }));
  CHECK_FALSE(seenDuringTx);
  CHECK(cap.count() == 1);

  std::string err;
  CHECK_FALSE(db->transaction(
      [&] {
        db->exec("INSERT INTO kv (key, value) VALUES ('b', '2')");
        db->notify("test:topic", 2);
        // Nested transaction joins; its failure aborts the outer one.
        db->transaction([&] { throw DbError("inner failure"); });
      },
      &err));
  CHECK(err == "inner failure");
  CHECK(cap.count() == 1);  // rolled-back event dropped
  int64_t n = 0;
  db->read([&] {
    auto st = db->prepare("SELECT COUNT(*) FROM kv");
    st.step();
    n = st.i64(0);
  });
  CHECK(n == 1);
}

TEST_CASE("database: concurrent writers are serialised") {
  test::ScratchDir dir("db-threads");
  auto db = test::openTestDb(dir.path, false);
  REQUIRE(db);
  db->transaction([&] { db->exec("CREATE TABLE c (n INTEGER)"); });
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; ++t) {
    threads.emplace_back([&] {
      for (int i = 0; i < 50; ++i) {
        db->transaction([&] {
          auto st = db->prepare("INSERT INTO c (n) VALUES (?1)");
          st.bind(1, i);
          st.run();
        });
      }
    });
  }
  for (auto& th : threads) th.join();
  int64_t n = 0;
  db->read([&] {
    auto st = db->prepare("SELECT COUNT(*) FROM c");
    st.step();
    n = st.i64(0);
  });
  CHECK(n == 200);
}

TEST_CASE("database: backupTo writes a consistent copy") {
  test::ScratchDir dir("db-backup");
  auto db = test::openTestDb(dir.path);
  REQUIRE(db);
  db->transaction([&] { db->exec("INSERT INTO kv (key, value) VALUES ('x', 'y')"); });
  REQUIRE(db->backupTo(dir.path / "copy.db"));
  Database::Options o;
  o.runSchemaMigrations = false;
  auto copy = Database::open(dir.path / "copy.db", o);
  REQUIRE(copy);
  std::string v;
  copy->read([&] {
    auto st = copy->prepare("SELECT value FROM kv WHERE key = 'x'");
    if (st.step()) v = st.str(0);
  });
  CHECK(v == "y");
}
