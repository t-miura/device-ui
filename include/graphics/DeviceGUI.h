#pragma once

#include "graphics/common/QzssUiState.h"
#include <atomic>
#include <stdint.h>

class DisplayDriverConfig;
class DisplayDriver;
class InputDriver;
class IClientBase;

/**
 * @brief DeviceGUI - this class hierarchy implements the view part of MVC
 *
 */
class DeviceGUI
{
  public:
    DeviceGUI(const DisplayDriverConfig *cfg, DisplayDriver *driver);
    virtual ~DeviceGUI();
    virtual void init(IClientBase *client);
    virtual void task_handler(void);
    virtual void prepareSleep(void);
    virtual bool sleep(int16_t pin) { return false; }
    virtual void wakeUp(void);
    virtual bool prepareShutdown(uint32_t timeoutMs) { return true; }
    virtual void toggleDisplay(void);
    void wakeDisplayForMessage(uint32_t durationMs = 5000);
    void cancelMessageDisplayWake();
    void setQzssSettingsUiCallbacks(const QzssSettingsUiCallbacks &callbacks) { qzssSettingsUiCallbacks = callbacks; }
    const QzssSettingsUiCallbacks &getQzssSettingsUiCallbacks() const { return qzssSettingsUiCallbacks; }
    virtual void triggerHeartbeat(void) {}
    // called to inform view to do screen blanking
    virtual void blankScreen(bool enable) {}
    // called when display (driver) is doing screen blanking
    virtual void screenSaving(bool enabled) {};
    // return true if screen view is locked
    virtual bool isScreenLocked(void) { return false; };

    DisplayDriver *getDisplayDriver(void) const { return displaydriver; }
    InputDriver *getInputDriver(void) const { return inputdriver; }

  protected:
    DisplayDriver *displaydriver;
    InputDriver *inputdriver;

  private:
    void serviceMessageDisplayWake();
    std::atomic<uint32_t> messageDisplayWakeRequestMs{0};
    QzssSettingsUiCallbacks qzssSettingsUiCallbacks{};
    std::atomic<bool> cancelMessageDisplayWakeRequest{false};
    bool messageDisplayWakeActive = false;
    bool messageDisplayWakeAwaitingWake = false;
    bool messageDisplayWakeTimedOut = false;
    uint32_t messageDisplayWakeStartedAt = 0;
    uint32_t messageDisplayWakeDurationMs = 0;
    uint16_t messageDisplayWakeOriginalTimeout = 0;
    uint16_t messageDisplayWakeTimeout = 0;
};
