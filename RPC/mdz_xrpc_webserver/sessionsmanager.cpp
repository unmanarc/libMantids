#include "sessionsmanager.h"
#include <thread>
#include <mdz_hlp_functions/random.h>

#include <stdexcept>

using namespace Mantids::RPC::Web;
using namespace Mantids;

SessionsManager::SessionsManager()
{
    setGcWaitTime(1); // 1 sec.
    setSessionExpirationTime(900); // 15 min
    setMaxSessionsPerUser(100); // 100 sessions
}

SessionsManager::~SessionsManager()
{
    stopGC();
    // The map owns sessions but does not remove its elements automatically.
    for (const auto &key : sessions.getKeys())
    {
        destroySession(key);
    }
}

void SessionsManager::gc()
{
    auto i = sessions.getKeys();
    for (const auto & key : i)
    {
        WebSession * s = (WebSession *)sessions.openElement(key);
        if (s && s->authSession->isLastActivityExpired(sessionExpirationTime))
        {
            sessions.releaseElement( key );
            destroySession(key);
        }
        else if (s)
        {
            sessions.releaseElement( key );
        }

    }
}

void SessionsManager::threadGC(void *sessManager)
{
    SessionsManager * _sessManager = (SessionsManager *)sessManager;
    _sessManager->gc();
}

uint32_t SessionsManager::getSessionExpirationTime() const
{
    return sessionExpirationTime;
}

void SessionsManager::setSessionExpirationTime(const uint32_t &value)
{
    sessionExpirationTime = value;
}

std::string SessionsManager::createWebSession(Mantids::Authentication::Session *session)
{
    auto userDomain = session->getUserDomainPair();
    {
        std::unique_lock<std::mutex> lock(mutex);

        auto it = sessionPerUser.find(userDomain);
        uint32_t count = it == sessionPerUser.end() ? 0 : it->second;
        if (count >= maxSessionsPerUser)
        {
            return "";
        }
        sessionPerUser[userDomain] = count+1;
    }

    std::string sessionId = Mantids::Helpers::Random::createRandomString(12) + ":" + Mantids::Helpers::Random::createRandomString(12);
    WebSession * webSession = new WebSession;
    session->setSessionId(sessionId);
    webSession->authSession = session;
    if (!sessions.addElement(sessionId,webSession))
    {
        // Failed insertion leaves ownership of the authentication with the caller.
        webSession->authSession = nullptr;
        delete webSession;
        std::unique_lock<std::mutex> lock(mutex);
        if (--sessionPerUser[userDomain] == 0)
        {
            sessionPerUser.erase(userDomain);
        }
        return "";
    }
    return sessionId;
}

bool SessionsManager::destroySession(const std::string &sessionID)
{
    std::pair<std::string,std::string> userDomain;
    WebSession * sess;
    if ((sess=(WebSession *)sessions.openElement(sessionID))!=nullptr)
    {
        userDomain = sess->authSession->getUserDomainPair();
        sessions.releaseElement(sessionID);
    }
    else return false;

    if (sessions.destroyElement(sessionID))
    {
        std::unique_lock<std::mutex> lock(mutex);
        if (sessionPerUser.find(userDomain) == sessionPerUser.end())
        {
            throw std::runtime_error("Unregistered Session??");
        }
        else
        {
            sessionPerUser[userDomain]--;
            if (sessionPerUser[userDomain] == 0) sessionPerUser.erase(userDomain);
        }
        return true;
    }
    return false;
}

WebSession *SessionsManager::openSession(const std::string &sessionID, uint64_t *maxAge)
{
    WebSession *xs;
    if ((xs=(WebSession *)sessions.openElement(sessionID))!=nullptr)
    {
        uint64_t lastActivity = xs->authSession->getLastActivity();

        if (xs->authSession->isLastActivityExpired(sessionExpirationTime))
        {
            *maxAge = 0;
        }
        else
        {
            uint64_t expirationTime = lastActivity + sessionExpirationTime;
            uint64_t currentTime = static_cast<uint64_t>(time(nullptr));

            // Ensure no underflow
            *maxAge = (expirationTime > currentTime) ? (expirationTime - currentTime) : 0;
        }
        return xs;
    }
    return nullptr;
}

bool SessionsManager::releaseSession(const std::string &sessionID)
{
    return sessions.releaseElement(sessionID);
}

uint32_t SessionsManager::getMaxSessionsPerUser() const
{
    return maxSessionsPerUser;
}

void SessionsManager::setMaxSessionsPerUser(const uint32_t &value)
{
    std::unique_lock<std::mutex> lock(mutex);
    maxSessionsPerUser = value;
}

uint32_t SessionsManager::getGcWaitTime() const
{
    return gcWaitTime;
}

void SessionsManager::setGcWaitTime(const uint32_t &value)
{
    gcWaitTime = value;
}
