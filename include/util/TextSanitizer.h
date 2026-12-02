#pragma once

#include <cstddef>
#include <cstdint>

namespace TextSanitizer
{
constexpr char crReplacement = 0x0C;

// Filter for LVGL LV_EVENT_INSERT payloads on lv_textarea widgets.
// Rejects C0 control characters (such as LV_KEY_ESC = 0x1B, which lv_textarea_event()
// otherwise inserts via lv_textarea_add_char() before the key bubbles up).
// Note: LVGL's lv_textarea_delete_char() passes LV_KEY_DEL (0x7F) through LV_EVENT_INSERT,
// so 0x7F must remain permitted here to keep Backspace working.
inline bool shouldAllowTextareaInsert(const char *txt, bool allowNewlineMarker = false)
{
    if (!txt || txt[0] == '\0')
        return false;

    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(txt); *p != '\0'; ++p) {
        const unsigned char c = *p;
        if (c < 0x20) {
            if (c == '\n')
                continue;
            if (allowNewlineMarker && c == static_cast<unsigned char>(crReplacement))
                continue;
            return false;
        }
    }
    return true;
}

// Sanitizes an outgoing chat message in-place:
// - translates CR_REPLACEMENT (0x0C) into '\n'
// - strips any C0 control characters (< 0x20 except '\n' and '\t') and 0x7F (DEL)
// Returns the resulting byte length.
inline size_t sanitizeOutgoingMessage(char *msg)
{
    if (!msg)
        return 0;

    size_t write = 0;
    for (size_t read = 0; msg[read] != '\0'; ++read) {
        const unsigned char c = static_cast<unsigned char>(msg[read]);
        if (c == static_cast<unsigned char>(crReplacement)) {
            msg[write++] = '\n';
        } else if (c == '\n' || c == '\t' || (c >= 0x20 && c != 0x7F)) {
            msg[write++] = static_cast<char>(c);
        }
    }
    msg[write] = '\0';
    return write;
}
} // namespace TextSanitizer
