/* The port's own code, without the game or a disc (tests/CMakeLists.txt):
   the player's folder, the memory card's files, the console's addresses,
   controls.cfg, the game controller's mapping (pad), the logic's clock, the times it opens (timed), the finer
   state of what it steps (fine), the turns it shares among its steps
   (turn), PsyCross's drawing environment packet (draw_env), the SPU's
   resampling (spu), the touch controls' layout (touch) and the readers
   of the player's own models (models: OBJ and glTF, and their PNG
   textures).

       alphaville_unit WORK

   WORK is an empty folder for the settings (ctest empties it first). Prints
   each check that fails; exits 1 if any did. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The parser is static: the test reads input.c's own variables. */
#include "../src/platform/input.c"

/* The game's controls registered with it (src/game/controls.c): its
   analog inputs, read by their names. */
#include "controls.h"
#define input_throttle (*input_axis_setting("throttle"))
#define input_yaw (*input_axis_setting("yaw"))
#define input_lookx (*input_axis_setting("lookx"))
#define input_looky (*input_axis_setting("looky"))

#include "card.h"
#include "touch.h"
#include "clock.h"
#include "fine.h"
#include "timed.h"
#include "turn.h"
#include "fmath.h"
#include "memory.h"
#include "models.h"
#include "png.h"
#include "prefs.h"

#ifdef _WIN32
#include <direct.h>
#define make_dir(path) _mkdir(path)
#else
#include <sys/stat.h>
#define make_dir(path) mkdir(path, 0755)
#endif

#include <libgte.h>
#include <libgpu.h>
#include <psx/libspu.h>
#include <PsyX/PsyX_audio.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static int failed;

#define CHECK(cond)                                                       \
    do                                                                    \
    {                                                                     \
        if (!(cond))                                                      \
        {                                                                 \
            printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #cond);     \
            failed++;                                                     \
        }                                                                 \
    } while (0)

static void write_file(const char *dir, const char *name, const char *text)
{
    char path[1024];
    FILE *f;

    snprintf(path, sizeof path, "%s/%s", dir, name);
    f = fopen(path, "w");
    if (f)
    {
        fputs(text, f);
        fclose(f);
    }
}

/* ALPHAVILLE_PREFS names the folder, made if it is not there. */
static void test_prefs(const char *work)
{
    char *path = alphaville_prefs_path("controls.cfg");
    char want[1024];

    snprintf(want, sizeof want, "%s/controls.cfg", work);
    CHECK(path && strcmp(path, want) == 0);
    free(path);
}

static void read_file(const char *dir, const char *name, char *text, size_t size)
{
    char path[1024];
    FILE *f;
    size_t n;

    snprintf(path, sizeof path, "%s/%s", dir, name);
    f = fopen(path, "r");
    n = f ? fread(text, 1, size - 1, f) : 0;
    text[n] = 0;
    if (f)
        fclose(f);
}

/* The settings' presets (settings.c), on a table of the test's: an older
   release's alphaville.cfg, without a preset line, keeps its values and
   has the defaults before 1.0 where it has no line; the preset row shows
   custom, a preset chosen sets its settings at once, saves them with its
   name and chooses its controls; one setting changed after shows custom
   again; custom is never chosen, and the next preset after it is the
   first. */
static char settings_controls_chosen[16];

static void settings_controls_choose_test(const char *controls)
{
    snprintf(settings_controls_chosen, sizeof settings_controls_chosen, "%s", controls);
}

static void test_settings(const char *work)
{
    static const AlphavilleSettingInfo rows[] = {
        { ALPHAVILLE_SETTING_PRESET, "Graphics", { "a", "b" }, ALPHAVILLE_SETTING_FRAME, NULL, "" },
        { "alpha", "Graphics", { "on", "off" }, ALPHAVILLE_SETTING_FRAME, NULL, "" },
        { "beta", "Graphics", { "x", "y", "z" }, ALPHAVILLE_SETTING_FRAME, NULL, "" },
        ALPHAVILLE_SETTING_PLATFORM("dithering"),
    };
    static const char *const a[] = { "alpha=on", "beta=x", "dithering=off", NULL };
    static const char *const b[] = { "alpha=off", "beta=z", "dithering=on", NULL };
    static const AlphavilleSettingPreset presets[] = { { "a", a, "ctl-a" }, { "b", b, "ctl-b" } };
    const AlphavilleSettingInfo *preset;
    char text[4096];

    /* 0.7's names: dither=off is dithering=off */
    write_file(work, "alphaville.cfg", "alpha=off\nbeta=y\ndither=off\n");
    alphaville_settings_register(rows, (int)(sizeof rows / sizeof rows[0]));
    alphaville_settings_presets(presets, 2);
    alphaville_settings_controls(settings_controls_choose_test);
    preset = alphaville_settings_find(ALPHAVILLE_SETTING_PRESET);
    CHECK(preset && alphaville_settings_info(0) == preset);
    if (!preset)
        return;

    CHECK(strcmp(alphaville_setting("alpha"), "off") == 0 && strcmp(alphaville_setting("dithering"), "off") == 0);
    CHECK(alphaville_setting("framerate") && strcmp(alphaville_setting("framerate"), "console") == 0);
    CHECK(alphaville_setting("hud") && strcmp(alphaville_setting("hud"), "center") == 0);
    CHECK(strcmp(alphaville_setting_saved(preset), ALPHAVILLE_SETTING_CUSTOM) == 0);
    CHECK(!alphaville_setting_waits(preset));

    CHECK(alphaville_setting_change(ALPHAVILLE_SETTING_PRESET, "b"));
    CHECK(strcmp(alphaville_setting("alpha"), "off") == 0 && strcmp(alphaville_setting("beta"), "z") == 0 &&
          strcmp(alphaville_setting("dithering"), "on") == 0);
    CHECK(alphaville_setting_saved(preset) == preset->values[1]);
    CHECK(strcmp(settings_controls_chosen, "ctl-b") == 0);
    read_file(work, "alphaville.cfg", text, sizeof text);
    CHECK(strstr(text, "preset=b\n") && strstr(text, "beta=z\n") && strstr(text, "dithering=on\n") &&
          strstr(text, "framerate=console\n"));

    /* one changed: custom, saved so */
    CHECK(alphaville_setting_change("dithering", "off"));
    CHECK(strcmp(alphaville_setting_saved(preset), ALPHAVILLE_SETTING_CUSTOM) == 0);
    read_file(work, "alphaville.cfg", text, sizeof text);
    CHECK(strstr(text, "preset=custom\n") && strstr(text, "beta=z\n") && strstr(text, "dithering=off\n"));

    CHECK(!alphaville_setting_change(ALPHAVILLE_SETTING_PRESET, ALPHAVILLE_SETTING_CUSTOM));
    CHECK(strcmp(alphaville_setting_cycle(ALPHAVILLE_SETTING_PRESET), "a") == 0);
    CHECK(strcmp(alphaville_setting("alpha"), "on") == 0 && strcmp(alphaville_setting("beta"), "x") == 0 &&
          strcmp(alphaville_setting("dithering"), "off") == 0);
    CHECK(strcmp(settings_controls_chosen, "ctl-a") == 0);
    CHECK(strcmp(alphaville_setting_cycle(ALPHAVILLE_SETTING_PRESET), "b") == 0);
    CHECK(strcmp(alphaville_setting_applied(preset), "b") == 0);
    read_file(work, "alphaville.cfg", text, sizeof text);
    CHECK(strstr(text, "preset=b\n") && strstr(text, "alpha=off\n"));

    alphaville_settings_controls(NULL);
    alphaville_settings_presets(NULL, 0);
    alphaville_settings_register(NULL, 0);
}

/* A card is a folder; a file is written whole, read back, listed in whole
   blocks; a missing file is neither read nor rewritten. */
static void test_card(void)
{
    static unsigned char out[ALPHAVILLE_CARD_BLOCK * 2], in[sizeof out];
    AlphavilleCardFile files[4];
    int i, n;

    for (i = 0; i < (int)sizeof out; i++)
        out[i] = (unsigned char)(i * 7);

    CHECK(alphaville_card_check(0, 0) == 1);
    CHECK(alphaville_card_dir(0, 0, files, 4) == 0);
    CHECK(alphaville_card_write(0, 0, "BASLUS-00404ACECMBT2", out, sizeof out, 0) == -1);
    CHECK(alphaville_card_write(0, 0, "BASLUS-00404ACECMBT2", out, sizeof out, 1) == 0);
    CHECK(alphaville_card_read(0, 0, "BASLUS-00404ACECMBT2", in, sizeof in) == 0);
    CHECK(memcmp(in, out, sizeof out) == 0);

    n = alphaville_card_dir(0, 0, files, 4);
    CHECK(n == 1);
    if (n == 1)
    {
        CHECK(strcmp(files[0].name, "BASLUS-00404ACECMBT2") == 0);
        CHECK(files[0].size == (int)sizeof out);
    }

    out[0] ^= 0xFF;
    CHECK(alphaville_card_write(0, 0, "BASLUS-00404ACECMBT2", out, sizeof out, 0) == 0);
    CHECK(alphaville_card_read(0, 0, "BASLUS-00404ACECMBT2", in, sizeof in) == 0);
    CHECK(in[0] == out[0]);

    CHECK(alphaville_card_read(0, 0, "BASLUS-00404NOSUCH", in, 16) == -1);
    CHECK(alphaville_card_read(0, 0, "BASLUS-00404ACECMBT2", in, sizeof in + 1) == -1);
    CHECK(!alphaville_card_block("BASLUS-00404ACECMBT2", in)); /* two blocks */
    CHECK(alphaville_card_write(0, 0, "BASLUS-00404ACECMBT2", out, ALPHAVILLE_CARD_BLOCK, 0) == 0);
    CHECK(alphaville_card_block("BASLUS-00404ACECMBT2", in));
    CHECK(alphaville_card_backup("BASLUS-00404ACECMBT2", in));
    CHECK(alphaville_card_dir(0, 0, files, 4) == 1); /* backup outside the card directory listing */
    CHECK(alphaville_card_write(0, 0, "BASLUS-00404ACECMBT2", out, ALPHAVILLE_CARD_BLOCK - 1, 0) == 0);
    CHECK(!alphaville_card_block("BASLUS-00404ACECMBT2", in));
    CHECK(alphaville_card_dir(1, 0, files, 4) == 0);
}

static int probe = 0x5A5A; /* in the executable's data, the arena */

/* The console's addresses the game keeps in 32 bits: its main memory, and
   the low 32 bits of an address in the arena. */
static void test_memory(void)
{
    alphaville_memory_init();
    CHECK(alphaville_ptr32(0) == NULL);
    CHECK(alphaville_ptr32(0x80000000u) == (void *)alphaville_ram);
    CHECK(alphaville_ptr32(0x80010000u) == (void *)ALPHAVILLE_FIXED_RAM(0x80010000));
    CHECK(alphaville_ptr32(0x801FFFFCu) == (void *)(alphaville_ram + 0x1FFFFC));
    CHECK(alphaville_ptr32((unsigned int)(uintptr_t)&probe) == (void *)&probe);
    CHECK(alphaville_ptr32((unsigned int)(uintptr_t)alphaville_ram) == (void *)alphaville_ram);

    /* Where an arena may be: macOS's executable (moved less than 4 GB from
       0x100000000), Linux's and Windows' at their fixed addresses, the web's
       memory from 0. */
    CHECK(!alphaville_memory_clashes(0x105004000ull, 0x1000000));
    CHECK(!alphaville_memory_clashes(0x400000ull, 0x1000000));
    CHECK(!alphaville_memory_clashes(0x140000000ull, 0x1000000));
    CHECK(!alphaville_memory_clashes(0, 0x800000));
    /* Where it may not: its low 32 bits across 0x80000000, inside the
       console's 2 MB, or starting in them. */
    CHECK(alphaville_memory_clashes(0x57F800000ull, 0x1000000));
    CHECK(alphaville_memory_clashes(0x580100000ull, 0x1000));
    CHECK(alphaville_memory_clashes(0x5801FF000ull, 0x2000));
    CHECK(alphaville_memory_clashes(0x80000000ull, 0x1000));
    /* Just outside: ending at 0x80000000, starting at 0x80200000. */
    CHECK(!alphaville_memory_clashes(0x57FFFF000ull, 0x1000));
    CHECK(alphaville_memory_clashes(0x57FFFF000ull, 0x1001));
    CHECK(!alphaville_memory_clashes(0x580200000ull, 0x1000000));
    /* Wrapping at 4 GB, to the low addresses: no clash. */
    CHECK(!alphaville_memory_clashes(0x2FFFF0000ull, 0x20000));
    CHECK(!alphaville_memory_clashes(0x123, 0));
}

/* controls.cfg: what a player writes replaces the defaults, and the file
   written when there is none reads back as the defaults, the modern
   preset's; the presets, and a file's lines over them. */
