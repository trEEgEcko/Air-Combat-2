/* The controls (input.h). */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#include <libetc.h>

#include "PsyX/PsyX_public.h"

#include "input.h"
#include "prefs.h"
#include "settings.h"
#include "log.h"
#include "touch.h"

#define INPUT_CONFIG "controls.cfg"

/* Keys or controller inputs that press one of the controller's buttons. */
#define INPUT_BINDS 4

/* A controller's input: a button, or an axis past half way, in one
   direction (sign 1 or -1); or two buttons held together (a chord,
   "back+start"), for the menu's alone. */
typedef struct
{
    int axis; /* 1 for an axis, 0 for a button */
    int index;
    int sign;
    int with; /* a chord's second button, else -1 */
} InputPadBind;

typedef struct
{
    const char *name;
    unsigned int bit;   /* in the record's two bytes; above them the port's */
    const char *keys;  /* the defaults: SDL's key names */
    const char *pad;   /* SDL's game controller names */
    const char *about; /* what the game's default controls do with it */
    SDL_Scancode key[INPUT_BINDS];
    int key_count;
    InputPadBind padbind[INPUT_BINDS];
    int pad_count;
} InputButton;

/* The game's buttons (alphaville_input_register), then the platform's
   own, the settings menu's (overlay.h): opened and closed by a press, never
   the game's. */
#define INPUT_MENU ALPHAVILLE_INPUT_MENU
#define INPUT_BUTTONS_MAX 32

static InputButton input_buttons[INPUT_BUTTONS_MAX];
static int input_button_count;

#define INPUT_BUTTONS input_button_count

static const AlphavilleButton input_menu_button = {
    "menu", INPUT_MENU, "F1", "guide, misc1, back+start",
    "the port's: the settings menu, opened and closed (back+start: both held half a second)"
};

/* Which kind of controller the game is shown. */
enum
{
    INPUT_AUTO,    /* analog while a game controller is connected */
    INPUT_DIGITAL, /* digital; a game controller's left stick moves the pad */
    INPUT_ANALOG
};

static int input_mode = INPUT_AUTO;
static SDL_GameController *input_pad;

/* In auto: the game controller was used last (a button, or a stick or
   trigger past half way), not the keyboard; so the game sees the kind of
   controller that is played with when both are there. */
static int input_pad_used;
static unsigned int input_keys_prev;
static unsigned int input_pad_prev;

/* In auto: the touch controls were played with last (touch.h), so the
   game sees an analog controller with their stick. */
static int input_touch_used;
static unsigned int input_touch_prev;

/* An analog input made of the controller's axes, added: each one's value
   times its sign (1 or -1). */
#define INPUT_AXES 4

typedef struct
{
    const char *name;
    const char *pad; /* the default: SDL's axis names, signed */
    int axis[INPUT_AXES];
    int sign[INPUT_AXES];
    int count;
} InputAxis;

/* The game's analog inputs (alphaville_input_axis). */
#define INPUT_AXES_MAX 16

static InputAxis input_axes[INPUT_AXES_MAX];
static int input_axis_count;

#define INPUT_AXIS_SETTINGS input_axis_count

/* The game's numbers (alphaville_input_number). */
#define INPUT_NUMBERS_MAX 16

typedef struct
{
    const AlphavilleNumber *info;
    double value;
} InputNumber;

static InputNumber input_numbers[INPUT_NUMBERS_MAX];
static int input_number_count;

/* The settings' keys (key.SETTING): each press cycles the setting's
   values (settings.h). The game's list, then the settings it leaves out,
   with no keys. */
typedef struct
{
    const char *setting;
    const char *keys; /* the defaults: SDL's key names */
    SDL_Scancode key[INPUT_BINDS];
    int key_count;
} InputHotkey;

#define INPUT_HOTKEYS_MAX 64

static InputHotkey input_hotkeys[INPUT_HOTKEYS_MAX];
static int input_hotkey_count;

#define INPUT_HOTKEYS input_hotkey_count

/* What the game registered: its presets and controls.cfg's comments. */
static AlphavilleControls input_game;

/* A development build's (alphaville_input_scripted). */
static int (*input_script_pad)(void);
static unsigned int (*input_script_pressed)(void);

/* Whether the game is given nothing (alphaville_input_block), and the
   buttons held when it was, kept from it until let go. */
static int input_blocked;
static int input_unblocked; /* gone off since the last read */
static unsigned int input_masked;

/* The buttons held as the record was last made, the port's too. */
static unsigned int input_held;

/* The presets (input_game.presets): the controls a file starts from
   (preset = NAME), each a list of settings over the buttons' and axes' own
   defaults. A file without a preset line has those, as files did before
   there were presets. */

/* Rumble: the game's motor, on or off each frame, played at the share of
   the last eight frames it was on. */
static int input_rumble_on = 1;
static int input_motor;
static unsigned char input_motor_frames;
static int input_motor_sent;
static Uint32 input_motor_time;

/* The game controller's sticks at rest (input_rest_look): the axes are
   looked at once SDL has had a first value of each of them, which on
   Android is at the controller's first move. A stick's axis that rests at
   an end is a trigger's: the sticks are moved to axes that rest in the
   middle where the controller has them, or else read from that end, so
   that the game sees 128 at rest. */
static int input_rest_done;
static int input_rest_end[4];        /* leftx to righty: the end it rests at (-32767, 32767), else 0 */
static Uint32 input_rest_middle[4];  /* since when it has been in the middle, for one taken at an end wrongly */

/* The menu's chords (pad.menu = back+start): each button's state, so that
   the game is not given a chord's buttons (input_chords). */
#define INPUT_CHORD_GRACE 100 /* ms a chord's first button waits for the other before the game has it */
#define INPUT_CHORD_HOLD 500  /* ms both are held to open or close the menu */
#define INPUT_CHORD_TAP 70    /* ms the game has a button let go within the grace */

enum
{
    CHORD_UP,     /* not held */
    CHORD_WAIT,   /* held alone, within the grace: kept from the game */
    CHORD_ALONE,  /* held alone past the grace: the game's */
    CHORD_HELD,   /* held with the chord's other: kept from the game until let go */
    CHORD_TAPPED  /* let go within the grace: the game has it a moment */
};

static unsigned char input_chord_state[SDL_CONTROLLER_BUTTON_MAX];
static Uint32 input_chord_at[SDL_CONTROLLER_BUTTON_MAX];
static Uint32 input_chord_since; /* a chord held whole since, or 0 */
static int input_chord_fired;
static Uint32 input_menu_type = (Uint32)-1; /* the event a chord sends (alphaville_input_menu_event) */

/* The chords' clock, in ms: the game's (PsyCross's blanks, 60 a second,
   50 when the game set the PAL video mode), which a development build's
   --fast runs faster than the wall's, as it does its scripts' times. */
