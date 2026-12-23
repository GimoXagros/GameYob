#include <stdlib.h>
#include <vector>
#include <string>
#include <string.h>
#include "filechooser.h"
#include "inputhelper.h"
#include "console.h"
#include "io.h"
#include "menu.h"
#include "error.h"
#include "localization.h"
#include "text.h"
#include "filechooser_path.h"
#include "touch_ui.h"
#ifdef _3DS
#include <3ds.h>
#include "3dsgfx.h"
#include "printconsole.h"
#endif

#define FLAG_DIRECTORY  1
#define FLAG_SUSPENDED  2
#define FLAG_ROM        4

using namespace std;

// Public "states"
#ifdef DS
FileChooserState romChooserState = {0,"/lameboy"};
FileChooserState borderChooserState = {0,"/"};
#endif
#ifdef _3DS
FileChooserState romChooserState = {0,"/gb"};
FileChooserState borderChooserState = {0,"/"};
#endif
#ifdef SDL
FileChooserState romChooserState = {0,"."};
FileChooserState borderChooserState = {0,"."};
#endif

// Private stuff
int filesPerPage = 24;
int numFiles;
int scrollY=0;
int fileSelection=0;
bool fileChooserOn=false;
string matchFile;

void updateScrollDown() {
    if (numFiles <= 0) {
        fileSelection = 0;
        scrollY = 0;
        return;
    }
    if (fileSelection >= numFiles)
        fileSelection = numFiles-1;
    if (numFiles > filesPerPage) {
        if (fileSelection == numFiles-1)
            scrollY = fileSelection-filesPerPage+1;
        else if (fileSelection-scrollY >= filesPerPage-1)
            scrollY = fileSelection-filesPerPage+2;
    }
}
void updateScrollUp() {
    if (fileSelection < 0)
        fileSelection = 0;
    if (fileSelection == 0)
        scrollY = 0;
    else if (fileSelection == scrollY)
        scrollY--;
    else if (fileSelection < scrollY)
        scrollY = fileSelection-1;

}

int nameSortFunction(string& a, string& b)
{
    // ".." sorts before everything except itself.
    bool aIsParent = strcmp(a.c_str(), "..") == 0;
    bool bIsParent = strcmp(b.c_str(), "..") == 0;

    if (aIsParent && bIsParent)
        return 0;
    else if (aIsParent) // Sorts before
        return -1;
    else if (bIsParent) // Sorts after
        return 1;
    else
        return strcasecmp(a.c_str(), b.c_str());
}

/*
 * Determines whether a portion of a vector is sorted.
 * Input assertions: 'from' and 'to' are valid indices into data. 'to' can be
 *   the maximum value for the type 'unsigned int'.
 * Input: 'data', data vector, possibly sorted.
 *        'sortFunction', function determining the sort order of two elements.
 *        'from', index of the first element in the range to test.
 *        'to', index of the last element in the range to test.
 * Output: true if, for any valid index 'i' such as from <= i < to,
 *   data[i] < data[i + 1].
 *   true if the range is one or no elements, or if from > to.
 *   false otherwise.
 */
template <class Data> bool isSorted(std::vector<Data>& data, int (*sortFunction) (Data&, Data&), const unsigned int from, const unsigned int to)
{
    if (from >= to)
        return true;

    Data* prev = &data[from];
    for (unsigned int i = from + 1; i < to; i++)
    {
        if ((*sortFunction)(*prev, data[i]) > 0)
            return false;
        prev = &data[i];
    }
    if ((*sortFunction)(*prev, data[to]) > 0)
        return false;

    return true;
}

/*
 * Chooses a pivot for Quicksort. Uses the median-of-three search algorithm
 * first proposed by Robert Sedgewick.
 * Input assertions: 'from' and 'to' are valid indices into data. 'to' can be
 *   the maximum value for the type 'unsigned int'.
 * Input: 'data', data vector.
 *        'sortFunction', function determining the sort order of two elements.
 *        'from', index of the first element in the range to be sorted.
 *        'to', index of the last element in the range to be sorted.
 * Output: a valid index into data, between 'from' and 'to' inclusive.
 */
template <class Data> unsigned int choosePivot(std::vector<Data>& data, int (*sortFunction) (Data&, Data&), const unsigned int from, const unsigned int to)
{
    // The highest of the two extremities is calculated first.
    unsigned int highest = ((*sortFunction)(data[from], data[to]) > 0)
        ? from
        : to;
    // Then the lowest of that highest extremity and the middle
    // becomes the pivot.
    return ((*sortFunction)(data[from + (to - from) / 2], data[highest]) < 0)
        ? (from + (to - from) / 2)
        : highest;
}

