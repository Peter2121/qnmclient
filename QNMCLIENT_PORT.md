# qnmclient: moving the network manager to nmdaemon

Prepared on 2026-12-17. This is an analysis and a plan; no code has been changed for it yet.
"qnmclient" below means the program `qnmclient` (`src/NetworkManager`), not the whole project.

## 1. Current state

- `qnmclient` is still the original TrueOS tool. It includes `NMDaemonClient.pri` but calls nothing in it: it never talks to nmdaemon.
- It runs as root (`Exec=qsudo qnmclient`, sudoers entry), edits system files itself (`/etc/rc.conf`, `/etc/resolv.conf`, `/etc/hosts`, `/etc/dhclient.conf`, `/usr/local/etc/dhcpcd.conf`, `/etc/profile`, `/etc/csh.cshrc`), and runs commands (`ifconfig`, `route get default`, `service network restart`, `su ... sudo qnmclitray`, shell scripts through `system()`).
- It is the last program that needs trueos-libqt5:
  - libtrueos-utils: `NetworkInterface` (interface data), `trueos::Utils` (`getConfFileValue`/`setConfFileValue`, `validateIPV4/6`, `restartNetworking`, `sysctl`, proxy functions);
  - libtrueos-ui: `PCSingleApplication`.
  - **Since phase 2 (2026-12-17):** only libtrueos-utils, and only `trueos::Utils::getConfFileValue`/`setConfFileValue` inside the hidden features H1-H3. Everything visible is read and written through nmdaemon.
  - **Since 2026-12-17 (phase 3, first part):** no trueos-libqt5 at all. The hidden H1-H3 code calls do-nothing placeholders `Utils::getConfFileValue()`/`setConfFileValue()` (empty string / `false`). The `.pro` files, the form's includes and `port-files/Makefile` (`LIB_DEPENDS`) no longer mention it; the symlink `/usr/home/peter/Programming/trueos-libqt5` is deleted, and a clean build passes without it. The only remaining mention is the origin credit in `nmdaemonclient.cpp` ("Used code from trueos-utils-qt5").
  - The headers exist only in the trueos-libqt5 source tree (found through the symlink `/usr/home/peter/Programming/trueos-libqt5`).

## 2. Features and their nmdaemon equivalent

| Feature | Today | nmdaemon | Status |
|---|---|---|---|
| Device list and details: type, IPv4 + netmask, IPv6, MAC, media status, up/down | `NetworkInterface`, `ifconfig X \| grep` through `popen()`, special case for `lagg0` | `IF_LIST` / `IF_GET`; client: `NMDaemonCheckStatus::UpdateStatusInterfaces()`, `getLastIfStatus()`, `getIfMedia()`, `isUp()` | Available |
| Hardware name of a device ("Intel ... 9560") | `NetworkInterface::desc()` (sysctl `dev.<driver>.<unit>.%desc`) | not reported (`DESCRIPTION` in `IF_LIST` is the user-set `ifconfig description`) | Read the sysctl in the client (no root needed), using `DRIVER NAME` from `IF_LIST` |
| SSID of a wlan | parses `ifconfig wlanN` | `WIFI_STATUS`; client: `GetLastIfWifiNetwork()` | Available |
| Parent device of a wlan | sysctl `net.wlan.N.%parent` | not reported | Read the sysctl in the client |
| New wireless device: create `wlanN`, add `wlans_<dev>` to rc.conf | shell script through `system()` | `IF_ADD` has no WLAN type; `RCCONF_WRITE` doesn't handle `wlans_`/`create_args_` | **Gap (nmdaemon)** |
| Enable / disable a device | `ifconfig X up/down` | `IF_ENABLE` / `IF_DISABLE`; client: `EnableInterface()`/`DisableInterface()` | Available |
| "Restart the Network" | `service network restart` | none | Not needed if every change is applied at run time as well as in rc.conf; drop |
| Configure / Device Information | starts `qnmcliwifi` / `qnmclieth`, through `pc-su` when not root | (those programs already use nmdaemon) | Kept; `pc-su` dropped (phase 3). Note: `qnmclieth` ignores `info` - the branch is commented out in its `main()`, so "Device Information" for a wired device starts a process without a window that never ends (existing bug, not fixed) |
| Hostname and domain | `hostname=` in rc.conf, `/etc/hosts` | none | **Gap (nmdaemon)** |
| IPv4 default gateway | `defaultrouter=` in rc.conf; current one from `route get default`; `nogateway` in dhcpcd.conf | `RT_DEF_GET`/`RT_DEF_SET` (client: `GetRouteDefault4()`, `SetDefaultGateway4()`); `RCCONF_READ`/`RCCONF_WRITE` (`IPV4 GATEWAY` → `defaultrouter`) | Available; no client wrapper for `RCCONF_READ` yet. dhcpcd is not in base: drop `nogateway` |
| DNS servers (IPv4, IPv6) and search domains | edits resolv.conf line by line | `RESOLVCONF_READ`/`RESOLVCONF_WRITE` (`NAMESERVERS`, `SEARCH DOMAINS`, `DOMAIN`) | Available; client wrappers needed |
| Custom DNS kept over DHCP renewals | `supersede domain-name-servers` in dhclient.conf, `static domain_name_servers` in dhcpcd.conf | none (dhclient rewrites resolv.conf) | **Gap (nmdaemon)** |
| IPv6: `ipv6_activate_all_interfaces`, `ipv6_defaultrouter` | rc.conf | `RT_DEF6_GET` only; rc.conf IPv6 is a TODO in `rcconf.cpp` | **Gap (nmdaemon)** |
| "Use lagg" (wired + wifi failover) | `NetworkInterface::enableLagg()` rewrote rc.conf | - | **Removed** (2026-12-17) |
| Access point setup / disable | `APSetupDialog`, `enable/disableWirelessAccessPoint()` | - | **Removed** (2026-12-17) |
| Proxy (HTTP_PROXY etc.) | `/etc/profile`, `/etc/csh.cshrc` | none; not network configuration | **Decision** |
| Tray icon per device at login | writes `/usr/local/share/trueos/xstartup/tray-X.sh`, starts `su ... sudo qnmclitray` | n/a: TrueOS session mechanism; `qnmclitray.desktop` is installed in XDG autostart | **Decision** |
| Single instance | `PCSingleApplication` (libtrueos-ui) | n/a | Replace in the client (`QLocalServer`/`QLockFile`) |
| Input checks | `trueos::Utils::validateIPV4/6` | n/a | `Utils::validateIPv4/6` (both exist) |
| Public DNS list | `dnslist`, `share/trueos/conf/pubdns.conf` | n/a | Keep as is |
| Installer mode (`-installer`) | hides two widgets for the TrueOS installer | n/a | **Decision** |

