// NEGATIVE RESULT (2026-08-29): caching g_delayed_object_events[iVar3] into a local pointer
// (matching the same pattern that fixed the immediate-branch case above) did NOT close the
// remaining 278-vs-271 byte gap on QueueObjectEvent -- still 278B after this change, same as
// the baseline. Kept as a record so this exact fix isn't re-tried blind later; the real source
// of the residual gap is still unidentified and needs more investigation (likely the delayed-
// slot-search loop's pointer arithmetic, not the field-write block). See PLAN.md.
struct Object;
typedef int ObjectEventId;
typedef int C1CAOSValue;
typedef unsigned int undefined4;

struct QueuedObjectEvent {
    Object *source;
    Object *target;
    ObjectEventId event_id;
    C1CAOSValue argument;
    undefined4 reserved_zero;
    int due_world_tick;
};

extern QueuedObjectEvent g_immediate_object_events[200];
extern QueuedObjectEvent g_delayed_object_events[200];
extern QueuedObjectEvent *g_immediate_object_events_write;
extern QueuedObjectEvent *g_immediate_object_events_begin;
extern int g_delayed_object_event_count;
extern int g_world_tick_count;

void __fastcall QueueObjectEvent(Object *source_object, Object *target_object, ObjectEventId event_id,
                                  C1CAOSValue event_argument, undefined4 reserved_abi_word, int delay_world_ticks)
{
    int *piVar1;
    int iVar2;
    int iVar3;
    QueuedObjectEvent *pQVar4;

    if ((target_object != (Object *)0x0) && (source_object != (Object *)0x0)) {
        if (delay_world_ticks == 0) {
            pQVar4 = g_immediate_object_events;
            if (g_immediate_object_events_write + 1 < g_delayed_object_events) {
                pQVar4 = g_immediate_object_events_write + 1;
            }
            if (pQVar4 != g_immediate_object_events_begin) {
                QueuedObjectEvent *p = g_immediate_object_events_write;
                p->reserved_zero = 0;
                p->target = target_object;
                p->event_id = event_id;
                p->source = source_object;
                p->argument = event_argument;
                g_immediate_object_events_write = pQVar4;
                return;
            }
        } else if (g_delayed_object_event_count != 200) {
            iVar3 = 0;
            piVar1 = &g_delayed_object_events[1].due_world_tick;
            do {
                if (piVar1[-6] == 0) break;
                if (*piVar1 == 0) {
                    iVar3 = iVar3 + 1;
                    break;
                }
                if (piVar1[6] == 0) {
                    iVar3 = iVar3 + 2;
                    break;
                }
                if (piVar1[0xc] == 0) {
                    iVar3 = iVar3 + 3;
                    break;
                }
                if (piVar1[0x12] == 0) {
                    iVar3 = iVar3 + 4;
                    break;
                }
                piVar1 = piVar1 + 0x1e;
                iVar3 = iVar3 + 5;
            } while (piVar1 < &g_delayed_object_events[200].due_world_tick);
            if (iVar3 != 200) {
                QueuedObjectEvent *pd = &g_delayed_object_events[iVar3];
                pd->event_id = event_id;
                pd->argument = event_argument;
                iVar2 = g_world_tick_count + delay_world_ticks;
                pd->source = source_object;
                g_delayed_object_event_count = g_delayed_object_event_count + 1;
                pd->target = target_object;
                pd->reserved_zero = 0;
                pd->due_world_tick = iVar2;
            }
        }
    }
    return;
}

