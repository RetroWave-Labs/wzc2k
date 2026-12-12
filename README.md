# wzc2k

A WPA2-Personal (AES-CCMP) connection manager for Windows 2000 Professional SP4 x86.
The first hardware target is the Broadcom BCM43143 USB miniport from brcmfmac-win.
The package includes a Win32 tray application and a command-line client for the same service.
On a Windows 2000 SP4 x86 guest, version 0.1.0.3 connected the BCM43143 to a
WPA2-Personal network, obtained a DHCP lease and carried bidirectional LAN traffic.

[<img src="docs/wzc2ktray.png" width="471" alt="Wireless Networks on Windows 2000 with sample SSIDs">](docs/wzc2ktray.png)

## Installation

**Keep the Windows Wireless Configuration service (`WZCSVC`) stopped while using wzc2k.**
Setup saves its startup type and running state, then stops and disables it for the whole machine.
On Windows 2000 SP4 this also disables the Microsoft 802.1X client on wired Ethernet.
Uninstalling wzc2k restores the previous settings and restarts `WZCSVC` if it was running.
The wizard asks before stopping a running service. If an administrator later starts `WZCSVC`,
the next wzc2k service start returns error 170 (busy) until `WZCSVC` stops. There is no background
watchdog. Avoid installation over a remote connection that depends on 802.1X.

