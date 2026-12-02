#include <mdz_xrpc_fast/fastrpc.h>
#include <mdz_xrpc_common/authentication.h>
#include <mdz_xrpc_common/multiauths.h>
#include <mdz_xrpc_common/streamablejson.h>
#include <mdz_xrpc_webserver/webclienthandler.h>
#include <mdz_xrpc_templates/fullauth.h>
#include <mdz_auth_db/manager_db.h>

#include <atomic>
#include <chrono>
#include <future>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <thread>
#include <fstream>
#include <cstdio>

namespace RPCRegression {

using namespace Mantids;
using namespace Mantids::RPC;
using namespace Mantids::RPC::Fast;
using namespace Mantids::RPC::Web;
using Mantids::Network::Sockets::Socket_StreamBase;
using Mantids::Memory::Streams::StreamableObject;
namespace Auth = Mantids::Authentication;
using Ms = std::chrono::milliseconds;

/** @brief Fail a regression independently of assertion build options. */
void require(bool value, const std::string &message)
{
    if (!value)
    {
        throw std::runtime_error(message);
    }
}

/** @brief Supply only the authentication operations exercised by RPC. */
class Authorizer : public Auth::Manager_DB
{
public:
    uint32_t lastIndex = 0;
    bool disabled = false;
    bool confirmed = false;
    std::string description;

