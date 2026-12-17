#include <mdz_mem_vars/a_bin.h>
#include <mdz_mem_vars/a_ptr.h>
#include <mdz_mem_vars/a_stringlist.h>
#include <mdz_mem_vars/a_datetime.h>
#include <mdz_mem_vars/a_double.h>
#include <mdz_mem_vars/a_int8.h>
#include <mdz_mem_vars/a_ipv4.h>
#include <mdz_mem_vars/a_macaddr.h>
#include <mdz_mem_vars/a_map.h>
#include <mdz_mem_vars/a_string.h>
#include <mdz_mem_vars/a_varchar.h>
#include <mdz_mem_vars/b_chunks.h>
#include <mdz_mem_vars/b_mem.h>
#include <mdz_mem_vars/b_mmap.h>
#include <mdz_mem_vars/b_ref.h>
#include <mdz_mem_vars/nullcontainer.h>
#include <mdz_mem_vars/streamablefile.h>
#include <mdz_mem_vars/streamableprocess.h>
#include <mdz_mem_vars/streamablestring.h>
#include <mdz_mem_vars/streamablenull.h>
#include <mdz_hlp_functions/mem.h>

#include <algorithm>
#include <fcntl.h>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <stdexcept>
#include <unistd.h>

using namespace Mantids::Memory::Containers;
using namespace Mantids::Memory::Abstract;
using namespace Mantids::Memory::Streams;

