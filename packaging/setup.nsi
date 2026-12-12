; SPDX-License-Identifier: GPL-3.0-or-later
; Copyright (c) 2026 Gianluigi Tiesi <sherpya@gmail.com>
Unicode true
RequestExecutionLevel admin
SetCompressor zlib
SetDateSave off
AllowSkipFiles off
ShowInstDetails show
ShowUninstDetails show

!include MUI2.nsh
!include WinVer.nsh
!include x64.nsh
!include FileFunc.nsh
!define ARP "Software\Microsoft\Windows\CurrentVersion\Uninstall\wzc2k"
!define MUI_ICON "packaging/icons/wireless.ico"
!define MUI_UNICON "packaging/icons/wireless.ico"

Name "wzc2k ${VERSION}"
OutFile "${OUTPUT}"
InstallDir "$PROGRAMFILES\wzc2k"
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=1033 ProductName "wzc2k"
VIAddVersionKey /LANG=1033 ProductVersion "${VERSION}"
VIAddVersionKey /LANG=1033 FileVersion "${VERSION}.0"
VIAddVersionKey /LANG=1033 FileDescription "wzc2k Wireless Configuration Setup"
VIAddVersionKey /LANG=1033 LegalCopyright "Copyright (C) 2026 Gianluigi Tiesi <sherpya@gmail.com>"

!define MUI_WELCOMEPAGE_TEXT "$(Welcome)"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE CheckWzc
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TEXT "$(Finished)"
!insertmacro MUI_PAGE_FINISH
!define MUI_UNCONFIRMPAGE_TEXT_TOP "$(ConfirmRemoval)"
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Italian"

LangString Welcome ${LANG_ENGLISH} "Install the wireless adapter driver first. Setup installs the wzc2k protocol, service, console and tray application.$\r$\n$\r$\nSetup stops and disables WZCSVC, including wired 802.1X on Windows 2000. Uninstall restores its previous settings.$\r$\n$\r$\nIf Windows asks for a protocol, choose Have Disk and open $INSTDIR\wzc2kio.inf."
LangString Welcome ${LANG_ITALIAN} "Installa prima il driver della scheda wireless. Il programma installa il protocollo, il servizio, la console e l'applicazione per l'area di notifica.$\r$\n$\r$\nWZCSVC verrà arrestato e disattivato, incluso 802.1X su Ethernet in Windows 2000. La disinstallazione ripristinerà lo stato precedente.$\r$\n$\r$\nSe Windows richiede un protocollo, scegli Disco driver e apri $INSTDIR\wzc2kio.inf."
LangString Finished ${LANG_ENGLISH} "Open the wireless icon next to the clock or run wzc2ktray.exe to choose a network. You can remove wzc2k from Add/Remove Programs."
LangString Finished ${LANG_ITALIAN} "Apri l'icona delle reti senza fili accanto all'orologio o esegui wzc2ktray.exe per scegliere una rete. Puoi rimuovere wzc2k da Installazione applicazioni."
LangString ConfirmRemoval ${LANG_ENGLISH} "Remove wzc2k and restore the previous WZCSVC settings? Saved networks will be kept."
LangString ConfirmRemoval ${LANG_ITALIAN} "Rimuovere wzc2k e ripristinare lo stato precedente di WZCSVC? Le reti salvate verranno conservate."
LangString WrongOS ${LANG_ENGLISH} "This package requires 32-bit Windows 2000 SP4 or Windows XP."
LangString WrongOS ${LANG_ITALIAN} "Questo pacchetto richiede Windows 2000 SP4 o Windows XP a 32 bit."
LangString Busy ${LANG_ENGLISH} "Another wzc2k setup operation is running."
LangString Busy ${LANG_ITALIAN} "È già in corso un'altra installazione di wzc2k."
LangString Conflict ${LANG_ENGLISH} "The folder or Add/Remove Programs entry does not belong to this installation. Check $INSTDIR."
LangString Conflict ${LANG_ITALIAN} "La cartella o la voce in Installazione applicazioni non appartiene a questa installazione. Controlla $INSTDIR."
LangString Failed ${LANG_ENGLISH} "wzc2k-setup.exe returned $0. See the details and $WINDIR\setupapi.log. You can retry setup."
LangString Failed ${LANG_ITALIAN} "wzc2k-setup.exe ha restituito $0. Consulta i dettagli e $WINDIR\setupapi.log. Puoi riprovare."
LangString FilesError ${LANG_ENGLISH} "Could not update the package files or registration. Close any open files and retry as administrator."
LangString FilesError ${LANG_ITALIAN} "Impossibile aggiornare i file o la registrazione. Chiudi i file in uso e riprova come amministratore."
LangString HaveDisk ${LANG_ENGLISH} "If prompted, choose Have Disk and open $INSTDIR\wzc2kio.inf."
LangString HaveDisk ${LANG_ITALIAN} "Se richiesto, scegli Disco driver e apri $INSTDIR\wzc2kio.inf."
LangString ActiveWzc ${LANG_ENGLISH} "WZCSVC is running. Stopping it may disconnect wired or wireless networks that use 802.1X. Stop it and continue?"
LangString ActiveWzc ${LANG_ITALIAN} "WZCSVC è in esecuzione. Arrestando il servizio potresti perdere la connessione alle reti cablate o senza fili che usano 802.1X. Arrestarlo e continuare?"
LangString HelperLanguage ${LANG_ENGLISH} "/lang:en"
LangString HelperLanguage ${LANG_ITALIAN} "/lang:it"

