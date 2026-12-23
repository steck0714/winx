/* SPDX-License-Identifier: GPL-2.0-only
 * Shared Windows charger owner. All calls hold Dev->Lock. Battery reporting
 * remains available on policy failure; charging stays inhibited until a valid
 * sample/confirmed register update. REG00 HIZ/VSYS is never used to enforce it.
 */
#define SWBAT_CHARGE_SAMPLE_100NS 20000000ULL

static NTSTATUS SwBatChargeWriteField(PSWBAT_DEVICE Dev,UCHAR Reg,UCHAR Mask,UCHAR Value)
{
    UCHAR Current=0,Verify=0;
    NTSTATUS Status=SwBatReadRegs(Dev->Charger,Reg,&Current,1);
    if (!NT_SUCCESS(Status)) return Status;
    UCHAR Target=(UCHAR)((Current&~Mask)|(Value&Mask));
    if (Current!=Target) Status=SwBatWrite8(Dev->Charger,Reg,Target);
    if (NT_SUCCESS(Status)) Status=SwBatReadRegs(Dev->Charger,Reg,&Verify,1);
    if (NT_SUCCESS(Status) && Verify!=Target) Status=STATUS_DEVICE_DATA_ERROR;
    return Status;
}

static NTSTATUS SwBatChargeHold(PSWBAT_DEVICE Dev,NTSTATUS Reason)
{
    UCHAR Pwr=0;
    Dev->BoardCharge.Hold=TRUE;
    if(!Dev->BoardCharge.ChargerKnown)return Reason;
    NTSTATUS Status=SwBatReadRegs(Dev->Charger,BQ_PWR_ON,&Pwr,1);
    if (NT_SUCCESS(Status) && !(Pwr&BQ_MODE_OTG) && Dev->Usbc!=UsbcHost) {
        if((Pwr&BQ_MODE_MASK)==BQ_MODE_CHARGE)Dev->BoardCharge.PolicyDisabled=TRUE;
        Status=SwBatSetBqMode(Dev,0);
    }
    // Do not hide inability to confirm the inhibit behind a sensor error.
    return NT_SUCCESS(Status)?Reason:Status;
}