namespace MemoryTests {

/** @brief Report a failed regression without relying on enabled assertions. */
void require(bool result, const char *message)
{
    if (!result)
    {
        throw std::runtime_error(message);
    }
}

/** @brief Check identical search semantics across all storage backends. */
void checkSearch(B_Base &data)
{
    require(data.findChar('a').first && data.findChar('a').second==1,"default character search");
    require(data.findChar('a',0,0,true).second==2,"case-sensitive character search");
    require(data.findChar('a',0,0,false).second==1,"case-insensitive character search");
    require(!data.findChar('z',0,3,true).first,"character search limit");
    require(!data.findChar('a',data.size()+1).first,"invalid character offset");
    require(!data.find("az",2,true,0,3).first,"needle must fit inside search range");
    require(!data.find("zz",2,true).first,"partial needle at end");
    require(!data.find("zz",2,true,3,1).first,"needle larger than remaining bytes");
    require(data.find("Az",2,false).first && data.find("Az",2,false).second==2,"case-insensitive needle");
    const char highByte[] = {static_cast<char>(0xff)};
    B_MEM high(highByte,1);
    require(high.find(highByte,1,false).first,"unsigned character search");
}

/** @brief Exercise searches over contiguous, chunked and mapped data. */
void search()
{
    B_MEM memory("xAaz",4);
    checkSearch(memory);
    B_Chunks chunks;
    chunks.setMaxChunkSize(2);
    chunks.append("xAaz");
    checkSearch(chunks);
    B_MMAP mapped;
    require(mapped.referenceFile(""),"create search mapping");
    mapped.setRemoveOnDestroy(true);
    require(mapped.append("xAaz").first,"populate search mapping");
    checkSearch(mapped);
    B_MEM empty;
    require(empty.displace().first,"empty displacement");
}

/** @brief Keep reference sizes and positions inside their view after source changes. */
void reference()
{
    B_Chunks source("prefix-xAaz-tail");
    B_Ref view(&source,7,4);
    checkSearch(view);
    require(!view.findChar('t').first,"reference search must not escape view");
    B_Ref nested(&view,1,2);
    require(nested.findChar('a',0,0,true).second==1,"nested reference offset");
    require(!view.reference(nullptr),"null reference rejected");
    require(!view.reference(&view),"self reference rejected");
    require(source.truncate(2).first,"shrink reference source");
    require(view.size()==0,"reference size after source shrinks");
    require(!view.findChar('x').first,"empty reference search");
    view.clear();
    require(view.size()==0,"cleared reference size");
}

/** @brief Verify prepend order, partial writes, limits and truncation boundaries. */
void chunks()
{
    B_Chunks data("tail");
    data.setMaxChunkSize(2);
    require(data.prepend("abcdef").first,"multi-chunk prepend");
    require(data.toString()=="abcdeftail","prepend preserves byte order");
    require(data.truncate(0).first && data.size()==0,"truncate at first chunk");
    data.setMaxChunks(2);
    data.append("xy");
    std::pair<bool,uint64_t> partial = data.prepend("abcdef");
    require(!partial.first && partial.second==2,"partial prepend byte count");
    char out[4];
    require(data.copyOut(out,4).first && std::string(out,4)=="abxy","partial prepend offsets");
    data.clear();
    data.setMaxChunkSize(0);
    partial = data.append("x");
    require(!partial.first && partial.second==0 && data.size()==0,"zero chunk size rejected");
    data.setMaxChunkSize(2);
    data.setMaxChunks(10);
    data.append("keep");
    B_Base &base = data;
    base = base;
    require(data.toString()=="keep","base self assignment");
    B_Chunks destination("old:");
    data.clear();
    data.append("ab,rest");
    require(data.displaceUntil(destination,",",1,7,true)==0,"displace delimiter");
    require(destination.toString()=="old:ab" && data.toString()=="rest","displace only copied source bytes");
}

/** @brief Exercise mapped mutations, clearing, read-only files and chunk spillover. */
void mapped()
{
    B_MMAP data;
    require(data.referenceFile(""),"create mapping");
    data.setRemoveOnDestroy(true);
    require(data.append("tail").second==4 && data.toString()=="tail","mapped append updates view");
    require(data.prepend("head").first && data.toString()=="headtail","mapped prepend preserves old data");
    require(data.truncate(6).first && data.toString()=="headta","mapped truncate success");
    require(data.displace(4).first && data.toString()=="ta","mapped displacement");
    B_MMAP readonly;
    require(readonly.referenceFile(data.getCurrentFileName(),true,false),"open read-only mapping");
    require(!readonly.displace(1).first && readonly.toString()=="ta","read-only displacement rejected");
    require(!readonly.truncate(1).first && readonly.toString()=="ta","failed truncate preserves view");
    readonly.clear();
    require(readonly.size()==0 && readonly.toString().empty(),"clear drops mapped view");
    data.clear();
    require(data.size()==0,"clear mapped size");
    B_Chunks spilled("xy");
    spilled.setMaxContainerSizeUntilGoingToFS(3);
    require(spilled.append("Az").first && spilled.isUsingFiles(),"spill chunks into file");
    require(spilled.toString()=="xyAz","spill retains content");
    require(!spilled.findChar('a',0,3,true).first,"spill delegates search options");
    require(spilled.findChar('a',0,4,false).second==2,"spill case-insensitive search");
    const std::string longValue(65537,'q');
    require(spilled.prepend(longValue.data(),longValue.size()).first,"large mapped prepend");
    require(spilled.toString()==longValue+"xyAz","large mapped prepend content");

    // A sparse file checks 64-bit view sizes without allocating or writing 4 GiB of data.
    if (sizeof(size_t)>4)
    {
        const uint64_t length = static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())+2;
        FileMap largeFile;
        require(largeFile.openFile(data.getFsDirectoryPath()+"/mantids-memory-large-"+std::to_string(getpid()),false,true),"create sparse file");
        largeFile.setRemoveOnDestroy(true);
        require(largeFile.mmapTruncate(length),"resize sparse file");
        largeFile.getMmapAddr()[length-1] = 'z';
        B_MMAP largeView;
        require(largeView.referenceFile(largeFile.getCurrentFileName(),true,false),"reference sparse file");
        require(largeView.size()==length && largeView.toString(1,length-1)=="z","64-bit mapped view size");
        require(largeView.findChar('z',length-1,1,true).second==length-1,"64-bit mapped search offset");
        require(!largeFile.mmapAppend("x",std::numeric_limits<uint64_t>::max()).first,"mapped size overflow rejected");
        require(largeFile.getFileOpenSize()==length,"overflow preserves mapping");
    }
}

