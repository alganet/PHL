/**
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "ph7.h"
#include "ph7int.h"
#include "server.h"
#if defined(PHL_ENABLE_SERVER) && !defined(PH7_ENABLE_NET)
#error "PHL_ENABLE_SERVER requires PH7_ENABLE_NET"
#endif
#if defined(PHL_ENABLE_SERVER) && defined(PH7_ENABLE_NET)
/*
 * PHL Built-in Development Server.
 * A single-threaded HTTP server for testing, similar to PHP's `php -S`.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>

#ifndef __WINNT__
#include <strings.h>
#include <limits.h>
#endif

#ifdef __WINNT__
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <io.h>
#include <direct.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <sys/stat.h>
#include <unistd.h>
#include <signal.h>
#endif

/* Maximum size of a single HTTP request (headers + body) */
#define PHL_MAX_REQUEST  (1024 * 1024)
/* Read buffer size for static files */
#define PHL_FILE_BUF     (64 * 1024)
/* Maximum path length */
#define PHL_MAX_PATH     1024

/* Shutdown flag set by signal handler */
static volatile int g_shutdown = 0;
#ifndef __WINNT__
/* Pre-forked worker pids (parent only) — signalled on shutdown so killing
 * the parent doesn't orphan workers holding the port */
static pid_t g_aWorkerPid[64];
static int g_nWorkerPid = 0;
#endif

/* Resolved interpreter path, exposed to scripts as the PHP_BINARY constant.
 * Set once in phl_serve(); the matching expand callback mirrors the CLI's
 * (PHL_PhpBinaryConst is static to phl.c, so the server keeps its own). */
static const char *g_phpBinaryPath = 0;
static void PhlServerPhpBinaryConst(ph7_value *pVal, void *pUserData)
{
	ph7_value_string(pVal, (const char *)pUserData, -1);
}
/* Define PHP_BINARY on a freshly compiled VM. Constants persist across
 * ph7_vm_reset(), so a cache-owned VM needs this only once, at compile time. */
static void DefinePhpBinary(ph7_vm *pVm)
{
	if( g_phpBinaryPath ){
		ph7_create_constant(pVm, "PHP_BINARY", PhlServerPhpBinaryConst, (void *)g_phpBinaryPath);
	}
}

#ifdef __WINNT__
static BOOL WINAPI ConsoleCtrlHandler(DWORD dwCtrlType)
{
	(void)dwCtrlType;
	g_shutdown = 1;
	return TRUE;
}
#else
static void SignalHandler(int sig)
{
	(void)sig;
	g_shutdown = 1;
}
#endif
/*
 * Install signal handlers for graceful shutdown.
 */
static void InstallSignalHandlers(void)
{
#ifdef __WINNT__
	SetConsoleCtrlHandler(ConsoleCtrlHandler, TRUE);
#else
	struct sigaction sa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = SignalHandler;
	sigaction(SIGINT, &sa, 0);
	sigaction(SIGTERM, &sa, 0);
#endif
}
/*
 * MIME type lookup table: a few of php's own map (mime_type_map.h), with its
 * types.
 */
typedef struct MimeEntry MimeEntry;
struct MimeEntry {
	const char *zExt;
	const char *zType;
};
static const MimeEntry aMime[] = {
	{ ".html", "text/html" },
	{ ".htm",  "text/html" },
	{ ".css",  "text/css" },
	{ ".js",   "application/javascript" },
	{ ".json", "application/json" },
	{ ".xml",  "application/xml" },
	{ ".txt",  "text/plain" },
	{ ".png",  "image/png" },
	{ ".jpg",  "image/jpeg" },
	{ ".jpeg", "image/jpeg" },
	{ ".gif",  "image/gif" },
	{ ".svg",  "image/svg+xml" },
	{ ".ico",  "image/vnd.microsoft.icon" },
	{ ".pdf",  "application/pdf" },
	{ ".woff", "font/woff" },
	{ ".woff2","font/woff2" },
	{ ".ttf",  "font/ttf" },
	{ 0, 0 }
};
/*
 * The type of a file by what follows the last dot of its path; 0 when the
 * map has none, and php's server then sends no Content-Type at all.
 */
static const char *GetMimeType(const char *zPath)
{
	const char *zDot;
	int i;
	zDot = strrchr(zPath, '.');
	if( zDot == 0 ){
		return 0;
	}
	for( i = 0; aMime[i].zExt != 0; i++ ){
		if(
#ifdef __WINNT__
			_stricmp(zDot, aMime[i].zExt)
#else
			strcasecmp(zDot, aMime[i].zExt)
#endif
			== 0 ){
			return aMime[i].zType;
		}
	}
	return 0;
}
/*
 * Check if a path contains directory traversal sequences.
 * Returns 1 if the path is safe, 0 if it contains "..".
 */
static int IsPathSafe(const char *zPath)
{
	const char *z = zPath;
	while( *z ){
		if( z[0] == '.' && z[1] == '.' && (z[2] == '/' || z[2] == '\\' || z[2] == 0) ){
			return 0;
		}
		z++;
	}
	return 1;
}
/*
 * Check if a file exists and is a regular file.
 * Returns 1 if it exists, 0 otherwise. Sets *pSize to the file size.
 */
static int FileExists(const char *zPath, long *pSize)
{
#ifdef __WINNT__
	WIN32_FILE_ATTRIBUTE_DATA info;
	if( !GetFileAttributesExA(zPath, GetFileExInfoStandard, &info) ){
		return 0;
	}
	if( info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ){
		return 0;
	}
	if( pSize ){
		*pSize = (long)info.nFileSizeLow;
	}
	return 1;
#else
	struct stat st;
	if( stat(zPath, &st) != 0 ){
		return 0;
	}
	if( !S_ISREG(st.st_mode) ){
		return 0;
	}
	if( pSize ){
		*pSize = (long)st.st_size;
	}
	return 1;
#endif
}
/*
 * Check if a path is a directory.
 */
static int IsDirectory(const char *zPath)
{
#ifdef __WINNT__
	DWORD attr = GetFileAttributesA(zPath);
	return (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY));
#else
	struct stat st;
	if( stat(zPath, &st) != 0 ){
		return 0;
	}
	return S_ISDIR(st.st_mode);
#endif
}
/*
 * Read the full HTTP request from a socket into a buffer.
 * Reads headers first (until \r\n\r\n), then reads the body
 * based on Content-Length if present.
 * Returns total bytes read, or -1 on error.
 */
static int ReadRequest(ph7_socket sock, char *zBuf, int nBufSize)
{
	int nTotal = 0;
	int nRead;
	char *zHeaderEnd;
	/* Read data until we find the end of headers */
	while( nTotal < nBufSize - 1 ){
		nRead = PH7_NetRecv(sock, zBuf + nTotal, nBufSize - 1 - nTotal, 0);
		if( nRead <= 0 ){
			if( nTotal == 0 ){
				return -1;
			}
			break;
		}
		nTotal += nRead;
		zBuf[nTotal] = 0;
		/* Check if we have the complete headers */
		zHeaderEnd = strstr(zBuf, "\r\n\r\n");
		if( zHeaderEnd ){
			int nHeaderLen = (int)(zHeaderEnd - zBuf) + 4;
			/* Look for Content-Length */
			const char *zCL = strstr(zBuf, "Content-Length:");
			if( zCL == 0 ){
				zCL = strstr(zBuf, "content-length:");
			}
			if( zCL ){
				int nContentLen = atoi(zCL + 15);
				int nExpected = nHeaderLen + nContentLen;
				if( nExpected > nBufSize - 1 ){
					nExpected = nBufSize - 1;
				}
				/* Read remaining body bytes */
				while( nTotal < nExpected ){
					nRead = PH7_NetRecv(sock, zBuf + nTotal, nExpected - nTotal, 0);
					if( nRead <= 0 ){
						break;
					}
					nTotal += nRead;
				}
			}
			break;
		}
	}
	zBuf[nTotal] = 0;
	return nTotal;
}
/*
 * A HEAD request: its reply carries every header and no body (php's
 * SG(request_info).headers_only).
 */
static int g_bHeadOnly = 0;
/* What the request's log line says besides the request (php_cli_server_log_response):
 * the status the response went out with, and -- when the last error was of a
 * fatal class -- ` - <message> in <file> on line <n>` */
static int g_iLogStatus = 0;
static char g_zLogSuffix[2048];
/* The last fatal-class diagnostic's log copy (`PHP Parse error:  ...`): a script
 * that did not compile leaves no VM to ask */
static char g_zLastFatalLog[2048];
/* The method the log line names when php's parser did not know it */
static const char *g_zLogMethod = 0;
/* The request being answered, as read */
static const char *g_zRequest = "";
static const char *StatusReason(int iStatus);
static int RequestProtocol(const char *zRequest);
/*
 * php's essential headers (append_essential_headers), which open every reply
 * after its status line: the request's Host (several joined by ", "), the
 * Date unless the script sent one, and Connection: close.
 */
