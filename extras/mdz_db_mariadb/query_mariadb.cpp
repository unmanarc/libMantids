#include "query_mariadb.h"
#include "sqlconnector_mariadb.h"
#include <string.h>
#include <mdz_mem_vars/a_allvars.h>
#include <mdz_hlp_functions/mem.h>

#include <errmsg.h>


#include <stdexcept>

// From: https://bugs.mysql.com/?id=87337
#if !defined(MARIADB_BASE_VERSION) && \
    !defined(MARIADB_VERSION_ID) && \
    MYSQL_VERSION_ID >= 80001 && \
    MYSQL_VERSION_ID != 80002
typedef bool my_bool;
#endif

using namespace Mantids::Database;

Query_MariaDB::Query_MariaDB()
{
    stmt = nullptr;
    bindedInputParams = nullptr;
    bindedResultsParams = nullptr;

    dbCnt = nullptr;
}

Query_MariaDB::~Query_MariaDB()
{
    // Destroy binded values.
    for (size_t pos=0;pos<keysByPos.size();pos++)
    {
        if (bindedInputParams[pos].buffer)
        {
            if (bindedInputParams[pos].buffer_type == MYSQL_TYPE_LONGLONG)
            {
                if (bindedInputParams[pos].is_unsigned)
                {
                    unsigned long long * buffer = (unsigned long long *)bindedInputParams[pos].buffer;
                    delete buffer;
                }
                else
                {
                    long long * buffer = (long long *)bindedInputParams[pos].buffer;
                    delete buffer;
                }
            }
            else if (bindedInputParams[pos].buffer_type == MYSQL_TYPE_DOUBLE)
            {
                double * buffer = (double *)bindedInputParams[pos].buffer;
                delete buffer;
            }
            else if (bindedInputParams[pos].buffer_type == MYSQL_TYPE_LONG)
            {
                if (bindedInputParams[pos].is_unsigned)
                {
                    uint32_t * buffer = (uint32_t *)bindedInputParams[pos].buffer;
                    delete buffer;
                }
                else
                {
                    int32_t * buffer = (int32_t *)bindedInputParams[pos].buffer;
                    delete buffer;
                }
            }
            else if (bindedInputParams[pos].buffer_type == MYSQL_TYPE_TINY)
            {
                if (bindedInputParams[pos].is_unsigned)
                {
                    unsigned char * buffer = (unsigned char *)bindedInputParams[pos].buffer;
                    delete buffer;
                }
                else
                {
                    char * buffer = (char *)bindedInputParams[pos].buffer;
                    delete buffer;
                }
            }
            else if (bindedInputParams[pos].buffer_type == MYSQL_TYPE_SHORT)
            {
                if (bindedInputParams[pos].is_unsigned)
                {
                    unsigned short * buffer = (unsigned short *)bindedInputParams[pos].buffer;
                    delete buffer;
                }
                else
                {
                    short * buffer = (short *)bindedInputParams[pos].buffer;
                    delete buffer;
                }
            }

        }
    }

    // Destroy main items:
    if (bindedInputParams)
    {
        delete [] bindedInputParams;
    }
    if (bindedResultsParams)
    {
        delete [] bindedResultsParams;
    }

    // Destroy the statement
    if (stmt)
    {
        mysql_stmt_free_result(stmt);
        mysql_stmt_close(stmt);
        stmt = NULL;
    }
}
bool Query_MariaDB::step0()
{
    if (!stmt)
    {
        return false;
    }
    lastSQLReturnValue = mysql_stmt_fetch(stmt);
    if (lastSQLReturnValue!=0 && lastSQLReturnValue!=MYSQL_DATA_TRUNCATED)
    {
        if (lastSQLReturnValue!=MYSQL_NO_DATA)
        {
            lastSQLError = mysql_stmt_error(stmt);
        }
        return false;
    }

    // Fetch null metadata for every column, including unbound columns.
    for (unsigned int col=0; col<mysql_stmt_field_count(stmt); col++)
    {
        MYSQL_BIND metadata = {};
        my_bool nullValue = 0;
        metadata.buffer_type = MYSQL_TYPE_STRING;
        metadata.is_null = &nullValue;
        if (mysql_stmt_fetch_column(stmt,&metadata,col,0)!=0)
        {
            lastSQLError = mysql_stmt_error(stmt);
            return false;
        }
        isNull.push_back(nullValue);
    }

    // Now bind each variable.
    for ( size_t col=0; col<resultVars.size(); col++ )
    {
        Memory::Abstract::Var * val = resultVars[col];
        if (isNull[col])
        {
            continue;
        }

        Memory::Abstract::BINARY::sBinContainer * sBin = nullptr;

        unsigned char cRetBoolean=0;
        MYSQL_BIND result = {};
        my_bool bIsNull = 0;

        ZeroBStruct(result);
        result.is_null = &bIsNull;

        switch (resultVars[col]->getVarType())
        {
        case Memory::Abstract::Var::TYPE_BOOL:
            result.buffer_type = MYSQL_TYPE_TINY;
            result.is_unsigned = 0;
            result.buffer = &(cRetBoolean);
            break;
        case Memory::Abstract::Var::TYPE_INT8:
            result.buffer_type = MYSQL_TYPE_TINY;
            result.is_unsigned = 0;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_INT16:
            result.buffer_type = MYSQL_TYPE_SHORT;
            result.is_unsigned = 0;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_INT32:
            result.buffer_type = MYSQL_TYPE_LONG;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_INT64:
            result.buffer_type = MYSQL_TYPE_LONGLONG;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_UINT8:
            result.buffer_type = MYSQL_TYPE_TINY;
            result.is_unsigned = 1;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_UINT16:
            result.buffer_type = MYSQL_TYPE_SHORT;
            result.is_unsigned = 1;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_UINT32:
            result.buffer_type = MYSQL_TYPE_LONG;
            result.is_unsigned = 1;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_UINT64:
            result.buffer_type = MYSQL_TYPE_LONGLONG;
            result.is_unsigned = 1;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_DOUBLE:
            result.buffer_type = MYSQL_TYPE_DOUBLE;
            result.is_unsigned = 0;
            result.buffer = val->getDirectMemory();
            break;
        case Memory::Abstract::Var::TYPE_BIN:
        case Memory::Abstract::Var::TYPE_VARCHAR:
        case Memory::Abstract::Var::TYPE_STRING:
        case Memory::Abstract::Var::TYPE_STRINGLIST:
        case Memory::Abstract::Var::TYPE_DATETIME:
        case Memory::Abstract::Var::TYPE_IPV4:
        case Memory::Abstract::Var::TYPE_MACADDR:
        case Memory::Abstract::Var::TYPE_IPV6:
        case Memory::Abstract::Var::TYPE_PTR:
        {
            const enum_field_types type = val->getVarType()==Memory::Abstract::Var::TYPE_BIN ? MYSQL_TYPE_BLOB : MYSQL_TYPE_STRING;
            unsigned long varSize = mariaDBfetchVarSize(col,type);
            // Reserve a terminator even for empty values; do not retain previous row data.
            sBin = new Memory::Abstract::BINARY::sBinContainer(static_cast<size_t>(varSize)+1);
            sBin->dataSize = varSize;
            result.buffer_type = type;
            result.buffer = sBin->ptr;
            result.buffer_length = varSize;
        } break;
        case Memory::Abstract::Var::TYPE_NULL:
            // Null metadata has already been retrieved.
            continue;
        }

        // Fetch the column and report conversion errors.
        if (mysql_stmt_fetch_column(stmt,&result,col,0)!=0)
        {
            delete sBin;
            lastSQLError = mysql_stmt_error(stmt);
            return false;
        }

        if ( resultVars[col]->getVarType() == Memory::Abstract::Var::TYPE_BOOL )
        {
            ABSTRACT_PTR_AS(BOOL,val)->setValue(cRetBoolean);
        }

        if (sBin)
        {
            switch (resultVars[col]->getVarType())
            {
            case Memory::Abstract::Var::TYPE_BIN:
            {
                ABSTRACT_PTR_AS(BINARY,resultVars[col])->setValue( sBin );
            }break;
            case Memory::Abstract::Var::TYPE_VARCHAR:
            {
                ABSTRACT_PTR_AS(VARCHAR,resultVars[col])->setValue(sBin->ptr);
            }break;
            case Memory::Abstract::Var::TYPE_STRING:
            {
                ABSTRACT_PTR_AS(STRING,resultVars[col])->setValue(std::string(sBin->ptr,sBin->dataSize));
            }break;
            case Memory::Abstract::Var::TYPE_STRINGLIST:
            {
                if (!setStringListResult(resultVars[col], std::string(sBin->ptr, sBin->dataSize), col))
                {
                    delete sBin;
                    return false;
                }
            }break;
            case Memory::Abstract::Var::TYPE_DATETIME:
            {
                ABSTRACT_PTR_AS(DATETIME,resultVars[col])->fromString( sBin->ptr );
            }break;
            case Memory::Abstract::Var::TYPE_IPV4:
            {
                ABSTRACT_PTR_AS(IPV4,resultVars[col])->fromString( sBin->ptr );
            }break;
            case Memory::Abstract::Var::TYPE_MACADDR:
            {
                ABSTRACT_PTR_AS(MACADDR,resultVars[col])->fromString( sBin->ptr );
            }break;
            case Memory::Abstract::Var::TYPE_IPV6:
            {
                ABSTRACT_PTR_AS(IPV6,resultVars[col])->fromString( sBin->ptr );
            }break;
            case Memory::Abstract::Var::TYPE_PTR:
            {
                // Retain text independently of the statement and connection lifetime.
                ABSTRACT_PTR_AS(PTR, resultVars[col])->setOwnedValue(std::string(sBin->ptr, sBin->dataSize));
            }break;
            default:
                break;
            }

            delete sBin;
        }

    }

    return true;
}

