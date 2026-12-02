#include "common_content.h"
#include "common_content_chunked_subparser.h"
#include "common_framing.h"

#include <limits>
#include <stdexcept>
#include <boost/spirit/include/qi.hpp>

// TODO: CHECK THIS CLASS
using namespace Mantids::Protocols::HTTP;
using namespace Mantids::Protocols::HTTP::Common;

using namespace Mantids;

Content::Content()
{
    transmitionMode = TRANSMIT_MODE_CONNECTION_CLOSE;
    currentMode = PROCMODE_CONTENT_LENGTH;
    currentContentLengthSize = 0;
    securityMaxPostDataSize = 17*MB_MULT; // 17Mb intermediate buffer (suitable for 16mb max chunk...).
    securityMaxHttpChunkSize = 16*MB_MULT; // 16mb.
    containerType = CONTENT_TYPE_BIN;
    outStream = &binDataContainer;
    deleteOutStream = false;
    subParserName = "Content";
}

Content::~Content()
{
    if (deleteOutStream)
    {
        delete outStream;
    }
}

bool Content::isDefaultStreamableObj()
{
    return outStream==&binDataContainer || outStream==&urlPostVars || outStream==&multiPartVars;
}

void Content::setSecurityMaxPostDataSize(const uint64_t &value)
{
    securityMaxPostDataSize = value;
}


Memory::Streams::SubParser::ParseStatus Content::parse()
{
    // Only close-delimited bodies may finish at transport EOF.
    if (isStreamEnded() && currentMode != PROCMODE_CONNECTION_CLOSE)
    {
        return Memory::Streams::SubParser::PARSE_STAT_ERROR;
    }

    switch (currentMode)
    {
    case PROCMODE_CHUNK_SIZE:
    {
        uint32_t targetChunkSize = parseHttpChunkSize();
        if (targetChunkSize == std::numeric_limits<uint32_t>::max() ||
                currentContentLengthSize > securityMaxPostDataSize ||
                targetChunkSize > securityMaxPostDataSize - currentContentLengthSize)
        {
            return Memory::Streams::SubParser::PARSE_STAT_ERROR;
        }
        if (targetChunkSize)
        {
            currentContentLengthSize += targetChunkSize;
            setParseMode(Memory::Streams::SubParser::PARSE_MODE_SIZE);
            setParseDataTargetSize(targetChunkSize);
            currentMode = PROCMODE_CHUNK_DATA;
        }
        else
        {
            // The zero chunk is followed by trailers and a final empty line.
            setParseDataTargetSize(8*KB_MULT);
            currentMode = PROCMODE_CHUNK_TRAILERS;
        }
        return Memory::Streams::SubParser::PARSE_STAT_GET_MORE_DATA;
    }
    case PROCMODE_CHUNK_DATA:
    {
        Memory::Streams::StreamableObject::Status status;
        std::pair<bool,uint64_t> copied = getParsedBuffer()->appendTo(*outStream, status);
        bool mimeEpilogue = outStream == &multiPartVars && status.finish;
        if (!copied.first || (copied.second != getParsedBuffer()->size() && !mimeEpilogue) || !status.succeed)
        {
            return Memory::Streams::SubParser::PARSE_STAT_ERROR;
        }
        setParseMode(Memory::Streams::SubParser::PARSE_MODE_SIZE);
        setParseDataTargetSize(2);
        currentMode = PROCMODE_CHUNK_CRLF;
        return Memory::Streams::SubParser::PARSE_STAT_GET_MORE_DATA;
    }
    case PROCMODE_CHUNK_CRLF:
    {
        if (getParsedBuffer()->toString() != "\r\n")
        {
            return Memory::Streams::SubParser::PARSE_STAT_ERROR;
        }
        setParseMode(Memory::Streams::SubParser::PARSE_MODE_DELIMITER);
        setParseDelimiter("\r\n");
        setParseDataTargetSize(1*KB_MULT);
        currentMode = PROCMODE_CHUNK_SIZE;
        return Memory::Streams::SubParser::PARSE_STAT_GET_MORE_DATA;
    }
    case PROCMODE_CHUNK_TRAILERS:
    {
        std::string trailer = getParsedBuffer()->toString();
        if (trailer.empty())
        {
            outStream->writeEOF(true);
            return outStream->getFailedWriteState() ? Memory::Streams::SubParser::PARSE_STAT_ERROR : Memory::Streams::SubParser::PARSE_STAT_GOTO_NEXT_SUBPARSER;
        }
        // Consume, but do not merge trailers into the framing headers.
        if (trailer.find(':') == std::string::npos || trailer.find(':') == 0 ||
                currentContentLengthSize > securityMaxPostDataSize ||
                trailer.size() > securityMaxPostDataSize - currentContentLengthSize)
        {
            return Memory::Streams::SubParser::PARSE_STAT_ERROR;
        }
        currentContentLengthSize += trailer.size();
        return Memory::Streams::SubParser::PARSE_STAT_GET_MORE_DATA;
    }
    case PROCMODE_CONTENT_LENGTH:
    case PROCMODE_CONNECTION_CLOSE:
    {
        Memory::Streams::StreamableObject::Status status;
        std::pair<bool,uint64_t> copied = getParsedBuffer()->appendTo(*outStream, status);
        // MIME can finish before the HTTP body ends; consume its optional epilogue.
        bool mimeEpilogue = outStream == &multiPartVars && status.finish;
        if (!copied.first || (copied.second != getParsedBuffer()->size() && !mimeEpilogue) || !status.succeed)
        {
            return Memory::Streams::SubParser::PARSE_STAT_ERROR;
        }
        if (currentMode == PROCMODE_CONTENT_LENGTH && getLeftToparse() > 0)
        {
            return Memory::Streams::SubParser::PARSE_STAT_GET_MORE_DATA;
        }
        if (currentMode == PROCMODE_CONNECTION_CLOSE && !isStreamEnded())
        {
            return Memory::Streams::SubParser::PARSE_STAT_GET_MORE_DATA;
        }
        outStream->writeEOF(true);
        return outStream->getFailedWriteState() ? Memory::Streams::SubParser::PARSE_STAT_ERROR : Memory::Streams::SubParser::PARSE_STAT_GOTO_NEXT_SUBPARSER;
    }
    }
    return Memory::Streams::SubParser::PARSE_STAT_ERROR;
}