/** @brief Check binary replacement, embedded zeros, empty constructors and deep copies. */
void binary()
{
    BINARY::sBinContainer empty(0);
    require(empty.dataSize==0,"empty binary constructor size");
    char initial[] = "abcd";
    BINARY::sBinContainer input(initial,4);
    BINARY data;
    require(data.setValue(&input),"set binary value");
    const std::string expected("x\0y",3);
    require(data.fromString(expected) && data.toString()==expected,"binary fromString size");
    std::unique_ptr<Var> copy(data.copy());
    require(copy.get() && copy->toString()==expected,"binary deep copy");
    BINARY::sBinContainer *own = static_cast<BINARY::sBinContainer *>(data.getDirectMemory());
    require(data.setValue(own) && data.toString()==expected,"binary self replacement");
    for (size_t i=0; i<100; ++i)
    {
        require(data.fromString(std::string(i,'b')),"repeated binary replacement");
    }
    require(data.fromString("") && data.toString().empty(),"empty binary replacement");
    bool rejected = false;
    try
    {
        BINARY::sBinContainer oversized(std::numeric_limits<size_t>::max());
    }
    catch (const std::bad_alloc &)
    {
        rejected = true;
    }
    require(rejected,"binary allocation overflow rejected");
}

/** @brief Verify initial strings, reported lengths and overlapping assignments. */
void varchar()
{
    VARCHAR data(8);
    require(data.toString().empty() && data.getFillSize()==0,"varchar starts empty");
    require(data.fromString("abcdef") && data.getFillSize()==6,"varchar stores fill size");
    require(data.setValue(data.getValue()+2) && data.toString()=="cdef","overlapping varchar assignment");
    require(!data.fromString("0123456789") && data.toString()=="01234567","varchar truncation");
    require(data.getFillSize()==8 && data.getWasTruncated(),"truncated varchar metadata");
    require(data.fromString("") && data.getFillSize()==0,"clear varchar metadata");
}

/** @brief Supply a short-writing or stalled output for stream regressions. */
class ShortWriter : public StreamableObject
{
public:
    size_t limit, calls;
    bool stall;
    /** @brief Configure total accepted bytes and optional zero-progress writes. */
    ShortWriter(size_t bytes, bool zero = false) : limit(bytes), calls(0), stall(zero) {}
    /** @brief This fixture has no readable stream. */
    bool streamTo(StreamableObject *, Status &) override { return false; }
    /** @brief Accept at most two bytes per call, then fail or stall. */
    Status write(const void *, const size_t &count, Status &update) override
    {
        require(++calls<10,"zero-progress stream loop");
        Status result;
        if (stall)
        {
            return result;
        }
        if (!limit)
        {
            result.succeed = update.succeed = false;
            return result;
        }
        result.bytesWritten = std::min(count,std::min(limit,static_cast<size_t>(2)));
        limit-=result.bytesWritten;
        update+=result;
        return result;
    }
};

/** @brief Ensure copy results expose output errors and retain partial byte counts. */
void streams()
{
    ShortWriter stalled(0,true);
    StreamableObject::Status status;
    require(!stalled.writeFullStream("abc",3,status).succeed && !status.succeed,"stalled stream fails");
    B_Chunks source("abcdef");
    source.setMaxChunkSize(2);
    ShortWriter shortOutput(3);
    StreamableObject::Status partialStatus;
    std::pair<bool,uint64_t> result = source.appendTo(shortOutput,partialStatus);
    require(!result.first && result.second==3 && !partialStatus.succeed,"partial stream error propagated");
    B_Chunks limited;
    limited.setMaxChunkSize(2);
    limited.setMaxChunks(1);
    StreamableObject::Status limitedStatus;
    StreamableObject::Status written = limited.write("abcd",4,limitedStatus);
    require(!written.succeed && written.bytesWritten==2 && limitedStatus.bytesWritten==2,"partial container write count");
    std::ostringstream failed;
    failed.setstate(std::ios::badbit);
    result = source.copyToStream(failed);
    require(!result.first && result.second==0,"ostream error propagated");
    B_Chunks full("existing");
    full.setMaxSize(full.size());
    B_Chunks input("a,b");
    require(input.displaceUntil(full,",",1,3,true)==-1 && input.toString()=="a,b","failed copy retains source");
    NullContainer counter;
    StreamableObject::Status countStatus;
    require(counter.writeFullStream("abcd",4,countStatus).bytesWritten==4 && counter.size()==4 && countStatus.bytesWritten==4,"null container consumes each byte once");
    StreamableNull sink;
    StreamableObject::Status sinkStatus;
    require(sink.writeFullStream("abcd",4,sinkStatus).bytesWritten==4 && sinkStatus.bytesWritten==4,"null stream consumes all bytes");
#ifndef _WIN32
    StreamableProcess unsupportedOutput(nullptr);
    StreamableObject::Status unsupportedStatus;
    require(!source.appendTo(unsupportedOutput,unsupportedStatus).first && !unsupportedStatus.succeed,"returned write failure reaches aggregate status");
#endif
}