static Uint32 input_clock_blanks(void)
{
    return (Uint32)((Uint64)(unsigned)PsyX_GetVBlanks() * 1000 / (GetVideoMode() == MODE_PAL ? 50 : 60));
}

static Uint32 (*input_clock)(void) = input_clock_blanks;

static char *input_trim(char *s)
{
    char *end;

    while (isspace((unsigned char)*s))
        s++;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        *--end = 0;
    return s;
}

/* One key or controller input of a list, into the button's bindings. */
static void input_bind(InputButton *b, int pad, const char *name)
{
    if (!name[0] || SDL_strcasecmp(name, "none") == 0)
        return;

    if (!pad)
    {
        SDL_Scancode key = SDL_GetScancodeFromName(name);

        if (key == SDL_SCANCODE_UNKNOWN)
            alphaville_error(INPUT_CONFIG ": no key is called \"%s\"", name);
        else if (b->key_count < INPUT_BINDS)
            b->key[b->key_count++] = key;
    }
    else
    {
        InputPadBind bind;
        int sign = 1;

        if (name[0] == '+' || name[0] == '-')
        {
            sign = name[0] == '-' ? -1 : 1;
            name++;
        }
        bind.sign = sign;
        bind.axis = 0;
        bind.with = -1;
        /* a chord: two buttons, the menu's alone (alphaville_input_read
           holds them back from the game) */
        if (strchr(name, '+'))
        {
            char first[64];
            const char *plus = strchr(name, '+');
            size_t n = (size_t)(plus - name);

            if (n >= sizeof first)
                n = sizeof first - 1;
            memcpy(first, name, n);
            first[n] = 0;
            bind.index = SDL_GameControllerGetButtonFromString(input_trim(first));
            bind.with = SDL_GameControllerGetButtonFromString(plus + 1);
            if (b->bit != INPUT_MENU)
                alphaville_error(INPUT_CONFIG ": two buttons together (\"%s\") are for pad.menu alone", name);
            else if (bind.index == SDL_CONTROLLER_BUTTON_INVALID || bind.with == SDL_CONTROLLER_BUTTON_INVALID ||
                     bind.index == bind.with)
                alphaville_error(INPUT_CONFIG ": no two controller buttons are called \"%s\"", name);
            else if (b->pad_count < INPUT_BINDS)
                b->padbind[b->pad_count++] = bind;
            return;
        }
        bind.index = SDL_GameControllerGetButtonFromString(name);
        if (bind.index == SDL_CONTROLLER_BUTTON_INVALID)
        {
            bind.axis = 1;
            bind.index = SDL_GameControllerGetAxisFromString(name);
        }
        if (bind.axis && bind.index == SDL_CONTROLLER_AXIS_INVALID)
            alphaville_error(INPUT_CONFIG ": no controller input is called \"%s\"",
                    name);
        else if (b->pad_count < INPUT_BINDS)
            b->padbind[b->pad_count++] = bind;
    }
}

/* A list of keys or controller inputs, comma-separated, for a button: in
   place of what it had. */
static void input_bind_list(InputButton *b, int pad, const char *list)
{
    char copy[256];
    char *name;

    if (pad)
        b->pad_count = 0;
    else
        b->key_count = 0;

    SDL_strlcpy(copy, list, sizeof(copy));
    for (name = strtok(copy, ","); name; name = strtok(NULL, ","))
        input_bind(b, pad, input_trim(name));
}

/* A list of keys, comma-separated, for a setting's key: in place of what
   it had. */
static void input_hotkey_list(InputHotkey *h, const char *list)
{
    InputButton b;
    char copy[256];
    char *name;
    int i;

    memset(&b, 0, sizeof b);
    SDL_strlcpy(copy, list, sizeof(copy));
    for (name = strtok(copy, ","); name; name = strtok(NULL, ","))
        input_bind(&b, 0, input_trim(name));
    for (i = 0; i < b.key_count; i++)
        h->key[i] = b.key[i];
    h->key_count = b.key_count;
}

static InputHotkey *input_hotkey(const char *name)
{
    int i;

    for (i = 0; i < INPUT_HOTKEYS; i++)
        if (SDL_strcasecmp(input_hotkeys[i].setting, name) == 0)
            return &input_hotkeys[i];
    return NULL;
}

/* A list of a controller's axes, comma-separated and signed, for an
   analog input: in place of what it had. */
static void input_axis_list(InputAxis *a, const char *list)
{
    char copy[256];
    char *name;

    a->count = 0;
    SDL_strlcpy(copy, list, sizeof(copy));
    for (name = strtok(copy, ","); name; name = strtok(NULL, ","))
    {
        int sign = 1;
        SDL_GameControllerAxis axis;

        name = input_trim(name);
        if (!name[0] || SDL_strcasecmp(name, "none") == 0)
            continue;
        if (name[0] == '+' || name[0] == '-')
        {
            sign = name[0] == '-' ? -1 : 1;
            name++;
        }
        axis = SDL_GameControllerGetAxisFromString(name);
        if (axis == SDL_CONTROLLER_AXIS_INVALID)
            alphaville_error(INPUT_CONFIG ": no controller axis is called \"%s\"",
                    name);
        else if (a->count < INPUT_AXES)
        {
            a->axis[a->count] = axis;
            a->sign[a->count] = sign;
            a->count++;
        }
    }
}

static InputButton *input_button(const char *name)
{
    int i;

    for (i = 0; i < INPUT_BUTTONS; i++)
        if (SDL_strcasecmp(input_buttons[i].name, name) == 0)
            return &input_buttons[i];
    return NULL;
}

static InputAxis *input_axis_setting(const char *name)
{
    int i;

    for (i = 0; i < INPUT_AXIS_SETTINGS; i++)
        if (SDL_strcasecmp(input_axes[i].name, name) == 0)
            return &input_axes[i];
    return NULL;
}

static InputNumber *input_number(const char *name)
{
    int i;

    for (i = 0; i < input_number_count; i++)
        if (SDL_strcasecmp(input_numbers[i].info->name, name) == 0)
            return &input_numbers[i];
    return NULL;
}

/* A number's value as controls.cfg gives it: from 0 to its max, or with
   none, any, off 0. */
static double input_number_value(const InputNumber *n, const char *value)
{
    double v = SDL_atof(value);

    if (n->info->max <= 0)
        return SDL_strcasecmp(value, "off") == 0 ? 0 : v;
    return v < 0 ? 0 : v > n->info->max ? n->info->max : v;
}

static const AlphavillePreset *input_preset(const char *name)
{
    int i;

    for (i = 0; i < input_game.preset_count; i++)
        if (SDL_strcasecmp(input_game.presets[i].name, name) == 0)
            return &input_game.presets[i];
    return NULL;
}

