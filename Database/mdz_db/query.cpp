#include "query.h"
#include "sqlconnector.h"
#include <mdz_mem_vars/a_allvars.h>
#include <stdexcept>
#include <locale>

using namespace Mantids::Database;

namespace DatabaseInternals {

/** @brief Identify ASCII characters that continue an SQL parameter name. */
static bool isIdentifierCharacter(char value)
{
    return std::isalnum(value,std::locale::classic()) || value=='_' || value=='$';
}

/** @brief Clear a NULL result's storage without changing its null flag. @param var Bound result variable. */
static void clearNullResultValue(Mantids::Memory::Abstract::Var *var)
{
    using namespace Mantids::Memory::Abstract;
    switch (var->getVarType())
    {
    case Var::TYPE_BOOL:
        ABSTRACT_PTR_AS(BOOL, var)->setValue(false);
        break;
    case Var::TYPE_INT8:
        ABSTRACT_PTR_AS(INT8, var)->setValue(0);
        break;
    case Var::TYPE_INT16:
        ABSTRACT_PTR_AS(INT16, var)->setValue(0);
        break;
    case Var::TYPE_INT32:
        ABSTRACT_PTR_AS(INT32, var)->setValue(0);
        break;
    case Var::TYPE_INT64:
        ABSTRACT_PTR_AS(INT64, var)->setValue(0);
        break;
    case Var::TYPE_UINT8:
        ABSTRACT_PTR_AS(UINT8, var)->setValue(0);
        break;
    case Var::TYPE_UINT16:
        ABSTRACT_PTR_AS(UINT16, var)->setValue(0);
        break;
    case Var::TYPE_UINT32:
        ABSTRACT_PTR_AS(UINT32, var)->setValue(0);
        break;
    case Var::TYPE_UINT64:
        ABSTRACT_PTR_AS(UINT64, var)->setValue(0);
        break;
    case Var::TYPE_DOUBLE:
        ABSTRACT_PTR_AS(DOUBLE, var)->setValue(0.0);
        break;
    case Var::TYPE_STRING:
        ABSTRACT_PTR_AS(STRING, var)->setValue("");
        break;
    case Var::TYPE_VARCHAR:
        ABSTRACT_PTR_AS(VARCHAR, var)->setValue("");
        break;
    case Var::TYPE_DATETIME:
        ABSTRACT_PTR_AS(DATETIME, var)->setValue(0);
        break;
    case Var::TYPE_PTR:
        ABSTRACT_PTR_AS(PTR, var)->setValue(nullptr);
        break;
    case Var::TYPE_STRINGLIST:
        ABSTRACT_PTR_AS(STRINGLIST, var)->setValue({});
        break;
    case Var::TYPE_BIN:
    {
        BINARY::sBinContainer empty;
        ABSTRACT_PTR_AS(BINARY, var)->setValue(&empty);
        break;
    }
    case Var::TYPE_IPV4:
        ABSTRACT_PTR_AS(IPV4, var)->setValue(in_addr{}, 32);
        break;
    case Var::TYPE_IPV6:
        ABSTRACT_PTR_AS(IPV6, var)->setValue(in6_addr{});
        break;
    case Var::TYPE_MACADDR:
    {
        const unsigned char empty[ETH_ALEN]{};
        ABSTRACT_PTR_AS(MACADDR, var)->setValue(empty);
        break;
    }
    case Var::TYPE_NULL:
        break;
    }
}

}

Query::Query()
{
    mtDatabaseLock = nullptr;
    lastInsertRowID = 0;
    lastSQLReturnValue = 0;
    bFetchLastInsertRowID = true;
    sqlConnector = nullptr;
    bBindInputVars = false;
    bBindResultVars = false;
    lastSQLErrno = 0;
    numRows=0;
    affectedRows=0;
}

Query::~Query()
{
    // Destroy Input Vars...
    std::set<Memory::Abstract::Var *> ownedVars;
    for (auto & i : InputVars)
    {
        ownedVars.insert(i.second);
    }
    for (auto *value : ownedVars)
    {
        delete value;
    }

    InputVars.clear();

    clearDestroyableStringsForInput();
    clearDestroyableStringsForResults();

    if (mtDatabaseLock)
    {
        mtDatabaseLock->unlock();
    }

    // Detach last: the connector must outlive all cleanup and its database lock.
    if (sqlConnector)
    {
        ((SQLConnector *)sqlConnector)->detachQuery(this);
    }
}

