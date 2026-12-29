/*
 * UI-106 - a text field and the system keyboard it opens: what it shows, what the keys type, what enter reports.
 *
 *     python3 host/test/test_lumilang_input.py
 *
 * The keys are driven by role (lumilang_focus_key), the path a keypad board takes and one that needs no pointer:
 * the first key shows the ring on the first key of the page, act types the key under the ring. On the records build a
 * finger opens a field and holds a stepper, and the glass is read off the dump rows.
 */
#include "lumilang_records_rig.h"
#include "lumilang_input.h"
#include "lumilang_keyboard_math.h"   /* the number parse, pure */

static char got[1024];
static lumilang_report_t rep;
static int s_texts;
static char s_text[260], s_verb[48], s_from[48];
static bool s_secret;
static int s_values, s_verbs;
static double s_value;

static void on_event(const lumilang_event_t *event)
{
    if (event->kind == LUMILANG_EVENT_VERB) {
        s_verbs++;
        snprintf(s_verb, sizeof s_verb, "%s", event->verb);
    }
    if (event->kind == LUMILANG_EVENT_VALUE) {
        s_values++;
        s_value = event->value;
        snprintf(s_verb, sizeof s_verb, "%s", event->verb);
    }
    if (event->kind != LUMILANG_EVENT_TEXT) return;
    s_texts++;
    snprintf(s_text, sizeof s_text, "%s", event->text);
    snprintf(s_verb, sizeof s_verb, "%s", event->verb);
    snprintf(s_from, sizeof s_from, "%s", event->from);
    s_secret = event->secret;
}

#define FIELD(kind, more) \
    "{\"lumilang\":1,\"id\":\"t\",\"root\":{\"type\":\"col\",\"children\":[" \
    "{\"type\":\"input\",\"id\":\"f\",\"kind\":\"" kind "\"" more ",\"on\":{\"submit\":\"f.set\"}}]}}"

/* The field's text as the glass shows it: its value, its bullets or its placeholder; "" when it shows none. */
static const char *shown(void)
{
    lumilang_dump_record_t field;
    if (!rig_record("f", &field)) return "(no field)";
    const char *text = rig_text("f");
    return strcmp(text, "(none)") ? text : "";
}

static void render(const char *doc, const char *state, lumilang_report_t *report)
{
    rig_load(doc, state, report);
}

/* A state patch, then a frame. */
static void patch(const char *state)
{
    lumilang_patch(state, &rep);
    rig_run(rig_now() + 5);
}

/* A tap on the record `id` at `share` thousandths of its width, along its middle. */
static void tap_on(const char *id, int32_t share)
{
    lumilang_dump_record_t row;
    if (rig_record(id, &row)) rig_tap(row.area.x1 + (row.area.x2 - row.area.x1) * share / 1000, (row.area.y1 + row.area.y2) / 2);
}

static void key(lumilang_key_role_t role, int times)
{
    while (times--) lumilang_focus_key(role);
}

/* Open the field's keyboard and show the ring on its first key. */
static void open_keys(void)
{
    tap_on("f", 500);
    key(LUMILANG_KEY_NEXT, 1);
}

static void test_text(void)
{
    start("a bound value shows; the keys type after it; enter reports the text");
    s_texts = 0;
    render(FIELD("text", ",\"value\":{\"$\":\"name\"},\"max-length\":4"), "{\"name\":\"Ab\"}", &rep);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("the server's value", !strcmp(shown(), "Ab"));
    open_keys();
    expect("the keyboard is up", lumilang_keyboard_open());
    key(LUMILANG_KEY_ACT, 1);                       /* q */
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("q typed", !strcmp(shown(), "Abq"));
    patch("{\"name\":\"Server\"}");
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("a server change waits while someone types", !strcmp(shown(), "Abq"));
    key(LUMILANG_KEY_RIGHT, 1);
    key(LUMILANG_KEY_ACT, 2);                       /* w, then one past max-length 4 */
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("max-length refuses the fifth character", !strcmp(shown(), "Abqw"));
    key(LUMILANG_KEY_PREV, 2);                      /* from w: q, then wrap to enter */
    key(LUMILANG_KEY_ACT, 1);
    snprintf(got, sizeof got, "%d text(s), '%s' %s from %s, secret %d", s_texts, s_text, s_verb, s_from, s_secret);
    expect("one report with the text", s_texts == 1 && !strcmp(s_text, "Abqw") && !strcmp(s_verb, "f.set")
           && !strcmp(s_from, "f") && !s_secret);
    expect("the keyboard closes", !lumilang_keyboard_open());
    patch("{\"name\":\"Ser\\u0001ver\"}");
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("after enter the server's value shows again, a control character removed", !strcmp(shown(), "Serv"));
    passed();
}

