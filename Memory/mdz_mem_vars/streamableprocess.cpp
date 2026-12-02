#include "streamableprocess.h"
#ifndef _WIN32
#include <string.h>

Mantids::Memory::Streams::StreamableProcess::StreamableProcess(Helpers::AppSpawn *spawner)
{
    this->spawner = spawner;
}

Mantids::Memory::Streams::StreamableProcess::~StreamableProcess()
{
    delete this->spawner;
}

bool Mantids::Memory::Streams::StreamableProcess::streamTo(StreamableObject *out, Status &wrStatUpd)
{
    for (;;)
    {
        auto rsp = spawner->pollResponse();
        if (rsp.empty())
        {
            break;
        }

        // Forward each ready channel before reading another one into the same buffer.
        for (int descriptor : rsp)
        {
            char buf[4096];
            ssize_t rsize = spawner->read(descriptor,buf,sizeof(buf));
            if (rsize<0)
            {
                out->writeEOF(false);
                return false;
            }
            if (!rsize)
            {
                continue;
            }

            Status cur = out->writeFullStream(buf,rsize,wrStatUpd);
            if (!cur.succeed || cur.finish)
            {
                out->writeEOF(cur.succeed);
                return cur.succeed;
            }
        }
    }

    spawner->waitUntilProcessEnds();
    out->writeEOF(true);
    return true;
}

Mantids::Memory::Streams::StreamableObject::Status Mantids::Memory::Streams::StreamableProcess::write(const void *buf, const size_t &count, Status &wrStatUpd)
{
    // TODO:
    Mantids::Memory::Streams::StreamableObject::Status status;
    status.succeed = false;
    status.finish = false;
    return status;
}
#endif
