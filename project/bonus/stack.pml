#define MAX_DEPTH 2
#define MAX_CALLS 3

byte depth = 0;
byte calls = 0;
byte expected[MAX_DEPTH];
byte return_address[MAX_DEPTH];
bool pending[MAX_DEPTH];
bool bad_index = false;
bool bad_return = false;

active proctype VM()
{
    byte slot;
    byte target;

    do
    :: atomic {
           (depth < MAX_DEPTH && calls < MAX_CALLS);
           slot = depth;
           if
           :: slot < MAX_DEPTH ->
                calls++;
                expected[slot] = calls;
                return_address[slot] = calls;
                pending[slot] = true;
                depth++;
           :: else -> bad_index = true;
           fi;
       }
    :: atomic {
           (depth > 0);
           slot = depth - 1;
           if
           :: slot < MAX_DEPTH ->
                target = return_address[slot];
#ifdef BAD_RETURN
                target++;
#endif
                if
                :: target != expected[slot] -> bad_return = true;
                :: else -> skip;
                fi;
                pending[slot] = false;
                depth--;
           :: else -> bad_index = true;
           fi;
       }
    :: (depth == 0 && calls == MAX_CALLS) -> break;
    od
}

ltl bounded_depth { [] (depth <= MAX_DEPTH) }
ltl valid_frame_index { [] !bad_index }
ltl matching_returns {
    ([] !bad_return) &&
    ([] (pending[0] -> <> !pending[0])) &&
    ([] (pending[1] -> <> !pending[1]))
}
