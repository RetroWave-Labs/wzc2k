# Windows 2000 interoperability checklist

- [x] Report OID status and required buffer size. Retry transient reads within a fixed budget.
- [x] Recover authentication across adapter resets and D-state transitions, preserving manual disconnect.
- [x] Exercise the production supplicant with an independent hostapd authenticator, including rekey and retransmission.
- [x] Count EAPOL receive queue overflows and incomplete indications per binding.
- [x] Distinguish association, WPA2 exchange and IP configuration in the English and Italian tray.

## Hardware follow-up

On the Mini 311 running Windows 2000 SP4, record the interface GUID and counters from `wzc2k status`.
Keep the adapter installed throughout both standby tests.

- [ ] Connect to a saved network, enter standby and resume. Check for automatic WPA2 authentication,
  a usable IPv4 address and a ping to the gateway through the wireless interface.
- [ ] Run `wzc2k disconnect`, enter standby and resume. Check that the adapter stays idle until an explicit connection.
- [ ] With LAN traffic active, trigger a GTK renewal at the test AP. Record the counters before and after,
  and check that traffic continues. A change in the incomplete-frame counter on a vendor miniport is
  evidence to investigate its short-lookahead path.
- [ ] Reset or disable/enable the USB adapter. Record whether NDIS retained the binding or created a new one
  and check that its saved profile reconnects.

## Platform scope

Windows 2000 SP4 x86 is the baseline. NT 4 would require work across the NDIS protocol binding,
network component installation and DPAPI profile storage. Win9x and NT 4 are outside this iteration.
