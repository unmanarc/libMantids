#include "common_content_chunked_subparser.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>
#include <limits>

using namespace Mantids::Protocols::HTTP;
using namespace Mantids::Protocols::HTTP::Common;
using namespace Mantids;

Content_Chunked_SubParser::Content_Chunked_SubParser(Memory::Streams::StreamableObject *dst)
{
    this->dst = dst;
    pos = 0;
}

Content_Chunked_SubParser::~Content_Chunked_SubParser()
{
    endBuffer();
}

bool Content_Chunked_SubParser::streamTo(Memory::Streams::StreamableObject *out, Memory::Streams::StreamableObject::Status &wrsStat)
{
    return false;
}

Memory::Streams::StreamableObject::Status Content_Chunked_SubParser::write(const void *buf, const size_t &count, Memory::Streams::StreamableObject::Status &wrStat)
{
    Memory::Streams::StreamableObject::Status cur;
    char strhex[32];

    // Empty writes are not terminal chunks; reserve the maximum position for EOF.
    if (!count)
    {
        return cur;
    }
    if (pos == std::numeric_limits<uint64_t>::max() || count >= std::numeric_limits<uint64_t>::max() - pos)
    {
        cur.succeed = wrStat.succeed = setFailedWriteState();
        return cur;
    }
    snprintf(strhex,sizeof(strhex), "%" PRIX64 "\r\n", static_cast<uint64_t>(count));

    if (!dst->writeString(strhex,wrStat).succeed ||
            !dst->writeFullStream(buf,count,wrStat).succeed ||
            !dst->writeString("\r\n",wrStat).succeed)
    {
        cur.succeed = wrStat.succeed = setFailedWriteState();
        return cur;
    }
    pos += count;
    // Report consumed input bytes, while wrStat tracks the encoded wire bytes.
    cur.bytesWritten = count;
    return cur;
}

bool Content_Chunked_SubParser::endBuffer()
{
    if (pos == std::numeric_limits<uint64_t>::max())
    {
        return getFailedWriteState() == 0;
    }
    pos = std::numeric_limits<uint64_t>::max();
    Memory::Streams::StreamableObject::Status cur;
    if (getFailedWriteState() || !dst->writeString("0\r\n\r\n",cur).succeed)
    {
        return setFailedWriteState();
    }
    return true;
}
