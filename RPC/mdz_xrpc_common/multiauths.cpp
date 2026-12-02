#include "multiauths.h"
#include <boost/algorithm/string/classification.hpp>
#include <boost/algorithm/string/predicate.hpp>
#include <boost/lexical_cast.hpp>
#include <locale>
//#include "retcodes.h"

using namespace Mantids::RPC;
using namespace Mantids;

MultiAuths::MultiAuths()
{
    clear();
}


std::set<uint32_t> MultiAuths::getAuthenticationsIdxs()
{
    std::set<uint32_t> r;
    for (const auto & i : authentications)
        r.insert(i.first);
    return r;
}

Authentication MultiAuths::getAuthentication(const uint32_t &idx)
{
    if (authentications.find(idx) != authentications.end())
        return authentications[idx];

    Authentication r;
    return r;
}


void MultiAuths::print()
{
    for (const auto & i : authentications)
    {
        Memory::Streams::StreamableJSON s;
        s.setValue(i.second.toJSON());
        std::cout << ">>>> With auth: " << s.getString() << std::endl << std::flush;
    }
}

bool MultiAuths::setAuthentications(const std::string &sAuthentications)
{
    if (sAuthentications.empty()) return true;

    json jAuthentications;
    Mantids::Helpers::JSONReader2 reader;
    if (!reader.parse(sAuthentications, jAuthentications)) return false;
    if (!jAuthentications.isObject()) return false;

    // Validate all entries before changing any previously registered factors.
    std::map<uint32_t,Authentication> parsedAuthentications = authentications;
    for (const auto &idx : jAuthentications.getMemberNames())
    {
        if (idx.empty() || !boost::algorithm::all(idx,boost::is_digit(std::locale::classic())) ||
            !jAuthentications[idx].isObject())
        {
            return false;
        }
        try
        {
            uint32_t passIndex = boost::lexical_cast<uint32_t>(idx);
            if (jAuthentications[idx].isMember("pass"))
            {
                if (!jAuthentications[idx]["pass"].isString())
                {
                    return false;
                }
                parsedAuthentications[passIndex] = Authentication(jAuthentications[idx]["pass"].asString(),passIndex);
            }
        }
        catch (const boost::bad_lexical_cast &)
        {
            return false;
        }
    }
    authentications.swap(parsedAuthentications);

    return true;
}


void MultiAuths::clear()
{
    authentications.clear();
}

void MultiAuths::addAuthentication(const Authentication &auth)
{
    authentications[auth.getPassIndex()] = auth;
}

void MultiAuths::addAuthentication(uint32_t passIndex,const std::string &pass)
{
    authentications[passIndex].setPassIndex(passIndex);
    authentications[passIndex].setPassword(pass);
}
