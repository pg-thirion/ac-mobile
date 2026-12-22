// worldocull.cpp: occlusion map and occlusion test

#include "cube.h"

#define NUMRAYBITS 9
#define NUMRAYS (1 << NUMRAYBITS)
#define NUMRAYS4 (NUMRAYS * 4)

float rdist[NUMRAYS];

bool ocull = true;
float odist = 256;

void toggleocull() { ocull = !ocull; }

COMMAND(toggleocull, "");

// Only horizontal position, view angles and the solid cells affect the 2D rays.
static bool raysValid = false;

void invalidateraytable()
{
    raysValid = false;
}

void disableraytable()
{
    invalidateraytable();
    odist = 1e16f;
    loopi(NUMRAYS) rdist[i] = 1e16f;
}

// Find the first ray above an open lower bound or at a closed upper bound.
// Compare the actual angles to preserve edge rounding at the 0/360 degree seam.
static int raybound(float angle, bool upper)
{
    int lo = 0, hi = NUMRAYS4;
    while(lo < hi)
    {
        int mid = (lo+hi)/2;
        float a = mid*PI2/NUMRAYS4;
        if(upper ? a < angle : a <= angle) lo = mid+1;
        else hi = mid;
    }
    return lo;
}

void computeraytable(float vx, float vy, float fov)
{
    static int ndist[NUMRAYS];
    if(!ocull) { disableraytable(); return; }
    odist = fog * 1.5f;

    static float lastX, lastY, lastYaw, lastPitch, lastFov;
    const bool cacheable = !editmode && !m_coop;
    if(cacheable && raysValid && vx == lastX && vy == lastY && camera1->yaw == lastYaw &&
       camera1->pitch == lastPitch && fov == lastFov) return;
    raysValid = cacheable;
    lastX = vx;
    lastY = vy;
    lastYaw = camera1->yaw;
    lastPitch = camera1->pitch;
    lastFov = fov;

    if(OUTBORD(vx, vy) || SOLID(S(int(vx), int(vy))))
    {
        loopi(NUMRAYS) rdist[i] = 2;
        return;
    }

    // Mark the visible arc once instead of testing three angle ranges per ray.
    uchar visible[NUMRAYS4];
    float apitch = (float)fabs(camera1->pitch);
    if(apitch > 45) memset(visible, 1, sizeof(visible));
    else
    {
        memset(visible, 0, sizeof(visible));
        float af = fov/2+max(apitch/1.5f,4.2f);
        float byaw = (camera1->yaw-90+af)/360*PI2;
        float syaw = (camera1->yaw-90-af)/360*PI2;
        for(int wrap = -1; wrap <= 1; ++wrap)
        {
            float start = syaw+wrap*PI2, end = byaw+wrap*PI2;
            if(end <= 0 || start >= PI2) continue;
            int first = raybound(start, false), last = raybound(end, true);
            if(last > first) memset(visible+first, 1, last-first);
        }
    }

    loopj(NUMRAYS4)
    {
        int i = ((j << 2) & (NUMRAYS4 - 1)) | (j >> NUMRAYBITS), k = i / 4;  // interleaved ray calculation
        bool firstquarter = j < NUMRAYS;
        if(visible[i])
        {
            float ray = i*8/(float)NUMRAYS4;
            float dx, dy;
            if(ray>1 && ray<3) { dx = -(ray-2); dy = 1; }
            else if(ray>=3 && ray<5) { dx = -1; dy = -(ray-4); }
            else if(ray>=5 && ray<7) { dx = ray-6; dy = -1; }
            else { dx = 1; dy = ray>4 ? ray-8 : ray; }
            float sx = vx;
            float sy = vy;
            if(!firstquarter)
            {
                int m = min(ndist[k], ndist[(k + 1) & (NUMRAYS - 1)]);
                if(m-- > 3)
                {
                    if(m > 100) m = 100;
                    sx += dx * m; // skip to the nearest already found wall, so the last three quarters only clean out the edges
                    sy += dy * m;
                }
            }
            for(;;)
            {
                sx += dx;
                sy += dy;
                if(SOLID(S(int(sx), int(sy))))    // 90% of time spend in this function is on this line
                {
                    float dist = (float)(fabs(sx-vx)+fabs(sy-vy));
                    if(firstquarter || dist > rdist[k]) rdist[k] = dist;
                    if(firstquarter) ndist[k] = max(iabs(sx-vx), iabs(sy-vy));
                    break;
                }
            }
        }
        else
        {
            rdist[k] = 2;
            ndist[k] = 0;
        }
    }
}

