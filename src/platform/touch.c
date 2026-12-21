/* Touch controls (touch.h). */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "input.h"
#include "touch.h"

/* The settings (alphaville_touch_settings). */
static int touch_mode = ALPHAVILLE_TOUCH_AUTO;
static int touch_left;
static float touch_size = 1.0f;
static float touch_opacity = 0.5f;

/* A touch screen was touched (or this is Android, which has one). */
#ifdef __ANDROID__
static int touch_screen = 1;
#else
static int touch_screen;
#endif

/* Whether they were shown at the last look, for the log. */
static int touch_was_shown = -1;

/* The settings menu is open (alphaville_touch_menu). */
static int touch_menu_open;

/* The fingers down: each on a control (its index), on the stick, or on
   nothing (a finger that came down elsewhere). */
#define TOUCH_FINGERS 10
#define TOUCH_NONE (-1)
#define TOUCH_ON_STICK (-2)
#define TOUCH_ON_LEVER (-3)

typedef struct
{
    SDL_FingerID id;
    int on;          /* a control's index, TOUCH_ON_STICK or TOUCH_NONE */
    float x0, y0;    /* where it came down, in the window's units: the stick's centre */
    float x, y;      /* where it is */
} TouchFinger;

static TouchFinger touch_fingers[TOUCH_FINGERS];
static int touch_finger_count;

/* The layout in the window as it was at the last event or look. */
static AlphavilleTouchControl touch_controls[ALPHAVILLE_TOUCH_CONTROLS];
static int touch_control_count;
static float touch_w, touch_h;

/* The lever's place (1 at the top of its track, -1 at the bottom) and the
   stick's lean as they are drawn: the lever is the game's throttle too, and
   drifts back to the middle when let go; the stick's lean eases back. */
static float touch_lever;
static float touch_sdx, touch_sdy;
static Uint32 touch_ease_at;

/* --- The layout --------------------------------------------------------- */

static void touch_add(AlphavilleTouchControl *out, int *n, const char *name, int shape, float x, float y, float w,
                      float h)
{
    AlphavilleTouchControl *c = &out[(*n)++];

    c->name = name;
    c->shape = shape;
    c->x = x;
    c->y = y;
    c->w = w;
    c->h = h;
}

/* In units of the window's height (u), the buttons on the right: the
   stick's base plate at the bottom left; the throttle lever, as tall as the
   plate, at the bottom right corner; the face buttons left of the lever, in
   a block as on the top of a flight stick's grip: the red button (circle,
   the missile) top left, the big silver one (triangle) top right, the ribbed
   rocker (cross, the machine gun) bottom left, the black round one (square)
   bottom right; select and start at the bottom in the middle; the menu's
   small button at the top in the middle. The shoulder buttons are laid out
   in the top corners, though not shown (touch.h). With left, each mirrored
   across the window. */
