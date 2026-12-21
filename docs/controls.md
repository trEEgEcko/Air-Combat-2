# Controls

The keyboard, or a game controller (any SDL knows: Xbox, PlayStation,
Switch and most others; on the web, any the browser knows), is the
console's controller. Both work at once: the game sees an analog pad,
flown with the left stick, while the game controller is the one played
with (it was used last, or was just connected), and a digital pad while
the keyboard is. A controller can be connected and disconnected while
the game runs. On a touch screen, a stick and the controller's buttons are
drawn over the game while no controller is connected ([below](#touch)).

## Presets

`controls.cfg` starts from a preset, `preset = NAME`:

- **modern**, for a new `controls.cfg`: the right stick looks around, the
  triggers are the throttle and the shoulder buttons the rudder.
- **original**: the console's controller as the game has it, with the
  port's analog throttle and rudder on the right stick. A `controls.cfg`
  without a preset line, as Alphaville 0.2 and before wrote it, has this.
- **original+camera**: the original's buttons, with the right stick
  looking around instead.

Choosing the settings' `modern` or `console` preset ([settings](settings.md))
changes the preset line to `modern` or `original` and reads the file again;
its other lines, a player's changes among them, stay as they are (the
commented lines below it still show the preset it was written with).

The game's own controls are chosen in OPTION, KEY CONFIG. With its
defaults:

| Console | Keyboard | modern | original | In flight | In menus |
|---|---|---|---|---|---|
| direction pad | arrow keys | d-pad (left stick when digital) | the same | pitch and roll (up: nose down) | move |
| R1 / L1 | W / S | | right / left shoulder | throttle up / down | |
| L2 / R2 | A / D | left / right shoulder | left / right trigger | yaw (expert controls) | |
| ✕ | K, Space | A (bottom) | the same | machine gun | choose |
| ○ | L | B (right) | the same | missile | |
| △ | I | Y (top) | the same | next target; held, the target view | back |
| □ | J | X (left) | the same | map | |
| Select | V | Back, L3 | Back | view: the cockpit or behind the aircraft | |
| Start | Enter, Escape | Start | the same | pause | start |
| | | right / left trigger | right stick up / down | throttle, analog: more / less thrust, at rest the cruising speed | |
| | | | right stick left / right | yaw, analog (expert controls) | |
| | numpad 4, 6, 8, 2 | right stick | | look around | |
| | numpad 5, B | R3 | | look back | |

The menus' buttons are the USA release's. The European and the Japanese
releases, as on the console, choose with ○ and go back with △, ✕ or □.

original+camera has the original's buttons, the right stick and the keys
looking around as in modern, R3 looking back and L3 changing the view.
The original has none of the look, and △ is the game's.

The game reads an analog throttle and rudder only from an analog
joystick; the port gives them to any game controller, while they are moved
(the buttons still work at rest). Pulled part way, the throttle sets a
speed between cruising and the aircraft's top speed, as in the game, and
the aircraft gets there as fast as it is pulled: half pulled, at half the
rate. All the way, it is the game's own rate; never faster. The controller rumbles with the game's
vibration (on in KEY CONFIG, which has it as VIBRATION), in the browser too
where it can.

Yaw is in the game's EXPERT controls only: in NOVICE, the game's default,
L2, R2 and the analog yaw do nothing. Choose EXPERT in OPTION, KEY CONFIG,
MODE. After MODE is changed with a game controller, the game asks to
calibrate its sticks, as it did for an analog controller: move both to the
top, the bottom, the left and the right, release them, and press Start.

Press Start to skip the opening briefing. Holding △ and pressing ✕ also works.

## The look and the target view

These are the port's. They turn the view, in the cockpit and behind the
aircraft, and nothing else: the game plays the same without them (the
`look` test, [testing](testing.md)).

- **Look around:** the view turns with the right stick (or the keys) as
  far as it is pushed, all the way to behind at the sides and straight up
  and down (`lookside`, `lookupdown`), and comes back when it is let go.
  Behind the aircraft, the camera goes round it.
- **Look back:** while R3 is held, the view is turned half round: from the
  cockpit, behind; from behind the aircraft, from ahead of it, back at it.
- **The target view:** △ held for a quarter of a second turns the view to
  the player's target, until it is let go; from behind the aircraft, from
  behind it on the line to the target, rolled as the aircraft is. The view
  pans there and back over four tenths of a second. The target stays the one it was. A
  shorter press picks the next target, as in the game, when it is let go.
  It is the game's next target button, whichever KEY CONFIG makes it, and
  the previous target button too.

The game also changes the target by itself: a target off the screen for a
second while an enemy is on it is replaced by the nearest on the screen.
`retarget=manual` keeps it until the button is pressed or it is destroyed
([settings](settings.md)); the button does the same with each. In a
window wider or taller than 4:3 with `widescreen=on`, the screen is the
console's share of the window (`retarget=original`, the default: as far
in from its edges, in proportion, as the game's from the console's) or
the whole window (`auto`, `manual`): a target there has its box, the
button goes to it, and it is not off the screen.

