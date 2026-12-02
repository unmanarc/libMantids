#include <mdz_hlp_functions/stdvector.h>
#include <mdz_hlp_functions/stdlist.h>
#include <mdz_hlp_functions/stdset.h>
#include <mdz_hlp_functions/stdmap.h>
#include <mdz_hlp_functions/encoders.h>
#include <mdz_hlp_functions/file.h>
#include <mdz_hlp_functions/random.h>
#include <mdz_hlp_functions/crypto.h>
#include <mdz_hlp_functions/os.h>
#include <mdz_hlp_functions/json.h>
#include <mdz_hlp_functions/appexec.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#ifndef _WIN32
#include <sys/utsname.h>
#include <sys/wait.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace HelpersRegressions {

using namespace Mantids::Helpers;

/** @brief Fail a regression with a concise explanation. */
void require(bool condition, const std::string &message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

/** @brief Include all container headers together and exercise each overload. */
void containers()
{
    const std::vector<int> vector = {1,2};
    const std::list<int> list = {1,2};
    const std::set<int> set = {1,2};
    const std::map<int,std::string> map = {{1,"one"},{2,"two"}};
    require(contains(vector,2) && !contains(vector,3),"vector lookup");
    require(contains(list,2) && !contains(list,3),"list lookup");
    require(contains(set,2) && !contains(set,3),"set lookup");
    require(contains(map,2) && !contains(map,3),"map key lookup");
    require(!contains(std::vector<int>(),1) && !contains(std::map<int,int>(),1),"empty lookup");
}

/** @brief Check known encodings and all byte values, including signed char input. */
void encoders()
{
    std::string bytes;
    for (unsigned int value=0; value<256; value++)
    {
        bytes += static_cast<char>(value);
        const std::string byte(1,static_cast<char>(value));
        const std::string hex = Encoders::toHex(reinterpret_cast<const unsigned char *>(byte.data()),1);
        require(Encoders::toHexPair(byte[0],1) == hex[0] && Encoders::toHexPair(byte[0],2) == hex[1],"hexadecimal nibbles");
        require(Encoders::fromURL(Encoders::toURL(byte)) == byte,"URL byte round trip");
        require(Encoders::fromURL(Encoders::toURL(byte,Encoders::ENC_QUOTEPRINT)) == byte,"quoted URL byte round trip");
    }
    require(Encoders::toURL("a b-_") == "a%20b%2D%5F","preserve strict URL rules");
    require(Encoders::fromURL("%Q0%0%+%") == "%Q0%0%+%","preserve malformed percent codes and plus");
    require(Encoders::toBase64("foobar") == "Zm9vYmFy","known Base64 encoding");
    require(Encoders::fromBase64("Zg==") == "f" && Encoders::fromBase64("Zm8") == "fo","Base64 tail handling");
    require(Encoders::fromBase64("Zm9v!ignored") == "foo","Base64 keeps prefix decoding");
    require(Encoders::fromBase64(std::string("Zg")+'\xFF') == "f","Base64 stops at non-ASCII input");
    for (size_t length=0; length<=bytes.size(); length++)
    {
        const std::string input = bytes.substr(0,length);
        const std::string encoded = Encoders::toBase64(input);
        require(Encoders::fromBase64(encoded) == input,"binary Base64 round trip");
        require(Encoders::fromBase64ToBin(encoded)->toString() == input,"binary container decoding");
        require(Encoders::fromBase64Obf(Encoders::toBase64Obf(input)) == input,"obfuscated Base64 round trip");
    }
    std::string escaped = "a\\0xFF\\0x00\\0x41\\0xGG";
    Encoders::replaceHexCodes(escaped);
    require(escaped == std::string("a\xFF\0A",4)+"\\0xGG","hexadecimal replacement");
}

/** @brief Verify read and write status, including failures after opening a file. */
void files()
{
#ifndef _WIN32
    char path[] = "/tmp/libmantids-helpers-XXXXXX";
    int descriptor = mkstemp(path);
    require(descriptor >= 0,"create temporary file");
    close(descriptor);
    const std::string content("one\0two\n",8);
    bool ok = false;
    require(File::loadStringIntoFile(path,content),"write binary string");
    require(File::loadFileIntoString(path,&ok) == content && ok,"read complete binary string");
    require(File::loadStringIntoFile(path,""),"truncate to empty");
    require(File::loadFileIntoString(path,&ok).empty() && ok,"read empty file");
    unlink(path);
    require(File::loadFileIntoString(path,&ok).empty() && !ok,"missing file status");
    require(File::loadFileIntoString("/tmp",&ok).empty() && !ok,"read failure after opening directory");
    require(!File::loadStringIntoFile("/tmp",content),"unwritable destination");
    if (access("/dev/full",W_OK) == 0)
    {
        require(!File::loadStringIntoFile("/dev/full",content),"delayed write failure");
    }
#endif
}

/** @brief Check salt bounds, unaligned destinations, lengths and shuffle stability. */
void random()
{
    unsigned char salt[19];
    std::fill(salt,salt+sizeof(salt),0xA5);
    Random::createRandomSalt32(salt+1);
    require(salt[0] == 0xA5 && salt[5] == 0xA5,"32-bit salt bounds");
    Random::createRandomSalt128(salt+1);
    require(salt[0] == 0xA5 && salt[17] == 0xA5 && salt[18] == 0xA5,"128-bit salt bounds");
    const std::string letters = Random::createRandomString(100);
    const std::string hex = Random::createRandomHexString(100);
    require(letters.size() == 100 && letters.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == std::string::npos,"random string alphabet");
    require(hex.size() == 200 && hex.find_first_not_of("0123456789ABCDEF") == std::string::npos,"random hex alphabet");
    bool rejected = false;
    try
    {
        Random::createRandomHexString(std::numeric_limits<size_t>::max()/2+1);
    }
    catch (const std::length_error &)
    {
        rejected = true;
    }
    require(rejected,"reject overflowing hex length");
    std::vector<int> first = {0,1,2,3,4,5};
    std::vector<int> second = first;
    Random::safe_random_shuffle(first.begin(),first.end(),123);
    Random::safe_random_shuffle(second.begin(),second.end(),123);
    require(first == second,"repeatable seeded shuffle");
    std::sort(first.begin(),first.end());
    require(first == std::vector<int>({0,1,2,3,4,5}),"shuffle preserves elements");
    first.clear();
    Random::safe_random_shuffle(first.begin(),first.end(),123);
}

/** @brief Check binary containers, memory blocks and macro expression precedence. */
void memory()
{
    Mem::xBinContainer empty(0);
    require(empty.toString().empty(),"empty container conversion");
    Mem::xBinContainer bytes(2);
    bytes += 'a';
    bytes += 'b';
    bytes += 'c';
    require(bytes.toString() == "ab","fixed container capacity");
    Mem::xBinContainer copied(bytes);
    static_cast<char *>(copied.data)[0] = 'z';
    require(bytes.toString() == "ab" && copied.toString() == "zb","independent buffer copy");
    Mem::xBinContainer assigned(0);
    assigned = copied;
    assigned = assigned;
    require(assigned.toString() == "zb" && assigned.data != copied.data,"buffer assignment owns storage");
    assigned = empty;
    require(assigned.toString().empty(),"assign empty container");
    Mem::xBinContainer capacity(4);
    capacity += 'a';
    Mem::xBinContainer capacityCopy(capacity);
    capacityCopy += 'b';
    require(capacityCopy.toString() == "ab" && capacity.toString() == "a","copy retains unused capacity");
    char text[4];
    SecBACopy(text,"longer");
    require(std::string(text) == "lon","bounded terminated array copy");
    require(TB_MULT == 1099511627776ULL,"terabyte multiplier");
    const uint64_t high = std::numeric_limits<uint64_t>::max();
    require(CHECK_UINT_OVERFLOW_SUM(high,1ULL),"unsigned addition overflow");
    require(!CHECK_UINT_OVERFLOW_SUM(1ULL,2ULL),"ordinary unsigned sum");
    require(CHECK_UINT_OVERFLOW_REM(1ULL << 1,3ULL),"subtraction operand precedence");
    std::string original(65537,'a');
    std::string copy(original.size(),'b');
    Mem::memcpy64(&copy[0],original.data(),original.size());
    require(Mem::memcmp64(original.data(),copy.data(),original.size()) == 0,"memory block boundary");
    require(Mem::memicmp2("AbC","aBc",3,false) == 0,"ASCII case folding");
}

/** @brief Verify parser ownership, float macros and composed value expressions. */
void json()
{
    JSONReader2 reader;
    Json::Value root;
    require(!reader.parse("{",root),"report invalid JSON");
    {
        JSONReader2 copied(reader);
        require(copied.getFormattedErrorMessages() == reader.getFormattedErrorMessages(),"copy parser errors");
        require(copied.parse("{\"value\":1.5}",root),"parse using copied reader");
        reader = copied;
        reader = reader;
    }
    require(reader.parse("{\"value\":1.5,\"items\":[1.5,\"text\"]}",root),"original reader outlives its copy");
    require(JSON_ASFLOAT(root,"value",0.0f) == 1.5f,"object float macro");
    Json::Value *value = &root["value"];
    require(JSON_ASFLOAT_D(*value,0.0f) == 1.5f,"direct float macro with dereferenced expression");
    require(JSON_ASDOUBLE_D(*value,0.0) == 1.5,"direct numeric expression");
    require(JSON_ARRAY_ASFLOAT(root["items"],0,0.0f) == 1.5f,"array float macro");
    require(JSON_ARRAY_ASFLOAT(root["items"],1,2.0f) == 2.0f,"float fallback for wrong type");
    const int64_t negative = -1;
    require(JSON_ARRAY_ASSTRING(root["items"],negative,"fallback") == "fallback","negative array index fallback");
    require(JSON_ARRAY_ASSTRING(root["items"],9,"fallback") == "fallback","large array index fallback");
    require(jsonToStringList(root,"items") == std::list<std::string>({"text"}),"filter string list elements");
    require(jsonToString(Json::Value("text")) == "\"text\"","compact JSON serialization");
}

/** @brief Check both cipher variants, a pre-change fixture, empty data and failures. */
void crypto()
{
    Crypto instance;
    bool ok = false;
    require(Crypto::AES256DecryptB64v2("fJ+j8BifWerSNNT0d4U3lgLeWbTVZ++7KOiraHnOSlNNqGD7/A==","12345678",&ok) == "Hello" && ok,"read existing v2 data");
    // Independent AES-GCM fixtures use a fixed salt, not this library's encoder.
    require(Crypto::AES256DecryptB64("AAECAwQFBgcICQoLDA0OD/6ecqQeUItV1WtJnS82W/HTy3hCPA==","12345678",&ok) == "Hello" && ok,"16-byte IV reference data");
    require(Crypto::AES256DecryptB64v2("AAECAwQFBgcICQoLDA0ODzu2Kc8jnnFByvH8LXTaxnFzFVRj5Q==","12345678",&ok) == "Hello" && ok,"12-byte IV reference data");
    const std::string inputs[] = {"", "Hello", std::string("a\0b\xFF",4), std::string(65537,'x')};
    for (const std::string &input : inputs)
    {
        for (int version=1; version<=2; version++)
        {
            std::string encoded = version == 1 ? Crypto::AES256EncryptB64(input,"12345678",&ok) : Crypto::AES256EncryptB64v2(input,"12345678",&ok);
            require(ok && !encoded.empty(),"encrypt complete input");
            std::string decoded = version == 1 ? Crypto::AES256DecryptB64(encoded,"12345678",&ok) : Crypto::AES256DecryptB64v2(encoded,"12345678",&ok);
            require(ok && decoded == input,"cipher round trip");
            decoded = version == 1 ? Crypto::AES256DecryptB64(encoded,"wrong",&ok) : Crypto::AES256DecryptB64v2(encoded,"wrong",&ok);
            require(!ok && decoded.empty(),"failed decryption produces no completed bytes");
            std::string modified = Encoders::fromBase64(encoded);
            modified[16] ^= 1;
            encoded = Encoders::toBase64(modified);
            decoded = version == 1 ? Crypto::AES256DecryptB64(encoded,"12345678",&ok) : Crypto::AES256DecryptB64v2(encoded,"12345678",&ok);
            require(!ok && decoded.empty(),"modified tag fails with empty output");
        }
    }
    require(Crypto::AES256DecryptB64("", "key", &ok).empty() && !ok,"empty cipher input fails");
    require(Crypto::AES256EncryptB64(nullptr,1,"key",3,&ok).empty() && !ok,"invalid input fails");
    require(Crypto::AES256EncryptB64(reinterpret_cast<const unsigned char *>("x"),std::numeric_limits<uint32_t>::max(),"key",3,&ok).empty() && !ok,"reject lengths outside OpenSSL range");
    require(Crypto::calcSHA256("hello") == "2CF24DBA5FB0A30E26E83B2AC5B9E29E1B161E5C1FA7425E73043362938B9824","known SHA256");
    require(Crypto::calcSHA512("hello") == "9B71D224BD62F3785D96D46AD3EA3D73319BFBC2890CAADAE2DFF72519673CA72323C3D99BA5C11D7C7ACC6E14B8C5DA0C4663475C2E5C3ADEF46F73BCDEC043","known SHA512");
}

/** @brief Compare architecture discovery with the operating system query. */
void os()
{
    const sLocalSysInfo info = OS::getLocalSysInfo();
    require(!info.osName.empty(),"OS name");
#ifndef _WIN32
    struct utsname expected;
    require(uname(&expected) == 0,"query system architecture");
    std::string architecture(expected.machine);
    std::transform(architecture.begin(),architecture.end(),architecture.begin(),[](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    require(info.architectureName == architecture,"native architecture");
    require(info.architectureBits == 32 || info.architectureBits == 64,"architecture bits initialized");
#endif
}

#ifndef _WIN32
/** @brief Collect every pipe until both have reached EOF. */
std::string drain(AppSpawn &process)
{
    std::string output;
    for (;;)
    {
        const std::set<int> ready = process.pollResponse();
        if (ready.empty())
        {
            break;
        }
        for (int descriptor : ready)
        {
            char buffer[512];
            ssize_t count = process.read(descriptor,buffer,sizeof(buffer));
            require(count >= 0,"read process output");
            output.append(buffer,static_cast<size_t>(count));
        }
    }
    process.waitUntilProcessEnds();
    return output;
}

/** @brief Count descriptors so repeated process launches cannot leak pipe ends. */
size_t descriptorCount()
{
    DIR *directory = opendir("/proc/self/fd");
    require(directory != nullptr,"open descriptor directory");
    size_t count = 0;
    while (readdir(directory))
    {
        count++;
    }
    closedir(directory);
    return count;
}
#endif

/** @brief Exercise spawn errors, empty polls and channels that close independently. */
void process()
{
#ifndef _WIN32
    AppSpawn idle;
    require(idle.pollResponse().empty(),"poll before spawn");
    idle.waitUntilProcessEnds();
    require(idle.read(STDOUT_FILENO,nullptr,0) == -1,"read without pipe");
    AppSpawn failed;
    require(failed.setExec("/bin/true"),"find executable");
    require(failed.addOpenFDToFile("/no/such/helpers-review-directory/out"),"configure failed child action");
    require(!failed.spawnProcess(true,true),"retain spawn error");
    require(failed.pollResponse().empty(),"failed spawn has no pipe");
    failed.waitUntilProcessEnds();

    const size_t initialDescriptors = descriptorCount();
    const std::string commands[] = {"printf out; printf err >&2", "exec 1>&-; sleep 0.05; printf late >&2", "exec 2>&-; sleep 0.05; printf late", "true"};
    const std::string expected[] = {"outerr", "late", "late", ""};
    for (size_t index=0; index<4; index++)
    {
        AppSpawn child;
        require(child.setExec("/bin/sh"),"find shell");
        child.addArgument("-c");
        child.addArgument(commands[index]);
        require(child.spawnProcess(true,true),"spawn output fixture");
        // Make the ordering of simultaneous small writes deterministic.
        if (index == 0)
        {
            child.waitUntilProcessEnds();
        }
        require(drain(child) == expected[index],"retain output across independent pipe closure");
        require(child.pollResponse().empty(),"poll after EOF");
        require(!child.spawnProcess(),"reject reuse of consumed file actions");
    }
    require(descriptorCount() == initialDescriptors,"release drained pipe descriptors");
    {
        AppSpawn child;
        require(child.setExec("/bin/true") && child.spawnProcess(true,true),"spawn unread child");
        child.waitUntilProcessEnds();
    }
    require(descriptorCount() == initialDescriptors,"release unread pipe descriptors");

    // Test descriptor relocation in a child so the test runner keeps its output.
    pid_t fixture = fork();
    require(fixture >= 0,"fork closed-descriptor fixture");
    if (fixture == 0)
    {
        close(STDOUT_FILENO);
        close(STDERR_FILENO);
        AppSpawn child;
        require(child.setExec("/bin/sh"),"find shell with standard descriptors closed");
        child.addArgument("-c");
        child.addArgument("printf out; printf err >&2");
        require(child.spawnProcess(true,true),"spawn with standard descriptors closed");
        child.waitUntilProcessEnds();
        require(drain(child) == "outerr","pipe setup preserves relocated descriptors");
        return;
    }
    int status = 0;
    require(waitpid(fixture,&status,0) == fixture && WIFEXITED(status) && WEXITSTATUS(status) == 0,"closed standard descriptor fixture");

    AppExec::sAppExecCmd command;
    command.arg0 = "/bin/true";
    const AppExec::sAppExecResult result = AppExec::blexec(command);
    require(result.result == -1 && result.error == APPEXEC_UNKNOWN,"initialize unsupported blocking execution result");
#endif
}

}

/** @brief Run one isolated Helpers regression group selected by CTest. */
int main(int argc, char **argv)
{
    try
    {
        HelpersRegressions::require(argc == 2,"provide a regression group");
        const std::string group = argv[1];
        if (group == "containers")
        {
            HelpersRegressions::containers();
        }
        else if (group == "encoders")
        {
            HelpersRegressions::encoders();
        }
        else if (group == "files")
        {
            HelpersRegressions::files();
        }
        else if (group == "random")
        {
            HelpersRegressions::random();
        }
        else if (group == "memory")
        {
            HelpersRegressions::memory();
        }
        else if (group == "crypto")
        {
            HelpersRegressions::crypto();
        }
        else if (group == "json")
        {
            HelpersRegressions::json();
        }
        else if (group == "os")
        {
            HelpersRegressions::os();
        }
        else if (group == "process")
        {
            HelpersRegressions::process();
        }
        else
        {
            HelpersRegressions::require(false,"unknown regression group");
        }
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << std::endl;
        return 1;
    }
    return 0;
}