unsigned int alphaville_input_bit(const char *name)
{
    const InputButton *b = input_button(name);

    return b ? b->bit : 0;
}

/* A line of controls.cfg: "mode = auto", "key.cross = K, Space",
   "pad.cross = a", "throttle = -righty", "rumble = on"; # starts a
   comment. */
static void input_config_line(char *line, int number)
{
    char *eq;
    char *name;
    char *value;
    InputButton *b;
    InputAxis *a;
    InputNumber *n;
    InputHotkey *h;

    line[strcspn(line, "#\r\n")] = 0;
    name = input_trim(line);
    if (!name[0])
        return;
    eq = strchr(name, '=');
    if (!eq)
    {
        alphaville_error(INPUT_CONFIG " line %d: no '='", number);
        return;
    }
    *eq = 0;
    name = input_trim(name);
    value = input_trim(eq + 1);

    if (SDL_strcasecmp(name, "mode") == 0)
    {
        if (SDL_strcasecmp(value, "digital") == 0)
            input_mode = INPUT_DIGITAL;
        else if (SDL_strcasecmp(value, "analog") == 0)
            input_mode = INPUT_ANALOG;
        else
            input_mode = INPUT_AUTO;
    }
    else if ((a = input_axis_setting(name)) != NULL)
        input_axis_list(a, value);
    else if ((n = input_number(name)) != NULL)
        n->value = input_number_value(n, value);
    else if (SDL_strcasecmp(name, "preset") == 0)
        ; /* read first (input_config_read) */
    else if (SDL_strcasecmp(name, "rumble") == 0)
        input_rumble_on = SDL_strcasecmp(value, "off") != 0 && SDL_strcasecmp(value, "0") != 0;
    else if (SDL_strncasecmp(name, "key.", 4) == 0 && (b = input_button(name + 4)) != NULL)
        input_bind_list(b, 0, value);
    else if (SDL_strncasecmp(name, "key.", 4) == 0 && (h = input_hotkey(name + 4)) != NULL)
        input_hotkey_list(h, value);
    else if (SDL_strncasecmp(name, "pad.", 4) == 0 && (b = input_button(name + 4)) != NULL)
        input_bind_list(b, 1, value);
    else
        alphaville_error(INPUT_CONFIG " line %d: \"%s\" is not a setting",
                number, name);
}

/* A button's keys or controller inputs, or an analog input's axes, as a
   line of controls.cfg gives them. */
static void input_print_keys(FILE *f, const InputButton *b)
{
    int i;

    for (i = 0; i < b->key_count; i++)
        fprintf(f, "%s%s", i ? ", " : "", SDL_GetScancodeName(b->key[i]));
    if (!b->key_count)
        fputs("none", f);
}

static void input_print_pad(FILE *f, const InputButton *b)
{
    int i;

    for (i = 0; i < b->pad_count; i++)
    {
        const InputPadBind *p = &b->padbind[i];

        fprintf(f, "%s%s%s", i ? ", " : "", p->axis && p->sign < 0 ? "-" : "",
                p->axis ? SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)p->index)
                        : SDL_GameControllerGetStringForButton((SDL_GameControllerButton)p->index));
        if (!p->axis && p->with >= 0)
            fprintf(f, "+%s", SDL_GameControllerGetStringForButton((SDL_GameControllerButton)p->with));
    }
    if (!b->pad_count)
        fputs("none", f);
}

static void input_print_axes(FILE *f, const InputAxis *a)
{
    int i;

    for (i = 0; i < a->count; i++)
        fprintf(f, "%s%s%s", i ? ", " : "", a->sign[i] < 0 ? "-" : "",
                SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)a->axis[i]));
    if (!a->count)
        fputs("none", f);
}

static const char *input_text(const char *text)
{
    return text ? text : "";
}

/* controls.cfg for the player to change: the preset's settings, as they
   are now, commented out (#key.cross = K, Space), so that another preset
   takes the place of all of them and a line put back changes one. */
static void input_config_write(const char *path)
{
    FILE *f = fopen(path, "w");
    int i;

    if (!f)
        return;

    fprintf(f,
            "# Alphaville's controls: which keys and which game controller inputs\n"
            "# press the buttons of the console's controller, and the port's own.\n"
            "# Delete this file to have the defaults back.\n"
            "#\n"
            "# preset = the controls to start from:\n");
    for (i = 0; i < input_game.preset_count; i++)
        fprintf(f, "#   %s: %s.\n", input_game.presets[i].name, input_game.presets[i].about);
    fprintf(f,
            "#   A line below changes one of its settings: the preset's are written\n"
            "#   out commented (#key.cross = K, Space); take away the # and change it.\n"
            "%s"
            "# key.BUTTON = keys, by SDL's names (Up, Return, Space, Left Shift, A,\n"
            "#   Keypad 5), up to four, comma-separated, or none.\n"
            "# pad.BUTTON = a game controller's buttons or axes, by SDL's names (a, b,\n"
            "#   x, y, back, start, leftshoulder, dpup, leftstick; lefttrigger,\n"
            "#   righttrigger, leftx, lefty, rightx, righty). An axis presses the\n"
            "#   button past half way; -lefty is the left stick up. pad.menu takes\n"
            "#   two buttons held together too (back+start), which the game is\n"
            "#   not given.\n"
            "# mode = auto, digital or analog: the controller the game sees. auto is\n"
            "#   analog while the game controller is the one played with (it was\n"
            "#   used last, or just connected), its sticks the controller's, and\n"
            "#   digital while the keyboard is. In digital the left stick moves the\n"
            "#   direction pad too.\n"
            "%s"
            "# key.SETTING = keys, as key.BUTTON: each press changes one of\n"
            "#   alphaville.cfg's settings (vertices, edges, ...) to its next value.\n"
            "#   key.menu and pad.menu open and close the settings menu.\n"
            "#\n"
            "%s"
            "\n"
            "preset = %s\n"
            "mode = auto\n"
            "rumble = on\n"
            "\n",
            input_text(input_game.about_presets), input_text(input_game.about), input_text(input_game.about_end),
            input_text(input_game.preset_new));
    for (i = 0; i < INPUT_AXIS_SETTINGS; i++)
    {
        fprintf(f, "#%s = ", input_axes[i].name);
        input_print_axes(f, &input_axes[i]);
        fputc('\n', f);
    }
    for (i = 0; i < input_number_count; i++)
        fprintf(f, "#%s = %g\n", input_numbers[i].info->name, input_numbers[i].value);
    fprintf(f, "\n# The settings' keys: each press changes the setting to its next value\n"
               "# (alphaville.cfg's, docs/settings.md); key.menu opens the settings menu.\n");
    for (i = 0; i < INPUT_HOTKEYS; i++)
    {
        const InputHotkey *h = &input_hotkeys[i];
        int k;

        fprintf(f, "#key.%s = ", h->setting);
        for (k = 0; k < h->key_count; k++)
            fprintf(f, "%s%s", k ? ", " : "", SDL_GetScancodeName(h->key[k]));
        if (!h->key_count)
            fputs("none", f);
        fputc('\n', f);
    }
    for (i = 0; i < INPUT_BUTTONS; i++)
    {
        const InputButton *b = &input_buttons[i];

        fputc('\n', f);
        if (b->about[0])
            fprintf(f, "# %s: %s\n", b->name, b->about);
        fprintf(f, "#key.%s = ", b->name);
        input_print_keys(f, b);
        fprintf(f, "\n#pad.%s = ", b->name);
        input_print_pad(f, b);
        fputc('\n', f);
    }
    fclose(f);
    alphaville_prefs_sync();
}

