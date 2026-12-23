#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Execute the actual WaveRT stop/retirement/lifetime bodies with a DMA model."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--out", type=Path)
parser.add_argument("--sanitizer", choices=("address,undefined", "thread"), default="address,undefined")
args = parser.parse_args()
source = Path(__file__).resolve().parents[1] / "src/switchaudio.cpp"
text = source.read_text()
temporary = tempfile.TemporaryDirectory(prefix="switch-audio-retirement-")
out = args.out or Path(temporary.name)
out.mkdir(parents=True, exist_ok=True)

def body(signature):
    for match in re.finditer(re.escape(signature), text):
        start = match.start()
        brace = text.index("{", start)
        if ";" in text[start:brace]:
            continue
        end, depth = brace + 1, 1
        while depth:
            depth += (text[end] == "{") - (text[end] == "}")
            end += 1
        return text[start:end]
    raise ValueError(signature)

defines = "\n".join(line for line in text.splitlines() if re.match(
    r"#define (ADMA_|ADMAIF_|AHUB_LENGTH|ADMA_LENGTH|I2S1_|SA_(RATE|CHANNELS|BITS|FRAME|BYTES_PER_SEC|PERIODS|PERIOD_ALIGN|MIN_PERIOD|MAX_BUFFER))", line))
prefix = r'''
#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <thread>
#include <vector>
using ULONG=uint32_t;using LONG=int32_t;using NTSTATUS=int32_t;using ULONGLONG=uint64_t;
using LONGLONG=int64_t;using SHORT=int16_t;using USHORT=uint16_t;using UCHAR=uint8_t;using BOOLEAN=bool;
using VOID=void;using PVOID=void*;using KIRQL=int;using PCWSTR=const wchar_t*;
using PKTHREAD=void*;using HANDLE=void*;using REFIID=int;using PKSDATAFORMAT=void*;
using MEMORY_CACHING_TYPE=int;using SIZE_T=size_t;
struct LARGE_INTEGER { int64_t QuadPart; };using PHYSICAL_ADDRESS=LARGE_INTEGER;
struct KSAUDIO_POSITION {ULONG PlayOffset,WriteOffset;};using PKSAUDIO_POSITION=KSAUDIO_POSITION*;
struct KMUTEX {std::recursive_mutex lock;};struct KSPIN_LOCK {std::mutex lock;};
struct KEVENT {std::mutex lock;std::condition_variable cv;bool signaled=false;};
struct Driver {std::atomic<int> refs{1};};
struct Device {Driver driver;Driver *DriverObject=&driver;std::atomic<int> &refs=driver.refs;bool remove=false;};using PDEVICE_OBJECT=Device*;
struct OBJECT_ATTRIBUTES {int unused;};
struct Mdl {ULONG physical;std::vector<SHORT> data;};using PMDL=Mdl*;
struct IMiniportWaveRTStream {};using PMINIPORTWAVERTSTREAM=IMiniportWaveRTStream*;
enum KSSTATE {KSSTATE_STOP,KSSTATE_ACQUIRE,KSSTATE_PAUSE,KSSTATE_RUN};
#define STDMETHODIMP_(t) t
#define IMP_IMiniportWaveRTStream NTSTATUS SetState(KSSTATE);NTSTATUS GetPosition(PKSAUDIO_POSITION);NTSTATUS AllocateAudioBuffer(ULONG,PMDL*,ULONG*,ULONG*,MEMORY_CACHING_TYPE*);VOID FreeAudioBuffer(PMDL,ULONG)
#define TRUE true
#define FALSE false
#define STATUS_SUCCESS 0
#define STATUS_DEVICE_NOT_READY ((NTSTATUS)0xc00000a3)
#define STATUS_IO_TIMEOUT ((NTSTATUS)0xc00000b5)
#define STATUS_DEVICE_BUSY ((NTSTATUS)0x80000011)
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xc000000d)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xc000009a)
#define NT_SUCCESS(s) ((s)>=0)
#define NT_ASSERT(x) assert(x)
#define PASSIVE_LEVEL 0
#define Executive 0
#define KernelMode 0
#define IO_NO_INCREMENT 0
#define SYNCHRONIZE 1
#define OBJ_KERNEL_HANDLE 1
#define MAXULONG UINT32_MAX
#define PAGE_SIZE 4096
#define PAGE_READWRITE 1
#define PAGE_NOCACHE 2
#define MM_ANY_NODE_OK 0
#define IID_IUnknown 1
#define IID_IMiniportWaveRTStream 2
#define MmWriteCombined 1
#define UNREFERENCED_PARAMETER(x) (void)(x)
#define RtlZeroMemory(p,n) memset((p),0,(n))
#define InitializeObjectAttributes(a,b,c,d,e) ((void)(a))
static thread_local int irql,control_depth,spin_depth;
static std::atomic<ULONGLONG> micros;
static std::atomic<bool> busy,paused,clocks;
static bool allow_pause,allow_stop,bad_status,fail_pages,fail_thread,fail_stream;
static std::atomic<bool> stop_requested,pause_requested;
static ULONGLONG stop_at;static ULONG stop_delay,physical,next_physical=0x100000;
static std::atomic<unsigned> mmio_reads,waits,reads_while_gated;
static std::atomic<unsigned> control_waiters;
static unsigned live_tone;
static int KeGetCurrentIrql(){return irql;}
static NTSTATUS KeWaitForSingleObject(KMUTEX *m,int,int,bool,void*){assert(irql==0);++control_waiters;m->lock.lock();--control_waiters;++control_depth;return 0;}
static NTSTATUS KeWaitForSingleObject(KEVENT *e,int,int,bool,void*){std::unique_lock<std::mutex> l(e->lock);e->cv.wait(l,[&]{return e->signaled;});e->signaled=false;return 0;}
static void KeReleaseMutex(KMUTEX *m,bool){--control_depth;m->lock.unlock();}
static void KeAcquireSpinLock(KSPIN_LOCK *m,KIRQL *old){assert(irql<=2&&!spin_depth);m->lock.lock();*old=irql;irql=2;++spin_depth;}
static void KeReleaseSpinLock(KSPIN_LOCK *m,KIRQL old){assert(irql==2&&spin_depth==1);--spin_depth;irql=old;m->lock.unlock();}
static void KeSetEvent(KEVENT *e,int,bool){{std::lock_guard<std::mutex> l(e->lock);e->signaled=true;}e->cv.notify_one();}
static void KeClearEvent(KEVENT *e){std::lock_guard<std::mutex> l(e->lock);e->signaled=false;}
static LONG InterlockedIncrement(LONG *p){return __atomic_add_fetch(p,1,__ATOMIC_SEQ_CST);}
static LONG InterlockedDecrement(LONG *p){return __atomic_sub_fetch(p,1,__ATOMIC_SEQ_CST);}
static bool IsEqualGUIDAligned(int a,int b){return a==b;}
static LARGE_INTEGER KeQueryPerformanceCounter(LARGE_INTEGER *freq){if(freq)freq->QuadPart=1000000;return {(LONGLONG)micros.load()};}
static void tick(ULONG us){micros+=us;if(pause_requested&&allow_pause)paused=true;if(stop_requested&&allow_stop&&micros>=stop_at)busy=false;}
static void KeStallExecutionProcessor(ULONG us){assert(irql==0&&control_depth);++waits;tick(us);std::this_thread::yield();}
static void WrAhub(ULONG,ULONG){assert(irql==0&&control_depth&&clocks);}
static void WrAdma(ULONG offset,ULONG value){
 assert(irql==0&&control_depth&&clocks);
 if(offset==ADMA_CH_LOWER_SRC)physical=value;
 if(offset==ADMA_CH_CMD){if(value){busy=true;paused=false;stop_requested=pause_requested=false;}else{stop_requested=true;stop_at=micros+stop_delay;if(allow_stop&&!stop_delay)busy=false;}}
 if(offset==ADMA_CH_CTRL){pause_requested=(value&ADMA_CH_CTRL_PAUSE)!=0;if(!pause_requested)paused=false;}
}
static ULONG RdAdma(ULONG offset){
 ++mmio_reads;if(!clocks)++reads_while_gated;assert(clocks);assert(irql==2||control_depth);
 if(offset==ADMA_CH_STATUS)return bad_status?MAXULONG:((busy?1u:0u)|(paused?2u:0u));
 return 0;
}
static ULONG SaCheckApe(){return clocks?0xf:0;}
static void SaCall(ULONG){}
static void SaTrace(PCWSTR,ULONG){}
static void SaTraceAs(PCWSTR,PCWSTR,ULONG){}
static void SaSnapshot(PCWSTR){}
static ULONG SaRun100CaptureTime(){return 0;}
static void SaSleepMs(ULONG ms){tick(ms*1000);}
static bool SaFormatOk(PKSDATAFORMAT){return true;}
static PVOID MmAllocateContiguousNodeMemory(SIZE_T n,PHYSICAL_ADDRESS,PHYSICAL_ADDRESS,PHYSICAL_ADDRESS,int,int){if(fail_pages)return nullptr;++live_tone;return calloc(1,n);}
static PHYSICAL_ADDRESS MmGetPhysicalAddress(PVOID){return {0x200000};}
static void MmFreeContiguousMemory(PVOID p){assert(!busy&&live_tone==1);--live_tone;free(p);}
struct Thread {std::thread native;std::atomic<bool> closed{false},exited{false};Driver *driver;};
static std::vector<Thread*> threads;
static NTSTATUS IoCreateSystemThread(PVOID object,HANDLE *handle,int,OBJECT_ATTRIBUTES*,void*,void*,void(*entry)(PVOID),PVOID context){
 if(fail_thread){*handle=(void*)0x123;return STATUS_INSUFFICIENT_RESOURCES;}
 auto *t=new Thread;t->driver=(Driver*)object;++t->driver->refs;threads.push_back(t);*handle=t;
 t->native=std::thread([=]{entry(context);--t->driver->refs;t->exited=true;});return 0;
}
static void ZwClose(HANDLE h){assert(h);auto *t=(Thread*)h;assert(!t->closed.exchange(true));}
struct Port {
 std::atomic<int> refs{1};unsigned frees=0,allocations=0;bool destroyed=false;std::vector<PMDL> live;
 void AddRef(){assert(!destroyed);++refs;}
 void Release(){assert(!destroyed);if(--refs==0)destroyed=true;}
 PMDL AllocateContiguousPagesForMdl(PHYSICAL_ADDRESS,PHYSICAL_ADDRESS,SIZE_T bytes){if(fail_pages)return nullptr;auto *m=new Mdl{next_physical,std::vector<SHORT>(bytes/2)};next_physical+=0x10000;live.push_back(m);++allocations;return m;}
 PHYSICAL_ADDRESS GetPhysicalPageAddress(PMDL m,ULONG){return {m->physical};}
 PVOID MapAllocatedPages(PMDL m,int){return m->data.data();}
 void UnmapAllocatedPages(PVOID,PMDL){}
 void FreePagesFromMdl(PMDL m){assert(irql==0&&!destroyed);assert(!(busy&&physical==m->physical));auto it=std::find(live.begin(),live.end(),m);assert(it!=live.end());live.erase(it);++frees;delete m;}
};
using PPORTWAVERTSTREAM=Port*;
void *operator new(size_t bytes,int,ULONG) noexcept {return fail_stream?nullptr: ::operator new(bytes,std::nothrow);}
#define SA_NEW new(0,0u)
static ULONG g_StateLog;static LONG g_Buffers;
'''