static void SendEssentialHeaders(ph7_socket sock, int bDate)
{
	static const char *azDay[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
	static const char *azMon[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
		"Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	const char *z = g_zRequest;
	int bHost = 0;
	char zLine[128];
	int nLine;
	/* the header lines: past the request line, up to the blank line */
	while( *z && *z != '\n' ) z++;
	while( *z == '\n' ){
		const char *zVal, *zEnd;
		z++;
		if( *z == '\r' || *z == '\n' || *z == 0 ) break;
		zEnd = z;
		while( *zEnd && *zEnd != '\n' ) zEnd++;
		if( zEnd - z >= 5 && SyStrnicmp(z, "Host:", 5) == 0 ){
			zVal = z + 5;
			while( zVal < zEnd && (*zVal == ' ' || *zVal == '\t') ) zVal++;
			PH7_NetSendAll(sock, bHost ? ", " : "Host: ", bHost ? 2 : 6);
			PH7_NetSendAll(sock, zVal, (int)(zEnd - zVal - (zEnd > zVal && zEnd[-1] == '\r')));
			bHost = 1;
		}
		z = zEnd;
	}
	if( bHost ){
		PH7_NetSendAll(sock, "\r\n", 2);
	}
	if( bDate ){
		time_t now = time(0);
		struct tm tm_buf;
#ifdef __WINNT__
		gmtime_s(&tm_buf, &now);
#else
		gmtime_r(&now, &tm_buf);
#endif
		nLine = snprintf(zLine, sizeof(zLine), "Date: %s, %02d %s %04d %02d:%02d:%02d GMT\r\n",
			azDay[tm_buf.tm_wday], tm_buf.tm_mday, azMon[tm_buf.tm_mon], tm_buf.tm_year + 1900,
			tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec);
		PH7_NetSendAll(sock, zLine, nLine);
	}
	PH7_NetSendAll(sock, "Connection: close\r\n", 19);
}
/* The status line in the request's own HTTP version */
static void SendStatusLine(ph7_socket sock, int iStatus, const char *zReason)
{
	char zLine[128];
	int iProto = RequestProtocol(g_zRequest);
	int nLine = snprintf(zLine, sizeof(zLine), "HTTP/%d.%d %d %s\r\n",
		iProto / 100, iProto % 100, iStatus, zReason);
	PH7_NetSendAll(sock, zLine, nLine);
}
/*
 * Send an HTTP response with headers.
 */
static void SendResponseEx(ph7_socket sock, int iStatus, const char *zStatus,
						   const char *zContentType, const char *zExtra,
						   const void *pBody, int nBodyLen)
{
	char zHeader[512];
	int nHeader;
	g_iLogStatus = iStatus;
	SendStatusLine(sock, iStatus, zStatus);
	SendEssentialHeaders(sock, 1);
	nHeader = snprintf(zHeader, sizeof(zHeader),
		"X-Powered-By: PHP/" PHP_COMPAT_VERSION "\r\n"
		"Content-Type: %s\r\n"
		"Content-Length: %d\r\n"
		"%s"
		"\r\n",
		zContentType, nBodyLen, zExtra);
	if( nHeader > (int)sizeof(zHeader) - 1 ) nHeader = (int)sizeof(zHeader) - 1;
	PH7_NetSendAll(sock, zHeader, nHeader);
	if( pBody && nBodyLen > 0 && !g_bHeadOnly ){
		PH7_NetSendAll(sock, pBody, nBodyLen);
	}
}
static void SendResponse(ph7_socket sock, int iStatus, const char *zStatus,
						 const char *zContentType, const void *pBody, int nBodyLen)
{
	SendResponseEx(sock, iStatus, zStatus, zContentType, "", pBody, nBodyLen);
}
/*
 * Send an HTTP error response.
 */
static void SendError(ph7_socket sock, int iStatus, const char *zStatus)
{
	char zBody[256];
	int nBody;
	nBody = snprintf(zBody, sizeof(zBody),
		"<html><head><title>%d %s</title></head>"
		"<body><h1>%d %s</h1></body></html>",
		iStatus, zStatus, iStatus, zStatus);
	SendResponse(sock, iStatus, zStatus, "text/html", zBody, nBody);
}
/*
 * php's own error page (php_cli_server_send_error_page): its prologue, its
 * style sheet, and the status's heading and sentence -- a 404's names the
 * request target as sent, query included, escaped as htmlspecialchars()
 * with ENT_QUOTES and no double encoding does. A HEAD request gets the
 * headers alone, with a zero length; a 405 says what is allowed.
 */
static void SendPhpErrorPage(ph7 *pEngine, ph7_socket sock, int iStatus, const char *zRequest)
{
	static const char zCss[] = "<style>\n"
		"body { background-color: #fcfcfc; color: #333333; margin: 0; padding:0; }\n"
		"h1 { font-size: 1.5em; font-weight: normal; background-color: #9999cc; min-height:2em; line-height:2em; border-bottom: 1px inset black; margin: 0; }\n"
		"h1, p { padding-left: 10px; }\n"
		"code.url { background-color: #eeeeee; font-family:monospace; padding:0 2px;}\n"
		"</style>\n";
	const char *zReason = StatusReason(iStatus);
	const char *zSentence;
	char zLine[256];
	SyBlob sBody;
	SyBlobInit(&sBody, &pEngine->sAllocator);
	switch( iStatus ){
	case 400: zSentence = "Your browser sent a request that this server could not understand."; break;
	case 405: zSentence = "Requested method not allowed."; break;
	case 501: zSentence = "Request method not supported."; break;
	case 404: zSentence = 0; break;
	default: zSentence = "The server is temporarily unavailable."; break;
	}
	if( !g_bHeadOnly ){
		snprintf(zLine, sizeof(zLine), "<!doctype html><html><head><meta name=\"viewport\" "
			"content=\"width=device-width, initial-scale=1\"><title>%d %s</title>", iStatus, zReason);
		SyBlobAppend(&sBody, zLine, (sxu32)strlen(zLine));
		SyBlobAppend(&sBody, zCss, sizeof(zCss) - 1);
		SyBlobAppend(&sBody, "</head><body><h1>", sizeof("</head><body><h1>") - 1);
		SyBlobAppend(&sBody, zReason, (sxu32)strlen(zReason));
		SyBlobAppend(&sBody, "</h1><p>", sizeof("</h1><p>") - 1);
		if( zSentence ){
			SyBlobAppend(&sBody, zSentence, (sxu32)strlen(zSentence));
		}else{
			/* the request target: the second word of the request line */
			const char *z = zRequest, *zStart;
			while( *z && *z != ' ' ) z++;
			while( *z == ' ' ) z++;
			zStart = z;
			while( *z && *z != ' ' && *z != '\r' && *z != '\n' ) z++;
			SyBlobAppend(&sBody, "The requested resource <code class=\"url\">",
				sizeof("The requested resource <code class=\"url\">") - 1);
			PH7_HtmlSpecialCharsBlob(&sBody, zStart, (int)(z - zStart), PH7_ENT_QUOTES, 0);
			SyBlobAppend(&sBody, "</code> was not found on this server.",
				sizeof("</code> was not found on this server.") - 1);
		}
		SyBlobAppend(&sBody, "</p></body></html>", sizeof("</p></body></html>") - 1);
	}
	SendResponseEx(sock, iStatus, zReason, "text/html; charset=UTF-8",
		iStatus == 405 ? "Allow: GET, HEAD, POST\r\n" : "",
		SyBlobData(&sBody), (int)SyBlobLength(&sBody));
	SyBlobRelease(&sBody);
	/* php's error page logs strerror(errno) after the request; errno is what its
	 * path lookup's last stat left, which is a missing file every time (ENOENT's
	 * text, the same on every platform php runs on) */
	snprintf(g_zLogSuffix, sizeof(g_zLogSuffix), " - %s", "No such file or directory");
}
/*
 * Whether php's request parser (php_http_parser.c, built without its strict
 * checks) takes the request line past the method: the target -- a path or
 * `*`, or an absolute URL's scheme, host and port before one -- holds only
 * the bytes of its URL table (0x21..0x7E but # and ?, which delimit) up to
 * the space, then `H` and any four bytes, a major version 1..999, a dot, a
 * minor version 0..999 and the line's end. A target cut short by the line's
 * end is HTTP/0.9's and taken as it is.
 */
static int RequestLineWellFormed(const char *z)
{
	enum { U_START, U_SCHEMA, U_SLASH, U_SLASH2, U_HOST, U_PORT, U_PATH,
		U_QSTART, U_QUERY, U_FSTART, U_FRAG } eState = U_START;
	unsigned char c;
	int nMajor, nMinor, k;
#define URL_CHAR(ch) ((ch) > 0x20 && (ch) < 0x7F && (ch) != '#' && (ch) != '?')
	/* the method: up to the first space */
	while( *z && *z != ' ' ) z++;
	for( ;; z++ ){
		c = (unsigned char)*z;
		if( c == 0 ) return 0;
		switch( eState ){
		case U_START:
			if( c == ' ' ) continue;
			if( c == '/' || c == '*' ){ eState = U_PATH; continue; }
			if( (c | 0x20) >= 'a' && (c | 0x20) <= 'z' ){ eState = U_SCHEMA; continue; }
			return 0;
		case U_SCHEMA:
			if( (c | 0x20) >= 'a' && (c | 0x20) <= 'z' ) continue;
			if( c == ':' ){ eState = U_SLASH; continue; }
			if( c == '.' || (c >= '0' && c <= '9') ){ eState = U_HOST; continue; }
			return 0;
		case U_SLASH: eState = U_SLASH2; continue;
		case U_SLASH2: eState = U_HOST; continue;
		case U_HOST:
			if( ((c | 0x20) >= 'a' && (c | 0x20) <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' ) continue;
			if( c == ':' ){ eState = U_PORT; continue; }
			if( c == '/' ){ eState = U_PATH; continue; }
			if( c == ' ' ) break;
			return 0;
		case U_PORT:
			if( c >= '0' && c <= '9' ) continue;
			if( c == '/' ){ eState = U_PATH; continue; }
			if( c == ' ' ) break;
			return 0;
		case U_PATH:
		case U_QSTART:
		case U_QUERY:
		case U_FSTART:
		case U_FRAG:
			if( URL_CHAR(c) ){
				if( eState == U_QSTART ) eState = U_QUERY;
				else if( eState == U_FSTART ) eState = U_FRAG;
				continue;
			}
			if( c == ' ' ) break;
			if( c == '\r' || c == '\n' ) return 1;
			if( c == '?' ){
				if( eState == U_PATH ) eState = U_QSTART;
				else if( eState == U_FSTART ) eState = U_FRAG;
				continue;
			}
			if( c == '#' ){
				if( eState != U_FRAG ) eState = U_FSTART;
				continue;
			}
			return 0;
		}
		break;
	}
#undef URL_CHAR
	/* the protocol */
	while( *z == ' ' ) z++;
	if( *z != 'H' ) return 0;
	for( k = 0; k < 5; k++ ){
		if( *z++ == 0 ) return 0;
	}
	if( *z < '1' || *z > '9' ) return 0;
	for( nMajor = 0; *z >= '0' && *z <= '9'; z++ ){
		nMajor = nMajor * 10 + (*z - '0');
		if( nMajor > 999 ) return 0;
	}
	if( *z++ != '.' ) return 0;
	if( *z < '0' || *z > '9' ) return 0;
	for( nMinor = 0; *z >= '0' && *z <= '9'; z++ ){
		nMinor = nMinor * 10 + (*z - '0');
		if( nMinor > 999 ) return 0;
	}
	return *z == '\n' || (z[0] == '\r' && z[1] == '\n');
}
/*
 * The request methods php's request parser knows (php_http_parser.c's
 * method_strings); its server answers any other with 501.
 */
static int KnownRequestMethod(const char *zMethod)
{
	static const char *azMethod[] = {
		"DELETE", "GET", "HEAD", "POST", "PUT", "PATCH", "CONNECT", "OPTIONS", "TRACE",
		"COPY", "LOCK", "MKCOL", "MOVE", "MKCALENDAR", "PROPFIND", "PROPPATCH", "SEARCH",
		"UNLOCK", "REPORT", "MKACTIVITY", "CHECKOUT", "MERGE", "M-SEARCH", "NOTIFY",
		"SUBSCRIBE", "UNSUBSCRIBE",
	};
	size_t i;
	for( i = 0; i < sizeof(azMethod) / sizeof(azMethod[0]); i++ ){
		if( strcmp(azMethod[i], zMethod) == 0 ){
			return 1;
		}
	}
	return 0;
}
/*
 * Map a status code to a reason phrase: php's own table (http_status_codes.h),
 * and its placeholder for a code it has no phrase for.
 */
static const char *StatusReason(int iStatus)
{
	static const struct { int iCode; const char *zReason; } aReason[] = {
		{ 100, "Continue" }, { 101, "Switching Protocols" }, { 200, "OK" }, { 201, "Created" },
		{ 202, "Accepted" }, { 203, "Non-Authoritative Information" }, { 204, "No Content" },
		{ 205, "Reset Content" }, { 206, "Partial Content" }, { 300, "Multiple Choices" },
		{ 301, "Moved Permanently" }, { 302, "Found" }, { 303, "See Other" },
		{ 304, "Not Modified" }, { 305, "Use Proxy" }, { 307, "Temporary Redirect" },
		{ 308, "Permanent Redirect" }, { 400, "Bad Request" }, { 401, "Unauthorized" },
		{ 402, "Payment Required" }, { 403, "Forbidden" }, { 404, "Not Found" },
		{ 405, "Method Not Allowed" }, { 406, "Not Acceptable" },
		{ 407, "Proxy Authentication Required" }, { 408, "Request Timeout" }, { 409, "Conflict" },
		{ 410, "Gone" }, { 411, "Length Required" }, { 412, "Precondition Failed" },
		{ 413, "Request Entity Too Large" }, { 414, "Request-URI Too Long" },
		{ 415, "Unsupported Media Type" }, { 416, "Requested Range Not Satisfiable" },
		{ 417, "Expectation Failed" }, { 426, "Upgrade Required" }, { 428, "Precondition Required" },
		{ 429, "Too Many Requests" }, { 431, "Request Header Fields Too Large" },
		{ 451, "Unavailable For Legal Reasons" }, { 500, "Internal Server Error" },
		{ 501, "Not Implemented" }, { 502, "Bad Gateway" }, { 503, "Service Unavailable" },
		{ 504, "Gateway Timeout" }, { 505, "HTTP Version Not Supported" },
		{ 506, "Variant Also Negotiates" }, { 511, "Network Authentication Required" },
	};
	size_t i;
	for( i = 0; i < sizeof(aReason) / sizeof(aReason[0]); i++ ){
		if( aReason[i].iCode == iStatus ){
			return aReason[i].zReason;
		}
	}
	return "Unknown Status Code";
}
/*
 * The request's HTTP version as php's parser keeps it (major*100+minor): the
 * version a reply's status line is written in.
 */
static int RequestProtocol(const char *zRequest)
{
	const char *z = zRequest;
	while( *z && *z != '\r' && *z != '\n' ){
		if( z[0] == 'H' && strncmp(z, "HTTP/", 5) == 0 && z[5] >= '0' && z[5] <= '9'
		 && z[6] == '.' && z[7] >= '0' && z[7] <= '9' ){
			return (z[5] - '0') * 100 + (z[7] - '0');
		}
		z++;
	}
	return 101;
}
/*
 * Send an HTTP response using the VM's response headers and status code.
 * Falls back to Content-Type: text/html if the script didn't set one.
 */
/*
 * State passed to the response header callback.
 */
typedef struct VmResponseCtx VmResponseCtx;
struct VmResponseCtx {
	ph7_socket sock;
	int bHasContentType;
};
/* Whether the script sent its own Date (php's test: a line longer than the
 * name, opening with it) */
static int VmResponseDateCB(const char *zLine, unsigned int nLine, void *pUserData)
{
	if( nLine > 5 && SyStrnicmp(zLine, "Date:", 5) == 0 ){
		*(int *)pUserData = 1;
	}
	return PH7_OK;
}
/* One header line, as the script wrote it. The name is what precedes its colon. */
static int VmResponseLineCB(const char *zLine, unsigned int nLine, void *pUserData)
{
	VmResponseCtx *pCtx = (VmResponseCtx *)pUserData;
	unsigned int nName = 0;
	while( nName < nLine && zLine[nName] != ':' ){
		nName++;
	}
	PH7_NetSendAll(pCtx->sock, zLine, (int)nLine);
	PH7_NetSendAll(pCtx->sock, "\r\n", 2);
	if( nName < nLine ){
		if( nName == 12 && SyStrnicmp(zLine, "Content-Type", 12) == 0 ){
			pCtx->bHasContentType = 1;
		}
	}
	return PH7_OK;
}
static void SendVmResponse(ph7_socket sock, ph7_vm *pVm, int iProto,
							const void *pPre, int nPre,
							const void *pBody, int nBodyLen)
{
	const char *zStatusLine = 0;
	unsigned int nStatusLine = 0;
	int iStatus;
	VmResponseCtx sCtx;
	char zLine[512];
	int nLine;
	iStatus = 200;
	ph7_vm_config(pVm, PH7_VM_CONFIG_RESPONSE_STATUS, &iStatus);
	g_iLogStatus = iStatus ? iStatus : 200;
	/* php's log line names an error of a fatal class the script ended with */
	if( pVm->nLastErrType & (1 | 4 | 16 | 64 | 256 | 4096) ){
		snprintf(g_zLogSuffix, sizeof(g_zLogSuffix), " - %.*s in %.*s on line %u",
			(int)SyBlobLength(&pVm->sLastErrMsg), (const char *)SyBlobData(&pVm->sLastErrMsg),
			(int)SyBlobLength(&pVm->sLastErrFile), (const char *)SyBlobData(&pVm->sLastErrFile),
			pVm->nLastErrLine);
	}
	/* Status line: the one the script wrote, as written, else php's from the
	 * code, in the request's own HTTP version. */
	ph7_vm_config(pVm, PH7_VM_CONFIG_RESPONSE_STATUS_LINE, &zStatusLine, &nStatusLine);
	if( nStatusLine > 0 ){
		/* (the code the line carries is the one the log names) */
		unsigned int k = 0;
		while( k < nStatusLine && zStatusLine[k] != ' ' ) k++;
		if( k + 3 < nStatusLine ){
			int iLine = atoi(&zStatusLine[k + 1]);
			if( iLine > 0 ){
				g_iLogStatus = iLine;
			}
		}
		PH7_NetSendAll(sock, zStatusLine, (int)nStatusLine);
		PH7_NetSendAll(sock, "\r\n", 2);
	}else{
		nLine = snprintf(zLine, sizeof(zLine), "HTTP/%d.%d %d %s\r\n",
			iProto / 100, iProto % 100, iStatus ? iStatus : 200, StatusReason(iStatus ? iStatus : 200));
		if( nLine > (int)sizeof(zLine) ) nLine = (int)sizeof(zLine);
		PH7_NetSendAll(sock, zLine, nLine);
	}
	{
		int bScriptDate = 0;
		ph7_vm_config(pVm, PH7_VM_CONFIG_RESPONSE_LINES, VmResponseDateCB, &bScriptDate);
		SendEssentialHeaders(sock, !bScriptDate);
	}
	/* Script-set headers via callback */
	sCtx.sock = sock;
	sCtx.bHasContentType = 0;
	ph7_vm_config(pVm, PH7_VM_CONFIG_RESPONSE_LINES, VmResponseLineCB, &sCtx);
	/* php's default Content-type when the script never set one */
	if( !sCtx.bHasContentType ){
		const char *zType = 0;
		unsigned int nType = 0;
		ph7_vm_config(pVm, PH7_VM_CONFIG_DEFAULT_CONTENT_TYPE, &zType, &nType);
		if( nType > 0 ){
			PH7_NetSendAll(sock, "Content-type: ", 14);
			PH7_NetSendAll(sock, zType, (int)nType);
			PH7_NetSendAll(sock, "\r\n", 2);
		}
	}
	/* No length of its own: the closed connection ends the body, and one the
	 * script sent went out with its headers */
	PH7_NetSendAll(sock, "\r\n", 2);
	/* Body */
	if( g_bHeadOnly ){
		return;
	}
	if( pPre && nPre > 0 ){
		PH7_NetSendAll(sock, pPre, nPre);
	}
	if( pBody && nBodyLen > 0 ){
		PH7_NetSendAll(sock, pBody, nBodyLen);
	}
}
/*
 * Serve a static file.
 */
static int ServeStaticFile(ph7_socket sock, const char *zPath, long nFileSize)
{
	const char *zMime;
	char zHeader[512];
	char zFileBuf[PHL_FILE_BUF];
	FILE *pFile;
	int nHeader;
	size_t nRead;
	zMime = GetMimeType(zPath);
#ifdef __WINNT__
	if( fopen_s(&pFile, zPath, "rb") != 0 ) pFile = 0;
#else
	pFile = fopen(zPath, "rb");
#endif
	if( pFile == 0 ){
		/* php's server answers a file it cannot open as one it cannot find */
		return 0;
	}
	/* php names a text type's charset */
	g_iLogStatus = 200;
	SendStatusLine(sock, 200, "OK");
	SendEssentialHeaders(sock, 1);
	nHeader = snprintf(zHeader, sizeof(zHeader),
		"%s%s%s%s"
		"Content-Length: %ld\r\n"
		"\r\n",
		zMime ? "Content-Type: " : "", zMime ? zMime : "",
		zMime && strncmp(zMime, "text/", 5) == 0 ? "; charset=UTF-8" : "",
		zMime ? "\r\n" : "", nFileSize);
	PH7_NetSendAll(sock, zHeader, nHeader);
	while( !g_bHeadOnly && (nRead = fread(zFileBuf, 1, sizeof(zFileBuf), pFile)) > 0 ){
		if( PH7_NetSendAll(sock, zFileBuf, (int)nRead) != PH7_OK ){
			break;
		}
	}
	fclose(pFile);
	return 1;
}
/*
 * The request target as sent (what php's log line names), up to its space.
 */
static void ExtractRequestTarget(const char *z, char *zOut, int nOut)
{
	int i;
	while( *z && *z != ' ' ) z++;
	while( *z == ' ' ) z++;
	for( i = 0; *z && *z != ' ' && *z != '\r' && *z != '\n' && i < nOut - 1; z++, i++ ){
		zOut[i] = *z;
	}
	zOut[i] = 0;
}
/*
 * The request method, and the path php's server resolves (its parser's path
 * part of the target, through normalize_vpath): an absolute URL's scheme,
 * host and port dropped, cut at its query or fragment, raw-URL-decoded, its
 * slashes collapsed and its `.` and `..` segments resolved (never above the
 * root). *pbNul is set when the decoded path held a NUL (cut there). An
 * absolute URL with no path leaves zPath empty.
 */
static void ExtractRequestLine(const char *zRequest, char *zMethod, int nMethodSize,
							   char *zPath, int nPathSize, int *pbNul)
{
	const char *z = zRequest;
	char *zOut, *zEnd, *p;
	int i, n;
	/* Extract method */
	for( i = 0; *z && *z != ' ' && i < nMethodSize - 1; z++, i++ ){
		zMethod[i] = *z;
	}
	zMethod[i] = 0;
	while( *z && *z != ' ' ) z++;
	while( *z == ' ' ) z++;
	*pbNul = 0;
	zPath[0] = 0;
	if( ((unsigned char)*z | 0x20) >= 'a' && ((unsigned char)*z | 0x20) <= 'z' ){
		/* scheme, then (php skips them unchecked) the two bytes after its
		 * colon, the host and the port */
		while( ((unsigned char)*z | 0x20) >= 'a' && ((unsigned char)*z | 0x20) <= 'z' ) z++;
		if( *z == ':' ){
			z++;
			for( i = 0; i < 2 && *z; i++ ) z++;
		}
		while( (((unsigned char)*z | 0x20) >= 'a' && ((unsigned char)*z | 0x20) <= 'z')
			|| (*z >= '0' && *z <= '9') || *z == '.' || *z == '-' ) z++;
		if( *z == ':' ){
			z++;
			while( *z >= '0' && *z <= '9' ) z++;
		}
		if( *z != '/' ){
			return;
		}
	}
	/* the path, raw-URL-decoded */
	zOut = zPath;
	for( n = 0; *z && *z != '?' && *z != '#' && *z != ' ' && *z != '\r' && *z != '\n' && n < nPathSize - 1; z++ ){
		char c = *z;
		if( c == '%' && isxdigit((unsigned char)z[1]) && isxdigit((unsigned char)z[2]) ){
			char zHex[3];
			zHex[0] = z[1];
			zHex[1] = z[2];
			zHex[2] = 0;
			c = (char)strtol(zHex, 0, 16);
			z += 2;
		}
#ifdef __WINNT__
		if( c == '\\' ) c = '/';
#endif
		if( c == 0 ){
			/* a C path ends here, as php's stat() of it does */
			*pbNul = 1;
			break;
		}
		zOut[n++] = c;
	}
	zOut[n] = 0;
	/* normalize_vpath: collapse the leading slashes to one, then walk the
	 * segments */
	zEnd = zPath + n;
	p = zPath;
	if( p < zEnd && *p == '/' ){
		char *q = p;
		while( q < zEnd && *q == '/' ) q++;
		memmove(++p, q, (size_t)(zEnd - q));
		zEnd -= q - p;
	}
	while( p < zEnd ){
		char *q = p;
		while( q < zEnd && *q != '/' ) q++;
		if( q - p == 2 && p[0] == '.' && p[1] == '.' ){
			if( p > zPath ){
				--p;
				for( ;; ){
					if( p == zPath ){
						if( *p == '/' ) p++;
						break;
					}
					if( *(--p) == '/' ){
						p++;
						break;
					}
				}
			}
			while( q < zEnd && *q == '/' ) q++;
			memmove(p, q, (size_t)(zEnd - q));
			zEnd -= q - p;
		}else if( q - p == 1 && p[0] == '.' ){
			while( q < zEnd && *q == '/' ) q++;
			memmove(p, q, (size_t)(zEnd - q));
			zEnd -= q - p;
		}else if( q < zEnd ){
			char *r = q;
			while( r < zEnd && *r == '/' ) r++;
			p = q + 1;
			memmove(p, r, (size_t)(zEnd - r));
			zEnd -= r - p;
		}else{
			p = q;
		}
	}
	*zEnd = 0;
}
/*
 * php's walk from a request path to the file that answers it
 * (php_cli_server_request_translate_vpath): the longest prefix of the path
 * that names something under the document root wins, and what is left after
 * it is the PATH_INFO. A directory answers with its index.php, else its
 * index.html, else nothing -- so an unknown path falls back to the nearest
 * directory above it that has an index. zFile gets the file, zVpath the
 * SCRIPT_NAME (the request's spelling of it), zPathInfo the rest. Returns 1
 * for a file, 0 for nothing, -1 for a path that climbs out of the root.
 * Each buffer must be at least PHL_MAX_PATH bytes.
 */
static int TranslatePath(const char *zDocRoot, const char *zUri, char *zFile,
						 char *zVpath, char *zPathInfo)
{
	static const char * const azIndex[] = { "index.php", "index.html" };
	char zFull[PHL_MAX_PATH];
	int nRoot = (int)strlen(zDocRoot);
	int q, i, n;
	zFile[0] = zVpath[0] = zPathInfo[0] = 0;
	if( !IsPathSafe(zUri) ){
		return -1;
	}
	n = (int)strlen(zUri);
	if( nRoot + n + 2 > PHL_MAX_PATH - (int)sizeof("index.html") ){
		return 0;
	}
	memcpy(zFull, zDocRoot, nRoot);
	q = nRoot;
	if( zUri[0] != '/' ){
		zFull[q++] = '/';
	}
	memcpy(zFull + q, zUri, n + 1);
	memcpy(zFile, zFull, sizeof(zFull));
	q = (int)strlen(zFile);
	for(;;){
		zFile[q] = 0;
		if( IsDirectory(zFile) ){
			if( q > 0 && zFile[q-1] != '/' && zFile[q-1] != '\\' ){
				zFile[q++] = '/';
			}
			for( i = 0; i < 2; i++ ){
				memcpy(zFile + q, azIndex[i], strlen(azIndex[i]) + 1);
				if( FileExists(zFile, 0) ){
					break;
				}
			}
			if( i == 2 ){
				return 0;
			}
			break;
		}
		if( FileExists(zFile, 0) ){
			break;
		}
		if( q <= nRoot ){
			return 0;
		}
		/* Not there: the last segment moves over into the PATH_INFO. */
		while( q > nRoot && zFull[--q] != '/' ){}
		memcpy(zPathInfo, zFull + q, strlen(zFull + q) + 1);
	}
	memcpy(zVpath, zFile + nRoot, strlen(zFile + nRoot) + 1);
	return 1;
}
/*
 * Check if a filename ends with ".php" (case-insensitive).
 */
static int IsPhpFile(const char *zPath)
{
	int n = (int)strlen(zPath);
	if( n < 4 ){
		return 0;
	}
	return (
#ifdef __WINNT__
		_stricmp(zPath + n - 4, ".php")
#else
		strcasecmp(zPath + n - 4, ".php")
#endif
		== 0);
}
/*
 * Return a file's last-modification time as a comparable integer (0 on error).
 * Used to invalidate the compiled-VM cache when a script is edited, preserving
 * the dev-server expectation that reloading picks up source changes.
 */
static long long GetFileMtime(const char *zPath)
{
#ifdef __WINNT__
	WIN32_FILE_ATTRIBUTE_DATA info;
	if( !GetFileAttributesExA(zPath, GetFileExInfoStandard, &info) ){
		return 0;
	}
	return ((long long)info.ftLastWriteTime.dwHighDateTime << 32)
		| (long long)info.ftLastWriteTime.dwLowDateTime;
#else
	struct stat st;
	if( stat(zPath, &st) != 0 ){
		return 0;
	}
	return (long long)st.st_mtime;
#endif
}
/* The process environment: php -S fills $_ENV from it (variables_order E). */
static char **PhlServerEnviron(void)
{
#ifdef __WINNT__
	return _environ;
#else
	extern char **environ;
	return environ;
#endif
}
/* ---- Compiled-VM reuse cache ------------------------------------------------
 * Compilation dominates the per-request cost (the on-hardware profile measured
 * 167 of 197 ms/request in compile). We therefore compile each script once and
 * re-execute it per request, calling ph7_vm_reset() in between to clear all
 * per-execution state (globals, superglobals, statics, output, ...). The cache
 * is keyed by the resolved filesystem path and is safe without locking because
 * the dev server is single-threaded. Set PHL_NO_REUSE=1 to fall back to the old
 * compile-per-request behaviour (useful for diffing). */
#define PHL_VM_CACHE_SIZE 16
typedef struct PhlVmCacheEntry {
	char zPath[PHL_MAX_PATH]; /* Resolved script path ("" = empty slot) */
	ph7_vm *pVm;              /* Compiled, reusable VM */
	unsigned long nUse;       /* Last-use clock for LRU eviction */
	long long nMtime;         /* Source mtime when compiled (cache invalidation) */
} PhlVmCacheEntry;
static PhlVmCacheEntry g_vmCache[PHL_VM_CACHE_SIZE];
static unsigned long g_vmCacheClock = 0;
static int g_vmReuse = 1;

/*
 * Acquire a ready-to-execute VM for zPath. On a cache hit the VM is reset and
 * reused; on a miss it is compiled and cached (evicting the least-recently-used
 * entry when full). Returns NULL on compile error. On success *pbCached tells
 * the caller whether the VM is cache-owned (do NOT release it) or a throwaway
 * (release after use, e.g. when reuse is disabled).
 */
static ph7_vm *AcquireScriptVm(ph7 *pEngine, const char *zPath, int *pbCached)
{
	int i, iFree = -1, iLru = -1;
	ph7_vm *pVm = 0;
	long long nMtime;
	if( !g_vmReuse ){
		*pbCached = 0;
		if( ph7_compile_file(pEngine, zPath, &pVm, 0) != PH7_OK ){
			return 0;
		}
		DefinePhpBinary(pVm);
		return pVm;
	}
	nMtime = GetFileMtime(zPath);
	for( i = 0 ; i < PHL_VM_CACHE_SIZE ; i++ ){
		if( g_vmCache[i].pVm == 0 ){
			if( iFree < 0 ){ iFree = i; }
			continue;
		}
		if( strcmp(g_vmCache[i].zPath, zPath) == 0 ){
			/* Hit: reuse only if the source is unchanged on disk (dev-server
			 * live-edit) and the reset succeeds; otherwise drop and recompile. */
			if( g_vmCache[i].nMtime == nMtime
			 && ph7_vm_reset(g_vmCache[i].pVm) == PH7_OK ){
				g_vmCache[i].nUse = ++g_vmCacheClock;
				*pbCached = 1;
				return g_vmCache[i].pVm;
			}
			ph7_vm_release(g_vmCache[i].pVm);
			g_vmCache[i].pVm = 0;
			g_vmCache[i].zPath[0] = '\0';
			iFree = i;
			break;
		}
		if( iLru < 0 || g_vmCache[i].nUse < g_vmCache[iLru].nUse ){
			iLru = i;
		}
	}
	/* Miss: compile a fresh VM. */
	if( ph7_compile_file(pEngine, zPath, &pVm, 0) != PH7_OK ){
		*pbCached = 0;
		return 0;
	}
	DefinePhpBinary(pVm);
	if( iFree < 0 ){
		/* Cache full: evict the least-recently-used entry. */
		ph7_vm_release(g_vmCache[iLru].pVm);
		iFree = iLru;
	}
	snprintf(g_vmCache[iFree].zPath, sizeof(g_vmCache[iFree].zPath), "%s", zPath);
	g_vmCache[iFree].pVm = pVm;
	g_vmCache[iFree].nUse = ++g_vmCacheClock;
	g_vmCache[iFree].nMtime = nMtime;
	*pbCached = 1;
	return pVm;
}
/*
 * Release every cached VM. Called at server shutdown.
 */
static void ReleaseVmCache(void)
{
	int i;
	for( i = 0 ; i < PHL_VM_CACHE_SIZE ; i++ ){
		if( g_vmCache[i].pVm ){
			ph7_vm_release(g_vmCache[i].pVm);
			g_vmCache[i].pVm = 0;
			g_vmCache[i].zPath[0] = '\0';
		}
	}
}
/*
 * The VM's error stream under the server: the log copy of a diagnostic goes to
 * the server's own log (stderr), stamped like a request line, as php -S logs it
 * (sapi_cli_server_log_message). Without it the copy fell back to the program
 * output, which here is the response body.
 */
static int ServerErrConsumer(const void *pOut, unsigned int nLen, void *pUserData)
{
	time_t now;
	struct tm tm_buf;
	char zTime[64];
	(void)pUserData;
	while( nLen > 0 && (((const char *)pOut)[nLen-1] == '\n' || ((const char *)pOut)[nLen-1] == '\r') ){
		nLen--;
	}
	if( nLen == 0 ){
		return PH7_OK;
	}
	time(&now);
#ifdef __WINNT__
	localtime_s(&tm_buf, &now);
#else
	localtime_r(&now, &tm_buf);
#endif
	strftime(zTime, sizeof(zTime), "%a %b %d %H:%M:%S %Y", &tm_buf);
	fprintf(stderr, "[%s] %.*s\n", zTime, (int)nLen, (const char *)pOut);
	if( (nLen > 20 && strncmp((const char *)pOut, "PHP Parse error:  ", 18) == 0)
	 || (nLen > 20 && strncmp((const char *)pOut, "PHP Fatal error:  ", 18) == 0) ){
		unsigned int nKeep = nLen < sizeof(g_zLastFatalLog) - 1 ? nLen : (unsigned int)sizeof(g_zLastFatalLog) - 1;
		memcpy(g_zLastFatalLog, pOut, nKeep);
		g_zLastFatalLog[nKeep] = 0;
	}
	return PH7_OK;
}
/*
 * Run a request's script the way php_execute_script does outside the CLI: from
 * the script's own directory (VCWD_CHDIR_FILE), so getcwd() and a relative
 * fopen() see where the script lives. The server's own directory comes back
 * afterwards, since a relative router path is resolved against it.
 */
static void ExecInScriptDir(ph7_vm *pVm, const char *zScript)
{
	char zSaved[PHL_MAX_PATH];
	char zDir[PHL_MAX_PATH];
	int n = (int)strlen(zScript), bSaved;
#ifdef __WINNT__
	bSaved = _getcwd(zSaved, (int)sizeof(zSaved)) != 0;
#else
	bSaved = getcwd(zSaved, sizeof(zSaved)) != 0;
#endif
	while( n > 0 && zScript[n-1] != '/' && zScript[n-1] != '\\' ){
		n--;
	}
	if( bSaved && n > 0 && n < (int)sizeof(zDir) ){
		memcpy(zDir, zScript, (size_t)n);
		zDir[n > 1 ? n - 1 : n] = 0;
#ifdef __WINNT__
		if( n == 3 && zDir[1] == ':' ){
			zDir[2] = '\\';
			zDir[3] = 0;
		}
		bSaved = _chdir(zDir) == 0;
#else
		bSaved = chdir(zDir) == 0;
#endif
	}else{
		bSaved = 0;
	}
	ph7_vm_exec(pVm, 0);
	if( bSaved ){
#ifdef __WINNT__
		(void)_chdir(zSaved);
#else
		if( chdir(zSaved) != 0 ){ /* nothing better to do */ }
#endif
	}
}
/*
 * What a failed compile displayed. php compiles the requested script inside
 * the request, so a parse error is that request's answer: its display copy
 * is the body of a 200, or -- with display off -- a bare 500. This server
 * compiles before the request starts, so the engine's compile-time output
 * stream is caught here and answered with afterwards.
 */
static char *g_zCompileOut = 0;
static size_t g_nCompileOut = 0, g_nCompileCap = 0;
/*
 * What a router that declined the request printed. php runs the router and
 * then the requested script as ONE request, so that output is the start of
 * the script's body -- or, ahead of a file or an error page, goes out first.
 */
static char *g_zRouterOut = 0;
static size_t g_nRouterOut = 0;
static int ServerCompileCapture(const void *pOut, unsigned int nLen, void *pUserData)
{
	(void)pUserData;
	if( g_nCompileOut + nLen > g_nCompileCap ){
		size_t nNew = (g_nCompileOut + nLen) * 2 + 256;
		char *zNew = (char *)realloc(g_zCompileOut, nNew);
		if( zNew == 0 ){
			return PH7_OK;
		}
		g_zCompileOut = zNew;
		g_nCompileCap = nNew;
	}
	memcpy(g_zCompileOut + g_nCompileOut, pOut, nLen);
	g_nCompileOut += nLen;
	return PH7_OK;
}
/*
 * What the modules' startup displays, before there is any request: the
 * server's own standard output.
 */
static int StartupOutput(const void *pOutput, unsigned int nLen, void *pUserData)
{
	(void)pUserData;
	fwrite(pOutput, 1, nLen, stdout);
	fflush(stdout);
	return PH7_OK;
}
/*
 * Answer a request whose script did not compile, as php's request would have
 * ended (php_error_cb's bail-out): the response a fresh request starts with
 * (X-Powered-By, the default Content-type), carrying what the compile
 * displayed -- or, with nothing displayed, "HTTP/1.0 500 Internal Server
 * Error" and no body.
 */
static void SendCompileFailure(ph7 *pEngine, ph7_socket client, const char *zRawRequest, int nRequestLen)
{
	static const char zLine[] = "HTTP/1.0 500 Internal Server Error";
	ph7_vm *pVm = 0;
	if( ph7_compile_v2(pEngine, "", 0, &pVm, 0) != PH7_OK || pVm == 0 ){
		SendError(client, 500, "Internal Server Error");
		return;
	}
	ph7_vm_config(pVm, PH7_VM_CONFIG_HTTP_REQUEST, zRawRequest, nRequestLen);
	if( g_nCompileOut == 0 ){
		PH7_VmSetStatusLine(pVm, zLine, sizeof(zLine) - 1);
	}
	if( g_zLastFatalLog[0] ){
		/* `PHP Parse error:  <message> in <file> on line <n>`: the part after the
		 * label is what php's log line appends */
		const char *zRest = strstr(g_zLastFatalLog, ":  ");
		if( zRest ){
			snprintf(g_zLogSuffix, sizeof(g_zLogSuffix), " - %s", zRest + 3);
		}
	}
	SendVmResponse(client, pVm, RequestProtocol(zRawRequest), g_zRouterOut, (int)g_nRouterOut,
		g_zCompileOut, (int)g_nCompileOut);
	ph7_vm_release(pVm);
}
/*
 * Execute a PHP script and send its output as an HTTP response.
 * pEngine is the shared engine instance.
 * zFilePath is the resolved filesystem path to the PHP file.
 * zRawRequest/nRequestLen is the raw HTTP request for superglobal population.
 * The additional server attributes are set from the request context.
 */
static void ExecutePhpScript(ph7 *pEngine, ph7_socket client,
							 const char *zFilePath, const char *zScriptName,
							 const char *zPathInfo,
							 const char *zRawRequest, int nRequestLen,
							 const char *zHost, int iPort, const char *zDocRoot,
							 const char *zRemoteAddr, int iRemotePort)
{
	ph7_vm *pVm = 0;
	const void *pOutput;
	unsigned int nOutputLen;
	char zPortBuf[16];
	char zRemotePortBuf[16];
	int bCached = 0;
	g_nCompileOut = 0;
	pVm = AcquireScriptVm(pEngine, zFilePath, &bCached);
	if( pVm == 0 ){
		SendCompileFailure(pEngine, client, zRawRequest, nRequestLen);
		return;
	}
	/* Feed the raw HTTP request to populate $_SERVER, $_GET, $_POST, etc. */
	ph7_vm_config(pVm, PH7_VM_CONFIG_HTTP_REQUEST, zRawRequest, nRequestLen);
	ph7_vm_config(pVm, PH7_VM_CONFIG_ERR_STREAM, ServerErrConsumer, (void *)0);
	/* Set additional $_SERVER attributes */
	snprintf(zPortBuf, sizeof(zPortBuf), "%d", iPort);
	snprintf(zRemotePortBuf, sizeof(zRemotePortBuf), "%d", iRemotePort);
	ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SERVER_SOFTWARE", "PHL/" PH7_VERSION " (Development Server)", -1);
	ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SERVER_NAME", zHost, -1);
	ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SERVER_PORT", zPortBuf, -1);
	ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "DOCUMENT_ROOT", zDocRoot, -1);
	ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SCRIPT_FILENAME", zFilePath, -1);
	ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SCRIPT_NAME", zScriptName, -1);
	if( zPathInfo[0] ){
		char zSelf[2 * PHL_MAX_PATH];
		ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "PATH_INFO", zPathInfo, -1);
		snprintf(zSelf, sizeof(zSelf), "%s%s", zScriptName, zPathInfo);
		ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "PHP_SELF", zSelf, -1);
	}else{
		ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "PHP_SELF", zScriptName, -1);
	}
	ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "REMOTE_ADDR", zRemoteAddr, -1);
	ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "REMOTE_PORT", zRemotePortBuf, -1);
	ph7_vm_config(pVm, PH7_VM_CONFIG_HTTP_SERVER_DONE, PhlServerEnviron());
	ph7_vm_config(pVm, PH7_VM_CONFIG_ERR_REPORT);
	/* Execute the script (output accumulates in the VM's internal buffer) */
	ExecInScriptDir(pVm, zFilePath);
	/* Extract accumulated output */
	pOutput = 0;
	nOutputLen = 0;
	ph7_vm_config(pVm, PH7_VM_CONFIG_EXTRACT_OUTPUT, &pOutput, &nOutputLen);
	/* Send the response using VM-set headers and status code */
	SendVmResponse(client, pVm, RequestProtocol(zRawRequest), g_zRouterOut, (int)g_nRouterOut,
		pOutput, (int)nOutputLen);
	/* Cache-owned VMs are kept for reuse; throwaways are released. */
	if( !bCached ){
		ph7_vm_release(pVm);
	}
}
/*
 * php -S's request when the router returns false and the request names a
 * script: the script runs next in the SAME request (php_cli_server_dispatch
 * after the router), from its own directory -- the router's variables,
 * functions, constants and headers all still there. The VM asks this once the
 * router has run.
 */