uint32_t Content::parseHttpChunkSize()
{
    std::string line = getParsedBuffer()->toString();
    std::string::const_iterator first = line.begin(), last = line.end();
    uint32_t parsedSize;
    // Parse the hexadecimal token completely; extensions start after a semicolon.
    if (!boost::spirit::qi::parse(first, last, boost::spirit::qi::hex, parsedSize) ||
            (first != last && *first != ';') || parsedSize >= std::numeric_limits<uint32_t>::max() ||
            parsedSize > securityMaxHttpChunkSize)
    {
        return std::numeric_limits<uint32_t>::max();
    }
    return parsedSize;
}

Content::eTransmitionMode Content::getTransmitionMode() const
{
    return transmitionMode;
}

URLVars *Content::getUrlPostVars()
{
    if (containerType == CONTENT_TYPE_URL)
        return &urlPostVars;
    throw std::runtime_error("Don't call getUrlPostVars when the content is not URL.");
}

Protocols::MIME::MIME_Message *Content::getMultiPartVars()
{
    if ( containerType != CONTENT_TYPE_MIME )
        throw std::runtime_error("Don't call getMultiPartVars when the content is not MIME.");
    return &multiPartVars;
}

Content::eDataType Content::getContainerType() const
{
    return containerType;
}

Memory::Abstract::Vars *Content::postVars()
{
    switch (containerType)
    {
    case CONTENT_TYPE_MIME:
        return &multiPartVars;
    case CONTENT_TYPE_URL:
    case CONTENT_TYPE_BIN:
        return &urlPostVars; // url vars should be empty here...
    }
    return &urlPostVars;
}



void Content::setContainerType(const eDataType &value)
{
    containerType = value;
    if (isDefaultStreamableObj())
    {
        switch (containerType)
        {
        case CONTENT_TYPE_MIME:
            outStream = &multiPartVars;
            break;
        case CONTENT_TYPE_URL:
            outStream = &urlPostVars;
            break;
        case CONTENT_TYPE_BIN:
            outStream = &binDataContainer;
            break;
        }
    }
}

