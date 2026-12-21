#include "graphics/DeviceGUI.h"
#include "graphics/driver/DisplayDriver.h"
#include "graphics/driver/DisplayDriverConfig.h"
#include "input/I2CKeyboardScanner.h"
#include "input/InputDriver.h"

#include "input/I2CKeyboardInputDriver.h"
static I2CKeyboardInputDriver *keyboardDriver = nullptr;

#if LV_USE_LIBINPUT
#include "input/LinuxInputDriver.h"
static LinuxInputDriver *linuxInputDriver = nullptr;
#else
#if defined(INPUTDRIVER_ENCODER_TYPE)
#include "input/EncoderInputDriver.h"
static EncoderInputDriver *encoderDriver = nullptr;
#endif
#if defined(INPUTDRIVER_MATRIX_TYPE)
#include "input/KeyMatrixInputDriver.h"
static KeyMatrixInputDriver *keyMatrixDriver = nullptr;
#endif
#if defined(INPUTDRIVER_BUTTON_TYPE)
#include "input/ButtonInputDriver.h"
static ButtonInputDriver *buttonDriver = nullptr;
#endif
#if defined(INPUTDRIVER_DIRECTIONALPAD_TYPE)
#include "input/DirectionalPadInputDriver.h"
static DirectionalPadInputDriver *padDriver = nullptr;
#endif
#endif
#include "lvgl.h"
#include "ui.h"
#if defined(INPUTDRIVER_ROTARY_TYPE)
#include "RotaryEncoder.h"
#include <Arduino.h>
#include <algorithm>
#include <climits>

extern bool pagerFunctionModifierActive;
extern void pagerClearFunctionModifier();
static lv_obj_t *pagerActiveMenuButton = nullptr;

void pagerSetActiveMenuButton(lv_obj_t *button)
{
    pagerActiveMenuButton = button;
}

static int pagerMenuButtonIndex(lv_obj_t *obj)
{
    if (!obj)
        return -1;
    if (obj == objects.home_button)
        return 0;
    if (obj == objects.nodes_button)
        return 1;
    if (obj == objects.groups_button)
        return 2;
    if (obj == objects.messages_button)
        return 3;
    if (obj == objects.map_button)
        return 4;
    if (obj == objects.settings_button)
        return 5;
    return -1;
}

static lv_obj_t *pagerNodeButtonInRow(lv_group_t *group, lv_obj_t *row)
{
    if (!row || lv_obj_get_parent(row) != objects.nodes_panel)
        return nullptr;
    for (lv_obj_t *parent = row; parent; parent = lv_obj_get_parent(parent)) {
        if (lv_obj_is_hidden(parent))
            return nullptr;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(row); ++i) {
        lv_obj_t *child = lv_obj_get_child(row, i);
        if (lv_obj_check_type(child, &lv_button_class) && lv_obj_get_group(child) == group &&
            !(lv_obj_get_state(child) & LV_STATE_DISABLED))
            return child;
    }
    return nullptr;
}

static bool pagerMoveNodeFocus(lv_group_t *group, int16_t diff)
{
    if (!group || !diff)
        return false;
    lv_obj_t *focused = lv_group_get_focused(group);
    lv_obj_t *focusedRow = focused ? lv_obj_get_parent(focused) : nullptr;
    if (pagerNodeButtonInRow(group, focusedRow) != focused)
        return false;

    while (diff > 0) {
        lv_group_focus_next(group);
        --diff;
    }
    while (diff < 0) {
        lv_group_focus_prev(group);
        ++diff;
    }
    return true;
}

static lv_obj_t *pagerMapFocusButtonAt(int index)
{
    switch (index) {
    case 0:
        return objects.gps_lock_button;
    case 1:
        return objects.zoom_in_button;
    case 2:
        return objects.zoom_out_button;
    case 3:
        return objects.arrow_up_button;
    case 4:
        return objects.arrow_left_button;
    case 5:
        return objects.nav_button;
    case 6:
        return objects.arrow_right_button;
    case 7:
        return objects.arrow_down_button;
    default:
        return nullptr;
    }
}

static int pagerMapFocusButtonIndex(lv_obj_t *obj)
{
    for (int i = 0; i < 8; ++i) {
        if (pagerMapFocusButtonAt(i) == obj)
            return i;
    }
    return -1;
}

