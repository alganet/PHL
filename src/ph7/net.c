/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7int.h"
#ifdef PH7_ENABLE_NET
/*
 * Cross-platform socket abstraction layer.
 * Provides a thin wrapper over POSIX sockets (Unix) and Winsock2 (Windows).
 * Guarded by PH7_ENABLE_NET so it compiles to nothing in tiny builds.
 */
#include <string.h>
#include <stdio.h>

#ifdef __WINNT__
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4201)   /* the SDK header's own nameless union */
#endif
#include <windns.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "dnsapi.lib")
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <signal.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <netinet/tcp.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <arpa/nameser.h>
#include <resolv.h>
#endif

/*
 * The `socket` context options that are a setsockopt() on a fresh socket. php
 * applies them to both halves — the one it binds and the one it connects — and
 * ignores what the platform has no name for (SO_REUSEPORT is absent on Windows,
 * where php's own code is #ifdef'd out the same way).
 */
/*
 * Stamp a port into a resolved address. php resolves the HOST and then writes
 * the port into each candidate itself, which is why the port is not a service
 * NAME here: a negative or out-of-range one simply wraps in the 16 bits the
 * wire has (php's own truncation, `-1` becoming 65535), where handing
 * getaddrinfo() the digits would make it an unresolvable address instead.
 */
static void NetStampPort(struct sockaddr *pAddr,int iPort)
{
	if( pAddr == 0 ){
		return;
	}
	if( pAddr->sa_family == AF_INET ){
		((struct sockaddr_in *)pAddr)->sin_port = htons((unsigned short)iPort);
	}else if( pAddr->sa_family == AF_INET6 ){
		((struct sockaddr_in6 *)pAddr)->sin6_port = htons((unsigned short)iPort);
	}
}
/* Defined with the address helpers further down; used by the three callers that
 * report an address to a script. */
static int NetFormatAddr(const struct sockaddr *pAddr,char *zBuf,int nBuf);
/*
 * inet_ntop() with a buffer size the platform's own prototype accepts: Winsock
 * declares the last parameter `size_t` and POSIX `socklen_t`, and /W4 /WX will
 * not take a plain int for either.
 */
static void NetInetNtop(int iFamily,const void *pSrc,char *zBuf,int nBuf)
{
#ifdef __WINNT__
	inet_ntop(iFamily,pSrc,zBuf,(size_t)nBuf);
#else
	inet_ntop(iFamily,pSrc,zBuf,(socklen_t)nBuf);
#endif
}
static void NetApplySockOpts(ph7_socket sock,const ph7_sockopts *pOpt)
{
	int on = 1;
	if( pOpt == 0 ){
		return;
	}
	if( pOpt->bReusePort ){
#ifdef SO_REUSEPORT
		setsockopt(sock,SOL_SOCKET,SO_REUSEPORT,(const char *)&on,sizeof(on));
#endif
	}
	if( pOpt->bNoDelay ){
#ifdef TCP_NODELAY
		setsockopt(sock,IPPROTO_TCP,TCP_NODELAY,(const char *)&on,sizeof(on));
#endif
	}
	if( pOpt->bBroadcast ){
		/* The one `socket` option that is a PERMISSION rather than a tuning
		 * knob: without it the OS refuses a datagram addressed to a broadcast
		 * address outright (EACCES at the connect, or at the sendto for a bound
		 * socket), so a script that asks for it and does not get it cannot tell
		 * the difference between a wrong address and an unset flag. php reads
		 * it on both halves, the bound one included. */
#ifdef SO_BROADCAST
		setsockopt(sock,SOL_SOCKET,SO_BROADCAST,(const char *)&on,sizeof(on));
#endif
	}
}
/*
 * `bindto`: the LOCAL address a client socket takes before it connects, which
 * is how a program picks the interface (or the source port) its connection goes
 * out on. It is a NUMERIC literal and never a name (see the body), and when it
 * cannot be used php warns and connects from wherever the routing table would
 * have sent it — so a failure here is reported and never fatal.
 */
static int NetBindLocal(ph7_socket sock,int iFamily,const char *zHost,int iPort,int *pErrno)
{
	struct sockaddr_in sin;
	struct sockaddr_in6 sin6;
	struct sockaddr *pAddr;
	ph7_socklen nAddr;
	int rc;
	*pErrno = 0;
	/* php reads a local address as a NUMERIC literal and nothing else — it is
	 * inet_pton(), not the resolver — so `bindto => 'localhost:0'` is an
	 * Invalid IP Address there and binds nothing. It is parsed in the family of
	 * the socket that will carry it, so the answer describes THIS candidate and
	 * not the address family net.c prefers. (php's bracketed spelling, and what
	 * it does with a local address the candidate's family cannot take, is the
	 * recorded gap names.) */
	if( iFamily == AF_INET6 ){
		memset(&sin6,0,sizeof(sin6));
		sin6.sin6_family = AF_INET6;
		sin6.sin6_port = htons((unsigned short)iPort);
		if( inet_pton(AF_INET6,zHost,&sin6.sin6_addr) != 1 ){
			return PH7_SOCKOPT_BIND_RESOLVE;
		}
		pAddr = (struct sockaddr *)&sin6;
		nAddr = (ph7_socklen)sizeof(sin6);
	}else{
		memset(&sin,0,sizeof(sin));
		sin.sin_family = AF_INET;
		sin.sin_port = htons((unsigned short)iPort);
		if( inet_pton(AF_INET,zHost,&sin.sin_addr) != 1 ){
			return PH7_SOCKOPT_BIND_RESOLVE;
		}
		pAddr = (struct sockaddr *)&sin;
		nAddr = (ph7_socklen)sizeof(sin);
	}
	rc = bind(sock,pAddr,nAddr);
	if( rc != 0 ){
		*pErrno = PH7_NetLastError();
		return PH7_SOCKOPT_BIND_REFUSED;
	}
	return 0;
}
/*
 * The OS error the last socket call reported. A Windows socket does not touch
 * errno at all, so a caller reading errno there reads whatever the last
 * unrelated CRT call left behind.
 */
PH7_PRIVATE int PH7_NetLastError(void)
{
#ifdef __WINNT__
	return WSAGetLastError();
#else
	return errno;
#endif
}
/*
 * The message php words a socket failure with. php's own POSIX build answers
 * strerror(), which is what a script comparing an $errstr against a documented
 * text expects; a Winsock code is not an errno at all, so the codes a stream
 * builtin can actually surface are worded here rather than handed to
 * strerror() (which would answer for a completely different errno) — the
 * FormatMessage() prose php's Windows build answers is its own (recorded).
 */
PH7_PRIVATE const char * PH7_NetStrError(int iErr)
{
#ifdef __WINNT__
	static const struct { int iCode; const char *zMsg; } aWsa[] = {
		{ WSAEACCES,          "Permission denied" },
		{ WSAEADDRINUSE,      "Address already in use" },
		{ WSAEADDRNOTAVAIL,   "Cannot assign requested address" },
		{ WSAEAFNOSUPPORT,    "Address family not supported by protocol" },
		{ WSAECONNABORTED,    "Software caused connection abort" },
		{ WSAECONNREFUSED,    "Connection refused" },
		{ WSAECONNRESET,      "Connection reset by peer" },
		{ WSAEHOSTUNREACH,    "No route to host" },
		{ WSAEINVAL,          "Invalid argument" },
		{ WSAEMFILE,          "Too many open files" },
		{ WSAENETDOWN,        "Network is down" },
		{ WSAENETUNREACH,     "Network is unreachable" },
		{ WSAENOTCONN,        "Transport endpoint is not connected" },
		{ WSAENOTSOCK,        "Socket operation on non-socket" },
		{ WSAEOPNOTSUPP,      "Operation not supported" },
		{ WSAEPROTONOSUPPORT, "Protocol not supported" },
		{ WSAETIMEDOUT,       "Connection timed out" },
		{ WSAEWOULDBLOCK,     "Resource temporarily unavailable" },
		{ WSAEDESTADDRREQ,    "Destination address required" },
		{ WSAEISCONN,         "Transport endpoint is already connected" },
		{ WSAEMSGSIZE,        "Message too long" },
		{ WSAENOBUFS,         "No buffer space available" },
		{ WSAENOPROTOOPT,     "Protocol not available" },
		/* A send on a socket whose write side is shut is POSIX's EPIPE, and it
		 * is the same condition — the wording follows the errno rather than the
		 * Winsock name so a script reading it reads one answer. */
		{ WSAESHUTDOWN,       "Broken pipe" }
	};
	int i;
	for( i = 0 ; i < (int)(sizeof(aWsa)/sizeof(aWsa[0])) ; i++ ){
		if( aWsa[i].iCode == iErr ){
			return aWsa[i].zMsg;
		}
	}
	return "Unknown error";
#else
	return strerror(iErr);
#endif
}
/*
 * Did the last socket call fail only because it would have WAITED? That is the
 * one failure php does not report as an error: a read answers "" or false by
 * the handle's own rules, and a write answers what it managed to send.
 */
PH7_PRIVATE int PH7_NetWouldBlock(void)
{
#ifdef __WINNT__
	int iErr = WSAGetLastError();
	return iErr == WSAEWOULDBLOCK || iErr == WSAETIMEDOUT;
#else
	return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
}
/*
 * Wait until a socket is readable (bWrite == 0) or writable, for at most
 * iTimeoutMs milliseconds (a negative timeout blocks). Answers 1 (ready),
 * 0 (the wait expired) or -1 (the wait itself failed).
 *
 * POSIX takes poll() rather than select(): a descriptor at or above
 * FD_SETSIZE cannot be put in an fd_set at all, and a long-running server is
 * exactly the program that reaches those numbers.
 */
PH7_PRIVATE int PH7_NetWait(ph7_socket sock,int bWrite,int iTimeoutMs)
{
#ifdef __WINNT__
	fd_set sSet;
	struct timeval tv,*pTv = 0;
	int rc;
	if( sock == PH7_NET_INVALID_SOCKET ){
		/* Nothing to wait on: php's own select() over a stream whose socket was
		 * never created reports it not-ready, which is an expiry and not an
		 * error. poll() would answer POLLNVAL and look like readiness. */
		return 0;
	}
	FD_ZERO(&sSet);
	FD_SET(sock,&sSet);
	if( iTimeoutMs >= 0 ){
		tv.tv_sec = iTimeoutMs / 1000;
		tv.tv_usec = (iTimeoutMs % 1000) * 1000;
		pTv = &tv;
	}
	rc = select(0,bWrite ? 0 : &sSet,bWrite ? &sSet : 0,0,pTv);
	return rc < 0 ? -1 : (rc > 0 ? 1 : 0);
#else
	struct pollfd sPoll;
	int rc;
	if( sock == PH7_NET_INVALID_SOCKET ){
		/* See above: nothing to wait on is an expiry, and poll() would answer
		 * POLLNVAL for it, which looks like readiness. */
		return 0;
	}
	sPoll.fd = sock;
	sPoll.events = (short)(bWrite ? POLLOUT : POLLIN);
	sPoll.revents = 0;
	for(;;){
		rc = poll(&sPoll,1,iTimeoutMs);
		if( rc < 0 && errno == EINTR ){
			/* A signal is not an answer to the question that was asked. */
			continue;
		}
		break;
	}
	return rc < 0 ? -1 : (rc > 0 ? 1 : 0);
#endif
}

/*
 * Initialize the networking subsystem.
 * On Windows, calls WSAStartup(). On Unix, ignores SIGPIPE.
 * Returns PH7_OK on success.
 */
PH7_PRIVATE int PH7_NetInit(void)
{
#ifdef __WINNT__
	WSADATA wsaData;
	if( WSAStartup(MAKEWORD(2,2), &wsaData) != 0 ){
		return PH7_IO_ERR;
	}
#else
	signal(SIGPIPE, SIG_IGN);
#endif
	return PH7_OK;
}
/*
 * Start the networking subsystem the first time a socket is opened.
 *
 * PH7_NetInit() used to be called by the `-S` server and by nothing else, so
 * every socket a SCRIPT opened ran with the subsystem unstarted: on Windows
 * that is `WSANOTINITIALISED` from the very first call — fsockopen() could
 * never connect at all — and on POSIX it left SIGPIPE at its default, so
 * writing to a socket whose peer had closed KILLED the process (exit 141)
 * where php answers false. Both are invisible from a POSIX-only reading of a
 * program that never loses a peer.
 */
PH7_PRIVATE int PH7_NetEnsureInit(void)
{
	static int bReady = 0;
	if( bReady ){
		return PH7_OK;
	}
	if( PH7_NetInit() != PH7_OK ){
		return PH7_IO_ERR;
	}
	bReady = 1;
	return PH7_OK;
}
/*
 * Cleanup the networking subsystem.
 */
PH7_PRIVATE void PH7_NetCleanup(void)
{
#ifdef __WINNT__
	WSACleanup();
#endif
}
/*
 * Bind a socket to the given host and port, and — for a stream socket that is
 * going to serve — listen on it. `stream_socket_server()` is the caller that
 * needs the two apart: php's STREAM_SERVER_LISTEN is a separate flag, and a
 * datagram socket is bound WITHOUT ever listening. (A server asked for neither
 * BIND nor LISTEN never reaches here at all — php creates no socket for it.)
 *
 * *pErrno receives the OS error and *pzErr its message, which is what the
 * builtin reports through its by-ref out-params and its warning.
 * Returns the socket, or PH7_NET_INVALID_SOCKET.
 */
