#ifndef WEBSDR_WEBSOCKET_H
#define WEBSDR_WEBSOCKET_H

// Minimal RFC 6455 client over POSIX sockets (ws://) and OpenSSL (wss://,
// only when built with HAVE_OPENSSL). One reader thread calls Receive();
// any thread may call SendText(); Close() from another thread unblocks the
// reader. Portable: also builds on macOS for the host test.

#include <atomic>
#include <mutex>
#include <string>

struct ssl_st;
struct ssl_ctx_st;

class WebSocket {
public:
	enum { kText = 1, kBinary = 2 };

	WebSocket();
	~WebSocket();

	// url: ws://host[:port]/path or wss://...  Blocks up to timeoutSec.
	bool Connect(const std::string& url, std::string& error, int timeoutSec = 10);
	bool SendText(const std::string& text);
	// One complete message. False when the connection is closed or broken.
	bool Receive(int& opcode, std::string& payload);
	void Close();

private:
	bool SendFrame(int opcode, const std::string& payload);
	int RawRead(char* buffer, int size);
	bool RawWrite(const char* data, size_t size);
	bool ReadExact(char* out, size_t count);

	int fFd;
	ssl_st* fSsl;
	ssl_ctx_st* fCtx;
	std::mutex fWriteLock;
	std::mutex fSslLock;
	std::string fBuffer; // bytes read past the handshake
	std::atomic<bool> fClosed;
};

#endif
