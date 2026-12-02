#include "a_bin.h"
#include <string.h>
#include <mdz_thr_mutex/lock_shared.h>

using namespace Mantids::Memory::Abstract;

BINARY::BINARY()
{
    setVarType(TYPE_BIN);
}

BINARY::~BINARY()
{

}

BINARY::sBinContainer *BINARY::getValue()
{
    value.mutex.lock();
    return &value;
}

bool BINARY::setValue(sBinContainer *value)
{
    if (!value || (!value->ptr && value->dataSize))
    {
        return false;
    }
    Threads::Sync::Lock_RW lock(this->value.mutex);
    // Copy before replacing the allocation, including when the source is this container.
    char *data = new char[value->dataSize];
    if (value->dataSize)
    {
        memcpy(data,value->ptr,value->dataSize);
    }
    delete [] this->value.ptr;
    this->value.ptr = data;
    this->value.dataSize = value->dataSize;
    return true;
}

std::string BINARY::toString()
{
    Threads::Sync::Lock_RD lock(this->value.mutex);
    if (!value.dataSize)
    {
        return "";
    }
    std::string x( ((char *)value.ptr), value.dataSize);
    return x;
}

bool BINARY::fromString(const std::string &value)
{
    Threads::Sync::Lock_RW lock(this->value.mutex);
    char *data = new char[value.size()+1];
    memcpy(data,value.c_str(),value.size());
    data[value.size()] = 0;
    delete [] this->value.ptr;
    this->value.ptr = data;
    this->value.dataSize = value.size();
    return true;
}

Var *BINARY::protectedCopy()
{
    Threads::Sync::Lock_RD lock(this->value.mutex);
    BINARY * var = new BINARY;
    if (!var->setValue(&(this->value)))
    {
        delete var;
        return nullptr;
    }
    return var;
}