PH7_PRIVATE ph7_socket PH7_NetBind(const char *zHost, int iPort, int bDgram, int bListen,
	int iBacklog, const ph7_sockopts *pOpt, int *pErrno, const char **pzErr)
{
	struct addrinfo hints, *res = 0, *rp;
	ph7_socket sock = PH7_NET_INVALID_SOCKET;
	int on = 1, iLastErr = 0;
	int iType = bDgram ? SOCK_DGRAM : SOCK_STREAM;
	if( pErrno ){ *pErrno = 0; }
	if( pzErr ){ *pzErr = ""; }
	if( PH7_NetEnsureInit() != PH7_OK ){
		if( pzErr ){ *pzErr = "Unable to start the networking subsystem"; }
		return PH7_NET_INVALID_SOCKET;
	}
	/* php RESOLVES the address it is asked to bind, family and all, and binds
	 * the first candidate that takes -- which is what makes `[::1]:0` an
	 * AF_INET6 listener and `0.0.0.0:0` an AF_INET one. This used to build a
	 * sockaddr_in by hand with three special cases in front of it, so every
	 * IPv6 address a script could write was refused by the resolver. */
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = iType;
	hints.ai_flags = AI_PASSIVE;
	if( getaddrinfo((zHost && zHost[0]) ? zHost : 0, 0, &hints, &res) != 0 || res == 0 ){
		/* Nothing is open yet: the socket is created below. */
		if( pErrno ){ *pErrno = PH7_NET_ERR_RESOLVE; }
		if( pzErr ){ *pzErr = 0; }
		return PH7_NET_INVALID_SOCKET;
	}
	if( pOpt && pOpt->iBacklog > 0 ){
		/* php's `backlog` context option: how many completed connections the OS
		 * may queue before the accept loop gets to them. */
		iBacklog = pOpt->iBacklog;
	}
	for( rp = res ; rp != 0 ; rp = rp->ai_next ){
		sock = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
		if( sock == PH7_NET_INVALID_SOCKET ){
			iLastErr = PH7_NetLastError();
			continue;
		}
		NetStampPort(rp->ai_addr, iPort);
		setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (const char *)&on, sizeof(on));
		NetApplySockOpts(sock, pOpt);
		if( rp->ai_family == AF_INET6 && pOpt && pOpt->bV6Only ){
#ifdef IPV6_V6ONLY
			/* php's `ipv6_v6only` context option, which had no consumer at all
			 * while nothing here could open an AF_INET6 socket. */
			setsockopt(sock, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&on, sizeof(on));
#endif
		}
		if( bind(sock, rp->ai_addr, (ph7_socklen)rp->ai_addrlen) == 0
		 && (!bListen || bDgram || listen(sock, iBacklog) == 0) ){
			freeaddrinfo(res);
			return sock;
		}
		/* Read the error BEFORE closing the socket: close() is a call of its
		 * own and overwrites what the failure left behind. */
		iLastErr = PH7_NetLastError();
		PH7_NetClose(sock);
		sock = PH7_NET_INVALID_SOCKET;
	}
	freeaddrinfo(res);
	if( pErrno ){ *pErrno = iLastErr; }
	if( pzErr ){ *pzErr = PH7_NetStrError(iLastErr); }
	return PH7_NET_INVALID_SOCKET;
}
/*
 * Create a TCP listening socket bound to the given host and port.
 * Returns the socket descriptor, or PH7_NET_INVALID_SOCKET on error.
 */
PH7_PRIVATE ph7_socket PH7_NetListen(const char *zHost, int iPort, int iBacklog)
{
	return PH7_NetBind(zHost, iPort, 0, 1, iBacklog, 0, 0, 0);
}
/*
 * The host's own name. Winsock's gethostname() wants the library started,
 * which PH7_NetInit() has already done for any build that reaches here; on
 * POSIX it is the plain unistd call. The buffer is left EMPTY and the OS code
 * reported when the call fails, which is what php's warning names.
 */
PH7_PRIVATE int PH7_NetHostName(char *zBuf, int nBuf, int *pErrno)
{
	if( zBuf == 0 || nBuf < 2 ){
		return -1;
	}
	zBuf[0] = 0;
	if( gethostname(zBuf, (size_t)(nBuf - 1)) != 0 ){
		if( pErrno ){ *pErrno = PH7_NetLastError(); }
		zBuf[0] = 0;
		return -1;
	}
	/* A name too long for the buffer is truncated rather than terminated on
	 * some platforms; make the answer a C string either way. */
	zBuf[nBuf-1] = 0;
	return PH7_OK;
}
/*
 * The local (bPeer == 0) or the peer address of a socket, formatted the way
 * php's stream_socket_get_name() answers it: "ip:port". Returns PH7_OK, or -1
 * for a socket that has no such name (an unbound one, or the peer of a socket
 * that is not connected) — which is php's `false`.
 */
PH7_PRIVATE int PH7_NetSockName(ph7_socket sock, int bPeer, char *zBuf, int nBuf)
{
	struct sockaddr_storage addr;
	ph7_socklen nLen = (ph7_socklen)sizeof(addr);
	if( zBuf == 0 || nBuf < 2 ){
		return -1;
	}
	zBuf[0] = 0;
	memset(&addr, 0, sizeof(addr));
	if( (bPeer ? getpeername(sock, (struct sockaddr *)&addr, &nLen)
	           : getsockname(sock, (struct sockaddr *)&addr, &nLen)) != 0 ){
		return -1;
	}
	/* A sockaddr_in is too small to hold the answer for an IPv6 socket -- the
	 * OS truncates into whatever it is given -- so the buffer is the storage
	 * union. A socketpair has no address of any kind, and php answers false for
	 * one rather than inventing a name for it. */
	return NetFormatAddr((struct sockaddr *)&addr, zBuf, nBuf) ? PH7_OK : -1;
}
/*
 * accept() bounded by a timeout in milliseconds (a negative one blocks). The
 * peer's address is written to zPeer when it fits, which is php's by-ref
 * $peer_name out-param. *pbTimedOut tells a wait that EXPIRED — php's own
 * "Accept failed: Connection timed out" — from a call that failed.
 */
PH7_PRIVATE ph7_socket PH7_NetAcceptTimed(ph7_socket listenSock, int iTimeoutMs, int *pbTimedOut,
	char *zPeer, int nPeer)
{
	struct sockaddr_storage addr;
	ph7_socklen nLen = (ph7_socklen)sizeof(addr);
	ph7_socket sock;
	if( pbTimedOut ){ *pbTimedOut = 0; }
	if( zPeer && nPeer > 0 ){ zPeer[0] = 0; }
	if( iTimeoutMs >= 0 ){
		int rc = PH7_NetWait(listenSock, 0, iTimeoutMs);
		if( rc == 0 ){
			if( pbTimedOut ){ *pbTimedOut = 1; }
			return PH7_NET_INVALID_SOCKET;
		}
		if( rc < 0 ){
			return PH7_NET_INVALID_SOCKET;
		}
	}
	memset(&addr, 0, sizeof(addr));
	sock = accept(listenSock, (struct sockaddr *)&addr, &nLen);
	if( sock == PH7_NET_INVALID_SOCKET ){
		return PH7_NET_INVALID_SOCKET;
	}
	if( zPeer && nPeer > 0 ){
		NetFormatAddr((struct sockaddr *)&addr, zPeer, nPeer);
	}
	return sock;
}
/*
 * Did the connect() merely START? php's asynchronous dial puts the socket in
 * non-blocking mode first, and the "not finished yet" code IS the success it
 * reports back to the script.
 */
static int NetConnectInProgress(void)
{
#ifdef __WINNT__
	int iErr = WSAGetLastError();
	return iErr == WSAEWOULDBLOCK || iErr == WSAEINPROGRESS || iErr == WSAEALREADY;
#else
	return errno == EINPROGRESS || errno == EINTR || errno == EALREADY;
#endif
}
/*
 * Connect a socket to the given host and port (blocking unless bAsync; the
 * caller sets a timeout with PH7_NetSetTimeout afterwards). *pErrno receives
 * the OS error code and *pzErr a static description on failure, matching what
 * fsockopen() reports through its by-ref out-params.
 * Returns the connected socket, or PH7_NET_INVALID_SOCKET on error.
 */
PH7_PRIVATE ph7_socket PH7_NetConnect(const char *zHost, int iPort, int iTimeoutMs,
	int bDgram, int bAsync, ph7_sockopts *pOpt, int *pErrno, const char **pzErr)
{
	struct addrinfo hints, *res = 0, *rp;
	ph7_socket sock = PH7_NET_INVALID_SOCKET;
	int iLastErr = 0;
	if( pErrno ){ *pErrno = 0; }
	if( pzErr ){ *pzErr = ""; }
	if( PH7_NetEnsureInit() != PH7_OK ){
		if( pErrno ){ *pErrno = -1; }
		if( pzErr ){ *pzErr = "Unable to start the networking subsystem"; }
		return PH7_NET_INVALID_SOCKET;
	}
	if( zHost == 0 || zHost[0] == 0 ){
		/* An address whose host half is empty (`tcp://:9`, `[]:9`, an
		 * fsockopen() with no hostname) is a NAME php hands to the resolver
		 * like any other, and the resolver is what refuses it -- twice, in the
		 * two sentences the caller composes. This used to answer a message of
		 * PHL's own, "Empty host" with an errno of -1, that no php prints; the
		 * BIND half has always reported the resolver's. */
		if( pErrno ){ *pErrno = PH7_NET_ERR_RESOLVE; }
		if( pzErr ){ *pzErr = 0; }
		return PH7_NET_INVALID_SOCKET;
	}
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = bDgram ? SOCK_DGRAM : SOCK_STREAM;
	if( getaddrinfo(zHost, 0, &hints, &res) != 0 || res == 0 ){
		/* php words the HOST into this one and reports no OS code for it; the
		 * caller composes it, since only it has the name to interpolate. */
		if( pErrno ){ *pErrno = PH7_NET_ERR_RESOLVE; }
		if( pzErr ){ *pzErr = 0; }
		return PH7_NET_INVALID_SOCKET;
	}
	for( rp = res ; rp != 0 ; rp = rp->ai_next ){
		sock = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
		if( sock == PH7_NET_INVALID_SOCKET ){
			iLastErr = PH7_NetLastError();
			continue;
		}
		NetStampPort(rp->ai_addr, iPort);
		NetApplySockOpts(sock, pOpt);
		if( pOpt ){
			/* Per CANDIDATE: the failure that gets reported belongs to the socket
			 * that ends up carrying the connection, not to one abandoned earlier.
			 * php connects anyway when the local bind cannot be made; the caller
			 * words the warning, since only it knows the function name. */
			pOpt->iBindErr = 0;
			pOpt->iBindErrno = 0;
			if( pOpt->zBindHost ){
				pOpt->iBindErr = NetBindLocal(sock, rp->ai_family, pOpt->zBindHost,
					pOpt->iBindPort, &pOpt->iBindErrno);
			}
		}
		if( iTimeoutMs > 0 ){
			/* the connect() itself stays blocking; the timeout bounds the
			 * subsequent recv/send (php applies it to both — recorded) */
			PH7_NetSetTimeout(sock, iTimeoutMs);
		}
		if( bAsync ){
			/* php's STREAM_CLIENT_ASYNC_CONNECT: the socket is put in
			 * non-blocking mode, connect() is ISSUED, and "in progress" is the
			 * answer the caller gets -- so a dial to a port nothing is
			 * listening on hands the script a working RESOURCE and reports the
			 * refusal later, at the first write. php then puts the socket back
			 * in blocking mode, which is why the handle reports `blocked`. */
			int rcA;
			PH7_NetSetBlocking(sock, 0);
			rcA = connect(sock, rp->ai_addr, (ph7_socklen)rp->ai_addrlen);
			if( rcA == 0 || NetConnectInProgress() ){
				PH7_NetSetBlocking(sock, 1);
				freeaddrinfo(res);
				return sock;
			}
			iLastErr = PH7_NetLastError();
			PH7_NetClose(sock);
			sock = PH7_NET_INVALID_SOCKET;
			continue;
		}
		if( connect(sock, rp->ai_addr, (ph7_socklen)rp->ai_addrlen) == 0 ){
			freeaddrinfo(res);
			return sock;
		}
		/* Read the code BEFORE closing: close() is a call of its own. php keeps
		 * the LAST candidate's, which is what a script reads back from
		 * $errno/$errstr -- this used to answer a hardcoded ECONNREFUSED for
		 * every failure, so a broadcast address refused for want of
		 * SO_BROADCAST, an unreachable network and a refused port were one
		 * answer. */
		iLastErr = PH7_NetLastError();
		PH7_NetClose(sock);
		sock = PH7_NET_INVALID_SOCKET;
	}
	freeaddrinfo(res);
	if( iLastErr == 0 ){
		iLastErr = 111; /* nothing was even tried: php's own default reason */
	}
	if( pErrno ){ *pErrno = iLastErr; }
	if( pzErr ){ *pzErr = PH7_NetStrError(iLastErr); }
	return PH7_NET_INVALID_SOCKET;
}
/*
 * Accept an incoming connection on a listening socket.
 * If pAddr and pAddrLen are non-NULL, the client address is stored there.
 * Returns the client socket, or PH7_NET_INVALID_SOCKET on error.
 */
PH7_PRIVATE ph7_socket PH7_NetAccept(ph7_socket listenSock, struct sockaddr *pAddr, ph7_socklen *pAddrLen)
{
	return accept(listenSock, pAddr, pAddrLen);
}
/*
 * Receive data from a socket.
 * Returns the number of bytes received, or -1 on error.
 */