void Query_MariaDB::mariaDBSetDatabaseConnector(MYSQL *dbCnt)
{
    this->dbCnt = dbCnt;
}

bool Query_MariaDB::postBindInputVars()
{
    // Load Keys:
    std::list<std::string> keysIn;
    for (auto & i : InputVars)
    {
        keysIn.push_back(i.first);
    }

    // Replace the keys for ?:
    while (replaceFirstKey(query,keysIn,keysByPos, "?"))
    {}

    if (!keysByPos.size())
    {
        return true;
    }

    // Create the bind struct...
    bindedInputParams = new MYSQL_BIND[keysByPos.size()]();

    for (size_t pos=0; pos<keysByPos.size(); pos++)
    {
        ZeroBStruct(bindedInputParams[pos]);

        bindedInputParams[pos].is_unsigned = 0;
        bindedInputParams[pos].length = 0;

        /*
        Bind params here.
        */
        switch (InputVars[ keysByPos[pos] ]->getVarType())
        {
        case Memory::Abstract::Var::TYPE_BOOL:
        {
            unsigned char * buffer = new unsigned char;
            buffer[0] = ABSTRACT_PTR_AS(BOOL,InputVars[ keysByPos[pos] ])->getValue()?1:0;

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_TINY;
            bindedInputParams[pos].buffer = (char *) buffer;
            bindedInputParams[pos].is_unsigned = 1;
        } break;
        case Memory::Abstract::Var::TYPE_INT8:
        {
            char * buffer = new char;
            (*buffer) = ABSTRACT_PTR_AS(INT8,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_TINY;
            bindedInputParams[pos].buffer = (char *) buffer;
        } break;
        case Memory::Abstract::Var::TYPE_INT16:
        {
            short * buffer = new short;
            (*buffer) = ABSTRACT_PTR_AS(INT16,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_SHORT;
            bindedInputParams[pos].buffer = (char *) buffer;
        } break;
        case Memory::Abstract::Var::TYPE_INT32:
        {
            int32_t * buffer = new int32_t;
            (*buffer) = ABSTRACT_PTR_AS(INT32,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_LONG;
            bindedInputParams[pos].buffer = (char *) buffer;
        } break;
        case Memory::Abstract::Var::TYPE_INT64:
        {
            long long * buffer = new long long;
            (*buffer) = ABSTRACT_PTR_AS(INT64,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_LONGLONG;
            bindedInputParams[pos].buffer = (char *) buffer;
        } break;
        case Memory::Abstract::Var::TYPE_UINT8:
        {
            unsigned char * buffer = new unsigned char;
            (*buffer) = ABSTRACT_PTR_AS(UINT8,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_TINY;
            bindedInputParams[pos].buffer = (char *) buffer;
            bindedInputParams[pos].is_unsigned = 1;
        } break;
        case Memory::Abstract::Var::TYPE_UINT16:
        {
            unsigned short * buffer = new unsigned short;
            (*buffer) = ABSTRACT_PTR_AS(UINT16,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_SHORT;
            bindedInputParams[pos].buffer = (char *) buffer;
            bindedInputParams[pos].is_unsigned = 1;
        } break;
        case Memory::Abstract::Var::TYPE_UINT32:
        {
            uint32_t * buffer = new uint32_t;
            (*buffer) = ABSTRACT_PTR_AS(UINT32,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_LONG;
            bindedInputParams[pos].buffer = (char *) buffer;
            bindedInputParams[pos].is_unsigned = 1;
        } break;
        case Memory::Abstract::Var::TYPE_UINT64:
        {
            unsigned long long * buffer = new unsigned long long;
            (*buffer) = ABSTRACT_PTR_AS(UINT64,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_LONGLONG;
            bindedInputParams[pos].buffer = (char *) buffer;
            bindedInputParams[pos].is_unsigned = 1;
        } break;
        case Memory::Abstract::Var::TYPE_DOUBLE:
        {
            double * buffer = new double;
            (*buffer) = ABSTRACT_PTR_AS(DOUBLE,InputVars[ keysByPos[pos] ])->getValue();

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_DOUBLE;
            bindedInputParams[pos].buffer = (char *) buffer;
        } break;
        case Memory::Abstract::Var::TYPE_BIN:
        {
            std::string *bytes = createDestroyableStringForInput(ABSTRACT_PTR_AS(BINARY,InputVars[keysByPos[pos]])->toString());
            bindedInputParams[pos].buffer_type = MYSQL_TYPE_BLOB;
            bindedInputParams[pos].buffer_length = bytes->size();
            bindedInputParams[pos].buffer = (char *)bytes->c_str();
        } break;
        case Memory::Abstract::Var::TYPE_VARCHAR:
        {
            bindedInputParams[pos].buffer_type = MYSQL_TYPE_STRING;
            bindedInputParams[pos].buffer_length = strnlen(ABSTRACT_PTR_AS(VARCHAR,InputVars[ keysByPos[pos] ])->getValue(),ABSTRACT_PTR_AS(VARCHAR,InputVars[ keysByPos[pos] ])->getVarSize());
            bindedInputParams[pos].buffer = (char *) ABSTRACT_PTR_AS(VARCHAR,InputVars[ keysByPos[pos] ])->getValue();
        } break;
        case Memory::Abstract::Var::TYPE_PTR:
        {
            void * ptr = ABSTRACT_PTR_AS(PTR,InputVars[ keysByPos[pos] ])->getValue();
            // Threat PTR as char * (be careful, we should receive strlen compatible string, without null termination will result in an undefined behaviour)
            bindedInputParams[pos].buffer_type = MYSQL_TYPE_STRING;
            bindedInputParams[pos].buffer_length = ptr ? strnlen((char *)ptr,0xFFFFFFFF) : 0;
            bindedInputParams[pos].buffer = (char *) ptr;
        } break;

        case Memory::Abstract::Var::TYPE_STRING:
        case Memory::Abstract::Var::TYPE_STRINGLIST:
        case Memory::Abstract::Var::TYPE_DATETIME:
        case Memory::Abstract::Var::TYPE_MACADDR:
        case Memory::Abstract::Var::TYPE_IPV4:
        case Memory::Abstract::Var::TYPE_IPV6:
        {
            std::string * str = nullptr;

            switch (InputVars[ keysByPos[pos] ]->getVarType())
            {
            case Memory::Abstract::Var::TYPE_STRING:
            {
                str = createDestroyableStringForInput(ABSTRACT_PTR_AS(STRING,InputVars[ keysByPos[pos] ])->getValue());
            } break;
            case Memory::Abstract::Var::TYPE_STRINGLIST:
            {
                str = createDestroyableStringForInput(ABSTRACT_PTR_AS(STRINGLIST,InputVars[ keysByPos[pos] ])->toString());
            } break;
            case Memory::Abstract::Var::TYPE_DATETIME:
            {
                str = createDestroyableStringForInput(ABSTRACT_PTR_AS(DATETIME,InputVars[ keysByPos[pos] ])->toString());
            } break;
            case Memory::Abstract::Var::TYPE_IPV4:
                str = createDestroyableStringForInput(ABSTRACT_PTR_AS(IPV4,InputVars[ keysByPos[pos] ])->toString());
                break;
            case Memory::Abstract::Var::TYPE_MACADDR:
                str = createDestroyableStringForInput(ABSTRACT_PTR_AS(MACADDR,InputVars[ keysByPos[pos] ])->toString());
                break;
            case Memory::Abstract::Var::TYPE_IPV6:
                str = createDestroyableStringForInput(ABSTRACT_PTR_AS(IPV6,InputVars[ keysByPos[pos] ])->toString());
                break;
            default:
                break;
            }

            bindedInputParams[pos].buffer_type = MYSQL_TYPE_STRING;

            if (str)
            {
                bindedInputParams[pos].buffer_length = str->size();
                bindedInputParams[pos].buffer = (char *) str->c_str();
            }
            else
            {
                bindedInputParams[pos].buffer_length = 0;
                bindedInputParams[pos].buffer = 0;
            }
        } break;
        case Memory::Abstract::Var::TYPE_NULL:
            bindedInputParams[pos].buffer_type = MYSQL_TYPE_NULL;
            bindedInputParams[pos].is_null_value = 1;
            break;
        }
    }

    return true;
}

int Query_MariaDB::reconnection(const ExecType &execType, bool recursion)
{
    // Reconnection:
    while ( connectionError() && !recursion )
    {
        // mysql_close invalidates its statements, so release ours before reconnecting.
        if (stmt)
        {
            mysql_stmt_free_result(stmt);
            mysql_stmt_close(stmt);
            stmt = nullptr;
        }
        // Reconnect here until timeout...
        if (((SQLConnector_MariaDB*)sqlConnector)->reconnect(0xFFFFABCD))
        {
            // Reconnected... executing the query again...
            bool result2 = exec0(execType,true);

            // if Resulted in another error or success
            if (!connectionError())
            {
                return result2?1:0;
            }

            // Otherwise, keep reconnecting...

            // ...
            if (result2 == true)
            {
                throw std::runtime_error("how this can be true?.");
            }
        }
        else
        {
            // Not reconnected, timed out...
            lastSQLError = "reconnection failed.";
            return 0;
        }
    }
    return -1;
}

bool Query_MariaDB::connectionError()
{
    return (    lastSQLErrno == CR_CONN_HOST_ERROR
            ||  lastSQLErrno == CR_SERVER_GONE_ERROR
            ||  lastSQLErrno == CR_CONNECTION_ERROR
                ||  lastSQLErrno == CR_SERVER_LOST
                ||  lastSQLErrno ==CR_UNKNOWN_HOST
                ||  lastSQLErrno == 1927
                );
}


bool Query_MariaDB::exec0(const ExecType &execType, bool recursion)
{
    lastSQLReturnValue = 0;
    lastSQLErrno = 0;

    if (stmt)
    {
        throw std::runtime_error("Re-using queries is not supported.");
        return false;
    }

    ((SQLConnector_MariaDB*)sqlConnector)->getDatabaseConnector(this);

    if (!dbCnt)
    {
        lastSQLError = "Database is not connected.";
        return false;
    }

    // Prepare the query (will lock the db while using ppDb):
    stmt = mysql_stmt_init(dbCnt);
    if (stmt==nullptr)
    {
        return false;
    }

    /////////////////
    // Prepare the statement
    if ((lastSQLReturnValue = mysql_stmt_prepare(stmt, query.c_str(), query.size())) != 0)
    {
        lastSQLErrno = mysql_stmt_errno(stmt);
        int i=0;
        if ((i=reconnection(execType,recursion))>=0)
        {
            return i==1?true:false;
        }

        lastSQLError = mysql_stmt_error(stmt);
        return false;
    }

    ////////////////
    // Count/convert the parameters into "?"
    // Now we have an ordered array with the keys:
    if (mysql_stmt_param_count(stmt)!=keysByPos.size())
    {
        lastSQLError = "SQL parameter count does not match input variables.";
        return false;
    }
    if (!keysByPos.empty() && mysql_stmt_bind_param(stmt,bindedInputParams))
    {
        lastSQLError = mysql_stmt_error(stmt);
        return false;
    }

    // Validate result bindings before executing a statement with side effects.
    if (resultVars.size()>mysql_stmt_field_count(stmt))
    {
        lastSQLError = "More result variables than SQL columns.";
        return false;
    }

    ///////////////
    // Execute!!
    if ((lastSQLReturnValue = mysql_stmt_execute(stmt)) != 0)
    {
        lastSQLErrno = mysql_stmt_errno(stmt);
        int i=0;
        if ((i=reconnection(execType,recursion))>=0)
        {
            return i==1?true:false;
        }

        // When failed with another error:
        lastSQLError = mysql_stmt_error(stmt);
        return false;
    }

    numRows=0;
    affectedRows=0;

    if(mysql_stmt_store_result(stmt)!=0)
    {
        lastSQLError = mysql_stmt_error(stmt);
        return false;
    }

    ///////////////
    if (execType != EXEC_TYPE_SELECT)
    {
        if (Query::bFetchLastInsertRowID)
        {
            lastInsertRowID = mysql_stmt_insert_id(stmt);
        }
        affectedRows = mysql_stmt_affected_rows(stmt);
    }
    else
    {
        numRows = mysql_stmt_num_rows(stmt);
    }

    return true;
}


unsigned long Query_MariaDB::mariaDBfetchVarSize(const size_t &col, const enum_field_types & fieldType)
{
    unsigned long r=0;
//    static const size_t szBuffer = 64;

    my_bool isTruncated = 0;
    char aBuffer[64];
  //  std::array<char, szBuffer> aBuffer;

    MYSQL_BIND bind = {};
    bind.buffer_type = fieldType;
    bind.buffer = aBuffer;
    bind.buffer_length = 64;
    bind.is_null = 0;
    bind.length = &r;
    bind.error = &isTruncated;

    if (mysql_stmt_fetch_column(stmt,&bind,col,0)==0)
    {
        return r;
    }
    lastSQLError = mysql_stmt_error(stmt);
    return 0;
}


bool Query_MariaDB::exec(const ExecType &execType)
{
    return Query::exec(execType);
}

my_ulonglong Query_MariaDB::getLastInsertRowID() const
{
    return Query::getLastInsertRowID();
}