/* A preset's settings, over what there is. */
static void input_preset_apply(const AlphavillePreset *p)
{
    char copy[2048];
    char *line, *next;
    int number = 0;

    SDL_strlcpy(copy, p->settings, sizeof copy);
    for (line = copy; *line; line = next)
    {
        next = line + strcspn(line, "\n");
        if (*next)
            *next++ = 0;
        input_config_line(line, ++number);
    }
}

static void input_add_button(const AlphavilleButton *info)
{
    InputButton *b;

    if (input_button_count == INPUT_BUTTONS_MAX || input_button(info->name))
        return;
    b = &input_buttons[input_button_count++];
    memset(b, 0, sizeof *b);
    b->name = info->name;
    b->bit = info->bit;
    b->keys = info->keys ? info->keys : "";
    b->pad = info->pad ? info->pad : "";
    b->about = info->about ? info->about : "";
}

static void input_add_hotkey(const char *setting, const char *keys)
{
    InputHotkey *h;

    if (input_hotkey_count == INPUT_HOTKEYS_MAX || input_hotkey(setting))
        return;
    h = &input_hotkeys[input_hotkey_count++];
    memset(h, 0, sizeof *h);
    h->setting = setting;
    h->keys = keys ? keys : "";
}

void alphaville_input_register(const AlphavilleControls *controls)
{
    int i;

    memset(&input_game, 0, sizeof input_game);
    if (controls)
        input_game = *controls;

    input_button_count = 0;
    for (i = 0; i < input_game.button_count; i++)
        input_add_button(&input_game.buttons[i]);
    input_add_button(&input_menu_button);

    input_axis_count = 0;
    for (i = 0; i < input_game.axis_count && input_axis_count < INPUT_AXES_MAX; i++)
    {
        memset(&input_axes[input_axis_count], 0, sizeof input_axes[0]);
        input_axes[input_axis_count].name = input_game.axes[i].name;
        input_axes[input_axis_count].pad = input_game.axes[i].pad ? input_game.axes[i].pad : "none";
        input_axis_count++;
    }

    input_number_count = 0;
    for (i = 0; i < input_game.number_count && input_number_count < INPUT_NUMBERS_MAX; i++)
    {
        input_numbers[input_number_count].info = &input_game.numbers[i];
        input_numbers[input_number_count].value = input_game.numbers[i].value;
        input_number_count++;
    }
}

void alphaville_input_scripted(int (*pad)(void), unsigned int (*pressed)(void))
{
    input_script_pad = pad;
    input_script_pressed = pressed;
}

/* controls.cfg read (written first, with the new file's preset, if it is
   not there): the buttons', axes', keys' and numbers' own defaults, the
   file's preset over them, then its lines. */
static void input_config_load(void)
{
    const AlphavillePreset *preset_new;
    char *path;
    FILE *f;
    int i;

    input_mode = INPUT_AUTO;
    input_rumble_on = 1;
    /* The buttons' and axes' own defaults, which the presets change. */
    for (i = 0; i < INPUT_BUTTONS; i++)
    {
        input_bind_list(&input_buttons[i], 0, input_buttons[i].keys);
        input_bind_list(&input_buttons[i], 1, input_buttons[i].pad);
    }
    for (i = 0; i < INPUT_AXIS_SETTINGS; i++)
        input_axis_list(&input_axes[i], input_axes[i].pad);
    for (i = 0; i < INPUT_HOTKEYS; i++)
        input_hotkey_list(&input_hotkeys[i], input_hotkeys[i].keys);
    for (i = 0; i < input_number_count; i++)
        input_numbers[i].value = input_numbers[i].info->value;

    path = alphaville_prefs_path(INPUT_CONFIG);
    if (path)
    {
        f = fopen(path, "r");
        if (f)
        {
            char line[512];
            int number = 0;
            const AlphavillePreset *preset = NULL;

            /* The preset first, wherever its line is; then the rest over
               it. */
            while (fgets(line, sizeof(line), f))
            {
                char *name = line;
                char *eq;

                number++;
                line[strcspn(line, "#\r\n")] = 0;
                eq = strchr(line, '=');
                if (!eq)
                    continue;
                *eq = 0;
                name = input_trim(name);
                if (SDL_strcasecmp(name, "preset") != 0)
                    continue;
                preset = input_preset(input_trim(eq + 1));
                if (!preset)
                    alphaville_error(INPUT_CONFIG " line %d: no preset is called \"%s\"",
                            number, input_trim(eq + 1));
            }
            if (preset)
                input_preset_apply(preset);
            rewind(f);
            number = 0;
            while (fgets(line, sizeof(line), f))
                input_config_line(line, ++number);
            fclose(f);
        }
        else
        {
            preset_new = input_game.preset_new ? input_preset(input_game.preset_new) : NULL;
            if (preset_new)
                input_preset_apply(preset_new);
            input_config_write(path);
        }
        free(path);
    }
}

/* A preset of the settings chosen (settings.h): controls.cfg's preset line
   changed to `name`, the rest of the file as it is (the player's own lines
   still over the preset), and read again. Nothing for a name that is not a
   preset, or a file that is not there or already has it. */
