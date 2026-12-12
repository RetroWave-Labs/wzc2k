/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 Gianluigi Tiesi <sherpya@gmail.com>
 */
#define COBJMACROS
#include <windows.h>
#include <stdio.h>
#include <sddl.h>
#include <initguid.h>
#include <netcfgx.h>
#include <devguid.h>
#include <setupapi.h>

#define JOURNAL L"SOFTWARE\\wzc2k\\Installation"
struct original {
    DWORD version, present, start, running;
};
static BOOL reboot, silent, italian;
#define MSG(en, it) (italian ? (it) : (en))
static DWORD service_state(SC_HANDLE service, DWORD target)
{
    SERVICE_STATUS st;
    DWORD since = GetTickCount();
    do {
        if (!QueryServiceStatus(service, &st))
            return GetLastError();
        if (st.dwCurrentState == target)
            return 0;
        if (target == SERVICE_RUNNING && st.dwCurrentState == SERVICE_STOPPED)
            return st.dwWin32ExitCode ? st.dwWin32ExitCode : ERROR_SERVICE_NOT_ACTIVE;
        Sleep(100);
    } while (GetTickCount() - since < 30000);
    return ERROR_SERVICE_REQUEST_TIMEOUT;
}
static DWORD stop(SC_HANDLE s)
{
    SERVICE_STATUS st;
    if (!QueryServiceStatus(s, &st))
        return GetLastError();
    if (st.dwCurrentState == SERVICE_STOPPED)
        return 0;
    if (st.dwCurrentState != SERVICE_STOP_PENDING && !ControlService(s, SERVICE_CONTROL_STOP, &st)) {
        DWORD err = GetLastError();
        if (err != ERROR_SERVICE_NOT_ACTIVE)
            return err;
    }
    return service_state(s, SERVICE_STOPPED);
}
static DWORD start(SC_HANDLE s)
{
    if (!StartServiceW(s, 0, NULL)) {
        DWORD e = GetLastError();
        if (e != ERROR_SERVICE_ALREADY_RUNNING)
            return e;
    }
    return service_state(s, SERVICE_RUNNING);
}
static DWORD original_state(SC_HANDLE scm, struct original *o)
{
    SC_HANDLE s = OpenServiceW(scm, L"WZCSVC", SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
    o->version = 1;
    if (!s)
        return GetLastError() == ERROR_SERVICE_DOES_NOT_EXIST ? 0 : GetLastError();
    DWORD n = 0, e = 0;
    SERVICE_STATUS st;
    QueryServiceConfigW(s, NULL, 0, &n);
    QUERY_SERVICE_CONFIGW *cfg = n ? malloc(n) : NULL;
    if (!cfg)
        e = ERROR_NOT_ENOUGH_MEMORY;
    else if (!QueryServiceConfigW(s, cfg, n, &n) || !QueryServiceStatus(s, &st))
        e = GetLastError();
    else {
        o->present = 1;
        o->start = cfg->dwStartType;
        o->running = st.dwCurrentState != SERVICE_STOPPED && st.dwCurrentState != SERVICE_STOP_PENDING;
    }
    free(cfg);
    CloseServiceHandle(s);
    return e;
}
static DWORD native_service(SC_HANDLE scm, const struct original *o, BOOL restore)
{
    if (!o->present)
        return 0;
    SC_HANDLE s =
        OpenServiceW(scm, L"WZCSVC", SERVICE_CHANGE_CONFIG | SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS);
    if (!s)
        return GetLastError();
    DWORD e = 0;
    if (!ChangeServiceConfigW(s, SERVICE_NO_CHANGE, restore ? o->start : SERVICE_DISABLED, SERVICE_NO_CHANGE, NULL,
                              NULL, NULL, NULL, NULL, NULL, NULL))
        e = GetLastError();
    if (!e)
        e = restore && o->running ? start(s) : stop(s);
    CloseServiceHandle(s);
    return e;
}
static HRESULT network(BOOL install, LPCWSTR inf)
{
    HRESULT hr = CoInitialize(NULL);
    if (FAILED(hr))
        return hr;
    INetCfg *cfg = NULL;
    INetCfgLock *lock = NULL;
    INetCfgClassSetup *setup = NULL;
    INetCfgComponent *component = NULL;
    BOOL locked = FALSE, initialized = FALSE;
    OBO_TOKEN token = {.Type = OBO_USER};
    hr = CoCreateInstance(&CLSID_CNetCfg, NULL, CLSCTX_INPROC_SERVER, &IID_INetCfg, (void **)&cfg);
    if (FAILED(hr))
        goto done;
    hr = INetCfg_QueryInterface(cfg, &IID_INetCfgLock, (void **)&lock);
    if (FAILED(hr))
        goto done;
    hr = INetCfgLock_AcquireWriteLock(lock, 15000, L"wzc2k", NULL);
    if (hr != S_OK) {
        if (SUCCEEDED(hr))
            hr = HRESULT_FROM_WIN32(ERROR_BUSY);
        goto done;
    }
    locked = TRUE;
    hr = INetCfg_Initialize(cfg, NULL);
    if (FAILED(hr))
        goto done;
    initialized = TRUE;
    hr = INetCfg_FindComponent(cfg, L"Wzc2k_Protocol", &component);
    if (FAILED(hr))
        goto done;
    if ((install && component) || (!install && !component)) {
        hr = S_OK;
        goto done;
    }
    hr = INetCfg_QueryNetCfgClass(cfg, &GUID_DEVCLASS_NETTRANS, &IID_INetCfgClassSetup, (void **)&setup);
    if (FAILED(hr))
        goto done;
    if (!install) {
        hr = INetCfgClassSetup_DeInstall(setup, component, &token, NULL);
    } else if (SetupCopyOEMInfW(inf, NULL, SPOST_PATH, 0, NULL, 0, NULL, NULL)) {
        hr = INetCfgClassSetup_Install(setup, L"Wzc2k_Protocol", &token, 0, 0, NULL, NULL, &component);
    } else {
        DWORD error = GetLastError(), needed;
        USEROBJECTFLAGS flags = {0};
        hr = HRESULT_FROM_WIN32(error);
        if (silent || error != ERROR_NO_CATALOG_FOR_OEM_INF ||
            !GetUserObjectInformationW(GetProcessWindowStation(), UOI_FLAGS, &flags, sizeof(flags), &needed) ||
            !(flags.dwFlags & WSF_VISIBLE)) {
            if (error == ERROR_NO_CATALOG_FOR_OEM_INF)
                fputs(
                    MSG("Run interactive setup as an administrator to select the unsigned protocol.\n",
                        "Esegui il setup interattivo come amministratore per selezionare il protocollo non firmato.\n"),
                    stderr);
            goto done;
        }
        fwprintf(stderr,
                 MSG(L"Choose Have Disk, open %ls and select the wzc2k protocol.\n",
                     L"Scegli Disco driver, apri %ls e seleziona il protocollo wzc2k.\n"),
                 inf);
        HWND console = GetConsoleWindow();
        hr = INetCfgClassSetup_SelectAndInstall(setup, IsWindowVisible(console) ? console : NULL, &token, &component);
        if (SUCCEEDED(hr)) {
            BOOL needs_restart = hr == NETCFG_S_REBOOT;
            LPWSTR id = NULL;
            hr = component ? INetCfgComponent_GetId(component, &id) : HRESULT_FROM_WIN32(ERROR_CANCELLED);
            if (SUCCEEDED(hr) && (!id || _wcsicmp(id, L"Wzc2k_Protocol")))
                hr = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
            if (id)
                CoTaskMemFree(id);
            if (FAILED(hr))
                INetCfg_Cancel(cfg);
            else
                reboot |= needs_restart;
        }
    }
    if (hr == NETCFG_S_STILL_REFERENCED)
        hr = HRESULT_FROM_WIN32(ERROR_BUSY);
    if (FAILED(hr))
        goto done;
    reboot |= hr == NETCFG_S_REBOOT;
    hr = INetCfg_Apply(cfg);
    reboot |= hr == NETCFG_S_REBOOT;
done:
    if (component)
        INetCfgComponent_Release(component);
    if (setup)
        INetCfgClassSetup_Release(setup);
    if (initialized)
        INetCfg_Uninitialize(cfg);
    if (locked)
        INetCfgLock_ReleaseWriteLock(lock);
    if (lock)
        INetCfgLock_Release(lock);
    if (cfg)
        INetCfg_Release(cfg);
    CoUninitialize();
    return hr;
}
static DWORD path(WCHAR *out, const WCHAR *dir, const WCHAR *name)
{
    if (wcslen(dir) + wcslen(name) + 2 > MAX_PATH)
        return ERROR_FILENAME_EXCED_RANGE;
    wcscpy(out, dir);
    wcscat(out, L"\\");
    wcscat(out, name);
    return 0;
}
/* NetCfg keeps the installed protocol on repair. Refresh just its binary so
 * the binding order and the journal of the original WZCSVC state survive. */
static DWORD compare_driver(const WCHAR *source, const WCHAR *target, BOOL *same)
{
    *same = FALSE;
    HANDLE a = CreateFileW(source, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (a == INVALID_HANDLE_VALUE)
        return GetLastError();
    HANDLE b = CreateFileW(target, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    DWORD err = ERROR_SUCCESS;
    if (b == INVALID_HANDLE_VALUE) {
        err = GetLastError();
        if (err == ERROR_FILE_NOT_FOUND)
            err = ERROR_SUCCESS;
    } else {
        BYTE x[4096], y[4096];
        DWORD nx, ny;
        for (;;) {
            if (!ReadFile(a, x, sizeof(x), &nx, NULL) || !ReadFile(b, y, sizeof(y), &ny, NULL)) {
                err = GetLastError();
                break;
            }
            if (nx != ny || memcmp(x, y, nx))
                break;
            if (!nx) {
                *same = TRUE;
                break;
            }
        }
        CloseHandle(b);
    }
    CloseHandle(a);
    return err;
}
static DWORD update_driver(const WCHAR *dir, const WCHAR *sys)
{
    WCHAR source[MAX_PATH], drivers[MAX_PATH], target[MAX_PATH], staged[MAX_PATH];
    if (path(source, dir, L"wzc2kio.sys") || path(drivers, sys, L"drivers") || path(target, drivers, L"wzc2kio.sys"))
        return ERROR_BAD_PATHNAME;
    BOOL same;
    DWORD err = compare_driver(source, target, &same);
    if (err || same)
        return err;
    puts(MSG("Updating the protocol driver.", "Aggiornamento del driver di protocollo."));
    /* Stage on the same volume. Never truncate the active image or queue a
     * replacement that might run after a subsequent uninstall. */
    if (!GetTempFileNameW(drivers, L"w2k", 0, staged))
        return GetLastError();
    if (!CopyFileW(source, staged, FALSE) || !SetFileAttributesW(staged, FILE_ATTRIBUTE_NORMAL) ||
        !MoveFileExW(staged, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        err = GetLastError();
        DeleteFileW(staged);
        return err;
    }
    reboot = TRUE;
    return ERROR_SUCCESS;
}
static DWORD named_service(SC_HANDLE scm, const WCHAR *svc, BOOL install)
{
    WCHAR quoted[MAX_PATH + 3];
    swprintf(quoted, MAX_PATH + 3, L"\"%ls\"", svc);
    SC_HANDLE s = OpenServiceW(scm, L"Wzc2k", SERVICE_ALL_ACCESS);
    if (!s && GetLastError() != ERROR_SERVICE_DOES_NOT_EXIST)
        return GetLastError();
    if (!s && !install)
        return 0;
    if (!s)
        s = CreateServiceW(scm, L"Wzc2k", L"wzc2k Wireless Configuration", SERVICE_ALL_ACCESS,
                           SERVICE_WIN32_OWN_PROCESS, SERVICE_AUTO_START, SERVICE_ERROR_NORMAL, quoted, NULL, NULL,
                           L"Wzc2kIo\0", NULL, NULL);
    if (!s)
        return GetLastError();
    DWORD e = 0;
    if (install) {
        if (!reboot)
            e = start(s);
    } else if (!(e = stop(s)) && !DeleteService(s))
        e = GetLastError();
    CloseServiceHandle(s);
    return e;
}
static DWORD tray_startup(const WCHAR *tray, BOOL install)
{
    HKEY run;
    DWORD e =
        RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &run);
    if (e)
        return !install && e == ERROR_FILE_NOT_FOUND ? ERROR_SUCCESS : e;
    if (install) {
        WCHAR command[MAX_PATH + 20];
        swprintf(command, ARRAYSIZE(command), L"\"%ls\" /background", tray);
        e = RegSetValueExW(run, L"Wzc2kTray", 0, REG_SZ, (const BYTE *)command, (wcslen(command) + 1) * sizeof(WCHAR));
    } else {
        e = RegDeleteValueW(run, L"Wzc2kTray");
        if (e == ERROR_FILE_NOT_FOUND)
            e = ERROR_SUCCESS;
    }
    RegCloseKey(run);
    return e;
}
static DWORD close_tray(void)
{
    HWND window = FindWindowW(L"Wzc2kTrayHost", NULL);
    if (!window)
        return ERROR_SUCCESS;
    DWORD pid;
    GetWindowThreadProcessId(window, &pid);
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!process)
        return GetLastError();
    PostMessageW(window, WM_CLOSE, 0, 0);
    DWORD wait = WaitForSingleObject(process, 5000);
    CloseHandle(process);
    return wait == WAIT_OBJECT_0 ? ERROR_SUCCESS : ERROR_BUSY;
}
static BOOL logon_id(HANDLE process, LUID *id)
{
    HANDLE token;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token))
        return FALSE;
    TOKEN_STATISTICS info;
    DWORD size;
    BOOL ok = GetTokenInformation(token, TokenStatistics, &info, sizeof(info), &size);
    CloseHandle(token);
    if (ok)
        *id = info.AuthenticationId;
    return ok;
}
static BOOL same_shell_logon(void)
{
    DWORD pid = 0;
    HWND shell = GetShellWindow();
    if (!shell || !GetWindowThreadProcessId(shell, &pid))
        return FALSE;
    HANDLE process = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, pid);
    if (!process)
        return FALSE;
    LUID desktop, installer;
    BOOL ok = logon_id(process, &desktop) && logon_id(GetCurrentProcess(), &installer) &&
              desktop.HighPart == installer.HighPart && desktop.LowPart == installer.LowPart;
    CloseHandle(process);
    return ok;
}
static void launch_tray(const WCHAR *tray)
{
    USEROBJECTFLAGS flags;
    DWORD used;
    if (!GetUserObjectInformationW(GetProcessWindowStation(), UOI_FLAGS, &flags, sizeof(flags), &used) ||
        !(flags.dwFlags & WSF_VISIBLE))
        return;
    if (!same_shell_logon()) {
        puts(MSG("Start wzc2ktray.exe from the interactive account, or sign in again.",
                 "Avvia wzc2ktray.exe dal desktop o accedi nuovamente a Windows."));
        return;
    }
    STARTUPINFOW si = {.cb = sizeof(si)};
    PROCESS_INFORMATION pi;
    WCHAR command[MAX_PATH + 20];
    swprintf(command, ARRAYSIZE(command), L"\"%ls\" /background", tray);
    if (CreateProcessW(tray, command, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        fprintf(stderr,
                MSG("Tray startup failed (error %lu). Run wzc2ktray.exe or sign in again.\n",
                    "Errore %lu durante l'avvio dell'icona. Esegui wzc2ktray.exe o accedi nuovamente.\n"),
                GetLastError());
    }
}
/* Apply the same protected ACL to upgraded keys and to new installations.
 * Profiles and the setup journal store values directly in these keys. */
static DWORD protect_store(void)
{
    static const WCHAR *const paths[] = {L"SOFTWARE\\wzc2k", L"SOFTWARE\\wzc2k\\Profiles", JOURNAL};
    PSECURITY_DESCRIPTOR sd = NULL;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"O:BAD:P(A;CI;KA;;;SY)(A;CI;KA;;;BA)", SDDL_REVISION_1,
                                                              &sd, NULL))
        return GetLastError();
    SECURITY_ATTRIBUTES sa = {sizeof(sa), sd, FALSE};
    DWORD err = ERROR_SUCCESS;
    for (size_t i = 0; i < ARRAYSIZE(paths); ++i) {
        HKEY key;
        if (i == ARRAYSIZE(paths) - 1) {
            /* The installer's existing journal determines whether this is an upgrade. */
            err = RegOpenKeyExW(HKEY_LOCAL_MACHINE, paths[i], 0, WRITE_OWNER | WRITE_DAC, &key);
            if (err == ERROR_FILE_NOT_FOUND) {
                err = ERROR_SUCCESS;
                break;
            }
        } else {
            err = RegCreateKeyExW(HKEY_LOCAL_MACHINE, paths[i], 0, NULL, 0, WRITE_OWNER | WRITE_DAC, &sa, &key, NULL);
        }
        if (err)
            break;
        err = RegSetKeySecurity(
            key, OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, sd);
        RegCloseKey(key);
        if (err)
            break;
    }
    LocalFree(sd);
    return err;
}
static DWORD remove_install(SC_HANDLE scm, const struct original *o, const WCHAR *service, const WCHAR *cli,
                            const WCHAR *tray, const WCHAR *inf)
{
    DWORD e = tray_startup(tray, FALSE);
    if (!e)
        e = close_tray();
    if (!e)
        e = named_service(scm, service, FALSE);
    if (e)
        return e;
    DWORD restore = native_service(scm, o, TRUE);
    HRESULT hr = network(FALSE, inf);
    if (FAILED(hr))
        return hr;
    const WCHAR *files[] = {service, cli, tray};
    for (size_t i = 0; i < ARRAYSIZE(files); ++i)
        if (!DeleteFileW(files[i]) && GetLastError() != ERROR_FILE_NOT_FOUND)
            return GetLastError();
    if (restore)
        return restore;
    e = RegDeleteKeyW(HKEY_LOCAL_MACHINE, JOURNAL);
    return e == ERROR_FILE_NOT_FOUND ? 0 : e;
}
static DWORD setup(BOOL install)
{
    WCHAR dir[MAX_PATH], sys[MAX_PATH], inf[MAX_PATH], src[MAX_PATH], service[MAX_PATH], cli[MAX_PATH], tray[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, dir, MAX_PATH);
    if (!n || n >= MAX_PATH)
        return ERROR_BAD_PATHNAME;
    WCHAR *slash = wcsrchr(dir, L'\\');
    if (!slash)
        return ERROR_BAD_PATHNAME;
    *slash = 0;
    n = GetSystemDirectoryW(sys, MAX_PATH);
    if (!n || n >= MAX_PATH || path(inf, dir, L"wzc2kio.inf") || path(service, sys, L"wzc2ksvc.exe") ||
        path(cli, sys, L"wzc2k.exe") || path(tray, sys, L"wzc2ktray.exe"))
        return ERROR_BAD_PATHNAME;
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS);
    if (!scm)
        return GetLastError();
    struct original o = {0};
    HKEY key = NULL;
    DWORD e = install ? protect_store() : ERROR_SUCCESS;
    if (e)
        goto done;
    e = RegOpenKeyExW(HKEY_LOCAL_MACHINE, JOURNAL, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key);
    BOOL fresh = e == ERROR_FILE_NOT_FOUND;
    if (e && !fresh)
        goto done;
    if (fresh) {
        if (!install) {
            e = 0;
            goto done;
        }
        SC_HANDLE exists = OpenServiceW(scm, L"Wzc2k", SERVICE_QUERY_STATUS);
        if (exists) {
            CloseServiceHandle(exists);
            e = ERROR_ALREADY_EXISTS;
            goto done;
        }
        if (GetLastError() != ERROR_SERVICE_DOES_NOT_EXIST) {
            e = GetLastError();
            goto done;
        }
        if (GetFileAttributesW(service) != INVALID_FILE_ATTRIBUTES ||
            GetFileAttributesW(cli) != INVALID_FILE_ATTRIBUTES || GetFileAttributesW(tray) != INVALID_FILE_ATTRIBUTES) {
            e = ERROR_FILE_EXISTS;
            goto done;
        }
        if ((e = original_state(scm, &o)))
            goto done;
        e = RegCreateKeyExW(HKEY_LOCAL_MACHINE, JOURNAL, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL);
        if (!e)
            e = RegSetValueExW(key, L"Original", 0, REG_BINARY, (BYTE *)&o, sizeof(o));
        if (!e)
            e = RegFlushKey(key);
    } else {
        DWORD type;
        n = sizeof(o);
        e = RegQueryValueExW(key, L"Original", NULL, &type, (BYTE *)&o, &n);
        if (!e && (type != REG_BINARY || n != sizeof(o) || o.version != 1))
            e = ERROR_INVALID_DATA;
    }
    if (e)
        goto done;
    if (!install) {
        puts(MSG("Removing wzc2k and restoring the previous wireless settings.",
                 "Rimozione di wzc2k e ripristino delle impostazioni wireless precedenti."));
        e = remove_install(scm, &o, service, cli, tray, inf);
        goto done;
    }
    if (!fresh) {
        if ((e = close_tray()))
            goto done;
        SC_HANDLE previous = OpenServiceW(scm, L"Wzc2k", SERVICE_STOP | SERVICE_QUERY_STATUS);
        if (previous) {
            e = stop(previous);
            CloseServiceHandle(previous);
            if (e)
                goto done;
        } else if (GetLastError() != ERROR_SERVICE_DOES_NOT_EXIST) {
            e = GetLastError();
            goto done;
        }
    }
    puts(MSG("Installing the wireless service, console and tray application.",
             "Installazione del servizio wireless, della console e dell'applicazione per l'area di notifica."));
    const WCHAR *destinations[] = {service, cli, tray};
    for (size_t i = 0; i < ARRAYSIZE(destinations); ++i) {
        const WCHAR *destination = destinations[i];
        e = path(src, dir, wcsrchr(destination, L'\\') + 1);
        if (e)
            goto rollback;
        if (!CopyFileW(src, destination, FALSE) || !SetFileAttributesW(destination, FILE_ATTRIBUTE_NORMAL)) {
            e = GetLastError();
            goto rollback;
        }
    }
    puts(MSG("Installing the NDIS protocol binding.", "Installazione del protocollo NDIS."));
    HRESULT hr = network(TRUE, inf);
    if (FAILED(hr)) {
        e = hr;
        goto rollback;
    }
    if (!reboot && (e = update_driver(dir, sys)))
        goto rollback;
    puts(MSG("Switching the connection manager.", "Attivazione del gestore delle connessioni."));
    if ((e = native_service(scm, &o, FALSE)) || (e = named_service(scm, service, TRUE)))
        goto rollback;
    if ((e = tray_startup(tray, TRUE)))
        goto rollback;
    if (!reboot)
        launch_tray(tray);
    goto done;
