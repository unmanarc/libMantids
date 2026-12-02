#ifndef QUERY_MARIADB_H
#define QUERY_MARIADB_H

#include <mdz_db/query.h>
#include <mysql.h>
#include <vector>

namespace Mantids { namespace Database {

class Query_MariaDB : public Query
{
public:
    /** @brief Initialize an empty MariaDB statement and its binding buffers. */
    Query_MariaDB();
    /** @brief Release the statement and all owned parameter buffers. */
    ~Query_MariaDB();

    // Direct Query:
    /** @brief Execute through the common query interface. */
    bool exec(const ExecType & execType);

    // MariaDB specific functions:
    void mariaDBSetDatabaseConnector( MYSQL *dbCnt );

    /** @brief Return the insert identifier recorded by the common query interface. */
    my_ulonglong getLastInsertRowID() const;

protected:
    /** @brief Prepare, validate and execute a statement, recording row counters. */
    bool exec0(const ExecType & execType, bool recursion);

    /** @brief Fetch a row, preserving empty values and null metadata. */
    bool step0();
    /** @brief Translate named parameters and create correctly sized input buffers. */
    bool postBindInputVars();

private:
    /** @brief Release the old statement before reconnecting and retrying execution. */
    int reconnection(const ExecType &execType, bool recursion);

    bool connectionError();
    /** @brief Read the complete column length even when the probe is truncated. */
    unsigned long mariaDBfetchVarSize(const size_t & col , const enum_field_types &fieldType = MYSQL_TYPE_STRING);

    MYSQL * dbCnt;

    MYSQL_STMT * stmt;
    MYSQL_BIND * bindedInputParams;
    MYSQL_BIND * bindedResultsParams;

    //bool * bIsNull;

    std::vector<unsigned long> bindedResultVarSizes;

    // Retained for class layout compatibility; execution uses Query::bFetchLastInsertRowID.
    bool bFetchLastInsertRowID;

    std::vector<std::string> keysByPos;

};
}}

#endif // QUERY_MARIADB_H
