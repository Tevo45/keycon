#include "class/hid/hid.h"
#include <hardware/gpio.h>
#include <pico/time.h>
#include <stdio.h>
#include <pico/stdlib.h>

#include <bsp/board_api.h>
#include <tusb.h>

#define unused(x) (void)(x)
#define elements(xs) (sizeof(xs)/sizeof((xs)[0]))
#define min(x, y) ((x) < (y) ? (x) : (y))


/*** USB (HID) descriptor administrivia ***/

enum string_desc_id {
	STRID_LANGID,
	STRID_MANUFACTURER,
	STRID_PRODUCT,
	STRID_SERIAL
};

const char *string_descriptors[] = {
	(const char[]){ 0x09, 0x04 }, // English
	"Lunarian Electrotechnics Unincorporated",
	"Sun Type 5 Keyboard Interpreter",
	NULL
};

const tusb_desc_device_t device_descriptor = {
	.bLength = sizeof(tusb_desc_device_t),
	.bDescriptorType = TUSB_DESC_DEVICE,
	.bcdUSB = 0x0200,
	
	.bDeviceClass = 0,
	.bDeviceSubClass = 0,
	.bDeviceProtocol = 0,
	.bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,

	.idVendor = 0xDEAD,
	.idProduct = 0x8086,
	.bcdDevice = 0x0001,
	
	.iManufacturer = STRID_MANUFACTURER,
	.iProduct = STRID_PRODUCT,
	.iSerialNumber = STRID_SERIAL,

	.bNumConfigurations = 1
};

enum report_id {
	REPORT_ID_KEYBOARD,
	/* REPORT_ID_MOUSE */ /* maybe one day */
};

const uint8_t hid_report_descriptor[] = {
	TUD_HID_REPORT_DESC_KEYBOARD(HID_REPORT_ID(REPORT_ID_KEYBOARD))
};

enum interface {
	ITF_NUM_HID,
	/* ITF_NUM_CDC, */
	ITF_NUM_TOTAL
};

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)
#define EPNUM_HID 0x81 /* ??? */

const uint8_t configuration_descriptor[] = {
	TUD_CONFIG_DESCRIPTOR(
		1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN,
		TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100
	),
	TUD_HID_DESCRIPTOR(
		ITF_NUM_HID, 0, HID_ITF_PROTOCOL_NONE,
		sizeof(hid_report_descriptor), EPNUM_HID,
		CFG_TUD_HID_EP_BUFSIZE, 5
	),
	/* TUD_CDC_DESCRIPTOR( */
	/* 	ITF_NUM_CDC, 1, 0, 8, 0, 0, 64 */
	/* ) */
};

const uint8_t*
tud_descriptor_device_cb(void) {
	return (const uint8_t*)&device_descriptor;
}

const uint8_t*
tud_descriptor_configuration_cb(uint8_t index) {
	unused(index);

	return configuration_descriptor;
}

const uint16_t*
tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
	static uint16_t string[48 + 1];
	size_t count;

	unused(langid);

	switch (index) {
	case STRID_LANGID:
		memcpy(&string[1], string_descriptors[0], 2);
		count = 1;
		break;

	case STRID_SERIAL:
		count = board_usb_get_serial(string + 1, 32);
		break;

	default:
		if (index >= elements(string_descriptors)) return NULL;

		const char *desc = string_descriptors[index];
		count = min(strlen(desc), elements(string) - 1);

		for (size_t c = 0; c < count; c++)
			string[c + 1] = desc[c];
	}

	((uint8_t*)string)[0] = TUSB_DESC_STRING;
	((uint8_t*)string)[1] = 2 * count + 2;

	return string;
}

const uint8_t* tud_hid_descriptor_report_cb(uint8_t instance) {
	unused(instance);
	return hid_report_descriptor;
}


/*** Actual USB functionality ***/

uint8_t pressed_keys[6] = { 0 }, modifiers = 0;

