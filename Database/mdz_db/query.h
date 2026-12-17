#ifndef QUERY_H
#define QUERY_H

#include <mdz_mem_vars/a_var.h>
#include <map>
#include <list>
#include <vector>
#include <mutex>
#include <string>

namespace Mantids { namespace Database {

class Query
{
public:
    enum ExecType
    {
        EXEC_TYPE_SELECT,
        EXEC_TYPE_INSERT
    };

    /** @brief Initialize an unbound query with empty result counters. */
    Query();
    /** @brief Release owned inputs, temporary buffers and the connector lock. */
    virtual ~Query();

    // Internal functions (don't use):
    /** @brief Attach the connector and acquire its lock within the requested timeout. */
    bool setSqlConnector(void *value, std::timed_mutex * mtDatabaseLock, const uint64_t & milliseconds);

    // Query Prepare:
    /** @brief Set SQL text and transfer ownership of the supplied input variables. */
    bool setPreparedSQLQuery(const std::string &value, const std::map<std::string,Memory::Abstract::Var *> & vars = {} );
    /** @brief Take ownership of non-null input variables and bind them once. */
    bool bindInputVars(const std::map<std::string, Memory::Abstract::Var *> &vars);
    /** @brief Bind caller-owned, non-null output variables once. */
    bool bindResultVars(const std::vector<Memory::Abstract::Var *> & vars);   
    bool getFetchLastInsertRowID() const;
    void setFetchLastInsertRowID(bool value);

    // TODO:
    // bool enqueue( void (*_callback)(Query *) = nullptr );

    // Query Execution:
    bool exec(const ExecType & execType);

    // GET ROW FROM SELECT Results:
    /**
     * @brief Fetch a row, clearing NULL outputs to empty, zero or null storage.
     * @details Column NULL flags remain available through getIsNull(). PTR text owns
     * its storage after query destruction. Malformed CSV clears STRINGLIST outputs
     * and returns false with a diagnostic in getLastSQLError().
     */
    bool step();

    /** @brief Return the current row's null flag, or true for an unavailable column. */
    bool getIsNull(const size_t & column);
    unsigned long long getLastInsertRowID() const;

    // Error Management:
    std::string getLastSQLError() const;
    int getLastSQLReturnValue() const;

    /**
     * @brief getNumRows Get the retrieved rows count on SELECT statement
     * warning: does not apply to sqlite3
     * @return number of rows retrieved by the select statement
     */
    uint64_t getNumRows() const;
    /**
     * @brief getAffectedRows Get Affected Rows by INSERT/UPDATE/DELETE commands
     * @return number of affected rows.
     */
    uint64_t getAffectedRows() const;

protected:
    virtual bool exec0(const ExecType & execType, bool recursion)=0;
    virtual bool step0() = 0;

    virtual bool postBindInputVars() { return true; }
    virtual bool postBindResultVars() { return true; }

    /**
     * @brief Parse CSV output, clearing stale data and reporting malformed input.
     * @param var Bound STRINGLIST variable.
     * @param value Column text, including any embedded null bytes.
     * @param column Zero-based column index for diagnostics.
     * @return True on successful parsing.
     */
    bool setStringListResult(Memory::Abstract::Var *var, const std::string &value, size_t column);

    /** @brief Replace the first complete named parameter outside SQL quotes and comments. */
    bool replaceFirstKey(std::string &sqlQuery, std::list<std::string> &keysIn, std::vector<std::string> &keysOutByPos, const std::string replaceBy);

    std::string *createDestroyableStringForInput(const std::string &str);
    /** @brief Release all temporary input strings; repeated cleanup is supported. */
    void clearDestroyableStringsForInput();

    std::string *createDestroyableStringForResults(const std::string &str);
    /** @brief Release temporary result strings before fetching another row. */
    void clearDestroyableStringsForResults();

    // Query:
    bool bBindInputVars, bBindResultVars;
    std::map<std::string,Memory::Abstract::Var *> InputVars;
    std::string query;
    bool bFetchLastInsertRowID;

    // Internals:
    void * sqlConnector;

    // Errors:
    std::string lastSQLError;
    int lastSQLErrno;
    int lastSQLReturnValue;

    // Results:
    std::vector<bool> isNull;
    std::vector<Memory::Abstract::Var *> resultVars;
    unsigned long long lastInsertRowID;
    uint64_t numRows;
    uint64_t affectedRows;
    std::timed_mutex * mtDatabaseLock;

private:
    // A malformed result terminates iteration consistently across database drivers.
    bool resultParsingFailed = false;

    // Memory cleaning:
    std::list<std::string *> destroyableStringsForInput, destroyableStringsForResults;

};

}}

#endif // QUERY_H