static void test_controls(const char *work)
{
    InputButton *cross, *l2;
    InputButton defaults[INPUT_BUTTONS_MAX];
    int i;

    alphaville_controls_register();

    write_file(work, "controls.cfg",
               "# a player's\n"
               "mode = digital\n"
               "key.cross = J, Space   # two keys\n"
               "pad.cross = -lefty, a\n"
               "key.l2 = none\n"
               "throttle = none\n"
               "yaw = rightx, -leftx\n"
               "rumble = off\n"
               "key.vertices = F2, 3\n"
               "key.framerate = none\n"
               "key.menu = F10\n"
               "no.such = 1\n");
    alphaville_input_init();
    cross = input_button("cross");
    l2 = input_button("l2");
    CHECK(input_mode == INPUT_DIGITAL);
    CHECK(input_rumble_on == 0);
    CHECK(cross && cross->key_count == 2 && cross->key[0] == SDL_SCANCODE_J &&
          cross->key[1] == SDL_SCANCODE_SPACE);
    CHECK(cross && cross->pad_count == 2 && cross->padbind[0].axis == 1 &&
          cross->padbind[0].index == SDL_CONTROLLER_AXIS_LEFTY && cross->padbind[0].sign == -1 &&
          cross->padbind[1].axis == 0 && cross->padbind[1].index == SDL_CONTROLLER_BUTTON_A);
    CHECK(l2 && l2->key_count == 0);
    CHECK(input_throttle.count == 0);
    CHECK(input_yaw.count == 2 && input_yaw.axis[1] == SDL_CONTROLLER_AXIS_LEFTX &&
          input_yaw.sign[1] == -1);
    CHECK(alphaville_input_bit("cross") == 0x4000 && alphaville_input_bit("Start") == 0x0008 &&
          alphaville_input_bit("nothing") == 0);
    /* The settings' keys and the menu's. */
    CHECK(alphaville_input_hotkey(SDL_SCANCODE_F2) && strcmp(alphaville_input_hotkey(SDL_SCANCODE_F2), "vertices") == 0);
    CHECK(alphaville_input_hotkey(SDL_SCANCODE_3) && strcmp(alphaville_input_hotkey(SDL_SCANCODE_3), "vertices") == 0);
    CHECK(alphaville_input_hotkey(SDL_SCANCODE_1) == NULL);
    CHECK(alphaville_input_hotkey(SDL_SCANCODE_7) && strcmp(alphaville_input_hotkey(SDL_SCANCODE_7), "msaa") == 0);
    {
        SDL_Event e;

        memset(&e, 0, sizeof e);
        e.type = SDL_KEYDOWN;
        e.key.keysym.scancode = SDL_SCANCODE_F10;
        CHECK(alphaville_input_menu_event(&e));
        e.key.repeat = 1;
        CHECK(!alphaville_input_menu_event(&e));
        e.key.repeat = 0;
        e.key.keysym.scancode = SDL_SCANCODE_F1;
        CHECK(!alphaville_input_menu_event(&e));
        e.type = SDL_CONTROLLERBUTTONDOWN;
        e.cbutton.button = SDL_CONTROLLER_BUTTON_GUIDE;
        CHECK(alphaville_input_menu_event(&e));
    }

    /* No file: the defaults, written out; read back, the same. */
    {
        char path[1024];

        snprintf(path, sizeof path, "%s/controls.cfg", work);
        remove(path);
    }
    input_mode = INPUT_AUTO;
    input_rumble_on = 1;
    alphaville_input_init();
    memcpy(defaults, input_buttons, sizeof defaults);
    CHECK(input_button("cross")->key_count == 2 && input_button("cross")->pad_count == 1);
    alphaville_input_init();
    for (i = 0; i < INPUT_BUTTONS; i++)
    {
        CHECK(input_buttons[i].key_count == defaults[i].key_count);
        CHECK(memcmp(input_buttons[i].key, defaults[i].key, sizeof defaults[i].key) == 0);
        CHECK(input_buttons[i].pad_count == defaults[i].pad_count);
        CHECK(memcmp(input_buttons[i].padbind, defaults[i].padbind,
                     defaults[i].pad_count * sizeof(InputPadBind)) == 0);
    }
    CHECK(input_mode == INPUT_AUTO && input_rumble_on == 1);
    CHECK(alphaville_input_hotkey(SDL_SCANCODE_1) && strcmp(alphaville_input_hotkey(SDL_SCANCODE_1), "framerate") == 0);
    CHECK(alphaville_input_hotkey(SDL_SCANCODE_F2) == NULL);

    /* The new file's preset: modern, its lines there to change. */
    CHECK(input_throttle.count == 2 && input_throttle.axis[0] == SDL_CONTROLLER_AXIS_TRIGGERRIGHT &&
          input_throttle.axis[1] == SDL_CONTROLLER_AXIS_TRIGGERLEFT &&
          input_throttle.sign[1] == -1);
    CHECK(input_yaw.count == 0);
    CHECK(input_lookx.count == 1 && input_lookx.axis[0] == SDL_CONTROLLER_AXIS_RIGHTX);
    CHECK(input_looky.count == 1 && input_looky.axis[0] == SDL_CONTROLLER_AXIS_RIGHTY);
    CHECK(input_button("r1")->pad_count == 0 && input_button("r1")->key_count == 1);
    CHECK(input_button("l2")->pad_count == 1 && input_button("l2")->padbind[0].axis == 0 &&
          input_button("l2")->padbind[0].index == SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    CHECK(input_button("select")->pad_count == 2 &&
          input_button("select")->padbind[1].index == SDL_CONTROLLER_BUTTON_LEFTSTICK);
    CHECK(input_button("lookback")->pad_count == 1 &&
          input_button("lookback")->padbind[0].index == SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    CHECK(input_button("r3")->pad_count == 0);
    CHECK(alphaville_input_target_hold() == 250);
    {
        int side, updown;

        alphaville_input_look_range(&side, &updown);
        CHECK(side == 0x800 && updown == 0x400);
    }
    CHECK(alphaville_input_bit("lookback") == ALPHAVILLE_LOOK_BACK);
    CHECK(alphaville_input_bit("menu") == ALPHAVILLE_INPUT_MENU);
    {
        char path[1024], text[16384];
        FILE *f;
        size_t n;

        snprintf(path, sizeof path, "%s/controls.cfg", work);
        f = fopen(path, "r");
        n = f ? fread(text, 1, sizeof text - 1, f) : 0;
        text[n] = 0;
        if (f)
            fclose(f);
        CHECK(strstr(text, "\npreset = modern\n") != NULL);
        CHECK(strstr(text, "\n#throttle = righttrigger, -lefttrigger\n") != NULL);
        CHECK(strstr(text, "\n#key.cross = K, Space\n") != NULL);
        CHECK(strstr(text, "\n#pad.select = back, leftstick\n") != NULL);
        CHECK(strstr(text, "\n#key.lookback = Keypad 5, B\n") != NULL);
        CHECK(strstr(text, "\n#targethold = 0.25\n") != NULL);
        CHECK(strstr(text, "\n#lookside = 180\n#lookupdown = 90\n") != NULL);
    }

    /* Another preset, wherever its line is, and a line over it. */
    write_file(work, "controls.cfg",
               "targethold = 0.5\n"
               "lookside = 135\n"
               "lookupdown = 200   # past straight up: 90\n"
               "pad.lookback = y\n"
               "preset = original+camera\n");
    alphaville_input_init();
    CHECK(input_throttle.count == 0 && input_yaw.count == 0);
    CHECK(input_lookx.count == 1);
    CHECK(input_button("r1")->pad_count == 1 && input_button("l2")->pad_count == 1 &&
          input_button("l2")->padbind[0].index == SDL_CONTROLLER_AXIS_TRIGGERLEFT);
    CHECK(input_button("lookback")->pad_count == 1 &&
          input_button("lookback")->padbind[0].index == SDL_CONTROLLER_BUTTON_Y);
    CHECK(alphaville_input_target_hold() == 500);
    {
        int side, updown;

        alphaville_input_look_range(&side, &updown);
        CHECK(side == 0x600 && updown == 0x400);
    }

    /* No preset line: the original, as files had before presets. */
    write_file(work, "controls.cfg", "rumble = on\n");
    alphaville_input_init();
    CHECK(input_throttle.count == 1 && input_throttle.axis[0] == SDL_CONTROLLER_AXIS_RIGHTY &&
          input_throttle.sign[0] == -1);
    CHECK(input_yaw.count == 1 && input_lookx.count == 0 && input_looky.count == 0);
    CHECK(input_button("lookback")->pad_count == 0 && input_button("lookback")->key_count == 0);
    CHECK(input_button("select")->pad_count == 1);
    CHECK(alphaville_input_target_hold() == 0);

    /* A preset of the settings' chosen (input_preset_choose): the file's
       preset line changed, or put first where it has none, the player's
       lines kept over it; none for a name that is no preset. */
    write_file(work, "controls.cfg", "rumble = off\npad.lookback = y\n");
    input_preset_choose("modern");
    {
        char text[4096];

        read_file(work, "controls.cfg", text, sizeof text);
        CHECK(strcmp(text, "preset = modern\nrumble = off\npad.lookback = y\n") == 0);
        CHECK(input_throttle.count == 2 && input_lookx.count == 1 && input_rumble_on == 0);
        CHECK(input_button("lookback")->pad_count == 1 &&
              input_button("lookback")->padbind[0].index == SDL_CONTROLLER_BUTTON_Y);
        input_preset_choose("original");
        read_file(work, "controls.cfg", text, sizeof text);
        CHECK(strcmp(text, "preset = original\nrumble = off\npad.lookback = y\n") == 0);
        CHECK(input_throttle.count == 1 && input_throttle.axis[0] == SDL_CONTROLLER_AXIS_RIGHTY &&
              input_lookx.count == 0);
        input_preset_choose("nothing");
        read_file(work, "controls.cfg", text, sizeof text);
        CHECK(strcmp(text, "preset = original\nrumble = off\npad.lookback = y\n") == 0);
    }
}

#if SDL_VERSION_ATLEAST(2, 24, 0)
/* A game controller of SDL's own (a virtual joystick), its axes at these
   values when SDL first reads them. */
/* The axes' values a controller has when it is opened. SDL2 reads a
   controller as it opens it, and its first values are the ones it keeps
   as the axes' at rest (SDL_JoystickGetAxisInitialState); a virtual one
   is given its values in that read, by its Update. */
static SDL_JoystickID pad_opening = -1;
static const Sint16 *pad_opening_rest;
static int pad_opening_axes;
static int pad_attached; /* the controllers attached so far */

static void SDLCALL pad_update(void *userdata)
{
    SDL_Joystick *joy = pad_opening >= 0 ? SDL_JoystickFromInstanceID(pad_opening) : NULL;
    int i;

    (void)userdata;
    for (i = 0; joy && i < pad_opening_axes; i++)
        SDL_JoystickSetVirtualAxis(joy, i, pad_opening_rest[i]);
    if (joy)
        pad_opening = -1;
}

static SDL_Joystick *pad_attach(const char *name, int axes, const Sint16 *rest)
{
    SDL_VirtualJoystickDesc desc;
    SDL_Joystick *joy;
    int index, i;

    SDL_zero(desc);
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    desc.naxes = (Uint16)axes;
    desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    desc.name = name;
    /* a USB vendor and product of its own (pid.codes' test ones), as a
       real controller has: without them SDL's GUID holds the name's first
       bytes, the same for every one of these, and SDL 2.30 (Linux's) can
       give one the mapping made for another */
    desc.vendor_id = 0x1209;
    desc.product_id = (Uint16)(++pad_attached);
    desc.Update = pad_update;
    index = SDL_JoystickAttachVirtualEx(&desc);
    pad_opening = index < 0 ? -1 : SDL_JoystickGetDeviceInstanceID(index);
    pad_opening_rest = rest;
    pad_opening_axes = axes;
    joy = index < 0 ? NULL : SDL_JoystickOpen(index);
    for (i = 0; joy && i < axes; i++)
        SDL_JoystickSetVirtualAxis(joy, i, rest[i]);
    pad_opening = -1;
    return joy;
}

static void pad_detach(SDL_Joystick *joy)
{
    SDL_JoystickID id = SDL_JoystickInstanceID(joy);
    int i;

    SDL_JoystickClose(joy);
    for (i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_JoystickGetDeviceInstanceID(i) == id)
            SDL_JoystickDetachVirtual(i);
    SDL_GameControllerUpdate();
}

/* The record as the game would have it now; the buttons held, as bits. */
static unsigned int pad_read(unsigned char record[ALPHAVILLE_PAD_RECORD])
{
    SDL_GameControllerUpdate();
    alphaville_input_read(record);
    return (unsigned int)(unsigned short)~(record[2] | record[3] << 8);
}

/* The chords' clock, moved by the test (input_clock). */
static Uint32 pad_ms;

static Uint32 pad_clock(void)
{
    return pad_ms;
}

static void pad_button(SDL_Joystick *joy, int button, int down)
{
    SDL_JoystickSetVirtualButton(joy, button, (Uint8)down);
}

/* The game controller's mapping (input.c): its sticks at rest give the
   record 128 (synthetic axis values in, the record's bytes out), a stick's
   axis that rests at an end (as a trigger's does on some Android devices)
   moved or read from there; the menu's chord (back+start) kept from the
   game, a tap of one of its buttons given to it; the system's Back opens
   the menu, the controller's back button (Select) does not; and nothing
   held stays stuck after the menu has had the controller. */
static void test_pad(void)
{
    static const Sint16 desktop[6] = { 0, 0, 0, 0, -32768, -32768 };
    /* Android's order X, Y, RX, RY, Z, RZ, LTRIGGER, RTRIGGER (SDL's
       Java), on a pad whose triggers are RX, RY and its right stick Z, RZ:
       SDL's mapping puts the right stick on the triggers' axes */
    static const Sint16 android[8] = { 0, 0, -32767, -32767, 0, 0, -32767, -32767 };
    /* the right stick's Y on a trigger's axis, and no other axis */
    static const Sint16 short_of_one[4] = { 0, 0, 0, -32767 };
    unsigned char r[ALPHAVILLE_PAD_RECORD];
    unsigned int held;
    SDL_Joystick *joy;
    SDL_Event e;

    /* original: select is back, start is start; pad.menu has back+start */
    input_clock = pad_clock;
    pad_ms = 1000;
    write_file(getenv("ALPHAVILLE_PREFS"), "controls.cfg", "mode = analog\n");
    alphaville_input_init();
    CHECK(input_button("menu")->pad_count == 3 && input_button("menu")->padbind[2].with == SDL_CONTROLLER_BUTTON_START);
    CHECK(input_pad_byte(0) == 128 && input_pad_byte(-32768) == 0 && input_pad_byte(32767) == 255 &&
          input_pad_byte(-32767) == 0);

    /* a desktop's controller: as before */
    joy = pad_attach("Alphaville unit desktop", 6, desktop);
    CHECK(joy != NULL);
    if (!joy)
        return;
    pad_read(r);
    pad_read(r);
    CHECK(input_pad != NULL && input_rest_done);
    CHECK(r[1] == 0x73 && r[4] == 128 && r[5] == 128 && r[6] == 128 && r[7] == 128);
    CHECK(!input_rest_end[0] && !input_rest_end[1] && !input_rest_end[2] && !input_rest_end[3]);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTY, -32768);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTX, 32767);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_RIGHTY, 16384);
    pad_read(r);
    CHECK(r[7] == 0 && r[6] == 255 && r[5] == 192 && r[4] == 128);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTY, 0);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTX, 0);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_RIGHTY, 0);
    pad_read(r);
    CHECK(r[4] == 128 && r[5] == 128 && r[6] == 128 && r[7] == 128);

    /* the chord: neither button the game's; held half a second, the menu */
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    pad_button(joy, SDL_CONTROLLER_BUTTON_BACK, 1);
    pad_button(joy, SDL_CONTROLLER_BUTTON_START, 1);
    held = pad_read(r);
    CHECK(!(held & 0x0009));
    CHECK(SDL_PeepEvents(&e, 1, SDL_GETEVENT, input_menu_type, input_menu_type) == 0);
    pad_ms += INPUT_CHORD_HOLD + 50;
    held = pad_read(r);
    CHECK(!(held & 0x0009));
    CHECK(SDL_PeepEvents(&e, 1, SDL_GETEVENT, input_menu_type, input_menu_type) == 1 && alphaville_input_menu_event(&e));
    pad_ms += INPUT_CHORD_HOLD + 50;
    pad_read(r);
    CHECK(SDL_PeepEvents(&e, 1, SDL_GETEVENT, input_menu_type, input_menu_type) == 0); /* once a hold */
    pad_button(joy, SDL_CONTROLLER_BUTTON_START, 0);
    held = pad_read(r);
    CHECK(!(held & 0x0009)); /* back, still held, stays from the game */
    pad_button(joy, SDL_CONTROLLER_BUTTON_BACK, 0);
    held = pad_read(r);
    CHECK(!(held & 0x0009));

    /* start tapped: the game has it a moment after it is let go */
    pad_button(joy, SDL_CONTROLLER_BUTTON_START, 1);
    held = pad_read(r);
    CHECK(!(held & 0x0008));
    pad_button(joy, SDL_CONTROLLER_BUTTON_START, 0);
    held = pad_read(r);
    CHECK(held & 0x0008);
    pad_ms += INPUT_CHORD_TAP + 30;
    held = pad_read(r);
    CHECK(!(held & 0x0008));
    /* held alone: the game's after the wait */
    pad_button(joy, SDL_CONTROLLER_BUTTON_BACK, 1);
    pad_read(r);
    pad_ms += INPUT_CHORD_GRACE + 30;
    held = pad_read(r);
    CHECK(held & 0x0001);
    pad_button(joy, SDL_CONTROLLER_BUTTON_BACK, 0);
    held = pad_read(r);
    CHECK(!(held & 0x0001));

    /* the system's Back opens the menu; the controller's back (Select) and
       start alone do not */
    SDL_zero(e);
    e.type = SDL_KEYDOWN;
    e.key.keysym.scancode = SDL_SCANCODE_AC_BACK;
    CHECK(alphaville_input_menu_event(&e));
    SDL_zero(e);
    e.type = SDL_CONTROLLERBUTTONDOWN;
    e.cbutton.button = SDL_CONTROLLER_BUTTON_BACK;
    CHECK(!alphaville_input_menu_event(&e));
    e.cbutton.button = SDL_CONTROLLER_BUTTON_START;
    CHECK(!alphaville_input_menu_event(&e));

    /* the menu has the controller: nothing for the game; cross held as it
       closes stays from the game until let go */
    alphaville_input_block(1);
    pad_button(joy, SDL_CONTROLLER_BUTTON_A, 1);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTX, 32767);
    held = pad_read(r);
    CHECK(held == 0 && r[6] == 128);
    CHECK(!alphaville_input_pad_idle());
    alphaville_input_block(0);
    held = pad_read(r);
    CHECK(!(held & 0x4000) && r[6] == 255);
    pad_button(joy, SDL_CONTROLLER_BUTTON_A, 0);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTX, 0);
    held = pad_read(r);
    CHECK(held == 0 && alphaville_input_pad_idle());
    pad_button(joy, SDL_CONTROLLER_BUTTON_A, 1);
    held = pad_read(r);
    CHECK(held & 0x4000);
    pad_button(joy, SDL_CONTROLLER_BUTTON_A, 0);
    pad_read(r);
    pad_detach(joy);
    pad_read(r);
    CHECK(input_pad == NULL);

    /* Android's triggers where SDL puts the right stick: the sticks moved
       to the axes that rest in the middle, the triggers to theirs */
    joy = pad_attach("Alphaville unit android", 8, android);
    CHECK(joy != NULL);
    if (!joy)
        return;
    pad_read(r);
    CHECK(input_rest_done);
    /* the next move's values (SDL 3 recentres the axes as the mapping
       changes; Android sends every axis with each move) */
    {
        int i;

        for (i = 0; i < 8; i++)
            SDL_JoystickSetVirtualAxis(joy, i, (Sint16)(android[i] + 1));
        pad_read(r);
        for (i = 0; i < 8; i++)
            SDL_JoystickSetVirtualAxis(joy, i, android[i]);
    }
    pad_read(r);
    CHECK(input_rest_done && r[4] == 128 && r[5] == 128 && r[6] == 128 && r[7] == 128);
    CHECK(!input_rest_end[2] && !input_rest_end[3]);
    SDL_JoystickSetVirtualAxis(joy, 4, 32767); /* Z: the right stick's X */
    SDL_JoystickSetVirtualAxis(joy, 5, -32768); /* RZ: its Y */
    SDL_JoystickSetVirtualAxis(joy, 2, 32767);  /* RX: the left trigger pulled */
    pad_read(r);
    CHECK(r[4] == 255 && r[5] == 0);
    CHECK(SDL_GameControllerGetAxis(input_pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 30000 &&
          SDL_GameControllerGetAxis(input_pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) < 1000);
    pad_detach(joy);
    pad_read(r);

    /* no axis to move it to: read from its end */
    joy = pad_attach("Alphaville unit short", 4, short_of_one);
    CHECK(joy != NULL);
    if (!joy)
        return;
    pad_read(r);
    pad_read(r);
    CHECK(input_rest_done && input_rest_end[3] == -32767 && !input_rest_end[2]);
    CHECK(r[4] == 128 && r[5] == 128);
    SDL_JoystickSetVirtualAxis(joy, 3, 32767);
    pad_read(r);
    CHECK(r[5] == 255);
    SDL_JoystickSetVirtualAxis(joy, 3, 0);
    pad_read(r);
    CHECK(r[5] == 191);
    SDL_JoystickSetVirtualAxis(joy, 3, -32767);
    pad_read(r);
    CHECK(r[5] == 128);
    pad_detach(joy);
    pad_read(r);
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    input_clock = input_clock_blanks;
}
#else
static void test_pad(void)
{
}
#endif

