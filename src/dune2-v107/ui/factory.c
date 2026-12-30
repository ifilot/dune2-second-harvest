/* The factory and starport window: the list of what a factory can build
 * or a starport can deliver, a picture of the selected item, its price,
 * and the buttons that order it.
 *
 * Overlay, stub segment 3294 (directory row 184), 0000..1B6F. One
 * original source file; the names are assigned, not historical.
 *
 * Main data
 *   factory_orders      one line for each item on offer (FactoryOrder,
 *                       gui.h), sorted; the caller reads the ordered
 *                       quantities from it
 *   factory_structures  the list holds structures, not units
 *   purchase_starport   a starport: units with a quantity, paid at once
 *   purchase_result     how the window was left, PURCHASE_...
 *   purchase_scroll, purchase_selection
 *                       the line at the top of the list, and the
 *                       selected one of the four visible lines
 *
 * How the routines relate
 *   structure_request (structur.c) marks what is available in the type
 *   tables and calls purchase_run. That calls purchase_setup, which
 *   makes the buttons (purchase_build) and the list (purchase_list),
 *   and then polls the widgets until one of the click routines
 *   (purchase_next to purchase_show) sets purchase_result. The click
 *   routines draw through purchase_detail, purchase_text,
 *   purchase_quantity and the routines that move the list.
 *
 * Layout of the screen, in pixels
 *   items      32 by 24 at x 72, y 24, 56, 88 and 120
 *   title      128..310 by 21..35: name, price, quantity
 *   picture    184 by 112 at 128,48; the invoice takes its place
 *   buttons    in purchase_descriptors
 *   The page PAGE_BACK holds the list 16 lines lower than the screen,
 *   with one more item above (y 8) and one below (y 168), so that a
 *   scroll only has to copy from another line. The x and the width of
 *   page_copy_rect count 8 pixels.
 *
 * Build: bcc -ml -i64 -d. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dune2.h"

/* The description of a button of this window, 14 bytes. */
typedef struct {
    unsigned char x, y;             /* x counts 8 pixels */
    int sprite;                     /* normal; the next one is drawn when
                                     * it is pressed. -1: not drawn */
    unsigned char width, height;    /* width counts 8 pixels */
    int key;                        /* a text whose first letter is the
                                     * shortcut, or minus a key number */
    int flags;                      /* Widget.flags */
    int (far *click)(Widget far *);
} Descriptor;

/* A place in the picture of the window; x counts 8 pixels. */
typedef struct {
    unsigned char x, y;
} Badge;

typedef int (far *Compare)(const void far *, const void far *);

/* The buttons, in the order of purchase_descriptors. */
enum {
    BUTTON_ITEM,                    /* the four visible items, 0..3 */
    BUTTON_PREVIOUS = 4,
    BUTTON_NEXT,
    BUTTON_CANCEL,
    BUTTON_UPGRADE,
    BUTTON_ADD,
    BUTTON_REMOVE,
    BUTTON_INVOICE,
    BUTTON_BUILD,                   /* accepts, in a factory */
    BUTTON_SEND,                    /* accepts, in a starport */
    BUTTON_COUNT
};

#define FIRST_WIDGET    46          /* Widget.id of button 0 */
#define VISIBLE_ITEMS   4

/* The routines of this file.
 * EXACT: the order of these first declarations is the order of the
 * entries in the stub segment of the overlay. */
int far purchase_run(int panel, int starport, int upgrade);
int far purchase_next(Widget far *node);
int far purchase_previous(Widget far *node);
int far purchase_confirm(Widget far *node);
int far purchase_cancel(Widget far *node);
int far purchase_upgrade(Widget far *node);
int far purchase_select(Widget far *node);
int far purchase_add(Widget far *node);
int far purchase_remove(Widget far *node);
int far purchase_show(Widget far *node);
void far purchase_invoice(void);
void far purchase_digits(char far *text, int x, int y, int ink, int paper,
                         int advance);
void far purchase_detail(void);
void far purchase_text(char far *message);
void far purchase_quantity(void);
void far purchase_highlight(int reset);
void far purchase_restore(void);
void far purchase_scroll_by(int delta);
void far purchase_bounce(int delta);
FactoryOrder far *far purchase_order(int position);
void far purchase_setup(void);
unsigned far purchase_build(void);
void far purchase_list(void);
unsigned far starport_price(unsigned base);
int far compare_orders(FactoryOrder far *left, FactoryOrder far *right);
unsigned long far purchase_load_gray(void);
void far purchase_dump(unsigned char far *source, int length, int line);

static void far purchase_icons(void);

/* The uninitialized data of this file, DS:76AC..76D3.
 * EXACT: defined in front of the declaration headers, highest address first;
 * the compiler lays these out in the reverse order of their first
 * declaration (dune2.h). */
int purchase_starport;              /* [DS:76D2] the window of a starport */
int purchase_result;                /* [DS:76D0] PURCHASE_... */
int purchase_price;                 /* [DS:76CE] price of an upgrade, or 0 */
int purchase_selection;             /* [DS:76CC] visible line, 0..3 */
int purchase_count;                 /* [DS:76CA] items in the list */
int purchase_scroll;                /* [DS:76C8] item in visible line 0 */
int purchase_total;                 /* [DS:76C6] units ordered, starport */
Bytes purchase_workspace,           /* [DS:76C2] slot 5: the widgets, */
    purchase_movie,                 /* [DS:76BE] behind them the picture */
    purchase_gray;                  /* [DS:76BA] and between the two the
                                     * colour table for a gray item */
