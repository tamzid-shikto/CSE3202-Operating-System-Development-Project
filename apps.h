#include "types.h"
#include "serial.h"
#include "string.h"

void ps();
void echo(char *cmd);
void quantum_app(char *cmd);
void live_counter(char *cmd);
void kill_app(char *cmd);

void memory_stat();

void receiver_bg();
void sender(char *cmd);

void counter_start();
void counter_print();
void counter_exit();