While the view is turned, the middle of the HUD (the heading, the speed
and the altitude, the pitch lines, the sights) stays with the aircraft's
nose: it moves across the screen as the view turns away from it, and is
not drawn when the view is more than 60 degrees off. The target boxes and
their labels are wherever the view shows the targets, those the game's
camera does not see too; the game still picks and locks only what its
camera sees.
The HUD's corners (the fuel, the radar, the damage, the missiles, the
time), the radio's messages and the banners stay on the screen, and so,
behind the aircraft, do the speed and the altitude at its sides. The
gun's flash is not drawn. Behind the aircraft, seen from below or ahead,
where the game's camera never is, the game's model of it has gaps: there
each face is drawn from its back too, so the far side shows through
rather than the sky. `model=replay` ([settings](settings.md)) draws its
whole model instead, the one the replays use.

The kill camera, the landing's camera and the replays are the game's.

## Settings during play

The settings of `alphaville.cfg` can be changed while playing
([settings](settings.md#changed-during-play)): the number row changes one
each to its next value (1 `framerate`, 3 `vertices`, 4
`perspective`, 5 `bilinear`, 6 `mipmapping`, 7 `msaa`, 8 `dithering`, 9 `thinlines`, 0
`widescreen`, - `hud`, = `model`), with a note of the new value at the top
of the window, and F1 opens the settings menu, as does a game
controller's guide button (or its share or capture button), back and
start (Select and Start) held together for half a second, or the
system's Back (Android's back button and back gesture). In the menu the
arrow keys or the directional pad move, Space, Enter or the bottom button
chooses, and Escape, the right button, Back or the menu's key again closes
it; while it is open the game is given nothing from the keyboard or the
controllers, and what is held as it closes is kept from the game until it
is let go. None of these keys is the game's in any preset.

Back and start together are for a controller with no guide button the
system leaves to the game (most of Android's handhelds): the game is
given neither while both are held. One pressed alone waits a tenth of a
second for the other before the game has it, and one tapped and let go
in that time is given to the game just after, so Select and Start play as
before. A handheld's own back button opens the menu as the system's Back,
and its Select stays the game's Select: on Android a back button on a
controller that also has a Select is the system's, and one on a
controller without a Select is that controller's Select.


The keys and controller inputs are set in `controls.cfg`, in the same
folder as `alphaville.cfg`. It is written the first time Alphaville runs,
with `preset = modern` and the preset's settings below it commented out
(`#key.cross = K, Space`); take away the `#` and change a line to change
that setting, or change the preset line for another preset. Delete it to
have the defaults back.

- `key.BUTTON`, `pad.BUTTON`: the keys and controller inputs of each of the
  console's buttons, and of the port's: `lookback`, `lookleft`,
  `lookright`, `lookup`, `lookdown`.
- `throttle`, `yaw`: the analog throttle and rudder, the controller's
  axes; `none` for none.
- `lookx`, `looky`: the look's axes (`-righty` to look up with the stick
  down).
- `lookside`, `lookupdown`: how far the look turns the view with the
  stick all the way, in degrees: to each side (180, behind; at most 180)
  and up and down (90, straight; at most 90).
- `targethold`: the seconds △ is held for the target view (0.25); `0` for
  △ as the game has it.
- `rumble = off` stops the rumble; `mode = digital` or `analog` fixes the
  kind of controller the game sees.
- `key.SETTING`: the keys that change a setting of `alphaville.cfg` to its
  next value (`key.vertices = 3`; `none` for none); `key.menu` and
  `pad.menu`: the keys and controller buttons that open and close the
  settings menu (`F1`; `guide, misc1, back+start`, the last two buttons
  held together, which only `pad.menu` takes). Those are the port's,
  written out commented with the others.

### The sticks at rest

The game sees a stick at rest as 128, the middle (its KEY CONFIG's
calibration shows it there). Some controllers, among them the built-in
ones of Android handhelds, give SDL a trigger on an axis SDL takes for a
stick: a trigger rests at one end, so the stick would rest all the way
over. Once SDL has a first value of each axis (on Android, at the
controller's first move), the port looks at the axes a stick is on; one
that rests at an end is moved to an axis that rests in the middle and no
stick is on (where SDL had put a trigger, the trigger takes the axis the
stick leaves), and with no such axis it is read from its end, half its
travel, 128 at rest. A stick held all the way as the controller is first
read is taken for such an axis until it has rested in the middle for
three seconds.

The log (`Alphaville.log`) has, for each controller, its axes' first
values and which axis each of SDL's sticks and triggers is on
(`pad: NAME: 8 axes at rest: 0 0 -32767 ...`), its SDL mapping, and what
was moved: the lines to send when a controller's sticks are wrong.

## Touch

On a touch screen (an Android phone or tablet, or a computer's touch
screen) the port draws its own controls over the game while no game
controller is connected: on Android from the start, on a computer once
the screen is touched (a trackpad's fingers are not the screen's). They
are hidden as soon as a game controller is connected (but with `touch =
always`), and while the settings menu is open.

- **The stick**, on the left, on a base plate in the cream of the game's
  own joystick icon: a finger put down anywhere on that side, below the
  top fifth and not on a button, is the stick's middle, and moving it
  pushes the stick (drawn as a small 3D stick that leans with it, and
  eases back when let go), all the way a third of the plate away. It is
  the controller's left stick: the game sees an analog pad while the touch
  controls are the ones played with, as with a game controller, and flies
  on it (in the menus it moves the cursor, as a game controller's stick
  does).
- **The throttle lever**, at the bottom right corner, as tall as the
  stick's plate: a finger on it slides its handle up and down, and it
  drifts slowly back to the middle when let go. Its middle is the
  cruising speed; it is the game's analog throttle (`throttle`, in
  [controls.cfg](#presets)), so thrust goes up and down with the handle as
  with a controller's analog throttle (the buttons still work, at rest).
  Its top is the brake and its bottom more thrust
  (`ALPHAVILLE_TOUCH_TOP_IS_BRAKE`, touch.h, flips it).
- **The buttons**, in a block left of the lever, as on the top of a flight
  stick's grip, each a picture, idle and pressed: the red one (○, the
  missile) top left, the big silver one (△) top right, the ribbed rocker
  (✕, the machine gun) bottom left and the black round one (□) bottom
  right; SELECT and START at the bottom in the middle. L1, L2, R1 and R2
  are not shown: the lever is the throttle, and the yaw (L2 and R2, in the
  game's EXPERT controls) is for a game controller
  (`ALPHAVILLE_TOUCH_SHOW_SHOULDERS`, touch.h, shows them again). A finger
  slid from one button onto another presses the other; slid off a button,
  it lets it go. Several fingers press several buttons.
- **The menu's button**, the small one at the top in the middle, opens the
  settings menu, where the touch works as a pointer; Android's back
  gesture opens it too.

Four settings of `alphaville.cfg` lay them out ([settings](settings.md)):
`touch` (`auto`; `always`, with a game controller connected too; or `off`
to never show them), `touchlayout` (`right`, the
buttons on the right; `left`, the stick on the right, L and R keeping
their sides), `touchsize` (`medium`, `small`, `large`) and `touchopacity`
(`50`, `25`, `75`, `100` percent). They take effect at once.