int alphaville_touch_layout(float w, float h, int left, float size, AlphavilleTouchControl *out)
{
    /* the height, or in a window narrower than 4:3 three quarters of the
       width (in a square or upright window too, the controls side by side) */
    const float u = w * 0.75f < h ? w * 0.75f : h;
    const float m = 0.05f * u;            /* the margin */
    const float e = 0.03f * u;            /* the plate's and the lever's, from the window's edges */
    const float pw = 0.15f * u * size;    /* a shoulder button */
    const float ph = 0.085f * u * size;
    const float sw = 0.12f * u * size;    /* select and start */
    const float sh = 0.06f * u * size;
    const float mr = 0.035f * u * size;   /* the menu's */
    const float half = 0.20f * u * size;  /* half the face buttons' block */
    const float r_red = 0.065f * u * size, r_silver = 0.085f * u * size, r_rocker = 0.080f * u * size, r_black = 0.080f * u * size;
    /* The stick's base plate (a square) and the lever (as tall, 0.4 as wide):
       up to the middle line of the window, as far as there is room for them
       beside select and start (the plate) and the face buttons (the lever). */
    float p = (0.5f * h - e) * size;
    const float room_left = w * 0.5f - 0.04f * u - sw - e;
    const float room_right = (w * 0.5f - e - 0.06f * u - 2 * half - sw) / 0.40f;
    float lw, xc, yc;
    int n = 0;
    int i;

    if (p > room_left)
        p = room_left;
    if (p > room_right)
        p = room_right;
    lw = 0.40f * p;
    xc = w - e - lw - 0.03f * u - half; /* the block's middle */
    yc = h - e - half;

    touch_add(out, &n, "stick", ALPHAVILLE_TOUCH_STICK, e, h - e - p, p, p);
    touch_add(out, &n, "throttle", ALPHAVILLE_TOUCH_LEVER, w - e - lw, h - e - p, lw, p);
    touch_add(out, &n, "triangle", ALPHAVILLE_TOUCH_ROUND, xc + 0.086f * u * size - r_silver, yc - 0.086f * u * size - r_silver, 2 * r_silver, 2 * r_silver);
    touch_add(out, &n, "circle", ALPHAVILLE_TOUCH_ROUND, xc - 0.086f * u * size - r_red, yc - 0.086f * u * size - r_red, 2 * r_red, 2 * r_red);
    touch_add(out, &n, "cross", ALPHAVILLE_TOUCH_ROUND, xc - 0.086f * u * size - r_rocker, yc + 0.071f * u * size - r_rocker, 2 * r_rocker, 2 * r_rocker);
    touch_add(out, &n, "square", ALPHAVILLE_TOUCH_ROUND, xc + 0.086f * u * size - r_black, yc + 0.091f * u * size - r_black, 2 * r_black, 2 * r_black);
    touch_add(out, &n, "l2", ALPHAVILLE_TOUCH_PILL, m, m, pw, ph);
    touch_add(out, &n, "l1", ALPHAVILLE_TOUCH_PILL, m, m + ph + 0.03f * u, pw, ph);
    touch_add(out, &n, "r2", ALPHAVILLE_TOUCH_PILL, w - m - pw, m, pw, ph);
    touch_add(out, &n, "r1", ALPHAVILLE_TOUCH_PILL, w - m - pw, m + ph + 0.03f * u, pw, ph);
    touch_add(out, &n, "select", ALPHAVILLE_TOUCH_PILL, w * 0.5f - 0.02f * u - sw, h - m - sh, sw, sh);
    touch_add(out, &n, "start", ALPHAVILLE_TOUCH_PILL, w * 0.5f + 0.02f * u, h - m - sh, sw, sh);
    touch_add(out, &n, "menu", ALPHAVILLE_TOUCH_ROUND, w * 0.5f - mr, m * 0.5f, 2 * mr, 2 * mr);

    /* Mirrored: the stick on the right, the buttons on the left; L and R
       keep their sides, as on the controller. */
    if (left)
    {
        for (i = 0; i < n; i++)
        {
            if (out[i].name[0] == 'l' || out[i].name[0] == 'r')
                continue;
            out[i].x = w - out[i].x - out[i].w;
        }
    }
    return n;
}

/* The lever's track: the handle's idle place and how far it goes each way,
   in the same proportions the overlay draws the housing and its slot. */
void alphaville_touch_lever_track(const AlphavilleTouchControl *c, float *mid, float *half)
{
    const float top = c->y + 0.085f * c->h, bottom = c->y + 0.915f * c->h;
    const float t0 = top + 0.12f * (bottom - top), t1 = bottom - 0.12f * (bottom - top);

    *mid = (t0 + t1) * 0.5f;
    *half = (t1 - t0) * 0.5f;
}

/* How far x, y is outside the control's shape, in the window's units: 0
   inside. */
static float touch_distance(const AlphavilleTouchControl *c, float x, float y)
{
    float dx, dy;

    if (c->shape == ALPHAVILLE_TOUCH_ROUND)
    {
        float r = c->w * 0.5f;
        float d;

        dx = x - (c->x + r);
        dy = y - (c->y + r);
        d = sqrtf(dx * dx + dy * dy) - r;
        return d > 0 ? d : 0;
    }
    dx = x < c->x ? c->x - x : x > c->x + c->w ? x - c->x - c->w : 0;
    dy = y < c->y ? c->y - y : y > c->y + c->h ? y - c->y - c->h : 0;
    return sqrtf(dx * dx + dy * dy);
}

/* A finger a little outside a button still presses it (a quarter of the
   button's smaller side): the nearest such. */
int alphaville_touch_hit(const AlphavilleTouchControl *controls, int count, float x, float y)
{
    int best = -1;
    float best_d = 0;
    int i;

    for (i = 0; i < count; i++)
    {
        const AlphavilleTouchControl *c = &controls[i];
        float reach = 0.25f * (c->w < c->h ? c->w : c->h);
        float d;

        if (c->shape == ALPHAVILLE_TOUCH_STICK || c->shape == ALPHAVILLE_TOUCH_LEVER || alphaville_touch_hidden_name(c->name))
            continue;
        d = touch_distance(c, x, y);
        if (d <= reach && (best < 0 || d < best_d))
        {
            best = i;
            best_d = d;
        }
    }
    return best;
}

