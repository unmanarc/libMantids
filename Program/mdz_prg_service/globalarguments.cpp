#include "globalarguments.h"
#include <iostream>
#include <string.h>
#include <unistd.h>
#include <getopt.h>

#include <set>
#include <limits>
#include <vector>
#include <memory>

#include <algorithm>
#include <boost/algorithm/string/replace.hpp>

#include <mdz_mem_vars/a_bool.h>
#include <mdz_thr_mutex/lock_shared.h>

using namespace std;
using namespace Mantids::Application::Arguments;
using namespace Mantids::Memory::Abstract;


GlobalArguments::GlobalArguments()
{
#ifndef _WIN32
    sDefaultDaemonOption = "daemon";
#endif
    sDefaultHelpOption = "help";
}

GlobalArguments::~GlobalArguments()
{
    for (sProgCMDOpts * opt : getAllCMDOptions())
    {
        for (Var * value : opt->parsedOption)
        {
            delete value;
        }
        delete opt->defaultValueVar;
        delete opt;
    }
}

bool GlobalArguments::addCommandLineOption(const string &optGroup, char optChar, const string &optName, const string &description, const string &defaultValue, const Var::Type & varType, bool mandatory)
{
    if ((!optChar && optName.empty()) || getProgramOption(optChar) || (!optName.empty() && getProgramOption(optName)))
    {
        return false;
    }
    if (!optChar && extraOptChars==std::numeric_limits<int>::max())
    {
        throw std::runtime_error("too many command line defined options.");
    }

    std::unique_ptr<Var> defaultVar(Var::makeAbstract(varType, defaultValue));
    if (!defaultVar)
    {
        return false;
    }

    sProgCMDOpts * opts = new sProgCMDOpts;
    opts->optChar = optChar?optChar:(extraOptChars++);
    opts->name = optName;
    opts->defaultValue = defaultValue;
    opts->description = description;
    opts->varType = varType;
    opts->mandatory = mandatory;
    opts->defaultValueVar = defaultVar.release();

    cmdOptions[optGroup].push_back(opts);

    return true;
}

bool GlobalArguments::getCommandLineOptionBooleanValue(const string &optionName)
{
    Var * var = getCommandLineOptionValue(optionName);
    if (!var) return false;
    if (var->getVarType() != Var::TYPE_BOOL) return false;
    return ((BOOL *)var)->getValue();
}

Var *GlobalArguments::getCommandLineOptionValue(const string &optionName)
{
    sProgCMDOpts * opt = getProgramOption(optionName);

    if (!opt) return nullptr;
    if (opt->parsedOption.size()==0) return opt->defaultValueVar;
    return opt->parsedOption.front();
}

std::list<Var *> GlobalArguments::getCommandLineOptionValues(const string &optionName)
{
    sProgCMDOpts * opt = getProgramOption(optionName);

    std::list<Var *> v;
    if (!opt) return v;

    if (!opt->parsedOption.size())
    {
        v.push_back(opt->defaultValueVar);
        return v;
    }

    return opt->parsedOption;
}

