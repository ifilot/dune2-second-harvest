/* The mouse library: the handler of mouse events, setup and removal, a
 * test of the pointer against a rectangle and the pointer record.
 *
 * Replaces src/dune2/engine/input/mousedrv.asm (segment 27CF, row 82). The
 * DEFECT and ORIGINAL marks are those of that file.
 *
 * What DOS did and this file does instead
 *   the driver behind INT 33h   the machine layer: machine_mouse_position
 *                               and machine_mouse_limits; whether a handler
 *                               is set is a flag here
 *   its call of the handler     dos_mouse_event, called by the machine
 *                               layer from host_service()
 *   INT 21h, vector of 33h      told whether there is a driver at all;
 *                               dos_mouse_installed does
 *   x twice the screen x        some drivers count 640 columns in mode 13h.
 *                               mouse_initialize found out and set
 *                               mouse_x_doubled; the callback then halved
 *                               x, and x was doubled for the driver. The
 *                               machine layer speaks in screen coordinates,
 *                               so it stays 0 and nothing is converted
 *   cli, sti                    nothing interrupts
 *   waiting for the lock        host_service() in the loop
 */
#include "mouse.h"
#include "keyboard.h"

enum {
    SCREEN_X_MAX = 319, SCREEN_Y_MAX = 199,
    SCREEN_CENTRE_X = 160, SCREEN_CENTRE_Y = 100,
    MOUSE_LEFT_BIT = 1, MOUSE_RIGHT_BIT = 2,
    POINTER_RECORD_BYTES = 16
};

uint8_t dos_mouse_installed = 1;
uint8_t dos_mouse_handler = 0;

/* [27CF:000E] Turn a change of the buttons into a key word: KEY_MOUSE_LEFT
 * or KEY_MOUSE_RIGHT, with KEY_RELEASED when the button went up; KEY_NONE
 * when neither changed. Stores the new state in mouse_buttons.
 * DEFECT: when both change at once only the left one is reported. */
static int16_t mouse_button_event(uint16_t buttons)
{
    uint8_t now = (uint8_t)buttons, changed = now ^ mouse_buttons;
    int16_t key = KEY_NONE;

    mouse_buttons = now;
    if (changed & MOUSE_RIGHT_BIT)
        key = KEY_MOUSE_RIGHT | (now & MOUSE_RIGHT_BIT ? 0 : KEY_RELEASED);
    if (changed & MOUSE_LEFT_BIT)
        key = KEY_MOUSE_LEFT | (now & MOUSE_LEFT_BIT ? 0 : KEY_RELEASED);
    return key;
}

/* A coordinate moved to the grid: (value - origin) / step * step + origin.
 * (-32768 / -1 stopped the DOS program with a divide error.) */
static uint16_t snap(uint16_t value, int16_t step, int16_t origin)
{
    if (step == 0) return value;
    return (uint16_t)((int16_t)(value - origin) / step * step + origin);
}

static int inside_area(uint16_t x, uint16_t y)
{
    return x >= mouse_hide_area_left && x <= mouse_hide_area_right &&
           y >= mouse_hide_area_top && y <= mouse_hide_area_bottom;
}

/* [27CF:00CC] The second half of the callback: store the position and draw
 * the pointer anew if it is shown and has moved. While recording the
 * button change is queued here. A pointer hidden by an area is not taken
 * off the screen again; one that is on the screen is removed, then drawn
 * at the new place unless it is inside the area of mouse_hide_in_area.
 * ORIGINAL: the lock is set and cleared, not counted. */
static void pointer_place(uint16_t x, uint16_t y, uint16_t buttons)
{
    const uint16_t both = HIDE_AREA_ACTIVE | HIDE_AREA_HIDDEN;
    int test_area = 1;

    mouse_lock = 1;
    x = snap(x, mouse_x_step, mouse_x_origin);
    y = snap(y, mouse_y_step, mouse_y_origin);
    mouse_x = (int16_t)x;
    mouse_y = (int16_t)y;
    if (recording_mode != RECORDING_REPLAY && recording_mode != RECORDING_OFF &&
        !(input_flags & INPUT_KEYPAD_MOUSE))
        input_event_helper(mouse_button_event(buttons));

    if (mouse_hide_depth == 0 &&
        ((uint16_t)mouse_last_x != x || (uint16_t)mouse_last_y != y)) {
        if ((mouse_hide_area_state & both) != both) {
            page_window_restore(mouse_record);
            mouse_hide_unlocked();
            page_window_save();
            test_area = mouse_hide_area_state & HIDE_AREA_ACTIVE;
        }
        if (test_area && inside_area(x, y)) {
            mouse_hide_area_state |= HIDE_AREA_HIDDEN;
        } else {
            page_window_restore(mouse_record);
            mouse_show_unlocked();
            page_window_save();
        }
    }
    mouse_last_x = (int16_t)x;
    mouse_last_y = (int16_t)y;
    mouse_lock = 0;
}

