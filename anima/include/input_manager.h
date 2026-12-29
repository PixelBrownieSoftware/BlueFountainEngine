#pragma once
#ifndef INPUT_MANAGER_H
#define INPUT_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

/*
 * INPUT_MANAGER.H
 * 
 * Input abstraction layer for keyboard, mouse, gamepad, touch.
 * Improves on ManEngine's approach:
 *  - Multi-controller support (up to 4 gamepads)
 *  - Raw button/axis state and edge latches
 *  - Basic multi-touch slots (up to 8 fingers)
 *  - SDL event queue normalized to BEAL event records
 * 
 * Philosophy: Minimize Anima layer.
 * Raw input is captured and exposed; BEAL decides what to do.
 */

typedef enum {
    KEY_UNKNOWN = 0,
    KEY_A, KEY_B, KEY_C, KEY_D, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J,
    KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_S, KEY_T,
    KEY_U, KEY_V, KEY_W, KEY_X, KEY_Y, KEY_Z,
    
    KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9,
    
    KEY_SPACE, KEY_ENTER, KEY_ESCAPE, KEY_BACKSPACE, KEY_TAB,
    KEY_LSHIFT, KEY_RSHIFT, KEY_LCTRL, KEY_RCTRL, KEY_LALT, KEY_RALT,
    
    KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN,
    KEY_HOME, KEY_END, KEY_DELETE,
    KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6,
    KEY_LGUI, KEY_RGUI,
    KEY_PERIOD,
    
    KEY_COUNT
} KeyCode;

typedef enum {
    BUTTON_LEFT,
    BUTTON_MIDDLE,
    BUTTON_RIGHT,
    BUTTON_COUNT
} MouseButton;

typedef enum {
    GAMEPAD_BUTTON_A,
    GAMEPAD_BUTTON_B,
    GAMEPAD_BUTTON_X,
    GAMEPAD_BUTTON_Y,
    GAMEPAD_BUTTON_LB,
    GAMEPAD_BUTTON_RB,
    GAMEPAD_BUTTON_BACK,
    GAMEPAD_BUTTON_START,
    GAMEPAD_BUTTON_LTHUMB,
    GAMEPAD_BUTTON_RTHUMB,
    GAMEPAD_BUTTON_DPAD_UP,
    GAMEPAD_BUTTON_DPAD_DOWN,
    GAMEPAD_BUTTON_DPAD_LEFT,
    GAMEPAD_BUTTON_DPAD_RIGHT,
    GAMEPAD_BUTTON_COUNT
} GamepadButton;

typedef enum {
    GAMEPAD_AXIS_LX,
    GAMEPAD_AXIS_LY,
    GAMEPAD_AXIS_RX,
    GAMEPAD_AXIS_RY,
    GAMEPAD_AXIS_LT,
    GAMEPAD_AXIS_RT,
    GAMEPAD_AXIS_COUNT
} GamepadAxis;

typedef struct {
    int32_t x, y;
    float delta_x, delta_y;
    int32_t wheel_x, wheel_y;
    bool buttons[BUTTON_COUNT];
    bool buttons_previous[BUTTON_COUNT];
    bool buttons_pressed[BUTTON_COUNT];
    bool buttons_released[BUTTON_COUNT];
} MouseState;

typedef struct {
    bool buttons[GAMEPAD_BUTTON_COUNT];
    bool buttons_previous[GAMEPAD_BUTTON_COUNT];
    bool buttons_pressed[GAMEPAD_BUTTON_COUNT];
    bool buttons_released[GAMEPAD_BUTTON_COUNT];
    
    float axes[GAMEPAD_AXIS_COUNT];  // -1.0 to 1.0
    float axes_previous[GAMEPAD_AXIS_COUNT];
    
    bool connected;
} GamepadState;

#define TOUCH_MAX_FINGERS 8

typedef struct {
    bool active;
    uint64_t touch_id;
    uint64_t finger_id;
    int32_t x, y;       // renderer canvas coordinates (same space as mouse)
    float pressure;     // 0.0 to 1.0
} TouchState;

#define INPUT_EVENT_CAPACITY 256

