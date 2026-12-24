#include <windows.h>
#include <iostream>
#include <cstring>

static HANDLE OpenDevice()
{
    return CreateFileW(L"\\\\.\\CourseCtl",
        GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, 0, nullptr);
}

int main()
{
    const char input[] = "hello";
    DWORD bytes = 0;
    HANDLE h = OpenDevice();
    if (h == INVALID_HANDLE_VALUE) {
        std::cerr << "open write: " << GetLastError() << "\n";
        return 1;
    }
    BOOL ok = WriteFile(h, input, sizeof(input), &bytes, nullptr);
    CloseHandle(h);
    if (!ok || bytes != sizeof(input)) {
        std::cerr << "write incomplete\n"; return 2;
    }
    h = OpenDevice();
    if (h == INVALID_HANDLE_VALUE) return 3;
    char output[sizeof(input)]{};
    ok = ReadFile(h, output, sizeof(output), &bytes, nullptr);
    CloseHandle(h);
    if (!ok || bytes != sizeof(output) ||
        std::memcmp(input, output, sizeof(input)) != 0) {
        std::cerr << "read mismatch; inspect actual IRP offset\n";
        return 4;
    }
    std::cout.write(output, sizeof(output)-1);
    std::cout << "\n";
}
