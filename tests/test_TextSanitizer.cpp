#include "doctest.h"
#include "util/TextSanitizer.h"
#include <cstring>

TEST_CASE("textarea insert filter rejects C0 control characters such as LV_KEY_ESC")
{
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert(nullptr));
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert(""));
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x1B", true));  // LV_KEY_ESC
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x1B", false)); // LV_KEY_ESC
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x09", true));  // LV_KEY_NEXT
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x0B", true));  // LV_KEY_PREV
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x02", true));  // LV_KEY_HOME
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x03", true));  // LV_KEY_END
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x11", true));  // LV_KEY_UP
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x12", true));  // LV_KEY_DOWN
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x13", true));  // LV_KEY_RIGHT
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x14", true));  // LV_KEY_LEFT
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x1Bgood morning!", true));

    // CR_REPLACEMENT (0x0C) is only permitted in chat compose
    CHECK(TextSanitizer::shouldAllowTextareaInsert("\x0C", true));
    CHECK_FALSE(TextSanitizer::shouldAllowTextareaInsert("\x0C", false));

    // LV_KEY_DEL (0x7F) must pass LV_EVENT_INSERT so lv_textarea_delete_char works
    CHECK(TextSanitizer::shouldAllowTextareaInsert("\x7F", true));
    CHECK(TextSanitizer::shouldAllowTextareaInsert("\x7F", false));

    // Printable ASCII, newline, and UTF-8 Japanese pass cleanly
    CHECK(TextSanitizer::shouldAllowTextareaInsert(" ", true));
    CHECK(TextSanitizer::shouldAllowTextareaInsert("good morning!", true));
    CHECK(TextSanitizer::shouldAllowTextareaInsert("おはようございます", true));
    CHECK(TextSanitizer::shouldAllowTextareaInsert("\n", true));
}

TEST_CASE("outgoing message sanitizer strips control bytes and preserves newlines and UTF-8")
{
    char escPrefixed[] = "\x1Bgood morning!";
    CHECK(TextSanitizer::sanitizeOutgoingMessage(escPrefixed) == std::strlen("good morning!"));
    CHECK(std::strcmp(escPrefixed, "good morning!") == 0);

    char multiline[] = "line1 \x0Cline2\x1B\x7F\tおはようございます";
    CHECK(TextSanitizer::sanitizeOutgoingMessage(multiline) == std::strlen("line1 \nline2\tおはようございます"));
    CHECK(std::strcmp(multiline, "line1 \nline2\tおはようございます") == 0);

    char controlOnly[] = "\x1B\x1B\x03\x7F";
    CHECK(TextSanitizer::sanitizeOutgoingMessage(controlOnly) == 0);
    CHECK(controlOnly[0] == '\0');
}
