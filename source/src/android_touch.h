// Use the same inset rectangle for the HUD, icons and inverse touch coordinates.
static int safeX, safeY;
static void updateTouchInsets()
{
    const char *x = SDL_getenv("AC_SAFE_X"), *y = SDL_getenv("AC_SAFE_Y");
    float margin = max(0.05f, max(x ? atoi(x)/float(max(screenw,1)) : 0.0f,
                                   y ? atoi(y)/float(max(screenh,1)) : 0.0f));
    margin = min(margin, 0.20f);
    safeX = int(screenw*margin);
    safeY = int(screenh*margin);
}

void androidSafeViewport()
{
    if(!safeX) updateTouchInsets();
    glViewport(safeX, safeY, screenw-2*safeX, screenh-2*safeY);
}

struct TouchButton
{
    int x, y, radius, key;
    int centre() const { return x < 0 ? VIRTW + x : x; }
};

// Negative x anchors to the right edge of the safe area.
enum { TOUCH_MOVE = -100, TOUCH_LOOK, TOUCH_MENU };
static const TouchButton defaultButtons[] = {
    {130, 125, 83, SDLK_ESCAPE}, {390, 125, 83, SDLK_TAB},
    {650, 125, 83, SDLK_b}, {910, 125, 83, SDLK_t},
    {300, 660, 119, SDL_AC_BUTTON_LEFT}, {915, 1225, 99, SDLK_g},
    {-153, 736, 109, SDL_AC_BUTTON_RIGHT}, {-403, 1070, 157, SDL_AC_BUTTON_LEFT},
    {-153, 1330, 106, SDLK_SPACE}, {-465, 1505, 108, SDLK_LSHIFT},
    {-815, 1505, 110, SDLK_r}, {-1165, 1505, 99, SDL_AC_BUTTON_WHEELDOWN},
    {495, 1180, 287, TOUCH_MOVE}
};
VARP(mobilehitmarker,0,1,1);
VARP(touchspeed, 25, 100, 250);
VARP(touchscope, 25, 100, 250);
VARP(touchopacity, 20, 100, 100);
VARP(touchvibrate, 0, 0, 1);

static TouchButton playButtons[sizeof(defaultButtons)/sizeof(*defaultButtons)];
static const int buttonCount = sizeof(playButtons)/sizeof(*playButtons);
static const int stickIndex = buttonCount-1;
static int layoutWidth, hudSelected = -1;
static bool editingHud, dragging;
static SDL_FingerID dragId;
static int grabX, grabY;

static void constrainButton(TouchButton &b)
{
    int pad = b.radius+42;
    b.x = clamp(b.centre(), pad, VIRTW-pad);
    b.y = clamp(b.y, pad, VIRTH-pad);
}

static void loadLayout(bool reset = false)
{
    if(!reset && layoutWidth == VIRTW) return;
    layoutWidth = VIRTW;
    memcpy(playButtons, defaultButtons, sizeof(playButtons));
    FILE *f = reset ? NULL : fopen("touch-layout.cfg","r");
    loopi(buttonCount)
    {
        TouchButton &b = playButtons[i];
        int x, y, r;
        if(f && fscanf(f, "%d %d %d", &x, &y, &r)==3 && x>=0 && x<=10000 && y>=0 && y<=VIRTH && r>=65 && r<=380)
        {
            b.x = (x*VIRTW+5000)/10000;
            b.y = y;
            b.radius = r;
        }
        constrainButton(b);
    }
    if(f) fclose(f);
}

static void editmobilehud()
{
    closemenu(NULL);
    loadLayout();
    editingHud = true;
    hudSelected = -1;
    dragging = false;
}
COMMAND(editmobilehud, "");

