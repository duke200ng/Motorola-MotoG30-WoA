/*++
      Copyright (c) Microsoft Corporation. All Rights Reserved.
      Sample code. Dealpoint ID #843729.

      Module Name:

            rmiinternal.c

      Abstract:

            Contains Synaptics initialization code

      Environment:

            Kernel mode

      Revision History:

--*/

#include <Cross Platform Shim\compat.h>
#include <spb.h>
#include <report.h>
#include <nt36675\ntinternal.h>
#include <nt36675\ntfwupdate.h>
#include "holdfilter.h"
#include <ntinternal.tmh>

NTSTATUS
NT36XBuildFunctionsTable(
      IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
      IN SPB_CONTEXT* SpbContext
)
{
      UNREFERENCED_PARAMETER(SpbContext);
      UNREFERENCED_PARAMETER(ControllerContext);

      return STATUS_SUCCESS;
}

NTSTATUS
NT36XChangePage(
      IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
      IN SPB_CONTEXT* SpbContext,
      IN int DesiredPage
)
{
      UNREFERENCED_PARAMETER(SpbContext);
      UNREFERENCED_PARAMETER(ControllerContext);
      UNREFERENCED_PARAMETER(DesiredPage);

      return STATUS_SUCCESS;
}

NTSTATUS
NT36XConfigureFunctions(
      IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
      IN SPB_CONTEXT* SpbContext
)
{
    NT36X_CONTROLLER_CONTEXT* controller;
    controller = (NT36X_CONTROLLER_CONTEXT*)ControllerContext;
    
    LARGE_INTEGER delay = { 0 };

    unsigned char dataBuffer[7] = { 0, 0, 0, 0, 0, 0, 0 };
    
    delay.QuadPart = RELATIVE(MILLISECONDS(10));
    KeDelayExecutionThread(KernelMode, TRUE, &delay);

    NvtReadTrimId(controller->FxDevice, SpbContext);
    NVTLoadFirmwareFile(controller->FxDevice, SpbContext);

    UNREFERENCED_PARAMETER(dataBuffer);


    return STATUS_SUCCESS;
}

struct nt36675_abs_object {
    unsigned short x;
    unsigned short y;
    unsigned short z;
    unsigned char tm;
};

#define TOUCH_MAX_FINGER_NUM 10

NTSTATUS
NT36XGetObjectStatusFromControllerF12(
      IN VOID* ControllerContext,
      IN SPB_CONTEXT* SpbContext,
      IN DETECTED_OBJECTS* Data
)
/*++

Routine Description:

      This routine reads raw touch messages from hardware. If there is
      no touch data available (if a non-touch interrupt fired), the
      function will not return success and no touch data was transferred.

Arguments:

      ControllerContext - Touch controller context
      SpbContext - A pointer to the current i2c context
      Data - A pointer to any returned F11 touch data

Return Value:

      NTSTATUS, where only success indicates data was returned

--*/
{
    NTSTATUS status;
    NT36X_CONTROLLER_CONTEXT* controller;
    controller = (NT36X_CONTROLLER_CONTEXT*)ControllerContext;

    struct nt36675_abs_object objd = { 0, 0, 0, 0 };
    struct nt36675_abs_object* obj = &objd;

    //enable TchTranslateToDisplayCoordinates in report.c

    unsigned char input_id = 0;
    unsigned char point[65];
    unsigned int ppos = 0;
    int i = 0;
    
    unsigned char pen_format_id = 0;
    unsigned short pen_x = 0;
    unsigned short pen_y = 0;
    unsigned short pen_pressure = 0;
    //unsigned short pen_distance = 0;
    char pen_tilt_x = 0;
    char pen_tilt_y = 0;
    unsigned char pen_btn1 = 0;

    unsigned short max_x = NT36525_MAX_X, max_y = NT36525_MAX_Y;

    if (!gNvtReady) {
        status = STATUS_DEVICE_NOT_READY;
        goto exit;
    }

    status = SpbReadDataSynchronously(SpbContext, 0, point, sizeof(point), TRUE);

    if (!NT_SUCCESS(status))
    {
        Trace(
            TRACE_LEVEL_ERROR,
            TRACE_INTERRUPT,
            "Error reading finger status data - 0x%08lX",
            status);

        goto exit;
    }

    {
        static ULONG irqs = 0;
        if (++irqs <= 20 || (irqs & 63) == 0) {
            NvtDiag(controller->FxDevice, L"NvtIrqCount", irqs);
            NvtDiagBin(controller->FxDevice, L"NvtLastPoint", point, 16);
        }
    }

    for (i = 0; i < TOUCH_MAX_FINGER_NUM; i++) {
        ppos = 6 * i;
        input_id = point[ppos + 0] >> 3;
        if ((input_id == 0) || (input_id > TOUCH_MAX_FINGER_NUM))
            continue;

        if (((point[ppos] & 0x07) == 0x01) ||
            ((point[ppos] & 0x07) == 0x02)) {
            obj->x = (point[ppos + 1] << 4) +
                (point[ppos + 3] >> 4);
            obj->y = (point[ppos + 2] << 4) +
                (point[ppos + 3] & 0xf);
            if ((obj->x > max_x) ||
                (obj->y > max_y))
                continue;

            obj->tm = point[ppos + 4];
            if (obj->tm == 0)
                obj->tm = 1;

            obj->z = point[ppos + 5];
            // if (i < 2) {
            // 	obj->z += point[i + 63] << 8;
            // 	if (obj->z > TOUCH_MAX_PRESSURE)
            // 		obj->z = TOUCH_MAX_PRESSURE;
            // }

            Data->States[input_id-1] = OBJECT_STATE_FINGER_PRESENT_WITH_ACCURATE_POS;

            Trace(
                TRACE_LEVEL_ERROR,
                TRACE_INTERRUPT,
                "TOUCH x: %d, y:%d",
                obj->x, obj->y);

            Data->Positions[input_id-1].X = obj->x;
            Data->Positions[input_id-1].Y = obj->y;
            //printf("x:%d y:%d point:%d\n", (int)obj->x, (int)obj->y, finger_cnt);
        }
    }
    
    {
        static HOLD_STATE hold;
        unsigned char down[HOLD_SLOTS];
        int hx[HOLD_SLOTS], hy[HOLD_SLOTS];
        for (i = 0; i < HOLD_SLOTS; i++) {
            down[i] = Data->States[i] == OBJECT_STATE_FINGER_PRESENT_WITH_ACCURATE_POS;
            hx[i] = Data->Positions[i].X; hy[i] = Data->Positions[i].Y;
        }
        i = HoldUpdate(&hold, KeQueryInterruptTime() / 10000, down, hx, hy);
        if (i) {
            NvtDiagBin(controller->FxDevice, L"NvtHoldLog", hold.Rec, sizeof(hold.Rec));
            NvtDiag(controller->FxDevice, L"NvtHoldCount", hold.Count);
            NvtDiag(controller->FxDevice, L"NvtRepeats", (ULONG)gNvtRepeats);
        }
        for (i = 0; i < HOLD_SLOTS; i++) if (down[i]) { Data->Positions[i].X = hx[i]; Data->Positions[i].Y = hy[i]; }
    }

    UNREFERENCED_PARAMETER(pen_format_id);
    UNREFERENCED_PARAMETER(pen_x);
    UNREFERENCED_PARAMETER(pen_y);
    UNREFERENCED_PARAMETER(pen_pressure);
    UNREFERENCED_PARAMETER(pen_tilt_x);
    UNREFERENCED_PARAMETER(pen_tilt_y);
    UNREFERENCED_PARAMETER(pen_btn1);

exit:
    return status;
}

