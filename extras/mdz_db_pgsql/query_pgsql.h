#ifndef QUERY_PGSQL_H
#define QUERY_PGSQL_H

#include <mdz_db/query.h>

//#if __has_include(<libpq-fe.h>)
#include <libpq-fe.h>
//#elif __has_include(<postgresql/libpq-fe.h>)
//# include <postgresql/libpq-fe.h>
//#endif

namespace Mantids { namespace Database {

class Query_PostgreSQL : public Query
{
public:
    /** @brief Initialize an empty PostgreSQL result and parameter buffers. */
    Query_PostgreSQL();
    /** @brief Release the PostgreSQL result and parameter arrays. */
    ~Query_PostgreSQL() override;
    /** @brief Execute through the common query interface. */
    bool exec(const ExecType & execType);


    // PostgreSQL specific functions:
    void psqlSetDatabaseConnector(PGconn *conn );
    ExecStatusType psqlGetExecStatus() const;

protected:
    /** @brief Execute parameterized SQL text and retain database error messages. */
    bool exec0(const ExecType & execType, bool recursion) override;
    /** @brief Fetch a row and decode text-format binary results. */
    bool step0() override;
    /** @brief Translate named parameters into PostgreSQL positions starting at one. */
    bool postBindInputVars() override;
private:

    std::vector<std::string> keysByPos;

    size_t paramCount;
    char ** paramValues;
    int * paramLengths;
    int * paramFormats;

    ExecStatusType execStatus;

    PGconn *dbCnt;
    PGresult* result;
    int currentRow;
};
}}

#endif // QUERY_PGSQL_H