static void test_pin(void)
{
    start("a pin types from the number pad, keeps its leading zero, needs min-length");
    s_texts = 0;
    render(FIELD("pin", ",\"min-length\":3,\"max-length\":8"), NULL, &rep);
    open_keys();                                  /* ring on 1; the pad is 1-9, delete, 0, enter */
    key(LUMILANG_KEY_PREV, 2);                       /* 0 */
    key(LUMILANG_KEY_ACT, 1);
    key(LUMILANG_KEY_NEXT, 6);                       /* enter, 1, 2, 3, 4, 5: wraps through enter to 5 */
    key(LUMILANG_KEY_PREV, 1);                       /* 4 */
    key(LUMILANG_KEY_ACT, 1);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("the pin shows bullets", !strcmp(shown(), "\xe2\x80\xa2\xe2\x80\xa2"));
    key(LUMILANG_KEY_JUMP_NEXT, 2);                  /* 4 + 10, held at the last key: enter */
    key(LUMILANG_KEY_ACT, 1);
    expect("two digits are short of min-length 3: no report", s_texts == 0 && lumilang_keyboard_open());
    key(LUMILANG_KEY_PREV, 1);                       /* 0 */
    key(LUMILANG_KEY_ACT, 1);
    key(LUMILANG_KEY_NEXT, 1);
    key(LUMILANG_KEY_ACT, 1);
    snprintf(got, sizeof got, "%d text(s), '%s', secret %d, shows '%s'", s_texts, s_text, s_secret, shown());
    expect("'040' reported as text, a secret, the field wiped", s_texts == 1 && !strcmp(s_text, "040") && s_secret
           && !strcmp(shown(), ""));
    passed();
}

static void test_password(void)
{
    start("a password shows bullets, never takes a value, and back closes its keyboard");
    render(FIELD("password", ",\"placeholder\":\"Password\""), NULL, &rep);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("the placeholder while empty", !strcmp(shown(), "Password"));
    open_keys();
    key(LUMILANG_KEY_ACT, 3);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("three bullets", !strcmp(shown(), "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"));
    expect("back closes the keyboard", lumilang_focus_back() && !lumilang_keyboard_open());
    expect("a second back is the system's", !lumilang_focus_back());
    passed();
}

/* The keyboard up: its keys on the records sheet. */
static int keyboard_keys(void)
{
    return lumilang_keyboard_keys(NULL);
}

/* The glass above the keys as one number (FNV-1a of its pixels): what the preview line shows, told apart. */
static uint32_t glass_above(int32_t width, int32_t bottom)
{
    uint32_t hash = 2166136261u;
    for (int32_t y = 0; y < bottom; y++)
        for (int32_t x = 0; x < width; x++) hash = (hash ^ rig_pixel(x, y)) * 16777619u;
    return hash;
}

static void tap_key(const char *name)
{
    int32_t x = 0, y = 0;
    if (rig_key(name, &x, &y)) rig_tap(x, y);
    else broke("no key sys_kb.%s on the keyboard", name);
}

