/* Read-only battery-class/private-IOCTL acceptance client. No setters. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <poclass.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "charge_limit_ioctl.h"
#include "telemetry_ioctl.h"

_Static_assert(sizeof(BATTERY_STATUS) == 16, "battery status ABI");
_Static_assert(sizeof(BATTERY_WAIT_STATUS) == 20, "wait status ABI");
_Static_assert(sizeof(BATTERY_QUERY_INFORMATION) == 12, "query ABI");
_Static_assert(sizeof(SWBAT_CHARGE_LIMIT_STATUS) == 44, "private limit ABI");
_Static_assert(sizeof(SWBAT_TELEMETRY_STATUS) == 40, "telemetry ABI");

static DWORD query(HANDLE file, DWORD code, void *input, DWORD input_size,
                   void *output, DWORD output_size, DWORD *bytes)
{
    OVERLAPPED operation = {0};
    operation.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!operation.hEvent) return GetLastError();
    *bytes = 0;
    BOOL ok = DeviceIoControl(file, code, input, input_size, output,
                              output_size, bytes, &operation);
    DWORD error = ok ? ERROR_SUCCESS : GetLastError();
    if (!ok && error == ERROR_IO_PENDING) {
        DWORD wait = WaitForSingleObject(operation.hEvent, 12000);
        if (wait != WAIT_OBJECT_0) {
            CancelIoEx(file, &operation);
            // Never leave a pending request referring to this stack frame.
            if (WaitForSingleObject(operation.hEvent, 5000) != WAIT_OBJECT_0)
                ExitProcess(124);
            GetOverlappedResult(file, &operation, bytes, FALSE);
            error = ERROR_TIMEOUT;
        } else {
            ok = GetOverlappedResult(file, &operation, bytes, FALSE);
            error = ok ? ERROR_SUCCESS : GetLastError();
        }
    }
    CloseHandle(operation.hEvent);
    return error;
}

static int no_device(DWORD error)
{
    return error == ERROR_NO_SUCH_DEVICE || error == ERROR_FILE_NOT_FOUND;
}

static int small_buffer(DWORD error)
{
    return error == ERROR_INSUFFICIENT_BUFFER || error == ERROR_MORE_DATA;
}

static DWORD sample(unsigned index, int boundaries)
{
    const char *stage = "open";
    DWORD bytes = 0, timeout = 0, tag = 0, kelvin10 = 0, error = 0;
    DWORD invalid_tag_error = 0, small_class_error = 0, small_private_error = 0;
    BATTERY_INFORMATION info = {0};
    BATTERY_STATUS status = {0};
    BATTERY_WAIT_STATUS wait = {0};
    BATTERY_QUERY_INFORMATION request = {0};
    SWBAT_CHARGE_LIMIT_STATUS limit = {0};
    SWBAT_TELEMETRY_STATUS telemetry = {0};
    HANDLE file = CreateFileW(L"\\\\.\\SwitchBattery", GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    if (file == INVALID_HANDLE_VALUE) { error = GetLastError(); goto done; }
#define GET(label, code, in, ins, out, outs) do { \
    stage = label; \
    error = query(file, code, in, ins, out, outs, &bytes); \
    if (error) goto done; \
    if (bytes != (outs)) { error = ERROR_INVALID_DATA; goto done; } \
} while (0)
    GET("tag", IOCTL_BATTERY_QUERY_TAG, &timeout, sizeof(timeout), &tag, sizeof(tag));
    if (!tag) { error = ERROR_INVALID_DATA; goto done; }
    request.BatteryTag = tag;
    request.InformationLevel = BatteryInformation;
    GET("information", IOCTL_BATTERY_QUERY_INFORMATION, &request, sizeof(request), &info, sizeof(info));
    if (!(info.Capabilities & BATTERY_CAPACITY_RELATIVE) || info.FullChargedCapacity != 100) {
        error = ERROR_INVALID_DATA; goto done;
    }
    wait.BatteryTag = tag;
    // Timeout zero requests an immediate current sample, with no status wait.
    GET("status", IOCTL_BATTERY_QUERY_STATUS, &wait, sizeof(wait), &status, sizeof(status));
    if (status.Capacity > 100 || status.Voltage < 2500 || status.Voltage > 5000) {
        error = ERROR_INVALID_DATA; goto done;
    }
    request.InformationLevel = BatteryTemperature;
    GET("temperature", IOCTL_BATTERY_QUERY_INFORMATION, &request, sizeof(request), &kelvin10, sizeof(kelvin10));
    if (kelvin10 < 2000 || kelvin10 > 4000) { error = ERROR_INVALID_DATA; goto done; }
    GET("charge_limit", IOCTL_SWBAT_GET_CHARGE_LIMIT, NULL, 0, &limit, sizeof(limit));
    if (limit.Version != 1 || (limit.LimitCenter != 0 && limit.LimitCenter != 55 && limit.LimitCenter != 85)) {
        error = ERROR_INVALID_DATA; goto done;
    }
    GET("telemetry", IOCTL_SWBAT_GET_TELEMETRY, NULL, 0, &telemetry, sizeof(telemetry));
    if (telemetry.Version != 1 || !(telemetry.Flags & SWBAT_TELEMETRY_VALID) ||
        telemetry.SampleAgeMs > SWBAT_TELEMETRY_MAX_AGE_MS) {
        error = ERROR_INVALID_DATA; goto done;
    }
    if (boundaries) {
        BATTERY_STATUS ignored;
        wait.BatteryTag = tag + 1;
        invalid_tag_error = query(file, IOCTL_BATTERY_QUERY_STATUS, &wait, sizeof(wait),
                                  &ignored, sizeof(ignored), &bytes);
        request.InformationLevel = BatteryInformation;
        unsigned char short_output = 0;
        small_class_error = query(file, IOCTL_BATTERY_QUERY_INFORMATION, &request,
            sizeof(request), &short_output, 1, &bytes);
        small_private_error = query(file, IOCTL_SWBAT_GET_CHARGE_LIMIT, NULL, 0,
            &short_output, 1, &bytes);
        stage = "boundaries";
        if (!no_device(invalid_tag_error) || !small_buffer(small_class_error) ||
            !small_buffer(small_private_error)) error = ERROR_INVALID_DATA;
    }
done:
    if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
    printf("{\"sample\":%u,\"tick_ms\":%llu,\"ok\":%s,\"stage\":\"%s\",\"error\":%lu,"
           "\"tag\":%lu,\"power_state\":%lu,\"capacity\":%lu,\"voltage_mv\":%lu,\"kelvin10\":%lu,"
           "\"limit\":%u,\"reg00\":%u,\"reg01\":%u,\"reg08\":%u,\"limit_flags\":%u,"
           "\"last_apply_status\":%u,\"telemetry_flags\":%u,\"current_ua\":%d,\"power_uw\":%d,"
           "\"sample_age_ms\":%u,\"invalid_tag_error\":%lu,\"small_class_error\":%lu,\"small_private_error\":%lu}\n",
           index,(unsigned long long)GetTickCount64(),error?"false":"true",stage,(unsigned long)error,
           (unsigned long)tag,(unsigned long)status.PowerState,(unsigned long)status.Capacity,
           (unsigned long)status.Voltage,(unsigned long)kelvin10,limit.LimitCenter,
           limit.Reg00InputSrc,limit.Reg01PwrOn,limit.Reg08SysStat,limit.Flags,limit.LastApplyStatus,
           telemetry.Flags,telemetry.CurrentUa,telemetry.PowerUw,telemetry.SampleAgeMs,
           (unsigned long)invalid_tag_error,(unsigned long)small_class_error,(unsigned long)small_private_error);
    fflush(stdout);
    return error;
#undef GET
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "contract")) {
        puts("{\"contract\":true,\"battery_status_bytes\":16,\"wait_bytes\":20,\"query_bytes\":12,\"limit_bytes\":44,\"telemetry_bytes\":40}");
        return 0;
    }
    if (argc == 2 && !strcmp(argv[1], "exit7")) return 7;
    if (argc == 2 && !strcmp(argv[1], "check")) return sample(0, 1) ? 1 : 0;
    if (argc == 3 && !strcmp(argv[1], "observe")) {
        char *end = NULL;
        long seconds = strtol(argv[2], &end, 10);
        if (!end || *end || seconds < 10 || seconds > 60) return 2;
        ULONGLONG deadline = GetTickCount64() + (ULONGLONG)seconds * 1000;
        unsigned total = 0, passed = 0, failed = 0, trailing = 0;
        do {
            if (!sample(total++, 0)) { ++passed; ++trailing; }
            else { ++failed; trailing = 0; }
            Sleep(250);
        } while (GetTickCount64() < deadline);
        printf("{\"summary\":true,\"total\":%u,\"passed\":%u,\"failed\":%u,\"trailing_passed\":%u}\n",
               total,passed,failed,trailing);
        return passed >= 8 && trailing >= 5 ? 0 : 1;
    }
    fputs("usage: battery-protocol-probe contract|exit7|check|observe 10..60\n", stderr);
    return 2;
}
