
#include "input/I2CKeyboardInputDriver.h"
#include "indev/lv_indev_private.h"
#include "input/DiacriticRotation.h"
#if defined(MESHTASTIC_DEVICE_UI_JAPANESE_IME)
#include "input/JapaneseIme.h"
#endif
#include "input/policy/DefaultInputPolicyFactory.h"
#include "input/policy/InputContextState.h"
#include "input/policy/InputPipeline.h"
#include "input/policy/InputSourceRegistry.h"
#include "input/policy/UICommandDispatcher.h"
#include "util/ILog.h"
#include <Arduino.h>
#include <Wire.h>
#ifdef ARDUINO_ARCH_ESP32
#include <esp32-hal-i2c.h>
#include <esp32-hal-ledc.h>
#if __has_include(<esp_arduino_version.h>)
#include <esp_arduino_version.h>
#endif
#endif

// for use with input policy processing
static std::shared_ptr<input_policy::InputPipeline> matrixPipeline;
static std::shared_ptr<input_policy::IInputContextProvider> contextProvider;
static std::shared_ptr<input_policy::IUICommandDispatcher> commandDispatcher;

I2CKeyboardInputDriver::KeyboardList I2CKeyboardInputDriver::i2cKeyboardList;

namespace
{
KeyboardBacklightState keyboardBacklightState;
bool keyboardBacklightDirty = false;

void applyKeyboardBacklightToDrivers(uint8_t level)
{
    for (auto &keyboardDef : I2CKeyboardInputDriver::getI2CKeyboardList()) {
        if (keyboardDef && keyboardDef->driver && keyboardDef->driver->supportsKeyboardBacklight()) {
            keyboardDef->driver->applyKeyboardBacklightLevel(level);
        }
    }
}
} // namespace

I2CKeyboardInputDriver::I2CKeyboardInputDriver(void) {}

bool I2CKeyboardInputDriver::hasKeyboardBacklight(void)
{
    for (const auto &keyboardDef : i2cKeyboardList) {
        if (keyboardDef && keyboardDef->driver && keyboardDef->driver->supportsKeyboardBacklight())
            return true;
    }
    return false;
}

bool I2CKeyboardInputDriver::isKeyboardBacklightSyncEnabled(void)
{
    return keyboardBacklightState.syncWithDisplay();
}

uint8_t I2CKeyboardInputDriver::getKeyboardBacklightLevel(void)
{
    return keyboardBacklightState.effectiveLevel();
}

void I2CKeyboardInputDriver::loadKeyboardBacklightConfig(const uint8_t *data, size_t size)
{
    if (!keyboardBacklightState.deserialize(data, size)) {
        keyboardBacklightState.load(false, KeyboardBacklightState::levelHigh);
    }
    keyboardBacklightDirty = false;
    applyKeyboardBacklightToDrivers(keyboardBacklightState.effectiveLevel());
}

void I2CKeyboardInputDriver::setKeyboardBacklightSync(bool enabled)
{
    if (keyboardBacklightState.setSyncWithDisplay(enabled)) {
        keyboardBacklightDirty = true;
    }
    applyKeyboardBacklightToDrivers(keyboardBacklightState.effectiveLevel());
}

void I2CKeyboardInputDriver::setKeyboardBacklightPreview(bool enabled)
{
    keyboardBacklightState.setPreview(enabled);
    applyKeyboardBacklightToDrivers(keyboardBacklightState.effectiveLevel());
}

void I2CKeyboardInputDriver::cancelKeyboardBacklightPreview(void)
{
    keyboardBacklightState.cancelPreview();
    applyKeyboardBacklightToDrivers(keyboardBacklightState.effectiveLevel());
}

void I2CKeyboardInputDriver::cycleKeyboardBacklight(void)
{
    if (keyboardBacklightState.cycleManual()) {
        keyboardBacklightDirty = true;
    }
    const uint8_t level = keyboardBacklightState.effectiveLevel();
    ILOG_DEBUG("Keyboard backlight level: %u", static_cast<unsigned int>(level));
    applyKeyboardBacklightToDrivers(level);
}

void I2CKeyboardInputDriver::setKeyboardBacklightDisplayOn(bool on)
{
    const bool wasOn = keyboardBacklightState.isDisplayOn();
    keyboardBacklightState.setDisplayOn(on);
    if (!on || wasOn != on) {
        applyKeyboardBacklightToDrivers(keyboardBacklightState.effectiveLevel());
    }
}

bool I2CKeyboardInputDriver::consumeKeyboardBacklightDirty(uint8_t (&out)[KeyboardBacklightState::serializedSize])
{
    if (!keyboardBacklightDirty)
        return false;
    keyboardBacklightDirty = false;
    keyboardBacklightState.serialize(out);
    return true;
}

