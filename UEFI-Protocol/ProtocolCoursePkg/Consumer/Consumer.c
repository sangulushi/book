#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/CourseCounter.h>

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS               Status;
  COURSE_COUNTER_PROTOCOL  *Counter;
  UINT32                   Value;
  UINTN                    Index;

  (VOID)ImageHandle;
  (VOID)SystemTable;
  Counter = NULL;

  Status = gBS->LocateProtocol (
                  &gCourseCounterProtocolGuid,
                  NULL,
                  (VOID **)&Counter
                  );
  if (EFI_ERROR (Status)) {
    Print (L"Consumer locate: %r\n", Status);
    return Status;
  }

  if (Counter == NULL ||
      Counter->Revision != COURSE_COUNTER_REVISION ||
      Counter->Read == NULL) {
    Print (L"Unsupported interface or revision\n");
    return EFI_UNSUPPORTED;
  }

  for (Index = 0; Index < 2; ++Index) {
    Status = Counter->Read (Counter, &Value);
    if (EFI_ERROR (Status)) {
      Print (L"Consumer read: %r\n", Status);
      return Status;
    }
    Print (L"Counter = %u\n", Value);
  }

  // No retained pointers after application return.
  return EFI_SUCCESS;
}