static bool pagerMapFocusButtonAvailable(lv_group_t *group, lv_obj_t *button)
{
    if (!button || lv_obj_get_group(button) != group || (lv_obj_get_state(button) & LV_STATE_DISABLED))
        return false;
    for (lv_obj_t *parent = button; parent; parent = lv_obj_get_parent(parent)) {
        if (lv_obj_is_hidden(parent))
            return false;
    }
    return true;
}

static bool pagerMoveMapFocus(lv_group_t *group, int16_t diff)
{
    lv_obj_t *focused = group ? lv_group_get_focused(group) : nullptr;
    if (pagerMapFocusButtonIndex(focused) < 0)
        return false;

    int count = 0;
    int current = -1;
    for (int i = 0; i < 8; ++i) {
        lv_obj_t *button = pagerMapFocusButtonAt(i);
        if (!pagerMapFocusButtonAvailable(group, button))
            continue;
        if (button == focused)
            current = count;
        ++count;
    }
    if (count == 0)
        return false;
    if (current < 0)
        current = diff > 0 ? -1 : 0;

    int targetIndex = (current + diff % count + count) % count;
    for (int i = 0; i < 8; ++i) {
        lv_obj_t *button = pagerMapFocusButtonAt(i);
        if (!pagerMapFocusButtonAvailable(group, button))
            continue;
        if (targetIndex-- == 0) {
            lv_group_focus_obj(button);
            break;
        }
    }
    return true;
}

static lv_obj_t *pagerMenuButtonAt(int index)
{
    switch (index) {
    case 0:
        return objects.home_button;
    case 1:
        return objects.nodes_button;
    case 2:
        return objects.groups_button;
    case 3:
        return objects.messages_button;
    case 4:
        return objects.map_button;
    case 5:
        return objects.settings_button;
    default:
        return nullptr;
    }
}

static bool pagerMenuButtonAvailable(lv_obj_t *button)
{
    return button && !lv_obj_is_hidden(button) && !lv_obj_has_state(button, LV_STATE_DISABLED);
}

static bool pagerFocusTargetAvailable(lv_obj_t *obj)
{
    if (!obj || obj == objects.home_container)
        return false;

    bool inScrollablePanel = false;
    for (lv_obj_t *child = obj; child; child = lv_obj_get_parent(child)) {
        if (lv_obj_is_hidden(child))
            return false;
        if (child != obj && lv_obj_is_scrollable(child))
            inScrollablePanel = true;

        lv_obj_t *parent = lv_obj_get_parent(child);
        lv_obj_t *grandparent = parent ? lv_obj_get_parent(parent) : nullptr;
        if (grandparent && lv_obj_check_type(grandparent, &lv_tabview_class)) {
            const uint32_t activeTabIndex = lv_tabview_get_tab_active(grandparent);
            if (parent == lv_tabview_get_tab_bar(grandparent)) {
                lv_obj_t *activeTabButton = lv_obj_get_child_by_type(parent, activeTabIndex, &lv_button_class);
                if (child == activeTabButton)
                    return false;
            } else if (parent == lv_tabview_get_content(grandparent)) {
                if (lv_obj_get_index(child) != static_cast<int32_t>(activeTabIndex))
                    return false;
            }
        }
    }
    return lv_obj_is_visible(obj) || (lv_obj_get_screen(obj) == lv_screen_active() && inScrollablePanel);
}

static void pagerFocusContentStep(lv_group_t *group, int direction)
{
    const uint32_t count = lv_group_get_obj_count(group);
    if (!count)
        return;

    int current = -1;
    lv_obj_t *focused = lv_group_get_focused(group);
    for (uint32_t i = 0; i < count; ++i) {
        if (lv_group_get_obj_by_index(group, i) == focused) {
            current = static_cast<int>(i);
            break;
        }
    }
    if (current < 0)
        current = direction > 0 ? -1 : 0;

    for (uint32_t step = 1; step <= count; ++step) {
        int index = current + direction * static_cast<int>(step);
        if (lv_group_get_wrap(group)) {
            index %= static_cast<int>(count);
            if (index < 0)
                index += static_cast<int>(count);
        } else if (index < 0 || index >= static_cast<int>(count)) {
            break;
        }
        lv_obj_t *candidate = lv_group_get_obj_by_index(group, static_cast<uint32_t>(index));
        if (!candidate || (lv_obj_get_state(candidate) & LV_STATE_DISABLED) || pagerMenuButtonIndex(candidate) >= 0 ||
            !pagerFocusTargetAvailable(candidate))
            continue;
        lv_group_focus_obj(candidate);
        return;
    }
}

