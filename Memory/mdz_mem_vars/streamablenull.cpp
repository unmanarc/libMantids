#include "streamablenull.h"

using namespace Mantids::Memory::Streams;

StreamableNull::StreamableNull()
{
}

bool StreamableNull::streamTo(Memory::Streams::StreamableObject *out, StreamableObject::Status &wrStatUpd)
{
    out->writeEOF(true);
    return true;
}

StreamableObject::Status StreamableNull::write(const void *buf, const size_t &count, StreamableObject::Status &wrStatUpd)
{
    StreamableObject::Status cur;
    // Discard all bytes while reporting consumption to the stream loop.
    cur.bytesWritten = count;
    wrStatUpd+=cur;
    return  cur;
}
