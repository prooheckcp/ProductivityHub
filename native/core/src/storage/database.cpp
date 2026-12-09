#include "shiba/core/database.hpp"

#include <sqlite3.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <set>

#include "shiba/core/events.hpp"
#include "shiba/core/time_util.hpp"

namespace shiba::core {

// ---- Statement -------------------------------------------------------------------

Statement::Statement(Database* db, sqlite3_stmt* stmt, bool owned) : db_(db), stmt_(stmt), owned_(owned) {}

Statement::Statement(Statement&& other) noexcept : db_(other.db_), stmt_(other.stmt_), owned_(other.owned_) {
  other.db_ = nullptr;
  other.stmt_ = nullptr;
}

Statement::~Statement() {
  if (db_ && stmt_) db_->releaseStatement(stmt_, owned_);
}

static void checkBind(int rc, sqlite3_stmt* stmt) {
  if (rc != SQLITE_OK) throw DbError(std::string("bind failed: ") + sqlite3_errmsg(sqlite3_db_handle(stmt)));
}

Statement& Statement::bind(int index, int64_t v) {
  checkBind(sqlite3_bind_int64(stmt_, index, static_cast<sqlite3_int64>(v)), stmt_);
  return *this;
}

Statement& Statement::bind(int index, double v) {
  checkBind(sqlite3_bind_double(stmt_, index, v), stmt_);
  return *this;
}

Statement& Statement::bind(int index, std::string_view v) {
  checkBind(sqlite3_bind_text(stmt_, index, v.data(), static_cast<int>(v.size()), SQLITE_TRANSIENT), stmt_);
  return *this;
}

Statement& Statement::bind(int index, std::nullptr_t) {
  checkBind(sqlite3_bind_null(stmt_, index), stmt_);
  return *this;
}

bool Statement::step() {
  const int rc = sqlite3_step(stmt_);
  if (rc == SQLITE_ROW) return true;
  if (rc == SQLITE_DONE) return false;
  throw DbError(std::string("step failed: ") + sqlite3_errmsg(sqlite3_db_handle(stmt_)) + " [" +
                sqlite3_sql(stmt_) + "]");
}

void Statement::run() {
  while (step()) {
  }
}

bool Statement::isNull(int col) const { return sqlite3_column_type(stmt_, col) == SQLITE_NULL; }

int64_t Statement::i64(int col) const { return static_cast<int64_t>(sqlite3_column_int64(stmt_, col)); }

double Statement::f64(int col) const { return sqlite3_column_double(stmt_, col); }

std::string Statement::str(int col) const {
  const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt_, col));
  if (!p) return {};
  return std::string(p, static_cast<size_t>(sqlite3_column_bytes(stmt_, col)));
}

std::optional<std::string> Statement::optStr(int col) const {
  if (isNull(col)) return std::nullopt;
  return str(col);
}

std::optional<int64_t> Statement::optI64(int col) const {
  if (isNull(col)) return std::nullopt;
  return i64(col);
}

std::optional<int> Statement::optI32(int col) const {
  if (isNull(col)) return std::nullopt;
  return i32(col);
}

// ---- Database --------------------------------------------------------------------

std::shared_ptr<Database> Database::open(const std::filesystem::path& file, std::string* error) {
  return open(file, Options{}, error);
}

std::shared_ptr<Database> Database::open(const std::filesystem::path& file, const Options& options,
                                         std::string* error) {
  static std::atomic<uint64_t> nextInstance{1};
  std::shared_ptr<Database> db(new Database());
  db->instanceId_ = nextInstance.fetch_add(1);
  db->path_ = file;
  db->bus_ = options.bus;
  db->publish_ = options.publishEvents;
  std::error_code ec;
  if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), ec);
  const int rc = sqlite3_open_v2(file.string().c_str(), &db->db_,
                                 SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX, nullptr);
  if (rc != SQLITE_OK) {
    if (error) *error = std::string("cannot open ") + file.string() + ": " + (db->db_ ? sqlite3_errmsg(db->db_) : "out of memory");
    return nullptr;
  }
  try {
    auto lk = db->lock();
    db->exec("PRAGMA journal_mode=WAL");
    {
      auto st = db->prepare("PRAGMA journal_mode");
      if (!st.step() || st.str(0) != "wal") throw DbError("could not enable WAL mode");
    }
    db->exec("PRAGMA synchronous=NORMAL");
    db->exec("PRAGMA foreign_keys=ON");
    db->exec("PRAGMA busy_timeout=5000");
    db->exec("PRAGMA temp_store=MEMORY");
  } catch (const std::exception& e) {
    if (error) *error = e.what();
    return nullptr;
  }
  if (options.runSchemaMigrations) {
    std::string err;
    if (!db->migrate(schemaMigrations(), &err)) {
      if (error) *error = "migration failed: " + err;
      return nullptr;
    }
  }
  return db;
}