unsigned long purchase_capacity;    /* [DS:76B6] bytes for the picture */
Widget far *purchase_widgets;       /* [DS:76B2] head of the list */
char purchase_increment,            /* [DS:76B1] step of the pulse */
    purchase_intensity;             /* [DS:76B0] its value, 0..56 */
long purchase_deadline;             /* [DS:76AC] tick of its next step */

#include "g_data.h"
#include "g_flow.h"
#include "g_units.h"
#include "g_struct.h"
#include "g_tiles.h"
#include "g_widget.h"
#include "g_menus.h"
#include "g_scenes.h"
#include "e_data.h"
#include "e_video.h"
#include "e_text.h"
#include "e_files.h"
#include "e_memory.h"
#include "e_input.h"
#include "e_time.h"

/* When a button counts: an item or arrow as the mouse button goes down,
 * the others as it comes up. 0x0080 is WIDGET_0080; 0x0087 has with it
 * WIDGET_CLICKS_ONLY, WIDGET_SHOWS_PRESS and 0x0002, a bit that nothing
 * reads. The 4 that the arrows add below is WIDGET_SHOWS_PRESS. */
#define ON_PRESS \
    (WIDGET_LEFT_PRESS | WIDGET_RIGHT_PRESS | WIDGET_KEEPS_CAPTURE | 0x0080)
#define ON_RELEASE \
    (WIDGET_LEFT_RELEASE | WIDGET_RIGHT_RELEASE | WIDGET_KEEPS_CAPTURE | \
     0x0087)

/* v1.07: the picture numbers are 1 higher. */
/* [2AB3:0000] The buttons, in a far data segment of this file. The keys:
 * -2..-5 are the digits 1 to 4, -13 the key of = and +, -12 the key of -;
 * the low 7 bits of 1120 and 1122, the only ones compared, are 96 and 98,
 * keypad 8 and 2, which the arrows up and down give as well. */
/* clang-format off */
Descriptor far purchase_descriptors[BUTTON_COUNT] = {
    /* x    y sprite  w   h  key              flags         click */
    {  9,  24,  -1,   4, 24, -2,              ON_PRESS,     purchase_select},
    {  9,  56,  -1,   4, 24, -3,              ON_PRESS,     purchase_select},
    {  9,  88,  -1,   4, 24, -4,              ON_PRESS,     purchase_select},
    {  9, 120,  -1,   4, 24, -5,              ON_PRESS,     purchase_select},
    {  8, 168, 111,   6, 16, -1120,           ON_PRESS | 4, purchase_previous},
    {  8, 184, 113,   6, 16, -1122,           ON_PRESS | 4, purchase_next},
    { 20, 184, 121,  15, 16, STR_RESUME_GAME, ON_RELEASE,   purchase_cancel},
    { 14,   1, 115,  11, 16, STR_UPGRADE_2,   ON_RELEASE,   purchase_upgrade},
    {  1,  80, 123,   5, 16, -13,             ON_RELEASE,   purchase_add},
    {  1, 104, 125,   5, 16, -12,             ON_RELEASE,   purchase_remove},
    { 14,   1, 127,  11, 16, STR_INVOICE,     ON_RELEASE,   purchase_show},
    { 20, 168, 119,  15, 16, STR_BUILD_THIS,  ON_RELEASE,   purchase_confirm},
    { 20, 168, 117,  15, 16, STR_SEND_ORDER,  ON_RELEASE,   purchase_confirm}
};

/* [2AB3:00B6] Where CHOAM.CPS has the emblem of a house, 56 by 40
 * pixels. The rows of the other three houses are not filled in. */
Badge far purchase_badges[HOUSE_TYPES] = {
    {0, 8},                         /* HOUSE_HARKONNEN */
    {0, 152},                       /* HOUSE_ATREIDES */
    {16, 48}                        /* HOUSE_ORDOS */
};
/* clang-format on */

/* [3294:0000] Show the window and wait until the player leaves it.
 *
 *   panel     nonzero for a list of structures, 0 for units
 *   starport  nonzero for a starport, where units have quantities
 *   upgrade   the price of an upgrade of the factory, 0 if none is
 *             offered
 *   returns   PURCHASE_CANCELLED, _ORDERED or _UPGRADE
 *
 * Colour 255 belongs to the frame of the selected item meanwhile. */
int far purchase_run(int panel, int starport, int upgrade)
{
    int page;
    unsigned char color[4];
    memory_copy(palette_active + 3 * 255, color, 3L);
    factory_structures = panel;
    purchase_starport = starport;
    purchase_price = upgrade;
    purchase_total = 0;
    page = page_select(PAGE_SCREEN);
    purchase_setup();
    /* Each round polls the buttons; a click routine ends the loop. */
    purchase_highlight(1);
    purchase_result = PURCHASE_OPEN;
    while (purchase_result == PURCHASE_OPEN) {
        credit_draw(player_house, 0);
        purchase_highlight(0);
        if (ui_list_poll(purchase_widgets) == 110) /* Esc */
            purchase_cancel(0);
        palette_animate();
    }
    credit_draw(player_house, 1);
    page_select(page);
    purchase_restore();
    memory_copy(color, palette_active + 3 * 255, 3L);
    palette_set(palette_active);
    credit_visible = -1; /* no amount until the counter is drawn again */
    return purchase_result;
}