static void finishEditor(bool save)
{
    if(save)
    {
        FILE *f = fopen("touch-layout.tmp","w");
        if(!f) { conoutf("Cannot save controls"); return; }
        for(auto &b : playButtons) fprintf(f,"%d %d %d\n",(b.x*10000+VIRTW/2)/VIRTW,b.y,b.radius);
        bool failed = ferror(f);
        if(fclose(f) || failed || rename("touch-layout.tmp","touch-layout.cfg"))
        { conoutf("Cannot save controls"); return; }
    }
    layoutWidth = 0;
    editingHud = dragging = false;
    showmenu("Mobile");
}

static void editTouch(const SDL_TouchFingerEvent &f, int x, int y)
{
    if(f.type == SDL_FINGERDOWN && !dragging)
    {
        if(y >= 224 && y <= 397 && abs(x-VIRTW/2)<700)
        {
            int action = (x-VIRTW/2+700)/280;
            if(action==0) finishEditor(false);
            else if(action==1) { loadLayout(true); hudSelected = -1; }
            else if(action==4) finishEditor(true);
            else if(hudSelected>=0)
            {
                TouchButton &b = playButtons[hudSelected];
                b.radius = clamp(b.radius+(action==2 ? -15 : 15), hudSelected==stickIndex ? 150 : 65, hudSelected==stickIndex ? 380 : 220);
                constrainButton(b);
            }
            return;
        }
        hudSelected = -1;
        int nearest = 0x7fffffff;
        loopi(buttonCount)
        {
            TouchButton &b = playButtons[i];
            int dx=x-b.x, dy=y-b.y, d=dx*dx+dy*dy, r=b.radius+42;
            if(d<=r*r && d<nearest) { nearest=d; hudSelected=i; grabX=dx; grabY=dy; }
        }
        dragId = f.fingerId;
        dragging = hudSelected>=0;
    }
    else if(dragging && dragId==f.fingerId)
    {
        TouchButton &b = playButtons[hudSelected];
        b.x = max(0,x-grabX);
        b.y = y-grabY;
        constrainButton(b);
        if(f.type==SDL_FINGERUP)
        {
            dragging=false;
            if(b.y < 397+b.radius && b.y+b.radius > 224 && abs(b.x-VIRTW/2)<700+b.radius) b.y = 439+b.radius;
        }
    }
}


static void vibrateTouch()
{
    if(!touchvibrate) return;
    static SDL_Haptic *motor = NULL;
    if(!motor)
    {
        if(SDL_WasInit(SDL_INIT_HAPTIC) || SDL_InitSubSystem(SDL_INIT_HAPTIC)==0)
            for(int i=0; i<SDL_NumHaptics(); ++i)
            {
                const char *name=SDL_HapticName(i);
                if(!name || strcmp(name,"VIBRATOR_SERVICE")) continue;
                motor=SDL_HapticOpen(i);
                if(motor && SDL_HapticRumbleInit(motor)<0) { SDL_HapticClose(motor); motor=NULL; }
                break;
            }
        if(!motor) { touchvibrate=0; conoutf("Vibration unavailable"); return; }
    }
    SDL_HapticRumblePlay(motor,0.45f,24);
}

extern void selectweapon(weapon *w);
static Uint32 wheelDown, pendingSwitch;
static int wheelChoice=-1, wheelX, wheelY;
static bool wheelHeld;
static void cancelWheel()
{
    pendingSwitch = 0;
    wheelHeld = false;
    wheelChoice = -1;
}

static void moveWheel(int x, int y)
{
    int dx=x-wheelX, dy=y-wheelY;
    wheelChoice = max(abs(dx),abs(dy))<115 ? -1 : abs(dx)>abs(dy) ? (dx>0 ? 1 : 3) : (dy>0 ? 2 : 0);
}

