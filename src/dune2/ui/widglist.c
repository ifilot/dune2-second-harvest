/* Widget lists: build a list, find a widget in it, change the state of one
 * widget and draw it again. widget.c scans the lists and draws.
 *
 * Overlay segment 328A (directory row 182), 0000..03CF, the whole
 * segment. One original source file; the names are assigned, not
 * historical.
 *
 * Main data
 *   Widget          gui.h; a list is linked through Widget.next and
 *                   passed as its first widget
 *   ui_list_dirty   set when a list grew, so that the next scan draws the
 *                   whole list
 * The file has no variables of its own.
 *
 * Build: bcc -ml -y -i64. */

#include "dune2.h"

/* EXACT: the routines of this file in the order of their overlay entries;
 * the first declaration of each decides it (dune2.h). */
Widget far *far ui_list_append(Widget far *head, Widget far *node);
Widget far *far ui_widget_disable(Widget far *node);
Widget far *far ui_widget_enable(Widget far *node);
Widget far *far ui_widget_find(Widget far *node, unsigned id);
Widget far *far ui_widget_deselect(Widget far *node, int notify);
Widget far *far ui_widget_select(Widget far *node, int notify);
Widget far *far ui_list_insert(Widget far *head, Widget far *node);
void far ui_list_draw(Widget far *head);
int far ui_widget_enabled(Widget far *node);
int far ui_widget_selected(Widget far *node);
int far ui_widget_pressed(Widget far *node);

#include "g_widget.h"
#include "e_data.h"

/* [328A:0000] Add one widget at the end of a list.
 *
 *   head     the list; null for an empty one
 *   node     its next pointer is cleared; null adds nothing
 *   returns  the head of the list */
Widget far *far ui_list_append(Widget far *head, Widget far *node)
{
    Widget far *first;

    if (node) /* EXACT: this order, not the return first */
        node->next = 0;
    else
        return head;
    if (head) {
        first = head;
        while (head->next)
            head = head->next;
        head->next = node;
    } else
        first = node;
    ui_list_dirty = 1;
    return first;
}

/* [328A:0088] Disable a widget: it takes no input and is drawn stippled or
 * not at all (ui_widget_draw). Returns the widget. */
Widget far *far ui_widget_disable(Widget far *node)
{
    if (node && !(node->flags & WIDGET_DISABLED)) {
        node->flags |= WIDGET_DISABLED;
        ui_widget_draw(node);
    }
    return node;
}

/* [328A:00BD] Enable a disabled widget and draw it. Returns the widget. */
Widget far *far ui_widget_enable(Widget far *node)
{
    if (node && (node->flags & WIDGET_DISABLED)) {
        node->flags &= ~WIDGET_DISABLED;
        ui_widget_draw(node);
    }
    return node;
}

/* [328A:00F2] The first widget of a list with this number, or null. */
Widget far *far ui_widget_find(Widget far *node, unsigned id)
{
    while (node) {
        if (node->id == id) break;
        node = node->next;
    }
    return node;
}

/* [328A:0127] Make a widget neither selected nor pressed and draw it.
 *
 *   notify   nonzero also calls its click routine
 *   returns  the widget
 *
 * Nothing happens to a disabled widget. What it was before is kept in the
 * two WAS bits; the pressed one comes from WIDGET_STATE_DRAWN_PRESSED. */
Widget far *far ui_widget_deselect(Widget far *node, int notify)
{
    if (node && !(node->flags & WIDGET_DISABLED)) {
        if (node->state & WIDGET_STATE_SELECTED)
            node->state |= WIDGET_STATE_WAS_SELECTED;
        else
            node->state &= ~WIDGET_STATE_WAS_SELECTED;
        /* EXACT: two statements. */
        node->state &= ~WIDGET_STATE_SELECTED;
        node->state &= ~WIDGET_STATE_PRESSED;
        if (node->state & WIDGET_STATE_DRAWN_PRESSED)
            node->state |= WIDGET_STATE_WAS_PRESSED;
        else
            node->state &= ~WIDGET_STATE_WAS_PRESSED;
        node->state &= ~WIDGET_STATE_DRAWN_PRESSED;
        ui_widget_draw(node);
        if (notify && node->click) node->click(node);
    }
    return node;
}

/* [328A:01CE] Select a widget and draw it; as ui_widget_deselect otherwise.
 * The pressed bits stay as they are. */
Widget far *far ui_widget_select(Widget far *node, int notify)
{
    if (node && !(node->flags & WIDGET_DISABLED)) {
        if (node->state & WIDGET_STATE_SELECTED)
            node->state |= WIDGET_STATE_WAS_SELECTED;
        else
            node->state &= ~WIDGET_STATE_WAS_SELECTED;
        node->state |= WIDGET_STATE_SELECTED;
        ui_widget_draw(node);
        if (notify && node->click) node->click(node);
    }
    return node;
}

/* [328A:0242] Insert a widget into a list that is ordered by number, in
 * front of the first one that has the same or a higher number.
 *
 *   returns  the head of the list, which may be the new widget
 *
 * EXACT: the numbers are compared as unsigned.
 * ORIGINAL: put into an empty list, the widget keeps its next pointer.
 * ORIGINAL: ui_list_dirty is not set for an empty list or a new head. */
Widget far *far ui_list_insert(Widget far *head, Widget far *node)
{
    Widget far *first;
    Widget far *previous;

    if (!head) return node;
    if (!node) return head;
    previous = first = head;
    if ((unsigned)node->id <= (unsigned)first->id) {
        node->next = head;
        return node;
    } else { /* EXACT */
        while ((unsigned)node->id > (unsigned)head->id && head->next) {
            previous = head;
            head = head->next;
        }
        if ((unsigned)node->id > (unsigned)head->id)
            head = ui_list_append(first, node); /* EXACT: head is not read */
        else {
            previous->next = node;
            node->next = head;
        }
    }
    ui_list_dirty = 1;
    return first;
}

/* [328A:0338] Is the widget enabled? 0 for a null widget. Nothing in the
 * program calls it. */
int far ui_widget_enabled(Widget far *node)
{
    if (node) return !(node->flags & WIDGET_DISABLED);
    return 0;
}

/* [328A:035A] Is the widget selected? 0 for a null widget. Nothing in the
 * program calls it. */
int far ui_widget_selected(Widget far *node)
{
    if (node) return (node->state & WIDGET_STATE_SELECTED) != 0;
    return 0;
}

/* [328A:037F] Is the widget pressed? 0 for a null widget. Nothing in the
 * program calls it. */
int far ui_widget_pressed(Widget far *node)
{
    if (node) return (node->state & WIDGET_STATE_PRESSED) != 0;
    return 0;
}

/* [328A:03A4] Draw all widgets of a list. */
void far ui_list_draw(Widget far *head)
{
    while (head) {
        ui_widget_draw(head);
        head = head->next;
    }
}
