/* The port's overlay (overlay.h): the settings' notes and menu, drawn with
   Dear ImGui after the game's frame, before it is shown (PsyCross's
   g_cfg_overlay), from SDL's events as PsyCross reads them
   (g_cfg_eventHook). */
#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "imgui.h"
#include "imgui_impl_opengl3.h"
#include "imgui_impl_sdl2.h"

#include "PsyX/PsyX_public.h"

#include "../game/png.h"
#include "input.h"
#include "log.h"
#include "overlay.h"
#include "settings.h"
#include "touch.h"
#include "touch_art.h"

/* How long a note is shown, and the last part of it over which it fades,
   in ms. */
#define NOTE_MS 2000
#define NOTE_FADE_MS 400

static int overlay_ready; /* ImGui started */
static int menu_open;
static char note_text[128];
static Uint32 note_until;
static int style_height; /* the window's height the style was scaled for */

/* The setting the menu last had under the cursor or the keys' focus: its
   help is shown below the list. */
static int menu_focus = -1;
/* The keys' or the controller's place the log last said (menu: at): its
   own, not menu_focus, which the pointer moves too; a row under the pointer
   and another under the keys' focus took menu_focus from each other at
   every frame, and the focused one said its place again each time. */
static int menu_said = -1;
static int menu_said_value = -1;
static const char *menu_said_item; /* a group's item's (alphaville_overlay_item) */
static int menu_opening; /* its first frame: the window given the focus */
/* Opened: the game controller is ImGui's once nothing on it is held
   (alphaville_input_pad_idle), so that what opened the menu (a chord, the
   guide button, a button the game had held) does nothing in it. */
static int menu_pad_wait;

/* The menu's focus on an item of a group's (alphaville_overlay_item), in
   place of a setting's index: its help. */
#define FOCUS_ITEM (-2)
static const char *menu_focus_help;

/* The menu's kinds (alphaville_overlay_kinds). */
static const char *const *menu_kinds;
static int menu_kind_count;

/* The game's groups (alphaville_overlay_group). */
#define MENU_GROUPS 8

static struct
{
    const char *kind;
    void (*draw)(void);
} menu_groups[MENU_GROUPS];
static int menu_group_count;
static const char *tab_name;
static void (*tab_draw)(void);

void alphaville_overlay_tab(const char *name, void (*draw)(void))
{
    tab_name = name;
    tab_draw = draw;
}

/* The game's hook for events while the menu is closed. */
static int (*overlay_hook)(const void *event);

void alphaville_overlay_kinds(const char *const *kinds, int count)
{
    menu_kinds = kinds;
    menu_kind_count = count;
}

void alphaville_overlay_group(const char *kind, void (*draw)(void))
{
    if (menu_group_count < MENU_GROUPS)
    {
        menu_groups[menu_group_count].kind = kind;
        menu_groups[menu_group_count].draw = draw;
        menu_group_count++;
    }
}

void alphaville_overlay_events(int (*hook)(const void *event))
{
    overlay_hook = hook;
}

static void overlay_start(void)
{
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    ImGuiIO *io;

    if (overlay_ready || !window)
        return;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    io = &ImGui::GetIO();
    /* Nothing written beside the program: the settings are alphaville.cfg. */
    io->IniFilename = NULL;
    io->LogFilename = NULL;
    io->Fonts->AddFontDefaultVector();
    ImGui_ImplSDL2_InitForOpenGL(window, SDL_GL_GetCurrentContext());
    ImGui_ImplOpenGL3_Init(NULL);
    overlay_ready = 1;
}

/* The style at the window's size: its text some 1/30 of the window's
   height, and never smaller than ImGui's own. */
static void overlay_scale(void)
{
    int w, h;
    float scale;
    ImGuiStyle *style;

    SDL_GetWindowSize(SDL_GL_GetCurrentWindow(), &w, &h);
    if (h == style_height)
        return;
    style_height = h;
    scale = h / 540.0f;
    if (scale < 1.0f)
        scale = 1.0f;
    style = &ImGui::GetStyle();
    *style = ImGuiStyle();
    ImGui::StyleColorsLight(style);
    /* a light, rounded card: the settings are rows of chips, the chosen one blue */
    style->WindowRounding = 22.0f;
    style->ChildRounding = 12.0f;
    style->PopupRounding = 12.0f;
    style->FrameRounding = 14.0f;
    style->GrabRounding = 10.0f;
    style->ScrollbarRounding = 12.0f;
    style->TabRounding = 12.0f;
    style->WindowBorderSize = 0.0f;
    style->FrameBorderSize = 0.0f;
    style->WindowPadding = ImVec2(20.0f, 16.0f);
    style->FramePadding = ImVec2(10.0f, 8.0f);
    style->ItemSpacing = ImVec2(10.0f, 10.0f);
    style->ScrollbarSize = 26.0f;
    style->GrabMinSize = 40.0f;
    style->Colors[ImGuiCol_ScrollbarBg] = ImVec4(0.90f, 0.91f, 0.95f, 1.0f);
    style->Colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.55f, 0.60f, 0.72f, 1.0f);
    style->Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.45f, 0.52f, 0.68f, 1.0f);
    style->Colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.20f, 0.43f, 0.88f, 1.0f);
    style->Colors[ImGuiCol_WindowBg] = ImVec4(0.973f, 0.973f, 0.973f, 1.0f);
    style->Colors[ImGuiCol_Text] = ImVec4(0.11f, 0.11f, 0.13f, 1.0f);
    style->Colors[ImGuiCol_TextDisabled] = ImVec4(0.42f, 0.43f, 0.46f, 1.0f);
    style->Colors[ImGuiCol_Button] = ImVec4(0.89f, 0.90f, 0.94f, 1.0f);
    style->Colors[ImGuiCol_ButtonHovered] = ImVec4(0.83f, 0.86f, 0.93f, 1.0f);
    style->Colors[ImGuiCol_ButtonActive] = ImVec4(0.75f, 0.81f, 0.92f, 1.0f);
    style->ScaleAllSizes(scale);
    style->FontSizeBase = 16.0f;
    style->FontScaleMain = scale;
}

