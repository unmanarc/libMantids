#ifndef HTTP_COMMON_FRAMING_H
#define HTTP_COMMON_FRAMING_H

#include <mdz_proto_mime/mime_sub_header.h>
#include <boost/algorithm/string.hpp>
#include <boost/lexical_cast.hpp>
#include <vector>

namespace Mantids { namespace Protocols { namespace HTTP { namespace Common { namespace Framing {

/** @brief Forward serialized fields without turning their EOF into a transport close. */
class Writer : public Memory::Streams::StreamableObject
{
public:
    /** @brief Attach to the transport used by the enclosing HTTP exchange. */
    explicit Writer(Memory::Streams::StreamableObject *destination) : destination(destination) {}

    /** @brief This adapter is a write-only destination. */
    bool streamTo(Memory::Streams::StreamableObject *, Status &) override
    {
        return false;
    }

    /** @brief Preserve the destination's byte counts and error status. */
    Status write(const void *buffer, const size_t &count, Status &status) override
    {
        return destination->write(buffer, count, status);
    }

private:
    Memory::Streams::StreamableObject *destination;
};

/** @brief Parse decimal HTTP lengths without signs, suffixes or overflow. */
inline bool parseUnsigned(const std::string &text, uint64_t &value)
{
    if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
    {
        return false;
    }
    try
    {
        value = boost::lexical_cast<uint64_t>(text);
        return true;
    }
    catch (const boost::bad_lexical_cast &)
    {
        return false;
    }
}

/** @brief Accept repeated Content-Length values only when all lengths agree. */
inline bool parseContentLength(const MIME::MIME_Sub_Header &headers, uint64_t &length)
{
    bool first = true;
    length = 0;
    for (const MIME::MIME_HeaderOption *option : headers.getOptionsByName("Content-Length"))
    {
        std::vector<std::string> values;
        // Keep a named range for Boost 1.66, whose split takes an lvalue reference.
        const std::string originalValue = option->getOrigValue();
        boost::split(values, originalValue, boost::is_any_of(","));
        for (const std::string &value : values)
        {
            uint64_t parsed;
            if (!parseUnsigned(boost::trim_copy_if(value, boost::is_any_of(" \t")), parsed) || (!first && parsed != length))
            {
                return false;
            }
            first = false;
            length = parsed;
        }
    }
    return true;
}

/** @brief Recognize the supported transfer coding without substring matches. */
inline bool isChunked(const MIME::MIME_Sub_Header &headers)
{
    std::list<MIME::MIME_HeaderOption *> options = headers.getOptionsByName("Transfer-Encoding");
    return options.size() == 1 && boost::iequals(boost::trim_copy_if(options.front()->getOrigValue(), boost::is_any_of(" \t")), "chunked");
}

}}}}}

#endif // HTTP_COMMON_FRAMING_H