rollback:
    if (fresh) {
        DWORD undo = remove_install(scm, &o, service, cli, tray, inf);
        if (undo)
            fprintf(stderr,
                    MSG("Rollback failed (0x%08lx). Run uninstall.\n",
                        "Ripristino non riuscito (0x%08lx). Esegui la disinstallazione.\n"),
                    undo);
    }
done:
    if (key)
        RegCloseKey(key);
    CloseServiceHandle(scm);
    return e;
}
int wmain(int argc, WCHAR **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    DWORD language = 0, bytes = sizeof(language), type;
    HKEY prefs;
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\wzc2k", 0, KEY_QUERY_VALUE, &prefs)) {
        if (RegQueryValueExW(prefs, L"TrayLanguage", NULL, &type, (BYTE *)&language, &bytes) || type != REG_DWORD ||
            bytes != sizeof(language))
            language = 0;
        RegCloseKey(prefs);
    }
    if (language != LANG_ITALIAN && language != LANG_ENGLISH)
        language = PRIMARYLANGID(GetUserDefaultUILanguage());
    BOOL valid = argc >= 2 && (!wcscmp(argv[1], L"install") || !wcscmp(argv[1], L"uninstall"));
    for (int i = 2; i < argc; ++i) {
        if (!wcscmp(argv[i], L"--silent"))
            silent = TRUE;
        else if (!_wcsicmp(argv[i], L"/lang:it"))
            language = LANG_ITALIAN;
        else if (!_wcsicmp(argv[i], L"/lang:en"))
            language = LANG_ENGLISH;
        else
            valid = FALSE;
    }
    italian = language == LANG_ITALIAN;
    if (!valid) {
        fprintf(stderr, "%s wzc2k-setup install|uninstall [--silent] [/lang:en|/lang:it]\n", MSG("Usage:", "Uso:"));
        return 2;
    }
    HANDLE mutex = CreateMutexW(NULL, FALSE, L"Global\\Wzc2kInstallation");
    DWORD wait = mutex ? WaitForSingleObject(mutex, 0) : WAIT_FAILED;
    if (wait != WAIT_OBJECT_0 && wait != WAIT_ABANDONED) {
        if (mutex)
            CloseHandle(mutex);
        fputs(MSG("Could not acquire the wzc2k setup lock.\n",
                  "Impossibile ottenere l'accesso esclusivo al setup di wzc2k.\n"),
              stderr);
        return 1;
    }
    DWORD err = setup(!wcscmp(argv[1], L"install"));
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    if (err) {
        fprintf(stderr, MSG("Setup failed (0x%08lx).\n", "Operazione non riuscita (0x%08lx).\n"), err);
        return 1;
    }
    puts(reboot ? MSG("Done. Restart Windows to apply the changes.",
                      "Operazione completata. Riavvia Windows per applicare le modifiche.")
                : MSG("Done.", "Operazione completata."));
    return reboot ? ERROR_SUCCESS_REBOOT_REQUIRED : 0;
}