/* The logic's clock (src/game/clock.h) over 3000 game steps, in logic
   steps of dt = num/den, the count stepped as the game steps its own: in
   the logic step that completes a game step. */
static void clock_run(int num, int den)
{
    enum { STEPS = 3000, PERIOD = 7, OFFSET = 3 };
    int count = 0, at_90 = 0, every = 0, every_30 = 0, steps = 0;
    int shares_ok = 1, counts_ok = 1, times_ok = 1, late_ok = 1;
    int n, d;

    alphaville_clock_reset();
    while (count < STEPS)
    {
        int whole = alphaville_clock_begin(num, den);
        double t = alphaville_clock_time();
        int e = alphaville_clock_every(count, 30, 0);

        /* the count is the whole part of the clock's time */
        if (count != (int)t)
            counts_ok = 0;
        if (alphaville_clock_crossed(count, 90))
        {
            at_90++;
            /* within a logic step of the 30 a second game's time */
            if (t < 90 || t >= 90 + (double)num / den)
                late_ok = 0;
        }
        every += alphaville_clock_every(count, PERIOD, OFFSET);
        every_30 += e;
        /* a multiple of 30 is crossed in the step it lies in */
        if (e)
        {
            double m = 30 * ceil(t / 30);

            if (m < t || m >= t + (double)num / den)
                times_ok = 0;
        }
        if (alphaville_clock_share(4096) < 0 || alphaville_clock_share(4096) >= 4096)
            shares_ok = 0;
        alphaville_clock_end();
        count += whole;
        steps++;
        if (alphaville_clock_time() != t + (double)num / den && den == 2)
            times_ok = 0;
    }
    alphaville_clock_dt(&n, &d);
    CHECK(n == num && d == den);
    CHECK(counts_ok);
    CHECK(shares_ok);
    CHECK(times_ok);
    CHECK(late_ok);
    /* a time is crossed once, whatever the steps' length */
    CHECK(at_90 == 1);
    /* the logic steps add up to the game's exactly */
    CHECK(num > den || (long long)steps * num == (long long)STEPS * den);
    /* the times with (count + 3) % 7 == 0 below the end, each once */
    {
        int want = 0, c;

        for (c = 0; c < count; c++)
            want += (c + OFFSET) % PERIOD == 0;
        CHECK(every == want || (num > den && every >= want && every <= want + 1));
        CHECK(every_30 == (count + 29) / 30 || num > den);
    }
}

/* The display's frames (alphaville_clock_frame): what a frame's time is
   taken as, and a run of frames of varying lengths, the display's rate
   changed mid-way, on the clock: the count the whole part of its time,
   each whole time crossed once, the steps adding up to the frames' times
   but for what was let go, and the gate (alphaville_clock_whole, given
   the next step's length) telling ahead every step that completes a game
   step. */
static void test_clock_frames(void)
{
    int num, den, k, i;
    int count = 0, crossed = 0, told = 1, counts_ok = 1, back = 0;
    double last = 0, sum = 0, let_go = 0;
    unsigned int seed = 12345;
    int nums[4000], dens[4000];

    /* on time, within a tenth of the period: 30/rate exactly */
    CHECK(alphaville_clock_frame(1.0 / 144, 144, &num, &den) == ALPHAVILLE_FRAME_ON_TIME);
    CHECK(num == 30 * 64 && den == 144 * 64);
    CHECK(alphaville_clock_frame(1.04 / 144, 144, &num, &den) == ALPHAVILLE_FRAME_ON_TIME && num == 30 * 64);
    CHECK(alphaville_clock_frame(1.0 / 165, 165, &num, &den) == ALPHAVILLE_FRAME_ON_TIME && num * 11 == den * 2);
    /* two frames dropped: three of the display's, measured */
    k = alphaville_clock_frame(3.0 / 144, 144, &num, &den);
    CHECK(k == ALPHAVILLE_FRAME_MEASURED && num == 3 * 30 * 64);
    /* a hitch longer than a game step: one game step */
    CHECK(alphaville_clock_frame(0.08, 144, &num, &den) == ALPHAVILLE_FRAME_CAPPED && num == den);
    /* a wait of more than four game steps (the window moved): a frame */
    CHECK(alphaville_clock_frame(0.5, 144, &num, &den) == ALPHAVILLE_FRAME_WAIT && num == 30 * 64);
    CHECK(alphaville_clock_frame(0, 60, &num, &den) == ALPHAVILLE_FRAME_WAIT && num * 2 == den);
    /* no time at all: the shortest step */
    CHECK(alphaville_clock_frame(0.0001, 144, &num, &den) == ALPHAVILLE_FRAME_SHORTEST_KIND);
    CHECK(num * ALPHAVILLE_FRAME_SHORTEST == den);
    /* a display of 25 a second: a game step each, the game slower */
    alphaville_clock_frame(1.0 / 25, 25, &num, &den);
    CHECK(num == den);

    /* A run of 4000 frames, 144 a second and then 60, jittered. */
    for (i = 0; i < 4000; i++)
    {
        double u, t;

        seed = seed * 1103515245u + 12345u;
        u = (seed >> 8) / 16777216.0;
        t = (i < 2000 ? 1.0 / 144 : 1.0 / 60) * (u < 0.1 ? 2.5 : u < 0.2 ? 0.3 : 0.9 + 0.2 * u);
        if (i % 700 == 0)
            t = 0.07;
        k = alphaville_clock_frame(t, i < 2000 ? 144 : 60, &nums[i], &dens[i]);
        sum += t;
        if (k == ALPHAVILLE_FRAME_CAPPED)
            let_go += t - 1.0 / 30;
    }
    alphaville_clock_reset();
    for (i = 0; i < 4000; i++)
    {
        int whole = alphaville_clock_begin(nums[i], dens[i]);
        double t = alphaville_clock_time();

        if (t < last - 1e-12)
            back = 1;
        if (count != (int)t)
            counts_ok = 0;
        crossed += alphaville_clock_crossed(count, 300);
        alphaville_clock_end();
        count += whole;
        last = alphaville_clock_time();
        /* told ahead: a step completes a game step when the step before
           said it would, given its length */
        if (i + 1 < 4000 && (alphaville_clock_whole(nums[i + 1], dens[i + 1]) > 0) !=
                                (alphaville_clock_time() + (double)nums[i + 1] / dens[i + 1] >= count + 1 - 1e-9))
            told = 0;
    }
    CHECK(!back);
    CHECK(counts_ok);
    CHECK(crossed == 1);
    CHECK(told);
    /* the clock's time is the steps' added up, to a part of the change
       of rate's rounding; and the frames' times less what the hitches let
       go, to the tenth a frame on time is taken to be the display's */
    {
        double steps = 0;

        for (i = 0; i < 4000; i++)
            steps += (double)nums[i] / dens[i];
        CHECK(fabs(alphaville_clock_time() - steps) <= 1.0 / (60 * 64) + 1e-9);
        CHECK(fabs(alphaville_clock_time() - (sum - let_go) * 30) < 0.05 * steps);
    }
    alphaville_clock_reset();
}

static void test_clock(void)
{
    int count, whole;

    /* Steps of 1: the game's own tests on its counts, and no fraction. */
    alphaville_clock_reset();
    for (count = 0; count < 200; count++)
    {
        whole = alphaville_clock_begin(1, 1);
        CHECK(whole == 1);
        CHECK(alphaville_clock_crossed(count, 120) == (count == 120));
        CHECK(alphaville_clock_every(count, 8, 0) == ((count & 7) == 0));
        CHECK(alphaville_clock_every(count, 9, 5) == ((count + 5) % 9 == 0));
        CHECK(alphaville_clock_every(count, 2, 1) == (count & 1));
        CHECK(alphaville_clock_share(4096) == 0);
        CHECK(alphaville_clock_time() == count);
        alphaville_clock_end();
    }
    /* Outside a step nothing is crossed. */
    CHECK(!alphaville_clock_crossed(200, 200));
    CHECK(alphaville_clock_every(200, 8, 0) == 0);

    /* 60, 144, 120, 240 and 50 a second, and steps longer than the
       game's (20 a second, and 24). */
    clock_run(1, 2);
    clock_run(5, 24);
    clock_run(1, 4);
    clock_run(1, 8);
    clock_run(3, 5);
    clock_run(3, 2);
    clock_run(5, 4);

    /* Half steps: the game's step in every second one, the share of a
       frame between at a half. */
    alphaville_clock_reset();
    CHECK(alphaville_clock_whole(1, 2) == 0 && alphaville_clock_whole(3, 2) == 1);
    CHECK(alphaville_clock_begin(1, 2) == 0);
    CHECK(alphaville_clock_crossed(0, 0) && alphaville_clock_share(4096) == 2048);
    /* the step after this one completes a game step; one of 5/2 from
       there, three */
    CHECK(alphaville_clock_whole(1, 2) == 1 && alphaville_clock_whole(5, 2) == 3);
    alphaville_clock_end();
    CHECK(alphaville_clock_whole(1, 2) == 1 && alphaville_clock_whole(1, 4) == 0);
    CHECK(alphaville_clock_begin(1, 2) == 1);
    CHECK(!alphaville_clock_crossed(0, 0) && !alphaville_clock_crossed(0, 1));
    CHECK(alphaville_clock_share(4096) == 0 && alphaville_clock_time_end() == 1);
    alphaville_clock_end();
    CHECK(alphaville_clock_begin(1, 2) == 0 && alphaville_clock_crossed(1, 1));
    alphaville_clock_end();
    /* The step's parts changed mid-way: the fraction kept (a half, as 12
       of 24), a step of 3 game steps completes three. */
    CHECK(alphaville_clock_begin(5, 24) == 0 && alphaville_clock_share(24) == 17);
    alphaville_clock_end();
    CHECK(alphaville_clock_begin(3, 1) == 3);
    alphaville_clock_end();
    alphaville_clock_reset();
}

/* What the clock runs (src/game/timed.h): a game of three counts stepped
   by the clock in logic steps of num/den, with something done on the mode's
   steps where (count + 3) % 7 == 0 and at the phase's step 90, by the
   converted code when the time is open and by the game's own step
   otherwise. The game pauses for a while at the mode's step 400 and sets
   the phase's count to 0 at its step 250, in its step, as the flight does. */
static int timed_done[4096], timed_at_90, timed_hook, timed_place, timed_late;
static double timed_t, timed_dt;

static void timed_hook_run(void)
{
    int n;

    for (n = 0; n < 4096; n++)
    {
        if ((n + 3) % 7 == 0 && alphaville_timed_crossed(ALPHAVILLE_TIMED_MODE, n))
        {
            CHECK(alphaville_timed_every(ALPHAVILLE_TIMED_MODE, 7, 3));
            timed_done[n]++;
            timed_hook++;
            /* in the logic step that holds the time */
            if (n < timed_t || n >= timed_t + timed_dt)
                timed_late++;
        }
    }
    if (alphaville_timed_crossed(ALPHAVILLE_TIMED_PHASE, 90))
        timed_at_90++;
}

