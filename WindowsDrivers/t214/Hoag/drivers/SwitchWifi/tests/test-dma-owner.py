#!/usr/bin/env python3
"""Actual HAL-owner/stop/release bodies with modeled kernel and DMA contracts.

The probe does not execute Windows HAL or induce a physical endpoint failure.
It deliberately deletes the modeled WDF device context after failed isolation.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess

p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--out", required=True, type=Path)
p.add_argument("--cc", default="clang")
p.add_argument("--sanitizer", choices=("address,undefined", "thread"), default="address,undefined")
a = p.parse_args()
root = Path(__file__).resolve().parents[1]
a.out.mkdir(parents=True, exist_ok=True)


def body(text, signature):
    start = text.index(signature)
    brace = text.index("{", start)
    end, depth = brace + 1, 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]


shim = r'''
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include <pthread.h>
typedef void VOID,*PVOID;
typedef int32_t NTSTATUS,LONG;
typedef uint32_t ULONG;
typedef uint64_t ULONGLONG;
typedef uintptr_t ULONG_PTR;
typedef size_t SIZE_T;
typedef unsigned char BOOLEAN,*PUCHAR;
typedef struct { int64_t QuadPart; } PHYSICAL_ADDRESS;
typedef struct { unsigned unused; } OBJECT_ATTRIBUTES;
typedef struct LIST_ENTRY {struct LIST_ENTRY *Flink,*Blink;} LIST_ENTRY;
typedef struct {int kind;pthread_mutex_t m;} KMUTEX;
typedef struct {int kind;pthread_mutex_t m;pthread_cond_t cv;int signaled;} KEVENT;
typedef struct {atomic_uint refs;} Driver;
typedef struct {atomic_uint refs;} Pdo;
typedef Pdo *PDEVICE_OBJECT;
typedef struct Device {Driver *driver;Pdo *pdo;unsigned alignment;} *WDFDEVICE;
typedef Driver *WDFDRIVER;
typedef struct Thread {pthread_t id;Driver *driver;void(*entry)(void*);void *context;int joined;} *HANDLE;
typedef struct {ULONG Version;BOOLEAN Master,ScatterGather,Dma32BitAddresses;ULONG DmaAddressWidth,InterfaceType,MaximumLength;} DEVICE_DESCRIPTION;
typedef struct DMA_ADAPTER DMA_ADAPTER,*PDMA_ADAPTER;
typedef struct {void(*PutDmaAdapter)(PDMA_ADAPTER);PVOID(*AllocateCommonBuffer)(PDMA_ADAPTER,ULONG,PHYSICAL_ADDRESS*,BOOLEAN);void(*FreeCommonBuffer)(PDMA_ADAPTER,ULONG,PHYSICAL_ADDRESS,PVOID,BOOLEAN);} DMA_OPERATIONS;
struct DMA_ADAPTER {DMA_OPERATIONS *DmaOperations;};
#define TRUE 1
#define FALSE 0
#define STATUS_SUCCESS 0
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xc000009a)
#define STATUS_INVALID_DEVICE_STATE ((NTSTATUS)0xc0000184)
#define STATUS_DEVICE_NOT_READY ((NTSTATUS)0xc00000a3)
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xc000000d)
#define STATUS_CONFLICTING_ADDRESSES ((NTSTATUS)0xc0000018)
#define STATUS_IO_TIMEOUT ((NTSTATUS)0xc00000b5)
#define NT_SUCCESS(s) ((s)>=0)
#define NT_ASSERT assert
#define PASSIVE_LEVEL 0
#define _IRQL_requires_(x)
#define POOL_FLAG_NON_PAGED 1
#define NotificationEvent 1
#define Executive 0
#define KernelMode 0
#define IO_NO_INCREMENT 0
#define SYNCHRONIZE 1
#define OBJ_KERNEL_HANDLE 1
#define MAXULONG UINT32_MAX
#define PAGE_SIZE 4096u
#define DEVICE_DESCRIPTION_VERSION3 3
#define PCIBus 5
#define SWIFI_PACKET_SIZE 2048
#define InitializeObjectAttributes(a,b,c,d,e) ((void)(a))
#define RtlZeroMemory(p,n) memset((p),0,(n))
static atomic_uint pool_live,adapter_live,hal_live,thread_live,hal_allocs,hal_frees;
static int fail_pool,fail_adapter,fail_thread,fail_hal,address_mode;
static DEVICE_DESCRIPTION description;
static Driver driver;static Pdo pdo;static struct Device device={&driver,&pdo,0};
static pthread_mutex_t hal_lock=PTHREAD_MUTEX_INITIALIZER;
typedef struct Allocation {struct Allocation *next;void *base,*memory;ULONG size;PHYSICAL_ADDRESS logical;int published;} Allocation;
static Allocation *allocations;
static int isolated;
static void InitializeListHead(LIST_ENTRY *p){p->Flink=p->Blink=p;}
static int IsListEmpty(LIST_ENTRY *p){return p->Flink==p;}
static void InsertTailList(LIST_ENTRY *h,LIST_ENTRY *p){p->Blink=h->Blink;p->Flink=h;h->Blink->Flink=p;h->Blink=p;}
static void RemoveEntryList(LIST_ENTRY *p){p->Flink->Blink=p->Blink;p->Blink->Flink=p->Flink;}
static LONG InterlockedCompareExchange(volatile LONG *p,LONG x,LONG y){__atomic_compare_exchange_n(p,&y,x,0,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST);return y;}
static LONG InterlockedExchange(volatile LONG *p,LONG x){return __atomic_exchange_n(p,x,__ATOMIC_SEQ_CST);}
static void *ExAllocatePool2(int flags,size_t size,unsigned tag){assert(flags==1&&tag);if(fail_pool)return NULL;void *p=calloc(1,size);assert(p);++pool_live;return p;}
static void ExFreePoolWithTag(void *p,unsigned tag){assert(p&&tag&&pool_live);--pool_live;free(p);}
static void KeInitializeMutex(KMUTEX *m,int level){assert(level==0);m->kind=1;assert(!pthread_mutex_init(&m->m,NULL));}
static void KeInitializeEvent(KEVENT *e,int kind,int state){assert(kind==NotificationEvent);e->kind=2;assert(!pthread_mutex_init(&e->m,NULL));assert(!pthread_cond_init(&e->cv,NULL));e->signaled=state;}
static NTSTATUS KeWaitForSingleObject(void *p,int why,int mode,int alert,void *timeout){
 assert(!why&&!mode&&!alert&&!timeout);
 if(*(int*)p==1){assert(!pthread_mutex_lock(&((KMUTEX*)p)->m));return 0;}
 KEVENT *e=p;assert(e->kind==2);assert(!pthread_mutex_lock(&e->m));while(!e->signaled)assert(!pthread_cond_wait(&e->cv,&e->m));assert(!pthread_mutex_unlock(&e->m));return 0;
}
static void KeReleaseMutex(KMUTEX *m,int wait){assert(!wait);assert(!pthread_mutex_unlock(&m->m));}
static void KeSetEvent(KEVENT *e,int boost,int wait){assert(!boost&&!wait);assert(!pthread_mutex_lock(&e->m));e->signaled=1;assert(!pthread_cond_signal(&e->cv));assert(!pthread_mutex_unlock(&e->m));}
static PDEVICE_OBJECT WdfDeviceWdmGetPhysicalDevice(WDFDEVICE d){return d->pdo;}
static WDFDRIVER WdfDeviceGetDriver(WDFDEVICE d){return d->driver;}
static Driver *WdfDriverWdmGetDriverObject(WDFDRIVER d){return d;}
static void WdfDeviceSetAlignmentRequirement(WDFDEVICE d,ULONG n){d->alignment=n;}
static void ObReferenceObject(PDEVICE_OBJECT p){++p->refs;}
static void ObDereferenceObject(PDEVICE_OBJECT p){assert(p->refs>1);--p->refs;}
static void *thread_start(void *context){HANDLE t=context;t->entry(t->context);--t->driver->refs;--thread_live;return NULL;}
static NTSTATUS IoCreateSystemThread(Driver *d,HANDLE *out,int access,OBJECT_ATTRIBUTES *attrs,void *process,void *client,void(*entry)(void*),void *context){
 assert(d==&driver&&access==SYNCHRONIZE&&attrs&&!process&&!client);
 if(fail_thread){*out=NULL;return STATUS_INSUFFICIENT_RESOURCES;}
 HANDLE t=calloc(1,sizeof(*t));assert(t);t->driver=d;t->entry=entry;t->context=context;++d->refs;++thread_live;*out=t;assert(!pthread_create(&t->id,NULL,thread_start,t));return 0;
}
static NTSTATUS ZwWaitForSingleObject(HANDLE t,int alert,void *timeout){assert(!alert&&!timeout&&!t->joined);assert(!pthread_join(t->id,NULL));t->joined=1;return 0;}
static void ZwClose(HANDLE t){assert(t->joined);free(t);}
static void put_adapter(PDMA_ADAPTER a){assert(!hal_live);assert(adapter_live==1);--adapter_live;free(a);}
static PVOID allocate_buffer(PDMA_ADAPTER a,ULONG n,PHYSICAL_ADDRESS *logical,BOOLEAN cache){
 assert(a&&n&&cache==TRUE);++hal_allocs;if(fail_hal)return NULL;
 Allocation *v=calloc(1,sizeof(*v));assert(v);assert(!posix_memalign(&v->base,PAGE_SIZE,(size_t)n+PAGE_SIZE));
 v->size=n;v->memory=(char*)v->base+(address_mode==1?1:0);memset(v->memory,0xa5,n);
 pthread_mutex_lock(&hal_lock);v->logical.QuadPart=0x100000+(int64_t)hal_allocs*0x100000;
 if(address_mode==2)v->logical.QuadPart++;
 if(address_mode==3)v->logical.QuadPart=0x100000000LL;
 if(address_mode==4)v->logical.QuadPart=0xffffffc0;
 if(address_mode==5)v->logical.QuadPart=-4096;
 *logical=v->logical;v->next=allocations;allocations=v;++hal_live;pthread_mutex_unlock(&hal_lock);return v->memory;
}
static void free_buffer(PDMA_ADAPTER a,ULONG n,PHYSICAL_ADDRESS logical,PVOID memory,BOOLEAN cache){
 assert(a&&cache==TRUE);pthread_mutex_lock(&hal_lock);Allocation **p=&allocations;
 while(*p&&(*p)->memory!=memory)p=&(*p)->next;
 assert(*p);Allocation *v=*p;assert(v->size==n&&v->logical.QuadPart==logical.QuadPart);assert(!v->published||isolated);
 *p=v->next;--hal_live;++hal_frees;pthread_mutex_unlock(&hal_lock);free(v->base);free(v);
}
static DMA_OPERATIONS operations={put_adapter,allocate_buffer,free_buffer};
static PDMA_ADAPTER IoGetDmaAdapter(PDEVICE_OBJECT p,DEVICE_DESCRIPTION *d,ULONG *maps){
 assert(p==&pdo&&p->refs==2);description=*d;*maps=64;if(fail_adapter)return NULL;
 PDMA_ADAPTER a=malloc(sizeof(*a));assert(a);a->DmaOperations=&operations;++adapter_live;return a;
}
'''

life_shim = r'''
typedef int KIRQL;
struct Control {int unused;};struct Shared {int unused;};
enum {SwifiChipFirmwareReady,SwifiChipStopped};
struct Chip {void *Bar0;int Stage;BOOLEAN RuntimePinned;unsigned SharedAddress;};
struct Transport {void *Interrupt,*Registers,*H2d,*D2h;unsigned H2dCount,SawInterrupt,SawRing;};
struct Callbacks {void(*CancelDataAfterReset)(void*);void(*NotifyData)(void*);void(*ReleaseDataAfterReset)(void*);};
typedef struct SWIFI_HARDWARE {
 void *Device,*Wdi,*InitializeWork,*Report,*Context;SWIFI_DMA_OWNER *Dma;
 struct {void *Host;} Bus;struct {unsigned unused;} FirmwareInfo;
 struct Transport Transport;struct Chip Chip;struct Control Control;struct Shared Shared;struct Callbacks Callbacks;
 int ProtocolLock;BOOLEAN RequiresColdBoot,DataBound,ControlCreated,Prepared;NTSTATUS LastStopStatus;
} SWIFI_HARDWARE;
typedef struct {NTSTATUS chip,endpoint,platform;unsigned chip_calls,endpoint_calls,platform_calls,cancel_calls,order;SWIFI_DMA_BUFFER *data,*rings;} Case;
static Case *active;
static void SwifiHardwareRequestStop(SWIFI_HARDWARE *h){assert(h&&active->order++==0);}
static void SwifiWdiQuiesce(void *x){(void)x;assert(active->order++==1);}
static void WdfWorkItemFlush(void *x){assert(x&&active->order++==2);}
static void SwifiWinQuiesceInterrupts(struct Transport *t){assert(t&&active->order++==3);}
static void SwifiReportIo(void *r,unsigned i,unsigned g){(void)r;(void)i;(void)g;}
static void SwifiControlQuiesce(struct Control *c){assert(c&&active->order++==4);}
static NTSTATUS SwifiChipStopAfterQuiesce(struct Chip *c){assert(c&&active->order==5);++active->chip_calls;isolated=NT_SUCCESS(active->chip);return active->chip;}
static NTSTATUS SwifiHoldEndpointReset(void *b){assert(b);++active->endpoint_calls;isolated=NT_SUCCESS(active->endpoint);return active->endpoint;}
static NTSTATUS SwifiPlatformIsolation(void *d,BOOLEAN force){(void)d;assert(force);++active->platform_calls;isolated=NT_SUCCESS(active->platform);return active->platform;}
static void KeAcquireSpinLock(int *p,KIRQL *i){(void)p;*i=0;}
static void KeReleaseSpinLock(int *p,KIRQL i){(void)p;(void)i;}
static void Cancel(void *c){(void)c;assert(isolated);++active->cancel_calls;}
static void Notify(void *c){(void)c;}
static void ReleaseData(void *c){(void)c;assert(isolated);SwifiDmaFreeAfterStop(active->data);active->data=NULL;}
static void SwifiControlStoppedAfterReset(struct Control *c){assert(c&&isolated);}
static void SwifiWdiAfterReset(void *w){(void)w;assert(isolated);}
static void SwifiSharedDeleteAfterReset(struct Shared *s){assert(s&&isolated);SwifiDmaFreeAfterStop(active->rings);active->rings=NULL;}
static void SwifiControlDelete(struct Control *c){assert(c&&isolated);}
static void SwifiWinDeleteTransportAfterReset(struct Transport *t){assert(t&&isolated);}
static void SwifiChipUnmapAfterReset(struct Chip *c){assert(c&&isolated);}
static void SwifiUnmapResources(void *b){assert(b&&isolated);}
'''

checks = r'''
static void clean(void){assert(!pool_live&&!adapter_live&&!hal_live&&!thread_live);assert(!allocations&&driver.refs==1&&pdo.refs==1&&SwifiDmaClaimed==0);}
static void pass(const char *name){printf("{\"case\":\"%s\",\"pass\":true}\n",name);}
static void *allocate_worker(void *p){
 for(unsigned i=0;i<150;i++){SWIFI_DMA_BUFFER *b=NULL;assert(SwifiDmaAllocate(p,1024,&b)==0);assert(b->Memory&&b->Logical.QuadPart!=(int64_t)(uintptr_t)b->Memory);SwifiDmaFreeAfterStop(b);}return NULL;
}
static void lifecycle_case(unsigned which){
 Case c={0};active=&c;isolated=0;
 c.chip=which==0?0:STATUS_IO_TIMEOUT;c.endpoint=which==1?0:STATUS_IO_TIMEOUT;c.platform=which==2?0:STATUS_IO_TIMEOUT;
 SWIFI_HARDWARE *h=calloc(1,sizeof(*h));assert(h);h->InitializeWork=h->Transport.Interrupt=h->Chip.Bar0=h->Bus.Host=&c;
 assert(SwifiWinCreateDma(&device,&h->Dma)==0);assert(SwifiDmaAllocate(h->Dma,2048,&c.data)==0);assert(SwifiDmaAllocate(h->Dma,4096,&c.rings)==0);
 for(Allocation *v=allocations;v;v=v->next)v->published=1;
 SWIFI_DMA_OWNER *owner=h->Dma;h->Chip.Stage=SwifiChipFirmwareReady;h->Chip.RuntimePinned=TRUE;
 h->DataBound=h->ControlCreated=h->Prepared=TRUE;h->Callbacks=(struct Callbacks){Cancel,Notify,ReleaseData};
 NTSTATUS status=SwifiHardwareRelease(h);
 assert(c.chip_calls==1&&c.endpoint_calls==(which>0)&&c.platform_calls==(which>1));
 if(which<3){assert(status==0&&!hal_live&&c.cancel_calls==1&&!h->DataBound);assert(h->RequiresColdBoot==(which>0));free(h);clean();}
 else{
  assert(status==STATUS_IO_TIMEOUT&&hal_live==2&&!c.cancel_calls&&h->DataBound);
  // Explicit WDF parent/context disposal. HAL buffers, owner and image pin
  // have no WDF child relationship and must remain independently live.
  free(h);assert(hal_live==2&&pool_live==3&&adapter_live==1&&thread_live==1&&driver.refs==2&&pdo.refs==2);
  SWIFI_DMA_OWNER *second=NULL;assert(SwifiDmaCreate(&device,SWIFI_PACKET_SIZE,&second)==STATUS_DEVICE_NOT_READY&&!second);
  assert(pool_live==3&&hal_live==2);assert(((unsigned char*)c.data->Memory)[0]==0);
  // Test teardown only: an external modeled reset is now confirmed. The
  // production all-failed path never performs these frees on uncertainty.
  isolated=1;SwifiDmaFreeAfterStop(c.data);SwifiDmaFreeAfterStop(c.rings);assert(SwifiDmaDeleteAfterStop(owner)==0);clean();
 }
 const char *names[]={"chip_stop_frees_after_confirmation","endpoint_reset_frees_after_confirmation","platform_isolation_frees_after_confirmation","all_reset_fail_retains_hal_pages_and_image_after_wdf_parent_delete"};pass(names[which]);
}
int main(void){
 driver.refs=1;pdo.refs=1;SWIFI_DMA_OWNER *o=NULL;SWIFI_DMA_BUFFER *b=NULL;clean();
 fail_pool=1;assert(SwifiDmaCreate(&device,2048,&o)==STATUS_INSUFFICIENT_RESOURCES&&!o);fail_pool=0;clean();
 device.pdo=NULL;assert(SwifiDmaCreate(&device,2048,&o)==STATUS_INVALID_DEVICE_STATE&&!o);device.pdo=&pdo;clean();
 fail_adapter=1;assert(SwifiDmaCreate(&device,2048,&o)==STATUS_INSUFFICIENT_RESOURCES&&!o);fail_adapter=0;clean();
 fail_thread=1;assert(SwifiDmaCreate(&device,2048,&o)==STATUS_INSUFFICIENT_RESOURCES&&!o);fail_thread=0;clean();pass("owner_creation_failure_unwinds_every_reference");
 assert(SwifiWinCreateDma(&device,&o)==0);assert(device.alignment==63);
 assert(description.Version==3&&description.Master&&description.ScatterGather&&description.Dma32BitAddresses&&description.DmaAddressWidth==32&&description.InterfaceType==PCIBus&&description.MaximumLength==SWIFI_PACKET_SIZE);
 assert(driver.refs==2&&pdo.refs==2&&thread_live==1);pass("hal_adapter_contract_and_driver_pin");
 assert(SwifiDmaAllocate(NULL,1,&b)==STATUS_INVALID_PARAMETER&&!b);
 assert(SwifiDmaAllocate(o,0,&b)==STATUS_INVALID_PARAMETER&&!b);
 unsigned calls=hal_allocs;assert(SwifiDmaAllocate(o,(size_t)MAXULONG+1,&b)==STATUS_INVALID_PARAMETER&&!b&&hal_allocs==calls);
 fail_pool=1;assert(SwifiDmaAllocate(o,4096,&b)==STATUS_INSUFFICIENT_RESOURCES&&!b);fail_pool=0;
 fail_hal=1;assert(SwifiDmaAllocate(o,4096,&b)==STATUS_INSUFFICIENT_RESOURCES&&!b);fail_hal=0;
 assert(pool_live==1&&!hal_live&&o->Count==0);pass("buffer_failure_and_overflow_leave_no_allocation");
 for(address_mode=1;address_mode<=5;address_mode++){assert(SwifiDmaAllocate(o,128,&b)==STATUS_CONFLICTING_ADDRESSES&&!b);assert(pool_live==1&&!hal_live&&o->Count==0);}address_mode=0;pass("cpu_logical_alignment_and_32bit_end_rejection");
 assert(SwifiDmaAllocate(o,4096,&b)==0);assert(b->Owner==o&&b->Length==4096&&o->Count==1);
 assert(b->Logical.QuadPart!=(int64_t)(uintptr_t)b->Memory);for(unsigned i=0;i<b->Length;i++)assert(!((unsigned char*)b->Memory)[i]);
 SwifiDmaFreeAfterStop(b);assert(o->Count==0);pass("hal_logical_address_zeroing_and_matched_free");
 SWIFI_SHARED_BUFFER shared={0};assert(SwifiSharedCreateBuffer(o,512,&shared)==0);assert(shared.Memory==shared.Handle->Memory&&shared.Logical.QuadPart==shared.Handle->Logical.QuadPart&&shared.Length==512);
 assert(SwifiSharedCreateBuffer(o,512,&shared)==STATUS_INVALID_PARAMETER);SwifiSharedDeleteBuffer(&shared);assert(!shared.Handle&&!shared.Memory&&!shared.Length);pass("actual_shared_buffer_wrapper_ownership");
 pthread_t workers[4];for(unsigned i=0;i<4;i++)assert(!pthread_create(&workers[i],NULL,allocate_worker,o));for(unsigned i=0;i<4;i++)assert(!pthread_join(workers[i],NULL));
 assert(!hal_live&&o->Count==0);pass("concurrent_600_cold_allocations_and_frees");
 assert(SwifiDmaAllocate(o,4096,&b)==0);assert(SwifiDmaDeleteAfterStop(o)==STATUS_INVALID_DEVICE_STATE);
 SWIFI_DMA_BUFFER *rejected=NULL;assert(SwifiDmaAllocate(o,4096,&rejected)==STATUS_DEVICE_NOT_READY&&!rejected);
 SWIFI_DMA_OWNER *second=NULL;assert(SwifiDmaCreate(&device,2048,&second)==STATUS_DEVICE_NOT_READY&&!second);
 assert(hal_live==1&&driver.refs==2&&pdo.refs==2&&thread_live==1);SwifiDmaFreeAfterStop(b);assert(SwifiDmaDeleteAfterStop(o)==0);clean();pass("live_buffer_prevents_owner_delete_and_new_pool");
 assert(SwifiDmaCreate(&device,2048,&o)==0);assert(SwifiDmaDeleteAfterStop(o)==0);clean();pass("normal_teardown_joins_thread_and_allows_next_owner");
 for(unsigned i=0;i<4;i++)lifecycle_case(i);
 return 0;
}
'''

files = [root / "windows" / name for name in ("dma_owner.h", "dma_owner.c", "transport.c", "shared.h", "shared.c", "lifecycle.c")]
texts = {f.name: f.read_text() for f in files}
header = "\n".join(s for s in texts["dma_owner.h"].splitlines() if not s.startswith("#include"))
owner = "\n".join(s for s in texts["dma_owner.c"].splitlines() if not s.startswith("#include"))
code = shim + header + "\n" + owner + "\n" + body(texts["transport.c"], "NTSTATUS SwifiWinCreateDma(")
code += "\n" + body(texts["shared.h"], "typedef struct SWIFI_SHARED_BUFFER") + " SWIFI_SHARED_BUFFER;\n"
code += body(texts["shared.c"], "NTSTATUS SwifiSharedCreateBuffer(") + "\n" + body(texts["shared.c"], "VOID SwifiSharedDeleteBuffer(")
code += life_shim + body(texts["lifecycle.c"], "NTSTATUS SwifiHardwareStop(") + "\n" + body(texts["lifecycle.c"], "NTSTATUS SwifiHardwareRelease(") + checks
probe = a.out / "dma-owner.c"
probe.write_text(code)
cmd = [a.cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-O1", "-g", "-pthread",
       f"-fsanitize={a.sanitizer}", "-fno-sanitize-recover=all", str(probe), "-o", str(a.out / "dma-owner")]
build = subprocess.run(cmd, capture_output=True, text=True)
(a.out / "build.stdout").write_text(build.stdout)
(a.out / "build.stderr").write_text(build.stderr)
build.check_returncode()
run = subprocess.run([str(a.out / "dma-owner")], capture_output=True, text=True, timeout=60)
(a.out / "run.jsonl").write_text(run.stdout)
(a.out / "run.stderr").write_text(run.stderr)
result = {"passed": run.returncode == 0, "exit_code": run.returncode, "sanitizer": a.sanitizer,
          "sources": {str(f.relative_to(root)): hashlib.sha256(f.read_bytes()).hexdigest() for f in files},
          "probe_sha256": hashlib.sha256(probe.read_bytes()).hexdigest(), "argv": cmd,
          "cases": [json.loads(s) for s in run.stdout.splitlines()],
          "scope": "Actual DMA owner, shared wrappers and hardware stop/release. Kernel threads/refcounts, HAL and WDF parent disposal modeled. No Windows/physical acceptance."}
(a.out / "receipt.json").write_text(json.dumps(result, indent=2) + "\n")
run.check_returncode()
print(json.dumps({"passed": result["passed"], "cases": len(result["cases"]), "receipt": str(a.out / "receipt.json")}))