PH7_PRIVATE int PH7_NetRecv(ph7_socket sock, void *pBuf, int nLen, int flags)
{
	return (int)recv(sock, (char *)pBuf, nLen, flags);
}
/*
 * Send data on a socket.
 * Returns the number of bytes sent, or -1 on error.
 */
PH7_PRIVATE int PH7_NetSend(ph7_socket sock, const void *pBuf, int nLen, int flags)
{
	return (int)send(sock, (const char *)pBuf, nLen, flags);
}
/*
 * Send all data on a socket, retrying on partial writes.
 * Returns PH7_OK on success, PH7_IO_ERR on error.
 */
PH7_PRIVATE int PH7_NetSendAll(ph7_socket sock, const void *pBuf, int nLen)
{
	const char *zBuf = (const char *)pBuf;
	int nSent;
	while( nLen > 0 ){
		nSent = (int)send(sock, zBuf, nLen, 0);
		if( nSent <= 0 ){
			return PH7_IO_ERR;
		}
		zBuf += nSent;
		nLen -= nSent;
	}
	return PH7_OK;
}
/*
 * Close a socket.
 */
PH7_PRIVATE void PH7_NetClose(ph7_socket sock)
{
	if( sock == PH7_NET_INVALID_SOCKET ){
		return;
	}
#ifdef __WINNT__
	closesocket(sock);
#else
	close(sock);
#endif
}
/*
 * Set a receive timeout on a socket (in milliseconds).
 */
PH7_PRIVATE void PH7_NetSetTimeout(ph7_socket sock, int iMilliseconds)
{
#ifdef __WINNT__
	DWORD tv = (DWORD)iMilliseconds;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
#else
	struct timeval tv;
	tv.tv_sec = iMilliseconds / 1000;
	tv.tv_usec = (iMilliseconds % 1000) * 1000;
	setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const void *)&tv, sizeof(tv));
#endif
}
/*
 * Set BOTH the receive and the send timeout, which is what php's
 * stream_set_timeout() means by "the timeout of this stream". A zero pair
 * means "no timeout" to the OS, and that is php's answer for it too.
 */
PH7_PRIVATE void PH7_NetSetRwTimeout(ph7_socket sock, ph7_int64 iSeconds, ph7_int64 iMicroseconds)
{
	/* Carry the microseconds over: the OS rejects a tv_usec of 1000000 or more
	 * outright (EINVAL), so `stream_set_timeout($s, 0, 1500000)` used to set
	 * NOTHING and leave the read unbounded while answering true. */
	if( iMicroseconds >= 1000000 ){
		iSeconds += iMicroseconds / 1000000;
		iMicroseconds %= 1000000;
	}
	if( iSeconds == 0 && iMicroseconds == 0 ){
		/* php's zero timeout means "do not wait", where a zero timeval means
		 * "wait forever" to the OS: the smallest one it can express is what
		 * carries that intent. */
		iMicroseconds = 1;
	}
	if( iSeconds > 4000000 ){
		/* Beyond any real deadline, and past what a millisecond DWORD holds. */
		iSeconds = 4000000;
	}
#ifdef __WINNT__
	{
		DWORD tv = (DWORD)(iSeconds * 1000 + iMicroseconds / 1000);
		if( tv == 0 ){
			tv = 1; /* a Windows zero is "block forever" too */
		}
		setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
		setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
	}
#else
	{
		struct timeval tv;
		tv.tv_sec = (time_t)iSeconds;
		tv.tv_usec = (suseconds_t)iMicroseconds;
		setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const void *)&tv, sizeof(tv));
		setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (const void *)&tv, sizeof(tv));
	}
#endif
}
/*
 * Turn a socket's blocking mode on or off. On Windows a socket is not an fd,
 * so the fcntl() route the rest of the stream family takes cannot reach it.
 */
PH7_PRIVATE void PH7_NetSetBlocking(ph7_socket sock, int bBlocking)
{
#ifdef __WINNT__
	u_long iMode = bBlocking ? 0 : 1;
	ioctlsocket(sock, FIONBIO, &iMode);
#else
	int iFlags = fcntl(sock, F_GETFL, 0);
	if( iFlags < 0 ){
		return;
	}
	if( bBlocking ){
		iFlags &= ~O_NONBLOCK;
	}else{
		iFlags |= O_NONBLOCK;
	}
	fcntl(sock, F_SETFL, iFlags);
#endif
}
/*
 * Extract a human-readable IP address string from a sockaddr.
 * Writes at most nBufLen bytes (including NUL) to zBuf.
 */
PH7_PRIVATE void PH7_NetAddrToString(const struct sockaddr *pAddr, char *zBuf, int nBufLen)
{
	if( nBufLen > 0 ){
		zBuf[0] = 0;
	}
	if( pAddr == 0 || nBufLen < 2 ){
		return;
	}
	if( pAddr->sa_family == AF_INET ){
		const struct sockaddr_in *pIn = (const struct sockaddr_in *)pAddr;
		NetInetNtop(AF_INET, (const void *)&pIn->sin_addr, zBuf, nBufLen);
		return;
	}
	if( pAddr->sa_family == AF_INET6 ){
		const struct sockaddr_in6 *pIn6 = (const struct sockaddr_in6 *)pAddr;
		NetInetNtop(AF_INET6, (const void *)&pIn6->sin6_addr, zBuf, nBufLen);
		return;
	}
	/* A socketpair, or anything else with no address of its own. */
}
/*
 * Extract the port number from a sockaddr (in host byte order).
 */
PH7_PRIVATE int PH7_NetAddrPort(const struct sockaddr *pAddr)
{
	if( pAddr == 0 ){
		return 0;
	}
	if( pAddr->sa_family == AF_INET ){
		return (int)ntohs(((const struct sockaddr_in *)pAddr)->sin_port);
	}
	if( pAddr->sa_family == AF_INET6 ){
		return (int)ntohs(((const struct sockaddr_in6 *)pAddr)->sin6_port);
	}
	return 0;
}
/*
 * One sockaddr as php's stream_socket_get_name() spells it: `ip:port` for IPv4
 * and `[ip]:port` for IPv6 -- the BRACKETED form, which is the same spelling
 * every address argument in the family reads back. Answers 0 when the address
 * has no name at all (a socketpair), which is php's `false`.
 */
static int NetFormatAddr(const struct sockaddr *pAddr, char *zBuf, int nBuf)
{
	char zIp[80];
	int n;
	if( zBuf == 0 || nBuf < 2 ){
		return 0;
	}
	zBuf[0] = 0;
	PH7_NetAddrToString(pAddr, zIp, (int)sizeof(zIp));
	if( zIp[0] == 0 ){
		return 0;
	}
	n = pAddr->sa_family == AF_INET6
		? snprintf(zBuf, (size_t)nBuf, "[%s]:%d", zIp, PH7_NetAddrPort(pAddr))
		: snprintf(zBuf, (size_t)nBuf, "%s:%d", zIp, PH7_NetAddrPort(pAddr));
	if( n <= 0 || n >= nBuf ){
		zBuf[0] = 0;
		return 0;
	}
	return 1;
}

/*
 * The PLATFORM numbers php's socket constants carry, which is why they cannot
 * be written down in a header: `STREAM_PF_INET6` is 10 on Linux, 23 on Windows
 * and 30 on the BSDs, and a program that hands one of them to
 * stream_socket_pair() is handing the OS its own value.
 */
PH7_PRIVATE ph7_int64 PH7_NetSocketConst(int iWhich)
{
	switch( iWhich ){
	case PH7_NETC_PF_INET:      return AF_INET;
	case PH7_NETC_PF_INET6:     return AF_INET6;
	case PH7_NETC_PF_UNIX:      return AF_UNIX;
	case PH7_NETC_SOCK_STREAM:  return SOCK_STREAM;
	case PH7_NETC_SOCK_DGRAM:   return SOCK_DGRAM;
	case PH7_NETC_SOCK_RAW:     return SOCK_RAW;
	case PH7_NETC_SOCK_SEQPACKET: return SOCK_SEQPACKET;
	case PH7_NETC_SOCK_RDM:     return SOCK_RDM;
	case PH7_NETC_IPPROTO_IP:   return IPPROTO_IP;
	case PH7_NETC_IPPROTO_TCP:  return IPPROTO_TCP;
	case PH7_NETC_IPPROTO_UDP:  return IPPROTO_UDP;
	case PH7_NETC_IPPROTO_ICMP: return IPPROTO_ICMP;
	case PH7_NETC_IPPROTO_RAW:  return IPPROTO_RAW;
	default: break;
	}
	return 0;
}
/*
 * shutdown(), which is how a program says "I am done SENDING" without closing
 * the handle it still wants to read — the half-close every line protocol ends
 * with. php's three modes are 0/1/2 in its own numbering.
 */
PH7_PRIVATE int PH7_NetShutdown(ph7_socket sock,int iHow)
{
	int iSys;
	/* Winsock spells the three SD_RECEIVE/SD_SEND/SD_BOTH, with the same
	 * numbers; POSIX spells them SHUT_*. */
#ifdef __WINNT__
	switch( iHow ){
	case 0:  iSys = SD_RECEIVE; break;
	case 1:  iSys = SD_SEND; break;
	default: iSys = SD_BOTH; break;
	}
#else
	switch( iHow ){
	case 0:  iSys = SHUT_RD; break;
	case 1:  iSys = SHUT_WR; break;
	default: iSys = SHUT_RDWR; break;
	}
#endif
	return shutdown(sock,iSys) == 0 ? PH7_OK : -1;
}
/*
 * Is there anything left on this socket to hand over? Asked of a socket whose
 * READ side has just been shut down, where a recv() cannot block: php answers
 * feof() for a socket by probing it, so a half-close with bytes still queued is
 * NOT an end of file and one with nothing queued is.
 */
PH7_PRIVATE int PH7_NetAtEnd(ph7_socket sock)
{
	char c;
	return recv(sock,&c,1,MSG_PEEK) <= 0 ? 1 : 0;
}
/*
 * php's feof() for a SOCKET is not a latch on a read that already happened: it
 * is a liveness probe run at the moment the question is asked (zend's
 * PHP_STREAM_OPTION_CHECK_LIVENESS). Poll the descriptor for readability with a
 * zero timeout and, only if something IS there, peek one byte: a peek that
 * comes back with data means the stream is alive, and one that comes back with
 * nothing (or with an error that is not "would have waited") means the far end
 * is gone. Everything else -- a listening socket with no connection queued, a
 * bound datagram socket with no datagram -- is not readable and therefore not
 * an end of file.
 *
 * The three answers this changes are all sockets nothing has read from yet: a
 * bound-but-not-listening one, a connected one whose peer has departed, and a
 * socketpair whose other end was closed. php reports EOF for all three before a
 * single read; PHL reported false until a read came back empty, so a
 * `while (!feof($sock))` loop written php's way ran one turn too many.
 */
PH7_PRIVATE int PH7_NetIsAlive(ph7_socket sock)
{
	char c;
	if( sock == PH7_NET_INVALID_SOCKET ){
		return 0;
	}
	if( PH7_NetWait(sock,0,0) <= 0 ){
		/* Not readable, or the wait itself failed: neither is evidence of an
		 * end, and php only looks further when the poll says there is
		 * something to look at. */
		return 1;
	}
#ifndef __WINNT__
	errno = 0; /* so a STALE EAGAIN cannot answer for this call's recv() */
#endif
	if( recv(sock,&c,1,MSG_PEEK) > 0 ){
		return 1;
	}
	return PH7_NetWouldBlock() ? 1 : 0;
}
/* php's STREAM_OOB/STREAM_PEEK are php's own bits, not the OS's. */
static int NetMsgFlags(int iFlags)
{
	int iOut = 0;
	if( iFlags & PH7_STREAM_OOB ){
		iOut |= MSG_OOB;
	}
	if( iFlags & PH7_STREAM_PEEK ){
		iOut |= MSG_PEEK;
	}
	return iOut;
}
/*
 * Receive straight from the socket, with the sender's address when the datagram
 * carries one. This deliberately does NOT go through the handle's read buffer:
 * php's own recvfrom() asks the SOCKET, which is why it blocks on a handle whose
 * buffer still holds bytes.
 */
PH7_PRIVATE int PH7_NetRecvFrom(ph7_socket sock,void *pBuf,int nLen,int iFlags,char *zAddr,int nAddr)
{
	struct sockaddr_storage sFrom;
	ph7_socklen nFrom = (ph7_socklen)sizeof(sFrom);
	int n;
	if( zAddr && nAddr > 0 ){
		zAddr[0] = 0;
	}
	memset(&sFrom,0,sizeof(sFrom));
	n = (int)recvfrom(sock,(char *)pBuf,nLen,NetMsgFlags(iFlags),(struct sockaddr *)&sFrom,&nFrom);
#ifdef __WINNT__
	if( n < 0 && WSAGetLastError() == WSAEMSGSIZE ){
		/* A datagram LONGER than the buffer is a truncated read on POSIX and a
		 * failed call on Winsock -- which fills the buffer anyway and reports
		 * WSAEMSGSIZE for the part it dropped. php hands the truncated bytes
		 * back on both, so the two answer the same `wor` for a three-byte read
		 * of `world`; without this the whole datagram was lost to a false. */
		n = nLen;
	}
#endif
	if( n >= 0 && zAddr && nAddr > 0 ){
		NetFormatAddr((struct sockaddr *)&sFrom,zAddr,nAddr);
	}
	return n;
}
/*
 * Send straight to the socket, to a named address when one is given. A
 * connected socket takes the address too — php passes it to sendto() and lets
 * the OS decide, which for a connected TCP socket means it is simply sent.
 */