Database::~Database() {
  auto lk = lock();
  for (auto& [sql, stmt] : cache_) sqlite3_finalize(stmt);
  cache_.clear();
  if (db_) {
    sqlite3_exec(db_, "PRAGMA optimize", nullptr, nullptr, nullptr);
    sqlite3_close_v2(db_);
    db_ = nullptr;
  }
}

void Database::fail(const std::string& what) {
  throw DbError(what + ": " + (db_ ? sqlite3_errmsg(db_) : "no database"));
}

Statement Database::prepare(std::string_view sql) {
  std::string key(sql);
  auto it = cache_.find(key);
  if (it != cache_.end()) {
    bool& busy = inUse_[it->second];
    if (!busy) {
      busy = true;
      return Statement(this, it->second, false);
    }
    // Same SQL already in use further up the stack: use a one-off statement.
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, key.c_str(), static_cast<int>(key.size()), &stmt, nullptr) != SQLITE_OK) {
      fail("prepare failed [" + key + "]");
    }
    return Statement(this, stmt, true);
  }
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v3(db_, key.c_str(), static_cast<int>(key.size()), SQLITE_PREPARE_PERSISTENT, &stmt,
                         nullptr) != SQLITE_OK) {
    fail("prepare failed [" + key + "]");
  }
  cache_.emplace(std::move(key), stmt);
  inUse_[stmt] = true;
  return Statement(this, stmt, false);
}

void Database::releaseStatement(sqlite3_stmt* stmt, bool owned) {
  sqlite3_reset(stmt);
  sqlite3_clear_bindings(stmt);
  if (owned) {
    sqlite3_finalize(stmt);
  } else {
    inUse_[stmt] = false;
  }
}

void Database::exec(std::string_view sql) {
  std::string s(sql);
  char* msg = nullptr;
  if (sqlite3_exec(db_, s.c_str(), nullptr, nullptr, &msg) != SQLITE_OK) {
    std::string err = msg ? msg : "unknown error";
    sqlite3_free(msg);
    throw DbError("exec failed: " + err + " [" + s.substr(0, 200) + "]");
  }
}

int64_t Database::lastInsertRowId() { return static_cast<int64_t>(sqlite3_last_insert_rowid(db_)); }

int Database::changes() { return sqlite3_changes(db_); }