hw = body("typedef struct _SA_HW") + " SA_HW;\nstatic SA_HW g_Hw;\n"
klass = body("class CSaStream final") + ";\n"
helpers = "\n".join(body(s) for s in ["class SaControlGuard final", "static NTSTATUS SaStartLifetime(", "static VOID SaEndLifetime(", "static NTSTATUS SaAdmaStop(", "static NTSTATUS SaAdmaPause(", "static VOID SaHoldBuffer(", "static VOID SaReleaseHeld("])
# The extracted class definition needs its terminator before the next function.
helpers = helpers.replace("\n}\nstatic NTSTATUS SaStartLifetime", "\n};\nstatic NTSTATUS SaStartLifetime", 1)
methods = "\n".join(body(s) for s in ["static VOID SaLifetimeThread(PVOID Context)", "static NTSTATUS SaTestTone(", "STDMETHODIMP_(NTSTATUS) CSaStream::SetState(", "STDMETHODIMP_(NTSTATUS) CSaStream::GetPosition(", "STDMETHODIMP_(NTSTATUS) CSaStream::AllocateAudioBuffer(", "STDMETHODIMP_(VOID) CSaStream::FreeAudioBuffer("])
wave = "struct CSaWave { LONG m_Streams=0; NTSTATUS NewStream(PMINIPORTWAVERTSTREAM*,PPORTWAVERTSTREAM,ULONG,BOOLEAN,PKSDATAFORMAT); };\n" + body("STDMETHODIMP_(NTSTATUS) CSaWave::NewStream(")
pnp = r'''
struct Stack {UCHAR MinorFunction;};struct Irp {Stack stack;};using PIRP=Irp*;
#define IRP_MN_STOP_DEVICE 1
#define IRP_MN_REMOVE_DEVICE 2
#define IRP_MN_SURPRISE_REMOVAL 3
static CSaStream *parent_stream;static Port *parent_port;
static Stack *IoGetCurrentIrpStackLocation(PIRP i){return &i->stack;}
static void SaJackStop(){}
static void MmUnmapIoSpace(PVOID,ULONG){assert(control_depth&&!g_Hw.Ready);}
static NTSTATUS model_portcls_pnp(PDEVICE_OBJECT d,PIRP i){
 assert(!g_Hw.Ready);
 if(i->stack.MinorFunction==IRP_MN_REMOVE_DEVICE){
  parent_stream->FreeAudioBuffer(parent_stream->m_Mdl,parent_stream->m_BufferSize);
  parent_stream->Release();parent_port->Release();d->remove=true;--d->refs;
 }
 return 0;
}
static auto g_PcPnp=model_portcls_pnp;
''' + body("static NTSTATUS SaDispatchPnp(")
checks = r'''
static void join_threads(){
 for(auto *t:threads){auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(!t->exited&&std::chrono::steady_clock::now()<until)std::this_thread::yield();assert(t->exited&&t->closed);t->native.join();delete t;}threads.clear();
}
static void reset(){
 assert(threads.empty()&&!live_tone);busy=paused=stop_requested=pause_requested=false;clocks=true;allow_pause=allow_stop=true;bad_status=fail_pages=fail_thread=fail_stream=false;
 micros=mmio_reads=waits=reads_while_gated=0;stop_delay=0;physical=0;
 g_Hw.Ahub=g_Hw.Adma=(volatile UCHAR*)1;g_Hw.Ready=false;g_Hw.Changing=false;g_Hw.Quiesced=true;g_Hw.Faulted=false;g_Hw.BufferOwner=g_Hw.DmaOwner=nullptr;g_Hw.LifetimeThread=nullptr;g_Hw.StopLifetime=false;g_Hw.Streams=0;g_Hw.DeferredRelease=nullptr;g_Hw.HeldMdl=nullptr;g_Hw.HeldPort=nullptr;g_Hw.HeldTone=nullptr;KeClearEvent(&g_Hw.LifetimeStop);
}
static CSaStream *start(Device &d,Port &p,ULONG bytes=8192){
 {SaControlGuard guard;assert(!SaStartLifetime(&d));g_Hw.Ready=true;}
 CSaWave wave;PMINIPORTWAVERTSTREAM base=nullptr;assert(!wave.NewStream(&base,&p,0,false,(void*)1));auto *s=static_cast<CSaStream*>(base);
 PMDL mdl=nullptr;ULONG actual=0,offset=99;int cache=0;assert(!s->AllocateAudioBuffer(bytes,&mdl,&actual,&offset,&cache));assert(actual>=bytes&&actual<=SA_MAX_BUFFER&&offset==0&&cache==MmWriteCombined);
 assert(!s->SetState(KSSTATE_ACQUIRE));assert(!s->SetState(KSSTATE_PAUSE));assert(!s->SetState(KSSTATE_RUN));assert(busy);return s;
}
static void finish(Device &d,Port &p,CSaStream *s){
 s->FreeAudioBuffer(s->m_Mdl,s->m_BufferSize);assert(!s->Release());p.Release();g_Hw.Ready=false;SaEndLifetime();join_threads();assert(d.refs==1&&p.refs==0&&p.live.empty());
}
int main(){
 setvbuf(stdout,nullptr,_IONBF,0);
 {reset();Device d;Port p;auto *s=start(d,p);assert(!s->SetState(KSSTATE_PAUSE));assert(paused);stop_delay=60;assert(!s->SetState(KSSTATE_ACQUIRE));assert(!busy&&micros>=60);finish(d,p,s);assert(p.frees==1);puts("{\"case\":\"normal_and_delayed_stop\",\"pass\":true}");}
 {reset();Device d;Port p;auto *s=start(d,p);allow_pause=false;auto state=s->m_State;assert(s->SetState(KSSTATE_PAUSE)==STATUS_IO_TIMEOUT);assert(s->m_State==state&&g_Hw.Faulted);assert(s->SetState(KSSTATE_RUN)==STATUS_DEVICE_NOT_READY);stop_delay=60;assert(!s->SetState(KSSTATE_STOP));assert(!g_Hw.Faulted&&!busy);finish(d,p,s);puts("{\"case\":\"pause_timeout_preserves_state_and_stop_recovers\",\"pass\":true}");}
 {reset();Device d;Port p;auto *s=start(d,p);bad_status=true;assert(s->SetState(KSSTATE_PAUSE)==STATUS_IO_TIMEOUT);assert(s->m_State==KSSTATE_RUN);bad_status=false;finish(d,p,s);puts("{\"case\":\"all_ones_not_pause_ack\",\"pass\":true}");}
 {reset();Device d;Port p;auto *s=start(d,p);allow_stop=false;assert(s->SetState(KSSTATE_STOP)==STATUS_IO_TIMEOUT);assert(s->m_Started&&s->m_State==KSSTATE_RUN);auto *mdl=s->m_Mdl;s->FreeAudioBuffer(mdl,s->m_BufferSize);assert(!p.frees&&g_Hw.HeldMdl==mdl&&g_Hw.HeldPort==&p);s->FreeAudioBuffer(mdl,8192);assert(!p.frees);assert(!s->Release());p.Release();
  // Model parent removal: its driver reference goes away, but the image pin
  // and retained allocator reference must survive. No device MMIO thereafter.
  g_Hw.Ready=false;g_Hw.Adma=nullptr;d.remove=true;--d.refs;SaEndLifetime();assert(d.refs==1&&p.refs==1&&!p.destroyed&&p.live.size()==1);
  CSaWave wave;PMINIPORTWAVERTSTREAM rejected=(PMINIPORTWAVERTSTREAM)1;assert(wave.NewStream(&rejected,&p,0,false,(void*)1)==STATUS_DEVICE_NOT_READY&&rejected==nullptr);
  assert(!threads[0]->exited);
  // Test cleanup represents a later proved reset, not an automatic recovery
  // after real removal. Until this proof the buffer is not freed.
  allow_stop=true;stop_delay=0;g_Hw.Adma=(volatile UCHAR*)1;{SaControlGuard guard;assert(!SaAdmaStop());SaReleaseHeld();}SaEndLifetime();join_threads();assert(d.refs==0&&p.refs==0&&p.frees==1&&p.live.empty());puts("{\"case\":\"stop_timeout_retains_mdl_port_and_driver_after_parent_remove\",\"pass\":true}");}
 {reset();Device d;Port p;auto *s=start(d,p);clocks=false;unsigned before=mmio_reads;assert(s->SetState(KSSTATE_STOP)==STATUS_DEVICE_NOT_READY);s->FreeAudioBuffer(s->m_Mdl,s->m_BufferSize);assert(mmio_reads==before&&!reads_while_gated&&!p.frees);assert(!s->Release());p.Release();clocks=true;{SaControlGuard guard;assert(!SaAdmaStop());SaReleaseHeld();}g_Hw.Ready=false;SaEndLifetime();join_threads();assert(p.frees==1&&p.refs==0);puts("{\"case\":\"gated_clock_never_reads_audio_mmio\",\"pass\":true}");}
 {reset();Device d;Port p;auto *s=start(d,p,SA_MAX_BUFFER);PMDL unused=nullptr;ULONG bytes=0,offset=0;int cache=0;assert(s->AllocateAudioBuffer(MAXULONG,&unused,&bytes,&offset,&cache)==STATUS_INVALID_PARAMETER);assert(p.allocations==1);finish(d,p,s);puts("{\"case\":\"bounded_single_buffer_and_size_overflow\",\"pass\":true}");}
 {reset();Device d;Port p;auto *s=start(d,p);s->FreeAudioBuffer(s->m_Mdl,s->m_BufferSize);fail_pages=true;PMDL mdl=nullptr;ULONG size=0,offset=0;int cache=0;assert(s->AllocateAudioBuffer(8192,&mdl,&size,&offset,&cache)==STATUS_INSUFFICIENT_RESOURCES);assert(g_Hw.BufferOwner==nullptr&&s->m_Mdl==nullptr);fail_pages=false;assert(!s->Release());p.Release();g_Hw.Ready=false;SaEndLifetime();join_threads();assert(p.live.empty());puts("{\"case\":\"allocation_failure_releases_reservation\",\"pass\":true}");}
 {reset();Device d;Port p;fail_thread=true;assert(SaStartLifetime(&d)==STATUS_INSUFFICIENT_RESOURCES);assert(!g_Hw.LifetimeThread&&d.refs==1);CSaWave wave;PMINIPORTWAVERTSTREAM s=nullptr;assert(wave.NewStream(&s,&p,0,false,(void*)1)==STATUS_DEVICE_NOT_READY);assert(!busy&&!p.allocations&&threads.empty());puts("{\"case\":\"lifetime_allocation_failure_never_exposes_dma\",\"pass\":true}");}
 {reset();Device d;Port p;auto *s=start(d,p);s->AddRef();std::atomic<bool> run{true};std::thread positions([&]{while(run){KSAUDIO_POSITION pos{};assert(!s->GetPosition(&pos));assert(pos.PlayOffset<SA_MAX_BUFFER&&pos.WriteOffset<SA_MAX_BUFFER);}s->Release();});stop_delay=200;assert(!s->SetState(KSSTATE_STOP));s->FreeAudioBuffer(s->m_Mdl,s->m_BufferSize);run=false;positions.join();g_Hw.Ready=false;SaEndLifetime();irql=2;assert(!s->Release());irql=0;join_threads();p.Release();assert(p.refs==0&&p.live.empty()&&d.refs==1);puts("{\"case\":\"position_concurrency_and_dispatch_level_final_release\",\"pass\":true}");}
 {reset();Device d;Port p;parent_stream=start(d,p);parent_port=&p;stop_delay=60;Irp remove{{IRP_MN_REMOVE_DEVICE}};assert(!SaDispatchPnp(&d,&remove));join_threads();assert(!g_Hw.Adma&&!g_Hw.Ahub&&d.refs==0&&p.refs==0&&p.frees==1);puts("{\"case\":\"actual_pnp_remove_stops_before_portcls_free\",\"pass\":true}");}
 {reset();Device d;Port p;parent_stream=start(d,p);parent_port=&p;allow_stop=false;Irp remove{{IRP_MN_REMOVE_DEVICE}};assert(!SaDispatchPnp(&d,&remove));assert(!g_Hw.Adma&&d.refs==1&&p.refs==1&&p.frees==0&&g_Hw.HeldMdl);allow_stop=true;g_Hw.Adma=(volatile UCHAR*)1;{SaControlGuard guard;assert(!SaAdmaStop());SaReleaseHeld();}SaEndLifetime();join_threads();assert(d.refs==0&&p.refs==0&&p.frees==1);puts("{\"case\":\"actual_pnp_remove_failure_retains_owner\",\"pass\":true}");}
 {reset();Device d;{SaControlGuard guard;assert(!SaStartLifetime(&d));stop_delay=80;assert(!SaTestTone());}assert(!live_tone&&!busy);SaEndLifetime();join_threads();puts("{\"case\":\"diagnostic_tone_waits_for_stop\",\"pass\":true}");}
 {reset();Device d;{SaControlGuard guard;assert(!SaStartLifetime(&d));allow_stop=false;assert(SaTestTone()==STATUS_IO_TIMEOUT);}assert(live_tone==1&&g_Hw.HeldTone);SaEndLifetime();assert(d.refs==2);allow_stop=true;{SaControlGuard guard;assert(!SaAdmaStop());SaReleaseHeld();}SaEndLifetime();join_threads();assert(!live_tone&&d.refs==1);puts("{\"case\":\"diagnostic_tone_timeout_retained\",\"pass\":true}");}
 {reset();Device d;Port p;auto *s=start(d,p);assert(!s->SetState(KSSTATE_STOP));std::thread queued;NTSTATUS result=STATUS_IO_TIMEOUT;{SaControlGuard guard;queued=std::thread([&]{result=s->SetState(KSSTATE_RUN);});auto until=std::chrono::steady_clock::now()+std::chrono::seconds(2);while(!control_waiters&&std::chrono::steady_clock::now()<until)std::this_thread::yield();assert(control_waiters==1);micros+=100000;}queued.join();assert(!result&&s->m_LastChange==(LONGLONG)micros.load());finish(d,p,s);puts("{\"case\":\"queued_run_timestamps_after_control_wait\",\"pass\":true}");}
}
'''
cpp = out / "retirement.cpp"
cpp.write_text("#include <algorithm>\n" + defines + "\n" + prefix + "\nclass CSaStream;\n" + hw +
               "\nstatic VOID SaLifetimeThread(PVOID Context);\n" + helpers + "\n" + klass + "\n" + methods + "\n" + wave + "\n" + pnp + "\n" + checks)