static void input_preset_choose(const char *name)
{
    char *path = alphaville_prefs_path(INPUT_CONFIG);
    char *text = NULL;
    size_t size = 0, cap = 0, start = 0, end = 0;
    int found = 0;
    char line[512];
    FILE *f;

    if (!path || !input_preset(name) || !(f = fopen(path, "r")))
    {
        free(path);
        return;
    }
    /* the file, and where its preset line is */
    while (fgets(line, sizeof line, f))
    {
        size_t n = strlen(line);
        char copy[512];
        char *eq, *key;

        if (size + n + 1 > cap)
        {
            char *more = (char *)realloc(text, cap = (size + n + 1) * 2);

            if (!more)
            {
                free(text);
                fclose(f);
                free(path);
                return;
            }
            text = more;
        }
        memcpy(text + size, line, n + 1);
        SDL_strlcpy(copy, line, sizeof copy);
        copy[strcspn(copy, "#\r\n")] = 0;
        eq = strchr(copy, '=');
        if (eq && !found)
        {
            *eq = 0;
            key = input_trim(copy);
            if (SDL_strcasecmp(key, "preset") == 0)
            {
                found = 1;
                start = size;
                end = size + n;
                if (SDL_strcasecmp(input_trim(eq + 1), name) == 0)
                {
                    /* already the preset */
                    free(text);
                    fclose(f);
                    free(path);
                    return;
                }
            }
        }
        size += n;
    }
    fclose(f);
    if (!text)
    {
        free(path);
        return;
    }
    /* a file without a preset line (the original's, 0.2's) has it put first */
    if (!found)
        start = end = 0;
    f = fopen(path, "w");
    if (f)
    {
        fwrite(text, 1, start, f);
        fprintf(f, "preset = %s\n", name);
        fwrite(text + end, 1, size - end, f);
        fclose(f);
        alphaville_prefs_sync();
        alphaville_log("controls: preset = %s", name);
        input_config_load();
    }
    free(text);
    free(path);
}

void alphaville_input_init(void)
{
    int i;

    /* The platform's menu alone, when no game registered its controls. */
    if (!input_button_count)
        alphaville_input_register(NULL);

    /* The settings' keys: the game's, then every other setting's, with
       none (settings.h). */
    input_hotkey_count = 0;
    for (i = 0; i < input_game.hotkey_count; i++)
        input_add_hotkey(input_game.hotkeys[i].setting, input_game.hotkeys[i].keys);
    for (i = 0; i < alphaville_settings_count(); i++)
        input_add_hotkey(alphaville_settings_info(i)->key, "");

    input_config_load();
    /* a preset of the settings chosen chooses controls.cfg's too */
    alphaville_settings_controls(input_preset_choose);

    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER) && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) < 0)
        alphaville_error("no game controllers: %s", SDL_GetError());
    if (input_menu_type == (Uint32)-1)
        input_menu_type = SDL_RegisterEvents(1);
}

/* A game controller opened or let go: its axes looked at again, its
   chords from the start. */
static void input_pad_fresh(void)
{
    input_rest_done = 0;
    memset(input_rest_end, 0, sizeof input_rest_end);
    memset(input_chord_state, 0, sizeof input_chord_state);
    input_chord_since = 0;
    input_chord_fired = 0;
}

/* The first game controller connected, opened; NULL if there is none. One
   connected while running (SDL sees it with the events PsyCross reads each
   frame) is opened then, and is the one played with. */
static SDL_GameController *input_controller(void)
{
    int i;

    /* A development build's --script: its own controller, in the place of
       any other. */
    if (input_script_pad)
    {
        int id = input_script_pad();

        if (id >= 0 && (!input_pad || SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(input_pad)) != id))
        {
            for (i = 0; i < SDL_NumJoysticks(); i++)
            {
                if (SDL_JoystickGetDeviceInstanceID(i) == id)
                {
                    if (input_pad)
                        SDL_GameControllerClose(input_pad);
                    input_pad = SDL_GameControllerOpen(i);
                    input_pad_fresh();
                    input_pad_used = 1;
                    input_pad_prev = ~0u;
                    input_motor_sent = 0;
                    alphaville_log("game controller: %s", SDL_GameControllerName(input_pad));
                    break;
                }
            }
        }
    }

    if (input_pad && !SDL_GameControllerGetAttached(input_pad))
    {
        SDL_GameControllerClose(input_pad);
        input_pad = NULL;
        input_pad_used = 0;
        input_motor_sent = 0;
        input_pad_fresh();
        alphaville_log("game controller disconnected");
    }
    if (!input_pad && SDL_WasInit(SDL_INIT_GAMECONTROLLER))
    {
        for (i = 0; i < SDL_NumJoysticks() && !input_pad; i++)
        {
            if (SDL_IsGameController(i))
                input_pad = SDL_GameControllerOpen(i);
        }
        if (input_pad)
        {
            input_pad_fresh();
            input_pad_used = 1;
            input_pad_prev = ~0u; /* what is held now is not a new press */
            alphaville_log("game controller: %s", SDL_GameControllerName(input_pad));
        }
    }
    return input_pad;
}

int alphaville_input_connected(void)
{
    return input_pad != NULL;
}

/* A controller's axis as the port reads it: SDL's, but a stick's axis
   that rests at an end (input_rest_end) from that end, half its travel,
   so 0 at rest. */
static int input_pad_axis(SDL_GameController *pad, int axis)
{
    int v = SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)axis);

    if (axis >= SDL_CONTROLLER_AXIS_LEFTX && axis <= SDL_CONTROLLER_AXIS_RIGHTY && input_rest_end[axis])
        v = (v - input_rest_end[axis]) / 2;
    return v;
}

/* A button as the game is given it: a chord's (input_chords) kept from
   it, or held a moment after a tap. */
static int input_pad_button(SDL_GameController *pad, int button)
{
    if (button >= 0 && button < SDL_CONTROLLER_BUTTON_MAX)
    {
        if (input_chord_state[button] == CHORD_WAIT || input_chord_state[button] == CHORD_HELD)
            return 0;
        if (input_chord_state[button] == CHORD_TAPPED)
            return 1;
    }
    return SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)button);
}

static int input_pad_pressed(SDL_GameController *pad, const InputPadBind *bind)
{
    if (!bind->axis && bind->with >= 0)
        return 0; /* a chord: the menu's, read by input_chords */
    if (!bind->axis)
        return input_pad_button(pad, bind->index);

    return input_pad_axis(pad, bind->index) * bind->sign > 16384;
}

/* An analog input of the controller's axes: -32767 to 32767. */
static int input_axis_value(SDL_GameController *pad, const InputAxis *a)
{
    int v = 0;
    int i;

    for (i = 0; i < a->count; i++)
        v += input_pad_axis(pad, a->axis[i]) * a->sign[i];
    return v > 32767 ? 32767 : v < -32767 ? -32767 : v;
}

/* The game's scale, -4096 to 4096, with a dead zone of an eighth around
   rest, where it is 0. */
static int input_axis_game(SDL_GameController *pad, const InputAxis *a)
{
    int v = input_axis_value(pad, a);
    int dead = 4096;

    if (v > dead)
        return (v - dead) * 4096 / (32767 - dead);
    if (v < -dead)
        return (v + dead) * 4096 / (32767 - dead);
    return 0;
}

int alphaville_input_axis(const char *name)
{
    const InputAxis *a;

    if (input_blocked)
        return 0;
    /* the touch controls' throttle lever, while a finger holds it or it is
       drifting back to the middle (touch.h) */
    if (strcmp(name, "throttle") == 0)
    {
        int lever;

        if (alphaville_touch_throttle(&lever))
            return lever;
    }
    a = input_axis_setting(name);
    if (!a || !input_pad)
        return 0;
    return input_axis_game(input_pad, a);
}