static void releaseWheel()
{
    if(player1->state!=CS_ALIVE) { cancelWheel(); return; }
    if(wheelChoice>=0)
    {
        weapon *weapons[] = {player1->primweap,player1->weapons[GUN_PISTOL],player1->weapons[GUN_KNIFE],player1->weapons[GUN_GRENADE]};
        selectweapon(weapons[wheelChoice]);
        pendingSwitch=0;
    }
    else if(SDL_GetTicks()-wheelDown<240)
    {
        if(pendingSwitch)
        {
            weapon *prev=player1->prevweaponsel;
            if(!prev || prev==player1->weaponsel) prev=player1->weaponsel==player1->primweap ? player1->weapons[GUN_PISTOL] : player1->primweap;
            selectweapon(prev);
            pendingSwitch=0;
        }
        else pendingSwitch=SDL_GetTicks();
    }
    wheelHeld=false;
    wheelChoice=-1;
}

static const TouchButton menuButtons[] = {
    {160, 750, 96, SDLK_UP}, {160, 1090, 96, SDLK_DOWN},
    {160, 1430, 96, SDLK_LEFT}, {-160, 1430, 96, SDLK_RIGHT},
    {-160, 1090, 113, SDLK_RETURN}, {-160, 750, 96, SDLK_ESCAPE}
};
static const TouchButton *touchButtons(int &count)
{
    extern bool androidMenuActive();
    loadLayout();
    bool menu = !editingHud && (androidMenuActive() || getcurcommand(NULL));
    count = menu ? sizeof(menuButtons)/sizeof(*menuButtons) : stickIndex;
    return menu ? menuButtons : playButtons;
}

VARP(touchgyro,0,0,200);
VARP(touchaccel,0,0,100);
VARP(touchrun,0,0,1);
static bool runLocked, touchFocused=true;
static void moveStick(int x, int y);
static void updateGyro(bool active)
{
    static SDL_Sensor *sensor = NULL;
    static bool attempted = false;
    static float dx=0, dy=0;
    if(!touchgyro || !active)
    {
        if(sensor) SDL_SensorClose(sensor);
        sensor=NULL;
        attempted=false;
        dx=dy=0;
        return;
    }
    if(!attempted)
    {
        attempted=true;
        if(SDL_WasInit(SDL_INIT_SENSOR) || SDL_InitSubSystem(SDL_INIT_SENSOR)==0)
            for(int i=0; i<SDL_NumSensors() && !sensor; ++i)
                if(SDL_SensorGetDeviceType(i)==SDL_SENSOR_GYRO) sensor=SDL_SensorOpen(i);
        if(!sensor) { conoutf("Gyroscope unavailable"); touchgyro=0; }
        return;
    }
    float rate[3];
    if(!sensor || SDL_SensorGetData(sensor,rate,3)<0) return;
    float scale = min(curtime,50)*0.0063f*touchgyro;
    if(SDL_GetDisplayOrientation(0)==SDL_ORIENTATION_LANDSCAPE_FLIPPED) scale = -scale;
    if(fabsf(rate[0])>0.015f) dx += rate[0]*scale;
    if(fabsf(rate[1])>0.015f) dy -= rate[1]*scale;
    if(int(dx)||int(dy)) { mousemove(int(dx),int(dy)); dx-=int(dx); dy-=int(dy); }
}

static bool newFire, releaseFire;

// A press and release can arrive together before the next simulation tick.
static void finishTouchFrame()
{
    if(releaseFire) keypress(SDL_AC_BUTTON_LEFT, 0, false);
    newFire = releaseFire = false;
    extern bool androidMenuActive();
    bool active=touchFocused && !editingHud && !androidMenuActive() && !getcurcommand(NULL) && player1->state==CS_ALIVE;
    updateGyro(active);
    if(!active)
    {
        cancelWheel();
        if(runLocked) { runLocked=false; moveStick(0,0); }
    }
    if(!wheelHeld && pendingSwitch && SDL_GetTicks()-pendingSwitch>=240)
    {
        pendingSwitch=0;
        keypress(SDL_AC_BUTTON_WHEELDOWN,0,true);
        keypress(SDL_AC_BUTTON_WHEELDOWN,0,false);
    }
}
struct TouchPoint { SDL_FingerID id; int key, x, y; float fx, fy; };
static TouchPoint touches[10];
static int stickX, stickY;