void Content::setSecurityMaxHttpChunkSize(const uint32_t &value)
{
    securityMaxHttpChunkSize = value;
}

bool Content::stream(Memory::Streams::StreamableObject::Status & wrStat)
{
    // Act as a client. Send data from here.
    switch (transmitionMode)
    {
    case TRANSMIT_MODE_CHUNKS:
    {
        Content_Chunked_SubParser retr(upStream);
        if (!outStream->streamTo(&retr,wrStat) || !retr.endBuffer())
        {
            wrStat.succeed = false;
            return false;
        }
        // Include the terminal chunk, which endBuffer writes with a local status.
        wrStat += 5;
        return wrStat.succeed && upStream->getFailedWriteState()==0;
    }
    case TRANSMIT_MODE_CONTENT_LENGTH:
    case TRANSMIT_MODE_CONNECTION_CLOSE:
    {
        if (clientMode)
        {
            // Finishing an outgoing request must leave the socket open for its response.
            Framing::Writer writer(upStream);
            return outStream->streamTo(&writer, wrStat) && wrStat.succeed && upStream->getFailedWriteState()==0;
        }
        return outStream->streamTo(upStream, wrStat) && wrStat.succeed && upStream->getFailedWriteState()==0;
    }
    }
    return true;
}

void Content::setTransmitionMode(const eTransmitionMode &value)
{
    transmitionMode = value;
    currentContentLengthSize = 0;

    switch (transmitionMode)
    {
    case TRANSMIT_MODE_CONNECTION_CLOSE:
    {
        // TODO: disable connection-close for client->server
        setParseMode(Memory::Streams::SubParser::PARSE_MODE_DIRECT);
        setParseDataTargetSize(securityMaxPostDataSize); // !1kb max (until fails).
        currentMode = PROCMODE_CONNECTION_CLOSE;
    }break;
    case TRANSMIT_MODE_CHUNKS:
    {
        // TODO: disable chunk transmition for client->server
        setParseMode(Memory::Streams::SubParser::PARSE_MODE_DELIMITER);
        setParseDelimiter("\r\n");
        setParseDataTargetSize(64); // 64 bytes max (until fails).
        currentMode = PROCMODE_CHUNK_SIZE;
    }break;
    case TRANSMIT_MODE_CONTENT_LENGTH:
    {
        setParseMode(Memory::Streams::SubParser::PARSE_MODE_DIRECT);
        currentMode = PROCMODE_CONTENT_LENGTH;
    }break;
    }
}

bool Content::setContentLenSize(const uint64_t &contentLengthSize)
{
    if (contentLengthSize>securityMaxPostDataSize)
    {
        // Can't receive this data...
        currentContentLengthSize = 0;
        setParseDataTargetSize(0);
        return false;
    }

    // The content length specified in the header
    currentContentLengthSize=contentLengthSize;
    setParseDataTargetSize(contentLengthSize);

    return true;
}

void Content::setMaxPostSizeInMemBeforeGoingToFS(const uint64_t &value)
{
    //getParsedBuffer()->setMaxContainerSizeUntilGoingToFS(value);
    binDataContainer.setMaxContainerSizeUntilGoingToFS(value);
}
/*
void Content::useFilesystem(const std::string &fsFilePath)
{
    // TODO:
    //binDataContainer.setFsBaseFileName();
}
*/
void Content::preemptiveDestroyStreamableObj()
{
    binDataContainer.clear();
    if (this->deleteOutStream)
    {
        this->deleteOutStream = false;
        delete outStream;
        outStream = &binDataContainer;
    }
}

Memory::Streams::StreamableObject *Content::getStreamableObj()
{
    return outStream;
}

void Content::setStreamableObj(Memory::Streams::StreamableObject *outDataContainer, bool deleteOutStream)
{
    // This stream has been setted up before...
    // Delete the previous stream/data before replacing...
    preemptiveDestroyStreamableObj();

    this->deleteOutStream = deleteOutStream;
    this->outStream = outDataContainer;

    if (this->outStream == nullptr)
    {
        // Point to empty container...
        outStream = &binDataContainer;
        this->deleteOutStream = false;
    }
}

uint64_t Content::getStreamSize()
{
    return outStream->size();
}