static void pagerFocusMenuStep(lv_group_t *group, int direction)
{
    int index = pagerMenuButtonIndex(lv_group_get_focused(group));
    if (index < 0)
        index = pagerMenuButtonIndex(pagerActiveMenuButton);
    if (index < 0)
        index = 0;

    for (int i = 0; i < 6; ++i) {
        index = (index + direction + 6) % 6;
        lv_obj_t *button = pagerMenuButtonAt(index);
        if (pagerMenuButtonAvailable(button)) {
            lv_group_focus_obj(button);
            return;
        }
    }
}

static lv_obj_t *pagerVisibleChatContainer()
{
    if (lv_screen_active() != objects.main_screen || !objects.messages_panel || lv_obj_is_hidden(objects.messages_panel) ||
        (objects.quick_chat_tab_view && !lv_obj_is_hidden(objects.quick_chat_tab_view)) ||
        (objects.keyboard && !lv_obj_is_hidden(objects.keyboard)))
        return nullptr;

    for (uint32_t i = 0; i < lv_obj_get_child_count(objects.messages_panel); ++i) {
        lv_obj_t *child = lv_obj_get_child(objects.messages_panel, i);
        if (!child || child == objects.message_input_area || child == objects.keyboard_button_0 ||
            child == objects.quick_chat_tab_view)
            continue;
        if (!lv_obj_is_hidden(child) && lv_obj_check_type(child, &lv_obj_class) && lv_obj_is_scrollable(child) &&
            (lv_obj_get_scroll_dir(child) & LV_DIR_VER) != 0)
            return child;
    }
    return nullptr;
}

static lv_obj_t *pagerChatScrollTarget(lv_group_t *group)
{
    lv_obj_t *chat = pagerVisibleChatContainer();
    lv_obj_t *focused = lv_group_get_focused(group);
    for (lv_obj_t *parent = focused; chat && parent && parent != chat; parent = lv_obj_get_parent(parent)) {
        if (lv_obj_get_parent(parent) == chat)
            return chat;
    }
    return nullptr;
}

static bool pagerFocusChatBubbleWithoutScroll(lv_group_t *group, lv_obj_t *label)
{
    if (!group || !label || lv_obj_get_group(label) != group || lv_obj_is_hidden(label))
        return false;
    if (lv_group_get_focused(group) == label)
        return true;

    const bool hadScrollOnFocus = lv_obj_is_scroll_on_focus(label);
    if (hadScrollOnFocus)
        lv_obj_set_scroll_on_focus(label, false);
    lv_group_set_editing(group, false);
    lv_group_focus_obj(label);
    if (hadScrollOnFocus)
        lv_obj_set_scroll_on_focus(label, true);
    return lv_group_get_focused(group) == label;
}

static bool pagerSyncChatScrollFocus(lv_group_t *group, lv_obj_t *chat)
{
    if (!group || !chat)
        return false;

    const uint32_t count = lv_obj_get_child_count(chat);
    if (!count)
        return false;

    lv_obj_update_layout(chat);
    lv_area_t chatArea;
    lv_obj_get_content_coords(chat, &chatArea);
    const int32_t scrollTop = std::max<int32_t>(0, lv_obj_get_scroll_top(chat));
    const int32_t scrollBottom = std::max<int32_t>(0, lv_obj_get_scroll_bottom(chat));
    const int32_t totalScroll = scrollTop + scrollBottom;
    const int32_t anchorY =
        totalScroll > 0
            ? chatArea.y1 + static_cast<int32_t>((static_cast<int64_t>(chatArea.y2 - chatArea.y1) * scrollTop) / totalScroll)
            : chatArea.y2;

    lv_obj_t *bestLabel = nullptr;
    int32_t bestDistance = INT32_MAX;
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *bubble = lv_obj_get_child(chat, i);
        lv_obj_t *label = bubble && lv_obj_get_child_count(bubble) ? lv_obj_get_child(bubble, 0) : nullptr;
        if (!label || lv_obj_get_group(label) != group || lv_obj_is_hidden(label))
            continue;

        lv_area_t labelArea;
        lv_obj_get_coords(label, &labelArea);
        if (labelArea.y2 < chatArea.y1 || labelArea.y1 > chatArea.y2)
            continue;

        int32_t distance = 0;
        if (anchorY < labelArea.y1)
            distance = labelArea.y1 - anchorY;
        else if (anchorY > labelArea.y2)
            distance = anchorY - labelArea.y2;

        if (!bestLabel || distance <= bestDistance) {
            bestLabel = label;
            bestDistance = distance;
        }
    }

    if (bestLabel)
        return pagerFocusChatBubbleWithoutScroll(group, bestLabel);
    return false;
}