typedef enum {
    INPUT_EVENT_KEY_PRESSED,
    INPUT_EVENT_KEY_RELEASED,
    INPUT_EVENT_TEXT_INPUT,
    INPUT_EVENT_MOUSE_MOVED,
    INPUT_EVENT_MOUSE_BUTTON_PRESSED,
    INPUT_EVENT_MOUSE_BUTTON_RELEASED,
    INPUT_EVENT_MOUSE_WHEEL,
    INPUT_EVENT_WINDOW_RESIZED,
    INPUT_EVENT_WINDOW_EXPOSED,
    INPUT_EVENT_GAMEPAD_CONNECTED,
    INPUT_EVENT_GAMEPAD_DISCONNECTED,
    INPUT_EVENT_GAMEPAD_BUTTON_PRESSED,
    INPUT_EVENT_GAMEPAD_BUTTON_RELEASED,
    INPUT_EVENT_GAMEPAD_AXIS_CHANGED,
    INPUT_EVENT_QUIT,
    INPUT_EVENT_TOUCH_DOWN,
    INPUT_EVENT_TOUCH_MOVED,
    INPUT_EVENT_TOUCH_UP,
    INPUT_EVENT_TOUCH_CANCELED
} InputEventType;

/* Touch event payload: a = finger slot, b = canvas x, c = canvas y. */

typedef struct {
    InputEventType type;
    int32_t a;
    int32_t b;
    int32_t c;
    char text[32];
} InputEvent;

typedef struct {
    bool keys[KEY_COUNT];
    bool keys_previous[KEY_COUNT];
    bool keys_pressed[KEY_COUNT];
    bool keys_released[KEY_COUNT];
    bool keys_repeated[KEY_COUNT];
    char text_input[4096];
    bool text_input_overflow;
    uint64_t text_input_overflow_count;
    
    MouseState mouse;
    GamepadState gamepads[4];  // Up to 4 controllers
    TouchState touches[TOUCH_MAX_FINGERS];
    InputEvent events[INPUT_EVENT_CAPACITY];
    uint32_t event_count;
    bool event_overflowed;
    uint64_t event_overflow_count;
} InputState;

/*
 * Lifecycle
 */
void input_init(InputState* input);
void input_shutdown(InputState* input);

/*
 * Event capture and state queries
 */
void input_update(InputState* input);
/* Poll without waiting; returns true if an input/window event was queued. */
bool input_poll_update(InputState* input);
/* Wait up to timeout_ms for an SDL event, then drain the queue. Returns true
 * when an input/window event was queued. Non-SDL builds return false. */
bool input_wait_update(InputState* input, uint32_t timeout_ms);
uint32_t input_take_events(InputState *input, InputEvent *events,
                           uint32_t capacity);

/*
 * Keyboard Queries
 */
bool input_key_held(InputState* input, KeyCode key);
bool input_key_pressed(InputState* input, KeyCode key);
bool input_key_released(InputState* input, KeyCode key);

/*
 * Mouse Queries
 */
bool input_mouse_button_held(InputState* input, MouseButton btn);
bool input_mouse_button_pressed(InputState* input, MouseButton btn);
bool input_mouse_button_released(InputState* input, MouseButton btn);
int32_t input_mouse_x(InputState* input);
int32_t input_mouse_y(InputState* input);
int32_t input_mouse_delta_x(InputState* input);
int32_t input_mouse_delta_y(InputState* input);
void input_mouse_clear_delta(InputState* input);

/*
 * Gamepad Queries
 */
bool input_gamepad_connected(InputState* input, uint32_t pad_index);
bool input_gamepad_button_held(InputState* input, uint32_t pad_index, GamepadButton btn);
bool input_gamepad_button_pressed(InputState* input, uint32_t pad_index, GamepadButton btn);
bool input_gamepad_button_released(InputState* input, uint32_t pad_index, GamepadButton btn);
float input_gamepad_axis(InputState* input, uint32_t pad_index, GamepadAxis axis);
float input_gamepad_axis_previous(InputState* input, uint32_t pad_index, GamepadAxis axis);

/*
 * Touch Queries (slots are 0..TOUCH_MAX_FINGERS-1; slots are reused)
 */
uint32_t input_touch_count(InputState* input);
bool input_touch_active(InputState* input, uint32_t slot);
int32_t input_touch_x(InputState* input, uint32_t slot);
int32_t input_touch_y(InputState* input, uint32_t slot);
float input_touch_pressure(InputState* input, uint32_t slot);

#endif // INPUT_MANAGER_H
