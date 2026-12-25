#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

using A2Socket = SOCKET;
constexpr A2Socket kA2InvalidSocket = INVALID_SOCKET;
constexpr int32_t kA2SocketError = SOCKET_ERROR;
constexpr int32_t kA2SendFlags = 0;

constexpr int32_t kA2ErrWouldBlock = WSAEWOULDBLOCK;
constexpr int32_t kA2ErrInProgress = WSAEINPROGRESS;
constexpr int32_t kA2ErrConnReset = WSAECONNRESET;
constexpr int32_t kA2ErrTimedOut = WSAETIMEDOUT;

inline int32_t A2CloseSocket(A2Socket s) {
    return ::closesocket(s);
}

inline int32_t A2SetNonBlocking(A2Socket s, bool non_blocking) {
    u_long mode = non_blocking ? 1u : 0u;
    return ::ioctlsocket(s, FIONBIO, &mode);
}

inline void A2SetSocketTimeoutMs(A2Socket s, uint32_t ms) {
    DWORD tv = static_cast<DWORD>(ms);
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
}

inline int32_t A2LastSocketError() {
    return ::WSAGetLastError();
}

inline int32_t A2Select(A2Socket /*max_fd*/, fd_set* readfds, fd_set* writefds, fd_set* exceptfds, timeval* timeout) {
    return ::select(0, readfds, writefds, exceptfds, timeout);
}

inline int32_t A2SocketStartup() {
    WSADATA wsa = {};
    return ::WSAStartup(MAKEWORD(2, 2), &wsa);
}

inline void A2SocketCleanup() {
    ::WSACleanup();
}

inline std::string A2FormatSocketError(int32_t err) {
    char msg_buf[256] = {};
    DWORD len = ::FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,
        static_cast<DWORD>(err),
        MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US),
        msg_buf,
        sizeof(msg_buf),
        nullptr);
    if (len == 0) {
        len = ::FormatMessageA(
            FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
            nullptr,
            static_cast<DWORD>(err),
            0,
            msg_buf,
            sizeof(msg_buf),
            nullptr);
    }
    while (len > 0 && (msg_buf[len - 1] == '\r' || msg_buf[len - 1] == '\n' || msg_buf[len - 1] == ' ')) {
        msg_buf[--len] = '\0';
    }
    char out[320];
    if (len > 0) {
        std::snprintf(out, sizeof(out), "%d (%s)", err, msg_buf);
    } else {
        std::snprintf(out, sizeof(out), "%d", err);
    }
    return out;
}

#else

#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

using SOCKET = int;
using A2Socket = int;
constexpr A2Socket kA2InvalidSocket = -1;
constexpr int32_t kA2SocketError = -1;
#ifndef INVALID_SOCKET
#define INVALID_SOCKET (-1)
#endif
#ifndef SOCKET_ERROR
#define SOCKET_ERROR (-1)
#endif
#ifdef MSG_NOSIGNAL
constexpr int32_t kA2SendFlags = MSG_NOSIGNAL;
#else
constexpr int32_t kA2SendFlags = 0;
#endif

constexpr int32_t kA2ErrWouldBlock = EWOULDBLOCK;
constexpr int32_t kA2ErrInProgress = EINPROGRESS;
constexpr int32_t kA2ErrConnReset = ECONNRESET;
constexpr int32_t kA2ErrTimedOut = ETIMEDOUT;

inline int32_t A2CloseSocket(A2Socket s) {
    return ::close(s);
}

inline int32_t A2SetNonBlocking(A2Socket s, bool non_blocking) {
    int flags = ::fcntl(s, F_GETFL, 0);
    if (flags < 0) {
        return -1;
    }
    if (non_blocking) {
        flags |= O_NONBLOCK;
    } else {
        flags &= ~O_NONBLOCK;
    }
    return ::fcntl(s, F_SETFL, flags);
}

inline void A2SetSocketTimeoutMs(A2Socket s, uint32_t ms) {
    struct timeval tv {};
    tv.tv_sec = static_cast<long>(ms / 1000);
    tv.tv_usec = static_cast<long>((ms % 1000) * 1000);
    ::setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
}

inline int32_t A2LastSocketError() {
    return errno;
}

inline int32_t A2Select(A2Socket max_fd, fd_set* readfds, fd_set* writefds, fd_set* exceptfds, timeval* timeout) {
    return ::select(max_fd + 1, readfds, writefds, exceptfds, timeout);
}

inline int32_t A2SocketStartup() {
    ::signal(SIGPIPE, SIG_IGN);
    return 0;
}

inline void A2SocketCleanup() {
}

inline std::string A2FormatSocketError(int32_t err) {
    const char* msg = std::strerror(err);
    char out[320];
    if (msg != nullptr && msg[0] != '\0') {
        std::snprintf(out, sizeof(out), "%d (%s)", err, msg);
    } else {
        std::snprintf(out, sizeof(out), "%d", err);
    }
    return out;
}

#endif
