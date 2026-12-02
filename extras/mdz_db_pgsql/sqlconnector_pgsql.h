#ifndef SQLCONNECTOR_PGSQL_H
#define SQLCONNECTOR_PGSQL_H

#include <mdz_db/sqlconnector.h>
#include "query_pgsql.h"

//#if __has_include(<libpq-fe.h>)
#include <libpq-fe.h>
//#elif __has_include(<postgresql/libpq-fe.h>)
//# include <postgresql/libpq-fe.h>
//#endif

namespace Mantids { namespace Database {

class SQLConnector_PostgreSQL : public SQLConnector
{
public:
    /** @brief Initialize PostgreSQL defaults and the escape status. */
    SQLConnector_PostgreSQL();
    /** @brief Wait for active queries before closing the PostgreSQL connection. */
    ~SQLConnector_PostgreSQL() override;
    std::string driverName() override { return "PGSQL"; }

    /** @brief Return whether a probe query succeeds on the current connection. */
    bool isOpen() override;
    // Query:

    /**
     * @brief prepareQuery Internal function used by the query to prepare the query with the database handler.
     * @param query Query.
     * @return true if succeed.
     */
    void getDatabaseConnector( Query_PostgreSQL * query );

    /**
     * @brief dbTableExist Check if postgresql table exist
     * @param table table name
     * @return true if exist, otherwise false.
     */
    bool dbTableExist(const std::string & table) override;

    // Escape:
    /** @brief Escape a string using a dynamically sized PostgreSQL output buffer. */
    std::string getEscaped(const std::string &v) override;
    int getPsqlEscapeError() const;

    // To be used before the connection establishment:

    void psqlSetConnectionTimeout(const uint32_t & value);
    void psqlSetConnectionOptions(const std::string &value);
    void psqlSetConnectionSSLMode(const std::string &value);

protected:
    Query * createQuery0() override { return new Query_PostgreSQL; }
    /** @brief Connect with the configured parameters and retain connection errors. */
    bool connect0() override;
private:
    /** @brief Build libpq keyword values using decimal strings for numeric options. */
    void fillConnectionArray();

    char ** getConnectionKeys();
    char ** getConnectionValues();

    void destroyArray(char ** values);

    PGconn * conn;

    int psqlEscapeError;
    std::map<std::string,std::string> connectionValues;

    uint32_t uConnectionTimeout;
    std::string sConnectionOptions, sConnectionSSLMode;
};
}}

#endif // SQLCONNECTOR_PGSQL_H
