# Denir Firmware Debug Kit (DFDK)

[English](README.md) | 正體中文

用於韌體除錯的文字介面工具，可檢視與修改 x86 電腦的硬體。
支援 Linux、FreeBSD、Haiku、Windows、UEFI、DOS，也能在沒有作業系統的環境下執行。

DFDK 分支自 Merck Hung 的 [LFDK (Linux Firmware Debug Kit)](https://sourceforge.net/projects/lfdk/)，
並接續 <https://github.com/denir-li/lfdk2> 繼續開發。目前版本為 0.9：已在模擬器中測試，尚未在實機上測試。

## 快速開始（Linux）

1. sudo apt-get -y install libncurses5-dev
2. make -C dfdk
3. sudo dfdk/dfdk

這樣不需要核心模組，因此核心更新後不必重新編譯任何東西。
`dfdd` 驅動程式為選用，載入後就會使用，請見 [Linux](#linux)。

作者：Denir Li (<denir-li@users.noreply.github.com>)。此信箱無法收信，如有任何問題或發現 bug，請到 Issues 回報：<https://github.com/denir-li/dfdk/issues>

## 畫面展示

| | |
|---|---|
| ![PCI 裝置清單，名稱來自 pci.ids](docs/screenshots/pci-list.png)<br>PCI 裝置清單，名稱來自 pci.ids | ![裝置的組態空間](docs/screenshots/pci-registers.png)<br>裝置的組態空間 |
| ![同一裝置解析後的內容，如同 lspci -vvv](docs/screenshots/pci-decoded.png)<br>同一裝置解析後的內容，如同 `lspci -vvv` | ![實體記憶體，搜尋文字後的結果](docs/screenshots/memory.png)<br>實體記憶體，搜尋文字後的結果 |
| ![ACPI 表格與 SMBIOS 結構](docs/screenshots/tables.png)<br>ACPI 表格與 SMBIOS 結構 | ![CPU 的常用 MSR](docs/screenshots/msr.png)<br>CPU 的常用 MSR |
| ![SMBus 上的記憶體模組](docs/screenshots/smbus.png)<br>SMBus 上的記憶體模組 | ![晶片組的看門狗（TCO）](docs/screenshots/tco.png)<br>晶片組的看門狗（TCO） |
| ![UEFI 變數（直接在 UEFI 上執行）](docs/screenshots/uefi-variables.png)<br>UEFI 變數（直接在 UEFI 上執行） | ![與先前儲存的內容比較，標示有變動的部分](docs/screenshots/compare.png)<br>與先前儲存的內容比較，標示有變動的部分 |

以上畫面擷取自 QEMU 虛擬機，由 Multiboot 載入程式啟動，UEFI 變數則是在 UEFI 上執行。
其中記憶體模組的內容為範例資料。


## 支援平台

各平台共用相同的畫面，各自只需提供 `dfdk/hal.h` 中的函式。

| 平台 | 編譯指令 | 需求 | 狀態 |
|---|---|---|---|
| Linux | `make -C dfdk` | root；同版本的 `dfdd_drv.ko` 為選用 | 已在 QEMU 中以 6.8 核心測試 |
| FreeBSD | `make -C dfdk freebsd` | root、`kern.securelevel` 為 0 以下；不需編譯驅動程式 | 已在 QEMU 中以 14.2 amd64 測試 |
| Haiku | `make -C dfdk haiku` | `pkgman install ncurses6_devel`；使用系統的 `poke` 驅動程式 | 已在 QEMU 中以 R1/beta5 x86_64 測試 |
| Windows x64 | `make -C dfdk windows` | `gcc-mingw-w64-x86-64`；系統管理員權限、自行簽署的 `dfdd.sys` | 32 位元版已在 QEMU 中的 ReactOS 0.4.16 測試，64 位元版尚未執行過 |
| UEFI x64 | `make -C dfdk uefi` | `gnu-efi`、`gcc-mingw-w64-x86-64` | 原型，已用 OVMF 測試 |
| BIOS（無作業系統） | `make -C dfdk multiboot` | 支援 `-m32` 的 `gcc`；GRUB 或其他 Multiboot 載入器 | 已在 QEMU 中以 GRUB 2.12 測試 |
| DOS | `make -C dfdk dos` | DJGPP；執行時需要 CWSDPMI.EXE 或其他 DPMI host | 已在 QEMU 中的 FreeDOS 1.1 搭配 CWSDPMI r7 測試 |

FreeBSD 會讀取 `pciids` 套件的 `pci.ids`，沒有的話改用基本系統的 `pci_vendors`。
Haiku 在目前目錄尋找 `pci.ids`（`-n` 可指定其他檔案）；在 `dfdk/` 目錄中啟動程式即可使用該處的檔案。
Haiku 上的 PCIe 延伸組態空間需要以 BIOS 開機，因為要透過 BIOS 區域中的 ACPI 表格找到它。

UEFI 版在啟動它的磁碟區根目錄尋找 `pci.ids`，DOS 版則在 `dfdk.exe` 所在的目錄尋找。

## Linux

如果 `/dev/dfdd` 存在，`dfdk` 就會使用它；`-d none` 則忽略它。差異如下：

| | 無 dfdd | 無 dfdd，lockdown 模式 | 有 dfdd |
|---|---|---|---|
| PCI 組態空間讀取 | 可 | 可 | 可 |
| PCI 組態空間寫入 | 可 | 不可 | 可 |
| I/O port、CMOS | 可 | 不可 | 可 |
| MMIO、ROM | 可 | 不可 | 可 |
| 系統 RAM 讀取 | 可 | 可 | 可 |
| 系統 RAM 寫入 | 不可 | 不可 | 可 |

* 核心拒絕存取時，畫面會顯示訊息，被拒絕的位元組顯示為 `FF`。
* Lockdown 通常由 Secure Boot 啟用。它也會拒絕未用已註冊金鑰簽署的模組。
* 啟用 `CONFIG_IO_STRICT_DEVMEM` 的核心，會拒絕存取驅動程式正在使用的 MMIO。以 `iomem=relaxed` 開機即可放行。
* 核心設為唯讀的記憶體頁（例如核心程式碼），dfdd 會拒絕寫入，因為硬寫會讓系統停擺。
* 沒有 dfdd 時，只會列出核心已知的 PCI 裝置。`echo 1 > /sys/bus/pci/rescan` 可尋找新裝置。

編譯並載入驅動程式：執行 `make`，再執行 `sudo insmod bin/dfdd_drv.ko`。

## Windows

`dfdk.exe` 會從自己所在的目錄載入 `dfdd.sys`，結束時移除。`pci.ids` 也放在同一目錄。
請以系統管理員身分執行。只有具備「載入驅動程式」權限的程序能開啟此驅動，其他使用者無法透過它存取硬體。

Windows x64 只載入已簽署的驅動程式。在**測試機**上可以自行簽署：

1. `powershell -ExecutionPolicy Bypass -File sign.ps1`
2. 在韌體設定中關閉 Secure Boot。
3. 以系統管理員執行 `bcdedit /set testsigning on`，然後重新開機。如果有啟用 BitLocker，請先備妥修復金鑰。

`bcdedit /set testsigning off` 可改回原狀。若要在 Linux 上簽署：

```
openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 \
    -subj "/CN=DFDK Test Signing" -addext "extendedKeyUsage=codeSigning"
osslsigncode sign -h sha256 -certs cert.pem -key key.pem -in dfdd.sys -out signed.sys
```

Windows 會拒絕對應某些位址，例如它自己的分頁表，此時畫面上會顯示訊息。

### Windows PE

`winpe.cmd` 可製作開機後直接啟動 `dfdk` 的媒體，不會動到電腦上原有的 Windows。
需要 Windows ADK 與 Windows PE 附加元件。以系統管理員身分在「部署與映像工具環境」中執行：

```
winpe.cmd /iso C:\winpe-dfdk C:\dfdk.iso
winpe.cmd /ufd C:\winpe-dfdk E:
```

`/ufd` 會**清除** USB 磁碟的內容。媒體上的驅動程式會被簽署並啟用測試簽章模式，但仍需關閉 Secure Boot。

32 位元版：`make -C dfdk -B windows WIN_CC=i686-w64-mingw32-gcc`。

## 從 GRUB 啟動（UEFI）

將 `dfdk.efi` 複製到 FAT 分割區的 `EFI/dfdk/`，`pci.ids` 放在同一分割區的根目錄。
把以下內容加到 `/etc/grub.d/40_custom`，再執行 `sudo update-grub`：

```
menuentry "DFDK" {
    insmod chain
    search --no-floppy --file --set=root /EFI/dfdk/dfdk.efi
    chainloader /EFI/dfdk/dfdk.efi
}
```

按 `Q` 返回 GRUB 選單。除非 `dfdk.efi` 已用註冊過的金鑰簽署，否則必須關閉 Secure Boot。
此方式需要以 UEFI 開機，BIOS 開機請見下一節。

## 從 GRUB 啟動（BIOS）

將 `dfdk.elf` 與 `pci.ids` 複製到 `/boot`。如果 `/boot` 是獨立的分割區，下列路徑中的 `/boot` 要拿掉。

```
menuentry "DFDK" {
    search --no-floppy --file --set=root /boot/dfdk.elf
    multiboot2 /boot/dfdk.elf
    module2 /boot/pci.ids
}
```

它也有 Multiboot 1 標頭，可用 `multiboot` 與 `module` 指令。

* SYSLINUX 與 ISOLINUX 也能啟動：`KERNEL mboot.c32` 搭配 `APPEND /dfdk.elf --- /pci.ids`
* 在沒有作業系統的情況下以 VGA 文字模式執行。
* 使用 USB 鍵盤需要 BIOS 支援 legacy USB。
* 無法返回 GRUB，按 `Q` 會重新啟動電腦。
* 存取 4GB 以上的記憶體需要支援 PAE 的 CPU。

### 序列埠主控台

在 `dfdk.elf` 後面加上 `console=ttyS0,115200`：

```
    multiboot2 /boot/dfdk.elf console=ttyS0,115200
```

* `ttyS0` 至 `ttyS3` 對應 3F8、2F8、3E8、2E8。其他序列埠請直接指定 I/O 位址，例如 `console=0x3e0,115200`。不支援只有記憶體對應暫存器的 UART。
* 8N1，無流量控制。預設速率為 115200。
* 終端機必須相容 ANSI/VT100，且至少 80x25 字元。VGA 與 PS/2 鍵盤仍可同時使用。
* 終端機較晚連接時，按 Ctrl-L 重繪畫面。
* 如果 BIOS 的主控台重導向與 DFDK 使用同一個序列埠，請關閉 POST 之後的重導向。

## 單一執行檔

| 平台 | 指令 | 產出 |
|---|---|---|
| Linux | `make -C dfdk static` | 靜態連結的 `dfdk`，內含 `pci.ids` 與常見的終端機描述 |
| FreeBSD | `make -C dfdk freebsd-static` | 靜態連結的 `dfdk-freebsd`，內含 `pci.ids` |
| Windows | `dfdk.exe -p single.exe` | 內含 `dfdd.sys` 與 `pci.ids` 的 `dfdk.exe` 副本，不需要編譯器 |
| UEFI、BIOS、DOS、Haiku | 加上 `EMBED=1`，例如 `make -C dfdk -B uefi EMBED=1` | 內含 `pci.ids` |

* 如果找得到 `pci.ids` 檔案，仍會優先使用它。
* Windows：要**先**簽署 `dfdd.sys` 再執行 `-p`。`dfdk` 執行期間，驅動程式會解壓到 `System32\drivers`。
* FreeBSD 版請在需要支援的最舊版本上編譯。它使用基本系統的終端機資料庫。
* Haiku 的系統函式庫一律是動態連結，且必須安裝 `ncurses6`。DOS 版仍需要 DPMI host。

## 按鍵

* `P` PCI 清單、`M` 記憶體、`I` I/O port、`O` CMOS、`R` MSR、`T` ACPI 與 SMBIOS 表格、`U` SMBus 與記憶體模組、`V` UEFI 變數、`K` 晶片（Super I/O、Index/Data port、TCO 看門狗）、`H` 說明、`Q` 離開
* `L` 在 PCI 畫面解析裝置的暫存器內容，見下文
* `/` 搜尋，見下文
* `S` 存檔、`X` 與存檔比較、`N` 跳到下一個差異，見下文
* `W` 或 `F7` 切換單次存取寬度：8、16、32 位元。讀寫都使用指定的寬度，許多 MMIO 暫存器有此要求。CMOS 固定為 8 位元，PCI 組態空間固定以 32 位元讀取。
* 方向鍵移動，輸入十六進位數字後按 Enter 寫入。Backspace 修正，Esc 或其他按鍵取消。
* PgUp／PgDn 切換裝置或位址
* `[` 與 `]` 選擇 PCIe 延伸組態空間的 256 位元組分頁（PCI 裝置畫面）。上下鍵會接續到相鄰分頁。

列標籤上方的數字是游標所在的偏移或位址（低 16 位元）。PCI 清單中的 `*` 表示 PCI Express 裝置。

### PCI 暫存器解析

在 PCI 清單或裝置畫面按 `L`，會以 `lspci -vvv` 的格式顯示暫存器內容：控制與狀態、位址範圍、橋接器視窗，以及所有 capability，例如 MSI、連線速度與寬度、插槽、AER、ACS、SR-IOV、L1 substates、DPC。內容每秒重新讀取。`[` 與 `]` 切換上一個／下一個裝置，`/` 搜尋文字，`S` 存成文字檔，`L` 或 Esc 返回暫存器畫面。

* Capability 直接由 PCI Utilities 的 lspci 程式碼解析，請見 `dfdk/pciutils/README`。
* 不會寫入裝置，因此不顯示位址範圍的大小與 VPD（vital product data）。
* 也不顯示只有作業系統知道的資訊：驅動程式、IOMMU group、NUMA node，以及 MSI 使用的中斷。
* AER 等延伸 capability 需要 4KB 組態空間。系統不提供存取時會略過。
* 要比較差異，請在暫存器畫面使用 `X`。

### MSR

顯示從指定位址起的 16 個 MSR。`L` 切換到常用 MSR 清單，`[` 與 `]` 切換 CPU，按 Enter 寫入最長 64 位元的值。`--------` 表示 CPU 或系統拒絕讀取。**寫入錯誤的值可能讓機器立刻當機。**

* Linux：需要 dfdd 或 `modprobe msr`。Lockdown 模式下 msr 模組只能讀取。
* FreeBSD：`kldload cpuctl`
* UEFI 與 BIOS 版：只能存取第一個 CPU
* Haiku 不支援；DOS 也不支援，因為 DPMI 程式沒有此權限

### 表格

列出 ACPI 表格與 SMBIOS 結構及其位址，按 Enter 在記憶體畫面檢視。Windows 與 Haiku 上只有以 BIOS 開機的機器找得到。Lockdown 模式下 Linux 需要 dfdd。

### SMBus 與記憶體模組

`U` 尋找記憶體模組（位址 50h 至 57h），顯示類型、容量與料號。按 Enter 檢視 SPD 內容。要檢視其他裝置的 256 個暫存器，輸入其十六進位位址後按 Enter。

* 絕不修改裝置的內容。為了讀完 DDR4 或 DDR5 的 SPD，必須切換分頁，讀完後會切回原分頁。
* 少數裝置即使只讀取也會受影響，因此其他位址只在您指定時才讀取。
* 只支援 Intel 晶片組的 SMBus 控制器（I/O 對應），且韌體必須已啟用它。
* 伺服器常將記憶體模組接到 CPU 的記憶體控制器或 BMC，這類模組在此看不到。
* 如果晶片組禁止寫入 50h-57h，DDR5 模組只能讀到前 128 位元組。

### 晶片：Super I/O、Index/Data port

按 `K` 顯示清單。按 Enter 之前不會存取任何硬體。

* **2Eh 或 4Eh 的 Super I/O**：可辨識 Nuvoton/Winbond、ITE、Fintek、SMSC/Microchip、NSC，以及 ASPEED BMC 內建的 Super I/O，並顯示單一 logical device 的 256 個暫存器。`[` 與 `]` 切換 device，旁邊會列出位址、IRQ 與是否啟用。
* **Index/Data port**：其他任意一組，例如硬體監控的 295h/296h。輸入十六進位的 index port，data port 固定為下一個埠。
* 可以和其他畫面一樣修改數值，每次一個位元組。`S`、`X`、`N`、`/` 也都能用。

尋找晶片時，會對該埠寫入各家已知的解鎖碼。每次存取後都會關閉晶片的設定模式，並還原原本選取的 device。不會存取 Super I/O 的暫存器 AAh，因為這個數值會關閉許多晶片的設定模式。

**作業系統的驅動程式可能同時使用同一組埠**，例如硬體監控的驅動程式。需要確保數值正確時，請先卸載它。

### TCO 看門狗

同樣在 `K` 之下：以文字說明 Intel 晶片組內建的看門狗，每秒重新讀取。顯示計時器是否在跑、剩餘時間，以及到期後電腦會不會重新開機（NO_REBOOT）。不會寫入任何內容。

* 支援從最早的 ICH 到目前的 PCH，以及 Atom C2000/C3000
* 100、200 系列與 C3000 的 NO_REBOOT 藏在 P2SB 橋接器後面，因此顯示為 unknown
* 作業系統有對應的驅動程式時（`iTCO_wdt`、`ichwd`），可以用來確認它是否正常運作

### UEFI 變數

`V` 列出變數，按 Enter 檢視內容。**刻意設計為唯讀**：寫錯變數可能導致電腦無法開機。NV、BS、RT、AU 分別代表非揮發、開機服務可存取、執行階段可存取、需經驗證才能寫入。

* UEFI 版：可看到所有變數。作業系統只能取得具執行階段存取屬性的變數。
* Linux：必須掛載 `/sys/firmware/efi/efivars`，發行版預設會掛載
* FreeBSD：`/dev/efi`，必要時先執行 `kldload efirt`
* Windows：Windows 8 以上，且電腦以 UEFI 開機
* Haiku、DOS 與 BIOS 版不支援

### 搜尋

| 畫面 | 按 `/` 後輸入 |
|---|---|
| 清單 | 部分名稱或編號，例如 `82574` 或 `mcfg` |
| 其他 | 十六進位位元組，例如 `de ad be ef`；或在單引號後輸入文字，例如 `'RSD PTR` |

不分大小寫。從游標之後開始搜尋。記憶體每次搜尋 16MB 後停止，按 `/` 再按 Enter 從該處繼續。**搜尋記憶體會讀取途中的所有內容，包括裝置暫存器。**

### 存檔與比較

`S` 將完全相同的副本寫到目前目錄（UEFI 版寫到啟動 `dfdk.efi` 的磁碟區根目錄）。檔名依位址而定：

| 畫面 | 檔案 | 內容 |
|---|---|---|
| PCI 清單 | `01_00_0.PCI` 等 | 組態空間，每個裝置一個檔案 |
| PCI 裝置 | `01_00_0.PCI` | 同上，僅該裝置 |
| PCI 裝置（解析後） | `01_00_0.TXT` | 與 `lspci -vvv` 相同格式的文字 |
| 記憶體 | `FD000000.MEM` | 您指定的位元組數 |
| I/O | `0300.IO` | 256 個 port |
| CMOS | `CMOS.BIN` | 256 位元組 |
| UEFI 變數 | `BootOrder_8BE4DF61.VAR` 等 | 變數內容（不含屬性），每個變數一個檔案 |
| SMBus 裝置 | `SMBUS_50.BIN` | 裝置的暫存器；記憶體模組則是完整 SPD |
| Super I/O | `2E_LD0B.SIO` | 單一 logical device 的 256 個暫存器 |
| Index/Data port | `0295.IDX` | 256 個暫存器 |
| TCO 看門狗 | `TCO.TXT` | 畫面上的文字 |
| MSR | `CPU0.MSR` | CPU 的常用 MSR；每筆 16 位元組：編號、有效旗標、值 |

`X` 與相同位址的存檔比較，並標示不同之處。想知道某個韌體設定改了什麼，可以在 PCI 清單存檔、修改設定、重新開機後在同一畫面按 `X`：有變動的裝置會標示 `!`，按 Enter 開啟後會標出差異。UEFI 變數清單的用法相同，未存檔過的變數以 `+` 標示。狀態暫存器與計數器本來就會自行變動。

BIOS 版沒有檔案系統，只在記憶體中保留一份最大 64KB 的副本，程式結束即消失。

記憶體存檔以目前設定的存取寬度讀取。讀取某些裝置暫存器會改變其值。

## 沿革

分支前的 LFDK 版本：

* v0.1.0 - <http://sourceforge.net/projects/lfdk/>：Kernel 2.6.36 移除了 [ioctl](https://git.kernel.org/cgit/linux/kernel/git/torvalds/linux.git/commit/?id=b19dd42faf413b4705d4adb38521e82d73fa4249 "Kernel 2.6.36")，參考 <http://blog.xuite.net/meloscheng/note/62155264> 與 <http://blog.chinaunix.net/uid-20543672-id-3015637.html> 修正 dfdd/dfdd.c。
* v2.0.0 - <https://github.com/merckhung/lfdk1>：dfdd/dfdd.c 改用 unlocked_ioctl 取代 ioctl，並新增功能。
* Firmware Debug Kit (FDK) - <https://github.com/merckhung/fdk>：主從式（Client-Server）網路架構，彼此交換網路封包。<https://sites.google.com/site/merckhung/Home/firmwaredebugkit>

原作者：Merck Hung (<merckhung@gmail.com>)。本軟體依自由軟體基金會發布的 **GNU 通用公共授權條款第 2 版**授權，可依該條款複製、散布與修改。

## 參考資料

* <https://github.com/acelan/lfdk>：[asm/system.h](https://git.kernel.org/cgit/linux/kernel/git/torvalds/linux.git/commit/?id=f05e798ad4c09255f590f5b2c00a7ca6c172f983 "Kernel 3.4") 在 Kernel 3.4 被移除
* copy_to_user() 與 copy_from_user() 自 Kernel 4.12 起移至 [linux/uaccess.h](https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/tree/include/linux/uaccess.h?h=linux-4.12.y#n78 "Kernel 4.12")
* <https://github.com/DesmondWu/lfdk1>
* <https://github.com/fcwu/lfdk>
* <http://rickey-nctu.blogspot.tw/2013/07/linux-firmware-debug-kit-on-ubuntu.html>
* <https://github.com/WadeChenX/lfdk2>：16 與 32 位元存取、游標偏移、Backspace、PCIe 標記、以方向鍵翻頁等功能參照此分支
* <https://github.com/pciutils/pciids>
* <https://github.com/pciutils/pciutils>：`dfdk/pciutils/` 中的 lspci 程式碼，Copyright (c) Martin Mares 等人，GNU GPL 第 2 版或更新版本
* <https://github.com/coreboot/coreboot/tree/main/util/superiotool>，以及 Linux 驅動程式 nct6775、f71882fg、it87、lpc_ich、i2c-i801、iTCO_wdt：Super I/O 晶片的辨識方式與 TCO 暫存器的位置。未使用其任何程式碼。
* <https://ruexe.blogspot.com/>：RU，MSR、表格、存檔、SMBus 與 UEFI 變數功能的參考範例。未使用其任何程式碼。
