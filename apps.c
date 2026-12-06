#include "types.h"
#include "serial.h"
#include "scheduler.h"
#include "process.h"
#include "memory.h"
#include "string.h"
#include "apps.h"
#include "utils.h"

void echo(char *cmd){
    char *arg = argv(cmd, 1);
    serial_puts(arg);
    serial_puts("\n");
    exit_process();
}
void kill_app(char *cmd){
    int pid = parseint(argv(cmd, 1));
    kill(pid);
    exit_process();
}

void ps(){
    serial_puts("Process List \n");
    for (int i = 0; i < NPROC; i++) {
        if (process_table[i].state != PR_STATE_FREE) {
            if (i >= 10) serial_putc('0' + i / 10);
            serial_putc('0' + i % 10);
            serial_puts("  ");
            serial_puts(process_table[i].name);
            serial_puts("\n");
        }
    }

    exit_process();
}


volatile int count = 0;
volatile int counter_pid = 0;
void counter_start(){
    count = 0;
    counter_pid = getpid();
    while(1){
        count++;
        for(int i=0; i<50000; i++);
    }
}
void counter_print(){
    serial_puts("Count: ");
    serial_puts(str(count));
    serial_puts("\n");
    exit_process();
}
void counter_exit(){
    kill(counter_pid);
    exit_process();
}

void quantum_app(char *cmd){
    char *mode = argv(cmd, 1);
    if(strcmp(mode, "status")==0) {
        serial_puts("Current time Quantum: ");
        int q = get_quantum();
        serial_puts(str(q));
        // serial_puts("   ----   Time equivalent: ")
        serial_puts("\n");
    }
    if(strcmp(mode, "change")==0) {
        int value = parseint(argv(cmd, 2));
        set_quantum(value);
        int q = get_quantum();
        serial_puts("Changed time Quantum to:");
        serial_puts(str(q));
        serial_puts("\n");
    }
}

void live_counter(char *cmd){
    int value = parseint(argv(cmd, 1));
    while(value >= 0){
        serial_puts(str(value));
        serial_puts("\n");
        value--;
        for(volatile int i=0; i<10000000; i++);
    }
    exit_process();
}

int receiver_pid = 0;
void receiver_bg(){
    receiver_pid = getpid();
    while(1){
        if(ipc_msg_avail()){
            char *msg = (char *)(ipc_receive());
            serial_puts("IPC MSG RECEIVE: ");
            serial_puts(msg);
        }
    }
}

void sender(char *cmd){
    char *msg = argv(cmd, 1);
    ipc_send(receiver_pid, msg, strlen(msg)+1);
}

void memory_stat(){
    serial_puts("== Memory status == \n");
    serial_puts("# Free: ");
    serial_puts(str(get_free_memory()/1024));
    serial_puts(" KiB\n");
    serial_puts("# Used: ");
    serial_puts(str(get_allocated_memory()/1024));
    serial_puts(" KiB\n");
    serial_puts("# Total: ");
    serial_puts(str(get_total_memory()/1024));
    serial_puts(" KiB\n");

    exit_process();
}