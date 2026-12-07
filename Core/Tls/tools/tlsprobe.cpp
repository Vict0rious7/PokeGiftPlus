// tlsprobe: a small CLI around Core/Tls, for interop checks against real SSL 3.0 clients (see interop.sh).
//
//   tlsprobe import-p12 <file.p12> [password]          print the certificate the file holds
//   tlsprobe make-creds --p12 <file> [--password pw] --out <dir>
//   tlsprobe make-creds --pem <cert.pem> <key.pem> --out <dir>
//                                                       write server-chain.pem, server.key, wii.crt into <dir>
//   tlsprobe serve --chain <pem> --key <pem> [--port 4433] [--mode echo|http] [--count 1]
//                                                       serve <count> connections one after the other on 127.0.0.1
//
// Never point --out inside the repository: the files are private keys.
#include "Tls.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#if defined(_WIN32)
#  include <winsock2.h>
#  include <ws2tcpip.h>
using socket_t = SOCKET;
#  define CLOSESOCK closesocket
#  pragma comment(lib, "ws2_32.lib")
#else
#  include <arpa/inet.h>
#  include <netinet/in.h>
#  include <signal.h>
#  include <sys/socket.h>
#  include <unistd.h>
using socket_t = int;
#  define CLOSESOCK ::close
#endif

namespace {

bool readFile(const std::string& path, std::string& out)
{
    std::ifstream f(path, std::ios::binary);
    if (!f)
        return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

bool writeFile(const std::string& path, const std::string& data)
{
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << data;
    return static_cast<bool>(f);
}

std::string printable(const Tls::Bytes& b, std::size_t max = 120)
{
    std::string s;
    for (std::size_t i = 0; i < b.size() && i < max; ++i) {
        const char c = static_cast<char>(b[i]);
        if (c == '\r') s += "\\r";
        else if (c == '\n') s += "\\n";
        else if (c >= 32 && c < 127) s += c;
        else s += '.';
    }
    if (b.size() > max)
        s += "...";
    return s;
}

const char* arg(int argc, char** argv, const char* name, const char* def = nullptr)
{
    for (int i = 0; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], name) == 0)
            return argv[i + 1];
    return def;
}

int cmdImport(int argc, char** argv)
{
    if (argc < 3) {
        std::cerr << "usage: tlsprobe import-p12 <file.p12> [password]\n";
        return 2;
    }
    std::string data, error;
    if (!readFile(argv[2], data)) {
        std::cerr << "cannot read " << argv[2] << "\n";
        return 1;
    }
    auto wii = Tls::importPkcs12(Tls::Bytes(data.begin(), data.end()), argc > 3 ? argv[3] : "alpine", error);
    if (!wii) {
        std::cout << "import failed: " << error << "\n";
        return 1;
    }
    std::cout << "subject: " << wii->subject << "\nnotAfter: " << wii->notAfter << "\n";
    return 0;
}

int cmdMakeCreds(int argc, char** argv)
{
    const char* out = arg(argc, argv, "--out");
    const char* p12 = arg(argc, argv, "--p12");
    std::optional<Tls::WiiCert> wii;
    std::string error;
    if (p12) {
        std::string data;
        if (!readFile(p12, data)) {
            std::cerr << "cannot read " << p12 << "\n";
            return 1;
        }
        wii = Tls::importPkcs12(Tls::Bytes(data.begin(), data.end()), arg(argc, argv, "--password", "alpine"), error);
    } else {
        int i = 0;
        while (i < argc && std::strcmp(argv[i], "--pem") != 0)
            ++i;
        std::string cert, key;
        if (i + 2 >= argc || !readFile(argv[i + 1], cert) || !readFile(argv[i + 2], key)) {
            std::cerr << "usage: tlsprobe make-creds (--p12 <file> [--password pw] | --pem <cert> <key>) --out <dir>\n";
            return 2;
        }
        wii = Tls::importPem(cert, key, error);
    }
    if (!out) {
        std::cerr << "--out <dir> is required\n";
        return 2;
    }
    if (!wii) {
        std::cout << "import failed: " << error << "\n";
        return 1;
    }
    std::cout << "Wii certificate: " << wii->subject << " (until " << wii->notAfter << ")\n";
    auto creds = Tls::makeServerCreds(*wii, error);
    if (!creds) {
        std::cout << "makeServerCreds failed: " << error << "\n";
        return 1;
    }
    const std::string dir = out;
    if (!writeFile(dir + "/server-chain.pem", creds->chainPem) || !writeFile(dir + "/server.key", creds->keyPem)
        || !writeFile(dir + "/wii.crt", wii->certPem)) {
        std::cerr << "cannot write into " << dir << "\n";
        return 1;
    }
    std::cout << "wrote " << dir << "/server-chain.pem, server.key, wii.crt\n";
    return 0;
}

bool sendAll(socket_t s, const Tls::Bytes& b)
{
    std::size_t off = 0;
    while (off < b.size()) {
        const auto n = ::send(s, reinterpret_cast<const char*>(b.data() + off), static_cast<int>(b.size() - off), 0);
        if (n <= 0)
            return false;
        off += static_cast<std::size_t>(n);
    }
    return true;
}

