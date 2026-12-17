#ifndef A_NULL_H
#define A_NULL_H

#include "a_var.h"
#include <memory>
#include <mdz_thr_mutex/mutex_shared.h>

namespace Mantids { namespace Memory { namespace Abstract {

class PTR: public Var
{
public:
    PTR();
    PTR(void *value);
    PTR& operator=(void *_value)
    {
        setValue(_value);
        return *this;
    }

    /** @brief Return the address, valid until its owner is modified or destroyed. */
    void * getValue();
    /** @brief Assign a borrowed address; assigning the current address retains ownership. */
    bool setValue(void * value);
    /**
     * @brief Copy text into owned, null-terminated storage independent of its source.
     * @param value Text bytes to retain, including any embedded null bytes.
     * @return True after storing the copy.
     * @note Polymorphic copies share ownership of the retained text.
     */
    bool setOwnedValue(const std::string &value);

    void * getDirectMemory() override { return value; }


    std::string toString() override;
    bool fromString(const std::string & value) override;
protected:
    Var * protectedCopy() override;

private:
    void * value;
    std::shared_ptr<std::string> ownedValue;
    Threads::Sync::Mutex_Shared mutex;

};
}}}
#endif // A_NULL_H
