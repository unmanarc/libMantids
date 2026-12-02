#include "common_version.h"
#include <boost/lexical_cast.hpp>
#include <boost/algorithm/string/split.hpp>
#include <boost/algorithm/string.hpp>

#include <inttypes.h>
#include <vector>
#include <string>

using namespace std;
using namespace boost;
using namespace boost::algorithm;
using namespace Mantids::Protocols::HTTP;
using namespace Mantids::Protocols::HTTP::Common;
using namespace Mantids;

Version::Version()
{
    versionMajor = 1;
    versionMinor = 1;
}

void Version::parseVersion(const std::string &version)
{
    // HTTP-version has a case-sensitive name and one decimal digit per component.
    versionMajor = 0;
    versionMinor = 0;
    if (version.size() != 8 || version.compare(0, 5, "HTTP/") != 0 || version[6] != '.' ||
            version.substr(5, 1).find_first_not_of("0123456789") != string::npos ||
            version.substr(7, 1).find_first_not_of("0123456789") != string::npos)
    {
        return;
    }
    versionMajor = boost::lexical_cast<uint16_t>(version.substr(5, 1));
    versionMinor = boost::lexical_cast<uint16_t>(version.substr(7, 1));
}

string Version::getHTTPVersionString()
{
    char cHTTPVersion[128];
    snprintf(cHTTPVersion,sizeof(cHTTPVersion),"HTTP/%" PRIu16 ".%" PRIu16, versionMajor, versionMinor);
    std::string sHTTPVersion = cHTTPVersion;
    return sHTTPVersion;
}

uint16_t Version::getVersionMinor() const
{
    return versionMinor;
}

void Version::setVersionMinor(const uint16_t &value)
{
    versionMinor = value;
}

void Version::upgradeMinorVersion(const uint16_t &value)
{
    if (value > versionMinor) versionMinor = value;
}

uint16_t Version::getVersionMajor() const
{
    return versionMajor;
}

void Version::setVersionMajor(const uint16_t &value)
{
    versionMajor = value;
}

