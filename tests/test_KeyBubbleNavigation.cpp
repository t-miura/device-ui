#include "graphics/view/TFT/KeyBubbleNavigation.h"

#include <doctest/doctest.h>

#include <vector>

namespace
{
void ensureLvgl()
{
    if (!lv_is_initialized())
        lv_init();
    if (!lv_display_get_default())
        lv_display_create(320, 240);
}

void recordScreenKey(lv_event_t *e)
{
    auto *keys = static_cast<std::vector<uint32_t> *>(lv_event_get_user_data(e));
    keys->push_back(lv_event_get_key(e));
}

struct NavigationTreeFixture {
    lv_group_t *prevDefaultGroup = nullptr;
    lv_group_t *panelGroup = nullptr;
    lv_obj_t *screen = nullptr;
    lv_obj_t *keyboard = nullptr;

    // Controller tabview (Settings / Tools)
    lv_obj_t *controllerPanel = nullptr;
    lv_obj_t *controllerTabView = nullptr;
    lv_obj_t *tabBasicSettings = nullptr;
    lv_obj_t *basicUserBtn = nullptr;
    lv_obj_t *tabTools = nullptr;
    lv_obj_t *toolsMeshDetectorBtn = nullptr;
    lv_obj_t *toolsTraceRouteBtn = nullptr;

    // Tools sub-panels mirroring EEZ hierarchy (no EVENT_BUBBLE initially)
    lv_obj_t *meshDetectorPanel = nullptr;
    lv_obj_t *detectorContactBtn = nullptr;
    lv_obj_t *detectorStartPanel = nullptr;
    lv_obj_t *detectorStartBtn = nullptr;

    lv_obj_t *signalScannerPanel = nullptr;
    lv_obj_t *signalScannerNodeBtn = nullptr;
    lv_obj_t *signalScannerStartBtn = nullptr;

    lv_obj_t *traceRoutePanel = nullptr;
    lv_obj_t *traceRouteToBtn = nullptr;
    lv_obj_t *startButtonPanel = nullptr;
    lv_obj_t *traceRouteStartBtn = nullptr;
    lv_obj_t *hopRoutesPanel = nullptr;
    lv_obj_t *routeTowardsPanel = nullptr;

    // Nested OK/Cancel dialog wrapper without EVENT_BUBBLE
    lv_obj_t *dialogPanel = nullptr;
    lv_obj_t *okCancelWrapper = nullptr;
    lv_obj_t *cancelBtn = nullptr;

    std::vector<uint32_t> screenKeys;

    NavigationTreeFixture()
    {
        ensureLvgl();
        prevDefaultGroup = lv_group_get_default();
        panelGroup = lv_group_create();
        lv_group_set_default(panelGroup);

        screen = lv_obj_create(nullptr);
        lv_obj_add_event_cb(screen, recordScreenKey, LV_EVENT_KEY, &screenKeys);

        keyboard = lv_keyboard_create(screen);
        lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);

        // Settings / Tools tabview
        controllerPanel = lv_obj_create(screen);
        controllerTabView = lv_tabview_create(controllerPanel);
        tabBasicSettings = lv_tabview_add_tab(controllerTabView, "Settings");
        basicUserBtn = lv_button_create(tabBasicSettings);
        tabTools = lv_tabview_add_tab(controllerTabView, "Tools");
        toolsMeshDetectorBtn = lv_button_create(tabTools);
        toolsTraceRouteBtn = lv_button_create(tabTools);

        // Mesh Detector: hidden contact button before nested start button
        meshDetectorPanel = lv_obj_create(screen);
        detectorContactBtn = lv_button_create(meshDetectorPanel);
        lv_obj_add_flag(detectorContactBtn, LV_OBJ_FLAG_HIDDEN);
        detectorStartPanel = lv_obj_create(meshDetectorPanel);
        detectorStartBtn = lv_button_create(detectorStartPanel);

        // Signal Scanner
        signalScannerPanel = lv_obj_create(screen);
        signalScannerNodeBtn = lv_button_create(signalScannerPanel);
        signalScannerStartBtn = lv_button_create(signalScannerPanel);
        lv_obj_add_state(signalScannerStartBtn, LV_STATE_DISABLED);

        // Trace Route
        traceRoutePanel = lv_obj_create(screen);
        traceRouteToBtn = lv_button_create(traceRoutePanel);
        hopRoutesPanel = lv_obj_create(traceRoutePanel);
        lv_obj_add_flag(hopRoutesPanel, LV_OBJ_FLAG_HIDDEN);
        routeTowardsPanel = lv_obj_create(hopRoutesPanel);
        startButtonPanel = lv_obj_create(traceRoutePanel);
        traceRouteStartBtn = lv_button_create(startButtonPanel);
        lv_obj_add_state(traceRouteStartBtn, LV_STATE_DISABLED);

        // OK/Cancel dialog wrapper
        dialogPanel = lv_obj_create(screen);
        okCancelWrapper = lv_obj_create(dialogPanel);
        cancelBtn = lv_button_create(okCancelWrapper);
    }

    ~NavigationTreeFixture()
    {
        lv_obj_delete(screen);
        lv_group_set_default(prevDefaultGroup);
        lv_group_delete(panelGroup);
    }

    void sendKey(lv_obj_t *target, uint32_t key)
    {
        REQUIRE(target != nullptr);
        lv_obj_send_event(target, LV_EVENT_KEY, &key);
    }
};
} // namespace