void I2CKeyboardInputDriver::init(void)
{
    keyboard = lv_indev_create();
    lv_indev_set_type(keyboard, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(keyboard, keyboard_read);

    if (!inputGroup) {
        inputGroup = lv_group_create();
        lv_group_set_default(inputGroup);
    }
    lv_indev_set_group(keyboard, inputGroup);
}

bool I2CKeyboardInputDriver::registerI2CKeyboard(I2CKeyboardInputDriver *driver, std::string name, uint8_t address)
{
    auto keyboardDef = std::unique_ptr<KeyboardDefinition>(new KeyboardDefinition{driver, name, address});
    i2cKeyboardList.push_back(std::move(keyboardDef));
    ILOG_INFO("Registered I2C keyboard: %s at address 0x%02X", name.c_str(), address);
    return true;
}

void I2CKeyboardInputDriver::keyboard_read(lv_indev_t *indev, lv_indev_data_t *data)
{
    // Read from all registered keyboards
    for (auto &keyboardDef : i2cKeyboardList) {
        keyboardDef->driver->readKeyboard(keyboardDef->address, indev, data);
        if (data->state == LV_INDEV_STATE_PRESSED) {
            // If any keyboard reports a key press, we stop reading further
            return;
        }
    }
}

// ---------- TDeckKeyboardInputDriver Implementation ----------

TDeckKeyboardInputDriver::TDeckKeyboardInputDriver(uint8_t address) : i2cAddress(address)
{
    registerI2CKeyboard(this, "T-Deck Keyboard", address);
}

void TDeckKeyboardInputDriver::applyKeyboardBacklightLevel(uint8_t level)
{
    static constexpr uint8_t kTDeckBacklightCmd = 0x01;
    const uint8_t cmd[2] = {kTDeckBacklightCmd, level};
#ifdef ARDUINO_ARCH_ESP32
    (void)i2cWrite(0, i2cAddress, cmd, sizeof(cmd), 50);
#else
    Wire.beginTransmission(i2cAddress);
    Wire.write(cmd, sizeof(cmd));
    Wire.endTransmission(true);
#endif
}

#if defined(MESHTASTIC_DEVICE_UI_JAPANESE_IME)
static lv_obj_t *tdeckJapaneseImeTarget = nullptr;

void TDeckKeyboardInputDriver::setJapaneseImeTarget(lv_obj_t *textarea)
{
    tdeckJapaneseImeTarget = textarea;
}
#endif

/******************************************************************
    LV_KEY_NEXT: Focus on the next object
    LV_KEY_PREV: Focus on the previous object
    LV_KEY_ENTER: Triggers LV_EVENT_PRESSED, LV_EVENT_CLICKED, or LV_EVENT_LONG_PRESSED etc. events
    LV_KEY_UP: Increase value or move upwards
    LV_KEY_DOWN: Decrease value or move downwards
    LV_KEY_RIGHT: Increase value or move to the right
    LV_KEY_LEFT: Decrease value or move to the left
    LV_KEY_ESC: Close or exit (E.g. close a Drop down list)
    LV_KEY_DEL: Delete (E.g. a character on the right in a Text area)
    LV_KEY_BACKSPACE: Delete a character on the left (E.g. in a Text area)
    LV_KEY_HOME: Go to the beginning/top (E.g. in a Text area)
    LV_KEY_END: Go to the end (E.g. in a Text area)

    LV_KEY_UP        = 17,  // 0x11
    LV_KEY_DOWN      = 18,  // 0x12
    LV_KEY_RIGHT     = 19,  // 0x13
    LV_KEY_LEFT      = 20,  // 0x14
    LV_KEY_ESC       = 27,  // 0x1B
    LV_KEY_DEL       = 127, // 0x7F
    LV_KEY_BACKSPACE = 8,   // 0x08
    LV_KEY_ENTER     = 10,  // 0x0A, '\n'
    LV_KEY_NEXT      = 9,   // 0x09, '\t'
    LV_KEY_PREV      = 11,  // 0x0B, '
    LV_KEY_HOME      = 2,   // 0x02, STX
    LV_KEY_END       = 3,   // 0x03, ETX
*******************************************************************/

void TDeckKeyboardInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    uint32_t keyValue = 0;
#ifdef ARDUINO_ARCH_ESP32
    uint8_t rawKey = 0;
    size_t rxCount = 0;
    if (i2cRead(0, address, &rawKey, 1, 50, &rxCount) == ESP_OK && rxCount == 1) {
        keyValue = rawKey;
#else
    uint8_t bytes = Wire.requestFrom(address, (uint8_t)1);
    if (Wire.available() > 0 && bytes > 0) {
        keyValue = Wire.read();
#endif
        // ignore empty reads and keycode 224(E0, shift-0 on T-Deck) which causes internal issues
        if (keyValue != 0x00 && keyValue != 0xE0) {
            data->state = LV_INDEV_STATE_PRESSED;
            ILOG_DEBUG("key press value: %d", (int)keyValue);
#if defined(MESHTASTIC_DEVICE_UI_JAPANESE_IME)
            lv_group_t *group = lv_indev_get_group(indev);
            lv_obj_t *focused = group ? lv_group_get_focused(group) : nullptr;
#endif

            switch (keyValue) {
            case 0x0D:
                keyValue = LV_KEY_ENTER;
                break;
            case 0x04: // SHIFT-$
#if defined(MESHTASTIC_DEVICE_UI_JAPANESE_IME)
                keyValue = focused == tdeckJapaneseImeTarget ? JapaneseIme::toggleKey : LV_KEY_CUSTOM_DIACRITIC;
#else
                keyValue = LV_KEY_CUSTOM_DIACRITIC;
#endif
                break;
            default:
                break;
            }
        } else {
            data->state = LV_INDEV_STATE_RELEASED;
        }
    }
    data->key = (uint32_t)keyValue;
}

// ---------- TCA8418KeyboardInputDriver Implementation ----------

TCA8418KeyboardInputDriver::TCA8418KeyboardInputDriver(uint8_t address)
{
    registerI2CKeyboard(this, "TCA8418 Keyboard", address);
}

void TCA8418KeyboardInputDriver::init(void)
{
    // Additional initialization for TCA8418 if needed
    I2CKeyboardInputDriver::init();
}

void TCA8418KeyboardInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    // TODO
    char keyValue = 0;
    data->state = LV_INDEV_STATE_RELEASED;
    data->key = (uint32_t)keyValue;
}

