#pragma once
#include <string>

struct FileChooserState {
    int selection;
    std::string directory;
};

char* startFileChooser(const char* extensions[], int numExtensions,
                       bool romExtensions, bool canQuit=false);
bool isFileChooserOn();
bool promptRetrySaveOpen();
void setFileChooserMatchFile(const char* filename); // Auto-select this file in the directory

void saveFileChooserState(FileChooserState* state);
void loadFileChooserState(FileChooserState* state);

extern FileChooserState romChooserState, borderChooserState;