static void moveStick(int x, int y)
{
    static bool held[4];
    const int keys[] = { SDLK_a, SDLK_d, SDLK_w, SDLK_s };
    int tx = max(45, abs(y)/2), ty = max(45, abs(x)/2);
    bool next[] = { x < -tx, x > tx, y < -ty, y > ty };
    loopi(4) if(held[i] != next[i])
    {
        held[i] = next[i];
        keypress(keys[i], 0, next[i]);
    }
    float scale = playButtons[stickIndex].radius*0.575f/max(playButtons[stickIndex].radius*0.575f, hypotf(x,y));
    stickX = int(x*scale);
    stickY = int(y*scale);
}

static void endTouch(TouchPoint &p)
{
    if(p.key == SDL_AC_BUTTON_WHEELDOWN) wheelHeld=false;
    else if(p.key == TOUCH_MOVE) moveStick(0, 0);
    else if(p.key == SDL_AC_BUTTON_LEFT && newFire) releaseFire = true;
    else if(p.key && p.key != TOUCH_LOOK && p.key != TOUCH_MENU) keypress(p.key, 0, false);
    p.key = 0;
}

static bool androidTouch(const SDL_Event &event)
{
    if(event.type == SDL_WINDOWEVENT)
    {
        if(event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
        {
            touchFocused=false;
            cancelWheel();
            dragging=false;
            if(runLocked) { runLocked=false; moveStick(0,0); }
            for(auto &p : touches) endTouch(p);
        }
        if(event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) touchFocused=true;
        if(event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)
            safeX = 0;
    }
    if((event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && event.key.keysym.sym == SDLK_AC_BACK)
    {
        if(editingHud) { if(event.type==SDL_KEYUP) finishEditor(false); return true; }
        if(!event.key.repeat) keypress(SDLK_ESCAPE, 0, event.type == SDL_KEYDOWN);
        return true;
    }
    if(event.type != SDL_FINGERDOWN && event.type != SDL_FINGERMOTION && event.type != SDL_FINGERUP) return false;
    if(!safeX) updateTouchInsets();
    const SDL_TouchFingerEvent &f = event.tfinger;
    int x = int((f.x*screenw-safeX)*VIRTW/(screenw-2*safeX));
    int y = int((f.y*screenh-safeY)*VIRTH/(screenh-2*safeY));
    if(editingHud) { editTouch(f,x,y); return true; }
    if(event.type == SDL_FINGERDOWN)
    {
        int n, key = 0;
        const TouchButton *buttons = touchButtons(n);
        loopi(n)
        {
            const TouchButton &b = buttons[i];
            int dx = x-b.centre(), dy = y-b.y, r = b.radius+42;
            if(dx*dx + dy*dy <= r*r) { key = b.key; break; }
        }
        if(!key && buttons == menuButtons)
        {
            if(getcurcommand(NULL)) return true;
            key = TOUCH_MENU;
        }
        if(!key)
        {
            const TouchButton &stick=playButtons[stickIndex];
            bool onStick = hypotf(x-stick.x,y-stick.y)<=stick.radius+42;
            key = onStick || (y>600 && (stick.x<VIRTW/2 ? x<VIRTW*2/5 : x>VIRTW*3/5)) ? TOUCH_MOVE : TOUCH_LOOK;
        }
        for(auto &p : touches) if(p.key == key) return true;
        for(auto &p : touches) if(!p.key)
        {
            p = {f.fingerId, key, x, y, 0, 0};
            if(key==TOUCH_MOVE && runLocked) { runLocked=false; moveStick(0,0); }
            if(key!=TOUCH_LOOK && key!=TOUCH_MOVE && key!=TOUCH_MENU) vibrateTouch();
            if(key==SDL_AC_BUTTON_WHEELDOWN)
            {
                wheelX=x; wheelY=y; wheelHeld=true; wheelDown=SDL_GetTicks(); wheelChoice=-1;
                break;
            }
            if(key == SDL_AC_BUTTON_LEFT)
            {
                newFire = true;
                if(releaseFire) { releaseFire = false; break; }
            }
            if(key != TOUCH_MOVE && key != TOUCH_LOOK && key != TOUCH_MENU) keypress(key, 0, true);
            break;
        }
    }
    else for(auto &p : touches) if(p.key && p.id == f.fingerId)
    {
        if(event.type == SDL_FINGERUP)
        {
            if(p.key==TOUCH_MOVE && touchrun && p.y-y>playButtons[stickIndex].radius && abs(x-p.x)<(p.y-y)/2)
            {
                runLocked=true;
                moveStick(0,-300);
                p.key=0;
            }
            else if(p.key==SDL_AC_BUTTON_WHEELDOWN && wheelHeld) { moveWheel(x,y); releaseWheel(); }
            else if(p.key == TOUCH_MENU)
            {
                extern void androidMenuTap(int, int, int, int);
                androidMenuTap(2*p.x, 2*p.y, 2*x, 2*y);
            }
            endTouch(p);
        }
        else if(p.key==SDL_AC_BUTTON_WHEELDOWN && wheelHeld) moveWheel(x,y);
        else if(p.key == TOUCH_MOVE) moveStick(x-p.x, y-p.y);
        else if(p.key == TOUCH_LOOK || p.key == SDL_AC_BUTTON_LEFT || p.key == SDL_AC_BUTTON_RIGHT)
        {
            // Keep fractional travel across events for slow tracking.
            bool scoped = player1->weaponsel && player1->weaponsel->type==GUN_SNIPER && ((sniperrifle *)player1->weaponsel)->scoped;
            float speed = (scoped ? touchscope : touchspeed)*0.01f;
            if(touchaccel) speed *= 1.0f+touchaccel*0.01f*min(1.0f,hypotf(x-p.x,y-p.y)/100.0f);
            p.fx += (x-p.x)*speed/2; p.fy += (y-p.y)*speed/3;
            int dx=int(p.fx), dy=int(p.fy);
            if(dx || dy) mousemove(dx, dy);
            p.fx-=dx; p.fy-=dy; p.x=x; p.y=y;
        }
        break;
    }
    return true;
}

struct TouchVertex
{
    float x, y;
    uchar r, g, b, a;
};
static vector<TouchVertex> touchMesh;
static TouchVertex touchInk;
static void touchRGBA(uchar r, uchar g, uchar b, uchar a)
{
    touchInk = {0, 0, r, g, b, a};
}
static void touchPoint(float x, float y)
{
    touchInk.x = x;
    touchInk.y = y;
    touchMesh.add(touchInk);
}

// Batch all solid shapes as triangles. Wide GL lines vary across GLES drivers.
static void touchQuad(float ax,float ay,float bx,float by,float cx,float cy,float dx,float dy)
{
    touchPoint(ax,ay); touchPoint(bx,by); touchPoint(cx,cy);
    touchPoint(ax,ay); touchPoint(cx,cy); touchPoint(dx,dy);
}

static void touchRing(float x, float y, float outer, float width)
{
    static vec circle[41];
    if(!circle[0].x) loopi(41) circle[i] = vec(cosf(i*2*PI/40),sinf(i*2*PI/40),0);
    float inner = outer-width;
    loopi(40)
    {
        const vec &a = circle[i], &b = circle[i+1];
        if(!inner)
        {
            touchPoint(x,y);
            touchPoint(x+a.x*outer,y+a.y*outer);
            touchPoint(x+b.x*outer,y+b.y*outer);
            continue;
        }
        touchQuad(x+a.x*outer,y+a.y*outer,x+b.x*outer,y+b.y*outer,
                  x+b.x*inner,y+b.y*inner,x+a.x*inner,y+a.y*inner);
    }
}

static void touchColour(int r, int g, int b, int a)
{
    touchRGBA(r,g,b,editingHud ? a : a*touchopacity/100);
}

static void drawTouchButton(const TouchButton &b, bool active, bool touchButtonsForMenu)
{
    int x = b.centre(), y = b.y, r = b.radius;
    bool primary = b.key == SDL_AC_BUTTON_LEFT || b.key == SDLK_RETURN;
    // Match the bevel and dark backing of the stock equipment tiles.
    int h = r*4/5, edge = primary ? 8 : 6;
    int shade = active ? 100 : 8;
    touchColour(shade,shade,shade,active ? 218 : primary ? 170 : 125);
    touchQuad(x-h,y-h,x+h,y-h,x+h,y+h,x-h,y+h);
    touchColour(226,226,226,primary || active ? 230 : 170);
    touchQuad(x-h,y-h,x+h,y-h,x+h-edge,y-h+edge,x-h+edge,y-h+edge);
    touchQuad(x-h,y-h,x-h+edge,y-h+edge,x-h+edge,y+h-edge,x-h,y+h);
    touchColour(74,74,74,230);
    touchQuad(x+h,y-h,x+h,y+h,x+h-edge,y+h-edge,x+h-edge,y-h+edge);
    touchQuad(x-h,y+h,x-h+edge,y+h-edge,x+h-edge,y+h-edge,x+h,y+h);
    touchColour(255,255,255,240);
    float s = r/100.0f;
    auto line = [=](float a,float c,float d,float e,float width=12)
    {
        float len = hypotf(d-a,e-c), u = (c-e)*width/(2*len), v = (d-a)*width/(2*len);
        touchQuad(x+(a+u)*s,y+(c+v)*s,x+(d+u)*s,y+(e+v)*s,
                  x+(d-u)*s,y+(e-v)*s,x+(a-u)*s,y+(c-v)*s);
    };
    auto ring = [=](int a,int c,int radius,int width) { touchRing(x+a*s,y+c*s,radius*s,width*s); };
    auto arrow = [&](int dx,int dy)
    {
        line(40*dx,40*dy,-5*dx+40*dy,-5*dy-40*dx);
        line(40*dx,40*dy,-5*dx-40*dy,-5*dy+40*dx);
        line(-43*dx,-43*dy,40*dx,40*dy);
    };
    switch(b.key)
    {
        case SDLK_ESCAPE:
            if(b.y > 300 && touchButtonsForMenu) { line(-33,-33,33,33); line(-33,33,33,-33); }
            else { line(-46,-30,46,-30); line(-46,0,46,0); line(-46,30,46,30); }
            break;
        case SDLK_TAB: line(-34,43,-34,2,21); line(0,43,0,-46,21); line(34,43,34,-21,21); break;
        case SDLK_b:
            line(-48,-24,48,-24); line(-43,-26,-43,37); line(43,-26,43,37);
            line(-48,35,48,35); line(-17,-38,17,-38,20); line(-43,0,43,0,8); line(0,-7,0,12);
            break;
        case SDLK_t:
            line(-45,-34,45,-34); line(-42,-34,-42,23); line(42,-34,42,23);
            line(-45,21,45,21); line(-21,20,-32,46); line(-33,46,8,21);
            for(int a = -21; a <= 21; a+=21) ring(a,-6,6,6);
            break;
        case SDLK_g:
            ring(-5,13,36,12); line(-5,-19,-5,-40,26); line(-12,-43,28,-43,9);
            line(25,-45,49,-10,9); line(-28,13,18,13,8); line(-5,-12,-5,38,8);
            break;
        case SDL_AC_BUTTON_RIGHT:
            ring(0,0,40,9); ring(0,0,7,7);
            for(int a=-1; a<=1; a+=2) { line(a*25,0,a*56,0,9); line(0,a*25,0,a*56,9); }
            break;
        case SDL_AC_BUTTON_LEFT:
            // Angled cartridge with a separate base.
            line(-22,23,18,-17,33); line(-34,36,-27,29,39);
            touchQuad(x+5*s,y-27*s,x+39*s,y-40*s,x+28*s,y-5*s,x+5*s,y-27*s);
            break;
        case SDLK_SPACE: arrow(0,-1); line(-40,52,40,52,9); break;
        case SDLK_LSHIFT: arrow(0,1); line(-40,54,40,54,9); break;
        case SDLK_r:
            for(int i=0; i<25; i++)
            {
                float a = (i+1)*PI/15, c = a+PI/15;
                line(38*cosf(a),38*sinf(a),38*cosf(c),38*sinf(c),11);
            }
            line(27,-26,25,-54); line(30,-26,0,-23);
            break;
        case SDL_AC_BUTTON_WHEELDOWN:
            line(-48,-21,44,-21); line(43,-21,18,-44); line(-44,21,48,21); line(-43,21,-18,44);
            break;
        case SDLK_UP: arrow(0,-1); break;
        case SDLK_DOWN: arrow(0,1); break;
        case SDLK_LEFT: arrow(-1,0); break;
        case SDLK_RIGHT: arrow(1,0); break;
        case SDLK_RETURN: line(-40,0,-10,30,15); line(-15,30,43,-34,15); break;
    }
}

static void androidDrawTouch()
{
    int n;
    const TouchButton *buttons = touchButtons(n);
    // Last pass after gl_drawframe. Restore its known state without driver queries.
    androidSafeViewport();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0,VIRTW,VIRTH,0,-1,1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    // The moving stick, hit marker and wheel follow the cached button vertices.
    static TouchButton previous[buttonCount];
    static int width = 0, opacity = 0, activeMask = -1, fixedCount = 0, stickEnd = 0;
    static const TouchButton *layout = NULL;
    int pressed = 0;
    loopi(n) for(auto &p : touches) if(p.key == buttons[i].key) pressed |= 1<<i;
    int alpha = editingHud ? -1 : touchopacity;
    if(editingHud || layout != buttons || width != VIRTW || opacity != alpha ||
       activeMask != pressed || memcmp(previous, buttons, n*sizeof(TouchButton)))
    {
        touchMesh.setsize(0);
        loopi(n) drawTouchButton(buttons[i], editingHud ? i==hudSelected : (pressed & (1<<i))!=0, buttons==menuButtons);
        fixedCount = touchMesh.length();
        stickEnd = 0;
        width = VIRTW;
        opacity = alpha;
        activeMask = pressed;
        layout = buttons;
        memcpy(previous, buttons, n*sizeof(TouchButton));
    }
    if(buttons == playButtons)
    {
        const TouchButton &stick=playButtons[stickIndex];
        int x=stick.x, y=stick.y, r=stick.radius;
        for(auto &p : touches) if(p.key == TOUCH_MOVE)
        {
            x = clamp(p.x,r,VIRTW-r);
            y = clamp(p.y,r,VIRTH-r);
        }
        static int lastX, lastY, lastR, lastStickX, lastStickY;
        static bool lastLocked;
        const bool locked = runLocked || (editingHud && hudSelected==stickIndex);
        if(!stickEnd || x!=lastX || y!=lastY || r!=lastR ||
           stickX!=lastStickX || stickY!=lastStickY || locked!=lastLocked)
        {
            touchMesh.setsize(fixedCount);
            if(locked) touchColour(154,154,154,210);
            else touchColour(7,7,7,84);
            touchRing(x,y,r,r);
            touchColour(255,255,255,112); touchRing(x,y,r,5);
            touchColour(255,255,255,76); touchRing(x,y,r*0.596f,4);
            touchColour(255,255,255,148); touchRing(x+stickX,y+stickY,r*0.387f,r*0.387f);
            touchColour(255,255,255,236); touchRing(x+stickX,y+stickY,r*0.387f,6);
            stickEnd = touchMesh.length();
            lastX = x; lastY = y; lastR = r;
            lastStickX = stickX; lastStickY = stickY;
            lastLocked = locked;
        }
    }
    // Drop only the previous frame's hit marker and weapon wheel.
    touchMesh.setsize(stickEnd ? stickEnd : fixedCount);
    extern int lasthit;
    if(mobilehitmarker && lasthit && lastmillis-lasthit>=0 && lastmillis-lasthit<180 && buttons==playButtons && !editingHud)
    {
        int x=VIRTW/2, y=VIRTH/2;
        touchRGBA(255,255,255,245);
        for(int a=-1; a<=1; a+=2) for(int b=-1; b<=1; b+=2)
            touchQuad(x+a*15,y+b*21,x+a*21,y+b*15,x+a*42,y+b*36,x+a*36,y+b*42);
    }
    bool wheel=wheelHeld && (wheelChoice>=0 || SDL_GetTicks()-wheelDown>=240);
    int cx=clamp(wheelX,475,VIRTW-475), cy=clamp(wheelY,420,VIRTH-420);
    const int wx[]={0,280,0,-280}, wy[]={-255,0,255,0};
    if(wheel)
    {
        touchRGBA(0,0,0,185); touchRing(cx,cy,405,405);
        touchRGBA(240,240,240,255);
        if(wheelChoice>=0)
        {
            int x=cx+wx[wheelChoice], y=cy+wy[wheelChoice];
            touchQuad(x-105,y-105,x+105,y-105,x+105,y+105,x-105,y+105);
        }
    }
    TouchVertex *v = touchMesh.getbuf();
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof(TouchVertex), &v->x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(TouchVertex), &v->r);
    glDrawArrays(GL_TRIANGLES, 0, touchMesh.length());
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    if(editingHud || wheel)
    {
        glEnable(GL_TEXTURE_2D);
        if(wheel)
        {
            static Texture *rim = textureload("packages/misc/compass-base.png",3);
            static Texture *items = textureload("packages/misc/items.png",3);
            glColor4ub(255,255,255,255);
            quad(rim->id,cx-405,cy-405,810,0,0,1,1);
            const int guns[]={player1->primary,GUN_PISTOL,GUN_KNIFE,GUN_GRENADE};
            loopi(4)
            {
                int icon = guns[i]==GUN_AKIMBO ? GUN_PISTOL : guns[i];
                if(!valid_weapon(icon)) continue;
                if(icon==GUN_PISTOL && !player1->akimbo && &secondaryInfo()!=&::guns[GUN_PISTOL])
                { drawSecondaryIcon(cx+wx[i]-94,cy+wy[i]-94,188); continue; }
                if(icon==GUN_ASSAULT && usingR4()) { drawR4Icon(cx+wx[i]-94,cy+wy[i]-94,188); continue; }
                glColor4ub(255,255,255,icon==GUN_GRENADE && !player1->mag[icon] ? 105 : 255);
                quad(items->id,cx+wx[i]-94,cy+wy[i]-94,188,0.25f*(icon%4),0.25f*(icon/4),0.25f,0.25f);
            }
        }
        if(editingHud)
        {
            static Texture *panel=textureload("packages/misc/menu.jpg");
            loopi(5)
            {
                int a=VIRTW/2-700+i*280;
                blendbox(a,224,a+273,397,true,panel->id);
            }
        }
        glScalef(0.66f,0.66f,1);
        auto label=[](const char *str,int x,int y)
        {
            draw_text(str,int(x/0.66f)-text_width(str)/2,int(y/0.66f)-FONTH/2);
        };
        if(editingHud)
        {
            const char *names[]={"Back","Reset","-","+","\f0Save"};
            loopi(5) label(names[i],VIRTW/2-564+280*i,310);
            label("Drag a control. Tap - or + to resize.",VIRTW/2,480);
        }
        if(wheel)
        {
            label("Cancel",cx,cy);
        }
    }
    glPopMatrix();
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glColor4ub(255,255,255,255);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_FOG);
    glViewport(0,0,screenw,screenh);
}
