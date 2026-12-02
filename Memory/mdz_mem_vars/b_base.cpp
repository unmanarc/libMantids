#include "b_base.h"

#include "b_mmap.h"
#include "b_ref.h"

#include <limits>
#include <stdexcept>

using namespace Mantids::Memory::Containers;

B_Base::B_Base()
{
    maxSize = std::numeric_limits<uint64_t>::max();
    readOnly = false;
    storeMethod = BC_METHOD_NULL;
    clear0();
}

B_Base::~B_Base()
{
    clear0();
}

B_Base &B_Base::operator=(B_Base &bc)
{
    if (this==&bc)
    {
        return *this;
    }
    clear();
    bc.appendTo(*this);
    return *this;
}

void B_Base::print(FILE *f)
{
    fprintf(f, "%s", toString().c_str());
}

std::pair<bool,uint64_t> B_Base::prepend(const void *buf)
{
    return prepend(buf,strlen(static_cast<const char *>(buf)));
}

std::pair<bool,uint64_t> B_Base::append(const void *buf)
{
    return append(buf,strlen(static_cast<const char *>(buf)));
}

std::pair<bool,uint64_t> B_Base::append(const void *data, uint64_t len)
{
    // Read only: can't append nothing.
    if (readOnly)
        return std::make_pair(false,static_cast<uint64_t>(0));

    uint64_t currentSize = size();

    // New size will overflow the counter...
    if (CHECK_UINT_OVERFLOW_SUM(len,currentSize))
        return std::make_pair(false,static_cast<uint64_t>(0));
    // out of bounds, fail.
    if (len+currentSize>maxSize)
        return std::make_pair(false,static_cast<uint64_t>(0));
    // zero to copy!
    if (!len)
        return std::make_pair(true,0);

    // Data modification should pass trough referenced pointer.
    return append2(data,len,false);
}

std::pair<bool,uint64_t> B_Base::prepend(const void *data, uint64_t len)
{
    // Read only: can't append nothing.
    if (readOnly) return std::make_pair(false,static_cast<uint64_t>(0));

    uint64_t currentSize = size();

    // New size will overflow the counter...
    if (CHECK_UINT_OVERFLOW_SUM(len,currentSize))
        return std::make_pair(false,static_cast<uint64_t>(0));
    // out of bounds.
    if (len+currentSize>maxSize)
        return std::make_pair(false,static_cast<uint64_t>(0));
    // zero to copy!
    if (!len)
        return std::make_pair(true,0);

    return append2(data,len,true);
}

std::pair<bool, uint64_t> B_Base::displace(const uint64_t &bytes)
{
    uint64_t currentSize = size();
    return displace2(bytes>currentSize?currentSize:bytes);
}

std::pair<bool,uint64_t> B_Base::truncate(const uint64_t &bytes)
{
    uint64_t currentSize = size();

    if (bytes>=currentSize)
        return std::make_pair(false,currentSize); //not truncated.

    return truncate2(bytes);
}

bool B_Base::clear0()
{
    containerBytes = 0;

#ifdef _WIN32
    char tempPath[MAX_PATH+1];
    GetTempPathA(MAX_PATH,tempPath);
    fsDirectoryPath = tempPath;
#else
    fsDirectoryPath = "/tmp";
#endif

    fsBaseFileName = "BinaryContainer-";
    return true;
}

bool B_Base::clear()
{
    clear0();
    return clear2();
}

int B_Base::copyUntil(B_Base &destination, const void *needle, const size_t &needleLenght, const uint64_t &maxCopySize, bool removeNeedle)
{
    std::pair<bool,uint64_t> needlePos = find(needle,needleLenght,false,0,maxCopySize);

    if (!needlePos.first)
        return -1;

    // will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(needlePos.second,needleLenght))
        return -1;

    if (removeNeedle)
    {
        if ((needlePos.second) > maxCopySize)
            return -2;
        std::pair<bool,uint64_t> copied = appendTo(destination,needlePos.second);
        if (!copied.first || copied.second!=needlePos.second)
        {
            return -1;
        }
    }
    else
    {
        if ((needlePos.second+needleLenght) > maxCopySize)
            return -2;
        uint64_t bytes = needlePos.second+needleLenght;
        std::pair<bool,uint64_t> copied = appendTo(destination,bytes);
        if (!copied.first || copied.second!=bytes)
        {
            return -1;
        }
    }

    return 0;
}

