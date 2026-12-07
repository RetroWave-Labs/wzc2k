/* SPDX-License-Identifier: GPL-3.0-or-later
 * Line-oriented adapter for the Windows service frame pump. All identities and credentials are test fixtures.
 */
#include "../src/station.h"
#include <assert.h>
#include <stdio.h>
static BOOL WINAPI adapter_io(HANDLE, DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
#define DeviceIoControl adapter_io
#include "../src/station.c"

static BYTE incoming[W2_MAX_FRAME];
static unsigned incoming_size;
static const BYTE ap[] = {2, 0x57, 0x4b, 0x57, 0x4c, 1}, sta[] = {2, 0x57, 0x4b, 0x53, 0x54, 0x41};
static const BYTE ie[] = {48, 20, 1, 0, 0, 15, 172, 4, 1, 0, 0, 15, 172, 4, 1, 0, 0, 15, 172, 2, 0, 0};
static void hex(const BYTE *data, size_t n)
{
    while (n--)
        printf("%02x", *data++);
    putchar('\n');
}
static BOOL WINAPI adapter_io(HANDLE h, DWORD code, LPVOID input, DWORD length, LPVOID output, DWORD cap, LPDWORD used,
                              LPOVERLAPPED ov)
{
    const struct w2_request *r = input;
    (void)h;
    (void)ov;
    assert(code == W2_IOCTL);
    *used = 0;
    switch (r->operation) {
    case W2_RX:
        assert(incoming_size <= cap);
        memcpy(output, incoming, incoming_size);
        *used = incoming_size;
        incoming_size = 0;
        break;
    case W2_TX:
        printf("tx ");
        hex((const BYTE *)(r + 1), length - sizeof(*r));
        break;
    case W2_SET_RESULT: {
        const NDIS_802_11_KEY *k = (const void *)(r + 1);
        assert(r->oid == OID_802_11_ADD_KEY && k->KeyLength == 16 && length == sizeof(*r) + k->Length);
        printf("key %08lx ", k->KeyIndex);
        hex(k->KeyMaterial, 16);
        struct w2_oid_result res = {.oid = r->oid};
        assert(cap == sizeof(res));
        memcpy(output, &res, sizeof(res));
        *used = sizeof(res);
        break;
    }
    default:
        abort();
    }
    return TRUE;
}
int main(void)
{
    struct station s = {0};
    char line[2 * W2_MAX_FRAME + 4];
    setvbuf(stdout, NULL, _IONBF, 0);
    puts("ready");
    while (fgets(line, sizeof(line), stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        if (!strcmp(line, "correct") || !strcmp(line, "wrong")) {
            memset(&s, 0, sizeof(s));
            const char *password = !strcmp(line, "correct") ? "wkwl-test-passphrase" : "different-test-key";
            assert(RsnaInit(&s.rsna, (const BYTE *)"wkwl-wpa2", 9, password, strlen(password)) == RSNA_OK);
            assert(RsnaSetRsnIe(&s.rsna, ie, sizeof(ie)) == RSNA_OK);
            RsnaSetApAddr(&s.rsna, ap);
            RsnaSetStaAddr(&s.rsna, sta);
            RsnaSeed(&s.rsna, sta, sizeof(sta));
            memcpy(s.ap, ap, 6);
            memcpy(s.local, sta, 6);
            s.automatic = s.saved = TRUE;
            s.phase = HANDSHAKE;
        } else {
            size_t len = strlen(line);
            assert(!(len % 2) && len / 2 <= sizeof(incoming));
            incoming_size = len / 2;
            for (unsigned i = 0; i < incoming_size; ++i) {
                unsigned value;
                assert(sscanf(line + i * 2, "%2x", &value) == 1);
                incoming[i] = value;
            }
            assert(!frames(&s));
        }
        printf("done %s\n", s.phase == ONLINE ? "online" : "waiting");
    }
    return 0;
}
