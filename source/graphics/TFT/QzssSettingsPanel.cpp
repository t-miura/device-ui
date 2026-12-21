#if HAS_TFT && (defined(VIEW_320x240) || defined(VIEW_240x320))

#if __has_include("configuration.h")
#include "configuration.h"
#endif
#if defined(HAS_QZSS_DCR)
#include "fonts.h"
#include "graphics/DeviceGUI.h"
#include "graphics/view/TFT/QzssSettingsPanel.h"
#include "lv_i18n.h"
#include "lvgl_private.h"
#include "styles.h"
#include "ui.h"
#include "util/ILog.h"
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

namespace
{
QzssSettingsUiCallbacks qzssSettingsUiCallbacks{};
lv_obj_t *qzssDialog = nullptr;
lv_obj_t *qzssSettingsLabel = nullptr;
lv_group_t *qzssGroup = nullptr;
std::vector<std::pair<lv_indev_t *, lv_group_t *>> qzssPreviousGroups;
bool qzssClosing = false;
QzssSettingsUiState qzssPendingSettings{};
#if defined(T_DECK) || defined(T_LORA_PAGER)
lv_obj_t *qzssRescanButton = nullptr;
lv_obj_t *qzssRescanButtonLabel = nullptr;
lv_obj_t *rescanPopup = nullptr;
lv_obj_t *rescanPopupPanel = nullptr;
lv_obj_t *rescanPopupLabel = nullptr;
lv_obj_t *rescanPopupDone = nullptr;
lv_obj_t *rescanPopupConfirm = nullptr;
lv_obj_t *rescanPopupCancel = nullptr;
lv_group_t *rescanPopupGroup = nullptr;
std::vector<std::pair<lv_indev_t *, lv_group_t *>> rescanPopupPreviousGroups;
bool rescanClosing = false;
bool rescanInProgress = false;
uint32_t rescanStartedAt = 0;
#endif

void applyQzssSwitchStyle(lv_obj_t *toggle)
{
    lv_obj_set_style_bg_color(toggle, lv_color_hex(0xb4b4b4), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(toggle, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(toggle, lv_color_hex(0x606060), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(toggle, lv_color_white(), LV_PART_KNOB | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(toggle, lv_color_hex(0x67ea94), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(toggle, lv_color_hex(0x67ea94), LV_PART_INDICATOR | LV_STATE_PRESSED);
}

#if defined(T_LORA_PAGER)
void applyPagerQzssFocus(lv_obj_t *obj)
{
    const lv_style_selector_t focus = (lv_style_selector_t)LV_PART_MAIN | (lv_style_selector_t)LV_STATE_FOCUS_KEY;
    lv_obj_set_style_outline_width(obj, 0, focus);
    lv_obj_set_style_border_width(obj, 2, focus);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xaafbff), focus);
}
#endif

void recordPreviousGroup(std::vector<std::pair<lv_indev_t *, lv_group_t *>> &saved, lv_indev_t *input, lv_group_t *group)
{
    for (auto &[existingInput, existingGroup] : saved) {
        if (existingInput == input) {
            existingGroup = group;
            return;
        }
    }
    saved.emplace_back(input, group);
}

void defocusGroup(lv_group_t *group)
{
    if (!group)
        return;
    if (lv_obj_t *focused = lv_group_get_focused(group)) {
        lv_obj_remove_state(focused, static_cast<lv_state_t>(LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY));
        lv_obj_send_event(focused, LV_EVENT_DEFOCUSED, nullptr);
        lv_obj_invalidate(focused);
    }
}

void restoreFocusVisual(lv_group_t *group, lv_indev_t *indev)
{
    if (!group)
        return;
    lv_obj_t *focused = lv_group_get_focused(group);
    if (!focused && lv_group_get_obj_count(group) > 0) {
        focused = lv_group_get_obj_by_index(group, 0);
        if (focused)
            lv_group_focus_obj(focused);
    }
    if (focused) {
        lv_obj_add_state(focused, static_cast<lv_state_t>(LV_STATE_FOCUSED | LV_STATE_FOCUS_KEY));
        if (indev)
            lv_obj_send_event(focused, LV_EVENT_FOCUSED, indev);
        lv_obj_invalidate(focused);
    }
}

void syncQzssModalFocus()
{
    const bool hasQzss = qzssDialog && !qzssClosing && qzssGroup;
#if defined(T_DECK) || defined(T_LORA_PAGER)
    const bool hasRescan = rescanPopup && !rescanClosing && rescanPopupGroup;
#else
    constexpr bool hasRescan = false;
#endif
    if (!hasQzss && !hasRescan)
        return;

    const bool onMainScreen = objects.main_screen && lv_screen_active() == objects.main_screen;
    if (!onMainScreen) {
        if (hasQzss && !lv_obj_has_flag(qzssDialog, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(qzssDialog, LV_OBJ_FLAG_HIDDEN);
#if defined(T_DECK) || defined(T_LORA_PAGER)
        if (hasRescan && !lv_obj_has_flag(rescanPopup, LV_OBJ_FLAG_HIDDEN))
            lv_obj_add_flag(rescanPopup, LV_OBJ_FLAG_HIDDEN);
#endif
        return;
    }

    bool revealed = false;
    if (hasQzss && lv_obj_has_flag(qzssDialog, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_remove_flag(qzssDialog, LV_OBJ_FLAG_HIDDEN);
        revealed = true;
    }
#if defined(T_DECK) || defined(T_LORA_PAGER)
    if (hasRescan && lv_obj_has_flag(rescanPopup, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_remove_flag(rescanPopup, LV_OBJ_FLAG_HIDDEN);
        revealed = true;
    }
    lv_group_t *targetGroup = hasRescan ? rescanPopupGroup : qzssGroup;
#else
    lv_group_t *targetGroup = qzssGroup;
#endif

    bool rebound = false;
    lv_indev_t *primaryIndev = nullptr;
    for (auto *input = lv_indev_get_next(nullptr); input; input = lv_indev_get_next(input)) {
        const auto type = lv_indev_get_type(input);
        if (type != LV_INDEV_TYPE_KEYPAD && type != LV_INDEV_TYPE_ENCODER)
            continue;
        if (!primaryIndev || type == LV_INDEV_TYPE_KEYPAD)
            primaryIndev = input;
        lv_group_t *currentGroup = lv_indev_get_group(input);
        if (currentGroup == targetGroup)
            continue;
        defocusGroup(currentGroup);
#if defined(T_DECK) || defined(T_LORA_PAGER)
        if (hasRescan) {
            if (hasQzss) {
                if (currentGroup != qzssGroup)
                    recordPreviousGroup(qzssPreviousGroups, input, currentGroup);
                recordPreviousGroup(rescanPopupPreviousGroups, input, qzssGroup);
            } else {
                recordPreviousGroup(rescanPopupPreviousGroups, input, currentGroup);
            }
        } else
#endif
        {
            recordPreviousGroup(qzssPreviousGroups, input, currentGroup);
        }
        lv_indev_set_group(input, targetGroup);
        rebound = true;
    }

    if (revealed || rebound)
        restoreFocusVisual(targetGroup, primaryIndev);
}

void updateQzssSettingsLabel()
{
    if (!qzssSettingsLabel)
        return;
    const auto state =
        qzssSettingsUiCallbacks.read ? qzssSettingsUiCallbacks.read(qzssSettingsUiCallbacks.context) : QzssSettingsUiState{};
    lv_label_set_text_fmt(qzssSettingsLabel, "QZSS: %s/%s", state.receptionEnabled ? "On" : "Off",
                          state.forwardingEnabled ? "On" : "Off");
}

void addQzssActionButtonStyle(lv_obj_t *button)
{
#if defined(T_LORA_PAGER)
    lv_obj_set_style_bg_color(button, lv_color_hex(0x216ad8), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(button, 7, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_clip_corner(button, true, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(button, LV_OBJ_FLAG_EVENT_BUBBLE);
    applyPagerQzssFocus(button);
#else
    add_style_settings_button_style(button);
#endif
}

#if defined(T_DECK) || defined(T_LORA_PAGER)
void closeRescanPopup()
{
    if (rescanPopup && !rescanClosing) {
        rescanClosing = true;
        lv_obj_add_flag(rescanPopup, LV_OBJ_FLAG_HIDDEN);
        lv_obj_delete_async(rescanPopup);
    }
}

void closeRescanPopupOnEscape(lv_event_t *event)
{
    if (lv_event_get_key(event) == LV_KEY_ESC)
        closeRescanPopup();
}

void closeRescanPopupOnCancel(lv_event_t *)
{
    closeRescanPopup();
}

void deleteRescanPopupButton(lv_obj_t *&button)
{
    if (!button)
        return;
    lv_group_remove_obj(button);
    lv_obj_delete_async(button);
    button = nullptr;
}

void addRescanPopupButton(const char *text)
{
    if (rescanPopupDone) {
        if (auto *label = lv_obj_get_child(rescanPopupDone, 0))
            lv_label_set_text(label, text);
        lv_group_focus_obj(rescanPopupDone);
        return;
    }

    rescanPopupDone = lv_button_create(rescanPopupPanel ? rescanPopupPanel : rescanPopup);
    lv_obj_remove_flag(rescanPopupDone, LV_OBJ_FLAG_SCROLLABLE);
    addQzssActionButtonStyle(rescanPopupDone);
    lv_obj_set_size(rescanPopupDone, 88, 28);
    lv_obj_align(rescanPopupDone, LV_ALIGN_BOTTOM_MID, 0, rescanPopupPanel ? 0 : -8);
    auto *label = lv_label_create(rescanPopupDone);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_group_add_obj(rescanPopupGroup, rescanPopupDone);
    lv_group_focus_obj(rescanPopupDone);
    lv_obj_add_event_cb(rescanPopupDone, closeRescanPopupOnEscape, LV_EVENT_KEY, nullptr);
    lv_obj_add_event_cb(rescanPopupDone, closeRescanPopupOnCancel, LV_EVENT_CANCEL, nullptr);
    lv_obj_add_event_cb(rescanPopupDone, [](lv_event_t *) { closeRescanPopup(); }, LV_EVENT_CLICKED, nullptr);
}

void ensureRescanPopup()
{
    if (!rescanPopup) {
        rescanPopupGroup = lv_group_create();
        rescanPopup = lv_obj_create(lv_layer_top());
        lv_obj_remove_style_all(rescanPopup);
        lv_obj_set_size(rescanPopup, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(rescanPopup, lv_color_black(), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(rescanPopup, LV_OPA_60, LV_PART_MAIN);
        lv_obj_add_flag(rescanPopup, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_scrollable(rescanPopup, false);

        rescanPopupPanel = lv_obj_create(rescanPopup);
        add_style_settings_panel_style(rescanPopupPanel);
        auto *reference = objects.settings_screen_lock_panel;
        lv_obj_set_style_border_width(rescanPopupPanel, lv_obj_get_style_border_width(reference, LV_PART_MAIN), LV_PART_MAIN);
        lv_obj_set_style_border_color(rescanPopupPanel, lv_obj_get_style_border_color(reference, LV_PART_MAIN), LV_PART_MAIN);
        lv_obj_set_style_radius(rescanPopupPanel, lv_obj_get_style_radius(reference, LV_PART_MAIN), LV_PART_MAIN);
        lv_obj_set_style_pad_all(rescanPopupPanel, 10, LV_PART_MAIN);
        lv_obj_set_size(rescanPopupPanel, 236, 156);
        lv_obj_set_scrollable(rescanPopupPanel, false);
        lv_obj_center(rescanPopupPanel);
        lv_label_set_text(lv_label_create(rescanPopupPanel), "M10 reset");
        rescanPopupLabel = lv_label_create(rescanPopupPanel);
        lv_obj_set_width(rescanPopupLabel, 212);
        lv_label_set_long_mode(rescanPopupLabel, LV_LABEL_LONG_WRAP);
        lv_obj_align(rescanPopupLabel, LV_ALIGN_TOP_MID, 0, 26);

        rescanClosing = false;
        for (auto *input = lv_indev_get_next(nullptr); input; input = lv_indev_get_next(input)) {
            const auto type = lv_indev_get_type(input);
            if (type == LV_INDEV_TYPE_KEYPAD || type == LV_INDEV_TYPE_ENCODER) {
                lv_group_t *currentGroup = lv_indev_get_group(input);
                defocusGroup(currentGroup);
                recordPreviousGroup(rescanPopupPreviousGroups, input, currentGroup);
                lv_indev_set_group(input, rescanPopupGroup);
            }
        }
        lv_obj_add_event_cb(rescanPopup, closeRescanPopupOnEscape, LV_EVENT_KEY, nullptr);
        lv_obj_add_event_cb(rescanPopup, closeRescanPopupOnCancel, LV_EVENT_CANCEL, nullptr);
        lv_obj_add_event_cb(
            rescanPopup,
            [](lv_event_t *) {
                for (const auto &[input, group] : rescanPopupPreviousGroups) {
                    if (lv_indev_get_group(input) == rescanPopupGroup) {
                        lv_indev_set_group(input, group);
                        restoreFocusVisual(group, input);
                    }
                }
                rescanPopupPreviousGroups.clear();
                rescanClosing = false;
                lv_group_delete(rescanPopupGroup);
                rescanPopupGroup = nullptr;
                rescanPopup = nullptr;
                rescanPopupPanel = nullptr;
                rescanPopupLabel = nullptr;
                rescanPopupDone = nullptr;
                rescanPopupConfirm = nullptr;
                rescanPopupCancel = nullptr;
            },
            LV_EVENT_DELETE, nullptr);
    }
}

void showRescanPopup(const char *text, bool searching)
{
    ensureRescanPopup();

    lv_label_set_text(rescanPopupLabel, text);
    deleteRescanPopupButton(rescanPopupConfirm);
    deleteRescanPopupButton(rescanPopupCancel);
    addRescanPopupButton(searching ? "Close" : "Done");
}

void updateRescanButton()
{
    if (!qzssRescanButton)
        return;

    if (rescanInProgress)
        lv_obj_add_state(qzssRescanButton, LV_STATE_DISABLED);
    else
        lv_obj_clear_state(qzssRescanButton, LV_STATE_DISABLED);
    if (qzssRescanButtonLabel)
        lv_label_set_text(qzssRescanButtonLabel, "Go");
}

void updateRescanStatus()
{
    if (!rescanInProgress || !qzssSettingsUiCallbacks.readM10ResetStatus)
        return;

    uint32_t detectedBaud = 0;
    auto status = qzssSettingsUiCallbacks.readM10ResetStatus(qzssSettingsUiCallbacks.context, &detectedBaud);
    if (status == QzssM10ResetUiStatus::Searching) {
        constexpr uint32_t resetUiTimeoutMs = 25000;
        if (lv_tick_elaps(rescanStartedAt) < resetUiTimeoutMs)
            return;
        status = QzssM10ResetUiStatus::TimedOut;
    }

    rescanInProgress = false;
    updateRescanButton();
    if (!rescanPopup || rescanClosing)
        return;

    if (status == QzssM10ResetUiStatus::Complete) {
        showRescanPopup("", false);
        lv_label_set_text_fmt(rescanPopupLabel, "M10 reset complete at %ld baud", static_cast<long>(detectedBaud));
        return;
    }

    const char *message = "M10 reset unavailable";
    if (status == QzssM10ResetUiStatus::NotFound)
        message = "M10 not found";
    else if (status == QzssM10ResetUiStatus::TimedOut)
        message = "M10 reset timed out";
    else if (status == QzssM10ResetUiStatus::Unavailable)
        message = "GPS unavailable";
    else if (status == QzssM10ResetUiStatus::ResetFailed)
        message = "M10 reset failed";
    showRescanPopup(message, false);
}

void requestM10ResetFromSettings()
{
    const bool requested =
        qzssSettingsUiCallbacks.requestM10Reset && qzssSettingsUiCallbacks.requestM10Reset(qzssSettingsUiCallbacks.context);
    if (requested) {
        rescanInProgress = true;
        rescanStartedAt = lv_tick_get();
        updateRescanButton();
        showRescanPopup("Searching M10 baud rates...", true);
        return;
    }

    uint32_t detectedBaud = 0;
    const auto status = qzssSettingsUiCallbacks.readM10ResetStatus
                            ? qzssSettingsUiCallbacks.readM10ResetStatus(qzssSettingsUiCallbacks.context, &detectedBaud)
                            : QzssM10ResetUiStatus::Unavailable;
    showRescanPopup(status == QzssM10ResetUiStatus::Unavailable ? "GPS unavailable" : "M10 reset unavailable", false);
}

void showM10ResetConfirmation()
{
    ensureRescanPopup();
    lv_label_set_text(rescanPopupLabel, "Clear M10 settings and GNSS backup data? First fix may take longer.");
    deleteRescanPopupButton(rescanPopupDone);
    deleteRescanPopupButton(rescanPopupConfirm);
    deleteRescanPopupButton(rescanPopupCancel);

    lv_obj_t *buttonParent = rescanPopupPanel ? rescanPopupPanel : rescanPopup;
    rescanPopupConfirm = lv_button_create(buttonParent);
    lv_obj_remove_flag(rescanPopupConfirm, LV_OBJ_FLAG_SCROLLABLE);
    addQzssActionButtonStyle(rescanPopupConfirm);
    lv_obj_set_size(rescanPopupConfirm, 84, 28);
    lv_obj_align(rescanPopupConfirm, LV_ALIGN_BOTTOM_MID, -48, rescanPopupPanel ? 0 : -8);
    auto *resetLabel = lv_label_create(rescanPopupConfirm);
    lv_label_set_text(resetLabel, "Reset");
    lv_obj_center(resetLabel);
    lv_group_add_obj(rescanPopupGroup, rescanPopupConfirm);
    lv_obj_add_event_cb(rescanPopupConfirm, closeRescanPopupOnEscape, LV_EVENT_KEY, nullptr);
    lv_obj_add_event_cb(rescanPopupConfirm, closeRescanPopupOnCancel, LV_EVENT_CANCEL, nullptr);
    lv_obj_add_event_cb(
        rescanPopupConfirm,
        [](lv_event_t *) {
            deleteRescanPopupButton(rescanPopupConfirm);
            deleteRescanPopupButton(rescanPopupCancel);
            requestM10ResetFromSettings();
        },
        LV_EVENT_CLICKED, nullptr);

    rescanPopupCancel = lv_button_create(buttonParent);
    lv_obj_remove_flag(rescanPopupCancel, LV_OBJ_FLAG_SCROLLABLE);
    addQzssActionButtonStyle(rescanPopupCancel);
    lv_obj_set_size(rescanPopupCancel, 84, 28);
    lv_obj_align(rescanPopupCancel, LV_ALIGN_BOTTOM_MID, 48, rescanPopupPanel ? 0 : -8);
    auto *cancelLabel = lv_label_create(rescanPopupCancel);
    lv_label_set_text(cancelLabel, "Cancel");
    lv_obj_center(cancelLabel);
    lv_group_add_obj(rescanPopupGroup, rescanPopupCancel);
    lv_obj_add_event_cb(rescanPopupCancel, closeRescanPopupOnEscape, LV_EVENT_KEY, nullptr);
    lv_obj_add_event_cb(rescanPopupCancel, closeRescanPopupOnCancel, LV_EVENT_CANCEL, nullptr);
    lv_obj_add_event_cb(rescanPopupCancel, closeRescanPopupOnCancel, LV_EVENT_CLICKED, nullptr);
    lv_group_focus_obj(rescanPopupConfirm);
}
#endif

void closeQzssDialog()
{
    if (qzssDialog && !qzssClosing) {
        qzssClosing = true;
        lv_obj_add_flag(qzssDialog, LV_OBJ_FLAG_HIDDEN);
        lv_obj_delete_async(qzssDialog);
    }
}

void closeQzssOnEscape(lv_event_t *event)
{
    if (lv_event_get_key(event) == LV_KEY_ESC)
        closeQzssDialog();
}

void closeQzssOnCancel(lv_event_t *)
{
    closeQzssDialog();
}

void addQzssSwitch(lv_obj_t *panel, const char *text, bool initialValue, bool *pendingValue)
{
    panel = lv_obj_create(panel);
    lv_obj_remove_style_all(panel);
    lv_obj_set_scrollable(panel, false);
    lv_obj_set_clickable(panel, false);
    lv_obj_set_size(panel, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    auto *label = lv_label_create(panel);
    lv_label_set_text(label, text);

    auto *toggle = lv_switch_create(panel);
#if defined(T_LORA_PAGER)
    lv_obj_set_size(toggle, 50, 22);
#else
    lv_obj_set_size(toggle, 50, 25);
#endif
    applyQzssSwitchStyle(toggle);
#if defined(T_LORA_PAGER)
    applyPagerQzssFocus(toggle);
#endif
    *pendingValue = initialValue;
    lv_obj_set_state(toggle, LV_STATE_CHECKED, *pendingValue);
    lv_obj_add_flag(toggle, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_remove_flag(toggle, LV_OBJ_FLAG_SCROLLABLE);
    lv_group_add_obj(qzssGroup, toggle);
    lv_obj_add_event_cb(toggle, closeQzssOnEscape, LV_EVENT_KEY, nullptr);
    lv_obj_add_event_cb(toggle, closeQzssOnCancel, LV_EVENT_CANCEL, nullptr);
    lv_obj_add_event_cb(
        toggle,
        [](lv_event_t *event) {
            auto *target = lv_event_get_target_obj(event);
            auto *pending = static_cast<bool *>(lv_event_get_user_data(event));
            if (pending)
                *pending = lv_obj_has_state(target, LV_STATE_CHECKED);
        },
        LV_EVENT_VALUE_CHANGED, pendingValue);
}

void openQzssSettings(lv_event_t *event)
{
    lv_event_stop_processing(event);
    if (qzssDialog)
        return;

    qzssClosing = false;
    const auto currentSettings =
        qzssSettingsUiCallbacks.read ? qzssSettingsUiCallbacks.read(qzssSettingsUiCallbacks.context) : QzssSettingsUiState{};
    qzssPendingSettings = currentSettings;
    qzssGroup = lv_group_create();
    qzssDialog = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(qzssDialog);
    lv_obj_set_size(qzssDialog, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(qzssDialog, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(qzssDialog, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_scrollable(qzssDialog, false);

    auto *panel = lv_obj_create(qzssDialog);
    add_style_settings_panel_style(panel);
    auto *reference = objects.settings_screen_lock_panel;
    lv_obj_set_style_border_width(panel, lv_obj_get_style_border_width(reference, LV_PART_MAIN), LV_PART_MAIN);
    lv_obj_set_style_border_color(panel, lv_obj_get_style_border_color(reference, LV_PART_MAIN), LV_PART_MAIN);
    lv_obj_set_style_radius(panel, lv_obj_get_style_radius(reference, LV_PART_MAIN), LV_PART_MAIN);
#if defined(T_DECK)
    lv_obj_set_width(panel, lv_obj_get_style_width(reference, LV_PART_MAIN));
#else
    lv_obj_set_width(panel, 228);
#endif
    lv_obj_set_height(panel, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(panel, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(panel, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_left(panel, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_right(panel, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_row(panel, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollable(panel, false);
    lv_obj_center(panel);
    lv_label_set_text(lv_label_create(panel), "QZSS");
    addQzssSwitch(panel, "L1S Reception", currentSettings.receptionEnabled, &qzssPendingSettings.receptionEnabled);
    addQzssSwitch(panel, "LoRa Forwarding", currentSettings.forwardingEnabled, &qzssPendingSettings.forwardingEnabled);
    addQzssSwitch(panel, "Wake on Message", currentSettings.wakeOnMessageEnabled, &qzssPendingSettings.wakeOnMessageEnabled);
    addQzssSwitch(panel, "Compact Display", currentSettings.compactDisplayEnabled, &qzssPendingSettings.compactDisplayEnabled);

#if defined(T_DECK) || defined(T_LORA_PAGER)
    auto *resetRow = lv_obj_create(panel);
    lv_obj_remove_style_all(resetRow);
    lv_obj_set_scrollable(resetRow, false);
    lv_obj_set_clickable(resetRow, false);
    lv_obj_set_size(resetRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(resetRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(resetRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_label_set_text(lv_label_create(resetRow), "Reset M10");
    qzssRescanButton = lv_button_create(resetRow);
    lv_obj_remove_flag(qzssRescanButton, LV_OBJ_FLAG_SCROLLABLE);
#if defined(T_LORA_PAGER)
    addQzssActionButtonStyle(qzssRescanButton);
    lv_obj_set_size(qzssRescanButton, 50, 22);
    lv_obj_set_style_pad_top(qzssRescanButton, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(qzssRescanButton, 0, LV_PART_MAIN);
#else
    lv_obj_set_size(qzssRescanButton, LV_SIZE_CONTENT, 22);
#endif
    lv_obj_set_style_shadow_width(qzssRescanButton, 0, LV_PART_MAIN);
    qzssRescanButtonLabel = lv_label_create(qzssRescanButton);
    updateRescanButton();
    lv_obj_center(qzssRescanButtonLabel);
    lv_group_add_obj(qzssGroup, qzssRescanButton);
    lv_obj_add_event_cb(qzssRescanButton, closeQzssOnEscape, LV_EVENT_KEY, nullptr);
    lv_obj_add_event_cb(qzssRescanButton, closeQzssOnCancel, LV_EVENT_CANCEL, nullptr);
    lv_obj_add_event_cb(qzssRescanButton, [](lv_event_t *) { showM10ResetConfirmation(); }, LV_EVENT_CLICKED, nullptr);
#endif

    auto *buttonParent = lv_obj_create(panel);
    lv_obj_remove_style_all(buttonParent);
    lv_obj_set_scrollable(buttonParent, false);
    lv_obj_set_clickable(buttonParent, false);
    lv_obj_set_size(buttonParent, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(buttonParent, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(buttonParent, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
#if defined(T_LORA_PAGER)
    lv_obj_set_style_pad_column(buttonParent, 4, LV_PART_MAIN);
#else
    lv_obj_set_style_pad_column(buttonParent, 8, LV_PART_MAIN);
#endif

    auto *ok = lv_button_create(buttonParent);
    lv_obj_remove_flag(ok, LV_OBJ_FLAG_SCROLLABLE);
#if !defined(T_DECK)
    addQzssActionButtonStyle(ok);
#endif
    lv_obj_set_style_shadow_width(ok, 0, LV_PART_MAIN);
#if defined(T_LORA_PAGER)
    lv_obj_set_size(ok, LV_SIZE_CONTENT, 22);
    lv_obj_set_style_pad_top(ok, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(ok, 0, LV_PART_MAIN);
#elif defined(T_DECK)
    lv_obj_set_size(ok, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
#else
    lv_obj_set_size(ok, 80, 28);
#endif
    auto *okLabel = lv_label_create(ok);
    lv_label_set_text(okLabel, "OK");
    lv_obj_center(okLabel);
    lv_group_add_obj(qzssGroup, ok);
    lv_obj_add_event_cb(ok, closeQzssOnEscape, LV_EVENT_KEY, nullptr);
    lv_obj_add_event_cb(ok, closeQzssOnCancel, LV_EVENT_CANCEL, nullptr);
    lv_obj_add_event_cb(
        ok,
        [](lv_event_t *) {
            if (!qzssSettingsUiCallbacks.save ||
                !qzssSettingsUiCallbacks.save(qzssSettingsUiCallbacks.context, qzssPendingSettings))
                ILOG_WARN("Failed to save one or more QZSS settings");
            updateQzssSettingsLabel();
            refreshQzssStatus();
            closeQzssDialog();
        },
        LV_EVENT_CLICKED, nullptr);

    auto *cancel = lv_button_create(buttonParent);
    lv_obj_remove_flag(cancel, LV_OBJ_FLAG_SCROLLABLE);
#if !defined(T_DECK)
    addQzssActionButtonStyle(cancel);
#endif
    lv_obj_set_style_shadow_width(cancel, 0, LV_PART_MAIN);
#if defined(T_LORA_PAGER)
    lv_obj_set_size(cancel, LV_SIZE_CONTENT, 22);
    lv_obj_set_style_pad_top(cancel, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(cancel, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_left(cancel, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_right(cancel, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
#elif defined(T_DECK)
    lv_obj_set_size(cancel, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
#else
    lv_obj_set_size(cancel, 80, 28);
#endif
    auto *cancelLabel = lv_label_create(cancel);
    lv_label_set_text(cancelLabel, "Cancel");
    lv_obj_center(cancelLabel);
    lv_group_add_obj(qzssGroup, cancel);
    lv_obj_add_event_cb(cancel, closeQzssOnEscape, LV_EVENT_KEY, nullptr);
    lv_obj_add_event_cb(cancel, closeQzssOnCancel, LV_EVENT_CANCEL, nullptr);
    lv_obj_add_event_cb(cancel, closeQzssOnCancel, LV_EVENT_CLICKED, nullptr);

#if defined(T_DECK)
    auto *referenceButton = objects.obj13__ok_button_w;
    for (auto *button : {qzssRescanButton, ok, cancel}) {
        lv_obj_set_size(button, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_left(button, 8, LV_PART_MAIN);
        lv_obj_set_style_pad_right(button, 8, LV_PART_MAIN);
        lv_obj_set_style_bg_color(button, lv_obj_get_style_bg_color(referenceButton, LV_PART_MAIN), LV_PART_MAIN);
        lv_obj_set_style_radius(button, lv_obj_get_style_radius(referenceButton, LV_PART_MAIN), LV_PART_MAIN);
        lv_obj_set_style_clip_corner(button, true, LV_PART_MAIN);
    }
#endif

    lv_indev_t *primaryIndev = nullptr;
    for (auto *input = lv_indev_get_next(nullptr); input; input = lv_indev_get_next(input)) {
        const auto type = lv_indev_get_type(input);
        if (type == LV_INDEV_TYPE_KEYPAD || type == LV_INDEV_TYPE_ENCODER) {
            if (!primaryIndev || type == LV_INDEV_TYPE_KEYPAD)
                primaryIndev = input;
            lv_group_t *currentGroup = lv_indev_get_group(input);
            defocusGroup(currentGroup);
            recordPreviousGroup(qzssPreviousGroups, input, currentGroup);
            lv_indev_set_group(input, qzssGroup);
        }
    }
    restoreFocusVisual(qzssGroup, primaryIndev);
    lv_obj_add_event_cb(
        qzssDialog,
        [](lv_event_t *) {
            for (const auto &[input, group] : qzssPreviousGroups) {
                if (lv_indev_get_group(input) == qzssGroup) {
                    lv_indev_set_group(input, group);
                    restoreFocusVisual(group, input);
                }
            }
            qzssPreviousGroups.clear();
            qzssClosing = false;
#if defined(T_DECK) || defined(T_LORA_PAGER)
            qzssRescanButton = nullptr;
            qzssRescanButtonLabel = nullptr;
#endif
            lv_group_delete(qzssGroup);
            qzssGroup = nullptr;
            qzssDialog = nullptr;
        },
        LV_EVENT_DELETE, nullptr);
}

void addQzssSettings(const QzssSettingsUiCallbacks &callbacks)
{
    qzssSettingsUiCallbacks = callbacks;
    if (!callbacks.read || !callbacks.save)
        return;
    static bool added = false;
    if (added || !objects.basic_settings_reset_button || !objects.home_location_button || !objects.settings_screen_lock_panel)
        return;
    auto *reset = objects.basic_settings_reset_button;
    auto *group = lv_obj_get_group(reset);
    if (!group)
        return;
#if defined(T_DECK)
    // Keep the bottom action row close to the timezone picker.
    lv_obj_set_height(objects.settings_timezone, 160);
#endif
    added = true;

    auto *button = lv_button_create(lv_obj_get_parent(reset));
    lv_obj_remove_flag(button, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(button, 0, 0);
    lv_obj_set_size(button, LV_PCT(95), 30);
    lv_obj_set_event_bubble(button, true);
    lv_obj_set_scroll_on_focus(button, true);
    lv_obj_set_scroll_with_arrow(button, false);
    add_style_settings_button_style(button);
    lv_obj_set_style_align(button, LV_ALIGN_TOP_MID, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x4db270), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(button, lv_color_hex(0x015114), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_move_to_index(button, lv_obj_get_index(reset));

    auto *focused = lv_group_get_focused(group);
    lv_group_add_obj(group, button);
    for (uint32_t i = lv_group_get_obj_count(group) - 1; i > 0; --i) {
        auto *previous = lv_group_get_obj_by_index(group, i - 1);
        lv_group_swap_obj(button, previous);
        if (previous == reset)
            break;
    }
    if (focused)
        lv_group_focus_obj(focused);

    qzssSettingsLabel = lv_label_create(button);
    updateQzssSettingsLabel();
    lv_obj_set_width(qzssSettingsLabel, LV_PCT(100));
    lv_label_set_long_mode(qzssSettingsLabel, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(qzssSettingsLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(qzssSettingsLabel);
    lv_obj_add_event_cb(button, openQzssSettings, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(objects.home_location_button, openQzssSettings,
                        static_cast<lv_event_code_t>(LV_EVENT_SHORT_CLICKED | LV_EVENT_PREPROCESS), nullptr);
}

lv_obj_t *muiM10QzssLabel = nullptr;

void muiQzssStatusTimer(lv_timer_t *)
{
    refreshQzssStatus();
}
} // namespace

void refreshQzssStatus()
{
    if (!muiM10QzssLabel)
        return;

#if defined(MESHTASTIC_DEVICE_UI_HIDE_QZSS_DCR_LABEL)
    constexpr char dcrLabel[] = "";
#else
    constexpr char dcrLabel[] = "DCR:";
#endif
    const auto reception = qzssSettingsUiCallbacks.readReceptionStatus
                               ? qzssSettingsUiCallbacks.readReceptionStatus(qzssSettingsUiCallbacks.context)
                               : QzssReceptionUiState{};
    const auto settings =
        qzssSettingsUiCallbacks.read ? qzssSettingsUiCallbacks.read(qzssSettingsUiCallbacks.context) : QzssSettingsUiState{};

    char status[96];
    std::snprintf(status, sizeof(status), "#808080 M10:NONE QZSS:-- %s--#", dcrLabel);
    if (reception.m10Detected) {
        const bool enabled = settings.receptionEnabled;
        const bool hasReport = enabled && reception.hasSatelliteReport;

        const char *qzssColor = "808080";
        const char *dcrColor = "808080";
        char qzssStatus[16] = "QZSS:--";
        char dcrStatus[32];
        std::snprintf(dcrStatus, sizeof(dcrStatus), "%s--", dcrLabel);
        if (enabled) {
            if (!hasReport) {
                qzssColor = "FFAB00";
                std::snprintf(qzssStatus, sizeof(qzssStatus), "QZSS:WAIT");
            } else if (reception.satelliteCount == 0) {
                qzssColor = "FFAB00";
                std::snprintf(qzssStatus, sizeof(qzssStatus), "QZSS:0");
            } else {
                qzssColor = "00C853";
                std::snprintf(qzssStatus, sizeof(qzssStatus), "QZSS:%u", static_cast<unsigned>(reception.satelliteCount));
            }

            if (reception.hasCapturedSatellite) {
                dcrColor = "00C853";
                std::snprintf(dcrStatus, sizeof(dcrStatus), "%sRX Q%u %us", dcrLabel,
                              static_cast<unsigned>(reception.capturedSatelliteId),
                              static_cast<unsigned>(reception.capturedAgeSeconds));
            } else {
                dcrColor = "FFAB00";
                std::snprintf(dcrStatus, sizeof(dcrStatus), "%sWAIT", dcrLabel);
            }
        } else {
            std::snprintf(dcrStatus, sizeof(dcrStatus), "%sOFF", dcrLabel);
        }

        std::snprintf(status, sizeof(status), "#00C853 M10:OK# #%s %s# #%s %s#", qzssColor, qzssStatus, dcrColor, dcrStatus);
    }

    if (std::strcmp(lv_label_get_text(muiM10QzssLabel), status) != 0)
        lv_label_set_text(muiM10QzssLabel, status);

    lv_obj_t *gpsLabel = objects.home_location_label;
    lv_obj_t *gpsParent = lv_obj_get_parent(gpsLabel);
    const int32_t width = lv_obj_get_content_width(gpsParent) - lv_obj_get_x(gpsLabel);
    if (width > 0 && lv_obj_get_style_width(muiM10QzssLabel, LV_PART_MAIN) != width)
        lv_obj_set_width(muiM10QzssLabel, width);

    const lv_font_t *gpsFont = lv_obj_get_style_text_font(gpsLabel, LV_PART_MAIN);
    const lv_coord_t gpsLineSpacing = lv_font_get_line_height(gpsFont) + lv_obj_get_style_text_line_space(gpsLabel, LV_PART_MAIN);
#if defined(T_LORA_PAGER) || defined(T_DECK)
    const lv_font_t *statusFont = lv_obj_get_style_text_font(muiM10QzssLabel, LV_PART_MAIN);
    const lv_coord_t statusLineHeight = lv_font_get_line_height(statusFont);
    const lv_coord_t statusBlockOffset = -(statusLineHeight / 2);
    if (lv_obj_get_style_translate_y(gpsLabel, LV_PART_MAIN) != statusBlockOffset)
        lv_obj_set_style_translate_y(gpsLabel, statusBlockOffset, LV_PART_MAIN | LV_STATE_DEFAULT);
#endif
    lv_area_t gpsTextArea;
    lv_area_t statusArea;
    lv_obj_get_content_coords(gpsLabel, &gpsTextArea);
    lv_obj_get_coords(muiM10QzssLabel, &statusArea);
    if (statusArea.x1 != gpsTextArea.x1 || statusArea.y1 != gpsTextArea.y1 + gpsLineSpacing)
        lv_obj_align_to(muiM10QzssLabel, gpsLabel, LV_ALIGN_TOP_LEFT, 0, gpsLineSpacing);
}

void serviceQzssSettings(const QzssSettingsUiCallbacks &callbacks)
{
    addQzssSettings(callbacks);
#if defined(T_DECK) || defined(T_LORA_PAGER)
    updateRescanStatus();
#endif
    syncQzssModalFocus();
}

void createQzssStatus(lv_display_t *display)
{
    muiM10QzssLabel = lv_label_create(lv_obj_get_parent(objects.home_location_label));
    lv_obj_add_flag(muiM10QzssLabel, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_size(muiM10QzssLabel, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    const uint32_t screenWidth = display ? lv_display_get_horizontal_resolution(display) : 0;
    const lv_font_t *qzssFont = (screenWidth > 0 && screenWidth <= 320)
                                    ? &ui_font_montserrat_12
                                    : lv_obj_get_style_text_font(objects.home_location_label, LV_PART_MAIN);
    lv_obj_set_style_text_font(muiM10QzssLabel, qzssFont, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(muiM10QzssLabel, lv_obj_get_style_bg_color(objects.home_location_label, LV_PART_MAIN),
                              LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(muiM10QzssLabel, lv_obj_get_style_bg_opa(objects.home_location_label, LV_PART_MAIN),
                            LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_line_space(muiM10QzssLabel, lv_obj_get_style_text_line_space(objects.home_location_label, LV_PART_MAIN),
                                     LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_align(muiM10QzssLabel, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_recolor(muiM10QzssLabel, true);
    lv_label_set_long_mode(muiM10QzssLabel, LV_LABEL_LONG_CLIP);
}

void startQzssStatus()
{
    lv_obj_update_layout(objects.home_location_label);
    refreshQzssStatus();
    lv_timer_create(muiQzssStatusTimer, 1000, nullptr);
}
#endif
#endif
