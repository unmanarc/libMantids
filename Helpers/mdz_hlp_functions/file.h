#ifndef FILE_H
#define FILE_H

#include <string>

namespace Mantids { namespace Helpers {


class File
{
public:
    /** @brief Read a file and report whether the entire read succeeded through ok. */
    static std::string loadFileIntoString(const std::string &file, bool * ok = nullptr);
    /** @brief Write a string and return false if opening, writing or closing fails. */
    static bool loadStringIntoFile(const std::string & file, const std::string &content);
};

}}

#endif // FILE_H