PH7_PRIVATE int PH7_NetSendTo(ph7_socket sock,const void *pBuf,int nLen,int iFlags,
	const char *zHost,int iPort,int *pErrno)
{
	struct sockaddr_storage sTo;
	ph7_socklen nTo;
	if( pErrno ){ *pErrno = 0; }
	if( zHost == 0 ){
		/* No $address at all: php's plain send() to whatever the socket is
		 * connected to. An EMPTY host is not this case -- it is a name the
		 * resolver refuses, which is what php answers for `stream_socket_sendto
		 * ($s, $d, 0, ':53')`. */
		return (int)send(sock,(const char *)pBuf,nLen,NetMsgFlags(iFlags));
	}
	memset(&sTo,0,sizeof(sTo));
	{
		/* php's own ladder: a NUMERIC literal is used as written -- in either
		 * family -- and only a name goes to the resolver. The family that comes
		 * back is the one sendto() is handed, so an IPv6 target on an IPv4
		 * socket is the OS's own refusal rather than a silent send elsewhere. */
		struct sockaddr_in *pIn = (struct sockaddr_in *)&sTo;
		struct sockaddr_in6 *pIn6 = (struct sockaddr_in6 *)&sTo;
		if( inet_pton(AF_INET,zHost,(void *)&pIn->sin_addr) == 1 ){
			pIn->sin_family = AF_INET;
			pIn->sin_port = htons((unsigned short)iPort);
			nTo = (ph7_socklen)sizeof(*pIn);
		}else if( inet_pton(AF_INET6,zHost,(void *)&pIn6->sin6_addr) == 1 ){
			pIn6->sin6_family = AF_INET6;
			pIn6->sin6_port = htons((unsigned short)iPort);
			nTo = (ph7_socklen)sizeof(*pIn6);
		}else{
			struct addrinfo hints,*res;
			memset(&hints,0,sizeof(hints));
			hints.ai_family = AF_UNSPEC;
			hints.ai_socktype = SOCK_DGRAM;
			if( zHost[0] == 0 || getaddrinfo(zHost,0,&hints,&res) != 0 || res == 0 ){
				/* Nothing was sent, and the caller says so in php's own three
				 * voices — which is a different answer from a send that failed. */
				if( pErrno ){ *pErrno = PH7_NET_ERR_RESOLVE; }
				return -1;
			}
			memcpy(&sTo,res->ai_addr,(size_t)res->ai_addrlen);
			nTo = (ph7_socklen)res->ai_addrlen;
			NetStampPort((struct sockaddr *)&sTo,iPort);
			freeaddrinfo(res);
		}
	}
	return (int)sendto(sock,(const char *)pBuf,nLen,NetMsgFlags(iFlags),
		(struct sockaddr *)&sTo,nTo);
}
/*
 * A connected PAIR of sockets, which is what a program hands a child process (or
 * a test double) as a two-way pipe. POSIX has the call; Windows does not, and
 * php builds the pair over the loopback there — a listener nobody else can
 * reach, one connect, one accept, and a check that the socket that arrived is
 * the one that was dialled.
 */
PH7_PRIVATE int PH7_NetSocketPair(int iDomain,int iType,int iProtocol,ph7_socket *aOut,int *pErrno)
{
	if( pErrno ){ *pErrno = 0; }
	aOut[0] = aOut[1] = PH7_NET_INVALID_SOCKET;
	if( PH7_NetEnsureInit() != PH7_OK ){
		return -1;
	}
#ifndef __WINNT__
	{
		int aFd[2];
		if( socketpair(iDomain,iType,iProtocol,aFd) != 0 ){
			if( pErrno ){ *pErrno = PH7_NetLastError(); }
			return -1;
		}
		aOut[0] = aFd[0];
		aOut[1] = aFd[1];
		return PH7_OK;
	}
#else
	{
		ph7_socket listener,client,server;
		struct sockaddr_in addr,peer,self;
		ph7_socklen nAddr;
		SXUNUSED(iProtocol);
		if( iDomain != AF_INET || iType != SOCK_STREAM ){
			/* php's own Windows emulation covers exactly this pair, and answers
			 * "protocol not available" for anything else — the mirror image of
			 * POSIX, where AF_UNIX is the one that works. */
			if( pErrno ){ *pErrno = WSAENOPROTOOPT; }
			return -1;
		}
		listener = PH7_NetBind("127.0.0.1",0,0,1,1,0,pErrno,0);
		if( listener == PH7_NET_INVALID_SOCKET ){
			return -1;
		}
		nAddr = (ph7_socklen)sizeof(addr);
		memset(&addr,0,sizeof(addr));
		if( getsockname(listener,(struct sockaddr *)&addr,&nAddr) != 0 ){
			if( pErrno ){ *pErrno = PH7_NetLastError(); }
			PH7_NetClose(listener);
			return -1;
		}
		client = socket(AF_INET,SOCK_STREAM,0);
		if( client == PH7_NET_INVALID_SOCKET
		 || connect(client,(struct sockaddr *)&addr,(ph7_socklen)sizeof(addr)) != 0 ){
			if( pErrno ){ *pErrno = PH7_NetLastError(); }
			PH7_NetClose(client);
			PH7_NetClose(listener);
			return -1;
		}
		nAddr = (ph7_socklen)sizeof(peer);
		memset(&peer,0,sizeof(peer));
		server = accept(listener,(struct sockaddr *)&peer,&nAddr);
		PH7_NetClose(listener);
		if( server == PH7_NET_INVALID_SOCKET ){
			if( pErrno ){ *pErrno = PH7_NetLastError(); }
			PH7_NetClose(client);
			return -1;
		}
		/* The connection that arrived must be the one that was made: another
		 * process could have reached the same listener first. */
		nAddr = (ph7_socklen)sizeof(self);
		memset(&self,0,sizeof(self));
		if( getsockname(client,(struct sockaddr *)&self,&nAddr) != 0
		 || self.sin_port != peer.sin_port
		 || self.sin_addr.s_addr != peer.sin_addr.s_addr ){
			if( pErrno ){ *pErrno = WSAECONNABORTED; }
			PH7_NetClose(client);
			PH7_NetClose(server);
			return -1;
		}
		aOut[0] = client;
		aOut[1] = server;
		return PH7_OK;
	}
#endif
}

/*
 * The protocol and service databases: getprotobyname(3), getprotobynumber(3),
 * getservbyname(3), getservbyport(3), with php's answers -- false for anything the
 * database does not know, a port in HOST order. On Windows the lookups need
 * Winsock up, and php refuses an empty protocol there (that platform reads one as
 * "any") so the answer is the same everywhere.
 */
