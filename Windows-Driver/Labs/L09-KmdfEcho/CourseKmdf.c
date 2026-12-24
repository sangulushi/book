#include <ntddk.h>
#include <wdf.h>
#include "CourseProtocol.h"

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD CourseAdd;
EVT_WDF_IO_QUEUE_IO_DEVICE_CONTROL CourseIoctl;

static const GUID CourseInterface =
{0x701bcf6a,0x3e70,0x4c62,{0xaf,0x13,0x46,0xd9,0x5d,0x83,0x06,0x37}};

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject,
                     PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config, CourseAdd);
    return WdfDriverCreate(DriverObject, RegistryPath,
             WDF_NO_OBJECT_ATTRIBUTES, &config, WDF_NO_HANDLE);
}
NTSTATUS CourseAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    WDFDEVICE dev;
    WDF_IO_QUEUE_CONFIG queue;
    NTSTATUS status;
    UNREFERENCED_PARAMETER(Driver);
    WdfDeviceInitSetDeviceType(Init, FILE_DEVICE_UNKNOWN);
    status = WdfDeviceCreate(&Init, WDF_NO_OBJECT_ATTRIBUTES, &dev);
    if (!NT_SUCCESS(status)) return status;
    status = WdfDeviceCreateDeviceInterface(dev, &CourseInterface, NULL);
    if (!NT_SUCCESS(status)) return status;
    WDF_IO_QUEUE_CONFIG_INIT_DEFAULT_QUEUE(&queue, WdfIoQueueDispatchSequential);
    queue.EvtIoDeviceControl = CourseIoctl;
    return WdfIoQueueCreate(dev, &queue, WDF_NO_OBJECT_ATTRIBUTES, WDF_NO_HANDLE);
}
VOID CourseIoctl(WDFQUEUE Queue, WDFREQUEST Request,
                 size_t OutLen, size_t InLen, ULONG Code)
{
    NTSTATUS status;
    PVOID in = NULL, out = NULL;
    ADD_INPUT input;
    ADD_OUTPUT result;
    ULONG_PTR written = 0;
    UNREFERENCED_PARAMETER(Queue);
    UNREFERENCED_PARAMETER(OutLen);
    UNREFERENCED_PARAMETER(InLen);
    if (Code == IOCTL_COURSE_ADD) {
        status = WdfRequestRetrieveInputBuffer(Request, sizeof(input), &in, NULL);
        if (!NT_SUCCESS(status)) goto Done;
        RtlCopyMemory(&input, in, sizeof(input));
        status = WdfRequestRetrieveOutputBuffer(Request, sizeof(result), &out, NULL);
        if (!NT_SUCCESS(status)) goto Done;
        result.Sum = (LONGLONG)input.A + (LONGLONG)input.B;
        RtlCopyMemory(out, &result, sizeof(result));
        written = sizeof(result);
    } else if (Code == IOCTL_COURSE_VERSION) {
        ULONG v = 1;
        status = WdfRequestRetrieveOutputBuffer(Request, sizeof(v), &out, NULL);
        if (!NT_SUCCESS(status)) goto Done;
        RtlCopyMemory(out, &v, sizeof(v));
        written = sizeof(v);
    } else {
        status = STATUS_INVALID_DEVICE_REQUEST;
    }
Done:
    WdfRequestCompleteWithInformation(Request, status, written);
}
