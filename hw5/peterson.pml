// Два процесса с последовательно согласованной общей памятью.
mtype = { IDLE, DOORWAY, WAITING, CRITICAL };
mtype phase[2] = IDLE;
bool wants[2];
bit turn = 0;

active [2] proctype Worker()
{
    byte self = _pid;
    byte other = 1 - self;
    bit local_work = 0;

    do
    :: local_work = 1 - local_work
    :: atomic {
           wants[self] = true;
           phase[self] = DOORWAY;
       };
       atomic {
#ifdef BROKEN_TURN
           turn = self;
#else
           turn = other;
#endif
           phase[self] = WAITING;
       };
       atomic {
           (!wants[other] || turn == self);
           phase[self] = CRITICAL;
       };
       atomic {
           wants[self] = false;
           phase[self] = IDLE;
       };
    od
}

#include "properties.pml"