/** @brief Check read/write descriptor selection without changing the process descriptors. */
void files()
{
    B_MMAP temporary;
    require(temporary.referenceFile(""),"create stream file");
    temporary.setRemoveOnDestroy(true);
    temporary.append("ab");
    StreamableFile file;
    require(file.open(temporary.getCurrentFileName().c_str(),O_RDONLY,0600)>=0,"open read stream");
    StreamableObject::Status status;
    require(!file.write("x",1,status).succeed,"read-only stream has no writer");
    require(file.open(temporary.getCurrentFileName().c_str(),O_WRONLY,0600)>=0,"open write stream");
    StreamableString output;
    StreamableObject::Status readStatus;
    require(!file.streamTo(&output,readStatus),"write-only stream has no reader");
    StreamableObject::Status writeStatus;
    require(file.write("c",1,writeStatus).succeed,"append through write descriptor");
    require(file.open(temporary.getCurrentFileName().c_str(),O_RDONLY,0600)>=0,"reopen stream");
    StreamableObject::Status finalStatus;
    require(file.streamTo(&output,finalStatus) && output.getValue()=="abc","stream file appends at EOF");
    int readDescriptor = ::open(temporary.getCurrentFileName().c_str(),O_RDONLY);
    int writeDescriptor = ::open(temporary.getCurrentFileName().c_str(),O_WRONLY);
    require(readDescriptor>=0 && writeDescriptor>=0,"open separate descriptors");
    StreamableFile separate(readDescriptor,writeDescriptor);
    StreamableObject::Status separateStatus;
    require(separate.write("d",1,separateStatus).bytesWritten==1,"write through separate descriptor");
    StreamableString separateOutput;
    require(separate.streamTo(&separateOutput,separateStatus) && separateOutput.getValue()=="abcd","separate writer seeks its own EOF");
}

/** @brief Preserve both process output channels when both are ready at once. */
void process()
{
#ifndef _WIN32
    Mantids::Helpers::AppSpawn *spawner = new Mantids::Helpers::AppSpawn;
    StreamableProcess source(spawner);
    require(spawner->setExec("/bin/sh"),"locate process fixture");
    spawner->addArgument("-c");
    spawner->addArgument("printf out; printf err >&2");
    require(spawner->spawnProcess(true,true),"spawn process fixture");
    // Waiting first makes both small outputs available in the same poll response.
    spawner->waitUntilProcessEnds();
    StreamableString output;
    StreamableObject::Status status;
    require(source.streamTo(&output,status) && output.getValue()=="outerr" && status.bytesWritten==6,"simultaneous process output is retained");
#endif
}

/** @brief Exercise helper operations whose last block is shorter than 64 KiB. */
void helpers()
{
    const size_t length = 65537;
    std::string first(length,'x'), second(first);
    require(Mantids::Helpers::Mem::memcmp64(first.data(),second.data(),length)==0,"large equal comparison");
    second[length-1] = 'y';
    require(Mantids::Helpers::Mem::memcmp64(first.data(),second.data(),length)!=0,"large final-byte comparison");
    std::vector<char> data(length+17,'x');
    data[0] = 'a';
    data[length-1] = 'z';
    Mantids::Helpers::Mem::memmove64(data.data()+17,data.data(),length);
    require(data[17]=='a' && data[length+16]=='z',"large backward overlapping move");
    Mantids::Helpers::Mem::memmove64(data.data(),data.data()+17,length);
    require(data[0]=='a' && data[length-1]=='z',"large forward overlapping move");
}