## 3. Privileges

nmdaemon's socket (`/var/run/nmd.socket`, root:wheel 0660) does the privileged work, so `qnmclient` can run as the user, like the tray already does:
- `Exec=qnmclient` instead of `qsudo qnmclient` (both `.desktop` files), and no sudoers entry for it;
- no `pc-su` / root checks when starting `qnmcliwifi` / `qnmclieth`;
- the user must be in the socket's group (wheel).

**Done** (2026-12-17, phase 3): both `.desktop` files start `qnmclient` directly; `sudoers.d/qnmclient` is removed together with its install rule (`qnmclient.pro`) and its `port-files/pkg-plist` line - none of the four programs needs root, they all go through nmdaemon (`qnmclitray` already ran as the user). "Configure" and "Device Information" start `qnmcliwifi`/`qnmclieth` with `QProcess::startDetached()` instead of a new `QProcess` per click, and without `pc-su`; a start failure is shown. Checked: both tools start as the user from an offscreen run. A system where the old sudoers file was installed should remove `/usr/local/etc/sudoers.d/qnmclient` (not installed on this machine).

## 4. What nmdaemon would need

Proposals for the nmdaemon project. None of them blocks phases 1-3 below.

1. **Hostname:** get/set, applied at run time (`hostname`) and in rc.conf; possibly `/etc/hosts`.
2. **IPv6:** `ipv6_activate_all_interfaces`, `ipv6_defaultrouter` and `ifconfig_<if>_ipv6` in `RCCONF_READ`/`RCCONF_WRITE`; an `RT_DEF6_SET` command.
3. **DNS that survives DHCP:** an option of `RESOLVCONF_WRITE` that also writes `supersede domain-name-servers` (dhclient.conf) or uses resolvconf(8).
4. **wlan interfaces:** `IF_ADD` type WLAN (parent device, mode), and `wlans_<dev>`/`create_args_wlanN` in rc.conf.
5. Optional: the hardware description in `IF_LIST`.
6. **defaultrouter with DHCP interfaces:** `RCCONF_READ` reports rc.conf's `defaultrouter` only as `IPV4 GATEWAY` of a static address in the same subnet, so with DHCP interfaces (e.g. `ifconfig_re0="DHCP"` + `defaultrouter=`) it isn't reported at all. `RCCONF_WRITE` sets it only from a static primary address, and **removes** it when the primary address is DHCP (`rcconf.cpp`, `setRcIpConfig()`). Needed for the "Enable Custom Gateway" box (H7): report and accept `defaultrouter` on its own (e.g. a top-level `"IPV4 GATEWAY"`), without touching it when an interface is written.
7. **resolv.conf without a domain:** `RESOLVCONF_WRITE` refuses a missing or empty `DOMAIN` (`resolvconf.cpp`, `setConfig()`), but a resolv.conf written by dhclient often has no `domain` line (this machine's has none). Until `DOMAIN` is optional, saving DNS fails with an nmdaemon error on such a system. It also rewrites the whole file (other lines such as `options` are lost).

## 5. Plan for the client

**Phase 1: read everything through nmdaemon** - **Done** (2026-12-17)
- Device list and details from one `NMDaemonCheckStatus` (`IF_LIST`) in a `QVector<NetDev>` instead of the fixed arrays; SSID from `WIFI_STATUS`; no more `popen()`/`ifconfig` parsing, no `lagg0` special case. Wireless = `MEDIA` starting with "IEEE 802.11"; the MAC comes as `"LINK ADDRESS": "<if>:aa.bb.cc.dd.ee.ff"`.
- New `NMDaemonClient` wrappers: `GetRcConf()` (`RCCONF_READ`), `GetResolvConf()` (`RESOLVCONF_READ`), `GetWifiStatus()` (`WIFI_STATUS`). `RT_DEF6_GET` is left for when H2 comes back (only it would use it).
- Gateway: rc.conf's `defaultrouter` from `RCCONF_READ` (see section 4, item 6); otherwise the box is unchecked and shows the current default route (`GetRouteDefault4()`), as before. DNS: the first two IPv4 servers and the search domains from `RESOLVCONF_READ`.
- `Utils`: `getSysctlString()`, `getDeviceDescription()` (wlan parent `net.wlan.N.%parent`, hardware name `dev.<driver>.<unit>.%desc`, no root needed), `claimSingleInstance()` (`QLocalServer`, replaces `PCSingleApplication`); `Utils::validateIPv4/6` replace the trueos versions (also in `dnslist.cpp`). `qnmclient` no longer links libtrueos-ui.
- Removed while rewriting: the `get*ForIdent()` helpers, `getLineFromCommandOutput()`, `getWifiParent()`, `refreshDevices()`, the never-called `slotTimerRefresh()`, and the unused members `GetDevList`, `GetDevName`, `StartDHCP`, `KillDHClient`, `ConfigSys`, `ExeProc`, `Changed`, `colourWhite`, `colourRed`, `username`, `firstUpdate`.
- **Apply is disabled** (`SAVE_ENABLED = false` in `networkman.h`) until phase 2: `slotSave()` still writes `/etc/rc.conf` and `/etc/resolv.conf` itself, so it would write what nmdaemon read - possibly from other files, see `rcconf_file`/`resolvconf_file` in nmdaemon's configuration - into the system files, and remove a `defaultrouter` that `RCCONF_READ` doesn't report (section 4, item 6).
- Note for testing: the installed nmdaemon reads `/home/peter/Programming/nmdaemon/doc/rc.conf` and `.../doc/resolv.conf` (test copies), so the "Advanced" tab shows their contents, not those of `/etc`. Run-time data (interfaces, SSID, current gateway) is real.
- Checked with an offscreen run (window images of both tabs, both devices) and a second-start test of the single-instance handling.

**Phase 2: write through existing commands** - **Done** (2026-12-17)
- Enable/disable a device: `IF_ENABLE`/`IF_DISABLE` (they set `IFF_UP` at run time, like `ifconfig up/down`). No root needed any more, so the menu entries are shown to every user.
- DNS and search domains: one `RESOLVCONF_WRITE` (new wrapper `SetResolvConf()`), sent only if a shown value changed. It rewrites the whole file, so the domain and the name servers that aren't shown (IPv6, a third IPv4 server) are written back as read. With "Enable Custom DNS" unchecked, resolv.conf is left to the DHCP client (the original tool blanked the name server lines, which left no DNS until the next lease).
- Default gateway: **hidden** (H7, section 8): `RCCONF_WRITE` can't set `defaultrouter` for DHCP interfaces and removes it when such an interface is written (section 4, item 6). Its code sets only the run-time route (`RT_DEF_SET`) for when it comes back.
- "Restart the Network" and the `service network restart` after Apply are removed: changes are applied directly. After Apply the window reloads what nmdaemon reports.
- nmdaemon errors are shown in a message box (`dataError` -> `slotShowError()`).
- `SAVE_ENABLED` removed. Also: Apply now starts disabled (filling the fields used to enable it), and a device action (enable/disable) keeps the selected device selected.
- Checked with a test proxy that forwards read requests to nmdaemon and records write requests instead of passing them on: a save without changes sends nothing; changing DNS 1 sends `RESOLVCONF_WRITE` with the domain, the second server and the search domains kept; with custom DNS unchecked nothing is sent; disable/enable send `IF_DISABLE`/`IF_ENABLE` for the selected device. Not tested against the real files (nmdaemon writes its test copy of resolv.conf, outside this project).

**Phase 3: remove the rest of TrueOS (after the decisions in section 6)** - **Done** (2026-12-17)
- Run as the user (section 3). **Done.**
- The proxy tab, the tray checkbox and installer mode are removed, and the features nmdaemon can't do yet are hidden (done 2026-12-17, sections 6 and 8). Rewrite or remove the code behind the hidden features, since it still uses trueos-libqt5.
- Remove trueos-libqt5 from `NetworkManager.pro` and delete the symlink. **Done** (2026-12-17): the hidden H1-H3 code now calls do-nothing placeholders in `Utils` (section 1); those features must be rewritten for nmdaemon before their switches are turned on.

**Phase 4: features that need nmdaemon additions** (section 4), each one when nmdaemon supports it.

## 6. Decisions (2026-12-17)

1. **Proxy tab:** dropped completely. **Done** (2026-12-17): tab, slots and `loadProxyConfig()`/`saveProxyConfig()` removed.
2. **Tray checkbox:** dropped; starting the tray is the window manager's / session's job. **Done**: `checkSysTray`, `slotSysTray()` and the `xstartup` handling removed.
3. **Installer mode:** dropped. **Done**: `-installer` option, `setInstallerMode()` and `InstallerMode` removed. The unused `setNotRoot()` went too (it referred to the removed checkbox).
4. **Features without nmdaemon support:** hidden until nmdaemon supports them. **Done**; see section 8. In phase 2 the custom gateway was added to them (H7).
5. **Run as the user:** yes, `qnmclient` is meant for that. **Done** in phase 3 (section 3).

6. **H5 (lagg failover) and H6 (access point):** removed instead of hidden. **Done** (2026-12-17): the `checkLagg` checkbox, the lagg preference (`QSettings("PCBSD")`, `/qnmclient/useLagg`) and `enableLagg()` call, the access-point menu entries, `slotSetupAP()`, `slotDisableAP()`, `checkValue()`, the `trueos-dialogAPsetup.h` include; in `qnmclieth`/`qnmcliwifi` the unused `useLagg` member, the never-defined `saveLaggLine()`/`setupEthLagg()` declarations and the commented-out lagg code. The display of `lagg0`'s address for a lagg port (`getIpForIdent()`/`getNetmaskForIdent()`) stays until phase 1 replaces it.

The translation files (`i18n/*.ts`) still contain the strings of the removed widgets until `lupdate` is run again.

## 7. Consequences for the unused shared functions

- Group C, `Utils::validateIPv6()`: needed (phase 1). Keep.
- Group B: only `GetLastError()` is useful (phase 2). `IsDhcp4Enabled()`, `DisableDhcp4()`, `RemoveNetwork()`, `GetLastJailsIPv6()` and `SetActiveScanInterval()` are not needed by `qnmclient` and can be removed.

## 8. Hidden features

Each hidden feature has a switch in `src/NetworkManager/networkman.h` (`FEATURE_* = false`). While it is `false`, the feature's widgets are hidden in `Init()` and its settings are neither loaded nor saved, so existing values in the system files are left untouched. The code of H1-H3 calls `Utils::getConfFileValue()`/`setConfFileValue()`, which since 2026-12-17 are do-nothing placeholders (the original trueos-libqt5 functions edited the system files directly, which can't work when `qnmclient` runs as the user): the code must be rewritten for nmdaemon before a switch is turned on.

