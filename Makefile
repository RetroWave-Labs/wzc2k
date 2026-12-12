CROSS ?= i686-w64-mingw32-
CC := $(CROSS)gcc
OUT ?= build
MAKENSIS ?= makensis
VERSION := $(strip $(file <VERSION))
comma := ,
RELEASE := $(OUT)/wzc2k-$(VERSION)
PKG := $(OUT)/package
DDK ?= $(realpath $(dir $(shell $(CC) -print-file-name=libndis.a))/../include/ddk)
SOURCE_DATE_EPOCH ?= $(or $(shell git log -1 --format=%ct 2>/dev/null),0)
export SOURCE_DATE_EPOCH
CFLAGS := -std=gnu11 -Os -g -Wall -Wextra -Werror=implicit-function-declaration -Werror=incompatible-pointer-types -D_WIN32_WINNT=0x0500 -DWINVER=0x0500 -march=i586 -ffile-prefix-map=$(CURDIR)=.
RSNA := $(wildcard vendor/rsna/rsna_*.c)
USERFLAGS := -Wl,--subsystem,console:5.0,--major-os-version,5,--minor-os-version,0,--insert-timestamp -static-libgcc
FILES := $(addprefix $(PKG)/,wzc2kio.sys wzc2k.exe wzc2ksvc.exe wzc2ktray.exe wzc2k-setup.exe wzc2kio.inf LICENSE README.md)
.DEFAULT_GOAL := archive
.DELETE_ON_ERROR:
.PHONY: package archive screenshots installer release test
package: $(FILES)
	python3 tools/check-images.py $(filter %.exe %.sys %.inf,$(FILES))
screenshots: $(OUT)/screenshots/wzc2ktray.exe
	python3 tools/check-images.py "$<"
archive: $(OUT)/wzc2k-win2k-i386.zip
$(OUT)/wzc2k-win2k-i386.zip: $(FILES) tools/archive-package.py | package
	python3 tools/archive-package.py "$@" $(FILES)
installer: $(RELEASE)-setup.exe
	python3 tools/check-images.py --installer "$<" $(FILES)
$(RELEASE)-setup.exe: packaging/setup.nsi packaging/icons/wireless.ico VERSION $(FILES) Makefile | package
	$(MAKENSIS) -V2 -WX -NOCD -INPUTCHARSET UTF8 "-DVERSION=$(VERSION)" "-DOUTPUT=$@" "-DPACKAGE=$(PKG)" $<
release: installer archive
	cp "$(OUT)/wzc2k-win2k-i386.zip" "$(RELEASE)-win2k-i386.zip"
	sha256sum "$(RELEASE)-setup.exe" "$(RELEASE)-win2k-i386.zip"
$(PKG) $(OUT)/ddk $(OUT)/screenshots:
	mkdir -p "$@"
$(OUT)/ddk/ndis.h: tools/mingw-ndis.py $(DDK)/ndis.h | $(OUT)/ddk
	python3 $< "$(DDK)" "$@"
$(OUT)/%.res.o: packaging/version.rc VERSION Makefile | $(PKG)
	$(CROSS)windres --codepage=65001 -Isrc -Ipackaging/icons -DRES_$(subst -,_,$*) -DW2_VERSION=$(VERSION) \
	    -DW2_WORDS=$(subst .,$(comma),$(VERSION).0) -i "$<" -o "$@"
