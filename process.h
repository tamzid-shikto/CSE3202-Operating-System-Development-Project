#ifndef PROCESS_H
#define PROCESS_H
#include "types.h"

#define NPROC 8

#define NULLPROC 0
#define INITPRIO 20
#define MAXPRIO  100

#define PR_STATE_FREE    0
#define PR_STATE_CURRENT 1
#define PR_STATE_READY   2
#define PR_STATE_RECV    3
#define PR_STATE_SLEEP   4
#define PR_STATE_SUSP    5
#define PR_STATE_WAIT    6

#define isbadpid(x) (((x) < 0) || ((x) >= NPROC) || (process_table[(x)].state == PR_STATE_FREE))

struct process_entry {
    int pid;
    int state;
    int priority;
    int base_priority;
    int wait_ticks;
    int sleep_ticks;

    char name[32];
    char *stkptr;
    char *stkbase;
    void *heap;
    void *ipc_pipe;
    int ipc_message_avail;
    int heap_size;
    int stack_size;

    int parent;
    uint32_t msg;
    int has_msg;
};

struct queue_entry {
    int pid;
    int key;
    struct queue_entry *next;
    struct queue_entry *prev;
};

extern struct queue_entry ready_queue_head;
extern struct queue_entry ready_queue_tail;

extern struct process_entry process_table[NPROC];
extern int process_count;
extern int current_pid;
extern volatile int ipc_send_pending;
extern volatile int dummies_stopped;

void ready_enqueue(int pid, int prio);
int  ready_dequeue(void);
void ready_remove(int pid);
int  ready_is_empty(void);
int  ready_first_pid(void);
int  ready_first_priority(void);

void process_init(void);
int create_process(void *func, uint32_t stack_size, uint32_t heap_size, char *name, int priority, char *arg);
int  kill(int pid);
int  exit_process();
int  ready(int pid);
int  suspend(int pid);
int  resume(int pid);
int  getpid(void);
int  getprio(int pid);
int  chprio(int pid, int newprio);
void sleep_ticks(int ticks);
void stop_dummies(void);
void resume_dummies(void);
void userret(void);

int ipc_send(int pid, void *msg, int len);
int ipc_msg_avail();
void *ipc_receive(void);

#endif