bool GlobalArguments::parseCommandLineOptions(int argc, char *argv[])
{
    std::list<sProgCMDOpts *> cmdOptions  = getAllCMDOptions();

    // Tables belong to this parse; option counts can differ between instances.
    string optString;
    std::vector<struct option> longOpts(cmdOptions.size()+1);
#ifdef __GLIBC__
    optind = 0;
#else
    optind = 1;
#endif
    size_t iLongOptPos=0;
    for (sProgCMDOpts * optIter : cmdOptions)
    {
        for (Var * value : optIter->parsedOption)
        {
            delete value;
        }
        optIter->parsedOption.clear();
        if (optIter->optChar && optIter->optChar < 256)
        {
            // Add option by using char
            char val[2];
            val[0] = optIter->optChar;
            val[1] = 0;
            optString += string(val) + (optIter->varType==Var::TYPE_BOOL?"::":":");
        }
        // Put the long option
        if (!optIter->name.empty())
        {
            longOpts[iLongOptPos++] = {
                optIter->name.c_str(), // Option variable
                optIter->varType==Var::TYPE_BOOL?optional_argument:required_argument,
                nullptr,
                optIter->optChar
            };
        }
    }
    longOpts[iLongOptPos] = { nullptr, no_argument, nullptr, 0 };

    std::set<sProgCMDOpts *> cmdOptionsFulfilled;

    int longIndex = 0;
    int curOptChar = getopt_long(argc, argv, optString.c_str(), longOpts.data(), &longIndex);
    while (curOptChar != -1)
    {
        if (curOptChar == 0 || curOptChar == '?' || curOptChar == ':')
        {
            return false;
        }
        else
        {
            sProgCMDOpts * optValue = getProgramOption(curOptChar);
            if (optValue)
            {
                std::unique_ptr<Var> absVar(Var::makeAbstract(optValue->varType, ""));
                if (!absVar)
                {
                    return false;
                }

                if (( (optarg!=nullptr && !optarg[0]) || !optarg) && optValue->varType == Var::TYPE_BOOL)
                {
                    absVar->fromString("1");
                }
                else if (optarg && !absVar->fromString(optarg))
                {
                    // getopt does not set longIndex when parsing a short option.
                    if (optValue->optChar && optValue->optChar<256)
                    {
                        fprintf(stderr, "ERR: Argument -%c / --%s value not parsed correctly.\n", optValue->optChar, optValue->name.c_str());
                    }
                    else
                    {
                        fprintf(stderr, "ERR: Argument --%s value not parsed correctly.\n", optValue->name.c_str());
                    }
                    return false;
                }

                optValue->parsedOption.push_back(absVar.release());
                cmdOptionsFulfilled.insert(optValue);
            }
            else
            {
                fprintf(stderr, "Unknown Error: parsed option not wired.\n");
                return false;
            }
        }
        curOptChar = getopt_long(argc, argv, optString.c_str(), longOpts.data(), &longIndex);
    }


    // Check if all
    bool fulfilled = true;

    for ( sProgCMDOpts * optIter : cmdOptions )
    {
        if (optIter->mandatory && cmdOptionsFulfilled.find(optIter) == cmdOptionsFulfilled.end())
        {
            if (optIter->optChar && optIter->optChar<256)
                fprintf(stderr, "ERR: Argument -%c / --%s value was required but not parsed.\n", optIter->optChar, optIter->name.c_str());
            else
                fprintf(stderr, "ERR: Argument --%s value was required but not parsed.\n", optIter->name.c_str());

            fulfilled =false;
        }
    }


    return fulfilled;
}



#ifndef _WIN32
void GlobalArguments::setUid(uint16_t newUid)
{
    uid = newUid;
}

void GlobalArguments::setGid(uint16_t newGid)
{
    gid = newGid;
}
uint16_t GlobalArguments::getUid() const
{
    return uid;
}
uint16_t GlobalArguments::getGid() const
{
    return gid;
}
#endif

void GlobalArguments::printHelp()
{
    cout << endl;
    cout << "Help:" << endl;
    cout << "-----" << endl;
    cout << endl;

    for ( auto & i : cmdOptions )
    {
        cout << i.first << ":" << endl;
        cout << getLine(i.first.size()+1) << endl;

        uint32_t msize = getMaxOptNameSize(i.second);
        for ( sProgCMDOpts * v : i.second )
        {
            if (v->optChar && v->optChar<256)
            {
                string printer = "-%c ";
                printer+=(v->name!="")?"--%-":"  %";
                printer+= to_string(msize) + "s";
                printf(printer.c_str(), v->optChar, v->name.c_str());
            }
            else
            {
                string printer = "   ";
                printer+=(v->name!="")?"--%-":"  %";
                printer+= to_string(msize) + "s";
                printf(printer.c_str(), v->name.c_str());
            }

            printf(v->varType != Var::TYPE_BOOL ? " <value>" : "        ");

            if (!v->mandatory)
            {
                if ( v->varType != Var::TYPE_BOOL )
                    printf(" : %s (default: %s)\n", v->description.c_str(),  v->defaultValue.c_str() );
                else
                {
                    BOOL defValue;
                    defValue.fromString(v->defaultValue);
                    printf(" : %s (default: %s)\n", v->description.c_str(), defValue.toString().c_str());
                }
            }
            else
                printf(" : %s (required argument)\n", v->description.c_str());
        }
        cout << endl;
    }
}

bool GlobalArguments::addStaticVariable(const string &name, Var *var)
{
    Threads::Sync::Lock_RW lock(mutex_vars);
    if (variables.find(name) != variables.end())
    {
        return false;
    }
    variables[name] = var;
    return true;
}

Var *GlobalArguments::getStaticVariable(const string &name)
{
    Threads::Sync::Lock_RD lock(mutex_vars);
    if (variables.find(name) == variables.end())
    {
        return nullptr;
    }
    return variables[name];
}


void GlobalArguments::printProgramHeader()
{
    cout << "# " << description << " (" <<  programName << ") v" << version << endl;
    cout << "# " << "Author:  " << author << " (" << email << ")" << endl;
    cout << "# " << "License: " << license << endl;
    cout << "# " << endl <<  flush;
}

