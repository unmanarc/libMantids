#include "a_varchar.h"
#include <string.h>
#include <limits>
#include <new>
#include <mdz_thr_mutex/lock_shared.h>

using namespace Mantids::Memory::Abstract;

VARCHAR::VARCHAR(const size_t &varSize)
{
    setVarType(TYPE_VARCHAR);
    wasTruncated = false;
    fillSize = 0;
    this->varSize = varSize;
    if (varSize==std::numeric_limits<size_t>::max())
    {
        throw std::bad_alloc();
    }
    this->value = (char *)malloc(varSize+1);
    if (!this->value)
    {
        throw std::bad_alloc();
    }
    this->value[0] = 0;
    this->value[varSize] = 0;
}

VARCHAR::VARCHAR(const size_t &varSize, char *value) : VARCHAR(varSize)
{
    setValue(value);
}

VARCHAR::VARCHAR( VARCHAR &var ) : VARCHAR(var.getVarSize())
{
    setValue(var.getValue());
}

VARCHAR::~VARCHAR()
{
    free(this->value);
}

std::string VARCHAR::toString()
{
    Threads::Sync::Lock_RD lock(mutex);

    return value;
}

bool VARCHAR::fromString(const std::string &value)
{
    Threads::Sync::Lock_RW lock(mutex);

    bool r = true;
    size_t szVar = value.size();

    wasTruncated = false;

    if (szVar>varSize)
    {
        szVar = varSize;
        r = false;
        wasTruncated = true;
    }

    if (szVar>0)
    {
        this->value[szVar]=0;
        memcpy( this->value, value.c_str(), szVar );
    }
    else
    {
        this->value[0]=0;
    }

    fillSize = szVar;

    return r;
}

char *VARCHAR::getValue()
{
    Threads::Sync::Lock_RD lock(mutex);

    return value;
}

bool VARCHAR::setValue(char *value)
{
    Threads::Sync::Lock_RW lock(mutex);

    bool r = true;

    size_t szVar = strnlen(value,varSize+1);
    wasTruncated = false;

    if (szVar>varSize)
    {
        szVar = varSize;
        r = false;
        wasTruncated = true;
    }

    if (szVar>0)
    {
        // The source may point inside the current string returned by getValue().
        memmove(this->value,value,szVar);
        this->value[szVar]=0;
    }
    else
    {
        this->value[0]=0;
    }
    fillSize = szVar;
    return r;
}

size_t VARCHAR::getVarSize()
{
    Threads::Sync::Lock_RD lock(mutex);

    return varSize;
}

bool VARCHAR::getWasTruncated()
{
    Threads::Sync::Lock_RD lock(mutex);

    return wasTruncated;
}

unsigned long VARCHAR::getFillSize() const
{
    return fillSize;
}

Var *VARCHAR::protectedCopy()
{
    Threads::Sync::Lock_RD lock(this->mutex);
    VARCHAR * var = new VARCHAR(this->varSize,this->value);
    return var;
}
