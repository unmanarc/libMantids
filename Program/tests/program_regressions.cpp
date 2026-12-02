#include <mdz_prg_service/globalarguments.h>
#include <mdz_prg_logs/applog.h>
#include <mdz_prg_logs/rpclog.h>
#include <mdz_mem_vars/a_string.h>

#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <sys/wait.h>
#include <unistd.h>

using namespace Mantids::Application::Arguments;
using namespace Mantids::Application::Logs;
using namespace Mantids::Memory::Abstract;

namespace ProgramTests {

/** @brief Report regressions without relying on enabled assertions. */
void require(bool result, const char *message)
{
    if (!result)
    {
        throw std::runtime_error(message);
    }
}

/** @brief Supply writable argument storage to getopt. */
bool parse(GlobalArguments &arguments, std::vector<std::string> values)
{
    std::vector<char *> argv;
    for (std::string &value : values)
    {
        argv.push_back(&value[0]);
    }
    argv.push_back(nullptr);
    return arguments.parseCommandLineOptions(values.size(),argv.data());
}

/** @brief Exercise repeated parsing, defaults, repeated values and independently sized tables. */
void arguments()
{
    GlobalArguments first;
    require(first.addCommandLineOption("Test", 'a', "alpha", "Alpha", "default", Var::TYPE_STRING), "register alpha");
    require(parse(first,{"test", "--alpha=one", "-a", "two"}), "parse repeated values");
    require(first.getCommandLineOptionValues("alpha").size()==2, "repeated option values");
    require(parse(first,{"test"}), "parse defaults again");
    require(first.getCommandLineOptionValue("alpha")->toString()=="default", "old values retained");
    GlobalArguments second;
    for (unsigned int i=0; i<20; i++)
    {
        require(second.addCommandLineOption("Test", 0, "option"+std::to_string(i), "Option", "", Var::TYPE_STRING), "register long option");
    }
    require(second.addCommandLineOption("Test", 'b', "boolean", "Boolean", "0", Var::TYPE_BOOL), "register boolean");
    require(parse(second,{"test", "--option19=value", "-b"}), "parse second instance");
    require(second.getCommandLineOptionValue("option19")->toString()=="value", "long-only value");
    require(second.getCommandLineOptionBooleanValue("boolean"), "optional boolean argument");
    require(parse(first,{"test", "-a", "three"}), "return to first instance");
    require(first.getCommandLineOptionValue("alpha")->toString()=="three", "first instance value");
    GlobalArguments shortOnly;
    require(shortOnly.addCommandLineOption("Test", 'x', "", "X", "", Var::TYPE_STRING), "register short-only x");
    require(shortOnly.addCommandLineOption("Test", 'y', "", "Y", "", Var::TYPE_STRING), "register short-only y");
    require(parse(shortOnly,{"test", "-x", "one", "-y", "two"}), "parse short-only options");
    require(shortOnly.getCommandLineOptionValue("y")->toString()=="two", "short-only value");
}

/** @brief Reject unknown arguments instead of silently starting with defaults. */
void unknown()
{
    GlobalArguments options;
    options.addCommandLineOption("Test", 'k', "known", "Known", "", Var::TYPE_STRING);
    require(!parse(options,{"test", "--unknown"}), "unknown argument accepted");
    require(!parse(options,{"test", "-z"}), "unknown short argument accepted");
}

/** @brief Reject missing values and missing mandatory options. */
void missing()
{
    GlobalArguments options;
    options.addCommandLineOption("Test", 'r', "required", "Required", "", Var::TYPE_STRING, true);
    require(!parse(options,{"test"}), "missing mandatory argument accepted");
    require(!parse(options,{"test", "-r"}), "missing short value accepted");
    require(parse(options,{"test", "--required=value"}), "valid required argument");
}

/** @brief Report short-option conversion failures without using a long-option index. */
void invalid()
{
    GlobalArguments options;
    options.addCommandLineOption("Test", 'i', "ip", "IP", "127.0.0.1", Var::TYPE_IPV4);
    require(!parse(options,{"test", "-i", "invalid"}), "invalid short value accepted");
    require(parse(options,{"test", "-i", "192.0.2.1"}), "valid short value rejected");
}

/** @brief Keep caller-owned static variables and reject duplicate registration. */
void variables()
{
    GlobalArguments options;
    STRING value;
    STRING other;
    require(options.addStaticVariable("value", &value), "new static variable rejected");
    require(options.getStaticVariable("value")==&value, "registered static variable missing");
    require(!options.addStaticVariable("value", &other), "duplicate static variable accepted");
    require(options.getStaticVariable("value")==&value, "duplicate replaced static variable");
    require(!options.getStaticVariable("missing"), "unknown static variable");
}

/** @brief Round-trip shell quoting and short-only options through an actual shell. */
void bash()
{
    GlobalArguments options;
    const std::string value = "a'b c\\d$literal";
    options.addCommandLineOption("Test", 's', "", "String", "", Var::TYPE_STRING);
    options.addCommandLineOption("Test", 'b', "", "Boolean", "0", Var::TYPE_BOOL);
    options.addCommandLineOption("Test", 0, "long", "Long", "", Var::TYPE_STRING);
    require(parse(options,{"test", "-s", value, "-b", "--long="+value}), "parse shell test values");
    std::string command = "set -- " + options.getCurrentProgramOptionsValuesAsBashLine() + "; printf '%s\\n' \"$@\"";
    FILE *shell = popen(command.c_str(), "r");
    require(shell!=nullptr, "open shell");
    std::vector<std::string> values = {"test"};
    char buffer[1024];
    while (fgets(buffer,sizeof(buffer),shell))
    {
        std::string arg(buffer);
        arg.erase(arg.size()-1);
        values.push_back(arg);
    }
    require(pclose(shell)==0, "shell quoting failed");
    require(parse(options,values), "parse serialized shell arguments");
    require(options.getCommandLineOptionValue("s")->toString()==value, "short string shell round-trip");
    require(options.getCommandLineOptionBooleanValue("b"), "short boolean shell round-trip");
    require(options.getCommandLineOptionValue("long")->toString()==value, "long string shell round-trip");
}

/** @brief Capture output to check buffer limits and disabled fields. */
void logs()
{
    FILE *capture = tmpfile();
    require(capture!=nullptr, "create log capture");
    fflush(stdout);
    int saved = dup(STDOUT_FILENO);
    require(saved>=0 && dup2(fileno(capture),STDOUT_FILENO)>=0, "redirect stdout");
    AppLog app;
    RPCLog rpc;
    app.setUsingColors(false);
    app.setUsingPrintDate(false);
    rpc.setUsingColors(false);
    rpc.setUsingPrintDate(false);
    app.log("module","user","ip",LEVEL_INFO,0,"ignored");
    rpc.log(LEVEL_INFO,"ip","session","user","domain","module",0,"ignored");
    app.log("module","user","ip",LEVEL_INFO,4,"abcdef");
    rpc.log(LEVEL_INFO,"ip","session","user","domain","module",4,"abcdef");
    app.setUsingAttributeName(false);
    app.setPrintEmptyFields(false);
    app.log0("",LEVEL_INFO,"message");
    app.deactivateModuleOutput("hidden");
    app.log0("hidden",LEVEL_INFO,"must be hidden");
    fflush(stdout);
    require(dup2(saved,STDOUT_FILENO)>=0, "restore stdout");
    close(saved);
    rewind(capture);
    std::string result;
    char buffer[1024];
    while (fgets(buffer,sizeof(buffer),capture))
    {
        result += buffer;
    }
    fclose(capture);
    require(result.find("ignored")==std::string::npos, "zero buffer emitted output");
    require(result.find("LOGDATA=\"abc\"")!=std::string::npos && result.find("abcdef")==std::string::npos, "log truncation");
    require(result.find("S/INFO   \"message\"")!=std::string::npos, "disabled empty fields emitted placeholders");
    require(result.find("LEVEL=INFO")!=std::string::npos, "attribute name depends on colors");
    require(result.find("must be hidden")==std::string::npos, "module exclusion");
}

}

/** @brief Run one regression group per process. */
int main(int argc, char *argv[])
{
    try
    {
        std::string test = argc>1 ? argv[1] : "";
        if (test == "arguments")
        {
            ProgramTests::arguments();
        }
        else if (test == "unknown")
        {
            ProgramTests::unknown();
        }
        else if (test == "missing")
        {
            ProgramTests::missing();
        }
        else if (test == "invalid")
        {
            ProgramTests::invalid();
        }
        else if (test == "variables")
        {
            ProgramTests::variables();
        }
        else if (test == "bash")
        {
            ProgramTests::bash();
        }
        else if (test == "logs")
        {
            ProgramTests::logs();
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
