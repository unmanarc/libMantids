#include "fastrpc.h"
#include <mdz_thr_mutex/lock_shared.h>

using namespace Mantids::RPC::Fast;
using namespace Mantids;
using Ms = std::chrono::milliseconds;
using S = std::chrono::seconds;



/** @brief Send periodic pings until the RPC manager stops. */
static void fastRPCPingerThread( FastRPC * obj )
{
#ifndef WIN32
    pthread_setname_np(pthread_self(), "fRPC:Pinger");
#endif

    while (obj->waitPingInterval())
    {
        obj->sendPings(); // send pings to every registered client...
    }
}

FastRPC::FastRPC(uint32_t threadsCount, uint32_t taskQueues)
{
    threadPool = new Mantids::Threads::Pool::ThreadPool(threadsCount, taskQueues);

    finished = false;
    overwriteObject = nullptr;

    setRWTimeout();
    setPingInterval();
    setRemoteExecutionTimeoutInMS();
    setMaxMessageSize();
    setQueuePushTimeoutInMS();
    setRemoteExecutionDisconnectedTries();

    threadPool->start();
    pinger = std::thread(fastRPCPingerThread,this);
}

FastRPC::~FastRPC()
{
    // Set pings to cease (the current one will continue)
    // Notify that pings should stop now... This can take a while (while pings are cycled)...
    {
        std::unique_lock<std::mutex> lk(mtPing);
        finished = true;
        cvPing.notify_all();
    }

    // Wait until the loop ends...
    pinger.join();

    delete threadPool;
}

void FastRPC::stop()
{
    threadPool->stop();
}

void FastRPC::setQueuePushTimeoutInMS(const uint32_t &value)
{
    this->queuePushTimeoutInMS = value;
}

bool FastRPC::addMethod(const std::string &methodName, const sFastRPCMethod &rpcMethod)
{
    Threads::Sync::Lock_RW lock(smutexMethods);
    if (methods.find(methodName) == methods.end() )
    {
        // Put the method.
        methods[methodName] = rpcMethod;
        return true;
    }
    return false;
}

void FastRPC::sendPings()
{
    // This will create some traffic:
    auto keys = connectionsByKeyId.getKeys();
    for (const auto & i : keys)
    {
        // Avoid to ping more hosts during program finalization...
        if (finished)
            return;
        // Run unexistant remote function
        runRemoteRPCMethod(i,"_pingNotFound_",{},nullptr,false);
    }
}

void FastRPC::setPingInterval(uint32_t _intvl)
{
    std::unique_lock<std::mutex> lk(mtPing);
    pingIntvl = _intvl;
}

uint32_t FastRPC::getPingInterval()
{
    std::unique_lock<std::mutex> lk(mtPing);
    return pingIntvl;
}

bool FastRPC::waitPingInterval()
{
    std::unique_lock<std::mutex> lk(mtPing);
    return !cvPing.wait_for(lk,S(pingIntvl), [this]{ return finished.load(); });
}

json FastRPC::runLocalRPCMethod(const std::string &methodName, const std::string &connectionKey, const std::string & data, void *obj, const json & payload, bool *found)
{
    sFastRPCMethod method;
    {
        Threads::Sync::Lock_RD lock(smutexMethods);
        auto it = methods.find(methodName);
        if (it == methods.end())
        {
            if (found)
            {
                *found = false;
            }
            return json();
        }
        method = it->second;
    }
    if (found)
    {
        *found = true;
    }
    // User callbacks can register methods without holding the registry lock.
    return method.rpcMethod(overwriteObject?overwriteObject:method.obj,connectionKey,payload,obj,data);
}

void FastRPC::eventUnexpectedAnswerReceived(FastRPC_Connection *, const std::string & )
{
}

