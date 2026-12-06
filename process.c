#include "types.h"
#include "string.h"
#include "memory.h"
#include "process.h"
#include "scheduler.h"
#include "serial.h"

#define IPC_SIZE 1024

struct process_entry process_table[NPROC];
int current_pid;
int process_count;

struct queue_entry ready_queue_head;
struct queue_entry ready_queue_tail;
static struct queue_entry queue_nodes[NPROC];


void queue_init(void)
{
    int i;

    ready_queue_head.pid = -1;
    ready_queue_head.key = 0x7FFFFFFF;
    ready_queue_head.prev = NULL;
    ready_queue_head.next = &ready_queue_tail;

    ready_queue_tail.pid = -1;
    ready_queue_tail.key = -1;
    ready_queue_tail.prev = &ready_queue_head;
    ready_queue_tail.next = NULL;

    for (i = 0; i < NPROC; i++) {
        queue_nodes[i].pid = i;
        queue_nodes[i].key = 0;
        queue_nodes[i].prev = NULL;
        queue_nodes[i].next = NULL;
    }
}

void ready_remove(int pid)
{
    struct queue_entry *node;

    if (pid < 0 || pid >= NPROC)
        return;

    node = &queue_nodes[pid];
    if (node->prev != NULL && node->next != NULL) {
        node->prev->next = node->next;
        node->next->prev = node->prev;
        node->prev = NULL;
        node->next = NULL;
    }
}

void ready_enqueue(int pid, int prio)
{
    struct queue_entry *node;
    struct queue_entry *curr;
    struct queue_entry *prev;

    if (pid < 0 || pid >= NPROC)
        return;

    ready_remove(pid);
    node = &queue_nodes[pid];
    node->key = prio;

    curr = ready_queue_head.next;
    while (curr != &ready_queue_tail && curr->key >= prio) {
        curr = curr->next;
    }

    prev = curr->prev;
    node->next = curr;
    node->prev = prev;
    prev->next = node;
    curr->prev = node;
}

int ready_dequeue(void)
{
    int pid;

    if (ready_is_empty())
        return SYSERR;

    pid = ready_queue_head.next->pid;
    ready_remove(pid);
    return pid;
}

int ready_is_empty(void)
{
    return (ready_queue_head.next == &ready_queue_tail);
}

int ready_first_pid(void)
{
    if (ready_is_empty())
        return SYSERR;
    return ready_queue_head.next->pid;
}

int ready_first_priority(void)
{
    if (ready_is_empty())
        return -1;
    return ready_queue_head.next->key;
}

static int new_pid(void)
{
    static int next_pid = 1;
    int i;

    for (i = 0; i < NPROC; i++) {
        next_pid %= NPROC;
        if (next_pid == NULLPROC) {
            next_pid++;
            continue;
        }
        if (process_table[next_pid].state == PR_STATE_FREE) {
            return next_pid++;
        }
        next_pid++;
    }
    return SYSERR;
}


void process_init(void)
{
    int i;

    queue_init();
    for (i = 0; i < NPROC; i++) {
        process_table[i].pid = i;
        process_table[i].state = PR_STATE_FREE;
        process_table[i].priority = 0;
        process_table[i].base_priority = 0;
        process_table[i].wait_ticks = 0;
        process_table[i].sleep_ticks = 0;
        process_table[i].has_msg = FALSE;
    }

    process_count = 1;
    current_pid = NULLPROC;
    process_table[NULLPROC].pid = NULLPROC;
    process_table[NULLPROC].state = PR_STATE_CURRENT;
    process_table[NULLPROC].priority = 0;
    process_table[NULLPROC].base_priority = 0;
    process_table[NULLPROC].wait_ticks = 0;
    process_table[NULLPROC].sleep_ticks = 0;
    process_table[NULLPROC].parent = NULLPROC;
    process_table[NULLPROC].has_msg = FALSE;
    strcpy(process_table[NULLPROC].name, "null");
}

void userret(void)
{
    kill(getpid());
    for (;;);
}

int create_process(void *func, uint32_t stack_size, uint32_t heap_size, char *name, int priority, char *arg)
{
    uint32_t im = irq_save();
    int pid;
    uint32_t *sp;
    int i;

    if (priority <= 0 || priority > MAXPRIO) {
        irq_restore(im);
        return SYSERR;
    }

    /* the arg string is copied into the process heap, so it must fit */
    if (arg != NULL && strlen(arg) + 1 > heap_size) {
        irq_restore(im);
        return SYSERR;
    }

    pid = new_pid();
    if (pid == SYSERR) {
        irq_restore(im);
        return SYSERR;
    }

    sp = new_stack(stack_size);
    process_count++;

    process_table[pid].pid = pid;
    strcpy(process_table[pid].name, name);
    process_table[pid].priority = priority;
    process_table[pid].base_priority = priority;
    process_table[pid].wait_ticks = 0;
    process_table[pid].sleep_ticks = 0;
    process_table[pid].stkbase = (char *)sp;
    process_table[pid].stack_size = (int)stack_size;
    process_table[pid].ipc_pipe = new_heap(IPC_SIZE);
    process_table[pid].ipc_message_avail = 0;
    process_table[pid].heap = new_heap(heap_size);
    process_table[pid].heap_size = (int)heap_size;
    process_table[pid].parent = current_pid;
    process_table[pid].msg = 0;
    process_table[pid].has_msg = FALSE;

    /* copy the string into the process's own heap (the shell reuses its buffer) */
    if (arg != NULL) {
        strcpy((char *)process_table[pid].heap, arg);
        arg = (char *)process_table[pid].heap;
    }

    *--sp = (uint32_t)arg;        /* argument: func(arg) reads it at 4(%esp) */
    *--sp = (uint32_t)userret;    /* func's return address */
    *--sp = (uint32_t)func;       /* ctxsw's "ret" jumps here */
    *--sp = 0;                    /* ebp */
    *--sp = 0x202;                /* eflags (IF=1) */
    for (i = 0; i < 8; i++)
        *--sp = 0;                /* popal registers */

    process_table[pid].stkptr = (char *)sp;
    process_table[pid].state = PR_STATE_READY;
    ready_enqueue(pid, priority);

    if (scheduler_started && priority > process_table[current_pid].priority) {
        resched();
    }

    irq_restore(im);
    return pid;
}