/* The keyboard's topmost key row and its smallest key; `outside`: how many key corners leave the round glass. */
static int32_t key_rows(int32_t disc, int *outside, int32_t *low, int32_t *narrow)
{
    int32_t top = disc * 4;
    *outside = 0;
    *low = *narrow = disc * 4;
    for (int index = 0; index < keyboard_keys(); index++) {
        lv_area_t at;
        char name[32];
        lumilang_keyboard_key(NULL, index, &at, name);
        if (at.y1 < top) top = at.y1;
        if (lv_area_get_height(&at) < *low) *low = lv_area_get_height(&at);
        if (lv_area_get_width(&at) < *narrow) *narrow = lv_area_get_width(&at);
        for (int corner = 0; corner < 4; corner++) {   /* twice the distance from the centre, in pixel corners */
            int64_t dx = 2 * (corner & 1 ? at.x2 + 1 : at.x1) - disc, dy = 2 * (corner & 2 ? at.y2 + 1 : at.y1) - disc;
            *outside += dx * dx + dy * dy > (int64_t) disc * disc;
        }
    }
    return top;
}

/* Whether two passwords of one length leave different glass above the keys: the line shows letters, not bullets. */
static bool line_tells(const char *first, const char *second, int32_t width, int32_t top)
{
    tap_key(first);
    uint32_t one = glass_above(width, top);
    tap_key("delete");
    rig_run(rig_now() + KEYBOARD_CYCLE_MS + 100);
    tap_key(second);
    uint32_t two = glass_above(width, top);
    tap_key("delete");
    rig_run(rig_now() + KEYBOARD_CYCLE_MS + 100);
    return one != two;
}

/* The box of the key called `name`; false: the page has no such key. */
static bool key_box(const char *name, lv_area_t *at)
{
    for (int index = 0; index < keyboard_keys(); index++) {
        char called[32];
        lumilang_keyboard_key(NULL, index, at, called);
        if (!strcmp(called + strlen("sys_kb."), name)) return true;
    }
    broke("no key sys_kb.%s on the keyboard", name);
    return false;
}

/* A key's pixels as one number (FNV-1a): what it shows, told apart. */
static uint32_t key_glass(const char *name)
{
    lv_area_t at;
    if (!key_box(name, &at)) return 0;
    uint32_t hash = 2166136261u;
    for (int32_t y = at.y1; y <= at.y2; y++)
        for (int32_t x = at.x1; x <= at.x2; x++) hash = (hash ^ rig_pixel(x, y)) * 16777619u;
    return hash;
}

/* The colour a key's face has, read under its top edge. */
static uint16_t key_ground(const char *name)
{
    lv_area_t at;
    return key_box(name, &at) ? rig_pixel((at.x1 + at.x2) / 2, at.y1 + 3) : 0;
}

/* With shift off, on for one letter and held for all, every letter key of `names` shows the case it types. */
static void shift_tells(const char *const *names, int count)
{
    uint32_t lower[10];
    for (int at = 0; at < count; at++) lower[at] = key_glass(names[at]);
    expect("shift is not lit while off", key_ground("shift") != key_ground("enter"));
    tap_key("shift");
    expect("shift lights as OK does", key_ground("shift") == key_ground("enter"));
    uint32_t once = key_glass("shift");
    for (int at = 0; at < count; at++) expect("a letter key shows its capital", key_glass(names[at]) != lower[at]);
    tap_key("shift");
    for (int at = 0; at < count; at++) expect("and its small letter again", key_glass(names[at]) == lower[at]);
    int32_t x = 0, y = 0;
    rig_key("shift", &x, &y);
    uint32_t down = rig_now() + 20;
    for (uint32_t at = down; at <= down + 1000; at += 20) rig_finger(x, y, true, at);
    rig_finger(x, y, false, rig_now() + 20);
    rig_run(rig_now() + 5);
    expect("held, shift reads otherwise and stays lit", key_glass("shift") != once && key_ground("shift") == key_ground("enter"));
    for (int at = 0; at < count; at++) expect("and the capitals stay", key_glass(names[at]) != lower[at]);
    tap_key("shift");
}