To turn a feature back on: add the support to nmdaemon, rewrite the feature's code to use it, then set its switch to `true`.

### H1. Hostname and domain name (`FEATURE_HOSTNAME`)
- **Widgets:** in the "Misc" group (`groupBoxMisc`): `textLabel11` + `lineHostname`, `label_8` + `lineDomainName`.
- **Code:**
  - `loadGlobals()`: reads `hostname=` from `/etc/rc.conf` and splits it into host and domain.
  - `slotCheckGlobalText()`: lower-cases the name, requires one, checks it against `^(([a-z0-9][a-z0-9-].*[a-z0-9])|([a-z0-9]+))$`.
  - `slotSave()`: writes `hostname="<host>[.<domain>]"` in rc.conf, rewrites the `::1` and `127.0.0.1` lines of `/etc/hosts`, and asks for a reboot.
- **nmdaemon needs:** a hostname get/set command: `hostname` at run time, `hostname=` in rc.conf, optionally the `/etc/hosts` lines.

### H2. IPv6 (`FEATURE_IPV6`)
- **Widgets:** the "Enable IPv6 support" group (`groupIPv6`): `lineIPv6Gateway`, `lineIPv6DNS1`/`lineIPv6DNS2` with their "Public servers" buttons (`IPV6DNS1Button`/`IPV6DNS2Button`). The group is also unchecked while hidden.
- **Code:**
  - `loadGlobals()`: IPv6 name servers from `/etc/resolv.conf`; `ipv6_defaultrouter` and `ipv6_activate_all_interfaces` from rc.conf.
  - `slotCheckGlobalText()`: checks that the gateway and the name servers are IPv6 addresses.
  - `slotSave()`: writes the IPv6 name servers first in resolv.conf; sets or removes `ipv6_activate_all_interfaces="YES"` and `ipv6_defaultrouter` in rc.conf.
