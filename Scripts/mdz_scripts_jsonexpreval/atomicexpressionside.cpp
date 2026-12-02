#include "atomicexpressionside.h"
#include <boost/algorithm/string.hpp>
#include <boost/lexical_cast.hpp>
#include <json/value.h>

using namespace Mantids::Scripts::Expressions;

using namespace std;

AtomicExpressionSide::AtomicExpressionSide(vector<string> *staticTexts)
{
    this->staticTexts = staticTexts;
    mode=EXPR_MODE_UNDEFINED;
    regexp = nullptr;
}

AtomicExpressionSide::~AtomicExpressionSide()
{
    delete regexp;
}

bool AtomicExpressionSide::calcMode()
{
    mode=EXPR_MODE_UNDEFINED;
    if (expr.empty())
    {
        mode=EXPR_MODE_NULL;
    }
    else if (expr.at(0)=='$')
    {
        mode=EXPR_MODE_JSONPATH;
    }
    else if (expr.find_first_not_of("0123456789") == string::npos)
    {
        mode=EXPR_MODE_NUMERIC;
    }
    else if (boost::starts_with(expr,"_STATIC_") && staticTexts)
    {
        std::string index = expr.substr(8);
        if (index.empty() || index.find_first_not_of("0123456789") != string::npos)
        {
            return false;
        }
        try
        {
            staticIndex = boost::lexical_cast<uint32_t>(index);
        }
        catch (const boost::bad_lexical_cast &)
        {
            return false;
        }
        if (staticIndex >= staticTexts->size())
        {
            return false;
        }
        mode=EXPR_MODE_STATIC_STRING;
    }
    else
    {
        mode=EXPR_MODE_UNDEFINED;
        return false;
    }
    return true;
}

string AtomicExpressionSide::getExpr() const
{
    return expr;
}

void AtomicExpressionSide::setExpr(const string &value)
{
    delete regexp;
    regexp = nullptr;
    mode = EXPR_MODE_UNDEFINED;
    expr = value;
    boost::trim(expr);
}

set<string> AtomicExpressionSide::resolve(const json &v, bool resolveRegex, bool ignoreCase)
{
    switch (mode)
    {
    case EXPR_MODE_JSONPATH:
    {
        Json::Path path(expr.substr(1));
        json result = path.resolve(v);
        set<string> res;

        if (!result.isNull() && !result.isArray() && !result.isObject())
        {
            res.insert( result.asString() );
        }
        else if (result.isArray())
        {
            for (Json::ArrayIndex i=0; i<result.size();i++)
            {
                const json & item = result[i];
                // Only scalar array members have a string representation.
                if (!item.isArray() && !item.isObject())
                {
                    res.insert(item.asString());
                }
            }
        }
        if (resolveRegex && !res.empty())
        {
            recompileRegex(*res.begin(), ignoreCase);
        }
        else if (resolveRegex)
        {
            delete regexp;
            regexp = nullptr;
        }
        return res;
    }
    case EXPR_MODE_STATIC_STRING:
        if (!staticTexts || staticIndex >= staticTexts->size())
        {
            return {};
        }
        if (resolveRegex)
        {
            recompileRegex((*staticTexts)[staticIndex], ignoreCase);
            return {};
        }
        else
        {
            return { (*staticTexts)[staticIndex] };
        }
    case EXPR_MODE_NUMERIC:
        if (resolveRegex)
        {
            recompileRegex(expr, ignoreCase);
            return {};
        }
        else
        {
            return { expr };
        }
    case EXPR_MODE_NULL:
    case EXPR_MODE_UNDEFINED:
    default:
        return {};
    }
}

#ifdef USE_STD_REGEX
std::regex *AtomicExpressionSide::getRegexp() const
{
    return regexp;
}
void AtomicExpressionSide::setRegexp(std::regex *value)
{
    if (regexp != value)
    {
        delete regexp;
        regexp = value;
    }
}
#else
boost::regex *AtomicExpressionSide::getRegexp() const
{
    return regexp;
}
void AtomicExpressionSide::setRegexp(boost::regex *value)
{
    if (regexp != value)
    {
        delete regexp;
        regexp = value;
    }
}
#endif


Mantids::Scripts::Expressions::AtomicExpressionSide::eExpressionSideMode AtomicExpressionSide::getMode() const
{
    return mode;
}

set<string> AtomicExpressionSide::recompileRegex(const string &r, bool ignoreCase)
{
#ifdef USE_STD_REGEX
    std::regex_constants::syntax_option_type flags = ignoreCase ? (std::regex_constants::extended | std::regex_constants::icase) : std::regex_constants::extended;
#else
    boost::regex::flag_type flags = ignoreCase ? (boost::regex::extended | boost::regex::icase) : boost::regex::extended;
#endif
    // Keep literal patterns cached; JSON path patterns can change on every call.
    if (regexp && mode != EXPR_MODE_JSONPATH && regexp->flags() == flags)
    {
        return {};
    }
    delete regexp;
    regexp = nullptr;
#ifdef USE_STD_REGEX
    regexp = new std::regex(r, flags);
#else
    regexp = new boost::regex(r, flags);
#endif
    return {};
}
