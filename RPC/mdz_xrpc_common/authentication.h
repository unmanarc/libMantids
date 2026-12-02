#ifndef AUTHENTICATION_H
#define AUTHENTICATION_H

#include <string>
#include <mdz_hlp_functions/json.h>
namespace Mantids { namespace RPC {

/**
 * @brief The Authentication class
 */
class Authentication
{
public:
    Authentication();
    Authentication(const std::string & pass, const uint32_t & idx);

    /** @brief Parse credentials; an empty input leaves the current value unchanged. */
    bool fromString(const std::string & sAuth);
    /** @brief Read a string password and a uint32 index without partial updates. */
    bool fromJSON( const json & x );
    json toJSON() const;

    std::string getPassword() const;
    void setPassword(const std::string &value);

    uint32_t getPassIndex() const;
    void setPassIndex(const uint32_t &value);

    /*
    std::string getUserName() const;
    void setUserName(const std::string &value);
*/
private:
    std::string /*userName,*/sPassword, domainName;
    uint32_t iPassIDX;
};
}}

#endif // AUTHENTICATION_H