static void timed_run(int num, int den)
{
    enum { STEPS = 3000 };
    int counts[ALPHAVILLE_TIMED_COUNTS] = { 0, 0, 0 };
    int paused = 0, pause_left = 9, phases = 0, n, k;

    alphaville_clock_reset();
    alphaville_timed_reset();
    memset(timed_done, 0, sizeof timed_done);
    timed_at_90 = timed_hook = timed_place = timed_late = 0;
    timed_dt = (double)num / den;
    while (counts[0] < STEPS)
    {
        int whole = alphaville_clock_begin(num, den);

        /* the count's time: the clock goes on while the game is paused */
        timed_t = alphaville_clock_time();
        timed_t = counts[0] + (timed_t - floor(timed_t));
        alphaville_timed_before(counts, whole, paused);
        timed_hook_run();
        for (k = 0; k < whole; k++)
        {
            /* the game's step */
            paused = counts[0] == 400 && pause_left-- > 0;
            if (!paused)
            {
                n = counts[0];
                if ((n + 3) % 7 == 0 && !alphaville_timed_served(ALPHAVILLE_TIMED_MODE, n))
                {
                    timed_done[n]++;
                    timed_place++;
                }
                if (counts[1] == 90 && !alphaville_timed_served(ALPHAVILLE_TIMED_PHASE, 90))
                    timed_at_90++;
                counts[0]++;
                counts[1]++;
                counts[2]++;
                if (counts[1] == 250)
                {
                    counts[1] = 0;
                    phases++;
                }
            }
            if (k == 0)
            {
                alphaville_timed_after(counts);
                timed_hook_run();
            }
        }
        alphaville_timed_close();
        CHECK(!alphaville_timed_crossed(ALPHAVILLE_TIMED_MODE, counts[0]));
        alphaville_clock_end();
    }
    /* each time once, by the clock or by the game's step */
    for (n = 0; n < STEPS; n++)
    {
        if (timed_done[n] != ((n + 3) % 7 == 0))
            break;
    }
    CHECK(n == STEPS);
    CHECK(timed_at_90 == phases + (counts[1] > 90));
    CHECK(timed_late == 0 || num > den);
    if (num == den)
        CHECK(timed_hook == 0); /* steps of 1: all the game's own */
    else if (num < den)
        CHECK(timed_place == 0); /* shorter: all by the clock */
}

static void test_timed(void)
{
    timed_run(1, 1);
    timed_run(1, 2);
    timed_run(5, 24);
    timed_run(1, 4);
    timed_run(1, 8);
    timed_run(3, 5);
    timed_run(3, 2);
    timed_run(5, 4);
    timed_run(2, 1);
    timed_run(5, 2);
}

/* Finer state (src/game/fine.h): a game of one thing with a place moved by
   a velocity that gravity adds to each step, a place moved evenly, an
   angle kept under 4096 and a fade held at 0, stepped by the clock in
   logic steps of num/den as the port steps the flight's (up to the whole
   time, the game's step, seated, on past it). The game pauses for a while
   at its step 40, and the thing is replaced by a new one at step 100. */
static void fine_run(int num, int den)
{
    enum { STEPS = 300, GRAVITY = 0x744 };
    static int places[STEPS + 2];
    AlphavilleFine q;
    AlphavilleFineSeat v[4];
    int x = 1000, vx = -70000, y = 5, angle = 4000, fade = 0x8000;
    int count = 0, pause_left = 7, stood = 0, owed, off = 0, uneven = 0, behind = 0;
    double dt = (double)num / den, most = 0;

    memset(&q, 0, sizeof q);
    memset(v, 0, sizeof v);
    alphaville_clock_reset();
    alphaville_fine_reset();
    while (count < STEPS)
    {
        int whole = alphaville_clock_begin(num, den);
        int past_num, past_den, paused = 0;
        double before[4], t = alphaville_fine_time();
        int was = q.live;

        alphaville_clock_past(&past_num, &past_den);
        memcpy(before, q.at, sizeof before);
        /* not while the game stands: its counts and its things wait */
        if (!whole && q.live && !stood)
        {
            alphaville_fine_advance(dt);
            alphaville_fine_move(&q);
            /* by the step's share of the amount: the gravity's part is
               GRAVITY dt dt / 2 */
            if (fabs(q.at[1] - before[1] - dt * 300000) > 1e-6 ||
                fabs(q.at[0] - before[0] - dt * (q.rate[0] - GRAVITY * dt / 2)) > 1e-6)
                uneven++;
        }
        for (owed = whole; owed > 0; owed--)
        {
            int values[4], same = count != 100;

            paused = stood = count == 40 && pause_left-- > 0;
            if (paused)
                break;
            alphaville_fine_advance(alphaville_fine_left());
            alphaville_fine_move(&q);
            /* the game's step */
            if (count == 100)
            {
                x = -5000000;
                vx = 123456;
            }
            x += vx;
            vx += GRAVITY;
            y += 300000;
            angle += 0x60;
            if (angle >= 0x1000)
                angle &= 0xFFF;
            fade -= 0x700;
            if (fade < 0)
                fade = 0;
            count++;
            places[count] = x;
            values[0] = x;
            values[1] = y;
            values[2] = angle;
            values[3] = fade;
            if (q.live && same)
            {
                double error;

                if (!alphaville_fine_landed(&q, values, &error))
                    off++;
                if (error > most)
                    most = error;
            }
            v[0].at = x;
            v[0].step = vx;
            v[0].gain = GRAVITY;
            v[1].at = y;
            v[1].step = 300000;
            v[2].at = angle;
            v[2].step = 0x60;
            v[2].wrap = 0x1000;
            v[3].at = fade;
            v[3].step = -0x700;
            v[3].limited = 1;
            alphaville_fine_seat(&q, same, 4, v);
            if (owed == 1 && past_num)
            {
                alphaville_fine_advance((double)past_num / past_den);
                alphaville_fine_move(&q);
            }
        }
        /* never a whole game step's amount in a shorter logic step */
        if (num < den && was && count != 101 && !paused &&
            fabs(q.at[1] - before[1]) > 300000 * (alphaville_fine_time() - t) + 1e-6)
            uneven++;
        /* a game step behind, the place is between the game's two before */
        if (q.live && count > 2 && count != 101 && count != 102 && !stood)
        {
            double out[4], back = alphaville_fine_time() - 1.0, part = back - floor(back);
            int n = (int)floor(back);
            double lo = places[n], hi = places[n + 1];

            alphaville_fine_at(&q, back, out);
            /* (by a gravity's worth where the velocity turns round) */
            if (out[0] < (lo < hi ? lo : hi) - GRAVITY || out[0] > (lo < hi ? hi : lo) + GRAVITY)
                behind++;
            if (part == 0 && out[0] != places[n])
                behind++;
        }
        alphaville_clock_end();
    }
    CHECK(off == 0);
    CHECK(most < 1e-3);
    CHECK(uneven == 0);
    CHECK(behind == 0);
    CHECK(fade == 0 && q.at[3] == 0);
}

static void test_fine(void)
{
    AlphavilleFine q;
    AlphavilleFineSeat v = { 0 };
    double out[1];

    fine_run(1, 1);
    fine_run(1, 2);
    fine_run(5, 24);
    fine_run(1, 4);
    fine_run(1, 16);
    fine_run(3, 5);
    fine_run(3, 2);
    fine_run(5, 2);

    /* a thing made at a whole time is there from then: before, where it
       was made; after the last kept, where it is */
    memset(&q, 0, sizeof q);
    alphaville_fine_reset();
    alphaville_fine_advance(1.0);
    v.at = 100;
    v.step = 40;
    alphaville_fine_seat(&q, 0, 1, &v);
    alphaville_fine_advance(0.25);
    alphaville_fine_move(&q);
    CHECK(alphaville_fine_time() == 1.25 && alphaville_fine_left() == 0.75 && q.at[0] == 110);
    CHECK(!alphaville_fine_at(&q, 0.5, out) && out[0] == 100);
    CHECK(alphaville_fine_at(&q, 1.125, out) && out[0] == 105);
    CHECK(!alphaville_fine_at(&q, 2.0, out) && out[0] == 110);
    /* a part past the whole time stops on it */
    alphaville_fine_advance(0.9);
    alphaville_fine_move(&q);
    CHECK(alphaville_fine_time() == 2.0 && q.at[0] == 140 && alphaville_fine_left() == 1.0);
    alphaville_fine_drop(&q);
    alphaville_fine_advance(0.5);
    alphaville_fine_move(&q);
    CHECK(q.at[0] == 140);
    alphaville_fine_reset();
}

/* Turns in finer state (src/game/turn.h): a game step's turn, as the game
   makes it from three whole angles (yaw * pitch * roll, in the aircraft's
   own axes), shared among logic steps: the shares one after the other are
   the turn, each the same axis and its share of the angle; the game's
   matrices and angles come back from the quaternion to their rounding. */
static double turn_apart(AlphavilleTurn a, AlphavilleTurn b)
{
    return alphaville_turn_angle(alphaville_turn_step(a, b));
}

static void turn_run(int num, int den)
{
    /* an attitude, and a step's turn of 7, -3 and 31 angle units */
    AlphavilleTurn at = alphaville_turn_of_angles(-300, 1700, 950);
    AlphavilleTurn step = alphaville_turn_of_angles(7, -3, 31);
    AlphavilleTurn whole = alphaville_turn_then(at, step), q = at, sum = alphaville_turn_none();
    double angle = alphaville_turn_angle(step), had = 0;
    int k, steps = (den + num - 1) / num;

    for (k = 0; k < steps; k++)
    {
        double part = k + 1 < steps ? (double)num / den : 1 - had;
        AlphavilleTurn before = q;

        sum = alphaville_turn_then(sum, alphaville_turn_part(step, part));
        q = alphaville_turn_then(at, sum);
        had += part;
        /* each share its part of the angle, never the whole turn at once */
        CHECK(fabs(turn_apart(before, q) - part * angle) < 1e-6);
    }
    CHECK(turn_apart(q, whole) < 1e-6);
}

static void test_turn(void)
{
    AlphavilleTurn q = alphaville_turn_of_angles(-300, 1700, 950), r;
    double pitch, yaw, roll, m[3][3];
    int wide[9], back[9], k;

    turn_run(1, 1);
    turn_run(1, 2);
    turn_run(5, 24);
    turn_run(1, 16);
    turn_run(3, 5);

    /* the angles come back, and the matrix is the game's: yaw about y,
       then pitch about x, then roll about z (mat_from_angles) */
    alphaville_turn_angles(q, &pitch, &yaw, &roll);
    CHECK(fabs(pitch + 300) < 1e-6 && fabs(yaw - 1700) < 1e-6 && fabs(roll - 950) < 1e-6);
    alphaville_turn_to(alphaville_turn_of_angles(0, 1024, 0), m);
    CHECK(fabs(m[0][2] - 1) < 1e-9 && fabs(m[2][0] + 1) < 1e-9 && fabs(m[1][1] - 1) < 1e-9);
    alphaville_turn_to(alphaville_turn_of_angles(1024, 0, 0), m);
    CHECK(fabs(m[1][2] + 1) < 1e-9 && fabs(m[2][1] - 1) < 1e-9);
    alphaville_turn_to(alphaville_turn_of_angles(0, 0, 1024), m);
    CHECK(fabs(m[0][1] + 1) < 1e-9 && fabs(m[1][0] - 1) < 1e-9);

    /* through the game's whole units and back: within their rounding */
    alphaville_turn_to_ints(q, wide, 0x4000);
    r = alphaville_turn_from_ints(wide, 0x4000);
    CHECK(turn_apart(q, r) < 0.1);
    alphaville_turn_to_ints(r, back, 0x4000);
    for (k = 0; k < 9; k++)
        CHECK(abs(back[k] - wide[k]) <= 1);

    /* the short way: a turn of nearly a whole turn is the small one back */
    CHECK(fabs(alphaville_turn_angle(alphaville_turn_of_angles(0, 4000, 0)) - 96) < 1e-6);
    alphaville_turn_angles(alphaville_turn_part(alphaville_turn_of_angles(0, 4000, 0), 0.5), &pitch, &yaw, &roll);
    CHECK(fabs(yaw + 48) < 1e-6);
    /* no turn has no axis: its parts are none */
    CHECK(alphaville_turn_angle(alphaville_turn_part(alphaville_turn_none(), 0.3)) == 0);
    /* straight up: the yaw holds the turn about the vertical */
    alphaville_turn_angles(alphaville_turn_of_angles(-1024, 500, 0), &pitch, &yaw, &roll);
    CHECK(fabs(pitch + 1024) < 1e-3 && fabs(yaw - 500) < 1e-3 && roll == 0);

    /* an ease's parts keep what the whole step keeps */
    CHECK(fabs(alphaville_fine_eased(2.0 / 3, 0.5) * alphaville_fine_eased(2.0 / 3, 0.5) - 2.0 / 3) < 1e-12);
}

/* libgte's math as the console has it (PsyCross's src/psx/LIBGTE.C): the
   numbers the game's own code reaches, which steer its actors. catan is
   Sony's twelve CORDIC steps (Bellissima's src/dat00/libgpu.c, which
   matches the console's), not ratan2's table: 1 at 0, and a tangent past
   the steps' range wraps as the console's sums do. The RotMatrix family
   reads rcossin_tbl, whose cosine of 45 degrees is 2892 where rsin's sine
   is 2896. VectorNormal is the GTE's: whole numbers by inv_sqrt_tbl, each
   component taken as 16 bits. */
static void test_gte(void)
{
    static const int tangent[][2] = {
        {0, 1}, {1, 1}, {-1, -1}, {4096, 511}, {-4096, -511}, {2048, 301},
        {40960, 959}, {-123456, -1001}, {0x7FFFFFFF, 493},
    };
    static const int normal[][6] = {
        {1000, 0, 0, 4095, 0, 0},
        {3000, 4000, 0, 2461, 3282, 0},
        {-300, 200, -100, -3292, 2194, -1098},
        {70000, 0, 0, 4095, 0, 0},
        {1, 1, 1, 2364, 2364, 2364},
    };
    SVECTOR r = {0, 512, 0, 0};
    MATRIX m;
    VECTOR v, n;
    size_t i;

    for (i = 0; i < sizeof tangent / sizeof tangent[0]; i++)
        CHECK(catan(tangent[i][0]) == tangent[i][1]);

    CHECK(rsin(512) == 2896 && rcos(512) == 2896 && rsin(-512) == -2896 && rcos(-1536) == -2896);
    CHECK(rsin(1024) == 4096 && rcos(2048) == -4096 && rsin(-4096) == 0);

    RotMatrixYXZ(&r, &m);
    CHECK(m.m[0][0] == 2892 && m.m[0][2] == 2896 && m.m[2][0] == -2896 && m.m[2][2] == 2892);
    CHECK(m.m[1][1] == 4096 && m.m[1][0] == 0 && m.m[1][2] == 0);
    RotMatrix(&r, &m);
    CHECK(m.m[0][0] == 2892 && m.m[0][2] == 2896 && m.m[2][0] == -2896 && m.m[2][2] == 2892);
    r.vx = 512;
    r.vy = 0;
    RotMatrix(&r, &m);
    /* -(4096 * 2896) >> 12, the library's order */
    CHECK(m.m[1][2] == -2896 && m.m[2][1] == 2896 && m.m[1][1] == 2892);

    for (i = 0; i < sizeof normal / sizeof normal[0]; i++)
    {
        v.vx = normal[i][0];
        v.vy = normal[i][1];
        v.vz = normal[i][2];
        VectorNormal(&v, &n);
        CHECK(n.vx == normal[i][3] && n.vy == normal[i][4] && n.vz == normal[i][5]);
    }
}

