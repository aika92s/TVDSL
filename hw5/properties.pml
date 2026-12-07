#define C0 (phase[0] == CRITICAL)
#define C1 (phase[1] == CRITICAL)
#define W0 (phase[0] == WAITING)
#define W1 (phase[1] == WAITING)
#define R0 (phase[0] == DOORWAY || W0)
#define R1 (phase[1] == DOORWAY || W1)

// S1. В критической секции одновременно может быть только один процесс.
ltl mutual_exclusion { [] !(C0 && C1) }

// S2. Процесс в критической секции держит свой флаг запроса поднятым.
ltl intent_held { [] ((C0 -> wants[0]) && (C1 -> wants[1])) }

// S3. Ожидающий процесс уступает приоритет тому, кто уже в критической секции.
ltl waiting_yields { [] (((C0 && W1) -> (turn == 0)) && ((C1 && W0) -> (turn == 1))) }

// L1/L2. Каждый запрос в итоге приводит к входу соответствующего процесса.
ltl response_p0 { [] (R0 -> <> C0) }
ltl response_p1 { [] (R1 -> <> C1) }
