/* SPDX-License-Identifier: GPL-2.0-only
 * Iowa/Aula PortCls power lifecycle. Firmware owns the APE clock/rail handoff;
 * this driver retains that supply, quiesces its own stream/jack work and
 * restores the audio registers it owns. No guessed CAR/PMIC writes on resume.
 */
class CSaB01Power final : public IAdapterPowerManagement {
    LONG References = 1;
    PRESOURCELIST Resources;
    DEVICE_POWER_STATE State = PowerDeviceD0;
    BOOLEAN Saved = FALSE;
    // Same AHUB/I2S/ADMAIF configuration registers programmed by R395AudioTone.
    static constexpr ULONG Registers[] = {0x314,0x320,0x32c,0x700,0x840,0xa40,0xc40,
        0x1014,0x1020,0x1024,0x1064,0x1088,0x10a0,0x10a4,0x10b0};
    ULONG Values[ARRAYSIZE(Registers)]{};
public:
    explicit CSaB01Power(PRESOURCELIST resources) : Resources(resources) { Resources->AddRef(); }
    ~CSaB01Power() { Resources->Release(); }
    STDMETHODIMP_(NTSTATUS) QueryInterface(REFIID iid,PVOID *out) {
        *out=nullptr;
        if (!IsEqualGUIDAligned(iid,IID_IUnknown) && !IsEqualGUIDAligned(iid,IID_IAdapterPowerManagement))
            return STATUS_INVALID_PARAMETER;
        *out=static_cast<IAdapterPowerManagement*>(this);AddRef();return STATUS_SUCCESS;
    }
    STDMETHODIMP_(ULONG) AddRef() { return (ULONG)InterlockedIncrement(&References); }
    STDMETHODIMP_(ULONG) Release() { LONG n=InterlockedDecrement(&References);if(!n)delete this;return (ULONG)n; }
    STDMETHODIMP_(NTSTATUS) QueryPowerChangeState(POWER_STATE value) {
        return value.DeviceState>=PowerDeviceD0 && value.DeviceState<=PowerDeviceD3 ? STATUS_SUCCESS : STATUS_INVALID_PARAMETER;
    }
    STDMETHODIMP_(NTSTATUS) QueryDeviceCapabilities(PDEVICE_CAPABILITIES caps) {
        UNREFERENCED_PARAMETER(caps);return STATUS_SUCCESS;
    }
    STDMETHODIMP_(void) PowerChangeState(POWER_STATE value) {
        PAGED_CODE();
        if (value.DeviceState==State) return;
        SaControlGuard control;
        KIRQL irql;
        if (value.DeviceState!=PowerDeviceD0) {
            // PortCls pauses streams first. Gate all later stream MMIO before
            // joining the jack thread and closing its SPB connection.
            SaJackPause();
            BOOLEAN accessible=SaCheckApe()==15;
            KeAcquireSpinLock(&g_Hw.Lock,&irql);
            Saved=FALSE;
            if (g_Hw.Ready && g_Hw.Ahub && accessible) {
                for(ULONG i=0;i<ARRAYSIZE(Registers);++i) Values[i]=RdAhub(Registers[i]);
                Saved=TRUE;
            }
            g_Hw.Ready=FALSE;
            KeReleaseSpinLock(&g_Hw.Lock,irql);
            NTSTATUS retired=SaAdmaStop();
            if (NT_SUCCESS(retired)) SaReleaseHeld();
            SaTrace(L"AudioSuspendRetireStatus",(ULONG)retired);
            if (g_Hw.Spb) {
                (void)SaCodecWrite(RT5640_SPK_VOL,SA_SPK_VOL|SA_MUTE);
                (void)SaCodecWrite(RT5640_HP_VOL,SA_HP_VOL|SA_MUTE);
            }
            SaJackStop();
        } else {
            NTSTATUS status=STATUS_DEVICE_NOT_READY;
            if (Saved && g_Hw.Ahub && g_Hw.Adma && SaCheckApe()==15 &&
                NT_SUCCESS(SaAdmaStop())) {
                SaReleaseHeld();
                KeAcquireSpinLock(&g_Hw.Lock,&irql);
                for(ULONG i=0;i<ARRAYSIZE(Registers);++i) WrAhub(Registers[i],Values[i]);
                WrAhub(I2S1_RX_ENABLE,1);WrAhub(I2S1_ENABLE,1);
                ++g_Hw.PowerEpoch;
                KeReleaseSpinLock(&g_Hw.Lock,irql);
                SaJackStart(Resources);
                if (g_Hw.Spb && g_Hw.Gpio && g_Hw.JackThread) status=STATUS_SUCCESS;
            }
            KeAcquireSpinLock(&g_Hw.Lock,&irql);
            g_Hw.Ready=NT_SUCCESS(status);
            KeReleaseSpinLock(&g_Hw.Lock,irql);
            SaTrace(L"AudioResumeStatus",(ULONG)status);
            // PortCls's notification has no status return. Keep the last
            // completed power state so a repeated D0 can retry the restore.
            if (!NT_SUCCESS(status)) return;
        }
        State=value.DeviceState;
    }
};

static CSaB01Power *g_B01Power;
static NTSTATUS SaB01PowerAttach(PDEVICE_OBJECT device,PRESOURCELIST resources)
{
    if (g_B01Power) return STATUS_INVALID_DEVICE_STATE;
    if (!g_Hw.Spb || !g_Hw.Gpio || !g_Hw.JackThread) return STATUS_DEVICE_NOT_READY;
    CSaB01Power *power=SA_NEW CSaB01Power(resources);
    if (!power) return STATUS_INSUFFICIENT_RESOURCES;
    NTSTATUS status=PcRegisterAdapterPowerManagement(power,device);
    if (NT_SUCCESS(status)) g_B01Power=power;
    else power->Release();
    return status;
}
static VOID SaB01PowerDetach(PDEVICE_OBJECT device)
{
    if (g_B01Power) {
        POWER_STATE state;state.DeviceState=PowerDeviceD3;
        g_B01Power->PowerChangeState(state);
        (void)PcUnregisterAdapterPowerManagement(device);
        g_B01Power->Release();g_B01Power=nullptr;
    }
}
static NTSTATUS SaB01StartResult(NTSTATUS status)
{
    if (!NT_SUCCESS(status)) {
        SaJackStop();
        SaControlGuard control;
        KIRQL irql;
        KeAcquireSpinLock(&g_Hw.Lock,&irql);
        g_Hw.Ready=FALSE;
        KeReleaseSpinLock(&g_Hw.Lock,irql);
        NTSTATUS retired=SaAdmaStop();
        if (!NT_SUCCESS(retired)) return status; /* Accepted lifetime/held-buffer owner stays alive. */
        SaReleaseHeld();
        SaEndLifetime();
        if(g_Hw.Adma) {
            MmUnmapIoSpace((PVOID)g_Hw.Adma,ADMA_LENGTH);
        }
        if(g_Hw.Ahub) MmUnmapIoSpace((PVOID)g_Hw.Ahub,AHUB_LENGTH);
        g_Hw.Adma=g_Hw.Ahub=nullptr;g_Hw.Ready=FALSE;
    }
    return status;
}