/* [3294:00FE] Click on the arrow down: select the next item. On the
 * last visible line the list scrolls instead, and at its end it only
 * moves a little and back. The frame goes on pulsing until the ten ticks
 * of a step have passed.
 *
 * EXACT: the switch on a constant, the counting of phase and the empty
 * default stand for a plain if ... else if ... else. */
int far purchase_next(Widget far *node)
{
    register int phase, changed;
    changed = 0;
    phase = 0;
    switch (phase) {
    case 0:
        if (purchase_selection < VISIBLE_ITEMS - 1 &&
            purchase_selection + 1 < purchase_count) {
            clock_countdown = 10;
            purchase_restore();
            purchase_selection++;
            purchase_highlight(1);
            changed = 1;
            break;
        }
        phase++; /* and fall through */
    case 1:
        if (purchase_scroll + VISIBLE_ITEMS < purchase_count) {
            clock_countdown = 10;
            changed = 1;
            purchase_scroll++;
            purchase_scroll_by(1);
            purchase_highlight(1);
        } else {
            changed = 0;
            purchase_detail();
            purchase_bounce(1);
            phase++;
        }
        break;
    default: break;
    }
    do
        purchase_highlight(0);
    while (clock_countdown);
    if (changed) purchase_detail();
    ui_widget_deselect(node, 0);
    return 1;
}

/* [3294:01CB] Click on the arrow up: select the item before, or
 * scroll the list back when the first visible line is selected.
 *
 * DEFECT: at the start of the list purchase_bounce gets 1, as at its
 * end, so the list moves the same way in both places.
 *
 * EXACT: the switch on a constant, the counting of phase and the empty
 * default stand for a plain if ... else if ... else. */
int far purchase_previous(Widget far *node)
{
    register int phase, changed;
    phase = 0;
    changed = 0;
    switch (phase) {
    case 0:
        if (purchase_selection != 0) {
            clock_countdown = 10;
            purchase_restore();
            purchase_selection--;
            purchase_highlight(1);
            changed = 1;
            break;
        }
        phase++; /* and fall through */
    case 1:
        if (purchase_scroll != 0) {
            clock_countdown = 10;
            purchase_scroll--;
            purchase_scroll_by(-1);
            changed = 1;
            purchase_highlight(1);
        } else {
            changed = 0;
            purchase_detail();
            purchase_bounce(1);
            phase++;
        }
        break;
    default: break;
    }
    do
        purchase_highlight(0);
    while (clock_countdown);
    if (changed) purchase_detail();
    ui_widget_deselect(node, 0);
    return 1;
}

/* [3294:0288] Click on the button that accepts. In a factory it orders
 * one of the selected item, unless that is gray. In a starport it accepts
 * the units ordered so far; with none it shows the invoice. */
int far purchase_confirm(Widget far *node)
{
    FactoryOrder far *order;
    if (purchase_starport) {
        if (!purchase_total) {
            ui_widget_disable(node);
            purchase_invoice();
            ui_widget_enable(node);
        } else
            purchase_result = PURCHASE_ORDERED;
    } else {
        order = purchase_order(purchase_selection);
        if (order->item->available > 0) {
            order->quantity = 1;
            purchase_result = PURCHASE_ORDERED;
        }
    }
    ui_widget_deselect(node, 0);
    return 1;
}

/* [3294:030B] Click on the cancel button, and Esc: leave the window. In
 * a starport the credits of all ordered units go back to the player.
 *
 *   node  the button, null when purchase_run calls for Esc */
int far purchase_cancel(Widget far *node)
{
    FactoryOrder far *order;
    purchase_result = PURCHASE_CANCELLED;
    if (purchase_starport) {
        /* purchase_total counts down to the last unit ordered. */
        order = factory_orders;
        while (purchase_total) {
            if (order->quantity) {
                player_house_record->credits += order->quantity * order->price;
                purchase_total -= order->quantity;
                order->quantity = 0;
            }
            order++;
            credit_draw(player_house, 0);
        }
    }
    if (node) ui_widget_deselect(node, 0);
    return 1;
}

/* [3294:0398] Click on the upgrade button: leave the window with the
 * wish to upgrade the factory. The caller starts the upgrade. */
int far purchase_upgrade(Widget far *node)
{
    ui_widget_deselect(node, 0);
    purchase_result = PURCHASE_UPGRADE;
    return 1;
}

/* [3294:03B9] Click on one of the four visible items: select it. */
int far purchase_select(Widget far *node)
{
    purchase_restore();
    purchase_selection = node->id - 46U; /* FIRST_WIDGET. EXACT: unsigned */
    purchase_detail();
    purchase_highlight(1);
    return 1;
}

/* [3294:03E4] Click on the plus button of a starport: order one more of
 * the selected unit and pay for it, while the starport has more and the
 * credits last. */
int far purchase_add(Widget far *node)
{
    FactoryOrder far *order;
    unsigned far *credits;
    ui_widget_deselect(node, 0);
    order = purchase_order(purchase_selection);
    credits = &player_house_record->credits;
    if (order->quantity < order->item->available && order->price <= *credits) {
        order->quantity++;
        purchase_quantity();
        purchase_total++;
        *credits -= order->price;
        purchase_text(0);
    }
    return 1;
}

