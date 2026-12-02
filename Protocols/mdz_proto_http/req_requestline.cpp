#include "req_requestline.h"
#include "common_framing.h"

#include <boost/algorithm/string/split.hpp>
#include <boost/algorithm/string.hpp>
#include "streamdecoder_url.h"

#include <vector>
#include <string>
#include <locale>
#include <algorithm>

using namespace std;
using namespace boost;
using namespace boost::algorithm;
using namespace Mantids::Protocols::HTTP;
using namespace Mantids::Protocols::HTTP::Request;
using namespace Mantids;

RequestLine::RequestLine()
{
    requestMethod = "GET"; // Default Method.
    requestURI = "/";

    setParseMode(Memory::Streams::SubParser::PARSE_MODE_DELIMITER);
    setParseDelimiter("\r\n");
    setSecurityMaxURLSize(128*KB_MULT); // 128K

    subParserName = "RequestLine";
}

bool RequestLine::stream(Memory::Streams::StreamableObject::Status & wrStat)
{
    Memory::Streams::StreamableObject::Status cur;
    // Reject control characters before writing any part of the request line.
    if (requestMethod.empty() || requestURI.empty() ||
            !boost::all(requestMethod, boost::is_alnum(std::locale::classic()) || boost::is_any_of("!#$%&'*+-.^_`|~")) ||
            std::any_of(requestURI.begin(), requestURI.end(), boost::is_cntrl(std::locale::classic()) || boost::is_space(std::locale::classic())))
    {
        return false;
    }
    // Act as a client. Send data from here.
    if (!(cur+=upStream->writeString(requestMethod + " " + requestURI, wrStat )).succeed) return false;
    if (!getVars.isEmpty())
    {
        if (!(cur+=upStream->writeString(requestURI.find('?') == std::string::npos ? "?" : "&",wrStat)).succeed) return false;
        Common::Framing::Writer writer(upStream);
        if (!getVars.streamTo(&writer,wrStat))
        {
            return false;
        }
    }
    if (!(cur+=upStream->writeString(" " + httpVersion.getHTTPVersionString() + string("\r\n"), wrStat )).succeed) return false;
    return true;
}

Memory::Streams::SubParser::ParseStatus RequestLine::parse()
{
    std::string clientRequest = getParsedBuffer()->toString();

    vector<string> requestParts;
    split(requestParts,clientRequest,is_any_of("\t "),token_compress_on);

    // We need almost 2 parameters.
    if (isStreamEnded() || requestParts.size() < 2 || requestParts.size() > 3 ||
            requestParts[0].empty() || requestParts[1].empty() ||
            !boost::all(requestParts[0], boost::is_alnum(std::locale::classic()) || boost::is_any_of("!#$%&'*+-.^_`|~")))
    {
        return Memory::Streams::SubParser::PARSE_STAT_ERROR;
    }

    requestMethod = boost::to_upper_copy(requestParts[0]);
    requestURI = requestParts[1];
    httpVersion.parseVersion(requestParts.size()>2?requestParts[2]:"HTTP/1.0");

    parseURI();
    if (std::any_of(requestURI.begin(), requestURI.end(), boost::is_cntrl(std::locale::classic())) || getVars.getFailedWriteState())
    {
        return Memory::Streams::SubParser::PARSE_STAT_ERROR;
    }

    return Memory::Streams::SubParser::PARSE_STAT_GOTO_NEXT_SUBPARSER;
}

void RequestLine::parseURI()
{
    size_t found=requestURI.find("?");

    if (found!=std::string::npos)
    {
        // We have parameters..
        requestURIParameters = requestURI.c_str()+found+1;
        requestURI.resize(found);
        parseGETParameters();
    }
    else
    {
        // No parameters.
    }

    // Decode URI (maybe it's url encoded)...
    // A literal plus is a space only in form data, never in the URI path.
    boost::replace_all(requestURI, "+", "%2B");
    requestURI = Memory::Streams::Decoders::URL::decodeURLStr(requestURI);
}

void RequestLine::parseGETParameters()
{
    Memory::Streams::StreamableObject::Status x;
    Memory::Containers::B_Chunks bc;
    bc.append(requestURIParameters.c_str(),requestURIParameters.size());
    bc.streamTo(&getVars,x);
}

std::string RequestLine::getRequestURIParameters() const
{
    return requestURIParameters;
}

Common::Version * RequestLine::getHTTPVersion()
{
    return &httpVersion;
}

Memory::Abstract::Vars *RequestLine::urlVars()
{
    return &getVars;
}

std::string RequestLine::getRequestMethod() const
{
    return requestMethod;
}

void RequestLine::setRequestMethod(const std::string &value)
{
    requestMethod = value;
}

std::string RequestLine::getURI() const
{
    return requestURI;
}

void RequestLine::setRequestURI(const std::string &value)
{
    requestURI = value;
}

void RequestLine::setSecurityMaxURLSize(size_t value)
{
    setParseDataTargetSize(value);
}

