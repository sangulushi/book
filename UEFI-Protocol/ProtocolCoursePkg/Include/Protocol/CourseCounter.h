#ifndef COURSE_COUNTER_PROTOCOL_H_
#define COURSE_COUNTER_PROTOCOL_H_

#include <Uefi.h>

#define COURSE_COUNTER_REVISION 1U

typedef struct _COURSE_COUNTER_PROTOCOL COURSE_COUNTER_PROTOCOL;

typedef
EFI_STATUS
(EFIAPI *COURSE_COUNTER_READ)(
  IN  COURSE_COUNTER_PROTOCOL  *This,
  OUT UINT32                   *Value
  );

struct _COURSE_COUNTER_PROTOCOL {
  UINT32              Revision;
  COURSE_COUNTER_READ Read;
};

extern EFI_GUID gCourseCounterProtocolGuid;

#endif
