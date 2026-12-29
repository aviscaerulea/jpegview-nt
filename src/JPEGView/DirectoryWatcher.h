#pragma once

// Watcher thread for a directory. Sends the two messages WM_DISPLAYED_FILE_CHANGED_ON_DISK and WM_ACTIVE_DIRECTORY_FILELIST_CHANGED
// to the specified window.
class CDirectoryWatcher {
public:
	// The messages are sent to the specified target window.
	CDirectoryWatcher(HWND hTargetWindow);
	virtual ~CDirectoryWatcher(void);

	void SetCurrentFile(LPCTSTR fileName);
	// bRestart forces watching the directory anew even if its name has not changed (it may have been deleted and created again)
	void SetCurrentDirectory(LPCTSTR directoryName, bool bRestart = false);

	// Kindly terminates the thread by setting the m_terminateEvent
	void Terminate();
	// First tries to terminate the thread by setting m_terminateEvent, when no reaction -> kills the thread
	void Abort();

private:
	CRITICAL_SECTION m_lock;
	HANDLE m_terminateEvent; // Event to terminate the thread
	HANDLE m_newDirectoryEvent; // New directory needs to be watched
	HANDLE m_hThread; // watchdog thread
	HWND m_hTargetWindow;
	bool m_bTerminate;

	CString m_sCurrentDirectory;
	CString m_sCurrentFile;
	BOOL m_bModificationTimeValid;
	FILETIME m_modificationTimeCurrentFile;

	static void  __cdecl ThreadFunc(void* arg);
};