static uint64_t bits_of(double d)
{
    uint64_t u;

    memcpy(&u, &d, sizeof u);
    return u;
}

/* The port's own sine, cosine, arctangent and power (src/game/fmath.c),
   which every platform computes to the same bits: these bits, worked out
   once, on every platform the unit test runs on (CI's Linux and Windows
   too); a build that fused a multiply and an add, or a C library's
   function in their place, gives others. And near the C library's: the
   sine and cosine within 2.5e-16 over a hundred turns either way, the
   arctangent within 4 units in the last place, the power within 32. */
static void test_fmath(void)
{
    static const struct { double x; uint64_t s, c; } trig[] = {
        {1, 0x3FEAED548F090CEEULL, 0x3FE14A280FB5068CULL},
        {-2.5, 0xBFE326AF0DCFCAB0ULL, 0xBFE9A2F7EF858B7DULL},
        {100.3, 0xBFCD4D2653B399CEULL, 0x3FEF267825DDB65FULL},
        {0.001, 0x3F50624DA5218A62ULL, 0x3FEFFFFEF390876CULL},
        {3.14159, 0x3EC6428A6AA44CD1ULL, 0xBFEFFFFFFFFF8420ULL},
        {-1000.25, 0xBFEE1702343C0531ULL, 0x3FD5C7D948A31CF2ULL},
    };
    static const struct { double y, x; uint64_t a; } arc[] = {
        {1, 2, 0x3FDDAC670561BB4EULL},
        {-3, -0.5, 0xBFFBC66E44CBC074ULL},
        {0.1, 7, 0x3F8D4151B1F50976ULL},
        {5, -1e-3, 0x3FF922CD0B5B5711ULL},
        {-0.0, -1, 0xC00921FB54442D18ULL},
        {2, 0, 0x3FF921FB54442D18ULL},
    };
    static const struct { double a, b; uint64_t p; } power[] = {
        {2.0 / 3.0, 0.5, 0x3FEA20BD700C2C3EULL},
        {2.0 / 3.0, 0.125, 0x3FEE6B26618D4B47ULL},
        {0.9, 7.25, 0x3FDDD0B2EDD48058ULL},
        {1e-6, 0.3, 0x3F903AB3D12BC2C6ULL},
    };
    double worst_trig = 0, worst_arc = 0, worst_pow = 0;
    size_t i;
    int n;

    for (i = 0; i < sizeof trig / sizeof trig[0]; i++)
        CHECK(bits_of(alphaville_sin(trig[i].x)) == trig[i].s && bits_of(alphaville_cos(trig[i].x)) == trig[i].c);
    for (i = 0; i < sizeof arc / sizeof arc[0]; i++)
        CHECK(bits_of(alphaville_atan2(arc[i].y, arc[i].x)) == arc[i].a);
    for (i = 0; i < sizeof power / sizeof power[0]; i++)
        CHECK(bits_of(alphaville_pow(power[i].a, power[i].b)) == power[i].p);

    for (n = 0; n < 200000; n++)
    {
        /* a sweep of the plane and a hundred turns, the same everywhere */
        double t = (n - 100000) * 0.00631;
        double x = (n % 977 - 488) * 0.37, y = (n % 613 - 306) * 0.53;
        double a = (n % 1000 + 1) * 0.001, b = (n % 37) * 0.25;
        double d, e;

        d = fabs(alphaville_sin(t) - sin(t)) + fabs(alphaville_cos(t) - cos(t));
        worst_trig = d > worst_trig ? d : worst_trig;
        e = atan2(y, x);
        d = e != 0 ? fabs(alphaville_atan2(y, x) - e) / (fabs(e) * 2.220446049250313e-16) : fabs(alphaville_atan2(y, x));
        worst_arc = d > worst_arc ? d : worst_arc;
        e = pow(a, b);
        d = fabs(alphaville_pow(a, b) - e) / (e * 2.220446049250313e-16);
        worst_pow = d > worst_pow ? d : worst_pow;
    }
    CHECK(worst_trig < 2.5e-16);
    CHECK(worst_arc < 4);
    CHECK(worst_pow < 32);
}

/* SetDrawEnv's packet as the console's libgpu builds it (Bellissima's
   libgpu.c, and a GPU dump of the console's flight): the clip area, the
   offset, the drawing mode, the texture window, the mask, and with isbg a
   TILE of the background colour over the clip area, relative to the
   offset. The flight's lower buffer with mission 16's colour. */
static void test_draw_env(void)
{
    DRAWENV env;
    DR_ENV packet;

    SetDefDrawEnv(&env, 0, 240, 320, 240);
    env.isbg = 1;
    env.r0 = 0x16;
    env.g0 = 0x27;
    env.b0 = 0x28;
    SetDrawEnv(&packet, &env);
    CHECK(getlen(&packet) == 9);
    CHECK(packet.code[0] == 0xE303C000u);  /* clip from 0,240 */
    CHECK(packet.code[1] == 0xE4077D3Fu);  /* clip to 319,479 */
    CHECK(packet.code[2] == 0xE5078000u);  /* offset 0,240 */
    CHECK((packet.code[3] >> 24) == 0xE1 && (packet.code[3] & 0x1FF) == 10);
    CHECK(packet.code[4] == 0xE2000000u);  /* no texture window */
    CHECK(packet.code[5] == 0xE6000000u);  /* mask: neither set nor checked */
    CHECK(packet.code[6] == 0x60282716u);  /* TILE #162728 */
    CHECK(packet.code[7] == 0);             /* at 0,0 from the offset */
    CHECK(packet.code[8] == (320u | (240u << 16)));

    env.isbg = 0;
    SetDrawEnv(&packet, &env);
    CHECK(getlen(&packet) == 6);
    CHECK(packet.code[5] == 0xE6000000u);
}

/* --- The SPU's resampling (PsyCross's PsyX_SPUSDL.cpp) ----------------------

   A voice played through the mixer, as the game's would be, with no device:
   its samples decoded from blocks of filter 0 (a nibble shifted, so the test
   knows each), at a known pitch. */

#define SPU_TEST_ADDR 0x2000

static unsigned char spu_blocks[16 * 8];
static short spu_seq[28 * 8];
static int spu_seq_len, spu_seq_loops;

/* A sample of `blocks` blocks of filter 0 into sound memory, its nibbles
   from `nibble` (index, seed), shifts from `shift`; looped to its start, or
   ended (an end without a loop) when loops is 0. */
static void spu_sample(int blocks, int loops, int (*nibble)(int, unsigned *), int (*shift)(int, unsigned *),
                       unsigned seed)
{
    int b, i;

    memset(spu_blocks, 0, sizeof spu_blocks);
    for (b = 0; b < blocks; b++)
    {
        unsigned char *p = spu_blocks + b * 16;
        int sh = shift(b, &seed);

        p[0] = (unsigned char)sh; /* filter 0 */
        p[1] = (unsigned char)((b == 0 && loops ? 4 : 0) | (b == blocks - 1 ? (loops ? 3 : 1) : 0));
        for (i = 0; i < 28; i++)
        {
            int n = nibble(b * 28 + i, &seed) & 15;

            p[2 + i / 2] |= (unsigned char)(n << ((i & 1) * 4));
            spu_seq[b * 28 + i] = (short)((short)(n << 12) >> sh);
        }
    }
    spu_seq_len = blocks * 28;
    spu_seq_loops = loops;
    SpuSetTransferStartAddr(SPU_TEST_ADDR);
    SpuWrite(spu_blocks, (unsigned)(blocks * 16));
}

/* the decoded sample at j: none before the start, nor past an end */
static int spu_at(long j)
{
    if (j < 0 || (!spu_seq_loops && j >= spu_seq_len))
        return 0;
    return spu_seq[j % spu_seq_len];
}

/* voice 0 keyed on at `pitch`: left at a gain of 1, right silent; the
   envelope's attack the fastest (three samples) and then held at 7FFFh */
static void spu_key_on(unsigned short pitch)
{
    SpuVoiceAttr attr;
    SpuCommonAttr common;

    memset(&common, 0, sizeof common);
    common.mask = SPU_COMMON_MVOLL | SPU_COMMON_MVOLR;
    common.mvol.left = common.mvol.right = 0x4000;
    SpuSetCommonAttr(&common);

    memset(&attr, 0, sizeof attr);
    attr.voice = SPU_VOICECH(0);
    attr.mask = SPU_VOICE_VOLL | SPU_VOICE_VOLR | SPU_VOICE_PITCH | SPU_VOICE_WDSA | SPU_VOICE_ADSR_ADSR1 |
                SPU_VOICE_ADSR_ADSR2;
    attr.volume.left = 0x4000;
    attr.volume.right = 0;
    attr.pitch = pitch;
    attr.addr = SPU_TEST_ADDR;
    attr.adsr1 = 0x00FF; /* attack 0, linear; decay 15; sustain level 15 */
    attr.adsr2 = 0x1FC0; /* sustain rate 7Fh, linear, rising: held */
    SpuSetVoiceAttr(&attr);
    SpuSetKey(SPU_ON, SPU_VOICECH(0));
}

static int spu_env(int t)
{
    return t == 0 ? 14336 : t == 1 ? 28672 : 0x7FFF;
}

/* What the voice puts out, worked out here from psx-spx's description of
   the console's SPU ("SPU ADPCM Pitch"): the counter's step the pitch, 4000h
   for anything above 3FFFh; bits 12 and up the sample the voice is at
   (new), bits 4 to 11 the Gaussian's index i; each output from the four
   latest samples, each product shifted right by 15 on its own; then the
   counter steps. Linear: between older and old by the counter's 12 bits. */
static void spu_expect(unsigned short pitch, int linear, int *out, int frames)
{
    const short *g = PsyX_SPU_GaussTable();
    const unsigned step = pitch > 0x3FFF ? 0x4000 : pitch;
    unsigned long counter = 0;
    int t;

    for (t = 0; t < frames; t++)
    {
        const long n = (long)(counter >> 12);
        const int i = (int)((counter >> 4) & 0xFF);
        int s;

        if (!spu_seq_loops && n >= spu_seq_len)
        {
            out[t] = 0;
        }
        else
        {
            if (linear)
                s = spu_at(n - 2) + (((spu_at(n - 1) - spu_at(n - 2)) * (int)(counter & 0xFFF)) >> 12);
            else
                s = ((g[0x0FF - i] * spu_at(n - 3)) >> 15) + ((g[0x1FF - i] * spu_at(n - 2)) >> 15) +
                    ((g[0x100 + i] * spu_at(n - 1)) >> 15) + ((g[i] * spu_at(n)) >> 15);
            out[t] = (s * spu_env(t)) >> 15;
        }
        counter += step;
    }
}

static int spu_nibble_random(int i, unsigned *seed)
{
    (void)i;
    *seed = *seed * 1103515245u + 12345u;
    return (int)(*seed >> 16);
}

static int spu_shift_random(int b, unsigned *seed)
{
    (void)b;
    *seed = *seed * 1103515245u + 12345u;
    return (int)((*seed >> 16) % 13);
}

static int spu_shift_one(int b, unsigned *seed)
{
    (void)b;
    (void)seed;
    return 1;
}

/* tones a period of 3, 4 or 6 samples long, pure sinusoids at the voice's
   rate: 0, A, -A; 0, A, 0, -A; 0, A, A, 0, -A, -A (7 and -7 as nibbles) */
static int spu_period;

static int spu_nibble_tone(int i, unsigned *seed)
{
    static const int p3[3] = { 0, 7, 9 }, p4[4] = { 0, 7, 0, 9 }, p6[6] = { 0, 7, 7, 0, 9, 9 };

    (void)seed;
    return spu_period == 3 ? p3[i % 3] : spu_period == 4 ? p4[i % 4] : p6[i % 6];
}

#define SPU_FRAMES 8192

/* The power at f Hz of a 44100 Hz signal, through a Blackman-Harris window
   (its sidelobes at -92 dB) */
static double spu_power(const short *x, double f)
{
    double re = 0, im = 0;
    int n;

    for (n = 0; n < SPU_FRAMES; n++)
    {
        const double a = 2 * M_PI * n / (SPU_FRAMES - 1);
        const double w = 0.35875 - 0.48829 * cos(a) + 0.14128 * cos(2 * a) - 0.01168 * cos(3 * a);

        re += w * x[n * 2] * cos(2 * M_PI * f * n / 44100);
        im -= w * x[n * 2] * sin(2 * M_PI * f * n / 44100);
    }
    return re * re + im * im;
}

/* The power of the tone itself, as a sinusoid at f Hz: its samples' A (14336,
   7 shifted by one) at 90 degrees, or at 120 and 60 degrees for periods 3
   and 6. */
static double spu_power_ideal_amp(double f, double amp)
{
    static short ideal[SPU_FRAMES * 2];
    int n;

    for (n = 0; n < SPU_FRAMES; n++)
        ideal[n * 2] = (short)lrint(amp * sin(2 * M_PI * f * n / 44100));
    return spu_power(ideal, f);
}

static double spu_power_ideal(double f, int period)
{
    return spu_power_ideal_amp(f, 14336 / (period == 4 ? 1 : sin(M_PI / 3)));
}

/* f folded into 0 to 22050 Hz, as a 44100 Hz output has it */
static double spu_fold(double f)
{
    f = fmod(fabs(f), 44100);
    return f > 22050 ? 44100 - f : f;
}

/* A tone of `period` samples at `pitch`, played with each resampling: its
   level, and the level of its images (k times the voice's rate, plus and
   minus the tone, k from 1 to 8, folded into the output) against it, in
   dB. */
static void spu_tone(unsigned short pitch, int period, double tone_db[3], double image_db[3])
{
    static short out[(SPU_FRAMES + 1024) * 2];
    const double rate = 44100.0 * pitch / 4096, f0 = rate / period;
    int kind;

    spu_period = period;
    spu_sample(period == 4 ? 1 : 3, 1, spu_nibble_tone, spu_shift_one, 0);
    for (kind = 0; kind < 3; kind++)
    {
        double tone, images = 0, seen[16];
        int k, sign, n = 0, j;

        PsyX_SPU_SetResample(kind);
        spu_key_on(pitch);
        PsyX_SPU_Mix(out, SPU_FRAMES + 1024);
        tone = spu_power(out + 1024 * 2, f0);
        for (k = 1; k <= 8; k++)
            for (sign = -1; sign <= 1; sign += 2)
            {
                const double f = spu_fold(k * rate + sign * f0);

                /* each once, and none on the tone */
                for (j = 0; j < n && fabs(seen[j] - f) > 50; j++)
                    ;
                if (j < n || fabs(f - f0) <= 50)
                    continue;
                seen[n++] = f;
                images += spu_power(out + 1024 * 2, f);
            }
        tone_db[kind] = 10 * log10(tone / spu_power_ideal(f0, period));
        image_db[kind] = 10 * log10(images / tone + 1e-30);
    }
}

