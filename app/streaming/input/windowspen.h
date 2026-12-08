#pragma once

#include <cstdint>
#include <windows.h>
#include <commctrl.h>
#include "windowstouchmetadata.h"

class Session;

class WindowsPenInput {
public:
    explicit WindowsPenInput(Session& session);
    ~WindowsPenInput();
    void attach();
    void cancel();
    WindowsTouchMetadata touch;

private:
    static LRESULT CALLBACK windowProc(HWND window, UINT msg, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR data);
    bool handle(UINT message, UINT32 pointer);
    void mouseButtons(unsigned buttons);
    Session& session;
    HWND window = nullptr;
    UINT32 remoteId = 0, localId = 0, cancelledId = 0;
    bool remote = false, contact = false, native = false;
    unsigned mouseMask = 0, lastPenButtons = 0;
};
