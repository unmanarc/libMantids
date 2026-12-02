#include "common_date.h"

#include <string.h>
#include <boost/date_time/posix_time/posix_time.hpp>
#include <iostream>
#include <sstream>
#include <locale>
#include <iomanip>

using namespace Mantids::Protocols::HTTP;
using namespace Mantids::Protocols::HTTP::Common;
using namespace Mantids;
using namespace boost::posix_time;

Date::Date()
{
    setCurrentTime();
}

time_t Date::getRawTime() const
{
    return rawTime;
}

void Date::setRawTime(const time_t &value)
{
    rawTime = value;
}

std::string Date::toString()
{
    // HTTP dates always use English names and GMT, independent of process locale.
    std::ostringstream output;
    output.imbue(std::locale(std::locale::classic(), new time_facet("%a, %d %b %Y %H:%M:%S GMT")));
    output << from_time_t(rawTime);
    return output.str();
}

bool Date::fromString(const std::string &fTime)
{
    std::tm parsed = {};
    std::istringstream input(fTime);
    input.imbue(std::locale::classic());
    input >> std::get_time(&parsed, "%a, %d %b %Y %H:%M:%S");
    std::string zone;
    input >> zone;
    if (input.fail() || zone != "GMT")
    {
        rawTime = 0;
        return false;
    }
    input >> std::ws;
    if (!input.eof())
    {
        rawTime = 0;
        return false;
    }
    try
    {
        // mktime interprets GMT fields in the local timezone; use UTC arithmetic.
        ptime utc(boost::gregorian::date(parsed.tm_year + 1900, parsed.tm_mon + 1, parsed.tm_mday),
                  hours(parsed.tm_hour) + minutes(parsed.tm_min) + seconds(parsed.tm_sec));
        rawTime = static_cast<time_t>((utc - from_time_t(0)).total_seconds());
        return true;
    }
    catch (const std::exception &)
    {
        rawTime = 0;
        return false;
    }
}

void Date::setCurrentTime()
{
    rawTime = time(nullptr);
}

void Date::incTime(const uint32_t &seconds)
{
    rawTime += seconds;
}