static void test_shift_shows(void)
{
    static const char *const PAD[] = { "abc2", "def3", "ghi4", "jkl5", "mno6", "pqrs7", "tuv8", "wxyz9" };
    static const char *const ROW[] = { "q", "w", "e", "a", "s", "z", "x", "m" };
    static const char *const ACCENTS[] = { "\xc3\xa0", "\xc3\xa7", "\xc3\xa9", "\xc3\xb1", "\xc3\xbc" };
    start("with shift on, every letter key shows the capital it types, and shift is lit (UI-106)");
    lumilang_set_shape("round");
    rig_boot(240, 240);
    lumilang_set_dpi(188);
    render(FIELD("text", ""), NULL, &rep);
    tap_on("f", 500);
    shift_tells(PAD, 8);
    uint32_t small = key_glass("abc2");
    tap_key("shift");
    tap_key("abc2");
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("what the key shows is typed", !strcmp(shown(), "A"));
    expect("and one letter later the keys are small again", key_glass("abc2") == small);
    lumilang_focus_back();
    lumilang_set_shape("rect");
    rig_boot(480, 480);
    lumilang_set_dpi(170);
    render(FIELD("text", ""), NULL, &rep);
    tap_on("f", 500);
    shift_tells(ROW, 8);
    tap_key("accents");
    shift_tells(ACCENTS, 5);
    lumilang_focus_back();
    passed();
}

static void test_password_glass(void)
{
    static const struct { int32_t side; int dpi; } ROUND[] = { { 240, 150 }, { 240, 188 }, { 240, 265 }, { 360, 267 }, { 466, 326 },
                                                               { 480, 229 }, { 720, 254 } };
    start("a password shows as typed until its line is tapped; on round glass every key is inside the circle (UI-106)");
    for (size_t size = 0; size < sizeof ROUND / sizeof ROUND[0]; size++) {
        int32_t side = ROUND[size].side, narrow, low;
        rig_boot(side, side);
        lumilang_set_dpi(ROUND[size].dpi);
        lumilang_set_shape("round");
        render(FIELD("password", ""), NULL, &rep);
        tap_on("f", 500);
        int outside;
        int32_t top = key_rows(side, &outside, &low, &narrow);
        snprintf(got, sizeof got, "%dpx %ddpi: %d corner(s) outside, smallest key %dx%d", (int) side, ROUND[size].dpi, outside,
                 (int) narrow, (int) low);
        printf("  %s\n", got);
        expect("no key leaves the circle", !outside);
        expect("every key at least an eighth of the glass each way", narrow * 8 >= side && low * 8 >= side);
        for (int32_t y = 0; y < side; y += 3)      /* nothing but the sheet's own ground outside the circle */
            for (int32_t x = 0; x < side; x += 3) {
                int64_t dx = 2 * x + 1 - side, dy = 2 * y + 1 - side;
                if (dx * dx + dy * dy > (int64_t) side * side && rig_pixel(x, y) != rig_pixel(0, 0)) outside++;
            }
        expect("nothing is drawn outside the circle", !outside);
        expect("the password shows as typed", line_tells("abc2", "def3", side, top));
        rig_tap(side / 2, top - 6);
        expect("a tap on its line hides it", !line_tells("abc2", "def3", side, top) && lumilang_keyboard_open());
        rig_tap(side / 2, top - 6);
        expect("another shows it", line_tells("abc2", "def3", side, top));
        rig_tap(side / 2, side / 20);
        expect("the cap above closes", !lumilang_keyboard_open());
    }
    lumilang_set_shape("rect");
    rig_boot(480, 480);
    lumilang_set_dpi(170);
    render(FIELD("password", ""), NULL, &rep);
    tap_on("f", 500);
    int32_t x = 0, y = 0;
    rig_key("q", &x, &y);
    int32_t top = y - rig_key_width(0);
    expect("a rectangular panel shows it too", line_tells("q", "w", 480, top));
    rig_tap(240, top - 10);
    expect("and hides it", !line_tells("q", "w", 480, top) && lumilang_keyboard_open());
    lumilang_focus_back();
    render(FIELD("pin", ""), NULL, &rep);
    tap_on("f", 500);
    rig_key("1", &x, &y);
    expect("a PIN stays in bullets", !line_tells("1", "2", 480, y - 40));
    lumilang_focus_back();
    passed();
}

