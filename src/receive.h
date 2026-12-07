/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Gianluigi Tiesi <sherpya@gmail.com>
 */
#pragma once

static BOOLEAN eapol(const UCHAR *buf, UINT n)
{
    return buf && n >= 14 && n <= W2_MAX_FRAME && buf[12] == 0x88 && buf[13] == 0x8e;
}

/* A positive result is a complete frame. Zero is unrelated/unidentifiable
 * traffic; -1 is an identified EAPOL frame whose bytes are unavailable. */
static int complete_frame(const UCHAR *bytes, UINT n)
{
    if (!eapol(bytes, n))
        return 0;
    if (n < 18 || 18u + ((UINT)bytes[16] << 8) + bytes[17] > n)
        return -1;
    return (int)n;
}
#define RX_RING_SIZE 12
struct frame {
    ULONG len;
    UCHAR bytes[W2_MAX_FRAME];
};
struct rx_queue {
    ULONG head, count;
    struct w2_rx_stats stats;
    struct frame ring[RX_RING_SIZE];
};
static void queue_indication(struct rx_queue *q, const UCHAR *bytes, int len)
{
    if (len < 0)
        ++q->stats.incomplete;
    else if (len > 0) {
        if (q->count == RX_RING_SIZE)
            ++q->stats.ring_full;
        else {
            struct frame *f = &q->ring[(q->head + q->count++) % RX_RING_SIZE];
            f->len = len;
            RtlCopyMemory(f->bytes, bytes, len);
        }
    }
}

static int copy_eapol_packet(PNDIS_PACKET packet, UCHAR copy[W2_MAX_FRAME])
{
    PNDIS_BUFFER buffer;
    UINT total, offset = 0;
    NdisQueryPacket(packet, NULL, NULL, &buffer, &total);
    if (total < 14 || total > W2_MAX_FRAME)
        return 0;
    while (buffer) {
        void *ptr;
        UINT n;
        NdisQueryBufferSafe(buffer, &ptr, &n, NormalPagePriority);
        if (n && !ptr)
            break;
        UINT remaining = total - offset;
        UINT take = n > remaining ? remaining : n;
        const UCHAR *bytes = ptr;
        if (offset < 14 && take >= 14 - offset) {
            /* The common contiguous case can reject ordinary IP traffic without copying it. */
            if (!offset) {
                if (!eapol(bytes, 14))
                    return 0;
            } else {
                UINT header = 14 - offset;
                RtlCopyMemory(copy + offset, bytes, header);
                if (!eapol(copy, 14))
                    return 0;
                offset += header;
                bytes += header;
                take -= header;
            }
        }
        if (take)
            RtlCopyMemory(copy + offset, bytes, take);
        offset += take;
        if (n > remaining)
            return eapol(copy, offset) ? -1 : 0;
        NdisGetNextBuffer(buffer, &buffer);
    }
    if (offset != total || buffer)
        return eapol(copy, offset) ? -1 : 0;
    return complete_frame(copy, total);
}

static int copy_eapol_indication(NDIS_HANDLE binding, NDIS_HANDLE mac, const UCHAR *header, UINT header_size,
                                 const UCHAR *lookahead, UINT lookahead_size, UINT payload_size,
                                 UCHAR copy[W2_MAX_FRAME])
{
    if (header_size != 14 || !eapol(header, header_size) || payload_size > W2_MAX_FRAME - 14)
        return 0;
    if (lookahead_size >= payload_size && (!payload_size || lookahead)) {
        RtlCopyMemory(copy, header, 14);
        if (payload_size)
            RtlCopyMemory(copy + 14, lookahead, payload_size);
        return complete_frame(copy, 14 + payload_size);
    }
    /* brcmfmac indicates a full NDIS_PACKET with NDIS_STATUS_RESOURCES. The
     * legacy receive callback can borrow it for the duration of this call. */
    PNDIS_PACKET original = NdisGetReceivedPacket(binding, mac);
    if (!original)
        return -1;
    int n = copy_eapol_packet(original, copy);
    return n == (int)(14 + payload_size) ? n : -1;
}
