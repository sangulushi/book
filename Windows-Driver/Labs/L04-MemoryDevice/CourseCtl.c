#include <ntddk.h>
#include <wdmsec.h>

DRIVER_INITIALIZE DriverEntry;
DRIVER_UNLOAD CtlUnload;
DRIVER_DISPATCH CtlOpenClose, CtlUnsupported;

static UNICODE_STRING gLink =
    RTL_CONSTANT_STRING(L"\\DosDevices\\CourseCtl");

/* 课程教学专用 GUID */
static const GUID gClassGuid =
    {0x54141f37,0x1d05,0x476d,
     {0x98,0x91,0xb6,0x6e,0xfb,0x5d,0x89,0x20}};

#define MEMORY_SIZE (64 * 1024)
#define MAX_TRANSFER 4096
typedef struct _DEVICE_CONTEXT {
    ULONG Version;
    KSPIN_LOCK Lock;
    UCHAR Data[MEMORY_SIZE];
} DEVICE_CONTEXT;

NTSTATUS Finish(PIRP Irp, NTSTATUS Status, ULONG_PTR Bytes)
{
    Irp->IoStatus.Status = Status;
    Irp->IoStatus.Information = Bytes;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return Status;  /* 从此不得访问 Irp */
}

NTSTATUS CtlUnsupported(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    UNREFERENCED_PARAMETER(DeviceObject);
    return Finish(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
}

NTSTATUS CtlOpenClose(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(Irp);
    UNREFERENCED_PARAMETER(DeviceObject);
    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL,
               "[Ctl] Major=%02X\n", (ULONG)s->MajorFunction);
    return Finish(Irp, STATUS_SUCCESS, 0);
}

VOID CtlUnload(PDRIVER_OBJECT DriverObject)
{
    IoDeleteSymbolicLink(&gLink);
    if (DriverObject->DeviceObject)
        IoDeleteDevice(DriverObject->DeviceObject);
}

#include "CourseProtocol.h"
DRIVER_DISPATCH CtlDeviceControl;

NTSTATUS CtlDeviceControl(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(Irp);
    ULONG code = s->Parameters.DeviceIoControl.IoControlCode;
    ULONG inLen = s->Parameters.DeviceIoControl.InputBufferLength;
    ULONG outLen = s->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID buf = Irp->AssociatedIrp.SystemBuffer;
    ADD_INPUT input;
    ADD_OUTPUT output;
    ULONG version = 1;
    UNREFERENCED_PARAMETER(DeviceObject);

    switch (code) {
    case IOCTL_COURSE_ADD:
        if (!buf || inLen < sizeof(input) || outLen < sizeof(output))
            return Finish(Irp, STATUS_BUFFER_TOO_SMALL, 0);
        RtlCopyMemory(&input, buf, sizeof(input));
        output.Sum = (LONGLONG)input.A + (LONGLONG)input.B;
        RtlCopyMemory(buf, &output, sizeof(output));
        return Finish(Irp, STATUS_SUCCESS, sizeof(output));
    case IOCTL_COURSE_VERSION:
        if (!buf || outLen < sizeof(version))
            return Finish(Irp, STATUS_BUFFER_TOO_SMALL, 0);
        RtlCopyMemory(buf, &version, sizeof(version));
        return Finish(Irp, STATUS_SUCCESS, sizeof(version));
    default:
        return Finish(Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
    }
}

DRIVER_DISPATCH CtlReadWrite;

NTSTATUS CtlReadWrite(PDEVICE_OBJECT DeviceObject, PIRP Irp)
{
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(Irp);
    DEVICE_CONTEXT* c = (DEVICE_CONTEXT*)DeviceObject->DeviceExtension;
    BOOLEAN read = (s->MajorFunction == IRP_MJ_READ);
    LONGLONG offset = read ? s->Parameters.Read.ByteOffset.QuadPart
                           : s->Parameters.Write.ByteOffset.QuadPart;
    ULONG len = read ? s->Parameters.Read.Length :
                       s->Parameters.Write.Length;
    PVOID buf = Irp->AssociatedIrp.SystemBuffer;
    KIRQL oldIrql;

    if (offset < 0 || (ULONGLONG)offset > MEMORY_SIZE ||
        len > MAX_TRANSFER ||
        (ULONGLONG)len > MEMORY_SIZE - (ULONGLONG)offset)
        return Finish(Irp, STATUS_INVALID_PARAMETER, 0);
    if (len == 0) return Finish(Irp, STATUS_SUCCESS, 0);
    if (!buf) return Finish(Irp, STATUS_INVALID_PARAMETER, 0);

    KeAcquireSpinLock(&c->Lock, &oldIrql);
    if (read) RtlCopyMemory(buf, c->Data+(SIZE_T)offset, len);
    else RtlCopyMemory(c->Data+(SIZE_T)offset, buf, len);
    KeReleaseSpinLock(&c->Lock, oldIrql);

    return Finish(Irp, STATUS_SUCCESS, len);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject,
                     PUNICODE_STRING RegistryPath)
{
    UNICODE_STRING name = RTL_CONSTANT_STRING(L"\\Device\\CourseCtl");
    UNICODE_STRING sddl =
        RTL_CONSTANT_STRING(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)");
    PDEVICE_OBJECT device = NULL;
    NTSTATUS status;
    ULONG i;
    DEVICE_CONTEXT* context;

    UNREFERENCED_PARAMETER(RegistryPath);
    for (i=0; i<=IRP_MJ_MAXIMUM_FUNCTION; ++i)
        DriverObject->MajorFunction[i] = CtlUnsupported;
    DriverObject->MajorFunction[IRP_MJ_CREATE] = CtlOpenClose;
    DriverObject->MajorFunction[IRP_MJ_CLEANUP] = CtlOpenClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = CtlOpenClose;
    DriverObject->MajorFunction[IRP_MJ_READ] = CtlReadWrite;
    DriverObject->MajorFunction[IRP_MJ_WRITE] = CtlReadWrite;
    DriverObject->DriverUnload = CtlUnload;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = CtlDeviceControl;

    status = IoCreateDeviceSecure(DriverObject, sizeof(DEVICE_CONTEXT),
              &name, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN,
              FALSE, &sddl, &gClassGuid, &device);
    if (!NT_SUCCESS(status))
        return status;

    context = (DEVICE_CONTEXT*)device->DeviceExtension;
    context->Version = 1;
    KeInitializeSpinLock(&context->Lock);
    RtlZeroMemory(context->Data, sizeof(context->Data));
    device->Flags |= DO_BUFFERED_IO;
    status = IoCreateSymbolicLink(&gLink, &name);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(device);
        return status;
    }
    device->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
