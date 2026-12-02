#ifndef OS_H
#define OS_H

#include <string>
#include <stdint.h>

namespace Mantids { namespace Helpers {

struct sLocalSysInfo
{
    std::string osName,osVersion;
    std::string architectureName;
    uint16_t architectureBits;
    uint16_t threadCount;
    uint64_t memSize;
    std::string hostname;
};

class OS
{
public:
    OS();

    /** @brief Query local OS details, leaving unavailable numeric values at zero. */
    static sLocalSysInfo getLocalSysInfo();

};
}}
#endif // OS_H