static int pointer_scripted;
static float pointer_x, pointer_y;

void alphaville_overlay_pointer(float x, float y)
{
    pointer_scripted = 1;
    pointer_x = x;
    pointer_y = y;
}

void alphaville_overlay_note(const char *text)
{
    snprintf(note_text, sizeof note_text, "%s", text);
    note_until = SDL_GetTicks() + NOTE_MS;
    printf("alphaville: note: %s\n", text);
}

void alphaville_overlay_menu(int open)
{
    open = open != 0;
    if (open == menu_open)
        return;
    menu_open = open;
    menu_opening = open;
    menu_pad_wait = open;
    /* each opening says where the focus is */
    menu_said = menu_said_value = -1;
    menu_said_item = NULL;
    alphaville_input_block(open);
    alphaville_touch_menu(open);
    /* ImGui sees nothing while the menu is closed: what it had held is let
       go, so that the key that closed it is not held at the next opening. */
    if (overlay_ready && !open)
    {
        ImGui::GetIO().ClearEventsQueue();
        ImGui::GetIO().ClearInputKeys();
        ImGui::GetIO().ClearInputMouse();
    }
    /* PsyCross hides the pointer in its window; the menu takes the mouse
       too. */
    SDL_ShowCursor(open ? SDL_ENABLE : SDL_DISABLE);
    alphaville_log("menu: %s", open ? "opened" : "closed");
}

int alphaville_overlay_menu_open(void)
{
    return menu_open;
}

/* A setting changed by its key: changed, and noted. */
static void overlay_hotkey(const char *key)
{
    const AlphavilleSettingInfo *s = alphaville_settings_find(key);
    const char *value = alphaville_setting_cycle(key);
    char text[128];

    if (!s || !value)
        return;
    snprintf(text, sizeof text, "%s: %s%s", key, value,
             s->when == ALPHAVILLE_SETTING_RESTART ? " (after a restart)" : "");
    alphaville_overlay_note(text);
}

/* PsyCross's event hook: the menu's key opens and closes it, the settings'
   keys change them while it is closed, and while it is open ImGui has the
   keys, the mouse and the text, which go no further. */
static int overlay_event(const void *event)
{
    const SDL_Event *e = (const SDL_Event *)event;

    if (alphaville_input_menu_event(e))
    {
        alphaville_overlay_menu(!menu_open);
        return 1;
    }
    if (!menu_open)
    {
        /* the touch controls' fingers, and their button for the menu; the
           mouse's moves SDL makes of the fingers go no further while they
           are shown (the model viewer turns with the mouse) */
        switch (alphaville_touch_event(e))
        {
        case 2:
            alphaville_overlay_menu(1);
            return 1;
        case 1:
            return 1;
        }
        if (alphaville_touch_shown() &&
            ((e->type == SDL_MOUSEMOTION && e->motion.which == SDL_TOUCH_MOUSEID) ||
             ((e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) && e->button.which == SDL_TOUCH_MOUSEID) ||
             (e->type == SDL_MOUSEWHEEL && e->wheel.which == SDL_TOUCH_MOUSEID)))
            return 1;
        /* the game's own (the mouse turns the model viewer) */
        if (overlay_hook && overlay_hook(e))
            return 1;
        if (e->type == SDL_KEYDOWN && !e->key.repeat)
        {
            const char *key = alphaville_input_hotkey(e->key.keysym.scancode);

            if (key)
            {
                overlay_hotkey(key);
                return 1;
            }
        }
        return 0;
    }
    if (overlay_ready)
        ImGui_ImplSDL2_ProcessEvent(e);
    return 1;
}

static void overlay_note_draw(Uint32 now)
{
    const ImGuiViewport *view = ImGui::GetMainViewport();
    int left = (int)(note_until - now);
    float alpha = left < NOTE_FADE_MS ? (float)left / NOTE_FADE_MS : 1.0f;

    ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x * 0.5f,
                                   view->WorkPos.y + view->WorkSize.y * 0.06f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowBgAlpha(0.7f * alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::Begin("##note", NULL,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing |
                     ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted(note_text);
    ImGui::End();
    ImGui::PopStyleVar();
}

/* A setting's row: its name, then a button for each of its values, the
   one saved chosen; and what a change waits for. */
/* A setting: its name on the left, and on the right a row of chips, one for
   each value, the chosen one blue (as wide as the row allows, side by side;
   in rows of their own size where they do not fit, under each other). The
   keys and the controller move over them as they did over radio buttons. */
static int menu_chip_held; /* a chip is held this frame: dragging from it scrolls the list */

static void menu_setting(int i)
{
    const AlphavilleSettingInfo *s = alphaville_settings_info(i);
    const char *saved = alphaville_setting_saved(s);
    const ImGuiStyle &style = ImGui::GetStyle();
    const ImVec4 blue(0.20f, 0.43f, 0.88f, 1.0f), blue_hot(0.16f, 0.37f, 0.80f, 1.0f), blue_down(0.12f, 0.31f, 0.70f, 1.0f);
    int v, n = 0, custom;
    int total;
    float longest = 0.0f, equal, avail, spacing, rowx2, pad, x0;
    int stretch;

    /* a value shown, never chosen: the preset's custom, the settings
       changed from any preset's */
    while (n < ALPHAVILLE_SETTING_VALUES && s->values[n])
        n++;
    for (v = 0; v < n && s->values[v] != saved; v++)
        ;
    custom = v == n;
    total = n + (custom ? 1 : 0);

    ImGui::PushID(i);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(s->key);
    ImGui::SameLine(ImGui::GetFontSize() * 9.0f);
    x0 = ImGui::GetCursorPosX();

    avail = ImGui::GetContentRegionAvail().x;
    spacing = style.ItemSpacing.x;
    pad = style.FramePadding.x * 2.0f;
    for (v = 0; v < total; v++)
    {
        const float tw = ImGui::CalcTextSize(v < n ? s->values[v] : saved).x + pad;

        longest = tw > longest ? tw : longest;
    }
    equal = (avail - spacing * (total - 1)) / total;
    stretch = equal >= longest;
    rowx2 = ImGui::GetCursorScreenPos().x + avail;

    for (v = 0; v < total; v++)
    {
        const int shown = v >= n; /* the custom value's chip */
        const char *label = shown ? saved : s->values[v];
        const int on = shown || label == saved;
        const float w = stretch ? equal : ImGui::CalcTextSize(label).x + pad;
        bool pressed;

        if (v)
        {
            if (stretch || ImGui::GetItemRectMax().x + spacing + w <= rowx2)
                ImGui::SameLine();
            else
                ImGui::SetCursorPosX(x0);
        }
        ImGui::PushID(v);
        if (on)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, blue);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, blue_hot);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, blue_down);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        }
        if (shown)
            ImGui::BeginDisabled();
        pressed = ImGui::Button(label, ImVec2(w, 0.0f));
        if (shown)
            ImGui::EndDisabled();
        if (on)
            ImGui::PopStyleColor(4);
        if (ImGui::IsItemActive())
            menu_chip_held = 1;
        if (pressed && !shown)
            alphaville_setting_change(s->key, s->values[v]);
        if (!i && !v)
            ImGui::SetItemDefaultFocus();
        if (!shown && ImGui::IsItemFocused())
        {
            /* the keys' or the controller's place in the menu, for a test,
               said once each time it comes to a value */
            if (menu_said != i || menu_said_value != v)
                printf("alphaville: menu: at %s %s\n", s->key, s->values[v]);
            menu_said = i;
            menu_said_value = v;
            menu_said_item = NULL;
            menu_focus = i;
        }
        else if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            menu_focus = i;
        ImGui::PopID();
    }
    if (s->when == ALPHAVILLE_SETTING_RESTART)
    {
        ImGui::SetCursorPosX(x0);
        ImGui::TextDisabled(alphaville_setting_waits(s) ? "(after a restart: now %s)" : "(after a restart)",
                            alphaville_setting_applied(s));
    }
    ImGui::PopID();
}