static bool pagerFocusLatestChatMessage(lv_group_t *group)
{
    if (lv_group_get_focused(group) != objects.message_input_area)
        return false;

    lv_obj_t *chat = pagerVisibleChatContainer();
    if (!chat)
        return false;
    if (pagerSyncChatScrollFocus(group, chat))
        return true;

    for (uint32_t count = lv_obj_get_child_count(chat); count > 0; --count) {
        lv_obj_t *bubble = lv_obj_get_child(chat, count - 1);
        lv_obj_t *label = bubble && lv_obj_get_child_count(bubble) ? lv_obj_get_child(bubble, 0) : nullptr;
        if (pagerFocusChatBubbleWithoutScroll(group, label))
            return true;
    }
    return false;
}

static bool pagerScrollChat(lv_group_t *group, int16_t diff)
{
    const bool movedFocus = pagerFocusLatestChatMessage(group);
    lv_obj_t *chat = pagerChatScrollTarget(group);
    if (!chat || !diff)
        return movedFocus;

    lv_obj_update_layout(chat);
    if (lv_obj_get_scroll_top(chat) + lv_obj_get_scroll_bottom(chat) <= 0)
        return movedFocus;

    lv_obj_t *label = lv_group_get_focused(group);
    while (label && label != chat && !lv_obj_check_type(label, &lv_label_class))
        label = lv_obj_get_parent(label);
    if ((!label || !lv_obj_check_type(label, &lv_label_class)) && lv_obj_get_child_count(chat)) {
        lv_obj_t *bubble = lv_obj_get_child(chat, 0);
        label = bubble && lv_obj_get_child_count(bubble) ? lv_obj_get_child(bubble, 0) : nullptr;
    }

    int32_t lineHeight = 16;
    if (label) {
        const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
        if (font)
            lineHeight = lv_font_get_line_height(font);
    }
    lv_obj_scroll_by_bounded(chat, 0, -static_cast<int32_t>(diff) * lineHeight, LV_ANIM_OFF);
    pagerSyncChatScrollFocus(group, chat);
    return true;
}

static bool pagerFocusChatInput(lv_group_t *group)
{
    if (!group || !objects.message_input_area || lv_obj_get_group(objects.message_input_area) != group ||
        !pagerChatScrollTarget(group))
        return false;
    lv_group_set_editing(group, false);
    lv_group_focus_obj(objects.message_input_area);
    return lv_group_get_focused(group) == objects.message_input_area;
}

