#include "windows.h"

struct mon_thread_args {
	char path[1024];
	DWORD ptid;
};

static const char *dirname(const char *path)
{
	static char dir[1024];
	char *c = dir;
	char *sep = NULL;

	strcpy(dir, path);
	while (*c) {
		if (*c == '\\')
			sep = c;
		c++;
	}

	if (sep)
		*sep = 0;

	return dir;
}

static uint64_t mtime(const char *path)
{
    FILETIME time;
    HANDLE fh = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);

    /* --- FIX START: Handle error instead of crashing --- */
    if (fh == INVALID_HANDLE_VALUE) {
        // Optional: Print why it failed (helps debugging)
        // printf("[Warning] mtime could not open '%s' (Error: %lu)\n", path, GetLastError());
        return 0; // Return 0 to indicate "no time available"
    }
    /* --- FIX END --- */

    GetFileTime(fh, NULL, NULL, &time);

    CloseHandle(fh);

    return (uint64_t)time.dwHighDateTime << 32 | time.dwLowDateTime;
}

//static uint64_t mtime(const char *path)
//{
	//FILETIME time;
	//HANDLE fh = CreateFile(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	//assert (fh != INVALID_HANDLE_VALUE);

	//GetFileTime(fh, NULL, NULL, &time);

	//CloseHandle(fh);

	//return (uint64_t)time.dwHighDateTime << 32 | time.dwLowDateTime;
//}

static DWORD WINAPI mon_thread(void *arg)
{
    struct mon_thread_args *args = arg;
    
    /* --- FIX START: Manually extract directory --- */
    char dir[1024]; // Allocate a safe local buffer
    strcpy(dir, args->path);

    // Find the last slash (handles both Windows '\' and Unix '/')
    char *last_slash = strrchr(dir, '\\');
    char *last_forward = strrchr(dir, '/');
    if (last_forward > last_slash) last_slash = last_forward;

    if (last_slash) {
        *last_slash = '\0'; // Cut the string at the slash to get the folder
    } else {
        strcpy(dir, ".");   // If no slash, the file is in the current directory
    }
    /* --- FIX END --- */

    /* Now 'dir' contains a valid folder path for Windows to watch */
    HANDLE mon = FindFirstChangeNotificationA(dir, FALSE, FILE_NOTIFY_CHANGE_LAST_WRITE);

    // If this still fails, we print the path to debug before crashing
    if (mon == INVALID_HANDLE_VALUE) {
        printf("[Error] Failed to watch directory: %s (Error Code: %lu)\n", dir, GetLastError());
    }
    assert(mon != INVALID_HANDLE_VALUE);

    uint64_t last_time = mtime(args->path);

    while (1) {
        uint64_t time;

        assert(WaitForSingleObject(mon, INFINITE) == WAIT_OBJECT_0);
        FindNextChangeNotification(mon);

        Sleep(100); /* Ugly hack to accommodate editors (e.g vim) which unlink the file before recreating it. */
        time = mtime(args->path);

        if (last_time != time)
            PostThreadMessage(args->ptid, WM_FILE_UPDATED, 0, 0);

        last_time = time;
    }
}

//static DWORD WINAPI mon_thread(void *arg)
//{
	//struct mon_thread_args *args = arg;
	//const char *dir = dirname(args->path);


	///* Monitor the parent directory. */
	//HANDLE mon = FindFirstChangeNotificationA(dir, FALSE, FILE_NOTIFY_CHANGE_LAST_WRITE);

	//assert (mon != INVALID_HANDLE_VALUE);

	//uint64_t last_time = mtime(args->path);

	//while (1) {
		//uint64_t time;

		//assert(WaitForSingleObject(mon, INFINITE) == WAIT_OBJECT_0);
		//FindNextChangeNotification(mon);

		//Sleep(100); /* Ugly hack to accommodate editors (e.g vim) which unlink the file before recreating it. */
		//time = mtime(args->path);

		//if (last_time != time)
			//PostThreadMessage(args->ptid, WM_FILE_UPDATED, 0, 0);

		//last_time = time;
	//}
//}

/*
 * Monitors the supplied path and posts WM_FILE_UPDATED to
 * the calling thread's message queue if the file is modified.
 */

void wn_monitor_file(const char *path)
{
	int ret;
	struct mon_thread_args *args = malloc(sizeof(struct mon_thread_args));

	ret = GetFullPathNameA(path, sizeof args->path, args->path, NULL);

	assert(ret);

	args->ptid = GetCurrentThreadId();
	snprintf(args->path, sizeof args->path, "%s", path);

	CreateThread(0, 0, mon_thread, args, 0, NULL);
}
