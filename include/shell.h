#ifndef SHELL_H
#define SHELL_H

/* Called once, after interrupts are enabled, to print the first prompt. */
void shell_init(void);

/* Fed one character at a time by the keyboard driver. Owns line editing
 * (buffering + backspace) and dispatches the line to a command when the
 * user hits Enter. */
void shell_handle_char(char c);

#endif
