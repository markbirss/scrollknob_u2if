#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <hidapi/hidapi.h>
#include <linux/uinput.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <unistd.h>

// u2if USB VID/PID & HID Report IDs
constexpr uint16_t U2IF_VID            = 0xCAFE;
constexpr uint16_t U2IF_PID            = 0x4005;
constexpr uint8_t  HID_REPORT_ID       = 0x00;

constexpr uint8_t  U2IF_I2C0_INIT      = 0x80;
constexpr uint8_t  U2IF_I2C0_WRITE     = 0x82;
constexpr uint8_t  U2IF_I2C0_READ      = 0x83;

constexpr uint8_t  U2IF_WS2812_INIT    = 0xB0;
constexpr uint8_t  U2IF_WS2812_WRITE   = 0xB1;
constexpr uint8_t  U2IF_OK             = 0x01;

// RP2040-Zero onboard WS2812 RGB LED is GP16
constexpr uint8_t  RP2040_ZERO_LED_PIN = 16;

// M5Stack Unit Scroll Registers
constexpr uint8_t  DEFAULT_SCROLL_ADDR = 0x40;
constexpr uint8_t  REG_ENCODER         = 0x10;
constexpr uint8_t  REG_BUTTON          = 0x20;
constexpr uint8_t  REG_RGB             = 0x31;
constexpr uint8_t  REG_RESET           = 0x40;
constexpr uint8_t  REG_FW_VERSION      = 0xFE;

static volatile bool running = true;
void handleSigint(int) { running = false; }

void initZeroLED(hid_device* dev, uint8_t pin = RP2040_ZERO_LED_PIN) {
    uint8_t pkt[65] = {0};
    pkt[0] = HID_REPORT_ID;
    pkt[1] = U2IF_WS2812_INIT;
    pkt[2] = pin;
    hid_write(dev, pkt, sizeof(pkt));
    uint8_t resp[64] = {0};
    hid_read_timeout(dev, resp, sizeof(resp), 100);
}

void setZeroLED(hid_device* dev, uint8_t r, uint8_t g, uint8_t b) {
    uint8_t pkt[65] = {0};
    pkt[0] = HID_REPORT_ID;
    pkt[1] = U2IF_WS2812_WRITE;
    pkt[2] = 0x03;
    pkt[3] = 0x00;
    pkt[4] = g; // WS2812 GRB byte order
    pkt[5] = r;
    pkt[6] = b;
    hid_write(dev, pkt, sizeof(pkt));
    uint8_t resp[64] = {0};
    hid_read_timeout(dev, resp, sizeof(resp), 100);
}

bool u2ifI2c0Init(hid_device* dev, uint32_t baud = 100000) {
    uint8_t pkt[65] = {0};
    pkt[0] = HID_REPORT_ID;
    pkt[1] = U2IF_I2C0_INIT;
    pkt[2] = 0x01; // Pull-up enabled
    pkt[3] = baud & 0xFF;
    pkt[4] = (baud >> 8) & 0xFF;
    pkt[5] = (baud >> 16) & 0xFF;
    pkt[6] = (baud >> 24) & 0xFF;

    if (hid_write(dev, pkt, sizeof(pkt)) < 0) return false;
    uint8_t resp[64] = {0};
    if (hid_read_timeout(dev, resp, sizeof(resp), 200) < 2) return false;
    return (resp[0] == U2IF_I2C0_INIT && resp[1] == U2IF_OK);
}

bool u2ifI2c0Write(hid_device* dev, uint8_t addr, uint8_t reg, const uint8_t* data, uint8_t len) {
    uint32_t totalBytes = 1 + len;
    uint8_t pkt[65] = {0};
    pkt[0] = HID_REPORT_ID;
    pkt[1] = U2IF_I2C0_WRITE;
    pkt[2] = addr;
    pkt[3] = 0x01; // SEND_STOP = 1
    pkt[4] = totalBytes & 0xFF;
    pkt[5] = (totalBytes >> 8) & 0xFF;
    pkt[6] = (totalBytes >> 16) & 0xFF;
    pkt[7] = (totalBytes >> 24) & 0xFF;
    pkt[8] = reg;
    if (len > 0) std::memcpy(&pkt[9], data, len);

    if (hid_write(dev, pkt, sizeof(pkt)) < 0) return false;
    uint8_t resp[64] = {0};
    if (hid_read_timeout(dev, resp, sizeof(resp), 200) < 2) return false;
    return (resp[0] == U2IF_I2C0_WRITE && resp[1] == U2IF_OK);
}

bool u2ifI2c0ReadReg(hid_device* dev, uint8_t addr, uint8_t reg, uint8_t* data, uint8_t len) {
    if (!u2ifI2c0Write(dev, addr, reg, nullptr, 0)) return false;

    uint8_t pkt[65] = {0};
    pkt[0] = HID_REPORT_ID;
    pkt[1] = U2IF_I2C0_READ;
    pkt[2] = addr;
    pkt[3] = 0x01; // SEND_STOP = 1
    pkt[4] = len;

    if (hid_write(dev, pkt, sizeof(pkt)) < 0) return false;
    uint8_t resp[64] = {0};
    if (hid_read_timeout(dev, resp, sizeof(resp), 200) < (2 + len)) return false;
    if (resp[0] != U2IF_I2C0_READ || resp[1] != U2IF_OK) return false;

    std::memcpy(data, &resp[2], len);
    return true;
}