/* [3294:0471] Click on the minus button of a starport: order one less of
 * the selected unit and give the price back. */
int far purchase_remove(Widget far *node)
{
    FactoryOrder far *order;
    ui_widget_deselect(node, 0);
    order = purchase_order(purchase_selection);
    if (order->quantity) {
        order->quantity--;
        purchase_quantity();
        purchase_total--;
        player_house_record->credits += order->price;
        purchase_text(0);
    }
    return 1;
}

/* [3294:04D7] Click on the invoice button of a starport. The button is
 * disabled while the invoice shows. */
int far purchase_show(Widget far *node)
{
    ui_widget_disable(node);
    purchase_invoice();
    ui_widget_enable(node);
    ui_widget_deselect(node, 0);
    return 1;
}

/* [3294:0511] Show the invoice in place of the picture: quantity, name
 * and cost of each ordered unit, and the sum. It stays until a widget
 * reports a click or any other input arrives; the click routine of that
 * widget has run by then and may have closed the window.
 *
 * DEFECT: the search for widget 10 finds nothing, because the widgets of
 * this window are numbered from FIRST_WIDGET. So the wait for the mouse
 * button to come up is never reached. 10 is BUTTON_INVOICE. */
void far purchase_invoice(void)
{
    FactoryOrder far *order;
    int page, total, cost, x;
    Widget far *button;
    register int y, i;

    /* An empty sheet with the names of the columns. */
    page = page_select(PAGE_BACK);
    rectangle_fill(128, 48, 311, 159, 20);
    order = factory_orders;
    total = 0;
    y = 48;
    text_format_draw(text_string(STR_ITEM_NAME_QTY_TOTAL), 128, y, 12, 0,
                     TEXT_FONT_SMALL | TEXT_PLAIN);
    y += 7;
    line_draw(129, y, 310, y, 12);
    y += 2;

    /* A line for each type that is ordered. */
    if (purchase_total) {
        for (i = 0; i < purchase_count; order++, i++) {
            if (order->quantity == 0) continue;
            total += cost = order->quantity * order->price; /* EXACT */
            sprintf(text_buffer, "%02d %5d", order->quantity, cost);
            text_format_draw(text_string(order->item->name_text), 128, y, 8, 0,
                             TEXT_FONT_SMALL | TEXT_PLAIN);
            purchase_digits(text_buffer, 311 - strlen(text_buffer) * 6, y,
                            15, 0, 6);
            y += 8;
        }
    } else /* nothing is ordered */
        text_format_draw(text_string(STR_NO_UNITS_ON_ORDER), 220, 99, 6, 0,
                         TEXT_CENTRED | TEXT_FONT_DEFAULT | TEXT_PLAIN);

    /* The sum, under a double line. */
    line_draw(129, 148, 310, 148, 12);
    line_draw(129, 150, 310, 150, 12);
    sprintf(text_buffer, "%d", total);
    x = 311 - strlen(text_buffer) * 6; /* EXACT: worked out here */
    text_format_draw(text_string(STR_TOTAL_COST), 220, 152, 11, 0,
                     TEXT_FONT_SMALL | TEXT_PLAIN);
    purchase_digits(text_buffer, x, 152, 11, 0, 6);

    /* Show it until there is some input. */
    mouse_hide();
    page_copy_rect(16, 48, 16, 48, 23, 112, PAGE_BACK, PAGE_SCREEN);
    mouse_show();
    page_select(PAGE_SCREEN);
    purchase_text(text_string(STR_INVOICE_OF_UNITS_ON_ORDER));
    input_queue_reset();
    while (!ui_list_poll(purchase_widgets)) {
        credit_draw(player_house, 0);
        purchase_highlight(0);
        palette_animate();
    }
    page_select(page);

    /* If the pointer is on the invoice button, wait until no mouse button
     * is held. DEFECT: never done, see above. */
    button = ui_widget_find(purchase_widgets, BUTTON_INVOICE);
    if (button &&
        mouse_in_rect(button->x, button->y, button->x + button->width,
                      button->y + button->height)) {
        while (input_key_down(KEY_MOUSE_LEFT) ||
               input_key_down(KEY_MOUSE_RIGHT)) {
            /* a mouse button is held */
        }
        input_queue_reset();
    }
    if (purchase_result == PURCHASE_OPEN) purchase_detail();
}

/* [3294:0851] Draw a text with the same distance between the starts of
 * all characters, so that numbers stand in columns.
 *
 *   advance  that distance in pixels */
void far purchase_digits(char far *text, register int x, int y, int ink,
                         int paper, int advance)
{
    char glyph[2] = " ";
    while (*text) {
        glyph[0] = *text++;
        text_draw_backend(glyph, x, y, ink, paper);
        x += advance;
    }
}

/* [3294:0897] Draw the selected item: its picture, for a structure the
 * ground it takes, and why it cannot be ordered if it is gray. Then the
 * title line. */
