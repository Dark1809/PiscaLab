<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="data/marca/piscalab-nome-escuro.svg">
    <img src="data/marca/piscalab-nome-claro.svg" alt="PiscaLab" width="400">
  </picture>
</p>

<p align="center"><a href="README.md">Português</a> · <a href="README.en.md">English</a> · <b>繁體中文</b></p>

<p align="center"><b>Linux 上的自由電子與嵌入式電路模擬器。</b></p>

用滑鼠畫好電路，按下 **F5** 就能看到它運作：LED 亮起、LCD 顯示文字、示波器畫出波形。你的 ATmega328P、STM32 或 ESP32 程式會和周圍的電阻、電晶體與邏輯閘一起執行。之後還能把同一個電路做成電路板。

**[使用手冊（PDF）](docs/manual/PiscaLab-manual-zh-TW.pdf)** 以圖片逐步說明所有功能。

![接到 ATmega328P 並執行程式的 16x2 LCD](docs/imagens/zh-TW/atmega328p-lcd.png)

## 主要功能

- **類比電路**：使用 ngspice 引擎，支援暫態、工作點、頻率響應（AC）與直流掃描。
- **數位電路**：邏輯閘、正反器、計數器、解碼器與記憶體，並附邏輯分析儀。有快速與精確兩種模式。
- **微控制器執行你的程式**（AVR 使用 `.hex` 或 `.elf`，ESP32 使用 `.bin`，STM32 三種皆可），直接在電路中運作。**序列埠監控視窗** 會顯示晶片輸出的內容、畫出圖表，並送出你輸入的文字。
- **模擬時即時操作**：點擊按鈕與開關、轉動電位器、拖曳搖桿、按 4x4 鍵盤，並改變感測器（HC-SR04 與 DHT11）的距離與溫度。
- **與實物行為相同的儀器**：雙通道示波器、三用電表、電壓表與電流表。接錯時會提醒你。
- **顯示器**：七段顯示器、16x2 與 20x4 LCD（資料線或 I²C）、128x64 OLED、TFT 彩色螢幕與 LED 點矩陣。
- **訊號產生器**：正弦波、方波、PWM、三角波、鋸齒波、脈衝、AM、FM、雜訊等。
- **製作自己的元件**，不必撰寫 SPICE：可輸入資料表數值、開啟資料表 PDF，或匯入廠商模型。
- **電路板（PCB）**：由電路直接產生，支援自動佈線、3D 檢視、給工廠的 Gerber 檔案，以及在家用 CNC 雕刻的 G-code。
- **可列印的圖紙**：附圖框、標題欄與你的標誌，輸出 A4 到 A0 的 PDF。同一個專案可以有多張圖紙。
- **191 個現成元件**、多專案分頁、五種佈景主題與三種語言。

| | |
|---|---|
| ![起始畫面](docs/imagens/zh-TW/tela-inicial.png) | ![搖桿與兩個伺服馬達](docs/imagens/zh-TW/joystick-servos.png) |
| 起始畫面與現成範例 | 用搖桿控制兩個伺服馬達 |
| ![0 到 99 計數器](docs/imagens/zh-TW/contador-0-99.png) | ![示波器](docs/imagens/zh-TW/osciloscopio-rc.png) |
| 0 到 99 的數位計數器 | 電容的充電與放電 |
| ![完成佈線的電路板](docs/imagens/zh-TW/placa.png) | ![3D 電路板](docs/imagens/zh-TW/placa-3d.png) |
| 自動佈線的電路板 | 同一塊電路板的 3D 檢視 |

## 微控制器