int ready(int pid)
{
    uint32_t im = irq_save();
    struct process_entry *prptr;

    if (isbadpid(pid)) {
        irq_restore(im);
        return SYSERR;
    }

    prptr = &process_table[pid];
    prptr->state = PR_STATE_READY;
    prptr->wait_ticks = 0;
    ready_enqueue(pid, prptr->priority);
    resched();

    irq_restore(im);
    return OK;
}

int suspend(int pid)
{
    uint32_t im = irq_save();
    struct process_entry *prptr;
    int prio;

    if (isbadpid(pid) || pid == NULLPROC) {
        irq_restore(im);
        return SYSERR;
    }

    prptr = &process_table[pid];
    if (prptr->state != PR_STATE_CURRENT && prptr->state != PR_STATE_READY) {
        irq_restore(im);
        return SYSERR;
    }

    if (prptr->state == PR_STATE_READY) {
        ready_remove(pid);
        prptr->state = PR_STATE_SUSP;
    } else {
        prptr->priority = prptr->base_priority;
        prptr->state = PR_STATE_SUSP;
        resched();
    }

    prio = prptr->priority;
    irq_restore(im);
    return prio;
}

int resume(int pid)
{
    uint32_t im = irq_save();
    struct process_entry *prptr;
    int prio;

    if (isbadpid(pid)) {
        irq_restore(im);
        return SYSERR;
    }

    prptr = &process_table[pid];
    if (prptr->state != PR_STATE_SUSP) {
        irq_restore(im);
        return SYSERR;
    }

    prio = prptr->priority;
    ready(pid);

    irq_restore(im);
    return prio;
}

int kill(int pid)
{
    uint32_t im = irq_save();
    struct process_entry *prptr;

    if (isbadpid(pid) || pid == NULLPROC) {
        irq_restore(im);
        return SYSERR;
    }

    prptr = &process_table[pid];
    process_count--;
//    send(prptr->parent, (uint32_t)pid);

    switch (prptr->state) {
        case PR_STATE_CURRENT:
            prptr->state = PR_STATE_FREE;
            resched();
            break;
        case PR_STATE_READY:
            ready_remove(pid);
            prptr->state = PR_STATE_FREE;
            break;
        default:
            prptr->state = PR_STATE_FREE;
            break;
    }

    irq_restore(im);
    return OK;
}

int getpid(void)
{
    return current_pid;
}

int exit_process(){
    if(getpid()==0) return 1;
    kill(getpid());
    return 0;
}

int getprio(int pid)
{
    uint32_t im = irq_save();
    int prio;

    if (isbadpid(pid)) {
        irq_restore(im);
        return SYSERR;
    }

    prio = process_table[pid].priority;
    irq_restore(im);
    return prio;
}

int chprio(int pid, int newprio)
{
    uint32_t im = irq_save();
    struct process_entry *prptr;
    int oldprio;

    if (isbadpid(pid) || pid == NULLPROC || newprio <= 0 || newprio > MAXPRIO) {
        irq_restore(im);
        return SYSERR;
    }

    prptr = &process_table[pid];
    oldprio = prptr->base_priority;
    prptr->base_priority = newprio;
    prptr->priority = newprio;
    prptr->wait_ticks = 0;

    if (prptr->state == PR_STATE_READY) {
        ready_remove(pid);
        ready_enqueue(pid, newprio);
        resched();
    } else if (prptr->state == PR_STATE_CURRENT) {
        resched();
    }

    irq_restore(im);
    return oldprio;
}

void sleep_ticks(int ticks)
{
    uint32_t im = irq_save();

    if (ticks > 0 && current_pid != NULLPROC) {
        process_table[current_pid].priority = process_table[current_pid].base_priority;
        process_table[current_pid].sleep_ticks = ticks;
        process_table[current_pid].state = PR_STATE_SLEEP;
        resched();
    }

    irq_restore(im);
}

int ipc_send(int pid, void *msg, int len){
    uint32_t im = irq_save();
    int i;

    if (isbadpid(pid) || pid == NULLPROC || len <= 0 || len > IPC_SIZE ||
        process_table[pid].ipc_message_avail) {
        irq_restore(im);
        return SYSERR;
    }

    for (i = 0; i < len; i++)
        ((char *)process_table[pid].ipc_pipe)[i] = ((char *)msg)[i];

    process_table[pid].ipc_message_avail = 1;
    irq_restore(im);
    return OK;
}
int ipc_msg_avail(){
    return process_table[getpid()].ipc_message_avail;
}

void *ipc_receive(void){
    uint32_t im = irq_save();
    struct process_entry *p = &process_table[getpid()];
    void *msg = NULL;

    if (p->ipc_message_avail) {
        msg = p->ipc_pipe;
        p->ipc_message_avail = 0;
    }

    irq_restore(im);
    return msg;
}