int alphaville_touch_stick_side(float w, float h, int left, float x, float y)
{
    if (y < h * 0.2f)
        return 0;
    return left ? x > w * 0.55f : x < w * 0.45f;
}

/* --- The fingers -------------------------------------------------------- */

static void touch_relayout(void)
{
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    int w = 0, h = 0;

    if (window)
        SDL_GetWindowSize(window, &w, &h);
    if (w <= 0 || h <= 0)
    {
        w = 1280;
        h = 960;
    }
    touch_w = (float)w;
    touch_h = (float)h;
    touch_control_count = alphaville_touch_layout(touch_w, touch_h, touch_left, touch_size, touch_controls);
}

static const char *touch_on_name(int on)
{
    return on == TOUCH_ON_STICK   ? "stick"
           : on == TOUCH_ON_LEVER ? "throttle"
           : on >= 0 && on < touch_control_count ? touch_controls[on].name
                                                 : "nothing";
}

static TouchFinger *touch_finger(SDL_FingerID id)
{
    int i;

    for (i = 0; i < touch_finger_count; i++)
        if (touch_fingers[i].id == id)
            return &touch_fingers[i];
    return NULL;
}

/* The stick's value from its finger: -32767 to 32767 each way, as far as
   its ring. */
static void touch_stick_value(const TouchFinger *f, int *x, int *y)
{
    const float r = touch_controls[0].w * 0.30f; /* full deflection: a third of the plate from where the finger came down */
    float dx = (f->x - f->x0) / r, dy = (f->y - f->y0) / r;
    float len = sqrtf(dx * dx + dy * dy);

    if (len > 1)
    {
        dx /= len;
        dy /= len;
    }
    *x = (int)lrintf(dx * 32767);
    *y = (int)lrintf(dy * 32767);
}

static int touch_finger_on(int on)
{
    int i;

    for (i = 0; i < touch_finger_count; i++)
        if (touch_fingers[i].on == on)
            return i;
    return -1;
}

/* Whether a finger coming down at x, y is on the lever: its strip, a little
   wider (a buttons' touch is looked for first). */
static int touch_lever_at(float x, float y)
{
    const float u = touch_w * 0.75f < touch_h ? touch_w * 0.75f : touch_h;
    const float pad = 0.02f * u;
    const AlphavilleTouchControl *c = &touch_controls[1];

    return touch_control_count > 1 && c->shape == ALPHAVILLE_TOUCH_LEVER && x >= c->x - pad && x < c->x + c->w + pad &&
           y >= c->y - pad && y < c->y + c->h + pad;
}

/* The lever follows its finger (with a small detent at idle); let go, it
   drifts slowly back to the middle, the further out the longer. The stick,
   as it is drawn, leans with its finger and eases back. */
static void touch_ease(void)
{
    const Uint32 now = SDL_GetTicks();
    float dt = touch_ease_at ? (float)(now - touch_ease_at) / 1000.0f : 0.0f;
    const int s = touch_finger_on(TOUCH_ON_STICK), l = touch_finger_on(TOUCH_ON_LEVER);

    touch_ease_at = now;
    if (dt > 0.1f)
        dt = 0.1f;
    if (touch_control_count < 2)
        touch_relayout();
    if (s >= 0)
    {
        int vx, vy;

        touch_stick_value(&touch_fingers[s], &vx, &vy);
        touch_sdx = vx / 32767.0f;
        touch_sdy = vy / 32767.0f;
    }
    else
    {
        const float k = expf(-dt / 0.10f);

        touch_sdx *= k;
        touch_sdy *= k;
        if (fabsf(touch_sdx) < 0.004f)
            touch_sdx = 0;
        if (fabsf(touch_sdy) < 0.004f)
            touch_sdy = 0;
    }
    if (l >= 0 && touch_control_count > 1)
    {
        float mid, half, v;

        alphaville_touch_lever_track(&touch_controls[1], &mid, &half);
        v = (mid - touch_fingers[l].y) / half;
        v = v > 1.0f ? 1.0f : v < -1.0f ? -1.0f : v;
        touch_lever = fabsf(v) < 0.07f ? 0.0f : (v > 0 ? 1.0f : -1.0f) * (fabsf(v) - 0.07f) / 0.93f;
    }
    else if (touch_lever != 0.0f)
    {
        const float step = dt * (0.35f + 0.9f * fabsf(touch_lever));

        touch_lever = fabsf(touch_lever) <= step ? 0.0f : touch_lever - (touch_lever > 0 ? step : -step);
    }
}