static void test_language(void)
{
    start("a German keyboard is QWERTZ");
    lumilang_set_keyboard_language("de");
    render(FIELD("text", ""), NULL, &rep);
    open_keys();
    key(LUMILANG_KEY_RIGHT, 5);                      /* q w e r t z */
    key(LUMILANG_KEY_ACT, 1);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("z where y is in English", !strcmp(shown(), "z"));
    lumilang_focus_back();
    lumilang_set_keyboard_language("en");
    passed();
}

static void test_compact(void)
{
    start("a 49 mm wide panel types on a multi-tap pad");
    rig_boot(320, 240);
    lumilang_set_dpi(167);
    render(FIELD("text", ""), NULL, &rep);
    open_keys();
    snprintf(got, sizeof got, "%d keys", keyboard_keys());
    expect("four rows of four columns, space two wide", keyboard_keys() == 15);
    key(LUMILANG_KEY_RIGHT, 1);                      /* abc2 */
    key(LUMILANG_KEY_ACT, 2);
    key(LUMILANG_KEY_RIGHT, 1);                      /* def3 */
    key(LUMILANG_KEY_ACT, 1);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("two taps on abc are b, another key starts a new letter", !strcmp(shown(), "bd"));
    lumilang_focus_back();
    rig_boot(480, 480);
    lumilang_set_dpi(170);
    render(FIELD("text", ""), NULL, &rep);
    open_keys();
    snprintf(got, sizeof got, "%d keys", keyboard_keys());
    expect("72 mm wide: the full rows", keyboard_keys() > 30);
    lumilang_focus_back();
    passed();
}

static void test_rebuild(void)
{
    start("a rebuild under the keyboard keeps the typing; a document without the field closes it");
    render(FIELD("text", ""), NULL, &rep);
    open_keys();
    key(LUMILANG_KEY_ACT, 2);
    render(FIELD("text", ",\"placeholder\":\"new\""), NULL, &rep);   /* new text: the document is built again */
    rig_run(rig_now() + 5);
    snprintf(got, sizeof got, "shows '%s', keyboard %d", shown(), lumilang_keyboard_open());
    expect("the typing carried over, the keyboard still up", !strcmp(shown(), "qq") && lumilang_keyboard_open());
    key(LUMILANG_KEY_ACT, 1);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("the keys type into the rebuilt field", !strcmp(shown(), "qqq"));
    render("{\"lumilang\":1,\"id\":\"t\",\"root\":{\"type\":\"label\",\"text\":\"gone\"}}", NULL, &rep);
    rig_run(rig_now() + 5);
    expect("no field to type into: the keyboard closed", !lumilang_keyboard_open());
    passed();
}

static void test_submit_set(void)
{
    start("enter's `set` hides the field it came from: the keyboard closes, nothing is left");
    render("{\"lumilang\":1,\"id\":\"t\",\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"input\",\"id\":\"f\","
           "\"hidden\":\"{open == 0}\",\"on\":{\"submit\":{\"set\":{\"open\":0}}}}]}}", "{\"open\":1}", &rep);
    open_keys();
    key(LUMILANG_KEY_ACT, 1);
    key(LUMILANG_KEY_PREV, 1);                       /* wraps to enter */
    key(LUMILANG_KEY_ACT, 1);
    rig_run(rig_now() + 5);
    lumilang_dump_record_t field;
    bool shown_field = rig_record("f", &field);
    snprintf(got, sizeof got, "keyboard %d, field shown %d", lumilang_keyboard_open(), shown_field);
    expect("the field is gone and so is the keyboard", !lumilang_keyboard_open() && !shown_field);
    passed();
}