cmd = [os.environ.get("CXX", "clang++"), "-std=c++17", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
       "-pthread", "-fsanitize=" + args.sanitizer, "-fno-sanitize-recover=all", str(cpp), "-o", str(out / "retirement")]
build = subprocess.run(cmd, capture_output=True)
(out / "build.stdout").write_bytes(build.stdout)
(out / "build.stderr").write_bytes(build.stderr)
assert build.returncode == 0, build.stderr.decode(errors="replace")
run = subprocess.run([str(out / "retirement")], capture_output=True, timeout=30)
(out / "run.jsonl").write_bytes(run.stdout)
(out / "run.stderr").write_bytes(run.stderr)
assert run.returncode == 0, run.stderr.decode(errors="replace")
result = {"passed": True, "sanitizer": args.sanitizer, "source_sha256": hashlib.sha256(source.read_bytes()).hexdigest(),
          "probe_sha256": hashlib.sha256(cpp.read_bytes()).hexdigest(), "argv": cmd,
          "cases": [json.loads(line) for line in run.stdout.splitlines()],
          "scope": "Actual source control/position/free/final-release and lifetime thread bodies; modeled registers, PortCls allocation/refcounts and I/O-manager thread pin. No Windows or physical acceptance."}
(out / "receipt.json").write_text(json.dumps(result, indent=2) + "\n")
print(json.dumps(result, indent=2))