int FastRPC::processAnswer(FastRPC_Connection * connection)
{
    uint32_t maxAlloc = maxMessageSize;
    uint64_t requestId;
    uint8_t executionStatus;
    char * payloadBytes;
    bool parsingSuccessful = true;

    ////////////////////////////////////////////////////////////
    // READ THE REQUEST ID.
    requestId=connection->stream->readU<uint64_t>();
    if (!requestId)
    {
        return -1;
    }
    ////////////////////////////////////////////////////////////
    // READ IF EXECUTED.
    executionStatus=connection->stream->readU<uint8_t>();

    // READ THE PAYLOAD...
    payloadBytes = connection->stream->readBlockWAllocEx<uint32_t>(&maxAlloc);
    if (payloadBytes == nullptr)
    {
        return -3;
    }

    ////////////////////////////////////////////////////////////
    if (true)
    {
        std::unique_lock<std::mutex> lk(connection->mtAnswers);
        if ( connection->pendingRequests.find(requestId) != connection->pendingRequests.end())
        {
            connection->executionStatus[requestId] = executionStatus;

            Mantids::Helpers::JSONReader2 reader;
            json &answer = connection->answers[requestId];
            // Queue rejection has historically used an empty payload on the wire.
            parsingSuccessful = (maxAlloc == 0 && executionStatus == 3) ||
                                reader.parse(std::string(payloadBytes,maxAlloc), answer);
            if (parsingSuccessful)
            {
                // Notify that there is a new answer... everyone have to check if it's for him.
                connection->cvAnswers.notify_all();
            }
            else
            {
                // if not able to answer, please remove from answers...
                // TODO: notify this malformed data...
                connection->answers.erase(requestId);
                connection->executionStatus.erase(requestId);
                connection->pendingRequests.erase(requestId);
            }
        }
        else
        {
            eventUnexpectedAnswerReceived(connection, payloadBytes );
        }
    }

    delete [] payloadBytes;
    return parsingSuccessful ? 1 : -3;
}

int FastRPC::processQuery(Network::Sockets::Socket_StreamBase *stream, const std::string &key, const float &priority, Threads::Sync::Mutex_Shared * mtDone, Threads::Sync::Mutex * mtSocket, void *obj, const std::string &data)
{
    uint32_t maxAlloc = maxMessageSize;
    uint64_t requestId;
    char * payloadBytes;
    bool ok;

    ////////////////////////////////////////////////////////////
    // READ THE REQUEST ID.
    requestId=stream->readU<uint64_t>();
    if (!requestId)
    {
        return -1;
    }
    // READ THE METHOD NAME.
    std::string methodName = stream->readStringEx<uint8_t>(&ok);
    if (!ok)
    {
        return -2;
    }
    // READ THE PAYLOAD...
    payloadBytes = stream->readBlockWAllocEx<uint32_t>(&maxAlloc);
    if (payloadBytes == nullptr)
    {
        return -3;
    }

    ////////////////////////////////////////////////////////////
    // Process / Inject task:
    Mantids::Helpers::JSONReader2 reader;
    sFastRPCParameters * params = new sFastRPCParameters;
    params->requestId = requestId;
    params->methodName = methodName;
    params->done = mtDone;
    params->mtSocket = mtSocket;
    params->streamBack = stream;
    params->caller = this;
    params->key = key;
    params->data = data;
    params->obj = obj;
    params->maxMessageSize = maxMessageSize;

    bool parsingSuccessful = reader.parse(std::string(payloadBytes,maxAlloc), params->payload);
    delete [] payloadBytes;

    if ( !parsingSuccessful )
    {
        // Bad Incoming JSON... Disconnect
        delete params;
        return -3;
    }
    else
    {
        params->done->lock_shared();
        if (!threadPool->pushTask(executeRPCTask,params,queuePushTimeoutInMS,priority,key))
        {
            // Can't push the task in the queue. Null answer.
            eventFullQueueDrop(params);
            sendRPCAnswer(params,"",3);
            params->done->unlock_shared();
            delete params;
        }
    }
    return 1;
}

void *FastRPC::getOverwriteObject() const
{
    return overwriteObject;
}

void FastRPC::setOverwriteObject(void *newOverwriteObject)
{
    overwriteObject = newOverwriteObject;
}

uint32_t FastRPC::getRWTimeout() const
{
    return rwTimeout;
}

void FastRPC::setRWTimeout(uint32_t _rwTimeout)
{
    rwTimeout = _rwTimeout;
}
/*

bool FastRPC::shutdownConnection(const std::string &connectionKey)
{
    FastRPC_Connection * connection =(FastRPC_Connection *)connectionsByKeyId.openElement(connectionKey);
    if (connection!=nullptr)
    {
        connection->stream->shutdownSocket();
        connectionsByKeyId.releaseElement(connectionKey);
        return true;
    }
    return false;
}

*/

void FastRPC::setRemoteExecutionDisconnectedTries(const uint32_t &value)
{
    remoteExecutionDisconnectedTries = value;
}

void FastRPC::setRemoteExecutionTimeoutInMS(const uint32_t &value)
{
    remoteExecutionTimeoutInMS = value;
}