static bool pagerKeyboardI2cFaulted = false;
static uint32_t pagerKeyboardLastI2cFailureMs = 0;
static uint32_t pagerKeyboardLastI2cFailureLogMs = 0;
static uint32_t pagerKeyboardI2cFailureCount = 0;

static void pagerKeyboardReportI2cFailure(uint8_t address, uint8_t reg, uint8_t txStatus, size_t rxCount)
{
    pagerKeyboardI2cFaulted = true;
    const uint32_t now = lv_tick_get();
    pagerKeyboardLastI2cFailureMs = now;
    ++pagerKeyboardI2cFailureCount;
    if (pagerKeyboardI2cFailureCount == 1 || static_cast<uint32_t>(now - pagerKeyboardLastI2cFailureLogMs) >= 5000) {
        ILOG_WARN("Pager keyboard I2C read failed: addr=0x%x reg=0x%x tx=%u rx=%u total=%u", address, reg,
                  static_cast<unsigned int>(txStatus), static_cast<unsigned int>(rxCount), pagerKeyboardI2cFailureCount);
        pagerKeyboardLastI2cFailureLogMs = now;
    }
}

static uint8_t pagerKeyboardReadRegister(uint8_t address, uint8_t reg)
{
#ifdef ARDUINO_ARCH_ESP32
    uint8_t val = 0;
    size_t rxCount = 0;
    // Use esp32-hal-i2c directly so repeated-start transfers stay atomic across cores
    // and aborted transfers can never leak Wire.lock on non-stop errors.
    const esp_err_t err = i2cWriteReadNonStop(0, address, &reg, 1, &val, 1, 50, &rxCount);
    if (err != ESP_OK || rxCount != 1) {
        pagerKeyboardReportI2cFailure(address, reg, static_cast<uint8_t>(err == ESP_OK ? 0 : 4), rxCount);
        return 0;
    }
    return val;
#else
    Wire.beginTransmission(address);
    Wire.write(reg);
    const uint8_t txStatus = Wire.endTransmission(true);
    if (txStatus != 0) {
        pagerKeyboardReportI2cFailure(address, reg, txStatus, 0);
        return 0;
    }
    const size_t rxCount = Wire.requestFrom(address, static_cast<uint8_t>(1));
    if (rxCount != 1 || !Wire.available()) {
        pagerKeyboardReportI2cFailure(address, reg, txStatus, rxCount);
        return 0;
    }
    return Wire.read();
#endif
}

static void pagerKeyboardWriteRegister(uint8_t address, uint8_t reg, uint8_t value)
{
#ifdef ARDUINO_ARCH_ESP32
    const uint8_t buf[2] = {reg, value};
    (void)i2cWrite(0, address, buf, sizeof(buf), 50);
#else
    Wire.beginTransmission(address);
    Wire.write(reg);
    Wire.write(value);
    Wire.endTransmission(true);
#endif
}

static uint8_t pagerKeyboardModifiers = 0;
bool pagerFunctionModifierActive = false;

void pagerClearFunctionModifier()
{
    pagerKeyboardModifiers &= ~0x02;
    pagerFunctionModifierActive = false;
}

static const char pagerKeyboardMap[31][3] = {
    {'q', 'Q', '1'}, {'w', 'W', '2'}, {'e', 'E', '3'},  {'r', 'R', '4'},  {'t', 'T', '5'}, {'y', 'Y', '6'}, {'u', 'U', '7'},
    {'i', 'I', '8'}, {'o', 'O', '9'}, {'p', 'P', '0'},  {'a', 'A', '*'},  {'s', 'S', '/'}, {'d', 'D', '+'}, {'f', 'F', '-'},
    {'g', 'G', '='}, {'h', 'H', ':'}, {'j', 'J', 0x27}, {'k', 'K', 0x22}, {'l', 'L', '@'}, {0, 0, 0},       {0, 0, 0},
    {'z', 'Z', '_'}, {'x', 'X', '$'}, {'c', 'C', ';'},  {'v', 'V', '?'},  {'b', 'B', '!'}, {'n', 'N', ','}, {'m', 'M', '.'},
    {0, 0, 0},       {0, 0, 0},       {' ', ' ', ' '}};

// ---------- TLoraPagerKeyboardInputDriver Implementation ----------

#if defined(MESHTASTIC_DEVICE_UI_JAPANESE_IME)
static lv_obj_t *pagerJapaneseImeTarget = nullptr;

void TLoraPagerKeyboardInputDriver::setJapaneseImeTarget(lv_obj_t *textarea)
{
    pagerJapaneseImeTarget = textarea;
}
#endif

namespace
{
#ifdef ARDUINO_ARCH_ESP32
constexpr uint8_t kPagerBacklightPin =
#ifdef KB_BL_PIN
    KB_BL_PIN;
#else
    46;
#endif
constexpr uint32_t kPagerBacklightFreq = 1000;
constexpr uint8_t kPagerBacklightBits = 8;
#if !defined(ESP_ARDUINO_VERSION) || ESP_ARDUINO_VERSION < ESP_ARDUINO_VERSION_VAL(3, 0, 0)
constexpr uint8_t kPagerBacklightChannel = 4;
#endif
bool pagerBacklightAttached = false;
#endif
} // namespace

