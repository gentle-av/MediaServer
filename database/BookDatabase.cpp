#include "BookDatabase.h"
#include <mutex>
#include <sqlite3.h>

class BookDatabase::Impl {
public:
  std::mutex databaseMutex;
  explicit Impl(const std::string &dbPath) : dbPath_(dbPath), db(nullptr) {}
  ~Impl() {
    if (db)
      sqlite3_close(db);
  }
  bool init() {
    if (sqlite3_open(dbPath_.c_str(), &db) != SQLITE_OK)
      return false;
    sqlite3_exec(db, "PRAGMA encoding = \"UTF-8\";", nullptr, nullptr, nullptr);
    const char *schema = R"(
    CREATE TABLE IF NOT EXISTS books (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    file_path TEXT UNIQUE NOT NULL,
    title TEXT, author TEXT, genre TEXT, lang TEXT,
    sequence TEXT, seq_number INTEGER,
    cover_data BLOB, cover_mime TEXT,
    added_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
    );
    CREATE TABLE IF NOT EXISTS book_toc (
    book_path TEXT PRIMARY KEY,
    toc_json TEXT NOT NULL,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY(book_path) REFERENCES books(file_path) ON DELETE CASCADE
    );
    CREATE TABLE IF NOT EXISTS bookmarks (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    book_path TEXT NOT NULL,
    position REAL NOT NULL,
    progress_text TEXT,
    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    updated_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,
    FOREIGN KEY(book_path) REFERENCES books(file_path) ON DELETE CASCADE
    );
    CREATE INDEX IF NOT EXISTS idx_bookmarks_path ON bookmarks(book_path);
    )";
    char *err = nullptr;
    if (sqlite3_exec(db, schema, nullptr, nullptr, &err) != SQLITE_OK) {
      sqlite3_free(err);
      return false;
    }
    return true;
  }
  sqlite3 *getDb() { return db; }

private:
  std::string dbPath_;
  sqlite3 *db;
};

BookDatabase::BookDatabase(const std::string &dbPath)
    : pImpl(std::make_unique<Impl>(dbPath)) {}
BookDatabase::~BookDatabase() = default;
bool BookDatabase::init() { return pImpl->init(); }
void BookDatabase::close() { pImpl.reset(); }

bool BookDatabase::addBook(const Book &book) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  const char *sql = "INSERT OR REPLACE INTO books (file_path, title, author, "
                    "genre, lang, sequence, seq_number, cover_data, "
                    "cover_mime) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, book.filePath.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, book.title.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, book.author.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, book.genre.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, book.language.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, book.sequence.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 7, book.sequenceNumber);
    if (!book.coverData.empty()) {
      sqlite3_bind_blob(stmt, 8, book.coverData.data(), book.coverData.size(),
                        SQLITE_TRANSIENT);
      sqlite3_bind_text(stmt, 9, book.coverMime.c_str(), -1, SQLITE_TRANSIENT);
    } else {
      sqlite3_bind_null(stmt, 8);
      sqlite3_bind_null(stmt, 9);
    }
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    if (ok && !book.tocJson.empty()) {
      const char *tocSql =
          "INSERT OR REPLACE INTO book_toc (book_path, toc_json, updated_at) "
          "VALUES (?, ?, CURRENT_TIMESTAMP)";
      sqlite3_stmt *tocStmt = nullptr;
      if (sqlite3_prepare_v2(pImpl->getDb(), tocSql, -1, &tocStmt, nullptr) ==
          SQLITE_OK) {
        sqlite3_bind_text(tocStmt, 1, book.filePath.c_str(), -1,
                          SQLITE_TRANSIENT);
        sqlite3_bind_text(tocStmt, 2, book.tocJson.c_str(), -1,
                          SQLITE_TRANSIENT);
        sqlite3_step(tocStmt);
      }
      if (tocStmt) {
        sqlite3_finalize(tocStmt);
      }
    }
    return ok;
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return false;
}

bool BookDatabase::removeBook(const std::string &filePath) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  const char *sql = "DELETE FROM books WHERE file_path = ?";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, filePath.c_str(), -1, SQLITE_TRANSIENT);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return false;
}

bool BookDatabase::bookExists(const std::string &filePath) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  const char *sql = "SELECT 1 FROM books WHERE file_path = ?";
  sqlite3_stmt *stmt = nullptr;
  bool found = false;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, filePath.c_str(), -1, SQLITE_TRANSIENT);
    found = (sqlite3_step(stmt) == SQLITE_ROW);
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return found;
}

