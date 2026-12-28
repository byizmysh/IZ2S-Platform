// Compile the actual patched translation unit. Unexpected dispatch is a test failure.
#include "common/assert.h"
#include "common/logging.h"
#include <cassert>
#include <cstdlib>
#include <cstdio>
#include <initializer_list>
#undef UNIMPLEMENTED_MSG
#define UNIMPLEMENTED_MSG(...) std::abort()
#include "sockets_translate.cpp"
int main() {
    using N = Network::Errno;
    for (auto [source, value] : std::initializer_list<std::pair<N, unsigned>>{
            {N::SUCCESS, 0}, {N::BADF, 9}, {N::AGAIN, 11}, {N::INVAL, 22}, {N::MFILE, 24},
            {N::PIPE, 32}, {N::DESTADDRREQ, 89}, {N::MSGSIZE, 90}, {N::NETDOWN, 100},
            {N::NETUNREACH, 101}, {N::CONNABORTED, 103}, {N::CONNRESET, 104},
            {N::NOTCONN, 107}, {N::TIMEDOUT, 110}, {N::CONNREFUSED, 111},
            {N::HOSTUNREACH, 113}, {N::INPROGRESS, 115}, {N::OTHER, 22}}) {
        const s32 expected = source == N::SUCCESS ? 42 : -1;
        const auto [rc, err] = Service::Sockets::Translate(std::pair<s32, N>{expected, source});
        assert(rc == expected && static_cast<unsigned>(err) == value);
    }
    puts("PASS: guest socket error numbers for network loss, unreachable hosts and datagram size");
}