TLoraPagerKeyboardInputDriver::TLoraPagerKeyboardInputDriver(uint8_t address) : TCA8418KeyboardInputDriver(address) {}

void TLoraPagerKeyboardInputDriver::init(void)
{
    I2CKeyboardInputDriver::init();
#ifdef ARDUINO_ARCH_ESP32
    pinMode(kPagerBacklightPin, OUTPUT);
    digitalWrite(kPagerBacklightPin, LOW);
#if defined(ESP_ARDUINO_VERSION) && ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    pagerBacklightAttached = ledcAttach(kPagerBacklightPin, kPagerBacklightFreq, kPagerBacklightBits);
#else
    ledcSetup(kPagerBacklightChannel, kPagerBacklightFreq, kPagerBacklightBits);
    ledcAttachPin(kPagerBacklightPin, kPagerBacklightChannel);
    pagerBacklightAttached = true;
#endif
    applyKeyboardBacklightLevel(KeyboardBacklightState::levelOff);
#endif
    pagerKeyboardWriteRegister(0x34, 0x23, 0x00);
    pagerKeyboardWriteRegister(0x34, 0x24, 0x00);
    pagerKeyboardWriteRegister(0x34, 0x25, 0x00);
    pagerKeyboardWriteRegister(0x34, 0x20, 0xFF);
    pagerKeyboardWriteRegister(0x34, 0x21, 0xFF);
    pagerKeyboardWriteRegister(0x34, 0x22, 0xFF);
    pagerKeyboardWriteRegister(0x34, 0x26, 0x00);
    pagerKeyboardWriteRegister(0x34, 0x27, 0x00);
    pagerKeyboardWriteRegister(0x34, 0x28, 0x00);
    pagerKeyboardWriteRegister(0x34, 0x1A, 0xFF);
    pagerKeyboardWriteRegister(0x34, 0x1B, 0xFF);
    pagerKeyboardWriteRegister(0x34, 0x1C, 0xFF);
    pagerKeyboardWriteRegister(0x34, 0x1D, 0x0F);
    pagerKeyboardWriteRegister(0x34, 0x1E, 0xFF);
    pagerKeyboardWriteRegister(0x34, 0x1F, 0x03);
    pagerKeyboardWriteRegister(0x34, 0x29, 0x00);
    pagerKeyboardWriteRegister(0x34, 0x2A, 0x00);
    pagerKeyboardWriteRegister(0x34, 0x2B, 0x00);
    while ((pagerKeyboardReadRegister(0x34, 0x03) & 0x0F) != 0)
        pagerKeyboardReadRegister(0x34, 0x04);
    pagerKeyboardWriteRegister(0x34, 0x02, 0x03);
    pagerKeyboardWriteRegister(0x34, 0x01, 0x01); // CFG_KE_IEN: assert KB_INT on key events
}

void TLoraPagerKeyboardInputDriver::applyKeyboardBacklightLevel(uint8_t level)
{
#ifdef ARDUINO_ARCH_ESP32
    if (!pagerBacklightAttached) {
        digitalWrite(kPagerBacklightPin, level > 0 ? HIGH : LOW);
        return;
    }
#if defined(ESP_ARDUINO_VERSION) && ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
    ledcWrite(kPagerBacklightPin, level);
#else
    ledcWrite(kPagerBacklightChannel, level);
#endif
#else
    (void)level;
#endif
}

void TLoraPagerKeyboardInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    static uint8_t heldRawKey = 0;
    static uint32_t heldKeyValue = 0;
    static uint32_t heldSinceMs = 0;
    static bool tapReleasePending = false;
    static uint8_t queuedRawKey = 0;

    data->state = LV_INDEV_STATE_RELEASED;
    data->key = 0;

    if (tapReleasePending) {
        tapReleasePending = false;
        data->continue_reading = (queuedRawKey != 0);
        return;
    }

    if (pagerKeyboardI2cFaulted && static_cast<uint32_t>(lv_tick_get() - pagerKeyboardLastI2cFailureMs) < 1000) {
        heldRawKey = 0;
        heldKeyValue = 0;
        queuedRawKey = 0;
        return;
    }
    pagerKeyboardI2cFaulted = false;

    uint8_t count = queuedRawKey ? 0 : (pagerKeyboardReadRegister(address, 0x03) & 0x0F);
    if (pagerKeyboardI2cFaulted) {
        heldRawKey = 0;
        heldKeyValue = 0;
        queuedRawKey = 0;
        return;
    }

    if (!queuedRawKey && count == 0) {
        if (heldRawKey != 0) {
            if (static_cast<uint32_t>(lv_tick_get() - heldSinceMs) < 4000) {
                data->key = heldKeyValue;
                data->state = LV_INDEV_STATE_PRESSED;
            } else {
                heldRawKey = 0;
                heldKeyValue = 0;
            }
        }
        return;
    }

    while (queuedRawKey || count > 0) {
        uint8_t event = 0;
        if (queuedRawKey) {
            event = static_cast<uint8_t>(0x80 | queuedRawKey);
            queuedRawKey = 0;
        } else {
            event = pagerKeyboardReadRegister(address, 0x04);
            --count;
            if (pagerKeyboardI2cFaulted) {
                heldRawKey = 0;
                heldKeyValue = 0;
                return;
            }
        }

        const uint8_t rawCode = event & 0x7F;
        if ((event & 0x80) == 0) {
            if (heldRawKey != 0 && rawCode == heldRawKey) {
                heldRawKey = 0;
                heldKeyValue = 0;
                if (count == 0)
                    pagerKeyboardWriteRegister(address, 0x02, 0x01);
                data->continue_reading = (count > 0);
                return;
            }
            continue;
        }

        lv_display_trigger_activity(lv_indev_get_display(indev));
        if (rawCode == 0)
            continue;
        const uint8_t keyIndex = rawCode - 1;
        uint32_t keyValue = 0;
        bool singleShot = false;
        lv_group_t *group = lv_indev_get_group(indev);
        lv_obj_t *focused = group ? lv_group_get_focused(group) : nullptr;
        const bool textArea = focused && lv_obj_check_type(focused, &lv_textarea_class);
        const bool pinMatrix = focused && lv_obj_check_type(focused, &lv_buttonmatrix_class);
        if (keyIndex == 20) {
            pagerKeyboardModifiers ^= 0x02;
            pagerFunctionModifierActive = (pagerKeyboardModifiers & 0x02) != 0;
        } else if (keyIndex == 28) {
            pagerKeyboardModifiers ^= 0x01;
        } else if (keyIndex == 19 || keyIndex == 29) {
            const bool back = (!textArea && !pinMatrix) || (pagerKeyboardModifiers & 0x02);
            pagerKeyboardModifiers = 0;
            pagerFunctionModifierActive = false;
            if (back) {
#if defined(INPUTDRIVER_ROTARY_TYPE)
                extern bool pagerHandleBack(lv_indev_t * indev);
                if (pagerHandleBack(indev))
                    continue;
#endif
                if (!focused) {
                    if (lv_obj_t *screen = lv_screen_active()) {
                        uint32_t escKey = LV_KEY_ESC;
                        lv_obj_send_event(screen, LV_EVENT_KEY, &escKey);
                    }
                    continue;
                }
                keyValue = LV_KEY_ESC;
                singleShot = true;
            } else {
                keyValue = keyIndex == 19 ? LV_KEY_ENTER : LV_KEY_BACKSPACE;
            }
        } else if (keyIndex < 31) {
            uint8_t mapIndex = (pagerKeyboardModifiers & 0x02) ? 2 : ((pagerKeyboardModifiers & 0x01) ? 1 : 0);
            if (keyIndex == 30 && mapIndex == 1) {
                pagerKeyboardModifiers = 0;
                pagerFunctionModifierActive = false;
                I2CKeyboardInputDriver::cycleKeyboardBacklight();
                if (count == 0)
                    pagerKeyboardWriteRegister(address, 0x02, 0x01);
                continue;
            }
            if (pinMatrix && mapIndex == 0 && keyIndex < 10)
                mapIndex = 2; // Direct 1..9, 0 digit entry on the lock screen PIN pad.
            keyValue = static_cast<uint8_t>(pagerKeyboardMap[keyIndex][mapIndex]);
#if defined(MESHTASTIC_DEVICE_UI_JAPANESE_IME)
            if (keyIndex == 30 && mapIndex == 2 && focused && focused == pagerJapaneseImeTarget) {
                keyValue = JapaneseIme::toggleKey;
                singleShot = true;
            }
#endif
            if (keyValue != 0) {
                pagerKeyboardModifiers = 0;
                pagerFunctionModifierActive = false;
            }
        }

        if (keyValue != 0) {
            if (count == 0)
                pagerKeyboardWriteRegister(address, 0x02, 0x01);
            if (heldRawKey != 0 && heldRawKey != rawCode) {
                // Emit a clean release tick for the prior held key before pressing the new key.
                heldRawKey = 0;
                heldKeyValue = 0;
                if (singleShot) {
                    data->key = keyValue;
                    data->state = LV_INDEV_STATE_PRESSED;
                    tapReleasePending = true;
                } else {
                    queuedRawKey = rawCode;
                }
                data->continue_reading = true;
                return;
            }
            data->key = keyValue;
            data->state = LV_INDEV_STATE_PRESSED;
            if (singleShot) {
                heldRawKey = 0;
                heldKeyValue = 0;
                data->continue_reading = true;
                tapReleasePending = true;
            } else {
                heldRawKey = rawCode;
                heldKeyValue = keyValue;
                heldSinceMs = lv_tick_get();
                data->continue_reading = (count > 0);
            }
            return;
        }
    }
    pagerKeyboardWriteRegister(address, 0x02, 0x01);
    if (heldRawKey != 0) {
        if (static_cast<uint32_t>(lv_tick_get() - heldSinceMs) < 4000) {
            data->key = heldKeyValue;
            data->state = LV_INDEV_STATE_PRESSED;
        } else {
            heldRawKey = 0;
            heldKeyValue = 0;
        }
    }
}

// ---------- TDeckProKeyboardInputDriver Implementation ----------

TDeckProKeyboardInputDriver::TDeckProKeyboardInputDriver(uint8_t address) : TCA8418KeyboardInputDriver(address)
{
    registerI2CKeyboard(this, "T-Deck Pro Keyboard", address);
}

void TDeckProKeyboardInputDriver::init(void)
{
    // Additional initialization for TLora-Pager if needed
    TCA8418KeyboardInputDriver::init();
}

void TDeckProKeyboardInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    // TODO
    char keyValue = 0;
    data->state = LV_INDEV_STATE_RELEASED;
    data->key = (uint32_t)keyValue;
}