int FastRPC::processConnection(Network::Sockets::Socket_StreamBase *stream, const std::string &key, const sFastRPCOnConnectedMethod &callbackOnConnectedMethod, const float &keyDistFactor, void *obj, const std::string &data)
{
#ifndef _WIN32
    pthread_setname_np(pthread_self(), "XRPC:ProcStream");
#endif

    int ret = 1;

    Threads::Sync::Mutex_Shared mtDone;
    Threads::Sync::Mutex mtSocket;

    FastRPC_Connection * connection = new FastRPC_Connection;
    connection->obj = obj;
    connection->data = data;
    connection->mtSocket = &mtSocket;
    connection->key = key;
    connection->stream = stream;

    if (!connectionsByKeyId.addElement(key,connection))
    {
        delete connection;
        return -2;
    }

    // Now here is connected....
    if (callbackOnConnectedMethod.fastRPCOnConnectedMethod != nullptr)
    {
        auto i = std::thread(callbackOnConnectedMethod.fastRPCOnConnectedMethod, key, callbackOnConnectedMethod.obj);
        i.detach();
    }

    stream->setReadTimeout(rwTimeout);
    stream->setWriteTimeout(rwTimeout);

    while (ret>0)
    {
        ////////////////////////////////////////////////////////////
        // READ THE REQUEST TYPE.
        bool readOK;
        switch (stream->readU<uint8_t>(&readOK))
        {
        case 'A':
            // Process Answer
            ret = processAnswer(connection);
            break;
        case 'Q':
            // Process Query
            ret = processQuery(stream,key,keyDistFactor,&mtDone,&mtSocket,obj,data);
            break;
        case 0:
            // Remote shutdown
            // TODO: clean up on exit and send the signal back?
            if (!readOK) // <- read timeout.
                ret = -101;
            else
                ret = 0;
            break;
        default:
            // Invalid protocol.
            ret = -100;
            break;
        }
//        connection->lastReceivedData = time(nullptr);
    }

    stream->shutdownSocket();
    {
        // Wake pending calls before waiting for callbacks that may depend on them.
        std::unique_lock<std::mutex> lk(connection->mtAnswers);
        connection->terminated = true;
        connection->cvAnswers.notify_all();
    }

    // Wait until all tasks are done before their socket and locks disappear.
    mtDone.lock();
    mtDone.unlock();

    connectionsByKeyId.destroyElement(key);

    return ret;
}

void FastRPC::executeRPCTask(void *taskData)
{
    sFastRPCParameters * params = (sFastRPCParameters *)(taskData);

    Json::StreamWriterBuilder builder;
    builder.settings_["indentation"] = "";

    try
    {
        bool found;
        json r = ((FastRPC *)params->caller)->runLocalRPCMethod(params->methodName,params->key,params->data,params->obj,params->payload,&found);
        std::string output = Json::writeString(builder, r);
        sendRPCAnswer(params,output,found?2:4);
    }
    catch (...)
    {
        // A failed callback cannot leave the connection waiting for this task.
        params->streamBack->shutdownSocket();
    }
    params->done->unlock_shared();
    delete params;
}

void FastRPC::sendRPCAnswer(sFastRPCParameters *params, const std::string &answer,uint8_t execution)
{
    if (answer.size() > params->maxMessageSize)
    {
        // An oversized answer cannot be represented as a successful empty reply.
        params->streamBack->shutdownSocket();
        return;
    }
    // Send a block.
    params->mtSocket->lock();
    if (    params->streamBack->writeU<uint8_t>('A') && // ANSWER
            params->streamBack->writeU<uint64_t>(params->requestId) &&
            params->streamBack->writeU<uint8_t>(execution) &&
            params->streamBack->writeStringEx<uint32_t>(answer,params->maxMessageSize ) )
    {
    }
    params->mtSocket->unlock();
}

void FastRPC::setMaxMessageSize(const uint32_t &value)
{
    maxMessageSize = value;
}

