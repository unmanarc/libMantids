#include "query_sqlite3.h"
#include "sqlconnector_sqlite3.h"
#include <mdz_mem_vars/a_allvars.h>
#include <string.h>

#include <stdexcept>

using namespace Mantids::Database;

Query_SQLite3::Query_SQLite3()
{
    stmt = nullptr;
    ppDb = nullptr;
    lastSQLReturnValue = SQLITE_OK;
}

Query_SQLite3::~Query_SQLite3()
{
    if (stmt)
    {
        sqlite3_reset(stmt);
        sqlite3_clear_bindings(stmt);
        sqlite3_finalize(stmt);
    }
}

bool Query_SQLite3::exec0(const ExecType &execType, bool recursion)
{
    if (stmt)
    {
        throw std::runtime_error("Re-using queries is not supported.");
        return false;
    }

    // Prepare the query (will lock the db while using ppDb):
    ((SQLConnector_SQLite3 *) sqlConnector)->putDatabaseConnectorIntoQuery(this);

    if (!ppDb)
    {
        lastSQLError = "Database is not connected.";
        lastSQLReturnValue = SQLITE_MISUSE;
        return false;
    }

    const char *tail;
    lastSQLReturnValue = sqlite3_prepare_v2(ppDb, query.c_str(), query.length(), &stmt, &tail);
    if (lastSQLReturnValue != SQLITE_OK)
    {
        lastSQLError = "Error preparing the SQL query: " + std::string(sqlite3_errmsg(ppDb));
        return false;
    }

    if (!stmt)
    {
        lastSQLReturnValue = SQLITE_MISUSE;
        lastSQLError = "The SQL query contains no statement.";
        return false;
    }
    if (resultVars.size()>static_cast<size_t>(sqlite3_column_count(stmt)))
    {
        lastSQLReturnValue = SQLITE_RANGE;
        lastSQLError = "More result variables than SQL columns.";
        return false;
    }

    // Bind the parameters (in and out)
    for (const auto &inputVar : InputVars)
    {
        int idx = sqlite3_bind_parameter_index(stmt, inputVar.first.c_str());
        if (idx)
        {
            switch (inputVar.second->getVarType())
            {
            case Memory::Abstract::Var::TYPE_BOOL:
                lastSQLReturnValue = sqlite3_bind_int(stmt, idx, ABSTRACT_PTR_AS(BOOL, inputVar.second)->getValue() ? 1 : 0);
                break;
            case Memory::Abstract::Var::TYPE_INT8:
                lastSQLReturnValue = sqlite3_bind_int(stmt, idx, ABSTRACT_PTR_AS(INT8, inputVar.second)->getValue());
                break;
            case Memory::Abstract::Var::TYPE_INT16:
                lastSQLReturnValue = sqlite3_bind_int(stmt, idx, ABSTRACT_PTR_AS(INT16, inputVar.second)->getValue());
                break;
            case Memory::Abstract::Var::TYPE_INT32:
                lastSQLReturnValue = sqlite3_bind_int(stmt, idx, ABSTRACT_PTR_AS(INT32, inputVar.second)->getValue());
                break;
            case Memory::Abstract::Var::TYPE_INT64:
                lastSQLReturnValue = sqlite3_bind_int64(stmt, idx, ABSTRACT_PTR_AS(INT64, inputVar.second)->getValue());
                break;
            case Memory::Abstract::Var::TYPE_UINT8:
                lastSQLReturnValue = sqlite3_bind_int(stmt, idx, ABSTRACT_PTR_AS(UINT8, inputVar.second)->getValue());
                break;
            case Memory::Abstract::Var::TYPE_UINT16:
                lastSQLReturnValue = sqlite3_bind_int(stmt, idx, ABSTRACT_PTR_AS(UINT16, inputVar.second)->getValue());
                break;
            case Memory::Abstract::Var::TYPE_UINT32:
                lastSQLReturnValue = sqlite3_bind_int64(stmt, idx, ABSTRACT_PTR_AS(UINT32, inputVar.second)->getValue());
                break;
            case Memory::Abstract::Var::TYPE_UINT64:
                // Not implemented.
                throw std::runtime_error("UINT64 is not supported by SQLite3 and can lead to precision errors, check your implementation");
                break;
            case Memory::Abstract::Var::TYPE_DOUBLE:
                lastSQLReturnValue = sqlite3_bind_double(stmt, idx, ABSTRACT_PTR_AS(DOUBLE, inputVar.second)->getValue());
                break;
            case Memory::Abstract::Var::TYPE_BIN:
            {
                // Copy the bytes while the value is locked; SQLite owns its binding copy.
                const std::string bytes = ABSTRACT_PTR_AS(BINARY, inputVar.second)->toString();
#if SQLITE_VERSION_NUMBER >= 3008007L
                lastSQLReturnValue = sqlite3_bind_blob64(stmt, idx, bytes.c_str(), bytes.size(), SQLITE_TRANSIENT);
#else
                // Only support 2GB data on older sqlite3 versions... (http://www.sqlite.org/releaselog/3_8_7.html) - WARNING: the compatibility should be enforced in source side, not using containers with >2gb capacity...
                lastSQLReturnValue = sqlite3_bind_blob(stmt, idx, bytes.c_str(), bytes.size(), SQLITE_TRANSIENT);
#endif
            }
            break;
            case Memory::Abstract::Var::TYPE_VARCHAR:
            {
#if SQLITE_VERSION_NUMBER >= 3008007L
                lastSQLReturnValue = sqlite3_bind_text64(stmt, idx, ABSTRACT_PTR_AS(VARCHAR, inputVar.second)->getValue(), ABSTRACT_PTR_AS(VARCHAR, inputVar.second)->getFillSize(), SQLITE_TRANSIENT, SQLITE_UTF8);
#else
                // Only support 2GB data on older sqlite3 versions... (http://www.sqlite.org/releaselog/3_8_7.html) - WARNING: the compatibility should be enforced in source side, not using containers with >2gb capacity...
                // Also the encoding is not defined...
                lastSQLReturnValue = sqlite3_bind_text(stmt, idx, ABSTRACT_PTR_AS(VARCHAR, inputVar.second)->getValue(), ABSTRACT_PTR_AS(VARCHAR, inputVar.second)->getFillSize(), SQLITE_TRANSIENT);
#endif
            }
            break;
            case Memory::Abstract::Var::TYPE_DATETIME:
            {
                auto i = ABSTRACT_PTR_AS(DATETIME, inputVar.second)->toString();
                lastSQLReturnValue = sqlite3_bind_text(stmt, idx, i.c_str(), i.size(), SQLITE_TRANSIENT);
            }
            break;
            case Memory::Abstract::Var::TYPE_STRING:
            {
                auto i = ABSTRACT_PTR_AS(STRING, inputVar.second)->toString();
                lastSQLReturnValue = sqlite3_bind_text(stmt, idx, i.c_str(), i.size(), SQLITE_TRANSIENT);
            }
            break;
            case Memory::Abstract::Var::TYPE_STRINGLIST:
            {
                auto i = ABSTRACT_PTR_AS(STRINGLIST, inputVar.second)->toString();
                lastSQLReturnValue = sqlite3_bind_text(stmt, idx, i.c_str(), i.size(), SQLITE_TRANSIENT);
            }
            break;
            case Memory::Abstract::Var::TYPE_IPV4:
            {
                auto i = ABSTRACT_PTR_AS(IPV4, inputVar.second)->toString();
                lastSQLReturnValue = sqlite3_bind_text(stmt, idx, i.c_str(), i.size(), SQLITE_TRANSIENT);
            }
            break;
            case Memory::Abstract::Var::TYPE_MACADDR:
            {
                auto i = ABSTRACT_PTR_AS(MACADDR, inputVar.second)->toString();
                lastSQLReturnValue = sqlite3_bind_text(stmt, idx, i.c_str(), i.size(), SQLITE_TRANSIENT);
            }
            break;
            case Memory::Abstract::Var::TYPE_IPV6:
            {
                auto i = ABSTRACT_PTR_AS(IPV6, inputVar.second)->toString();
                lastSQLReturnValue = sqlite3_bind_text(stmt, idx, i.c_str(), i.size(), SQLITE_TRANSIENT);
            }
            break;
            case Memory::Abstract::Var::TYPE_PTR:
            {
                void *ptr = ABSTRACT_PTR_AS(PTR, inputVar.second)->getValue();
                // Threat PTR as char * (be careful, we should receive strlen compatible string, without null termination will result in an undefined behaviour)
                size_t ptrSize = ptr ? strnlen((char *) ptr, (0xFFFFFFFF / 2) - 1) : 0;
                lastSQLReturnValue = sqlite3_bind_text(stmt, idx, (char *) ptr, ptrSize, SQLITE_STATIC);
            }
            break;
            case Memory::Abstract::Var::TYPE_NULL:
                lastSQLReturnValue = sqlite3_bind_null(stmt, idx);
                break;
            }
            if (lastSQLReturnValue!=SQLITE_OK)
            {
                lastSQLError = sqlite3_errmsg(ppDb);
                return false;
            }
        }
    }

    numRows = 0;
    affectedRows = 0;

    // if insert, only do one step.
    if (execType == EXEC_TYPE_INSERT)
    {
        // execute...
        lastSQLReturnValue = sqlite3_step(stmt);

        if (!sqlite3IsDone())
        {
            lastSQLError = sqlite3_errmsg(ppDb);
            return false;
        }
        // Read counters only after successful execution.
        affectedRows = sqlite3_changes(ppDb);
        if (bFetchLastInsertRowID)
        {
            lastInsertRowID = sqlite3_last_insert_rowid(ppDb);
        }
        return true;
    }
    else
    {
        // Execution should be done on step0.
        // TODO: retrieve number of retrieved rows in numRows.
    }

    return true;
}

