// Listen-socket options for net/'s local servers (private to the module).
#pragma once

#include <httplib.h>

namespace shiba::net::detail {

// Like libuv/Node: SO_REUSEADDR (fast restart past TIME_WAIT) but never
// SO_REUSEPORT, which cpp-httplib sets by default and which would let a second
// listener (another copy of the app, or the Electron tracker) share the port
// silently. Where SO_EXCLUSIVEADDRUSE exists (Windows) nobody can take it over.
inline void exclusiveListenSocketOptions(::socket_t sock) {
#if defined(SO_EXCLUSIVEADDRUSE)
  httplib::set_socket_opt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
  httplib::set_socket_opt(sock, SOL_SOCKET, SO_REUSEADDR, 1);
#endif
}

}  // namespace shiba::net::detail
