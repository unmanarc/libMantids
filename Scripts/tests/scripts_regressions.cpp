#include <mdz_scripts_jsonexpreval/jsoneval.h>

#include <iostream>
#include <stdexcept>

using namespace Mantids::Scripts::Expressions;

namespace ScriptsTests {

/** @brief Report regressions even in builds without assertions. */
void require(bool result, const char *message)
{
    if (!result)
    {
        throw std::runtime_error(message);
    }
}

/** @brief Reject malformed groups and propagate nested compiler failures. */
void compilation()
{
    const char *invalid[] = {
        "(", "((IS_EQUAL(1,1))", "IS_EQUAL(1,1))", "(garbage)",
        "!(garbage)", "IS_EQUAL(1,1) || (garbage)",
        "IS_EQUAL(1,1) || ", "IS_EQUAL(1,1) && IS_EQUAL(2,2) || IS_EQUAL(3,3)"
    };
    for (const char *expr : invalid)
    {
        JSONEval evaluator(expr);
        require(!evaluator.getIsCompiled(), "malformed expression compiled");
        require(!evaluator.getLastCompilerError().empty(), "missing compiler error");
        require(!evaluator.evaluate(json()), "failed compilation evaluated successfully");
    }
    JSONEval grouped("(IS_EQUAL(1,1) && !IS_EQUAL(1,2)) || IS_EQUAL(2,3)");
    require(grouped.getIsCompiled() && grouped.evaluate(json()), "valid nested expression");
    JSONEval quoted("IS_EQUAL(\"(a, b) && x\",\"(a, b) && x\")");
    require(quoted.getIsCompiled() && quoted.evaluate(json()), "quoted delimiters");
}

/** @brief Replace old syntax trees, errors, flags and regular expressions. */
void recompilation()
{
    JSONEval evaluator;
    require(evaluator.compile("IS_EQUAL(1,1)"), "initial compile");
    require(evaluator.getIsCompiled(), "compile updates status");
    require(evaluator.compile("IS_EQUAL(1,2)"), "second compile");
    require(!evaluator.evaluate(json()), "old expression retained");
    require(!evaluator.compile("IS_EQUAL(1,1) || garbage"), "invalid recompile");
    require(!evaluator.getIsCompiled() && !evaluator.evaluate(json()), "partial expression evaluated");
    require(evaluator.compile("!(IS_EQUAL(1,2))"), "recover after compiler failure");
    require(evaluator.getLastCompilerError().empty() && evaluator.evaluate(json()), "compiler recovery");
    for (unsigned int i=0; i<50; i++)
    {
        require(evaluator.compile("(IS_EQUAL(\"a\",\"a\"))"), "repeated group compilation");
        require(evaluator.evaluate(json()), "repeated group evaluation");
    }

    std::vector<std::string> texts = {"Alpha", "alpha", "a.*", "b.*"};
    AtomicExpression atomic(&texts);
    require(atomic.compile("!iIS_EQUAL(_STATIC_0,_STATIC_1)"), "atomic flags");
    require(!atomic.evaluate(json()), "negative case-insensitive comparison");
    require(atomic.compile("IS_EQUAL(1,1)") && atomic.evaluate(json()), "reset negation");
    require(atomic.compile("IS_EQUAL(_STATIC_0,_STATIC_1)") && !atomic.evaluate(json()), "reset case flag");
    require(atomic.compile("REGEX_MATCH(_STATIC_1,_STATIC_2)") && atomic.evaluate(json()), "first regex");
    require(atomic.compile("REGEX_MATCH(_STATIC_1,_STATIC_3)") && !atomic.evaluate(json()), "replace regex");
    require(!atomic.compile("garbage") && !atomic.evaluate(json()), "failed atomic compilation");
}

/** @brief Match literal and JSON operands using both regular expression backends. */
void regex()
{
    JSONEval literal("REGEX_MATCH(\"abc\",\"a.*\")");
    require(literal.getIsCompiled() && literal.evaluate(json()), "literal regex input");
    JSONEval numeric("REGEX_MATCH(123,\"[0-9]+\")");
    require(numeric.evaluate(json()), "numeric regex input");
    JSONEval insensitive("iREGEX_MATCH(\"ABC\",\"a.*\")");
    require(insensitive.evaluate(json()), "case-insensitive regex");
    JSONEval dynamic("REGEX_MATCH($.value,$.pattern)");
    json values;
    values["value"] = "abc";
    values["pattern"] = "a.*";
    require(dynamic.evaluate(values), "JSON regex pattern");
    values["pattern"] = "b.*";
    require(!dynamic.evaluate(values), "updated JSON regex pattern");
    values["pattern"] = json(Json::arrayValue);
    values["pattern"].append("b.*");
    values["pattern"].append("a.*");
    require(dynamic.evaluate(values), "array of JSON regex patterns");
    JSONEval invalid("REGEX_MATCH(\"abc\",\"[\")");
    require(!invalid.evaluate(json()), "invalid regex must not throw");
}

/** @brief Validate static indices and handle JSON arrays without scalar conversion errors. */
void sides()
{
    std::vector<std::string> texts = {"first"};
    AtomicExpressionSide side(&texts);
    const char *invalid[] = {"_STATIC_", "_STATIC_x", "_STATIC_0x", "_STATIC_-1", "_STATIC_99999999999999999999999999"};
    for (const char *expr : invalid)
    {
        side.setExpr(expr);
        require(!side.calcMode(), "invalid static reference accepted");
    }
    AtomicExpressionSide noTexts(nullptr);
    noTexts.setExpr("_STATIC_0");
    require(!noTexts.calcMode(), "missing static text storage");
    JSONEval array("IS_EQUAL($.items,\"ok\")");
    json values;
    values["items"] = json(Json::arrayValue);
    values["items"].append(json());
    values["items"].append(json(Json::objectValue));
    values["items"].append("ok");
    require(array.evaluate(values), "array scalar resolution");
    JSONEval nullItem("IS_EQUAL($.items,\"\")");
    require(nullItem.evaluate(values), "preserve null array member as empty string");
    values["items"] = json(Json::objectValue);
    require(!array.evaluate(values), "object resolution must not throw");
    JSONEval missing("IS_NULL($.missing)");
    require(missing.evaluate(values), "missing JSON value");
    std::vector<std::string> replacement = {"second"};
    AtomicExpression atomic(&texts);
    atomic.setStaticTexts(&replacement);
    require(atomic.compile("IS_EQUAL(_STATIC_0,$.value)"), "replace static storage");
    values["value"] = "second";
    require(atomic.evaluate(values), "expression sides use replacement storage");
}

}

/** @brief Execute one isolated regression group. */
int main(int argc, char *argv[])
{
    try
    {
        std::string test = argc>1 ? argv[1] : "";
        if (test == "compile")
        {
            ScriptsTests::compilation();
        }
        else if (test == "recompile")
        {
            ScriptsTests::recompilation();
        }
        else if (test == "regex")
        {
            ScriptsTests::regex();
        }
        else if (test == "sides")
        {
            ScriptsTests::sides();
        }
        else
        {
            throw std::runtime_error("unknown test group");
        }
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << std::endl;
        return 1;
    }
    return 0;
}
