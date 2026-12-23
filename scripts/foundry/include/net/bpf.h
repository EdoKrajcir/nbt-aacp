#pragma once
/* Original NBT io-pkt ABI. Match the ioctl request sizes in build 126. */
#include <sys/ioctl.h>
#include <sys/time.h>
#include <net/if.h>
struct bpf_hdr {
    struct timeval bh_tstamp;
    unsigned bh_caplen, bh_datalen;
    unsigned short bh_hdrlen;
};
struct bpf_stat { unsigned bs_recv, bs_drop, reserved[30]; };
#define DLT_EN10MB 1
#define BIOCGBLEN       _IOR('B', 102, unsigned)
#define BIOCSBLEN       _IOWR('B', 102, unsigned)
#define BIOCGDLT        _IOR('B', 106, unsigned)
#define BIOCSETIF       _IOW('B', 108, struct ifreq)
#define BIOCSRTIMEOUT   _IOW('B', 109, struct timeval)
#define BIOCGSTATS      _IOR('B', 111, struct bpf_stat)
#define BIOCIMMEDIATE   _IOW('B', 112, unsigned)
#define BIOCSHDRCMPLT   _IOW('B', 117, unsigned)
#define BIOCSSEESENT    _IOW('B', 121, unsigned)
_Static_assert(sizeof(struct ifreq)==144 && sizeof(struct timeval)==8, "io-pkt x86 layout");