void far purchase_detail(void)
{
    int page;
    FactoryOrder far *order = purchase_order(purchase_selection);
    Bytes animation;
    register int i, j;

    /* The picture: the first frame of the animation. */
    page = page_select(PAGE_BACK);
    animation = wsa_open(order->item->picture, purchase_movie,
                         purchase_capacity, 0, 0L);
    wsa_display(animation, 0, 128, 48, PAGE_BACK, 0);
    wsa_close(animation);
    if (factory_structures) {
        int x = 288, y = 136, step;
        StructureType far *building;
        Bytes icon;
        /* one sprite 24 for each tile of the layout, on sprite 64;
         * v1.07: 19 and 59 in v1.0 */
        raster_draw(page_selected, sprites[64], x, y, 0, 0);
        x++;
        y++;
        icon = sprites[24];
        step = sprite_width(icon) + 1;
        building = &structure_types[order->type];
        for (j = layout_sizes[building->layout].height - 1; j >= 0; j--)
            for (i = layout_sizes[building->layout].width - 1; i >= 0; i--)
                raster_draw(page_selected, icon, x + i * step, y + j * step,
                            0, 0);
    }

    /* A gray item: the whole picture gray, and the reason across it. */
    if (order->item->available == AVAILABLE_GRAY) {
        page_rect_remap(128, 48, 184, 112, PAGE_BACK, purchase_gray);
        if (purchase_starport)
            text_format_draw(text_string(STR_OUT_OF_STOCK), 220, 99, 6, 0,
                             TEXT_CENTRED | TEXT_FONT_DEFAULT | TEXT_OUTLINE);
        else {
            text_format_draw(text_string(STR_NEED_STRUCTURE_UPGRADE), 220, 94,
                             6, 0,
                             TEXT_CENTRED | TEXT_FONT_DEFAULT | TEXT_OUTLINE);
            if (purchase_price)
                text_format_draw(text_string(STR_UPGRADE_COST), 220, 104, 6, 0,
                                 TEXT_CENTRED | TEXT_FONT_DEFAULT |
                                     TEXT_OUTLINE,
                                 purchase_price);
            else /* no upgrade can be bought now */
                text_format_draw(text_string(STR_REPAIR_STRUCTURE_FIRST), 220,
                                 104, 6, 0,
                                 TEXT_CENTRED | TEXT_FONT_DEFAULT |
                                     TEXT_OUTLINE);
        }
    } else if (purchase_starport) {
        /* The two strips for purchase_quantity: the middle of the
         * picture as it is, and with "OUT OF STOCK" on it. */
        page_copy_rect(16, 99, 16, 160, 23, 9, PAGE_BACK, PAGE_BACK);
        page_copy_rect(16, 99, 16, 169, 23, 9, PAGE_BACK, PAGE_BACK);
        text_format_draw(text_string(STR_OUT_OF_STOCK), 220, 169, 6, 0,
                         TEXT_CENTRED | TEXT_FONT_DEFAULT | TEXT_OUTLINE);
        purchase_quantity();
    }
    mouse_hide();
    page_copy_rect(16, 48, 16, 48, 23, 112, PAGE_BACK, page);
    mouse_show();
    page_select(page);
    purchase_text(0);
}

/* [3294:0BB0] Draw the title line: a message, or for a null pointer or an
 * empty text the name and price of the selected item, and in a starport
 * the quantity ordered. */
void far purchase_text(char far *message)
{
    FactoryOrder far *order;
    register int width, page;
    page = page_select(PAGE_BACK);
    rectangle_fill(128, 21, 310, 35, 116);
    /* v1.07: the pointer is tested first. */
    if (message && *message) {
        text_format_draw(message, 128, 23, 12, 0,
                         TEXT_FONT_DEFAULT | TEXT_PLAIN);
    } else {
        order = purchase_order(purchase_selection);
        text_format_draw(text_string(order->item->name_text), 128, 23, 12, 0,
                         TEXT_FONT_DEFAULT | TEXT_PLAIN);
        /* STR_COST_999 and STR_QTY_99 are the two formats at their
         * widest */
        width = string_width(text_string(STR_COST_999));
        text_format_draw(text_string(STR_COST), 310 - width, 23, 12, 0,
                         TEXT_FONT_DEFAULT | TEXT_PLAIN, order->price);
        if (purchase_starport) {
            width = string_width(text_string(STR_QTY_99)) + width + 2;
            text_format_draw(text_string(STR_QTY), 310 - width, 23, 12, 0,
                             TEXT_FONT_DEFAULT | TEXT_PLAIN, order->quantity);
        }
    }
    mouse_hide();
    /* page 3 is the same memory as PAGE_BACK */
    if (!page) rectangle_copy(128, 21, 128, 21, 182, 14, SLOT_BACK, page);
    mouse_show();
    page_select(page);
}

/* [3294:0D35] Write "OUT OF STOCK" across the picture when all units of the
 * selected type that the starport has are ordered, and take it away when
 * not. purchase_detail has prepared both strips on PAGE_BACK: the bare
 * picture at y 160, the one with the text at y 169. The strip goes to the
 * selected page. */
void far purchase_quantity(void)
{
    FactoryOrder far *order = purchase_order(purchase_selection);
    if (order->item->available != AVAILABLE_GRAY) {
        mouse_hide();
        if (order->item->available == order->quantity)
            page_copy_rect(16, 169, 16, 99, 23, 9, PAGE_BACK, page_selected);
        else
            page_copy_rect(16, 160, 16, 99, 23, 9, PAGE_BACK, page_selected);
        mouse_show();
    }
}