bool Query::setPreparedSQLQuery(const std::string &value, const std::map<std::string, Memory::Abstract::Var *> &vars)
{
    query = value;

    if (!bindInputVars(vars))
    {
        return false;
    }

    return true;
}

bool Query::bindInputVars(const std::map<std::string, Mantids::Memory::Abstract::Var *> &vars)
{
    if (vars.empty())
    {
        return true;
    }
    if (bBindInputVars)
    {
        throw std::runtime_error("Don't call bindInputVars twice.");
    }
    bBindInputVars = true;
    InputVars = vars;
    for (const auto &value : InputVars)
    {
        if (!value.second)
        {
            lastSQLError = "Null input variable pointer.";
            return false;
        }
    }
    return postBindInputVars();
}

bool Query::bindResultVars(const std::vector<Mantids::Memory::Abstract::Var *> &vars)
{
    if (vars.empty())
    {
        return true;
    }
    if (bBindResultVars)
    {
        throw std::runtime_error("Don't call bindResultVars twice.");
    }
    bBindResultVars = true;
    resultVars = vars;
    for (auto *value : resultVars)
    {
        if (!value)
        {
            lastSQLError = "Null result variable pointer.";
            return false;
        }
    }
    return postBindResultVars();
}

std::string Query::getLastSQLError() const
{
    return lastSQLError;
}

int Query::getLastSQLReturnValue() const
{
    return lastSQLReturnValue;
}

unsigned long long Query::getLastInsertRowID() const
{
    return lastInsertRowID;
}

bool Query::getFetchLastInsertRowID() const
{
    return bFetchLastInsertRowID;
}

void Query::setFetchLastInsertRowID(bool value)
{
    bFetchLastInsertRowID = value;
}

bool Query::exec(const ExecType &execType)
{
    return exec0(execType,false);
}

bool Query::step()
{
    if (resultParsingFailed)
    {
        return false;
    }
    clearDestroyableStringsForResults();
    isNull.clear();
    if (!step0())
    {
        return false;
    }
    // Drivers only flag SQL NULL; discard values inherited from a previous row.
    for (size_t column = 0; column < resultVars.size(); ++column)
    {
        if (getIsNull(column))
        {
            DatabaseInternals::clearNullResultValue(resultVars[column]);
        }
    }
    return true;
}

bool Query::setStringListResult(Memory::Abstract::Var *var, const std::string &value, size_t column)
{
    auto *list = ABSTRACT_PTR_AS(STRINGLIST, var);
    if (list->fromString(value))
    {
        return true;
    }
    // Invalid CSV must not expose the previous row as the current result.
    list->setValue({});
    lastSQLError = "Malformed STRINGLIST result at column " + std::to_string(column);
    resultParsingFailed = true;
    return false;
}

bool Query::getIsNull(const size_t &column)
{
    if (column >= isNull.size())
    {
        return true;
    }
    return isNull[column];
}

