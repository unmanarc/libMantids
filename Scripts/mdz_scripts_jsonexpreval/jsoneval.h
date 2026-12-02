#ifndef JSONEXPREVAL_H
#define JSONEXPREVAL_H

#include "atomicexpression.h"
#include <mdz_hlp_functions/json.h>

namespace Mantids { namespace Scripts { namespace Expressions {

class JSONEval
{
public:

    enum eEvalMode {
        EVAL_MODE_OR,
        EVAL_MODE_AND,
        EVAL_MODE_UNDEFINED
    };

    JSONEval();
    JSONEval(const std::string & expr);
    JSONEval(const std::string & expr, std::vector<std::string> * staticTexts, bool negativeExpression);
    ~JSONEval();

    /** @brief Replace the compiled expression; failed compilation disables evaluation. */
    bool compile( std::string expr );
    /** @brief Evaluate the compiled expression, or return false when compilation failed. */
    bool evaluate( const json & values );

    std::string getLastCompilerError() const;

    bool getIsCompiled() const;

private:

    bool calcNegative(bool r);

    /**
     * @brief detectSubExpr Detect and replace sub expression
     * @param expr expression string (without quotes)
     * @return Next scan position, expr.size() if finished, or expr.size()+1 on failure.
     */
    size_t detectSubExpr(std::string & expr, size_t start);

    std::string expression, lastError;
    std::vector<std::string> * staticTexts;
    std::vector<JSONEval *> subExpressions;
    std::vector<std::pair<AtomicExpression *,size_t>> atomExpressions;

    bool staticTextsOwner;
    bool negativeExpression;

    bool isCompiled;

    eEvalMode evalMode;
};

}}}

#endif // JSONEXPREVAL_H