| 系列 | 晶片與開發板 | 模擬方式 |
|---|---|---|
| AVR | ATmega328P、328、168P、88P、8、16、32、644P、1284P 與 2560；ATtiny85、84 與 2313 | 自行從頭撰寫的模擬器 |
| STM32 | STM32F103C8：晶片與 Blue Pill 開發板 | 自行從頭撰寫的模擬器 |
| ESP32 | ESP32、ESP32-C3 與 ESP32-S3 模組，以及五款開發板 | [QEMU](https://github.com/lcgamboa/qemu)（獨立程式） |

程式在 PiscaLab 之外編譯，使用你習慣的工具即可（Arduino IDE、PlatformIO、avr-gcc、STM32CubeIDE、ESP-IDF）。之後在晶片的 **屬性** 面板選擇檔案。重新編譯後，PiscaLab 會自動重新載入程式。

## 安裝

適用於 2022 年以後的 64 位元（Intel 或 AMD）Linux 發行版：Ubuntu、Linux Mint、Debian、Fedora、Arch、openSUSE 等。本儲存庫的 **Releases** 頁面有兩個檔案，只需下載其中一個。

### 任何 Linux：`PiscaLab.AppImage`

單一檔案，內含所有需要的內容。不需要安裝，也不需要密碼。

1. 下載 `PiscaLab.AppImage`。
2. 在檔案上按右鍵，開啟「內容 → 權限」，勾選「允許執行檔案」。
3. 按兩下該檔案。

使用終端機：`chmod +x PiscaLab.AppImage && ./PiscaLab.AppImage`

### Linux Mint 22 與 Ubuntu 24.04：`PiscaLab.deb`

按兩下即可安裝，並在選單和桌面加入 **PiscaLab** 圖示。

### 自行編譯

在 Linux Mint 22 與 Ubuntu 24.04 上，`make all` 會自動安裝所需套件。其他發行版請參閱[事先需要安裝的項目](docs/instalar.md#compilar-em-outra-distribuição)（葡萄牙文）。

下載程式碼（本頁的 **Code** 按鈕），在該資料夾開啟終端機並執行：

```sh
make all     # 安裝缺少的套件、編譯並測試
make run     # 開啟 PiscaLab
```

第一次需要數分鐘，因為也會編譯 ESP32 模擬器。系統只在安裝缺少的套件時要求輸入密碼。之後再執行時，只會重做有變更的部分。

<details>
<summary>其他指令</summary>

| 指令 | 用途 |
|---|---|
| `make` | 只編譯應用程式 |
| `make deps` | 安裝系統套件 |
| `make esp32` | 下載並編譯 ESP32 模擬器（選用） |
| `make test` | 執行測試 |
| `make ci` | 在另一個資料夾從頭編譯並測試全部項目 |
| `make deb` | 產生 `PiscaLab.deb`（需要 Docker） |
| `make appimage` | 產生 `PiscaLab.AppImage`（需要 Docker） |
| `make install` | 安裝到 `/usr/local` |
| `make sem-atalho` | 移除選單與桌面的圖示 |
| `make help` | 列出所有指令 |

`Makefile` 只是呼叫 CMake，因此也可以直接使用：

```sh
cmake -B build
cmake --build build -j4
ctest --test-dir build --output-on-failure
./build/bin/simcircuito
```

</details>

## 開始使用

1. 在起始畫面開啟 **ATmega328P 與按鈕** 範例。
2. 按 **F5**（執行）。
3. 按住電路圖上的按鈕：程式執行時 LED 會亮起。
4. 點擊 **停止** 回到編輯。按 **A** 開啟元件庫，按 **W** 畫導線，按 **F1** 查看所有快速鍵。

要建立自己的電路，請點擊 **新增專案**。電路會存成文字格式的 `.simc` 檔案。

## 目前尚未支援

- 電路板：單面或雙面，內部不能開孔槽。目前還沒有任何用 PiscaLab 設計的電路板實際製造過。下單前請用 Gerber 檢視器開啟檔案，並核對零件尺寸。
- STM32：目前只有 F103，不支援 USB 與 CAN。
- ESP32：沒有藍牙，沒有真正的 Wi-Fi 網路。在 I²C 與 SPI 上一律為主裝置。
- SD 卡以及兩顆晶片之間的通訊支援 AVR 與 ESP32，不支援 STM32。
- 在 ESP32-C3 與 ESP32-S3 開發板上，使用 USB 序列埠編譯的程式可以輸出到序列埠監控視窗，但收不到你輸入的文字。
- 互動模擬會持續執行到你按下「停止」，但圖表只保留最後一分鐘。
- 從資料表圖表產生模型的功能只適用於二極體。

這是一個新專案，用於重要用途前請先核對結果。

## 文件

建議先閱讀 [使用手冊](docs/manual/PiscaLab-manual-zh-TW.pdf)，另有 [葡萄牙文版](docs/manual/PiscaLab-manual-pt.pdf) 與 [英文版](docs/manual/PiscaLab-manual-en.pdf)。

[`docs/`](docs) 中的技術文件為葡萄牙文，例如 [架構](docs/arquitetura.md)、[元件庫格式](docs/formato-biblioteca.md) 與 [`.simc` 檔案格式](docs/formato-esquema.md)。

## 程式碼結構

以 C++17 與 Qt 6 撰寫。核心不依賴 Qt，不需開啟畫面即可測試。

```
src/core          電路、節點、網表、單位
src/sim-analog    ngspice，以及晶片與電路的同步執行
src/sim-digital   數位模擬
src/instruments   三用電表、示波器、邏輯分析儀
src/displays      七段顯示器、LCD 與 OLED
src/library       元件庫
src/modelgen      由資料表產生模型
src/importer      匯入廠商模型
src/avr           AVR 模擬器，無相依套件
src/stm32         STM32 模擬器，無相依套件
src/mcu           將微控制器（AVR、STM32 與 QEMU）接到應用程式
src/pcb           電路板：封裝、自動佈線、檢查與 Gerber
src/ui            應用程式
data/             基本元件庫、範例、翻譯、標誌
docs/             文件與 PDF 手冊
tests/            自動化測試
tools/            輔助腳本
```

## 一起開發

PiscaLab 由一個人開始，但一個人無法完成所有事情。不論是否會寫程式，任何協助都很有幫助：測試、回報問題、翻譯、製作元件與範例、教學。

程式碼最需要協助的部分：

- 由資料表產生電晶體曲線；
- 更多晶片，例如其他 STM32 與 ESP32；
- STM32 上的晶片間通訊，以及 ESP32 作為 I²C 與 SPI 從裝置；
- 實際測試電路板：製造或雕刻一塊，並告訴我們結果。

請先開啟 *issue* 說明你想做的事，避免兩個人重複做同一件事，並從小處開始。

- **發現問題？** 在 PiscaLab 中開啟 **說明 → 回報問題**。它會把電路、晶片程式和版本資訊放進一個 `.zip`，不會自行傳送任何資料。接著請把 `.zip` 附加到[新的 issue](../../issues/new/choose)。表單提供三種語言。
- **想提交程式碼？** 請先執行 `make ci`。程式碼與註解使用英文；文件與畫面文字以葡萄牙文撰寫，再翻譯成其他語言。
- **翻譯：** 請見 [docs/traducao.md](docs/traducao.md)（葡萄牙文）。

## 授權

程式碼採用 **GPL-3.0 或更新版本**（[LICENSE](LICENSE)）。所使用的函式庫與第三方資料及其授權，列於 [THIRD_PARTY.md](THIRD_PARTY.md)。

LTspice、Proteus、Arduino、AVR、ESP32、STM32 及文中提到的其他名稱均為其擁有者的商標。PiscaLab 與它們沒有關聯，也未使用這些程式的檔案。