std::vector<Book> BookDatabase::getAllBooks() {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  std::vector<Book> books;
  const char *sql = "SELECT id, file_path, title, author, genre, lang, "
                    "sequence, seq_number FROM books ORDER BY author, title";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    while (sqlite3_step(stmt) == SQLITE_ROW) {
      Book b;
      b.id = sqlite3_column_int(stmt, 0);
      auto getStr = [&](int col) {
        const char *t = (const char *)sqlite3_column_text(stmt, col);
        return t ? t : "";
      };
      b.filePath = getStr(1);
      b.title = getStr(2);
      b.author = getStr(3);
      b.genre = getStr(4);
      b.language = getStr(5);
      b.sequence = getStr(6);
      b.sequenceNumber = sqlite3_column_int(stmt, 7);
      books.push_back(std::move(b));
    }
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return books;
}

Book BookDatabase::getBookByPath(const std::string &filePath) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  Book b;
  const char *sql = "SELECT id, title, author, genre, lang, sequence, "
                    "seq_number FROM books WHERE file_path = ?";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, filePath.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt) == SQLITE_ROW) {
      b.id = sqlite3_column_int(stmt, 0);
      auto getStr = [&](int col) {
        const char *t = (const char *)sqlite3_column_text(stmt, col);
        return t ? t : "";
      };
      b.filePath = filePath;
      b.title = getStr(1);
      b.author = getStr(2);
      b.genre = getStr(3);
      b.language = getStr(4);
      b.sequence = getStr(5);
      b.sequenceNumber = sqlite3_column_int(stmt, 6);
    }
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return b;
}

std::vector<char> BookDatabase::getBookCover(const std::string &filePath) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  std::vector<char> data;
  const char *sql = "SELECT cover_data FROM books WHERE file_path = ?";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, filePath.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt) == SQLITE_ROW) {
      const void *blob = sqlite3_column_blob(stmt, 0);
      int size = sqlite3_column_bytes(stmt, 0);
      if (blob && size > 0)
        data.assign((const char *)blob, (const char *)blob + size);
    }
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return data;
}

bool BookDatabase::saveBookToc(const std::string &filePath,
                               const std::string &tocJson) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  const char *sql =
      "INSERT OR REPLACE INTO book_toc (book_path, toc_json, updated_at) "
      "VALUES (?, ?, CURRENT_TIMESTAMP)";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, filePath.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, tocJson.c_str(), -1, SQLITE_TRANSIENT);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return false;
}

std::string BookDatabase::getBookToc(const std::string &filePath) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  std::string tocJson;
  const char *sql = "SELECT toc_json FROM book_toc WHERE book_path = ?";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, filePath.c_str(), -1, SQLITE_TRANSIENT);
    if (sqlite3_step(stmt) == SQLITE_ROW) {
      const char *t =
          reinterpret_cast<const char *>(sqlite3_column_text(stmt, 0));
      if (t) {
        tocJson = t;
      }
    }
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return tocJson;
}

bool BookDatabase::hasBookToc(const std::string &filePath) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  const char *sql =
      "SELECT 1 FROM book_toc WHERE book_path = ? AND LENGTH(toc_json) > 0";
  sqlite3_stmt *stmt = nullptr;
  bool found = false;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, filePath.c_str(), -1, SQLITE_TRANSIENT);
    found = (sqlite3_step(stmt) == SQLITE_ROW);
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return found;
}

bool BookDatabase::saveBookmark(const Bookmark &bm) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  const char *sqlInsert = "INSERT INTO bookmarks (book_path, position, "
                          "progress_text) VALUES (?, ?, ?)";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sqlInsert, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, bm.bookPath.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 2, bm.position);
    sqlite3_bind_text(stmt, 3, bm.progressText.c_str(), -1, SQLITE_TRANSIENT);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return false;
}

std::vector<Bookmark> BookDatabase::getBookmarks(const std::string &bookPath) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  std::vector<Bookmark> bms;
  const char *sql =
      "SELECT id, book_path, position, progress_text, created_at, updated_at "
      "FROM bookmarks WHERE book_path = ? ORDER BY updated_at DESC";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, bookPath.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
      Bookmark b;
      b.id = sqlite3_column_int(stmt, 0);
      auto getStr = [&](int col) {
        const char *t = (const char *)sqlite3_column_text(stmt, col);
        return t ? t : "";
      };
      b.bookPath = getStr(1);
      b.position = sqlite3_column_double(stmt, 2);
      b.progressText = getStr(3);
      b.createdAt = getStr(4);
      b.updatedAt = getStr(5);
      bms.push_back(std::move(b));
    }
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return bms;
}

