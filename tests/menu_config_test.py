#!/usr/bin/env python3
"""Exercise the production menu config functions without DS hardware headers."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
menu = (ROOT / 'platform/common/menu.cpp').read_text(encoding='utf8')
graphics = (ROOT / 'platform/common/include/gbgfx.h').read_text(encoding='utf8')


def function(signature):
    start = menu.index(signature)
    return menu[start:menu.index('\n}', start) + 2]


# Compile the actual parser and setter, rather than a second implementation.
enum_start = graphics.index('enum {')
scale_enum = graphics[enum_start:graphics.index('};', enum_start) + 2]
source = r'''
#include <cassert>
#include <cstring>
#include <cstdlib>
#ifdef _WIN32
#define strcasecmp _stricmp
#endif
static int calls;
static int callbackValue;
void changed(int value) { ++calls; callbackValue = value; }
struct Option {
    const char* name;
    int platforms;
    int numValues;
    int selection;
    void (*function)(int);
};
struct Menu { int numOptions; Option options[5]; };
void setAutoSaveFunc(int);
static const int MENU_BITMASK = 1;
static const int numMenus = 1;
static Menu menuList[] = {{5, {
    {"Scaling", 1, 9, 0, changed},
    {"Vertical Pan", 1, 5, 2, changed},
    {"Save Settings", 1, 0, 0, changed},
    {"Unavailable", 2, 2, 0, changed},
    {"Autosaving", 1, 2, 1, setAutoSaveFunc}
}}};
static const char scalingConfigKey[] = "Scaling Mode";
'''
source += scale_enum + '\n'
source += function('void setMenuOption(') + '\n'
source += function('void menuParseConfig(') + '\n'
source += r'''
static bool autoSavingEnabled = true, writable, cleaned, exited, warned;
static bool gbsMode, pending, loaded = true;
static int attempts;
static int stateNum, stateOps;
static char printMessage[8];
struct Cart {
    bool saveState(int) { ++stateOps; return true; }
    int loadState(int) { ++stateOps; return 0; }
    void deleteState(int) { ++stateOps; }
    bool isRomLoaded() { return loaded; }
    int getLinkSaveDataSize() { return 1; }
} cart, *gameboy = &cart;
Cart* mgr_primaryGb() { return &cart; }
void closeMenu() {}
void updateScreens() {}
void mgr_selectRom(bool) {}
void stateSelectFunc(int) {}
void muteSND() {}
void unmuteSND() {}
bool mgr_isPaused() { return true; }
bool mgr_save(bool pendingOnly) { ++attempts; pending = pendingOnly; return writable; }
void enableMenuOption(const char*) {}
void disableMenuOption(const char*) {}
void printMenuMessage(const char*) { warned = true; }
void system_cleanup() { cleaned = true; }
#define DS
#define exit(code) exited = true
'''
source += function('void setAutoSaveFunc(') + '\n'
source += function('static bool saveBeforeExit(') + '\n'
source += function('static bool canUseStateSlot(') + '\n'
for action in ('suspendFunc', 'stateSaveFunc', 'stateLoadFunc', 'stateDeleteFunc'):
    source += function('void ' + action + '(').replace('int value', 'int') + '\n'
source += function('void returnToLauncherFunc(').replace('int value', 'int') + '\n'
source += r'''
#undef exit
void parse(const char* input) {
    char line[80];
    std::strcpy(line, input);
    menuParseConfig(line);
}
int main() {
    Cart other;
    writable = true;
    gameboy = &other;
    for (auto action : {suspendFunc, stateSaveFunc, stateLoadFunc, stateDeleteFunc}) {
        warned = false;
        action(0);
        assert(warned && stateOps == 0 && attempts == 0);
    }
    gameboy = &cart;
    suspendFunc(0);
    assert(stateOps == 1 && attempts == 1);
    writable = warned = false;
    returnToLauncherFunc(0);
    if (!warned || cleaned || exited || pending) return 1;
    writable = true;
    returnToLauncherFunc(0);
    assert(cleaned && exited);
    for (int old : {1, 0}) {
        attempts = 0;
        writable = warned = false;
        setMenuOption("Autosaving", !old);
        if (!warned || autoSavingEnabled != old || menuList[0].options[4].selection != old ||
            attempts != 1 || pending != bool(old)) return 2;
        writable = true;
        setMenuOption("Autosaving", !old);
        assert(autoSavingEnabled == !old && menuList[0].options[4].selection == !old);
    }
    loaded = false;
    writable = false;
    attempts = 0;
    setMenuOption("Autosaving", 0);
    assert(!autoSavingEnabled && attempts == 0);
    for (const char* bad : {"Vertical Pan=-1", "Vertical Pan=5", "Vertical Pan=10"}) {
        int before = calls;
        parse(bad);
        assert(menuList[0].options[1].selection == 2 && calls == before);
    }
    parse("Vertical Pan=0");
    assert(menuList[0].options[1].selection == 0 && callbackValue == 0);
    parse("Vertical Pan=4");
    assert(menuList[0].options[1].selection == 4 && callbackValue == 4);
    int before = calls;
    setMenuOption("Vertical Pan", -1);
    setMenuOption("Vertical Pan", 5);
    parse("Save Settings=0");
    parse("Unavailable=1");
    assert(menuList[0].options[1].selection == 4 && calls == before);
    parse("Scaling=1");
    assert(menuList[0].options[0].selection == SCALE_ASPECT);
    parse("Scaling=2");
    assert(menuList[0].options[0].selection == SCALE_FULL);
    parse("Scaling=0");
    assert(menuList[0].options[0].selection == SCALE_OFF);
    parse("Scaling Mode=7");
    assert(menuList[0].options[0].selection == SCALE_1_6);
    before = calls;
    parse("Scaling=-1");
    parse("Scaling=3");
    parse("Scaling Mode=-1");
    parse("Scaling Mode=9");
    assert(menuList[0].options[0].selection == SCALE_1_6 && calls == before);
}
'''
source = '#include <initializer_list>\n' + source
with tempfile.TemporaryDirectory(prefix='gameyob-menu-config-') as directory:
    temporary = Path(directory)
    cpp = temporary / 'menu_config.cpp'
    binary = temporary / ('menu_config.exe' if os.name == 'nt' else 'menu_config')
    cpp.write_text(source, encoding='utf8')
    subprocess.run([os.environ.get('CXX', 'g++'), '-std=c++11', '-Wall', '-Wextra',
                    '-Werror', str(cpp), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('Menu config, legacy migration, autosave rollback and launcher save guard: PASS')