bool Query::replaceFirstKey(std::string &sqlQuery, std::list<std::string> &keysIn, std::vector<std::string> &keysOutByPos, const std::string replaceBy)
{
    const std::string driver = sqlConnector ? ((SQLConnector *)sqlConnector)->driverName() : "";
    for (size_t pos=0; pos<sqlQuery.size(); pos++)
    {
        const char character = sqlQuery[pos];
        // Quoted SQL and comments cannot contain bind parameters.
        if (character=='\'' || character=='"' || character=='`' || (character=='[' && driver=="SQLITE3"))
        {
            const char closing = character=='[' ? ']' : character;
            // Backticks delimit identifiers; backslashes do not escape their closing quote.
            const bool backslash = (driver=="MARIADB" && character!='`') ||
                    (character=='\'' && pos>0 && (sqlQuery[pos-1]=='E' || sqlQuery[pos-1]=='e') &&
                     (pos==1 || !DatabaseInternals::isIdentifierCharacter(sqlQuery[pos-2])));
            while (++pos<sqlQuery.size())
            {
                if (backslash && sqlQuery[pos]=='\\' && pos+1<sqlQuery.size())
                {
                    pos++;
                }
                else if (sqlQuery[pos]==closing)
                {
                    if (pos+1<sqlQuery.size() && sqlQuery[pos+1]==closing)
                    {
                        pos++;
                    }
                    else
                    {
                        break;
                    }
                }
            }
            continue;
        }
        // MariaDB requires whitespace or a control character after a double dash.
        const bool dashComment = sqlQuery.compare(pos,2,"--")==0 &&
                (driver!="MARIADB" || pos+2==sqlQuery.size() ||
                 std::isspace(sqlQuery[pos+2],std::locale::classic()) ||
                 std::iscntrl(sqlQuery[pos+2],std::locale::classic()));
        if (dashComment || (character=='#' && driver=="MARIADB"))
        {
            pos = sqlQuery.find_first_of("\r\n",pos);
            if (pos==std::string::npos)
            {
                break;
            }
            continue;
        }
        if (sqlQuery.compare(pos,2,"/*")==0)
        {
            size_t depth = 1;
            pos += 2;
            while (pos<sqlQuery.size() && depth)
            {
                if (sqlQuery.compare(pos,2,"*/")==0)
                {
                    depth--;
                    pos += 2;
                }
                else if (driver=="PGSQL" && sqlQuery.compare(pos,2,"/*")==0)
                {
                    depth++;
                    pos += 2;
                }
                else
                {
                    pos++;
                }
            }
            pos--;
            continue;
        }
        // PostgreSQL dollar-quoted strings may contain ordinary quote characters.
        if (character=='$' && driver=="PGSQL")
        {
            const size_t end = sqlQuery.find('$',pos+1);
            if (end!=std::string::npos && sqlQuery.find_first_not_of(
                        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_",pos+1)>=end)
            {
                const std::string delimiter = sqlQuery.substr(pos,end-pos+1);
                const size_t closing = sqlQuery.find(delimiter,end+1);
                if (closing==std::string::npos)
                {
                    break;
                }
                pos = closing+delimiter.size()-1;
                continue;
            }
        }

        std::string firstKeyFound;
        for (const auto &key : keysIn)
        {
            if (key.empty() || key==replaceBy || sqlQuery.compare(pos,key.size(),key)!=0)
            {
                continue;
            }
            const size_t end = pos+key.size();
            if ((pos>0 && (DatabaseInternals::isIdentifierCharacter(sqlQuery[pos-1]) ||
                           (key[0]==':' && sqlQuery[pos-1]==':'))) ||
                    (end<sqlQuery.size() && DatabaseInternals::isIdentifierCharacter(key.back()) &&
                     DatabaseInternals::isIdentifierCharacter(sqlQuery[end])))
            {
                continue;
            }
            if (key.size()>firstKeyFound.size())
            {
                firstKeyFound = key;
            }
        }
        if (!firstKeyFound.empty())
        {
            keysOutByPos.push_back(firstKeyFound);
            sqlQuery.replace(pos,firstKeyFound.size(),replaceBy);
            return true;
        }
    }
    return false;
}

std::string *Query::createDestroyableStringForInput(const std::string &str)
{
    std::string * i = new std::string;
    *i = str;
    destroyableStringsForInput.push_back(i);
    return i;
}

void Query::clearDestroyableStringsForInput()
{
    // Destroy strings.
    for (auto * i : destroyableStringsForInput)
    {
        delete i;
    }
    destroyableStringsForInput.clear();
}

std::string *Query::createDestroyableStringForResults(const std::string &str)
{
    std::string * i = new std::string;
    *i = str;
    destroyableStringsForResults.push_back(i);
    return i;
}

void Query::clearDestroyableStringsForResults()
{
    // Destroy strings.
    for (auto * i : destroyableStringsForResults)
    {
        delete i;
    }
    destroyableStringsForResults.clear();
}

uint64_t Query::getAffectedRows() const
{
    return affectedRows;
}

uint64_t Query::getNumRows() const
{
    return numRows;
}

bool Query::setSqlConnector(void *value, std::timed_mutex *mtDatabaseLock, const uint64_t &milliseconds)
{
    this->mtDatabaseLock = mtDatabaseLock;
    sqlConnector = value;

    // Adquire the lock here (some DB's can only handle one query at time)
    if (milliseconds == 0)
    {
        mtDatabaseLock->lock();
    }
    else
    {
        if (mtDatabaseLock->try_lock_for( std::chrono::milliseconds(milliseconds) ))
        {
            return true;
        }
        else
        {
            // No need to unlock at the end...
            this->mtDatabaseLock = nullptr;
            return false;
        }
    }
    return true;
}
