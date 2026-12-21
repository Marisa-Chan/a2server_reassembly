#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "server_controls.h"

class MainWindow;

enum class PumpEventResult {
    kNone,
    kDispatched,
    kQuit,
};

// Swappable presentation / window / event-loop backend for server mode.
// Implementations receive snapshots from ServerControls and dispatch operator
// actions back through ServerControls.
class IServerUI {
public:
    virtual ~IServerUI() = default;

    // Lifecycle
    virtual bool Create(MainWindow* owner, int32_t width, int32_t height) = 0;
    virtual void Destroy() = 0;
    virtual void Show(int32_t cmd_show) = 0;
    virtual void Update() = 0;
    virtual bool IsWindowMinimized() const = 0;
    virtual bool GetClientSize(int32_t* out_width, int32_t* out_height) const = 0;

    // Platform window handle (HWND on Win32, nullptr for non-windowed/headless UIs).
    virtual void* GetNativeHandle() const = 0;

    // Window / console title.
    virtual void SetTitle(const char* text) = 0;

    // Server state presentation (called from ServerTickPump / IdleLoop / log handler).
    virtual void RefreshStatus(const ServerStatusSnapshot& status) = 0;
    virtual void RefreshPlayers(const std::vector<ServerPlayerEntry>& players) = 0;
    virtual void RefreshSelectedPlayerDetails(const ServerPlayerDetails& details) = 0;
    virtual void AppendLogLine(const char* line_cp866, ServerLogCategory category = ServerLogCategory::kGeneric) = 0;
    virtual void PostLogLine(const char* line_cp866, ServerLogCategory category = ServerLogCategory::kGeneric) = 0;
    virtual void SetLogCategory(ServerLogCategory category) = 0;
    virtual ServerLogCategory GetLogCategory() const = 0;

    // Currently selected human player index in the UI list, or -1 if none.
    virtual int32_t GetSelectedPlayerIndex() const = 0;

    // Server options / controls view (e.g. separate dialog or embedded panel).
    virtual void ShowControlsDialog() = 0;
    virtual void CloseControlsDialog() = 0;
    virtual void RefreshControlStates() = 0;

    // Lifecycle notification from the server when graceful shutdown finishes.
    virtual void OnShutdownComplete() = 0;

    // Event loop integration.
    virtual void WakeEventLoop() = 0;
    virtual bool HasPendingEvent() const = 0;
    virtual bool NextEventIsMouseMove() const = 0;
    virtual PumpEventResult PumpOneEvent(uint32_t* out_message, bool wait, bool dispatch_interrupt, bool* out_interrupted) = 0;
};

// Default Win32 server UI backend (main window + ServerControlDialog resource 0x6b).
std::unique_ptr<IServerUI> CreateWin32ServerUI(ServerControls& controls);

// Headless no-op server UI backend (file logging still runs via PostConsoleLine).
std::unique_ptr<IServerUI> CreateNullServerUI();
