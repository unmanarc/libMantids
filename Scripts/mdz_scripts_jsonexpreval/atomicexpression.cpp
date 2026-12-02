#include "atomicexpression.h"

#include <string>

#include <boost/algorithm/string/predicate.hpp>

using namespace std;
using namespace Mantids::Scripts::Expressions;

AtomicExpression::AtomicExpression(std::vector<string> *staticTexts)
    : left(staticTexts)
    , right(staticTexts)
{
    evalOperator = EVAL_OPERATOR_UNDEFINED;
    ignoreCase = false;
    negativeExpression = false;
    setStaticTexts(staticTexts);
}

bool AtomicExpression::compile(std::string expr)
{
    evalOperator = EVAL_OPERATOR_UNDEFINED;
    negativeExpression = false;
    ignoreCase = false;
    left.setExpr("");
    right.setExpr("");
    if (boost::starts_with(expr, "!"))
    {
        negativeExpression = true;
        expr = expr.substr(1);
    }
    if (boost::starts_with(expr, "i"))
    {
        ignoreCase = true;
        expr = expr.substr(1);
    }
    this->expr = expr;

    if (substractExpressions("^IS_EQUAL\\(([^,]+),([^\\)]+)\\)$", EVAL_OPERATOR_ISEQUAL))
    {
    }
    else if (substractExpressions("^REGEX_MATCH\\(([^,]+),([^\\)]+)\\)$", EVAL_OPERATOR_REGEXMATCH))
    {
    }
    else if (substractExpressions("^CONTAINS\\(([^,]+),([^\\)]+)\\)$", EVAL_OPERATOR_CONTAINS))
    {
    }
    else if (substractExpressions("^STARTS_WITH\\(([^,]+),([^\\)]+)\\)$", EVAL_OPERATOR_STARTSWITH))
    {
    }
    else if (substractExpressions("^ENDS_WITH\\(([^,]+),([^\\)]+)\\)$", EVAL_OPERATOR_ENDSWITH))
    {
    }
    else if (substractExpressions("^IS_NULL\\(([^\\)]+)\\)$", EVAL_OPERATOR_ISNULL))
    {
    }
    else
    {
        evalOperator = EVAL_OPERATOR_UNDEFINED;
        negativeExpression = false;
        return false;
    }

    return true;
}

bool AtomicExpression::evaluate(const json &values)
{
    if (evalOperator == EVAL_OPERATOR_UNDEFINED)
    {
        return false;
    }
    // The left operand is always input data, including for REGEX_MATCH.
    std::set<std::string> lvalues = left.resolve(values, false, ignoreCase);
    std::set<std::string> rvalues = right.resolve(values, false, ignoreCase);

    switch (evalOperator)
    {
    case EVAL_OPERATOR_UNDEFINED:
        return calcNegative(false);
    case EVAL_OPERATOR_ENDSWITH:
        for (const std::string &lvalue : lvalues)
        {
            for (const std::string &rvalue : rvalues)
            {
                if (ignoreCase && boost::iends_with(lvalue, rvalue))
                {
                    return calcNegative(true);
                }
                else if (!ignoreCase && boost::ends_with(lvalue, rvalue))
                {
                    return calcNegative(true);
                }
            }
        }
        return calcNegative(false);
    case EVAL_OPERATOR_STARTSWITH:
        for (const std::string &lvalue : lvalues)
        {
            for (const std::string &rvalue : rvalues)
            {
                if (ignoreCase && boost::istarts_with(lvalue, rvalue))
                {
                    return calcNegative(true);
                }
                else if (!ignoreCase && boost::starts_with(lvalue, rvalue))
                {
                    return calcNegative(true);
                }
            }
        }
        return calcNegative(false);
    case EVAL_OPERATOR_ISEQUAL:
        for (const std::string &rvalue : rvalues)
        {
            if (!ignoreCase && lvalues.find(rvalue) != lvalues.end())
            {
                return calcNegative(true);
            }
            else if (ignoreCase)
            {
                for (const std::string &lvalue : lvalues)
                {
                    if (boost::iequals(rvalue, lvalue))
                    {
                        return calcNegative(true);
                    }
                }
            }
        }
        return calcNegative(false);
    case EVAL_OPERATOR_ISNULL:
        return calcNegative(lvalues.empty());
    case EVAL_OPERATOR_CONTAINS:
        for (const std::string &lvalue : lvalues)
        {
            for (const std::string &rvalue : rvalues)
            {
                if (!ignoreCase && boost::contains(lvalue, rvalue))
                {
                    return calcNegative(true);
                }
                else if (ignoreCase && boost::icontains(lvalue, rvalue))
                {
                    return calcNegative(true);
                }
            }
        }
        return calcNegative(false);
    case EVAL_OPERATOR_REGEXMATCH:
        // JSON paths may supply multiple patterns or change between calls.
        for (const std::string &rvalue : rvalues)
        {
            try
            {
                right.recompileRegex(rvalue, ignoreCase);
            }
#ifdef USE_STD_REGEX
            catch (const std::regex_error &)
#else
            catch (const boost::regex_error &)
#endif
            {
                // An invalid pattern cannot match an input value.
                continue;
            }
            for (const std::string &lvalue : lvalues)
            {
#ifdef USE_STD_REGEX
                if (std::regex_match(lvalue, *right.getRegexp()))
#else
                if (boost::regex_match(lvalue, *right.getRegexp()))
#endif
                {
                    return calcNegative(true);
                }
            }
        }
        return calcNegative(false);
    }
    return calcNegative(false);
}

bool AtomicExpression::calcNegative(bool r)
{
    if (negativeExpression)
    {
        return !r;
    }
    return r;
}

bool AtomicExpression::substractExpressions(const std::string &regex, const eEvalOperator &op)
{
#ifdef USE_STD_REGEX
    std::regex exOperatorEqual(regex);
    std::smatch whatDataDecomposed;
#else
    boost::regex exOperatorEqual(regex);
    boost::match_results<std::string::const_iterator> whatDataDecomposed;
#endif

    // Use the selected backend's default search flags.
#ifdef USE_STD_REGEX
    std::regex_constants::match_flag_type flags = std::regex_constants::match_default;
#else
    boost::match_flag_type flags = boost::match_default;
#endif

    // Match the complete operator and extract its operands.
    std::string::const_iterator start = expr.begin();
    std::string::const_iterator end = expr.end();

#ifdef USE_STD_REGEX
    if (std::regex_search(start, end, whatDataDecomposed, exOperatorEqual, flags))
#else
    if (boost::regex_search(start, end, whatDataDecomposed, exOperatorEqual, flags))
#endif
    {
        left.setExpr(std::string(whatDataDecomposed[1].first, whatDataDecomposed[1].second));

        // IS_NULL has no right operand.
        if (op != EVAL_OPERATOR_ISNULL)
        {
            right.setExpr(std::string(whatDataDecomposed[2].first, whatDataDecomposed[2].second));
        }
        else
        {
            right.setExpr("");
        }

        // Reject invalid operands before publishing the operator.
        if (!left.calcMode())
        {
            return false;
        }
        if (!right.calcMode())
        {
            return false;
        }

        evalOperator = op;

        return true;
    }

    return false;
}

void AtomicExpression::setStaticTexts(std::vector<std::string> *value)
{
    staticTexts = value;
    left.staticTexts = value;
    right.staticTexts = value;
    left.setRegexp(nullptr);
    right.setRegexp(nullptr);
}