1. Install the Wi-Fi miniport and firmware separately. Check that Device Manager starts the adapter.
2. On Windows 2000 SP4 or Windows XP (both x86), sign in as an administrator and run
   `wzc2k-<version>-setup.exe` from [Releases](https://github.com/sherpya/wzc2k/releases).
   The English/Italian wizard keeps the package in `%ProgramFiles%\wzc2k`.
   If Windows opens the protocol chooser, use **Have Disk**, select `wzc2kio.inf` in that directory
   and choose **wzc2k wireless configuration protocol**. Accept the unsigned component prompt if shown.
   Restart when requested before testing the connection.
   Setup and removal use the tray language preference, falling back to the Windows UI language
   (English for unsupported languages). Add `/lang:it` or `/lang:en` to the wizard or helper command
   to override it for one run, for example `wzc2k-setup.exe install /lang:it`.
3. While disconnected, click the wireless tray icon, select your network and click **Connect**.
   To use the console, run `wzc2k list`, `wzc2k scan` and `wzc2k connect "your SSID"`.
   Enter the 8–63 printable ASCII character passphrase at the console. The CLI accepts UTF-8 encoded
   SSIDs up to 32 bytes. Use `wzc2k --interface "{adapter-guid}" connect "your SSID"` if necessary.
4. Use `wzc2k status` to see association, WPA2 authentication, IPv4 configuration and last error.
   A connect request returns before authentication completes. Status reports errors as Win32 codes.
   If a manual connection reaches the access point but association or WPA2 authentication fails,
   the service stops that attempt. Error 1460 means the reported stage timed out. Check the
   passphrase if the exchange stopped after message 2. A timeout before message 2 also occurs
   when no EAPOL exchange starts. After WPA2 succeeds, the tray distinguishes DHCP wait,
   an unconfigured static address and a link-local IPv4 address. A previously saved password
   is replaced only after the new password authenticates successfully.
   Verify the DHCP server and gateway with `ipconfig /all`. Disable the VM's emulated Ethernet
   adapter for a Wi-Fi-only LAN test.
5. A successful manual connection puts that network first in the adapter's saved list.
   Use `wzc2k profiles` to see the preference order and `wzc2k prefer "your SSID"` to move a network
   to the top. `wzc2k use "your SSID"` connects with its saved credential. To replace the password,
   run `wzc2k connect "your SSID"` and enter the new one. It replaces the old credential after
   successful authentication. `wzc2k disconnect` suspends reconnection until the next manual
   connection, service restart or adapter reinsertion. `wzc2k forget "your SSID"` removes one
   network. Omitting the SSID selects the current network. Removing an inactive entry preserves
   the connection. Removing the active entry allows another saved network to connect.
6. To uninstall, select **wzc2k Wireless Configuration** in **Add/Remove Programs**.
   Setup removes the service and NetTrans component and keeps saved profiles.
   Check the setup details and `%SystemRoot%\setupapi.log` if a network operation fails.

### Upgrades and manual setup

Run the new installer to update or repair an existing installation. It reuses the NetTrans
binding and compares the installed `wzc2kio.sys` with the packaged image. When the driver changes,
restart Windows to load it before using the service. Setup reports a failure if it cannot replace
the driver. Close any tools holding the file open and retry. The miniport can stay installed.

For manual installation, extract the complete ZIP and run `wzc2k-setup.exe install` from an
administrator command prompt in that directory. Use the extracted INF if prompted. Keep the
directory for `wzc2k-setup.exe uninstall`. The wizard runs the same helper and manages its own
Add/Remove Programs entry. Use that entry to remove wizard installations.

The helper returns 0 on success, 3010 on success requiring a restart, 1 on failure and 2 for
invalid arguments. The wizard accepts `/S` and passes `--silent` to skip the interactive protocol
chooser. A first installation of the unsigned component may require an interactive session.

After installation, `wzc2k status` on a bound adapter shows
the EAPOL queue-full and incomplete-frame counters when the new protocol is loaded.
The counters start at zero on each binding and remain cumulative across a reset on that binding.

The tray, CLI and service install under `%SystemRoot%\System32`. The LocalSystem service owns the EAPOL
session. Local interactive users can manage the shared profiles for each adapter. Local administrators can
explicitly display a saved passphrase with `wzc2k show-key "your SSID"`. Setup restricts the profile
store to Administrators and LocalSystem. The service encrypts its contents using DPAPI under LocalSystem.
On upgrade, the service drops profiles with missing passphrases or invalid records. Other valid
networks on the same adapter keep their credentials and priority. Reconnect once with the
passphrase to save a discarded network again. The standalone NDIS 5.0 protocol binds to Ethernet-style wireless
miniports, passes only Wi-Fi configuration OIDs and EtherType 0x888e frames, and leaves IP traffic
with the normal Windows TCP/IP stack.

A successful standalone `win2k-scan.exe`
uses the system NDISUIO protocol. The output of `wzc2k list` shows interfaces bound
to the separate Wzc2kIo protocol. If none are available, it reports how many times
NDIS called the bind handler and shows up to eight recent adapters, steps and NDIS
status codes. Zero callbacks means NDIS has not called the handler since driver load.

On classic NDIS miniports, disconnecting can power down the radio. The service first
requests a normal scan, which wakes the BCM43143. If an idle miniport rejects the scan
or returns an empty list, the service sets a random 32-byte SSID and retries once.
The saved network remains available for the next connection. If a connection search
reports error 1168, run `wzc2k status` before disconnecting. It reports how many
BSSIDs the service saw and how many advertised the requested SSID. Connecting
requires an entry with a compatible WPA2-Personal/CCMP RSN element.

## Which network connects automatically?

Each adapter remembers up to 32 WPA2-Personal/AES networks. At startup, reinsertion or loss of the current
connection, the service chooses the first available compatible network in the saved order. If several
access points advertise that SSID with compatible security, it selects the strongest signal in the scan.
During automatic reconnection, an association or authentication failure lets the service try lower-priority networks. Changing the
order leaves an established connection running. At the limit, forget an entry before adding another.

## Wireless tray

Setup registers `wzc2ktray.exe` for interactive logons. It starts the tray immediately when no
restart is pending and setup and the desktop shell share a logon session. The tray uses
the new service's structured status replies. Older command-line clients can still use the service.

The icon appears when the service binds a wireless adapter and disappears when the last one is
removed. A saved network reconnects in the background. If the first scan finds networks and the
adapter has no saved profile, click the notification balloon to open the list. A left click on the tray icon
opens **Wireless Connection Status** when the radio is associated and **Wireless Networks** when disconnected.
Use **View wireless networks** in the status window, the icon's shortcut menu, or `wzc2ktray.exe`
to open the list at any time. With more than one adapter, use the drop-down list.
**Refresh** updates the scan. Select a named WPA2-Personal/AES network and click **Connect**.
The **Saved** column marks remembered networks. Right-click a network or press **Shift+F10** on its
row to connect. A saved network also offers **Move to first**, **Change password**, **Forget network**
and, for administrators, **Show passphrase**. The active network offers **Disconnect**.
The password prompt starts masked. Click the eye, or tab to it and press Space, to toggle the text
you are typing. Open **Saved networks** to use a profile, move it to the top, forget it or replace its
password. Administrators can also choose **Show passphrase**. Saved networks remain listed while
out of range. **Status** shows radio association, WPA2 progress and IPv4. The icon's shortcut menu also offers
**Disconnect** and **Forget network**. Closing the window or exiting the tray leaves the service running.

The **Language** menu offers English, Italian and the system UI language. The system setting uses
Italian on an Italian desktop and English elsewhere. The menu choice is saved for the current user.
`wzc2ktray.exe /lang:en` and `wzc2ktray.exe /lang:it` override the language for the current run.
Command-line output remains in English for scripts.

The **Tray icons** menu defaults to **Classic (16 colors)** for the stock Windows 2000 shell.
Choose **Extended (256 colors)** if Explorer supports 8-bit tray icons. See
[Dr. Hoiby's Windows 2000 SP4 Explorer patch (archived)](https://web.archive.org/web/20150311150716/http://www.dr-hoiby.com:80/TrayIconIn256Color/).
Both sets contain original 16×16 indexed icons and 1-bit transparency masks. The selection applies
immediately and is saved for the current user.

For guests running a test build older than 0.1.0.4, uninstall the old package from
its extracted directory, restart if requested, then install the full current package.
The miniport and firmware can stay installed.

The service stores profiles under the adapter MAC and accepts the current Windows GUID for
`--interface`. It removes obsolete GUID-named registry values at startup. After reattachment,
compare `Profile ID` and check for `WPA2: authenticated` without running `connect`.

## Build on Linux

Install GNU make, i686 MinGW-w64 GCC/binutils with DDK headers, Python 3 and pefile.
Run `make -j4 archive` for `build/wzc2k-win2k-i386.zip` and `make test` with a native C compiler
for the EAPOL receive replay and upstream RSNA tests. `OUT`, `CROSS` and `SOURCE_DATE_EPOCH` are selectable.
Run `make test-service test-pipe test-setup` for the controller, IPC and driver replacement tests.
The latter uses disposable files without installing a service. With Wine and a display
available, `make test-tray` exercises both languages, icon sets and USB arrival/removal with a simulated adapter.
The unstripped protocol driver and its map are next to the ZIP. The build uses a generated
MinGW header in the output directory.

### Installer and releases

Install NSIS 3 with the x86 Unicode plug-ins and 7-Zip in addition to the tools above.
Use `make installer` for the wizard or `make -j4 test release` for both versioned packages in
`build/`. Override `MAKENSIS` to select a different compiler. The checks compare the extracted
payload with the ZIP inputs and verify PE versions and Windows 2000 SP4 imports, including
the NSIS uninstaller and plug-ins.

Use three decimal components in `VERSION`, for example `0.2.2`. This produces file version
`0.2.2.0` for the driver, INF, applications and installer. Pushing a matching numeric tag
runs the Release workflow on Ubuntu 24.04 and publishes the setup EXE and ZIP to GitHub Releases.
To publish an existing tag, run `gh workflow run release.yml --ref master -f tag=0.2.2`
with the desired version. The build checks out that tag and verifies its own `VERSION` file.
The workflow skips publication under `act`. To test it locally with Docker, run

```sh
printf '{"ref":"refs/tags/%s"}\n' "$(cat VERSION)" > /tmp/wzc2k-tag.json
act push -e /tmp/wzc2k-tag.json -P ubuntu-24.04=ghcr.io/catthehacker/ubuntu:act-24.04
```

### Tray screenshots

Run `make screenshots` to build `build/screenshots/wzc2ktray.exe` separately from the release ZIP.
Choose **Exit** from the installed tray icon's menu, leave the service running and launch this copy
directly. It assigns sample names to SSIDs in order of first appearance and keeps them across
refreshes and dialogs until exit. Hidden networks keep their usual label.

Only the displayed network names change. Actions still affect real networks and saved profiles.
Check for IP addresses, adapter details and visible passwords before sharing a screenshot.

### Independent WPA2 interoperability test

The optional Linux target runs the Windows service frame pump under Wine against RDC's loopback
test radio. The radio uses the hostapd authenticator from the wpa_supplicant 2.11 release.
Build the radio once from an RDC checkout at commit `03811d5c78cccffdbcb350271ad17ee515c3671d`.
Set `RDC` to that checkout and place the upstream tarball in the current directory.

```sh
python3 "$RDC/src/qa/wkwltest/auth/build_auth.py" --cc gcc --archive wpa_supplicant-2.11.tar.gz \
    --work build/hostap --out build/hostap/wkwlauth
make test-hostap RDC_AUTH=build/hostap/wkwlauth
```

The radio verifies the pairwise and group keys from the service's NDIS key requests against its own keys.
The cases cover a successful connection, a wrong passphrase followed by AP deauthentication and zero key
installs, and a dropped M4 followed by retransmission. Both successful runs rotate the GTK and check for a
single pairwise installation. The transport is loopback and uses test credentials.

[RDC test radio](https://github.com/Retro-Driver-Consortium/rdc-winwdm/tree/03811d5c78cccffdbcb350271ad17ee515c3671d/src/qa/wkwltest/auth)
 · [Upstream release archive](https://w1.fi/releases/wpa_supplicant-2.11.tar.gz)

## Validation

On a physical ECS K7S5A running Windows 2000, the Atheros AR9227 PCI adapter
(`168c:002d`, subsystem `168c:0300`) connected to a WPA2-Personal network from
the wzc2k tray using TP-Link's TL-WN851ND V1 miniport (`athw.sys` 7.7.0.547).
With the 3Com Ethernet cable unplugged, one LAN speed test measured **5.38 Mbit/s
download** and **16.82 Mbit/s upload**. These figures describe that adapter, driver
and wireless link. After authentication, Windows TCP/IP and the miniport carry the data traffic.

On a physical Compaq Mini 311 running Windows 2000 SP4 x86, the Broadcom BCM4312
LP-PHY PCIe adapter (`14e4:4315`) used the vendor's `bcmwl5.sys` miniport
(5.60.350.6). With the scan radio fix, the tester connected, disconnected and
reconnected from the tray, then confirmed automatic reconnection after reboot.
The IE5 LAN test reported about 9 Mbit/s download and 8.55 Mbit/s upload.
The outgoing interface for that transfer was not independently recorded.

On Windows 2000 SP4 x86 with the BCM43143, version 0.1.0.1 reached the wireless
adapter and failed to set a 1500-byte lookahead (`NDIS_STATUS_INVALID_LENGTH`).
Version 0.1.0.2 keeps the default lookahead. When NDIS supplies a partial EAPOL
indication from brcmfmac, Wzc2kIo copies the complete indicated packet while the
receive callback owns access to it. On the same guest, `wzc2k list` reported the
adapter as idle and `wzc2k scan` returned nine BSSIDs advertising WPA2-PSK/CCMP,
including two with empty SSIDs. A connection attempt ended with error 1326.
The service replay reproduced a failure at message 1: the service interpreted
a successful CryptoAPI nonce request as a supplicant error. Version 0.1.0.3
corrects the callback and retains the rejected EAPOL-Key message and reason for
`status`. On the guest, the updated service reported `Radio associated: yes`,
`WPA2: authenticated` and zero connection and profile storage errors. With virtual
Ethernet disconnected, the guest obtained a DHCP lease and completed one run of
the project's HTTP LAN speed test at **5.24 Mbit/s download** and **2.36 Mbit/s upload**.

Windows 2000 displayed “Unsafe Removal of Device” on forced unplug. After
reattachment the 0.1.0.4 service found the adapter and reported
`Saved profile: no`, `WPA2: idle` and zero storage errors. The host's
NetworkManager journal showed it had assigned both the saved profile's MAC and
the new MAC during Wi-Fi scans. A warm USB handoff can preserve the last scan
address. To repeat the test on a Linux host, disable scan MAC randomization
for the dongle, physically reinsert it and compare `ethtool -P` with
`ip link` before passing it to the guest. With the profile saved under the
stable MAC, the tester reported that version 0.1.0.4 reconnected automatically
after a Windows 2000 guest reboot and after USB detach and reattach in VirtualBox.

On Windows XP SP3 x86, the tester used wzc2k to connect with a physical BCM43143 USB adapter
and the brcmfmac-win 0.1.2.2 miniport from the combined Windows 2000/XP package.

In a separate installation test, an isolated Windows XP SP3 x86 desktop installed the protocol and service using
the packaged setup executable. SCM reported both Wzc2kIo and Wzc2k running. The CLI
returned `No bound wireless interfaces.` successfully with no dongle attached.
Uninstall returned zero and restored WZCSVC to its original manual, stopped state.
A separate unattended installation from a noninteractive service was rejected by
XP SetupAPI with `0xe000022f`; setup rolled back. Use an administrator desktop
for first installation of the unsigned component.

The upstream host suite passed 105 tests. A second replay runs the production service
against a simulated access point: M2 and M4 transmission, pairwise and group key OIDs,
a repeated M3, GTK rekey and teardown. Remaining hardware checks include
group rekey and unplug during traffic.

## Sources and license

wzc2k uses GPL-3.0-or-later. The unmodified RSNA library and its tests in `vendor/rsna`
are from LiberNT commit `85073c22db1d5e4bb8eda1b4b748a38dc18ea7e1`. Its copyright
notices and license identifiers are preserved. The Windows 2000 service, CLI, installer
and protocol driver belong to this project. The two build helpers adapted from brcmfmac-win
carry the ISC license in `tools/LICENSE`.

[LiberNT repository](https://github.com/LiberNT/LiberNT)

Run `make test-service` with x86-64 MinGW and Wine for an integration replay of
the production service frame pump. It checks M2 and M4 transmission, the order
and contents of the resulting NDIS key requests, retransmission and GTK rekey.
Run `make test-pipe` for repeated and concurrent CLI connections and a stalled client.
