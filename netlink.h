#pragma once

#include <stdint.h>

/* Netlink client for the devd event stream.
 *
 * The kernel side lives in astiakrn (src/net/devd.cpp) and the ABI in
 * astia/api/netlink.h, shared verbatim with the kernel. */

/* nl_groups bit for ASTIA_NL_DEVD_GROUP. */
#define DEVD_GROUP_MASK (1u << ASTIA_NL_DEVD_GROUP)

#define DEVD_ATTRIBUTES_MAX 192

typedef struct devd_event_header {
    uint32_t kind;
    uint32_t attributes_length;
} devd_event_header;

struct devd_message {
    uint16_t type;
    uint32_t seq;
    uint32_t kind;
    uint32_t attributes_length;
    char     attributes[DEVD_ATTRIBUTES_MAX];
};

/* Bind a netlink socket to the devd event group.  Returns the descriptor or
 * -1 with errno set. */
int devd_netlink_open(void);

/* Ask for the current unhandled-device snapshot.  Rows arrive as
 * ASTIA_NL_DEVD_GET_DEVICES messages terminated by ASTIA_NLMSG_DONE. */
int devd_netlink_snapshot(int descriptor);

/* Block for one message.  Returns 1 with `out` filled, 0 for a message the
 * caller may ignore (DONE, unrelated types, EINTR), or a negative errno. */
int devd_netlink_receive(int descriptor, struct devd_message* out);