/*
 * Partition function for Quicksort. Moves elements such that those that are
 * less than the pivot end up before it in the data vector.
 * Input assertions: 'from', 'to' and 'pivotIndex' are valid indices into data.
 *   'to' can be the maximum value for the type 'unsigned int'.
 * Input: 'data', data vector.
 *        'metadata', data describing the values in 'data'.
 *        'sortFunction', function determining the sort order of two elements.
 *        'from', index of the first element in the range to sort.
 *        'to', index of the last element in the range to sort.
 *        'pivotIndex', index of the value chosen as the pivot.
 * Output: the index of the value chosen as the pivot after it has been moved
 *   after all the values that are less than it.
 */
template <class Data, class Metadata> unsigned int partition(std::vector<Data>& data, std::vector<Metadata>& metadata, int (*sortFunction) (Data&, Data&), const unsigned int from, const unsigned int to, const unsigned int pivotIndex)
{
    Data pivotValue = data[pivotIndex];
    data[pivotIndex] = data[to];
    data[to] = pivotValue;
    {
        const Metadata tM = metadata[pivotIndex];
        metadata[pivotIndex] = metadata[to];
        metadata[to] = tM;
    }

    unsigned int storeIndex = from;
    for (unsigned int i = from; i < to; i++)
    {
        if ((*sortFunction)(data[i], pivotValue) < 0)
        {
            const Data tD = data[storeIndex];
            data[storeIndex] = data[i];
            data[i] = tD;
            const Metadata tM = metadata[storeIndex];
            metadata[storeIndex] = metadata[i];
            metadata[i] = tM;
            ++storeIndex;
        }
    }

    {
        const Data tD = data[to];
        data[to] = data[storeIndex];
        data[storeIndex] = tD;
        const Metadata tM = metadata[to];
        metadata[to] = metadata[storeIndex];
        metadata[storeIndex] = tM;
    }
    return storeIndex;
}

/*
 * Sorts an array while keeping metadata in sync.
 * This sort is unstable and its average performance is
 *   O(data.size() * log2(data.size()).
 * Input assertions: for any valid index 'i' in data, index 'i' is valid in
 *   metadata. 'from' and 'to' are valid indices into data. 'to' can be
 *   the maximum value for the type 'unsigned int'.
 * Invariant: index 'i' in metadata describes index 'i' in data.
 * Input: 'data', data to sort.
 *        'metadata', data describing the values in 'data'.
 *        'sortFunction', function determining the sort order of two elements.
 *        'from', index of the first element in the range to sort.
 *        'to', index of the last element in the range to sort.
 */
template <class Data, class Metadata> void quickSort(std::vector<Data>& data, std::vector<Metadata>& metadata, int (*sortFunction) (Data&, Data&), const unsigned int from, const unsigned int to)
{
    if (isSorted(data, sortFunction, from, to))
        return;

    unsigned int pivotIndex = choosePivot(data, sortFunction, from, to);
    unsigned int newPivotIndex = partition(data, metadata, sortFunction, from, to, pivotIndex);
    if (newPivotIndex > 0)
        quickSort(data, metadata, sortFunction, from, newPivotIndex - 1);
    if (newPivotIndex < to)
        quickSort(data, metadata, sortFunction, newPivotIndex + 1, to);
}

/*
 * Prompts the user for a file to load.
 * Returns a pointer to a newly-allocated string. The caller is responsible
 * for free()ing it.
 */