typedef struct RouterNext RouterNext;
struct RouterNext {
	const char *zDocRoot;
	const char *zUri;
	int bRan;
	char zFile[PHL_MAX_PATH];
};
static const char *RouterNextScript(ph7_vm *pVm, void *pUserData)
{
	RouterNext *p = (RouterNext *)pUserData;
	ph7_value *pRet = 0;
	char zVpath[PHL_MAX_PATH];
	char zPathInfo[PHL_MAX_PATH];
	char zDir[PHL_MAX_PATH];
	long nSize;
	int n;
	ph7_vm_config(pVm, PH7_VM_CONFIG_EXEC_VALUE, &pRet);
	if( pRet == 0 || !ph7_value_is_bool(pRet) || ph7_value_to_bool(pRet) ){
		return 0;
	}
	if( p->zUri[0] == 0 || TranslatePath(p->zDocRoot, p->zUri, p->zFile, zVpath, zPathInfo) <= 0
	 || !FileExists(p->zFile, &nSize) || !IsPhpFile(zVpath) ){
		return 0;
	}
	/* php_execute_script's VCWD_CHDIR_FILE (ExecInScriptDir puts the server's
	 * own directory back once the request is over) */
	n = (int)strlen(p->zFile);
	while( n > 0 && p->zFile[n-1] != '/' && p->zFile[n-1] != '\\' ){
		n--;
	}
	if( n > 0 && n < (int)sizeof(zDir) ){
		memcpy(zDir, p->zFile, (size_t)n);
		zDir[n > 1 ? n - 1 : n] = 0;
#ifdef __WINNT__
		if( n == 3 && zDir[1] == ':' ){
			zDir[2] = '\\';
			zDir[3] = 0;
		}
		(void)_chdir(zDir);
#else
		if( chdir(zDir) != 0 ){ /* the script still runs */ }
#endif
	}
	p->bRan = 1;
	return p->zFile;
}
/*
 * Handle a single HTTP request.
 */
