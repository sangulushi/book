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

typedef struct _DEVICE_CONTEXT {
    ULONG Version;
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

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject,
                     PUNICODE_STRING RegistryPath)
{
    UNICODE_STRING name = RTL_CONSTANT_STRING(L"\\Device\\CourseCtl");
    UNICODE_STRING sddl =
        RTL_CONSTANT_STRING(L"D:P(A;;GA;;;SY)(A;;GA;;;BA)");
    PDEVICE_OBJECT device = NULL;
    NTSTATUS status;
    ULONG i;

    UNREFERENCED_PARAMETER(RegistryPath);
    for (i=0; i<=IRP_MJ_MAXIMUM_FUNCTION; ++i)
        DriverObject->MajorFunction[i] = CtlUnsupported;
    DriverObject->MajorFunction[IRP_MJ_CREATE] = CtlOpenClose;
    DriverObject->MajorFunction[IRP_MJ_CLEANUP] = CtlOpenClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE] = CtlOpenClose;
    DriverObject->DriverUnload = CtlUnload;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = CtlDeviceControl;

    status = IoCreateDeviceSecure(DriverObject, sizeof(DEVICE_CONTEXT),
              &name, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN,
              FALSE, &sddl, &gClassGuid, &device);
    if (!NT_SUCCESS(status))
        return status;

    ((DEVICE_CONTEXT*)device->DeviceExtension)->Version = 1;
    device->Flags |= DO_BUFFERED_IO;
    status = IoCreateSymbolicLink(&gLink, &name);
    if (!NT_SUCCESS(status)) {
        IoDeleteDevice(device);
        return status;
    }
    device->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
