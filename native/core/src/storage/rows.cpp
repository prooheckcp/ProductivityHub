#include "storage/rows.hpp"

namespace shiba::core::rows {

std::vector<std::string> splitColumns(const char* columns) {
  std::vector<std::string> out;
  std::string cur;
  for (const char* p = columns; *p; ++p) {
    if (*p == ',') {
      out.push_back(cur);
      cur.clear();
    } else if (*p != ' ') {
      cur += *p;
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

std::string buildInsertSql(const char* table, const char* columns) {
  const auto cols = splitColumns(columns);
  std::string sql = std::string("INSERT INTO ") + table + " (" + columns + ") VALUES (";
  for (size_t i = 0; i < cols.size(); ++i) {
    if (i) sql += ", ";
    sql += "?" + std::to_string(i + 1);
  }
  return sql + ")";
}

std::string buildUpdateSql(const char* table, const char* columns) {
  const auto cols = splitColumns(columns);
  std::string sql = std::string("UPDATE ") + table + " SET ";
  for (size_t i = 1; i < cols.size(); ++i) {
    if (i > 1) sql += ", ";
    sql += cols[i] + " = ?" + std::to_string(i + 1);
  }
  return sql + " WHERE " + cols[0] + " = ?1";
}

std::string buildSelectSql(const char* table, const char* columns) {
  return std::string("SELECT ") + columns + " FROM " + table;
}

std::optional<std::string> kvGet(Database& db, const std::string& key) {
  auto st = db.prepare("SELECT value FROM kv WHERE key = ?1");
  st.bind(1, key);
  if (!st.step()) return std::nullopt;
  return st.str(0);
}

void kvSet(Database& db, const std::string& key, const std::string& value) {
  auto st = db.prepare("INSERT INTO kv (key, value) VALUES (?1, ?2) ON CONFLICT(key) DO UPDATE SET value = excluded.value");
  st.bind(1, key).bind(2, value);
  st.run();
}

void kvDelete(Database& db, const std::string& key) {
  auto st = db.prepare("DELETE FROM kv WHERE key = ?1");
  st.bind(1, key);
  st.run();
}

}  // namespace shiba::core::rows
