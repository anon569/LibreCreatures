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

QueuedObjectEvent g_immediate_object_events[200];
QueuedObjectEvent g_delayed_object_events[200];
QueuedObjectEvent *g_immediate_object_events_write = g_immediate_object_events;
QueuedObjectEvent *g_immediate_object_events_begin = g_immediate_object_events;
int g_delayed_object_event_count = 0;
int g_world_tick_count = 0;

extern "C" void __fastcall QueueObjectEvent(Object *source_object, Object *target_object, ObjectEventId event_id,
                                             C1CAOSValue event_argument, undefined4 reserved_abi_word, int delay_world_ticks);

extern "C" unsigned int __security_cookie = 0x2b992ddfa1141990u & 0xffffffffu;
extern "C" void __fastcall __security_check_cookie(unsigned int) {}

// Two call sites with different arguments -- gives LTCG something real to reason about
// (a function called from exactly one place can get inlined/specialized away entirely,
// which would defeat the purpose of this test).
extern "C" int __stdcall WinMainCRTStartup()
{
    Object *a = (Object *)0x1000;
    Object *b = (Object *)0x2000;
    QueueObjectEvent(a, b, 5, 7, 0, 0);
    QueueObjectEvent(b, a, 9, 11, 0, 30);
    return 0;
}