PH7_PRIVATE int PH7_builtin_getprotobyname(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	struct protoent *pEnt;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	PH7_NetEnsureInit();
	pEnt = getprotobyname(zName);
	if( pEnt == 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_int(pCtx,pEnt->p_proto);
	}
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_getprotobynumber(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	struct protoent *pEnt;
	PH7_NetEnsureInit();
	pEnt = getprotobynumber(nArg > 0 ? (int)ph7_value_to_int64(apArg[0]) : 0);
	if( pEnt == 0 || pEnt->p_name == 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_string(pCtx,pEnt->p_name,-1);
	}
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_getservbyname(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	struct servent *pServ;
	int nProto = 0;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	const char *zProto = nArg > 1 ? ph7_value_to_string(apArg[1],&nProto) : "";
	PH7_NetEnsureInit();
#ifdef __WINNT__
	if( nProto == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
#endif
	pServ = getservbyname(zName,zProto);
	if( pServ == 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_int(pCtx,(int)ntohs((unsigned short)pServ->s_port));
	}
	return PH7_OK;
}
PH7_PRIVATE int PH7_builtin_getservbyport(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	struct servent *pServ;
	int nProto = 0;
	sxi64 iPort = nArg > 0 ? ph7_value_to_int64(apArg[0]) : 0;
	const char *zProto = nArg > 1 ? ph7_value_to_string(apArg[1],&nProto) : "";
	PH7_NetEnsureInit();
#ifdef __WINNT__
	if( nProto == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
#endif
	pServ = getservbyport((int)htons((unsigned short)iPort),zProto);
	if( pServ == 0 || pServ->s_name == 0 ){
		ph7_result_bool(pCtx,0);
	}else{
		ph7_result_string(pCtx,pServ->s_name,-1);
	}
	return PH7_OK;
}
/*
 * php's host-name lookups (ext/standard/dns.c), over the resolver the C library
 * offers: gethostbyname(3) for the two forward ones, getnameinfo(3) for the
 * reverse. php refuses a name longer than MAXFQDNLEN before asking (the
 * CVE-2015-0235 guard), and a forward lookup that FAILS is not a diagnostic --
 * gethostbyname() hands the name back unchanged, gethostbynamel() answers false.
 */
#define PH7_MAXFQDNLEN 255
#if defined(_MSC_VER)
/* gethostbyname() is deprecated in Winsock in favour of getaddrinfo(); it is
 * still php's own call there, so its answers are the ones to give. */
#pragma warning(push)
#pragma warning(disable: 4996)
#endif
/*
 * string|false gethostbyaddr(string $ip)
 *  The name an IPv6 or IPv4 address reverse-resolves to; the address itself
 *  when it resolves to none, false (and a warning) when it is no address.
 */
PH7_PRIVATE int PH7_builtin_gethostbyaddr(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	const char *zIp = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	struct sockaddr_in sa4;
	struct sockaddr_in6 sa6;
	char zOut[1025]; /* NI_MAXHOST */
	PH7_NetEnsureInit();
	SyZero(&sa4,sizeof(sa4));
	SyZero(&sa6,sizeof(sa6));
	if( inet_pton(AF_INET6,zIp,&sa6.sin6_addr) == 1 ){
		sa6.sin6_family = AF_INET6;
		if( getnameinfo((struct sockaddr *)&sa6,sizeof(sa6),zOut,sizeof(zOut),0,0,NI_NAMEREQD) != 0 ){
			ph7_result_string(pCtx,zIp,-1);
		}else{
			ph7_result_string(pCtx,zOut,-1);
		}
		return PH7_OK;
	}
	if( inet_pton(AF_INET,zIp,&sa4.sin_addr) == 1 ){
		sa4.sin_family = AF_INET;
		if( getnameinfo((struct sockaddr *)&sa4,sizeof(sa4),zOut,sizeof(zOut),0,0,NI_NAMEREQD) != 0 ){
			ph7_result_string(pCtx,zIp,-1);
		}else{
			ph7_result_string(pCtx,zOut,-1);
		}
		return PH7_OK;
	}
	ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Address is not a valid IPv4 or IPv6 address");
	ph7_result_bool(pCtx,0);
	return PH7_OK;
}
/*
 * string gethostbyname(string $hostname)
 *  The first IPv4 address the name resolves to, or the name itself.
 */
PH7_PRIVATE int PH7_builtin_gethostbyname(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int nName = 0;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],&nName) : "";
	struct hostent *pHost;
	struct in_addr sIn;
	char zAddr[INET_ADDRSTRLEN];
	if( nName > PH7_MAXFQDNLEN ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Host name cannot be longer than %d characters",PH7_MAXFQDNLEN);
		ph7_result_string(pCtx,zName,nName);
		return PH7_OK;
	}
	PH7_NetEnsureInit();
	pHost = gethostbyname(zName);
	if( pHost == 0 || pHost->h_addr_list[0] == 0 ){
		ph7_result_string(pCtx,zName,nName);
		return PH7_OK;
	}
	SyMemcpy(pHost->h_addr_list[0],&sIn.s_addr,sizeof(sIn.s_addr));
	if( inet_ntop(AF_INET,&sIn,zAddr,sizeof(zAddr)) == 0 ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Host name to ip failed %s",zName);
		ph7_result_string(pCtx,zName,nName);
		return PH7_OK;
	}
	ph7_result_string(pCtx,zAddr,-1);
	return PH7_OK;
}
/*
 * array|false gethostbynamel(string $hostname)
 *  Every IPv4 address the name resolves to, in the resolver's order.
 */
PH7_PRIVATE int PH7_builtin_gethostbynamel(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int nName = 0;
	const char *zName = nArg > 0 ? ph7_value_to_string(apArg[0],&nName) : "";
	struct hostent *pHost;
	ph7_value *pArray,*pVal;
	int i;
	if( nName > PH7_MAXFQDNLEN ){
		ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,
			"Host name cannot be longer than %d characters",PH7_MAXFQDNLEN);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_NetEnsureInit();
	pHost = gethostbyname(zName);
	if( pHost == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	pArray = ph7_context_new_array(pCtx);
	pVal = ph7_context_new_scalar(pCtx);
	if( pArray == 0 || pVal == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
	for( i = 0 ; pHost->h_addr_list[i] != 0 ; ++i ){
		struct in_addr sIn;
		char zAddr[INET_ADDRSTRLEN];
		SyMemcpy(pHost->h_addr_list[i],&sIn.s_addr,sizeof(sIn.s_addr));
		if( inet_ntop(AF_INET,&sIn,zAddr,sizeof(zAddr)) == 0 ){
			ph7_context_throw_error_format(pCtx,PH7_CTX_WARNING,"Host name to ip failed %s",zName);
			continue;
		}
		ph7_value_string(pVal,zAddr,-1);
		ph7_array_add_elem(pArray,0,pVal); /* takes its own copy */
		ph7_value_reset_string_cursor(pVal);
	}
	ph7_result_value(pCtx,pArray);
	return PH7_OK;
}
/*
 * The DNS record family: checkdnsrr()/getmxrr() and their dns_* aliases. php
 * asks the system resolver (res_search: the search domains and options of
 * resolv.conf apply) and reads the raw answer; so does this. Record types are
 * named by their numbers so no BIND compatibility macro is needed (macOS keeps
 * T_MX behind one). On Windows php asks DnsQuery() instead, which answers
 * parsed records; those are written back as the answer message they came in,
 * so the one reader below serves both.
 */
#define PH7_DNS_C_IN    1
#define PH7_DNS_T_MX   15
#define PH7_DNS_ANSWER 65536   /* php's own answer buffer is 64K too */
static const struct { const char *zName; int iType; } aDnsCheckType[] = {
	{ "A", 1 }, { "MX", 15 }, { "NS", 2 }, { "SOA", 6 }, { "PTR", 12 },
	{ "CNAME", 5 }, { "AAAA", 28 }, { "A6", 38 }, { "SRV", 33 }, { "NAPTR", 35 },
	{ "TXT", 16 }, { "ANY", 255 },
#ifndef __WINNT__
	{ "CAA", 257 },   /* (php's Windows build refuses it) */
#endif
};
/* Why a query has no answer, as dns_get_record() reports it */
#define PH7_DNS_ERR_NODATA  0   /* no such name, or no record of that type: skipped */
#define PH7_DNS_ERR_SERVER  1   /* the server failed */
#define PH7_DNS_ERR_AGAIN   2   /* a temporary failure */
#define PH7_DNS_ERR_OTHER   3
#ifdef __WINNT__
/* A name, as uncompressed labels; the bytes written, or -1 when it does not fit
 * or a label is too long. */
static int PH7_DnsPutName(unsigned char *z,int nAvail,const char *zName)
{
	int n = 0;
	while( zName && zName[0] ){
		const char *zDot = zName;
		int nLabel;
		while( zDot[0] && zDot[0] != '.' ){
			zDot++;
		}
		nLabel = (int)(zDot - zName);
		if( nLabel > 63 || n + 1 + nLabel > nAvail ){
			return -1;
		}
		if( nLabel > 0 ){
			z[n++] = (unsigned char)nLabel;
			SyMemcpy(zName,&z[n],(sxu32)nLabel);
			n += nLabel;
		}
		zName = zDot[0] ? zDot + 1 : zDot;
	}
	if( n + 1 > nAvail ){
		return -1;
	}
	z[n++] = 0;
	return n;
}
static int PH7_DnsPut16(unsigned char *z,int nAvail,unsigned int v)
{
	if( nAvail < 2 ){
		return -1;
	}
	z[0] = (unsigned char)(v >> 8);
	z[1] = (unsigned char)v;
	return 2;
}
static int PH7_DnsPut32(unsigned char *z,int nAvail,unsigned int v)
{
	if( nAvail < 4 ){
		return -1;
	}
	z[0] = (unsigned char)(v >> 24);
	z[1] = (unsigned char)(v >> 16);
	z[2] = (unsigned char)(v >> 8);
	z[3] = (unsigned char)v;
	return 4;
}
/* A character-string: its length byte, then at most 255 of its bytes. */
static int PH7_DnsPutStr(unsigned char *z,int nAvail,const char *zStr)
{
	int n = zStr ? (int)SyStrlen(zStr) : 0;
	if( n > 255 ){
		n = 255;
	}
	if( 1 + n > nAvail ){
		return -1;
	}
	z[0] = (unsigned char)n;
	if( n > 0 ){
		SyMemcpy(zStr,&z[1],(sxu32)n);
	}
	return 1 + n;
}
#define PH7_DNS_PUT(CALL) do{ int _k = (CALL); if( _k < 0 ){ return -1; } n += _k; }while(0)
/* One record's RDATA, as it travelled; -1 when it does not fit. */
static int PH7_DnsPutRdata(unsigned char *z,int nAvail,PDNS_RECORDA pRec)
{
	int n = 0;
	DWORD i;
	switch( pRec->wType ){
	case DNS_TYPE_A:
		if( nAvail < 4 ){
			return -1;
		}
		SyMemcpy(&pRec->Data.A.IpAddress,z,4);   /* already in network order */
		return 4;
	case DNS_TYPE_AAAA:
		if( nAvail < 16 ){
			return -1;
		}
		SyMemcpy(&pRec->Data.AAAA.Ip6Address,z,16);
		return 16;
	case DNS_TYPE_NS:
	case DNS_TYPE_CNAME:
	case DNS_TYPE_PTR:
		return PH7_DnsPutName(z,nAvail,pRec->Data.PTR.pNameHost);
	case DNS_TYPE_MX:
		PH7_DNS_PUT(PH7_DnsPut16(z,nAvail,pRec->Data.MX.wPreference));
		PH7_DNS_PUT(PH7_DnsPutName(z + n,nAvail - n,pRec->Data.MX.pNameExchange));
		return n;
	case DNS_TYPE_SOA:
		PH7_DNS_PUT(PH7_DnsPutName(z,nAvail,pRec->Data.SOA.pNamePrimaryServer));
		PH7_DNS_PUT(PH7_DnsPutName(z + n,nAvail - n,pRec->Data.SOA.pNameAdministrator));
		PH7_DNS_PUT(PH7_DnsPut32(z + n,nAvail - n,pRec->Data.SOA.dwSerialNo));
		PH7_DNS_PUT(PH7_DnsPut32(z + n,nAvail - n,pRec->Data.SOA.dwRefresh));
		PH7_DNS_PUT(PH7_DnsPut32(z + n,nAvail - n,pRec->Data.SOA.dwRetry));
		PH7_DNS_PUT(PH7_DnsPut32(z + n,nAvail - n,pRec->Data.SOA.dwExpire));
		PH7_DNS_PUT(PH7_DnsPut32(z + n,nAvail - n,pRec->Data.SOA.dwDefaultTtl));
		return n;
	case DNS_TYPE_TEXT:
	case DNS_TYPE_HINFO:
		for( i = 0 ; i < pRec->Data.TXT.dwStringCount ; ++i ){
			PH7_DNS_PUT(PH7_DnsPutStr(z + n,nAvail - n,pRec->Data.TXT.pStringArray[i]));
		}
		return n;
	case DNS_TYPE_SRV:
		PH7_DNS_PUT(PH7_DnsPut16(z,nAvail,pRec->Data.SRV.wPriority));
		PH7_DNS_PUT(PH7_DnsPut16(z + n,nAvail - n,pRec->Data.SRV.wWeight));
		PH7_DNS_PUT(PH7_DnsPut16(z + n,nAvail - n,pRec->Data.SRV.wPort));
		PH7_DNS_PUT(PH7_DnsPutName(z + n,nAvail - n,pRec->Data.SRV.pNameTarget));
		return n;
	case DNS_TYPE_NAPTR:
		PH7_DNS_PUT(PH7_DnsPut16(z,nAvail,pRec->Data.NAPTR.wOrder));
		PH7_DNS_PUT(PH7_DnsPut16(z + n,nAvail - n,pRec->Data.NAPTR.wPreference));
		PH7_DNS_PUT(PH7_DnsPutStr(z + n,nAvail - n,pRec->Data.NAPTR.pFlags));
		PH7_DNS_PUT(PH7_DnsPutStr(z + n,nAvail - n,pRec->Data.NAPTR.pService));
		PH7_DNS_PUT(PH7_DnsPutStr(z + n,nAvail - n,pRec->Data.NAPTR.pRegularExpression));
		PH7_DNS_PUT(PH7_DnsPutName(z + n,nAvail - n,pRec->Data.NAPTR.pReplacement));
		return n;
	default:
		/* every type the API does not parse comes as its bytes */
		if( (int)pRec->Data.Unknown.dwByteCount > nAvail ){
			return -1;
		}
		SyMemcpy(pRec->Data.Unknown.bData,z,pRec->Data.Unknown.dwByteCount);
		return (int)pRec->Data.Unknown.dwByteCount;
	}
}
/* One resource record: owner, type, class, ttl, then its RDATA behind its
 * length; -1 when it does not fit. */
static int PH7_DnsPutRR(unsigned char *z,int nAvail,PDNS_RECORDA pRec)
{
	int n = 0,nRd;
	PH7_DNS_PUT(PH7_DnsPutName(z,nAvail,pRec->pName));
	PH7_DNS_PUT(PH7_DnsPut16(z + n,nAvail - n,pRec->wType));
	PH7_DNS_PUT(PH7_DnsPut16(z + n,nAvail - n,PH7_DNS_C_IN));
	PH7_DNS_PUT(PH7_DnsPut32(z + n,nAvail - n,pRec->dwTtl));
	if( nAvail - n < 2 ){
		return -1;
	}
	nRd = PH7_DnsPutRdata(z + n + 2,nAvail - n - 2,pRec);
	if( nRd < 0 ){
		return -1;
	}
	PH7_DnsPut16(z + n,2,(unsigned int)nRd);
	return n + 2 + nRd;
}
/* Run one query: the answer's length, or -1 when there is none (*piErr says
 * why). DnsQuery_A hands back parsed records; they are written into zAns as the
 * response message they arrived in -- header, the question, then the answer,
 * authority and additional sections -- names uncompressed. */
static int PH7_DnsQuery(const char *zHost,int iType,unsigned char *zAns,int nAns,int *piErr)
{
	PDNS_RECORDA pList = 0,pRec;
	DNS_STATUS iStatus;
	unsigned int aCount[4] = { 0, 0, 0, 0 };
	int n = 12,iSection;
	PH7_NetEnsureInit();
	*piErr = PH7_DNS_ERR_OTHER;
	iStatus = DnsQuery_A(zHost,(WORD)iType,DNS_QUERY_STANDARD,0,(PDNS_RECORD *)&pList,0);
	if( iStatus != 0 ){
		if( iStatus == DNS_INFO_NO_RECORDS || iStatus == DNS_ERROR_RCODE_NAME_ERROR ){
			*piErr = PH7_DNS_ERR_NODATA;
		}
		if( pList ){
			DnsRecordListFree(pList,DnsFreeRecordList);
		}
		return -1;
	}
	if( nAns < 12 ){
		DnsRecordListFree(pList,DnsFreeRecordList);
		return -1;
	}
	SyZero(zAns,12);
	zAns[2] = 0x81;     /* a response, recursion desired */
	zAns[3] = 0x80;     /* recursion available */
	{
		int k = PH7_DnsPutName(zAns + n,nAns - n,zHost);
		if( k < 0 || n + k + 4 > nAns ){
			DnsRecordListFree(pList,DnsFreeRecordList);
			return -1;
		}
		n += k;
		PH7_DnsPut16(zAns + n,2,(unsigned int)iType);
		PH7_DnsPut16(zAns + n + 2,2,PH7_DNS_C_IN);
		n += 4;
	}
	for( iSection = DnsSectionAnswer ; iSection <= DnsSectionAddtional ; ++iSection ){
		for( pRec = pList ; pRec ; pRec = pRec->pNext ){
			int k;
			if( (int)pRec->Flags.S.Section != iSection ){
				continue;
			}
			k = PH7_DnsPutRR(zAns + n,nAns - n,pRec);
			if( k < 0 ){
				break;      /* what fits, as a truncated answer reads */
			}
			n += k;
			aCount[iSection]++;
		}
	}
	DnsRecordListFree(pList,DnsFreeRecordList);
	PH7_DnsPut16(zAns + 4,2,1);
	PH7_DnsPut16(zAns + 6,2,aCount[DnsSectionAnswer]);
	PH7_DnsPut16(zAns + 8,2,aCount[DnsSectionAuthority]);
	PH7_DnsPut16(zAns + 10,2,aCount[DnsSectionAddtional]);
	return n;
}
/* dn_expand() for the messages written above (and a compressed one too): the
 * name at z as dotted text into zOut, and how many bytes it took at z; -1 when
 * it runs off the message or does not fit. */
static int PH7_DnExpand(const unsigned char *zMsg,const unsigned char *zEnd,const unsigned char *z,
	char *zOut,int nOut)
{
	int nUsed = -1,nWritten = 0,nHop = 0;
	const unsigned char *zAt = z;
	for(;;){
		unsigned int nLabel;
		if( zAt >= zEnd ){
			return -1;
		}
		nLabel = zAt[0];
		if( (nLabel & 0xC0) == 0xC0 ){
			if( zAt + 1 >= zEnd || ++nHop > 128 ){
				return -1;
			}
			if( nUsed < 0 ){
				nUsed = (int)(zAt + 2 - z);
			}
			zAt = zMsg + (((nLabel & 0x3F) << 8) | zAt[1]);
			continue;
		}
		if( nLabel == 0 ){
			if( nUsed < 0 ){
				nUsed = (int)(zAt + 1 - z);
			}
			break;
		}
		if( zAt + 1 + nLabel > zEnd || nWritten + (int)nLabel + 2 > nOut ){
			return -1;
		}
		if( nWritten > 0 ){
			zOut[nWritten++] = '.';
		}
		SyMemcpy(zAt + 1,&zOut[nWritten],nLabel);
		nWritten += (int)nLabel;
		zAt += 1 + nLabel;
	}
	if( nWritten == 0 && nOut > 1 ){
		zOut[nWritten++] = '.';   /* the root, as DnsQuery spells it (a null MX) */
	}
	if( nWritten >= nOut ){
		return -1;
	}
	zOut[nWritten] = 0;
	return nUsed;
}
#define dn_expand PH7_DnExpand
#else
/* Run one query: the answer's length, or -1 when there is none (*piErr says
 * why: NXDOMAIN, no server, a refused name). */
static int PH7_DnsQuery(const char *zHost,int iType,unsigned char *zAns,int nAns,int *piErr)
{
	int n;
	PH7_NetEnsureInit();
	n = res_search(zHost,PH7_DNS_C_IN,iType,zAns,nAns);
	if( n < 0 ){
		int iErr = h_errno;
		*piErr = (iErr == NO_DATA || iErr == HOST_NOT_FOUND) ? PH7_DNS_ERR_NODATA
			: iErr == NO_RECOVERY ? PH7_DNS_ERR_SERVER
			: iErr == TRY_AGAIN ? PH7_DNS_ERR_AGAIN : PH7_DNS_ERR_OTHER;
	}
	return n;
}
#endif
static unsigned int PH7_DnsGet16(const unsigned char *z)
{
	return ((unsigned int)z[0] << 8) | (unsigned int)z[1];
}
/* Step past the question section: a pointer to the first answer, or 0. */
static const unsigned char * PH7_DnsAnswers(const unsigned char *zAns,const unsigned char *zEnd)
{
	const unsigned char *z = zAns + 12;           /* the fixed header */
	unsigned int nQ = PH7_DnsGet16(zAns + 4);
	char zName[1025];
	while( nQ-- > 0 ){
		int n = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 1);
		if( n < 0 || z + n + 4 > zEnd ){
			return 0;
		}
		z += n + 4;                               /* the name, its type and class */
	}
	return z;
}
/*
 * bool checkdnsrr(string $hostname, string $type = "MX")
 *  Whether the name has at least one record of that type: the answer's
 *  ANCOUNT, whatever the records are.
 */
PH7_PRIVATE int PH7_builtin_checkdnsrr(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int nHost = 0,nType = 2,iType = -1,iErr;
	const char *zHost = nArg > 0 ? ph7_value_to_string(apArg[0],&nHost) : "";
	const char *zType = nArg > 1 ? ph7_value_to_string(apArg[1],&nType) : "MX";
	unsigned char *zAns;
	sxu32 i;
	int n;
	if( nHost == 0 ){
		return PH7_VmThrowException(pCtx,"ValueError","%s(): Argument #1 ($hostname) must not be empty",
			ph7_function_name(pCtx));
	}
	for( i = 0 ; i < SX_ARRAYSIZE(aDnsCheckType) ; ++i ){
		if( (int)SyStrlen(aDnsCheckType[i].zName) == nType
		 && SyStrnicmp(zType,aDnsCheckType[i].zName,(sxu32)nType) == 0 ){
			iType = aDnsCheckType[i].iType;
			break;
		}
	}
	if( iType < 0 ){
		return PH7_VmThrowException(pCtx,"ValueError","%s(): Argument #2 ($type) must be a valid DNS record type",
			ph7_function_name(pCtx));
	}
	zAns = (unsigned char *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,PH7_DNS_ANSWER);
	if( zAns == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	n = PH7_DnsQuery(zHost,iType,zAns,PH7_DNS_ANSWER,&iErr);
	ph7_result_bool(pCtx,n >= 12 && PH7_DnsGet16(zAns + 6) != 0);
	SyMemBackendFree(&pCtx->pVm->sAllocator,zAns);
	return PH7_OK;
}
/*
 * bool getmxrr(string $hostname, array &$hosts, array &$weights = null)
 *  The MX records' exchanges into $hosts and their preferences into $weights,
 *  in the answer's order (php does not sort them); true when there is one.
 *  Both arrays are emptied first -- $weights only when it was passed.
 */
PH7_PRIVATE int PH7_builtin_getmxrr(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	int nHost = 0;
	const char *zHost = nArg > 0 ? ph7_value_to_string(apArg[0],&nHost) : "";
	ph7_value *pHosts = nArg > 1 ? apArg[1] : 0;
	ph7_value *pWeights = nArg > 2 ? apArg[2] : 0;
	unsigned char *zAns;
	const unsigned char *z,*zEnd;
	unsigned int nAn;
	int n,nFound = 0,iErr;
	char zName[1025];
	ph7_value sHosts,sWeights;
#ifndef __WINNT__
	/* php's zend_try_array_init: both emptied before any work */
	if( pHosts && !PH7_VmArrayInitArgByRef(pCtx,pHosts) ){
		return PH7_OK;
	}
	if( pWeights && !PH7_VmArrayInitArgByRef(pCtx,pWeights) ){
		return PH7_OK;
	}
	if( nHost == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
#endif
	PH7_MemObjInit(pCtx->pVm,&sHosts);
	PH7_MemObjInit(pCtx->pVm,&sWeights);
	PH7_MemObjToHashmap(&sHosts);
	PH7_MemObjToHashmap(&sWeights);
	zAns = (unsigned char *)SyMemBackendAlloc(&pCtx->pVm->sAllocator,PH7_DNS_ANSWER);
	if( zAns == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	n = PH7_DnsQuery(zHost,PH7_DNS_T_MX,zAns,PH7_DNS_ANSWER,&iErr);
	if( n < 12 ){
		SyMemBackendFree(&pCtx->pVm->sAllocator,zAns);
		PH7_MemObjRelease(&sHosts);
		PH7_MemObjRelease(&sWeights);
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
#ifdef __WINNT__
	/* php's Windows build empties the two arrays only once the query has an
	 * answer: a name with none leaves them as they were */
	if( (pHosts && !PH7_VmArrayInitArgByRef(pCtx,pHosts))
	 || (pWeights && !PH7_VmArrayInitArgByRef(pCtx,pWeights)) ){
		SyMemBackendFree(&pCtx->pVm->sAllocator,zAns);
		PH7_MemObjRelease(&sHosts);
		PH7_MemObjRelease(&sWeights);
		return PH7_OK;
	}
#endif
	if( n > PH7_DNS_ANSWER ){
		n = PH7_DNS_ANSWER;   /* a truncated answer: what fits */
	}
	zEnd = zAns + n;
	nAn = PH7_DnsGet16(zAns + 6);
	z = PH7_DnsAnswers(zAns,zEnd);
	while( z && nAn-- > 0 && z < zEnd ){
		unsigned int iType,nRd,iPref;
		int k = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 1);
		if( k < 0 || z + k + 10 > zEnd ){
			break;
		}
		z += k;
		iType = PH7_DnsGet16(z);
		nRd = PH7_DnsGet16(z + 8);               /* past type, class and ttl */
		z += 10;
		if( z + nRd > zEnd ){
			break;
		}
		if( iType != PH7_DNS_T_MX || nRd < 3 ){
			z += nRd;
			continue;
		}
		iPref = PH7_DnsGet16(z);
		k = dn_expand(zAns,zEnd,z + 2,zName,(int)sizeof(zName) - 1);
		if( k < 0 ){
			break;
		}
		z += nRd;
		{
			ph7_value sVal;
			PH7_MemObjInitFromString(pCtx->pVm,&sVal,0);
			PH7_MemObjStringAppend(&sVal,zName,(sxu32)SyStrlen(zName));
			ph7_array_add_elem(&sHosts,0,&sVal);
			PH7_MemObjRelease(&sVal);
			PH7_MemObjInitFromInt(pCtx->pVm,&sVal,(sxi64)iPref);
			ph7_array_add_elem(&sWeights,0,&sVal);
			PH7_MemObjRelease(&sVal);
		}
		nFound++;
	}
	SyMemBackendFree(&pCtx->pVm->sAllocator,zAns);
	if( pHosts ){
		PH7_VmStoreArgByRef(pCtx->pVm,pHosts,&sHosts);
	}
	if( pWeights ){
		PH7_VmStoreArgByRef(pCtx->pVm,pWeights,&sWeights);
	}
	PH7_MemObjRelease(&sHosts);
	PH7_MemObjRelease(&sWeights);
	ph7_result_bool(pCtx,nFound > 0);
	return PH7_OK;
}
/* php's DNS_* bits, the order its type-by-type loop asks them in, and the
 * record type each one names. */
#define PH7_DNS_ANY_BIT 0x10000000
#ifdef __WINNT__
#define PH7_DNS_ALL_BITS 0x0F00D833   /* php's Windows build asks no CAA */
#else
#define PH7_DNS_ALL_BITS 0x0F00F833
#endif
static const struct { int iBit; int iType; } aDnsLoop[] = {
	{ 0x00000001, 1 },   /* A */
	{ 0x00000002, 2 },   /* NS */
	{ 0x00000010, 5 },   /* CNAME */
	{ 0x00000020, 6 },   /* SOA */
	{ 0x00000800, 12 },  /* PTR */
	{ 0x00001000, 13 },  /* HINFO */
	{ 0x00004000, 15 },  /* MX */
	{ 0x00008000, 16 },  /* TXT */
	{ 0x08000000, 28 },  /* AAAA */
	{ 0x02000000, 33 },  /* SRV */
	{ 0x04000000, 35 },  /* NAPTR */
	{ 0x01000000, 38 },  /* A6 */
	{ 0x00002000, 257 }, /* CAA */
};
static void PH7_DnsAddStr(ph7_value *pRec,const char *zKey,const char *z,int n)
{
	ph7_value sVal;
	PH7_MemObjInitFromString(pRec->pVm,&sVal,0);
	PH7_MemObjStringAppend(&sVal,z,(sxu32)(n < 0 ? (int)SyStrlen(z) : n));
	ph7_array_add_strkey_elem(pRec,zKey,&sVal);
	PH7_MemObjRelease(&sVal);
}
static void PH7_DnsAddInt(ph7_value *pRec,const char *zKey,sxi64 iVal)
{
	ph7_value sVal;
	PH7_MemObjInitFromInt(pRec->pVm,&sVal,iVal);
	ph7_array_add_strkey_elem(pRec,zKey,&sVal);
	PH7_MemObjRelease(&sVal);
}
/* php's own IPv6 text (not inet_ntop's): the FIRST run of zero groups is the
 * one written `::`, however short. nGroup groups are read from z; a leading
 * half-group (an A6 record's partial short) arrives through iPartial >= 0. */
static void PH7_DnsV6Text(char *zOut,int nOut,const unsigned char *z,int nGroup,
	int bBreakFirst,int iPartial)
{
	char *p = zOut;
	int bHave = 0,bIn = 0,i;
	char *zEnd = zOut + nOut - 8;
	if( bBreakFirst ){
		bHave = bIn = 1;
		*p++ = ':';
	}
	for( i = (iPartial >= 0 ? -1 : 0) ; i < nGroup && p < zEnd ; ++i ){
		unsigned int s = i < 0 ? (unsigned int)iPartial : (((unsigned int)z[2*i] << 8) | z[2*i+1]);
		if( s != 0 ){
			if( p > zOut ){
				bIn = 0;
				*p++ = ':';
			}
			p += SyBufferFormat(p,(sxu32)(zEnd - p),"%x",s);
		}else if( !bHave ){
			bHave = bIn = 1;
			*p++ = ':';
		}else if( !bIn ){
			*p++ = ':';
			*p++ = '0';
		}
	}
	if( bHave && bIn ){
		*p++ = ':';
	}
	*p = 0;
}
/*
 * One resource record at z: the pointer past it, or 0 when it cannot be read
 * (and the caller stops). A record of another type than iWant (unless that is
 * ANY) is stepped over; one of a type php does not render is too. *pbMade says
 * whether pRec (an array) now holds a record.
 */
static const unsigned char * PH7_DnsParseRR(ph7_vm *pVm,const unsigned char *zAns,
	const unsigned char *zEnd,const unsigned char *z,int iWant,int bStore,int bRaw,
	ph7_value *pRec,int *pbMade)
{
	char zName[1025];
	unsigned int iType,nRd;
	sxu32 iTtl;
	const unsigned char *zRd;
	int n;
	*pbMade = 0;
	n = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 2);
	if( n < 0 ){
		return 0;
	}
	z += n;
#define DNS_NEED(N) if( z + (N) > zEnd ){ return 0; }
	DNS_NEED(10);
	iType = PH7_DnsGet16(z);
	iTtl = ((sxu32)z[4] << 24) | ((sxu32)z[5] << 16) | ((sxu32)z[6] << 8) | (sxu32)z[7];
	nRd = PH7_DnsGet16(z + 8);
	z += 10;
	DNS_NEED(nRd);
	if( nRd == 0 ){
		return 0;       /* php stops at a record with no data */
	}
	if( iWant != 255 && (int)iType != iWant ){
		return z + nRd;
	}
	if( !bStore ){
		return z + nRd;
	}
	zRd = z;
	PH7_MemObjInit(pVm,pRec);
	PH7_MemObjToHashmap(pRec);
	PH7_DnsAddStr(pRec,"host",zName,-1);
	PH7_DnsAddStr(pRec,"class","IN",2);
	PH7_DnsAddInt(pRec,"ttl",(sxi64)iTtl);
	*pbMade = 1;
	if( bRaw ){
		PH7_DnsAddInt(pRec,"type",(sxi64)iType);
		PH7_DnsAddStr(pRec,"data",(const char *)z,(int)nRd);
		return z + nRd;
	}
	switch( iType ){
	case 1:  /* A */
		DNS_NEED(4);
		PH7_DnsAddStr(pRec,"type","A",-1);
		SyBufferFormat(zName,sizeof(zName),"%d.%d.%d.%d",z[0],z[1],z[2],z[3]);
		PH7_DnsAddStr(pRec,"ip",zName,-1);
		return z + nRd;
	case 15: /* MX */
	case 5:  /* CNAME */
	case 2:  /* NS */
	case 12: /* PTR */
		if( iType == 15 ){
			DNS_NEED(2);
			PH7_DnsAddStr(pRec,"type","MX",-1);
			PH7_DnsAddInt(pRec,"pri",(sxi64)PH7_DnsGet16(z));
			z += 2;
		}else{
			PH7_DnsAddStr(pRec,"type",iType == 5 ? "CNAME" : (iType == 2 ? "NS" : "PTR"),-1);
		}
		n = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 2);
		if( n < 0 ){
			return 0;
		}
		PH7_DnsAddStr(pRec,"target",zName,-1);
		return z + n;
	case 13: /* HINFO */
		PH7_DnsAddStr(pRec,"type","HINFO",-1);
		DNS_NEED(1); n = z[0]; z++; DNS_NEED(n);
		PH7_DnsAddStr(pRec,"cpu",(const char *)z,n); z += n;
		DNS_NEED(1); n = z[0]; z++; DNS_NEED(n);
		PH7_DnsAddStr(pRec,"os",(const char *)z,n); z += n;
		return z;
	case 257: /* CAA */
		PH7_DnsAddStr(pRec,"type","CAA",-1);
		DNS_NEED(1);
		PH7_DnsAddInt(pRec,"flags",(sxi64)z[0]); z++;
		DNS_NEED(1); n = z[0]; z++; DNS_NEED(n);
		PH7_DnsAddStr(pRec,"tag",(const char *)z,n); z += n;
		if( (int)nRd < n + 2 ){
			return 0;
		}
		n = (int)nRd - n - 2;
		DNS_NEED(n);
		PH7_DnsAddStr(pRec,"value",(const char *)z,n);
		return z + n;
	case 16: { /* TXT: the strings joined, and each one */
		ph7_value sEntries;
		SyBlob sJoin;
		int l1 = 0;
		PH7_DnsAddStr(pRec,"type","TXT",-1);
		PH7_MemObjInit(pVm,&sEntries);
		PH7_MemObjToHashmap(&sEntries);
		SyBlobInit(&sJoin,&pVm->sAllocator);
		while( l1 < (int)nRd ){
			n = z[l1];
			if( l1 + n >= (int)nRd ){
				n = (int)nRd - (l1 + 1);   /* a chunk that overruns: truncated */
			}
			if( n > 0 ){
				ph7_value sOne;
				SyBlobAppend(&sJoin,z + l1 + 1,(sxu32)n);
				PH7_MemObjInitFromString(pVm,&sOne,0);
				PH7_MemObjStringAppend(&sOne,(const char *)(z + l1 + 1),(sxu32)n);
				ph7_array_add_elem(&sEntries,0,&sOne);
				PH7_MemObjRelease(&sOne);
			}
			l1 += n + 1;
		}
		PH7_DnsAddStr(pRec,"txt",(const char *)SyBlobData(&sJoin),(int)SyBlobLength(&sJoin));
		ph7_array_add_strkey_elem(pRec,"entries",&sEntries);
		PH7_MemObjRelease(&sEntries);
		SyBlobRelease(&sJoin);
		return z + nRd;
	}
	case 6: { /* SOA */
		static const char *azField[] = { "serial", "refresh", "retry", "expire", "minimum-ttl" };
		int k;
		PH7_DnsAddStr(pRec,"type","SOA",-1);
		n = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 2);
		if( n < 0 ){
			return 0;
		}
		z += n;
		PH7_DnsAddStr(pRec,"mname",zName,-1);
		n = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 2);
		if( n < 0 ){
			return 0;
		}
		z += n;
		PH7_DnsAddStr(pRec,"rname",zName,-1);
		DNS_NEED(20);
		for( k = 0 ; k < 5 ; ++k ){
			sxu32 v = ((sxu32)z[0] << 24) | ((sxu32)z[1] << 16) | ((sxu32)z[2] << 8) | (sxu32)z[3];
			PH7_DnsAddInt(pRec,azField[k],(sxi64)v);
			z += 4;
		}
		return z;
	}
	case 28: /* AAAA */
		DNS_NEED(16);
		PH7_DnsV6Text(zName,(int)sizeof(zName),z,8,0,-1);
		PH7_DnsAddStr(pRec,"type","AAAA",-1);
		PH7_DnsAddStr(pRec,"ipv6",zName,-1);
		return z + nRd;
	case 38: { /* A6 */
		int nMask,nFull;
		PH7_DnsAddStr(pRec,"type","A6",-1);
		DNS_NEED(1);
		nMask = z[0]; z++;
		PH7_DnsAddInt(pRec,"masklen",(sxi64)nMask);
		nFull = 8 - (nMask + 8) / 16;
		if( nMask % 16 > 8 ){
			DNS_NEED(1 + 2 * (nFull > 0 ? nFull : 0));
			PH7_DnsV6Text(zName,(int)sizeof(zName),z + 1,nFull > 0 ? nFull : 0,nMask > 15,z[0]);
			z += 1;
		}else{
			DNS_NEED(2 * (nFull > 0 ? nFull : 0));
			PH7_DnsV6Text(zName,(int)sizeof(zName),z,nFull > 0 ? nFull : 0,nMask > 15,-1);
		}
		z += 2 * (nFull > 0 ? nFull : 0);
		PH7_DnsAddStr(pRec,"ipv6",zName,-1);
		if( z < zRd + nRd ){
			n = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 2);
			if( n < 0 ){
				return 0;
			}
			z += n;
			PH7_DnsAddStr(pRec,"chain",zName,-1);
		}
		return z;
	}
	case 33: /* SRV */
		DNS_NEED(6);
		PH7_DnsAddStr(pRec,"type","SRV",-1);
		PH7_DnsAddInt(pRec,"pri",(sxi64)PH7_DnsGet16(z));
		PH7_DnsAddInt(pRec,"weight",(sxi64)PH7_DnsGet16(z + 2));
		PH7_DnsAddInt(pRec,"port",(sxi64)PH7_DnsGet16(z + 4));
		z += 6;
		n = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 2);
		if( n < 0 ){
			return 0;
		}
		PH7_DnsAddStr(pRec,"target",zName,-1);
		return z + n;
	case 35: { /* NAPTR */
		static const char *azStr[] = { "flags", "services", "regex" };
		int k;
		DNS_NEED(4);
		PH7_DnsAddStr(pRec,"type","NAPTR",-1);
		PH7_DnsAddInt(pRec,"order",(sxi64)PH7_DnsGet16(z));
		PH7_DnsAddInt(pRec,"pref",(sxi64)PH7_DnsGet16(z + 2));
		z += 4;
		for( k = 0 ; k < 3 ; ++k ){
			DNS_NEED(1); n = z[0]; z++; DNS_NEED(n);
			PH7_DnsAddStr(pRec,azStr[k],(const char *)z,n);
			z += n;
		}
		n = dn_expand(zAns,zEnd,z,zName,(int)sizeof(zName) - 2);
		if( n < 0 ){
			return 0;
		}
		PH7_DnsAddStr(pRec,"replacement",zName,-1);
		return z + n;
	}
	default:
		PH7_MemObjRelease(pRec);
		*pbMade = 0;
		return z + nRd;
	}
#undef DNS_NEED
}
/*
 * array|false dns_get_record(string $hostname, int $type = DNS_ANY,
 *     array &$authoritative_name_servers = null, array &$additional_records = null,
 *     bool $raw = false)
 *  php asks type by type for an or'ed mask (A, NS, CNAME, SOA, PTR, HINFO, MX,
 *  TXT, AAAA, SRV, NAPTR, A6, CAA), DNS_ANY as one ANY question, and with the
 *  additional records wanted one more ANY question whose answers are not kept.
 *  A name or type with no records is skipped; any other failure warns and the
 *  whole answer is false.
 */