json FastRPC::runRemoteRPCMethod(const std::string &connectionKey, const std::string &methodName, const json &payload, json *error, bool retryIfDisconnected)
{
    json r;

    Json::StreamWriterBuilder builder;
    builder.settings_["indentation"] = "";
    std::string output = Json::writeString(builder, payload);

    // Validate the method length before writing any part of a request frame.
    if (methodName.size() > std::numeric_limits<uint8_t>::max()-1)
    {
        if (error)
        {
            (*error)["succeed"] = false;
            (*error)["errorId"] = 1;
            (*error)["errorMessage"] = "Method name exceeds the Maximum Message Size.";
        }
        return r;
    }

    if (output.size()>maxMessageSize)
    {
        if (error)
        {
            (*error)["succeed"] = false;
            (*error)["errorId"] = 1;
            (*error)["errorMessage"] = "Payload exceed the Maximum Message Size.";
        }
        return r;
    }

    FastRPC_Connection * connection;

    uint32_t _tries=0;
    while ( (connection=(FastRPC_Connection *)connectionsByKeyId.openElement(connectionKey))==nullptr )
    {
        _tries++;
        if (_tries >= remoteExecutionDisconnectedTries || !retryIfDisconnected)
        {
            eventRemotePeerDisconnected(connectionKey,methodName,payload);
            if (error)
            {
                (*error)["succeed"] = false;
                (*error)["errorId"] = 2;
                (*error)["errorMessage"] = "Abort after remote peer not found/connected.";
            }
            return r;
        }
        sleep(1);
    }

    uint64_t requestId;
    // Create a request ID.
    connection->mtReqIdCt.lock();
    requestId = connection->requestIdCounter++;
    connection->mtReqIdCt.unlock();

    if (1)
    {
        std::unique_lock<std::mutex> lk(connection->mtAnswers);
        // Create authorization to be inserted:
        connection->pendingRequests.insert(requestId);
    }

    connection->mtSocket->lock();
    bool sent = connection->stream->writeU<uint8_t>('Q') && // QUERY FOR ANSWER
                connection->stream->writeU<uint64_t>(requestId) &&
                connection->stream->writeStringEx<uint8_t>(methodName) &&
                connection->stream->writeStringEx<uint32_t>(output,maxMessageSize);
    connection->mtSocket->unlock();

    // One predicate wait preserves the deadline across unrelated answers.
    for (;;)
    {
        std::unique_lock<std::mutex> lk(connection->mtAnswers);

        // Process multiple signals until our answer comes...

        const auto ready = [connection, requestId]
        {
            return connection->terminated || connection->answers.find(requestId) != connection->answers.end();
        };
        if (sent && !connection->cvAnswers.wait_for(lk,Ms(remoteExecutionTimeoutInMS),ready))
        {
            // break by timeout. (no answer)
            lk.unlock();
            eventRemoteExecutionTimedOut(connectionKey,methodName,payload);
            if (error)
            {
                (*error)["succeed"] = false;
                (*error)["errorId"] = 3;
                (*error)["errorMessage"] = "Remote Execution Timed Out: No Answer Received.";
            }
            break;
        }

        if ( lk.owns_lock() && connection->answers.find(requestId) != connection->answers.end())
        {
            // break by element found. (answer)
            uint8_t executionStatus = connection->executionStatus[requestId];
            r = connection->answers[requestId];
            if (error)
            {
                switch (executionStatus)
                {
                case 2:
                    (*error)["succeed"] = true;
                    (*error)["errorId"] = 0;
                    (*error)["errorMessage"] = "Execution OK.";
                    break;
                case 3:
                    (*error)["succeed"] = false;
                    (*error)["errorId"] = 4;
                    (*error)["errorMessage"] = "Remote Execution Failed: Full Queue.";
                    break;
                case 4:
                    (*error)["succeed"] = false;
                    (*error)["errorId"] = 5;
                    (*error)["errorMessage"] = "Remote Execution Failed: Method Not Found.";
                    break;
                default:
                    (*error)["succeed"] = false;

                }
            }
            break;
        }

        if (!sent || connection->terminated)
        {
            if (error)
            {
                (*error)["succeed"] = false;
                (*error)["errorId"] = 6;
                (*error)["errorMessage"] = "Connection is terminated: No Answer Received.";
            }
            break;
        }
    }

    if (1)
    {
        std::unique_lock<std::mutex> lk(connection->mtAnswers);
        // Revoke authorization to be inserted, clean results...
        connection->answers.erase(requestId);
        connection->executionStatus.erase(requestId);
        connection->pendingRequests.erase(requestId);
    }

    connectionsByKeyId.releaseElement(connectionKey);

    if (error)
    {
        if (!error->isMember("succeed"))
        {
            (*error)["succeed"] = false;
            (*error)["errorId"] = 99;
            (*error)["errorMessage"] = "Unknown Error.";
        }
    }

    return r;
}

bool FastRPC::runRemoteClose(const std::string &connectionKey)
{
    bool r = false;

    FastRPC_Connection * connection;
    if ((connection=(FastRPC_Connection *)connectionsByKeyId.openElement(connectionKey))!=nullptr)
    {

        connection->mtSocket->lock();
        r = connection->stream->writeU<uint8_t>(0);
        connection->mtSocket->unlock();

        connectionsByKeyId.releaseElement(connectionKey);
    }
    else
    {
        eventRemotePeerDisconnected(connectionKey,"",{});
    }
    return r;
}

std::set<std::string> FastRPC::getConnectionKeys()
{
    return connectionsByKeyId.getKeys();
}

bool FastRPC::checkConnectionKey(const std::string &connectionKey)
{
    return connectionsByKeyId.checkElement(connectionKey);
}

void FastRPC::eventFullQueueDrop(sFastRPCParameters *)
{
}

void FastRPC::eventRemotePeerDisconnected(const std::string &, const std::string &, const json &)
{
}

void FastRPC::eventRemoteExecutionTimedOut(const std::string &, const std::string &, const json &)
{

}