int B_Base::displaceUntil(B_Base &destination, const void *needle, const size_t &needleCount, const uint64_t &maxCopySize, bool removeNeedle)
{
    uint64_t previousSize = destination.size();
    int retr = copyUntil(destination,needle,needleCount, maxCopySize, removeNeedle);
    if (retr<0)
    {
        return retr;
    }
    // Only remove the bytes appended by this operation, excluding existing destination content.
    displace(destination.size()-previousSize+(removeNeedle?needleCount:0));
    return 0;
}

int B_Base::displaceUntil(B_Base &destination, const std::list<std::string> needles, const uint64_t &maxCopySize, bool removeNeedle)
{
    for (const auto & needle : needles)
    {
        if (!displaceUntil(destination,needle.c_str(), needle.size(), maxCopySize, removeNeedle))
            return 0;
    }
    return -1;
}

// TODO: pass this to shared_ptr
/*
std::list<Memory::Containers::B_Base *> B_Base::referencedSplit(const std::list<std::string> &needles,const uint64_t &maxSearchSize, const size_t &maxNeedles)
{
    std::list<std::string> skipBegWith;
    return referencedSplit2(needles,skipBegWith,maxSearchSize,maxNeedles);
}

std::list<Memory::Containers::B_Base *> B_Base::referencedSplit2(const std::list<std::string> &needles, const std::list<std::string> &skipBegWith, const uint64_t &maxSearchSize, const size_t &roMaxNeedles)
{
    size_t maxNeedles = roMaxNeedles;
    std::list<Memory::Containers::B_Base *> x;

    uint64_t currentOffset = 0;

    if (isNull()) return x;
    if (maxNeedles == 0) maxNeedles = std::numeric_limits<uint64_t>::max();

    B_Ref * current = new B_Ref;
    current->reference(this,currentOffset); // reference the whole container.
    maxNeedles--;

    if (maxNeedles == 0)
    {
        x.push_back(current);
        return x;
    }

    uint64_t currentLocalOffset = 0;

    for (size_t i=0;i<maxNeedles;i++)
    {
        // TODO: repair maxSearchSize.
        std::string needleFound;
        std::pair<bool,uint64_t> pos = current->find(needles,needleFound,currentLocalOffset,maxSearchSize);
        if (pos.first == false)
        {
            // needle not found... so this is the last element.
            x.push_back(current);
            return x;
        }
        else
        {
            // Displace the offset.
            currentOffset+=pos.second+needleFound.size();
            currentLocalOffset+=pos.second+needleFound.size();

            // Don't have more chunks. Get out.
            if (currentOffset>=size())
            {
                // Last element with another one at the end.
                current->truncate(current->size()-needleFound.size());
                x.push_back(current);
                x.push_back(nullptr);
                return x;
            }

            //////////////////////////////////////////////////////
            // Creates the next binary container.
            B_Ref * next = new B_Ref;
            next->reference(this,currentOffset);

            bool skipThis = false;
            for (std::string skip : skipBegWith)
            {
                if (next->compare(skip.c_str(),skip.size())) skipThis = true;
            }

            if (skipThis)
            {
                delete next;
                // skip to the next...
            }
            else
            {
                current->truncate(currentLocalOffset);
                x.push_back(current);
                current = next;
            }
        }
    }

    return x;
}*/

void B_Base::freeSplitList(std::list<Memory::Containers::B_Base *> x)
{
    for (auto i: x)
    {
        if (i) delete i;
    }
}