unsigned int alphaville_input_held(void)
{
    return input_held;
}

double alphaville_input_number(const char *name)
{
    const InputNumber *n = input_number(name);

    return n ? n->value : 0;
}

#ifdef __EMSCRIPTEN__
/* SDL has no rumble on the web: the browser's gamepad of the same name,
   else the first, plays it (the Gamepad API's vibrationActuator, where the
   browser has it). */
EM_JS(void, input_web_rumble, (const char *name, int strong, int weak, int ms), {
    var pads = navigator.getGamepads ? navigator.getGamepads() : [];
    var id = UTF8ToString(name);
    var pad = null;
    for (var i = 0; i < pads.length; i++)
        if (pads[i] && pads[i].connected && (pads[i].id === id || !pad))
            pad = pads[i];
    if (!pad || !pad.vibrationActuator)
        return;
    if (ms > 0)
        pad.vibrationActuator.playEffect("dual-rumble", { duration: ms, strongMagnitude: strong / 65535,
                                                          weakMagnitude: weak / 65535 }).catch(function() {});
    else if (pad.vibrationActuator.reset)
        pad.vibrationActuator.reset().catch(function() {});
});
#endif

static void input_controller_rumble(SDL_GameController *pad, int strength, int ms)
{
    if (SDL_GameControllerRumble(pad, (Uint16)strength, (Uint16)strength, (Uint32)ms) == 0)
        return;
#ifdef __EMSCRIPTEN__
    input_web_rumble(SDL_JoystickName(SDL_GameControllerGetJoystick(pad)), strength, strength, ms);
#endif
}

void alphaville_input_rumble(int on)
{
    input_motor = on != 0;
}

static int input_between; /* a read between two of the game's frames */

void alphaville_input_between(int on)
{
    input_between = on;
}

/* Once a frame of the game's: the motor's last eight frames as a strength,
   sent when it changes and again before the last one sent runs out. */
static void input_rumble_update(SDL_GameController *pad)
{
    int frames = 0;
    int strength;
    int i;
    Uint32 now = SDL_GetTicks();

    if (!input_between)
        input_motor_frames = (unsigned char)(input_motor_frames << 1 | input_motor);
    for (i = 0; i < 8; i++)
        frames += input_motor_frames >> i & 1;
    strength = input_rumble_on ? frames * 0xFFFF / 8 : 0;

    if (!pad)
        return;
    if (strength && (strength != input_motor_sent || now - input_motor_time >= 100))
    {
        input_controller_rumble(pad, strength, 200);
        input_motor_time = now;
    }
    else if (!strength && input_motor_sent)
    {
        input_controller_rumble(pad, 0, 0);
    }
    input_motor_sent = strength;
}

/* An axis's value, -32768 to 32767, as the console's controller gives a
   stick: 0 to 255, 128 at rest. */
static unsigned char input_pad_byte(int v)
{
    v = v < -32768 ? -32768 : v > 32767 ? 32767 : v;
    return (unsigned char)((v + 32768) >> 8);
}

/* A stick's axis as the console's controller gives it: 0 to 255. */
static unsigned char input_axis(SDL_GameController *pad, SDL_GameControllerAxis axis)
{
    return input_pad_byte(input_pad_axis(pad, axis));
}

static const char *const input_slot_names[6] = { "leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger" };

/* The controller's mapping with the six axes' entries given (-1: none):
   SDL's own string, those entries put in place of its. Applied to the
   controller at once. */
static int input_remap(SDL_GameController *pad, const int slot[6])
{
    char *old = SDL_GameControllerMapping(pad);
    char out[2048];
    char *field, *save = NULL;
    int n = 0, i, ok;

    if (!old)
        return 0;
    /* keyed by this controller's own GUID, not the one of the mapping SDL
       found for it (which can be another's, told apart by "crc:", a field
       SDL puts back from the GUID) */
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(SDL_GameControllerGetJoystick(pad)), out, sizeof out);
    SDL_strlcat(out, ",", sizeof out);
    for (field = SDL_strtokr(old, ",", &save); field; field = SDL_strtokr(NULL, ",", &save), n++)
    {
        int skip = n == 0 || strncmp(field, "crc:", 4) == 0;

        for (i = 0; n >= 2 && i < 6; i++)
        {
            size_t len = strlen(input_slot_names[i]);

            if (strncmp(field, input_slot_names[i], len) == 0 && field[len] == ':')
                skip = 1;
        }
        if (skip || !field[0])
            continue;
        SDL_strlcat(out, field, sizeof out);
        SDL_strlcat(out, ",", sizeof out);
    }
    SDL_free(old);
    for (i = 0; i < 6; i++)
    {
        char entry[32];

        if (slot[i] < 0)
            continue;
        SDL_snprintf(entry, sizeof entry, "%s:a%d,", input_slot_names[i], slot[i]);
        SDL_strlcat(out, entry, sizeof out);
    }
    ok = SDL_GameControllerAddMapping(out) >= 0;
    if (!ok)
        alphaville_error("game controller: its axes could not be mapped again: %s", SDL_GetError());
    else
        alphaville_log("pad: mapped again: %s", out);
    return ok;
}

/* The controller's axes at rest, once SDL has had a first value of each
   axis a stick is on (on Android, the controller's first move): written to
   the log, the axes' values when SDL first had them and which axis each of
   SDL's six is on; then a stick's axis that rests at an end (a trigger's,
   0 to full that Android gives as -1 to 1) is put right. If other axes
   rest in the middle that no stick is on (the triggers', or none's), the
   sticks are moved to them, the triggers to the axes the sticks leave;
   else that axis is read from its end. */
