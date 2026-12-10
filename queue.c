/* queue.c - circular FIFO queue holding vehicle arrival times */
#include "traffic.h"
#include <string.h>

const char *DIR_NAME[NUM_DIR] = { "North", "South", "East", "West" };

void lane_init(Lane *l) { memset(l, 0, sizeof *l); }

int lane_size(const Lane *l) { return l->size; }

int lane_enqueue(Lane *l, int now)
{
    if (l->size == MAX_Q) return 0;
    l->arrival_time[(l->front + l->size) % MAX_Q] = now;
    l->size++;
    return 1;
}

int lane_dequeue(Lane *l, int now)
{
    if (l->size == 0) return -1;
    int wait = now - l->arrival_time[l->front];
    l->front = (l->front + 1) % MAX_Q;
    l->size--;
    l->served++;
    l->total_wait  += wait;
    l->sum_sq_wait += (double)wait * wait;
    if (wait > l->max_wait) l->max_wait = wait;
    return wait;
}

int lane_arrival_at(const Lane *l, int index)
{
    return l->arrival_time[(l->front + index) % MAX_Q];
}
