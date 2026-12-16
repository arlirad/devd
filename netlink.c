#include "netlink.h"

#include <astia/api/netlink.h>

#include <sys/socket.h>

#include <errno.h>
#include <string.h>
#include <unistd.h>

int devd_netlink_open(void) {
    const int descriptor = socket(AF_NETLINK, SOCK_DGRAM, 0);

    if (descriptor < 0)
        return -1;

    astia_sockaddr_nl address;

    memset(&address, 0, sizeof address);

    address.nl_family = AF_NETLINK;
    address.nl_groups = DEVD_GROUP_MASK;

    if (bind(descriptor, (const struct sockaddr*) &address, sizeof address) < 0) {
        (void) close(descriptor);
        return -1;
    }

    return descriptor;
}

int devd_netlink_snapshot(int descriptor) {
    astia_nlmsghdr header;

    memset(&header, 0, sizeof header);

    header.length = sizeof header;
    header.type   = ASTIA_NL_DEVD_GET_DEVICES;
    header.seq    = 1;

    astia_sockaddr_nl destination;

    memset(&destination, 0, sizeof destination);

    destination.nl_family = AF_NETLINK;

    const ssize_t sent =
        sendto(descriptor, &header, sizeof header, 0,
               (const struct sockaddr*) &destination, sizeof destination);

    return sent == (ssize_t) sizeof header ? 0 : -1;
}

int devd_netlink_receive(int descriptor, struct devd_message* out) {
    uint8_t       buffer[512];
    const ssize_t received = recvfrom(descriptor, buffer, sizeof buffer, 0, NULL, NULL);

    if (received < 0)
        return errno == EINTR ? 0 : -errno;

    if ((size_t) received < sizeof(astia_nlmsghdr))
        return -EIO;

    astia_nlmsghdr header;

    memcpy(&header, buffer, sizeof header);

    if (header.length < sizeof header || header.length > (uint32_t) received)
        return -EIO;

    /* A dump reply ends with DONE; it is distinct from an empty receive so
     * the caller can act once the initial device snapshot is complete. */
    if (header.type == ASTIA_NLMSG_DONE)
        return 2;

    if (header.type == ASTIA_NLMSG_ERROR) {
        astia_nlmsgerr body;

        if (header.length < sizeof header + sizeof body)
            return -EIO;

        memcpy(&body, buffer + sizeof header, sizeof body);

        return body.error == 0 ? 0 : body.error;
    }

    if (header.type != ASTIA_NL_DEVD_EVENT && header.type != ASTIA_NL_DEVD_GET_DEVICES)
        return 0;

    if (header.length < sizeof header + sizeof(devd_event_header))
        return -EIO;

    devd_event_header event;

    memcpy(&event, buffer + sizeof header, sizeof event);

    if (event.attributes_length > DEVD_ATTRIBUTES_MAX ||
        header.length < sizeof header + sizeof event + event.attributes_length)
        return -EIO;

    memset(out, 0, sizeof *out);

    out->type              = header.type;
    out->seq               = header.seq;
    out->kind              = event.kind;
    out->attributes_length = event.attributes_length;

    memcpy(out->attributes, buffer + sizeof header + sizeof event,
           event.attributes_length);

    return 1;
}
