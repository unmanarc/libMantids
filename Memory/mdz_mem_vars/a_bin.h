#ifndef A_BIN_H
#define A_BIN_H

#include "a_var.h"
#include <mdz_thr_mutex/mutex_shared.h>
#include <string.h>
#include <limits>
#include <new>

namespace Mantids { namespace Memory { namespace Abstract {


class BINARY : public Var
{
public:
    struct sBinContainer {
        /** @brief Initialize an empty binary allocation. */
        sBinContainer()
        {
            ptr = nullptr;
            dataSize = 0;
        }
        /** @brief Release the owned binary allocation. */
        ~sBinContainer()
        {
            if (ptr) delete [] ptr;
        }
        /** @brief Allocate a zero-filled binary value of the requested length. */
        sBinContainer(const size_t & len)
        {
            ptr = nullptr;
            dataSize = 0;
            if (len==0)
            {
                return;
            }
            if (len==std::numeric_limits<size_t>::max())
            {
                throw std::bad_alloc();
            }
            ptr = new char[len+1];
            if (!ptr) return;
            memset(ptr,0,len+1);
            dataSize = len;
        }
        /** @brief Copy a binary value without interpreting embedded null bytes. */
        sBinContainer(char * value, const size_t & len)
        {
            ptr = nullptr;
            dataSize = 0;
            if (len==0)
            {
                return;
            }
            if (len==std::numeric_limits<size_t>::max())
            {
                throw std::bad_alloc();
            }
            ptr = new char[len+1];
            if (!ptr) return;
            ptr[len] = 0;
            dataSize = len;
            memcpy(ptr,value,len);
        }
        char * ptr;
        size_t dataSize;
        Threads::Sync::Mutex_Shared mutex;
    };

    BINARY();
    virtual ~BINARY() override;

    /**
     * @brief getValue Get container memory position
     * @return container memory position and mutex locked (you have to unlock it).
     */
    sBinContainer *getValue();
    /** @brief Replace the owned bytes with a copy of the supplied container. */
    bool setValue(sBinContainer *value);

    std::string toString() override;
    /** @brief Replace the binary value and its size, preserving embedded null bytes. */
    bool fromString(const std::string & value) override;

    void * getDirectMemory() override { return &value; }

protected:
    Var * protectedCopy() override;

private:
    sBinContainer value;

};
}}}

#endif // A_BIN_H