void
hid_kbd_ensure_idle(void) {
	for (size_t c; c < 6; c++)
		pressed_keys[c] = 0;
	modifiers = 0;
}

void
hid_kbd_make(uint8_t key) {
	/* pressed_keys[0] = key; */
	uint8_t *slot = NULL;
	for (size_t c = 0; c < elements(pressed_keys); c++) {
		if (pressed_keys[c] == key) return;
		if (!pressed_keys[c] && !slot) slot = &pressed_keys[c];
	}
	if (slot) *slot = key;
}

void
hid_kbd_break(uint8_t key) {
	/* pressed_keys[0] = 0; */
	for (size_t c = 0; c < elements(pressed_keys); c++)
		if (pressed_keys[c] == key)
			pressed_keys[c] = 0;
}

void
hid_kbd_make_modifier(uint8_t key) {
	modifiers |= key;
}

void
hid_kbd_break_modifier(uint8_t key) {
	modifiers &= ~key;
}

uint16_t
tud_hid_get_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {
	unused(instance); unused(report_id); unused(report_type);
	unused(buffer); unused(reqlen);
	
	return 0;
}

void
tud_hid_set_report_cb(uint8_t instance, uint8_t report_id, hid_report_type_t report_type, const uint8_t *buffer, uint16_t bufsize) {
	unused(instance); unused(report_id); unused(report_type);
	unused(buffer); unused(bufsize);
	/* TODO: set keyboard LEDs */
}

void
hid_send_report(uint8_t report_id) {
	if (!tud_hid_ready()) return;

	switch (report_id) {
	case REPORT_ID_KEYBOARD:
		tud_hid_keyboard_report(REPORT_ID_KEYBOARD, modifiers, pressed_keys);
		break;
	}
}


/*** Sun Type 5 Keyboard Interpreter ([not]TM) ***/

enum missing_keys {
	SUN_KEY_FRONT = 0x100,
	SUN_KEY_COPY,
	SUN_KEY_OPEN,
	SUN_KEY_PASTE,
	SUN_KEY_FIND,
	SUN_KEY_CUT,
	SUN_KEY_COMPOSE,
	SUN_KEY_POWER
};

#define MODIFIER_BIT 0x8000
#define MODIFIER(x) (x | MODIFIER_BIT)

bool
is_modifier(uint16_t key) {
	return key & MODIFIER_BIT;
}