$(OUT)/wzc2ktray.res.o: packaging/tray.rc src/trayres.h $(wildcard packaging/icons/*.ico)
$(OUT)/wzc2kio.debug.sys: src/protocol.c $(OUT)/wzc2kio.res.o src/wire.h src/receive.h $(OUT)/ddk/ndis.h Makefile
	$(CC) $(CFLAGS) -DNDIS50 -D_X86_=1 -DNTDDI_VERSION=0x05000400 -DNTDDI_WINVISTA=NTDDI_VISTA -fms-extensions -isystem $(OUT)/ddk -isystem $(DDK) -ffreestanding -fno-builtin -mgeneral-regs-only -fno-stack-protector -nostdlib -Wl,--entry,_DriverEntry@8,--subsystem,native:5.0,--major-os-version,5,--minor-os-version,0,--wdmdriver,--enable-reloc-section,--insert-timestamp,-Map,$(OUT)/wzc2kio.map $< $(OUT)/wzc2kio.res.o -lndis -lntoskrnl -lhal -lgcc -o $@
$(PKG)/wzc2kio.sys: $(OUT)/wzc2kio.debug.sys | $(PKG)
	$(CROSS)objcopy --strip-all "$<" "$@"
$(PKG)/wzc2k.exe: src/cli.c src/client.c $(OUT)/wzc2k.res.o src/client.h src/wire.h Makefile | $(PKG)
	$(CC) $(CFLAGS) $(USERFLAGS) -municode -s src/cli.c src/client.c $(OUT)/wzc2k.res.o -ladvapi32 -o $@
$(OUT)/tray.o: packaging/tray.rc src/trayres.h $(wildcard packaging/icons/*.ico) | $(PKG)
	$(CROSS)windres --codepage=65001 -Isrc -Ipackaging/icons -i $< -o $@
$(PKG)/wzc2ktray.exe: | $(PKG)
$(OUT)/screenshots/wzc2ktray.exe: private override CFLAGS += -DW2_SCREENSHOTS
$(OUT)/screenshots/wzc2ktray.exe: $(OUT)/epoch | $(OUT)/screenshots
$(PKG)/wzc2ktray.exe $(OUT)/screenshots/wzc2ktray.exe: src/tray.c src/client.c src/client.h src/access.h src/wire.h src/trayres.h $(OUT)/wzc2ktray.res.o Makefile
	$(CC) $(CFLAGS) $(subst console:5.0,windows:5.0,$(USERFLAGS)) -municode -s src/tray.c src/client.c $(OUT)/wzc2ktray.res.o -lcomctl32 -lshell32 -luser32 -ladvapi32 -o $@
$(PKG)/wzc2ksvc.exe: src/service.c src/station.c $(OUT)/wzc2ksvc.res.o src/station.h src/wire.h $(RSNA) $(wildcard vendor/rsna/*.h) Makefile | $(PKG)
	$(CC) $(CFLAGS) $(USERFLAGS) -DRSNA_USE_STDINT -Ivendor/rsna -s src/service.c src/station.c $(OUT)/wzc2ksvc.res.o $(RSNA) -liphlpapi -lcrypt32 -ladvapi32 -o $@
$(PKG)/wzc2k-setup.exe: src/setup.c $(OUT)/wzc2k-setup.res.o Makefile | $(PKG)
	$(CC) $(CFLAGS) $(USERFLAGS) -municode -s $< $(OUT)/wzc2k-setup.res.o -lole32 -luuid -lsetupapi -ladvapi32 -luser32 -o $@
$(PKG)/wzc2kio.inf: packaging/wzc2kio.inf.in VERSION Makefile | $(PKG)
	sed 's/@FILE_VERSION@/$(VERSION).0/;s/$$/\r/' "$<" > "$@"
# The release ZIP does not include repository screenshots.
$(PKG)/README.md: README.md Makefile | $(PKG)
	sed '/docs\/wzc2ktray\.png/d' "$<" > "$@"
$(PKG)/%: % | $(PKG)
	cp "$<" "$@"
test: | $(PKG)
	$(HOSTCC) -std=c99 -O2 -Wall -Wextra tests/receive.c -o $(OUT)/test-receive
	$(OUT)/test-receive
	$(HOSTCC) -std=c99 -D_RSNA_HOST_TEST $(RSNA) vendor/rsna/test_rsna.c -o $(OUT)/test-rsna
	$(OUT)/test-rsna
HOSTCC ?= cc

.PHONY: FORCE
$(OUT)/epoch: FORCE | $(PKG)
	@echo "$(SOURCE_DATE_EPOCH)" | cmp -s - "$@" || echo "$(SOURCE_DATE_EPOCH)" > "$@"
$(OUT)/wzc2kio.debug.sys $(filter %.exe,$(FILES)): $(OUT)/epoch

WINE ?= wine64
TESTCC ?= x86_64-w64-mingw32-gcc
.PHONY: test-setup
test-setup: | $(PKG)
	$(TESTCC) -std=gnu11 -O2 -Wall -Wextra tests/setup.c -lole32 -luuid -lsetupapi -ladvapi32 -luser32 -o $(OUT)/test-setup.exe
	WINEDEBUG=-all $(WINE) $(OUT)/test-setup.exe

.PHONY: test-service
test-service: | $(PKG)
	$(TESTCC) -std=gnu11 -O2 -Wall -Wextra -DRSNA_USE_STDINT -Ivendor/rsna tests/station-replay.c $(RSNA) -liphlpapi -lcrypt32 -ladvapi32 -o $(OUT)/test-service.exe
	WINEDEBUG=-all $(WINE) $(OUT)/test-service.exe

.PHONY: test-pipe
test-pipe: | $(PKG)
	$(TESTCC) -std=gnu11 -O2 -Wall -Wextra tests/pipe.c -ladvapi32 -o $(OUT)/test-pipe.exe
	WINEDEBUG=-all $(WINE) $(OUT)/test-pipe.exe

.PHONY: test-tray
test-tray: $(OUT)/test-tray.exe
	WINEDEBUG=-all $(WINE) $< en
	WINEDEBUG=-all $(WINE) $< it

$(OUT)/test-tray.exe: tests/tray.c src/tray.c src/trayres.h src/wire.h src/access.h src/client.h $(OUT)/tray.o | $(PKG)
	$(CC) $(CFLAGS) tests/tray.c $(OUT)/tray.o -lcomctl32 -lshell32 -luser32 -ladvapi32 -o $@

# Read-only diagnostic for Windows 10/11, built separately from the Windows 2000 package.
$(OUT)/wlan-permissions.exe: tools/wlan-permissions.c | $(PKG)
	$(CC) -std=c99 -Os -Wall -Wextra -s $< -lwlanapi -o $@

# Supply the path to the separately built RDC hostapd test radio.
.PHONY: test-hostap
test-hostap: $(OUT)/hostap-station.exe
	python3 tests/hostap.py --auth "$(RDC_AUTH)" --station "$<" --wine "$(WINE)"

$(OUT)/hostap-station.exe: tests/hostap-station.c src/station.c src/station.h src/wire.h $(RSNA) $(wildcard vendor/rsna/*.h) | $(PKG)
	$(TESTCC) -std=gnu11 -O2 -Wall -Wextra -DRSNA_USE_STDINT -Ivendor/rsna $< $(RSNA) -liphlpapi -lcrypt32 -ladvapi32 -o $@
