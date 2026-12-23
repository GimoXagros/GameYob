class Gameboy;

extern Gameboy* gameboy;
extern Gameboy* gb2;

extern Gameboy* hostGb;

extern int mgr_frameCounter;

void mgr_init();
void mgr_reset();
Gameboy* mgr_primaryGb();
void mgr_runFrame();
bool mgr_startGb2(int saveId);
// SGB link replaces player one's RAM as well as ending the second session.
bool mgr_stopGb2(bool saveMain = false);
void mgr_swapFocus();
void mgr_setInternalClockGb(Gameboy* g);
bool mgr_isInternalClockGb(Gameboy* g);
bool mgr_isExternalClockGb(Gameboy* g);
bool mgr_areBothUsingExternalClock();
void mgr_pause();
void mgr_unpause();
bool mgr_isPaused();

bool mgr_loadRom(const char* filename);
// Only pass true after the menu has saved or the user explicitly discarded.
bool mgr_unloadRom(bool saveHandled = false);
void mgr_selectRom(bool saveHandled = false);
bool mgr_save(bool pendingOnly = false);

void mgr_updateVBlank();

void mgr_exit(bool saveHandled = false);