static int HandleRequest(ph7 *pEngine, ph7_socket client,
						  const char *zDocRoot, const char *zRouter,
						  const char *zHost, int iPort,
						  const char *zRawRequest, int nRequestLen,
						  const char *zRemoteAddr, int iRemotePort)
{
	char zMethod[16];
	char zUri[PHL_MAX_PATH];
	char zFilePath[PHL_MAX_PATH];
	char zVpath[PHL_MAX_PATH];
	char zPathInfo[PHL_MAX_PATH];
	long nFileSize;
	int rc, bFound, bNul;
	/* Extract request line */
	ExtractRequestLine(zRawRequest, zMethod, sizeof(zMethod), zUri, sizeof(zUri), &bNul);
	g_zRequest = zRawRequest;
	/* php's parser refuses a method that does not open with a capital letter
	 * (the connection closes with no reply), and its server answers one it
	 * does not know with 501 */
	g_bHeadOnly = 0;
	if( zMethod[0] < 'A' || zMethod[0] > 'Z' || !RequestLineWellFormed(zRawRequest) ){
		return -1;
	}
	if( !KnownRequestMethod(zMethod) ){
		g_zLogMethod = "NOTIMPLEMENTED";   /* php_http_method_str() of its unknown method */
		SendPhpErrorPage(pEngine, client, 501, zRawRequest);
		return 501;
	}
	g_bHeadOnly = strcmp(zMethod, "HEAD") == 0;
	/* Try router script first (if configured) */
	if( zRouter && zRouter[0] ){
		ph7_vm *pVm = 0;
		ph7_value *pRetVal;
		int bCached = 0;
		RouterNext sNext;
		char zPortBuf[16];
		char zRemotePortBuf[16];
		pVm = AcquireScriptVm(pEngine, zRouter, &bCached);
		if( pVm != 0 ){
			ph7_vm_config(pVm, PH7_VM_CONFIG_HTTP_REQUEST, zRawRequest, nRequestLen);
			ph7_vm_config(pVm, PH7_VM_CONFIG_ERR_STREAM, ServerErrConsumer, (void *)0);
			snprintf(zPortBuf, sizeof(zPortBuf), "%d", iPort);
			snprintf(zRemotePortBuf, sizeof(zRemotePortBuf), "%d", iRemotePort);
			ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SERVER_SOFTWARE", "PHL/" PH7_VERSION " (Development Server)", -1);
			ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SERVER_NAME", zHost, -1);
			ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SERVER_PORT", zPortBuf, -1);
			ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "DOCUMENT_ROOT", zDocRoot, -1);
			{
				/* php builds the request's $_SERVER for the resource it NAMES, and
				 * the router runs inside that request: a target found is the
				 * script (or file) and the path info past it, and one not found
				 * leaves the router as written and the request's path */
				long nTarget;
				int rcTarget = zUri[0] ? TranslatePath(zDocRoot, zUri, zFilePath, zVpath, zPathInfo) : 0;
				if( rcTarget > 0 && FileExists(zFilePath, &nTarget) ){
					ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SCRIPT_FILENAME", zFilePath, -1);
					ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SCRIPT_NAME", zVpath, -1);
					if( zPathInfo[0] ){
						char zSelf[2 * PHL_MAX_PATH];
						ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "PATH_INFO", zPathInfo, -1);
						snprintf(zSelf, sizeof(zSelf), "%s%s", zVpath, zPathInfo);
						ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "PHP_SELF", zSelf, -1);
					}else{
						ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "PHP_SELF", zVpath, -1);
					}
				}else{
					ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SCRIPT_FILENAME", zRouter, -1);
					ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "SCRIPT_NAME", zUri, -1);
					ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "PHP_SELF", zUri, -1);
				}
			}
			ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "REMOTE_ADDR", zRemoteAddr, -1);
			ph7_vm_config(pVm, PH7_VM_CONFIG_SERVER_ATTR, "REMOTE_PORT", zRemotePortBuf, -1);
			ph7_vm_config(pVm, PH7_VM_CONFIG_HTTP_SERVER_DONE, PhlServerEnviron());
			ph7_vm_config(pVm, PH7_VM_CONFIG_ERR_REPORT);
			sNext.zDocRoot = zDocRoot;
			sNext.zUri = zUri;
			sNext.bRan = 0;
			ph7_vm_config(pVm, PH7_VM_CONFIG_NEXT_SCRIPT, RouterNextScript, (void *)&sNext);
			ExecInScriptDir(pVm, zRouter);
			ph7_vm_config(pVm, PH7_VM_CONFIG_NEXT_SCRIPT, (const char *(*)(ph7_vm *, void *))0, (void *)0);
			if( sNext.bRan ){
				/* the declined script ran in the router's request: one response,
				 * a compile error the script met said where it stopped */
				const void *pOutput = 0;
				unsigned int nOutputLen = 0;
				ph7_vm_config(pVm, PH7_VM_CONFIG_EXTRACT_OUTPUT, &pOutput, &nOutputLen);
				SendVmResponse(client, pVm, RequestProtocol(zRawRequest), pOutput, (int)nOutputLen,
					g_zCompileOut, (int)g_nCompileOut);
				g_nCompileOut = 0;
				if( !bCached ){
					ph7_vm_release(pVm);
				}
				return 200;
			}
			/* Check if the router returned false (meaning: fall through to default serving) */
			pRetVal = 0;
			ph7_vm_config(pVm, PH7_VM_CONFIG_EXEC_VALUE, &pRetVal);
			if( pRetVal && ph7_value_is_bool(pRetVal) && !ph7_value_to_bool(pRetVal) ){
				/* Router returned false: fall through to default file serving.
				 * What it printed is kept for the response that follows; when
				 * the response is not a script's, it goes out now -- with the
				 * router's headers if its own output had sent them, and bare
				 * otherwise (php shuts the router's request down discarding
				 * any headers not yet sent). */
				const void *pOutput = 0;
				unsigned int nOutputLen = 0;
				ph7_vm_config(pVm, PH7_VM_CONFIG_EXTRACT_OUTPUT, &pOutput, &nOutputLen);
				if( nOutputLen > 0 ){
					char *zOut = (char *)malloc(nOutputLen);
					if( zOut != 0 ){
						memcpy(zOut, pOutput, nOutputLen);
						g_zRouterOut = zOut;
						g_nRouterOut = nOutputLen;
					}
				}
				rc = zUri[0] ? TranslatePath(zDocRoot, zUri, zFilePath, zVpath, zPathInfo) : 0;
				if( g_nRouterOut > 0 && !(rc > 0 && IsPhpFile(zVpath) && FileExists(zFilePath, &nFileSize)) ){
					if( pVm->bProgramSentHeaders ){
						SendVmResponse(client, pVm, RequestProtocol(zRawRequest), 0, 0,
							g_zRouterOut, (int)g_nRouterOut);
					}else if( !g_bHeadOnly ){
						PH7_NetSendAll(client, g_zRouterOut, (int)g_nRouterOut);
					}
					free(g_zRouterOut);
					g_zRouterOut = 0;
					g_nRouterOut = 0;
				}
				if( !bCached ){
					ph7_vm_release(pVm);
				}
			}else{
				/* Router handled the request: send its output */
				const void *pOutput;
				unsigned int nOutputLen;
				pOutput = 0;
				nOutputLen = 0;
				ph7_vm_config(pVm, PH7_VM_CONFIG_EXTRACT_OUTPUT, &pOutput, &nOutputLen);
				SendVmResponse(client, pVm, RequestProtocol(zRawRequest), 0, 0, pOutput, (int)nOutputLen);
				if( !bCached ){
					ph7_vm_release(pVm);
				}
				return 200;
			}
		}
		/* Router compile failed or returned false: fall through */
	}
	/* Resolve URI to filesystem path */
	/* an absolute URL with no path names nothing */
	rc = zUri[0] ? TranslatePath(zDocRoot, zUri, zFilePath, zVpath, zPathInfo) : 0;
	bFound = rc > 0 && FileExists(zFilePath, &nFileSize);
	/* Anything but a script is php's static answer, which refuses the
	 * methods that would change the resource before it looks for it -- a
	 * path outside the root and a missing file alike */
	if( !(bFound && IsPhpFile(zVpath)) && (strcmp(zMethod, "DELETE") == 0
		|| strcmp(zMethod, "PUT") == 0 || strcmp(zMethod, "PATCH") == 0) ){
		SendPhpErrorPage(pEngine, client, 405, zRawRequest);
		return 405;
	}
	/* a decoded NUL in a path that reached a file: php's translated path is
	 * longer than the C string it opened, and it refuses */
	if( bFound && bNul ){
		SendPhpErrorPage(pEngine, client, 400, zRawRequest);
		return 400;
	}
	if( bFound ){
		if( IsPhpFile(zVpath) ){
			ExecutePhpScript(pEngine, client, zFilePath, zVpath, zPathInfo,
							 zRawRequest, nRequestLen,
							 zHost, iPort, zDocRoot,
							 zRemoteAddr, iRemotePort);
			free(g_zRouterOut);
			g_zRouterOut = 0;
			g_nRouterOut = 0;
			return 200;
		}
		if( ServeStaticFile(client, zFilePath, nFileSize) ){
			return 200;
		}
	}
	/* php has no 403: a path that leaves the root is not found there */
	SendPhpErrorPage(pEngine, client, 404, zRawRequest);
	return 404;
}
/*
 * Log a request line to stderr.
 */
