#include <mdz_proto_http/httpv1_client.h>
#include <mdz_proto_http/httpv1_server.h>
#include <mdz_proto_http/common_content_chunked_subparser.h>
#include <mdz_net_sockets/socket_streambase.h>

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <memory>
#include <thread>
#include <fstream>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace HTTPRegression {

using namespace Mantids;
using namespace Mantids::Protocols;

/** @brief Require an observable protocol result. */
void require(bool condition, const std::string &message)
{
    if (!condition)
    {
        throw std::runtime_error(message);
    }
}

/** @brief Model a duplex connection with reproducible read fragmentation. */
class Connection : public Memory::Streams::StreamableObject
{
public:
    std::string input, output;
    size_t fragmentSize;
    bool failWrites;

    /** @brief Configure the input stream and its read size. */
    Connection(const std::string &input = "", size_t fragmentSize = 4096)
        : input(input), fragmentSize(fragmentSize), failWrites(false) {}

    /** @brief Deliver input and report parser errors raised at EOF. */
    bool streamTo(StreamableObject *out, Status &status) override
    {
        for (size_t position = 0; position < input.size();)
        {
            size_t count = std::min(fragmentSize, input.size() - position);
            Status result = out->writeFullStream(input.data() + position, count, status);
            if (!result.succeed)
            {
                return false;
            }
            if (result.finish)
            {
                return true;
            }
            position += count;
        }
        out->writeEOF(true);
        return out->getFailedWriteState() == 0;
    }

    /** @brief Capture all bytes emitted by the HTTP implementation. */
    Status write(const void *buffer, const size_t &count, Status &status) override
    {
        Status result;
        if (failWrites)
        {
            result.succeed = status.succeed = setFailedWriteState();
            return result;
        }
        output.append(static_cast<const char *>(buffer), count);
        result.bytesWritten = count;
        status += result;
        return result;
    }
};

/** @brief Return a configurable response and count completed requests. */
class Server : public HTTP::HTTPv1_Server
{
public:
    int completed;
    HTTP::Status::eRetCode responseCode;

    /** @brief Attach the server to an in-memory connection. */
    explicit Server(Memory::Streams::StreamableObject *connection)
        : HTTPv1_Server(connection), completed(0), responseCode(HTTP::Status::S_200_OK)
    {
        setResponseIncludeServerDate(false);
        serverResponse.content.getStreamableObj()->writeString("hello");
    }

protected:
    /** @brief Record application dispatch after a complete request. */
    HTTP::Status::eRetCode procHTTPClientContent() override
    {
        ++completed;
        return responseCode;
    }
};

/** @brief Execute a protocol against its transport. */
bool run(Memory::Streams::Parser &parser)
{
    Memory::Streams::Parser::ErrorMSG error;
    return parser.parseObject(&error).succeed;
}

/** @brief Extract the bytes following the HTTP header section. */
std::string body(const std::string &wire)
{
    size_t position = wire.find("\r\n\r\n");
    require(position != std::string::npos, "missing header terminator");
    return wire.substr(position + 4);
}

/** @brief Reject malformed request framing before application dispatch. */
void rejectRequest(const std::string &headers, const std::string &data = "", size_t fragment = 4096)
{
    Connection connection("POST / HTTP/1.1\r\nHost: example.org\r\n" + headers + "\r\n" + data, fragment);
    Server server(&connection);
    run(server);
    require(server.completed == 0, "malformed request reached the application");
}

/** @brief Exercise fixed, close-delimited and chunked response reception. */
void receive(const std::string &headers, const std::string &data, const std::string &expected, size_t fragment)
{
    Connection connection("HTTP/1.1 200 OK\r\n" + headers + "\r\n" + data, fragment);
    HTTP::HTTPv1_Client client(&connection);
    client.setClientRequest("example.org", "/");
    require(run(client), "response parsing failed");
    require(client.serverResponse.content.getStreamableObj()->toString() == expected, "wrong response body");
}