void setBothRGB(hid_device* dev, uint8_t addr, uint8_t r, uint8_t g, uint8_t b) {
    uint8_t rgb[3] = {r, g, b};
    u2ifI2c0Write(dev, addr, REG_RGB, rgb, 3);
    setZeroLED(dev, r, g, b);
}

void emitEvent(int ufd, uint16_t type, uint16_t code, int32_t value) {
    struct input_event ie{};
    ie.type = type;
    ie.code = code;
    ie.value = value;
    if (write(ufd, &ie, sizeof(ie)) < 0) {}
}

int setupUinputWheel() {
    int ufd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
    if (ufd < 0) {
        std::perror("Failed to open /dev/uinput");
        return -1;
    }

    ioctl(ufd, UI_SET_EVBIT, EV_KEY);
    ioctl(ufd, UI_SET_KEYBIT, BTN_LEFT);
    ioctl(ufd, UI_SET_EVBIT, EV_REL);
    ioctl(ufd, UI_SET_RELBIT, REL_WHEEL);

    struct uinput_setup usetup{};
    std::snprintf(usetup.name, UINPUT_MAX_NAME_SIZE, "M5Stack ScrollWheel u2if");
    usetup.id.bustype = BUS_USB;
    usetup.id.vendor  = U2IF_VID;
    usetup.id.product = U2IF_PID;

    if (ioctl(ufd, UI_DEV_SETUP, &usetup) < 0 || ioctl(ufd, UI_DEV_CREATE) < 0) {
        std::perror("Failed to create uinput device");
        close(ufd);
        return -1;
    }
    return ufd;
}

int main(int argc, char** argv) {
    uint8_t scrollAddr = (argc >= 2) ? static_cast<uint8_t>(std::strtol(argv[1], nullptr, 0)) : DEFAULT_SCROLL_ADDR;

    signal(SIGINT, handleSigint);
    signal(SIGTERM, handleSigint);

    if (hid_init() != 0) return 1;

    hid_device* dev = hid_open(U2IF_VID, U2IF_PID, nullptr);
    if (!dev) {
        std::fprintf(stderr, "RP2040 u2if (0x%04X:0x%04X) not found.\n", U2IF_VID, U2IF_PID);
        hid_exit();
        return 1;
    }

    initZeroLED(dev, RP2040_ZERO_LED_PIN);
    setZeroLED(dev, 120, 0, 0);
    u2ifI2c0Init(dev, 100000);

    uint8_t fwVer = 0;
    while (running && !u2ifI2c0ReadReg(dev, scrollAddr, REG_FW_VERSION, &fwVer, 1)) {
        std::printf("Unit Scroll (0x%02X) not found on I2C0 (GP4/GP5). Retrying...\n", scrollAddr);
        setZeroLED(dev, 120, 0, 0);
        sleep(1);
    }

    if (!running) {
        setZeroLED(dev, 0, 0, 0);
        hid_close(dev);
        hid_exit();
        return 0;
    }

    std::printf("Connected to Unit Scroll (0x%02X, FW v%u) on I2C0 (GP4/GP5)\n", scrollAddr, fwVer);

    int ufd = setupUinputWheel();
    if (ufd < 0) {
        setZeroLED(dev, 0, 0, 0);
        hid_close(dev);
        hid_exit();
        return 1;
    }

    uint8_t rst = 1;
    u2ifI2c0Write(dev, scrollAddr, REG_RESET, &rst, 1);
    setBothRGB(dev, scrollAddr, 35, 0, 55);

    int16_t lastEnc = 0;
    bool encInit = false;
    bool prevPressed = false;
    int ledFlashTimer = 0;

    while (running) {
        uint8_t buf[2] = {0};
        uint8_t btnRaw = 1;
        int16_t step = 0;

        if (u2ifI2c0ReadReg(dev, scrollAddr, REG_ENCODER, buf, 2)) {
            int16_t enc = static_cast<int16_t>(buf[0] | (buf[1] << 8));
            if (!encInit) {
                lastEnc = enc;
                encInit = true;
            } else if (enc != lastEnc) {
                step = enc - lastEnc;
                lastEnc = enc;
            }
        }

        if (u2ifI2c0ReadReg(dev, scrollAddr, REG_BUTTON, &btnRaw, 1)) {
            bool pressed = (btnRaw == 0);
            if (pressed != prevPressed) {
                emitEvent(ufd, EV_KEY, BTN_LEFT, pressed ? 1 : 0);
                emitEvent(ufd, EV_SYN, SYN_REPORT, 0);
                prevPressed = pressed;

                if (pressed) setBothRGB(dev, scrollAddr, 255, 150, 0);
                else         setBothRGB(dev, scrollAddr, 35, 0, 55);
            }
        }

        if (step != 0) {
            emitEvent(ufd, EV_REL, REL_WHEEL, step);
            emitEvent(ufd, EV_SYN, SYN_REPORT, 0);

            setBothRGB(dev, scrollAddr, 180, 0, 255);
            ledFlashTimer = 10;
        }

        if (ledFlashTimer > 0) {
            ledFlashTimer--;
            if (ledFlashTimer == 0 && !prevPressed) {
                setBothRGB(dev, scrollAddr, 35, 0, 55);
            }
        }

        usleep(5000); // 200 Hz polling
    }

    setBothRGB(dev, scrollAddr, 0, 0, 0);
    ioctl(ufd, UI_DEV_DESTROY);
    close(ufd);
    hid_close(dev);
    hid_exit();
    return 0;
}
