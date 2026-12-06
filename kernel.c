#include "types.h"
#include "serial.h"
#include "scheduler.h"
#include "process.h"
#include "memory.h"
#include "string.h"
#include "apps.h"

#define MAX_INPUT 128

void run_app(void *app, char* name, int priority, char *arg){
    create_process(app, 1024, 1024, name, priority, arg);
}

static void try_exec(char* cmd_string){
    char *cmd = argv(cmd_string, 0);
    
    if(strcmp(cmd, "ps") == 0)                  run_app(&ps, cmd, 100, cmd_string);
    else if(strcmp(cmd, "kill") == 0)           run_app(&kill_app, cmd, 100, cmd_string);
    else if(strcmp(cmd, "echo") == 0)           run_app(&echo, cmd, 100, cmd_string);
    else if(strcmp(cmd, "memory_stat") == 0)    run_app(&memory_stat, cmd, 100, cmd_string);
    else if(strcmp(cmd, "receiver_bg") == 0)    run_app(&receiver_bg, cmd, 100, cmd_string);
    else if(strcmp(cmd, "sender") == 0)         run_app(&sender, cmd, 100, cmd_string);
    else if(strcmp(cmd, "live_counter") == 0)   run_app(&live_counter, cmd, 100, cmd_string);
    else if(strcmp(cmd, "quantum") == 0)        run_app(&quantum_app, cmd, 100, cmd_string);
    else if(strcmp(cmd, "counter_start") == 0)  run_app(&counter_start, cmd, 100, cmd_string);
    else if(strcmp(cmd, "counter_print") == 0)  run_app(&counter_print, cmd, 100, cmd_string);
    else if(strcmp(cmd, "counter_exit") == 0)   run_app(&counter_exit, cmd, 100, cmd_string);

    else serial_puts("Command not found! \n");
}

static void shell_process(void) {
    char input[MAX_INPUT];
    int pos = 0;
    serial_puts("> ");

    while (1) {
        if (!serial_available()) {
            yield();
            continue;
        }

        char c = serial_getc();
        if (c == '\r' || c == '\n') {
            input[pos] = '\0';
            serial_puts("\n");

            if (pos > 0) {
                try_exec(input);
            }

            pos = 0;
            serial_puts("> ");
        }
        else if ((c == '\b' || c == 0x7F) && pos > 0) {
            pos--;
            serial_puts("\b \b");
        }
        else if (c >= 32 && c < 127 && pos < MAX_INPUT - 1) {
            input[pos++] = c;
            serial_putc(c);
        }
    }
}

void kmain(void) {
    serial_init();
    memory_init();
    process_init();

    create_process(&shell_process, 1024 * 16, 1024 * 16, "shell", 25, NULL);
    run_app(&counter_start, "counter_start", 100, NULL);

    scheduler_init();
    yield();

    for (;;) {
        __asm__ volatile ("hlt");
    }
}