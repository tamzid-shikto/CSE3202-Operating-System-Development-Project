#include "serial.h"
#include "process.h"
#include "scheduler.h"

struct defer Defer;
int quantum = QUANTUM;
volatile int preempt = QUANTUM;
volatile int scheduler_started = FALSE;
static volatile int age_tick_counter = 0;

void scheduler_init(void)
{
    Defer.ndefers = 0;
    Defer.attempt = FALSE;
    preempt = quantum;
    age_tick_counter = 0;
    scheduler_started = TRUE;
    timer_init();
}

int set_quantum(int new_quantum)
{
    uint32_t im = irq_save();

    if (new_quantum <= 0) {
        irq_restore(im);
        return SYSERR;
    }

    quantum = new_quantum;
    if (preempt > quantum)
        preempt = quantum;

    irq_restore(im);
    return OK;
}

int get_quantum(void)
{
    return quantum;
}

void age_processes(void)
{
    uint32_t im = irq_save();
    struct queue_entry *curr = ready_queue_head.next;
    struct queue_entry *next;

    while (curr != &ready_queue_tail) {
        int pid = curr->pid;
        next = curr->next;

        /* Never age the null process (PID 0) */
        if (pid != NULLPROC && process_table[pid].state == PR_STATE_READY) {
            process_table[pid].wait_ticks++;
            if (process_table[pid].priority < MAXPRIO) {
                process_table[pid].priority += AGE_INCREMENT;
                if (process_table[pid].priority > MAXPRIO)
                    process_table[pid].priority = MAXPRIO;
                ready_remove(pid);
                ready_enqueue(pid, process_table[pid].priority);
            }
        }
        curr = next;
    }

    irq_restore(im);
}

void timer_tick(void)
{
    int woke_any = FALSE;
    int i;

    for (i = 1; i < NPROC; i++) {
        if (process_table[i].state == PR_STATE_SLEEP) {
            if (--process_table[i].sleep_ticks <= 0) {
                process_table[i].sleep_ticks = 0;
                process_table[i].state = PR_STATE_READY;
                process_table[i].wait_ticks = 0;
                ready_enqueue(i, process_table[i].priority);
                woke_any = TRUE;
            }
        }
    }

    if (++age_tick_counter >= AGE_INTERVAL) {
        age_tick_counter = 0;
        age_processes();
    }

    if (--preempt <= 0 || (woke_any && ready_first_priority() > process_table[current_pid].priority)) {
        preempt = quantum;
        resched();
    }
}

int resched_cntl(int defer)
{
    uint32_t im = irq_save();

    switch (defer) {
        case DEFER_START:
            if (Defer.ndefers++ == 0) {
                Defer.attempt = FALSE;
            }
            irq_restore(im);
            return OK;
        case DEFER_STOP:
            if (Defer.ndefers <= 0) {
                irq_restore(im);
                return SYSERR;
            }
            if ((--Defer.ndefers == 0) && Defer.attempt) {
                resched();
            }
            irq_restore(im);
            return OK;
        default:
            irq_restore(im);
            return SYSERR;
    }
}

void resched(void)
{
    uint32_t im = irq_save();
    struct process_entry *ptold;
    struct process_entry *ptnew;
    int old;
    int next;

    if (process_count <= 0) {
        irq_restore(im);
        return;
    }

    if (Defer.ndefers > 0) {
        Defer.attempt = TRUE;
        irq_restore(im);
        return;
    }

    old = current_pid;
    ptold = &process_table[old];

    if (ptold->state == PR_STATE_CURRENT) {
        if (ready_is_empty() || ptold->priority > ready_first_priority()) {
            preempt = quantum;
            irq_restore(im);
            return;
        }
        /* Restore base priority before returning to ready queue */
        if (old != NULLPROC)
            ptold->priority = ptold->base_priority;
        ptold->state = PR_STATE_READY;
        ptold->wait_ticks = 0;
        ready_enqueue(old, ptold->priority);
    }

    next = ready_dequeue();
    if (next == SYSERR) {
        next = NULLPROC;
    }

    ptnew = &process_table[next];
    ptnew->state = PR_STATE_CURRENT;
    ptnew->wait_ticks = 0;
    current_pid = next;
    preempt = quantum;

    if (next != old) {
        ctxsw(&ptold->stkptr, &ptnew->stkptr);
    }

    irq_restore(im);
}

void yield(void)
{
    resched();
}