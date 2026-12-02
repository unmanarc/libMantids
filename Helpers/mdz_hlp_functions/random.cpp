#include "random.h"

#include <random>
#include <cstring>
#include <stdexcept>

using namespace std;
using namespace Mantids::Helpers;

Random::Random()
{
}

string Random::createRandomString(string::basic_string::size_type length)
{
    // TODO: check randomness for crypto!
    char baseChars[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    std::string randomStr;
    std::mt19937 rg{std::random_device{}()};
    std::uniform_int_distribution<std::string::size_type> pick(0, sizeof(baseChars)-2);
    randomStr.reserve(length);
    while(length--)
    {
        randomStr += baseChars[pick(rg)];
    }
    return randomStr;
}

string Random::createRandomHexString(string::basic_string::size_type bytes)
{
    if (bytes > std::string().max_size()/2)
    {
        throw std::length_error("Random hexadecimal string is too large.");
    }
    bytes = bytes*2;

    char baseChars[] = "ABCDEF0123456789";
    std::string randomStr;
    std::mt19937 rg{std::random_device{}()};
    std::uniform_int_distribution<std::string::size_type> pick(0, sizeof(baseChars)-2);
    randomStr.reserve(bytes);
    while(bytes--)
    {
        randomStr += baseChars[pick(rg)];
    }
    return randomStr;
}

void Random::createRandomSalt32(unsigned char *salt)
{
    std::mt19937 rg{std::random_device{}()};
    std::uniform_int_distribution<uint32_t> pick;
    // Callers may supply a byte buffer with no integer alignment.
    uint32_t value = pick(rg);
    memcpy(salt, &value, sizeof(value));
}

void Random::createRandomSalt128(unsigned char *salt)
{
    std::mt19937 rg{std::random_device{}()};
    std::uniform_int_distribution<uint64_t> pick;
    uint64_t value = pick(rg);
    memcpy(salt, &value, sizeof(value));
    value = pick(rg);
    memcpy(salt+8, &value, sizeof(value));
}