static void input_rest_look(SDL_GameController *pad)
{
    SDL_Joystick *joy = SDL_GameControllerGetJoystick(pad);
    int count = SDL_JoystickNumAxes(joy);
    Sint16 rest[32];
    int known[32];
    int slot[6], fixed[6];
    int bad[4], bad_count = 0;
    int spare[32], spare_count = 0;
    char line[512];
    int i, j;

    if (count > 32)
        count = 32;
    for (j = 0; j < count; j++)
    {
        rest[j] = 0;
        known[j] = SDL_JoystickGetAxisInitialState(joy, j, &rest[j]) == SDL_TRUE;
    }
    for (i = 0; i < 6; i++)
    {
        SDL_GameControllerButtonBind bind = SDL_GameControllerGetBindForAxis(pad, (SDL_GameControllerAxis)i);

        slot[i] = bind.bindType == SDL_CONTROLLER_BINDTYPE_AXIS && bind.value.axis < count ? bind.value.axis : -1;
        if (i < 4 && slot[i] >= 0 && !known[slot[i]])
            return; /* not yet */
    }
    input_rest_done = 1;

    /* the log: what to send when a controller's sticks are wrong */
    SDL_snprintf(line, sizeof line, "pad: %s: %d axes at rest:", SDL_GameControllerName(pad), count);
    for (j = 0; j < count; j++)
    {
        char v[16];

        if (known[j])
            SDL_snprintf(v, sizeof v, " %d", rest[j]);
        else
            SDL_strlcpy(v, " ?", sizeof v);
        SDL_strlcat(line, v, sizeof line);
    }
    SDL_strlcat(line, "; on", sizeof line);
    for (i = 0; i < 6; i++)
    {
        char v[32];

        SDL_snprintf(v, sizeof v, " %s a%d", input_slot_names[i], slot[i]);
        SDL_strlcat(line, slot[i] >= 0 ? v : "", sizeof line);
    }
    alphaville_log("%s", line);
    {
        char *mapping = SDL_GameControllerMapping(pad);

        if (mapping)
        {
            alphaville_log("pad: mapping: %s", mapping);
            SDL_free(mapping);
        }
    }

    for (i = 0; i < 4; i++)
        if (slot[i] >= 0 && (rest[slot[i]] <= -24576 || rest[slot[i]] >= 24576))
            bad[bad_count++] = i;
    if (!bad_count)
        return;

    /* axes at rest in the middle that no stick is on, in SDL's order */
    for (j = 0; j < count; j++)
    {
        int on_stick = 0;

        for (i = 0; i < 4; i++)
            on_stick |= slot[i] == j;
        if (known[j] && rest[j] > -8192 && rest[j] < 8192 && !on_stick)
            spare[spare_count++] = j;
    }
    if (spare_count >= bad_count)
    {
        int freed[4], freed_count = 0, used = 0;

        memcpy(fixed, slot, sizeof fixed);
        for (i = 0; i < bad_count; i++)
        {
            freed[freed_count++] = slot[bad[i]];
            fixed[bad[i]] = spare[used++];
        }
        /* the triggers whose axes the sticks took (or none's) take those
           the sticks left */
        for (i = 4, j = 0; i < 6; i++)
        {
            int taken = fixed[i] < 0;
            int k;

            for (k = 0; k < used; k++)
                taken |= fixed[i] == spare[k];
            if (taken)
                fixed[i] = j < freed_count ? freed[j++] : -1;
        }
        alphaville_log("pad: %d of the sticks' axes rest at an end: the sticks on a%d a%d a%d a%d, the "
               "triggers on a%d a%d",
               bad_count, fixed[0], fixed[1], fixed[2], fixed[3], fixed[4], fixed[5]);
        if (input_remap(pad, fixed))
            return;
    }
    for (i = 0; i < bad_count; i++)
    {
        int s = bad[i];

        input_rest_end[s] = rest[slot[s]] < 0 ? -32767 : 32767;
        input_rest_middle[s] = 0;
        alphaville_log("pad: %s rests at %d, with no other axis for it: read from there", input_slot_names[s],
               rest[slot[s]]);
    }
}

/* A stick's axis read from an end (input_rest_end) that has stayed in the
   middle three seconds: a stick held all the way as it was first read, and
   not a trigger after all. */
static void input_rest_check(SDL_GameController *pad, Uint32 now)
{
    int i;

    for (i = 0; i < 4; i++)
    {
        int v;

        if (!input_rest_end[i])
            continue;
        v = SDL_GameControllerGetAxis(pad, (SDL_GameControllerAxis)i);
        if (v <= -2048 || v >= 2048)
            input_rest_middle[i] = 0;
        else if (!input_rest_middle[i])
            input_rest_middle[i] = now ? now : 1;
        else if (now - input_rest_middle[i] >= 3000)
        {
            input_rest_end[i] = 0;
            alphaville_log("pad: %s rests in the middle after all", input_slot_names[i]);
        }
    }
}

/* The menu's chords (pad.menu = back+start), at each read: a chord's
   button held alone waits a moment for the other (CHORD_WAIT) before the
   game has it; both held, neither is the game's until let go, and held
   half a second they open or close the menu (an event of input_menu_type,
   which alphaville_input_menu_event takes). A button tapped and let go
   within the wait is the game's a moment after. */
static void input_chords(SDL_GameController *pad, Uint32 now)
{
    const InputButton *menu = input_button("menu");
    unsigned int members = 0, whole = 0;
    int i, b;

    for (i = 0; menu && i < menu->pad_count; i++)
    {
        const InputPadBind *p = &menu->padbind[i];

        if (p->axis || p->with < 0)
            continue;
        members |= 1u << p->index | 1u << p->with;
        if (pad && SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)p->index) &&
            SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)p->with))
            whole |= 1u << p->index | 1u << p->with;
    }
    for (b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++)
    {
        unsigned char *state = &input_chord_state[b];
        int down;

        if (!(members >> b & 1))
        {
            *state = CHORD_UP;
            continue;
        }
        down = pad && SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)b);
        if (whole >> b & 1)
        {
            *state = CHORD_HELD;
            continue;
        }
        switch (*state)
        {
        case CHORD_UP:
        case CHORD_TAPPED:
            if (down)
            {
                *state = CHORD_WAIT;
                input_chord_at[b] = now;
            }
            else if (*state == CHORD_TAPPED && now - input_chord_at[b] >= INPUT_CHORD_TAP)
                *state = CHORD_UP;
            break;
        case CHORD_WAIT:
            if (!down)
            {
                *state = CHORD_TAPPED;
                input_chord_at[b] = now;
            }
            else if (now - input_chord_at[b] >= INPUT_CHORD_GRACE)
                *state = CHORD_ALONE;
            break;
        default: /* alone, or held with the other, which is let go */
            if (!down)
                *state = CHORD_UP;
            break;
        }
    }
    if (!whole)
    {
        input_chord_since = 0;
        input_chord_fired = 0;
        return;
    }
    if (!input_chord_since)
        input_chord_since = now ? now : 1;
    if (!input_chord_fired && now - input_chord_since >= INPUT_CHORD_HOLD)
    {
        input_chord_fired = 1;
        if (input_menu_type != (Uint32)-1)
        {
            SDL_Event e;

            SDL_zero(e);
            e.type = input_menu_type;
            SDL_PushEvent(&e);
        }
        alphaville_log("pad: the menu's buttons held together");
    }
}

void *alphaville_input_controller(void)
{
    return input_pad;
}