; Match the tray's primary language IDs. A command-line override is temporary.
!macro SelectLanguage
    ReadRegDWORD $0 HKCU "Software\wzc2k" "TrayLanguage"
    ${If} $0 != 9
    ${AndIf} $0 != 16
        System::Call 'kernel32::GetUserDefaultUILanguage() i.r0'
        IntOp $0 $0 & 0x3ff
    ${EndIf}
    ${GetParameters} $1
    ${GetOptions} $1 "/lang:" $2
    ${If} $2 == "it"
        StrCpy $0 16
    ${ElseIf} $2 == "en"
        StrCpy $0 9
    ${EndIf}
    StrCpy $LANGUAGE ${LANG_ENGLISH}
    ${If} $0 == 16
        StrCpy $LANGUAGE ${LANG_ITALIAN}
    ${EndIf}
    ClearErrors
!macroend

; The helper checks the actual state again and owns the restore journal.
Function CheckWzc
    System::Call 'advapi32::OpenSCManagerW(p 0, p 0, i 1) p.r0'
    StrCmp $0 0 done
    System::Call 'advapi32::OpenServiceW(p r0, w "WZCSVC", i 4) p.r1'
    System::Call 'advapi32::CloseServiceHandle(p r0)'
    StrCmp $1 0 done
    System::Alloc 28
    Pop $2
    System::Call 'advapi32::QueryServiceStatus(p r1, p r2) i.r3'
    System::Call 'advapi32::CloseServiceHandle(p r1)'
    ${If} $3 != 0
        System::Call '*$2(i, i.r4)'
    ${EndIf}
    System::Free $2
    ${If} $3 != 0
    ${AndIf} $4 != 1
        MessageBox MB_YESNO|MB_ICONEXCLAMATION|MB_DEFBUTTON2 "$(ActiveWzc)" IDYES done
        Abort
    ${EndIf}
done:
FunctionEnd

!macro Fail TEXT
    DetailPrint "$(${TEXT})"
    MessageBox MB_OK|MB_ICONSTOP "$(${TEXT})" /SD IDOK
    SetErrorLevel 1
    Abort
!macroend

!macro Lock
    ; Keep the package lock separate from the helper's installation mutex.
    System::Call 'kernel32::CreateMutexW(p 0, i 0, w "Global\Wzc2kPackageSetup") p.r0 ?e'
    Pop $1
    ${If} $0 == 0
    ${OrIf} $1 == 183
        !insertmacro Fail Busy
    ${EndIf}
    ; Never take an arbitrary destination from /D or from the registry.
    StrCpy $INSTDIR "$PROGRAMFILES\wzc2k"
!macroend

!macro CheckOwner
    ReadRegStr $0 HKLM "${ARP}" "InstallLocation"
    ReadRegStr $1 HKLM "${ARP}" "UninstallString"
    ${If} $0 != "$INSTDIR"
    ${OrIf} $1 != '"$INSTDIR\uninstall.exe"'
        !insertmacro Fail Conflict
    ${EndIf}
!macroend

Function .onInit
    !insertmacro SelectLanguage
    ${If} ${RunningX64}
    ${OrIfNot} ${AtLeastWin2000}
    ${OrIfNot} ${AtMostWinXP}
        !insertmacro Fail WrongOS
    ${EndIf}
    ${If} ${IsWin2000}
    ${AndIfNot} ${AtLeastServicePack} 4
        !insertmacro Fail WrongOS
    ${EndIf}
    !insertmacro Lock
FunctionEnd

Function un.onInit
    !insertmacro SelectLanguage
    !insertmacro Lock
    !insertmacro CheckOwner
    ReadRegStr $0 HKLM "${ARP}" "DisplayVersion"
    ${If} $0 != "${VERSION}"
        !insertmacro Fail Conflict
    ${EndIf}
FunctionEnd