/* The card is fixed, so a finger moved over a list scrolls it, over the
   chips too (a chip held while the finger moves on is not pressed: it is let
   go over another place). Called inside the list's child window. */
static void menu_drag_scroll(void)
{
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Left, ImGui::GetFontSize() * 0.5f) && (!ImGui::IsAnyItemActive() || menu_chip_held))
        ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
}

void alphaville_overlay_item(const char *name, const char *help)
{
    if (ImGui::IsItemFocused())
    {
        /* the keys' or the controller's place in the menu, for a test */
        if (!menu_said_item || strcmp(menu_said_item, name) != 0)
            printf("alphaville: menu: at %s\n", name);
        menu_said_item = name;
        menu_said = menu_said_value = -1;
        menu_focus = FOCUS_ITEM;
        menu_focus_help = help;
    }
    else if (ImGui::IsItemHovered())
    {
        menu_focus = FOCUS_ITEM;
        menu_focus_help = help;
    }
}

/* The menu's kinds: the game's, or with none the settings' kinds in the
   table's order, then the groups'. */
static int menu_kind_list(const char **kinds, int max)
{
    int settings = alphaville_settings_count();
    int n = 0;
    int i, k;

    if (menu_kinds)
    {
        for (i = 0; i < menu_kind_count && n < max; i++)
            kinds[n++] = menu_kinds[i];
        return n;
    }
    for (i = 0; i < settings + menu_group_count; i++)
    {
        const char *kind = i < settings ? alphaville_settings_info(i)->kind : menu_groups[i - settings].kind;

        for (k = 0; k < n && strcmp(kinds[k], kind) != 0; k++)
            ;
        if (k == n && n < max)
            kinds[n++] = kind;
    }
    return n;
}

static void menu_settings(void)
{
    const AlphavilleSettingInfo *focus;
    const char *kinds[32];
    int kind_count = menu_kind_list(kinds, 32);
    int i, k;

    ImGui::BeginChild("list", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 4.5f), ImGuiChildFlags_NavFlattened);
    menu_chip_held = 0;
    for (k = 0; k < kind_count; k++)
    {
        int shown = 0;

        for (i = 0; i < alphaville_settings_count(); i++)
        {
            if (strcmp(alphaville_settings_info(i)->kind, kinds[k]) != 0)
                continue;
            if (!shown++)
                ImGui::SeparatorText(kinds[k]);
            menu_setting(i);
        }
        /* the game's groups of the kind, after its settings */
        for (i = 0; i < menu_group_count; i++)
        {
            if (strcmp(menu_groups[i].kind, kinds[k]) != 0)
                continue;
            if (!shown++)
                ImGui::SeparatorText(kinds[k]);
            menu_groups[i].draw();
        }
    }
    menu_drag_scroll();
    ImGui::EndChild();

    /* The help of the setting under the cursor or the keys' focus. */
    ImGui::Separator();
    focus = alphaville_settings_info(menu_focus);
    ImGui::BeginChild("help", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 1.2f));
    if (menu_focus == FOCUS_ITEM && menu_focus_help)
        ImGui::TextWrapped("%s", menu_focus_help);
    else if (focus && focus->help)
        ImGui::TextWrapped("%s: %s", focus->key, focus->help);
    else if (focus)
        ImGui::TextUnformatted(focus->key);
    else
        ImGui::TextWrapped("Changes are saved to alphaville.cfg and take effect at once, but for those "
                           "marked after a restart.");
    ImGui::EndChild();
}

