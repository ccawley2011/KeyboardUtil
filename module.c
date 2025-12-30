#include "modhdr.h"

#include <stdlib.h>
#include <string.h>

#include "oslib/osbyte.h"
#include "oslib/osmodule.h"
#include "oslib/resourcefs.h"
#include "oslib/wimp.h"


/* Utility macros */

#define BIT_ARRAY_TYPE unsigned long
#define BIT_ARRAY_BITS (sizeof(BIT_ARRAY_TYPE) * 8)

#define BIT_ARRAY_DEF(arr, len) \
    BIT_ARRAY_TYPE arr[(len + BIT_ARRAY_BITS - 1) / BIT_ARRAY_BITS]
#define BIT_ARRAY_GET(arr, idx) \
    !!(arr[idx / BIT_ARRAY_BITS] &   (1ul << (idx % BIT_ARRAY_BITS)))
#define BIT_ARRAY_SET(arr, idx) \
       arr[idx / BIT_ARRAY_BITS] |=  (1ul << (idx % BIT_ARRAY_BITS));
#define BIT_ARRAY_CLR(arr, idx) \
       arr[idx / BIT_ARRAY_BITS] &= ~(1ul << (idx % BIT_ARRAY_BITS));


/* KeyV handler */

#define keys_len 107

static BIT_ARRAY_DEF(keys, keys_len);
static BIT_ARRAY_DEF(keys_last, keys_len);
static osbool keys_changed = FALSE;
static unsigned char keys_leds = 0;
static unsigned char keys_last_leds = 0;

int keyv_handler(_kernel_swi_regs *r, void *pw) {
    unsigned int key;

    switch (r->r[0]) {
    case KeyV_TransitionUp:
        key = r->r[1];
        if (key < keys_len) {
            BIT_ARRAY_CLR(keys, key);
            keys_changed = TRUE;
        }
        break;

    case KeyV_TransitionDown:
        key = r->r[1];
        if (key < keys_len) {
            BIT_ARRAY_SET(keys, key);
            keys_changed = TRUE;
        }
        break;

    case KeyV_LEDState:
        keys_leds = r->r[1];
        break;

    default:
        break;
    }

    return 1;
}


/* GUI application */

static wimp_t task_handle = 0;

static wimp_w create_window_from_template(char **odata, const char *name) {
    int def_size, ws_size;
    wimp_window *window;
    char *data, *ws;

    wimp_load_template(wimp_GET_SIZE, 0, 0, wimp_NO_FONTS,
                       (char *)name, 0, &def_size, &ws_size);

    data = malloc(def_size + ws_size);
    window = (wimp_window *)data;
    ws = data + def_size;

    wimp_load_template(window, ws, ws + ws_size, wimp_NO_FONTS,
                       (char *)name, 0, NULL, NULL);

    *odata = data;
    return wimp_create_window(window);
}

static void set_window_icon_text(wimp_w w, wimp_i i, const char *str) {
    wimp_icon_state state;
    size_t len;

    state.w = w;
    state.i = i;
    wimp_get_icon_state(&state);

    len = strlen(str);
    if (len >= state.icon.data.indirected_text.size)
        len = state.icon.data.indirected_text.size - 1;
    memcpy(state.icon.data.indirected_text.text, str, len);
    state.icon.data.indirected_text.text[len] = 0;

    wimp_set_icon_state(w, i, 0, 0);
}

static void update_keyboard_window(wimp_w w) {
    wimp_i i;

    for (i = 0; i < keys_len; i++) {
        if (BIT_ARRAY_GET(keys, i) != BIT_ARRAY_GET(keys_last, i)) {
            if (BIT_ARRAY_GET(keys, i)) {
                wimp_set_icon_state(w, i, wimp_ICON_SELECTED, wimp_ICON_SELECTED);
            } else {
                wimp_set_icon_state(w, i, 0, wimp_ICON_SELECTED);
            }
        }
    }
    memcpy(keys_last, keys, sizeof(keys));

    for (i = 0; i < 3; i++) {
        if ((keys_leds ^ keys_last_leds) & (1 << i)) {
            if (keys_leds & (1 << i)) {
                wimp_set_icon_state(w, keys_len + i, wimp_ICON_SELECTED, wimp_ICON_SELECTED);
            } else {
                wimp_set_icon_state(w, keys_len + i, 0, wimp_ICON_SELECTED);
            }
        }
    }
    keys_last_leds = keys_leds;
}

static void open_keyboard_window(wimp_w window) {
    /* TODO: Unhardcode this! */
    wimp_open open = { window, { 44, 596-464, 44+1148, 596 }, 0, 0, wimp_TOP };
    wimp_open_window(&open);
}

static const wimp_icon_create ibar_icon_data = {
    wimp_ICON_BAR_RIGHT,
    { { 0, 0, 68, 68 },
      wimp_ICON_SPRITE | (wimp_BUTTON_CLICK << wimp_ICON_BUTTON_TYPE_SHIFT),
      { "application" } }
};

static wimp_MENU(3) ibar_menu_data = {
    { "Keyboard" },
    wimp_COLOUR_BLACK,
    wimp_COLOUR_LIGHT_GREY,
    wimp_COLOUR_BLACK,
    wimp_COLOUR_WHITE,
    16*8,
    wimp_MENU_ITEM_HEIGHT,
    wimp_MENU_ITEM_GAP,

    { { 0, NULL, wimp_ICON_TEXT | wimp_ICON_FILLED |
        (wimp_COLOUR_BLACK << wimp_ICON_FG_COLOUR_SHIFT) |
        (wimp_COLOUR_WHITE << wimp_ICON_BG_COLOUR_SHIFT), { "Info" } },

      { wimp_MENU_LAST, NULL, wimp_ICON_TEXT | wimp_ICON_FILLED |
        (wimp_COLOUR_BLACK << wimp_ICON_FG_COLOUR_SHIFT) |
        (wimp_COLOUR_WHITE << wimp_ICON_BG_COLOUR_SHIFT), { "Quit" } } }
};
static wimp_menu *const ibar_menu = (wimp_menu *)&ibar_menu_data;