static void LogRequest(const char *zRemoteAddr, int iRemotePort,
					   const char *zMethod, const char *zUri, int iStatus)
{
	time_t now;
	struct tm tm_buf;
	char zTime[64];
	time(&now);
#ifdef __WINNT__
	localtime_s(&tm_buf, &now);
#else
	localtime_r(&now, &tm_buf);
#endif
	strftime(zTime, sizeof(zTime), "%a %b %d %H:%M:%S %Y", &tm_buf);
	if( iStatus < 0 ){
		fprintf(stderr, "[%s] %s:%d Invalid request (Malformed HTTP request)\n",
			zTime, zRemoteAddr, iRemotePort);
		return;
	}
	fprintf(stderr, "[%s] %s:%d [%d]: %s %s%s\n",
		zTime, zRemoteAddr, iRemotePort, iStatus, g_zLogMethod ? g_zLogMethod : zMethod, zUri, g_zLogSuffix);
}
/*
 * One of php's connection messages (php_cli_server_logf, LOG_MESSAGE): the
 * client's address and what happened to its connection.
 */
static void LogConnection(const char *zRemoteAddr, int iRemotePort, const char *zWhat)
{
	time_t now;
	struct tm tm_buf;
	char zTime[64];
	time(&now);
#ifdef __WINNT__
	localtime_s(&tm_buf, &now);
#else
	localtime_r(&now, &tm_buf);
#endif
	strftime(zTime, sizeof(zTime), "%a %b %d %H:%M:%S %Y", &tm_buf);
	fprintf(stderr, "[%s] %s:%d %s\n", zTime, zRemoteAddr, iRemotePort, zWhat);
}
/*
 * Main server entry point.
 */