/** @brief Retain pointer text through copies and ownership transitions. */
void ownedPointers()
{
    PTR original;
    std::unique_ptr<Var> copy;
    {
        const std::string source = "retained text";
        require(original.setOwnedValue(source), "retain pointer text");
        copy.reset(original.copy());
    }
    original.setValue(original.getValue());
    require(std::string(static_cast<char *>(original.getValue())) == "retained text", "same address retains ownership");
    original.setValue(nullptr);
    auto *retained = static_cast<PTR *>(copy.get());
    require(std::string(static_cast<char *>(retained->getValue())) == "retained text", "copy retains ownership");
    std::unique_ptr<Var> second(retained->copy());
    retained->setOwnedValue("replacement");
    require(std::string(static_cast<char *>(static_cast<PTR *>(second.get())->getValue())) == "retained text", "replacement leaves copy alive");
    char borrowed[] = "borrowed";
    retained->setValue(borrowed);
    require(retained->getValue() == borrowed, "switch to borrowed address");
    retained->setOwnedValue("");
    require(retained->getValue() && *static_cast<char *>(retained->getValue()) == 0, "owned empty text is terminated");
    retained->setOwnedValue(std::string("a\0b", 3));
    require(std::string(static_cast<char *>(retained->getValue()), 3) == std::string("a\0b", 3), "owned embedded null bytes");
    retained->setOwnedValue("ABC");
    require(retained->fromString("FF") && reinterpret_cast<uintptr_t>(retained->getValue()) == 255, "parse borrowed address");
    const std::string address = retained->toString();
    require(retained->fromString(address) && reinterpret_cast<uintptr_t>(retained->getValue()) == 255, "pointer serialization round trip");
    retained->setOwnedValue("old");
    require(!retained->fromString("invalid") && !retained->getValue(), "invalid address clears ownership");
    require(retained->fromString("") && !retained->getValue(), "empty address clears ownership");
}

/** @brief Round-trip CSV without losing commas, quotes, empty fields or null bytes. */
void stringLists()
{
    const std::list<std::string> values = {"", "a,b", "a\"b", "line\nfeed", std::string("a\0b", 3)};
    STRINGLIST source(values);
    STRINGLIST result;
    require(result.fromString(source.toString()) && result.getValue() == values, "CSV round trip");
    require(result.fromString("") && result.getValue().empty(), "empty CSV is an empty list");
    require(result.fromString("\"\"") && result.getValue() == std::list<std::string>({""}), "quoted empty element");
    require(result.fromString("a,,") && result.getValue() == std::list<std::string>({"a", "", ""}), "trailing empty CSV fields");
    const auto previous = result.getValue();
    require(!result.fromString("\"unterminated") && result.getValue() == previous, "unterminated CSV preserves previous value");
    require(!result.fromString("\"closed\"suffix") && result.getValue() == previous, "suffix after quoted field rejected");
}