bool pagerHandleBack(lv_indev_t *indev)
{
    lv_group_t *group = indev ? lv_indev_get_group(indev) : nullptr;
    if (!group)
        return false;

    lv_obj_t *focused = lv_group_get_focused(group);
    lv_obj_t *screen = lv_screen_active();
    if (screen == objects.main_screen) {
        if (objects.msg_popup_panel && !lv_obj_is_hidden(objects.msg_popup_panel)) {
            uint32_t escKey = LV_KEY_ESC;
            lv_obj_send_event(objects.main_screen, LV_EVENT_KEY, &escKey);
            return true;
        }
        if (objects.alert_panel && !lv_obj_is_hidden(objects.alert_panel)) {
            uint32_t escKey = LV_KEY_ESC;
            lv_obj_send_event(objects.main_screen, LV_EVENT_KEY, &escKey);
            return true;
        }
        if (objects.msg_restore_panel && !lv_obj_is_hidden(objects.msg_restore_panel)) {
            uint32_t escKey = LV_KEY_ESC;
            lv_obj_send_event(objects.main_screen, LV_EVENT_KEY, &escKey);
            return true;
        }
        if (objects.home_show_qr_panel && !lv_obj_is_hidden(objects.home_show_qr_panel) && objects.home_cancel_qr_button) {
            lv_obj_send_event(objects.home_cancel_qr_button, LV_EVENT_CLICKED, nullptr);
            return true;
        }
        if (objects.settings_modify_channel_qr_panel && !lv_obj_is_hidden(objects.settings_modify_channel_qr_panel) &&
            objects.settings_modify_channel_qr_button) {
            lv_obj_send_event(objects.settings_modify_channel_qr_button, LV_EVENT_CLICKED, nullptr);
            return true;
        }
        if (objects.messages_panel && !lv_obj_is_hidden(objects.messages_panel) && objects.quick_chat_tab_view &&
            !lv_obj_is_hidden(objects.quick_chat_tab_view)) {
            lv_obj_set_hidden(objects.quick_chat_tab_view, true);
            if (objects.message_input_area && lv_obj_get_group(objects.message_input_area) == group)
                lv_group_focus_obj(objects.message_input_area);
            return true;
        }
    }

    lv_obj_t *cancelButtons[] = {
        objects.obj2__cancel_button_w,  objects.obj3__cancel_button_w,  objects.obj4__cancel_button_w,
        objects.obj5__cancel_button_w,  objects.obj6__cancel_button_w,  objects.obj7__cancel_button_w,
        objects.obj8__cancel_button_w,  objects.obj9__cancel_button_w,  objects.obj10__cancel_button_w,
        objects.obj11__cancel_button_w, objects.obj12__cancel_button_w, objects.obj13__cancel_button_w,
        objects.obj14__cancel_button_w, objects.obj15__cancel_button_w, objects.obj16__cancel_button_w,
        objects.obj17__cancel_button_w, objects.obj18__cancel_button_w, objects.obj19__cancel_button_w,
        objects.obj22__cancel_button_w, objects.obj28__cancel_button_w,
    };
    for (lv_obj_t *parent = focused; parent && parent != screen; parent = lv_obj_get_parent(parent)) {
        for (lv_obj_t *button : cancelButtons) {
            for (lv_obj_t *ancestor = button; ancestor && ancestor != screen; ancestor = lv_obj_get_parent(ancestor)) {
                if (lv_obj_is_hidden(ancestor) || lv_obj_has_state(ancestor, LV_STATE_DISABLED))
                    break;
                if (ancestor == parent) {
                    lv_obj_send_event(button, LV_EVENT_CLICKED, nullptr);
                    return true;
                }
            }
        }
    }

    // Let the screen handler restore the menu group and clear panel overlays.
    return false;
}

static bool pagerMoveFocus(lv_group_t *group, int16_t diff)
{
    if (!group || !diff)
        return false;

    lv_obj_t *focused = lv_group_get_focused(group);
    if (focused && lv_obj_check_type(focused, &lv_dropdown_class) && lv_dropdown_is_open(focused))
        return false;

    if (lv_screen_active() == objects.blank_screen)
        return true;

    if (lv_screen_active() == objects.main_screen && objects.msg_popup_panel && !lv_obj_is_hidden(objects.msg_popup_panel))
        return true;

    if (lv_screen_active() == objects.lock_screen && focused == objects.screen_lock_button_matrix) {
        lv_group_set_editing(group, true);
        return false;
    }

    if (pagerMenuButtonIndex(focused) >= 0) {
        lv_group_set_editing(group, false);
        while (diff > 0) {
            pagerFocusMenuStep(group, 1);
            --diff;
        }
        while (diff < 0) {
            pagerFocusMenuStep(group, -1);
            ++diff;
        }
        return true;
    }

    if (pagerScrollChat(group, diff))
        return true;

    lv_obj_t *scrollPanel = nullptr;
    if (lv_screen_active() == objects.main_screen) {
        if (!lv_obj_is_hidden(objects.settings_about_panel))
            scrollPanel = objects.settings_about_panel;
        else if (!lv_obj_is_hidden(objects.tools_statistics_panel))
            scrollPanel = objects.tools_statistics_panel;
        else if (!lv_obj_is_hidden(objects.tools_packet_log_panel))
            scrollPanel = objects.tools_packet_log_panel;
        else if (objects.node_details_panel && !lv_obj_is_hidden(objects.node_details_panel))
            scrollPanel = objects.node_details_panel;
    }
    if (scrollPanel) {
        for (int16_t step = 0; step < abs(diff); ++step)
            lv_obj_scroll_by_bounded(scrollPanel, 0, diff > 0 ? -80 : 80, LV_ANIM_ON);
        return true;
    }

    if (pagerMoveMapFocus(group, diff))
        return true;

    if (pagerMoveNodeFocus(group, diff))
        return true;

    if (lv_group_get_editing(group))
        return false;

    while (diff > 0) {
        pagerFocusContentStep(group, 1);
        --diff;
    }
    while (diff < 0) {
        pagerFocusContentStep(group, -1);
        ++diff;
    }
    return true;
}

