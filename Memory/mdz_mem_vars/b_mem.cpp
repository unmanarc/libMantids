#include "b_mem.h"
#include <locale>

using namespace Mantids::Memory::Containers;

B_MEM::B_MEM(const void *buf, const uint32_t & len)
{
    storeMethod = BC_METHOD_MEM;
    linearMem = nullptr;
    readOnly = true;
    setContainerBytes(0);
    B_MEM::clear2();
    if (buf && len) reference(buf,len);
}

B_MEM::~B_MEM()
{
    B_MEM::clear2();
}

void B_MEM::reference(const void *buf, const uint32_t &len)
{
    clear();
    linearMem = ((const char *)buf);
    readOnly = true;
    setContainerBytes(buf?len:0);
}

std::pair<bool, uint64_t> B_MEM::findChar(const int &c, const uint64_t &offset, uint64_t searchSpace, bool caseSensitive)
{
    uint64_t currentSize = size();
    // No bytes to copy.
    if (offset>currentSize || searchSpace>currentSize-offset)
    {
        return std::make_pair(false,std::numeric_limits<uint64_t>::max());
    }
    if (searchSpace == 0)
    {
        searchSpace = currentSize-offset;
    }
    if (!searchSpace)
    {
        return std::make_pair(false,static_cast<uint64_t>(0));
    }

    const char * cPos = nullptr;//

    if (caseSensitive)
    {
        cPos = (const char *)memchr(linearMem+offset,c,searchSpace);
    }
    else
    {
        // Match the ASCII case folding used by binary comparisons, regardless of the process locale.
        const char character = static_cast<char>(static_cast<unsigned char>(c));
        const char *pos_upper = (const char *)memchr(linearMem+offset,std::toupper(character,std::locale::classic()),searchSpace);
        const char *pos_lower = (const char *)memchr(linearMem+offset,std::tolower(character,std::locale::classic()),searchSpace);

        if (pos_upper && (!pos_lower || pos_upper<=pos_lower))
        {
            cPos = pos_upper;
        }
        else
        {
            cPos = pos_lower;
        }
    }

    if (!cPos)
    {
        return std::make_pair(false,static_cast<uint64_t>(0));
    }

    return std::make_pair(true,uint64_t(cPos-linearMem));
}

std::pair<bool, uint64_t> B_MEM::truncate2(const uint64_t &bytes)
{
    setContainerBytes(bytes);
    return std::make_pair(true,size());
}

std::pair<bool, uint64_t> B_MEM::append2(const void *, const uint64_t &, bool )
{
    return std::make_pair(false,static_cast<uint64_t>(0));
}

std::pair<bool, uint64_t> B_MEM::displace2(const uint64_t &bytesToDisplace)
{
    if (bytesToDisplace>size()) return std::make_pair(false,static_cast<uint64_t>(0));

    if (bytesToDisplace)
    {
        linearMem+=bytesToDisplace;
    }
    decContainerBytesCount(bytesToDisplace);

    return std::make_pair(true,bytesToDisplace);
}

bool B_MEM::clear2()
{
    linearMem = nullptr;
    setContainerBytes(0);
    return true;
}

std::pair<bool,uint64_t> B_MEM::copyToStream2(std::ostream &bc, const uint64_t &roBytes, const uint64_t &offset)
{
    size_t currentBytes = size();
    uint64_t bytes = roBytes;
    // No bytes to copy.
    if (!bytes) return std::make_pair(true,0);

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,bytes)) return std::make_pair(false,static_cast<uint64_t>(0));
    // No bytes to copy:
    if (offset>currentBytes) return std::make_pair(false,static_cast<uint64_t>(0));
    // Request exceed this container, bytes should only copy what's right...
    if (offset+bytes>currentBytes) bytes = currentBytes-offset;

    uint64_t dataToCopy = bytes;
    std::vector<BinaryContainerChunk> copyChunks;

    const char * transmitMem = linearMem+offset;

    while (dataToCopy)
    {
        BinaryContainerChunk bcx;

        bcx.rosize = dataToCopy>64*KB_MULT?64*KB_MULT:dataToCopy;
        bcx.rodata = transmitMem;

        copyChunks.push_back(bcx);

        transmitMem+=bcx.rosize;
        dataToCopy-=bcx.rosize;
    }

    return std::make_pair(true,copyToStreamUsingCleanVector(bc,copyChunks));
}

std::pair<bool,uint64_t> B_MEM::copyTo2(StreamableObject &bc, Streams::StreamableObject::Status & wrStatUpd, const uint64_t &roBytes, const uint64_t &offset)
{
    uint64_t bytes = roBytes;
    // No bytes to copy.
    if (!bytes) return std::make_pair(true,0);

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,bytes)) return std::make_pair(false,static_cast<uint64_t>(0));
    // No bytes to copy:
    if (offset>size()) return std::make_pair(false,static_cast<uint64_t>(0));
    // Request exceed this container, bytes should only copy what's right...
    if (offset+bytes>size()) bytes = size()-offset;

    uint64_t dataToCopy = bytes;
    std::vector<BinaryContainerChunk> copyChunks;

    const char * transmitMem = linearMem+offset;

    while (dataToCopy)
    {
        BinaryContainerChunk bcx;

        bcx.rosize = dataToCopy>64*KB_MULT?64*KB_MULT:dataToCopy;
        bcx.rodata = transmitMem;

        copyChunks.push_back(bcx);

        transmitMem+=bcx.rosize;
        dataToCopy-=bcx.rosize;
    }

    return  std::make_pair(true,copyToSOUsingCleanVector(bc,copyChunks,wrStatUpd));
}

std::pair<bool,uint64_t> B_MEM::copyOut2(void *buf, const uint64_t &bytes, const uint64_t &offset)
{
    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,bytes)) return std::make_pair(false,static_cast<uint64_t>(0));

    // No bytes to copy:
    if (!bytes) return std::make_pair(true,0);

    // out of bounds (fail to copy):
    if (offset+bytes>size()) return std::make_pair(false,static_cast<uint64_t>(0));

    ////////////////////////////////////

    // error: offset exceed the container size (try another offset)
    if (offset>size()) return std::make_pair(false,static_cast<uint64_t>(0));

    const char * linearMemOffseted = linearMem+offset;
    uint64_t containerBytesOffseted = size()-offset;
    if (containerBytesOffseted==0)
        return std::make_pair(true,0); // no data left to copy. (copy 0 bytes)
    uint64_t copiedBytes = containerBytesOffseted<bytes?containerBytesOffseted:bytes;

    memcpy(buf,linearMemOffseted,copiedBytes);

    return std::make_pair(true,copiedBytes);
}

bool B_MEM::compare2(const void *buf, const uint64_t &len, bool caseSensitive, const uint64_t &offset)
{
    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,len)) return false;

    // No bytes to copy:
    if (!len) return true;

    // out of bounds (fail to compare):
    if (offset+len>size()) return false;

    /////////////////////////////

    const char * memoryToBeCompared = linearMem + offset;
    return !Mantids::Helpers::Mem::memicmp2(memoryToBeCompared, buf, len,caseSensitive);
}