- **nmdaemon needs:** the IPv6 keys in `RCCONF_READ`/`RCCONF_WRITE` (marked TODO in `rcconf.cpp`) and an `RT_DEF6_SET` command. The IPv6 name servers could come back earlier, through `RESOLVCONF_WRITE`, once phase 2 uses it.

### H3. Custom DNS and gateway kept over DHCP renewals (`FEATURE_DHCP_OVERRIDES`)
- **Widgets:** none of its own. It decided whether "Enable Custom DNS" (`groupDNS`) is checked.
- **Code:**
  - `loadGlobals()`: `groupDNS` checked if `/etc/dhclient.conf` has `supersede domain-name-servers` (dhclient running) or `/usr/local/etc/dhcpcd.conf` has `static domain_name_servers` (dhcpcd running).
  - `slotSave()`: writes or removes those two lines with the custom servers, and `nogateway` in dhcpcd.conf when a custom gateway is set.
- **While hidden:** `groupDNS` is checked when resolv.conf has IPv4 name servers. Saved servers go only to resolv.conf, so dhclient replaces them at the next lease renewal.
- **nmdaemon needs:** an option of `RESOLVCONF_WRITE` that keeps the servers over DHCP (`supersede domain-name-servers` in dhclient.conf, or resolvconf(8)). dhcpcd is not in base: its part (`static domain_name_servers`, `nogateway`) can be dropped.

