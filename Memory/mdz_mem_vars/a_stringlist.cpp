#include "a_stringlist.h"
#include <utility>
#include <mdz_thr_mutex/lock_shared.h>

using namespace Mantids::Memory::Abstract;

STRINGLIST::STRINGLIST()
{
    setVarType(TYPE_STRINGLIST);
}

STRINGLIST::STRINGLIST(const std::list<std::string> &value)
{
    setVarType(TYPE_STRINGLIST);
    this->value = value;
}


std::list<std::string> STRINGLIST::getValue()
{
    Threads::Sync::Lock_RD lock(mutex);
    return value;
}

bool STRINGLIST::setValue(const std::list<std::string> &value)
{
    Threads::Sync::Lock_RW lock(mutex);
    this->value = value;
    return true;
}

std::string STRINGLIST::toString()
{
    std::list<std::string> values = getValue();
    std::string result;
    bool isFirst = true;

    for (const std::string &element : values)
    {
        // Quote empty fields so a single empty element remains distinct from an empty list.
        bool needsQuotes = (element.empty() || element.find(',') != std::string::npos || element.find('"') != std::string::npos);

        // If it's not the first element, add comma
        if (!isFirst)
        {
            result += ",";
        }
        else
        {
            isFirst = false;
        }

        // If quotes are needed...
        if (needsQuotes)
        {
            // Encapsulate the field
            result += '"';
            // Escape double quotes if needed
            for (char c : element)
            {
                if (c == '"')
                {
                    result += "\"\"";
                }
                else
                {
                    result += c;
                }
            }
            // Close the encapsulation
            result += '"';
        }
        else
        { // If not, introduce the element.
            result += element;
        }
    }

    return result;
}

bool STRINGLIST::fromString(const std::string &inputStringList)
{
    // Parse into temporary storage so malformed input leaves the current list unchanged.
    std::list<std::string> fields;
    if (inputStringList.empty())
    {
        return setValue(fields);
    }
    size_t position = 0;
    for (;;)
    {
        std::string field;
        if (position < inputStringList.size() && inputStringList[position] == '"')
        {
            ++position;
            bool closed = false;
            while (position < inputStringList.size())
            {
                const char c = inputStringList[position++];
                if (c != '"')
                {
                    field += c;
                }
                else if (position < inputStringList.size() && inputStringList[position] == '"')
                {
                    // A doubled quote represents a literal quote inside a quoted field.
                    field += '"';
                    ++position;
                }
                else
                {
                    closed = true;
                    break;
                }
            }
            if (!closed)
            {
                return false;
            }
        }
        else
        {
            while (position < inputStringList.size() && inputStringList[position] != ',')
            {
                field += inputStringList[position++];
            }
        }
        fields.push_back(std::move(field));
        if (position == inputStringList.size())
        {
            break;
        }
        // A closed quoted field must be followed by a comma or the end of input.
        // Continue after a trailing comma to preserve its final empty field.
        if (inputStringList[position++] != ',')
        {
            return false;
        }
    }
    return setValue(fields);
}

Var *STRINGLIST::protectedCopy()
{
    STRINGLIST * var = new STRINGLIST;
    if (var) *var = getValue();
    return var;
}