/* [27CF:0056] The handler of mouse events.
 * Nothing is done when the pointer services are off or not enabled, or
 * while a file call runs during a recording. Otherwise the button change
 * goes to the input queue, but not in a replay nor with INPUT_KEYPAD_MOUSE.
 * Unless the lock is taken or a recording is replayed, the position is then
 * stored and the pointer drawn anew. While recording, the button change is
 * queued only there, behind the test of the lock. */
static void mouse_callback(uint16_t buttons, uint16_t x, uint16_t y)
{
    if (mouse_disabled || !mouse_events_enabled) return;
    if (recording_mode == RECORDING_RECORD && file_activity != 0) return;
    if (x > SCREEN_X_MAX) x = SCREEN_X_MAX;
    if (recording_mode == RECORDING_OFF && !(input_flags & INPUT_KEYPAD_MOUSE))
        input_event_helper(mouse_button_event(buttons));
    if (recording_mode == RECORDING_REPLAY || mouse_lock != 0) return;
    pointer_place(x, y, buttons);
}

/* The mouse of the host has moved or a button has changed. */
void dos_mouse_event(int16_t x, int16_t y, uint16_t buttons)
{
    if (dos_mouse_handler) mouse_callback(buttons, (uint16_t)x, (uint16_t)y);
}

/* Whether two coordinates differ: by 1 or more, their distance taken as a
 * signed number (so 8000h and more counts as no difference). */
static int differs(int16_t last, int16_t now)
{
    uint16_t distance = (uint16_t)last >= (uint16_t)now
                      ? (uint16_t)(last - now) : (uint16_t)(now - last);

    return (int16_t)distance >= 1;
}

/* [27CF:01DD] Draw the pointer again when mouse_x, mouse_y differ from the
 * position last handled.
 * ORIGINAL: the lock is not tested on this way, and is cleared at the end.
 * ORIGINAL: the button word of the callback is not set. It is read only
 * while recording, and the only call is made in a replay; here it is the
 * state already known, which gives no button event. */
void mouse_refresh(void)
{
    if (differs(mouse_last_x, mouse_x) || differs(mouse_last_y, mouse_y))
        pointer_place((uint16_t)mouse_x, (uint16_t)mouse_y, mouse_buttons);
}

/* [27CF:0226] Look for a mouse, put the pointer in the middle of the
 * screen and set the handler. Returns 1 when there is a mouse, 0 when not.
 * The pointer starts hidden (depth 1) and, with a mouse, with the services
 * off until the graphics driver is started. */
int16_t mouse_initialize(void)
{
    mouse_x = SCREEN_CENTRE_X;
    mouse_y = SCREEN_CENTRE_Y;
    mouse_hide_depth = 1;
    mouse_hide_area_state = 0;
    mouse_right = SCREEN_X_MAX;
    mouse_bottom = SCREEN_Y_MAX;
    dos_mouse_handler = 0;
    mouse_present = 0;
    if (!dos_mouse_installed) return 0;
    machine_mouse_limits(0, 0, SCREEN_X_MAX, SCREEN_Y_MAX); /* the reset */
    mouse_x_doubled = 0;
    mouse_present = 1;
    mouse_disabled = 1;
    machine_mouse_position(SCREEN_CENTRE_X, SCREEN_CENTRE_Y);
    dos_mouse_handler = 1;
    return 1;
}

/* [27CF:02BF] Take the handler out of the driver. */
void mouse_shutdown(void)
{
    if (mouse_present) dos_mouse_handler = 0;
}

/* [27CF:02DC] 1 when the pointer is inside the rectangle, edges included,
 * signed comparisons; else 0. */
int16_t mouse_in_rect(int16_t left, int16_t top, int16_t right, int16_t bottom)
{
    host_service();
    while (mouse_lock != 0) host_service();
    return mouse_x >= left && mouse_x <= right && mouse_y >= top &&
           mouse_y <= bottom;
}

/* [27CF:0329] Store the address of the pointer record; when there was one
 * before, its 16 bytes are copied to the new one. The graphics driver gets
 * the address of this routine and of the next, but nothing calls them: the
 * record stays 0, and nothing shows its layout. */
void mouse_record_set(void *record)
{
    const uint8_t *old = mouse_record;
    uint8_t *new = record;

    mouse_record = record;
    if (old)
        for (int i = 0; i < POINTER_RECORD_BYTES; ++i) new[i] = old[i];
}

/* [27CF:0361] The address of the pointer record. */
void *mouse_record_get(void) { return mouse_record; }

/* mouse_sti and mouse_cli (27CF:0325, 0327) switched the interrupts on and
 * off. Nothing calls them and there is nothing to switch: left out. */