PH7_PRIVATE int PH7_builtin_dns_get_record(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_vm *pVm = pCtx->pVm;
	const char *zHost = nArg > 0 ? ph7_value_to_string(apArg[0],0) : "";
	ph7_int64 iMask = nArg > 1 ? ph7_value_to_int64(apArg[1]) : PH7_DNS_ANY_BIT;
	ph7_value *pAuth = nArg > 2 ? apArg[2] : 0;
	ph7_value *pAddtl = nArg > 3 ? apArg[3] : 0;
	int bRaw = nArg > 4 ? ph7_value_to_bool(apArg[4]) : 0;
	ph7_value sOut,sAuth,sAddtl;
	unsigned char *zAns;
	int iStep,iLast,bFirst = 1,bStore = 1,iErr;
	if( pAuth && !PH7_VmArrayInitArgByRef(pCtx,pAuth) ){
		return PH7_OK;
	}
	if( pAddtl && !PH7_VmArrayInitArgByRef(pCtx,pAddtl) ){
		return PH7_OK;
	}
	if( !bRaw ){
		if( (iMask & ~(ph7_int64)PH7_DNS_ALL_BITS) && iMask != PH7_DNS_ANY_BIT ){
			return PH7_VmThrowException(pCtx,"ValueError",
				"dns_get_record(): Argument #2 ($type) must be a DNS_* constant");
		}
	}else if( iMask < 1 || iMask > 0xFFFF ){
		return PH7_VmThrowException(pCtx,"ValueError",
			"dns_get_record(): Argument #2 ($type) must be between 1 and 65535 when argument #5 ($raw) is true");
	}
	zAns = (unsigned char *)SyMemBackendAlloc(&pVm->sAllocator,PH7_DNS_ANSWER);
	if( zAns == 0 ){
		ph7_result_bool(pCtx,0);
		return PH7_OK;
	}
	PH7_MemObjInit(pVm,&sOut);
	PH7_MemObjToHashmap(&sOut);
	PH7_MemObjInit(pVm,&sAuth);
	PH7_MemObjToHashmap(&sAuth);
	PH7_MemObjInit(pVm,&sAddtl);
	PH7_MemObjToHashmap(&sAddtl);
	/* the steps: 0..12 the typed loop, 13 the switch to not storing, 14 ANY;
	 * a raw question is step -1 and then the additional pass */
	iStep = bRaw ? -1 : (iMask == PH7_DNS_ANY_BIT ? 14 : 0);
	iLast = pAddtl ? 15 : 13;
	for( ; iStep < iLast || bFirst ; iStep++ ){
		int iFetch,n;
		const unsigned char *z,*zEnd;
		unsigned int nQd,nAn,nNs,nAr;
		bFirst = 0;
		if( iStep == -1 ){
			iFetch = (int)iMask;
			iStep = 12;
		}else if( iStep >= 0 && iStep < 13 ){
			iFetch = (iMask & aDnsLoop[iStep].iBit) ? aDnsLoop[iStep].iType : 0;
		}else if( iStep == 13 ){
			bStore = 0;
			continue;
		}else{
			iFetch = 255;
		}
		if( iFetch == 0 ){
			continue;
		}
		n = PH7_DnsQuery(zHost,iFetch,zAns,PH7_DNS_ANSWER,&iErr);
		if( n < 0 ){
			if( iErr == PH7_DNS_ERR_NODATA ){
				continue;
			}
			ph7_context_throw_error(pCtx,PH7_CTX_WARNING,
				iErr == PH7_DNS_ERR_SERVER ? "An unexpected server failure occurred."
				: (iErr == PH7_DNS_ERR_AGAIN ? "A temporary server error occurred." : "DNS Query failed"));
			SyMemBackendFree(&pVm->sAllocator,zAns);
			PH7_MemObjRelease(&sOut);
			PH7_MemObjRelease(&sAuth);
			PH7_MemObjRelease(&sAddtl);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		if( n > PH7_DNS_ANSWER ){
			n = PH7_DNS_ANSWER;
		}
		if( n < 12 ){
			continue;
		}
		zEnd = zAns + n;
		nQd = PH7_DnsGet16(zAns + 4);
		nAn = PH7_DnsGet16(zAns + 6);
		nNs = PH7_DnsGet16(zAns + 8);
		nAr = PH7_DnsGet16(zAns + 10);
		z = zAns + 12;
		while( nQd-- > 0 ){
			char zSkip[1025];
			int k = dn_expand(zAns,zEnd,z,zSkip,(int)sizeof(zSkip) - 1);
			if( k < 0 ){
				ph7_context_throw_error(pCtx,PH7_CTX_WARNING,"Unable to parse DNS data received");
				SyMemBackendFree(&pVm->sAllocator,zAns);
				PH7_MemObjRelease(&sOut);
				PH7_MemObjRelease(&sAuth);
				PH7_MemObjRelease(&sAddtl);
				ph7_result_bool(pCtx,0);
				return PH7_OK;
			}
			z += k + 4;
		}
		while( nAn-- > 0 && z && z < zEnd ){
			ph7_value sRec;
			int bMade = 0;
			z = PH7_DnsParseRR(pVm,zAns,zEnd,z,iFetch,bStore,bRaw,&sRec,&bMade);
			if( bMade ){
				if( bStore ){
					ph7_array_add_elem(&sOut,0,&sRec);
				}
				PH7_MemObjRelease(&sRec);
			}
		}
		if( pAuth || pAddtl ){
			while( nNs-- > 0 && z && z < zEnd ){
				ph7_value sRec;
				int bMade = 0;
				z = PH7_DnsParseRR(pVm,zAns,zEnd,z,255,pAuth != 0,bRaw,&sRec,&bMade);
				if( bMade ){
					ph7_array_add_elem(&sAuth,0,&sRec);
					PH7_MemObjRelease(&sRec);
				}
			}
		}
		if( pAddtl ){
			while( nAr-- > 0 && z && z < zEnd ){
				ph7_value sRec;
				int bMade = 0;
				z = PH7_DnsParseRR(pVm,zAns,zEnd,z,255,1,bRaw,&sRec,&bMade);
				if( bMade ){
					ph7_array_add_elem(&sAddtl,0,&sRec);
					PH7_MemObjRelease(&sRec);
				}
			}
		}
	}
	SyMemBackendFree(&pVm->sAllocator,zAns);
	if( pAuth ){
		PH7_VmStoreArgByRef(pVm,pAuth,&sAuth);
	}
	if( pAddtl ){
		PH7_VmStoreArgByRef(pVm,pAddtl,&sAddtl);
	}
	PH7_MemObjRelease(&sAuth);
	PH7_MemObjRelease(&sAddtl);
	ph7_result_value(pCtx,&sOut);
	PH7_MemObjRelease(&sOut);
	return PH7_OK;
}
/* php's DNS_* constants -- on every platform, as php defines them */
/* (in php's order; its Windows build has no CAA, and DNS_ALL without its bit) */
static const struct { const char *zName; int iValue; } aDnsConst[] = {
	{ "DNS_A", 0x00000001 }, { "DNS_NS", 0x00000002 }, { "DNS_CNAME", 0x00000010 },
	{ "DNS_SOA", 0x00000020 }, { "DNS_PTR", 0x00000800 }, { "DNS_HINFO", 0x00001000 },
#ifndef __WINNT__
	{ "DNS_CAA", 0x00002000 },
#endif
	{ "DNS_MX", 0x00004000 }, { "DNS_TXT", 0x00008000 },
	{ "DNS_SRV", 0x02000000 }, { "DNS_NAPTR", 0x04000000 },
	{ "DNS_AAAA", 0x08000000 }, { "DNS_A6", 0x01000000 }, { "DNS_ANY", 0x10000000 },
	{ "DNS_ALL", PH7_DNS_ALL_BITS },
};
static void PH7_DnsConstExpand(ph7_value *pVal,void *pUserData)
{
	ph7_value_int(pVal,SX_PTR_TO_INT(pUserData));
}
PH7_PRIVATE void PH7_RegisterDnsConstants(ph7_vm *pVm)
{
	sxu32 n;
	for( n = 0 ; n < SX_ARRAYSIZE(aDnsConst) ; ++n ){
		ph7_create_constant(&(*pVm),aDnsConst[n].zName,PH7_DnsConstExpand,
			SX_INT_TO_PTR(aDnsConst[n].iValue));
	}
}
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

/*
 * array|false net_get_interfaces()
 *  Every network interface, by name, as php's ext/standard/net.c builds it:
 *  a "unicast" list of {flags, family, address, netmask[, broadcast | ptp]}
 *  (a link-layer entry has no address php can print, so it is flags and family
 *  alone) and "up". getifaddrs() on POSIX; on Windows GetAdaptersAddresses(),
 *  keeping only Ethernet, Wi-Fi and loopback adapters, keyed by the adapter's
 *  name with its description, MAC and MTU beside.
 */
static void NetIfaceAddr(ph7_value *pEntry,ph7_value *pTmp,const char *zKey,const struct sockaddr *pAddr)
{
	char zBuf[INET6_ADDRSTRLEN + 1];
	const char *z = 0;
	if( pAddr == 0 ){
		return;
	}
	if( pAddr->sa_family == AF_INET ){
		z = inet_ntop(AF_INET,(void *)&((const struct sockaddr_in *)pAddr)->sin_addr,zBuf,sizeof(zBuf));
	}else if( pAddr->sa_family == AF_INET6 ){
		z = inet_ntop(AF_INET6,(void *)&((const struct sockaddr_in6 *)pAddr)->sin6_addr,zBuf,sizeof(zBuf));
	}
	if( z ){
		ph7_value_string(pTmp,z,-1);
		ph7_array_add_strkey_elem(pEntry,zKey,pTmp);
		ph7_value_reset_string_cursor(pTmp);
	}
}
static void NetIfaceAppend(ph7_context *pCtx,ph7_value *pUnicast,ph7_int64 iFlags,
	const struct sockaddr *pAddr,const struct sockaddr *pMask,
	const struct sockaddr *pBroad,const struct sockaddr *pPtp)
{
	ph7_value *pEntry = ph7_context_new_array(pCtx);
	ph7_value *pTmp = ph7_context_new_scalar(pCtx);
	if( pEntry == 0 || pTmp == 0 ){
		return;
	}
	ph7_value_int64(pTmp,iFlags);
	ph7_array_add_strkey_elem(pEntry,"flags",pTmp);
	if( pAddr ){
		ph7_value_int64(pTmp,(ph7_int64)pAddr->sa_family);
		ph7_array_add_strkey_elem(pEntry,"family",pTmp);
		NetIfaceAddr(pEntry,pTmp,"address",pAddr);
	}
	NetIfaceAddr(pEntry,pTmp,"netmask",pMask);
	NetIfaceAddr(pEntry,pTmp,"broadcast",pBroad);
	NetIfaceAddr(pEntry,pTmp,"ptp",pPtp);
	ph7_array_add_elem(pUnicast,0,pEntry);
	ph7_context_release_value(pCtx,pEntry);
	ph7_context_release_value(pCtx,pTmp);
}
PH7_PRIVATE int PH7_builtin_net_get_interfaces(ph7_context *pCtx,int nArg,ph7_value **apArg)
{
	ph7_value *pRet = ph7_context_new_array(pCtx);
	SXUNUSED(nArg);
	SXUNUSED(apArg);
	if( pRet == 0 ){
		return PH7_ContextMemoryError(pCtx);
	}
#ifdef __WINNT__
	{
		ULONG nBuf = 0;
		IP_ADAPTER_ADDRESSES *pAll = 0,*p;
		DWORD rc;
		if( GetAdaptersAddresses(AF_UNSPEC,GAA_FLAG_INCLUDE_PREFIX,0,0,&nBuf) == ERROR_BUFFER_OVERFLOW ){
			pAll = (IP_ADAPTER_ADDRESSES *)HeapAlloc(GetProcessHeap(),0,nBuf);
		}
		if( pAll == 0 ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"Memory allocation failed for IP_ADAPTER_ADDRESSES struct");
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		rc = GetAdaptersAddresses(AF_UNSPEC,GAA_FLAG_INCLUDE_PREFIX,0,pAll,&nBuf);
		if( rc != NO_ERROR ){
			PH7_VmThrowWarningFmt(pCtx->pVm,"GetAdaptersAddresses failed: error %u",(unsigned)rc);
			HeapFree(GetProcessHeap(),0,pAll);
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		for( p = pAll ; p ; p = p->Next ){
			ph7_value *pIface,*pUnicast,*pTmp;
			IP_ADAPTER_UNICAST_ADDRESS *u;
			if( p->IfType != IF_TYPE_ETHERNET_CSMACD && p->IfType != IF_TYPE_IEEE80211
			 && p->IfType != IF_TYPE_SOFTWARE_LOOPBACK ){
				continue;
			}
			pIface = ph7_context_new_array(pCtx);
			pUnicast = ph7_context_new_array(pCtx);
			pTmp = ph7_context_new_scalar(pCtx);
			if( pIface == 0 || pUnicast == 0 || pTmp == 0 ){
				break;
			}
			if( p->Description ){
				char zDesc[256];
				SyZero(zDesc,sizeof(zDesc));
				/* php's own conversion: the C library's, in its current locale */
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable:4996)
#endif
				wcstombs(zDesc,p->Description,sizeof(zDesc));
#ifdef _MSC_VER
#pragma warning(pop)
#endif
				zDesc[sizeof(zDesc)-1] = 0;
				ph7_value_string(pTmp,zDesc,-1);
				ph7_array_add_strkey_elem(pIface,"description",pTmp);
				ph7_value_reset_string_cursor(pTmp);
			}
			if( p->PhysicalAddressLength > 0 ){
				char zMac[3 * MAX_ADAPTER_ADDRESS_LENGTH + 1];
				ULONG i;
				int n = 0;
				for( i = 0 ; i < p->PhysicalAddressLength && i < MAX_ADAPTER_ADDRESS_LENGTH ; i++ ){
					n += (int)SyBufferFormat(&zMac[n],(sxu32)(sizeof(zMac) - n),"%02X:",(int)p->PhysicalAddress[i]);
				}
				ph7_value_string(pTmp,zMac,n > 0 ? n - 1 : 0);
				ph7_array_add_strkey_elem(pIface,"mac",pTmp);
				ph7_value_reset_string_cursor(pTmp);
			}
			ph7_value_int64(pTmp,(ph7_int64)p->Mtu);
			ph7_array_add_strkey_elem(pIface,"mtu",pTmp);
			for( u = p->FirstUnicastAddress ; u ; u = u->Next ){
				if( u->Address.lpSockaddr->sa_family == AF_INET ){
					struct sockaddr_in sMask;
					ULONG iMask = 0;
					SyZero(&sMask,sizeof(sMask));
					ConvertLengthToIpv4Mask(u->OnLinkPrefixLength,&iMask);
					sMask.sin_family = AF_INET;
					sMask.sin_addr.s_addr = iMask;
					NetIfaceAppend(pCtx,pUnicast,(ph7_int64)p->Flags,u->Address.lpSockaddr,
						(const struct sockaddr *)&sMask,0,0);
				}else if( u->Address.lpSockaddr->sa_family == AF_INET6 ){
					struct sockaddr_in6 sMask6;
					ULONG i,j;
					SyZero(&sMask6,sizeof(sMask6));
					sMask6.sin6_family = AF_INET6;
					for( i = u->OnLinkPrefixLength, j = 0 ; i > 0 && j < 16 ; i = i >= 8 ? i - 8 : 0, ++j ){
						sMask6.sin6_addr.s6_addr[j] = (unsigned char)(i >= 8 ? 0xff : ((0xffU << (8 - i)) & 0xffU));
					}
					NetIfaceAppend(pCtx,pUnicast,(ph7_int64)p->Flags,u->Address.lpSockaddr,
						(const struct sockaddr *)&sMask6,0,0);
				}
			}
			ph7_array_add_strkey_elem(pIface,"unicast",pUnicast);
			ph7_value_bool(pTmp,p->OperStatus == IfOperStatusUp);
			ph7_array_add_strkey_elem(pIface,"up",pTmp);
			ph7_array_add_strkey_elem(pRet,p->AdapterName,pIface);
			ph7_context_release_value(pCtx,pIface);
			ph7_context_release_value(pCtx,pUnicast);
			ph7_context_release_value(pCtx,pTmp);
		}
		HeapFree(GetProcessHeap(),0,pAll);
	}
#else
	{
		struct ifaddrs *pAll = 0,*p;
		if( getifaddrs(&pAll) != 0 ){
			int iErr = errno;
			PH7_VmThrowWarningFmt(pCtx->pVm,"getifaddrs() failed %d: %s",iErr,strerror(iErr));
			ph7_result_bool(pCtx,0);
			return PH7_OK;
		}
		for( p = pAll ; p ; p = p->ifa_next ){
			ph7_value *pIface = ph7_array_fetch(pRet,p->ifa_name,-1);
			ph7_value *pUnicast;
			if( pIface == 0 ){
				ph7_value *pNew = ph7_context_new_array(pCtx);
				if( pNew == 0 ){
					break;
				}
				ph7_array_add_strkey_elem(pRet,p->ifa_name,pNew);
				ph7_context_release_value(pCtx,pNew);
				pIface = ph7_array_fetch(pRet,p->ifa_name,-1);
				if( pIface == 0 ){
					break;
				}
			}
			pUnicast = ph7_array_fetch(pIface,"unicast",-1);
			if( pUnicast == 0 ){
				ph7_value *pNew = ph7_context_new_array(pCtx);
				if( pNew == 0 ){
					break;
				}
				ph7_array_add_strkey_elem(pIface,"unicast",pNew);
				ph7_context_release_value(pCtx,pNew);
				pUnicast = ph7_array_fetch(pIface,"unicast",-1);
				if( pUnicast == 0 ){
					break;
				}
			}
			NetIfaceAppend(pCtx,pUnicast,(ph7_int64)p->ifa_flags,p->ifa_addr,p->ifa_netmask,
				(p->ifa_flags & IFF_BROADCAST) ? p->ifa_broadaddr : 0,
				(p->ifa_flags & IFF_POINTOPOINT) ? p->ifa_dstaddr : 0);
			if( ph7_array_fetch(pIface,"up",-1) == 0 ){
				ph7_value *pUp = ph7_context_new_scalar(pCtx);
				if( pUp ){
					ph7_value_bool(pUp,(p->ifa_flags & IFF_UP) != 0);
					ph7_array_add_strkey_elem(pIface,"up",pUp);
					ph7_context_release_value(pCtx,pUp);
				}
			}
		}
		freeifaddrs(pAll);
	}
#endif
	ph7_result_value(pCtx,pRet);
	return PH7_OK;
}
#endif /* PH7_ENABLE_NET */