char* startFileChooser(const char* extensions[], int numExtensions,
                       bool romExtensions, bool canQuit) {
#ifdef _3DS
    filesPerPage = TOP_SCREEN_HEIGHT / CHAR_HEIGHT;
#else
    filesPerPage = 24;
#endif

    filesPerPage--;

    if (canQuit)
        filesPerPage--;

    setPrintConsole(menuConsole);
    fileChooserOn = true;
#ifdef DS
    TouchUiDebounce chooserTouchDebounce;
    touchUiBegin(&chooserTouchDebounce);
#endif
    updateScreens(true); // Screen may need to be enabled

    /*
#ifdef _3DS
    consoleSetScreen(GFX_TOP);
#endif
*/
    char* retval;
    char buffer[MAX_FILENAME_LEN];
    char cwd[MAX_FILENAME_LEN];
    fs_getcwd(cwd, MAX_FILENAME_LEN);
    struct dirent *entry;

    while (true) {
        fs_getcwd(cwd, MAX_FILENAME_LEN);
        fs_cacheDirectoryAliases();

        numFiles=0;
        std::vector<string> filenames;
        std::vector<int> flags;
        std::vector<string> unmatchedStates;
        // Synthesize the parent entry instead of depending on a particular
        // libc/libfat readdir() implementation to return a safe ".." entry.
        // At sd:/, fat:/, and / the path helper deliberately returns false.
        if (fileChooserParentInfo(cwd, NULL, 0, NULL, 0)) {
            filenames.push_back(string(".."));
            flags.push_back(FLAG_DIRECTORY);
            numFiles++;
        }

        // Read file list
        while ((entry = fs_readdir()) != NULL) {
            if (strcmp(entry->d_name, ".") == 0 ||
                    strcmp(entry->d_name, "..") == 0)
                continue;

            char* extensionSeparator = strrchr(entry->d_name, '.');
            char* ext = extensionSeparator ? extensionSeparator + 1 : 0;
            bool matchesRequestedExtension = false;
            if (ext) {
                for (int i=0; i<numExtensions; i++) {
                    if (strcasecmp(ext, extensions[i]) == 0) {
                        matchesRequestedExtension = true;
                        break;
                    }
                }
            }
            const bool hasRomExtension = ext && romExtensions &&
                (strcasecmp(ext, "cgb") == 0 ||
                 strcasecmp(ext, "gbc") == 0 ||
                 strcasecmp(ext, "gb") == 0 ||
                 strcasecmp(ext, "sgb") == 0);
            const bool hasStateExtension = ext &&
                strcasecmp(ext, "yss") == 0;
            const int pathType = fs_getPathType(entry->d_name);
            const bool isDirectory = pathType == FS_PATH_DIRECTORY ||
                (pathType == FS_PATH_UNKNOWN &&
                 !matchesRequestedExtension && !hasRomExtension &&
                 !hasStateExtension &&
                 (entry->d_type & DT_DIR));
            const bool isRomFile = !isDirectory && hasRomExtension;
            const bool isValidExtension = !isDirectory &&
                (matchesRequestedExtension || isRomFile);

            if (isDirectory || isValidExtension) {
                int flag = 0;
                if (isDirectory)
                    flag |= FLAG_DIRECTORY;
                if (isRomFile)
                    flag |= FLAG_ROM;

                // Check for suspend state
                if (isRomFile) {
                    if (!unmatchedStates.empty()) {
                        strncpy(buffer, entry->d_name, sizeof(buffer) - 1);
                        buffer[sizeof(buffer) - 1] = '\0';
                        *(strrchr(buffer, '.')) = '\0';
                        for (uint i=0; i<unmatchedStates.size(); i++) {
                            if (strcmp(buffer, unmatchedStates[i].c_str()) == 0) {
                                flag |= FLAG_SUSPENDED;
                                unmatchedStates.erase(unmatchedStates.begin()+i);
                                break;
                            }
                        }
                    }
                }

                flags.push_back(flag);
                filenames.push_back(string(entry->d_name));
                numFiles++;
            }
            else if (hasStateExtension && !isDirectory) {
                bool matched = false;
                char buffer2[MAX_FILENAME_LEN];
                strncpy(buffer2, entry->d_name, sizeof(buffer2) - 1);
                buffer2[sizeof(buffer2) - 1] = '\0';
                *(strrchr(buffer2, '.')) = '\0';
                for (int i=0; i<numFiles; i++) {
                    if (flags[i] & FLAG_ROM) {
                        strncpy(buffer, filenames[i].c_str(), sizeof(buffer) - 1);
                        buffer[sizeof(buffer) - 1] = '\0';
                        *(strrchr(buffer, '.')) = '\0';
                        if (strcmp(buffer, buffer2) == 0) {
                            flags[i] |= FLAG_SUSPENDED;
                            matched = true;
                            break;
                        }
                    }
                }
                if (!matched)
                    unmatchedStates.push_back(string(buffer2));
            }
        }

        if (numFiles > 1)
            quickSort(filenames, flags, nameSortFunction, 0, numFiles - 1);

        if (fileSelection >= numFiles)
            fileSelection = 0;

        if (!matchFile.empty()) {
            for (int i=0; i<numFiles; i++) {
                if (matchFile == filenames[i]) {
                    fileSelection = i;
                    break;
                }
            }

            matchFile = "";
        }

        // Done reading files

        scrollY=0;
        updateScrollDown();
        bool readDirectory = false;
        while (!readDirectory) {
            int screenLen = consoleGetWidth();
            // Draw the screen
            clearConsole();
            textCopyColumns(buffer, sizeof(buffer), cwd, screenLen);
            iprintfColored(CONSOLE_COLOR_WHITE, "%s", buffer);
            for (uint j=0; j<screenLen-textColumns(buffer); j++)
                iprintfColored(CONSOLE_COLOR_WHITE, " ");

            for (int i=scrollY; i<scrollY+filesPerPage && i<numFiles; i++) {
                if (i == fileSelection)
                    printf("* ");
                else if (i == scrollY && i != 0)
                    printf("^ ");
                else if (i == scrollY+filesPerPage-1 && scrollY+filesPerPage-1 != numFiles-1)
                    printf("v ");
                else
                    printf("  ");

                int stringLen = screenLen - 2;
                if (flags[i] & FLAG_DIRECTORY)
                    stringLen--;
                textCopyColumns(buffer, sizeof(buffer), filenames[i].c_str(),
                                stringLen);
                if (flags[i] & FLAG_DIRECTORY) {
                    iprintfColored(CONSOLE_COLOR_LIGHT_YELLOW, "%s/", buffer);
                }
                else if (flags[i] & FLAG_SUSPENDED)
                    iprintfColored(CONSOLE_COLOR_LIGHT_MAGENTA, "%s", buffer);
                else
                    iprintfColored(CONSOLE_COLOR_WHITE, "%s", buffer);
                for (uint j=0; j<stringLen-textColumns(buffer); j++)
                    iprintfColored(CONSOLE_COLOR_WHITE, " ");

#ifdef DS
                if (i == fileSelection) {
                    consoleSelectedRow = i-scrollY+1; // triggers blue highlighting
                }
#endif
            }
            if (canQuit) {
                if (numFiles < filesPerPage) {
                    for (int i=numFiles; i<filesPerPage; i++)
                        iprintfColored(CONSOLE_COLOR_WHITE, "\n");
                }
                iprintfColored(CONSOLE_COLOR_WHITE, "%s", tr("Press Y to exit"));
            }

            int visibleRows = numFiles - scrollY;
            if (visibleRows < 0)
                visibleRows = 0;
            if (visibleRows > filesPerPage)
                visibleRows = filesPerPage;

            // Wait for input
            while (true) {
                system_checkPolls();
                system_waitForVBlank();
                inputUpdateVBlank();

                bool activateFromTouch = false;
                bool redrawFromTouch = false;
                bool exitFromTouch = false;
#ifdef DS
                if (touchMenuEnabled) {
                    int touchX = 0;
                    int touchY = 0;
                    const bool touchDown =
                        system_getTouchPosition(&touchX, &touchY);
                    if (touchUiPressEdge(&chooserTouchDebounce, touchDown)) {
                        const TouchUiDecision hit = touchFileChooserHitTest(
                            touchX, touchY, visibleRows, filesPerPage,
                            fileSelection - scrollY, canQuit,
                            scrollY > 0,
                            scrollY + visibleRows < numFiles);
                        switch (hit.action) {
                            case TOUCH_UI_SELECT_ROW:
                                fileSelection = scrollY + hit.visibleRow;
                                redrawFromTouch = true;
                                break;
                            case TOUCH_UI_ACTIVATE_ROW:
                                activateFromTouch = true;
                                break;
                            case TOUCH_UI_SCROLL_UP: {
                                const int step = filesPerPage > 1 ?
                                    filesPerPage - 1 : 1;
                                fileSelection -= step;
                                updateScrollUp();
                                redrawFromTouch = true;
                                break;
                            }
                            case TOUCH_UI_SCROLL_DOWN: {
                                const int step = filesPerPage > 1 ?
                                    filesPerPage - 1 : 1;
                                fileSelection += step;
                                updateScrollDown();
                                redrawFromTouch = true;
                                break;
                            }
                            case TOUCH_UI_EXIT:
                                exitFromTouch = true;
                                break;
                            default:
                                break;
                        }
                    }
                }
#endif
                if (redrawFromTouch)
                    break;
                if (exitFromTouch) {
                    retval = NULL;
                    goto end;
                }

                if (activateFromTouch ||
                        keyJustPressed(mapMenuKey(MENU_KEY_A))) {
                    if (numFiles == 0 || fileSelection < 0 ||
                            fileSelection >= numFiles)
                        continue;
                    if (flags[fileSelection] & FLAG_DIRECTORY) {
                        if (strcmp(filenames[fileSelection].c_str(), "..") == 0)
                            goto lowerDirectory;
                        fs_chdir(filenames[fileSelection].c_str());
                        readDirectory = true;
                        fileSelection = 1;
                        break;
                    }
                    else {
                        // Copy the result to a new allocation, as the
                        // filename would become unavailable when freed.
                        retval = (char*) malloc(sizeof(char) * (strlen(filenames[fileSelection].c_str()) + 1));
                        strcpy(retval, filenames[fileSelection].c_str());
                        goto end;
                    }
                }
                else if (keyJustPressed(mapMenuKey(MENU_KEY_B))) {
lowerDirectory:
                    // Select this directory when going up
                    fs_getcwd(cwd, MAX_FILENAME_LEN);
                    char parentPath[MAX_FILENAME_LEN];
                    char parentMatch[MAX_FILENAME_LEN];
                    if (fileChooserParentInfo(cwd,
                                              parentPath, sizeof(parentPath),
                                              parentMatch,
                                              sizeof(parentMatch))) {
                        matchFile = parentMatch;
                        fs_chdir(parentPath);
                        readDirectory = true;
                    }
                    break;
                }
                else if (keyPressedAutoRepeat(mapMenuKey(MENU_KEY_UP))) {
                    if (fileSelection > 0) {
                        fileSelection--;
                        updateScrollUp();
                        break;
                    }
                }
                else if (keyPressedAutoRepeat(mapMenuKey(MENU_KEY_DOWN))) {
                    if (numFiles > 0 && fileSelection < numFiles-1) {
                        fileSelection++;
                        updateScrollDown();
                        break;
                    }
                }
                else if (keyPressedAutoRepeat(mapMenuKey(MENU_KEY_RIGHT))) {
                    if (numFiles == 0)
                        continue;
                    fileSelection += filesPerPage/2;
                    updateScrollDown();
                    break;
                }
                else if (keyPressedAutoRepeat(mapMenuKey(MENU_KEY_LEFT))) {
                    if (numFiles == 0)
                        continue;
                    fileSelection -= filesPerPage/2;
                    updateScrollUp();
                    break;
                }
                else if (keyJustPressed(mapMenuKey(MENU_KEY_Y))) {
                    if (canQuit) {
                        retval = NULL;
                        goto end;
                    }
                }
            }
        }
    }
end:
    clearConsole();
#ifdef DS
    consoleSelectedRow = -1;
    setBackdropColorSub(RGB15(0,0,0)); // Sometimes needed to un-blueify the screen
#endif
    /*
#ifdef _3DS
    consoleSetScreen((gfxScreen_t)!gameScreen);
#endif
    */
    fileChooserOn = false;
#ifdef DS
    updateScreens(true);
#endif

    return retval;
}

