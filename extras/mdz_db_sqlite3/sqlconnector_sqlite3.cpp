#include "sqlconnector_sqlite3.h"
#include <mdz_mem_vars/a_string.h>
#include <unistd.h>

using namespace Mantids::Database;

SQLConnector_SQLite3::SQLConnector_SQLite3()
{
    ppDb = nullptr;
    rc = SQLITE_OK;
}

SQLConnector_SQLite3::~SQLConnector_SQLite3()
{
    finalizeQueries();
    if (ppDb)
    {
        sqlite3_close(ppDb);
    }
}

bool SQLConnector_SQLite3::connectInMemory()
{
    return connect(":memory:");
}

bool SQLConnector_SQLite3::isOpen()
{
    return ppDb != nullptr && !rc;
}

bool SQLConnector_SQLite3::dbTableExist(const std::string &table)
{
    // Select Query:
    std::shared_ptr<SQLConnector::QueryInstance> i = qSelect("select sql from sqlite_master where tbl_name=:tbl;",
                                                               {{":tbl",new Memory::Abstract::STRING(table)}},
                                                               {}
                                                               );

    if (i->getResultsOK())
    {
        return i->query->step();
    }
    else
    {
        return false;
    }
}

void SQLConnector_SQLite3::putDatabaseConnectorIntoQuery(Query_SQLite3 *query)
{
    query->sqlite3SetDatabaseConnector(ppDb);
}

bool SQLConnector_SQLite3::sqlite3PragmaForeignKeys(bool on)
{
    if (on)
    {
        return query("PRAGMA foreign_keys = ON;");
    }
    else
    {
        return query("PRAGMA foreign_keys = OFF;");
    }
}

bool SQLConnector_SQLite3::sqlite3PragmaJournalMode(const eSqlite3PragmaJournalMode &mode)
{
    std::string sql;
    switch (mode) {
    case SQLITE3_JOURNAL_OFF:
        sql = "PRAGMA journal_mode = OFF;";
        break;
    case SQLITE3_JOURNAL_WAL:
        sql = "PRAGMA journal_mode = WAL;";
        break;
    case SQLITE3_JOURNAL_MEMORY:
        sql = "PRAGMA journal_mode = MEMORY;";
        break;
    case SQLITE3_JOURNAL_PERSIST:
        sql = "PRAGMA journal_mode = PERSIST;";
        break;
    case SQLITE3_JOURNAL_TRUNCATE:
        sql = "PRAGMA journal_mode = TRUNCATE;";
        break;
    case SQLITE3_JOURNAL_DELETE:
        sql = "PRAGMA journal_mode = DELETE;";
        break;
    default:
        return false;
    }
    // journal_mode returns a row even when used to assign the mode.
    auto result = qSelect(sql,{},{});
    return result->getResultsOK() && result->query->step();
}

bool SQLConnector_SQLite3::sqlite3PragmaSynchronous(const eSqlite3PragmaSyncMode &mode)
{
    switch (mode) {
    case SQLITE3_SYNC_OFF:
        return query("PRAGMA synchronous = OFF;");
    case SQLITE3_SYNC_NORMAL:
        return query("PRAGMA synchronous = NORMAL;");
    case SQLITE3_SYNC_FULL:
        return query("PRAGMA synchronous = FULL;");
    case SQLITE3_SYNC_EXTRA:
        return query("PRAGMA synchronous = EXTRA;");
    }
    return false;
}

std::string SQLConnector_SQLite3::getEscaped(const std::string &v)
{
    char * cEscaped = sqlite3_mprintf("%Q", v.c_str());
    std::string sEscaped = cEscaped;
    sqlite3_free(cEscaped);
    return sEscaped;
}

bool SQLConnector_SQLite3::connect0()
{
    if (ppDb)
    {
        if (sqlite3_close(ppDb)!=SQLITE_OK)
        {
            lastSQLError = sqlite3_errmsg(ppDb);
            return false;
        }
        ppDb = nullptr;
    }

    rc = sqlite3_open(dbFilePath.c_str(), &ppDb);
    if (rc)
    {
        lastSQLError = sqlite3_errmsg(ppDb);
        sqlite3_close(ppDb);
        ppDb = nullptr;
        return false;
    }
    sqlite3PragmaForeignKeys();
    return true;
}
