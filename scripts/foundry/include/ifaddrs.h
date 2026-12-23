#pragma once
/* Prefix of io-pkt's interface list, accessed through pointers only. */
struct ifaddrs {
    struct ifaddrs *ifa_next;
    char *ifa_name;
    unsigned int ifa_flags;
    struct sockaddr *ifa_addr;
};
int getifaddrs(struct ifaddrs **);
void freeifaddrs(struct ifaddrs *);