bool isFileChooserOn() {
    return fileChooserOn;
}

bool promptRetrySaveOpen() {
#ifdef DS
    // Use the chooser's screen routing even for scaled or single-screen autoload.
    fileChooserOn = true;
    setPrintConsole(menuConsole);
    updateScreens(true);
    clearConsole();
    iprintfColored(CONSOLE_COLOR_LIGHT_YELLOW, "%s\n", tr("Cannot open save file."));
    iprintfColored(CONSOLE_COLOR_WHITE, "%s", tr("A: Retry   B: Choose ROM"));
    const int retry = mapMenuKey(MENU_KEY_A);
    const int cancel = mapMenuKey(MENU_KEY_B);
    forceReleaseKey(retry | cancel);
    do {
        system_checkPolls();
        system_waitForVBlank();
        inputUpdateVBlank();
    } while (!keyJustPressed(retry | cancel));
    const bool again = !keyJustPressed(cancel);
    forceReleaseKey(retry | cancel);
    clearConsole();
    fileChooserOn = false;
    return again;
#else
    return false;
#endif
}

void setFileChooserMatchFile(const char* filename) {
    matchFile = filename;
}


void saveFileChooserState(FileChooserState* state) {
    char cwd[MAX_FILENAME_LEN];
    fs_getcwd(cwd, MAX_FILENAME_LEN);
    state->selection = fileSelection;
    state->directory = cwd;
}
void loadFileChooserState(FileChooserState* state) {
    fileSelection = state->selection;
    fs_chdir(state->directory.c_str());
}
