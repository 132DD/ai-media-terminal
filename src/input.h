#ifndef INPUT_H
#define INPUT_H

typedef enum {
    EVT_NONE = 0,
    EVT_TOUCH = 1,
    EVT_TEXT_LINE = 2,
    EVT_QUIT = 3
} InputEventType;

typedef struct {
    InputEventType type;
    int x;
    int y;
    char text[256];
} InputEvent;

int input_init(int headless);
void input_cleanup(void);
int input_poll_event(InputEvent *out_ev, int timeout_ms);
int input_is_touch_connected(void);

#endif /* INPUT_H */
