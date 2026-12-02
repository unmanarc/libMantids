#include "file.h"

#include <fstream>

std::string Mantids::Helpers::File::loadFileIntoString(const std::string &file, bool *ok)
{
    if (ok)
    {
        *ok = false;
    }

    std::ifstream infile(file);
    if (!infile.is_open())
    {
        return "";
    }

    std::string fileContent;
    try
    {
        fileContent.assign(std::istreambuf_iterator<char>(infile),std::istreambuf_iterator<char>());
    }
    catch (const std::ios_base::failure &)
    {
        // Keep the documented status-based result when reading an open file fails.
        return "";
    }

    // Iterator-based reads may throw on I/O errors; never report an incomplete read.
    if (ok)
    {
        *ok = !infile.bad();
    }

    infile.close();
    return fileContent;
}

bool Mantids::Helpers::File::loadStringIntoFile(const std::string &file, const std::string &content)
{
    std::ofstream outfile;
    outfile.open(file, std::ios_base::out);
    if (outfile.is_open())
    {
        outfile  << content;
        outfile.close();
        // Closing flushes buffered data and can reveal a delayed write failure.
        return !outfile.fail();
    }
    return false;
}
