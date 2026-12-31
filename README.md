<img width="960" height="360" alt="banner" src="https://github.com/user-attachments/assets/5ac93c18-c0c1-436f-a745-d6c25d883bac" />

<img width="800" height="800" alt="image" src="https://github.com/user-attachments/assets/914c6e5b-a9ec-4bc2-b389-042a9477a7f1" />

<img width="520" alt="image" alt="image" src="https://github.com/user-attachments/assets/e5343602-4867-4d1c-9e2f-10adc4b9f9ff" />

# M5Stack Unit Scroll Linux HID Daemon (`scrollknob_u2if`)

Turn an **M5Stack Unit Scroll** (`0x40`) connected to a **Waveshare RP2040-Zero** running [adafruit/u2if](https://github.com) into a plug-and-play **Linux Mouse Wheel + Left-Click Button** (`BTN_LEFT`) via `/dev/uinput`.

* **200 Hz Polling:** Low-latency vertical scrolling (`REL_WHEEL`) and instant left-click (`BTN_LEFT`) across X11 and Wayland.
* **Synchronized Dual RGB Feedback:** Mirrors status colors on both the Unit Scroll's built-in RGB LED and the RP2040-Zero's onboard WS2812 LED (`GP16`).
* **Zero-Config Hotplug:** Automatically launches when plugged in and stops cleanly when unplugged via `systemd` and `udev`.

## 1. Flash `u2if` Firmware onto the RP2040-Zero

1. Download the precompiled Raspberry Pi Pico `u2if` firmware binary (compatible with the RP2040-Zero):
   * **Direct Firmware Download:** [u2if_pico.uf2 (v0.1.2)](https://github.com)
   * **Repository & Releases:** [adafruit/u2if](https://github.com)
2. Hold the **BOOT** button on the RP2040-Zero while plugging it into USB (or press **RESET** while holding **BOOT**).
3. Copy `u2if_pico.uf2` onto the mounted `RPI-RP2` USB drive. The board will reboot and enumerate as `CAFE:4005` (`Pico U2IF`).

## 2. Hardware Wiring (RP2040-Zero <-> M5Stack Unit Scroll)

| Grove Wire Color | M5Stack Unit Scroll | RP2040-Zero Pin | Function | Notes |
| :--- | :--- | :--- | :--- | :--- |
| **Black** | GND | **GND** | Ground | Top-left row, 2nd pin down |
| **Red** | 5V | **5V** | Power (VBUS) | Top-left corner pin next to USB-C |
| **Yellow** | SDA | **4** (`GP4`) | I2C0 Data | Right-hand row, 5th pin down |
| **White** | SCL | **5** (`GP5`) | I2C0 Clock | Right-hand row, 6th pin down |

## 3. Prerequisites

    sudo apt update
    sudo apt install -y g++ libhidapi-dev
    lsusb | grep -i cafe:4005

## 4. Build & Install `scrollknob_u2if`

    cd ~/scrollknob_u2if
    g++ -O2 -Wall scrollknob_u2if.cpp -o scrollknob_u2if -lhidapi-hidraw
    sudo install -m 755 scrollknob_u2if /usr/local/bin/scrollknob_u2if

## 5. Auto-Start on USB Plug-In (`systemd` + `udev`)

1. Load `uinput` at boot:

       echo "uinput" | sudo tee /etc/modules-load.d/uinput.conf
       sudo modprobe uinput

2. Create `/etc/systemd/system/scrollknob-u2if.service`:

       [Unit]
       Description=M5Stack Unit Scroll HID Daemon (RP2040 u2if)
       After=systemd-udevd.service

       [Service]
       Type=simple
       ExecStartPre=/sbin/modprobe uinput
       ExecStart=/usr/local/bin/scrollknob_u2if
       Restart=on-failure
       RestartSec=2

       [Install]
       WantedBy=multi-user.target

3. Create `/etc/udev/rules.d/99-scrollknob-u2if.rules`:

       ACTION=="add", SUBSYSTEM=="hidraw", ATTRS{idVendor}=="cafe", ATTRS{idProduct}=="4005", TAG+="systemd", ENV{SYSTEMD_WANTS}="scrollknob-u2if.service"
       ACTION=="remove", SUBSYSTEM=="usb", ENV{ID_VENDOR_ID}=="cafe", ENV{ID_MODEL_ID}=="4005", RUN+="/bin/systemctl stop scrollknob-u2if.service"

4. Reload and activate:

       sudo systemctl daemon-reload
       sudo udevadm control --reload-rules
       sudo udevadm trigger
       systemctl status scrollknob-u2if.service

## 6. Controls & LED Reference

* **Scanning / Disconnected:** No HID events emitted (retries every 1s) — Unit Scroll LED stays **off** until connected.
* **Connected & Idle:** No HID events emitted (`200 Hz` polling) — Unit Scroll LED glows **dim purple** (`35, 0, 55`).
* **Rotate Wheel Up / Down:** Emits `REL_WHEEL` (`+1` / `-1`) — Unit Scroll LED flashes **bright violet** (`180, 0, 255`).
* **Press / Hold Wheel:** Emits `BTN_LEFT` (`1` / `0`) — Unit Scroll LED glows **solid amber** (`255, 150, 0`).
* **Unplug / Service Stop:** Removes `/dev/uinput` device — Unit Scroll LED turns **off** (`0, 0, 0`).

---

## ⚠️ Disclaimer
> **Warning:** Use of this repository is at your own risk. The project developer accept no liability for hardware damage, malfunctions, or safety hazards resulting from replication.

---

## ☕ Support My Work
If this open hardware project brings utility to you, consider supporting my design pipeline!

[![Buy Me A Coffee](https://img.shields.io/badge/buy_me_a_coffee-FFDD00?style=for-the-badge&logo=buy-me-a-coffee&logoColor=black)](https://buymeacoffee.com/mark.birss)

```
# 1. Clone your repository
cd ~
rm -rf scrollknob_u2if
git clone https://github.com/markbirss/scrollknob_u2if.git
cd scrollknob_u2if

# 2. Clean build with strict compiler warnings
make clean
make CXXFLAGS="-O2 -Wall -Wextra -Werror"

# 3. Install to /usr/local/bin and start the systemd service
sudo systemctl stop scrollknob-u2if.service 2>/dev/null || true
sudo make install
sudo modprobe uinput
sudo systemctl start scrollknob-u2if.service

# 4. Confirm it is active and running
systemctl status scrollknob-u2if.service --no-pager

```
