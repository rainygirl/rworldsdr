#include "WebSocket.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#ifdef HAVE_OPENSSL
#include <openssl/ssl.h>
#endif

namespace {

const size_t kMaxMessage = 8 * 1024 * 1024;

std::string
Base64(const unsigned char* data, size_t size)
{
	static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string out;
	for (size_t i = 0; i < size; i += 3) {
		unsigned v = data[i] << 16;
		if (i + 1 < size) v |= data[i + 1] << 8;
		if (i + 2 < size) v |= data[i + 2];
		out += t[(v >> 18) & 63];
		out += t[(v >> 12) & 63];
		out += i + 1 < size ? t[(v >> 6) & 63] : '=';
		out += i + 2 < size ? t[v & 63] : '=';
	}
	return out;
}

int
ConnectTcp(const std::string& host, const std::string& port, int timeoutSec,
	std::string& error)
{
	struct addrinfo hints, *res = NULL;
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || res == NULL) {
		error = "cannot resolve " + host;
		return -1;
	}
	int fd = -1;
	for (struct addrinfo* a = res; a != NULL; a = a->ai_next) {
		fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
		if (fd < 0)
			continue;
		int flags = fcntl(fd, F_GETFL, 0);
		fcntl(fd, F_SETFL, flags | O_NONBLOCK);
		int r = connect(fd, a->ai_addr, a->ai_addrlen);
		if (r < 0 && errno == EINPROGRESS) {
			fd_set w;
			FD_ZERO(&w);
			FD_SET(fd, &w);
			struct timeval tv = { timeoutSec, 0 };
			r = select(fd + 1, NULL, &w, NULL, &tv) == 1 ? 0 : -1;
			if (r == 0) {
				int err = 0;
				socklen_t len = sizeof(err);
				getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
				if (err != 0)
					r = -1;
			}
		}
		if (r == 0) {
			fcntl(fd, F_SETFL, flags);
			int one = 1;
			setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
			break;
		}
		close(fd);
		fd = -1;
	}
	freeaddrinfo(res);
	if (fd < 0)
		error = "cannot connect to " + host;
	return fd;
}

} // namespace

WebSocket::WebSocket()
	: fFd(-1), fSsl(NULL), fCtx(NULL), fClosed(false)
{
	// a write to a connection the receiver (or Close) just ended must fail,
	// not kill the app (OpenSSL writes with plain write())
	signal(SIGPIPE, SIG_IGN);
}

WebSocket::~WebSocket()
{
	Close();
#ifdef HAVE_OPENSSL
	if (fSsl != NULL)
		SSL_free(fSsl);
	if (fCtx != NULL)
		SSL_CTX_free(fCtx);
#endif
	if (fFd >= 0)
		close(fFd);
}