static void menu_draw(void)
{
    const ImGuiViewport *view = ImGui::GetMainViewport();
    bool open = true;

    ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x * 0.5f,
                                   view->WorkPos.y + view->WorkSize.y * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(fminf(view->WorkSize.x * 0.8f, view->WorkSize.y * 1.1f), view->WorkSize.y * 0.92f),
                             ImGuiCond_Appearing);
    if (menu_opening)
        ImGui::SetNextWindowFocus();
    menu_opening = 0;
    ImGui::Begin("Alphaville: settings", &open,
                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
    if (!tab_draw)
        menu_settings();
    else if (ImGui::BeginTabBar("pages"))
    {
        if (ImGui::BeginTabItem("Settings"))
        {
            menu_settings();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(tab_name))
        {
            ImGui::BeginChild("tools", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_NavFlattened);
            menu_chip_held = 0;
            tab_draw();
            menu_drag_scroll();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (ImGui::Button("Close", ImVec2(-FLT_MIN, 0.0f)))
        open = false;

    /* Escape, or the controller's back button (B on Xbox's), closes it
       where ImGui has nothing of its own to close. */
    if (!ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen(NULL, ImGuiPopupFlags_AnyPopupId) &&
        (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)))
        open = false;
    ImGui::End();

    if (!open)
        alphaville_overlay_menu(0);
}

/* The touch controls (touch.h): outlines and see-through fills, brighter
   where a finger holds them, the face buttons with the console's symbols
   drawn as lines, the others with their names. */
static void touch_label(ImDrawList *list, const AlphavilleTouchControl *c, ImU32 col)
{
    const float cx = c->x + c->w * 0.5f, cy = c->y + c->h * 0.5f;
    const float s = c->w * 0.24f;           /* a symbol's half size */
    const float t = c->w * 0.05f;           /* its lines' width */
    const char *text = NULL;

    if (strcmp(c->name, "cross") == 0)
    {
        list->AddLine(ImVec2(cx - s, cy - s), ImVec2(cx + s, cy + s), col, t);
        list->AddLine(ImVec2(cx - s, cy + s), ImVec2(cx + s, cy - s), col, t);
    }
    else if (strcmp(c->name, "circle") == 0)
        list->AddCircle(ImVec2(cx, cy), s, col, 0, t);
    else if (strcmp(c->name, "triangle") == 0)
        list->AddTriangle(ImVec2(cx, cy - s * 1.05f), ImVec2(cx + s * 1.1f, cy + s * 0.75f),
                          ImVec2(cx - s * 1.1f, cy + s * 0.75f), col, t);
    else if (strcmp(c->name, "square") == 0)
        list->AddRect(ImVec2(cx - s * 0.85f, cy - s * 0.85f), ImVec2(cx + s * 0.85f, cy + s * 0.85f), col, 0, 0, t);
    else if (strcmp(c->name, "menu") == 0)
    {
        /* three lines */
        for (int i = -1; i <= 1; i++)
            list->AddLine(ImVec2(cx - s * 1.3f, cy + i * s * 0.8f), ImVec2(cx + s * 1.3f, cy + i * s * 0.8f), col,
                          t * 0.8f);
    }
    else if (strcmp(c->name, "l1") == 0)
        text = "L1";
    else if (strcmp(c->name, "l2") == 0)
        text = "L2";
    else if (strcmp(c->name, "r1") == 0)
        text = "R1";
    else if (strcmp(c->name, "r2") == 0)
        text = "R2";
    else if (strcmp(c->name, "select") == 0)
        text = "SELECT";
    else if (strcmp(c->name, "start") == 0)
        text = "START";
    if (text)
    {
        float size = c->h * 0.5f;
        ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text);

        list->AddText(ImGui::GetFont(), size, ImVec2(cx - extent.x * 0.5f, cy - extent.y * 0.5f), col, text);
    }
}

/* The stick's base plate and the throttle lever (touch.h), drawn in layers
   with ImGui's draw list: the plate in the cream of the game's own joystick
   icon, the stick a small 3D one that leans with the finger, its collar,
   shaft and grip each moving a little more than the one under it; the lever
   a T-bar in its housing, the handle's LED green at idle, orange for more
   thrust, red for less. `k` is the touch controls' opacity, with a finger
   on the control brighter. */
static ImU32 touch_col(int r, int g, int b, float a, float k)
{
    float v = a * k;

    return IM_COL32(r, g, b, (int)(255.0f * (v > 1.0f ? 1.0f : v < 0.0f ? 0.0f : v)));
}

/* A rounded rectangle (or, with the radius at half the width, a capsule),
   turned by an angle, as a convex polygon; returns its points. */
static int touch_capsule(ImVec2 *pts, float cx, float cy, float hw, float hh, float rad, float turn)
{
    const float cs = cosf(turn), sn = sinf(turn);
    const float ccx[4] = { hw - rad, hw - rad, -hw + rad, -hw + rad }, ccy[4] = { -hh + rad, hh - rad, hh - rad, -hh + rad };
    int n = 0;

    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= 6; i++)
        {
            const float a = (-90.0f + 90.0f * c + i * 15.0f) * (3.14159265f / 180.0f);
            const float x = ccx[c] + cosf(a) * rad, y = ccy[c] + sinf(a) * rad;

            pts[n++] = ImVec2(cx + x * cs - y * sn, cy + x * sn + y * cs);
        }
    return n;
}

static void touch_outline(ImDrawList *list, const ImVec2 *pts, int n, ImU32 col, float t)
{
    for (int i = 0; i < n; i++)
        list->AddLine(pts[i], pts[(i + 1) % n], col, t);
}