const uint16_t sun_us[] = {
	[0x05] = HID_KEY_F1,
	[0x06] = HID_KEY_F2,
	[0x08] = HID_KEY_F3,
	[0x0A] = HID_KEY_F4,
	[0x0C] = HID_KEY_F5,
	[0x0E] = HID_KEY_F6,
	[0x10] = HID_KEY_F7,
	[0x11] = HID_KEY_F8,
	[0x12] = HID_KEY_F9,
	[0x07] = HID_KEY_F10,
	[0x09] = HID_KEY_F11,
	[0x0B] = HID_KEY_F12,

	[0x58] = HID_KEY_BACKSLASH,

	[0x42] = HID_KEY_DELETE,
	[0x01] = HID_KEY_STOP,
	[0x03] = HID_KEY_AGAIN,
	[0x15] = HID_KEY_PAUSE,
	[0x16] = HID_KEY_PRINT_SCREEN,
	[0x17] = HID_KEY_SCROLL_LOCK,
	[0x62] = HID_KEY_NUM_LOCK,
	[0x19] = HID_KEY_CRSEL_PROPS, // Props
	[0x1A] = HID_KEY_UNDO,
	[0x1D] = HID_KEY_ESCAPE,

	[0x1E] = HID_KEY_1,
	[0x1F] = HID_KEY_2,
	[0x20] = HID_KEY_3,
	[0x21] = HID_KEY_4,
	[0x22] = HID_KEY_5,
	[0x23] = HID_KEY_6,
	[0x24] = HID_KEY_7,
	[0x25] = HID_KEY_8,
	[0x26] = HID_KEY_9,
	[0x27] = HID_KEY_0,

	[0x28] = HID_KEY_MINUS,
	[0x29] = HID_KEY_EQUAL,

	[0x2B] = HID_KEY_BACKSPACE,

	[0x2D] = HID_KEY_KEYPAD_EQUAL_SIGN,
	[0x2E] = HID_KEY_KEYPAD_DIVIDE,
	[0x2F] = HID_KEY_KEYPAD_MULTIPLY,
	[0x47] = HID_KEY_KEYPAD_SUBTRACT,

	[0x31] = SUN_KEY_FRONT,
	[0x33] = SUN_KEY_COPY,

	[0x35] = HID_KEY_TAB,

	[0x36] = HID_KEY_Q,
	[0x37] = HID_KEY_W,
	[0x38] = HID_KEY_E,
	[0x39] = HID_KEY_R,
	[0x3A] = HID_KEY_T,
	[0x3B] = HID_KEY_Y,
	[0x3C] = HID_KEY_U,
	[0x3D] = HID_KEY_I,
	[0x3E] = HID_KEY_O,
	[0x3F] = HID_KEY_P,

	[0x40] = HID_KEY_BRACKET_LEFT,
	[0x41] = HID_KEY_BRACKET_RIGHT,

	[0x59] = HID_KEY_ENTER,

	[0x44] = HID_KEY_KEYPAD_7,
	[0x45] = HID_KEY_KEYPAD_8,
	[0x46] = HID_KEY_KEYPAD_9,
	[0x7D] = HID_KEY_KEYPAD_ADD,

	[0x48] = SUN_KEY_OPEN,
	[0x49] = SUN_KEY_PASTE,

	[0x4C] = MODIFIER(KEYBOARD_MODIFIER_LEFTCTRL), /* HID_KEY_CONTROL_LEFT, */

	[0x4D] = HID_KEY_A,
	[0x4E] = HID_KEY_S,
	[0x4F] = HID_KEY_D,
	[0x50] = HID_KEY_F,
	[0x51] = HID_KEY_G,
	[0x52] = HID_KEY_H,
	[0x53] = HID_KEY_J,
	[0x54] = HID_KEY_K,
	[0x55] = HID_KEY_L,

	[0x56] = HID_KEY_SEMICOLON,
	[0x57] = HID_KEY_APOSTROPHE,
	[0x2A] = HID_KEY_GRAVE,

	[0x5B] = HID_KEY_KEYPAD_4,
	[0x5C] = HID_KEY_KEYPAD_5,
	[0x5D] = HID_KEY_KEYPAD_6,

	[0x5F] = SUN_KEY_FIND,
	[0x61] = SUN_KEY_CUT,

	[0x63] = MODIFIER(KEYBOARD_MODIFIER_LEFTSHIFT), /* HID_KEY_SHIFT_LEFT, */

	[0x64] = HID_KEY_Z,
	[0x65] = HID_KEY_X,
	[0x66] = HID_KEY_C,
	[0x67] = HID_KEY_V,
	[0x68] = HID_KEY_B,
	[0x69] = HID_KEY_N,
	[0x6A] = HID_KEY_M,

	[0x6B] = HID_KEY_COMMA,
	[0x6C] = HID_KEY_PERIOD,
	[0x6D] = HID_KEY_SLASH,
	[0x6E] = MODIFIER(KEYBOARD_MODIFIER_RIGHTSHIFT), /* HID_KEY_SHIFT_RIGHT, */
	[0x6F] = HID_KEY_RETURN, /* line feed? */

	[0x70] = HID_KEY_KEYPAD_1,
	[0x71] = HID_KEY_KEYPAD_2,
	[0x72] = HID_KEY_KEYPAD_3,
	[0x5A] = HID_KEY_KEYPAD_ENTER,

	[0x76] = HID_KEY_HELP,
	[0x77] = HID_KEY_CAPS_LOCK,
	[0x13] = MODIFIER(KEYBOARD_MODIFIER_LEFTALT), /* HID_KEY_ALT_LEFT, */

	[0x78] = MODIFIER(KEYBOARD_MODIFIER_LEFTGUI), /* HID_KEY_GUI_LEFT, */
	[0x79] = HID_KEY_SPACE,
	[0x7A] = MODIFIER(KEYBOARD_MODIFIER_RIGHTGUI), /* HID_KEY_GUI_RIGHT, */

	[0x43] = SUN_KEY_COMPOSE,
	[0x0D] = MODIFIER(KEYBOARD_MODIFIER_RIGHTALT), /* HID_KEY_ALT_RIGHT, */

	[0x5E] = HID_KEY_KEYPAD_0,
	[0x32] = HID_KEY_KEYPAD_DECIMAL,

	/**/
	
	[0x14] = HID_KEY_ARROW_UP,
	[0x1B] = HID_KEY_ARROW_DOWN,
	[0x18] = HID_KEY_ARROW_LEFT,
	[0x1C] = HID_KEY_ARROW_RIGHT,

	[0x2C] = HID_KEY_INSERT,
	[0x34] = HID_KEY_HOME,
	[0x60] = HID_KEY_PAGE_UP,
	[0x4A] = HID_KEY_END,
	[0x7B] = HID_KEY_PAGE_DOWN,

	[0x2D] = HID_KEY_MUTE,
	[0x02] = HID_KEY_VOLUME_DOWN,
	[0x04] = HID_KEY_VOLUME_UP,
	[0x30] = SUN_KEY_POWER
};

