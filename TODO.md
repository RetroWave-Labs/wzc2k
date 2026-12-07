# Windows 2000 interoperability checklist

- [x] Report OID status and required buffer size. Retry transient reads within a fixed budget.
- [x] Recover authentication across adapter resets and D-state transitions, preserving manual disconnect.
- [x] Exercise the production supplicant with an independent hostapd authenticator, including rekey and retransmission.
- [ ] Count EAPOL receive queue overflows and incomplete indications per binding.
- [ ] Distinguish association, WPA2 exchange and IP configuration in the English and Italian tray.

## Hardware follow-up

Use Windows 2000 SP4 on the Mini 311 to test standby while connected and after an explicit disconnect.
Check EAPOL drop counters before and after the test. Repeat driver reset or disable/enable on the USB adapter.

## Platform scope

Windows 2000 SP4 x86 is the baseline. NT 4 would require work across the NDIS protocol binding,
network component installation and DPAPI profile storage. Win9x and NT 4 are outside this iteration.