class PagerRotaryInputDriver final : public InputDriver
{
  public:
    PagerRotaryInputDriver(DisplayDriver *display)
        : displayDriver(display), rotary(INPUTDRIVER_ROTARY_UP, INPUTDRIVER_ROTARY_DOWN, INPUTDRIVER_ROTARY_BTN)
    {
        rotaryInstance = &rotary;
    }

    void init() override
    {
        encoder = lv_indev_create();
        lv_indev_set_type(encoder, LV_INDEV_TYPE_ENCODER);
        lv_indev_set_read_cb(encoder, encoder_read);
        lv_indev_set_user_data(encoder, this);
        if (!inputGroup) {
            inputGroup = lv_group_create();
            lv_group_set_default(inputGroup);
        }
        lv_indev_set_group(encoder, inputGroup);
        attachInterrupt(INPUTDRIVER_ROTARY_UP, rotary_interrupt, CHANGE);
        attachInterrupt(INPUTDRIVER_ROTARY_DOWN, rotary_interrupt, CHANGE);
    }

  private:
    static void rotary_interrupt()
    {
        portENTER_CRITICAL_ISR(&rotaryLock);
        switch (rotaryInstance->process()) {
        case RotaryEncoder::DIRECTION_CW:
            if (encoderDiff < INT16_MAX)
                encoderDiff++;
            break;
        case RotaryEncoder::DIRECTION_CCW:
            if (encoderDiff > INT16_MIN)
                encoderDiff--;
            break;
        default:
            break;
        }
        portEXIT_CRITICAL_ISR(&rotaryLock);
    }

    static void encoder_read(lv_indev_t *indev, lv_indev_data_t *data)
    {
        const bool buttonPressed = rotaryInstance && rotaryInstance->readButton() == RotaryEncoder::BUTTON_PRESSED;
        const bool blankScreen = lv_screen_active() == objects.blank_screen;
        auto suppressClick = []() {
            suppressEncoderClick = true;
            suppressClickAtMs = lv_tick_get();
        };
        if (blankScreen && buttonPressed)
            suppressClick();
        lv_group_t *group = indev ? lv_indev_get_group(indev) : nullptr;
        if (buttonPressed && !suppressEncoderClick && pagerFunctionModifierActive) {
            pagerClearFunctionModifier();
            if (!pagerHandleBack(indev)) {
                lv_obj_t *target = group ? lv_group_get_focused(group) : nullptr;
                if (target) {
                    lv_group_send_data(group, LV_KEY_ESC);
                    if (lv_group_get_focused(group) == target)
                        lv_obj_send_event(target, LV_EVENT_CANCEL, indev);
                } else if (lv_obj_t *screen = lv_screen_active()) {
                    uint32_t escKey = LV_KEY_ESC;
                    lv_obj_send_event(screen, LV_EVENT_KEY, &escKey);
                }
            }
            suppressClick();
        }
        lv_obj_t *focused = group ? lv_group_get_focused(group) : nullptr;
        if (buttonPressed && !suppressEncoderClick && group && focused && lv_obj_check_type(focused, &lv_textarea_class)) {
            lv_group_set_editing(group, false);
            if (focused == objects.message_input_area && objects.keyboard_button_0 &&
                lv_obj_get_group(objects.keyboard_button_0) == group) {
                lv_group_focus_obj(objects.keyboard_button_0);
            } else {
                lv_group_focus_next(group);
            }
            suppressClick();
        } else if (buttonPressed && !suppressEncoderClick && group && focused && pagerFocusChatInput(group)) {
            suppressClick();
        }

        portENTER_CRITICAL(&rotaryLock);
        const int16_t diff = encoderDiff;
        encoderDiff = 0;
        portEXIT_CRITICAL(&rotaryLock);
        if (blankScreen && (diff || buttonPressed)) {
            auto *driver = static_cast<PagerRotaryInputDriver *>(lv_indev_get_user_data(indev));
            if (driver && driver->displayDriver)
                driver->displayDriver->forceWakeup();
        }
        if (diff || buttonPressed)
            lv_display_trigger_activity(lv_indev_get_display(indev));
        data->key = suppressEncoderClick ? 0 : LV_KEY_ENTER;
        lv_obj_t *focusTarget = group ? lv_group_get_focused(group) : nullptr;
        const bool editingSlider =
            group && lv_group_get_editing(group) && focusTarget && lv_obj_check_type(focusTarget, &lv_slider_class);
        const int16_t effectiveDiff = (buttonPressed || suppressEncoderClick) ? 0 : diff;
        const int16_t adjustedDiff = effectiveDiff == INT16_MIN ? INT16_MAX : -effectiveDiff;
        int32_t encDiff = pagerMoveFocus(group, effectiveDiff) ? 0 : (editingSlider ? adjustedDiff : effectiveDiff);
        if (editingSlider && focusTarget == objects.screen_timeout_slider && lv_slider_get_value(focusTarget) + encDiff > 5) {
            if (encDiff > INT16_MAX / 5)
                encDiff = INT16_MAX / 5;
            else if (encDiff < INT16_MIN / 5)
                encDiff = INT16_MIN / 5;
            encDiff *= 5;
        }
        data->enc_diff = static_cast<int16_t>(encDiff);
        data->state = buttonPressed && !suppressEncoderClick ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        if (!buttonPressed && suppressEncoderClick && lv_tick_diff(lv_tick_get(), suppressClickAtMs) >= 50)
            suppressEncoderClick = false;
    }