static void touch_draw_stick(ImDrawList *list, const ImVec2 &o, const AlphavilleTouchControl *c, float nx, float ny,
                             int held, float k)
{
    const float S = c->w, cx = o.x + c->x + S * 0.5f, cy = o.y + c->y + S * 0.5f;
    const float mag = sqrtf(nx * nx + ny * ny);
    const float line = S * 0.006f;

    /* the base plate: screws, the sloped hood and its red lamp */
    const ImVec2 p0(cx - 0.43f * S, cy - 0.46f * S), p1(cx + 0.43f * S, cy + 0.46f * S);
    list->AddRectFilled(p0, p1, touch_col(226, 222, 206, 0.50f, k), 0.06f * S);
    list->AddRect(p0, p1, touch_col(255, 255, 245, 0.45f, k), 0.06f * S, 0, 2.0f * line);
    for (int i = 0; i < 4; i++)
        list->AddCircleFilled(ImVec2((i & 1) ? p1.x - 0.05f * S : p0.x + 0.05f * S, (i & 2) ? p1.y - 0.05f * S : p0.y + 0.05f * S),
                              0.024f * S, touch_col(52, 54, 60, 0.85f, k));
    {
        const ImVec2 hood[4] = { ImVec2(cx - 0.27f * S, p0.y + 0.05f * S), ImVec2(cx + 0.27f * S, p0.y + 0.05f * S),
                                 ImVec2(cx + 0.34f * S, p0.y + 0.24f * S), ImVec2(cx - 0.34f * S, p0.y + 0.24f * S) };

        list->AddConvexPolyFilled(hood, 4, touch_col(238, 234, 220, 0.50f, k));
        list->AddRectFilled(ImVec2(cx - 0.30f * S, p0.y + 0.12f * S), ImVec2(cx - 0.03f * S, p0.y + 0.195f * S),
                            touch_col(170, 166, 152, 0.55f, k), 0.015f * S);
        list->AddRectFilled(ImVec2(cx + 0.08f * S, p0.y + 0.095f * S), ImVec2(cx + 0.27f * S, p0.y + 0.195f * S),
                            touch_col(255, 70, 50, 0.28f, k), 0.02f * S);
        list->AddRectFilled(ImVec2(cx + 0.10f * S, p0.y + 0.108f * S), ImVec2(cx + 0.25f * S, p0.y + 0.183f * S),
                            touch_col(235, 60, 46, 0.90f, k), 0.012f * S);
    }

    /* the well: a white rim, a dark bowl whose rings shift a little with the
       stick, and the two gimbal rails sliding with it */
    const float reach = 0.15f * S;
    const ImVec2 w(cx, cy + 0.10f * S);
    const float wr = 0.30f * S;
    list->AddCircle(w, wr, touch_col(244, 242, 232, 0.80f, k), 0, 0.04f * S);
    for (int i = 0; i < 6; i++)
    {
        const float f = i / 5.0f;

        list->AddCircleFilled(w, (wr - 0.02f * S) * (1.0f - f * 0.94f),
                              touch_col((int)(26 - 18 * f), (int)(28 - 19 * f), (int)(34 - 22 * f), 0.55f, k));
    }
    for (int i = 1; i <= 4; i++)
        list->AddCircle(ImVec2(w.x + nx * reach * 0.05f * i, w.y + ny * reach * 0.05f * i), wr * (1.0f - 0.2f * i),
                        touch_col(90, 100, 125, 0.40f, k), 0, 0.006f * S);
    {
        const float r2 = wr - 0.022f * S, ry = w.y + ny * reach * 0.55f, rx = w.x + nx * reach * 0.55f;
        const float hy = ry - w.y, hx = rx - w.x;
        const float hh = sqrtf(fmaxf(0.0f, r2 * r2 - hy * hy)), vh = sqrtf(fmaxf(0.0f, r2 * r2 - hx * hx));

        list->AddLine(ImVec2(w.x - hh, ry), ImVec2(w.x + hh, ry), touch_col(120, 135, 165, 0.30f, k), 0.03f * S);
        list->AddLine(ImVec2(rx, w.y - vh), ImVec2(rx, w.y + vh), touch_col(120, 135, 165, 0.30f, k), 0.03f * S);
    }
    list->AddCircle(ImVec2(w.x + nx * reach * 0.35f, w.y + ny * reach * 0.35f), 0.20f * S, touch_col(150, 168, 200, 0.32f, k), 0,
                    0.018f * S);

    /* the stick: its collar, the shaft, then the grip leaning toward the finger */
    const ImVec2 collar(w.x + nx * reach * 0.05f, w.y + ny * reach * 0.05f);
    const ImVec2 head(w.x + nx * reach, w.y - 0.05f * S + ny * reach);
    list->AddCircleFilled(ImVec2(collar.x + 0.01f * S, collar.y + 0.012f * S), 0.12f * S, touch_col(0, 0, 0, 0.30f, k));
    list->AddCircleFilled(collar, 0.10f * S, touch_col(30, 32, 40, 1.0f, k));
    list->AddCircle(collar, 0.10f * S, touch_col(200, 210, 225, 0.40f, k), 0, 0.008f * S);
    list->AddLine(collar, head, touch_col(6, 7, 10, 1.0f, k), 0.11f * S);
    list->AddLine(collar, head, touch_col(34, 38, 46, 1.0f, k), 0.06f * S);
    list->AddCircleFilled(ImVec2(head.x + 0.02f * S, head.y + 0.03f * S), 0.13f * S, touch_col(0, 0, 0, 0.30f, k));

    {
        const float turn = nx * 9.0f * (3.14159265f / 180.0f), cs = cosf(turn), sn = sinf(turn);
        const float hw = 0.115f * S, hh = 0.22f * S;
        ImVec2 body[32];
        const int n = touch_capsule(body, head.x, head.y, hw, hh, hw * 0.95f, turn);
        /* a point of the grip, from its own middle (x right, y down) */
        auto P = [&](float lx, float ly) { return ImVec2(head.x + lx * cs - ly * sn, head.y + lx * sn + ly * cs); };

        list->AddConvexPolyFilled(body, n, touch_col(14, 15, 19, 1.0f, k));
        {
            ImVec2 shine[32];
            const int m = touch_capsule(shine, head.x - 0.01f * S, head.y - 0.04f * S, hw * 0.78f, hh * 0.80f, hw * 0.74f, turn);

            list->AddConvexPolyFilled(shine, m, touch_col(58, 62, 72, 0.55f, k));
        }
        touch_outline(list, body, n, touch_col(255, 255, 255, 0.75f, k), 2.0f * line);
        list->AddLine(P(0, -hh * 0.9f), P(0, hh * 0.9f), touch_col(255, 255, 255, 0.16f, k), line);
        /* the hat switch on top */
        {
            const ImVec2 t = P(0, -hh * 0.52f);
            const float tr = 0.065f * S;

            list->AddCircleFilled(t, tr * 1.15f, touch_col(14, 15, 19, 1.0f, k));
            list->AddCircle(t, tr * 0.95f, touch_col(190, 196, 208, 0.80f, k), 0, 0.01f * S);
            list->AddCircle(t, tr * 0.60f, touch_col(160, 166, 180, 0.70f, k), 0, 0.008f * S);
            list->AddCircleFilled(t, tr * 0.30f, touch_col(98, 104, 116, 1.0f, k));
            for (int q = 0; q < 4; q++)
            {
                const float a = q * 1.5707963f;

                list->AddLine(P(cosf(a) * tr * 0.55f, -hh * 0.52f + sinf(a) * tr * 0.55f),
                              P(cosf(a) * tr * 0.88f, -hh * 0.52f + sinf(a) * tr * 0.88f), touch_col(200, 206, 218, 0.75f, k),
                              0.008f * S);
            }
        }
        /* the red button on the left bump, and a small second one lower */
        list->AddCircleFilled(P(-hw - 0.005f * S, hh * 0.05f), 0.045f * S, touch_col(22, 23, 28, 1.0f, k));
        list->AddCircleFilled(P(-hw - 0.010f * S, hh * 0.05f), 0.032f * S, touch_col(226, 40, 40, 1.0f, k));
        list->AddCircleFilled(P(0, hh * 0.30f), 0.032f * S, touch_col(52, 56, 66, 1.0f, k));
    }
    (void)held;
    (void)mag;
}