/*
 * php's document root (php_cli_server_ctor): the directory as an absolute,
 * resolved path -- so DOCUMENT_ROOT and SCRIPT_FILENAME are absolute however
 * -t spelled it -- and a refusal on stderr, exit 1, for one that does not
 * exist or is not a directory. Returns 0 on success.
 */
static int ResolveDocRoot(const char *zDocRoot, char *zOut)
{
#ifdef __WINNT__
	DWORD n = GetFullPathNameA(zDocRoot, PHL_MAX_PATH, zOut, 0);
	if( n == 0 || n >= PHL_MAX_PATH || GetFileAttributesA(zOut) == INVALID_FILE_ATTRIBUTES ){
		fprintf(stderr, "Directory %s does not exist.\n", zDocRoot);
		return 1;
	}
	n = (DWORD)strlen(zOut);
	while( n > 3 && (zOut[n-1] == '\\' || zOut[n-1] == '/') ){
		zOut[--n] = 0;
	}
#else
	char zBuf[PATH_MAX];
	if( realpath(zDocRoot, zBuf) == 0 || strlen(zBuf) >= PHL_MAX_PATH ){
		fprintf(stderr, "Directory %s does not exist.\n", zDocRoot);
		return 1;
	}
	memcpy(zOut, zBuf, strlen(zBuf) + 1);
#endif
	if( !IsDirectory(zOut) ){
		fprintf(stderr, "%s is not a directory.\n", zDocRoot);
		return 1;
	}
	return 0;
}
int phl_serve(const char *zHost, int iPort, const char *zDocRootArg, const char *zRouter, const char *zBinaryPath,
	void (*xConfigure)(ph7 *pEngine, void *pArg), void *pConfigArg)
{
	static char zDocRoot[PHL_MAX_PATH];
	ph7 *pEngine;
	ph7_socket listenSock;
	ph7_socket clientSock;
	struct sockaddr_in clientAddr;
	ph7_socklen addrLen;
	char *zRequestBuf;
	int nRequestLen;
	char zRemoteAddr[64];
	int iRemotePort;
	int rc;
	if( ResolveDocRoot(zDocRootArg, zDocRoot) != 0 ){
		return 1;
	}
	/* Resolved interpreter path → PHP_BINARY for every served VM. */
	g_phpBinaryPath = zBinaryPath;
	/* Compile-once / reuse is on by default; PHL_NO_REUSE=1 forces the legacy
	 * compile-per-request path for behaviour diffing. */
	{
		const char *zNoReuse = getenv("PHL_NO_REUSE");
		if( zNoReuse && zNoReuse[0] && zNoReuse[0] != '0' ){
			g_vmReuse = 0;
		}
	}
	/* Initialize networking */
	rc = PH7_NetInit();
	if( rc != PH7_OK ){
		fprintf(stderr, "Error: Failed to initialize networking\n");
		return 1;
	}
	/* Create the PH7 engine (shared across requests) */
	rc = ph7_init(&pEngine);
	if( rc != PH7_OK ){
		fprintf(stderr, "Error: Failed to initialize PH7 engine\n");
		PH7_NetCleanup();
		return 1;
	}
	/* The command line's php.ini directives, as php -S applies them to every
	 * request. */
	if( xConfigure ){
		xConfigure(pEngine, pConfigArg);
	}
	/* php starts its modules once, before it listens, and says what their
	 * startup raised on its own output; a module that refuses to start (a
	 * browscap file it cannot open) ends the server there, with php's 254 */
	{
		ph7_vm *pVm = 0;
		if( ph7_compile_v2(pEngine, "", 0, &pVm, 0) == PH7_OK && pVm != 0 ){
			int bAbort;
			ph7_vm_config(pVm, PH7_VM_CONFIG_OUTPUT, StartupOutput, (void *)0);
			ph7_vm_config(pVm, PH7_VM_CONFIG_ERR_STREAM, ServerErrConsumer, (void *)0);
			ph7_vm_config(pVm, PH7_VM_CONFIG_ERR_REPORT);
			ph7_vm_exec(pVm, 0);
			bAbort = pVm->bStartupAbort;
			ph7_vm_release(pVm);
			if( bAbort ){
				ph7_release(pEngine);
				PH7_NetCleanup();
				return 254;
			}
		}
	}
	/* A compile's two diagnostic copies: the log one to this server's log,
	 * the display one caught for the request it belongs to. */
	ph7_config(pEngine, PH7_CONFIG_OUTPUT, ServerCompileCapture, (void *)0);
	ph7_config(pEngine, PH7_CONFIG_ERR_OUTPUT, ServerErrConsumer, (void *)0);
	/* Create listening socket */
	listenSock = PH7_NetListen(zHost, iPort, 10);
	if( listenSock == PH7_NET_INVALID_SOCKET ){
		fprintf(stderr, "Error: Failed to listen on %s:%d\n", zHost, iPort);
		ph7_release(pEngine);
		PH7_NetCleanup();
		return 1;
	}
	/* Install signal handlers */
	InstallSignalHandlers();
	/* Print banner */
	fprintf(stderr, "PHL %s Development Server started at http://%s:%d/\n", PH7_VERSION, zHost, iPort);
	fprintf(stderr, "Document root: %s\n", zDocRoot);
	if( zRouter ){
		fprintf(stderr, "Router script: %s\n", zRouter);
	}
	fprintf(stderr, "Press Ctrl+C to stop.\n");
#ifndef __WINNT__
	/* php CLI-server parity: PHP_CLI_SERVER_WORKERS=N pre-forks N workers
	 * that all accept() on the shared listen socket (the kernel load-balances
	 * connections). Each worker keeps its own warm VM cache and runs the
	 * unchanged sequential loop, so no locking is needed anywhere. Like php,
	 * the default (unset/1) stays single-process; Windows keeps the
	 * single-process model (no fork — recorded). */
	{
		const char *zWorkers = getenv("PHP_CLI_SERVER_WORKERS");
		int nWorkers = zWorkers ? atoi(zWorkers) : 0;
		if( nWorkers > 1 ){
			int iWorker;
			int bChild = 0;
			if( nWorkers > 64 ){
				nWorkers = 64;
			}
			/* No zombies if a worker crashes mid-run */
			signal(SIGCHLD, SIG_IGN);
			for( iWorker = 1 ; iWorker < nWorkers ; iWorker++ ){
				pid_t pid = fork();
				if( pid == 0 ){
					/* worker child: fall through to the accept loop */
					bChild = 1;
					g_nWorkerPid = 0; /* children propagate nothing */
					break;
				}
				if( pid < 0 ){
					fprintf(stderr, "Warning: fork failed; continuing with %d worker(s)\n", iWorker);
					break;
				}
				g_aWorkerPid[g_nWorkerPid++] = pid;
			}
			if( !bChild ){
				fprintf(stderr, "Using %d worker processes\n", nWorkers);
			}
		}
	}
#endif
	/* Allocate request buffer */
	zRequestBuf = (char *)malloc(PHL_MAX_REQUEST);
	if( zRequestBuf == 0 ){
		fprintf(stderr, "Error: Out of memory\n");
		PH7_NetClose(listenSock);
		ph7_release(pEngine);
		PH7_NetCleanup();
		return 1;
	}
	/* Accept loop */
	while( !g_shutdown ){
		addrLen = sizeof(clientAddr);
		clientSock = PH7_NetAccept(listenSock, (struct sockaddr *)&clientAddr, &addrLen);
		if( clientSock == PH7_NET_INVALID_SOCKET ){
			if( g_shutdown ){
				break;
			}
			continue;
		}
		/* Set a receive timeout so we don't block forever on a slow client */
		PH7_NetSetTimeout(clientSock, 5000);
		PH7_NetAddrToString((struct sockaddr *)&clientAddr, zRemoteAddr, sizeof(zRemoteAddr));
		iRemotePort = PH7_NetAddrPort((struct sockaddr *)&clientAddr);
		LogConnection(zRemoteAddr, iRemotePort, "Accepted");
		/* Read the request */
		nRequestLen = ReadRequest(clientSock, zRequestBuf, PHL_MAX_REQUEST);
		if( nRequestLen <= 0 ){
			LogConnection(zRemoteAddr, iRemotePort,
				"Closed without sending a request; it was probably just an unused speculative preconnection");
		}
		if( nRequestLen > 0 ){
			char zMethod[16];
			char zUri[PHL_MAX_PATH];
			/* Extract method and URI for logging */
			int bNul;
			ExtractRequestLine(zRequestBuf, zMethod, sizeof(zMethod), zUri, sizeof(zUri), &bNul);
			/* php's log line names the target as sent */
			ExtractRequestTarget(zRequestBuf, zUri, sizeof(zUri));
			/* Handle the request */
			g_iLogStatus = 0;
			g_zLogSuffix[0] = 0;
			g_zLogMethod = 0;
			g_zLastFatalLog[0] = 0;
			rc = HandleRequest(pEngine, clientSock, zDocRoot, zRouter,
						  zHost, iPort, zRequestBuf, nRequestLen,
						  zRemoteAddr, iRemotePort);
			/* Log it, with the status the response actually carried */
			LogRequest(zRemoteAddr, iRemotePort, zMethod, zUri,
				rc >= 0 && g_iLogStatus > 0 ? g_iLogStatus : rc);
		}
		PH7_NetClose(clientSock);
		LogConnection(zRemoteAddr, iRemotePort, "Closing");
	}
	/* Cleanup */
#ifndef __WINNT__
	/* Parent: take the workers down with us */
	{
		int k;
		for( k = 0 ; k < g_nWorkerPid ; k++ ){
			kill(g_aWorkerPid[k], SIGTERM);
		}
	}
#endif
	fprintf(stderr, "\nShutting down...\n");
	ReleaseVmCache();
	free(zRequestBuf);
	PH7_NetClose(listenSock);
	ph7_release(pEngine);
	PH7_NetCleanup();
	return 0;
}

#endif /* PHL_ENABLE_SERVER */