bool Database::transaction(const std::function<void()>& fn, std::string* error) {
  std::vector<std::pair<std::string, nlohmann::json>> toPublish;
  {
    std::lock_guard<std::recursive_mutex> lk(mutex_);
    const bool outer = depth_ == 0;
    if (outer) {
      try {
        exec("BEGIN IMMEDIATE");
      } catch (const std::exception& e) {
        lastError_ = e.what();
        if (error) *error = lastError_;
        return false;
      }
    }
    ++depth_;
    try {
      fn();
    } catch (const std::exception& e) {
      --depth_;
      if (!outer) throw;
      sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
      pending_.clear();
      lastError_ = e.what();
      if (error) *error = lastError_;
      if (dynamic_cast<const NotFound*>(&e) == nullptr) std::fprintf(stderr, "[shiba db] %s\n", e.what());
      return false;
    }
    --depth_;
    if (!outer) return true;
    if (sqlite3_exec(db_, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK) {
      lastError_ = std::string("commit failed: ") + sqlite3_errmsg(db_);
      sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
      pending_.clear();
      if (error) *error = lastError_;
      std::fprintf(stderr, "[shiba db] %s\n", lastError_.c_str());
      return false;
    }
    toPublish.swap(pending_);
  }
  publishAll(toPublish);
  return true;
}

bool Database::read(const std::function<void()>& fn, std::string* error) {
  std::lock_guard<std::recursive_mutex> lk(mutex_);
  try {
    fn();
    return true;
  } catch (const std::exception& e) {
    if (depth_ > 0) throw;
    lastError_ = e.what();
    if (error) *error = lastError_;
    if (dynamic_cast<const NotFound*>(&e) == nullptr) std::fprintf(stderr, "[shiba db] %s\n", e.what());
    return false;
  }
}

void Database::notify(const std::string& topic, nlohmann::json payload) {
  std::vector<std::pair<std::string, nlohmann::json>> now;
  {
    std::lock_guard<std::recursive_mutex> lk(mutex_);
    if (!publish_) return;
    if (depth_ > 0) {
      for (const auto& [t, p] : pending_) {
        if (t == topic && p == payload) return;
      }
      pending_.emplace_back(topic, std::move(payload));
      return;
    }
    now.emplace_back(topic, std::move(payload));
  }
  publishAll(now);
}

void Database::setPublishEvents(bool enabled) {
  std::lock_guard<std::recursive_mutex> lk(mutex_);
  publish_ = enabled;
}

void Database::publishAll(std::vector<std::pair<std::string, nlohmann::json>>& events) {
  if (events.empty()) return;
  EventBus& bus = bus_ ? *bus_ : EventBus::instance();
  for (auto& [topic, payload] : events) bus.publish(topic, payload);
}

std::vector<int> Database::appliedMigrations() {
  std::vector<int> out;
  read([&] {
    exec(
        "CREATE TABLE IF NOT EXISTS schema_migrations (version INTEGER PRIMARY KEY, name TEXT NOT NULL, "
        "applied_at INTEGER NOT NULL)");
    auto st = prepare("SELECT version FROM schema_migrations ORDER BY version");
    while (st.step()) out.push_back(st.i32(0));
  });
  return out;
}

int Database::schemaVersion() {
  auto applied = appliedMigrations();
  return applied.empty() ? 0 : applied.back();
}

bool Database::migrate(const std::vector<Migration>& migrations, std::string* error) {
  std::vector<Migration> sorted = migrations;
  std::sort(sorted.begin(), sorted.end(), [](const Migration& a, const Migration& b) { return a.version < b.version; });
  for (size_t i = 0; i < sorted.size(); ++i) {
    if (sorted[i].version <= 0 || (i > 0 && sorted[i].version == sorted[i - 1].version)) {
      if (error) *error = "invalid or duplicate migration version " + std::to_string(sorted[i].version);
      return false;
    }
  }
  const auto appliedList = appliedMigrations();
  const std::set<int> applied(appliedList.begin(), appliedList.end());
  for (const auto& m : sorted) {
    if (applied.count(m.version)) continue;
    std::string err;
    const bool ok = transaction(
        [&] {
          exec(m.sql);
          auto st = prepare("INSERT INTO schema_migrations (version, name, applied_at) VALUES (?1, ?2, ?3)");
          st.bind(1, m.version).bind(2, m.name).bind(3, nowMs());
          st.run();
        },
        &err);
    if (!ok) {
      if (error) *error = "migration " + std::to_string(m.version) + " (" + m.name + "): " + err;
      return false;
    }
  }
  return true;
}

bool Database::backupTo(const std::filesystem::path& target, std::string* error) {
  return read(
      [&] {
        if (depth_ > 0) throw DbError("backupTo inside a transaction");
        auto st = prepare("VACUUM INTO ?1");
        st.bind(1, target.string());
        st.run();
      },
      error);
}

uint64_t Database::tableEpoch(std::string_view table) {
  std::lock_guard<std::recursive_mutex> lk(mutex_);
  const auto it = epochs_.find(std::string(table));
  return it == epochs_.end() ? 0 : it->second;
}

void Database::bumpTableEpoch(std::string_view table) {
  std::lock_guard<std::recursive_mutex> lk(mutex_);
  ++epochs_[std::string(table)];
}

std::string Database::lastError() {
  std::lock_guard<std::recursive_mutex> lk(mutex_);
  return lastError_;
}

}  // namespace shiba::core