std::pair<bool,uint64_t> B_Base::copyToStream(std::ostream &out, uint64_t bytes, const uint64_t &offset)
{
    uint64_t currentSize = size();

    if (bytes == std::numeric_limits<uint64_t>::max())
    {
        if (offset>currentSize) return std::make_pair(false,static_cast<uint64_t>(0)); // invalid size.
        bytes = currentSize-offset; // whole container bytes copied.
    }

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,bytes)) return std::make_pair(false,static_cast<uint64_t>(0));

    // No bytes to copy:
    if (!bytes) return std::make_pair(true,0);

    // out of bounds for sure.
    if (offset>currentSize) return std::make_pair(false,static_cast<uint64_t>(0));

    // out of bounds (last bytes):
    if (offset+bytes>currentSize) bytes = currentSize-offset;

    ////////////////////////////////////
    std::pair<bool,uint64_t> copied = copyToStream2(out,bytes,offset);
    copied.first = copied.first && out.good() && copied.second==bytes;
    return copied;
}

std::pair<bool,uint64_t> B_Base::appendTo(StreamableObject &out, const uint64_t &bytes, const uint64_t &offset)
{
    Memory::Streams::StreamableObject::Status wrStat;
    return appendTo(out,wrStat,bytes,offset);
}

std::pair<bool,uint64_t> B_Base::appendTo(StreamableObject &out, Streams::StreamableObject::Status &wrStatUpd, uint64_t bytes, const uint64_t &offset)
{
    uint64_t currentSize = size();

    // Copy eveything...
    if (bytes == std::numeric_limits<uint64_t>::max())
    {
        if (offset>currentSize)
        {
            wrStatUpd.succeed=false;
            return std::make_pair(false,static_cast<uint64_t>(0)); // invalid pos.
        }
        bytes = currentSize-offset; // whole container bytes copied.
    }

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,bytes))
    {
        wrStatUpd.succeed=false;
        return std::make_pair(false,static_cast<uint64_t>(0)); // invalid pos.
    }

    // No bytes to copy:
    if (!bytes)
        return std::make_pair(true,0); // invalid pos.

    // out of bounds for sure.
    if (offset>currentSize)
    {
        wrStatUpd.succeed=false;
        return std::make_pair(false,static_cast<uint64_t>(0)); // invalid pos.
    }

    // out of bounds (last bytes):
    if (offset+bytes>currentSize) bytes = currentSize-offset;

    ////////////////////////////////////
    std::pair<bool,uint64_t> copied = copyTo2(out,wrStatUpd,bytes,offset);
    // A receiver may finish successfully before consuming all data; retain its finish semantics.
    copied.first = copied.first && wrStatUpd.succeed;
    return copied;
}

std::pair<bool,uint64_t> B_Base::copyOut(void *buf, uint64_t bytes, const uint64_t &offset)
{
    uint64_t currentSize = size();

    if (bytes == std::numeric_limits<uint64_t>::max())
    {
        if (offset>currentSize) return std::make_pair(false,static_cast<uint64_t>(0)); // out of bounds.
        bytes = currentSize-offset; // whole container bytes copied.
    }

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,bytes)) return std::make_pair(false,static_cast<uint64_t>(0));

    // No bytes to copy:
    if (!bytes) return std::make_pair(true,0);

    // out of bounds (fail to copy):
    if (offset+bytes>currentSize) return std::make_pair(false,static_cast<uint64_t>(0));

    ////////////////////////////////////
    return copyOut2(buf,bytes,offset);
}

std::pair<bool, uint64_t> B_Base::copyToString(std::string &outStr, uint64_t bytes, const uint64_t &roOffset)
{
    uint64_t currentSize = size();

    uint64_t offset = roOffset;
    if (bytes == std::numeric_limits<uint64_t>::max())
    {
        if (offset>currentSize) return std::make_pair(false,static_cast<uint64_t>(0)); // out of bounds
        bytes = currentSize-offset; // whole container bytes copied.
    }

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,bytes)) return std::make_pair(false,static_cast<uint64_t>(0));

    // No bytes to copy:
    if (!bytes) return std::make_pair(true,0);

    // out of bounds (fail to copy):
    if (offset+bytes>currentSize) return std::make_pair(false,static_cast<uint64_t>(0));

    char outmem[8192];
    ////////////////////////////////////
    while (bytes)
    {
        size_t copyBytes = bytes>8192?8192:bytes;
        bytes-=copyBytes;

        std::pair<bool,uint64_t> outBytes = copyOut(outmem,copyBytes,offset);

        if (outBytes.first)
            outStr.append(outmem,outBytes.second);
        else
            return std::make_pair(false,outStr.size());

        offset+=copyBytes;
    }

    return std::make_pair(true,outStr.size());
}

