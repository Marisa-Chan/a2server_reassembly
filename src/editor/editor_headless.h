#pragma once

#include <cstdint>

class CDocTemplate;
class CFrameWnd;

// Scripted, windowless mode used to check the browser port of the editor
// against this build: `rea2mep -headless <script.txt> [-out <dir>]`.
// No retail counterpart; inert unless `-headless` is on the command line.
// Spec: a2/web-editor/ORACLE_SPEC.md.
namespace EditorHeadless {

// True when `-headless` is on the command line.
bool DetectCommandLine();

// Runs the script and exits the process when `-headless` was given; returns
// immediately otherwise.
void RunIfRequested();

// Bring-up failed: when headless, logs the reason and exits with code 3.
// Returns false otherwise, and the caller shows its own message box.
bool FailBringUp(const char* message);

// Message box rerouted from CWinApp::DoMessageBox. When headless, appends the
// text to the log, sets *result and returns true. The one box the editor
// aborts the process right after (a file it cannot load) is left by exception
// instead, so the verb fails and the run goes on.
bool LogMessageBox(const char* text, uint32_t type, int32_t* result);

// The loader drops the sacks of a map opened with shift held. The runner has
// no keyboard of its own: headless never reports the key down, so whoever is
// typing at the desk cannot change what a script loads.
bool ShiftHeld();

// Reserved seam for the optional GUI automation mode; does nothing today.
void AfterMainFrameCreated(CFrameWnd* main_frame, CDocTemplate* doc_template);

}