    /** @brief Reuse the concrete interface without connecting a database. */
    Authorizer() : Manager_DB(nullptr) {}
    /** @brief Keep public-method validation independent of account storage. */
    bool isAccountSuperUser(const std::string &) override { return false; }
    /** @brief Give the fixture user its declared attributes. */
    bool accountValidateAttribute(const std::string &user, const Auth::sApplicationAttrib &) override { return user == "user"; }
    /** @brief Record credential indices and return a deterministic result. */
    Auth::Reason authenticate(const std::string &, const Auth::sClientDetails &, const std::string &, const std::string &password,
                                        uint32_t index, Auth::Mode, const std::string &,
                                        std::map<uint32_t,std::string> *required) override
    {
        lastIndex = index;
        if (required)
        {
            (*required)[0] = "main";
        }
        return password == "ok" ? Auth::REASON_AUTHENTICATED : Auth::REASON_BAD_PASSWORD;
    }
    /** @brief Detect accidental account-disable dispatch. */
    bool accountDisable(const std::string &, bool value) override { disabled = value; return true; }
    /** @brief Confirm accounts using the supplied token. */
    bool accountConfirm(const std::string &, const std::string &token) override { confirmed = token == "token"; return confirmed; }
    /** @brief Record attribute-description changes. */
    bool attribChangeDescription(const Auth::sApplicationAttrib &, const std::string &value) override { description = value; return true; }
    /** @brief Make accidental attribute removal observable. */
    bool attribAccountRemove(const Auth::sApplicationAttrib &, const std::string &, bool) override { return false; }
    /** @brief Return two distinct attributes belonging to one application. */
    std::set<Auth::sApplicationAttrib> groupAttribs(const std::string &, bool) override { return {{"app","first"},{"app","second"}}; }
    /** @brief Provide stable attribute descriptions. */
    std::string attribDescription(const Auth::sApplicationAttrib &attrib) override { return attrib.attribName + " description"; }
    /** @brief Provide the application attribute universe. */
    std::set<Auth::sApplicationAttrib> attribsList(const std::string &) override { return {{"app","first"},{"app","second"}}; }
    /** @brief Provide a single application. */
    std::set<std::string> applicationList() override { return {"app"}; }
    /** @brief Provide a stable application description. */
    std::string applicationDescription(const std::string &) override { return "application"; }
    /** @brief Provide a stable group description. */
    std::string groupDescription(const std::string &) override { return "group"; }
    /** @brief Keep group membership unrelated to the attribute fixture. */
    std::set<std::string> groupAccounts(const std::string &, bool) override { return {}; }
    /** @brief Keep direct user attributes distinct from inherited attributes. */
    std::set<Auth::sApplicationAttrib> accountDirectAttribs(const std::string &, bool) override { return {{"app","first"}}; }
    /** @brief Return the user's application membership. */
    std::set<std::string> accountApplications(const std::string &) override { return {"app"}; }
    /** @brief Return no explicit groups for the fixture user. */
    std::set<std::string> accountGroups(const std::string &, bool) override { return {"group"}; }
    /** @brief Return no additional groups to assign. */
    std::set<std::string> groupsList() override { return {}; }
    /** @brief Return empty optional account fields. */
    std::string accountGivenName(const std::string &) override { return ""; }
    /** @brief Return empty optional account fields. */
    std::string accountLastName(const std::string &) override { return ""; }
    /** @brief Return empty optional account fields. */
    std::string accountDescription(const std::string &) override { return ""; }
    /** @brief Return empty optional account fields. */
    std::string accountEmail(const std::string &) override { return ""; }
    /** @brief Return empty optional account fields. */
    std::string accountExtraData(const std::string &) override { return ""; }
    /** @brief Return normal enabled account state. */
    Auth::sAccountAttribs accountAttribs(const std::string &) override { return {true,true,false}; }
};

/** @brief Create a fully authenticated session owned by its caller. */
Auth::Session *newSession()
{
    Auth::Session *session = new Auth::Session("app");
    session->registerPersistentAuthentication("user","domain",0,Auth::REASON_AUTHENTICATED);
    session->setRequiredLoginIdx({{0,"main"}});
    session->setIsPersistentSession(true);
    return session;
}

/** @brief Exercise JSON shapes, numeric bounds and all-or-nothing factor parsing. */
void credentials()
{
    RPC::Authentication auth("saved",9);
    for (const std::string &input : {"[]", "7", "{\"pass\":7,\"idx\":0}", "{\"pass\":\"x\",\"idx\":-1}", "{\"pass\":\"x\",\"idx\":4294967296}"})
    {
        require(!auth.fromString(input),"invalid authentication accepted");
        require(auth.getPassword() == "saved" && auth.getPassIndex() == 9,"failed parse modified authentication");
    }
    require(!auth.fromJSON(json(7)),"non-object authentication accepted");
    require(auth.fromString("{\"pass\":\"ok\",\"idx\":7}"),"valid authentication rejected");
    MultiAuths factors;
    factors.addAuthentication(9,"saved");
    for (const std::string &key : {"bad", "-1", "+1", "4294967296", "1x", ""})
    {
        require(!factors.setAuthentications("{\"0\":{\"pass\":\"new\"},\"" + key + "\":{\"pass\":\"x\"}}"),"invalid factor key accepted");
        require(factors.getAuthenticationsIdxs() == std::set<uint32_t>{9},"failed factor parse was partially applied");
    }
    require(!factors.setAuthentications("{\"0\":7}"),"non-object factor accepted");
    require(factors.setAuthentications("{\"4294967295\":{\"pass\":\"max\"}}"),"largest index rejected");
}

/** @brief Check writes after shrinking a JSON stream's byte limit. */
void stream()
{
    Memory::Streams::StreamableJSON value;
    StreamableObject::Status status;
    require(value.write("null",4,status).bytesWritten == 4,"initial stream write failed");
    value.setMaxSize(1);
    StreamableObject::Status next = value.write("x",1,status);
    require(next.bytesWritten == 0 && next.finish,"reduced size limit wrapped");
    require(value.processValue() && value.getValue()->isNull(),"limit reduction changed existing data");
}

/** @brief Check session quotas after expiry and session-manager destruction. */
void sessions()
{
    SessionsManager manager;
    manager.setMaxSessionsPerUser(1);
    std::string first = manager.createWebSession(newSession());
    require(!first.empty(),"initial session rejected");
    std::unique_ptr<Auth::Session> rejected(newSession());
    require(manager.createWebSession(rejected.get()).empty(),"session quota ignored");
    uint64_t age;
    WebSession *opened = manager.openSession(first,&age);
    require(opened != nullptr,"session cannot be opened");
    opened->authSession->setLastActivity(1);
    manager.releaseSession(first);
    manager.gc();
    require(!manager.openSession(first,&age),"expired session remains present");
    std::string second = manager.createWebSession(newSession());
    require(!second.empty(),"expired session did not release quota");
    require(manager.destroySession(second),"session destruction failed");
    manager.setMaxSessionsPerUser(0);
    require(manager.createWebSession(rejected.get()).empty(),"zero quota accepted a first session");
    for (int i = 0; i < 20; i++)
    {
        SessionsManager active;
        active.setGCPeriodMS(1);
        active.createWebSession(newSession());
        active.startGC(SessionsManager::threadGC,&active);
    }
}

/** @brief Echo FastRPC arguments and optionally keep one method busy. */
json echo(void *, const std::string &, const json &payload, void *, const std::string &)
{
    if (JSON_ASBOOL(payload,"slow",false))
    {
        std::this_thread::sleep_for(Ms(500));
    }
    return payload;
}

/** @brief Return a response larger than a deliberately small message limit. */
json largeAnswer(void *, const std::string &, const json &, void *, const std::string &)
{
    return std::string(100,'x');
}

/** @brief Simulate an application callback that cannot produce a response. */
json throwFast(void *, const std::string &, const json &, void *, const std::string &)
{
    throw std::runtime_error("callback failure");
}

/** @brief Keep both RPC endpoints and their sockets alive through connection cleanup. */
class Link
{
public:
    FastRPC client, server;
    std::pair<Socket_StreamBase *,Socket_StreamBase *> sockets;
    std::thread readerClient, readerServer;

