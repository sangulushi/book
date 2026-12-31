#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/CourseCounter.h>

// A deliberately serialized, boot-services-only teaching service.
STATIC UINT32 mValue = 0;

STATIC
EFI_STATUS
EFIAPI
CourseRead (
  IN  COURSE_COUNTER_PROTOCOL *This,
  OUT UINT32                  *Value
  );

STATIC COURSE_COUNTER_PROTOCOL mCounter = {
  COURSE_COUNTER_REVISION,
  CourseRead
};

STATIC
EFI_STATUS
EFIAPI
CourseRead (
  IN  COURSE_COUNTER_PROTOCOL *This,
  OUT UINT32                  *Value
  )
{
  if (This != &mCounter || Value == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  if (mValue == 0xFFFFFFFFU) {
    return EFI_OUT_OF_RESOURCES;
  }

  *Value = ++mValue;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
CourseProviderEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS Status;
  EFI_HANDLE Handle;

  (VOID)SystemTable;
  Handle = ImageHandle;

  Status = gBS->InstallProtocolInterface (
                  &Handle,
                  &gCourseCounterProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &mCounter
                  );

  Print (L"Provider install: %r\n", Status);
  return Status;
}

// Install/uninstall the same interface on the same image handle.
// The lab permits unloading only after synchronous consumers exit.
EFI_STATUS
EFIAPI
CourseProviderUnload (
  IN EFI_HANDLE ImageHandle
  )
{
  EFI_STATUS Status;

  Status = gBS->UninstallProtocolInterface (
                  ImageHandle,
                  &gCourseCounterProtocolGuid,
                  &mCounter
                  );
  Print (L"Provider uninstall: %r\n", Status);

  // Failure is propagated; never unload a still-installed interface.
  return Status;
}