static void test_number(void)
{
    start("a number field types on the number pad, keeps its places and range, and reports a number (UI-107)");
    s_values = s_texts = 0;
    render(FIELD("number", ",\"value\":{\"$\":\"t\"},\"min\":-5,\"max\":30,\"decimals\":1"), "{\"t\":21.5}", &rep);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("the server's number with one place", !strcmp(shown(), "21.5"));
    open_keys();                                  /* 1 2 3 delete / 4 5 6 sign / 7 8 9 . / 0 enter */
    snprintf(got, sizeof got, "%d keys", keyboard_keys());
    expect("the pad has its sign and point keys", keyboard_keys() == 14);
    snprintf(got, sizeof got, "key 1 is %d px, 0 is %d px", (int) rig_key_width(0), (int) rig_key_width(12));
    expect("four columns across 480 px: a digit over 100 px, the 0 three of them", rig_key_width(0) > 100 && rig_key_width(12) > 3 * 100);
    key(LUMILANG_KEY_ACT, 1);                        /* 1: a second place */
    key(LUMILANG_KEY_NEXT, 3);
    key(LUMILANG_KEY_ACT, 1);                        /* delete */
    key(LUMILANG_KEY_NEXT, 5);
    key(LUMILANG_KEY_ACT, 2);                        /* 7, then 7 again: a second place */
    key(LUMILANG_KEY_NEXT, 3);
    key(LUMILANG_KEY_ACT, 1);                        /* . : a second point */
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("one place, one point", !strcmp(shown(), "21.7"));
    key(LUMILANG_KEY_PREV, 4);
    key(LUMILANG_KEY_ACT, 1);                        /* sign */
    key(LUMILANG_KEY_NEXT, 6);
    key(LUMILANG_KEY_ACT, 1);                        /* enter at -21.7 */
    snprintf(got, sizeof got, "shows '%s', %d value(s), keyboard %d", shown(), s_values, lumilang_keyboard_open());
    expect("-21.7 is below min -5: no report, the keyboard stays", !strcmp(shown(), "-21.7") && !s_values && lumilang_keyboard_open());
    key(LUMILANG_KEY_PREV, 6);
    key(LUMILANG_KEY_ACT, 1);                        /* sign off */
    key(LUMILANG_KEY_NEXT, 6);
    key(LUMILANG_KEY_ACT, 1);
    snprintf(got, sizeof got, "%d value(s) %g %s, %d text(s), keyboard %d", s_values, s_value, s_verb, s_texts, lumilang_keyboard_open());
    expect("21.7 reported once as a number, no text", s_values == 1 && s_value > 21.69 && s_value < 21.71 && !strcmp(s_verb, "f.set")
           && !s_texts && !lumilang_keyboard_open());
    render(FIELD("number", ""), NULL, &rep);
    open_keys();
    snprintf(got, sizeof got, "%d keys", keyboard_keys());
    expect("0 to 100 with no places: no sign, no point", keyboard_keys() == 12);
    lumilang_focus_back();
    passed();
}

static void test_number_parse(void)
{
    start("a number field's text parses only as a number");
    double value = 0;
    expect("-12.5", keyboard_number_parse("-12.5", &value) && value == -12.5);
    expect(".5", keyboard_number_parse(".5", &value) && value == 0.5);
    expect("a lone sign, a lone point, two points", !keyboard_number_parse("-", &value) && !keyboard_number_parse(".", &value)
           && !keyboard_number_parse("1.2.3", &value) && !keyboard_number_parse("", &value));
    passed();
}

#define MODES ",\"options\":[\"off\",{\"value\":\"heat\",\"label\":\"Heat\"},{\"value\":\"cool\",\"label\":\"Cool\"}]"

static void test_select(void)
{
    start("a select shows its value's label, lists its options, and a picked one reports its value (UI-109)");
    s_texts = 0;
    render(FIELD("select", MODES ",\"value\":{\"$\":\"m\"}"), "{\"m\":\"heat\"}", &rep);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("the label of the server's value", !strcmp(shown(), "Heat"));
    open_keys();
    snprintf(got, sizeof got, "%d keys", keyboard_keys());
    expect("one key per option", keyboard_keys() == 3);
    key(LUMILANG_KEY_ACT, 1);                        /* the ring's first key: off */
    snprintf(got, sizeof got, "%d text(s) '%s', keyboard %d, shows '%s'", s_texts, s_text, lumilang_keyboard_open(), shown());
    expect("the value reported once as text, the list closed", s_texts == 1 && !strcmp(s_text, "off") && !lumilang_keyboard_open()
           && !strcmp(shown(), "off"));
    patch("{\"m\":\"cool\"}");
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("the server's next value shows", !strcmp(shown(), "Cool"));
    patch("{\"m\":\"auto\"}");
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("a value no option has shows nothing chosen", !strcmp(shown(), ""));
    passed();
}

