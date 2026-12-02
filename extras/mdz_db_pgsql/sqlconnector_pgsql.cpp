#include "sqlconnector_pgsql.h"
#include <string.h>
#include <mdz_mem_vars/a_string.h>
#include <unistd.h>
using namespace Mantids::Database;

SQLConnector_PostgreSQL::SQLConnector_PostgreSQL()
{
    conn = nullptr;
    port = 5432;
    uConnectionTimeout = 10;
    psqlEscapeError = 0;
}

SQLConnector_PostgreSQL::~SQLConnector_PostgreSQL()
{
    finalizeQueries();
    if (conn)
    {
        PQfinish(conn);
    }
}

bool SQLConnector_PostgreSQL::isOpen()
{
    if (!conn)
    {
        return false;
    }
    std::shared_ptr<SQLConnector::QueryInstance> i = qSelect("SELECT 1;", {},{} );
    if (i->getResultsOK())
    {
        return i->query->step();
    }
    return false;
}

void SQLConnector_PostgreSQL::getDatabaseConnector(Query_PostgreSQL *query)
{
    query->psqlSetDatabaseConnector(conn);
}

bool SQLConnector_PostgreSQL::dbTableExist(const std::string &table)
{
    std::string realTableName;

    if (memchr(table.c_str(),'.',table.size()))
    {
        realTableName = table;
    }
    else
    {
        realTableName = "public." + table;
    }

    // Select Query:
    std::shared_ptr<SQLConnector::QueryInstance> i = qSelect("SELECT to_regclass(:table);",
                   {
                     { ":table", new Memory::Abstract::STRING(realTableName)}
                   },
                   {} );

    if (i->getResultsOK())
    {
        if (i->query->step())
        {
            return !i->query->getIsNull(0);
        }
    }
    return false;
}

std::string SQLConnector_PostgreSQL::getEscaped(const std::string &v)
{
    if (!conn)
    {
        return "";
    }
    std::vector<char> escaped(2*v.size()+1);
    size_t length = PQescapeStringConn(conn,escaped.data(),v.c_str(),v.size(),&psqlEscapeError);
    return std::string(escaped.data(),length);
}

bool SQLConnector_PostgreSQL::connect0()
{
    if (conn)
    {
        PQfinish(conn);
        conn =nullptr;
    }

    fillConnectionArray();

    char ** ccKeys = getConnectionKeys();
    char ** ccValues = getConnectionValues();

    conn = PQconnectdbParams(ccKeys,ccValues,0);

    destroyArray(ccKeys);
    destroyArray(ccValues);

    if (!conn)
    {
        lastSQLError = "Unable to allocate PostgreSQL connection.";
        return false;
    }

    if (conn)
    {
        if (PQstatus(conn) == CONNECTION_OK)
        {
            return true;
        }
        else
        {
            lastSQLError = PQerrorMessage(conn);
            PQfinish(conn);
            conn = nullptr;
        }
    }

    return false;
}

void SQLConnector_PostgreSQL::fillConnectionArray()
{
    connectionValues.clear();

    if (dbName.size())
    {
        connectionValues["dbname"] = dbName;
    }
    if (host.size())
    {
        connectionValues["host"] = host;
    }

    if (port!=5432)
    {
        connectionValues["port"] = std::to_string(port);
    }

    if (!auth.getUser().empty())
    {
        connectionValues["user"] = auth.getUser();
        connectionValues["password"] = auth.getPass();
    }

    connectionValues["connect_timeout"] = std::to_string(uConnectionTimeout);

    if (sConnectionOptions.size())
    {
        connectionValues["options"] = sConnectionOptions;
    }
    if (sConnectionSSLMode.size())
    {
        connectionValues["sslmode"] = sConnectionSSLMode;
    }

}

char **SQLConnector_PostgreSQL::getConnectionKeys()
{
    char ** values = (char **)malloc( (connectionValues.size()+1)*sizeof(char *) );

    size_t pos = 0;
    for ( const auto & i : connectionValues )
    {
        values[pos++] = strdup(i.first.c_str());
    }
    values[pos] = nullptr;

    return values;
}

char **SQLConnector_PostgreSQL::getConnectionValues()
{
    char ** values = (char **)malloc( (connectionValues.size()+1)*sizeof(char *) );

    size_t pos = 0;
    for ( const auto & i : connectionValues )
    {
        values[pos++] = strdup(i.second.c_str());
    }
    values[pos] = nullptr;

    return values;
}

void SQLConnector_PostgreSQL::destroyArray(char **values)
{
    for ( size_t pos=0;values[pos]!=nullptr;pos++ )
    {
        free(values[pos]);
    }
    free(values);
}


int SQLConnector_PostgreSQL::getPsqlEscapeError() const
{
    return psqlEscapeError;
}

void SQLConnector_PostgreSQL::psqlSetConnectionTimeout(const uint32_t &value)
{
    uConnectionTimeout = value;
}

void SQLConnector_PostgreSQL::psqlSetConnectionOptions(const std::string &value)
{
    sConnectionOptions = value;
}

void SQLConnector_PostgreSQL::psqlSetConnectionSSLMode(const std::string &value)
{
    sConnectionSSLMode = value;
}