std::string B_Base::toString(uint64_t bytes, const uint64_t &roOffset)
{
    std::string r;

    uint64_t currentSize = size();
    uint64_t offset = roOffset;

    if (bytes == std::numeric_limits<uint64_t>::max())
    {
        if (offset>currentSize)
            return r; // negative bytes copied.
        bytes = currentSize-offset; // whole container bytes copied.
    }

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,bytes))
        return r;

    // No bytes to copy:
    if (!bytes)
        return r;

    // out of bounds (fail to copy):
    if (offset+bytes>currentSize)
        return r;

    char outmem[8192];
    ////////////////////////////////////
    while (bytes)
    {
        size_t copyBytes = bytes>8192?8192:bytes;
        bytes-=copyBytes;
         std::pair<bool,uint64_t> outBytes = copyOut(outmem,copyBytes,offset);

         if (outBytes.first)
             r.append(outmem,outBytes.second);
         else
             return r;

        offset+=copyBytes;
    }

    return r;
}

uint64_t B_Base::toUInt64(int base, const uint64_t &bytes, const uint64_t &offset)
{
    return strtoull(toString(bytes,offset).c_str(),nullptr,base);
}

uint32_t B_Base::toUInt32(int base, const uint64_t &bytes, const uint64_t &offset)
{
    return strtoul(toString(bytes,offset).c_str(),nullptr,base);
}

bool B_Base::compare(const std::string &cmpString, bool caseSensitive, const uint64_t &offset)
{
    if (cmpString.size()!=size()) return false;
    return compare(cmpString.c_str(),cmpString.size(),caseSensitive,offset);
}

bool B_Base::compare(const void *mem, const uint64_t &len, bool caseSensitive, const uint64_t &offset)
{
    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,len)) return false;

    // No bytes to copy:
    //if (!len || offset+len==size()) return true;
    // No data to compare...
    if (!len) return true;

    // out of bounds (fail to compare):
    if (offset+len>size()) return false;

    /////////////////////////////

    return compare2(mem,len,caseSensitive,offset);
}