/* The CD input's XA sound, a tone at 37800 Hz written as the game's music
   is: its level and its images (k times 37800, plus and minus the tone,
   folded into the output) with each resampling, in dB; and the frames
   queued for 6000 written, 7000 with the console's (seven for each six). */
static void spu_cd_tone(double f0, double tone_db[3], double image_db[3], int queued_ms[3])
{
    static short in[37800 / 2 * 2], out[(SPU_FRAMES + 1024) * 2];
    SpuCommonAttr common;
    int kind, n;

    memset(&common, 0, sizeof common);
    common.mask = SPU_COMMON_MVOLL | SPU_COMMON_MVOLR | SPU_COMMON_CDVOLL | SPU_COMMON_CDVOLR | SPU_COMMON_CDMIX;
    common.mvol.left = common.mvol.right = 0x4000;
    common.cd.volume.left = common.cd.volume.right = 0x7FFF;
    common.cd.mix = SPU_ON;
    SpuSetCommonAttr(&common);

    for (n = 0; n < 37800 / 2; n++)
        in[n * 2] = in[n * 2 + 1] = (short)lrint(16000 * sin(2 * M_PI * f0 * n / 37800));

    for (kind = 0; kind < 3; kind++)
    {
        double tone, images = 0, seen[16];
        int k, sign, j, m = 0;

        PsyX_SPU_SetResample(kind);
        PsyX_SPU_CDAudioClear();
        PsyX_SPU_CDAudioWrite(in, 6000, 37800, 1);
        queued_ms[kind] = PsyX_SPU_CDAudioQueued();
        PsyX_SPU_CDAudioClear();
        PsyX_SPU_CDAudioWrite(in, 37800 / 2, 37800, 1);
        PsyX_SPU_Mix(out, SPU_FRAMES + 1024);
        tone = spu_power(out + 1024 * 2, f0);
        for (k = 1; k <= 4; k++)
            for (sign = -1; sign <= 1; sign += 2)
            {
                const double f = spu_fold(k * 37800.0 + sign * f0);

                for (j = 0; j < m && fabs(seen[j] - f) > 50; j++)
                    ;
                if (j < m || fabs(f - f0) <= 50)
                    continue;
                seen[m++] = f;
                images += spu_power(out + 1024 * 2, f);
            }
        tone_db[kind] = 10 * log10(tone / spu_power_ideal_amp(f0, 16000 * 0x7FFF / 32768.0));
        image_db[kind] = 10 * log10(images / tone + 1e-30);
    }
    PsyX_SPU_CDAudioClear();
}

static void test_spu(void)
{
    static const unsigned short pitches[] = { 0x1000, 0x0800, 0x0C35, 0x0123, 0x1F00, 0x3FFF, 0x4000, 0x7000 };
    static short out[3000 * 2];
    static int expect[3000];
    const short *g = PsyX_SPU_GaussTable();
    unsigned p;
    int i, t, linear;

    /* the table as psx-spx gives it: a few of its entries, rising from the
       17th, and each four together (i, FFh-i, 100h+i, 1FFh-i) 7F7Fh to 7F81h */
    CHECK(g[0x000] == -1 && g[0x00F] == -1 && g[0x010] == 0 && g[0x017] == 1);
    CHECK(g[0x07F] == 0x019C && g[0x080] == 0x01A8 && g[0x0FF] == 0x12C7);
    CHECK(g[0x100] == 0x1307 && g[0x17F] == 0x3DEF && g[0x180] == 0x3E4C && g[0x1FF] == 0x59B3);
    for (i = 0x11; i < 0x200; i++)
        CHECK(g[i] >= g[i - 1]);
    for (i = 0; i < 0x100; i++)
    {
        const int sum = g[i] + g[0xFF - i] + g[0x100 + i] + g[0x1FF - i];

        CHECK(sum >= 0x7F7F && sum <= 0x7F81);
    }

    /* a looped sample of random nibbles and shifts at each pitch: every
       output what the formula gives, the console's and the linear, from the
       key on, the right side silent */
    spu_sample(6, 1, spu_nibble_random, spu_shift_random, 2024);
    for (linear = 0; linear <= 1; linear++)
    {
        PsyX_SPU_SetResample(linear ? PSYX_SPU_RESAMPLE_LINEAR : PSYX_SPU_RESAMPLE_CONSOLE);
        for (p = 0; p < sizeof pitches / sizeof pitches[0]; p++)
        {
            int wrong = 0, silent = 1;

            spu_key_on(pitches[p]);
            PsyX_SPU_Mix(out, 3000);
            spu_expect(pitches[p], linear, expect, 3000);
            for (t = 0; t < 3000; t++)
            {
                wrong += out[t * 2] != expect[t];
                silent &= out[t * 2 + 1] == 0;
            }
            if (wrong)
                printf("spu: %s at pitch %04X: %d of 3000 outputs not the formula's\n",
                       linear ? "linear" : "console", pitches[p], wrong);
            CHECK(wrong == 0 && silent);
        }
    }

    /* a sample that ends without a loop: the formula's to its last sample,
       then silent, still keyed on */
    PsyX_SPU_SetResample(PSYX_SPU_RESAMPLE_CONSOLE);
    spu_sample(2, 0, spu_nibble_random, spu_shift_random, 7);
    spu_key_on(0x0C00);
    PsyX_SPU_Mix(out, 200);
    spu_expect(0x0C00, 0, expect, 200);
    for (t = 0; t < 200; t++)
        CHECK(out[t * 2] == expect[t]);
    CHECK(expect[70] != 0 || expect[73] != 0);
    CHECK(SpuGetKeyStatus(SPU_VOICECH(0)) == SPU_ON_ENV_OFF);

    /* tones at the voice's rates the game's samples have and higher: the
       images, which no interpolation gives back whole, lower with the
       console's than the linear, and lowest with the sinc */
    {
        static const struct
        {
            unsigned short pitch;
            int period;
        } tones[] = { { 0x0400, 4 }, { 0x0800, 4 }, { 0x0800, 3 }, { 0x0C35, 3 }, { 0x1234, 6 }, { 0x1800, 4 } };
        static const char *const names[3] = { "console", "linear", "sinc" };

        for (p = 0; p < sizeof tones / sizeof tones[0]; p++)
        {
            double tone[3], image[3];
            int k;

            spu_tone(tones[p].pitch, tones[p].period, tone, image);
            printf("spu: pitch %04X, a tone of %d samples (%.0f Hz):", tones[p].pitch, tones[p].period,
                   44100.0 * tones[p].pitch / 4096 / tones[p].period);
            for (k = 0; k < 3; k++)
                printf(" %s %.1f dB, images %.1f dB;", names[k], tone[k], image[k]);
            printf("\n");
            CHECK(image[PSYX_SPU_RESAMPLE_CONSOLE] < image[PSYX_SPU_RESAMPLE_LINEAR]);
            CHECK(image[PSYX_SPU_RESAMPLE_SINC] < image[PSYX_SPU_RESAMPLE_CONSOLE]);
        }
    }

    /* the voice let go: silent after its release */
    SpuSetKey(SPU_OFF, SPU_VOICECH(0));
    PsyX_SPU_Mix(out, 100);
    CHECK(out[99 * 2] == 0 && SpuGetKeyStatus(SPU_VOICECH(0)) == SPU_OFF);

    /* the XA sound: the console's images 50 dB down at least (the linear's
       come up to 13 dB under a high tone), the sinc's lowest; the console's
       level its tables' (their sums some 7400h of 8000h), the others' 1 at a
       low tone; seven frames for each six */
    {
        static const double tones[] = { 1000, 5000, 12000 };
        static const char *const names[3] = { "console", "linear", "sinc" };

        for (p = 0; p < sizeof tones / sizeof tones[0]; p++)
        {
            double tone[3], image[3];
            int queued[3], k;

            spu_cd_tone(tones[p], tone, image, queued);
            printf("spu: CD input, a tone of %.0f Hz at 37800:", tones[p]);
            for (k = 0; k < 3; k++)
                printf(" %s %.1f dB, images %.1f dB;", names[k], tone[k], image[k]);
            printf("\n");
            CHECK(image[PSYX_SPU_RESAMPLE_CONSOLE] < -50);
            CHECK(image[PSYX_SPU_RESAMPLE_SINC] < image[PSYX_SPU_RESAMPLE_CONSOLE]);
            CHECK(fabs(tone[PSYX_SPU_RESAMPLE_CONSOLE] + 0.9) < 0.1 && fabs(tone[PSYX_SPU_RESAMPLE_SINC]) < 0.1);
            /* 7000 frames are 158 ms; the linear's and the sinc's within a few */
            CHECK(queued[PSYX_SPU_RESAMPLE_CONSOLE] == 7000 * 1000 / 44100);
            CHECK(abs(queued[PSYX_SPU_RESAMPLE_LINEAR] - 158) <= 1 && abs(queued[PSYX_SPU_RESAMPLE_SINC] - 158) <= 1);
        }
    }

    PsyX_SPU_SetResample(PSYX_SPU_RESAMPLE_CONSOLE);
}

/* The touch controls' layout (touch.h), in a phone's, a tablet's, a
   desktop's and a narrow window, at each size and on each side: every
   control inside the window, none on another (their boxes apart), each
   one's middle hitting it, the stick's side of the screen holding the
   stick and no button, and the left layout the right one mirrored, but
   for the shoulder buttons. */
static void test_touch(void)
{
    static const float windows[][2] = { { 2400, 1080 }, { 2048, 1536 }, { 1280, 960 }, { 1920, 1080 }, { 1080, 1080 } };
    static const float sizes[] = { 0.8f, 1.0f, 1.2f };
    AlphavilleTouchControl c[ALPHAVILLE_TOUCH_CONTROLS], m[ALPHAVILLE_TOUCH_CONTROLS];
    int wi, si, left, i, j;

    for (wi = 0; wi < (int)(sizeof windows / sizeof windows[0]); wi++)
    {
        const float w = windows[wi][0], h = windows[wi][1];

        for (si = 0; si < 3; si++)
        {
            for (left = 0; left < 2; left++)
            {
                int n = alphaville_touch_layout(w, h, left, sizes[si], c);
                int bad = 0;

                CHECK(n == ALPHAVILLE_TOUCH_CONTROLS);
                for (i = 0; i < n; i++)
                {
                    const float cx = c[i].x + c[i].w * 0.5f, cy = c[i].y + c[i].h * 0.5f;

                    if (c[i].x < 0 || c[i].y < 0 || c[i].x + c[i].w > w || c[i].y + c[i].h > h)
                        bad |= 1;
                    for (j = 0; j < i; j++)
                        if (c[i].x < c[j].x + c[j].w && c[j].x < c[i].x + c[i].w && c[i].y < c[j].y + c[j].h &&
                            c[j].y < c[i].y + c[i].h)
                            bad |= 2;
                    if (c[i].shape == ALPHAVILLE_TOUCH_STICK)
                    {
                        if (!alphaville_touch_stick_side(w, h, left, cx, cy) || alphaville_touch_hit(c, n, cx, cy) >= 0)
                            bad |= 4;
                    }
                    else if (alphaville_touch_hidden_name(c[i].name))
                    {
                        /* the shoulder buttons are laid out, not taken */
                        if (alphaville_touch_hit(c, n, cx, cy) == i)
                            bad |= 8;
                    }
                    else if (c[i].shape == ALPHAVILLE_TOUCH_LEVER)
                    {
                        /* the throttle lever is taken by its strip, not as a button */
                        if (alphaville_touch_hit(c, n, cx, cy) >= 0)
                            bad |= 8;
                    }
                    else if (alphaville_touch_hit(c, n, cx, cy) != i)
                        bad |= 8;
                }
                if (bad)
                    printf("touch layout %gx%g size %g %s: %s%s%s%s\n", w, h, sizes[si], left ? "left" : "right",
                           bad & 1 ? "outside the window; " : "", bad & 2 ? "two overlap; " : "",
                           bad & 4 ? "the stick's middle not the stick's; " : "",
                           bad & 8 ? "a middle not its control's" : "");
                CHECK(!bad);
            }
            /* mirrored */
            alphaville_touch_layout(w, h, 0, sizes[si], c);
            alphaville_touch_layout(w, h, 1, sizes[si], m);
            for (i = 0; i < ALPHAVILLE_TOUCH_CONTROLS; i++)
            {
                const int lr = c[i].name[0] == 'l' || c[i].name[0] == 'r';

                CHECK(strcmp(c[i].name, m[i].name) == 0);
                CHECK(fabsf((lr ? c[i].x : w - c[i].x - c[i].w) - m[i].x) < 0.01f && c[i].y == m[i].y);
            }
        }
    }
    /* a finger beside a button, within a quarter of it, presses it; further
       out, nothing */
    alphaville_touch_layout(1280, 960, 0, 1.0f, c);
    for (i = 0; i < ALPHAVILLE_TOUCH_CONTROLS && strcmp(c[i].name, "cross") != 0; i++)
        ;
    CHECK(i < ALPHAVILLE_TOUCH_CONTROLS &&
          alphaville_touch_hit(c, ALPHAVILLE_TOUCH_CONTROLS, c[i].x + c[i].w * 0.5f, c[i].y + c[i].h * 1.2f) == i);
    CHECK(i < ALPHAVILLE_TOUCH_CONTROLS &&
          alphaville_touch_hit(c, ALPHAVILLE_TOUCH_CONTROLS, c[i].x + c[i].w * 0.5f, c[i].y + c[i].h * 1.4f) != i);
}

/* --- PNG pictures (src/game/png.c), written here: the image data in
   deflate's stored blocks (no compression), each row with one of the five
   filters in turn. */

static unsigned long png_crc(const unsigned char *p, size_t n, unsigned long c)
{
    size_t i;
    int k;

    c ^= 0xFFFFFFFFul;
    for (i = 0; i < n; i++)
    {
        c ^= p[i];
        for (k = 0; k < 8; k++)
            c = c & 1 ? 0xEDB88320ul ^ (c >> 1) : c >> 1;
    }
    return c ^ 0xFFFFFFFFul;
}

static size_t put32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
    return 4;
}

static size_t png_chunk(unsigned char *out, const char *kind, const unsigned char *body, size_t n)
{
    size_t at = put32(out, (unsigned long)n);

    memcpy(out + at, kind, 4);
    if (n)
        memcpy(out + at + 4, body, n);
    at += 4 + n;
    return at + put32(out + at, png_crc(out + 4, n + 4, 0));
}

/* A PNG of the rows (stride bytes each, unfiltered) into out; returns its
   size. plte: colours entries of RGB; trns: its bytes. */