bool Query_SQLite3::step0()
{
    // Do not let sqlite3_step automatically restart an exhausted statement.
    if (!stmt || (lastSQLReturnValue!=SQLITE_OK && lastSQLReturnValue!=SQLITE_ROW))
    {
        return false;
    }
    lastSQLReturnValue = sqlite3_step(stmt);
    if (lastSQLReturnValue!=SQLITE_ROW && lastSQLReturnValue!=SQLITE_DONE)
    {
        lastSQLError = sqlite3_errmsg(ppDb);
    }

    if (lastSQLReturnValue == SQLITE_ROW)
    {
        for (int column=0; column<sqlite3_column_count(stmt); column++)
        {
            isNull.push_back(sqlite3_column_type(stmt,column)==SQLITE_NULL);
        }
        int columnpos = 0;
        for (const auto &outputVar : resultVars)
        {
            bool bIsNull = sqlite3_column_type(stmt, columnpos) == SQLITE_NULL;

            if (!bIsNull)
            {
                switch (outputVar->getVarType())
                {
                case Memory::Abstract::Var::TYPE_BOOL:
                    ABSTRACT_PTR_AS(BOOL, outputVar)->setValue(sqlite3_column_int(stmt, columnpos) ? true : false);
                    break;
                case Memory::Abstract::Var::TYPE_INT8:
                    ABSTRACT_PTR_AS(INT8, outputVar)->setValue(sqlite3_column_int(stmt, columnpos));
                    break;
                case Memory::Abstract::Var::TYPE_INT16:
                    ABSTRACT_PTR_AS(INT16, outputVar)->setValue(sqlite3_column_int(stmt, columnpos));
                    break;
                case Memory::Abstract::Var::TYPE_INT32:
                    ABSTRACT_PTR_AS(INT32, outputVar)->setValue(sqlite3_column_int(stmt, columnpos));
                    break;
                case Memory::Abstract::Var::TYPE_INT64:
                    ABSTRACT_PTR_AS(INT64, outputVar)->setValue(sqlite3_column_int64(stmt, columnpos));
                    break;
                case Memory::Abstract::Var::TYPE_UINT8:
                    ABSTRACT_PTR_AS(UINT8, outputVar)->setValue(sqlite3_column_int(stmt, columnpos));
                    break;
                case Memory::Abstract::Var::TYPE_UINT16:
                    ABSTRACT_PTR_AS(UINT16, outputVar)->setValue(sqlite3_column_int(stmt, columnpos));
                    break;
                case Memory::Abstract::Var::TYPE_UINT32:
                    ABSTRACT_PTR_AS(UINT32, outputVar)->setValue(sqlite3_column_int64(stmt, columnpos));
                    break;
                case Memory::Abstract::Var::TYPE_UINT64:
                    // Not implemented.
                    throw std::runtime_error("UINT64 is not supported by SQLite3 and can lead to precision errors, check your implementation");
                case Memory::Abstract::Var::TYPE_DOUBLE:
                    ABSTRACT_PTR_AS(DOUBLE, outputVar)->setValue(sqlite3_column_double(stmt, columnpos));
                    break;
                case Memory::Abstract::Var::TYPE_BIN:
                {
                    Memory::Abstract::BINARY::sBinContainer binContainer;
                    binContainer.ptr = (char *) (sqlite3_column_blob(stmt, columnpos));
                    // TODO: should bytes need to be 64-bit for blob64?
                    binContainer.dataSize = sqlite3_column_bytes(stmt, columnpos);
                    ABSTRACT_PTR_AS(BINARY, outputVar)->setValue(&binContainer);
                    binContainer.ptr = nullptr; // don't destroy the data.
                }
                break;
                case Memory::Abstract::Var::TYPE_VARCHAR:
                {
                    // This will copy the memory.
                    ABSTRACT_PTR_AS(VARCHAR, outputVar)->setValue((char *) sqlite3_column_text(stmt, columnpos));
                }
                break;
                case Memory::Abstract::Var::TYPE_STRING:
                {
                    ABSTRACT_PTR_AS(STRING, outputVar)->setValue(std::string((const char *)sqlite3_column_text(stmt,columnpos),sqlite3_column_bytes(stmt,columnpos)));
                }
                break;
                case Memory::Abstract::Var::TYPE_STRINGLIST:
                {
                    if (!setStringListResult(outputVar, std::string(reinterpret_cast<const char *>(sqlite3_column_text(stmt, columnpos)), sqlite3_column_bytes(stmt, columnpos)), columnpos))
                    {
                        return false;
                    }
                }
                break;
                case Memory::Abstract::Var::TYPE_DATETIME:
                {
                    ABSTRACT_PTR_AS(DATETIME, outputVar)->fromString((char *) sqlite3_column_text(stmt, columnpos));
                }
                break;
                case Memory::Abstract::Var::TYPE_IPV4:
                {
                    ABSTRACT_PTR_AS(IPV4, outputVar)->fromString((char *) sqlite3_column_text(stmt, columnpos));
                }
                break;
                case Memory::Abstract::Var::TYPE_MACADDR:
                {
                    ABSTRACT_PTR_AS(MACADDR, outputVar)->fromString((char *) sqlite3_column_text(stmt, columnpos));
                }
                break;
                case Memory::Abstract::Var::TYPE_IPV6:
                {
                    ABSTRACT_PTR_AS(IPV6, outputVar)->fromString((char *) sqlite3_column_text(stmt, columnpos));
                }
                break;
                case Memory::Abstract::Var::TYPE_PTR:
                {
                    // Retain text independently of the statement and connection lifetime.
                    ABSTRACT_PTR_AS(PTR, outputVar)->setOwnedValue(std::string(reinterpret_cast<const char *>(sqlite3_column_text(stmt, columnpos)), sqlite3_column_bytes(stmt, columnpos)));
                }
                break;
                case Memory::Abstract::Var::TYPE_NULL:
                    // Don't copy the value (not needed).
                    break;
                }
            }
            columnpos++;
        }
    }

    return lastSQLReturnValue == SQLITE_ROW;
}

bool Query_SQLite3::sqlite3IsDone() const
{
    return lastSQLReturnValue == SQLITE_DONE;
}

void Query_SQLite3::sqlite3SetDatabaseConnector(sqlite3 *_ppDb)
{
    this->ppDb = _ppDb;
}