bool BookDatabase::removeBookmark(int bookmarkId) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  const char *sql = "DELETE FROM bookmarks WHERE id = ?";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_int(stmt, 1, bookmarkId);
    bool ok = (sqlite3_step(stmt) == SQLITE_DONE);
    sqlite3_finalize(stmt);
    return ok;
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return false;
}

std::vector<std::string> BookDatabase::getAllBookPaths() {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  std::vector<std::string> paths;
  const char *sql = "SELECT file_path FROM books";
  sqlite3_stmt *stmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    while (sqlite3_step(stmt) == SQLITE_ROW) {
      const char *path =
          reinterpret_cast<const char *>(sqlite3_column_text(stmt, 0));
      if (path)
        paths.push_back(path);
    }
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return paths;
}

bool BookDatabase::addBooksBatch(const std::vector<Book> &books) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  char *err = nullptr;
  if (sqlite3_exec(pImpl->getDb(), "BEGIN TRANSACTION", nullptr, nullptr,
                   &err) != SQLITE_OK) {
    sqlite3_free(err);
    return false;
  }
  const char *sql = "INSERT OR REPLACE INTO books (file_path, title, author, "
                    "genre, lang, sequence, seq_number, cover_data, "
                    "cover_mime) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)";
  const char *tocSql =
      "INSERT OR REPLACE INTO book_toc (book_path, toc_json, updated_at) "
      "VALUES (?, ?, CURRENT_TIMESTAMP)";
  sqlite3_stmt *stmt = nullptr;
  sqlite3_stmt *tocStmt = nullptr;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) !=
      SQLITE_OK) {
    sqlite3_exec(pImpl->getDb(), "ROLLBACK", nullptr, nullptr, nullptr);
    return false;
  }
  sqlite3_prepare_v2(pImpl->getDb(), tocSql, -1, &tocStmt, nullptr);
  bool success = true;
  for (const auto &book : books) {
    sqlite3_reset(stmt);
    sqlite3_bind_text(stmt, 1, book.filePath.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, book.title.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, book.author.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, book.genre.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, book.language.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, book.sequence.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 7, book.sequenceNumber);
    if (!book.coverData.empty()) {
      sqlite3_bind_blob(stmt, 8, book.coverData.data(), book.coverData.size(),
                        SQLITE_TRANSIENT);
      sqlite3_bind_text(stmt, 9, book.coverMime.c_str(), -1, SQLITE_TRANSIENT);
    } else {
      sqlite3_bind_null(stmt, 8);
      sqlite3_bind_null(stmt, 9);
    }
    if (sqlite3_step(stmt) != SQLITE_DONE) {
      success = false;
      break;
    }
    if (tocStmt && !book.tocJson.empty()) {
      sqlite3_reset(tocStmt);
      sqlite3_bind_text(tocStmt, 1, book.filePath.c_str(), -1,
                        SQLITE_TRANSIENT);
      sqlite3_bind_text(tocStmt, 2, book.tocJson.c_str(), -1, SQLITE_TRANSIENT);
      sqlite3_step(tocStmt);
    }
  }
  sqlite3_finalize(stmt);
  if (tocStmt)
    sqlite3_finalize(tocStmt);
  if (success) {
    sqlite3_exec(pImpl->getDb(), "COMMIT", nullptr, nullptr, nullptr);
  } else {
    sqlite3_exec(pImpl->getDb(), "ROLLBACK", nullptr, nullptr, nullptr);
  }
  return success;
}

bool BookDatabase::hasBookCover(const std::string &filePath) {
  std::lock_guard<std::mutex> lock(pImpl->databaseMutex);
  const char *sql = "SELECT 1 FROM books WHERE file_path = ? AND cover_data IS "
                    "NOT NULL AND LENGTH(cover_data) > 0";
  sqlite3_stmt *stmt = nullptr;
  bool found = false;
  if (sqlite3_prepare_v2(pImpl->getDb(), sql, -1, &stmt, nullptr) ==
      SQLITE_OK) {
    sqlite3_bind_text(stmt, 1, filePath.c_str(), -1, SQLITE_TRANSIENT);
    found = (sqlite3_step(stmt) == SQLITE_ROW);
  }
  if (stmt) {
    sqlite3_finalize(stmt);
  }
  return found;
}