    DisplayDriver *displayDriver;
    RotaryEncoder rotary;
    inline static RotaryEncoder *rotaryInstance = nullptr;
    inline static int16_t encoderDiff = 0;
    inline static portMUX_TYPE rotaryLock = portMUX_INITIALIZER_UNLOCKED;
    inline static bool suppressEncoderClick = false;
    inline static uint32_t suppressClickAtMs = 0;
};
#endif

#if defined(INPUTDRIVER_ROTARY_TYPE)
static PagerRotaryInputDriver *pagerRotaryDriver = nullptr;
#endif

#include "util/ILog.h"

DeviceGUI::DeviceGUI(const DisplayDriverConfig *cfg, DisplayDriver *driver) : displaydriver(driver), inputdriver(nullptr)
{

#if LV_USE_LIBINPUT
    if (cfg) {
        linuxInputDriver = new LinuxInputDriver(cfg->keyboard(), cfg->pointer(), cfg->keyboardNavigation(), cfg->cursorMode());
        inputdriver = linuxInputDriver;
    }
#endif
#if defined(INPUTDRIVER_ENCODER_TYPE)
    encoderDriver = new EncoderInputDriver;
#endif
#if defined(INPUTDRIVER_MATRIX_TYPE)
    keyMatrixDriver = new KeyMatrixInputDriver;
#endif
#if defined(INPUTDRIVER_BUTTON_TYPE)
    buttonDriver = new ButtonInputDriver;
#endif
#if defined(INPUTDRIVER_DIRECTIONALPAD_TYPE)
    padDriver = new DirectionalPadInputDriver;
#endif

#if defined(INPUTDRIVER_ROTARY_TYPE)
    pagerRotaryDriver = new PagerRotaryInputDriver(displaydriver);
#endif

    if (!inputdriver)
        inputdriver = InputDriver::instance();
}

void DeviceGUI::init(IClientBase *client)
{
    ILOG_DEBUG("Display driver init...");
    displaydriver->init(this);

    ILOG_DEBUG("Input driver init...");
    I2CKeyboardScanner scanner;
    keyboardDriver = scanner.scan();
    if (keyboardDriver)
        keyboardDriver->init();
#if LV_USE_LIBINPUT
    if (linuxInputDriver)
        linuxInputDriver->init();
#endif
#if defined(INPUTDRIVER_ENCODER_TYPE)
    if (encoderDriver)
        encoderDriver->init();
#endif
#if defined(INPUTDRIVER_MATRIX_TYPE)
    if (keyMatrixDriver)
        keyMatrixDriver->init();
#endif
#if defined(INPUTDRIVER_BUTTON_TYPE)
    if (buttonDriver)
        buttonDriver->init();
#endif
#if defined(INPUTDRIVER_DIRECTIONALPAD_TYPE)
    if (padDriver)
        padDriver->init();
#endif

#if defined(INPUTDRIVER_ROTARY_TYPE)
    if (pagerRotaryDriver)
        pagerRotaryDriver->init();
#endif

    displaydriver->printConfig();
}

