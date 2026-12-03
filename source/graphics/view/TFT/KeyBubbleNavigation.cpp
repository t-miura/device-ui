#include "graphics/view/TFT/KeyBubbleNavigation.h"

namespace KeyBubbleNavigation
{

namespace
{
bool isInactiveTabContentPage(const lv_obj_t *obj)
{
    lv_obj_t *parent = lv_obj_get_parent(obj);
    lv_obj_t *grandparent = parent ? lv_obj_get_parent(parent) : nullptr;
    if (!grandparent || !lv_obj_check_type(grandparent, &lv_tabview_class))
        return false;
    if (parent != lv_tabview_get_content(grandparent))
        return false;
    const uint32_t activeTab = lv_tabview_get_tab_active(grandparent);
    return lv_obj_get_index(obj) != static_cast<int32_t>(activeTab);
}

bool isTabBarContainer(const lv_obj_t *obj)
{
    lv_obj_t *parent = lv_obj_get_parent(obj);
    return parent && lv_obj_check_type(parent, &lv_tabview_class) && obj == lv_tabview_get_tab_bar(parent);
}
} // namespace

void enableKeyBubbling(lv_obj_t *root, lv_obj_t *excludeSubtree)
{
    if (!root)
        return;

    struct Context {
        lv_obj_t *root;
        lv_obj_t *excludeSubtree;
    } ctx{root, excludeSubtree};

    lv_obj_tree_walk(
        root,
        [](lv_obj_t *obj, void *user) -> lv_obj_tree_walk_res_t {
            auto *c = static_cast<Context *>(user);
            if (c->excludeSubtree && obj == c->excludeSubtree)
                return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
            if (obj != c->root)
                lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
            return LV_OBJ_TREE_WALK_NEXT;
        },
        &ctx);
}

void enableSubtreeBubbling(lv_obj_t *subtree)
{
    if (!subtree)
        return;

    lv_obj_tree_walk(
        subtree,
        [](lv_obj_t *obj, void *) -> lv_obj_tree_walk_res_t {
            lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
            return LV_OBJ_TREE_WALK_NEXT;
        },
        nullptr);
}

bool isVisibleInTabViews(const lv_obj_t *obj)
{
    for (const lv_obj_t *cur = obj; cur; cur = lv_obj_get_parent(cur)) {
        if (isInactiveTabContentPage(cur))
            return false;
    }
    return true;
}

lv_obj_t *activeTabPage(lv_obj_t *tabview)
{
    if (!tabview || !lv_obj_check_type(tabview, &lv_tabview_class))
        return nullptr;
    lv_obj_t *content = lv_tabview_get_content(tabview);
    if (!content)
        return nullptr;
    return lv_obj_get_child(content, static_cast<int32_t>(lv_tabview_get_tab_active(tabview)));
}

lv_obj_t *firstFocusable(lv_obj_t *root, lv_group_t *group)
{
    if (!root || !group)
        return nullptr;

    struct Search {
        lv_group_t *group;
        lv_obj_t *found;
    } search{group, nullptr};

    lv_obj_tree_walk(
        root,
        [](lv_obj_t *obj, void *user) -> lv_obj_tree_walk_res_t {
            auto *s = static_cast<Search *>(user);
            if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) || isTabBarContainer(obj) || isInactiveTabContentPage(obj))
                return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
            if (lv_obj_get_group(obj) == s->group && !lv_obj_has_state(obj, LV_STATE_DISABLED)) {
                s->found = obj;
                return LV_OBJ_TREE_WALK_END;
            }
            return LV_OBJ_TREE_WALK_NEXT;
        },
        &search);
    return search.found;
}

bool isFocusableInside(const lv_obj_t *obj, const lv_obj_t *ancestor, const lv_group_t *group)
{
    if (!obj || !ancestor || !group || lv_obj_get_group(obj) != group)
        return false;
    bool seenAncestor = false;
    for (const lv_obj_t *cur = obj; cur; cur = lv_obj_get_parent(cur)) {
        if (lv_obj_has_flag(cur, LV_OBJ_FLAG_HIDDEN) || lv_obj_has_state(cur, LV_STATE_DISABLED) || isInactiveTabContentPage(cur))
            return false;
        if (cur == ancestor)
            seenAncestor = true;
    }
    return seenAncestor;
}

} // namespace KeyBubbleNavigation
