#include "a_ptr.h"
#include <inttypes.h>
#include <mdz_thr_mutex/lock_shared.h>

#include <cerrno>
#include <cstdlib>
#include <limits>
#include <locale>
#include <utility>
using namespace Mantids::Memory::Abstract;

PTR::PTR()
{
    value = nullptr;
    setVarType(TYPE_PTR);
}

PTR::PTR(void *_value)
{
    setVarType(TYPE_PTR);
    this->value = _value;
}

void * PTR::getValue()
{
    Threads::Sync::Lock_RD lock(mutex);
    return value;
}

bool PTR::setValue(void * _value)
{
    Threads::Sync::Lock_RW lock(mutex);

    // Reassigning the current pointer must not destroy the storage it references.
    if (_value != value)
    {
        ownedValue.reset();
    }
    this->value = _value;
    return true;
}

bool PTR::setOwnedValue(const std::string &_value)
{
    Threads::Sync::Lock_RW lock(mutex);
    // Copy before replacing storage: the input may alias the current owned string.
    auto replacement = std::make_shared<std::string>(_value);
    ownedValue = std::move(replacement);
    value = &(*ownedValue)[0];
    return true;
}

std::string PTR::toString()
{
    Threads::Sync::Lock_RD lock(mutex);

    char ovalue[256];
    void * ptr = value;
    snprintf(ovalue,sizeof(ovalue),"%08" PRIXPTR, (uintptr_t)ptr);
    return ovalue;
}

bool PTR::fromString(const std::string &_value)
{
    Threads::Sync::Lock_RW lock(mutex);

    if (_value.empty())
    {
        value = nullptr;
        ownedValue.reset();
        return true;
    }

    // Parse before releasing owned storage because _value may alias it.
    char *end = nullptr;
    errno = 0;
    const uintmax_t parsed = strtoumax(_value.c_str(), &end, 16);
    const bool valid = errno != ERANGE && end == _value.c_str() + _value.size() &&
            _value.front() != '-' && _value.front() != '+' &&
            !std::isspace(_value.front(), std::locale::classic()) &&
            parsed <= std::numeric_limits<uintptr_t>::max();
    value = valid ? reinterpret_cast<void *>(static_cast<uintptr_t>(parsed)) : nullptr;
    ownedValue.reset();
    return valid;
}

Var *PTR::protectedCopy()
{
    Threads::Sync::Lock_RD lock(mutex);

    PTR * var = new PTR;
    if (var)
    {
        var->ownedValue = ownedValue;
        var->value = value;
    }
    return var;
}