void DeviceGUI::toggleDisplay(void)
{
    displaydriver->toggleDisplay();
}

void DeviceGUI::wakeDisplayForMessage(uint32_t durationMs)
{
    if (durationMs)
        messageDisplayWakeRequestMs.store(durationMs, std::memory_order_release);
}

void DeviceGUI::cancelMessageDisplayWake()
{
    messageDisplayWakeRequestMs.store(0, std::memory_order_release);
    cancelMessageDisplayWakeRequest.store(true, std::memory_order_release);
}

void DeviceGUI::serviceMessageDisplayWake()
{
    if (!displaydriver)
        return;

    if (cancelMessageDisplayWakeRequest.exchange(false, std::memory_order_acq_rel)) {
        messageDisplayWakeRequestMs.store(0, std::memory_order_release);
        if (messageDisplayWakeActive && displaydriver->getScreenTimeout() == messageDisplayWakeTimeout)
            displaydriver->setScreenTimeout(messageDisplayWakeOriginalTimeout);
        messageDisplayWakeActive = false;
        messageDisplayWakeAwaitingWake = false;
        messageDisplayWakeTimedOut = false;
        return;
    }

    const uint32_t requestedDuration = messageDisplayWakeRequestMs.exchange(0, std::memory_order_acq_rel);
    if (requestedDuration && displaydriver->isPowersaving()) {
        const uint32_t requestedSeconds = requestedDuration / 1000U + (requestedDuration % 1000U != 0);
        const uint16_t timeout = static_cast<uint16_t>(requestedSeconds > 65535U ? 65535U : requestedSeconds);
        if (!messageDisplayWakeActive || displaydriver->getScreenTimeout() != timeout)
            messageDisplayWakeOriginalTimeout = displaydriver->getScreenTimeout();
        messageDisplayWakeTimeout = timeout;
        messageDisplayWakeDurationMs = requestedDuration;
        messageDisplayWakeActive = true;
        messageDisplayWakeAwaitingWake = true;
        messageDisplayWakeTimedOut = false;
        displaydriver->setScreenTimeout(timeout);
        if (auto *display = displaydriver->getDisplay())
            lv_display_trigger_activity(display);
        displaydriver->forceWakeup();
    }

    if (!messageDisplayWakeActive)
        return;

    const bool powersaving = displaydriver->isPowersaving();
    if (messageDisplayWakeAwaitingWake && !powersaving) {
        messageDisplayWakeAwaitingWake = false;
        messageDisplayWakeStartedAt = lv_tick_get();
    } else if (messageDisplayWakeTimedOut && powersaving) {
        if (displaydriver->getScreenTimeout() == messageDisplayWakeTimeout)
            displaydriver->setScreenTimeout(messageDisplayWakeOriginalTimeout);
        messageDisplayWakeActive = false;
        messageDisplayWakeTimedOut = false;
    } else if (!messageDisplayWakeAwaitingWake && lv_tick_elaps(messageDisplayWakeStartedAt) >= messageDisplayWakeDurationMs) {
        if (powersaving) {
            if (displaydriver->getScreenTimeout() == messageDisplayWakeTimeout)
                displaydriver->setScreenTimeout(messageDisplayWakeOriginalTimeout);
            messageDisplayWakeActive = false;
            messageDisplayWakeTimedOut = false;
        } else {
            messageDisplayWakeTimedOut = true;
        }
    }
}

void DeviceGUI::task_handler(void)
{
    displaydriver->task_handler();
    serviceMessageDisplayWake();
#if defined(INPUTDRIVER_ROTARY_TYPE)
    if (pagerRotaryDriver)
        pagerRotaryDriver->task_handler();
#endif
}

DeviceGUI::~DeviceGUI()
{
    delete inputdriver;
}

void DeviceGUI::prepareSleep(void)
{
    I2CKeyboardInputDriver::setKeyboardBacklightDisplayOn(false);
    if (inputdriver)
        inputdriver->prepareSleep();
}

void DeviceGUI::wakeUp(void)
{
    if (inputdriver)
        inputdriver->wakeUp();
}
