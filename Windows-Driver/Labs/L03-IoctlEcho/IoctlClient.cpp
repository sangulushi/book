#include <windows.h>
#include <winioctl.h>
#include <iostream>
#include "CourseProtocol.h"

int main() {
    HANDLE h = CreateFileW(L"\\\\.\\CourseCtl",
        GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        std::cerr << GetLastError() << "\n"; return 1;
    }
    ADD_INPUT input{100, 23};
    ADD_OUTPUT output{};
    DWORD bytes = 0;
    BOOL ok = DeviceIoControl(h, IOCTL_COURSE_ADD,
        &input, sizeof input, &output, sizeof output, &bytes, nullptr);
    int result = 1;
    if (ok && bytes == sizeof output) {
        std::cout << "Sum=" << output.Sum << ", bytes=" << bytes << "\n";
        result = 0;
    } else if (!ok) {
        std::cerr << "IOCTL failed: " << GetLastError() << "\n";
    } else {
        std::cerr << "Unexpected returned length\n";
    }
    CloseHandle(h);
    return result;
}
