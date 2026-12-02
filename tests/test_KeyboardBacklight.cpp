#include "doctest.h"
#include "input/KeyboardBacklight.h"

TEST_CASE("keyboard backlight manual 3-step cycle works when display sync is off")
{
    KeyboardBacklightState state;
    CHECK_FALSE(state.syncWithDisplay());
    CHECK(state.preferredLevel() == KeyboardBacklightState::levelHigh);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);

    // Off -> Low (updates preferredLevel from High to Low)
    CHECK(state.cycleManual());
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelLow);
    CHECK(state.preferredLevel() == KeyboardBacklightState::levelLow);

    // Low -> High (updates preferredLevel from Low to High)
    CHECK(state.cycleManual());
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelHigh);
    CHECK(state.preferredLevel() == KeyboardBacklightState::levelHigh);

    // High -> Off (preserves last non-zero preferredLevel)
    CHECK_FALSE(state.cycleManual());
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
    CHECK(state.preferredLevel() == KeyboardBacklightState::levelHigh);

    // Turning display off while manually lit extinguishes backlight; waking stays off when sync is off
    CHECK(state.cycleManual()); // Off -> Low
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelLow);
    state.setDisplayOn(false);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
    state.setDisplayOn(true);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
}

TEST_CASE("keyboard backlight syncs with display state using last non-zero preferred level")
{
    KeyboardBacklightState state;

    // Enabling sync turns backlight on at default High level
    CHECK(state.setSyncWithDisplay(true));
    CHECK(state.syncWithDisplay());
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelHigh);

    // Display off -> dark; display on -> restores High
    state.setDisplayOn(false);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
    state.setDisplayOn(true);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelHigh);

    // Manual cycle while synced: High -> Off -> Low
    CHECK_FALSE(state.cycleManual());
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
    CHECK(state.cycleManual());
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelLow);
    CHECK(state.preferredLevel() == KeyboardBacklightState::levelLow);

    // Sleep & wake now restore Low
    state.setDisplayOn(false);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
    state.setDisplayOn(true);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelLow);

    // Disabling sync turns backlight off immediately and keeps it off across wake
    CHECK(state.setSyncWithDisplay(false));
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
    state.setDisplayOn(false);
    state.setDisplayOn(true);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
}

TEST_CASE("keyboard backlight preview reverts on cancel and respects display off")
{
    KeyboardBacklightState state;
    state.load(false, KeyboardBacklightState::levelLow);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);

    // Live preview inside brightness dialog without committing sync
    state.setPreview(true);
    CHECK_FALSE(state.syncWithDisplay());
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelLow);

    // Display turning off overrides preview
    state.setDisplayOn(false);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
    state.setDisplayOn(true);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);

    // Preview then cancel restores pre-dialog manual level
    state.cycleManual(); // Off -> Low
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelLow);
    state.setPreview(false);
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelOff);
    state.cancelPreview();
    CHECK(state.effectiveLevel() == KeyboardBacklightState::levelLow);
}

TEST_CASE("keyboard backlight persistence round-trips and rejects invalid blobs")
{
    const bool syncCases[] = {false, true};
    const uint8_t levelCases[] = {KeyboardBacklightState::levelLow, KeyboardBacklightState::levelHigh};

    for (bool sync : syncCases) {
        for (uint8_t level : levelCases) {
            KeyboardBacklightState writer;
            writer.load(sync, level);
            uint8_t buf[KeyboardBacklightState::serializedSize] = {};
            writer.serialize(buf);

            KeyboardBacklightState reader;
            REQUIRE(reader.deserialize(buf, sizeof(buf)));
            CHECK(reader.syncWithDisplay() == sync);
            CHECK(reader.preferredLevel() == level);
            CHECK(reader.effectiveLevel() == (sync ? level : KeyboardBacklightState::levelOff));
        }
    }

    KeyboardBacklightState invalid;
    const uint8_t badMagic[4] = {'X', 'B', 1, 1};
    const uint8_t badVersion[4] = {'K', 'B', 2, 1};
    CHECK_FALSE(invalid.deserialize(nullptr, 4));
    CHECK_FALSE(invalid.deserialize(badMagic, 3));
    CHECK_FALSE(invalid.deserialize(badMagic, sizeof(badMagic)));
    CHECK_FALSE(invalid.deserialize(badVersion, sizeof(badVersion)));
}