NTSTATUS
TchServiceObjectInterrupts(
      IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
      IN SPB_CONTEXT* SpbContext,
      IN PREPORT_CONTEXT ReportContext
)
{
      NTSTATUS status = STATUS_SUCCESS;
      DETECTED_OBJECTS data;

      RtlZeroMemory(&data, sizeof(data));

      //
      // See if new touch data is available
      //
      status = NT36XGetObjectStatusFromControllerF12(
            ControllerContext,
            SpbContext,
            &data
      );

      if (!NT_SUCCESS(status))
      {
            Trace(
                  TRACE_LEVEL_VERBOSE,
                  TRACE_SAMPLES,
                  "No object data to report - 0x%08lX",
                  status);

            goto exit;
      }

      status = ReportObjects(
            ReportContext,
            data);

      if (!NT_SUCCESS(status))
      {
            Trace(
                  TRACE_LEVEL_VERBOSE,
                  TRACE_SAMPLES,
                  "Error while reporting objects - 0x%08lX",
                  status);

            goto exit;
      }

exit:
      return status;
}


NTSTATUS
NT36XServiceInterrupts(
      IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
      IN SPB_CONTEXT* SpbContext,
      IN PREPORT_CONTEXT ReportContext
)
{
      NTSTATUS status = STATUS_SUCCESS;

      TchServiceObjectInterrupts(ControllerContext, SpbContext, ReportContext);

      return status;
}

NTSTATUS
NT36XSetReportingFlagsF12(
    IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
    IN SPB_CONTEXT* SpbContext,
    IN UCHAR NewMode,
    OUT UCHAR* OldMode
)
{
      UNREFERENCED_PARAMETER(SpbContext);
      UNREFERENCED_PARAMETER(ControllerContext);
      UNREFERENCED_PARAMETER(NewMode);
      UNREFERENCED_PARAMETER(OldMode);

      return STATUS_SUCCESS;
}

NTSTATUS
NT36XChangeChargerConnectedState(
    IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
    IN SPB_CONTEXT* SpbContext,
    IN UCHAR ChargerConnectedState
)
{
      UNREFERENCED_PARAMETER(SpbContext);
      UNREFERENCED_PARAMETER(ControllerContext);
      UNREFERENCED_PARAMETER(ChargerConnectedState);

      return STATUS_SUCCESS;
}

NTSTATUS
NT36XChangeSleepState(
    IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
    IN SPB_CONTEXT* SpbContext,
    IN UCHAR SleepState
)
{
      UNREFERENCED_PARAMETER(SpbContext);
      UNREFERENCED_PARAMETER(ControllerContext);
      UNREFERENCED_PARAMETER(SleepState);

      return STATUS_SUCCESS;
}

NTSTATUS
NT36XGetFirmwareVersion(
    IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
    IN SPB_CONTEXT* SpbContext
)
{
      UNREFERENCED_PARAMETER(SpbContext);
      UNREFERENCED_PARAMETER(ControllerContext);

      return STATUS_SUCCESS;
}

NTSTATUS
NT36XCheckInterrupts(
    IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
    IN SPB_CONTEXT* SpbContext,
    IN ULONG* InterruptStatus
)
{
      UNREFERENCED_PARAMETER(SpbContext);
      UNREFERENCED_PARAMETER(ControllerContext);
      UNREFERENCED_PARAMETER(InterruptStatus);

      return STATUS_SUCCESS;
}

NTSTATUS
NT36XConfigureInterruptEnable(
    IN NT36X_CONTROLLER_CONTEXT* ControllerContext,
    IN SPB_CONTEXT* SpbContext
)
{
      UNREFERENCED_PARAMETER(SpbContext);
      UNREFERENCED_PARAMETER(ControllerContext);

      return STATUS_SUCCESS;
}