    /** @brief Start a bidirectional local connection and wait for registration. */
    Link() : client(4,2), server(4,2), sockets(Socket_StreamBase::GetSocketPair())
    {
        require(sockets.first && sockets.second,"socket pair failed");
        client.setRWTimeout(3);
        server.setRWTimeout(3);
        client.setRemoteExecutionTimeoutInMS(1500);
        server.setRemoteExecutionTimeoutInMS(1500);
        server.addMethod("echo",{echo,nullptr});
        client.addMethod("echo",{echo,nullptr});
        readerClient = std::thread([this]{ client.processConnection(sockets.first,"peer"); });
        readerServer = std::thread([this]{ server.processConnection(sockets.second,"peer"); });
        for (int i = 0; i < 1000 && (!client.checkConnectionKey("peer") || !server.checkConnectionKey("peer")); i++)
        {
            std::this_thread::sleep_for(Ms(1));
        }
        require(client.checkConnectionKey("peer") && server.checkConnectionKey("peer"),"RPC registration failed");
    }
    /** @brief Stop transport, join its readers and release the socket pair. */
    ~Link()
    {
        sockets.first->shutdownSocket();
        sockets.second->shutdownSocket();
        readerClient.join();
        readerServer.join();
        delete sockets.first;
        delete sockets.second;
    }
};

/** @brief Check concurrent calls, immediate replies, method errors and close results. */
void fast()
{
    Link link;
    std::vector<std::future<void> > calls;
    for (int caller = 0; caller < 8; caller++)
    {
        calls.push_back(std::async(std::launch::async,[&link,caller]
        {
            for (int i = 0; i < 30; i++)
            {
                json error, payload;
                payload["caller"] = caller;
                payload["iteration"] = i;
                require(link.client.runRemoteRPCMethod("peer","echo",payload,&error) == payload && error["succeed"].asBool(),"concurrent echo failed");
            }
        }));
    }
    for (auto &call : calls)
    {
        call.get();
    }
    json error;
    link.client.runRemoteRPCMethod("peer",std::string(255,'x'),{},&error);
    require(error["errorId"].asInt() == 1,"oversized method not rejected before transmission");
    link.client.runRemoteRPCMethod("peer","missing",{},&error);
    require(error["errorId"].asInt() == 5,"missing method result lost");
    require(link.client.runRemoteClose("peer"),"remote close reports failure after successful write");
    require(!link.client.runRemoteClose("absent"),"remote close of absent connection succeeded");
}

/** @brief Reject work on a stopped pool with the established full-queue error. */
void queue()
{
    Link link;
    link.server.stop();
    json error;
    link.client.runRemoteRPCMethod("peer","echo",{},&error);
    require(error["errorId"].asInt() == 4,"queue rejection became a timeout");
    {
        Link oversized;
        oversized.server.setMaxMessageSize(16);
        oversized.server.addMethod("large",{largeAnswer,nullptr});
        oversized.client.runRemoteRPCMethod("peer","large",{},&error);
        require(error["errorId"].asInt() == 6,"oversized response became a successful empty reply or a timeout");
    }
    {
        Link exceptional;
        exceptional.server.addMethod("throw",{throwFast,nullptr});
        exceptional.client.runRemoteRPCMethod("peer","throw",{},&error);
        require(error["errorId"].asInt() == 6,"throwing callback did not wake the remote caller");
    }
}

/** @brief Keep one call's timeout independent of unrelated reply notifications. */
void deadline()
{
    Link link;
    link.client.setRemoteExecutionTimeoutInMS(120);
    auto traffic = std::async(std::launch::async,[&link]
    {
        for (int i = 0; i < 30; i++)
        {
            json error;
            link.client.runRemoteRPCMethod("peer","echo",{},&error);
            std::this_thread::sleep_for(Ms(15));
        }
    });
    json payload, error;
    payload["slow"] = true;
    auto start = std::chrono::steady_clock::now();
    link.client.runRemoteRPCMethod("peer","echo",payload,&error);
    auto elapsed = std::chrono::duration_cast<Ms>(std::chrono::steady_clock::now()-start).count();
    traffic.get();
    require(error["errorId"].asInt() == 3 && elapsed < 350,"unrelated answers extended the execution deadline");
}

/** @brief Make an RPC callback wait on the connection being disconnected. */
json nested(void *object, const std::string &key, const json &, void *, const std::string &)
{
    FastRPC *rpc = static_cast<FastRPC *>(object);
    json error;
    rpc->runRemoteRPCMethod(key,"never",{},&error);
    return error;
}

/** @brief Wake nested calls before joining outstanding connection callbacks. */
void disconnect()
{
    FastRPC rpc(2,1);
    rpc.setRemoteExecutionTimeoutInMS(3000);
    rpc.addMethod("nested",{nested,&rpc});
    auto sockets = Socket_StreamBase::GetSocketPair();
    std::unique_ptr<Socket_StreamBase> first(sockets.first), second(sockets.second);
    auto connection = std::async(std::launch::async,[&]{ return rpc.processConnection(first.get(),"peer"); });
    require(second->writeU<uint8_t>('Q') && second->writeU<uint64_t>(1) && second->writeStringEx<uint8_t>("nested") && second->writeStringEx<uint32_t>("null"),"query write failed");
    require(second->readU<uint8_t>() == 'Q',"nested query was not sent");
    second->shutdownSocket();
    require(connection.wait_for(Ms(500)) == std::future_status::ready,"disconnect waits for a callback's execution timeout");
    connection.get();

    FastRPC malformed;
    malformed.setRemoteExecutionTimeoutInMS(3000);
    auto malformedSockets = Socket_StreamBase::GetSocketPair();
    std::unique_ptr<Socket_StreamBase> local(malformedSockets.first), remote(malformedSockets.second);
    auto reader = std::async(std::launch::async,[&]{ return malformed.processConnection(local.get(),"peer"); });
    for (int i = 0; i < 1000 && !malformed.checkConnectionKey("peer"); i++)
    {
        std::this_thread::sleep_for(Ms(1));
    }
    auto call = std::async(std::launch::async,[&]
    {
        json error;
        malformed.runRemoteRPCMethod("peer","echo",{},&error,false);
        return error;
    });
    require(remote->readU<uint8_t>() == 'Q',"outgoing query missing");
    uint64_t requestId = remote->readU<uint64_t>();
    remote->readStringEx<uint8_t>();
    remote->readStringEx<uint32_t>();
    require(remote->writeU<uint8_t>('A') && remote->writeU<uint64_t>(requestId) && remote->writeU<uint8_t>(2) && remote->writeStringEx<uint32_t>("{"),"malformed answer write failed");
    bool woke = call.wait_for(Ms(500)) == std::future_status::ready;
    remote->shutdownSocket();
    json error = call.get();
    reader.get();
    require(woke && error["errorId"].asInt() == 6,"malformed answer left the caller waiting until timeout");
}

/** @brief Register another method while a FastRPC callback is running. */
json addFastMethod(void *object, const std::string &, const json &, void *, const std::string &)
{
    return static_cast<FastRPC *>(object)->addMethod("new",{echo,nullptr});
}

/** @brief Echo regular RPC input. */
json echoWeb(void *, Auth::Manager *, Auth::Session *, const json &payload)
{
    return payload;
}

/** @brief Register another method while a regular RPC callback is running. */
json addWebMethod(void *object, Auth::Manager *, Auth::Session *, const json &)
{
    return static_cast<MethodsManager *>(object)->addRPCMethod("new",{},{echoWeb,nullptr},false);
}

/** @brief Allow registry updates from callbacks without deadlocking readers. */
void callbacks()
{
    FastRPC fast;
    fast.addMethod("register",{addFastMethod,&fast});
    bool found;
    require(fast.runLocalRPCMethod("register","peer","",nullptr,{},&found).asBool() && found,"FastRPC callback registration failed");
    Authorizer auth;
    Auth::Domains domains;
    domains.addDomain("domain",&auth);
    MethodsManager methods("app");
    methods.addRPCMethod("register",{},{addWebMethod,&methods},false);
    json output;
    require(methods.runRPCMethod(&domains,"domain",nullptr,"register",{},&output) == 0 && output.asBool(),"regular callback registration failed");
    methods.getMethodsAttribs()->setRequireAllMethodsToBeAuthenticated(false);
    require(methods.validateRPCMethodPerms(&auth,nullptr,"new",{},nullptr) == MethodsManager::VALIDATION_OK,"public null-session validation failed");
    methods.getMethodsAttribs()->setRequireAllMethodsToBeAuthenticated(true);
    require(methods.validateRPCMethodPerms(&auth,nullptr,"new",{},nullptr) == MethodsManager::VALIDATION_NOTAUTHORIZED,"missing session incorrectly authorized");
}

/** @brief Verify template dispatch and complete attribute lists using public RPC registration. */
void templates()
{
    Authorizer auth;
    Auth::Domains domains;
    domains.addDomain("domain",&auth);
    MethodsManager methods("app");
    Templates::FullAuth::AddFullAuthMethods(&methods,"directory");
    json input, output;
    input["accountName"] = "user";
    input["confirmationToken"] = "token";
    input["disabled"] = true;
    require(methods.runRPCMethod(&domains,"domain",nullptr,"accountConfirm",input,&output) == 0,"confirmation dispatch failed");
    require(auth.confirmed && !auth.disabled,"account confirmation called accountDisable");
    input["appName"] = "app";
    input["attribName"] = "first";
    input["attribDescription"] = "updated";
    methods.runRPCMethod(&domains,"domain",nullptr,"attribChangeDescription",input,&output);
    require(output["retCode"].asBool() && auth.description == "updated","description change called attribute removal");
    input["groupName"] = "group";
    methods.runRPCMethod(&domains,"domain",nullptr,"groupBasicInfo",input,&output);
    std::set<std::string> names;
    for (const auto &attrib : output["applications"][0]["attribs"])
    {
        names.insert(attrib["name"].asString());
    }
    require(names == std::set<std::string>{"first","second"},"group info repeats the first attribute");
    methods.runRPCMethod(&domains,"domain",nullptr,"accountBasicInfo",input,&output);
    require(output["applications"][0]["usableAttribs"].size() == 2,"account info omits inherited attributes");
}

/** @brief Capture one complete HTTP exchange without a network listener. */
class Wire : public StreamableObject
{
public:
    std::string input, output;
    /** @brief Attach a serialized HTTP request. */
    explicit Wire(const std::string &request) : input(request) {}
    /** @brief Deliver the complete request to the protocol parser. */
    bool streamTo(StreamableObject *out, Status &status) override
    {
        return out->writeFullStream(input.data(),input.size(),status).succeed;
    }
    /** @brief Capture HTTP response bytes. */
    Status write(const void *data, const size_t &count, Status &status) override
    {
        output.append(static_cast<const char *>(data),count);
        Status result(count);
        status += result;
        return result;
    }
};

/** @brief Execute a web RPC request with configured sessions and authentication. */
std::string webRequest(SessionsManager &sessions, Auth::Domains &domains, MethodsManager &methods,
                       const std::string &uri, const std::string &body, const std::string &cookie = "",
                       const std::string &root = "", ResourcesFilter *filter = nullptr)
{
    Wire wire("POST " + uri + " HTTP/1.1\r\nHost: localhost\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: " + std::to_string(body.size()) + "\r\nCookie: sessionId=" + cookie + "\r\n\r\n" + body);
    WebClientHandler handler(nullptr,&wire);
    handler.setSessionsManagger(&sessions);
    handler.setAuthenticators(&domains);
    handler.setMethodsManager(&methods);
    handler.setAppName("app");
    handler.setUsingCSRFToken(false);
    handler.setDocumentRootPath(root);
    handler.setResourceFilter(filter);
    Memory::Streams::Parser::ErrorMSG error;
    require(handler.parseObject(&error).succeed,"HTTP request parsing failed");
    return wire.output;
}

/** @brief Parse the JSON body from a captured HTTP response. */
json responseJSON(const std::string &wire)
{
    size_t position = wire.find("\r\n\r\n");
    require(position != std::string::npos,"HTTP response has no body delimiter");
    Helpers::JSONReader2 reader;
    json result;
    require(reader.parse(wire.substr(position+4),result),"response body is not JSON");
    return result;
}

/** @brief Cover web credential results, failed post-login cleanup and inline payload dispatch. */
void web()
{
    Authorizer auth;
    Auth::Domains domains;
    domains.addDomain("domain",&auth);
    domains.addDomain("",&auth);
    SessionsManager sessions;
    MethodsManager methods("app");
    methods.addRPCMethod("echo",{},{echoWeb,nullptr},false);
    methods.getMethodsAttribs()->setRequireAllMethodsToBeAuthenticated(false);
    std::string session = sessions.createWebSession(newSession());
    uint64_t age;
    WebSession *opened = sessions.openSession(session,&age);
    opened->bAuthTokenConfirmed = true;
    sessions.releaseSession(session);
    std::string response = webRequest(sessions,domains,methods,"/japi_session?mode=TESTPASSWD","auth={\"pass\":\"ok\",\"idx\":7}",session);
    require(auth.lastIndex == 7 && responseJSON(response)["ok"].asBool(),"TESTPASSWD ignored the selected factor");
    response = webRequest(sessions,domains,methods,"/japi_session?mode=TESTPASSWD","auth={\"pass\":\"bad\",\"idx\":7}",session);
    require(!responseJSON(response)["ok"].asBool(),"failed TESTPASSWD reported ok=true");
    session = sessions.createWebSession(newSession());
    opened = sessions.openSession(session,&age);
    opened->bAuthTokenConfirmed = true;
    sessions.releaseSession(session);
    webRequest(sessions,domains,methods,"/japi_session?mode=POSTLOGIN","auth={\"pass\":\"bad\",\"idx\":7}",session);
    require(!sessions.openSession(session,&age),"failed POSTLOGIN did not release and destroy its session");
    response = webRequest(sessions,domains,methods,"/japi_exec?method=echo","domain=domain&payload={\"value\":42}");
    require(responseJSON(response)["value"].asInt() == 42,"public web method failed without a session");
    response = webRequest(sessions,domains,methods,"/japi_exec?method=echo","domain=domain&payload={");
    require(response.find("400 Bad Request") != std::string::npos,"malformed execution payload accepted");

    response = webRequest(sessions,domains,methods,"/japi_session?mode=LOGIN","user=user&domain=domain&auth={\"pass\":\"ok\",\"idx\":0}");
    size_t cookieStart = response.find("sessionId=");
    require(cookieStart != std::string::npos,"login did not return a session cookie");
    cookieStart += std::string("sessionId=").size();
    session = response.substr(cookieStart,response.find(';',cookieStart)-cookieStart);
    opened = sessions.openSession(session,&age);
    require(opened && opened->bAuthTokenConfirmed,"login without a token left session commands unavailable");
    sessions.releaseSession(session);
    sessions.setMaxSessionsPerUser(0);
    response = webRequest(sessions,domains,methods,"/japi_session?mode=LOGIN","user=user&domain=domain&auth={\"pass\":\"ok\",\"idx\":0}");
    require(responseJSON(response)["val"].asUInt() == Auth::REASON_SESSIONLIMITS_EXCEEDED,"rejected login reported authenticated status");

    // Use a unique temporary resource file, removed even when an assertion fails.
    const std::string root = "/tmp/libmantids-rpc-" + Helpers::Random::createRandomString(16);
    const std::string path = root + ".html";
    struct RemoveFile
    {
        std::string path;
        /** @brief Remove the resource file after the test. */
        ~RemoveFile() { std::remove(path.c_str()); }
    } cleanup{path};
    {
        std::ofstream file(path);
        file << "<%jFUNC/result: echo({\"value\":42})%>";
    }
    size_t slash = path.find_last_of('/');
    response = webRequest(sessions,domains,methods,"/" + path.substr(slash+1),"","","/tmp");
    require(response.find("\"value\":42") != std::string::npos,"inline RPC discarded its JSON arguments");
    ResourcesFilter filter;
    filter.addFilter(ResourcesFilter::sFilter({".*"},"/elsewhere",{},{},ResourcesFilter::RFILTER_REDIRECT));
    response = webRequest(sessions,domains,methods,"/" + path.substr(slash+1),"","","/tmp",&filter);
    require(response.find("Location: /elsewhere") != std::string::npos && response.find("const result") == std::string::npos,"redirect rendered the inline resource");
    {
        std::ofstream file(path);
        file << "[{\"action\":\"UNKNOWN\",\"uriRegex\":[\".*\"]}]";
    }
    ResourcesFilter invalid;
    require(!invalid.loadFile(path),"unknown resource action accepted");
}

}

/** @brief Run one isolated regression group and report a useful failure. */
int main(int argc, char **argv)
{
    try
    {
        std::string test = argc > 1 ? argv[1] : "";
        if (test == "credentials") { RPCRegression::credentials(); }
        else if (test == "stream") { RPCRegression::stream(); }
        else if (test == "sessions") { RPCRegression::sessions(); }
        else if (test == "fast") { RPCRegression::fast(); }
        else if (test == "queue") { RPCRegression::queue(); }
        else if (test == "deadline") { RPCRegression::deadline(); }
        else if (test == "disconnect") { RPCRegression::disconnect(); }
        else if (test == "callbacks") { RPCRegression::callbacks(); }
        else if (test == "templates") { RPCRegression::templates(); }
        else if (test == "web") { RPCRegression::web(); }
        else { throw std::runtime_error("unknown RPC regression group"); }
        std::cout << "PASS " << test << std::endl;
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << "FAIL: " << error.what() << std::endl;
        return 1;
    }
}
