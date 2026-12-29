#pragma once
// Differenze tra i socket di Windows e quelli degli altri sistemi

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <cstddef>
#include <cstdint>

namespace Omt {

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket kNoSocket = INVALID_SOCKET;
inline void CloseSocket(Socket s)
{
	closesocket(s);
}
inline bool WouldBlock()
{
	return WSAGetLastError() == WSAEWOULDBLOCK;
}
inline int PollOne(Socket s, short events, int ms)
{
	WSAPOLLFD p = {s, events, 0};
	return WSAPoll(&p, 1, ms);
}
// Una volta per processo; Windows tiene il conto con le altre parti di OBS
inline bool StartSockets()
{
	static const bool ok = []() {
		WSADATA d;
		return WSAStartup(MAKEWORD(2, 2), &d) == 0;
	}();
	return ok;
}
#else
using Socket = int;
constexpr Socket kNoSocket = -1;
inline void CloseSocket(Socket s)
{
	::close(s);
}
inline bool WouldBlock()
{
	return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
}
inline int PollOne(Socket s, short events, int ms)
{
	pollfd p = {s, events, 0};
	return ::poll(&p, 1, ms);
}
inline bool StartSockets()
{
	return true;
}
#endif

inline void SetOption(Socket s, int level, int option, int value)
{
	setsockopt(s, level, option, reinterpret_cast<const char *>(&value), sizeof(value));
}

// Non bloccante, non ereditato dai processi avviati da OBS e senza SIGPIPE
inline void PrepareSocket(Socket s)
{
#ifdef _WIN32
	u_long one = 1;
	ioctlsocket(s, FIONBIO, &one);
	SetHandleInformation(reinterpret_cast<HANDLE>(s), HANDLE_FLAG_INHERIT, 0);
#else
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
	fcntl(s, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
	SetOption(s, SOL_SOCKET, SO_NOSIGPIPE, 1);
#endif
#endif
}

// Byte inviati, 0 se adesso non c'è posto, -1 se la connessione è chiusa
inline long SendSome(Socket s, const uint8_t *data, size_t size)
{
#ifdef MSG_NOSIGNAL
	const int flags = MSG_NOSIGNAL;
#else
	const int flags = 0;
#endif
	const int chunk = size > (1u << 20) ? (1 << 20) : (int)size;
	const long n = (long)::send(s, reinterpret_cast<const char *>(data), chunk, flags);
	if (n > 0)
		return n;
	return n < 0 && WouldBlock() ? 0 : -1;
}

// Byte ricevuti, 0 se adesso non c'è niente, -1 se la connessione è chiusa
inline long ReceiveSome(Socket s, uint8_t *data, size_t size)
{
	const long n = (long)::recv(s, reinterpret_cast<char *>(data), (int)size, 0);
	if (n > 0)
		return n;
	return n < 0 && WouldBlock() ? 0 : -1;
}

} // namespace Omt