// ---------- BBQ10KeyboardInputDriver Implementation ----------

BBQ10KeyboardInputDriver::BBQ10KeyboardInputDriver(uint8_t address)
{
    registerI2CKeyboard(this, "BBQ10 Keyboard", address);
}

void BBQ10KeyboardInputDriver::init(void)
{
    I2CKeyboardInputDriver::init();
    // Additional initialization for BBQ10 if needed
}

void BBQ10KeyboardInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    char keyValue = 0;
    uint8_t bytes = Wire.requestFrom(address, (uint8_t)1);
    if (Wire.available() > 0 && bytes > 0) {
        keyValue = Wire.read();
        // ignore empty reads and keycode 224(E0, shift-0 on T-Deck) which causes internal issues
        if (keyValue != (char)0x00 && keyValue != (char)0xE0) {
            data->state = LV_INDEV_STATE_PRESSED;
            ILOG_DEBUG("key press value: %d", (int)keyValue);

            switch (keyValue) {
            case 0x0D:
                keyValue = LV_KEY_ENTER;
                break;
            default:
                break;
            }
        } else {
            data->state = LV_INDEV_STATE_RELEASED;
        }
    }
    data->key = (uint32_t)keyValue;
}

// ---------- CardKBInputDriver Implementation ----------

CardKBInputDriver::CardKBInputDriver(uint8_t address, TwoWire &wire_) : wire(wire_)
{
    registerI2CKeyboard(this, "Card Keyboard", address);
}

void CardKBInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    uint32_t keyValue = 0;
    const uint8_t bytes = wire.requestFrom(address, (uint8_t)1);
    if (wire.available() > 0 && bytes > 0) {
        keyValue = wire.read();
        // ignore empty reads and keycode 224 which causes internal issues
        if (keyValue != 0x00 && keyValue != 0xE0) {
            data->state = LV_INDEV_STATE_PRESSED;
            ILOG_DEBUG("key press value: %d", (int)keyValue);

            switch (keyValue) {
            case 0x0D:
                keyValue = LV_KEY_ENTER;
                break;
            case 0xB4:
                keyValue = LV_KEY_LEFT;
                break;
            case 0xB5:
                keyValue = LV_KEY_UP;
                break;
            case 0xB6:
                keyValue = LV_KEY_DOWN;
                break;
            case 0xB7:
                keyValue = LV_KEY_RIGHT;
                break;
            case 0x99: // Fn+UP
                keyValue = LV_KEY_HOME;
                break;
            case 0xA4: // Fn+DOWN
                keyValue = LV_KEY_END;
                break;
            case 0x8B: // Fn+BS
                keyValue = LV_KEY_DEL;
                break;
            case 0x8C: // Fn+TAB
                keyValue = LV_KEY_PREV;
                break;
            case 0xA3: // Fn+ENTER
                // simulate a long press on Fn+ENTER (see indev_keypad_proc() in indev.c)
                indev->wait_until_release = 0;
                indev->pr_timestamp = lv_tick_get() - indev->long_press_time - 1;
                indev->long_pr_sent = 0;
                indev->keypad.last_state = LV_INDEV_STATE_PRESSED;
                indev->keypad.last_key = LV_KEY_ENTER;
                keyValue = LV_KEY_ENTER;
                break;
            default:
                break;
            }
        } else {
            data->state = LV_INDEV_STATE_RELEASED;
        }
    }
    data->key = (uint32_t)keyValue;
}

// ---------- MPR121KeyboardInputDriver Implementation ----------

MPR121KeyboardInputDriver::MPR121KeyboardInputDriver(uint8_t address)
{
    registerI2CKeyboard(this, "MPR121 Keyboard", address);
}

void MPR121KeyboardInputDriver::init(void)
{
    I2CKeyboardInputDriver::init();
    // Additional initialization for MPR121 if needed
}

void MPR121KeyboardInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    char keyValue = 0;
    data->state = LV_INDEV_STATE_RELEASED;
    data->key = (uint32_t)keyValue;
}

// ---------- TM9KeyboardInputDriver Implementation ----------

const input_policy::InputCapabilities TM9Capabilities = {
    true,  // hasArrowKeys
    false, // hasTabKey
    true,  // hasHomeKey
    true,  // hasEndKey
    true,  // hasPgUpPgDownKeys
    true,  // hasCancelKey
    true,  // hasEnterKey
    true,  // hasModifiers
    false, // supportsLongPress - TM9 firmware reports long presses as distinct key codes (0x87, 0xA3)
    false, // supportsRepeat
    true   // supportsTextEntry
};

TM9KeyboardInputDriver::TM9KeyboardInputDriver(uint8_t address, TwoWire &wire_) : wire(wire_)
{
    registerI2CKeyboard(this, "TM9 Keyboard", address);
}

void TM9KeyboardInputDriver::init(void)
{
    I2CKeyboardInputDriver::init();

    if (!contextProvider) {
        contextProvider = std::shared_ptr<input_policy::IInputContextProvider>(&input_policy::InputContextState::instance(),
                                                                               [](input_policy::IInputContextProvider *) {});
    }

    if (!commandDispatcher) {
        commandDispatcher = std::shared_ptr<input_policy::IUICommandDispatcher>(&input_policy::UICommandDispatcher::instance(),
                                                                                [](input_policy::IUICommandDispatcher *) {});
    }

    if (!matrixPipeline) {
        input_policy::InputSourceRegistry registry;
        input_policy::DefaultInputPolicyFactory factory;
        auto result = factory.build(registry, contextProvider, commandDispatcher);

        matrixPipeline =
            std::make_shared<input_policy::InputPipeline>(result.bindingResolver, contextProvider, commandDispatcher);
        matrixPipeline->setPolicyChain(std::move(result.chain));
    }
}

