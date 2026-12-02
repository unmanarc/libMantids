#include <mdz_db/sqlconnector.h>
#include <mdz_mem_vars/a_allvars.h>
#ifdef MANTIDS_TEST_sqlite3
#include <mdz_db_sqlite3/sqlconnector_sqlite3.h>
#endif
#ifdef MANTIDS_TEST_pgsql
#include <mdz_db_pgsql/sqlconnector_pgsql.h>
#endif
#ifdef MANTIDS_TEST_mariadb
#include <mdz_db_mariadb/sqlconnector_mariadb.h>
#endif

#include <atomic>
#include <algorithm>
#include <cstdlib>
#include <future>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

using namespace Mantids::Database;
using namespace Mantids::Memory::Abstract;

namespace DatabaseTests {

/** @brief Fail a regression even when assertions are disabled. */
void require(bool result, const std::string &message)
{
    if (!result)
    {
        throw std::runtime_error(message);
    }
}

/** @brief Expose common query helpers without a database dependency. */
class TestQuery : public Query
{
public:
    /** @brief Keep the fake query executable and iterable. */
    bool exec0(const ExecType &, bool) override { return true; }
    /** @brief Report a single non-null column. */
    bool step0() override { isNull.push_back(false); return true; }
    /** @brief Exercise repeated cleanup of query-owned temporary strings. */
    void cleanup()
    {
        createDestroyableStringForInput("temporary");
        clearDestroyableStringsForInput();
        clearDestroyableStringsForInput();
    }
    /** @brief Translate named placeholders with the same helper as the drivers. */
    std::string translate(std::string sql, std::list<std::string> keys, std::vector<std::string> &positions)
    {
        while (replaceFirstKey(sql,keys,positions,"?"))
        {
        }
        return sql;
    }
};

/** @brief Provide a connector that can simulate a failed query factory. */
class TestConnector : public SQLConnector
{
public:
    bool failFactory = false;
    /** @brief Wait for queries before the derived connector disappears. */
    ~TestConnector() override { finalizeQueries(); }
    /** @brief Report the fake connector as open. */
    bool isOpen() override { return true; }
    /** @brief No physical tables exist in the fake connector. */
    bool dbTableExist(const std::string &) override { return false; }
    /** @brief Identify the fake connector. */
    std::string driverName() override { return "TEST"; }
    /** @brief Keep fake values unchanged. */
    std::string getEscaped(const std::string &value) override { return value; }
protected:
    /** @brief Allocate a query unless failure was requested. */
    Query *createQuery0() override { return failFactory ? nullptr : new TestQuery; }
};

/** @brief Count destruction of input values on query creation failure. */
class TrackedString : public STRING
{
public:
    /** @brief Initialize a tracked value. */
    explicit TrackedString(int &count) : STRING("input"), count(count) {}
    /** @brief Record release of the owned input. */
    ~TrackedString() override { count++; }
private:
    int &count;
};

/** @brief Check query factory errors and ownership before binding can happen. */
void factory()
{
    TestConnector connector;
    connector.failFactory = true;
    SQLConnector::eQueryPTRErrors error = SQLConnector::QUERY_READY_OK;
    require(!connector.createQuery(&error),"failed query factory returns null");
    require(error == SQLConnector::QUERY_UNINITIALIZED,"failed query factory initializes error");
    require(!connector.createQuerySharedPTR()->getResultsOK(),"shared factory failure");
    int destroyed = 0;
    connector.qSelect("SELECT :value",{{":value",new TrackedString(destroyed)}},{});
    require(destroyed==1,"failed select releases input values");
    connector.qInsert("SELECT :value",{{":value",new TrackedString(destroyed)}});
    require(destroyed==2,"failed insert releases input values");
    connector.failFactory = false;
    delete connector.createQuery(nullptr);
    {
        auto value = new TrackedString(destroyed);
        connector.qSelect("SELECT :a, :b",{{":a",value},{":b",value}},{});
    }
    require(destroyed==3,"repeated input pointer is released once");
    require(connector.qSelect("SELECT :value",{{":value",nullptr}},{})->error==SQLConnector::QUERY_ERRORBINDINGINPUTVARS,
            "null input binding reports failure");
    require(connector.qInsert("SELECT 1",{}, {nullptr})->error==SQLConnector::QUERY_ERRORBINDINGRESULTVARS,
            "insert honors output bindings");
}

/** @brief Check bounds and temporary storage cleanup. */
void storage()
{
    TestQuery query;
    require(query.step(),"fake row");
    require(!query.getIsNull(0),"non-null column");
    require(query.getIsNull(std::numeric_limits<size_t>::max()),"null index must not overflow");
    query.cleanup();
}

/** @brief Check exact parameter names and SQL regions without placeholders. */
void parameters()
{
    TestQuery query;
    std::vector<std::string> positions;
    const std::string sql = "SELECT ':id', \"a:id\", `:id`, :id2, :id, :id_suffix /* :id */ -- :id\n, :id";
    require(query.translate(sql,{":id",":id2"},positions)==
            "SELECT ':id', \"a:id\", `:id`, ?, ?, :id_suffix /* :id */ -- :id\n, ?",
            "replace only complete placeholders outside quoted SQL and comments");
    require(positions==std::vector<std::string>({":id2",":id",":id"}),"placeholder order");
    positions.clear();
    require(query.translate("SELECT :id",{"",":id"},positions)=="SELECT ?","ignore empty parameter names");
    positions.clear();
    require(query.translate("SELECT ?",{"?"},positions)=="SELECT ?","replacement must terminate");
}

/** @brief Verify lock timeout reports failure and releases owned inputs. */
void locks()
{
    TestConnector connector;
    connector.setMaxQueryLockMilliseconds(20);
    auto first = connector.createQuerySharedPTR();
    require(first->error==SQLConnector::QUERY_READY_OK,"first query lock");
    int destroyed = 0;
    std::thread contender([&connector,&destroyed]() {
        auto second = connector.qSelect("SELECT :value",{{":value",new TrackedString(destroyed)}},{});
        require(second->error==SQLConnector::QUERY_UNABLETOADQUIRELOCK,"query lock timeout");
    });
    contender.join();
    require(destroyed==1,"lock failure releases input values");
    first.reset();
    require(connector.createQuerySharedPTR()->error==SQLConnector::QUERY_READY_OK,"lock usable after timeout");
}

/** @brief Keep the connection alive until queries finish and release their locks. */
void shutdown(SQLConnector *connector)
{
    auto query = connector->qSelect("SELECT 1",{},{});
    require(query->getResultsOK(),"query before connector shutdown");
    std::promise<void> started;
    auto closed = std::async(std::launch::async,[connector,&started]() {
        started.set_value();
        delete connector;
    });
    started.get_future().wait();
    // The query remains owned by this thread, which also owns its database lock.
    require(closed.wait_for(std::chrono::milliseconds(20))==std::future_status::timeout,"connector waits for queries");
    require(query->query->step(),"query remains readable during connector shutdown");
    query.reset();
    closed.get();
}

/** @brief Check numeric widths and the actual filled length of VARCHAR inputs. */
void types(SQLConnector &connector, bool sqlite)
{
    INT8 i8;
    INT16 i16;
    INT32 i32;
    INT64 i64;
    UINT8 u8;
    UINT16 u16;
    UINT32 u32;
    DOUBLE number;
    BOOL boolean;
    STRING text;
    VARCHAR *input = new VARCHAR(32);
    input->fromString("word");
    {
        auto result = connector.qSelect("SELECT :i8,:i16,:i32,:i64,:u8,:u16,:u32,:number,:boolean,:text",
                {{":i8",new INT8(-128)},{":i16",new INT16(-32768)},
                 {":i32",new INT32(std::numeric_limits<int32_t>::min())},
                 {":i64",new INT64(std::numeric_limits<int64_t>::min())},
                 {":u8",new UINT8(255)},{":u16",new UINT16(65535)},
                 {":u32",new UINT32(std::numeric_limits<uint32_t>::max())},
                 {":number",new DOUBLE(1.25)},{":boolean",new BOOL(true)},{":text",input}},
                {&i8,&i16,&i32,&i64,&u8,&u16,&u32,&number,&boolean,&text});
        require(result->getResultsOK() && result->query->step(),"numeric and varchar result: " + result->getErrorString());
        require(i8.getValue()==-128 && i16.getValue()==-32768 && i32.getValue()==std::numeric_limits<int32_t>::min(),"signed integer widths");
        require(i64.getValue()==std::numeric_limits<int64_t>::min(),"signed 64-bit binding");
        require(u8.getValue()==255 && u16.getValue()==65535 && u32.getValue()==std::numeric_limits<uint32_t>::max(),"unsigned integer widths");
        require(number.getValue()==1.25 && boolean.getValue(),"double and boolean binding");
        require(text.getValue()=="word","varchar input excludes unused capacity and terminator");
    }
    if (!sqlite)
    {
        UINT64 value;
        auto result = connector.qSelect("SELECT :value",{{":value",new UINT64(std::numeric_limits<uint64_t>::max())}},{&value});
        require(result->getResultsOK() && result->query->step(),"unsigned 64-bit result");
        require(value.getValue()==std::numeric_limits<uint64_t>::max(),"unsigned 64-bit binding");
    }
    {
        const std::string longText(1024,'x');
        auto result = connector.qSelect("SELECT :text",{{":text",new STRING(longText)}},{&text});
        require(result->getResultsOK() && result->query->step(),"long text result");
        require(text.getValue()==longText,"long text is not truncated");
    }
    {
        auto result = connector.qSelect("SELECT :value",{{":value",new Var}},{&text});
        require(result->getResultsOK() && result->query->step(),"null input result");
        require(result->query->getIsNull(0),"null input is SQL NULL");
    }
}

/** @brief Execute a command and include its database error on failure. */
void command(SQLConnector &connector, const std::string &sql)
{
    auto result = connector.qInsert(sql);
    require(result->getResultsOK(),sql + ": " + result->getErrorString());
}

/** @brief Verify transaction recovery after an error using rollback and savepoints. */
void transactions(SQLConnector &connector)
{
    command(connector,"DROP TABLE IF EXISTS mantids_database_transactions");
    command(connector,"CREATE TABLE mantids_database_transactions (id INTEGER PRIMARY KEY)");
    command(connector,"BEGIN");
    command(connector,"INSERT INTO mantids_database_transactions VALUES (1)");
    command(connector,"ROLLBACK");
    {
        INT64 count;
        auto result = connector.qSelect("SELECT COUNT(*) FROM mantids_database_transactions",{}, {&count});
        require(result->getResultsOK() && result->query->step() && count.getValue()==0,"rollback removes inserted row");
    }
    command(connector,"BEGIN");
    command(connector,"INSERT INTO mantids_database_transactions VALUES (1)");
    command(connector,"SAVEPOINT mantids_savepoint");
    command(connector,"INSERT INTO mantids_database_transactions VALUES (2)");
    {
        auto result = connector.qInsert("INSERT INTO mantids_database_transactions VALUES (:id)",{{":id",new INT32(1)}});
        require(!result->getResultsOK() && !result->getErrorString().empty(),"duplicate key reports transaction error");
    }
    command(connector,"ROLLBACK TO SAVEPOINT mantids_savepoint");
    command(connector,"INSERT INTO mantids_database_transactions VALUES (3)");
    command(connector,"COMMIT");
    {
        INT64 count;
        INT64 sum;
        auto result = connector.qSelect("SELECT COUNT(*),SUM(id) FROM mantids_database_transactions",{}, {&count,&sum});
        require(result->getResultsOK() && result->query->step(),"read committed transaction");
        require(count.getValue()==2 && sum.getValue()==4,"savepoint rollback removes only its own changes");
    }
    command(connector,"DROP TABLE mantids_database_transactions");
}

/** @brief Round-trip all byte values and UTF-8 text through repeated input bindings. */
void largeValues(SQLConnector &connector, bool postgres)
{
    std::string bytes(65536,'\0');
    unsigned int nextByte = 0;
    std::generate(bytes.begin(),bytes.end(),[&nextByte]() {
        return static_cast<char>(nextByte++%256);
    });
    {
        BINARY *input = new BINARY;
        input->fromString(bytes);
        BINARY first;
        BINARY second;
        auto result = connector.qSelect(postgres ? "SELECT :first::bytea,:second::bytea" : "SELECT :first,:second",
                {{":first",input},{":second",input}},{&first,&second});
        require(result->getResultsOK() && result->query->step(),"large binary result: " + result->getErrorString());
        require(first.toString()==bytes && second.toString()==bytes,"all byte values survive repeated binary bindings");
    }
    {
        const std::string text = "Quotes: '\"; slash: \\; newline:\n; UTF-8: caf\xc3\xa9 \xe6\x97\xa5\xe6\x9c\xac \xf0\x9f\x98\x80";
        STRING value;
        auto result = connector.qSelect("SELECT :text",{{":text",new STRING(text)}},{&value});
        require(result->getResultsOK() && result->query->step(),"UTF-8 text result: " + result->getErrorString());
        require(value.getValue()==text,"UTF-8 text round trip");
    }
}

/** @brief Check identifier quoting independently of string-literal escaping. */
void dialectQuoting(SQLConnector &connector, bool postgres)
{
    if (!postgres)
    {
        INT32 first;
        INT32 second;
        auto result = connector.qSelect("SELECT 1 AS `trailing\\`, :id",{{":id",new INT32(7)}},{&first,&second});
        require(result->getResultsOK() && result->query->step(),"MariaDB backslash in quoted identifier: " + result->getErrorString());
        require(first.getValue()==1 && second.getValue()==7,"parameter after backslash identifier");
    }
    else
    {
        STRING literal;
        INT32 value;
        auto result = connector.qSelect("SELECT E'quoted\\\' :id', :id",{{":id",new INT32(7)}},{&literal,&value});
        require(result->getResultsOK() && result->query->step(),"PostgreSQL escaped quote literal: " + result->getErrorString());
        require(literal.getValue()=="quoted' :id" && value.getValue()==7,"escaped literal preserves placeholder text");
    }
}

/** @brief Verify shared SQL behavior using a private table in the test database. */
void rows(SQLConnector &connector, bool sqlite, bool postgres)
{
    command(connector,"DROP TABLE IF EXISTS mantids_database_regressions");
    command(connector,"CREATE TABLE mantids_database_regressions (id INTEGER PRIMARY KEY, value TEXT, payload " +
            std::string(postgres ? "BYTEA" : "BLOB") + ")");
    require(connector.dbTableExist("mantids_database_regressions"),"existing table");
    require(!connector.dbTableExist("mantids_database_regressions_missing"),"missing table");

    for (int id=1; id<=2; id++)
    {
        BINARY *binary = new BINARY;
        binary->fromString(id==1 ? std::string("a\0b",3) : "");
        auto result = connector.qInsert("INSERT INTO mantids_database_regressions (id,value,payload) VALUES (:id,:value,:payload)",
                {{":id",new INT32(id)},{":value",new STRING(id==1 ? "original" : "")},{":payload",binary}});
        require(result->getResultsOK(),"insert: " + result->getErrorString());
        require(result->query->getAffectedRows()==1,"insert affected rows");
    }
    {
        auto result = connector.qInsert("UPDATE mantids_database_regressions SET value=:value WHERE id=:id",
                {{":value",new STRING("updated")},{":id",new INT32(1)}});
        require(result->getResultsOK(),"update: " + result->getErrorString());
        require(result->query->getAffectedRows()==1,"update affected rows");
    }
    {
        INT32 id;
        STRING value("stale");
        BINARY binary;
        auto result = connector.qSelect("SELECT id,value,payload FROM mantids_database_regressions ORDER BY id",{}, {&id,&value,&binary});
        require(result->getResultsOK(),"select: " + result->getErrorString());
        if (!sqlite)
        {
            require(result->query->getNumRows()==2,"select row count");
        }
        require(result->query->step(),"first row");
        require(id.getValue()==1 && value.getValue()=="updated","first row values");
        require(binary.toString()==std::string("a\0b",3),"binary round trip");
        require(result->query->step(),"second row");
        require(id.getValue()==2 && value.getValue().empty(),"empty text replaces previous value");
        require(binary.toString().empty(),"empty binary replaces previous value");
        require(!result->query->getIsNull(2),"empty binary is not SQL NULL");
        require(!result->query->step(),"end of rows");
        require(!result->query->step(),"end of rows remains exhausted");
    }
    {
        VARCHAR value(3);
        auto result = connector.qSelect("SELECT value FROM mantids_database_regressions WHERE id=1",{}, {&value});
        require(result->getResultsOK() && result->query->step(),"varchar result");
        require(value.toString()=="upd" && value.getWasTruncated(),"varchar truncation");
    }
    {
        auto result = connector.qSelect("SELECT NULL",{}, {});
        require(result->getResultsOK() && result->query->step(),"unbound null result");
        require(result->query->getIsNull(0),"unbound null metadata");
    }
    {
        auto result = connector.qSelect("SELECT 1",{}, {});
        require(result->getResultsOK() && result->query->step(),"unbound non-null result");
        require(!result->query->getIsNull(0),"unbound non-null metadata");
    }
    {
        STRING literal;
        INT32 value;
        auto result = connector.qSelect("SELECT ':id', :id",{{":id",new INT32(17)}},{&literal,&value});
        require(result->getResultsOK() && result->query->step(),"quoted placeholder select");
        require(literal.getValue()==":id" && value.getValue()==17,"quoted placeholder values");
    }
    {
        INT32 first;
        INT32 second;
        INT32 repeated;
        auto result = connector.qSelect("SELECT :id,:id2,:id /* :id2 */ -- :id\n",
                {{":id",new INT32(17)},{":id2",new INT32(23)}},{&first,&second,&repeated});
        require(result->getResultsOK() && result->query->step(),"repeated and overlapping parameter names");
        require(first.getValue()==17 && second.getValue()==23 && repeated.getValue()==17,"ordered parameter values");
    }
    if (postgres)
    {
        STRING literal;
        INT32 value;
        auto result = connector.qSelect("SELECT $tag$:id$tag$, :id::integer /* outer /* :id */ :id */",
                {{":id",new INT32(17)}},{&literal,&value});
        require(result->getResultsOK() && result->query->step(),"PostgreSQL quoting, casts and nested comments");
        require(literal.getValue()==":id" && value.getValue()==17,"PostgreSQL quoted parameter values");
    }
    if (!sqlite && !postgres)
    {
        INT32 value;
        auto result = connector.qSelect("SELECT 5--:id # :id\n",{{":id",new INT32(17)}},{&value});
        require(result->getResultsOK() && result->query->step(),"MariaDB double dash arithmetic and hash comments");
        require(value.getValue()==22,"MariaDB double dash without whitespace is subtraction");
    }
    {
        auto result = connector.qInsert("INSERT INTO mantids_database_regressions (id) VALUES (1)");
        require(!result->getResultsOK() && !result->getErrorString().empty(),"constraint error is reported");
    }
    {
        STRING first;
        STRING extra;
        auto result = connector.qSelect("SELECT 1",{}, {&first,&extra});
        require(!result->getResultsOK() && !result->getErrorString().empty(),"too many output bindings rejected");
        require(!result->query->step(),"failed result binding cannot fetch a row");
    }
    {
        PTR value;
        auto result = connector.qSelect("SELECT value FROM mantids_database_regressions ORDER BY id",{}, {&value});
        require(result->getResultsOK() && result->query->step(),"pointer first row");
        require(value.getValue() && std::string((const char *)value.getValue())=="updated","pointer value");
        require(result->query->step(),"pointer second row");
        require(value.getValue() && std::string((const char *)value.getValue()).empty(),"empty pointer value");
    }
    {
        auto result = connector.qInsert("DELETE FROM mantids_database_regressions WHERE id=2");
        require(result->getResultsOK() && result->query->getAffectedRows()==1,"delete affected rows");
    }
    types(connector,sqlite);
    command(connector,"DROP TABLE mantids_database_regressions");
}

#ifdef MANTIDS_TEST_sqlite3
/** @brief Exercise SQLite without external services or files. */
void sqlite3()
{
    SQLConnector_SQLite3 connector;
    require(!connector.isOpen(),"unopened SQLite connector");
    require(connector.connectInMemory(),"open SQLite database");
    rows(connector,true,false);
    transactions(connector);
    largeValues(connector,false);
    require(connector.sqlite3PragmaJournalMode(SQLConnector_SQLite3::SQLITE3_JOURNAL_MEMORY),"journal mode pragma");
    {
        auto result = connector.qSelect("",{},{});
        require(!result->getResultsOK(),"empty SQLite statement rejected");
    }
    {
        auto result = connector.qSelect("SELECT abs(-9223372036854775808)",{},{});
        require(result->getResultsOK(),"prepare expression with runtime error");
        require(!result->query->step(),"SQLite runtime failure");
        require(!result->query->getLastSQLError().empty(),"SQLite step error text");
    }
    SQLConnector_SQLite3 *closing = new SQLConnector_SQLite3;
    require(closing->connectInMemory(),"open shutdown test database");
    shutdown(closing);
}
#endif

/** @brief Read only explicit connection settings for disposable integration databases. */
bool server(SQLConnector &connector, const char *portVariable, const char *user)
{
    const char *port = std::getenv(portVariable);
    if (!port)
    {
        return false;
    }
    AuthData auth;
    auth.setUser(user);
    connector.setMaxReconnectionAttempts(1);
    connector.setReconnectSleepSeconds(0);
    require(connector.connect("127.0.0.1",static_cast<uint16_t>(std::stoul(port)),auth,"mantids_tests"),
            "connect to test database: " + connector.getLastSQLError());
    require(connector.isOpen(),"connected database is open");
    return true;
}

/** @brief Exercise driver-specific entry points, insert identifiers and lost connections. */
void serverQueries(SQLConnector &connector, bool postgres)
{
    {
        auto query = connector.createQuerySharedPTR();
        require(query->error==SQLConnector::QUERY_READY_OK,"create direct driver query");
        require(query->query->setPreparedSQLQuery("SELECT 1"),"prepare direct driver query");
#ifdef MANTIDS_TEST_pgsql
        if (postgres)
        {
            require(static_cast<Query_PostgreSQL *>(query->query)->exec(Query::EXEC_TYPE_SELECT),"PostgreSQL direct exec symbol");
        }
#endif
#ifdef MANTIDS_TEST_mariadb
        if (!postgres)
        {
            require(static_cast<Query_MariaDB *>(query->query)->exec(Query::EXEC_TYPE_SELECT),"MariaDB direct exec symbol");
        }
#endif
    }
    INT32 connectionID;
    {
        auto result = connector.qSelect(postgres ? "SELECT pg_backend_pid()" : "SELECT CONNECTION_ID()",{}, {&connectionID});
        require(result->getResultsOK() && result->query->step(),"read connection identifier");
    }
#ifdef MANTIDS_TEST_pgsql
    if (postgres)
    {
        SQLConnector_PostgreSQL killer;
        require(server(killer,"MANTIDS_TEST_PGSQL_PORT","mantids"),"open PostgreSQL test control connection");
        auto result = killer.qSelect("SELECT pg_terminate_backend(:id)",{{":id",new INT32(connectionID.getValue())}},{});
        require(result->getResultsOK() && result->query->step(),"terminate PostgreSQL test connection");
    }
#endif
#ifdef MANTIDS_TEST_mariadb
    if (!postgres)
    {
        SQLConnector_MariaDB killer;
        require(server(killer,"MANTIDS_TEST_MARIADB_PORT","root"),"open MariaDB test control connection");
        command(killer,"KILL CONNECTION " + std::to_string(connectionID.getValue()));
    }
#endif
    {
        INT32 value;
        auto result = connector.qSelect("SELECT :value",{{":value",new INT32(42)}},{&value});
        require(result->getResultsOK() && result->query->step(),"reconnect after server closed connection: " + result->getErrorString());
        require(value.getValue()==42,"parameters survive reconnection");
    }
#ifdef MANTIDS_TEST_mariadb
    if (!postgres)
    {
        command(connector,"DROP TABLE IF EXISTS mantids_database_ids");
        command(connector,"CREATE TABLE mantids_database_ids (id BIGINT PRIMARY KEY AUTO_INCREMENT)");
        {
            auto result = connector.qInsert("INSERT INTO mantids_database_ids VALUES (NULL)");
            require(result->getResultsOK() && result->query->getLastInsertRowID()==1,"automatic insert identifier");
            require(static_cast<Query_MariaDB *>(result->query)->getLastInsertRowID()==1,"MariaDB direct insert identifier symbol");
        }
        {
            auto result = connector.createQuerySharedPTR();
            result->query->setFetchLastInsertRowID(false);
            result->query->setPreparedSQLQuery("INSERT INTO mantids_database_ids VALUES (NULL)");
            require(result->query->exec(Query::EXEC_TYPE_INSERT),"insert with identifier fetching disabled");
            require(result->query->getLastInsertRowID()==0,"disabled insert identifier stays zero");
        }
        command(connector,"DROP TABLE mantids_database_ids");
    }
#endif
}
}

