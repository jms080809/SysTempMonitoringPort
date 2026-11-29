# SysTempMonitoringPort

## IGUJU VENTI 5000L (P5000L) LCD Porting for Linux
> **English:** This repository ports `SystemTemperatureMonitoring.exe`—the Windows driver/utility that drives the integrated LCD display on the **IGUJU VENTI P5000L** PC case—to **Linux** in C11 using `hidapi` (`hidraw`) and Linux system/GPU temperature sources. Originally, the Windows software was built on the **.NET** ecosystem.
>
> **한국어:** 이 저장소는 **IGUJU VENTI P5000L** PC 케이스 내장 LCD 디스플레이를 구동하는 윈도우용 프로그램 `SystemTemperatureMonitoring.exe`를 **Linux** 환경으로 포팅한 프로젝트입니다. 원래 **.NET** 생태계 기반으로 만들어졌으며, 리눅스에서는 C11과 `hidapi`(`hidraw`), 시스템/GPU 온도 센서를 활용해 LCD에 온도 데이터를 전송합니다.

---

## Original Windows Directory Structure / 원본 윈도우 폴더 구조

Originally, the Windows application directory (`SystemTemperatureMonitoring.exe` root) contained the following files and dependencies:

```text
SystemTemperatureMonitoring.exe/
├── config.ini                      # Configuration / 설정 파일
├── cpuidsdk.dll                    # CPUID SDK library (32-bit) / CPUID SDK 라이브러리 (32비트)
├── cpuidsdk64/                     # CPUID SDK library directory (64-bit) / CPUID SDK 64비트 디렉터리
├── Newtonsoft.json                 # JSON serialization library (.NET) / JSON 직렬화 라이브러리 (.NET)
├── System.Net.Http                 # HTTP client assembly (.NET) / HTTP 통신 어셈블리 (.NET)
├── SystemTemperatureMonitoring.exe # Main Windows application (.NET) / 윈도우 메인 실행 파일 (.NET)
├── TempComm.dll                    # Core HID/LCD communication logic / 핵심 LCD 통신 프로토콜 로직
└── XKWLib.dll                      # Vendor/hardware helper library / 하드웨어 관련 보조 라이브러리
```

### Role of Key Components / 주요 구성 요소 설명

* **`SystemTemperatureMonitoring.exe`:** Entry point on Windows that collects hardware metrics and drives the display loop. / 윈도우 환경의 메인 프로그램으로 센서 값을 수집하고 전송 루프를 수행합니다.
* **`TempComm.dll` (Essential / 핵심):** Handles the handshake, packet formatting, checksum, and data transmission protocol to the LCD controller. / LCD 컨트롤러와의 핸드셰이크, 패킷 구성, 체크섬 계산, 데이터 전송 프로토콜을 담당하는 핵심 모듈입니다.
* **`cpuid*` & `XKWLib.dll`:** Provide hardware/sensor access and vendor helper routines on Windows, replaced on Linux by `/sys/class/hwmon`, `/sys/class/thermal`, `/sys/class/drm`, and `libnvidia-ml` (`NVML`). / 윈도우에서 하드웨어 센서 및 보조 기능을 담당하던 요소들이며, 리눅스에서는 `hwmon`, `thermal_zone`, `drm`, `libnvidia-ml` 등으로 대체됩니다.
* **`config.ini`, `Newtonsoft.json`, `System.Net.Http`:** Configuration and .NET runtime/utility dependencies from the original Windows build. / 기존 윈도우 빌드의 설정 파일 및 .NET 런타임/유틸리티 의존성입니다.

---

## Linux Architecture & Implementation / 리눅스 구현 개요

* **Language & Build:** C11 with **CMake** (`main.c`, `systemp.c`, `buf_init.c`), linked against `hidapi-hidraw` (`pkg-config`) and `dl`. / C11 및 **CMake** 기반으로 작성되었으며 `hidapi-hidraw`와 `dl` 라이브러리를 사용합니다.
* **Target USB HID Device:** Vendor ID `0x0145`, Product ID `0x1001` (`0145:1001`). / 대상 USB HID 장치는 VID `0x0145`, PID `0x1001`입니다.
* **Temperature Sources:** Reads system/CPU/GPU temperatures via Linux sysfs (`hwmon`, `thermal_zone`, `drm`) and optionally dynamically loads `libnvidia-ml.so.1` via `dlopen` for NVIDIA GPUs. / 리눅스 커널 sysfs(`hwmon`, `thermal_zone`, `drm`) 및 NVIDIA GPU용 `libnvidia-ml.so.1`(`dlopen`)을 통해 온도를 읽습니다.

---

## Build & Run on Linux / 리눅스 빌드 및 실행 방법

### 1. Install Build Dependencies / 빌드 의존성 설치

* **Fedora / RHEL / Rocky:**
  ```bash
  sudo dnf install -y gcc cmake ninja-build pkgconf-pkg-config hidapi-devel
  ```
* **Debian / Ubuntu:**
  ```bash
  sudo apt-get update && sudo apt-get install -y build-essential cmake ninja-build pkg-config libhidapi-dev
  ```
* **Arch Linux:**
  ```bash
  sudo pacman -S --needed base-devel cmake ninja pkgconf hidapi
  ```

### 2. Build / 빌드

```bash
cmake -S . -B build -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

### 3. Run / 실행

```bash
./build/SysTempMonitoringPort
```

> **Note on Permissions (`udev`) / 권한 안내:** Accessing `/dev/hidraw*` for device `0145:1001` as a regular user or background service may require a `udev` rule (`SUBSYSTEM=="hidraw", ATTRS{idVendor}=="0145", ATTRS{idProduct}=="1001", MODE="0660", TAG+="uaccess"`). / 일반 사용자 계정이나 백그라운드 서비스에서 `0145:1001` 장치의 `/dev/hidraw*`에 접근하려면 `udev` 규칙 설정이 필요할 수 있습니다.



### 4. Enroll to Background Service
To enroll:
```shell
sudo ./enable-autostart.sh --system --bin ~/.local/bin/SysTempMonitoringPort
```
with
```shell
sudo ./enable-autostart.sh
```
To Disable / remove later:
```shell
sudo systemctl disable --now sys-temp-monitoring-port.service && sudo rm -f /etc/systemd/system/sys-temp-monitoring-port.service && sudo systemctl daemon-reload

systemctl --user disable --now sys-temp-monitoring-port.service && rm -f ~/.config/systemd/user/sys-temp-monitoring-port.service && systemctl --user daemon-reload
```
---
### Analyzed & Coded with Claude & Gemini