/** @brief Check scalar type identity and repeated map pointer assignments. */
void abstract()
{
    INT8 number(7);
    require(number.getVarType()==Var::TYPE_INT8,"int8 constructor type");
    DOUBLE decimal(1.5);
    require(!decimal.fromString("invalid") && decimal.getValue()==1.5,"double invalid input reports failure");
    require(!decimal.fromString("1e999999"),"double out-of-range input reports failure");
    DATETIME date;
    date.fromString("T");
    require(date.getValue()==0,"incomplete date does not read uninitialized seconds");
    date.fromString("2020-01-01 12");
    require(date.getValue()==0,"incomplete date does not produce a date");
    IPV4 address(IPV4::_fromString("192.168.1.2"),24);
    require(address.matchRange("192.168.1.99") && !address.matchRange("192.168.2.2"),"CIDR range matching");
    require(IPV4::_matchRange("10.1.0.0/16","10.1.255.255") && !IPV4::_matchRange("10.1.0.0/16","11.1.0.0"),"CIDR non-octet byte order");
    require(IPV4::_matchRange("0.0.0.0/0","203.0.113.5"),"zero-bit CIDR mask");
    require(!IPV4::_matchRange("192.168.1.0/25","192.168.1.128"),"non-octet CIDR mask");
    require(IPV4::_toString(IPV4::_fromCIDRMask(25))=="255.255.255.128","CIDR mask generation");
    require(!address.fromString("192.168.1.2/ab"),"nonnumeric CIDR rejected");
    unsigned char unaligned[ETH_ALEN+1] = {0,1,2,3,4,5,6};
    uint64_t hash = MACADDR::_toHash(unaligned+1);
    MACADDR::_fromHASH(hash,unaligned+1);
    require(MACADDR::_toString(unaligned+1)=="01:02:03:04:05:06","unaligned MAC hash conversion");
    require(MACADDR::_fromHASHToString(MACADDR::_fromStringToHASH("01:02:03:04:05:06"))=="01:02:03:04:05:06","MAC string hash roundtrip");
    Map data;
    STRING *value = new STRING("hello");
    data.set("key",value);
    data.set("key",value);
    require(data.getAsString("key")=="hello","map identical pointer replacement");
    Map *child = new Map;
    data.set("child",child);
    data.set("child",child);
    require(data.getSubMap("child")==child,"submap identical pointer replacement");
}

/** @brief Compare deterministic random container mutations with std::string. */
void checkModel(bool useFiles)
{
    B_Chunks data;
    data.setMaxChunkSize(7);
    if (useFiles)
    {
        data.setMaxContainerSizeUntilGoingToFS(20);
    }
    std::string expected;
    std::mt19937 random(12345);
    for (size_t i=0; i<2000; ++i)
    {
        size_t count = random()%30;
        std::string bytes(count,static_cast<char>('a'+random()%26));
        switch (random()%5)
        {
        case 0:
            require(data.append(bytes.data(),bytes.size()).first,"model append");
            expected+=bytes;
            break;
        case 1:
            require(data.prepend(bytes.data(),bytes.size()).first,"model prepend");
            expected.insert(0,bytes);
            break;
        case 2:
            require(data.displace(count).first,"model displacement");
            expected.erase(0,std::min(count,expected.size()));
            break;
        case 3:
            if (count<expected.size())
            {
                require(data.truncate(count).first,"model truncate");
                expected.resize(count);
            }
            break;
        default:
            if (random()%10==0)
            {
                data.clear();
                expected.clear();
            }
            break;
        }
        require(data.size()==expected.size() && data.toString()==expected,"model content and size");
        if (!expected.empty())
        {
            size_t offset = random()%expected.size();
            char needle = static_cast<char>('a'+random()%26);
            std::pair<bool,uint64_t> found = data.findChar(needle,offset,0,true);
            size_t position = expected.find(needle,offset);
            require(found.first==(position!=std::string::npos),"model search result");
            require(!found.first || found.second==position,"model search position");
        }
    }
}

}

/** @brief Run an isolated regression group so failures cannot hide other groups. */
int main(int argc, char **argv)
{
    try
    {
        MemoryTests::require(argc==2,"expected test group");
        const std::string group(argv[1]);
        if (group=="search") { MemoryTests::search(); }
        else if (group=="reference") { MemoryTests::reference(); }
        else if (group=="chunks") { MemoryTests::chunks(); }
        else if (group=="mapped") { MemoryTests::mapped(); }
        else if (group=="binary") { MemoryTests::binary(); }
        else if (group=="varchar") { MemoryTests::varchar(); }
        else if (group=="streams") { MemoryTests::streams(); }
        else if (group=="files") { MemoryTests::files(); }
        else if (group=="process") { MemoryTests::process(); }
        else if (group=="helpers") { MemoryTests::helpers(); }
        else if (group=="abstract") { MemoryTests::abstract(); }
        else if (group=="ownedptr") { MemoryTests::ownedPointers(); }
        else if (group=="csv") { MemoryTests::stringLists(); }
        else if (group=="model")
        {
            MemoryTests::checkModel(false);
            MemoryTests::checkModel(true);
        }
        else { throw std::runtime_error("unknown test group"); }
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << std::endl;
        return 1;
    }
    return 0;
}
