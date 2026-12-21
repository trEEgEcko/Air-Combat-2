/* Touch controls (docs/controls.md, "Touch"): a stick and the console's
   buttons drawn over the game for a touch screen, the port's own shapes,
   and the fingers on them read as the controller in the first port.

   They are shown while no game controller is connected, on a touch screen:
   on Android from the start, elsewhere from the first touch of the screen
   (a trackpad's fingers are not the screen's), and hidden as soon as a
   game controller is connected, or with touch = off (alphaville.cfg); with
   touch = always they are shown with a game controller too. The
   settings touchlayout, touchsize and touchopacity place them, size them
   and make them more or less see-through.

   The stick is where a finger comes down on the stick's side of the screen
   (not on a button), and goes as far as its ring: the console's left
   stick, the record analog while the touch controls were played with last
   (input.h). The buttons press the bits of the buttons of controls.cfg's
   names (cross, circle, l1, start...); a finger slid from one button to
   another presses the other, and one slid off a button lets it go. A
   small button at the top opens the settings menu (overlay.h), which
   draws them.

   The stick sits on a base plate, drawn as a small 3D stick that leans with
   the finger; beside it, at the corner, is the throttle lever: a finger on
   it slides the handle up and down, and it drifts slowly back to the
   middle (the cruising speed) when let go. It is the game's analog
   throttle (alphaville_input_axis "throttle"). */
#ifndef ALPHAVILLE_TOUCH_H
#define ALPHAVILLE_TOUCH_H

#ifdef __cplusplus
extern "C" {
#endif

/* A control's shape. */
enum
{
    ALPHAVILLE_TOUCH_ROUND, /* a circle in the box */
    ALPHAVILLE_TOUCH_PILL,  /* a box with round ends */
    ALPHAVILLE_TOUCH_STICK, /* the stick's base plate, at its place at rest */
    ALPHAVILLE_TOUCH_LEVER  /* the throttle lever's strip */
};

/* A control as laid out: its name (a button's in controls.cfg, or "stick"
   or "menu"), its shape and its box in the window's units, from the top
   left. */
typedef struct
{
    const char *name;
    int shape;
    float x, y, w, h;
} AlphavilleTouchControl;

#define ALPHAVILLE_TOUCH_CONTROLS 13

/* The shoulder buttons (L1, L2, R1, R2) are neither shown nor taken: the
   throttle lever is the throttle (the game's L1 and R1), and the yaw (L2 and
   R2, the game's EXPERT controls) is for a game controller. 1 shows them. */
#define ALPHAVILLE_TOUCH_SHOW_SHOULDERS 0

/* Whether the control is one of the shoulder buttons, not shown and not taken. */
static inline int alphaville_touch_hidden_name(const char *name)
{
    return !ALPHAVILLE_TOUCH_SHOW_SHOULDERS && (name[0] == 'l' || name[0] == 'r') && name[1] >= '1' && name[1] <= '2' && name[2] == 0;
}

/* The controls laid out in a window of w by h: with the buttons on the
   right (left 0) or on the left (1, the stick on the right), at a size
   (1 medium, smaller or larger). Returns how many, at most
   ALPHAVILLE_TOUCH_CONTROLS. */
int alphaville_touch_layout(float w, float h, int left, float size, AlphavilleTouchControl *out);

/* The control at x, y of that layout: its index, or -1 for none (the
   stick's at rest is not one: its side of the screen is, below). */
int alphaville_touch_hit(const AlphavilleTouchControl *controls, int count, float x, float y);

/* Whether a finger at x, y (not on a control) takes the stick: on the
   stick's side of the window, below its top fifth. */
int alphaville_touch_stick_side(float w, float h, int left, float x, float y);

/* SDL's finger events (an SDL_Event*): 1 for one the touch controls took,
   2 for a press of the settings menu's button, which the overlay opens it
   for (overlay.h), 0 for any other. */
int alphaville_touch_event(const void *event);

/* The settings menu opened (1) or closed (0): they are hidden while it is
   open. */
void alphaville_touch_menu(int open);

/* Whether they are shown now: as above, and not while the settings menu is
   open. */
int alphaville_touch_shown(void);

/* All fingers let go (the menu opened, a controller connected). */
void alphaville_touch_release(void);

/* The buttons held by fingers, as the record's bits (input.h); 0 while
   hidden. */
unsigned int alphaville_touch_buttons(void);

/* The stick: 1 while a finger holds it, with x and y from -32767 to 32767,
   up and left negative; 0 at rest. */
int alphaville_touch_stick(int *x, int *y);

/* The throttle lever: 1 while a finger holds it or it is still drifting
   back, with the throttle in the game's scale, -4096 (thrust down) to 4096
   (thrust up); 0 at rest, where the aircraft keeps its cruising speed. */
int alphaville_touch_throttle(int *throttle);

/* Which end of the lever is the brake: 1 the top (pushing the lever up pulls
   the thrust down, down gives more), 0 the other way about. */
#define ALPHAVILLE_TOUCH_TOP_IS_BRAKE 1

/* The lever's track in its box: where the handle is at idle, and how far it
   goes each way, in the window's units. */
void alphaville_touch_lever_track(const AlphavilleTouchControl *c, float *mid, float *half);

/* The settings (settings.c's apply): touch = auto, always or off (mode,
   below); touchlayout = right or left; touchsize = medium, small or large;
   touchopacity = 50, 25, 75 or 100 (percent). */
enum
{
    ALPHAVILLE_TOUCH_OFF,
    ALPHAVILLE_TOUCH_AUTO,  /* on a touch screen, while no game controller is connected */
    ALPHAVILLE_TOUCH_ALWAYS /* with a game controller too, on any screen */
};
void alphaville_touch_settings(int mode, int left, float size, float opacity);

/* The middle of the control of that name in the window now, as fractions
   of its width and height: 1, or 0 for no such control. For a script's
   fingers (a development build's --script), whose touch device is
   ALPHAVILLE_TOUCH_SCRIPT. */
int alphaville_touch_place(const char *name, float *x, float *y);
#define ALPHAVILLE_TOUCH_SCRIPT 0x414C5048

/* For drawing (overlay.cpp): the controls as laid out in the window now,
   each one held or not, the stick's centre and knob while held, and the
   opacity. Returns how many controls. */
typedef struct
{
    AlphavilleTouchControl controls[ALPHAVILLE_TOUCH_CONTROLS];
    int held[ALPHAVILLE_TOUCH_CONTROLS];
    int count;
    int stick_held;
    float stick_x, stick_y; /* where the finger came down while held */
    float knob_x, knob_y;   /* where it is */
    float stick_radius;     /* full deflection */
    float stick_dx, stick_dy; /* the stick as it is drawn: -1 to 1, easing back to 0 when let go */
    float lever;            /* the handle as it is drawn: 1 at the top of its track, -1 at the bottom */
    int lever_held;
    float opacity;
} AlphavilleTouchView;

int alphaville_touch_view(AlphavilleTouchView *view, float w, float h);

#ifdef __cplusplus
}
#endif

#endif /* ALPHAVILLE_TOUCH_H */
