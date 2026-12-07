/* SPDX-License-Identifier: GPL-3.0-or-later
 * Replay NDIS packet and lookahead indications without a Windows kernel.
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef uint8_t BOOLEAN, UCHAR;
typedef unsigned UINT;
typedef uint32_t ULONG;
typedef int32_t LONG;
typedef uint16_t WCHAR, USHORT;
typedef void *NDIS_HANDLE;
#include "../src/wire.h"

typedef struct buffer {
    void *data;
    UINT size;
    struct buffer *next;
} *PNDIS_BUFFER;
typedef struct packet {
    PNDIS_BUFFER first;
    UINT size;
} *PNDIS_PACKET;
static UINT lookups;
static int binding;
static PNDIS_PACKET NdisGetReceivedPacket(NDIS_HANDLE handle, NDIS_HANDLE mac)
{
    assert(handle == &binding);
    ++lookups;
    return mac;
}
static void NdisQueryPacket(PNDIS_PACKET p, void *physical, void *count, PNDIS_BUFFER *first, UINT *total)
{
    assert(!physical && !count);
    *first = p->first;
    *total = p->size;
}
enum { NormalPagePriority };
static void NdisQueryBufferSafe(PNDIS_BUFFER b, void **data, UINT *size, int priority)
{
    assert(priority == NormalPagePriority);
    *data = b->data;
    *size = b->size;
}
static void NdisGetNextBuffer(PNDIS_BUFFER b, PNDIS_BUFFER *next)
{
    *next = b->next;
}
#define RtlCopyMemory memcpy
#include "../src/receive.h"

int main(void)
{
    UCHAR frame[W2_MAX_FRAME], copy[W2_MAX_FRAME];
    for (UINT i = 0; i < sizeof(frame); ++i)
        frame[i] = (UCHAR)i;
    frame[12] = 0x88;
    frame[13] = 0x8e;
    frame[16] = 0;
    frame[17] = 99;
    struct buffer tail = {frame + 13, sizeof(frame) - 13, NULL};
    struct buffer head = {frame, 13, &tail};
    struct packet packet = {&head, sizeof(frame)};
    UINT payload = sizeof(frame) - 14;
    assert(copy_eapol_indication(&binding, NULL, frame, 14, frame + 14, payload, payload, copy) == sizeof(frame));
    assert(!lookups && !memcmp(frame, copy, sizeof(frame)));
    const UINT short_lengths[] = {0, 4, 256, 526, payload - 1};
    for (UINT i = 0; i < sizeof(short_lengths) / sizeof(*short_lengths); ++i) {
        memset(copy, 0, sizeof(copy));
        assert(copy_eapol_indication(&binding, &packet, frame, 14, frame + 14, short_lengths[i], payload, copy) ==
               sizeof(frame));
        assert(lookups == i + 1 && !memcmp(frame, copy, sizeof(frame)));
    }
    assert(copy_eapol_indication(&binding, NULL, frame, 14, NULL, 0, payload, copy) == -1);
    assert(copy_eapol_indication(&binding, &packet, frame, 14, NULL, 0, payload - 1, copy) == -1);
    frame[13] = 0;
    UINT before = lookups;
    assert(!copy_eapol_indication(&binding, &packet, frame, 14, NULL, 0, payload, copy) && lookups == before);
    memset(copy + 14, 0x55, sizeof(copy) - 14);
    assert(!copy_eapol_packet(&packet, copy) && copy[14] == 0x55); /* split non-EAPOL header */
    struct buffer contiguous = {frame, sizeof(frame), NULL};
    struct packet ethernet = {&contiguous, sizeof(frame)};
    memset(copy, 0x55, sizeof(copy));
    assert(!copy_eapol_packet(&ethernet, copy) && copy[0] == 0x55 && copy[14] == 0x55);
    frame[13] = 0x8e;
    tail.size--;
    assert(copy_eapol_packet(&packet, copy) == -1);
    tail.size += 2;
    assert(copy_eapol_packet(&packet, copy) == -1);
    struct rx_queue q = {0};
    for (UINT i = 0; i < RX_RING_SIZE + 1; ++i)
        queue_indication(&q, frame, sizeof(frame));
    frame[16] = 0xff;
    queue_indication(&q, frame, complete_frame(frame, sizeof(frame)));
    frame[13] = 0;
    queue_indication(&q, frame, complete_frame(frame, sizeof(frame)));
    assert(q.count == RX_RING_SIZE && q.stats.ring_full == 1 && q.stats.incomplete == 1);

    puts("EAPOL receive passed: full and short lookahead, split Ethernet header and incomplete indications.");
    return 0;
}