/** @brief Run independent regressions selected by CTest. */
int main(int argc, char **argv)
{
    try
    {
        DatabaseTests::require(argc==2,"select a database regression case");
        const std::string test = argv[1];
        if (test=="factory")
        {
            DatabaseTests::factory();
        }
        else if (test=="storage")
        {
            DatabaseTests::storage();
        }
        else if (test=="parameters")
        {
            DatabaseTests::parameters();
        }
        else if (test=="locks")
        {
            DatabaseTests::locks();
        }
        else if (test=="common")
        {
            DatabaseTests::factory();
            DatabaseTests::storage();
            DatabaseTests::parameters();
            DatabaseTests::locks();
        }
#ifdef MANTIDS_TEST_sqlite3
        else if (test=="sqlite3")
        {
            DatabaseTests::sqlite3();
        }
#endif
#ifdef MANTIDS_TEST_pgsql
        else if (test=="pgsql")
        {
            SQLConnector_PostgreSQL connector;
            if (!DatabaseTests::server(connector,"MANTIDS_TEST_PGSQL_PORT","mantids"))
            {
                return 77;
            }
            DatabaseTests::rows(connector,false,true);
            DatabaseTests::transactions(connector);
            DatabaseTests::largeValues(connector,true);
            DatabaseTests::dialectQuoting(connector,true);
            DatabaseTests::serverQueries(connector,true);
            SQLConnector_PostgreSQL *closing = new SQLConnector_PostgreSQL;
            DatabaseTests::server(*closing,"MANTIDS_TEST_PGSQL_PORT","mantids");
            DatabaseTests::shutdown(closing);
        }
#endif
#ifdef MANTIDS_TEST_mariadb
        else if (test=="mariadb")
        {
            SQLConnector_MariaDB connector;
            if (!DatabaseTests::server(connector,"MANTIDS_TEST_MARIADB_PORT","root"))
            {
                return 77;
            }
            DatabaseTests::rows(connector,false,false);
            DatabaseTests::transactions(connector);
            DatabaseTests::largeValues(connector,false);
            DatabaseTests::dialectQuoting(connector,false);
            DatabaseTests::serverQueries(connector,false);
            SQLConnector_MariaDB *closing = new SQLConnector_MariaDB;
            DatabaseTests::server(*closing,"MANTIDS_TEST_MARIADB_PORT","root");
            DatabaseTests::shutdown(closing);
        }
#endif
        else
        {
            DatabaseTests::require(false,"unknown regression case");
        }
        std::cout << test << ": passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
