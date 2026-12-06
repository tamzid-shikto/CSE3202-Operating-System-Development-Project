#include "types.h"
#include "memory.h"
#include "scheduler.h"

#define MEM_END 0x04000000u
#define MAX_BLOCKS 64

extern char __kernel_end;

struct mem_block {
    uint32_t start;
    uint32_t size;
};

static uint32_t heap_free_addr;
static uint32_t stack_free_addr;
static struct mem_block heap_free[MAX_BLOCKS];
static struct mem_block stack_free[MAX_BLOCKS];
static int heap_free_count;
static int stack_free_count;

static uint32_t align8(uint32_t size)
{
    return (size + 7) & ~7u;
}

static void remove_block(struct mem_block *list, int *count, int idx)
{
    int i;
    for (i = idx; i < *count - 1; i++) {
        list[i] = list[i + 1];
    }
    (*count)--;
}

static void add_free_block(struct mem_block *list, int *count, uint32_t start, uint32_t size)
{
    int i;

    for (i = 0; i < *count; i++) {
        if (list[i].start > start) {
            break;
        }
    }

    if (i > 0 && list[i - 1].start + list[i - 1].size == start) {
        list[i - 1].size += size;
        if (i < *count && list[i - 1].start + list[i - 1].size == list[i].start) {
            list[i - 1].size += list[i].size;
            remove_block(list, count, i);
        }
        return;
    }

    if (i < *count && start + size == list[i].start) {
        list[i].start = start;
        list[i].size += size;
        return;
    }

    if (*count < MAX_BLOCKS) {
        int j;
        for (j = *count; j > i; j--) {
            list[j] = list[j - 1];
        }
        list[i].start = start;
        list[i].size = size;
        (*count)++;
    }
}

static uint32_t find_best_fit(struct mem_block *list, int *count, uint32_t size)
{
    int i;
    int best = -1;
    uint32_t addr;

    for (i = 0; i < *count; i++) {
        if (list[i].size >= size) {
            if (best == -1 || list[i].size < list[best].size) {
                best = i;
            }
        }
    }

    if (best == -1) {
        return 0;
    }

    addr = list[best].start;
    if (list[best].size > size) {
        list[best].start += size;
        list[best].size -= size;
    } else {
        remove_block(list, count, best);
    }

    return addr;
}

void memory_init(void)
{
    heap_free_addr = align8((uint32_t)&__kernel_end);
    stack_free_addr = MEM_END;
    heap_free_count = 0;
    stack_free_count = 0;
}

void *new_heap(uint32_t size)
{
    uint32_t im = irq_save();
    uint32_t addr;

    if (size == 0) {
        irq_restore(im);
        return NULL;
    }

    size = align8(size);
    addr = find_best_fit(heap_free, &heap_free_count, size);
    if (addr != 0) {
        irq_restore(im);
        return (void *)addr;
    }

    if (heap_free_addr + size > stack_free_addr) {
        irq_restore(im);
        return NULL;
    }

    addr = heap_free_addr;
    heap_free_addr += size;

    irq_restore(im);
    return (void *)addr;
}

void *new_stack(uint32_t size)
{
    uint32_t im = irq_save();
    uint32_t addr;

    if (size == 0) {
        irq_restore(im);
        return NULL;
    }

    size = align8(size);
    addr = find_best_fit(stack_free, &stack_free_count, size);
    if (addr != 0) {
        irq_restore(im);
        return (void *)(addr + size - 4);
    }

    if (stack_free_addr < size || stack_free_addr - size < heap_free_addr) {
        irq_restore(im);
        return NULL;
    }

    stack_free_addr -= size;
    addr = stack_free_addr;

    irq_restore(im);
    return (void *)(addr + size - 4);
}

void free_heap(void *startAddress, void *endAddress)
{
    uint32_t im = irq_save();
    uint32_t start = (uint32_t)startAddress;
    uint32_t end = align8((uint32_t)endAddress);

    if (start == 0 || end <= start) {
        irq_restore(im);
        return;
    }

    add_free_block(heap_free, &heap_free_count, start, end - start);

    if (heap_free_count > 0 &&
        heap_free[heap_free_count - 1].start + heap_free[heap_free_count - 1].size == heap_free_addr) {
        heap_free_addr = heap_free[heap_free_count - 1].start;
        heap_free_count--;
    }

    irq_restore(im);
}

void free_stack(void *startAddress, void *endAddress)
{
    uint32_t im = irq_save();
    uint32_t start = (uint32_t)startAddress;
    uint32_t end = (uint32_t)endAddress;

    if (start == 0 || end <= start) {
        irq_restore(im);
        return;
    }

    add_free_block(stack_free, &stack_free_count, start, align8(end - start));

    if (stack_free_count > 0 && stack_free[0].start == stack_free_addr) {
        stack_free_addr += stack_free[0].size;
        remove_block(stack_free, &stack_free_count, 0);
    }

    irq_restore(im);
}

void *memory_alloc(int size)
{
    if (size <= 0) {
        return NULL;
    }
    return new_heap((uint32_t)size);
}

void *memory_free(void *startAddress, int size)
{
    if (startAddress == NULL || size <= 0) {
        return NULL;
    }
    free_heap(startAddress, (void *)((uint32_t)startAddress + (uint32_t)size));
    return startAddress;
}


int get_total_memory(void)
{
    return (int)(MEM_END - align8((uint32_t)&__kernel_end));
}

int get_free_memory(void)
{
    uint32_t im = irq_save();
    uint32_t free_bytes;
    int i;

    free_bytes = stack_free_addr - heap_free_addr;

    for (i = 0; i < heap_free_count; i++) {
        free_bytes += heap_free[i].size;
    }
    for (i = 0; i < stack_free_count; i++) {
        free_bytes += stack_free[i].size;
    }

    irq_restore(im);
    return (int)free_bytes;
}

int get_allocated_memory(void)
{
    return get_total_memory() - get_free_memory();
}