/* [3294:0DC0] Make the frame of the selected item pulse. It has colour
 * 255; every 3 ticks two of its three parts, red, green and blue, take
 * the next value, and the third, which depends on the house, stays full.
 *
 *   reset  nonzero draws the frame first and starts the pulse anew */
void far purchase_highlight(int reset)
{
    Bytes color;
    register int y;
    if (reset) {
        memset(palette_active + 3 * 255, 63, 3);
        palette_transfer(palette_active, 255, 255);
        purchase_deadline = 0;
        purchase_intensity = 0;
        purchase_increment = 8;
        y = purchase_selection * 32 + 24;
        mouse_hide();
        border_draw(71, y - 1, 104, y + 24, 255);
        border_draw(72, y, 103, y + 23, 255);
        mouse_show();
    } else if (purchase_deadline > clock_ui_ticks)
        return;
    purchase_deadline = clock_ui_ticks + 3;
    purchase_intensity += purchase_increment;
    if (purchase_intensity < 0 || purchase_intensity > 63) {
        purchase_increment = -purchase_increment;
        purchase_intensity += purchase_increment;
    }
    color = palette_active + 3 * 255;
    /* EXACT: the pointer moves in steps of one, and the default stays. */
    switch (player_house) {
    case HOUSE_HARKONNEN: /* red stays full */
        color++;
        *color = purchase_intensity;
        color++;
        *color = purchase_intensity;
        break;
    case HOUSE_ORDOS: /* green */
        *color = purchase_intensity;
        color++;
        color++;
        *color = purchase_intensity;
        break;
    case HOUSE_ATREIDES: /* blue */
        *color = purchase_intensity;
        color++;
        *color = purchase_intensity;
        break;
    default: break;
    }
    palette_transfer(palette_active, 255, 255);
}

/* [3294:0F27] Take the frame of the selected item off the screen: copy
 * the item and its border from PAGE_BACK, where they stand 16 lines
 * lower. */
void far purchase_restore(void)
{
    mouse_hide();
    rectangle_copy(69, (purchase_selection + 1) * 32 + 5, 69,
                   purchase_selection * 32 + 21, 38, 30, PAGE_BACK,
                   PAGE_SCREEN);
    mouse_show();
}

/* [3294:0F71] Bring the list on PAGE_BACK up to date for the next scroll:
 * copy the four visible items from the screen and draw the one above and
 * the one below them, or an empty strip where the list ends. */
static void far purchase_icons(void)
{
    FactoryOrder far *order;
    Bytes image;
    mouse_hide();
    page_copy_rect(9, 24, 9, 40, 4, 128, PAGE_SCREEN, PAGE_BACK);
    mouse_show();
    order = purchase_order(-1);
    if (order) {
        image = sprites[order->item->icon];
        if (order->item->available == AVAILABLE_GRAY)
            raster_draw(PAGE_BACK, image, 72, 8, 0, DRAW_REMAP,
                        purchase_gray, 1);
        else
            raster_draw(PAGE_BACK, image, 72, 8, 0, 0);
    } else
        page_copy_rect(9, 32, 9, 24, 4, 8, PAGE_BACK, PAGE_BACK);
    order = purchase_order(VISIBLE_ITEMS);
    if (order) {
        image = sprites[order->item->icon];
        if (order->item->available == AVAILABLE_GRAY)
            raster_draw(PAGE_BACK, image, 72, 168, 0, DRAW_REMAP,
                        purchase_gray, 1);
        else
            raster_draw(PAGE_BACK, image, 72, 168, 0, 0);
    } else
        page_copy_rect(9, 0, 9, 168, 4, 8, PAGE_BACK, PAGE_BACK);
}

/* [3294:1137] Move the list on the screen by one item, one line at a
 * time.
 *
 *   delta  1 moves the items up, -1 down */
void far purchase_scroll_by(int delta)
{
    register int i, y;
    purchase_restore();
    y = 32;
    mouse_hide();
    for (i = 0; i < 32; i++) {
        y += delta;
        rectangle_copy(72, y, 72, 16, 32, 136, PAGE_BACK, PAGE_SCREEN);
    }
    mouse_show();
    purchase_icons();
    purchase_highlight(1);
}

/* [3294:1194] Move the list six lines and back, to show that it does not
 * go on.
 *
 *   delta  1 moves the items up first, -1 down
 *
 * ORIGINAL: it takes the frame off twice. */
void far purchase_bounce(int delta)
{
    register int i, y;
    purchase_restore();
    y = 32;
    mouse_hide();
    purchase_restore();
    for (i = 0; i < 6; i++) {
        y += delta;
        rectangle_copy(72, y, 72, 16, 32, 136, PAGE_BACK, PAGE_SCREEN);
    }
    for (i = 0; i < 6; i++) {
        y -= delta;
        rectangle_copy(72, y, 72, 16, 32, 136, PAGE_BACK, PAGE_SCREEN);
    }
    mouse_show();
    purchase_highlight(1);
}

/* [3294:1227] The order in a visible line, or a null pointer past either
 * end of the list. Line -1 is the one above the visible ones. */
FactoryOrder far *far purchase_order(int position)
{
    int index = purchase_scroll + position; /* EXACT: a local */
    if (index < 0 || index >= purchase_count) return 0;
    return &factory_orders[index];
}

