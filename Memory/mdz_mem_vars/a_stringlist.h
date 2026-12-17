#ifndef A_STRINGLIST_H
#define A_STRINGLIST_H

#include "a_var.h"
#include <list>
#include <mdz_thr_mutex/mutex_shared.h>

namespace Mantids { namespace Memory { namespace Abstract {

class STRINGLIST: public Var
{
public:
    STRINGLIST();
    STRINGLIST(const std::list<std::string> & value);
    STRINGLIST& operator=(const std::list<std::string> & _value)
    {
        setValue(_value);
        return *this;
    }
    std::list<std::string> getValue();
    bool setValue(const std::list<std::string> &value);

    void * getDirectMemory() override { return &value; }

    /** @brief Serialize CSV, quoting empty fields, commas and doubled quotes. */
    std::string toString() override;
    /** @brief Parse CSV atomically; malformed quoted fields leave the list unchanged. */
    bool fromString(const std::string & value) override;
protected:
    Var * protectedCopy() override;

private:
    std::list<std::string> value;
    Threads::Sync::Mutex_Shared mutex;
};

}}}

#endif // A_STRINGLIST_H