!macro RunHelper ACTION
    StrCpy $2 ""
    IfSilent 0 +2
    StrCpy $2 " --silent"
    nsExec::ExecToLog '"$INSTDIR\wzc2k-setup.exe" ${ACTION}$2 $(HelperLanguage)'
    Pop $0
    StrCmp $0 "3010" 0 +3
        SetRebootFlag true
        SetErrorLevel 3010
    ${If} $0 != "0"
    ${AndIf} $0 != "3010"
        !insertmacro Fail Failed
    ${EndIf}
!macroend

!macro RemoveFiles
    Delete "$INSTDIR\wzc2k.exe"
    Delete "$INSTDIR\wzc2ktray.exe"
    Delete "$INSTDIR\wzc2ksvc.exe"
    Delete "$INSTDIR\wzc2kio.sys"
    Delete "$INSTDIR\wzc2kio.inf"
    Delete "$INSTDIR\README.md"
    Delete "$INSTDIR\LICENSE"
!macroend

Var Fresh
Section "wzc2k"
    ; Only claim a new directory or repair a registered copy. A previous
    ; command-line installation has a service journal but no package entry.
    System::Call 'advapi32::RegCreateKeyExW(p 0x80000002, w "${ARP}", i 0, p 0, i 0, i 0x2001f, p 0, *p .r1, *i .r2) i.r0'
    ${If} $0 != 0
        !insertmacro Fail FilesError
    ${EndIf}
    System::Call 'advapi32::RegCloseKey(p r1)'
    ${If} $2 == 1
        System::Call 'kernel32::CreateDirectoryW(w "$INSTDIR", p 0) i.r0'
        ${If} $0 == 0
            DeleteRegKey /ifempty HKLM "${ARP}"
            !insertmacro Fail Conflict
        ${EndIf}
        StrCpy $Fresh 1
    ${Else}
        !insertmacro CheckOwner
    ${EndIf}

    SetOutPath "$INSTDIR"
    File "${PACKAGE}/wzc2k-setup.exe"
    File "${PACKAGE}/wzc2k.exe"
    File "${PACKAGE}/wzc2ksvc.exe"
    File "${PACKAGE}/wzc2ktray.exe"
    File "${PACKAGE}/wzc2kio.sys"
    File "${PACKAGE}/wzc2kio.inf"
    File "${PACKAGE}/README.md"
    File "${PACKAGE}/LICENSE"
    ; The helper may start the tray. Neither process should keep the
    ; installation directory open as its working directory.
    SetOutPath "$SYSDIR"

    ClearErrors
    WriteUninstaller "$INSTDIR\uninstall.exe"
    WriteRegStr HKLM "${ARP}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegStr HKLM "${ARP}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKLM "${ARP}" "DisplayIcon" "$INSTDIR\uninstall.exe"
    WriteRegStr HKLM "${ARP}" "DisplayName" "wzc2k Wireless Configuration"
    WriteRegStr HKLM "${ARP}" "Publisher" "Gianluigi Tiesi"
    WriteRegStr HKLM "${ARP}" "DisplayVersion" "${VERSION}"
    WriteRegDWORD HKLM "${ARP}" "NoModify" 1
    WriteRegDWORD HKLM "${ARP}" "NoRepair" 1
    ${If} ${Errors}
        !insertmacro Fail FilesError
    ${EndIf}
    DetailPrint "$(HaveDisk)"
    !insertmacro RunHelper install
SectionEnd

Function .onInstFailed
    ; Preserve a recovery path if the native rollback itself failed.
    ${If} $Fresh == 1
        ClearErrors
        ReadRegDWORD $0 HKLM "SYSTEM\CurrentControlSet\Services\Wzc2k" "Type"
        IfErrors 0 done
        ClearErrors
        EnumRegValue $0 HKLM "Software\wzc2k\Installation" 0
        IfErrors 0 done
        SetOutPath "$SYSDIR"
        !insertmacro RemoveFiles
        Delete "$INSTDIR\wzc2k-setup.exe"
        Delete "$INSTDIR\uninstall.exe"
        DeleteRegKey HKLM "${ARP}"
        RMDir "$INSTDIR"
    ${EndIf}
done:
FunctionEnd

Section "Uninstall"
    SetOutPath "$SYSDIR"
    !insertmacro RunHelper uninstall
    ClearErrors
    !insertmacro RemoveFiles
    ${If} ${Errors}
        !insertmacro Fail FilesError
    ${EndIf}
    ; Keep the helper available until a retry no longer needs it.
    Delete "$INSTDIR\wzc2k-setup.exe"
    ${If} ${Errors}
        !insertmacro Fail FilesError
    ${EndIf}
    DeleteRegKey HKLM "${ARP}"
    ${If} ${Errors}
        !insertmacro Fail FilesError
    ${EndIf}
    Delete "$INSTDIR\uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
