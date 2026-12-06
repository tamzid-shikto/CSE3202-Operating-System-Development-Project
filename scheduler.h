#ifndef SCHEDULER_H
#define SCHEDULER_H
#include "types.h"

#define QUANTUM       50
#define AGE_INTERVAL  5
#define AGE_INCREMENT 2

#define DEFER_START   1
#define DEFER_STOP    2

struct defer {
    int ndefers;
    int attempt;
};

extern struct defer Defer;
extern int quantum;
extern volatile int preempt;
extern volatile int scheduler_started;

void scheduler_init(void);
void timer_init(void);
void timer_tick(void);
void resched(void);
int  resched_cntl(int defer);
void yield(void);
int  set_quantum(int new_quantum);
int  get_quantum(void);
void age_processes(void);
void ctxsw(char **old_sp, char **new_sp);

static inline uint32_t irq_save(void)
{
    uint32_t flags;
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(flags) : : "memory");
    return flags;
}

static inline void irq_restore(uint32_t flags)
{
    __asm__ volatile ("pushl %0; popfl" : : "r"(flags) : "memory", "cc");
}

#endif