// test occlusion for a cube... one of the most computationally expensive functions in the engine
// as its done for every cube and entity, but its effect is more than worth it!

#ifdef __GNUC__
// GCC seems to have trouble inlining these
#define ca(xv, yv) ({ float x = (xv), y = (yv); x>y ? y/x : 2-x/y; })
#define ma(xv, yv) ({ float x = (xv), y = (yv); x==0 ? (y>0 ? 2 : -2) : y/x; })
#else
static inline float ca(float x, float y) { return x>y ? y/x : 2-x/y; }
static inline float ma(float x, float y) { return x==0 ? (y>0 ? 2 : -2) : y/x; }
#endif

int isoccluded(float vx, float vy, float cx, float cy, float csize)     // v = viewer, c = cube to test
{
    // ABC
    // D E
    // FGH

    // - check middle cube? BG

    // find highest and lowest angle in the occlusion map that this cube spans, based on its most left and right
    // points on the border from the viewer pov... I see no easier way to do this than this silly code below

    float xdist = 0, ydist = 0, h = 0, l = 0;
    if(cx<=vx)              // ABDFG
    {
        if(cx+csize<vx)     // ADF
        {
            if((xdist = vx-(cx+csize)) > odist) return 2;
            if(cy<=vy)      // AD
            {
                if(cy+csize<vy) { if((ydist = vy-(cy+csize)) > odist) return 2; h = ca(-(cx-vx), ydist)+4; l = ca(xdist, -(cy-vy))+4; }        // A
                else            {                                               h = ma(xdist, -(cy+csize-vy))+4; l = ma(xdist, -(cy-vy))+4; }  // D
            }
            else                { if((ydist = cy-vy) > odist) return 2;         h = ca(cy+csize-vy, xdist)+2; l = ca(ydist, -(cx-vx))+2; }     // F
        }
        else                // BG
        {
            if(cy<=vy)
            {
                if(cy+csize<vy) { if((ydist = vy-(cy+csize)) > odist) return 2; h = ma(ydist, cx-vx)+6; l = ma(ydist, cx+csize-vx)+6; }        // B
                else return 0;
            }
            else                { if((ydist = cy-vy) > odist) return 2;         h = ma(ydist, -(cx+csize-vx))+2; l = ma(ydist, -(cx-vx))+2; }  // G
        }
    }
    else                    // CEH
    {
        if((xdist = cx-vx) > odist) return 2;
        if(cy<=vy)          // CE
        {
            if(cy+csize<vy) { if((ydist = vy-(cy+csize)) > odist) return 2;     h = ca(-(cy-vy), xdist)+6; l = ca(ydist, cx+csize-vx)+6; }     // C
            else            {                                                   h = ma(xdist, cy-vy); l = ma(xdist, cy+csize-vy); }            // E
        }
        else                { if((ydist = cy-vy) > odist) return 2;             h = ca(cx+csize-vx, ydist); l = ca(xdist, cy+csize-vy); }      // H
    }

    float dist = xdist+ydist-1; // 1 needed?
    int si = int(h*(NUMRAYS/8))+NUMRAYS;     // get indexes into occlusion map from angles
    int ei = int(l*(NUMRAYS/8))+NUMRAYS+1;
    if(ei<=si) ei += NUMRAYS;

    for(int i = si; i<=ei; i++)
    {
        if(dist<rdist[i&(NUMRAYS-1)]) return 0;     // if any value in this segment of the occlusion map is further away then cube is not occluded
    }

    return 1;                                       // cube is entirely occluded
}