void TM9KeyboardInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    // Always drain the hardware key register on every call to avoid missing rapid presses.
    // The TM9 keyboard stores one event-byte per press in register 0x01; a second press before
    // the next LVGL poll would overwrite it if we skipped the read while the queue is non-empty.
    wire.beginTransmission(address);
    wire.write(0x01);
    if (wire.endTransmission(false) == 0) {
        uint8_t bytes = wire.requestFrom(address, 1);
        if (wire.available() > 0 && bytes > 0) {
            uint32_t keyValue = wire.read();
            if (keyValue != 0x00) {
                lv_disp_trig_activity(NULL);
                bool isSyntheticLongPress = false;
                ILOG_DEBUG("key press value: 0x%02X", keyValue);

                switch (keyValue) {
                case 0x0D: // Enter
                    keyValue = LV_KEY_ENTER;
                    break;
                case 0x81: // Chat boxes
                    keyValue = 0x100;
                    break;
                case 0x82: // Home
                    keyValue = 0x101;
                    break;
                case 0x83: // Preset -> quick chat
                    keyValue = 0x102;
                    break;
                case 0x84: // location -> send ping
                    keyValue = 0x103;
                    break;
                case 0x85: // MAP
                    keyValue = 0x104;
                    break;
                case 0x86: // BACK
                    keyValue = LV_KEY_ESC;
                    break;
                case 0x87: // long-press location -> toggle GPS
                    keyValue = 0x105;
                    break;
                case 0x88:
                    keyValue = LV_KEY_CUSTOM_DIACRITIC;
                    break;
                case 0xB4: // Left
                    keyValue = LV_KEY_LEFT;
                    break;
                case 0xB5: // Up
                    keyValue = LV_KEY_UP;
                    break;
                case 0xB6: // Down
                    keyValue = LV_KEY_DOWN;
                    break;
                case 0xB7: // Right
                    keyValue = LV_KEY_RIGHT;
                    break;
                case 0x08: // Del
                    keyValue = LV_KEY_BACKSPACE;
                    break;
                case 0xA3: // LONG ENTER - firmware-reported long press
                    isSyntheticLongPress = true;
                    keyValue = LV_KEY_ENTER;
                    break;
                default:
                    break;
                }

                if (keyValue != 0) {
                    uint32_t outKey = keyValue;
                    bool enqueue = true;

                    if (matrixPipeline) {
                        input_policy::InputEvent event{};
                        event.sourceId = "TM9_keyboard";
                        event.rawKeyCode = keyValue;
                        event.resolvedKeyCode = keyValue;
                        event.pressKind =
                            isSyntheticLongPress ? input_policy::PressKind::LongPress : input_policy::PressKind::Press;
                        event.timestampMs = millis();

                        std::vector<input_policy::InputEvent> output;
                        bool forward = matrixPipeline->process(event, TM9Capabilities, output);
                        if (!forward || output.empty()) {
                            enqueue = false; // consumed as a UI command
                        } else {
                            const auto &outEvent = output.front();
                            outKey = outEvent.resolvedKeyCode != 0 ? outEvent.resolvedKeyCode : outEvent.rawKeyCode;
                            if (outKey == 0)
                                enqueue = false;
                        }
                    }

                    if (enqueue) {
                        pendingEvents.push({outKey, LV_INDEV_STATE_PRESSED, isSyntheticLongPress});
                        pendingEvents.push({outKey, LV_INDEV_STATE_RELEASED, false});
                    }
                }
            }
        }
    }

    // Drain the queue: deliver one event and ask LVGL to re-invoke immediately if
    // more remain. Both PRESSED and RELEASED complete within the same timer tick.
    if (!pendingEvents.empty()) {
        const auto &ev = pendingEvents.front();
        if (ev.isSyntheticLongPress && ev.state == LV_INDEV_STATE_PRESSED && indev != nullptr) {
            // Backdate pr_timestamp so LVGL fires LV_EVENT_LONG_PRESSED on this very cycle
            indev->wait_until_release = 0;
            indev->pr_timestamp = lv_tick_get() - indev->long_press_time - 1;
            indev->long_pr_sent = 0;
            indev->keypad.last_state = LV_INDEV_STATE_PRESSED;
            indev->keypad.last_key = LV_KEY_ENTER;
        }
        data->key = ev.key;
        data->state = ev.state;
        pendingEvents.pop();
        data->continue_reading = !pendingEvents.empty();
    } else {
        data->key = 0;
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

#ifdef HAS_STC8H_KB
// ---------- STC8HKeyboardInputDriver Implementation ----------

#define STC8_REG_ADDR_MATRIX_KEY 0x05

#ifndef KB_INT
#define KB_INT 12
#endif

#ifndef PIN_LED
#define PIN_LED 13
#endif

#ifndef KB_LED
#define KB_LED 46
#endif

volatile bool STC8HKeyboardInputDriver::keyEvent = false;

const input_policy::InputCapabilities matrixCapabilities = {
    true,  // hasArrowKeys
    false, // hasTabKey
    false, // hasHomeKey
    false, // hasEndKey
    false, // hasPgUpPgDownKeys
    false, // hasCancelKey
    true,  // hasEnterKey
    true,  // hasModifiers
    false, // supportsLongPress
    false, // supportsRepeat
    true   // supportsTextEntry
};

STC8HKeyboardInputDriver::STC8HKeyboardInputDriver(uint8_t address, TwoWire &wire_) : wire(wire_)
{
    registerI2CKeyboard(this, "STC8H Keyboard", address);
}

void STC8HKeyboardInputDriver::init(void)
{
    I2CKeyboardInputDriver::init();

    pinMode(KB_INT, INPUT);
    pinMode(KB_LED, OUTPUT);
    attachInterrupt(KB_INT, [] { keyEvent = true; }, FALLING);

    if (!contextProvider) {
        contextProvider = std::shared_ptr<input_policy::IInputContextProvider>(&input_policy::InputContextState::instance(),
                                                                               [](input_policy::IInputContextProvider *) {});
    }
    if (!commandDispatcher) {
        commandDispatcher = std::shared_ptr<input_policy::IUICommandDispatcher>(&input_policy::UICommandDispatcher::instance(),
                                                                                [](input_policy::IUICommandDispatcher *) {});
    }
    if (!matrixPipeline) {
        // Use factory to build pipeline with capability-driven policy composition
        input_policy::InputSourceRegistry registry;
        input_policy::DefaultInputPolicyFactory factory;
        auto result = factory.build(registry, contextProvider, commandDispatcher);

        matrixPipeline =
            std::make_shared<input_policy::InputPipeline>(result.bindingResolver, contextProvider, commandDispatcher);
        matrixPipeline->setPolicyChain(std::move(result.chain));
    }
}

uint8_t STC8HKeyboardInputDriver::readRegister(uint8_t address, uint8_t reg)
{
    wire.beginTransmission(address);
    wire.write(reg);
    if (wire.endTransmission(false) != 0)
        return 0xFF;
    if (wire.requestFrom(address, (uint8_t)1) != 1)
        return 0xFF;
    return wire.read();
}

void STC8HKeyboardInputDriver::readKeyboard(uint8_t address, lv_indev_t *indev, lv_indev_data_t *data)
{
    uint32_t keyValue = 0;
    if (keyEvent) {
        keyEvent = false;
        uint8_t bytes = readRegister(address, STC8_REG_ADDR_MATRIX_KEY);
        if (bytes != 0xFF) {
            keyValue = bytes;
            data->state = LV_INDEV_STATE_PRESSED;
            ILOG_DEBUG("key press value: %d", keyValue);
            switch (keyValue) {
            case 0x0D:
                keyValue = LV_KEY_ENTER;
                break;
            case 0x82: // home
                keyValue = 0x101;
                break;
            case 0x83: // time -> chat
                keyValue = 0x100;
                break;
            case 0x85: // location -> map
                keyValue = 0x102;
                break;
            case 0x88: // light, speaker, ... (= bug)
                keyValue = 0;
                data->state = LV_INDEV_STATE_RELEASED;
                digitalWrite(KB_LED, !digitalRead(KB_LED));
                break;
            case 0xb5: // Up
                keyValue = LV_KEY_UP;
                break;
            case 0xb4: // Left
                keyValue = LV_KEY_LEFT;
                break;
            case 0xb6: // Down
                keyValue = LV_KEY_DOWN;
                break;
            case 0xb7: // Right
                keyValue = LV_KEY_RIGHT;
                break;
            default:
                break;
            }
        } else {
            data->state = LV_INDEV_STATE_RELEASED;
        }
    }
    data->key = (uint32_t)keyValue;

    if (data->key != 0 && matrixPipeline) {
        input_policy::InputEvent event{};
        event.sourceId = "stc8";
        event.rawKeyCode = data->key;
        event.resolvedKeyCode = data->key;
        event.pressKind =
            (data->state == LV_INDEV_STATE_PRESSED) ? input_policy::PressKind::Press : input_policy::PressKind::Release;
        event.timestampMs = millis();

        ILOG_DEBUG("[KeyMatrix] Raw event: key=0x%x state=%s", data->key,
                   data->state == LV_INDEV_STATE_PRESSED ? "PRESSED" : "RELEASED");

        std::vector<input_policy::InputEvent> output;
        bool forward = matrixPipeline->process(event, matrixCapabilities, output);
        if (!forward || output.empty()) {
            ILOG_DEBUG("[KeyMatrix] Pipeline consumed event, not forwarding");
            data->key = 0;
            data->state = LV_INDEV_STATE_RELEASED;
            return;
        }

        const auto &outEvent = output.front();
        uint32_t outKey = outEvent.resolvedKeyCode != 0 ? outEvent.resolvedKeyCode : outEvent.rawKeyCode;
        if (outKey == 0) {
            ILOG_DEBUG("[KeyMatrix] No output key from pipeline");
            data->key = 0;
            data->state = LV_INDEV_STATE_RELEASED;
            return;
        }

        ILOG_DEBUG("[KeyMatrix] Pipeline output: key=0x%x state=%s (remapped from 0x%x)", outKey,
                   outEvent.pressKind == input_policy::PressKind::Press ? "PRESSED" : "RELEASED", data->key);
        data->state = (outEvent.pressKind == input_policy::PressKind::Release) ? LV_INDEV_STATE_RELEASED : LV_INDEV_STATE_PRESSED;
        data->key = outKey;
    }
}
#endif