uint8_t
key_code_only(uint8_t key_code) {
	return key_code & 0x7F;
}

bool
is_break_code(uint8_t key_code) {
	return key_code >= 0x80;
}

void
sunkbd_task(uart_inst_t *uart) {
	bool did_anything = false;
	
	while (uart_is_readable(uart)) {
		uint8_t byte = uart_getc(uart);

		did_anything = true;
		
		switch(byte) {
		case 0x7F: /* idle */
			hid_kbd_ensure_idle();
			break;

		case 0xFE: /* layout request response */
			uart_getc(uart); /* layout */
			break;

		case 0x7E: /* self test failure */
			uart_getc(uart); /* 0x01 */
			gpio_put(PICO_DEFAULT_LED_PIN, true);
			break;

		case 0xFF: /* self test success */
			uart_getc(uart); /* 0x04 */
			gpio_put(PICO_DEFAULT_LED_PIN, false);
			break;

		default: /* keypress */
		{
			uint16_t key = sun_us[key_code_only(byte)];

			if (is_modifier(key)) {
				if (is_break_code(byte))
					hid_kbd_break_modifier((uint8_t)key);
				else
					hid_kbd_make_modifier((uint8_t)key);
				
				break;
			}
			
			if (!key || key > 0xFF) break;

			if (is_break_code(byte))
				hid_kbd_break((uint8_t)key);
			else
				hid_kbd_make((uint8_t)key);
		}
		}
	}

	if (did_anything) hid_send_report(REPORT_ID_KEYBOARD);
}



int
main() {
 board_init();
	tud_init(0);
	if (board_init_after_tusb) board_init_after_tusb();

	stdio_init_all();
	
	gpio_set_function(16, UART_FUNCSEL_NUM(uart0, 16));
	gpio_set_function(17, UART_FUNCSEL_NUM(uart0, 17));
	gpio_set_outover(16, GPIO_OVERRIDE_INVERT);
	gpio_set_inover(17, GPIO_OVERRIDE_INVERT);

	gpio_init(PICO_DEFAULT_LED_PIN);
	gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
	
	uart_init(uart0, 1200);
	
	for (;;) {
		sunkbd_task(uart0);
		tud_task();
	}
}
