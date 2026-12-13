#include "sqlite_repository.h"
#include "../platform/task_time.h"
#include <cstring>
#include <fstream>
#include <ctime>
#include <limits>
#include <atomic>
#include <algorithm>

namespace dayapp {
namespace {
struct sqlite3;
struct sqlite3_stmt;
struct sqlite3_backup;
constexpr int OK = 0, ROW = 100, DONE = 101;
using Destructor = void (__stdcall *)(void*);
Destructor transientText() { return reinterpret_cast<Destructor>(static_cast<intptr_t>(-1)); }
struct Api {
    HMODULE module = nullptr;
    int (__stdcall *open16)(const void*, sqlite3**) = nullptr;
    int (__stdcall *close)(sqlite3*) = nullptr;
    int (__stdcall *prepare)(sqlite3*, const char*, int, sqlite3_stmt**, const char**) = nullptr;
    int (__stdcall *step)(sqlite3_stmt*) = nullptr;
    int (__stdcall *finalize)(sqlite3_stmt*) = nullptr;
    int (__stdcall *bindText16)(sqlite3_stmt*, int, const void*, int, Destructor) = nullptr;
    int (__stdcall *bindInt64)(sqlite3_stmt*, int, long long) = nullptr;
    long long (__stdcall *columnInt64)(sqlite3_stmt*, int) = nullptr;
    const void* (__stdcall *columnText16)(sqlite3_stmt*, int) = nullptr;
    long long (__stdcall *lastId)(sqlite3*) = nullptr;
    int (__stdcall *changes)(sqlite3*) = nullptr;
    int (__stdcall *busyTimeout)(sqlite3*, int) = nullptr;
    const char* (__stdcall *error)(sqlite3*) = nullptr;
    void* (__stdcall *walHook)(sqlite3*, int (__stdcall *)(void*, sqlite3*, const char*, int), void*) = nullptr;
    sqlite3_backup* (__stdcall *backupInit)(sqlite3*, const char*, sqlite3*, const char*) = nullptr;
    int (__stdcall *backupStep)(sqlite3_backup*, int) = nullptr;
    int (__stdcall *backupFinish)(sqlite3_backup*) = nullptr;
    template<class T> void load(T& function, const char* name) {
        function = reinterpret_cast<T>(GetProcAddress(module, name));
        if (!function) throw std::runtime_error("Windows SQLite is missing a required function. Update Windows and try again.");
    }
    Api() {
        wchar_t system[MAX_PATH]{};
        if (!GetSystemDirectoryW(system, MAX_PATH)) throw std::runtime_error("Could not locate the Windows system directory.");
        std::wstring path = std::wstring(system) + L"\\winsqlite3.dll";
        module = LoadLibraryW(path.c_str());
        if (!module) throw std::runtime_error("Perch requires the Windows SQLite component (Windows 10 version 1607 or newer).");
        try {
            load(open16, "sqlite3_open16"); load(close, "sqlite3_close");
            load(prepare, "sqlite3_prepare_v2"); load(step, "sqlite3_step"); load(finalize, "sqlite3_finalize");
            load(bindText16, "sqlite3_bind_text16"); load(bindInt64, "sqlite3_bind_int64");
            load(columnInt64, "sqlite3_column_int64"); load(columnText16, "sqlite3_column_text16");
            load(lastId, "sqlite3_last_insert_rowid"); load(changes, "sqlite3_changes");
            load(busyTimeout, "sqlite3_busy_timeout"); load(error, "sqlite3_errmsg");
            load(walHook, "sqlite3_wal_hook"); load(backupInit, "sqlite3_backup_init");
            load(backupStep, "sqlite3_backup_step"); load(backupFinish, "sqlite3_backup_finish");
        } catch (...) { FreeLibrary(module); module = nullptr; throw; }
    }
    ~Api() { if (module) FreeLibrary(module); }
};
struct Statement {
    Api& api;
    sqlite3* db;
    sqlite3_stmt* statement = nullptr;
    Statement(Api& api, sqlite3* db, const std::string& sql) : api(api), db(db) {
        if (api.prepare(db, sql.c_str(), -1, &statement, nullptr) != OK) {
            if (statement) api.finalize(statement);
            throw std::runtime_error(std::string("Database: ") + api.error(db));
        }
    }
    ~Statement() { api.finalize(statement); }
    void check(int code) {
        if (code != OK) throw std::runtime_error(std::string("Database: ") + api.error(db));
    }
    void integer(int index, long long value) { check(api.bindInt64(statement, index, value)); }
    void text(int index, const std::wstring& value) {
        check(api.bindText16(statement, index, value.c_str(), static_cast<int>(value.size() * sizeof(wchar_t)), transientText()));
    }
    int next() {
        int result = api.step(statement);
        if (result != ROW && result != DONE) throw std::runtime_error(std::string("Could not save or read tasks: ") + api.error(db));
        return result;
    }
    long long integer(int column) { return api.columnInt64(statement, column); }
    std::wstring text(int column) {
        auto value = static_cast<const wchar_t*>(api.columnText16(statement, column));
        return value ? value : L"";
    }
    Task task() {
        Task value;
        value.id = integer(0); value.title = text(1); value.completed = integer(2) != 0;
        value.starred = integer(3) != 0; value.createdAt = integer(4); value.updatedAt = integer(5);
        value.dueAt = integer(6); value.reminderMinutes = static_cast<int>(integer(7)); value.reminderDeliveredAt = integer(8);
        value.snoozeUntil = integer(9); value.repeat = static_cast<int>(integer(10));
        return value;
    }
};
std::string conditions(const Query& query) {
    std::string sql = " WHERE 1=1";
    if (query.filter == Filter::Important) sql += " AND starred=1 AND completed=0";
    if (query.filter == Filter::Completed) sql += " AND completed=1";
    if (query.filter == Filter::Today) sql += " AND completed=0 AND due_at>0 AND due_at<" + std::to_string(query.dayEnd);
    if (query.filter == Filter::Upcoming) sql += " AND completed=0 AND due_at>=" + std::to_string(std::max<std::int64_t>(1, query.dayEnd));
    if (!query.search.empty()) sql += " AND title LIKE ?1 ESCAPE '\\'";
    return sql;
}
void bindSearch(Statement& statement, const Query& query) {
    if (query.search.empty()) return;
    std::wstring pattern = L"%";
    for (wchar_t c : query.search) {
        if (c == L'%' || c == L'_' || c == L'\\') pattern += L'\\';
        pattern += c;
    }
    pattern += L'%';
    statement.text(1, pattern);
}
const char* fields = "id,title,completed,starred,created_at,updated_at,due_at,reminder_minutes,reminder_delivered_at,snooze_until,repeat_rule";
const char* pendingReminders = " FROM tasks WHERE completed=0 AND due_at>0 AND reminder_minutes>=0 AND reminder_delivered_at=0";
const std::string reminderAt = "max(1,snooze_until,due_at-reminder_minutes*60)";
const long long currentSchema = 4;
// The schema version is a big-endian integer at offset 60 of the SQLite header.
unsigned storedSchema(const std::wstring& path) {
    std::ifstream file(path.c_str(), std::ios::binary);
    unsigned char header[64]{};
    if (!file.read(reinterpret_cast<char*>(header), sizeof(header)) || std::memcmp(header, "SQLite format 3", 16)) return 0;
    return (static_cast<unsigned>(header[60]) << 24) | (header[61] << 16) | (header[62] << 8) | header[63];
}
std::string utf8(const std::wstring& text) {
    if (text.empty()) return {};
    int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string output(size, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &output[0], size, nullptr, nullptr);
    return output;
}
std::string csvField(std::wstring text) {
    // Spreadsheets run cells that start with these characters as formulas.
    if (!text.empty() && std::wstring(L"=+-@").find(text[0]) != std::wstring::npos) text.insert(0, L"'");
    std::string quoted = "\"";
    for (char c : utf8(text)) { if (c == '"') quoted += '"'; quoted += c; }
    return quoted + "\"";
}

// A short-lived connection for work that must not hold up the window.
struct Connection {
    Api& api;
    sqlite3* db = nullptr;
    Connection(Api& api, const std::wstring& path) : api(api) {
        if (api.open16(path.c_str(), &db) != OK) {
            if (db) api.close(db);
            throw std::runtime_error("Could not open the database.");
        }
        api.busyTimeout(db, 1000);
    }
    ~Connection() { api.close(db); }
    std::wstring value(const std::string& sql) {
        Statement statement(api, db, sql);
        return statement.next() == ROW ? statement.text(0) : L"";
    }
};
std::vector<std::wstring> dailyBackups(const std::wstring& folder) {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW found{}; HANDLE search = FindFirstFileW((folder + L"\\tasks-????-??-??.db").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE) return names;
    do names.push_back(found.cFileName); while (FindNextFileW(search, &found));
    FindClose(search); std::sort(names.rbegin(), names.rend()); return names;
}
std::wstring folderOf(const std::wstring& path) {
    auto slash = path.find_last_of(L"\\/"); return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

// Saving a change only appends to SQLite's write-ahead log, so the window never waits for the disk.
// This thread makes the log durable moments later, folds it into the database and keeps daily copies.
class Upkeep {
    Api& api_;
    std::wstring path_;
    bool daily_;
    HANDLE quit_, changed_, thread_ = nullptr;
    std::atomic<int> pages_{0};
    static DWORD WINAPI run(void* data) { static_cast<Upkeep*>(data)->loop(); return 0; }
    static int __stdcall committed(void* data, sqlite3*, const char*, int pages) {
        auto self = static_cast<Upkeep*>(data); self->pages_ = pages; SetEvent(self->changed_); return OK;
    }
    void loop() {
        HANDLE waits[] = {quit_, changed_};
        // Startup comes first. The daily copy follows once things are quiet.
        DWORD wait = daily_ ? 15000 : INFINITE;
        for (;;) {
            DWORD result = WaitForMultipleObjects(2, waits, FALSE, wait);
            if (result == WAIT_OBJECT_0 || result == WAIT_FAILED) break;
            if (result == WAIT_OBJECT_0 + 1) {
                bool leaving = WaitForSingleObject(quit_, 150) == WAIT_OBJECT_0; // one flush for a burst of changes
                flush();
                if (leaving) break;
                if (pages_ > 1000) checkpoint();
            } else {
                try { SqliteRepository::dailyBackup(path_, folderOf(path_) + L"\\backups"); } catch (const std::exception&) {}
                wait = 60 * 60 * 1000;
            }
        }
    }
    void flush() {
        HANDLE log = CreateFileW((path_ + L"-wal").c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (log == INVALID_HANDLE_VALUE) return;
        FlushFileBuffers(log); CloseHandle(log);
    }
    void checkpoint() {
        try { Connection db(api_, path_); db.value("PRAGMA wal_checkpoint(PASSIVE)"); pages_ = 0; } catch (const std::exception&) {}
    }
public:
    Upkeep(Api& api, sqlite3* db, const std::wstring& path, bool daily) : api_(api), path_(path), daily_(daily),
        quit_(CreateEventW(nullptr, TRUE, FALSE, nullptr)), changed_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {
        if (quit_ && changed_) thread_ = CreateThread(nullptr, 256 * 1024, run, this, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (thread_) { SetThreadPriority(thread_, THREAD_PRIORITY_BELOW_NORMAL); api_.walHook(db, committed, this); }
    }
    ~Upkeep() {
        if (thread_) { SetEvent(quit_); WaitForSingleObject(thread_, INFINITE); CloseHandle(thread_); }
        if (quit_) CloseHandle(quit_);
        if (changed_) CloseHandle(changed_);
    }
    Upkeep(const Upkeep&) = delete;
    Upkeep& operator=(const Upkeep&) = delete;
    bool running() const { return thread_ != nullptr; }
};
bool onNetwork(const std::wstring& path) {
    wchar_t volume[MAX_PATH]{};
    return path.compare(0, 2, L"\\\\") == 0 || (GetVolumePathNameW(path.c_str(), volume, MAX_PATH) && GetDriveTypeW(volume) == DRIVE_REMOTE);
}
}

struct SqliteRepository::Impl {
    Api api;
    std::unique_ptr<Upkeep> upkeep;
    sqlite3* db = nullptr;
    std::wstring path;
    Impl(const std::wstring& file, bool dailyCopies) : path(file) {
        if (api.open16(path.c_str(), &db) != OK) {
            std::string message = db ? api.error(db) : "not enough memory";
            if (db) api.close(db);
            db = nullptr;
            throw std::runtime_error("Could not open your tasks: " + message);
        }
        try {
            api.busyTimeout(db, 1000);
            execute("PRAGMA cache_size=-512");
            execute("PRAGMA temp_store=FILE");
            execute("PRAGMA synchronous=FULL");
            // The log needs shared memory, which network folders do not offer.
            bool log = false;
            if (!onNetwork(path)) { Statement mode(api, db, "PRAGMA journal_mode=WAL"); log = mode.next() == ROW && mode.text(0) == L"wal"; }
            if (!log) execute("PRAGMA journal_mode=TRUNCATE");
            long long schema = 0;
            { Statement version(api, db, "PRAGMA user_version"); version.next(); schema = version.integer(0); }
            if (schema > currentSchema) throw std::runtime_error("This task database belongs to a newer Perch version. Update Perch to open it.");
            // Every upgrade leaves a copy that the previous version can still open.
            if (schema > 0 && schema < currentSchema && storedSchema(path))
                copyTo(path + L".v" + std::to_wstring(schema) + L"-backup");
            if (schema == 0) {
                execute("BEGIN IMMEDIATE");
                try {
                    execute("CREATE TABLE IF NOT EXISTS tasks (id INTEGER PRIMARY KEY AUTOINCREMENT,title TEXT NOT NULL CHECK(length(title) BETWEEN 1 AND 240),completed INTEGER NOT NULL DEFAULT 0 CHECK(completed IN (0,1)),starred INTEGER NOT NULL DEFAULT 0 CHECK(starred IN (0,1)),created_at INTEGER NOT NULL,updated_at INTEGER NOT NULL)");
                    execute("CREATE INDEX IF NOT EXISTS tasks_order ON tasks(completed,starred DESC,id DESC)");
                    execute("PRAGMA user_version=1");
                    execute("COMMIT");
                } catch (...) { execute("ROLLBACK"); throw; }
            }
            if (schema < 2) {
                execute("BEGIN IMMEDIATE");
                try {
                    execute("ALTER TABLE tasks ADD COLUMN due_at INTEGER NOT NULL DEFAULT 0 CHECK(due_at BETWEEN 0 AND 32503679999)");
                    execute("ALTER TABLE tasks ADD COLUMN reminder_minutes INTEGER NOT NULL DEFAULT -1 CHECK(reminder_minutes IN (-1,0,5,15,30,60,1440))");
                    execute("ALTER TABLE tasks ADD COLUMN reminder_delivered_at INTEGER NOT NULL DEFAULT 0");
                    execute("CREATE INDEX tasks_reminders ON tasks(due_at-reminder_minutes*60,id) WHERE completed=0 AND due_at>0 AND reminder_minutes>=0 AND reminder_delivered_at=0");
                    execute("PRAGMA user_version=2");
                    execute("COMMIT");
                } catch (...) { execute("ROLLBACK"); throw; }
            }
            if (schema < 3) {
                execute("BEGIN IMMEDIATE");
                try {
                    execute("CREATE TABLE calendar_metadata(id INTEGER PRIMARY KEY CHECK(id=1),database_id TEXT NOT NULL,client_id TEXT NOT NULL DEFAULT '',client_secret TEXT NOT NULL DEFAULT '',active_subject TEXT NOT NULL DEFAULT '')");
                    execute("INSERT INTO calendar_metadata(id,database_id) VALUES(1,lower(hex(randomblob(16))))");
                    execute("CREATE TABLE calendar_connections(subject TEXT PRIMARY KEY,email TEXT NOT NULL,calendar_id TEXT NOT NULL,enabled INTEGER NOT NULL DEFAULT 0,blocked INTEGER NOT NULL DEFAULT 0,seed_cursor INTEGER NOT NULL DEFAULT 0,seed_complete INTEGER NOT NULL DEFAULT 0,error TEXT NOT NULL DEFAULT '')");
                    execute("CREATE TABLE calendar_sync(subject TEXT NOT NULL,task_id INTEGER NOT NULL,revision INTEGER NOT NULL DEFAULT 1,ack_revision INTEGER NOT NULL DEFAULT 0,event_id TEXT NOT NULL DEFAULT '',etag TEXT NOT NULL DEFAULT '',remote_known INTEGER NOT NULL DEFAULT 0,attempts INTEGER NOT NULL DEFAULT 0,retry_at INTEGER NOT NULL DEFAULT 0,paused INTEGER NOT NULL DEFAULT 0,status TEXT NOT NULL DEFAULT 'Pending',PRIMARY KEY(subject,task_id))");
                    execute("CREATE INDEX calendar_ready ON calendar_sync(subject,paused,retry_at) WHERE revision>ack_revision");
                    // SQLite triggers run inside the task statement's transaction, including Undo.
                    const std::string enqueue = "INSERT OR IGNORE INTO calendar_sync(subject,task_id) SELECT subject,NEW.id FROM calendar_connections WHERE enabled=1 AND NEW.completed=0 AND NEW.due_at>0 AND NEW.reminder_minutes>=0;";
                    execute("CREATE TRIGGER calendar_task_add AFTER INSERT ON tasks BEGIN UPDATE calendar_sync SET revision=revision+1,attempts=0,retry_at=0,paused=0,status='Pending' WHERE task_id=NEW.id;" + enqueue + "END");
                    execute("CREATE TRIGGER calendar_task_edit AFTER UPDATE ON tasks WHEN OLD.title!=NEW.title OR OLD.completed!=NEW.completed OR OLD.due_at!=NEW.due_at OR OLD.reminder_minutes!=NEW.reminder_minutes BEGIN UPDATE calendar_sync SET revision=revision+1,attempts=0,retry_at=0,paused=0,status='Pending' WHERE task_id=NEW.id;" + enqueue + "END");
                    execute("CREATE TRIGGER calendar_task_remove AFTER DELETE ON tasks BEGIN UPDATE calendar_sync SET revision=revision+1,attempts=0,retry_at=0,paused=0,status='Pending' WHERE task_id=OLD.id;END");
                    execute("PRAGMA user_version=3");
                    execute("COMMIT");
                } catch (...) { execute("ROLLBACK"); throw; }
            }
            if (schema < 4) {
                execute("BEGIN IMMEDIATE");
                try {
                    execute("ALTER TABLE tasks ADD COLUMN snooze_until INTEGER NOT NULL DEFAULT 0");
                    execute("ALTER TABLE tasks ADD COLUMN repeat_rule INTEGER NOT NULL DEFAULT 0 CHECK(repeat_rule BETWEEN 0 AND 4)");
                    execute("CREATE INDEX tasks_due ON tasks(due_at,id) WHERE completed=0 AND due_at>0");
                    execute("CREATE TABLE focus_days(day TEXT PRIMARY KEY,sessions INTEGER NOT NULL DEFAULT 0,minutes INTEGER NOT NULL DEFAULT 0)");
                    execute("PRAGMA user_version=4");
                    execute("COMMIT");
                } catch (...) { execute("ROLLBACK"); throw; }
            }
            if (log) {
                upkeep.reset(new Upkeep(api, db, path, dailyCopies));
                if (upkeep->running()) execute("PRAGMA synchronous=NORMAL");
            }
        } catch (...) { upkeep.reset(); api.close(db); db = nullptr; throw; }
    }
    ~Impl() { upkeep.reset(); if (db) api.close(db); }
    void copyTo(const std::wstring& destination) {
        { Statement fold(api, db, "PRAGMA wal_checkpoint(TRUNCATE)");
          if (fold.next() == ROW && fold.integer(0)) throw std::runtime_error("Your tasks are busy. Try the backup again in a moment."); }
        // The reserved lock keeps every writer out while the main file is copied.
        execute("BEGIN IMMEDIATE");
        BOOL copied = CopyFileW(path.c_str(), destination.c_str(), FALSE);
        execute("COMMIT");
        if (!copied) throw std::runtime_error("Could not write the backup copy. Check free space and folder permissions.");
    }
    void execute(const std::string& sql) {
        Statement statement(api, db, sql);
        while (statement.next() == ROW) {}
    }
};
SqliteRepository::SqliteRepository(const std::wstring& path, bool dailyCopies) : impl_(new Impl(path, dailyCopies)) {}
void SqliteRepository::dailyBackup(const std::wstring& path, const std::wstring& folder, const std::wstring& today) {
    std::wstring day = today;
    if (day.empty()) {
        SYSTEMTIME now{}; GetLocalTime(&now); wchar_t text[16]{};
        swprintf_s(text, L"%04u-%02u-%02u", now.wYear, now.wMonth, now.wDay); day = text;
    }
    std::wstring target = folder + L"\\tasks-" + day + L".db", partial = target + L".partial";
    if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) return;
    Api api; Connection source(api, path);
    // An empty list is not worth replacing a good copy for, and neither is a damaged one.
    if (source.value("SELECT EXISTS(SELECT 1 FROM tasks)") != L"1" || source.value("PRAGMA quick_check(1)") != L"ok") return;
    ensureDirectory(folder); DeleteFileW(partial.c_str());
    try {
        Connection copy(api, partial);
        sqlite3_backup* job = api.backupInit(copy.db, "main", source.db, "main");
        int result = job ? api.backupStep(job, -1) : -1;
        if (job) api.backupFinish(job);
        if (result != DONE) throw std::runtime_error("Could not write the daily copy.");
        copy.value("PRAGMA journal_mode=DELETE");
    } catch (...) { DeleteFileW(partial.c_str()); throw; }
    if (!MoveFileExW(partial.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) { DeleteFileW(partial.c_str()); return; }
    auto names = dailyBackups(folder);
    for (std::size_t i = 7; i < names.size(); ++i) DeleteFileW((folder + L"\\" + names[i]).c_str());
}
bool SqliteRepository::damaged(const std::wstring& path) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return false;
    Api api; sqlite3* db = nullptr; bool bad = false;
    auto corrupt = [](int code) { return (code & 0xff) == 11 || (code & 0xff) == 26; };
    int code = api.open16(path.c_str(), &db); bad = corrupt(code);
    if (code == OK) {
        api.busyTimeout(db, 1000); sqlite3_stmt* check = nullptr;
        code = api.prepare(db, "PRAGMA quick_check(1)", -1, &check, nullptr); bad = corrupt(code);
        if (code == OK) {
            code = api.step(check); bad = corrupt(code);
            if (code == ROW) {
                auto text = static_cast<const wchar_t*>(api.columnText16(check, 0));
                // Other messages, such as a failed CHECK rule, still leave readable tasks.
                bad = text && std::wstring(text) != L"ok" && std::wstring(text).find(L"constraint") == std::wstring::npos;
            }
        }
        if (check) api.finalize(check);
    }
    if (db) api.close(db);
    return bad;
}
std::wstring SqliteRepository::newestBackup(const std::wstring& folder) {
    for (const auto& name : dailyBackups(folder)) if (!damaged(folder + L"\\" + name)) return folder + L"\\" + name;
    return {};
}
std::wstring SqliteRepository::restoreBackup(const std::wstring& path, const std::wstring& backup) {
    SYSTEMTIME now{}; GetLocalTime(&now); wchar_t stamp[40]{};
    swprintf_s(stamp, L".damaged-%04u%02u%02u-%02u%02u%02u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
    std::wstring kept = path + stamp, fresh = path + L".restoring";
    if (!CopyFileW(backup.c_str(), fresh.c_str(), FALSE)) throw std::runtime_error("Could not copy the backup. Nothing was changed.");
    if (!MoveFileExW(path.c_str(), kept.c_str(), 0)) { DeleteFileW(fresh.c_str()); throw std::runtime_error("Could not set the damaged file aside. Nothing was changed."); }
    // Leftovers of the damaged database must never be applied to the restored one.
    for (const wchar_t* suffix : {L"-wal", L"-journal"}) MoveFileExW((path + suffix).c_str(), (kept + suffix).c_str(), 0);
    DeleteFileW((path + L"-shm").c_str());
    if (!MoveFileExW(fresh.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) throw std::runtime_error("Could not finish restoring. Your files are still in the data folder.");
    return kept;
}
SqliteRepository::~SqliteRepository() = default;
Task SqliteRepository::insert(const NewTask& task) {
    validateSchedule(task.dueAt, task.reminderMinutes); validateRepeat(task.dueAt, task.repeat);
    Statement statement(impl_->api, impl_->db, "INSERT INTO tasks(title,created_at,updated_at,due_at,reminder_minutes,starred,repeat_rule) VALUES(?1,?2,?2,?3,?4,?5,?6)");
    statement.text(1, validatedTitle(task.title)); statement.integer(2, static_cast<long long>(std::time(nullptr)));
    statement.integer(3, task.dueAt); statement.integer(4, task.reminderMinutes);
    statement.integer(5, task.starred); statement.integer(6, task.repeat); statement.next();
    return get(impl_->api.lastId(impl_->db));
}
Task SqliteRepository::get(TaskId id) {
    Statement statement(impl_->api, impl_->db, std::string("SELECT ") + fields + " FROM tasks WHERE id=?1");
    statement.integer(1, id);
    if (statement.next() != ROW) throw std::runtime_error("This task no longer exists. Refresh the list and try again.");
    return statement.task();
}
void SqliteRepository::update(const Task& task) {
    validateSchedule(task.dueAt, task.reminderMinutes); validateRepeat(task.dueAt, task.repeat);
    Statement statement(impl_->api, impl_->db, "UPDATE tasks SET title=?1,completed=?2,starred=?3,updated_at=?4,reminder_delivered_at=CASE WHEN due_at=?6 AND reminder_minutes=?7 THEN reminder_delivered_at ELSE ?9 END,snooze_until=CASE WHEN due_at=?6 AND reminder_minutes=?7 THEN snooze_until ELSE ?10 END,due_at=?6,reminder_minutes=?7,repeat_rule=?8 WHERE id=?5");
    statement.text(1, validatedTitle(task.title)); statement.integer(2, task.completed); statement.integer(3, task.starred);
    statement.integer(4, static_cast<long long>(std::time(nullptr))); statement.integer(5, task.id);
    statement.integer(6, task.dueAt); statement.integer(7, task.reminderMinutes); statement.integer(8, task.repeat);
    statement.integer(9, task.reminderDeliveredAt); statement.integer(10, task.snoozeUntil); statement.next();
    if (!impl_->api.changes(impl_->db)) throw std::runtime_error("This task no longer exists.");
}
void SqliteRepository::remove(TaskId id) {
    Statement statement(impl_->api, impl_->db, "DELETE FROM tasks WHERE id=?1");
    statement.integer(1, id); statement.next();
    if (!impl_->api.changes(impl_->db)) throw std::runtime_error("This task no longer exists.");
}
void SqliteRepository::restore(const Task& task) {
    validateSchedule(task.dueAt, task.reminderMinutes);
    Statement statement(impl_->api, impl_->db, "INSERT INTO tasks(id,title,completed,starred,created_at,updated_at,due_at,reminder_minutes,reminder_delivered_at,snooze_until,repeat_rule) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11)");
    statement.integer(1, task.id); statement.text(2, validatedTitle(task.title)); statement.integer(3, task.completed);
    statement.integer(4, task.starred); statement.integer(5, task.createdAt); statement.integer(6, task.updatedAt);
    statement.integer(7, task.dueAt); statement.integer(8, task.reminderMinutes); statement.integer(9, task.reminderDeliveredAt);
    statement.integer(10, task.snoozeUntil); statement.integer(11, task.repeat); statement.next();
}
int SqliteRepository::count(const Query& query) {
    Statement statement(impl_->api, impl_->db, "SELECT count(*) FROM tasks" + conditions(query));
    bindSearch(statement, query); statement.next();
    long long total = statement.integer(0);
    if (total > std::numeric_limits<int>::max()) throw std::runtime_error("This list is too large to display.");
    return static_cast<int>(total);
}
Counts SqliteRepository::counts(std::int64_t dayEnd) {
    Statement statement(impl_->api, impl_->db, "SELECT count(*),coalesce(sum(completed=0),0),coalesce(sum(starred=1 AND completed=0),0),coalesce(sum(completed=1),0),coalesce(sum(completed=0 AND due_at>0 AND due_at<?1),0),coalesce(sum(completed=0 AND due_at>0 AND due_at>=?1),0) FROM tasks");
    statement.integer(1, dayEnd); statement.next();
    return {static_cast<int>(statement.integer(0)), static_cast<int>(statement.integer(1)), static_cast<int>(statement.integer(2)), static_cast<int>(statement.integer(3)), static_cast<int>(statement.integer(4)), static_cast<int>(statement.integer(5))};
}
std::vector<Task> SqliteRepository::page(const Query& query, int offset, int limit) {
    if (offset < 0 || limit < 1 || limit > 256) throw std::invalid_argument("Invalid task page size.");
    bool dated = query.filter == Filter::Today || query.filter == Filter::Upcoming;
    Statement statement(impl_->api, impl_->db, std::string("SELECT ") + fields + " FROM tasks" + conditions(query) + " ORDER BY " + (dated ? "due_at,id" : "completed ASC,starred DESC,id DESC") + " LIMIT ?2 OFFSET ?3");
    bindSearch(statement, query); statement.integer(2, limit); statement.integer(3, offset);
    std::vector<Task> output;
    output.reserve(limit);
    while (statement.next() == ROW) output.push_back(statement.task());
    return output;
}
std::int64_t SqliteRepository::nextReminderAt() {
    Statement statement(impl_->api, impl_->db, std::string("SELECT coalesce(min(") + reminderAt + "),0)" + pendingReminders);
    statement.next(); return statement.integer(0);
}
std::vector<Task> SqliteRepository::dueReminders(std::int64_t now, int limit) {
    if (limit < 1 || limit > 256) throw std::invalid_argument("Invalid reminder batch size.");
    Statement statement(impl_->api, impl_->db, std::string("SELECT ") + fields + pendingReminders + " AND " + reminderAt + "<=?1 ORDER BY " + reminderAt + ",id LIMIT ?2");
    statement.integer(1, now); statement.integer(2, limit);
    std::vector<Task> tasks;
    while (statement.next() == ROW) tasks.push_back(statement.task());
    return tasks;
}
void SqliteRepository::markReminderDelivered(const Task& task, std::int64_t now) {
    Statement statement(impl_->api, impl_->db, "UPDATE tasks SET reminder_delivered_at=?1,snooze_until=0 WHERE id=?2 AND due_at=?3 AND reminder_minutes=?4 AND reminder_delivered_at=0 AND completed=0");
    statement.integer(1, now); statement.integer(2, task.id); statement.integer(3, task.dueAt); statement.integer(4, task.reminderMinutes); statement.next();
}
void SqliteRepository::snooze(const Task& task, std::int64_t until) {
    Statement statement(impl_->api, impl_->db, "UPDATE tasks SET snooze_until=?1,reminder_delivered_at=0 WHERE id=?2 AND due_at=?3 AND reminder_minutes=?4 AND completed=0");
    statement.integer(1, until); statement.integer(2, task.id); statement.integer(3, task.dueAt); statement.integer(4, task.reminderMinutes); statement.next();
}
Task SqliteRepository::nextDue(std::int64_t now) {
    Statement statement(impl_->api, impl_->db, std::string("SELECT ") + fields + " FROM tasks WHERE completed=0 AND due_at>0 AND due_at>?1 ORDER BY due_at,id LIMIT 1");
    statement.integer(1, now);
    return statement.next() == ROW ? statement.task() : Task{};
}
TaskId SqliteRepository::findDuplicate(const std::wstring& title, std::int64_t dueAt) {
    Statement statement(impl_->api, impl_->db, "SELECT id FROM tasks WHERE completed=0 AND due_at=?2 AND title=?1 COLLATE NOCASE ORDER BY id DESC LIMIT 1");
    statement.text(1, title); statement.integer(2, dueAt);
    return statement.next() == ROW ? statement.integer(0) : 0;
}
int SqliteRepository::position(const Task& task) {
    Statement statement(impl_->api, impl_->db, "SELECT count(*) FROM tasks WHERE completed<?1 OR (completed=?1 AND (starred>?2 OR (starred=?2 AND id>?3)))");
    statement.integer(1, task.completed); statement.integer(2, task.starred); statement.integer(3, task.id); statement.next();
    return static_cast<int>(statement.integer(0));
}
FocusDay SqliteRepository::focusDay(const std::wstring& day) {
    Statement statement(impl_->api, impl_->db, "SELECT sessions,minutes FROM focus_days WHERE day=?1");
    statement.text(1, day);
    FocusDay value;
    if (statement.next() == ROW) { value.sessions = static_cast<int>(statement.integer(0)); value.minutes = static_cast<int>(statement.integer(1)); }
    return value;
}
void SqliteRepository::creditFocus(const std::wstring& day, int minutes) {
    impl_->execute("BEGIN IMMEDIATE");
    try {
        { Statement create(impl_->api, impl_->db, "INSERT OR IGNORE INTO focus_days(day) VALUES(?1)"); create.text(1, day); create.next(); }
        { Statement add(impl_->api, impl_->db, "UPDATE focus_days SET sessions=sessions+1,minutes=minutes+?2 WHERE day=?1"); add.text(1, day); add.integer(2, minutes); add.next(); }
        impl_->execute("COMMIT");
    } catch (...) { impl_->execute("ROLLBACK"); throw; }
}
void SqliteRepository::backup(const std::wstring& destination) {
    auto full = [](const std::wstring& name) {
        std::vector<wchar_t> buffer(32768);
        DWORD size = GetFullPathNameW(name.c_str(), static_cast<DWORD>(buffer.size()), buffer.data(), nullptr);
        return std::wstring(buffer.data(), size);
    };
    if (!lstrcmpiW(full(impl_->path).c_str(), full(destination).c_str())) throw std::invalid_argument("Choose a different file. That one is your open task database.");
    impl_->copyTo(destination);
}
int SqliteRepository::importTasks(const std::wstring& source) {
    unsigned schema = storedSchema(source);
    if (schema < 2) throw std::runtime_error("This file is not a Perch or Tandone task database.");
    if (schema > currentSchema) throw std::runtime_error("This database belongs to a newer Perch version. Update Perch first.");
    { Statement attach(impl_->api, impl_->db, "ATTACH DATABASE ?1 AS source"); attach.text(1, source); attach.next(); }
    int added = 0;
    try {
        std::string extra = schema >= 4 ? ",repeat_rule" : "";
        impl_->execute("INSERT INTO main.tasks(title,completed,starred,created_at,updated_at,due_at,reminder_minutes,reminder_delivered_at" + extra + ")"
            " SELECT title,completed,starred,created_at,updated_at,due_at,reminder_minutes,reminder_delivered_at" + extra + " FROM source.tasks AS s"
            " WHERE NOT EXISTS(SELECT 1 FROM main.tasks AS m WHERE m.created_at=s.created_at AND m.title=s.title) ORDER BY s.id");
        added = impl_->api.changes(impl_->db);
    } catch (...) { impl_->execute("DETACH DATABASE source"); throw; }
    impl_->execute("DETACH DATABASE source");
    return added;
}
std::string SqliteRepository::exportCsv() {
    static const char* repeats[] = {"", "Daily", "Weekdays", "Weekly", "Monthly"};
    std::string csv = "\xEF\xBB\xBFTitle,Completed,Important,Due (local),Reminder (minutes before),Repeat,Created (local)\r\n";
    Statement statement(impl_->api, impl_->db, std::string("SELECT ") + fields + " FROM tasks ORDER BY completed,starred DESC,id DESC");
    while (statement.next() == ROW) {
        Task task = statement.task();
        csv += csvField(task.title) + (task.completed ? ",yes," : ",no,") + (task.starred ? "yes," : "no,");
        csv += (task.dueAt ? utf8(formattedTaskTime(task.dueAt)) : "") + ",";
        csv += (task.reminderMinutes >= 0 ? std::to_string(task.reminderMinutes) : "") + "," + repeats[task.repeat] + "," + utf8(formattedTaskTime(task.createdAt)) + "\r\n";
    }
    return csv;
}
CalendarConfig SqliteRepository::calendarConfig() {
    Statement s(impl_->api,impl_->db,"SELECT database_id,client_id,client_secret,active_subject FROM calendar_metadata WHERE id=1");
    if(s.next()!=ROW) throw std::runtime_error("Calendar metadata is missing.");
    return {s.text(0),s.text(1),s.text(2),s.text(3)};
}
void SqliteRepository::setCalendarClient(const std::wstring& id,const std::wstring& secret) {
    if(id.empty() || id.size()>512 || secret.size()>1024) throw std::invalid_argument("Choose a valid Google Desktop OAuth client file.");
    auto config=calendarConfig();
    if(!config.clientId.empty() && config.clientId!=id) {
        Statement count(impl_->api,impl_->db,"SELECT count(*) FROM calendar_connections");count.next();
        if(count.integer(0)) throw std::runtime_error("This database is already linked to another OAuth client. Keep the original client to retain access to its calendars.");
    }
    Statement s(impl_->api,impl_->db,"UPDATE calendar_metadata SET client_id=?1,client_secret=?2 WHERE id=1");
    s.text(1,id);s.text(2,secret);s.next();
}
CalendarConnection SqliteRepository::calendarConnection() {
    Statement s(impl_->api,impl_->db,"SELECT subject,email,calendar_id,enabled,blocked,seed_cursor,seed_complete,error FROM calendar_connections WHERE subject=(SELECT active_subject FROM calendar_metadata WHERE id=1)");
    CalendarConnection c;
    if(s.next()==ROW) {
        c.subject=s.text(0);c.email=s.text(1);c.calendarId=s.text(2);c.enabled=s.integer(3)!=0;
        c.blocked=s.integer(4)!=0;c.seedCursor=s.integer(5);c.seedComplete=s.integer(6)!=0;c.error=s.text(7);
    }
    return c;
}
void SqliteRepository::connectCalendar(const CalendarConnection& c) {
    if(c.subject.empty() || c.calendarId.empty()) throw std::invalid_argument("Google did not return a valid calendar connection.");
    impl_->execute("BEGIN IMMEDIATE");
    try {
        impl_->execute("UPDATE calendar_connections SET enabled=0");
        Statement create(impl_->api,impl_->db,"INSERT OR IGNORE INTO calendar_connections(subject,email,calendar_id) VALUES(?1,?2,?3)");
        create.text(1,c.subject);create.text(2,c.email);create.text(3,c.calendarId);create.next();
        Statement existing(impl_->api,impl_->db,"SELECT calendar_id FROM calendar_connections WHERE subject=?1");
        existing.text(1,c.subject);existing.next();
        if(existing.text(0)!=c.calendarId) throw std::runtime_error("This account's saved Perch calendar changed. Restore the original calendar before reconnecting.");
        Statement update(impl_->api,impl_->db,"UPDATE calendar_connections SET email=?2,blocked=0,error='' WHERE subject=?1");
        update.text(1,c.subject);update.text(2,c.email);update.next();
        Statement active(impl_->api,impl_->db,"UPDATE calendar_metadata SET active_subject=?1 WHERE id=1");active.text(1,c.subject);active.next();
        impl_->execute("COMMIT");
    } catch(...) {impl_->execute("ROLLBACK");throw;}
}
void SqliteRepository::enableCalendar(bool enabled) {
    Statement s(impl_->api,impl_->db,"UPDATE calendar_connections SET enabled=?1,seed_cursor=CASE WHEN ?1=1 THEN 0 ELSE seed_cursor END,seed_complete=CASE WHEN ?1=1 THEN 0 ELSE seed_complete END WHERE subject=(SELECT active_subject FROM calendar_metadata WHERE id=1)");
    s.integer(1,enabled);s.next();
}
bool SqliteRepository::seedCalendar(int limit) {
    if(limit<1 || limit>128) throw std::invalid_argument("Invalid calendar seed batch size.");
    auto c=calendarConnection();
    if(!c.enabled || c.seedComplete) return true;
    impl_->execute("BEGIN IMMEDIATE");
    try {
        std::vector<TaskId> ids;
        {
            Statement scan(impl_->api,impl_->db,"SELECT id FROM tasks WHERE id>?1 ORDER BY id LIMIT ?2");
            scan.integer(1,c.seedCursor);scan.integer(2,limit);
            while(scan.next()==ROW) ids.push_back(scan.integer(0));
        }
        for(TaskId id:ids) {
            Statement s(impl_->api,impl_->db,"INSERT OR IGNORE INTO calendar_sync(subject,task_id) SELECT ?1,id FROM tasks WHERE id=?2 AND completed=0 AND due_at>0 AND reminder_minutes>=0");
            s.text(1,c.subject);s.integer(2,id);s.next();
        }
        bool done=static_cast<int>(ids.size())<limit;
        Statement update(impl_->api,impl_->db,"UPDATE calendar_connections SET seed_cursor=?2,seed_complete=?3 WHERE subject=?1");
        update.text(1,c.subject);update.integer(2,ids.empty()?c.seedCursor:ids.back());update.integer(3,done);update.next();
        impl_->execute("COMMIT");return done;
    } catch(...) {impl_->execute("ROLLBACK");throw;}
}
bool SqliteRepository::nextCalendarWork(std::int64_t now,CalendarWork& work) {
    auto c=calendarConnection();
    if(!c.enabled || c.blocked) return false;
    {
        // A transient connection failure backs off the whole account. Trying
        // every other queued task while offline would create a retry storm.
        Statement cooldown(impl_->api,impl_->db,"SELECT max(retry_at) FROM calendar_sync WHERE subject=?1 AND revision>ack_revision AND paused=0");
        cooldown.text(1,c.subject);cooldown.next();if(cooldown.integer(0)>now)return false;
    }
    auto config=calendarConfig();
    for(int skipped=0;skipped<16;++skipped) {
        CalendarWork next; next.subject=c.subject;next.calendarId=c.calendarId;next.databaseId=config.databaseId;
        {
            Statement s(impl_->api,impl_->db,"SELECT task_id,revision,event_id,etag,remote_known,attempts FROM calendar_sync WHERE subject=?1 AND revision>ack_revision AND paused=0 AND retry_at<=?2 ORDER BY retry_at,task_id LIMIT 1");
            s.text(1,c.subject);s.integer(2,now);
            if(s.next()!=ROW) return false;
            next.task.id=s.integer(0);next.revision=s.integer(1);next.eventId=s.text(2);next.etag=s.text(3);next.remoteKnown=s.integer(4)!=0;next.attempts=static_cast<int>(s.integer(5));
        }
        {
            Statement s(impl_->api,impl_->db,std::string("SELECT ")+fields+" FROM tasks WHERE id=?1");s.integer(1,next.task.id);
            if(s.next()==ROW) {next.task=s.task();next.taskExists=true;}
        }
        auto action=calendarAction(next,now);
        if(action==CalendarAction::Skip) {
            Statement s(impl_->api,impl_->db,"UPDATE calendar_sync SET ack_revision=revision,status=?3,attempts=0,retry_at=0 WHERE subject=?1 AND task_id=?2");
            s.text(1,c.subject);s.integer(2,next.task.id);s.text(3,calendarSkipReason(next,now));s.next();continue;
        }
        if(action==CalendarAction::Publish && next.eventId.empty()) {
            Statement allocate(impl_->api,impl_->db,"UPDATE calendar_sync SET event_id=lower(hex(randomblob(16))),remote_known=0 WHERE subject=?1 AND task_id=?2");
            allocate.text(1,c.subject);allocate.integer(2,next.task.id);allocate.next();
            Statement read(impl_->api,impl_->db,"SELECT event_id FROM calendar_sync WHERE subject=?1 AND task_id=?2");
            read.text(1,c.subject);read.integer(2,next.task.id);read.next();next.eventId=read.text(0);
        }
        work=std::move(next);return true;
    }
    return false;
}
void SqliteRepository::finishCalendarWork(const CalendarWork& w,const CalendarResult& r,std::int64_t now) {
    using K=CalendarResult::Kind;
    if(r.kind==K::Published || r.kind==K::Removed) {
        Statement s(impl_->api,impl_->db,"UPDATE calendar_sync SET event_id=CASE WHEN ?5=1 THEN event_id ELSE '' END,remote_known=?5,etag=?6,ack_revision=CASE WHEN revision=?3 THEN ?3 ELSE ack_revision END,status=CASE WHEN revision=?3 THEN ?7 ELSE 'Pending' END,attempts=0,retry_at=0,paused=0 WHERE subject=?1 AND task_id=?2 AND event_id=?4");
        s.text(1,w.subject);s.integer(2,w.task.id);s.integer(3,w.revision);s.text(4,w.eventId);
        s.integer(5,r.kind==K::Published);s.text(6,r.etag);s.text(7,r.kind==K::Published?L"Synced":calendarSkipReason(w,now));s.next();
        return;
    }
    if(r.kind==K::Reconnect) {
        Statement s(impl_->api,impl_->db,"UPDATE calendar_connections SET blocked=1,error=?2 WHERE subject=?1");
        s.text(1,w.subject);s.text(2,r.message);s.next();return;
    }
    bool retry=r.kind==K::Retry;
    Statement s(impl_->api,impl_->db,"UPDATE calendar_sync SET attempts=attempts+1,retry_at=?5,paused=?6,status=?7,event_id=CASE WHEN ?8=1 THEN '' ELSE event_id END,etag=CASE WHEN ?8=1 THEN '' ELSE etag END,remote_known=CASE WHEN ?8=1 THEN 0 ELSE remote_known END WHERE subject=?1 AND task_id=?2 AND revision=?3 AND event_id=?4");
    s.text(1,w.subject);s.integer(2,w.task.id);s.integer(3,w.revision);s.text(4,w.eventId);
    s.integer(5,retry?now+std::max(r.retryAfter,calendarRetrySeconds(w.attempts,GetTickCount())):0);
    s.integer(6,!retry);s.text(7,r.message.empty()?L"Needs attention":r.message);s.integer(8,r.kind==K::Missing);s.next();
}
std::int64_t SqliteRepository::nextCalendarAttempt() {
    auto c=calendarConnection();if(!c.enabled || c.blocked) return 0;
    {
        Statement cooldown(impl_->api,impl_->db,"SELECT max(retry_at) FROM calendar_sync WHERE subject=?1 AND revision>ack_revision AND paused=0");
        cooldown.text(1,c.subject);cooldown.next();auto next=cooldown.integer(0);
        FILETIME ft{};GetSystemTimeAsFileTime(&ft);ULARGE_INTEGER ticks{};ticks.LowPart=ft.dwLowDateTime;ticks.HighPart=ft.dwHighDateTime;
        auto now=static_cast<std::int64_t>(ticks.QuadPart/10000000ULL)-11644473600LL;
        if(next>now)return next;
    }
    if(!c.seedComplete) return 1;
    Statement s(impl_->api,impl_->db,"SELECT min(max(1,retry_at)) FROM calendar_sync WHERE subject=?1 AND revision>ack_revision AND paused=0");s.text(1,c.subject);s.next();return s.integer(0);
}
void SqliteRepository::retryCalendar() {
    Statement s(impl_->api,impl_->db,"UPDATE calendar_sync SET paused=0,retry_at=0,attempts=0,status='Pending' WHERE subject=(SELECT active_subject FROM calendar_metadata WHERE id=1) AND revision>ack_revision");s.next();
}
std::wstring SqliteRepository::calendarTaskStatus(TaskId id) {
    Statement s(impl_->api,impl_->db,"SELECT status FROM calendar_sync WHERE subject=(SELECT active_subject FROM calendar_metadata WHERE id=1) AND task_id=?1");s.integer(1,id);return s.next()==ROW?s.text(0):L"";
}
int SqliteRepository::calendarPendingCount() {
    Statement s(impl_->api,impl_->db,"SELECT count(*) FROM calendar_sync WHERE subject=(SELECT active_subject FROM calendar_metadata WHERE id=1) AND revision>ack_revision");s.next();return static_cast<int>(s.integer(0));
}
int SqliteRepository::calendarEligibleCount(std::int64_t now) {
    Statement s(impl_->api,impl_->db,"SELECT count(*) FROM tasks WHERE completed=0 AND due_at>0 AND reminder_minutes>=0 AND due_at-reminder_minutes*60>?1");
    s.integer(1,now);s.next();return static_cast<int>(s.integer(0));
}
std::wstring SqliteRepository::calendarAttentionSummary() {
    Statement s(impl_->api,impl_->db,"SELECT task_id,status FROM calendar_sync WHERE subject=(SELECT active_subject FROM calendar_metadata WHERE id=1) AND revision>ack_revision AND (paused=1 OR attempts>0) ORDER BY paused DESC,task_id LIMIT 1");
    if(s.next()!=ROW)return {};
    return L"Task #"+number(s.integer(0))+L": "+s.text(1);
}
}