int alphaville_touch_throttle(int *throttle)
{
    *throttle = 0;
    if (touch_was_shown <= 0)
    {
        touch_lever = 0.0f;
        return 0;
    }
    touch_ease();
    if (touch_lever == 0.0f)
        return touch_finger_on(TOUCH_ON_LEVER) >= 0;
    *throttle = (int)lrintf((ALPHAVILLE_TOUCH_TOP_IS_BRAKE ? -touch_lever : touch_lever) * 4096.0f);
    return 1;
}

void alphaville_touch_release(void)
{
    if (touch_finger_count)
        printf("alphaville: touch: all let go\n");
    touch_finger_count = 0;
}

static int touch_connected(void)
{
    return alphaville_input_connected();
}

void alphaville_touch_menu(int open)
{
    touch_menu_open = open;
}

int alphaville_touch_shown(void)
{
    int shown = !touch_menu_open && (touch_mode == ALPHAVILLE_TOUCH_ALWAYS ||
                                     (touch_mode == ALPHAVILLE_TOUCH_AUTO && touch_screen && !touch_connected()));

    if (shown != touch_was_shown)
    {
        if (shown)
            printf("alphaville: touch: shown, buttons on the %s, size %.2f, opacity %.2f\n",
                   touch_left ? "left" : "right", touch_size, touch_opacity);
        else if (touch_was_shown > 0)
            printf("alphaville: touch: hidden%s\n", touch_menu_open                                     ? ": the menu"
                                                    : touch_mode == ALPHAVILLE_TOUCH_AUTO && touch_connected() ? ": a game controller"
                                                                                                              : "");
        touch_was_shown = shown;
        if (!shown)
            alphaville_touch_release();
    }
    return shown;
}

int alphaville_touch_event(const void *event)
{
    const SDL_Event *e = (const SDL_Event *)event;
    TouchFinger *f;
    float x, y;

    if (e->type != SDL_FINGERDOWN && e->type != SDL_FINGERMOTION && e->type != SDL_FINGERUP)
        return 0;
    /* A trackpad's fingers are not on the screen; the mouse's touches
       (SDL's, when asked for) are not a finger either. */
    if (e->tfinger.touchId == SDL_MOUSE_TOUCHID)
        return 0;
    {
        SDL_TouchDeviceType kind = SDL_GetTouchDeviceType(e->tfinger.touchId);

        if (kind == SDL_TOUCH_DEVICE_INDIRECT_ABSOLUTE || kind == SDL_TOUCH_DEVICE_INDIRECT_RELATIVE)
            return 0;
    }
    if (e->type == SDL_FINGERDOWN && !touch_screen)
    {
        touch_screen = 1;
        printf("alphaville: touch: a touch screen\n");
    }
    if (!alphaville_touch_shown())
        return 0;

    touch_relayout();
    x = e->tfinger.x * touch_w;
    y = e->tfinger.y * touch_h;
    f = touch_finger(e->tfinger.fingerId);

    if (e->type == SDL_FINGERDOWN)
    {
        int on;
        int i;

        if (!f)
        {
            if (touch_finger_count == TOUCH_FINGERS)
                return 1;
            f = &touch_fingers[touch_finger_count++];
        }
        f->id = e->tfinger.fingerId;
        f->x0 = f->x = x;
        f->y0 = f->y = y;
        on = alphaville_touch_hit(touch_controls, touch_control_count, x, y);
        if (on < 0 && touch_lever_at(x, y))
        {
            /* one finger on the throttle lever */
            for (i = 0; i < touch_finger_count; i++)
                if (touch_fingers[i].on == TOUCH_ON_LEVER && &touch_fingers[i] != f)
                    break;
            on = i == touch_finger_count ? TOUCH_ON_LEVER : TOUCH_NONE;
        }
        else if (on < 0 && alphaville_touch_stick_side(touch_w, touch_h, touch_left, x, y))
        {
            /* one finger on the stick */
            for (i = 0; i < touch_finger_count; i++)
                if (touch_fingers[i].on == TOUCH_ON_STICK && &touch_fingers[i] != f)
                    break;
            on = i == touch_finger_count ? TOUCH_ON_STICK : TOUCH_NONE;
        }
        f->on = on < 0 && on != TOUCH_ON_STICK && on != TOUCH_ON_LEVER ? TOUCH_NONE : on;
        printf("alphaville: touch: down on %s\n", touch_on_name(f->on));
        if (f->on >= 0 && strcmp(touch_controls[f->on].name, "menu") == 0)
        {
            f->on = TOUCH_NONE;
            return 2;
        }
        return 1;
    }
    if (!f)
        return 1;
    if (e->type == SDL_FINGERMOTION)
    {
        f->x = x;
        f->y = y;
        /* slid from a button onto another, or off it (let go); not onto
           the menu's */
        if (f->on >= 0 || f->on == TOUCH_NONE)
        {
            int on = alphaville_touch_hit(touch_controls, touch_control_count, x, y);

            if (on >= 0 && strcmp(touch_controls[on].name, "menu") == 0)
                on = TOUCH_NONE;
            if (on < 0)
                on = TOUCH_NONE;
            if (on != f->on)
            {
                printf("alphaville: touch: slid from %s to %s\n", touch_on_name(f->on), touch_on_name(on));
                f->on = on;
            }
        }
        return 1;
    }
    /* up */
    if (f->on == TOUCH_ON_STICK)
    {
        int sx, sy;

        touch_stick_value(f, &sx, &sy);
        printf("alphaville: touch: up from stick at %d %d\n", sx, sy);
    }
    else
        printf("alphaville: touch: up from %s\n", touch_on_name(f->on));
    *f = touch_fingers[--touch_finger_count];
    return 1;
}