std::pair<bool,uint64_t> B_Base::find(const void *needle,const size_t &needle_len, bool caseSensitive, const uint64_t &offset, uint64_t searchSpace)
{
    uint64_t currentSize = size();

    char * c_needle = (char *)needle;

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,needle_len))
        return std::make_pair(false,std::numeric_limits<uint64_t>::max());

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,searchSpace))
        return std::make_pair(false,std::numeric_limits<uint64_t>::max());

    if (offset>currentSize)
        return std::make_pair(false,std::numeric_limits<uint64_t>::max());
    if (searchSpace == 0)
        searchSpace = currentSize-offset;
    if (searchSpace>currentSize-offset)
    {
        return std::make_pair(false,std::numeric_limits<uint64_t>::max());
    }
    if (searchSpace == 0)
        return std::make_pair(false,static_cast<uint64_t>(0));

    // not enough search space to found anything...
    if (searchSpace<needle_len)
        return std::make_pair(false,std::numeric_limits<uint64_t>::max());

    // nothing to be found... first position
    if (needle_len == 0)
        return std::make_pair(true,0);

    uint64_t currentOffset = offset;

    // Search only candidate starts whose full needle fits in the requested range.
    uint64_t candidateSpace = searchSpace-needle_len+1;
    std::pair<bool,uint64_t> pos = findChar(static_cast<unsigned char>(c_needle[0]),currentOffset,candidateSpace,caseSensitive);
    while (pos.first == true) // char detected...
    {
        /////////////////////////////////
        uint64_t displacement = pos.second-currentOffset;

        currentOffset+=displacement;
        searchSpace-=displacement;

        if (compare(needle,needle_len,caseSensitive,currentOffset))
            return std::make_pair(true,currentOffset);

        // no left space to consume.
        if (searchSpace<=needle_len)
        {
            break;
        }

        // skip char found.
        currentOffset+=1;
        searchSpace-=1;

        candidateSpace = searchSpace-needle_len+1;
        pos = findChar(static_cast<unsigned char>(c_needle[0]),currentOffset,candidateSpace,caseSensitive);
    }

    // not found
    return std::make_pair(false,static_cast<uint64_t>(0));

    /*
    if (searchSpace == 0) searchSpace = currentSize;

    //std::cout << "B_Base::find  Getting size() " << containerBytes << std::endl << std::flush;

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,needle_len)) return std::numeric_limits<uint64_t>::max();

    // Offset:bytes will overflow...
    if (CHECK_UINT_OVERFLOW_SUM(offset,searchSpace)) return std::numeric_limits<uint64_t>::max();

    // not enough search space to found anything...
    if (searchSpace<needle_len) return std::numeric_limits<uint64_t>::max();

    // nothing to found... first position
    if (needle_len == 0) return 0;

    // Reduce the needle size from the search space (optimization)
    searchSpace=searchSpace-needle_len+1;

    // calc search space available
    uint64_t availableSearchSpace= (currentSize-needle_len+1);

    // Verify if offset is appliable (bad offset)
    if (availableSearchSpace<offset) return std::numeric_limits<uint64_t>::max();

    // Apply offset:
    availableSearchSpace-=offset;

    // If searchSpace is lesser than available bytes... use searchSpace size instead.
    if (searchSpace<availableSearchSpace) availableSearchSpace=searchSpace;

    // start comparing at offset...
    for (uint64_t currentOffset=offset; currentOffset<availableSearchSpace; currentOffset++)
    {
        if (CHECK_UINT_OVERFLOW_SUM(currentOffset,needle_len)) std::numeric_limits<uint64_t>::max(); // ERROR...
        if (compare2(needle,needle_len,caseSensitive,currentOffset)) return currentOffset;
    }

    // TODO: found boolean flag instead.

    return std::numeric_limits<uint64_t>::max(); // not found.*/
}

std::pair<bool,uint64_t> B_Base::find(const std::list<std::string> &needles, std::string &needleFound, bool caseSensitive, const uint64_t &offset, const uint64_t &searchSpace)
{
    needleFound = "";
    std::pair<bool,uint64_t> first = std::make_pair(false,static_cast<uint64_t>(0));
    for (const std::string & needle : needles)
    {
        std::pair<bool,uint64_t> f;
        if ((f=find(needle.c_str(),needle.size(),caseSensitive,offset,searchSpace)).first && (!first.first || f.second < first.second))
        {
            // Match the earliest delimiter in the input, regardless of list order.
            needleFound = needle;
            first = f;
        }
    }
    return first;
}

uint64_t B_Base::size() const
{
    return containerBytes;
}

bool B_Base::isNull()
{
    return size()==0;
}

uint64_t B_Base::getMaxSize() const
{
    return maxSize;
}

void B_Base::setMaxSize(const uint64_t &value)
{
    maxSize = value;
}

uint64_t B_Base::getSizeLeft() const
{
    // ERR
    if (size()>maxSize)
        return 0;
    // DEF
    return maxSize-size();
}

void B_Base::reduceMaxSizeBy(const uint64_t &value)
{
    if ( value > getMaxSize() )
        throw std::runtime_error("Don't reduce the max size with a value greater than the current max.");

    setMaxSize( getMaxSize() - value );
}