### H4. Creating a wlan device for a new wireless card (`FEATURE_NEW_WLAN`)
- **Widgets:** the message box "A new wireless device (%1) has been detected. Do you want to enable this device now?" in `detectDev()`.
- **Note (phase 1):** `IF_LIST` lists only ifnet interfaces, so a wireless card without a wlan device never appears in it; re-enabling H4 needs another way to find such cards (sysctl `net.wlan.devices`).
- **Code:** `detectDev()`, `checkWifiWlans()` (looks for `wlans_<card>` in rc.conf), `getNextAvailWlan()` (first free `wlanN` among `wlans_` lines), and a shell script run with `system()`: `ifconfig wlanN create wlandev <card>` and `echo 'wlans_<card>="wlanN"' >> /etc/rc.conf`.
- **While hidden:** a wireless card without a wlan device is not listed, as when the prompt was cancelled before.
- **nmdaemon needs:** `IF_ADD` with a WLAN type (parent card, optional mode), and `wlans_<card>` / `create_args_wlanN` in `RCCONF_READ`/`RCCONF_WRITE`.

### H7. Default gateway kept in rc.conf (`FEATURE_CUSTOM_GATEWAY`)
- **Widgets:** the "Enable Custom Gateway" group (`groupGateway`, `lineGateway`).
- **Code:** `loadGlobals()` (rc.conf's `defaultrouter` from `RCCONF_READ`, else the current route from `GetRouteDefault4()`, unchecked), `slotCheckGlobalText()` (IPv4 check), `slotSave()` (only the run-time route, `SetDefaultGateway4()` = `RT_DEF_SET`).
- **Why hidden:** `RCCONF_READ` doesn't report `defaultrouter` with DHCP interfaces, and `RCCONF_WRITE` can't set it for them - it removes it (section 4, item 6). The original tool wrote `defaultrouter` in rc.conf directly.
- **nmdaemon needs:** section 4, item 6.

### H5, H6: removed
The lagg failover (H5) and the access point (H6) were removed on 2026-12-17 (section 6, item 6).

### Not hidden, replaced in phase 2
- "Restart the Network" (context menu) and the `service network restart` after Apply (`restartNetwork()`): not needed once every change is applied at run time through nmdaemon.
