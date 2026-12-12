/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise driver upgrades using only disposable files, without installing a service.
 */
#define wmain helper_main
#include "../src/setup.c"
#undef wmain
#include <assert.h>

static void write_image(const WCHAR *name, BYTE tail)
{
    BYTE block[4097] = {0};
    block[sizeof(block) - 1] = tail;
    HANDLE h = CreateFileW(name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    assert(h != INVALID_HANDLE_VALUE);
    DWORD written;
    assert(WriteFile(h, block, sizeof(block), &written, NULL) && written == sizeof(block));
    CloseHandle(h);
}

int main(void)
{
    WCHAR temp[MAX_PATH], dir[MAX_PATH], drivers[MAX_PATH], target[MAX_PATH], source[MAX_PATH];
    DWORD length = GetTempPathW(MAX_PATH, temp);
    assert(length && length < MAX_PATH);
    assert(GetTempFileNameW(temp, L"w2t", 0, dir) && DeleteFileW(dir) && CreateDirectoryW(dir, NULL));
    assert(!path(drivers, dir, L"drivers") && CreateDirectoryW(drivers, NULL));
    assert(!path(target, drivers, L"wzc2kio.sys") && !path(source, dir, L"wzc2kio.sys"));

    BOOL same;
    write_image(target, 1);
    assert(update_driver(dir, dir) == ERROR_FILE_NOT_FOUND && !reboot);
    write_image(source, 1);
    assert(!update_driver(dir, dir) && !reboot);
    write_image(source, 2);
    HANDLE locked = CreateFileW(target, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(locked != INVALID_HANDLE_VALUE);
    assert(update_driver(dir, dir) && !reboot);
    CloseHandle(locked);
    assert(!compare_driver(source, target, &same) && !same);
    assert(!update_driver(dir, dir) && reboot);
    assert(!compare_driver(source, target, &same) && same);
    reboot = FALSE;
    assert(!update_driver(dir, dir) && !reboot);
    assert(DeleteFileW(target) && !update_driver(dir, dir) && reboot);
    assert(!compare_driver(source, target, &same) && same);
    assert(DeleteFileW(source) && DeleteFileW(target) && RemoveDirectoryW(drivers) && RemoveDirectoryW(dir));
    puts("Driver repair, locked destination, update and unchanged image passed.");
    return 0;
}
