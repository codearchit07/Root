// Native implementation of Socket (module/net/Socket.gs) for AOT builds — plain C++, no G# types.
// The functions match the declarations gsc generates in <program>.native.h; gsc lists this file as a source to compile.
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <netdb.h>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#include <vector>

namespace {
std::string g_lastError;
void setLastError(const std::string& ctx) { g_lastError = ctx + ": " + strerror(errno); }

bool resolveIPv4(const std::string& host, in_addr& out) {
    if (host.empty() || host == "0.0.0.0" || host == "*") { out.s_addr = htonl(INADDR_ANY); return true; }
    if (inet_pton(AF_INET, host.c_str(), &out) == 1) return true;
    struct addrinfo hints{};
    hints.ai_family = AF_INET;
    struct addrinfo* res = nullptr;
    int rc = getaddrinfo(host.c_str(), nullptr, &hints, &res);
    if (rc != 0 || !res) {
        g_lastError = std::string("could not resolve host '") + host + "': " + (rc != 0 ? gai_strerror(rc) : "no results");
        if (res) freeaddrinfo(res);
        return false;
    }
    out = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr;
    freeaddrinfo(res);
    return true;
}
}

namespace native {

int64_t Socket_NativeSocket(int32_t family, int32_t type) {
    (void)family;                                   // only IPv4 is supported, as in the VM plugin
    int fd = ::socket(AF_INET, type == 2 ? SOCK_DGRAM : SOCK_STREAM, 0);
    if (fd < 0) { setLastError("socket"); return -1; }
    return fd;
}
bool Socket_NativeConnect(int64_t fd, const std::string& host, int32_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    if (!resolveIPv4(host, addr.sin_addr)) return false;
    bool ok = ::connect((int)fd, (sockaddr*)&addr, sizeof addr) == 0;
    if (!ok) setLastError("connect");
    return ok;
}
bool Socket_NativeBind(int64_t fd, const std::string& host, int32_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    if (!resolveIPv4(host, addr.sin_addr)) return false;
    bool ok = ::bind((int)fd, (sockaddr*)&addr, sizeof addr) == 0;
    if (!ok) setLastError("bind");
    return ok;
}
bool Socket_NativeListen(int64_t fd, int32_t backlog) {
    bool ok = ::listen((int)fd, backlog) == 0;
    if (!ok) setLastError("listen");
    return ok;
}
int64_t Socket_NativeAccept(int64_t fd) {
    sockaddr_in peer{};
    socklen_t len = sizeof peer;
    int cfd = ::accept((int)fd, (sockaddr*)&peer, &len);
    if (cfd < 0) { setLastError("accept"); return -1; }
    return cfd;
}
int32_t Socket_NativeSend(int64_t fd, const std::string& data) {
    ssize_t n = ::send((int)fd, data.data(), data.size(), 0);
    if (n < 0) { setLastError("send"); return -1; }
    return (int32_t)n;
}
std::string Socket_NativeRecv(int64_t fd, int32_t bufsize) {
    if (bufsize <= 0) return "";
    std::vector<char> buf((size_t)bufsize);
    ssize_t n = ::recv((int)fd, buf.data(), (size_t)bufsize, 0);
    if (n < 0) { setLastError("recv"); return ""; }
    return std::string(buf.data(), (size_t)n);
}
int32_t Socket_NativeSendBytes(int64_t fd, const std::vector<int8_t>& data) {
    ssize_t n = ::send((int)fd, data.data(), data.size(), 0);
    if (n < 0) { setLastError("send"); return -1; }
    return (int32_t)n;
}
std::vector<int8_t> Socket_NativeRecvBytes(int64_t fd, int32_t bufsize) {
    if (bufsize <= 0) return {};
    std::vector<char> buf((size_t)bufsize);
    ssize_t n = ::recv((int)fd, buf.data(), (size_t)bufsize, 0);
    if (n < 0) { setLastError("recv"); n = 0; }
    return std::vector<int8_t>(buf.begin(), buf.begin() + n);
}
void Socket_NativeClose(int64_t fd) { if (fd >= 0) ::close((int)fd); }
void Socket_NativeSetTimeoutMs(int64_t fd, int64_t ms) {
    timeval tv{};
    tv.tv_sec = (long)(ms / 1000);
    tv.tv_usec = (long)((ms % 1000) * 1000);
    setsockopt((int)fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt((int)fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
}
void Socket_NativeSetReuseAddr(int64_t fd, bool on) {
    int v = on ? 1 : 0;
    setsockopt((int)fd, SOL_SOCKET, SO_REUSEADDR, &v, sizeof v);
}
std::string Socket_NativeGetPeerHost(int64_t fd) {
    sockaddr_in addr{};
    socklen_t len = sizeof addr;
    if (getpeername((int)fd, (sockaddr*)&addr, &len) != 0) return "";
    char buf[INET_ADDRSTRLEN] = {0};
    inet_ntop(AF_INET, &addr.sin_addr, buf, sizeof buf);
    return std::string(buf);
}
int32_t Socket_NativeGetPeerPort(int64_t fd) {
    sockaddr_in addr{};
    socklen_t len = sizeof addr;
    if (getpeername((int)fd, (sockaddr*)&addr, &len) != 0) return -1;
    return (int32_t)ntohs(addr.sin_port);
}
std::string Socket_NativeLastError() { return g_lastError; }
}