/* [3294:1252] Load the picture, the buttons and the list, and draw the
 * window with the first item selected. Slot 5 takes the widgets, then the
 * colour table for gray items, and the rest is for the pictures of the
 * items. */
void far purchase_setup(void)
{
    Bytes animation;
    int page = page_select(PAGE_BACK);
    int color, x;
    unsigned long used;
    FactoryOrder far *order;
    register int i, y;

    /* The background, in the colours of the house.
     * Slot 3 is the same memory as PAGE_BACK. */
    picture_load("CHOAM.CPS", SLOT_BACK, SLOT_BACK, 0, 1);
    page_rect_remap(0, 0, 320, 200, PAGE_BACK, remap_house);
    /* v1.07: the word "Credits" at the upper edge, from the file BTTN of
     * the language (see screen_redraw) */
    raster_draw(PAGE_BACK, sprites[11], 192, 0, 0, 0);
    /* the emblem of the house, at the upper and the lower left */
    x = purchase_badges[player_house].x;
    y = purchase_badges[player_house].y;
    page_copy_rect(x, y, 0, 8, 7, 40, PAGE_BACK, PAGE_BACK);
    page_copy_rect(x, y, 0, 152, 7, 40, PAGE_BACK, PAGE_BACK);

    /* The widgets, the gray table and the list. */
    purchase_capacity = page_sizes[SLOT_WORK];
    purchase_workspace = resource_slot(SLOT_WORK);
    used = purchase_build();
    purchase_capacity -= used;
    purchase_gray = purchase_workspace + used;
    used = purchase_load_gray();
    purchase_movie = purchase_gray + used;
    purchase_capacity -= used;
    purchase_list();
    for (i = purchase_count; i < VISIBLE_ITEMS; i++)
        ui_widget_disable(ui_widget_find(purchase_widgets, i + FIRST_WIDGET));

    /* The first four items, and the picture of the first. */
    y = 24;
    for (i = 0; i < VISIBLE_ITEMS; y += 32, i++) {
        order = purchase_order(i);
        if (!order) continue;
        if (order->item->available == AVAILABLE_GRAY)
            raster_draw(PAGE_BACK, sprites[order->item->icon], 72, y, 0,
                        DRAW_REMAP, purchase_gray, 1);
        else
            raster_draw(PAGE_BACK, sprites[order->item->icon], 72, y, 0, 0);
    }
    purchase_selection = 0;
    purchase_scroll = 0;
    animation = wsa_open(factory_orders[0].item->picture, purchase_movie,
                         purchase_capacity, 0, 0L);
    wsa_display(animation, 0, 128, 48, PAGE_BACK, 0);
    wsa_close(animation);
    mouse_hide();
    page_copy_rect(0, 0, 0, 0, 40, 200, PAGE_BACK, PAGE_SCREEN);
    mouse_show();
    /* On PAGE_BACK clear the column of the list for purchase_icons. */
    color = pixel_read(72, 23);
    rectangle_fill(64, 0, 112, 199, color);
    purchase_icons();
    page_select(PAGE_SCREEN);
    purchase_detail();
    credit_draw(player_house, 1);
    page_select(page);
}

/* [3294:1566] Make the widgets this window needs and draw them. All
 * have the items, the arrows and the cancel button. A factory has the
 * build button, and the upgrade button if there is a price; a starport has
 * the send, plus, minus and invoice buttons. The sprites of the window
 * take the place of those of the game; structure_request loads these
 * again.
 *
 *   returns  the bytes the widgets take in slot 5 */
unsigned far purchase_build(void)
{
    Widget far *node = (Widget far *)purchase_workspace;
    Descriptor far *spec;
    register unsigned i, count; /* EXACT: unsigned */
    memset(node, 0, BUTTON_COUNT * sizeof(Widget));
    spec = purchase_descriptors;
    /* The widgets point into the sprites, so these are loaded first. */
    sprite_files_load(SPRITES_FACTORY, SLOT_SPRITES, sprites);
    for (count = i = 0; i < BUTTON_COUNT; i++, spec++) {
        /* EXACT: six separate tests. v1.07: v1.0 also leaves the upgrade
         * button out of every starport. */
        if ((i == BUTTON_SEND && !purchase_starport) ||
            (i == BUTTON_BUILD && purchase_starport) ||
            (i == BUTTON_ADD && !purchase_starport) ||
            (i == BUTTON_REMOVE && !purchase_starport) ||
            (i == BUTTON_INVOICE && !purchase_starport) ||
            (i == BUTTON_UPGRADE && !purchase_price))
            continue;

        /* Place, keys and click routine from the description. */
        count++;
        node->id = (int)i + FIRST_WIDGET; /* EXACT: the cast */
        node->state = 0;
        node->x = spec->x * 8;
        node->y = spec->y;
        node->flags = spec->flags;
        node->shortcut = spec->key < 0
                             ? -spec->key
                             : ui_shortcut_translate(*text_string(spec->key));
        node->click = spec->click;
        node->width = spec->width * 8;
        node->height = spec->height;

        /* The look. */
        if (spec->sprite == -1) { /* a place on the screen, not drawn */
            node->normal = WIDGET_DRAW_NONE;
            node->selected = WIDGET_DRAW_NONE;
            node->pressed = WIDGET_DRAW_NONE;
        } else {
            node->normal = WIDGET_DRAW_SPRITE;
            node->selected = WIDGET_DRAW_SPRITE;
            node->pressed = WIDGET_DRAW_SPRITE;
            node->image[0] = sprites[spec->sprite];
            node->image[2] = node->image[1] = sprites[spec->sprite + 1];
        }
        if (i)
            purchase_widgets = ui_list_append(purchase_widgets, node);
        else
            purchase_widgets = node;
        node++;
    }
    ui_list_draw(purchase_widgets);
    return count * sizeof(Widget);
}

