#include <stdlib.h>
typedef long LONG;
typedef unsigned int uint;

struct RECT {
    LONG left;
    LONG top;
    LONG right;
    LONG bottom;
};

struct MapRoomRecord {
    RECT bounds;
    LONG room_type;
};

struct MapData {
    char pad[8];
    LONG room_count;
    MapRoomRecord rooms[1];
};

extern MapData *g_MapData;

void __stdcall FindNearestMapRoomBoundsAtPoint(LONG world_x, LONG world_y, RECT *out_bounds)
{
    MapData *pMVar4;
    MapRoomRecord *pMVar7;
    int iVar10;

    pMVar4 = g_MapData;
    iVar10 = 0;
    out_bounds->bottom = 9999;
    if (0 < pMVar4->room_count) {
        pMVar7 = pMVar4->rooms;
        do {
            if ((world_x >= pMVar7->bounds.left) && (world_x <= pMVar7->bounds.right) &&
                (labs(world_y - pMVar7->bounds.bottom) < labs(world_y - out_bounds->bottom))) {
                *out_bounds = pMVar7->bounds;
            }
            iVar10 = iVar10 + 1;
            pMVar7 = pMVar7 + 1;
        } while (iVar10 < pMVar4->room_count);
    }
}