int main(int argc, char *argv[])
{
    wimp_block block;
    wimp_event_no reason;
    wimp_pointer pointer;
    wimp_w main_w, info_w, menu_w;
    wimp_i key_pressed = -1;
    osbool quit = FALSE;
    char *data, *info_data;

    task_handle = wimp_initialise(wimp_VERSION_RO2, Module_Title, NULL, NULL);

    wimp_open_template("Resources:$.Resources.KbdUtil.Templates");

    main_w = create_window_from_template(&data, "kbd_pc");
    update_keyboard_window(main_w);

    info_w = create_window_from_template(&info_data, "ProgInfo");
    ibar_menu_data.entries[0].sub_menu = (wimp_menu *)info_w;
    set_window_icon_text(info_w, 4, Module_VersionString " (" Module_Date ")");

    wimp_create_icon(&ibar_icon_data);

    /* Main loop */
    while (!quit) {
        reason = wimp_poll(0, &block, NULL);

        switch (reason) {
        case wimp_NULL_REASON_CODE:
            if (key_pressed != -1) {
                wimp_get_pointer_info(&pointer);
                if (pointer.w != main_w || pointer.i != key_pressed || !pointer.buttons) {
                    keyv_transition_up(key_pressed);
                    key_pressed = -1;
                }
            }
            if (keys_changed)
                update_keyboard_window(main_w);
            keys_changed = FALSE;
            break;

        case wimp_OPEN_WINDOW_REQUEST:
            wimp_open_window(&(block.open));
            break;

        case wimp_CLOSE_WINDOW_REQUEST:
            wimp_close_window(block.close.w);
            break;

        case wimp_MOUSE_CLICK:
            if (block.pointer.w == wimp_ICON_BAR) {
                switch (block.pointer.buttons) {
                case wimp_CLICK_MENU:
                    wimp_create_menu(ibar_menu, block.pointer.pos.x - 64, 228 - 44);
                    menu_w = wimp_ICON_BAR;
                    break;
                default:
                    open_keyboard_window(main_w);
                    break;
                }
            } else if (block.pointer.w == main_w) {
                if (block.pointer.i >= 0 && block.pointer.i < keys_len) {
                    if (key_pressed != -1)
                        keyv_transition_up(key_pressed);
                    keyv_transition_down(block.pointer.i);
                    key_pressed = block.pointer.i;
                }
            }
            break;

        case wimp_MENU_SELECTION:
            if (menu_w == wimp_ICON_BAR) {
                switch (block.selection.items[0]) {
                case 1:
                    quit = TRUE;
                    break;
                }
            }
            break;

        case wimp_USER_MESSAGE:
        case wimp_USER_MESSAGE_RECORDED:
            switch (block.message.action) {
            case message_QUIT:
                quit = TRUE;
                break;
            }
            break;
        }
    }

    wimp_close_down(task_handle);
    task_handle = 0;

    free(info_data);
    free(data);

    return EXIT_SUCCESS;
}

/* Module code */

/* Defined by ResGen */
extern resourcefs_file_list const *Resources(void);

/* Defined by CMHG */
extern unsigned int __module_header[];

extern unsigned long Image__RO_Base;

_kernel_oserror *module_initialise(const char *cmd_tail, int podule_base, void *pw)
{
    os_error *err;
    int status;

    err = xosbyte1(osbyte_VAR_KEYBOARD_STATE, 0, 255, &status);
    if (err != NULL) {
        return (_kernel_oserror *)err;
    }

    if (!(status & (1 << 4))) /* Caps Lock */
        keys_leds |= (1 << 0);
    if (!(status & (1 << 2))) /* Num Lock */
        keys_leds |= (1 << 1);
    if ( (status & (1 << 1))) /* Scroll Lock */
        keys_leds |= (1 << 2);

    err = xresourcefs_register_files(Resources());
    if (err != NULL) {
        return (_kernel_oserror *)err;
    }

    err = xos_claim(KeyV, keyv_veneer, pw);
    if (err != NULL) {
        xresourcefs_deregister_files(Resources());
        return (_kernel_oserror *)err;
    }

    return NULL;
}

_kernel_oserror *module_finalise(int fatal, int podule, void *pw)
{
    os_error *err;
    if (task_handle) {
        err = xwimp_close_down(task_handle);
        if (err != NULL) {
            return (_kernel_oserror *)err;
        }

        task_handle = 0;
    }

    err = xos_release(KeyV, keyv_veneer, pw);
    if (err != NULL) {
        return (_kernel_oserror *)err;
    }

    err = xresourcefs_deregister_files(Resources());
    if (err != NULL) {
        return (_kernel_oserror *)err;
    }

    return NULL;
}

void module_services(int service_number, _kernel_swi_regs *r, void *pw)
{
    switch (service_number) {
    case Service_Memory:
        /* Don't let the Wimp take back our wimp slot */
        if ((unsigned long)r->r[2] == Image__RO_Base)
            r->r[1] = 0;
        break;
    default:
        break;
    }
}

_kernel_oserror *module_commands(const char *arg_string, int argc, int cmd_no, void *pw)
{
    switch (cmd_no) {
    case CMD_Desktop_KeyboardUtil:
        if (task_handle) {
            return NULL; /* TODO: Report an error! */
        }
        return (_kernel_oserror *)xosmodule_enter(Module_Title, arg_string);

    default:
        return NULL;
    }
}
