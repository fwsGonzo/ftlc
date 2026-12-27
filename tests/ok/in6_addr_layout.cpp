// struct in6_addr holds a union, as in glibc: `{{{ ... }}}` initializes it, and s6_addr32 reads it by words.
#include <arpa/inet.h>
#include <netinet/in.h>
static const struct in6_addr nested = {{{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0, 0, 0, 1}}};
static const struct in6_addr any = IN6ADDR_ANY_INIT, loopback = IN6ADDR_LOOPBACK_INIT;
int main() {
    return !(sizeof(in6_addr) == 16 && alignof(in6_addr) == 4 && sizeof(sockaddr_in6) == 28 && nested.s6_addr[10] == 0xff
             && nested.s6_addr[15] == 1 && nested.s6_addr32[2] == htonl(0xffff) && any.s6_addr32[3] == 0
             && loopback.s6_addr[15] == 1 && IN6_IS_ADDR_V4MAPPED(&nested) && IN6_IS_ADDR_LOOPBACK(&loopback));
}