bool B_Base::streamTo(Memory::Streams::StreamableObject *out, Streams::StreamableObject::Status &wrStatUpd)
{
    std::pair<bool,uint64_t> bytesAppended = appendTo(*out,wrStatUpd);
    if (bytesAppended.first==false)
    {
        out->writeEOF(false);
        return false;
    }
    else
    {
        out->writeEOF(true);
        return true;
    }
}

Mantids::Memory::Streams::StreamableObject::Status B_Base::write(const void * buf, const size_t &count, Mantids::Memory::Streams::StreamableObject::Status & wrStatUpd)
{
    Memory::Streams::StreamableObject::Status ret;
    std::pair<bool,uint64_t> bytesAppended = append(buf,count);
    ret.bytesWritten = bytesAppended.second;
    wrStatUpd.bytesWritten+=bytesAppended.second;
    if (bytesAppended.first==false)
    {
        ret.succeed=wrStatUpd.succeed=setFailedWriteState();
    }
    return ret;
}

B_Base *B_Base::copyToFS(const std::string &fileName, bool removeOnDestroy)
{
    B_MMAP * mmapbc = new B_MMAP();
    mmapbc->setFsBaseFileName(fsBaseFileName);
    mmapbc->setFsDirectoryPath(fsDirectoryPath);
    // TODO: passing filename when passing from chunks/mem to file.
    if (!mmapbc->referenceFile(fileName))
    {
        delete mmapbc;
        return nullptr;
    }
    mmapbc->setRemoveOnDestroy(removeOnDestroy);
    // dump this container into the mmaped binary container.
    std::pair<bool,uint64_t> bytesAppended = appendTo(*mmapbc);
    if (bytesAppended.second!=size() || !bytesAppended.first)
    {
        mmapbc->setRemoveOnDestroy(true);
        delete mmapbc;
        return nullptr;
    }
    return mmapbc;
}

std::string B_Base::getFsDirectoryPath() const
{
    return fsDirectoryPath;
}

void B_Base::setFsDirectoryPath(const std::string &value)
{
    fsDirectoryPath = value;
}

std::string B_Base::getFsBaseFileName() const
{
    return fsBaseFileName;
}

void B_Base::setFsBaseFileName(const std::string &value)
{
    fsBaseFileName = value;
}

std::string B_Base::getCurrentFileName() const
{
    return "";
}

std::pair<bool,uint64_t> B_Base::copyTo2(StreamableObject &bc, const uint64_t &bytes, const uint64_t &offset)
{
    Memory::Streams::StreamableObject::Status wrStatUpd;
    return copyTo2(bc,wrStatUpd,bytes,offset);
}

void B_Base::incContainerBytesCount(const uint64_t &i)
{
    setContainerBytes(size()+i);
}

void B_Base::decContainerBytesCount(const uint64_t &i)
{
    setContainerBytes(size()-i);
}

void B_Base::setContainerBytes(const uint64_t &value)
{
    containerBytes = value;
}

uint64_t B_Base::copyToStreamUsingCleanVector(std::ostream &bc, std::vector<BinaryContainerChunk> copyChunks)
{
    uint64_t dataCopied = 0;

    // Appending mode.
    for (size_t i=0; i<copyChunks.size();i++)
    {
        bc.write(copyChunks[i].rodata,copyChunks[i].rosize);
        if (!bc.good())
        {
            break;
        }
        dataCopied+= copyChunks[i].rosize;
    }

    return dataCopied;
}

uint64_t B_Base::copyToSOUsingCleanVector(StreamableObject &bc, std::vector<BinaryContainerChunk> copyChunks, Streams::StreamableObject::Status &wrStatUpd)
{
    Memory::Streams::StreamableObject::Status acum;
    // Appending mode.
    for (size_t i=0; i<copyChunks.size();i++)
    {
        Memory::Streams::StreamableObject::Status cur = bc.writeFullStream(copyChunks[i].rodata,copyChunks[i].rosize,wrStatUpd);
        acum+=cur;
        if (!cur.succeed || cur.bytesWritten!=copyChunks[i].rosize || cur.finish)
        {
            return acum.bytesWritten;
        }
    }
    return acum.bytesWritten;
}
