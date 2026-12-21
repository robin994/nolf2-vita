// ------------------------------------------------------------------------- //
//
// Vita: the engine's socket header, which kernel/net/src/syssocket.h
// includes under __LINUX (the Windows build's is sys/win/socket.h, over
// Winsock). The UDP driver has the Linux branches of a BSD-socket build
// (fcntl for non-blocking, close, errno); the Vita's C library provides BSD
// sockets on SceNet, so they are used as they are. What the driver names in
// Winsock's terms outside those branches (SOCKET, INVALID_SOCKET,
// SOCKET_ERROR) is defined here with the BSD values, as sys/win/socket.h
// defines the BSD names with Winsock's.
//
// The network is initialised (sceNetInit, sceNetCtlInit) by the platform
// layer before the engine starts: vita/platform/kernel (phase F2).
//
// ------------------------------------------------------------------------- //

#ifndef __SOCKET_H__
#define __SOCKET_H__

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

typedef int SOCKET;
#define INVALID_SOCKET  (-1)
#define SOCKET_ERROR    (-1)

// The Winsock calls and errors the driver names outside its __LINUX
// branches, with their BSD meaning
#define closesocket(s)   close(s)
#define WSAGetLastError() (errno)
#define WSAEWOULDBLOCK   EWOULDBLOCK
#define WSAECONNRESET    ECONNRESET

#endif // __SOCKET_H__