static void touch_draw_lever(ImDrawList *list, const ImVec2 &o, const AlphavilleTouchControl *c, float lever, int held,
                             float k)
{
    const float w = c->w, h = c->h, cx = o.x + c->x + w * 0.5f, y0 = o.y + c->y;
    const float top = y0 + 0.085f * h, bottom = y0 + 0.915f * h, hw = 0.46f * w;
    float mid, half;
    alphaville_touch_lever_track(c, &mid, &half);
    mid += o.y;
    const float ly = mid - lever * half;
    const int up = lever > 0.05f, down = lever < -0.05f;
    /* idle green; the end for more thrust orange, the brake end red */
    const int brake = ALPHAVILLE_TOUCH_TOP_IS_BRAKE ? up : down, accel = ALPHAVILLE_TOUCH_TOP_IS_BRAKE ? down : up;
    const int lr = accel ? 255 : brake ? 245 : 61, lg = accel ? 106 : brake ? 40 : 220, lb = accel ? 26 : brake ? 45 : 132;
    const float line = h * 0.004f;
    (void)held;

    /* the two labels */
    {
        const float size = h * 0.05f;
        const char *tl = ALPHAVILLE_TOUCH_TOP_IS_BRAKE ? "BRAKE" : "ACCEL", *bl = ALPHAVILLE_TOUCH_TOP_IS_BRAKE ? "ACCEL" : "BRAKE";
        ImVec2 e1 = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, tl), e2 = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, bl);

        list->AddText(ImGui::GetFont(), size, ImVec2(cx - e1.x * 0.5f, y0 + 0.01f * h), touch_col(205, 218, 238, 0.85f, k), tl);
        list->AddText(ImGui::GetFont(), size, ImVec2(cx - e2.x * 0.5f, y0 + h - 0.01f * h - e2.y), touch_col(205, 218, 238, 0.85f, k), bl);
    }
    /* the housing, its screws, the ticks either side of the slot */
    list->AddRectFilled(ImVec2(cx - hw * 0.5f, top), ImVec2(cx + hw * 0.5f, bottom), touch_col(28, 38, 58, 0.62f, k), 0.12f * w);
    list->AddRect(ImVec2(cx - hw * 0.5f, top), ImVec2(cx + hw * 0.5f, bottom), touch_col(120, 150, 200, 0.60f, k), 0.12f * w, 0,
                  2.0f * line);
    {
        const float sr = 0.022f * w, sy = (bottom - top) * 0.045f;

        for (int i = 0; i < 4; i++)
            list->AddCircle(ImVec2(cx + ((i & 1) ? 1 : -1) * hw * 0.36f, (i & 2) ? bottom - sy - sr : top + sy + sr), sr,
                            touch_col(190, 205, 228, 0.75f, k), 0, 1.6f * line);
    }
    for (int i = -4; i <= 4; i++)
    {
        const float y = mid - i * (half / 4.0f), len = w * ((i % 2 == 0) ? 0.075f : 0.045f);
        const ImU32 col = i == 0 ? touch_col(255, 215, 64, 0.85f, k) : touch_col(170, 190, 220, 0.55f, k);

        list->AddLine(ImVec2(cx - w * 0.115f - len, y), ImVec2(cx - w * 0.115f, y), col, 2.0f * line);
        list->AddLine(ImVec2(cx + w * 0.115f, y), ImVec2(cx + w * 0.115f + len, y), col, 2.0f * line);
    }
    /* the slot, and a glow in it from idle to the handle */
    const float sw = w * 0.106f;
    list->AddRectFilled(ImVec2(cx - sw * 0.5f, mid - half - sw * 0.5f), ImVec2(cx + sw * 0.5f, mid + half + sw * 0.5f),
                        touch_col(4, 6, 11, 0.92f, k), sw * 0.5f);
    list->AddRect(ImVec2(cx - sw * 0.5f, mid - half - sw * 0.5f), ImVec2(cx + sw * 0.5f, mid + half + sw * 0.5f),
                  touch_col(120, 150, 200, 0.60f, k), sw * 0.5f, 0, 1.6f * line);
    if (fabsf(ly - mid) > 3.0f)
        list->AddRectFilled(ImVec2(cx - sw * 0.225f, fminf(mid, ly)), ImVec2(cx + sw * 0.225f, fmaxf(mid, ly)),
                            touch_col(lr, lg, lb, 0.47f, k), sw * 0.225f);
    /* the T-bar handle: its shadow, the dark body with ribs, silver caps, the LED */
    {
        const float gw = 0.96f * w, gh = w * 0.17f, cap = gw * 0.10f;

        list->AddRectFilled(ImVec2(cx - gw * 0.5f + 3, ly - gh * 0.5f + 8), ImVec2(cx + gw * 0.5f + 3, ly + gh * 0.5f + 8),
                            touch_col(0, 0, 0, 0.40f, k), gh * 0.5f);
        list->AddRectFilled(ImVec2(cx - gw * 0.5f, ly - gh * 0.5f), ImVec2(cx + gw * 0.5f, ly + gh * 0.5f),
                            touch_col(18, 20, 25, 1.0f, k), gh * 0.4f);
        list->AddRectFilled(ImVec2(cx - gw * 0.5f + cap, ly - gh * 0.5f + 2), ImVec2(cx + gw * 0.5f - cap, ly - gh * 0.04f),
                            touch_col(70, 76, 90, 0.80f, k), gh * 0.25f);
        for (int i = 0; i <= 5; i++)
        {
            const float off = gw * (0.17f + i * 0.032f);

            list->AddLine(ImVec2(cx - off, ly - gh * 0.28f), ImVec2(cx - off, ly + gh * 0.28f), touch_col(190, 200, 215, 0.40f, k), 1.6f * line);
            list->AddLine(ImVec2(cx + off, ly - gh * 0.28f), ImVec2(cx + off, ly + gh * 0.28f), touch_col(190, 200, 215, 0.40f, k), 1.6f * line);
        }
        list->AddRectFilled(ImVec2(cx - gw * 0.5f, ly - gh * 0.5f), ImVec2(cx - gw * 0.5f + cap, ly + gh * 0.5f),
                            touch_col(208, 214, 226, 1.0f, k), gh * 0.3f);
        list->AddRectFilled(ImVec2(cx + gw * 0.5f - cap, ly - gh * 0.5f), ImVec2(cx + gw * 0.5f, ly + gh * 0.5f),
                            touch_col(208, 214, 226, 1.0f, k), gh * 0.3f);
        list->AddRect(ImVec2(cx - gw * 0.5f, ly - gh * 0.5f), ImVec2(cx + gw * 0.5f, ly + gh * 0.5f), touch_col(255, 255, 255, 0.45f, k),
                      gh * 0.4f, 0, 1.6f * line);
        const float lw = gw * 0.30f;
        list->AddRectFilled(ImVec2(cx - lw * 0.5f - 4, ly - 7), ImVec2(cx + lw * 0.5f + 4, ly + 7), touch_col(lr, lg, lb, 0.27f, k), 7.0f);
        list->AddRectFilled(ImVec2(cx - lw * 0.5f, ly - 3), ImVec2(cx + lw * 0.5f, ly + 3), touch_col(lr, lg, lb, 1.0f, k), 3.0f);
    }
}