static void test_segmented(void)
{
    start("a segmented field picks in place, with no list, and reports at once (UI-109)");
    s_texts = 0;
    render(FIELD("segmented", MODES ",\"value\":\"heat\""), NULL, &rep);
    tap_on("f", 833);                             /* a finger on the third segment */
    snprintf(got, sizeof got, "%d text(s) '%s', keyboard %d, shows '%s'", s_texts, s_text, lumilang_keyboard_open(), shown());
    expect("cool reported, no keyboard", s_texts == 1 && !strcmp(s_text, "cool") && !lumilang_keyboard_open() && !strcmp(shown(), "Cool"));
    passed();
}

static void test_multiselect(void)
{
    start("a multiselect ticks options in its list and reports the ticked values on OK (UI-110)");
    s_texts = 0;
    render(FIELD("multiselect", MODES ",\"value\":\"heat\""), NULL, &rep);
    snprintf(got, sizeof got, "shows '%s'", shown());
    expect("the ticked label", !strcmp(shown(), "Heat"));
    open_keys();
    snprintf(got, sizeof got, "%d keys", keyboard_keys());
    expect("three options and OK", keyboard_keys() == 4);
    key(LUMILANG_KEY_ACT, 1);                        /* tick off */
    snprintf(got, sizeof got, "shows '%s', %d text(s)", shown(), s_texts);
    expect("ticked in the options' order, nothing sent yet", !strcmp(shown(), "off, Heat") && !s_texts && lumilang_keyboard_open());
    key(LUMILANG_KEY_NEXT, 1);
    key(LUMILANG_KEY_ACT, 1);                        /* untick heat */
    key(LUMILANG_KEY_NEXT, 2);
    key(LUMILANG_KEY_ACT, 1);                        /* OK */
    snprintf(got, sizeof got, "%d text(s) '%s', keyboard %d", s_texts, s_text, lumilang_keyboard_open());
    expect("the ticked values reported once, joined", s_texts == 1 && !strcmp(s_text, "off") && !lumilang_keyboard_open());
    passed();
}

static void test_pattern(void)
{
    start("a text field's pattern holds enter back until the text matches (UI-112)");
    s_texts = 0;
    render(FIELD("text", ",\"pattern\":\"email\""), NULL, &rep);
    open_keys();
    key(LUMILANG_KEY_ACT, 1);                        /* q */
    key(LUMILANG_KEY_PREV, 1);                       /* wraps to enter */
    key(LUMILANG_KEY_ACT, 1);
    snprintf(got, sizeof got, "%d text(s), keyboard %d", s_texts, lumilang_keyboard_open());
    expect("q is no e-mail address: nothing sent, the keyboard stays", !s_texts && lumilang_keyboard_open());
    lumilang_focus_back();
    expect("name@host.tld", keyboard_pattern_matches("ann@home.example", KEYBOARD_PATTERN_EMAIL)
           && !keyboard_pattern_matches("ann@home", KEYBOARD_PATTERN_EMAIL) && !keyboard_pattern_matches("@a.b", KEYBOARD_PATTERN_EMAIL)
           && !keyboard_pattern_matches("a@b..c", KEYBOARD_PATTERN_EMAIL) && !keyboard_pattern_matches("a b@c.d", KEYBOARD_PATTERN_EMAIL));
    expect("digits, hostname, hexadecimal", keyboard_pattern_matches("0420", KEYBOARD_PATTERN_DIGITS)
           && !keyboard_pattern_matches("4a", KEYBOARD_PATTERN_DIGITS) && keyboard_pattern_matches("nas-1.local", KEYBOARD_PATTERN_HOSTNAME)
           && !keyboard_pattern_matches("nas_1", KEYBOARD_PATTERN_HOSTNAME) && keyboard_pattern_matches("0aF9", KEYBOARD_PATTERN_HEX)
           && !keyboard_pattern_matches("0g", KEYBOARD_PATTERN_HEX));
    passed();
}