unsigned int alphaville_touch_buttons(void)
{
    unsigned int held = 0;
    int i;

    if (touch_was_shown <= 0)
        return 0;
    for (i = 0; i < touch_finger_count; i++)
        if (touch_fingers[i].on >= 0)
            held |= alphaville_input_bit(touch_controls[touch_fingers[i].on].name);
    return held;
}

int alphaville_touch_stick(int *x, int *y)
{
    int i;

    *x = *y = 0;
    if (touch_was_shown <= 0)
        return 0;
    for (i = 0; i < touch_finger_count; i++)
    {
        if (touch_fingers[i].on == TOUCH_ON_STICK)
        {
            touch_stick_value(&touch_fingers[i], x, y);
            return 1;
        }
    }
    return 0;
}

void alphaville_touch_settings(int mode, int left, float size, float opacity)
{
    int changed = touch_mode != mode || touch_left != left || touch_size != size || touch_opacity != opacity;

    touch_mode = mode;
    touch_left = left;
    touch_size = size;
    touch_opacity = opacity;
    /* the fingers' controls change places: let go */
    if (changed)
    {
        alphaville_touch_release();
        if (touch_was_shown > 0)
            touch_was_shown = -1; /* logged again, with the new settings */
    }
}

int alphaville_touch_view(AlphavilleTouchView *view, float w, float h)
{
    int i;

    memset(view, 0, sizeof *view);
    view->count = alphaville_touch_layout(w, h, touch_left, touch_size, view->controls);
    view->opacity = touch_opacity;
    view->stick_radius = view->controls[0].w * 0.30f;
    touch_ease();
    view->stick_dx = touch_sdx;
    view->stick_dy = touch_sdy;
    view->lever = touch_lever;
    view->lever_held = touch_finger_on(TOUCH_ON_LEVER) >= 0;
    view->held[1] = view->lever_held;
    /* the fingers' places from the layout they came down in, scaled to
       this one (the same window, but for a resize) */
    for (i = 0; i < touch_finger_count; i++)
    {
        const TouchFinger *f = &touch_fingers[i];
        float sx = touch_w > 0 ? w / touch_w : 1, sy = touch_h > 0 ? h / touch_h : 1;

        if (f->on >= 0 && f->on < view->count)
            view->held[f->on] = 1;
        else if (f->on == TOUCH_ON_STICK)
        {
            int vx, vy;

            touch_stick_value(f, &vx, &vy);
            view->stick_held = 1;
            view->held[0] = 1;
            view->stick_x = f->x0 * sx;
            view->stick_y = f->y0 * sy;
            view->knob_x = view->stick_x + vx / 32767.0f * view->stick_radius;
            view->knob_y = view->stick_y + vy / 32767.0f * view->stick_radius;
        }
    }
    return view->count;
}

int alphaville_touch_place(const char *name, float *x, float *y)
{
    int i;

    touch_relayout();
    for (i = 0; i < touch_control_count; i++)
    {
        const AlphavilleTouchControl *c = &touch_controls[i];

        if (strcmp(c->name, name) == 0)
        {
            *x = (c->x + c->w * 0.5f) / touch_w;
            *y = (c->y + c->h * 0.5f) / touch_h;
            return 1;
        }
    }
    return 0;
}
