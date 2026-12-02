#include "crypto.h"
#include "encoders.h"
#include "random.h"

#include <cstring>
#include <limits>
#include <vector>
#include <openssl/evp.h>
#include <openssl/ossl_typ.h>
#include <openssl/sha.h>
#include <openssl/aes.h>
#include <sys/types.h>

using namespace Mantids::Helpers;
Crypto::Crypto()
{
}

std::string Crypto::AES256EncryptB64_v0(const unsigned char *input, uint32_t inputLen, const char *key, uint32_t keyLen, int ivLength, bool *ok)
{
    std::string out;
    if (ok)
    {
        *ok = false;
    }

    // OpenSSL takes signed int lengths for these operations.
    if (inputLen > static_cast<uint32_t>(std::numeric_limits<int>::max()) ||
        keyLen > static_cast<uint32_t>(std::numeric_limits<int>::max()) ||
        (!input && inputLen) || (!key && keyLen))
    {
        return out;
    }

    uint8_t salt[128/8],derivedKey[256/8];
    Helpers::Random::createRandomSalt128(salt);
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
    {
        return out;
    }

    // Set the IV length before supplying the IV; changing it afterwards resets it.
    if (PKCS5_PBKDF2_HMAC(key, keyLen, salt, sizeof(salt), 100000, EVP_sha256(), sizeof(derivedKey), derivedKey) == 1 &&
        EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, ivLength, nullptr) == 1 &&
        EVP_EncryptInit_ex(ctx, nullptr, nullptr, derivedKey, salt) == 1)
    {
        // Preserve the existing salt/tag/payload layout with room for final output.
        std::vector<uint8_t> cipherOutText(static_cast<size_t>(inputLen)+32+EVP_MAX_BLOCK_LENGTH);
        memcpy(cipherOutText.data(),salt,16);
        size_t cipherOutLength = 32;
        int len = 0;
        if (EVP_EncryptUpdate(ctx, cipherOutText.data()+cipherOutLength, &len, input, inputLen) == 1 && len>=0)
        {
            cipherOutLength += len;
            if (EVP_EncryptFinal_ex(ctx, cipherOutText.data()+cipherOutLength, &len) == 1 && len>=0)
            {
                cipherOutLength += len;
                if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, cipherOutText.data()+16) == 1)
                {
                    out = Helpers::Encoders::toBase64(cipherOutText.data(),cipherOutLength);
                    if (ok)
                    {
                        *ok = true;
                    }
                }
            }
        }
    }
    EVP_CIPHER_CTX_free(ctx);
    return out;
}

std::shared_ptr<Mem::xBinContainer> Crypto::AES256DecryptB64ToBin_v0(const std::string &input, const char *key, uint32_t keyLen, int ivLength, bool *ok)
{
    if (ok)
    {
        *ok = false;
    }
    auto r = std::make_shared<Mem::xBinContainer>(input.length());
    if (!r->data || keyLen > static_cast<uint32_t>(std::numeric_limits<int>::max()) || (!key && keyLen))
    {
        return r;
    }

    auto dec = Helpers::Encoders::fromBase64ToBin(input);
    if (!dec->data || dec->usedSize<32 || dec->usedSize-32 > static_cast<uint64_t>(std::numeric_limits<int>::max()))
    {
        return r;
    }

    uint8_t salt[128/8],derivedKey[256/8],gcmTag[16];
    memcpy(salt,dec->data,16);
    memcpy(gcmTag,static_cast<unsigned char *>(dec->data)+16,16);
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
    {
        return r;
    }

    if (PKCS5_PBKDF2_HMAC(key, keyLen, salt, sizeof(salt), 100000, EVP_sha256(), sizeof(derivedKey), derivedKey) == 1 &&
        EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, ivLength, nullptr) == 1 &&
        EVP_DecryptInit_ex(ctx, nullptr, nullptr, derivedKey, salt) == 1)
    {
        int len = 0;
        if (EVP_DecryptUpdate(ctx, static_cast<unsigned char *>(r->data), &len,
                              static_cast<unsigned char *>(dec->data)+32, dec->usedSize-32) == 1 && len>=0)
        {
            uint64_t outputLength = len;
            if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, gcmTag) == 1 &&
                EVP_DecryptFinal_ex(ctx, static_cast<unsigned char *>(r->data)+outputLength, &len) == 1 && len>=0)
            {
                // Publish only the completed result; failed decoding remains empty.
                r->usedSize = outputLength+len;
                if (ok)
                {
                    *ok = true;
                }
            }
        }
    }
    EVP_CIPHER_CTX_free(ctx);
    return r;
}

std::string Crypto::AES256EncryptB64(const unsigned char * input, uint32_t inputLen, const char * key, uint32_t keyLen, bool * ok)
{
    return Crypto::AES256EncryptB64_v0(input, inputLen,key, keyLen, 16, ok);
}