#define LAYERED(dismiss) \
    "{\"lumilang\":1,\"id\":\"t\",\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"input\",\"id\":\"f\",\"on\":{\"submit\":\"f.set\"}}]}," \
    "\"layers\":[{\"id\":\"ask\",\"anchor\":\"center\",\"dismiss\":\"" dismiss "\",\"on\":{\"dismiss\":{\"emit\":\"ask.close\"}}," \
    "\"root\":{\"type\":\"col\",\"children\":[{\"type\":\"button\",\"id\":\"yes\",\"text\":\"Yes\",\"on\":{\"tap\":\"ask.yes\"}}]}}]}"

static void test_back(void)
{
    start("back dismisses a tap-outside layer as a tap on its scrim, and leaves any other to the app (UI-111)");
    s_verbs = 0;
    render(LAYERED("tap-outside"), NULL, &rep);
    snprintf(got, sizeof got, "%d verb(s) '%s'", s_verbs, s_verb);
    expect("a key board's back reports the layer's dismiss", lumilang_focus_back() && s_verbs == 1 && !strcmp(s_verb, "ask.close"));
    expect("a touch panel's back does the same", lumilang_back() && s_verbs == 2);
    render(LAYERED("button"), NULL, &rep);
    expect("a layer dismissed by its own button is not back's: the app's back", !lumilang_back() && s_verbs == 2);
    render(FIELD("text", ""), NULL, &rep);
    open_keys();
    expect("a touch panel's back closes the keyboard first", lumilang_back() && !lumilang_keyboard_open());
    expect("and with nothing up, back is the app's", !lumilang_back());
    passed();
}

#define STEPPER \
    "{\"lumilang\":1,\"id\":\"t\",\"root\":{\"type\":\"col\",\"children\":[{\"type\": \"label\", \"id\": \"v\", \"text\": \"{t}\"}," \
    "{\"type\":\"button\",\"id\":\"up\",\"text\":\"+\",\"on\":{\"tap\":{\"set\": {\"t\": \"{t + 1}\"}}," \
    "\"repeat\":{\"set\": {\"t\": \"{t + 1}\"}}}}]}}"

static const char *value_shown(void)
{
    return rig_text("v");
}

/* A finger on `up` for `ms`, read every 20 ms as a touch panel does, then let go. */
static void hold_up(uint32_t ms)
{
    lumilang_dump_record_t up;
    if (!rig_record("up", &up)) return;
    int32_t x = (up.area.x1 + up.area.x2) / 2, y = (up.area.y1 + up.area.y2) / 2;
    uint32_t down = rig_now() + 20;
    for (uint32_t at = down; at <= down + ms; at += 20) rig_finger(x, y, true, at);
    rig_finger(x, y, false, rig_now() + 20);
    rig_run(rig_now() + 5);
}

static void test_repeat(void)
{
    start("a held stepper runs every 200 ms, its release is no extra tap, and a run stops at 50 (UI-108)");
    render(STEPPER, "{\"t\":0}", &rep);
    hold_up(1300);                                /* repeats at 500..1300 ms: through at 500, 700, 900, 1100, 1300 */
    snprintf(got, sizeof got, "shows '%s'", value_shown());
    expect("five steps in 1.3 s, none for the release", !strcmp(value_shown(), "5"));
    rig_run(rig_now() + 1000);
    tap_on("up", 500);
    snprintf(got, sizeof got, "shows '%s'", value_shown());
    expect("a short press is one tap", !strcmp(value_shown(), "6"));
    hold_up(10500);                               /* 100 steps' worth of holding */
    snprintf(got, sizeof got, "shows '%s'", value_shown());
    expect("the run stops at 50 steps", !strcmp(value_shown(), "56"));
    passed();
}

static void setup(void)
{
    world();
    rig_boot(480, 480);
    lumilang_set_dpi(170);
    lumilang_on_event(on_event);
}

RUN_ALL(setup, test_back, test_repeat, test_text, test_pin, test_password, test_password_glass, test_shift_shows, test_language, test_compact, test_rebuild, test_submit_set,
        test_number, test_number_parse, test_select, test_segmented,
        test_multiselect, test_pattern)