// Counts the record types the client sent, to tell whether it ever sent an alert (close_notify).
struct RecordCounter {
    Tls::Bytes pending;
    int counts[256] = {};
    void add(const std::uint8_t* p, std::size_t n)
    {
        pending.insert(pending.end(), p, p + n);
        while (pending.size() >= 5) {
            const std::size_t len = static_cast<std::size_t>(pending[3] << 8 | pending[4]);
            if (pending.size() < 5 + len)
                break;
            ++counts[pending[0]];
            pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(5 + len));
        }
    }
};

int cmdServe(int argc, char** argv)
{
    const char* chainPath = arg(argc, argv, "--chain");
    const char* keyPath = arg(argc, argv, "--key");
    const int port = std::atoi(arg(argc, argv, "--port", "4433"));
    const std::string mode = arg(argc, argv, "--mode", "echo");
    const int count = std::atoi(arg(argc, argv, "--count", "1"));
    Tls::ServerCreds creds;
    if (!chainPath || !keyPath || !readFile(chainPath, creds.chainPem) || !readFile(keyPath, creds.keyPem)) {
        std::cerr << "usage: tlsprobe serve --chain <pem> --key <pem> [--port N] [--mode echo|http] [--count N]\n";
        return 2;
    }
    std::string error;
    auto ctx = Tls::ServerContext::create(creds, error);
    if (!ctx) {
        std::cerr << "ServerContext::create failed: " << error << "\n";
        return 1;
    }
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    socket_t ls = ::socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&one), sizeof one);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<unsigned short>(port));
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(ls, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || ::listen(ls, 4) != 0) {
        std::cerr << "cannot listen on 127.0.0.1:" << port << "\n";
        return 1;
    }
    std::cout << "listening on 127.0.0.1:" << port << " mode=" << mode << std::endl;

    int failures = 0;
    for (int c = 1; c <= count; ++c) {
        socket_t s = ::accept(ls, nullptr, nullptr);
        Tls::ServerSession session(*ctx);
        RecordCounter rc;
        Tls::Bytes request;
        std::size_t received = 0, sent = 0;
        bool reported = false, responded = false;
        std::uint8_t buf[16384];
        for (;;) {
            const auto n = ::recv(s, reinterpret_cast<char*>(buf), sizeof buf, 0);
            if (n <= 0)
                break;
            rc.add(buf, static_cast<std::size_t>(n));
            const bool ok = session.feed(buf, static_cast<std::size_t>(n));
            sendAll(s, session.takeOutgoing());
            if (!ok)
                break;
            if (session.handshakeDone() && !reported) {
                std::cout << "[conn " << c << "] handshake done: " << session.cipherName() << std::endl;
                reported = true;
            }
            auto plain = session.takePlaintext();
            if (plain.empty())
                continue;
            received += plain.size();
            std::cout << "[conn " << c << "] received " << plain.size() << " bytes: \"" << printable(plain) << "\""
                      << std::endl;
            if (mode == "echo") {
                std::string reply = "echo: " + std::string(plain.begin(), plain.end());
                session.send(reinterpret_cast<const std::uint8_t*>(reply.data()), reply.size());
                sent += reply.size();
                sendAll(s, session.takeOutgoing());
            } else if (!responded) {
                request.insert(request.end(), plain.begin(), plain.end());
                const std::string r(request.begin(), request.end());
                if (r.find("\r\n\r\n") != std::string::npos) {
                    const std::string body = "PokeGiftPlus tlsprobe: hello DS\n";
                    const std::string resp = "HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\nContent-Length: "
                                             + std::to_string(body.size()) + "\r\n\r\n" + body;
                    session.send(reinterpret_cast<const std::uint8_t*>(resp.data()), resp.size());
                    session.close();  // our close_notify goes out; we do not wait for the client's
                    sent += resp.size();
                    sendAll(s, session.takeOutgoing());
                    responded = true;
                    std::cout << "[conn " << c << "] sent HTTP/1.0 response (" << resp.size()
                              << " bytes) and close_notify, closing" << std::endl;
                    break;
                }
            }
        }
        if (session.failed()) {
            ++failures;
            std::cout << "[conn " << c << "] FAILED: " << session.error() << std::endl;
        } else {
            std::cout << "[conn " << c << "] closed: " << received << " bytes in, " << sent << " bytes out; client sent "
                      << rc.counts[22] << " handshake, " << rc.counts[20] << " change_cipher_spec, " << rc.counts[23]
                      << " application_data, " << rc.counts[21] << " alert records"
                      << (rc.counts[21] == 0 ? " (no close_notify: clean anyway)" : "") << "; session ok" << std::endl;
        }
        CLOSESOCK(s);
    }
    CLOSESOCK(ls);
    return failures ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        std::cerr << "usage: tlsprobe import-p12 | make-creds | serve  (see the source header)\n";
        return 2;
    }
    const std::string cmd = argv[1];
    if (cmd == "import-p12")
        return cmdImport(argc, argv);
    if (cmd == "make-creds")
        return cmdMakeCreds(argc, argv);
    if (cmd == "serve")
        return cmdServe(argc, argv);
    std::cerr << "unknown command " << cmd << "\n";
    return 2;
}