static size_t png_write(unsigned char *out, int w, int h, int depth, int type, const unsigned char *rows, size_t stride,
                        const unsigned char *plte, int colours, const unsigned char *trns, int ntrns)
{
    /* on the heap: the game's memory check counts the program's own
       variables (src/game/memory.c), and ASan's padding makes them larger */
    unsigned char *filtered = (unsigned char *)malloc(1 << 20), *z = (unsigned char *)malloc((1 << 20) + 4096);
    const int channels = type == 0 ? 1 : type == 2 ? 3 : type == 3 ? 1 : type == 4 ? 2 : 4;
    const int bpp = channels * depth / 8 < 1 ? 1 : channels * depth / 8;
    unsigned char head[13];
    size_t n = 0, at = 0, zn = 0, i;
    unsigned long a = 1, b = 0;
    int x, y;

    for (y = 0; y < h; y++)
    {
        const unsigned char *line = rows + (size_t)y * stride, *up = y ? line - stride : NULL;
        const int filter = y % 5;

        filtered[n++] = (unsigned char)filter;
        for (x = 0; x < (int)stride; x++)
        {
            const int l = x >= bpp ? line[x - bpp] : 0, u = up ? up[x] : 0, c = up && x >= bpp ? up[x - bpp] : 0;
            int p = l + u - c, pa = abs(p - l), pb = abs(p - u), pc = abs(p - c);
            const int pred = filter == 1 ? l : filter == 2 ? u : filter == 3 ? (l + u) >> 1
                             : filter == 4 ? (pa <= pb && pa <= pc ? l : pb <= pc ? u : c) : 0;

            filtered[n++] = (unsigned char)(line[x] - pred);
        }
    }
    z[zn++] = 0x78;
    z[zn++] = 0x01;
    for (i = 0; i < n || i == 0; i += 65535)
    {
        /* stored blocks of up to 65535 bytes, the last marked */
        const size_t part = n - i > 65535 ? 65535 : n - i;

        z[zn++] = i + part >= n ? 1 : 0;
        z[zn++] = (unsigned char)(part & 0xFF);
        z[zn++] = (unsigned char)(part >> 8);
        z[zn++] = (unsigned char)(~part & 0xFF);
        z[zn++] = (unsigned char)((~part >> 8) & 0xFF);
        memcpy(z + zn, filtered + i, part);
        zn += part;
        if (part == 0)
            break;
    }
    for (i = 0; i < n; i++)
    {
        a = (a + filtered[i]) % 65521;
        b = (b + a) % 65521;
    }
    zn += put32(z + zn, b << 16 | a);

    memcpy(out, "\x89PNG\r\n\x1a\n", 8);
    at = 8;
    put32(head, (unsigned long)w);
    put32(head + 4, (unsigned long)h);
    head[8] = (unsigned char)depth;
    head[9] = (unsigned char)type;
    head[10] = head[11] = head[12] = 0;
    at += png_chunk(out + at, "IHDR", head, 13);
    if (plte)
        at += png_chunk(out + at, "PLTE", plte, (size_t)colours * 3);
    if (trns)
        at += png_chunk(out + at, "tRNS", trns, (size_t)ntrns);
    at += png_chunk(out + at, "IDAT", z, zn);
    at += png_chunk(out + at, "IEND", NULL, 0);
    free(filtered);
    free(z);
    return at;
}

static void test_png(void)
{
    static unsigned char rows[65536], file[80000], want[4 * 64 * 64];
    const unsigned char plte[] = { 255, 0, 0, 0, 255, 0, 0, 0, 255, 10, 20, 30 };
    const unsigned char trns[] = { 255, 128, 0 };
    char error[96];
    unsigned char *got;
    size_t n, stride;
    int w = 13, h = 11, x, y, k, gw, gh, type, ok;

    for (type = 0; type < 7; type++)
    {
        /* RGB 8 (2), RGBA 8 (6), grey and alpha 8 (4), grey 16 (0), and a
           palette of 2 bits with transparency (3) */
        static const int depths[7] = { 16, 0, 8, 2, 8, 0, 8 };
        const int depth = depths[type], channels = type == 0 ? 1 : type == 2 ? 3 : type == 3 ? 1 : type == 4 ? 2 : 4;

        if (!depth)
            continue;
        stride = ((size_t)w * channels * depth + 7) / 8;
        memset(rows, 0, sizeof rows);
        for (y = 0; y < h; y++)
            for (x = 0; x < w; x++)
            {
                unsigned char *o = want + (y * w + x) * 4;
                unsigned char *r = rows + (size_t)y * stride;
                const int v = (x * 37 + y * 91) & 0xFF;

                if (type == 3)
                {
                    const int i = (x + y) & 3;

                    r[x * 2 / 8] |= (unsigned char)(i << (6 - (x * 2) % 8));
                    memcpy(o, plte + i * 3, 3);
                    o[3] = i < 3 ? trns[i] : 255;
                    continue;
                }
                for (k = 0; k < channels; k++)
                {
                    const int c = (v + k * 50) & 0xFF;

                    if (depth == 16)
                    {
                        r[(x * channels + k) * 2] = (unsigned char)c;
                        r[(x * channels + k) * 2 + 1] = (unsigned char)(x * 3);
                    }
                    else
                        r[x * channels + k] = (unsigned char)c;
                }
                if (type == 0 || type == 4)
                {
                    o[0] = o[1] = o[2] = (unsigned char)v;
                    o[3] = type == 4 ? (unsigned char)((v + 50) & 0xFF) : 255;
                }
                else
                {
                    for (k = 0; k < 3; k++)
                        o[k] = (unsigned char)((v + k * 50) & 0xFF);
                    o[3] = type == 6 ? (unsigned char)((v + 150) & 0xFF) : 255;
                }
            }
        n = png_write(file, w, h, depth, type, rows, stride, type == 3 ? plte : NULL, 4, type == 3 ? trns : NULL, 3);
        got = alphaville_png_read(file, n, &gw, &gh, error, sizeof error);
        ok = got && gw == w && gh == h && memcmp(got, want, (size_t)w * h * 4) == 0;
        if (!ok)
            printf("png: colour type %d, depth %d: %s\n", type, depth, got ? "other pixels" : error);
        CHECK(ok);
        free(got);
    }
    /* what is not read */
    CHECK(alphaville_png_read((const unsigned char *)"GIF89a", 6, &gw, &gh, error, sizeof error) == NULL &&
          strstr(error, "not a PNG"));
    n = png_write(file, 4, 4, 8, 2, rows, 12, NULL, 0, NULL, 0);
    file[8 + 8 + 12] = 1; /* interlaced */
    CHECK(alphaville_png_read(file, n, &gw, &gh, error, sizeof error) == NULL && strstr(error, "interlaced"));
}

/* --- The player's models (src/game/models.c): one dart, a square pyramid
   1 long whose apex is its nose, read from an OBJ, a .gltf (its data within
   it, base64, or in a .bin beside it) and a .glb, all made here. */

/* The dart in an OBJ's axes (x right, y up, z to the tail): the nose, then
   the tail's corners; its triangles, anti-clockwise seen from outside. */
static const float dart_at[5][3] = { { 0, 0, 0 }, { -0.325f, -0.15f, 1 }, { 0.325f, -0.15f, 1 },
                                     { 0.325f, 0.15f, 1 }, { -0.325f, 0.15f, 1 } };
static const unsigned short dart_tri[6][3] = { { 0, 2, 1 }, { 0, 3, 2 }, { 0, 4, 3 },
                                               { 0, 1, 4 }, { 1, 2, 3 }, { 1, 3, 4 } };
static const float dart_rgb[5][3] = { { 0.9f, 0.2f, 0.2f }, { 0.6f, 0.6f, 0.7f }, { 0.6f, 0.6f, 0.7f },
                                      { 0.6f, 0.6f, 0.7f }, { 0.6f, 0.6f, 0.7f } };

static const char dart_obj[] = "v 0 0 0 0.9 0.2 0.2\n"
                               "v -0.325 -0.15 1 0.6 0.6 0.7\nv 0.325 -0.15 1 0.6 0.6 0.7\n"
                               "v 0.325 0.15 1 0.6 0.6 0.7\nv -0.325 0.15 1 0.6 0.6 0.7\n"
                               "f 1 3 2\nf 1 4 3\nf 1 5 4\nf 1 2 5\nf 2 3 4 5\n";

static float linear(float x) /* a colour as shown, linear (glTF's) */
{
    return x <= 0.04045f ? x / 12.92f : powf((x + 0.055f) / 1.055f, 2.4f);
}

/* The dart's glTF data: positions (in the format's axes: x to the left, z
   forward), colours (linear), then the triangles' indices, 16 bits each. */
static size_t dart_bin(unsigned char *out)
{
    size_t n = 0;
    int i, k;

    for (i = 0; i < 5; i++)
    {
        const float p[3] = { -dart_at[i][0], dart_at[i][1], -dart_at[i][2] };

        memcpy(out + n, p, sizeof p);
        n += sizeof p;
    }
    for (i = 0; i < 5; i++)
        for (k = 0; k < 3; k++)
        {
            const float c = linear(dart_rgb[i][k]);

            memcpy(out + n, &c, sizeof c);
            n += sizeof c;
        }
    memcpy(out + n, dart_tri, sizeof dart_tri);
    n += sizeof dart_tri;
    return n; /* 60 + 60 + 36 */
}

static void base64(const unsigned char *in, size_t n, char *out)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i;

    for (i = 0; i < n; i += 3)
    {
        const unsigned v = (unsigned)in[i] << 16 | (i + 1 < n ? (unsigned)in[i + 1] << 8 : 0) |
                           (i + 2 < n ? in[i + 2] : 0);

        *out++ = digits[v >> 18 & 63];
        *out++ = digits[v >> 12 & 63];
        *out++ = i + 1 < n ? digits[v >> 6 & 63] : '=';
        *out++ = i + 2 < n ? digits[v & 63] : '=';
    }
    *out = 0;
}

/* The dart's glTF JSON: its buffer's uri (NULL for a .glb's own), and the
   node's extra properties ("" for none). */
static void dart_json(char *out, size_t size, const char *uri, const char *node, int with_colours)
{
    char buffer[2048];

    if (uri)
        snprintf(buffer, sizeof buffer, "{\"byteLength\":156,\"uri\":\"%s\"}", uri);
    else
        snprintf(buffer, sizeof buffer, "{\"byteLength\":156}");
    snprintf(out, size,
             "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],"
             "\"nodes\":[{\"mesh\":0%s}],"
             "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0%s},\"indices\":2}]}],"
             "\"buffers\":[%s],"
             "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":60},"
             "{\"buffer\":0,\"byteOffset\":60,\"byteLength\":60},{\"buffer\":0,\"byteOffset\":120,\"byteLength\":36}],"
             "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":5,\"type\":\"VEC3\","
             "\"min\":[-0.325,-0.15,-1],\"max\":[0.325,0.15,0]},"
             "{\"bufferView\":1,\"componentType\":5126,\"count\":5,\"type\":\"VEC3\"},"
             "{\"bufferView\":2,\"componentType\":5123,\"count\":18,\"type\":\"SCALAR\"}]}",
             node, with_colours ? ",\"COLOR_0\":1" : "", buffer);
}

/* A .glb of the JSON and the data. */
static size_t glb_of(unsigned char *out, const char *text, const unsigned char *bin, size_t nb)
{
    char json[8192];
    const size_t padded_bin = (nb + 3) & ~(size_t)3;
    size_t nj, total;
    uint32_t w;

    snprintf(json, sizeof json, "%s", text);
    nj = strlen(json);
    while (nj % 4)
        json[nj++] = ' ';
    total = 12 + 8 + nj + 8 + padded_bin;
    memcpy(out, "glTF", 4);
    w = 2;
    memcpy(out + 4, &w, 4);
    w = (uint32_t)total;
    memcpy(out + 8, &w, 4);
    w = (uint32_t)nj;
    memcpy(out + 12, &w, 4);
    memcpy(out + 16, "JSON", 4);
    memcpy(out + 20, json, nj);
    w = (uint32_t)padded_bin;
    memcpy(out + 20 + nj, &w, 4);
    memcpy(out + 24 + nj, "BIN\0", 4);
    memset(out + 28 + nj, 0, padded_bin);
    memcpy(out + 28 + nj, bin, nb);
    return total;
}

static size_t dart_glb(unsigned char *out)
{
    char json[4096];
    unsigned char bin[256];
    const size_t nb = dart_bin(bin);

    dart_json(json, sizeof json, NULL, "", 1);
    return glb_of(out, json, bin, nb);
}

/* The dart textured: its data (dart_bin's, then a place in the texture
   for each vertex, then the picture's bytes if within, at 196), and its
   JSON: the image a file or a data URI (image), else the data's view 3. */
static const float dart_uv[5][2] = { { 0.5f, 0 }, { 0, 1 }, { 1, 1 }, { 1, 0.5f }, { 0, 0.5f } };

static size_t dart_textured_bin(unsigned char *out, const unsigned char *png, size_t npng)
{
    size_t n = dart_bin(out);

    memcpy(out + n, dart_uv, sizeof dart_uv);
    n += sizeof dart_uv;
    memcpy(out + n, png, npng);
    return n + npng;
}

static void dart_textured_json(char *out, size_t size, const char *buffer_uri, size_t nb, size_t npng,
                               const char *image, const char *transform)
{
    char buffer[2048], picture[2048];

    if (buffer_uri)
        snprintf(buffer, sizeof buffer, "{\"byteLength\":%u,\"uri\":\"%s\"}", (unsigned)nb, buffer_uri);
    else
        snprintf(buffer, sizeof buffer, "{\"byteLength\":%u}", (unsigned)nb);
    if (image)
        snprintf(picture, sizeof picture, "{\"uri\":\"%s\"}", image);
    else
        snprintf(picture, sizeof picture, "{\"bufferView\":4,\"mimeType\":\"image/png\"}");
    snprintf(out, size,
             "{\"asset\":{\"version\":\"2.0\"},\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],"
             "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"TEXCOORD_0\":3},\"indices\":2,"
             "\"material\":0}]}],"
             "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0%s}}}],"
             "\"textures\":[{\"source\":0}],\"images\":[%s],"
             "\"buffers\":[%s],"
             "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":60},"
             "{\"buffer\":0,\"byteOffset\":60,\"byteLength\":60},{\"buffer\":0,\"byteOffset\":120,\"byteLength\":36},"
             "{\"buffer\":0,\"byteOffset\":156,\"byteLength\":40},"
             "{\"buffer\":0,\"byteOffset\":196,\"byteLength\":%u}],"
             "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":5,\"type\":\"VEC3\","
             "\"min\":[-0.325,-0.15,-1],\"max\":[0.325,0.15,0]},"
             "{\"bufferView\":1,\"componentType\":5126,\"count\":5,\"type\":\"VEC3\"},"
             "{\"bufferView\":2,\"componentType\":5123,\"count\":18,\"type\":\"SCALAR\"},"
             "{\"bufferView\":3,\"componentType\":5126,\"count\":5,\"type\":\"VEC2\"}]}",
             transform, picture, buffer, (unsigned)npng);
}

static void write_bytes(const char *dir, const char *name, const void *data, size_t n)
{
    char path[1024];
    FILE *f;

    snprintf(path, sizeof path, "%s/%s", dir, name);
    f = fopen(path, "wb");
    if (f)
    {
        fwrite(data, 1, n, f);
        fclose(f);
    }
}

/* The model m is the OBJ's dart o: each vertex at one of o's places (by
   scale and add) with its normal and colour, each triangle one of o's. */
