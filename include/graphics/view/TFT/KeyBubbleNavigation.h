#pragma once

#include "lvgl.h"

namespace KeyBubbleNavigation
{

// Enables LV_OBJ_FLAG_EVENT_BUBBLE on every descendant of root (excluding root itself and
// an optional excluded subtree such as the virtual keyboard) so key events always reach
// screen-level handlers (e.g. main_screen ESC/Back navigation) across EEZ-generated panels,
// nested containers, and lv_tabview internal tab bar / content chrome.
void enableKeyBubbling(lv_obj_t *root, lv_obj_t *excludeSubtree = nullptr);

// Enables LV_OBJ_FLAG_EVENT_BUBBLE on subtree and all of its descendants (for dynamically
// created widgets such as trace-route hop buttons or chat delete buttons).
void enableSubtreeBubbling(lv_obj_t *subtree);

// Returns false if obj lies inside an inactive page of any enclosing lv_tabview.
bool isVisibleInTabViews(const lv_obj_t *obj);

// Returns the active content page of an lv_tabview, or nullptr if unavailable.
lv_obj_t *activeTabPage(lv_obj_t *tabview);

// Returns the first visible, enabled widget inside root belonging to group, skipping hidden
// subtrees, inactive lv_tabview pages, and lv_tabview tab-bar buttons.
lv_obj_t *firstFocusable(lv_obj_t *root, lv_group_t *group);

// Returns true when obj belongs to group, is a descendant of (or equal to) ancestor,
// has no hidden or disabled ancestor, and is on the active page of any enclosing lv_tabview.
bool isFocusableInside(const lv_obj_t *obj, const lv_obj_t *ancestor, const lv_group_t *group);

} // namespace KeyBubbleNavigation