/* [3294:17BB] Make the list from the rows of the type table that are marked
 * available, and sort it. An empty list ends the program.
 *
 * The random numbers for the prices of a starport start from the minutes
 * since the start of the scenario, its number and the house, so the same
 * units on offer keep their prices for a minute. The numbers of
 * random_range go on from that seed afterwards. */
void far purchase_list(void)
{
    FactoryOrder far *order;
    register int i;
    register unsigned seed;
    purchase_count = 0;
    purchase_selection = 0;
    purchase_scroll = 0;
    memset(factory_orders, 0, sizeof factory_orders);
    order = factory_orders;
    /* The seed for the prices of a starport. */
    if (purchase_starport) {
        unsigned seconds = (clock_game_ticks - scenario_start_ticks) / 60;
        seed = seconds / 60 + scenario_number + player_house;
        seed *= seed;
        srand(seed);
        /* nothing in this file shows this text */
        sprintf(text_buffer, "sec(%u) seed(%u) ", seconds, seed);
    }

    /* A line for each unit on offer, or for each structure. */
    if (!factory_structures) {
        UnitType far *unit = unit_types;
        for (i = 0; i < UNIT_TYPES; i++, unit++) {
            if (unit->available != 0) {
                order->item = (ObjectType far *)unit;
                order->type = i;
                order->price = purchase_starport ? starport_price(unit->cost)
                                                 : unit->cost;
                order->rank = unit->sort_rank;
                purchase_count++;
                order++;
            }
        }
    } else {
        StructureType far *building = structure_types;
        for (i = 0; i < STRUCTURE_TYPES; i++, building++) {
            if (building->available != 0) {
                order->item = (ObjectType far *)building;
                order->type = i;
                order->price = building->cost;
                order->rank = building->sort_rank;
                if (i == STRUCTURE_SLAB || i == STRUCTURE_SLAB4)
                    order->rank = 100; /* first in the list */
                purchase_count++;
                order++;
            }
        }
    }
    if (!purchase_count) {
        dialog_show("ERROR: No items in construction list!", -1);
        game_cleanup();
        exit(0);
    }
    /* The highest rank comes first. */
    qsort(factory_orders, purchase_count, sizeof(FactoryOrder),
          (Compare)compare_orders);
}

/* [3294:1985] A price of the starport: v1.07: 40 to 160 percent of the
 * normal one in steps of ten (v1.0: 50 to 170), at most 999. The normal
 * price is cut to a multiple of ten first. */
unsigned far starport_price(register unsigned base)
{
    int sum = random_range(0, 6) + random_range(0, 6);
    /* EXACT: two products, and base set before the return. */
    base = (base / 10) * 4 + (base / 10) * sum;
    base = base < 999 ? base : 999;
    return base;
}

/* [3294:19EA] The comparison for qsort: the higher rank first. */
int far compare_orders(FactoryOrder far *left, FactoryOrder far *right)
{
    return right->rank - left->rank;
}

/* [3294:19FF] Load the table that turns the colours of an item gray.
 *
 *   returns  the bytes it takes in slot 5 */
unsigned long far purchase_load_gray(void)
{
    register int file = file_open("GRAYRMAP.TBL", FILE_READ);
    file_read(file, purchase_gray, 256);
    file_close(file);
    return 256;
}

/* [3294:1A3F] Print memory on the console as hexadecimal numbers and
 * characters, 16 bytes to a row. Nothing in the program calls it.
 *
 *   line  the screen row of the first row
 *
 * ORIGINAL: after a short last row the pointer still goes back 16 bytes,
 * so the characters shown are not those of the numbers beside them. */
void far purchase_dump(unsigned char far *source, register int length,
                       int line)
{
    int count, rowbase;
    unsigned char far *ptr = source;
    char text[80];
    register int i;
    rowbase = 0;
    while (length > 0) {
        count = length > 16 ? 16 : length;
        length -= 16;
        if (!rowbase) {
            sprintf(text, "%04x:%04x ", (unsigned)((unsigned long)ptr >> 16),
                    (unsigned)ptr); /* segment and offset */
            console_print_at(text, 0, line, 2);
        } else {
            sprintf(text, "%04x-%04x ", rowbase, (unsigned)ptr);
            console_print(text);
        }
        rowbase = rowbase + 16; /* EXACT: not += */
        for (i = 0; i < count; i++) {
            if (!(i & 3) && i) console_print("\263 "); /* EXACT */
            sprintf(text, "%02X ", *ptr);
            console_print(text);
            ptr++;
        }
        ptr -= 16;
        text[1] = 0;
        for (i = 0; i < count; i++) {
            text[0] = *ptr++;
            if (!text[0] || (text[0] >= 7 && text[0] <= 13))
                console_print("."); /* would end the text or move */
            else
                console_print(text);
        }
    }
}