static int same_dart(const AlphavilleModel *m, const AlphavilleModel *o, float scale, const float add[3])
{
    int map[8], i, j, k, ok = 1;

    if (!m || !o || m->vertex_count != 5 || m->triangle_count != 6 || o->vertex_count != 5)
        return 0;
    for (i = 0; i < 5; i++)
    {
        const AlphavilleModelVertex *v = &m->vertices[i];

        map[i] = -1;
        for (j = 0; j < 5; j++)
        {
            const AlphavilleModelVertex *w = &o->vertices[j];

            if (fabsf(v->at[0] - (w->at[0] * scale + add[0])) < 1e-5f &&
                fabsf(v->at[1] - (w->at[1] * scale + add[1])) < 1e-5f &&
                fabsf(v->at[2] - (w->at[2] * scale + add[2])) < 1e-5f)
                map[i] = j;
        }
        if (map[i] < 0)
            return 0;
        for (k = 0; k < 3; k++)
        {
            if (fabsf(v->normal[k] - o->vertices[map[i]].normal[k]) > 1e-4f)
                ok = 0;
            if (abs((int)v->rgb[k] - (int)o->vertices[map[i]].rgb[k]) > 1)
                ok = 0;
        }
    }
    for (i = 0; i < 6; i++)
    {
        const unsigned short *t = &m->triangles[i * 3];
        int found = 0;

        for (j = 0; j < 6 && !found; j++)
            for (k = 0; k < 3; k++)
            {
                const unsigned short *u = &o->triangles[j * 3];

                if (map[t[0]] == u[k] && map[t[1]] == u[(k + 1) % 3] && map[t[2]] == u[(k + 2) % 3])
                    found = 1;
            }
        if (!found)
            ok = 0;
    }
    return ok;
}

static void test_models(const char *work)
{
    static const float none[3] = { 0, 0, 0 };
    char error[128], json[4096], *gltf;
    unsigned char bin[256], glb[4096];
    char dir[1024];
    const size_t nb = dart_bin(bin);
    AlphavilleModel *obj, *m;
    size_t n;
    int i;

    obj = alphaville_model_read(dart_obj, error, sizeof error);
    CHECK(obj && obj->vertex_count == 5 && obj->triangle_count == 6);
    if (!obj)
        return;
    /* the OBJ's nose (z 0 in the file) towards +z, the game's forward */
    CHECK(obj->low[2] == -1.0f && obj->high[2] == 0.0f);

    /* a .gltf, its data within it */
    {
        char uri[1024] = "data:application/octet-stream;base64,";

        base64(bin, nb, uri + strlen(uri));
        dart_json(json, sizeof json, uri, "", 1);
        m = alphaville_model_read_gltf(json, strlen(json), NULL, error, sizeof error);
        CHECK(same_dart(m, obj, 1.0f, none));
        /* the nose's normal forward, the tail's back */
        for (i = 0; m && i < m->vertex_count; i++)
            if (m->vertices[i].at[2] == 0.0f)
                CHECK(m->vertices[i].normal[2] > 0.9f);
        alphaville_model_free(m);

        /* placed by its node: twice as large and moved (the format's +x,
           +y are the game's -x, -y) */
        dart_json(json, sizeof json, uri, ",\"scale\":[2,2,2],\"translation\":[1,2,3]", 1);
        m = alphaville_model_read_gltf(json, strlen(json), NULL, error, sizeof error);
        {
            const float add[3] = { -1, -2, 3 };

            CHECK(same_dart(m, obj, 2.0f, add));
        }
        alphaville_model_free(m);
        /* mirrored across its middle (x the other way): the triangles turn
           with it, so the normals worked out still point outward */
        dart_json(json, sizeof json, uri, ",\"scale\":[-1,1,1]", 1);
        m = alphaville_model_read_gltf(json, strlen(json), NULL, error, sizeof error);
        CHECK(m && m->vertex_count == 5 && m->triangle_count == 6);
        for (i = 0; m && i < m->vertex_count; i++)
        {
            const AlphavilleModelVertex *v = &m->vertices[i];
            const float out[3] = { v->at[0], v->at[1], v->at[2] + 0.75f }; /* from inside, near the tail */

            CHECK(v->normal[0] * out[0] + v->normal[1] * out[1] + v->normal[2] * out[2] > 0);
        }
        alphaville_model_free(m);

        /* without colours and a material: an OBJ's grey */
        dart_json(json, sizeof json, uri, "", 0);
        m = alphaville_model_read_gltf(json, strlen(json), NULL, error, sizeof error);
        CHECK(m && m->vertices[0].rgb[0] == 191 && m->vertices[3].rgb[2] == 191);
        alphaville_model_free(m);
    }

    /* a .glb */
    n = dart_glb(glb);
    m = alphaville_model_read_gltf(glb, n, NULL, error, sizeof error);
    CHECK(same_dart(m, obj, 1.0f, none));
    alphaville_model_free(m);


    /* textured: a picture of 2 by 2 (red, green; blue, white), each pixel
       a square of 128 texels; one of 512 by 512, a checkerboard, averaged */
    {
        /* on the heap, as png_write's */
        unsigned char *png = (unsigned char *)malloc(300000), *tbin = (unsigned char *)malloc(300000),
                      *tglb = (unsigned char *)malloc(310000), *rows2 = (unsigned char *)malloc(600 * 1600);
        char *uri = (char *)malloc(400000);
        static char tjson[8192];
        const unsigned char quad[2][6] = { { 255, 0, 0, 0, 255, 0 }, { 0, 0, 255, 255, 255, 255 } };
        size_t np, nt, ng;
        const unsigned char *t;
        int x, y;

        memcpy(rows2, quad, sizeof quad);
        np = png_write(png, 2, 2, 8, 2, rows2, 6, NULL, 0, NULL, 0);
        nt = dart_textured_bin(tbin, png, np);
        dart_textured_json(tjson, sizeof tjson, NULL, nt, np, NULL, "");
        ng = glb_of(tglb, tjson, tbin, nt);
        m = alphaville_model_read_gltf(tglb, ng, NULL, error, sizeof error);
        CHECK(m && m->texture && m->texture_width == 2 && m->texture_height == 2 && m->note[0] == 0);
        if (m && m->texture)
        {
            t = m->texture;
            CHECK(memcmp(t, "\xff\x00\x00\xff", 4) == 0 && memcmp(t + 255 * 4, "\x00\xff\x00\xff", 4) == 0);
            CHECK(memcmp(t + 255 * 256 * 4, "\x00\x00\xff\xff", 4) == 0 &&
                  memcmp(t + (255 * 256 + 255) * 4, "\xff\xff\xff\xff", 4) == 0);
            CHECK(memcmp(t + 127 * 4, "\xff\x00\x00\xff", 4) == 0 && memcmp(t + 128 * 4, "\x00\xff\x00\xff", 4) == 0);
            for (i = 0; i < m->triangle_count; i++)
                CHECK(m->textured[i] == 1);
            /* each vertex its place in it; white (no factor, no colours) */
            for (i = 0; i < m->vertex_count; i++)
            {
                const AlphavilleModelVertex *v = &m->vertices[i];
                int j, found = 0;

                for (j = 0; j < 5; j++)
                    if (fabsf(v->at[0] - dart_at[j][0]) < 1e-5f && fabsf(v->at[1] + dart_at[j][1]) < 1e-5f &&
                        fabsf(v->at[2] + dart_at[j][2]) < 1e-5f)
                        found = v->uv[0] == dart_uv[j][0] && v->uv[1] == dart_uv[j][1];
                CHECK(found && v->rgb[0] == 255 && v->rgb[1] == 255 && v->rgb[2] == 255);
            }
        }
        alphaville_model_free(m);

        /* every part of it from the start, and 4000 copies with a byte
           changed: read or refused, never read outside (an
           AddressSanitizer build: ALPHAVILLE_ASAN) */
        {
            static unsigned char broken[4096];
            unsigned int seed = 12345;
            int kept = 0;

            for (i = 0; i < (int)ng; i++)
            {
                memcpy(broken, tglb, (size_t)i);
                m = alphaville_model_read_gltf(broken, (size_t)i, NULL, error, sizeof error);
                alphaville_model_free(m);
            }
            for (i = 0; i < 4000; i++)
            {
                memcpy(broken, tglb, ng);
                seed = seed * 1103515245u + 12345u;
                broken[(seed >> 8) % ng] ^= (unsigned char)(1 + (seed >> 24) % 255);
                m = alphaville_model_read_gltf(broken, ng, NULL, error, sizeof error);
                kept += m != NULL;
                alphaville_model_free(m);
            }
            CHECK(kept > 0 && kept < 4000);
        }

        /* moved by KHR_texture_transform past the texture's edge: drawn at
           the edge, and said */
        dart_textured_json(tjson, sizeof tjson, NULL, nt, np, NULL,
                           ",\"extensions\":{\"KHR_texture_transform\":{\"offset\":[0.25,0],\"scale\":[2,1]}}");
        ng = glb_of(tglb, tjson, tbin, nt);
        m = alphaville_model_read_gltf(tglb, ng, NULL, error, sizeof error);
        CHECK(m && m->texture && strstr(m->note, "past 0 to 1"));
        for (i = 0; m && i < m->vertex_count; i++)
            if (m->vertices[i].at[2] == 0.0f) /* the nose: 0.5 * 2 + 0.25, at the edge */
                CHECK(m->vertices[i].uv[0] == 1.0f && m->vertices[i].uv[1] == 0.0f);
        alphaville_model_free(m);

        /* a .gltf whose picture is a file beside it, and one in a data URI */
        nt = dart_textured_bin(tbin, (const unsigned char *)"\0\0\0\0", 4); /* (view 4 unused) */
        dart_textured_json(tjson, sizeof tjson, "dart%20data.bin", nt, 4, "pictures/dart%20skin.png", "");
        snprintf(dir, sizeof dir, "%s/textured", work);
        make_dir(dir);
        write_file(dir, "dart.gltf", tjson);
        write_bytes(dir, "dart data.bin", tbin, nt);
        snprintf(dir, sizeof dir, "%s/textured/pictures", work);
        make_dir(dir);
        write_bytes(dir, "dart skin.png", png, np);
        snprintf(dir, sizeof dir, "%s/textured/dart.gltf", work);
        m = alphaville_model_read_gltf(tjson, strlen(tjson), dir, error, sizeof error);
        CHECK(m && m->texture && m->texture_width == 2 && memcmp(m->texture + 255 * 4, "\x00\xff\x00\xff", 4) == 0);
        alphaville_model_free(m);
        snprintf(uri, 400000, "data:image/png;base64,");
        base64(png, np, uri + strlen(uri));
        dart_textured_json(tjson, sizeof tjson, "dart%20data.bin", nt, 4, uri, "");
        m = alphaville_model_read_gltf(tjson, strlen(tjson), dir, error, sizeof error);
        CHECK(m && m->texture && m->texture_width == 2);
        alphaville_model_free(m);

        /* a picture not there, and a JPEG: drawn without, and why */
        dart_textured_json(tjson, sizeof tjson, "dart%20data.bin", nt, 4, "nothing.png", "");
        m = alphaville_model_read_gltf(tjson, strlen(tjson), dir, error, sizeof error);
        CHECK(m && !m->texture && strstr(m->note, "not there") && m->textured[0] == 0);
        alphaville_model_free(m);
        nt = dart_textured_bin(tbin, (const unsigned char *)"\xff\xd8\xff\xe0", 4);
        dart_textured_json(tjson, sizeof tjson, NULL, nt, 4, NULL, "");
        ng = glb_of(tglb, tjson, tbin, nt);
        m = alphaville_model_read_gltf(tglb, ng, NULL, error, sizeof error);
        CHECK(m && !m->texture && strstr(m->note, "JPEG"));
        alphaville_model_free(m);

        /* larger than the texture: each texel the mean of the four pixels it covers */
        for (y = 0; y < 512; y++)
            for (x = 0; x < 512; x++)
                rows2[(size_t)y * 512 + x] = (x + y) & 1 ? 255 : 0;
        /* (grey, its 262,656 bytes in five stored blocks) */
        np = png_write(png, 512, 512, 8, 0, rows2, 512, NULL, 0, NULL, 0);
        nt = dart_textured_bin(tbin, png, np);
        dart_textured_json(tjson, sizeof tjson, NULL, nt, np, NULL, "");
        ng = glb_of(tglb, tjson, tbin, nt);
        m = alphaville_model_read_gltf(tglb, ng, NULL, error, sizeof error);
        CHECK(m && m->texture && m->texture_width == 512);
        if (m && m->texture)
        {
            int even = 1;

            for (i = 0; i < 256 * 256; i++)
                even &= m->texture[i * 4] == 128 && m->texture[i * 4 + 3] == 255;
            CHECK(even);
        }
        alphaville_model_free(m);
        free(png);
        free(tbin);
        free(tglb);
        free(rows2);
        free(uri);
    }

    /* what cannot be used, and why */
    m = alphaville_model_read_gltf("{\"asset\":", 9, NULL, error, sizeof error);
    CHECK(!m && strstr(error, "not glTF"));
    dart_json(json, sizeof json, "dart.bin", "", 1);
    m = alphaville_model_read_gltf(json, strlen(json), NULL, error, sizeof error);
    CHECK(!m && strstr(error, "buffers"));
    gltf = (char *)malloc(8192);
    snprintf(gltf, 8192, "%s", "{\"asset\":{\"version\":\"2.0\"},\"meshes\":[{\"primitives\":[{\"attributes\":"
                               "{\"POSITION\":0},\"mode\":0}]}],\"accessors\":[{\"componentType\":5126,\"count\":3,"
                               "\"type\":\"VEC3\"}]}");
    m = alphaville_model_read_gltf(gltf, strlen(gltf), NULL, error, sizeof error);
    CHECK(!m && strstr(error, "no triangles"));
    free(gltf);

    /* the player's files: models/N.gltf with its .bin beside it, N.glb,
       N.obj; the .gltf first where there are two */
    snprintf(dir, sizeof dir, "%s/models", work);
    make_dir(dir);
    dart_json(json, sizeof json, "dart%20data.bin", "", 1);
    write_file(dir, "5.gltf", json);
    write_bytes(dir, "dart data.bin", bin, nb);
    write_bytes(dir, "6.glb", glb, n);
    write_file(dir, "7.obj", dart_obj);
    write_file(dir, "8.gltf", json);
    write_file(dir, "8.obj", "v 0 0 0\nv 1 0 0\nv 0 0 1\nf 1 2 3\n");
    write_file(dir, "9.gltf", "not glTF");
    CHECK(same_dart(alphaville_model(5), obj, 1.0f, none));
    CHECK(same_dart(alphaville_model(6), obj, 1.0f, none));
    CHECK(same_dart(alphaville_model(7), obj, 1.0f, none));
    CHECK(same_dart(alphaville_model(8), obj, 1.0f, none));
    CHECK(alphaville_model(9) == NULL && alphaville_model(10) == NULL);
    CHECK(alphaville_model(5) == alphaville_model(5));
    alphaville_model_free(obj);
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        fprintf(stderr, "usage: alphaville_unit WORK\n");
        return 2;
    }
#ifdef _WIN32
    _putenv_s("ALPHAVILLE_PREFS", argv[1]);
#else
    setenv("ALPHAVILLE_PREFS", argv[1], 1);
#endif

    test_prefs(argv[1]);
    test_settings(argv[1]);
    test_card();
    test_memory();
    test_controls(argv[1]);
    test_pad();
    test_clock();
    test_clock_frames();
    test_timed();
    test_fine();
    test_turn();
    test_gte();
    test_fmath();
    test_draw_env();
    test_spu();
    test_touch();
    test_png();
    test_models(argv[1]);

    if (failed)
        printf("%d check(s) failed\n", failed);
    else
        printf("all checks passed\n");
    return failed ? 1 : 0;
}
