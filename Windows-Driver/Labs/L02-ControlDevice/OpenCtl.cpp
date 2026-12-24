#include <windows.h>
#include <iostream>
int main()
{
    HANDLE h = CreateFileW(L"\\\\.\\CourseCtl",
        GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        std::cerr << "CreateFile failed: " << GetLastError() << "\n";
        return 1;
    }
    std::cout << "Opened. Press Enter to close.\n";
    std::cin.get();
    CloseHandle(h);
}