/** @brief Run independent regression cases and keep all failure diagnostics. */
int runTests(const std::string &filter)
{
    typedef std::pair<std::string, std::function<void()> > Test;
    std::vector<Test> tests;
    tests.push_back(Test("fixed and close-delimited responses", []() {
        for (size_t fragment : {size_t(1), size_t(7), size_t(4096)})
        {
            receive("Content-Length: 5\r\n", "hello", "hello", fragment);
            receive("", "hello", "hello", fragment);
        }
    }));
    tests.push_back(Test("chunked response and trailers", []() {
        for (size_t fragment : {size_t(1), size_t(7), size_t(4096)})
        {
            receive("Transfer-Encoding: chunked\r\n", "2;ext=yes\r\nhe\r\n3\r\nllo\r\n0\r\nX-Trailer: yes\r\n\r\n", "hello", fragment);
        }
    }));
    tests.push_back(Test("invalid content lengths", []() {
        for (const std::string &length : {"-1", "+1", "1x", "18446744073709551616", "", "1;ignored"})
        {
            rejectRequest("Content-Length: " + length + "\r\n", "x");
        }
        rejectRequest("Content-Length: 1\r\nContent-Length: 2\r\n", "xx");
        rejectRequest("Content-Length: 1\r\nTransfer-Encoding: chunked\r\n", "x");
        rejectRequest("Transfer-Encoding: notchunked\r\n", "x");
    }));
    tests.push_back(Test("chunked request and form decoding", []() {
        Connection connection("POST / HTTP/1.1\r\nHost: example.org\r\nTransfer-Encoding: chunked\r\nContent-Type: application/x-www-form-urlencoded\r\n\r\n4\r\na=he\r\n3\r\nllo\r\n0\r\n\r\n", 1);
        Server server(&connection);
        require(run(server) && server.completed == 1, "chunked request failed");
        Memory::Streams::StreamableObject *value = server.clientRequest.getVars(HTTP::HTTPv1_Base::HTTP_VARS_POST)->getValue("a");
        require(value && value->toString() == "hello", "chunked form was not decoded");
    }));
    tests.push_back(Test("malformed and truncated chunks", []() {
        for (const std::string &data : {"z\r\n", "-1\r\nx\r\n0\r\n\r\n", "1\r\nxXX0\r\n\r\n", "2\r\nx", "1\r\nx\r\n0\r\n", "0"})
        {
            Connection connection("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n" + data, 1);
            HTTP::HTTPv1_Client client(&connection);
            require(!run(client), "malformed chunk accepted: " + data);
        }
    }));
    tests.push_back(Test("truncated content length", []() {
        Connection connection("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhi", 1);
        HTTP::HTTPv1_Client client(&connection);
        require(!run(client), "truncated response accepted");
        rejectRequest("Content-Length: 5\r\n", "hi", 1);
    }));
    tests.push_back(Test("aggregate chunk limit", []() {
        Connection connection("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n3\r\ndef\r\n0\r\n\r\n", 1);
        HTTP::HTTPv1_Client client(&connection);
        client.serverResponse.content.setSecurityMaxPostDataSize(5);
        require(!run(client), "aggregate chunk limit bypassed");
    }));
    tests.push_back(Test("bodyless server responses", []() {
        Connection head("HEAD / HTTP/1.1\r\nHost: example.org\r\n\r\n");
        Server server(&head);
        require(run(server) && body(head.output).empty(), "HEAD response contains a body");
        require(head.output.find("Content-Length: 5\r\n") != std::string::npos, "HEAD representation length lost");
        for (HTTP::Status::eRetCode code : {HTTP::Status::S_204_NO_CONTENT, HTTP::Status::S_205_RESET_CONTENT, HTTP::Status::S_304_NOT_MODIFIED})
        {
            Connection connection("GET / HTTP/1.1\r\nHost: example.org\r\n\r\n");
            Server response(&connection);
            response.responseCode = code;
            require(run(response) && body(connection.output).empty(), "bodyless status contains data");
        }
    }));
    tests.push_back(Test("chunked server output", []() {
        Connection connection("GET / HTTP/1.1\r\nHost: example.org\r\n\r\n");
        Server server(&connection);
        server.serverResponse.content.setTransmitionMode(HTTP::Common::Content::TRANSMIT_MODE_CHUNKS);
        require(run(server), "chunked response send failed");
        require(connection.output.find("Transfer-Encoding: Chunked\r\n") != std::string::npos, "chunked header missing");
        require(connection.output.find("Content-Length:") == std::string::npos, "conflicting response framing");
        require(body(connection.output) == "5\r\nhello\r\n0\r\n\r\n", "wrong chunk wire format");
        require(connection.output.find("Connection: Close\r\n") != std::string::npos, "closure not advertised");
    }));
    tests.push_back(Test("client bodyless and interim responses", []() {
        for (unsigned short code : {204, 304})
        {
            Connection connection("HTTP/1.1 " + std::to_string(code) + " None\r\n\r\n");
            HTTP::HTTPv1_Client client(&connection);
            require(run(client), "bodyless response failed");
        }
        Connection connection("HTTP/1.1 100 Continue\r\nX-Interim: temporary\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok", 1);
        HTTP::HTTPv1_Client client(&connection);
        require(run(client) && client.serverResponse.status.getRetCode() == 200, "interim response treated as final");
        require(client.serverResponse.content.getStreamableObj()->toString() == "ok", "final body missing");
        require(!client.serverResponse.headers.exist("X-Interim"), "interim headers leaked into final response");
        Connection head("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\n", 1);
        HTTP::HTTPv1_Client headClient(&head);
        headClient.clientRequest.requestLine.setRequestMethod("HEAD");
        require(run(headClient), "HEAD client waited for a body");
    }));
    tests.push_back(Test("client cookies and authentication", []() {
        Connection connection("HTTP/1.1 200 OK\r\nContent-Length: 0\r\nSet-Cookie: one=1; Path=/\r\nSet-Cookie: two=2\r\n\r\n");
        HTTP::HTTPv1_Client client(&connection);
        client.setClientRequest("example.org", "/");
        client.setBasicAuthentication("user", "pass");
        client.addCookie("one", "1");
        client.addCookie("two", "2");
        require(run(client), "client failed");
        require(connection.output.find("Authorization: Basic dXNlcjpwYXNz\r\n") != std::string::npos, "wrong authentication header");
        require(connection.output.find("Cookie: one=1; two=2\r\n") != std::string::npos, "invalid cookie serialization");
        require(client.serverResponse.cookies.getCookieValueByName("one") == "1" && client.serverResponse.cookies.getCookieValueByName("two") == "2", "response cookies missing");
    }));
    tests.push_back(Test("IPv6 host", []() {
        Connection connection("GET / HTTP/1.1\r\nHost: [::1]:8080\r\n\r\n");
        Server server(&connection);
        require(run(server) && server.clientRequest.virtualHost == "[::1]" && server.clientRequest.virtualPort == 8080, "IPv6 host split incorrectly");
    }));
    tests.push_back(Test("header whitespace", []() {
        Connection connection("POST / HTTP/1.1\r\nHost:example.org\r\nContent-Length:\t1\r\n\r\nx", 1);
        Server server(&connection);
        require(run(server) && server.completed == 1 && server.clientRequest.content.getStreamableObj()->toString() == "x", "valid whitespace rejected");
    }));
    tests.push_back(Test("security header round trips", []() {
        HTTP::Headers::Security::HSTS hsts;
        hsts.fromValue("max-age=123; includeSubDomains");
        require(hsts.toValue().find("max-age=123") != std::string::npos, "HSTS max-age not parsed");
        hsts.fromValue("max-age=0");
        require(hsts.toValue().find("max-age=0") != std::string::npos, "HSTS cannot be disabled");
        HTTP::Headers::Security::XFrameOpts frame;
        require(frame.fromValue("SAMEORIGIN") && frame.toValue() == "SAMEORIGIN", "SAMEORIGIN changed");
        require(frame.fromValue("ALLOW-FROM https://example.org") && frame.toValue() == "ALLOW-FROM https://example.org", "ALLOW-FROM changed");
        HTTP::Headers::CacheControl cache;
        cache.fromString("public, max-age=60, must-revalidate");
        require(cache.getOptionMustRevalidate() && !cache.getOptionNoStore(), "Cache-Control changed");
    }));
    tests.push_back(Test("empty auth realm", []() {
        Connection connection("HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\r\nContent-Length: 0\r\n\r\n");
        HTTP::HTTPv1_Client client(&connection);
        require(run(client) && client.serverResponse.sWWWAuthenticateRealm.empty(), "empty realm failed");
    }));
    tests.push_back(Test("GMT date round trip", []() {
        // A non-UTC timezone exposes accidental local-time conversion.
#ifndef _WIN32
        const char *previous = std::getenv("TZ");
        std::string saved = previous ? previous : "";
        bool existed = previous != nullptr;
        setenv("TZ", "EST5EDT", 1);
        tzset();
#endif
        HTTP::Common::Date date;
        bool valid = date.fromString("Sun, 06 Nov 1994 08:49:37 GMT");
        time_t parsed = date.getRawTime();
        std::string rendered = date.toString();
#ifndef _WIN32
        if (existed)
        {
            setenv("TZ", saved.c_str(), 1);
        }
        else
        {
            unsetenv("TZ");
        }
        tzset();
#endif
        require(valid && parsed == 784111777 && rendered == "Sun, 06 Nov 1994 08:49:37 GMT", "GMT date interpreted as local time");
        require(!date.fromString("invalid"), "invalid date accepted");
    }));
    tests.push_back(Test("client POST round trips", []() {
        for (bool multipart : {false, true})
        {
            Connection connection("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
            HTTP::HTTPv1_Client client(&connection);
            if (multipart)
            {
                HTTP::HTTPv1_Client::PostMIMERequest form = client.prepareRequestAsPostMIME("example.org", "/");
                require(form.postVars->addStringVar("a", "x+y"), "cannot add multipart field");
                require(form.postVars->addStringVar("b", ""), "cannot add empty multipart field");
            }
            else
            {
                HTTP::HTTPv1_Client::PostURLRequest form = client.prepareRequestAsPostURL("example.org", "/");
                form.postVars->addVar("a", new Memory::Containers::B_Chunks("x+y"));
            }
            require(run(client), "POST initialization failed");
            Connection received(connection.output, 1);
            Server server(&received);
            bool parsed = run(server);
            require(parsed && server.completed == 1, "serialized POST rejected: " + connection.output + " RESPONSE: " + received.output);
            Memory::Streams::StreamableObject *value = server.clientRequest.getVars(HTTP::HTTPv1_Base::HTTP_VARS_POST)->getValue("a");
            require(value && value->toString() == "x+y", "POST value changed");
        }
    }));
    tests.push_back(Test("real socket exchange", []() {
        std::pair<Network::Sockets::Socket_StreamBase *, Network::Sockets::Socket_StreamBase *> pair = Network::Sockets::Socket_StreamBase::GetSocketPair();
        std::unique_ptr<Network::Sockets::Socket_StreamBase> first(pair.first), second(pair.second);
        require(first && second, "cannot create socket pair");
        first->setReadTimeout(2);
        second->setReadTimeout(2);
        Server server(first.get());
        HTTP::HTTPv1_Client client(second.get());
        client.setClientRequest("example.org", "/");
        client.addURLVar("q", "a b");
        bool serverOK = false;
        std::thread worker([&]() {
            serverOK = run(server);
        });
        bool clientOK = run(client);
        worker.join();
        require(serverOK && clientOK && server.completed == 1, "socket closed before response");
        require(client.serverResponse.content.getStreamableObj()->toString() == "hello", "socket response body lost");
    }));
    tests.push_back(Test("empty multipart POST", []() {
        Connection connection("HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n");
        HTTP::HTTPv1_Client client(&connection);
        client.prepareRequestAsPostMIME("example.org", "/");
        require(run(client), "empty multipart send failed");
        Connection received(connection.output, 1);
        Server server(&received);
        require(run(server) && server.completed == 1 && server.clientRequest.content.getMultiPartVars()->isEmpty(), "empty multipart receive failed");
    }));
    tests.push_back(Test("multipart epilogue", []() {
        std::string data = "--example\r\nContent-Disposition: form-data; name=\"a\"\r\n\r\nx\r\n--example--\r\nepilogue";
        for (size_t fragment : {size_t(1), size_t(4096)})
        {
            Connection connection("POST / HTTP/1.1\r\nHost: example.org\r\nContent-Type: multipart/form-data; boundary=example\r\nContent-Length: " + std::to_string(data.size()) + "\r\n\r\n" + data, fragment);
            Server server(&connection);
            require(run(server) && server.completed == 1, "multipart epilogue rejected");
            Memory::Streams::StreamableObject *value = server.clientRequest.content.getMultiPartVars()->getValue("a");
            require(value && value->toString() == "x", "multipart epilogue changed field data");
        }
    }));
    tests.push_back(Test("invalid response framing", []() {
        for (const std::string &headers : {"Content-Length: -1\r\n", "Content-Length: 1x\r\n", "Content-Length: 1\r\nContent-Length: 2\r\n", "Content-Length: 1\r\nTransfer-Encoding: chunked\r\n", "Transfer-Encoding: notchunked\r\n"})
        {
            Connection connection("HTTP/1.1 200 OK\r\n" + headers + "\r\nx", 1);
            HTTP::HTTPv1_Client client(&connection);
            require(!run(client), "invalid response framing accepted");
        }
        receive("Content-Length: 5, 5\r\nContent-Length: 5\r\n", "hello", "hello", 1);
    }));
    tests.push_back(Test("invalid start lines and headers", []() {
        for (const std::string &line : {"HTTP/1.1 20x Bad", "HTTP/1.1 999 Bad", "BOGUS/1.1 200 OK", "HTTP/1 200 OK"})
        {
            Connection connection(line + "\r\nContent-Length: 0\r\n\r\n");
            HTTP::HTTPv1_Client client(&connection);
            require(!run(client), "invalid status accepted");
        }
        for (const std::string &line : {"GET / HTTP/1.1 extra", "GET /%00 HTTP/1.1", "GET / HTTP/2.0"})
        {
            Connection connection(line + "\r\nHost: example.org\r\n\r\n");
            Server server(&connection);
            run(server);
            require(server.completed == 0, "invalid request reached application");
        }
        rejectRequest("Content-Length : 1\r\n", "x");
        rejectRequest("Host: duplicate.example\r\n");
    }));
    tests.push_back(Test("URI plus and query parameters", []() {
        Connection connection("GET /a+b%2Bc?a=&flag&b=x HTTP/1.1\r\nHost: example.org\r\n\r\n", 1);
        Server server(&connection);
        require(run(server) && server.clientRequest.getURI() == "/a+b+c", "URI plus changed to space");
        require(server.clientRequest.requestLine.urlVars()->getValue("a") && server.clientRequest.requestLine.urlVars()->getValue("b"), "query parameters lost");
    }));
    tests.push_back(Test("body destination failure", []() {
        for (const std::string &headers : {"Content-Length: 1\r\n", "Transfer-Encoding: chunked\r\n"})
        {
            bool chunked = headers.find("Transfer") == 0;
            Connection connection("HTTP/1.1 200 OK\r\n" + headers + "\r\n" + (chunked ? "1\r\nx\r\n0\r\n\r\n" : "x"), 1);
            Connection rejected;
            rejected.failWrites = true;
            HTTP::HTTPv1_Client client(&connection);
            client.serverResponse.content.setStreamableObj(&rejected);
            require(!run(client), "body destination failure ignored");
        }
    }));
    tests.push_back(Test("form empty values and duplicates", []() {
        HTTP::Common::URLVars vars;
        require(vars.writeString("a=&b=x&a=y&flag&c=%2B+").succeed, "form parsing failed");
        vars.writeEOF(true);
        require(vars.getValue("a") && vars.getValue("a")->toString().empty(), "empty value swallowed next name");
        require(vars.getValue("b") && vars.getValue("b")->toString() == "x", "value lost");
        require(vars.getValue("c") && vars.getValue("c")->toString() == "+ ", "URL escaping failed: [" + (vars.getValue("c") ? vars.getValue("c")->toString() : "missing") + "]");
        require(vars.varCount("a") == 2, "duplicate count incorrect");
        require(vars.getValues("a").size() == 2, "duplicate iteration incorrect");
    }));
    tests.push_back(Test("chunk encoder finalization", []() {
        Connection connection;
        {
            HTTP::Common::Content_Chunked_SubParser encoder(&connection);
            Memory::Streams::StreamableObject::Status status;
            require(encoder.writeString("x", status).succeed && encoder.writeString("y", status).succeed, "chunk write failed");
            require(encoder.write("", 0, status).succeed, "empty write failed");
            require(encoder.endBuffer() && encoder.endBuffer(), "chunk finalization failed");
        }
        require(connection.output == "1\r\nx\r\n1\r\ny\r\n0\r\n\r\n", "duplicate or misplaced terminal chunk");
        Connection failing;
        HTTP::Common::Content content;
        content.initElemParser(&failing, false);
        content.setTransmitionMode(HTTP::Common::Content::TRANSMIT_MODE_CHUNKS);
        failing.failWrites = true;
        Memory::Streams::StreamableObject::Status status;
        require(!content.stream(status) && !status.succeed, "terminal chunk failure ignored");
    }));
#ifndef _WIN32
    tests.push_back(Test("file mapping and traversal", []() {
        char temporary[] = "/tmp/libmantids-http-XXXXXX";
        char *created = mkdtemp(temporary);
        require(created != nullptr, "cannot create file mapping fixture");
        std::unique_ptr<std::string, std::function<void(std::string *)> > root(new std::string(created), [](std::string *path) {
            unlink((*path + "/exists").c_str());
            unlink((*path + "/link").c_str());
            unlink((*path + "/broken").c_str());
            rmdir(path->c_str());
            delete path;
        });
        std::ofstream file((*root + "/exists").c_str());
        file << "hello";
        file.close();
        require(symlink("/tmp", (*root + "/link").c_str()) == 0 && symlink((*root + "-missing").c_str(), (*root + "/broken").c_str()) == 0, "cannot create symlink fixtures");
        HTTP::HTTPv1_Server::sLocalRequestedFileInfo info;
        require(HTTP::HTTPv1_Server::getLocalFilePathFromURI0E("/exists", *root, &info), "existing file not found");
        require(HTTP::HTTPv1_Server::getLocalFilePathFromURI0NE("/missing/deep", *root, &info) && info.sRealFullPath == *root + "/missing/deep", "nonexistent suffix truncated");
        require(!HTTP::HTTPv1_Server::getLocalFilePathFromURI0NE("/link/outside", *root, &info) && info.isTransversal, "symlink traversal accepted");
        require(!HTTP::HTTPv1_Server::getLocalFilePathFromURI0NE("/broken", *root, &info), "dangling symlink accepted");
        require(!HTTP::HTTPv1_Server::getLocalFilePathFromURI0E(std::string("/exists\0extra", 13), *root, &info), "NUL path truncated");
    }));
#endif
    int failed = 0;
    size_t executed = 0;
    for (const Test &test : tests)
    {
        if (!filter.empty() && test.first.find(filter) == std::string::npos)
        {
            continue;
        }
        ++executed;
        try
        {
            test.second();
            std::cout << "PASS " << test.first << std::endl;
        }
        catch (const std::exception &error)
        {
            ++failed;
            std::cerr << "FAIL " << test.first << ": " << error.what() << std::endl;
        }
    }
    std::cout << executed - failed << "/" << executed << " passed" << std::endl;
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

}

/** @brief Entry point for the HTTP regression executable. */
int main(int argc, char **argv)
{
    return HTTPRegression::runTests(argc > 1 ? argv[1] : "");
}