static NTSTATUS SwBatUpdateBoardCharge(PSWBAT_DEVICE Dev)
{
    SWBAT_BOARD_CHARGE_STATE *State=&Dev->BoardCharge;
    ULONGLONG Now=KeQueryInterruptTime();
    if(State->SampleTime && Now-State->SampleTime<SWBAT_CHARGE_SAMPLE_100NS)
        return State->LastStatus;
    UCHAR Part=0,Current=0,Voltage=0,Timer=0,Pwr=0,Termination=0,Compensation=0;
    USHORT Gauge=0,Gain=0,StatusWord=0,Temp=0,Cell=0;
    SWBAT_BOARD_CHARGE_PLAN Plan={0};
    NTSTATUS Status=STATUS_DEVICE_NOT_READY;
    State->SampleTime=Now;
    if(!Dev->Gauge || !Dev->Charger)goto fail;
    Status=SwBatReadRegs(Dev->Charger,BQ_VENDOR_PART,&Part,1);
    if(NT_SUCCESS(Status))State->ChargerKnown=(Part&0x38)==0x28;
    if(NT_SUCCESS(Status))Status=SwBatReadRegs(Dev->Charger,2,&Current,1);
    if(NT_SUCCESS(Status))Status=SwBatReadRegs(Dev->Charger,4,&Voltage,1);
    if(NT_SUCCESS(Status))Status=SwBatReadRegs(Dev->Charger,5,&Timer,1);
    if(NT_SUCCESS(Status))Status=SwBatReadRegs(Dev->Charger,3,&Termination,1);
    if(NT_SUCCESS(Status))Status=SwBatReadRegs(Dev->Charger,6,&Compensation,1);
    if(NT_SUCCESS(Status))Status=SwBatRead16(Dev->Gauge,0x21,&Gauge);
    if(NT_SUCCESS(Status))Status=SwBatRead16(Dev->Gauge,0x2e,&Gain);
    if(NT_SUCCESS(Status))Status=SwBatRead16(Dev->Gauge,0x00,&StatusWord);
    if(NT_SUCCESS(Status))Status=SwBatRead16(Dev->Gauge,GAUGE_TEMP,&Temp);
    if(NT_SUCCESS(Status))Status=SwBatRead16(Dev->Gauge,GAUGE_VCELL,&Cell);
    State->GaugeStatus=StatusWord;
    if(!NT_SUCCESS(Status))goto fail;
    // POR or absent/uninitialized fuel gauge cannot supply calibrated thermal
    // policy. Do not clear POR or rewrite its model/gain to make it pass.
    if((Part&0x38)!=0x28 || Gauge!=0x00ac || Gain!=0x7fff ||
       (StatusWord&0x000a) || (Current&1) || Cell<32000 || Cell>64000) {
        Status=STATUS_NOT_SUPPORTED;goto fail;
    }
    if(!State->Saved){
        State->MaxCurrent=Current>>2;State->MaxVoltage=Voltage>>2;
        State->Saved=TRUE;
        // These are observations, not an invented battery-age derating curve.
        (VOID)SwBatRead16(Dev->Gauge,0x07,&State->Age);
        (VOID)SwBatRead16(Dev->Gauge,0x17,&State->Cycles);
        SwBatTrace(L"ChargeBootCurrentCode",State->MaxCurrent);
        SwBatTrace(L"ChargeBootVoltageCode",State->MaxVoltage);
        SwBatTrace(L"ChargeGaugeAgeQ8",State->Age);
        SwBatTrace(L"ChargeGaugeCyclesRaw",State->Cycles);
    } else if(State->Written){
        // A platform owner may lower a limit across Dx. Honor its lower value
        // when it differs from our last write; don't adopt an external raise.
        if((Current>>2)!=State->LastCurrent && (Current>>2)<State->MaxCurrent)State->MaxCurrent=Current>>2;
        if((Voltage>>2)!=State->LastVoltage && (Voltage>>2)<State->MaxVoltage)State->MaxVoltage=Voltage>>2;
    }
    int Temperature=Temp<0x8000?(int)Temp:(int)Temp-65536;
    if(!SwBatBoardChargePlan(Dev->PdBoard,Temperature,State->MaxCurrent,
                           State->MaxVoltage,Timer&1,&Plan)){
        Status=STATUS_DEVICE_CONFIGURATION_ERROR;goto fail;
    }
    Status=SwBatReadRegs(Dev->Charger,BQ_PWR_ON,&Pwr,1);
    if(!NT_SUCCESS(Status))goto fail;
    if((Pwr&BQ_MODE_OTG) || Dev->Usbc==UsbcHost){
        State->Hold=Plan.Hold;goto done; // USB source is a separate state machine
    }
    State->Hold=TRUE;
    if(Plan.Hold){Status=SwBatChargeHold(Dev,STATUS_SUCCESS);goto done;}
    if((Current>>2)!=Plan.Current || (Voltage>>2)!=Plan.Voltage || !State->Written ||
       Termination || (Compensation&0xfc) || (Timer&0xbe)!=0x8a || !(Voltage&2)){
        // Stop battery charging while adjusting limits. Never transiently
        // enable a higher current under an old voltage/temperature policy.
        Status=SwBatSetBqMode(Dev,0);
        if(!NT_SUCCESS(Status))goto fail;
        if((Pwr&BQ_MODE_MASK)==BQ_MODE_CHARGE)State->PolicyDisabled=TRUE;
        Status=SwBatChargeWriteField(Dev,4,0xfe,(UCHAR)((Plan.Voltage<<2)|2)); // precharge ends at 3.0 V
        if(NT_SUCCESS(Status))Status=SwBatChargeWriteField(Dev,2,0xfc,(UCHAR)(Plan.Current<<2));
        // Source defaults: precharge/termination 128mA; the hardware performs
        // precharge, termination and recharge. No gauge reset/software full flag.
        if(NT_SUCCESS(Status))Status=SwBatChargeWriteField(Dev,3,0xff,0);
        // Switchroot's 1mOhm/1mV round down to disabled IR compensation;
        // the S0 rules in Atmosphere also use zero compensation and clamp.
        if(NT_SUCCESS(Status))Status=SwBatChargeWriteField(Dev,6,0xfc,0);
        if(NT_SUCCESS(Status))Status=SwBatChargeWriteField(Dev,5,0xbe,0x8a);
        if(!NT_SUCCESS(Status))goto fail;
        State->LastCurrent=Plan.Current;State->LastVoltage=Plan.Voltage;State->Written=TRUE;
        SwBatTrace(L"ChargeCurrentCode",Plan.Current);SwBatTrace(L"ChargeVoltageCode",Plan.Voltage);
    }
    State->Hold=FALSE;
    goto done;
fail:
    Status=SwBatChargeHold(Dev,Status);
done:
    if(State->LastStatus!=Status)SwBatTrace(L"BoardChargeStatus",(ULONG)Status);
    State->LastStatus=Status;
    return Status;
}