/* The face buttons' pictures (touch_art.h) as GL textures, made the first time the controls are drawn: the functions are looked up
   by name in SDL's GL (they are the same on desktop GL and GL ES). If anything is missing the buttons are drawn as outlines. */
static unsigned touch_art_tex[8];
static int touch_art_state; /* 0 not tried, 1 loaded, -1 not available */

static void touch_art_load(void)
{
    typedef void (*GenTextures)(int, unsigned *);
    typedef void (*BindTexture)(unsigned, unsigned);
    typedef void (*TexImage2D)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
    typedef void (*TexParameteri)(unsigned, unsigned, int);
    typedef void (*GetIntegerv)(unsigned, int *);
    GenTextures gen = (GenTextures)SDL_GL_GetProcAddress("glGenTextures");
    BindTexture bind = (BindTexture)SDL_GL_GetProcAddress("glBindTexture");
    TexImage2D image = (TexImage2D)SDL_GL_GetProcAddress("glTexImage2D");
    TexParameteri param = (TexParameteri)SDL_GL_GetProcAddress("glTexParameteri");
    GetIntegerv get = (GetIntegerv)SDL_GL_GetProcAddress("glGetIntegerv");
    int prev = 0, ok = 1;

    touch_art_state = -1;
    if (!gen || !bind || !image || !param || !get)
        return;
    get(0x8069 /* GL_TEXTURE_BINDING_2D */, &prev);
    for (int i = 0; i < 8 && ok; i++)
    {
        int w = 0, h = 0;
        char err[64];
        unsigned char *px = alphaville_png_read(touch_art_files[i].data, touch_art_files[i].size, &w, &h, err, sizeof err);

        if (!px)
        {
            ok = 0;
            break;
        }
        gen(1, &touch_art_tex[i]);
        bind(0x0DE1 /* GL_TEXTURE_2D */, touch_art_tex[i]);
        param(0x0DE1, 0x2801 /* MIN_FILTER */, 0x2601 /* LINEAR */);
        param(0x0DE1, 0x2800 /* MAG_FILTER */, 0x2601);
        param(0x0DE1, 0x2802 /* WRAP_S */, 0x812F /* CLAMP_TO_EDGE */);
        param(0x0DE1, 0x2803 /* WRAP_T */, 0x812F);
        image(0x0DE1, 0, 0x1908 /* GL_RGBA */, w, h, 0, 0x1908, 0x1401 /* GL_UNSIGNED_BYTE */, px);
        free(px);
    }
    bind(0x0DE1, (unsigned)prev);
    touch_art_state = ok ? 1 : -1;
}

/* Which of the four face buttons' pictures a control is: triangle, square, circle, cross; or -1. */
static int touch_face(const char *name)
{
    return strcmp(name, "triangle") == 0 ? 0 : strcmp(name, "square") == 0 ? 1 : strcmp(name, "circle") == 0 ? 2 : strcmp(name, "cross") == 0 ? 3 : -1;
}