int alphaville_input_pad_idle(void)
{
    int i;

    if (!input_pad)
        return 1;
    for (i = 0; i < SDL_CONTROLLER_BUTTON_MAX; i++)
        if (SDL_GameControllerGetButton(input_pad, (SDL_GameControllerButton)i))
            return 0;
    for (i = 0; i < SDL_CONTROLLER_AXIS_MAX; i++)
    {
        int v = input_pad_axis(input_pad, i);

        if (i >= SDL_CONTROLLER_AXIS_TRIGGERLEFT ? v > 16384 : v < -16384 || v > 16384)
            return 0;
    }
    return 1;
}

void alphaville_input_read(unsigned char record[ALPHAVILLE_PAD_RECORD])
{
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    SDL_GameController *pad = input_controller();
    unsigned int held = 0;
    unsigned int key_held = 0;
    unsigned int pad_held = 0;
    int analog;
    unsigned char lx = 128, ly = 128, rx = 128, ry = 128;
    int touch_shown, touch_stick, touch_x, touch_y, touch_lever, touch_throttle;
    unsigned int touch_held;
    Uint32 now = input_clock();
    int i, j;

    if (pad && !input_rest_done)
        input_rest_look(pad);
    if (pad)
        input_rest_check(pad, now);
    input_chords(pad, now);

    for (i = 0; i < INPUT_BUTTONS; i++)
    {
        const InputButton *b = &input_buttons[i];

        for (j = 0; j < b->key_count; j++)
            if (keys[b->key[j]])
                key_held |= b->bit;
        for (j = 0; pad && j < b->pad_count; j++)
            if (input_pad_pressed(pad, &b->padbind[j]))
                pad_held |= b->bit;
    }
    /* The touch controls' buttons and stick, while they are shown (with
       touch = auto, hidden while a game controller is connected). */
    touch_shown = alphaville_touch_shown();
    touch_held = alphaville_touch_buttons();
    touch_stick = alphaville_touch_stick(&touch_x, &touch_y);
    touch_lever = alphaville_touch_throttle(&touch_throttle);
    held = key_held | pad_held | touch_held;
    /* A development build's --press and --script: buttons pressed by the
       clock. */
    if (input_script_pressed)
        held |= input_script_pressed();

    /* Which one is played with: the one a button was pressed on last (on
       the controller, a stick or trigger moved past half way counts). */
    if (pad)
    {
        unsigned int moved = pad_held;

        for (i = 0; i < SDL_CONTROLLER_AXIS_MAX; i++)
        {
            int v = input_pad_axis(pad, i);

            if (v > 16384)
                moved |= 0x10000u << (2 * i);
            if (v < -16384)
                moved |= 0x20000u << (2 * i);
        }
        if (moved & ~input_pad_prev)
            input_pad_used = 1;
        input_pad_prev = moved;
    }
    if (key_held & ~input_keys_prev)
        input_pad_used = 0;
    /* the touch controls: a button pressed, or the stick taken; a key
       pressed or the game controller used after them takes their place */
    {
        unsigned int touched = touch_held | (touch_stick ? 0x80000000u : 0) | (touch_lever ? 0x40000000u : 0);

        if (touched & ~input_touch_prev)
        {
            input_touch_used = 1;
            input_pad_used = 0;
        }
        else if ((key_held & ~input_keys_prev) || (pad && input_pad_used) || !touch_shown)
            input_touch_used = 0;
        input_touch_prev = touched;
    }
    input_keys_prev = key_held;

    analog = input_mode == INPUT_ANALOG ||
             (input_mode == INPUT_AUTO && ((pad && input_pad_used) || input_touch_used));
    input_rumble_update(pad);

    if (pad)
    {
        lx = input_axis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        ly = input_axis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        rx = input_axis(pad, SDL_CONTROLLER_AXIS_RIGHTX);
        ry = input_axis(pad, SDL_CONTROLLER_AXIS_RIGHTY);

    }
    /* The touch controls' stick is the left stick, as a game controller's;
       in digital it moves the direction pad, as a game controller's. */
    if (touch_stick)
    {
        lx = (unsigned char)((touch_x + 32768) >> 8);
        ly = (unsigned char)((touch_y + 32768) >> 8);
    }
    if ((pad || touch_stick) && !analog)
    {
        if (ly < 64)
            held |= 0x0010;
        if (ly > 192)
            held |= 0x0040;
        if (lx < 64)
            held |= 0x0080;
        if (lx > 192)
            held |= 0x0020;
    }

    /* A menu of the port's has the controls: the game is given nothing,
       and what is held as it closes stays from it until let go. */
    if (input_blocked)
    {
        input_masked = held;
        held = 0;
        lx = ly = rx = ry = 128;
    }
    else
    {
        if (input_unblocked)
            input_masked |= held;
        input_unblocked = 0;
        input_masked &= held;
        held &= ~input_masked;
    }
    held &= ~INPUT_MENU;

    input_held = held;
    record[0] = 0;
    record[1] = analog ? 0x73 : 0x41;
    record[2] = (unsigned char)~held;
    record[3] = (unsigned char)(~held >> 8);
    record[4] = rx;
    record[5] = ry;
    record[6] = lx;
    record[7] = ly;
}

const char *alphaville_input_hotkey(int scancode)
{
    int i, k;

    for (i = 0; i < INPUT_HOTKEYS; i++)
        for (k = 0; k < input_hotkeys[i].key_count; k++)
            if ((int)input_hotkeys[i].key[k] == scancode)
                return input_hotkeys[i].setting;
    return NULL;
}

int alphaville_input_menu_event(const void *event)
{
    const SDL_Event *e = (const SDL_Event *)event;
    const InputButton *b = input_button("menu");
    int i;

    /* The system's Back, always: Android's back button and gesture
       (android.c keeps it from ending the game; GameActivity sends a
       handheld's back button as this, not as the controller's Select). */
    if (e->type == SDL_KEYDOWN && !e->key.repeat &&
        (e->key.keysym.scancode == SDL_SCANCODE_AC_BACK || e->key.keysym.sym == SDLK_AC_BACK))
        return 1;
    /* a chord held (input_chords) */
    if (input_menu_type != (Uint32)-1 && e->type == input_menu_type)
        return 1;
    if (!b)
        return 0;
    if (e->type == SDL_KEYDOWN && !e->key.repeat)
    {
        for (i = 0; i < b->key_count; i++)
            if (b->key[i] == e->key.keysym.scancode)
                return 1;
    }
    else if (e->type == SDL_CONTROLLERBUTTONDOWN)
    {
        for (i = 0; i < b->pad_count; i++)
            if (!b->padbind[i].axis && b->padbind[i].with < 0 && b->padbind[i].index == e->cbutton.button)
                return 1;
    }
    return 0;
}

void alphaville_input_block(int on)
{
    /* off: the next read's held buttons kept from the game too, for a
       press the menu saw (its closing button) before a read did */
    if (input_blocked && !on)
        input_unblocked = 1;
    input_blocked = on;
}