void GlobalArguments::printCurrentProgramOptionsValues()
{
    for ( auto & i : cmdOptions )
    {
        for ( sProgCMDOpts * v : i.second )
        {
            std::string varNameToPrint = "";
            if (v->optChar>0 && v->optChar<256)
            {
                if (v->name.empty())
                {
                    char x[2] = { 0, 0 };
                    x[0] = v->optChar;
                    varNameToPrint = x;
                }
                else
                {
                    varNameToPrint = v->name;
                }
            }
            else
            {
                varNameToPrint = v->name;
            }

            for ( auto & var : v->parsedOption )
            {
                printf("--%s=%s\n",varNameToPrint.c_str(), var->toString().c_str());
            }
            if (v->parsedOption.empty())
            {
                printf("--%s=%s\n",varNameToPrint.c_str(), v->defaultValueVar->toString().c_str());
            }
        }
    }
    fflush(stdout);
}

std::string GlobalArguments::getCurrentProgramOptionsValuesAsBashLine(bool removeInstall)
{
    std::string r;
    for ( auto & i : cmdOptions )
    {
        for ( sProgCMDOpts * v : i.second )
        {
            std::string varNameToPrint = "";
            if (v->optChar>0 && v->optChar<256)
            {
                if (v->name.empty())
                {
                    char x[2] = { 0, 0 };
                    x[0] = v->optChar;
                    varNameToPrint = x;
                }
                else
                {
                    varNameToPrint = v->name;
                }
            }
            else
            {
                varNameToPrint = v->name;
            }

            if (removeInstall && (varNameToPrint == "install" || varNameToPrint == "reinstall" || varNameToPrint == "uninstall"))
            {
                continue;
            }

            // Short option values attach directly; long options use '='.
            std::string optionPrefix = (v->name.empty()?"-":"--") + varNameToPrint + (v->name.empty()?"":"=");

            for ( auto & var : v->parsedOption )
            {
                r += std::string(r.empty()?"":" ") + optionPrefix + "'" + boost::replace_all_copy(var->toString(), "'" , "'\\''") + "'";
            }
            if (v->parsedOption.empty())
            {
                r += std::string(r.empty()?"":" ") + optionPrefix + "'" + boost::replace_all_copy(v->defaultValueVar->toString(), "'" , "'\\''") + "'";
            }
        }
    }
    return r;
}

bool GlobalArguments::isInifiniteWaitAtEnd() const
{
    return inifiniteWaitAtEnd;
}

void GlobalArguments::setInifiniteWaitAtEnd(bool value)
{
    inifiniteWaitAtEnd = value;
}

std::string GlobalArguments::getDefaultHelpOption() const
{
    return sDefaultHelpOption;
}

void GlobalArguments::setDefaultHelpOption(const std::string &value)
{
    sDefaultHelpOption = value;
}


#ifndef _WIN32
std::string GlobalArguments::getDefaultDaemonOption() const
{
    return sDefaultDaemonOption;
}
void GlobalArguments::setDefaultDaemonOption(const std::string &value)
{
    sDefaultDaemonOption = value;
}
#endif
std::list<sProgCMDOpts *> GlobalArguments::getAllCMDOptions()
{
    std::list<sProgCMDOpts *> x;
    for ( auto & i : cmdOptions )
    {
        for ( sProgCMDOpts * v : i.second )
        {
            x.push_back(v);
        }
    }
    return x;
}

uint32_t GlobalArguments::getMaxOptNameSize(std::list<sProgCMDOpts *> options)
{
    unsigned int max = 1;
    for (sProgCMDOpts * x : options)
    {
        uint32_t cursize = x->name.size(); // + (x->varType!=TYPE_BOOL? strlen(" <value>") : 0 );
        if (cursize>max) max = cursize;
    }
    return max;
}

string GlobalArguments::getLine(const uint32_t & size)
{
    string line;
    for (uint32_t i=0;i<size;i++) line+="-";
    return line;
}

// TODO: unicode?
sProgCMDOpts * GlobalArguments::getProgramOption(int optChar)
{
    if (!optChar) return nullptr;
    for ( auto & i : cmdOptions )
    {
        for ( sProgCMDOpts * v : i.second )
        {
            if (optChar == v->optChar) return v;

            if (optChar>0 && optChar<256)
            {
                char x[2] = { 0, 0 };
                x[0] = optChar;
                if (x == v->name) return v;
            }
        }
    }
    return nullptr;
}

sProgCMDOpts * GlobalArguments::getProgramOption(const std::string &optName)
{
    if (optName.empty())
    {
        return nullptr;
    }
    for ( auto & i : cmdOptions )
    {
        for ( sProgCMDOpts * v : i.second )
        {
            if (optName == v->name) return v;
            if (optName.size() == 1 && v->optChar>0 && v->optChar<256 && optName.at(0) == v->optChar) return v;
        }
    }
    return nullptr;
}

bool GlobalArguments::getLegacyCrypt() const
{
    return legacyCrypt;
}

void GlobalArguments::setLegacyCrypt(
    bool newLegacyCrypt)
{
    legacyCrypt = newLegacyCrypt;
}
