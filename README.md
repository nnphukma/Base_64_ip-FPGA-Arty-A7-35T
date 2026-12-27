# Base64 Hardware Accelerator IP (`base64_ip`) on FPGA Arty A7-35T

![FPGA](https://img.shields.io/badge/FPGA-Artix--7%20xc7a35ti-blue)
![Board](https://img.shields.io/badge/Board-Digilent%20Arty%20A7--35T-green)
![Tools](https://img.shields.io/badge/Tools-Vivado%20%26%20Vitis%202025.2-orange)
![Interface](https://img.shields.io/badge/Bus-AXI4--Lite%2032--bit-purple)
![Standard](https://img.shields.io/badge/Standard-RFC%204648-informational)
![Verification](https://img.shields.io/badge/Tests-15%2F15%20PASS-brightgreen)
[![YouTube Demo](https://img.shields.io/badge/YouTube-Demo%20Video-red?logo=youtube)](https://www.youtube.com/watch?v=-AyKWjAStWI)

Thiết kế, đóng gói, kiểm chứng mô phỏng và triển khai thực tế lõi tăng tốc phần cứng **Base64 Encoder/Decoder IP (`base64_ip`)** giao tiếp chuẩn **AMBA AXI4-Lite** tích hợp với vi xử lý mềm **MicroBlaze** trên kit FPGA **Digilent Arty A7-35T**.

> **Học phần:** Thiết kế Hệ thống Nhúng — Khoa Điện tử - Vi mạch, Học viện Kỹ thuật Mật mã (KMA)  
> **Sinh viên thực hiện:** Nguyễn Ngọc Phú (`DT070235`)  
> **Giảng viên hướng dẫn:** ThS. Nguyễn Thanh Ngọc

---

## Video Demo (Testbench XSim & Thực nghiệm MicroBlaze UART)

<p align="center">
  <a href="https://www.youtube.com/watch?v=-AyKWjAStWI" target="_blank">
    <img src="https://img.youtube.com/vi/-AyKWjAStWI/maxresdefault.jpg" alt="Demo Base64 IP on FPGA Arty A7-35T" width="760" />
  </a>
  <br/>
  <em>Nhấn vào ảnh để xem video demo đầy đủ trên YouTube (AXI VIP Testbench → XSim 15/15 PASS → Triển khai MicroBlaze & Serial Monitor 115200 bps trên Arty A7-35T)</em>
</p>

---

## Tính năng chính

- **Mã hóa Base64 chuẩn RFC 4648 (3 byte vào → 4 ký tự ASCII ra):** Tách 24-bit thành 4 nhóm 6-bit song song bằng phần cứng và ánh xạ trực tiếp lên LUT6 của Artix-7.
- **Tự động xử lý Padding phần cứng:** Hỗ trợ khối dữ liệu 1 byte (`==`), 2 byte (`=`) và 3 byte (không đệm); tự động che bit byte không dùng.
- **Hỗ trợ cả Standard & URL-Safe Base64:** Chuyển đổi linh hoạt giữa bảng chuẩn (`+`, `/`) và Base64URL (`-`, `_`) qua bit `URL_SAFE` trong thanh ghi `CTRL`.
- **Giải mã ngược (4 ký tự → 1..3 byte) & Phát hiện lỗi:** Có thể bật/tắt khi tổng hợp bằng tham số `C_ENABLE_DECODE` (mặc định `1`); tự động đếm số byte hợp lệ (`OUT_BYTES`) và bật cờ lỗi `ERR` khi gặp ký tự ngoài bảng mã hoặc padding sai quy cách.
- **Độ trễ 1 chu kỳ xung nhịp (Zero Wait-State trên AXI4-Lite):** Đầu ra đồng bộ qua thanh ghi `FDRE`, loại bỏ nguy cơ đọc dữ liệu cũ và tối ưu timing ($F_{\max,\text{IP}} \approx 164{,}6\text{ MHz}$).
- **Ứng dụng tương tác qua Serial Monitor (115200 bps):** Chạy trực tiếp trên MicroBlaze + Arty A7-35T với 7 chế độ kiểm thử (Encode/Decode Standard & URL-Safe đối chiếu tự động `HW == SW`, tự kiểm thử 15 vector, test thanh ghi Hex, đọc nút nhấn `BTN0..BTN3`).

---

## Cấu trúc các nhánh (Branches)

Kho lưu trữ được tổ chức thành **3 nhánh độc lập** tương ứng với 3 giai đoạn thiết kế trên Vivado/Vitis 2025.2:

| Nhánh (`Branch`) | Mục đích | Thành phần chính |
| :--- | :--- | :--- |
| **`main`** *(mặc định)* | Gói Custom IP `base64_ip` (RTL + IP Packager) | `ip_repo/base64_ip_1_0/` (`hdl/`, `drivers/`, `xgui/`, `component.xml`), `managed_ip_project/` |
| **`Verification_TestBench`** | Dự án mô phỏng kiểm chứng bằng AXI Verification IP | `Base64_ip_Verification.xpr`, `design_1.bd` (`axi_vip_0` ↔ `base64_ip_0`), `base64_ip_tb.sv` |
| **`MicroBlaze_Test`** | Hệ thống SoC MicroBlaze + Ứng dụng C Vitis 2025.2 | `Base64_ip_MicroBlaze.xpr`, `design_1_wrapper.xsa`, `Vitis_WS/base64_app/src/` (`base64_driver.h`, `main.c`) |

### Cây thư mục chính

```text
├── [branch: main]
│   ├── ip_repo/base64_ip_1_0/
│   │   ├── hdl/
│   │   │   ├── base64_ip.v                      # Top-level wrapper & parameter C_ENABLE_DECODE
│   │   │   ├── base64_ip_slave_lite_v1_0_S_AXI.v# AXI4-Lite Slave FSM & 4-register interface
│   │   │   └── base64_core.v                    # base64_enc_lut, base64_dec_lut, base64_core
│   │   ├── drivers/base64_ip_v1_0/src/          # C driver & Makefile (đã vá lỗi Windows)
│   │   ├── xgui/base64_ip_v1_0.tcl              # Customization GUI (C_ENABLE_DECODE)
│   │   └── component.xml                        # IP-XACT metadata
│   └── managed_ip_project/managed_ip_project.xpr
│
├── [branch: Verification_TestBench]
│   ├── Base64_ip_Verification.xpr
│   ├── Base64_ip_Verification.srcs/sources_1/bd/design_1/design_1.bd
│   └── Base64_ip_Verification.srcs/sim_1/new/base64_ip_tb.sv
│
└── [branch: MicroBlaze_Test]
    ├── Base64_ip_MicroBlaze.xpr
    ├── design_1_wrapper.xsa                     # Hardware Platform kèm Bitstream
    ├── Base64_ip_MicroBlaze.srcs/constrs_1/new/pin.xdc
    └── Vitis_WS/base64_app/src/
        ├── base64_driver.h                      # Driver mức thanh ghi cho base64_ip
        └── main.c                               # Ứng dụng Serial Monitor 7 chức năng
```

---

## Kiến trúc phần cứng & Bản đồ thanh ghi

```mermaid
flowchart LR
    Master["MicroBlaze / AXI VIP<br/>(AXI4-Lite Master)"] <-->|"S_AXI (32-bit, 100 MHz)"| AXI["base64_ip_slave_lite_v1_0_S_AXI<br/>CTRL (0x00) | DATA_IN (0x04)<br/>DATA_OUT (0x08) | STATUS (0x0C)"]
    AXI -->|"ctrl[3:0], data_in[31:0]"| Core["base64_core<br/>4x base64_enc_lut + Padding<br/>4x base64_dec_lut + Error Check<br/>(1-Cycle Registered Output)"]
    Core -->|"data_out[31:0], status[31:0]"| AXI
```

### Bản đồ thanh ghi (Register Map — Base Address `0x44A0_0000`)

| Offset | Thanh ghi | Quyền | Mô tả các bit |
| :---: | :--- | :---: | :--- |
| `0x00` | **`CTRL`** | R/W | `[1:0] BYTE_LEN`: `00`/`11` = 3 byte, `01` = 1 byte, `10` = 2 byte (Encode)<br>`[2] MODE`: `0` = Encode, `1` = Decode<br>`[3] URL_SAFE`: `0` = Standard (`+`, `/`), `1` = URL-Safe (`-`, `_`) |
| `0x04` | **`DATA_IN`** | R/W | **Encode:** `{8'h00, B0, B1, B2}` (`B0=[23:16]`, `B1=[15:8]`, `B2=[7:0]`)<br>**Decode:** `{C0, C1, C2, C3}` (4 ký tự ASCII) |
| `0x08` | **`DATA_OUT`** | RO | **Encode:** `{C0, C1, C2, C3}` (4 ký tự Base64 ASCII)<br>**Decode:** `{8'h00, B0, B1, B2}` |
| `0x0C` | **`STATUS`** | RO | `[0] VALID`: `1` = hợp lệ (`!ERR`)<br>`[1] ERR`: `1` = lỗi ký tự / padding sai khi Decode<br>`[3:2] OUT_BYTES`: số byte dữ liệu hữu ích (`1..3`, hoặc `0` khi lỗi)<br>`[31:16] IP_ID`: `0xB641` (mã nhận diện `base64_ip v1.0`) |

> **Tính đối xứng Encode–Decode:** Quy ước sắp xếp byte căn lề cao (MSB-aligned) đảm bảo $\text{Decode}(\text{Encode}(x)) = x$ cho cả 1, 2 và 3 byte, đồng thời hiển thị chuỗi ASCII từ trái sang phải rất trực quan trên Waveform XSim.

---

## Kết quả kiểm chứng & Triển khai (Arty A7-35T, 100 MHz)

### 1. Kiểm chứng mô phỏng (`Verification_TestBench` — Vivado XSim)
- Testbench tự kiểm tra `base64_ip_tb.sv` sử dụng **AXI Verification IP** vượt qua **15/15 test vectors (0 FAIL)** bao gồm: Encode mặc định sau reset (`"Man"` → `"TWFu"`), RFC 4648 (`"f"`, `"fo"`, `"foo"`, `"bar"`), biên `0x000000` / `0xFFFFFF`, chỉ số `62/63` Standard (`+/+/`) & URL-Safe (`-_-_`), Decode 1/2/3 byte & URL-Safe, và 2 ca kiểm tra lỗi (`"@!#?"`, `"AA=A"`).

### 2. Tài nguyên, Timing & Công suất (`MicroBlaze_Test` — Post-Route)

| Hạng mục | Riêng `base64_ip_0` | Toàn hệ thống SoC (`design_1_wrapper`) | Tài nguyên Artix-7 35T |
| :--- | :---: | :---: | :---: |
| **Slice LUTs** | **239 (1,15%)** | 1.924 (9,25%) | 20.800 |
| **Slice Registers (FF)** | **112 (0,27%)** | 1.782 (4,28%) | 41.600 |
| **Latch / BRAM / DSP** | **0 / 0 / 0** | 0 / 8 RAMB36 (16%) / 0 | — / 50 / 90 |
| **Setup Slack (WNS @ 100 MHz)** | **+3,926 ns** ($F_{\max} \approx 164{,}6\text{ MHz}$) | **+1,995 ns** ($F_{\max} \approx 124{,}92\text{ MHz}$) | 0 / 4.927 lỗi |
| **Hold Slack (WHS)** | Đạt | **+0,027 ns** | 0 / 4.927 lỗi |
| **Công suất (On-Chip Power)** | **< 0,001 W** (Dynamic) | **0,187 W** (0,125 W Dyn + 0,062 W Static) | $T_J = 25{,}9\,^\circ\text{C}$ |

### 3. Phần mềm nhúng Vitis 2025.2 & Thực nghiệm phần cứng
- Dung lượng `base64_app.elf`: **21.712 bytes** (`.text = 17.724 B`, `.data = 96 B`, `.bss = 3.892 B`), chiếm **66,4%** trong **32.688 bytes** LMB BRAM, biên dịch **0 Errors, 0 Warnings** (`-Wall -Wextra`).
- Kết quả thực tế trên kit Arty A7-35T qua Serial Monitor (`115200 bps, 8N1`):

```text
=================================================================
   DE TAI NHOM B: BASE64_IP (3 BYTE VAO -> 4 KY TU RA)
   Board: Arty A7-35 | CPU: MicroBlaze 100MHz | UART: 115200
   IP BaseAddr: 0x44A00000 | IP_ID: 0xB641 [OK]
=================================================================
=> KET QUA: 15 / 15 PASS (ALL PASSED!)

[ENCODE STANDARD]
> HOC VIEN KI THUAT MAT MA
  Input  (24 byte) : "HOC VIEN KI THUAT MAT MA"
  HW Out (32 char) : SE9DIFZJRU4gS0kgVEhVQVQgTUFUIE1B
  SW Ref (32 char) : SE9DIFZJRU4gS0kgVEhVQVQgTUFUIE1B
  Doi chieu HW==SW : MATCH [OK]
```

---

## Hướng dẫn sử dụng nhanh

### 1. Tích hợp `base64_ip` vào dự án Vivado của bạn (`main`)
```bash
git clone https://github.com/nnphukma/Base_64_ip-FPGA-Arty-A7-35T.git
```
Trong Vivado 2025.2: **Settings → IP → Repository → `+`** → trỏ tới thư mục `ip_repo/base64_ip_1_0` → thêm `base64_ip_v1.0` trong IP Integrator.

### 2. Chạy mô phỏng kiểm chứng XSim (`Verification_TestBench`)
```bash
git checkout Verification_TestBench
```
1. Mở `Base64_ip_Verification.xpr` bằng Vivado 2025.2 (cập nhật đường dẫn IP Repository trỏ tới `ip_repo` nếu khác máy).
2. Chạy **Generate Output Products** cho `design_1.bd` → **Run Simulation → Run Behavioral Simulation**.
3. Nhấn **`F3` (`run all`)** trong XSim để chạy hết 15 test cases và xem log `15 PASS / 0 FAIL` trên Tcl Console.

### 3. Nạp kit Arty A7-35T & Test qua Serial Monitor (`MicroBlaze_Test`)
```bash
git checkout MicroBlaze_Test
```
1. Mở **Vitis 2025.2**, chọn workspace `Vitis_WS` (hoặc tạo Platform mới từ `design_1_wrapper.xsa` kèm bitstream và import `Vitis_WS/base64_app/src/`).
2. Kết nối cáp USB kit **Arty A7-35T**, mở **Serial Monitor** ở tốc độ **`115200 bps, 8N1`**.
3. Nhấn **Build** → **Run** cho component `base64_app` để nạp bitstream & chạy chương trình tương tác `[0–7]`.
   - *Lưu ý:* `main.c` mặc định đặt `#define UART_REMOTE_ECHO 0` để khớp với *Local Echo* của Vitis Serial Monitor (nếu dùng PuTTY/Tera Term bị ẩn ký tự khi gõ, đổi thành `1` hoặc bật Local Echo trên terminal).

---

## Tài liệu tham khảo
1. S. Josefsson, *The Base16, Base32, and Base64 Data Encodings*, **RFC 4648**, IETF, 2006.
2. ARM, *AMBA AXI and ACE Protocol Specification (AXI4-Lite)*, ARM IHI 0022E.
3. AMD Xilinx, *Vivado Design Suite User Guide: Creating and Packaging Custom IP (UG1118)* & *Vitis Unified Software Platform (UG1400)*, 2025.2.
4. Digilent, *Arty A7 Reference Manual (`xc7a35ticsg324-1L`)*.
