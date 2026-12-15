// Thin SQLite wrapper. One Database per identity folder, opened at
// <identityRoot>/data/shiba.db (see store_context.hpp / importer.hpp).
//
// - WAL mode, synchronous=NORMAL, foreign_keys=ON, busy_timeout 5 s.
// - One recursive mutex serialises every access, so the stores can be called
//   from any thread (UI, engine, workers).
// - Prepared statements are cached per SQL string.
// - transaction() runs a function inside BEGIN IMMEDIATE ... COMMIT; nested calls
//   join the outer transaction, and an exception anywhere rolls the whole thing
//   back. Store code throws inside transactions (DbError, NotFound) and the
//   public store functions turn that into std::nullopt / false.
// - notify() queues an EventBus publish that is delivered after the outermost
//   transaction commits (and dropped if it rolls back), outside the lock.
// - schema_migrations records which ordered migrations have been applied.
//
// Statement objects must only be used while the database lock is held (inside
// transaction()/read(), or with lock()).
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <nlohmann/json.hpp>

struct sqlite3;
struct sqlite3_stmt;

namespace shiba::core {

class EventBus;

class DbError : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// Thrown by store code when an id does not exist (the TypeScript mustFind throw).
class NotFound : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

struct Migration {
  int version = 0;
  std::string name;
  std::string sql;  // may contain several statements
};

class Database;

// A prepared statement borrowed from the database's cache. Binding indexes are
// 1-based (like sqlite3_bind_*), column indexes 0-based. Resets itself when it
// goes out of scope.
class Statement {
 public:
  Statement(Statement&& other) noexcept;
  Statement& operator=(Statement&&) = delete;
  Statement(const Statement&) = delete;
  ~Statement();

  Statement& bind(int index, int64_t v);
  Statement& bind(int index, int v) { return bind(index, static_cast<int64_t>(v)); }
  Statement& bind(int index, bool v) { return bind(index, static_cast<int64_t>(v ? 1 : 0)); }
  Statement& bind(int index, double v);
  Statement& bind(int index, std::string_view v);
  Statement& bind(int index, const std::string& v) { return bind(index, std::string_view(v)); }
  Statement& bind(int index, const char* v) { return bind(index, std::string_view(v)); }
  Statement& bind(int index, std::nullptr_t);
  template <class T>
  Statement& bind(int index, const std::optional<T>& v) {
    if (v) return bind(index, *v);
    return bind(index, nullptr);
  }

  // Advances; true while a row is available.
  bool step();
  // Steps until done (for INSERT/UPDATE/DELETE).
  void run();

  bool isNull(int col) const;
  int64_t i64(int col) const;
  int i32(int col) const { return static_cast<int>(i64(col)); }
  bool boolean(int col) const { return i64(col) != 0; }
  double f64(int col) const;
  std::string str(int col) const;
  std::optional<std::string> optStr(int col) const;
  std::optional<int64_t> optI64(int col) const;
  std::optional<int> optI32(int col) const;

 private:
  friend class Database;
  Statement(Database* db, sqlite3_stmt* stmt, bool owned);
  Database* db_;
  sqlite3_stmt* stmt_;
  bool owned_;
};

class Database {
 public:
  struct Options {
    bool runSchemaMigrations = true;  // apply schemaMigrations() on open
    EventBus* bus = nullptr;          // nullptr = EventBus::instance()
    bool publishEvents = true;        // false: notify() does nothing (importer, tests)
  };

  // Opens (creating if needed) the database file and applies the pragmas and,
  // unless disabled, the app schema. Returns nullptr and sets *error on failure.
  static std::shared_ptr<Database> open(const std::filesystem::path& file, std::string* error = nullptr);
  static std::shared_ptr<Database> open(const std::filesystem::path& file, const Options& options,
                                        std::string* error = nullptr);

  ~Database();
  Database(const Database&) = delete;
  Database& operator=(const Database&) = delete;

  const std::filesystem::path& path() const { return path_; }

  // Unique per opened Database for the life of the process (never reused), so
  // a cache can tell "another identity's database" from "the same one changed".
  uint64_t instanceId() const { return instanceId_; }
  // Counts UPDATEs and DELETEs on `table` made through the store row helpers
  // (inserts do not count). Caches of append-only tables compare it to notice
  // edits, deletes and restores; see stores/session_log.hpp. Thread-safe.
  uint64_t tableEpoch(std::string_view table);
  void bumpTableEpoch(std::string_view table);

  std::unique_lock<std::recursive_mutex> lock() { return std::unique_lock<std::recursive_mutex>(mutex_); }

  // Runs fn inside a transaction (joins an enclosing one). Returns false and
  // rolls back if fn throws; the message goes to *error and lastError().
  // A nested call rethrows instead, so the outer transaction rolls back too.
  bool transaction(const std::function<void()>& fn, std::string* error = nullptr);

  // Runs fn under the lock without a transaction. Returns false if it throws.
  bool read(const std::function<void()>& fn, std::string* error = nullptr);

  // Lock must be held. Throws DbError.
  Statement prepare(std::string_view sql);
  void exec(std::string_view sql);
  int64_t lastInsertRowId();
  int changes();
  bool inTransaction() const { return depth_ > 0; }

  // Publishes after the outermost transaction commits (immediately when no
  // transaction is open). Identical topic+payload pairs are merged.
  void notify(const std::string& topic, nlohmann::json payload = nullptr);
  void setPublishEvents(bool enabled);

  // Applies, in ascending version order, every migration not yet recorded in
  // schema_migrations. Each runs in its own transaction.
  bool migrate(const std::vector<Migration>& migrations, std::string* error = nullptr);
  int schemaVersion();  // highest applied version, 0 for none
  std::vector<int> appliedMigrations();

  // Consistent copy of the whole database into a new file (VACUUM INTO).
  bool backupTo(const std::filesystem::path& target, std::string* error = nullptr);

  std::string lastError();

 private:
  Database() = default;
  void releaseStatement(sqlite3_stmt* stmt, bool owned);
  void publishAll(std::vector<std::pair<std::string, nlohmann::json>>& events);
  [[noreturn]] void fail(const std::string& what);

  friend class Statement;
  std::filesystem::path path_;
  sqlite3* db_ = nullptr;
  std::recursive_mutex mutex_;
  int depth_ = 0;
  std::unordered_map<std::string, sqlite3_stmt*> cache_;
  std::unordered_map<sqlite3_stmt*, bool> inUse_;
  std::vector<std::pair<std::string, nlohmann::json>> pending_;
  EventBus* bus_ = nullptr;
  bool publish_ = true;
  std::string lastError_;
  uint64_t instanceId_ = 0;
  std::unordered_map<std::string, uint64_t> epochs_;
};

// The application schema, in order. Version 1 is the initial schema.
const std::vector<Migration>& schemaMigrations();

}  // namespace shiba::core