TEST_CASE("enableKeyBubbling repairs ESC/Back propagation across Tools, tab bars, and dialogs")
{
    NavigationTreeFixture f;

    // Without EVENT_BUBBLE, ESC sent to Tools widgets or tab-bar buttons dies before reaching screen.
    lv_obj_t *tabBar = lv_tabview_get_tab_bar(f.controllerTabView);
    lv_obj_t *toolsTabBtn = lv_obj_get_child_by_type(tabBar, 1, &lv_button_class);
    f.sendKey(f.traceRouteToBtn, LV_KEY_ESC);
    f.sendKey(f.detectorStartBtn, LV_KEY_ESC);
    f.sendKey(toolsTabBtn, LV_KEY_ESC);
    CHECK(f.screenKeys.empty());

    KeyBubbleNavigation::enableKeyBubbling(f.screen, f.keyboard);

    // Root screen and excluded virtual keyboard do not gain EVENT_BUBBLE.
    CHECK_FALSE(lv_obj_has_flag(f.screen, LV_OBJ_FLAG_EVENT_BUBBLE));
    CHECK_FALSE(lv_obj_has_flag(f.keyboard, LV_OBJ_FLAG_EVENT_BUBBLE));

    lv_obj_t *targets[] = {
        f.detectorStartBtn,      f.signalScannerNodeBtn,
        f.signalScannerStartBtn, f.traceRouteToBtn,
        f.traceRouteStartBtn,    toolsTabBtn,
        f.toolsTraceRouteBtn,    f.cancelBtn,
    };

    for (lv_obj_t *target : targets) {
        f.screenKeys.clear();
        f.sendKey(target, LV_KEY_ESC);
        f.sendKey(target, LV_KEY_BACKSPACE);
        const std::vector<uint32_t> expected{LV_KEY_ESC, LV_KEY_BACKSPACE};
        CHECK(f.screenKeys == expected);
    }

    // Dynamically added trace-route hop buttons bubble up through route_towards_panel -> hop_routes_panel -> trace_route_panel.
    lv_obj_t *hopBtn = lv_button_create(f.routeTowardsPanel);
    KeyBubbleNavigation::enableSubtreeBubbling(hopBtn);
    f.screenKeys.clear();
    f.sendKey(hopBtn, LV_KEY_ESC);
    CHECK(f.screenKeys == std::vector<uint32_t>{LV_KEY_ESC});
}

TEST_CASE("firstFocusable skips hidden or disabled controls and finds nested Tools buttons")
{
    NavigationTreeFixture f;

    // Mesh Detector has a hidden contact button before the nested start button panel.
    CHECK(KeyBubbleNavigation::firstFocusable(f.meshDetectorPanel, f.panelGroup) == f.detectorStartBtn);

    // Trace Route focuses traceRouteToBtn while traceRouteStartBtn is disabled.
    CHECK(KeyBubbleNavigation::firstFocusable(f.traceRoutePanel, f.panelGroup) == f.traceRouteToBtn);

    // Signal Scanner focuses signalScannerNodeBtn while signalScannerStartBtn is disabled.
    CHECK(KeyBubbleNavigation::firstFocusable(f.signalScannerPanel, f.panelGroup) == f.signalScannerNodeBtn);

    // If the top button is hidden and start button is enabled, firstFocusable descends into startButtonPanel.
    lv_obj_add_flag(f.traceRouteToBtn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_state(f.traceRouteStartBtn, LV_STATE_DISABLED);
    CHECK(KeyBubbleNavigation::firstFocusable(f.traceRoutePanel, f.panelGroup) == f.traceRouteStartBtn);
}

TEST_CASE("tabview-aware focus helpers respect active Settings vs Tools tab")
{
    NavigationTreeFixture f;

    // Tab 0 (Settings) active: Settings button is focusable, Tools buttons are off-tab.
    lv_tabview_set_active(f.controllerTabView, 0, LV_ANIM_OFF);
    CHECK(KeyBubbleNavigation::firstFocusable(f.controllerPanel, f.panelGroup) == f.basicUserBtn);
    CHECK(KeyBubbleNavigation::isFocusableInside(f.basicUserBtn, f.controllerPanel, f.panelGroup));
    CHECK_FALSE(KeyBubbleNavigation::isFocusableInside(f.toolsTraceRouteBtn, f.controllerPanel, f.panelGroup));
    CHECK(KeyBubbleNavigation::activeTabPage(f.controllerTabView) == f.tabBasicSettings);

    // Tab 1 (Tools) active: even though tabBasicSettings is NOT marked HIDDEN, focus resolves to Tools tab.
    lv_tabview_set_active(f.controllerTabView, 1, LV_ANIM_OFF);
    CHECK_FALSE(lv_obj_has_flag(f.tabBasicSettings, LV_OBJ_FLAG_HIDDEN));
    CHECK(KeyBubbleNavigation::firstFocusable(f.controllerPanel, f.panelGroup) == f.toolsMeshDetectorBtn);
    CHECK(KeyBubbleNavigation::isFocusableInside(f.toolsTraceRouteBtn, f.controllerPanel, f.panelGroup));
    CHECK_FALSE(KeyBubbleNavigation::isFocusableInside(f.basicUserBtn, f.controllerPanel, f.panelGroup));
    CHECK(KeyBubbleNavigation::activeTabPage(f.controllerTabView) == f.tabTools);
}