bool
WebSocket::Connect(const std::string& url, std::string& error, int timeoutSec)
{
	bool tls;
	size_t p;
	if (url.compare(0, 5, "ws://") == 0) { tls = false; p = 5; }
	else if (url.compare(0, 6, "wss://") == 0) { tls = true; p = 6; }
	else { error = "bad url"; return false; }
	size_t slash = url.find('/', p);
	std::string hostPort = url.substr(p, slash == std::string::npos ? std::string::npos : slash - p);
	std::string path = slash == std::string::npos ? "/" : url.substr(slash);
	std::string host = hostPort, port = tls ? "443" : "80";
	size_t colon = hostPort.rfind(':');
	if (colon != std::string::npos && hostPort.find(']') == std::string::npos) {
		host = hostPort.substr(0, colon);
		port = hostPort.substr(colon + 1);
	}

	int fd = ConnectTcp(host, port, timeoutSec, error);
	if (fd < 0)
		return false;
	fFd = fd;
	if (fClosed) { // closed while connecting
		error = "closed";
		return false;
	}
	struct timeval tv = { timeoutSec, 0 };
	setsockopt(fFd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

	if (tls) {
#ifdef HAVE_OPENSSL
		fCtx = SSL_CTX_new(TLS_client_method());
		// Receivers are anonymous hobby servers: many have self-signed or
		// expired certificates, and the browser page accepted none of them
		// anyway. Nothing secret is sent, so the certificate is not checked.
		SSL_CTX_set_verify(fCtx, SSL_VERIFY_NONE, NULL);
		fSsl = SSL_new(fCtx);
		SSL_set_fd(fSsl, fFd);
		SSL_set_tlsext_host_name(fSsl, host.c_str());
		if (SSL_connect(fSsl) != 1) {
			error = "TLS handshake failed";
			return false;
		}
#else
		error = "wss:// needs a build with OpenSSL";
		return false;
#endif
	}

	unsigned char key[16];
	for (int i = 0; i < 16; i++)
		key[i] = rand() & 255;
	std::string request = "GET " + path + " HTTP/1.1\r\n"
		"Host: " + hostPort + "\r\n"
		"Upgrade: websocket\r\n"
		"Connection: Upgrade\r\n"
		"Sec-WebSocket-Key: " + Base64(key, 16) + "\r\n"
		"Sec-WebSocket-Version: 13\r\n"
		"Origin: " + std::string(tls ? "https://" : "http://") + hostPort + "\r\n"
		"User-Agent: RWorldSDR/1.0 (RenkuOS)\r\n"
		"\r\n";
	if (!RawWrite(request.data(), request.size())) {
		error = "cannot send handshake";
		return false;
	}
	std::string head;
	char buf[2048];
	size_t end;
	while ((end = head.find("\r\n\r\n")) == std::string::npos) {
		int n = RawRead(buf, sizeof(buf));
		if (n <= 0 || head.size() > 32768) {
			error = "no handshake reply";
			return false;
		}
		head.append(buf, n);
	}
	if (head.compare(0, 12, "HTTP/1.1 101") != 0) {
		error = "handshake refused: " + head.substr(0, head.find("\r\n"));
		return false;
	}
	fBuffer = head.substr(end + 4);
	// the reader blocks until data or Close(): no receive timeout from here on
	tv.tv_sec = 0;
	setsockopt(fFd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	return true;
}

int
WebSocket::RawRead(char* buffer, int size)
{
#ifdef HAVE_OPENSSL
	if (fSsl != NULL) {
		// An SSL object must not be read and written at the same time, so the
		// reader waits for data without the lock and only then reads under it.
		for (;;) {
			if (fClosed)
				return -1;
			{
				std::lock_guard<std::mutex> lock(fSslLock);
				if (SSL_pending(fSsl) > 0)
					return SSL_read(fSsl, buffer, size);
			}
			fd_set r;
			FD_ZERO(&r);
			FD_SET(fFd, &r);
			struct timeval tv = { 0, 200000 };
			if (select(fFd + 1, &r, NULL, NULL, &tv) == 1) {
				std::lock_guard<std::mutex> lock(fSslLock);
				return SSL_read(fSsl, buffer, size);
			}
		}
	}
#endif
	return (int)recv(fFd, buffer, size, 0);
}

bool
WebSocket::RawWrite(const char* data, size_t size)
{
	while (size > 0) {
		int n;
#ifdef HAVE_OPENSSL
		if (fSsl != NULL) {
			std::lock_guard<std::mutex> lock(fSslLock);
			n = SSL_write(fSsl, data, (int)size);
		} else
#endif
			n = (int)send(fFd, data, size, 0);
		if (n <= 0)
			return false;
		data += n;
		size -= n;
	}
	return true;
}

bool
WebSocket::ReadExact(char* out, size_t count)
{
	while (fBuffer.size() < count) {
		char buf[16384];
		int n = RawRead(buf, sizeof(buf));
		if (n <= 0)
			return false;
		fBuffer.append(buf, n);
	}
	memcpy(out, fBuffer.data(), count);
	fBuffer.erase(0, count);
	return true;
}

bool
WebSocket::Receive(int& opcode, std::string& payload)
{
	payload.clear();
	opcode = 0;
	for (;;) {
		unsigned char h[2];
		if (fClosed || !ReadExact((char*)h, 2))
			return false;
		bool fin = h[0] & 0x80;
		int op = h[0] & 15;
		uint64_t len = h[1] & 127;
		if (len == 126) {
			unsigned char e[2];
			if (!ReadExact((char*)e, 2)) return false;
			len = (e[0] << 8) | e[1];
		} else if (len == 127) {
			unsigned char e[8];
			if (!ReadExact((char*)e, 8)) return false;
			len = 0;
			for (int i = 0; i < 8; i++) len = (len << 8) | e[i];
		}
		unsigned char mask[4] = { 0, 0, 0, 0 };
		if ((h[1] & 0x80) && !ReadExact((char*)mask, 4))
			return false;
		if (len > kMaxMessage || payload.size() + len > kMaxMessage)
			return false;
		std::string data(len, '\0');
		if (len > 0 && !ReadExact(&data[0], len))
			return false;
		if (h[1] & 0x80)
			for (size_t i = 0; i < len; i++) data[i] ^= mask[i & 3];

		if (op == 8)
			return false; // close
		if (op == 9) { SendFrame(10, data); continue; } // ping -> pong
		if (op == 10) continue;
		if (op != 0) opcode = op;
		payload += data;
		if (fin)
			return true;
	}
}

bool
WebSocket::SendFrame(int opcode, const std::string& payload)
{
	std::lock_guard<std::mutex> lock(fWriteLock);
	if (fFd < 0 || fClosed)
		return false;
	std::string f;
	f += (char)(0x80 | opcode);
	size_t len = payload.size();
	if (len < 126) f += (char)(0x80 | len);
	else if (len < 65536) { f += (char)(0x80 | 126); f += (char)(len >> 8); f += (char)len; }
	else { f += (char)(0x80 | 127); for (int i = 7; i >= 0; i--) f += (char)((uint64_t)len >> (8 * i)); }
	unsigned char mask[4];
	for (int i = 0; i < 4; i++) { mask[i] = rand() & 255; f += (char)mask[i]; }
	size_t start = f.size();
	f += payload;
	for (size_t i = 0; i < len; i++) f[start + i] ^= mask[i & 3];
	return RawWrite(f.data(), f.size());
}

bool
WebSocket::SendText(const std::string& text)
{
	return SendFrame(1, text);
}

void
WebSocket::Close()
{
	if (fClosed)
		return;
	fClosed = true;
	if (fFd >= 0)
		shutdown(fFd, SHUT_RDWR); // wakes a reader blocked in recv/SSL_read
}
