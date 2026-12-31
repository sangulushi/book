#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/BlockIo.h>

#define COURSE_MAX_IO_SIZE (1024U * 1024U)

// Read one logical block from a whole-disk interface.
// Do not use this teaching app on a production machine.
STATIC
EFI_STATUS
ReadFirstBlock (
  IN EFI_BLOCK_IO_PROTOCOL *BlockIo
  )
{
  EFI_STATUS Status;
  UINTN      Alignment;
  UINTN      Size;
  UINTN      Pages;
  UINTN      Index;
  UINT32     MediaId;
  UINT8      *Buffer;

  if (BlockIo == NULL || BlockIo->Media == NULL ||
      BlockIo->ReadBlocks == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  if (!BlockIo->Media->MediaPresent) {
    return EFI_NO_MEDIA;
  }
  if (BlockIo->Media->LogicalPartition) {
    return EFI_UNSUPPORTED;
  }

  Size      = BlockIo->Media->BlockSize;
  MediaId   = BlockIo->Media->MediaId;
  Alignment = BlockIo->Media->IoAlign;
  if (Size == 0 || Size > COURSE_MAX_IO_SIZE ||
      Alignment > COURSE_MAX_IO_SIZE) {
    return EFI_UNSUPPORTED;
  }
  if (Alignment > 1 && (Alignment & (Alignment - 1)) != 0) {
    return EFI_UNSUPPORTED;
  }
  if (Alignment < EFI_PAGE_SIZE) {
    Alignment = EFI_PAGE_SIZE;
  }

  Pages = EFI_SIZE_TO_PAGES (Size);
  Buffer = AllocateAlignedPages (Pages, Alignment);
  if (Buffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = BlockIo->ReadBlocks (
                      BlockIo, MediaId, 0, Size, Buffer
                      );
  if (!EFI_ERROR (Status)) {
    Print (L"  LBA0 first bytes:");
    for (Index = 0; Index < Size && Index < 16; ++Index) {
      Print (L" %02x", (UINT32)Buffer[Index]);
    }
    Print (L"\n");
  }
  FreeAlignedPages (Buffer, Pages);
  return Status;
}

EFI_STATUS
EFIAPI
UefiMain (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS                    Status;
  EFI_GRAPHICS_OUTPUT_PROTOCOL  *Gop;
  EFI_BLOCK_IO_PROTOCOL         *BlockIo;
  EFI_HANDLE                    *Handles;
  UINTN                         Count;
  UINTN                         Index;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Gop = NULL;
  Status = gBS->LocateProtocol (
                  &gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop
                  );
  if (!EFI_ERROR (Status) && Gop != NULL && Gop->Mode != NULL &&
      Gop->Mode->Info != NULL) {
    Print (L"GOP: %u x %u\n",
           Gop->Mode->Info->HorizontalResolution,
           Gop->Mode->Info->VerticalResolution);
  } else {
    Print (L"GOP unavailable or mode not initialized: %r\n", Status);
  }

  Count = 0;
  Handles = NULL;
  Status = gBS->LocateHandleBuffer (
                  ByProtocol, &gEfiBlockIoProtocolGuid, NULL,
                  &Count, &Handles
                  );
  if (EFI_ERROR (Status)) {
    Print (L"Block I/O enumeration: %r\n", Status);
    return Status;
  }

  Print (L"Block I/O handles: %Lu\n", (UINT64)Count);
  for (Index = 0; Index < Count; ++Index) {
    BlockIo = NULL;
    Status = gBS->HandleProtocol (
                    Handles[Index], &gEfiBlockIoProtocolGuid, (VOID **)&BlockIo
                    );
    if (EFI_ERROR (Status) || BlockIo == NULL || BlockIo->Media == NULL) {
      Print (L"Handle %p: no usable Block I/O (%r)\n",
             Handles[Index], Status);
      continue;
    }

    Print (L"Handle %p: block=%u lastLba=%Lu align=%u present=%u partition=%u readonly=%u\n",
           Handles[Index], BlockIo->Media->BlockSize, (UINT64)BlockIo->Media->LastBlock,
           BlockIo->Media->IoAlign, (UINT32)BlockIo->Media->MediaPresent,
           (UINT32)BlockIo->Media->LogicalPartition, (UINT32)BlockIo->Media->ReadOnly);

    if (BlockIo->Media->MediaPresent && !BlockIo->Media->LogicalPartition) {
      Status = ReadFirstBlock (BlockIo);
      Print (L"  ReadBlocks status: %r\n", Status);
    }
  }

  if (Handles != NULL) {
    FreePool (Handles);
  }

  // Enumeration succeeded. Per-device read results are printed individually.
  return EFI_SUCCESS;
}
