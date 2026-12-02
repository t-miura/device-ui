#pragma once

#include <cstddef>
#include <cstdint>

class KeyboardBacklightState
{
  public:
    static constexpr uint8_t levelOff = 0;
    static constexpr uint8_t levelLow = 40;
    static constexpr uint8_t levelHigh = 127;

    static constexpr size_t serializedSize = 4;

    static uint8_t sanitizePreferredLevel(uint8_t level)
    {
        return (level > levelOff && level <= levelLow) ? levelLow : levelHigh;
    }

    void load(bool sync, uint8_t preferred)
    {
        syncWithDisplay_ = sync;
        preferredLevel_ = sanitizePreferredLevel(preferred);
        previewActive_ = false;
        activeLevel_ = syncWithDisplay_ ? preferredLevel_ : levelOff;
    }

    void serialize(uint8_t (&out)[serializedSize]) const
    {
        out[0] = 'K';
        out[1] = 'B';
        out[2] = 1;
        out[3] = static_cast<uint8_t>((syncWithDisplay_ ? 0x01 : 0x00) | (preferredLevel_ == levelLow ? 0x02 : 0x00));
    }

    bool deserialize(const uint8_t *data, size_t size)
    {
        if (!data || size < serializedSize || data[0] != 'K' || data[1] != 'B' || data[2] != 1)
            return false;
        const bool sync = (data[3] & 0x01) != 0;
        const uint8_t preferred = (data[3] & 0x02) ? levelLow : levelHigh;
        load(sync, preferred);
        return true;
    }

    // Manual 3-step cycle matching BaseUI (Off -> Low -> High -> Off).
    // Works regardless of whether display auto-sync is enabled.
    // Returns true when preferredLevel changed and should be persisted.
    bool cycleManual()
    {
        const uint8_t current = effectiveLevel();
        previewActive_ = false;
        if (current == levelOff) {
            activeLevel_ = levelLow;
        } else if (current < levelHigh) {
            activeLevel_ = levelHigh;
        } else {
            activeLevel_ = levelOff;
        }
        if (activeLevel_ > levelOff && preferredLevel_ != activeLevel_) {
            preferredLevel_ = activeLevel_;
            return true;
        }
        return false;
    }

    void setDisplayOn(bool on)
    {
        if (displayOn_ == on)
            return;
        displayOn_ = on;
        previewActive_ = false;
        activeLevel_ = (displayOn_ && syncWithDisplay_) ? preferredLevel_ : levelOff;
    }

    bool setSyncWithDisplay(bool enabled)
    {
        const bool changed = (syncWithDisplay_ != enabled);
        syncWithDisplay_ = enabled;
        previewActive_ = false;
        activeLevel_ = enabled ? preferredLevel_ : levelOff;
        return changed;
    }

    void setPreview(bool enabled)
    {
        previewActive_ = true;
        previewEnabled_ = enabled;
    }

    void cancelPreview() { previewActive_ = false; }

    bool syncWithDisplay() const { return syncWithDisplay_; }
    bool isDisplayOn() const { return displayOn_; }
    uint8_t preferredLevel() const { return preferredLevel_; }
    uint8_t activeLevel() const { return activeLevel_; }

    uint8_t effectiveLevel() const
    {
        if (!displayOn_)
            return levelOff;
        if (previewActive_)
            return previewEnabled_ ? preferredLevel_ : levelOff;
        return activeLevel_;
    }

  private:
    bool syncWithDisplay_ = false;
    bool displayOn_ = true;
    bool previewActive_ = false;
    bool previewEnabled_ = false;
    uint8_t preferredLevel_ = levelHigh;
    uint8_t activeLevel_ = levelOff;
};