std::string Crypto::AES256EncryptB64(const std::string &input, const char *key, uint32_t keyLen, bool *ok)
{
    return AES256EncryptB64((unsigned char *)input.c_str(),input.length(),key,keyLen,ok);
}

std::string Crypto::AES256EncryptB64(const std::string &input,  const std::string &key, bool *ok)
{
    return AES256EncryptB64((unsigned char *)input.c_str(),input.length(),key.c_str(),key.length(),ok);
}

std::string Crypto::AES256EncryptB64v2(const unsigned char *input, uint32_t inputLen, const char *key, uint32_t keyLen, bool *ok)
{
    return Crypto::AES256EncryptB64_v0(input, inputLen,key, keyLen, 12, ok);
}

std::string Crypto::AES256EncryptB64v2(const std::string &input, const char *key, uint32_t keyLen, bool *ok)
{
    return AES256EncryptB64v2((unsigned char *)input.c_str(),input.length(),key,keyLen,ok);
}

std::string Crypto::AES256EncryptB64v2(const std::string &input, const std::string &key, bool *ok)
{
    return AES256EncryptB64v2((unsigned char *)input.c_str(),input.length(),key.c_str(),key.length(),ok);
}


std::shared_ptr<Mem::xBinContainer> Crypto::AES256DecryptB64ToBin(const std::string &input, const char *key, uint32_t keyLen, bool *ok)
{
    return AES256DecryptB64ToBin_v0(input,key,keyLen,16,ok);
}

std::string Crypto::AES256DecryptB64(const std::string &input,  const char * key, uint32_t keyLen, bool *ok)
{
    return AES256DecryptB64ToBin(input,key,keyLen,ok)->toString();
}
std::string Crypto::AES256DecryptB64(const std::string &input,  const std::string & key, bool *ok)
{
    return AES256DecryptB64ToBin(input,key.c_str(),key.length(),ok)->toString();
}

std::shared_ptr<Mem::xBinContainer> Crypto::AES256DecryptB64ToBinv2(const std::string &input, const char *key, uint32_t keyLen, bool *ok)
{
    return AES256DecryptB64ToBin_v0(input,key,keyLen,12,ok);
}

std::string Crypto::AES256DecryptB64v2(const std::string &input, const char *key, uint32_t keyLen, bool *ok)
{
    return AES256DecryptB64ToBinv2(input,key,keyLen,ok)->toString();
}

std::string Crypto::AES256DecryptB64v2(const std::string &input, const std::string &key, bool *ok)
{
    return AES256DecryptB64ToBinv2(input,key.c_str(),key.length(),ok)->toString();

}

std::string Crypto::calcSHA256(const std::string &password)
{
    std::string r;
    unsigned char buffer_sha2[SHA256_DIGEST_LENGTH+1];
    SHA256_CTX sha2;
    SHA256_Init (&sha2);
    SHA256_Update (&sha2, (const unsigned char *) password.c_str(), password.length());
    SHA256_Final ( buffer_sha2, &sha2);
    return Encoders::toHex(buffer_sha2,SHA256_DIGEST_LENGTH);
}

std::string Crypto::calcSHA512(const std::string &password)
{
    std::string r;
    unsigned char buffer_sha2[SHA512_DIGEST_LENGTH+1];
    SHA512_CTX sha2;
    SHA512_Init (&sha2);
    SHA512_Update (&sha2, (const unsigned char *) password.c_str(), password.length());
    SHA512_Final ( buffer_sha2, &sha2);
    return Encoders::toHex(buffer_sha2,SHA512_DIGEST_LENGTH);
}

std::string Crypto::calcSSHA256(const std::string &password, const unsigned char * ssalt)
{
    std::string r;
    unsigned char buffer_sha2[SHA256_DIGEST_LENGTH+1];
    SHA256_CTX sha2;
    SHA256_Init (&sha2);
    SHA256_Update (&sha2, (const unsigned char *) password.c_str(), password.length());
    SHA256_Update (&sha2, ssalt, 4);
    SHA256_Final ( buffer_sha2, &sha2);
    return Encoders::toHex(buffer_sha2,SHA256_DIGEST_LENGTH);
}

std::string Crypto::calcSSHA512(const std::string &password, const unsigned char * ssalt)
{
    std::string r;
    unsigned char buffer_sha2[SHA512_DIGEST_LENGTH+1];
    SHA512_CTX sha2;
    SHA512_Init (&sha2);
    SHA512_Update (&sha2, (const unsigned char *) password.c_str(), password.length());
    SHA512_Update (&sha2, ssalt, 4);
    SHA512_Final ( buffer_sha2, &sha2);
    return Encoders::toHex(buffer_sha2,SHA512_DIGEST_LENGTH);
}