/* The block the face buttons sit in, as the top of a flight stick's grip: a dark, rounded plate. */
static void touch_draw_housing(ImDrawList *list, const ImVec2 &o, const AlphavilleTouchView &touch, float k)
{
    float x0 = FLT_MAX, y0 = FLT_MAX, x1 = -FLT_MAX, y1 = -FLT_MAX;
    int faces = 0;

    for (int i = 0; i < touch.count; i++)
    {
        const AlphavilleTouchControl *c = &touch.controls[i];

        if (touch_face(c->name) < 0)
            continue;
        x0 = fminf(x0, c->x);
        y0 = fminf(y0, c->y);
        x1 = fmaxf(x1, c->x + c->w);
        y1 = fmaxf(y1, c->y + c->h);
        faces++;
    }
    if (faces < 4)
        return;
    {
        const float pad = (x1 - x0) * 0.09f;
        const ImVec2 lo(o.x + x0 - pad, o.y + y0 - pad), hi(o.x + x1 + pad, o.y + y1 + pad);

        list->AddRectFilled(lo, hi, touch_col(20, 22, 26, 0.25f, k), pad * 2.4f); /* 20% on the screen at the default touch opacity */
        list->AddRect(lo, hi, touch_col(96, 102, 114, 0.70f, k), pad * 2.4f, 0, (x1 - x0) * 0.012f);
        list->AddRect(ImVec2(lo.x + pad * 0.35f, lo.y + pad * 0.35f), ImVec2(hi.x - pad * 0.35f, hi.y - pad * 0.35f),
                      touch_col(255, 255, 255, 0.10f, k), pad * 2.0f, 0, (x1 - x0) * 0.006f);
    }
}

static void touch_draw(void)
{
    const ImGuiViewport *view = ImGui::GetMainViewport();
    ImDrawList *list = ImGui::GetBackgroundDrawList();
    AlphavilleTouchView touch;
    int n = alphaville_touch_view(&touch, view->Size.x, view->Size.y);
    const float a = touch.opacity;
    const float line = view->Size.y / 360.0f;
    const float kk = fminf(1.0f, a * 1.6f); /* the pictures' opacity */

    if (touch_art_state == 0)
        touch_art_load();
    touch_draw_housing(list, view->Pos, touch, kk);
    for (int i = 0; i < n; i++)
    {
        const AlphavilleTouchControl *c = &touch.controls[i];
        const int held = touch.held[i];

        if (alphaville_touch_hidden_name(c->name))
            continue; /* the shoulder buttons are not shown (touch.h) */
        const ImU32 fill = IM_COL32(255, 255, 255, (int)(255 * a * (held ? 0.45f : 0.15f)));
        const ImU32 edge = IM_COL32(255, 255, 255, (int)(255 * a * (held ? 1.0f : 0.7f)));
        const ImVec2 lo(view->Pos.x + c->x, view->Pos.y + c->y), hi(lo.x + c->w, lo.y + c->h);
        const ImVec2 mid((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f);

        switch (c->shape)
        {
        case ALPHAVILLE_TOUCH_STICK:
            /* the base plate with its small 3D stick, leaning with the finger */
            touch_draw_stick(list, view->Pos, c, touch.stick_dx, touch.stick_dy, held,
                             fminf(1.0f, a * (held ? 1.7f : 1.5f)));
            break;
        case ALPHAVILLE_TOUCH_LEVER:
            touch_draw_lever(list, view->Pos, c, touch.lever, held, fminf(1.0f, a * (held ? 1.7f : 1.5f)));
            break;
        case ALPHAVILLE_TOUCH_ROUND:
            if (touch_art_state > 0 && touch_face(c->name) >= 0)
            {
                /* a face button: its picture, idle or pressed (a little smaller) */
                const float sh = held ? 0.965f : 1.0f;
                const ImVec2 q0(mid.x - (mid.x - lo.x) * sh, mid.y - (mid.y - lo.y) * sh), q1(mid.x + (hi.x - mid.x) * sh, mid.y + (hi.y - mid.y) * sh);

                list->AddImage((ImTextureID)(intptr_t)touch_art_tex[touch_face(c->name) * 2 + (held ? 1 : 0)], q0, q1, ImVec2(0.0f, 0.0f),
                               ImVec2(1.0f, 1.0f), IM_COL32(255, 255, 255, (int)(255.0f * kk)));
                break;
            }
            list->AddCircleFilled(mid, c->w * 0.5f, fill);
            list->AddCircle(mid, c->w * 0.5f, edge, 0, line);
            touch_label(list, c, edge);
            break;
        default:
            list->AddRectFilled(lo, hi, fill, c->h * 0.5f);
            list->AddRect(lo, hi, edge, c->h * 0.5f, 0, line);
            touch_label(list, c, edge);
            break;
        }
    }
}

/* PsyCross's overlay: after each frame, before it is shown. */
static void overlay_draw(void)
{
    Uint32 now = SDL_GetTicks();
    int note = note_text[0] && (int)(note_until - now) > 0;
    int touch = alphaville_touch_shown();
    ImGuiIO *io;

    if (!menu_open && !note && !touch)
        return;
    overlay_start();
    if (!overlay_ready)
        return;
    overlay_scale();
    io = &ImGui::GetIO();
    /* The keys and the controller move about the menu; with it closed, the
       overlay takes neither, nor the pointer. */
    if (menu_open)
        io->ConfigFlags = ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    else
        io->ConfigFlags = ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
    /* The game controller ImGui reads is the game's (input.c), given at
       each frame: the backend's own would be the first connected when it
       started, and would miss one connected while the menu was closed
       (its events go to ImGui only while it is open). None while the menu
       is closed, nor until nothing on it is held. */
    {
        SDL_GameController *pad = (SDL_GameController *)alphaville_input_controller();

        if (menu_open && menu_pad_wait && pad && alphaville_input_pad_idle())
        {
            menu_pad_wait = 0;
            alphaville_log("pad: moves about the menu");
        }
        ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_Manual, &pad,
                                      menu_open && !menu_pad_wait && pad ? 1 : 0);
    }

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    /* a script's pointer after the backend's, which is then the one ImGui
       has */
    if (pointer_scripted)
        ImGui::GetIO().AddMousePosEvent(pointer_x, pointer_y);
    ImGui::NewFrame();
    if (touch)
        touch_draw();
    if (note)
        overlay_note_draw(now);
    if (menu_open)
        menu_draw();
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void alphaville_overlay_context(int made)
{
    if (!overlay_ready)
        return;
    /* the renderer's objects, deleted before anything is made in the new
       context (which ignores their names), made again at the next frame */
    if (!made)
        ImGui_ImplOpenGL3_Shutdown();
    else
        ImGui_ImplOpenGL3_Init(NULL);
}

void alphaville_overlay_init(void)
{
    g_cfg_eventHook = overlay_event;
    g_cfg_overlay = overlay_draw;
}
